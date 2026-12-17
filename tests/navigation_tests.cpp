#include "test_support.h"
#include "classifier_test_tree.h"

#include "domain/size_format.h"
#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/quick_rule.h"
#include "presentation/treemap_model.h"
#include "presentation/views/artifact_table.h"
#include "presentation/views/main_view.h"
#include "presentation/views/workspace_sidebar.h"
#include "presentation/workspace_groups.h"
#include "presentation/workspace_view_model.h"

#include "luil/ui/breadcrumb_element.h"
#include "luil/ui/menu_element.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <process.h>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

// 경로 막대·크기 지도 상호작용의 test다: 경로 막대 기록·조각·꺾쇠 메뉴·조각 메뉴, 깊은 경로 접힘, 범례 칩 강조,
// "+N" 묶음과 칸 상한, Ctrl·가운데 누르기 체크, 마우스 뒤로·앞으로 단추, 휠 한 단계, 분할 손잡이 범위·두 번 누르기, 큰 배율, 큰 트리의 확대 시간.
namespace wsc {
    namespace {
        using namespace std::chrono_literals;

        class nav_scratch
        {
        public:
            explicit nav_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            nav_scratch(const nav_scratch&) = delete;
            nav_scratch& operator=(const nav_scratch&) = delete;

            ~nav_scratch()
            {
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
            }

            [[nodiscard]] const std::filesystem::path& path() const noexcept
            {
                return path_;
            }

        private:
            std::filesystem::path path_ {};
        };

        void put(const std::filesystem::path& path, const std::string_view text)
        {
            std::error_code error {};
            std::filesystem::create_directories(path.parent_path(), error);
            std::ofstream stream { path, std::ios::binary };
            stream << text;
        }

        [[nodiscard]] std::wstring two_digits(const int value)
        {
            return (value < 10 ? L"0" : L"") + std::to_wstring(value);
        }

        [[nodiscard]] std::u8string two_digits_utf8(const int value)
        {
            return to_utf8(two_digits(value));
        }

        [[nodiscard]] std::u8string number_utf8(const int value)
        {
            return to_utf8(std::to_wstring(value));
        }

        // big 아래 폴더 25개(크기가 다르다), deep 아래 30단계, 하위 폴더 없는 small, 산출물 .vs, 보호 .git, 소스 src.
        void make_navigation_workspace(const std::filesystem::path& root)
        {
            for (int index = 0; index < 25; ++index)
                put(root / L"big" / (L"sub" + two_digits(index)) / L"data.bin", std::string(static_cast<std::size_t>(index + 1) * 5000, 'b'));
            std::filesystem::path deep { root / L"deep" };
            for (int level = 1; level <= 30; ++level)
                deep /= L"d" + two_digits(level);
            put(deep / L"leaf.txt", "leaf");
            put(root / L"small" / L"note.txt", "note");
            put(root / L".vs" / L"Browse.VC.db", std::string(40000, 'v'));
            put(root / L".git" / L"HEAD", "ref: refs/heads/main\n");
            put(root / L".git" / L"objects" / L"pack" / L"p.pack", std::string(30000, 'g'));
            put(root / L"src" / L"main.cpp", "int main() {}");
        }

        [[nodiscard]] bool settle(cleaner_driver& driver, const std::function<bool(const app_state&)>& done)
        {
            for (int round { 0 }; round < 1000; ++round)
            {
                driver.handle(luil::app_message { relay_drain_intent {} });
                if (done(driver.state()))
                    return true;
                std::this_thread::sleep_for(10ms);
            }
            return false;
        }

        // 작업 영역을 열고 판정까지 기다린다. 실패하면 거짓이다(그 test는 일찍 끝낸다).
        [[nodiscard]] bool open_and_wait(cleaner_driver& driver, const std::filesystem::path& root, const open_mode mode = open_mode::workspace)
        {
            driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), mode } });
            return settle(driver, [mode](const app_state& state)
                {
                    return state.stage == app_stage::main && state.classes != nullptr && state.rows != nullptr
                        && (mode == open_mode::workspace || state.overview != nullptr);
                }
            );
        }

        template <typename intent_type>
        [[nodiscard]] const intent_type* find_intent(const std::vector<luil::input_action>& actions)
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                {
                    if (const intent_type* const found { message->get<intent_type>() }; found != nullptr)
                        return found;
                }
            }
            return nullptr;
        }

        template <typename intent_type>
        [[nodiscard]] std::size_t count_intents(const std::vector<luil::input_action>& actions)
        {
            std::size_t count { 0 };
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    count += message->get<intent_type>() != nullptr ? 1 : 0;
            }
            return count;
        }

        // 컨트롤러가 낸 앱 메시지를 driver에 그대로 넘긴다(앱 호스트가 하는 일).
        void deliver(cleaner_driver& driver, const std::vector<luil::input_action>& actions)
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    driver.handle(*message);
            }
        }

        [[nodiscard]] bool has_popup(const luil::ui_frame& frame, const std::u8string_view id)
        {
            return std::ranges::any_of(frame.popups, [id](const luil::ui_popup& popup) { return popup.id == id; });
        }

        [[nodiscard]] std::uint64_t node_bytes(const scan_result& result, const std::u8string_view key)
        {
            const node_index node { find_node_by_relative_path(result, key) };
            return node == no_node ? 0 : result.nodes[node].allocated_bytes;
        }

        // 부모가 앞에 오는 노드 목록에서 폴더 크기·수와 자식 목록(크기 내림차순)을 채운다.
        void finish_tree(scan_result& result)
        {
            for (std::size_t index { result.nodes.size() }; index-- > 1;)
            {
                scan_node& parent { result.nodes[result.nodes[index].parent] };
                parent.allocated_bytes += result.nodes[index].allocated_bytes;
                parent.logical_bytes += result.nodes[index].logical_bytes;
                if (result.nodes[index].is_directory())
                    ++parent.directory_count;
                else
                    ++parent.file_count;
            }
            std::vector<std::vector<node_index>> children(result.nodes.size());
            for (std::size_t index { 1 }; index < result.nodes.size(); ++index)
                children[result.nodes[index].parent].push_back(static_cast<node_index>(index));
            for (std::size_t index { 0 }; index < result.nodes.size(); ++index)
            {
                std::vector<node_index>& list { children[index] };
                std::ranges::stable_sort(list, [&result](const node_index left, const node_index right)
                    {
                        return result.nodes[left].allocated_bytes > result.nodes[right].allocated_bytes;
                    }
                );
                result.nodes[index].first_child = static_cast<std::uint32_t>(result.child_indices.size());
                result.nodes[index].child_count = static_cast<std::uint32_t>(list.size());
                result.child_indices.insert(result.child_indices.end(), list.begin(), list.end());
            }
        }

        node_index add_node(scan_result& result, const node_index parent, std::u8string name, const bool directory, const std::uint64_t bytes = 0)
        {
            scan_node node {};
            node.parent = parent;
            node.name = std::move(name);
            node.flags = directory ? node_flag::directory : 0;
            node.allocated_bytes = bytes;
            node.logical_bytes = bytes;
            result.nodes.push_back(std::move(node));
            return static_cast<node_index>(result.nodes.size() - 1);
        }

        [[nodiscard]] std::shared_ptr<classification> plain_classes(const scan_result& result)
        {
            auto classes { std::make_shared<classification>() };
            classes->node_classes.assign(result.nodes.size(), display_class::other);
            classes->node_verdicts.assign(result.nodes.size(), -1);
            return classes;
        }

        // 30단계, 키가 260자를 넘는 사슬이다. 조각마다 "folder-level-NN"(15자)이다.
        struct deep_chain
        {
            std::shared_ptr<scan_result> result {};
            std::vector<std::u8string> keys {};
        };

        [[nodiscard]] deep_chain make_deep_chain(const int levels = 30)
        {
            deep_chain chain {};
            chain.result = std::make_shared<scan_result>();
            scan_result& result { *chain.result };
            add_node(result, no_node, u8"root", true);
            node_index parent { 0 };
            std::u8string key {};
            for (int level = 1; level <= levels; ++level)
            {
                const std::u8string name { u8"folder-level-" + two_digits_utf8(level) };
                parent = add_node(result, parent, name, true);
                key = key.empty() ? name : key + u8"\\" + name;
                chain.keys.push_back(key);
                add_node(result, parent, u8"file.bin", false, 4096);
            }
            finish_tree(result);
            return chain;
        }

        [[nodiscard]] app_state chain_state(const deep_chain& chain, const std::shared_ptr<const classification>& classes)
        {
            app_state state {};
            state.stage = app_stage::main;
            state.workspace_name = u8"root";
            state.workspace_path = u8"C:\\ws\\root";
            state.result = chain.result;
            state.classes = classes;
            state.rows = std::make_shared<const std::vector<artifact_row>>();
            state.zoom = chain.keys.back();
            state.zoom_back = { chain.keys[27] };
            state.zoom_info = { .bytes = 4096, .total_bytes = 30 * 4096, .has_folders = false };
            return state;
        }

        [[nodiscard]] std::shared_ptr<const luil::ui_tree> arrange_view(const app_state& state, const float width, const float height, const float scale)
        {
            const luil::size_f area { treemap_area_size(state, width, height, scale) };
            const auto model { build_treemap_model(*state.result, *state.classes, state.zoom, area.width, area.height) };
            return std::make_shared<const luil::ui_tree>(
                luil::make_arranged_tree(build_workspace_view(state, width, height, scale, model), { 0.0f, 0.0f, width * scale, height * scale }, scale)
            );
        }

        // 요소를 누르고 뗀 결과다. 폴더 칸은 안에 자식 칸이 서므로 머리 띠(위 6px)를 누른다.
        [[nodiscard]] std::vector<luil::input_action> click(
            luil::interaction_controller& controller
            , const luil::ui_element& element
            , const luil::pointer_button button
            , const bool control
            , const std::chrono::steady_clock::time_point at
        )
        {
            const luil::rect_f box { element.bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + std::min(6.0f, box.height / 2.0f) };
            luil::pointer_pressed_event pressed { x, y, button, at };
            pressed.control = control;
            std::vector<luil::input_action> actions { controller.process(pressed) };
            luil::pointer_released_event released { x, y, button, at + 30ms };
            released.control = control;
            const std::vector<luil::input_action> up { controller.process(released) };
            actions.insert(actions.end(), up.begin(), up.end());
            return actions;
        }

        // 마우스 옆 단추(X1·X2)를 그 자리에서 눌렀다 뗀 결과다.
        [[nodiscard]] std::vector<luil::input_action> side_click(luil::interaction_controller& controller, const luil::pointer_button button, const float x, const float y)
        {
            const std::chrono::steady_clock::time_point start {};
            std::vector<luil::input_action> actions { controller.process(luil::pointer_pressed_event { x, y, button, start }) };
            for (luil::input_action& action : controller.process(luil::pointer_released_event { x, y, button, start + 30ms }))
                actions.push_back(std::move(action));
            return actions;
        }

        // 나온 것이 그 명령 하나뿐인가.
        [[nodiscard]] bool only_command(const std::vector<luil::input_action>& actions, const std::u8string_view id)
        {
            const run_command_intent* const sent { find_intent<run_command_intent>(actions) };
            return actions.size() == 1 && sent != nullptr && sent->id == id;
        }
    }

    WSC_TEST("navigation: chevron menu lists sub folders by size, 20 at most, then N more")
    {
        const nav_scratch folder { L"wsc-nav-chevron" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().result == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const app_state& state { driver.state() };
        const scan_result& result { *state.result };

        // big: 25개 중 큰 20개 + "5개 더…". 오른쪽 글은 크기다.
        const std::vector<luil::menu_item_config> big { path_children_items(state, u8"big") };
        WSC_CHECK_EQ(std::size_t { 21 }, big.size());
        if (big.size() == 21)
        {
            WSC_CHECK(big.front().key == u8"big\\sub24");
            WSC_CHECK(big.front().label == u8"sub24");
            WSC_CHECK(big.front().shortcut_text == format_bytes(node_bytes(result, u8"big\\sub24")));
            for (std::size_t index = 1; index < 20; ++index)
                WSC_CHECK(node_bytes(result, big[index - 1].key) >= node_bytes(result, big[index].key));
            WSC_CHECK(big.back().key == path_menu_more_key);
            WSC_CHECK(big.back().label == u8"5개 더…");
            WSC_CHECK(big.back().separator_above);
        }
        // 루트: 가장 큰 폴더가 맨 위다. 파일은 늘어놓지 않는다.
        const std::vector<luil::menu_item_config> root { path_children_items(state, u8"") };
        WSC_CHECK(root.empty() == false && root.front().key == u8"big");
        WSC_CHECK(std::ranges::none_of(root, [](const luil::menu_item_config& item) { return item.key.ends_with(u8".cpp"); }));
        // 하위 폴더가 없으면 꺼진 항목 하나다.
        const std::vector<luil::menu_item_config> small { path_children_items(state, u8"small") };
        WSC_CHECK_EQ(std::size_t { 1 }, small.size());
        WSC_CHECK(small.empty() == false && small.front().enabled == false && small.front().label == u8"하위 폴더가 없습니다");

        // 맨 위: 루트 뒤 꺾쇠가 서고 확대 요약은 없다.
        WSC_CHECK(state.zoom_info.has_folders);
        WSC_CHECK(state.zoom_info.total_bytes > 0 && state.zoom_info.bytes == state.zoom_info.total_bytes);
        std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame->tree->find({ kind_button, std::u8string { path_root_chevron_owner } }) != nullptr);
        WSC_CHECK(frame->tree->find({ kind_label, u8"navigation-zoom-summary" }) == nullptr);

        // 루트 꺾쇠 → 메뉴 팝업 → "big"을 고르면 그 폴더로 확대하고 메뉴는 닫힌다.
        driver.handle(luil::app_message { path_menu_intent { path_menu_state { .kind = path_menu_kind::children } } });
        WSC_CHECK(driver.state().path_menu.has_value());
        frame = driver.make_frame();
        WSC_CHECK(has_popup(*frame, u8"path-menu"));
        driver.handle(luil::app_message { path_menu_select_intent { path_menu_kind::children, u8"", u8"big" } });
        WSC_CHECK(driver.state().zoom == u8"big");
        WSC_CHECK(driver.state().path_menu.has_value() == false);

        // 확대 요약: "크기 · 전체의 N%".
        frame = driver.make_frame();
        const luil::ui_element* const summary { frame->tree->find({ kind_label, u8"navigation-zoom-summary" }) };
        WSC_CHECK(summary != nullptr);
        if (summary != nullptr)
        {
            WSC_CHECK(summary->accessibility().name.starts_with(format_bytes(node_bytes(result, u8"big"))));
            WSC_CHECK(summary->accessibility().name.find(u8" · 전체의 ") != std::u8string::npos);
        }
        // 지금 자리(big) 조각 뒤 꺾쇠가 그 폴더의 메뉴를 그 단추 아래에 연다.
        WSC_CHECK(frame->tree->find(luil::breadcrumb_chevron_id(path_bar_owner, u8"big")) != nullptr);
        driver.handle(luil::app_message { path_menu_intent { path_menu_state { .kind = path_menu_kind::children, .key = u8"big" } } });
        frame = driver.make_frame();
        WSC_CHECK(has_popup(*frame, u8"path-menu"));
        // "N개 더…"는 그 폴더에 머문다(크기 지도에서 모두 본다).
        driver.handle(luil::app_message { path_menu_select_intent { path_menu_kind::children, u8"big", std::u8string { path_menu_more_key } } });
        WSC_CHECK(driver.state().zoom == u8"big");
        driver.handle(luil::app_message { path_menu_select_intent { path_menu_kind::children, u8"big", u8"big\\sub03" } });
        WSC_CHECK(driver.state().zoom == u8"big\\sub03");
        // 들어갈 폴더가 없는 자리: 마지막 조각에 꺾쇠가 없다.
        frame = driver.make_frame();
        WSC_CHECK(driver.state().zoom_info.has_folders == false);
        WSC_CHECK(frame->tree->find(luil::breadcrumb_chevron_id(path_bar_owner, u8"big\\sub03")) == nullptr);
        WSC_CHECK(frame->tree->find(luil::breadcrumb_chevron_id(path_bar_owner, u8"big")) != nullptr);

        // 확대가 바뀌면 열린 경로 메뉴는 닫힌다.
        driver.handle(luil::app_message { path_menu_intent { path_menu_state { .kind = path_menu_kind::children, .key = u8"big" } } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::back } } });
        WSC_CHECK(driver.state().path_menu.has_value() == false);
        driver.stop_workers();
    }

    WSC_TEST("fix: 메뉴 오른쪽의 부가 정보(크기·개수·규칙 ID·부모 폴더)는 보조 기술에 도움말로 읽히고, 단축키만 단축키로 읽힌다")
    {
        const nav_scratch folder { L"wsc-nav-menu-detail" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().result == nullptr)
        {
            driver.stop_workers();
            return;
        }
        // 떠 있는 popup에서 메뉴 항목 하나의 접근 정보를 읽는다. 없으면 빈 값이다.
        const auto item_info = [&driver](const std::u8string_view popup_id, const std::u8string_view key) -> std::optional<luil::access_info>
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const auto popup { std::ranges::find_if(frame->popups, [popup_id](const luil::ui_popup& item) { return item.id == popup_id; }) };
            if (popup == frame->popups.end() || popup->tree == nullptr)
                return std::nullopt;
            const luil::ui_element* const element { popup->tree->find({ luil::ui_element_kind::menu_item, std::u8string { key } }) };
            if (element == nullptr)
                return std::nullopt;
            return element->accessibility();
        };
        // 부가 정보는 단축키(UIA AcceleratorKey)가 비고 도움말이 그 글이다. 단축키는 단축키 칸에 그 글이 있다.
        const auto reads_detail = [](const std::optional<luil::access_info>& info, const std::u8string_view text)
        {
            return info.has_value() && text.empty() == false && info->accelerator_key.empty() && info->help == text;
        };
        const auto reads_shortcut = [](const std::optional<luil::access_info>& info, const std::u8string_view text)
        {
            return info.has_value() && info->accelerator_key == text && info->help.find(text) == std::u8string::npos;
        };
        // 메뉴 막대의 메뉴와 그 하위 메뉴를 포인터로 연 것처럼 연다.
        const auto open_submenu = [&driver](const std::u8string_view menu, const std::u8string_view submenu)
        {
            driver.handle(luil::app_message { menu_bar_state_intent { luil::menu_bar_state { .current = std::u8string { menu }, .open = true } } });
            driver.handle(luil::app_message { menu_bar_submenu_intent { std::u8string { submenu } } });
        };
        constexpr std::u8string_view submenu_popup { u8"menu-bar-sub" };

        // 경로 막대 꺾쇠 메뉴: 하위 폴더의 크기다.
        driver.handle(luil::app_message { path_menu_intent { path_menu_state { .kind = path_menu_kind::children } } });
        WSC_CHECK(reads_detail(item_info(u8"path-menu", u8"big"), format_bytes(node_bytes(*driver.state().result, u8"big"))));
        driver.handle(luil::app_message { close_path_menu_intent {} });

        // 편집 ▸ 분류별 체크: 그 분류의 후보 수와 크기다.
        open_submenu(menu_edit, command_ids::check_class);
        {
            const std::u8string id { std::u8string { command_ids::check_class_prefix } + u8"certain" };
            const command_status status { evaluate_command(driver.state(), id) };
            WSC_CHECK(status.detail.find(u8"개 · ") != std::u8string::npos);
            WSC_CHECK(reads_detail(item_info(submenu_popup, id), status.detail));
        }
        // 규칙 ▸ 기본 규칙: 그 묶음의 규칙 ID다.
        const std::u8string cmake_tree { std::u8string { command_ids::builtin_prefix } + u8"cmake-tree" };
        open_submenu(menu_rules, command_ids::builtin);
        WSC_CHECK(reads_detail(item_info(submenu_popup, cmake_tree), u8"CM-01~03"));
        // 대화상자가 떠 있으면 상태에 부가 정보가 없어 묶음 표의 규칙 ID를 그대로 싣는다. 그때도 부가 정보다.
        {
            app_state modal_state { driver.state() };
            modal_state.modal = modal_kind::settings;
            const std::vector<luil::menu_item_config> rules { menu_items(modal_state, menu_rules) };
            const auto builtin { std::ranges::find_if(rules, [](const luil::menu_item_config& item) { return item.key == command_ids::builtin; }) };
            const luil::menu_item_config* group { nullptr };
            if (builtin != rules.end())
            {
                for (const luil::menu_item_config& child : builtin->children)
                {
                    if (child.key == cmake_tree)
                        group = &child;
                }
            }
            WSC_CHECK(group != nullptr && group->shortcut_text == u8"CM-01~03" && group->trailing_kind == luil::menu_trailing_kind::detail);
        }
        // 파일 ▸ 최근 폴더: 부모 폴더다.
        open_submenu(menu_file, command_ids::recent);
        {
            const std::u8string id { std::u8string { command_ids::recent_prefix } + u8"0" };
            const command_status status { evaluate_command(driver.state(), id) };
            WSC_CHECK(reads_detail(item_info(submenu_popup, id), status.detail));
        }
        // 보기 ▸ 분류 강조의 Ctrl+0·Ctrl+1과 보기 메뉴의 보호 행 숨기기(Ctrl+H)는 단축키다.
        open_submenu(menu_view, command_ids::highlight);
        WSC_CHECK(reads_shortcut(item_info(submenu_popup, command_ids::highlight_all), u8"Ctrl+0"));
        WSC_CHECK(reads_shortcut(item_info(submenu_popup, std::u8string { command_ids::highlight_prefix } + u8"certain"), u8"Ctrl+1"));
        WSC_CHECK(reads_shortcut(item_info(u8"menu-bar", command_ids::hide_protected), u8"Ctrl+H"));
        driver.handle(luil::app_message { menu_bar_state_intent {} });
        driver.stop_workers();
    }

    WSC_TEST("fix: 메뉴 막대의 하위 메뉴는 막대를 연 방법을 따라 포인터로 열면 접근 키 밑줄이 없고 키보드로 열면 있다")
    {
        const nav_scratch folder { L"wsc-nav-menu-underline" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        // 떠 있는 메뉴 popup이 접근 키 밑줄을 긋는가다. 메뉴가 정하지 않았으면 luil은 막대가 선 동안(menu_keys) 긋는다.
        const auto underline = [&driver](const std::u8string_view popup_id) -> std::optional<bool>
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const auto popup { std::ranges::find_if(frame->popups, [popup_id](const luil::ui_popup& item) { return item.id == popup_id; }) };
            if (popup == frame->popups.end() || popup->tree == nullptr)
                return std::nullopt;
            const auto* const menu { dynamic_cast<const luil::menu_element*>(popup->tree->root()) };
            if (menu == nullptr)
                return std::nullopt;
            return menu->config().show_access_underline.value_or(true);
        };
        for (const bool keyboard : { false, true })
        {
            driver.handle(luil::app_message { menu_bar_state_intent { luil::menu_bar_state { .current = std::u8string { menu_edit }, .open = true, .keyboard = keyboard } } });
            driver.handle(luil::app_message { menu_bar_submenu_intent { std::u8string { command_ids::check_class } } });
            WSC_CHECK(underline(u8"menu-bar") == keyboard);
            WSC_CHECK(underline(u8"menu-bar-sub") == keyboard);
        }
        driver.handle(luil::app_message { menu_bar_state_intent {} });
        driver.stop_workers();
    }

    WSC_TEST("navigation: back, forward, segments and the segment menu copy and reveal")
    {
        const nav_scratch folder { L"wsc-nav-history" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        std::vector<std::u8string> copied {};
        std::vector<std::u8string> revealed {};
        bool copy_works { true };
        options.shell.copy = [&copied, &copy_works](const std::u8string& text)
        {
            copied.push_back(text);
            return copy_works;
        };
        options.shell.reveal = [&revealed](const std::u8string& path)
        {
            revealed.push_back(path);
            return true;
        };
        options.shell.open_folder = [](const std::u8string&) { return true; };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().result == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const auto run = [&driver](const std::u8string_view id) { driver.handle(luil::app_message { run_command_intent { std::u8string { id } } }); };
        const auto zoom = [&driver]() -> const std::u8string& { return driver.state().zoom; };

        // 조각 누르기(navigate_intent)와 꺾쇠 고르기가 기록에 쌓인다.
        driver.handle(luil::app_message { navigate_intent { u8"big" } });
        driver.handle(luil::app_message { path_menu_select_intent { path_menu_kind::children, u8"big", u8"big\\sub07" } });
        WSC_CHECK(zoom() == u8"big\\sub07");
        // 뒤로·앞으로·위로 단추: 툴팁은 갈 곳 이름과 단축키, 꺼지면 까닭이다.
        std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        const luil::ui_element* const back { frame->tree->find({ kind_button, u8"navigate-back" }) };
        const luil::ui_element* const forward { frame->tree->find({ kind_button, u8"navigate-forward" }) };
        const luil::ui_element* const up { frame->tree->find({ kind_button, u8"navigate-up" }) };
        WSC_CHECK(back != nullptr && back->enabled());
        WSC_CHECK(forward != nullptr && forward->enabled() == false);
        WSC_CHECK(up != nullptr && up->enabled());
        if (back != nullptr)
            WSC_CHECK(back->tooltip() == u8"뒤로 — big (Alt+←)");
        if (forward != nullptr)
            WSC_CHECK(forward->tooltip() == u8"앞으로 (Alt+→) — 앞으로 갈 자리가 없습니다");
        if (up != nullptr)
            WSC_CHECK(up->tooltip() == u8"위로 — big (Alt+↑, Backspace)");

        run(command_ids::back);
        WSC_CHECK(zoom() == u8"big");
        run(command_ids::back);
        WSC_CHECK(zoom().empty());
        run(command_ids::forward);
        WSC_CHECK(zoom() == u8"big");
        run(command_ids::forward);
        WSC_CHECK(zoom() == u8"big\\sub07");
        // 루트 조각을 누르면 맨 위로 간다. 새로 간 자리라 앞으로 기록은 지워진다.
        run(command_ids::back);
        driver.handle(luil::app_message { navigate_intent {} });
        WSC_CHECK(zoom().empty());
        WSC_CHECK(evaluate_command(driver.state(), command_ids::forward).enabled == false);
        // 맨 위에서 루트 조각은 지금 자리다.
        frame = driver.make_frame();
        const luil::ui_element* const root_crumb { frame->tree->find({ kind_button, std::u8string { path_root_owner } }) };
        WSC_CHECK(root_crumb != nullptr && root_crumb->accessibility().name == u8"ws · 현재 위치");

        // 조각 우클릭 메뉴: 경로 복사 · 탐색기에서 보기. 포인터 자리에 뜬다.
        driver.handle(luil::app_message { navigate_intent { u8"big\\sub07" } });
        driver.handle(luil::app_message { path_menu_intent { path_menu_state { .kind = path_menu_kind::segment, .key = u8"big", .x = 300.0f, .y = 40.0f } } });
        frame = driver.make_frame();
        WSC_CHECK(has_popup(*frame, u8"path-menu"));
        driver.handle(luil::app_message { path_menu_select_intent { path_menu_kind::segment, u8"big", std::u8string { path_menu_copy_key } } });
        WSC_CHECK_EQ(std::size_t { 1 }, copied.size());
        WSC_CHECK(copied.empty() == false && copied.back().ends_with(u8"\\ws\\big"));
        WSC_CHECK(driver.state().toasts.empty() == false && driver.state().toasts.back().text == u8"경로를 복사했습니다");
        // 복사·탐색기는 확대 자리를 바꾸지 않는다.
        WSC_CHECK(zoom() == u8"big\\sub07");
        driver.handle(luil::app_message { path_menu_select_intent { path_menu_kind::segment, u8"", std::u8string { path_menu_reveal_key } } });
        WSC_CHECK_EQ(std::size_t { 1 }, revealed.size());
        WSC_CHECK(revealed.empty() == false && revealed.back().ends_with(u8"\\ws"));
        copy_works = false;
        driver.handle(luil::app_message { path_menu_select_intent { path_menu_kind::segment, u8"big\\sub07", std::u8string { path_menu_copy_key } } });
        WSC_CHECK(driver.state().toasts.empty() == false && driver.state().toasts.back().text == u8"경로를 복사하지 못했습니다");

        // "…" 메뉴의 항목을 고르면 그 폴더로 간다.
        driver.handle(luil::app_message { path_menu_select_intent { path_menu_kind::collapsed, {}, u8"big" } });
        WSC_CHECK(zoom() == u8"big");
        // 없는 폴더를 가리킨 메뉴는 열리지 않는다.
        driver.handle(luil::app_message { path_menu_intent { path_menu_state { .kind = path_menu_kind::children, .key = u8"gone" } } });
        WSC_CHECK(driver.state().path_menu.has_value() == false);
        // 메뉴 닫기(Esc)가 경로 메뉴를 닫는다.
        driver.handle(luil::app_message { path_menu_intent { path_menu_state { .kind = path_menu_kind::children, .key = u8"big" } } });
        WSC_CHECK(driver.state().path_menu.has_value());
        driver.handle(luil::app_message { close_menus_intent {} });
        WSC_CHECK(driver.state().path_menu.has_value() == false);
        driver.stop_workers();
    }

    WSC_TEST("navigation: 30 levels deep, the bar folds behind the root and up and back walk one level")
    {
        const nav_scratch folder { L"wsc-nav-deep" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().result == nullptr)
        {
            driver.stop_workers();
            return;
        }
        std::vector<std::u8string> keys { u8"deep" };
        for (int level = 1; level <= 30; ++level)
            keys.push_back(keys.back() + u8"\\d" + two_digits_utf8(level));
        driver.handle(luil::app_message { navigate_intent { keys.back() } });
        WSC_CHECK(driver.state().zoom == keys.back());

        // 루트·"…"·끝이 남는다.
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        const luil::ui_element* const root { frame->tree->find({ kind_button, std::u8string { path_root_owner } }) };
        const luil::ui_element* const collapsed { frame->tree->find(luil::breadcrumb_collapsed_id(path_bar_owner)) };
        const luil::ui_element* const last { frame->tree->find(luil::breadcrumb_segment_id(path_bar_owner, keys.back())) };
        WSC_CHECK(root != nullptr && root->bounds().width > 0.0f);
        WSC_CHECK(collapsed != nullptr && collapsed->visible());
        WSC_CHECK(last != nullptr && last->bounds().width > 0.0f);

        // "…" 메뉴는 그 단추 아래에 뜬다.
        driver.handle(luil::app_message { path_menu_intent { path_menu_state { .kind = path_menu_kind::collapsed, .keys = { keys[0], keys[1], keys[2] } } } });
        WSC_CHECK(has_popup(*driver.make_frame(), u8"path-menu"));
        driver.handle(luil::app_message { close_path_menu_intent {} });

        // 위로는 한 단계씩, 뒤로는 바로 앞 자리로 간다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::up } } });
        WSC_CHECK(driver.state().zoom == keys[29]);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::back } } });
        WSC_CHECK(driver.state().zoom == keys.back());
        for (std::size_t step = 0; step < keys.size(); ++step)
            driver.handle(luil::app_message { navigate_up_intent {} });
        WSC_CHECK(driver.state().zoom.empty());
        driver.stop_workers();
    }

    WSC_TEST("fix: 경로 막대의 지금 자리 조각이 폭이 모자라 줄면 전체 이름을 툴팁으로 보인다")
    {
        // 루트 › packages › <last> 사슬이다. 지금 자리 조각은 다 접은 뒤에도 들지 않으면 끝을 줄여 그리는데(luil 막대) 툴팁이
        // 없어 전체 이름을 볼 길이 없었다(S1). 줄었을 때만 툴팁이 서고, 다 들면 서지 않는다(접근 이름은 늘 전체 이름이다).
        const auto chain_of = [](const std::u8string& last)
        {
            deep_chain chain {};
            chain.result = std::make_shared<scan_result>();
            scan_result& result { *chain.result };
            add_node(result, no_node, u8"root", true);
            const node_index packages { add_node(result, 0, u8"packages", true) };
            const node_index leaf { add_node(result, packages, last, true) };
            add_node(result, leaf, u8"file.bin", false, 4096);
            finish_tree(result);
            chain.keys = { u8"packages", u8"packages\\" + last };
            return chain;
        };
        const std::u8string nuget { u8"microsoft.windows.cppwinrt.2.0.240405.15" };
        struct shape
        {
            std::u8string last {};
            float width {};
            float scale {};
            // 줄어야 하는가. 비면 재기만 하고 툴팁이 줄어듦과 맞는지만 본다.
            std::optional<bool> elided {};
        };
        const std::vector<shape> shapes {
            { nuget, 960.0f, 1.0f, std::nullopt }
            , { nuget, 960.0f, 1.5f, std::nullopt }
            , { nuget + u8"-" + nuget + u8"-" + nuget, 960.0f, 1.0f, true }
            , { u8"short", 1280.0f, 1.0f, false }
        };
        for (const shape& value : shapes)
        {
            const deep_chain chain { chain_of(value.last) };
            const auto classes { plain_classes(*chain.result) };
            // chain_state는 30단계 사슬의 뒤로 자리(keys[27])를 쓰므로 두 단계 사슬에는 상태를 따로 짓는다.
            app_state state {};
            state.stage = app_stage::main;
            state.workspace_name = u8"root";
            state.workspace_path = u8"C:\\ws\\root";
            state.result = chain.result;
            state.classes = classes;
            state.rows = std::make_shared<const std::vector<artifact_row>>();
            state.zoom = chain.keys.back();
            state.zoom_info = { .bytes = 4096, .total_bytes = 4096, .has_folders = false };
            const auto tree { arrange_view(state, value.width, 600.0f, value.scale) };
            const luil::ui_element* const last { tree->find(luil::breadcrumb_segment_id(path_bar_owner, chain.keys.back())) };
            WSC_CHECK(last != nullptr && last->bounds().width > 0.0f);
            if (last == nullptr)
                continue;
            // luil 조각의 원하는 폭이다(글 + 안쪽 여백 6 양쪽, breadcrumb_element.cpp item_width).
            const luil::measure_context measure { .scale = value.scale };
            const float natural { measure.text_width(value.last, 12.0f) + 12.0f };
            const bool elided { last->bounds().width / value.scale + 0.5f < natural };
            std::printf("    %.0fx600 x%.1f: last %zu chars, %.1f of %.1f, elided %d, tooltip '%s'\n", value.width, value.scale, value.last.size()
                , last->bounds().width / value.scale, natural, elided, reinterpret_cast<const char*>(last->tooltip().c_str())
            );
            if (value.elided.has_value())
                WSC_CHECK(elided == *value.elided);
            WSC_CHECK(last->tooltip() == (elided ? value.last : std::u8string {}));
        }
    }

    WSC_TEST("navigation: a path longer than 260 characters keeps the root, the end and the legend at scale 1 and 1.5")
    {
        const deep_chain chain { make_deep_chain() };
        WSC_CHECK(chain.keys.back().size() > 260);
        const auto classes { plain_classes(*chain.result) };
        app_state state { chain_state(chain, classes) };
        for (const auto& [width, scale] : { std::pair { 1280.0f, 1.0f }, std::pair { 960.0f, 1.5f } })
        {
            const auto tree { arrange_view(state, width, 600.0f, scale) };
            const luil::ui_element* const root { tree->find({ kind_button, std::u8string { path_root_owner } }) };
            const luil::ui_element* const collapsed { tree->find(luil::breadcrumb_collapsed_id(path_bar_owner)) };
            const luil::ui_element* const last { tree->find(luil::breadcrumb_segment_id(path_bar_owner, chain.keys.back())) };
            const luil::ui_element* const chip { tree->find({ kind_mark, u8"legend-기타" }) };
            WSC_CHECK(root != nullptr && root->bounds().width > 20.0f * scale);
            WSC_CHECK(collapsed != nullptr && collapsed->visible() && collapsed->bounds().width > 0.0f);
            WSC_CHECK(last != nullptr && last->bounds().width > 0.0f);
            WSC_CHECK(chip != nullptr && chip->bounds().x + chip->bounds().width <= width * scale + 0.5f);
            // 넓은 창에서는 확대 요약이 막대보다 먼저 자리를 잡는다(막대가 접혀 생긴 빈자리에 요약이 사라지지 않는다).
            if (scale == 1.0f)
            {
                const luil::ui_element* const summary { tree->find({ kind_label, u8"navigation-zoom-summary" }) };
                WSC_CHECK(summary != nullptr && summary->visible() && summary->bounds().width > 0.0f);
                const luil::ui_element* const first_chip { tree->find({ kind_mark, u8"legend-확실" }) };
                if (summary != nullptr && first_chip != nullptr)
                    WSC_CHECK(summary->bounds().x + summary->bounds().width <= first_chip->bounds().x);
            }
            state.path_menu = path_menu_state { .kind = path_menu_kind::collapsed, .keys = { chain.keys[0], chain.keys[1] } };
            WSC_CHECK(build_path_menu(state, *tree, scale).has_value());
            state.path_menu.reset();
        }
        WSC_CHECK(evaluate_command(state, command_ids::up).enabled);
        WSC_CHECK(evaluate_command(state, command_ids::back).enabled);
    }

    WSC_TEST("navigation: a long workspace name leaves a full child menu button and the end of the path")
    {
        const deep_chain chain { make_deep_chain() };
        const auto classes { plain_classes(*chain.result) };
        app_state state { chain_state(chain, classes) };
        state.workspace_name = std::u8string(200, u8'W');
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            const auto tree { arrange_view(state, 960.0f, 600.0f, scale) };
            const auto* const arrow { tree->find({ kind_button, std::u8string { path_root_chevron_owner } }) };
            const auto* const last { tree->find(luil::breadcrumb_segment_id(path_bar_owner, chain.keys.back())) };
            WSC_CHECK(arrow != nullptr && arrow->visible() && arrow->bounds().width >= 16.0f * scale - 0.5f);
            WSC_CHECK(last != nullptr && last->visible() && last->bounds().width > 0.0f);
        }
    }

    WSC_TEST("navigation: 80 levels deep, the ... menu fits below its button with the nearest levels and one row for the rest")
    {
        const deep_chain chain { make_deep_chain(80) };
        const auto classes { plain_classes(*chain.result) };
        app_state state { chain_state(chain, classes) };
        state.zoom_info.total_bytes = 80 * 4096;
        // 접힌 조각은 루트 다음부터 끝 둘 앞까지다(막대가 그만큼 접힌다고 본다).
        const std::vector<std::u8string> folded { chain.keys.begin(), chain.keys.end() - 2 };
        for (const auto& [width, height, scale] : { std::tuple { 1280.0f, 800.0f, 1.0f }, std::tuple { 960.0f, 600.0f, 1.0f }, std::tuple { 960.0f, 600.0f, 1.5f }, std::tuple { 960.0f, 600.0f, 2.0f } })
        {
            const auto tree { arrange_view(state, width, height, scale) };
            const luil::ui_element* const anchor { tree->find(luil::breadcrumb_collapsed_id(path_bar_owner)) };
            WSC_CHECK(anchor != nullptr && anchor->visible());
            if (anchor == nullptr)
                continue;
            state.path_menu = path_menu_state { .kind = path_menu_kind::collapsed, .keys = folded };
            const std::optional<luil::ui_popup> popup { build_path_menu(state, *tree, scale) };
            state.path_menu.reset();
            WSC_CHECK(popup.has_value());
            if (popup.has_value() == false)
                continue;
            // 메뉴는 "…" 단추 아래에서 시작하고 창 아래 끝을 넘지 않는다 — host가 밀어 올려 단추와 제목 줄을 덮을 일이 없다.
            const float anchor_bottom { (anchor->bounds().y + anchor->bounds().height) / scale };
            WSC_CHECK(popup->y >= anchor_bottom - 0.01f);
            WSC_CHECK(popup->y + popup->height <= height + 0.01f);
            // 맨 위 한 줄이 묶은 위 단계이고, 나머지는 지금 자리에 가까운(깊은) 조각이 차례대로다.
            const luil::ui_element* const menu_root { popup->tree != nullptr ? popup->tree->root() : nullptr };
            WSC_CHECK(menu_root != nullptr);
            std::vector<std::u8string> shown {};
            const std::size_t rows { static_cast<std::size_t>(std::floor((popup->height - luil::menu_padding * 2.0f - luil::menu_separator_height) / luil::menu_row_height() + 0.01f)) };
            WSC_CHECK(rows >= 2 && rows < folded.size());
            const std::size_t hidden { folded.size() - (rows - 1) };
            WSC_CHECK(popup->tree->find({ luil::ui_element_kind::menu_item, path_collapsed_more_key(hidden) }) != nullptr);
            WSC_CHECK(popup->tree->find({ luil::ui_element_kind::menu_item, folded.back() }) != nullptr);
            WSC_CHECK(popup->tree->find({ luil::ui_element_kind::menu_item, folded[hidden] }) != nullptr);
            WSC_CHECK(popup->tree->find({ luil::ui_element_kind::menu_item, folded[hidden - 1] }) == nullptr);
        }
        WSC_CHECK(path_collapsed_more_count(path_collapsed_more_key(57)) == 57);
        WSC_CHECK(path_collapsed_more_count(u8"|more") == 0);
        WSC_CHECK(path_collapsed_more_count(u8"|more:x1") == 0);
    }

    WSC_TEST("navigation: the grouped row of the ... menu reopens it with the upper levels, and a level zooms there")
    {
        const nav_scratch folder { L"wsc-nav-deep80" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 960.0f, 600.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().result == nullptr)
        {
            driver.stop_workers();
            return;
        }
        std::vector<std::u8string> keys { u8"deep" };
        for (int level = 1; level <= 30; ++level)
            keys.push_back(keys.back() + u8"\\d" + two_digits_utf8(level));
        driver.handle(luil::app_message { navigate_intent { keys.back() } });
        driver.handle(luil::app_message { path_menu_intent { path_menu_state { .kind = path_menu_kind::collapsed, .keys = keys } } });
        WSC_CHECK(driver.state().path_menu.has_value());
        // "위 단계 N개…"를 고르면 그 N개로 메뉴가 다시 열린다(닫히지 않는다).
        driver.handle(luil::app_message { path_menu_select_intent { path_menu_kind::collapsed, {}, path_collapsed_more_key(10) } });
        WSC_CHECK(driver.state().path_menu.has_value());
        if (driver.state().path_menu.has_value())
        {
            WSC_CHECK(driver.state().path_menu->kind == path_menu_kind::collapsed);
            WSC_CHECK((driver.state().path_menu->keys == std::vector<std::u8string> { keys.begin(), keys.begin() + 10 }));
        }
        WSC_CHECK(has_popup(*driver.make_frame(), u8"path-menu"));
        // 조각을 고르면 그리로 가고 메뉴는 닫힌다.
        driver.handle(luil::app_message { path_menu_select_intent { path_menu_kind::collapsed, {}, keys[3] } });
        WSC_CHECK(driver.state().zoom == keys[3]);
        WSC_CHECK(driver.state().path_menu.has_value() == false);

        // 꺾쇠 메뉴(하위 폴더 25개)도 960×600에서는 단추 아래 남는 줄 수까지만 보이고 "N개 더…"가 나머지를 받는다.
        driver.handle(luil::app_message { navigate_intent { u8"big" } });
        driver.handle(luil::app_message { path_menu_intent { path_menu_state { .kind = path_menu_kind::children, .key = u8"big" } } });
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        const luil::ui_element* const chevron { frame->tree->find(luil::breadcrumb_chevron_id(path_bar_owner, u8"big")) };
        const auto popup { std::ranges::find_if(frame->popups, [](const luil::ui_popup& item) { return item.id == u8"path-menu"; }) };
        WSC_CHECK(chevron != nullptr && popup != frame->popups.end());
        if (chevron != nullptr && popup != frame->popups.end())
        {
            WSC_CHECK(popup->y >= chevron->bounds().y + chevron->bounds().height - 0.01f);
            WSC_CHECK(popup->y + popup->height <= 600.0f + 0.01f);
            const std::size_t room { static_cast<std::size_t>((popup->height - luil::menu_padding * 2.0f - luil::menu_separator_height) / luil::menu_row_height() + 0.01f) };
            WSC_CHECK(room < path_children_limit + 1);
            WSC_CHECK(popup->tree->find({ luil::ui_element_kind::menu_item, std::u8string { path_menu_more_key } }) != nullptr);
        }
        driver.stop_workers();
    }

    WSC_TEST("navigation: 960x600 with the widest sidebar at scale 1.5 still leaves the path bar its root")
    {
        const nav_scratch folder { L"wsc-nav-sidebar" };
        const std::filesystem::path root { folder.path() / L"many" };
        put(root / L"alpha" / L"CMakeLists.txt", "project(alpha)");
        put(root / L"alpha" / L"build" / L"x.bin", std::string(9000, 'a'));
        put(root / L"beta" / L"CMakeLists.txt", "project(beta)");
        put(root / L"beta" / L"src" / L"b.cpp", "int b;");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root, open_mode::folder_of_workspaces));
        if (driver.state().overview == nullptr)
        {
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { sidebar_resize_intent { 400.0f } });
        constexpr float scale { 1.5f };
        driver.handle(luil::app_message { metrics_intent { 960.0f * scale, 600.0f * scale, scale } });
        driver.handle(luil::app_message { navigate_intent { u8"alpha\\build" } });
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        const luil::ui_element* const crumb { frame->tree->find({ kind_button, std::u8string { path_root_owner } }) };
        const luil::ui_element* const back { frame->tree->find({ kind_button, u8"navigate-back" }) };
        const luil::ui_element* const chip { frame->tree->find({ kind_mark, u8"legend-기타" }) };
        WSC_CHECK(crumb != nullptr && crumb->bounds().width > 20.0f * scale);
        WSC_CHECK(back != nullptr && std::abs(back->bounds().width - 26.0f * scale) < 1.0f);
        WSC_CHECK(chip != nullptr && chip->bounds().x + chip->bounds().width <= 960.0f * scale + 0.5f);
        if (crumb != nullptr)
            WSC_CHECK(crumb->accessibility().name == u8"many");

        // 실제 판의 칩 글은 GB 단위라 칩이 더 넓다. 그래도 경로 막대에 루트와 끝 조각이 남는다.
        app_state wide { driver.state() };
        for (std::uint64_t& bytes : wide.totals.class_bytes)
            bytes = 14'900'000'000ULL;
        const auto tree { arrange_view(wide, 960.0f, 600.0f, scale) };
        const luil::ui_element* const wide_crumb { tree->find({ kind_button, std::u8string { path_root_owner } }) };
        const luil::ui_element* const wide_last { tree->find(luil::breadcrumb_segment_id(path_bar_owner, u8"alpha\\build")) };
        const luil::ui_element* const wide_chip { tree->find({ kind_mark, u8"legend-기타" }) };
        WSC_CHECK(wide_crumb != nullptr && wide_crumb->bounds().width > 20.0f * scale);
        WSC_CHECK(wide_last != nullptr && wide_last->bounds().width > 20.0f * scale);
        WSC_CHECK(wide_chip != nullptr && wide_chip->bounds().x + wide_chip->bounds().width <= 960.0f * scale + 0.5f);
        if (wide_crumb != nullptr && wide_last != nullptr)
            std::printf("    960x600 x1.5, GB chips: root %.0f px, last segment %.0f px\n", wide_crumb->bounds().width, wide_last->bounds().width);
        driver.stop_workers();
    }

    WSC_TEST("navigation: legend chips are switches with name and size, and the table keeps only highlighted rows")
    {
        const nav_scratch folder { L"wsc-nav-legend" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().rows == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const auto chip_info = [&driver](const std::u8string_view name)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const chip { frame->tree->find({ kind_mark, u8"legend-" + std::u8string { name } }) };
            return chip != nullptr ? chip->accessibility() : luil::access_info {};
        };
        const luil::access_info certain { chip_info(u8"확실") };
        WSC_CHECK(certain.role == luil::access_role::button);
        WSC_CHECK(certain.name == u8"확실 " + format_bytes(driver.state().totals.class_bytes[static_cast<std::size_t>(display_class::certain)]) + u8" 강조");
        WSC_CHECK(certain.checked == std::optional<bool> { false });
        // 기타는 크기를 싣지 않는다.
        WSC_CHECK(chip_info(u8"기타").name == u8"기타 강조");

        driver.handle(luil::app_message { legend_click_intent { display_class::candidate, false } });
        WSC_CHECK(chip_info(u8"후보").checked == std::optional<bool> { true });
        WSC_CHECK(chip_info(u8"확실").checked == std::optional<bool> { false });
        for (const luil::virtual_list_item& item : *driver.state().row_items)
        {
            const artifact_row* const row { find_row(*driver.state().rows, item.key) };
            WSC_CHECK(row != nullptr && row->kind == display_class::candidate);
        }
        // 다시 누르면 푼다.
        driver.handle(luil::app_message { legend_click_intent { display_class::candidate, false } });
        WSC_CHECK(driver.state().highlight == 0);
        WSC_CHECK(chip_info(u8"후보").checked == std::optional<bool> { false });
        driver.stop_workers();
    }

    WSC_TEST("navigation: Ctrl+click and middle click flip only the check, never the selection or the zoom")
    {
        const nav_scratch folder { L"wsc-nav-ctrl" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().rows == nullptr)
        {
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { select_node_intent { u8"src" } });
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(frame->tree);
        const luil::ui_element* const tile { frame->tree->find({ kind_tile, u8".vs" }) };
        const luil::ui_element* const git { frame->tree->find({ kind_tile, u8".git" }) };
        WSC_CHECK(tile != nullptr && git != nullptr);
        if (tile == nullptr || git == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::chrono::steady_clock::time_point start {};
        const bool before { driver.state().checked.contains(u8".vs") };

        // Ctrl+누르기: 체크만 뒤집는다.
        std::vector<luil::input_action> actions { click(controller, *tile, luil::pointer_button::left, true, start) };
        WSC_CHECK(find_intent<tile_check_intent>(actions) != nullptr && find_intent<tile_check_intent>(actions)->key == u8".vs");
        WSC_CHECK(find_intent<select_node_intent>(actions) == nullptr);
        deliver(driver, actions);
        WSC_CHECK(driver.state().checked.contains(u8".vs") != before);
        WSC_CHECK(driver.state().selected == u8"src");

        // 빠른 두 번째 Ctrl+누르기는 luil이 두 번 누르기로 보낸다. 확대가 아니라 다시 체크 뒤집기다.
        actions = click(controller, *tile, luil::pointer_button::left, true, start + 120ms);
        WSC_CHECK(find_intent<zoom_into_intent>(actions) == nullptr);
        WSC_CHECK_EQ(std::size_t { 1 }, count_intents<tile_check_intent>(actions));
        deliver(driver, actions);
        WSC_CHECK(driver.state().checked.contains(u8".vs") == before);
        WSC_CHECK(driver.state().zoom.empty());

        // 가운데 누르기도 같다.
        actions = click(controller, *tile, luil::pointer_button::middle, false, start + 2s);
        WSC_CHECK(find_intent<tile_check_intent>(actions) != nullptr);
        deliver(driver, actions);
        WSC_CHECK(driver.state().checked.contains(u8".vs") != before);
        WSC_CHECK(driver.state().selected == u8"src");

        // 보호(.git)는 체크할 수 없다.
        deliver(driver, click(controller, *git, luil::pointer_button::left, true, start + 4s));
        WSC_CHECK(driver.state().checked.contains(u8".git") == false);
        WSC_CHECK(driver.state().selected == u8"src");

        // 정리 후보 안쪽 칸은 따로 체크하는 단위가 아니다. Ctrl+누르기는 그것을 품은 후보(.vs)의 체크를 뒤집고, 안쪽 키는 체크에 들지 않는다.
        const luil::ui_element* const inner { frame->tree->find({ kind_tile, u8".vs\\Browse.VC.db" }) };
        WSC_CHECK(inner != nullptr);
        if (inner != nullptr)
        {
            const bool container_before { driver.state().checked.contains(u8".vs") };
            deliver(driver, click(controller, *inner, luil::pointer_button::left, true, start + 5s));
            WSC_CHECK(driver.state().checked.contains(u8".vs") != container_before);
            WSC_CHECK(driver.state().checked.contains(u8".vs\\Browse.VC.db") == false);
            WSC_CHECK(driver.state().selected == u8"src");
            deliver(driver, click(controller, *inner, luil::pointer_button::middle, false, start + 5500ms));
            WSC_CHECK(driver.state().checked.contains(u8".vs") == container_before);
        }

        // 보통 누르기는 고른다.
        deliver(driver, click(controller, *tile, luil::pointer_button::left, false, start + 6s));
        WSC_CHECK(driver.state().selected == u8".vs");
        driver.stop_workers();
    }

    WSC_TEST("navigation: 마우스 뒤로·앞으로 단추는 제목 막대 아래 어디서 눌러도 확대 기록만 옮긴다")
    {
        const nav_scratch folder { L"wsc-nav-side" };
        const std::filesystem::path root { folder.path() / L"many" };
        put(root / L"alpha" / L"CMakeLists.txt", "project(alpha)");
        put(root / L"alpha" / L"build" / L"CMakeCache.txt", "# cache");
        put(root / L"alpha" / L"build" / L"x.bin", std::string(9000, 'a'));
        put(root / L"alpha" / L".vs" / L"Browse.VC.db", std::string(7000, 'v'));
        put(root / L"beta" / L"CMakeLists.txt", "project(beta)");
        put(root / L"beta" / L"src" / L"b.cpp", std::string(5000, 'b'));
        // 깨진 설정 파일이다. 정보 막대(설정 경고)까지 서서 그 위에서 누르는 자리도 지나간다.
        put(folder.path() / L"settings.json", "{ broken");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        constexpr float width { 1280.0f };
        constexpr float height { 800.0f };
        constexpr float title_bar { 36.0f };
        driver.handle(luil::app_message { metrics_intent { width, height, 1.0f } });
        WSC_CHECK(open_and_wait(driver, root, open_mode::folder_of_workspaces));
        if (driver.state().overview == nullptr || driver.state().row_items == nullptr)
        {
            WSC_CHECK(false);
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { navigate_intent { u8"alpha" } });
        driver.handle(luil::app_message { select_node_intent { u8"alpha\\.vs" } });
        driver.handle(luil::app_message { tile_check_intent { u8"alpha\\.vs" } });
        const std::set<std::u8string> checked { driver.state().checked };
        WSC_CHECK(driver.state().zoom == u8"alpha" && driver.state().selected == u8"alpha\\.vs" && checked.contains(u8"alpha\\.vs"));
        WSC_CHECK(driver.state().toasts.empty());

        std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(frame->tree);
        WSC_CHECK(frame->tree->find({ luil::ui_element_kind::info_bar_action, u8"notice-" + std::u8string { settings_notice_key } }) != nullptr);

        // 제목 막대 바로 아래부터 창 끝까지 훑는다. 메뉴 막대 줄, 정보 막대, 목록 행, 크기 지도 칸, 입력 칸, 꺼진 단추, 사이의 빈틈이
        // 모두 지나간다. 어디서든 나오는 것은 그 명령 하나다.
        std::size_t spots { 0 };
        std::size_t missed { 0 };
        for (float y { title_bar + 3.0f }; y < height; y += 11.0f)
        {
            for (float x { 2.0f }; x < width; x += 23.0f)
            {
                ++spots;
                if (only_command(side_click(controller, luil::pointer_button::back, x, y), command_ids::back) == false
                    || only_command(side_click(controller, luil::pointer_button::forward, x, y), command_ids::forward) == false)
                {
                    ++missed;
                    if (missed <= 5)
                        std::printf("    no side click at (%.0f, %.0f)\n", x, y);
                }
            }
        }
        std::printf("    side clicks: %zu spots, %zu missed\n", spots, missed);
        WSC_CHECK_EQ(std::size_t { 0 }, missed);

        // 검색 칸에 초점을 두고, 종류가 다른 자리마다 뒤로 갔다가 앞으로 온다. 확대 자리만 바뀐다.
        const luil::ui_element* const search { frame->tree->find({ kind_search_input, std::u8string { search_input_owner } }) };
        WSC_CHECK(search != nullptr);
        if (search != nullptr)
            static_cast<void>(click(controller, *search, luil::pointer_button::left, false, {}));
        const luil::ui_element_id focused { controller.snapshot().focused };
        WSC_CHECK(focused == luil::ui_element_id(kind_search_input, std::u8string { search_input_owner }));
        struct side_spot
        {
            const char* name;
            luil::ui_element_id id;
            bool enabled;
        };
        const std::vector<side_spot> places {
            { "treemap tile", { kind_tile, u8"alpha\\build" }, true }
            , { "table row", luil::virtual_list_row_id(u8"artifacts", u8"alpha\\build"), true }
            , { "sidebar row", luil::virtual_list_row_id(std::u8string { sidebar_list_owner }, u8"beta"), true }
            , { "search box", { kind_search_input, std::u8string { search_input_owner } }, true }
            , { "disabled forward button", { kind_button, u8"navigate-forward" }, false }
            , { "tool button", { kind_button, u8"tool-settings" }, true }
            , { "notice button", { luil::ui_element_kind::info_bar_action, u8"notice-" + std::u8string { settings_notice_key } }, true }
        };
        for (const side_spot& place : places)
        {
            frame = driver.make_frame();
            controller.set_tree(frame->tree);
            const luil::ui_element* const element { frame->tree->find(place.id) };
            WSC_CHECK(element != nullptr && element->enabled() == place.enabled);
            if (element == nullptr)
            {
                std::printf("    missing: %s\n", place.name);
                continue;
            }
            const luil::rect_f box { element->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + std::min(6.0f, box.height / 2.0f) };
            deliver(driver, side_click(controller, luil::pointer_button::back, x, y));
            const bool went_back { driver.state().zoom.empty() };
            WSC_CHECK(went_back);
            frame = driver.make_frame();
            controller.set_tree(frame->tree);
            deliver(driver, side_click(controller, luil::pointer_button::forward, x, y));
            const bool went_forward { driver.state().zoom == u8"alpha" };
            WSC_CHECK(went_forward);
            const bool kept { driver.state().selected == u8"alpha\\.vs" && driver.state().checked == checked && controller.snapshot().focused == focused };
            WSC_CHECK(kept);
            if (went_back == false || went_forward == false || kept == false)
                std::printf("    at %s\n", place.name);
        }
        driver.stop_workers();
    }

    WSC_TEST("navigation: 마우스 뒤로 단추는 제목 막대·알림·대화상자 위에서 듣지 않고, 끌었거나 갈 곳이 없으면 아무 일도 없다")
    {
        const nav_scratch folder { L"wsc-nav-side-off" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        constexpr float width { 1280.0f };
        constexpr float height { 800.0f };
        driver.handle(luil::app_message { metrics_intent { width, height, 1.0f } });
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };

        // 시작 화면: 메뉴 막대 줄은 명령을 내지만 확대할 것이 없어 driver가 받지 않는다.
        std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        controller.set_tree(frame->tree);
        const std::vector<luil::input_action> at_welcome { side_click(controller, luil::pointer_button::back, width / 2.0f, 50.0f) };
        WSC_CHECK(only_command(at_welcome, command_ids::back));
        deliver(driver, at_welcome);
        WSC_CHECK(driver.state().stage == app_stage::welcome && driver.state().toasts.empty());

        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().rows == nullptr)
        {
            WSC_CHECK(false);
            driver.stop_workers();
            return;
        }
        // 기록이 없다: 명령은 나와도 꺼져 있어 자리가 그대로고, 까닭을 알림으로 띄우지도 않는다(Alt+←와 같다).
        frame = driver.make_frame();
        controller.set_tree(frame->tree);
        const luil::ui_element* const map { frame->tree->find({ kind_treemap, u8"treemap" }) };
        WSC_CHECK(map != nullptr);
        if (map == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const float x { map->bounds().x + map->bounds().width / 2.0f };
        const float y { map->bounds().y + map->bounds().height / 2.0f };
        const std::vector<luil::input_action> nowhere { side_click(controller, luil::pointer_button::back, x, y) };
        WSC_CHECK(only_command(nowhere, command_ids::back));
        deliver(driver, nowhere);
        WSC_CHECK(driver.state().zoom.empty() && driver.state().zoom_forward.empty() && driver.state().toasts.empty());

        driver.handle(luil::app_message { navigate_intent { u8"big" } });
        WSC_CHECK(driver.state().zoom == u8"big");
        frame = driver.make_frame();
        controller.set_tree(frame->tree);
        WSC_CHECK(only_command(side_click(controller, luil::pointer_button::back, x, y), command_ids::back));
        // 제목 막대다. 창 틀이라 보통은 이벤트도 오지 않고, 와도 받을 것이 없다.
        WSC_CHECK(side_click(controller, luil::pointer_button::back, width / 2.0f, 18.0f).empty());

        // 누른 채 끌었다가 제자리로 돌아와 떼면 누르기가 아니다.
        const std::chrono::steady_clock::time_point start {};
        WSC_CHECK(controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::back, start }).empty());
        static_cast<void>(controller.process(luil::pointer_moved_event { x + 60.0f, y + 40.0f, start + 10ms }));
        static_cast<void>(controller.process(luil::pointer_moved_event { x, y, start + 20ms }));
        WSC_CHECK(find_intent<run_command_intent>(controller.process(luil::pointer_released_event { x, y, luil::pointer_button::back, start + 30ms })) == nullptr);

        // 알림 위다. 누름은 알림이 갖는다.
        driver.handle(luil::app_message { drop_folder_intent { to_utf8((workspace / L"src" / L"main.cpp").native()) } });
        WSC_CHECK_EQ(std::size_t { 1 }, driver.state().toasts.size());
        frame = driver.make_frame();
        controller.set_tree(frame->tree);
        const luil::ui_element* const toast { driver.state().toasts.empty() ? nullptr : frame->tree->find({ luil::ui_element_kind::toast, u8"toast-" + number_utf8(static_cast<int>(driver.state().toasts.front().id)) }) };
        WSC_CHECK(toast != nullptr);
        if (toast != nullptr)
        {
            const luil::rect_f box { toast->bounds() };
            WSC_CHECK(side_click(controller, luil::pointer_button::back, box.x + box.width / 2.0f, box.y + box.height / 2.0f).empty());
        }

        // 대화상자가 떠 있다: 덮개 위도 대화상자 안도 듣지 않는다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::settings } } });
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        frame = driver.make_frame();
        controller.set_tree(frame->tree);
        std::size_t heard { 0 };
        for (float row { 3.0f }; row < height; row += 29.0f)
        {
            for (float column { 2.0f }; column < width; column += 41.0f)
                heard += side_click(controller, luil::pointer_button::back, column, row).empty() ? 0 : 1;
        }
        WSC_CHECK_EQ(std::size_t { 0 }, heard);
        WSC_CHECK(driver.state().zoom == u8"big");
        driver.stop_workers();
    }

    WSC_TEST("navigation: 떠 있는 여러 줄 툴팁 상자 안에서도 마우스 뒤로·앞으로 단추가 확대 기록을 옮긴다")
    {
        const nav_scratch folder { L"wsc-nav-side-tip" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.drive_reader = [](const std::wstring&)
        {
            return std::optional<drive_space> { drive_space { .label = L"S:", .total_bytes = 1000, .free_bytes = 400 } };
        };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.drive.has_value(); }));
        driver.handle(luil::app_message { navigate_intent { u8"big" } });
        WSC_CHECK(driver.state().zoom == u8"big");

        cleaner_policy policy {};
        std::shared_ptr<const luil::ui_frame> frame {};
        // 요소에 머물러 여러 줄 툴팁을 띄우고, 포인터를 그 상자 안으로 옮겨 옆 단추를 눌렀다 뗀 결과다.
        //  - 상자는 멈춘 포인터의 오른쪽 아래에 선다. 크기 지도에서 칸을 훑다 보면 포인터가 쉽게 상자 안에 든다.
        const auto through_tooltip = [&](const luil::ui_element_id& id, const luil::pointer_button button)
        {
            if (id.kind == kind_tile)
                driver.handle(luil::app_message { tile_tooltip_intent { id.owner, true } });
            frame = driver.make_frame();
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            const luil::ui_element* const element { frame->tree->find(id) };
            WSC_CHECK(element != nullptr && element->tooltip_content() != nullptr);
            if (element == nullptr || element->tooltip_content() == nullptr)
                return std::vector<luil::input_action> {};
            const float x { element->bounds().x + 12.0f };
            const float y { element->bounds().y + 6.0f };
            const std::chrono::steady_clock::time_point start {};
            static_cast<void>(controller.process(luil::pointer_moved_event { x, y, start }));
            static_cast<void>(controller.process(luil::pointer_moved_event { x, y, start + 2s }));
            WSC_CHECK(controller.snapshot().tooltip.has_value());
            const std::optional<luil::tooltip_placement> placement { frame->tree->place_tooltip(id, 1.0f, controller.snapshot().hover_point) };
            WSC_CHECK(placement.has_value());
            if (placement.has_value() == false)
                return std::vector<luil::input_action> {};
            const float inside_x { placement->content.x + placement->content.width / 2.0f };
            const float inside_y { placement->content.y + placement->content.height / 2.0f };
            static_cast<void>(controller.process(luil::pointer_moved_event { inside_x, inside_y, start + 2100ms }));
            WSC_CHECK(controller.snapshot().tooltip.has_value());
            return side_click(controller, button, inside_x, inside_y);
        };

        std::vector<luil::input_action> actions { through_tooltip({ kind_tile, u8"big\\sub24" }, luil::pointer_button::back) };
        WSC_CHECK(only_command(actions, command_ids::back));
        deliver(driver, actions);
        WSC_CHECK(driver.state().zoom.empty());
        actions = through_tooltip({ kind_tile, u8"big" }, luil::pointer_button::forward);
        WSC_CHECK(only_command(actions, command_ids::forward));
        deliver(driver, actions);
        WSC_CHECK(driver.state().zoom == u8"big");

        // 요약 막대의 드라이브 게이지도 같은 상자를 띄운다.
        actions = through_tooltip({ kind_mark, u8"summary-drive" }, luil::pointer_button::back);
        WSC_CHECK(only_command(actions, command_ids::back));
        deliver(driver, actions);
        WSC_CHECK(driver.state().zoom.empty());
        actions = through_tooltip({ kind_mark, u8"summary-drive" }, luil::pointer_button::forward);
        WSC_CHECK(only_command(actions, command_ids::forward));
        deliver(driver, actions);
        WSC_CHECK(driver.state().zoom == u8"big");
        driver.stop_workers();
    }

    WSC_TEST("navigation: an inner tile of an artifact selects that folder, picks its candidate row, and checks only the candidate")
    {
        const nav_scratch folder { L"wsc-nav-inner" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        // .vs(후보) › v17 › ipch › AutoPCH › big.ipch — 산출물 안이 여러 단계다.
        put(workspace / L".vs" / L"v17" / L"ipch" / L"AutoPCH" / L"big.ipch", std::string(120000, 'i'));
        put(workspace / L".vs" / L"v17" / L"ipch" / L"other.ipch", std::string(50000, 'o'));
        put(workspace / L".vs" / L"Browse.VC.db", std::string(60000, 'v'));
        put(workspace / L"src" / L"main.cpp", std::string(30000, 's'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().rows == nullptr || find_row(driver.state(), u8".vs") == nullptr)
        {
            WSC_CHECK(false);
            driver.stop_workers();
            return;
        }
        const std::u8string inner_key { u8".vs\\v17\\ipch" };
        // 개관에서 산출물 안이 여러 단계 그려진다(.vs › v17 › ipch › AutoPCH).
        std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame->tree->find({ kind_tile, u8".vs\\v17" }) != nullptr);
        WSC_CHECK(frame->tree->find({ kind_tile, inner_key }) != nullptr);
        WSC_CHECK(frame->tree->find({ kind_tile, u8".vs\\v17\\ipch\\AutoPCH" }) != nullptr);
        if (const luil::ui_element* const tile { frame->tree->find({ kind_tile, inner_key }) }; tile != nullptr)
        {
            // 품은 후보(.vs)가 체크돼 있으면 안쪽 칸도 그것을 말한다.
            const std::u8string tail { driver.state().checked.contains(u8".vs") ? u8", 후보 체크됨" : u8"" };
            WSC_CHECK(tile->accessibility().name == u8"ipch " + format_bytes(node_bytes(*driver.state().result, inner_key)) + u8", 정리 후보 안쪽, .vs에 포함" + tail);
        }

        // 누르기: 그 안쪽 폴더를 고르고, 표는 그것을 품은 후보 행을 고른다.
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(frame->tree);
        const std::chrono::steady_clock::time_point start {};
        if (const luil::ui_element* const tile { frame->tree->find({ kind_tile, inner_key }) }; tile != nullptr)
            deliver(driver, click(controller, *tile, luil::pointer_button::left, false, start));
        WSC_CHECK(driver.state().selected == inner_key);
        WSC_CHECK(driver.state().table_selection.keys == std::vector<std::u8string> { u8".vs" });
        WSC_CHECK(driver.state().table_selection.cursor == u8".vs");

        // 상세 카드: 이름·경로·크기·파일 수, "정리 후보 .vs 안" 줄, 후보의 체크 상자(".vs 체크"), [후보 고르기].
        frame = driver.make_frame();
        const luil::ui_element* const check { frame->tree->find({ luil::ui_element_kind::check, u8"detail-check" }) };
        WSC_CHECK(check != nullptr && check->accessibility().name == u8".vs 체크");
        const luil::ui_element* const line { frame->tree->find({ kind_label, u8"detail-inner-text" }) };
        WSC_CHECK(line != nullptr && line->accessibility().name == u8"정리 후보 .vs 안 — 후보와 함께 정리됩니다");
        WSC_CHECK(frame->tree->find({ kind_label, u8"detail-name" }) != nullptr && frame->tree->find({ kind_label, u8"detail-name" })->accessibility().name == u8"ipch");
        WSC_CHECK(frame->tree->find({ kind_label, u8"detail-files-value" }) != nullptr && frame->tree->find({ kind_label, u8"detail-files-value" })->accessibility().name == u8"2개");
        WSC_CHECK(frame->tree->find({ kind_button, u8"detail-pick-candidate" }) != nullptr);
        WSC_CHECK(frame->tree->find({ kind_button, u8"detail-mark-artifact" }) == nullptr);

        // Space(선택한 항목 체크)는 품은 후보의 체크를 뒤집는다. 안쪽 키는 체크에 들지 않는다.
        const bool before { driver.state().checked.contains(u8".vs") };
        const command_status status { evaluate_command(driver.state(), command_ids::check_selected) };
        WSC_CHECK(status.enabled);
        WSC_CHECK(status.label == (before ? u8"후보 .vs 체크 해제" : u8"후보 .vs 체크"));
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::check_selected } } });
        WSC_CHECK(driver.state().checked.contains(u8".vs") != before);
        WSC_CHECK(driver.state().checked.contains(inner_key) == false);
        WSC_CHECK(driver.state().selected == inner_key);
        // 카드의 체크 상자도 같은 길이다.
        frame = driver.make_frame();
        controller.set_tree(frame->tree);
        if (const luil::ui_element* const box { frame->tree->find({ luil::ui_element_kind::check, u8"detail-check" }) }; box != nullptr)
        {
            WSC_CHECK(box->accessibility().checked == std::optional<bool> { before == false });
            deliver(driver, click(controller, *box, luil::pointer_button::left, false, start + 2s));
        }
        WSC_CHECK(driver.state().checked.contains(u8".vs") == before);

        // Ctrl+누르기: 선택은 그대로, 후보 체크만 뒤집는다.
        frame = driver.make_frame();
        controller.set_tree(frame->tree);
        if (const luil::ui_element* const tile { frame->tree->find({ kind_tile, u8".vs\\v17\\ipch\\AutoPCH" }) }; tile != nullptr)
            deliver(driver, click(controller, *tile, luil::pointer_button::left, true, start + 4s));
        WSC_CHECK(driver.state().checked.contains(u8".vs") != before);
        WSC_CHECK(driver.state().selected == inner_key);

        // 두 번 누르기: 그 안쪽 폴더로 확대한다(깊이 제한 없음).
        frame = driver.make_frame();
        controller.set_tree(frame->tree);
        if (const luil::ui_element* const tile { frame->tree->find({ kind_tile, inner_key }) }; tile != nullptr)
        {
            static_cast<void>(click(controller, *tile, luil::pointer_button::left, false, start + 6s));
            deliver(driver, click(controller, *tile, luil::pointer_button::left, false, start + 6s + 150ms));
        }
        WSC_CHECK(driver.state().zoom == inner_key);
        // 확대한 안에서도 더 깊은 안쪽 폴더가 들어갈 수 있는 칸이다.
        driver.handle(luil::app_message { zoom_into_intent { u8".vs\\v17\\ipch\\AutoPCH" } });
        WSC_CHECK(driver.state().zoom == u8".vs\\v17\\ipch\\AutoPCH");

        // [후보 고르기]는 후보 행으로 옮긴다.
        driver.handle(luil::app_message { select_node_intent { u8".vs" } });
        WSC_CHECK(driver.state().selected == u8".vs");
        WSC_CHECK(driver.state().table_selection.keys == std::vector<std::u8string> { u8".vs" });

        // 배율 1.5에서도 카드의 체크 상자와 [후보 고르기]가 카드 안에 든다.
        driver.handle(luil::app_message { navigate_intent { u8"" } });
        driver.handle(luil::app_message { select_node_intent { inner_key } });
        driver.handle(luil::app_message { metrics_intent { 1280.0f * 1.5f, 800.0f * 1.5f, 1.5f } });
        frame = driver.make_frame();
        const luil::ui_element* const scaled_check { frame->tree->find({ luil::ui_element_kind::check, u8"detail-check" }) };
        const luil::ui_element* const scaled_pick { frame->tree->find({ kind_button, u8"detail-pick-candidate" }) };
        const luil::ui_element* const scaled_zoom { frame->tree->find({ kind_button, u8"detail-zoom" }) };
        WSC_CHECK(scaled_check != nullptr && scaled_pick != nullptr && scaled_zoom != nullptr);
        if (scaled_check != nullptr && scaled_pick != nullptr && scaled_zoom != nullptr)
        {
            WSC_CHECK(scaled_check->bounds().x + scaled_check->bounds().width <= 1280.0f * 1.5f + 0.5f);
            WSC_CHECK(scaled_pick->bounds().width > 0.0f);
            WSC_CHECK(scaled_pick->bounds().x + scaled_pick->bounds().width <= scaled_zoom->bounds().x);
        }
        driver.stop_workers();
    }

    WSC_TEST("navigation: small tiles fold into +N under the 1,500 tile cap, and Ctrl+click on +N sends no check")
    {
        // 폴더 하나 아래 파일 3,000개: 작은 칸이 "+N"으로 묶이고 칸 수는 1,500을 넘지 않는다.
        auto result { std::make_shared<scan_result>() };
        add_node(*result, no_node, u8"root", true);
        const node_index dir { add_node(*result, 0, u8"dir", true) };
        for (int index = 0; index < 3000; ++index)
            add_node(*result, dir, u8"f" + number_utf8(index), false, index < 10 ? 50'000'000ULL : 4096ULL);
        finish_tree(*result);
        const auto classes { plain_classes(*result) };
        app_state state {};
        state.stage = app_stage::main;
        state.workspace_name = u8"root";
        state.result = result;
        state.classes = classes;
        state.rows = std::make_shared<const std::vector<artifact_row>>();
        const luil::size_f area { treemap_area_size(state, 1280.0f, 800.0f, 1.0f) };
        const auto model { build_treemap_model(*result, *classes, u8"", area.width, area.height) };
        WSC_CHECK(model->cells.size() <= 1500);
        const auto other { std::ranges::find_if(model->cells, [](const treemap_cell& cell) { return cell.tile.is_other; }) };
        WSC_CHECK(other != model->cells.end());
        if (other == model->cells.end())
            return;
        WSC_CHECK(other->name.starts_with(u8"+"));
        const auto tree { std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(build_workspace_view(state, 1280.0f, 800.0f, 1.0f, model), { 0.0f, 0.0f, 1280.0f, 800.0f }, 1.0f)) };
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(tree);
        const luil::ui_element* const tile { tree->find({ kind_tile, other->owner }) };
        WSC_CHECK(tile != nullptr);
        if (tile == nullptr)
            return;
        const std::vector<luil::input_action> actions { click(controller, *tile, luil::pointer_button::left, true, {}) };
        WSC_CHECK(find_intent<tile_check_intent>(actions) == nullptr);
        WSC_CHECK(find_intent<select_node_intent>(actions) == nullptr);
        const std::vector<luil::input_action> middle { click(controller, *tile, luil::pointer_button::middle, false, std::chrono::steady_clock::time_point {} + 2s) };
        WSC_CHECK(find_intent<tile_check_intent>(middle) == nullptr);

        // 키보드 초점 테는 고른 칸에 두른다. 고른 칸이 없으면 크기 지도 전체다.
        const luil::ui_element* const map { tree->find({ kind_treemap, u8"treemap" }) };
        WSC_CHECK(map != nullptr && map->focus_ring_bounds().has_value() == false);
        state.selected = u8"dir\\f0";
        const auto selected_tree { std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(build_workspace_view(state, 1280.0f, 800.0f, 1.0f, model), { 0.0f, 0.0f, 1280.0f, 800.0f }, 1.0f)) };
        const luil::ui_element* const selected_map { selected_tree->find({ kind_treemap, u8"treemap" }) };
        const luil::ui_element* const selected_tile { selected_tree->find({ kind_tile, u8"dir\\f0" }) };
        WSC_CHECK(selected_map != nullptr && selected_tile != nullptr);
        if (selected_map != nullptr && selected_tile != nullptr)
        {
            const std::optional<luil::rect_f> ring { selected_map->focus_ring_bounds() };
            WSC_CHECK(ring.has_value() && ring->x == selected_tile->bounds().x && ring->width == selected_tile->bounds().width);
        }
    }

    WSC_TEST("navigation: the wheel over the map moves one zoom step per notch")
    {
        const nav_scratch folder { L"wsc-nav-wheel" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().rows == nullptr)
        {
            driver.stop_workers();
            return;
        }
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        // 그 칸이 이번 frame에 없으면 크기 지도 가운데에 굴린다.
        const auto wheel_at = [&driver, &controller](const std::u8string_view owner, const float delta) -> std::vector<luil::input_action>
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            controller.set_tree(frame->tree);
            const luil::ui_element* target { frame->tree->find({ kind_tile, std::u8string { owner } }) };
            if (target == nullptr)
                target = frame->tree->find({ kind_treemap, u8"treemap" });
            if (target == nullptr)
                return {};
            luil::mouse_wheel_event event {};
            event.x = target->bounds().x + target->bounds().width / 2.0f;
            event.y = target->bounds().y + target->bounds().height / 2.0f;
            event.delta = delta;
            return controller.process(event);
        };

        // 반 칸은 쌓기만 하고, 한 칸이 차면 한 단계다.
        WSC_CHECK(find_intent<treemap_wheel_intent>(wheel_at(u8"big\\sub24", 60.0f)) == nullptr);
        std::vector<luil::input_action> actions { wheel_at(u8"big\\sub24", 60.0f) };
        WSC_CHECK(find_intent<treemap_wheel_intent>(actions) != nullptr && find_intent<treemap_wheel_intent>(actions)->up);
        deliver(driver, actions);
        WSC_CHECK(driver.state().zoom == u8"big");
        // 한 번에 세 칸이 와도 한 단계다.
        actions = wheel_at(u8"big\\sub24", 360.0f);
        WSC_CHECK_EQ(std::size_t { 1 }, count_intents<treemap_wheel_intent>(actions));
        deliver(driver, actions);
        WSC_CHECK(driver.state().zoom == u8"big\\sub24");
        // 더 들어갈 폴더가 없으면 그대로다.
        deliver(driver, wheel_at(u8"big\\sub24\\data.bin", 120.0f));
        WSC_CHECK(driver.state().zoom == u8"big\\sub24");
        // 방향이 바뀌면 쌓인 양을 버린다.
        WSC_CHECK(find_intent<treemap_wheel_intent>(wheel_at(u8"big\\sub24\\data.bin", 60.0f)) == nullptr);
        WSC_CHECK(find_intent<treemap_wheel_intent>(wheel_at(u8"big\\sub24\\data.bin", -60.0f)) == nullptr);
        actions = wheel_at(u8"big\\sub24\\data.bin", -60.0f);
        WSC_CHECK(find_intent<treemap_wheel_intent>(actions) != nullptr && find_intent<treemap_wheel_intent>(actions)->up == false);
        deliver(driver, actions);
        WSC_CHECK(driver.state().zoom == u8"big");
        // "+N" 칸은 그 부모 쪽으로 한 단계다. 맨 위에서 아래로 굴리면 아무 일도 없다.
        driver.handle(luil::app_message { navigate_intent {} });
        driver.handle(luil::app_message { treemap_wheel_intent { u8"big|+", true } });
        WSC_CHECK(driver.state().zoom == u8"big");
        driver.handle(luil::app_message { treemap_wheel_intent { {}, false } });
        WSC_CHECK(driver.state().zoom.empty());
        driver.handle(luil::app_message { treemap_wheel_intent { {}, false } });
        WSC_CHECK(driver.state().zoom.empty());
        driver.stop_workers();
    }

    WSC_TEST("navigation: the panel split stays within 320 to 640 and a double click restores 420")
    {
        WSC_CHECK_EQ(640.0f, clamp_panel_width(2000.0f, 3000.0f));
        WSC_CHECK_EQ(320.0f, clamp_panel_width(10.0f, 3000.0f));
        WSC_CHECK_EQ(420.0f, default_panel_width);

        const nav_scratch folder { L"wsc-nav-split" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_navigation_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().rows == nullptr)
        {
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { panel_resize_intent { 5000.0f } });
        driver.handle(luil::app_message { panel_resize_finished_intent {} });
        WSC_CHECK_EQ(640.0f, driver.state().settings.panel_width);
        // 끌기 뒤 한 번 누르기는 두 번 누르기가 아니다.
        driver.handle(luil::app_message { panel_resize_finished_intent {} });
        WSC_CHECK_EQ(640.0f, driver.state().settings.panel_width);
        // 앞의 한 번 누르기와 이어지지 않게 시간을 둔다.
        std::this_thread::sleep_for(600ms);

        // 실제 손잡이를 두 번 누른다(움직이지 않은 누름·뗌 둘).
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        const luil::ui_element* const handle { frame->tree->find({ kind_layout, u8"panel-split" }) };
        WSC_CHECK(handle != nullptr);
        if (handle != nullptr)
        {
            WSC_CHECK(handle->tooltip() == u8"끌어서 패널 폭 조절 · 두 번 눌러 처음 폭으로");
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            // 실제 두 번 누르기는 1px쯤 흔들린다. 누름 → 1px 이동 → 뗌을 두 번 한다.
            const auto press_with_wobble = [&controller, handle](const std::chrono::steady_clock::time_point at, const float wobble)
            {
                const float x { handle->bounds().x + handle->bounds().width / 2.0f };
                const float y { handle->bounds().y + handle->bounds().height / 2.0f };
                std::vector<luil::input_action> actions { controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, at }) };
                luil::pointer_moved_event moved {};
                moved.x = x + wobble;
                moved.y = y;
                moved.time = at + 10ms;
                const std::vector<luil::input_action> move { controller.process(moved) };
                actions.insert(actions.end(), move.begin(), move.end());
                const std::vector<luil::input_action> up { controller.process(luil::pointer_released_event { x + wobble, y, luil::pointer_button::left, at + 30ms }) };
                actions.insert(actions.end(), up.begin(), up.end());
                return actions;
            };
            std::size_t finishes { 0 };
            std::size_t resizes { 0 };
            const std::chrono::steady_clock::time_point start {};
            for (int press = 0; press < 2; ++press)
            {
                const std::vector<luil::input_action> actions { press_with_wobble(start + std::chrono::milliseconds { press * 150 }, press == 0 ? 1.0f : -1.0f) };
                finishes += count_intents<panel_resize_finished_intent>(actions);
                resizes += count_intents<panel_resize_intent>(actions);
                deliver(driver, actions);
            }
            WSC_CHECK_EQ(std::size_t { 2 }, finishes);
            WSC_CHECK(resizes > 0);
            WSC_CHECK_EQ(420.0f, driver.state().settings.panel_width);
        }
        // 끌기(10px) 뒤의 누르기는 두 번 누르기가 아니다.
        std::this_thread::sleep_for(600ms);
        driver.handle(luil::app_message { panel_resize_intent { 10.0f } });
        driver.handle(luil::app_message { panel_resize_finished_intent {} });
        driver.handle(luil::app_message { panel_resize_finished_intent {} });
        WSC_CHECK_EQ(430.0f, driver.state().settings.panel_width);
        driver.stop_workers();
    }

    WSC_TEST("navigation: tooltip second line is grade and cost, and a worktree boundary says so")
    {
        using namespace classifier_test;
        tree_builder tree { L"C:\\ws\\luil" };
        tree.set_flags(0, node_flag::has_cmake_lists);
        tree.directory(0, u8".git");
        const node_index build { tree.directory(0, u8"build") };
        const node_index video { tree.directory(build, u8"video-vs", cmake_tree_flags) };
        tree.file(video, u8"x.obj", 400000);
        const node_index worktree { tree.directory(build, u8"wt-mac", node_flag::has_cmake_lists) };
        tree.file(worktree, u8".git", 60);
        tree.file(worktree, u8"main.cpp", 300000);
        const scan_result result { tree.build() };
        fake_files files {};
        files.add(L"C:\\ws\\luil\\build\\wt-mac\\.git", "gitdir: C:/ws/luil/.git/worktrees/wt-mac\n");
        files.add(L"C:\\ws\\luil\\build\\video-vs\\CMakeCache.txt", make_cache("C:/ws/luil", "C:/ws/luil/build/video-vs"));
        const classification classes { classify(result, {}, files.reader()) };
        const auto model { build_treemap_model(result, classes, u8"build", 1200.0f, 800.0f) };
        const auto cell_of = [&model](const std::u8string_view key) -> const treemap_cell*
        {
            const auto found { model->by_owner.find(std::u8string { key }) };
            return found == model->by_owner.end() ? nullptr : &model->cells[found->second];
        };
        const treemap_cell* const boundary { cell_of(u8"build\\wt-mac") };
        WSC_CHECK(boundary != nullptr && boundary->detail == u8"worktree 경계");
        const treemap_cell* const certain { cell_of(u8"build\\video-vs") };
        WSC_CHECK(certain != nullptr);
        if (certain != nullptr)
        {
            WSC_CHECK(certain->tooltip_class.starts_with(u8"확실(C) · "));
            WSC_CHECK(certain->tooltip_note.starts_with(u8"CM-01 "));
        }
    }

    WSC_TEST("navigation: zooming a 300,000 node folder of workspaces stays quick")
    {
        // 작업 영역 10개 × 폴더 100개 × 파일 299개 ≈ 30만 노드.
        auto result { std::make_shared<scan_result>() };
        result->nodes.reserve(310'000);
        add_node(*result, no_node, u8"root", true);
        std::vector<node_index> workspaces {};
        for (int space = 0; space < 10; ++space)
        {
            const node_index top { add_node(*result, 0, u8"w" + number_utf8(space), true) };
            workspaces.push_back(top);
            for (int dir = 0; dir < 100; ++dir)
            {
                const node_index folder_node { add_node(*result, top, u8"d" + number_utf8(dir), true) };
                for (int file = 0; file < 299; ++file)
                    add_node(*result, folder_node, u8"f" + number_utf8(file), false, 4096ULL * static_cast<std::uint64_t>(1 + (space * 7 + dir * 13 + file) % 97));
            }
        }
        finish_tree(*result);
        WSC_CHECK(result->nodes.size() > 300'000);
        auto classes { plain_classes(*result) };
        for (const node_index node : workspaces)
            classes->workspaces.push_back({ .node = node, .kind = workspace_kind::cmake });
        app_state state {};
        state.stage = app_stage::main;
        state.mode = open_mode::folder_of_workspaces;
        state.workspace_name = u8"root";
        state.result = result;
        state.classes = classes;
        state.rows = std::make_shared<const std::vector<artifact_row>>();

        // 앱처럼 배치 캐시(`treemap_cache`)를 거친다. 처음 한 번은 작업 영역 칸 계산(노드 전체)을 하고, 확대만 바뀌면 다시 쓴다.
        // 작업 영역 하나(칸 계산 없음)의 시간과 함께 보인다.
        const auto plain { plain_classes(*result) };
        treemap_cache cache {};
        const auto first_start { std::chrono::steady_clock::now() };
        static_cast<void>(cache.get(result, classes, u8"", 1000.0f, 600.0f));
        std::printf("    first build with workspace index: %lld ms\n"
            , static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - first_start).count())
        );
        long long slowest { 0 };
        for (const std::u8string_view zoom : { std::u8string_view { u8"" }, std::u8string_view { u8"w3" }, std::u8string_view { u8"w3\\d5" }, std::u8string_view { u8"w3" } })
        {
            const auto start { std::chrono::steady_clock::now() };
            static_cast<void>(cache.get(result, classes, std::u8string { zoom }, 1000.0f, 600.0f));
            static_cast<void>(path_children_items(state, zoom));
            const auto middle { std::chrono::steady_clock::now() };
            static_cast<void>(build_treemap_model(*result, *plain, zoom, 1000.0f, 600.0f));
            const auto end { std::chrono::steady_clock::now() };
            const long long folder_mode { std::chrono::duration_cast<std::chrono::milliseconds>(middle - start).count() };
            const long long single { std::chrono::duration_cast<std::chrono::milliseconds>(end - middle).count() };
            std::printf("    zoom '%s': folder mode %lld ms, single workspace %lld ms\n", reinterpret_cast<const char*>(std::u8string { zoom }.c_str()), folder_mode, single);
            slowest = std::max(slowest, folder_mode);
        }
        // Debug 빌드 기준이다. 확대·뒤로·휠 한 단계가 0.2초를 넘으면 멈칫한 것으로 보인다.
        WSC_CHECK(slowest < 200);
    }

    // 큰 폴더에서 체크 하나가 드는 시간을 단계별로 잰다. 환경 변수 WSC_PERF_FOLDER가 가리키는 폴더를 폴더 열기로 연다.
    // 폴더를 만드는 데 몇 분이 걸려 늘 돌리지 않는다(값이 없으면 바로 끝난다). Release로 잰다.
    WSC_TEST("perf: one check toggle on a large folder, split by stage (WSC_PERF_FOLDER)")
    {
        wchar_t* raw { nullptr };
        std::size_t length { 0 };
        if (_wdupenv_s(&raw, &length, L"WSC_PERF_FOLDER") != 0 || raw == nullptr)
            return;
        const std::filesystem::path folder { raw };
        std::free(raw);
        const nav_scratch scratch { L"wsc-perf" };
        cleaner_options options {};
        options.settings_path = (scratch.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        const auto opened { std::chrono::steady_clock::now() };
        WSC_CHECK(open_and_wait(driver, folder, open_mode::folder_of_workspaces));
        const app_state& state { driver.state() };
        if (state.result == nullptr || state.rows == nullptr || state.rows->empty())
            return;
        std::printf("    nodes %zu, rows %zu, open+scan %lld ms\n", state.result->nodes.size(), state.rows->size()
            , static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - opened).count())
        );
        static_cast<void>(driver.make_frame());
        const auto row { std::ranges::find_if(*state.rows, [](const artifact_row& item) { return item.checkable && item.handwritten_suspect == false; }) };
        if (row == state.rows->end())
            return;
        const std::u8string key { row->key };
        const auto time_ms { [](const auto& work)
            {
                double best { 1e9 };
                double worst { 0.0 };
                for (int round { 0 }; round < 5; ++round)
                {
                    const auto start { std::chrono::steady_clock::now() };
                    work();
                    const double elapsed { std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() };
                    best = std::min(best, elapsed);
                    worst = std::max(worst, elapsed);
                }
                return std::pair { best, worst };
            }
        };
        const auto report { [](const char* name, const std::pair<double, double> value)
            {
                std::printf("    %-34s best %8.2f ms  worst %8.2f ms\n", name, value.first, value.second);
            }
        };
        report("handle(toggle_check_intent)", time_ms([&driver, &key]() { driver.handle(luil::app_message { toggle_check_intent { key } }); }));
        report("make_frame after toggle", time_ms([&driver, &key]()
            {
                driver.handle(luil::app_message { toggle_check_intent { key } });
                static_cast<void>(driver.make_frame());
            }
        ));
        report("handle(select_node_intent)", time_ms([&driver, &key]() { driver.handle(luil::app_message { select_node_intent { key } }); }));
        report("  compute_totals", time_ms([&state]() { static_cast<void>(compute_totals(*state.result, *state.classes, *state.rows, state.checked, state.settings.basis)); }));
        std::vector<std::int32_t> slots {};
        report("  map_workspace_slots", time_ms([&state, &slots]() { slots = map_workspace_slots(*state.result, *state.classes); }));
        std::shared_ptr<const workspace_overview> base {};
        report("  build_workspace_base", time_ms([&state, &slots, &base]() { base = build_workspace_base(*state.result, *state.classes, *state.rows, state.settings.basis, slots); }));
        report("  apply_workspace_checks", time_ms([&state, &slots, &base]()
            {
                workspace_overview overview { *base };
                apply_workspace_checks(overview, slots, *state.result, *state.classes, *state.rows, state.checked, state.settings.basis);
            }
        ));
        report("  summarize_selection+check_state", time_ms([&state]()
            {
                static_cast<void>(summarize_selection(state));
                static_cast<void>(visible_check_state(state));
            }
        ));
        report("  build_visible_items", time_ms([&state]() { static_cast<void>(build_visible_items(state)); }));

        // 빠른 지정 열기: logic thread 몫(handle)과, 전에는 그 안에서 하던 선택지 "N곳" 세기(이제 작업 스레드)를 따로 잰다.
        const std::u8string target { key.substr(0, key.find(u8'\\')) + u8"\\src" };
        driver.handle(luil::app_message { select_node_intent { target } });
        report("handle(open quick rule)", time_ms([&driver]()
            {
                driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
                driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
            }
        ));
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
        if (state.quick.has_value())
        {
            const quick_count_request request { quick_rule_count_request(*state.quick, state.classes->mode) };
            report("  count_quick_rule (worker now)", time_ms([&state, &request]() { static_cast<void>(count_quick_rule(*state.result, request)); }));
            driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
        }
        driver.stop_workers();
    }
}
