#include "test_support.h"

#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/help_content.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/views/help_dialog.h"
#include "presentation/views/view_parts.h"

#include "luil/ui/accessibility.h"
#include "luil/ui/commands.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/scroll_area_element.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <process.h>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// 도움말(단축키 · 판정 방식 · 정보)의 test다: 단축키 줄이 명령 표에서 나오는 것, 찾기의 거름·개수·빈 상태, 열 나눔, 세 메뉴가
// 각자 탭으로 여는 것, 실제 키(Esc · Ctrl+Tab · F1), 다른 대화상자로 가는 링크, 큰 배율과 창 최소에서 넘치지 않는 것.
namespace wsc {
    namespace {
        class help_scratch
        {
        public:
            explicit help_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            help_scratch(const help_scratch&) = delete;
            help_scratch& operator=(const help_scratch&) = delete;

            ~help_scratch()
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

        [[nodiscard]] cleaner_options options_in(const help_scratch& folder)
        {
            cleaner_options options {};
            options.settings_path = (folder.path() / L"settings.json").native();
            return options;
        }

        void run(cleaner_driver& driver, const std::u8string_view id)
        {
            driver.handle(luil::app_message { run_command_intent { std::u8string { id } } });
        }

        void set_window(cleaner_driver& driver, const float width, const float height, const float scale = 1.0f)
        {
            driver.handle(luil::app_message { metrics_intent { width, height, scale } });
        }

        [[nodiscard]] help_tab tab_of(const cleaner_driver& driver)
        {
            return driver.state().help.has_value() ? driver.state().help->tab : help_tab::shortcuts;
        }

        void deliver(cleaner_driver& driver, const std::vector<luil::input_action>& actions)
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    driver.handle(*message);
            }
        }

        // 그 요소의 가운데를 눌렀다 떼고, 나온 앱 메시지를 driver에 넣는다. 요소가 단 action이 실제로 그 intent인지 본다.
        [[nodiscard]] bool click(cleaner_driver& driver, const luil::ui_element_id& id)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr)
                return false;
            const luil::ui_element* const element { frame->tree->find(id) };
            if (element == nullptr)
                return false;
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            const luil::rect_f box { element->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            const std::chrono::steady_clock::time_point start {};
            std::vector<luil::input_action> actions { controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }) };
            for (luil::input_action& action : controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }))
                actions.push_back(std::move(action));
            const bool sent { std::ranges::any_of(actions, [](const luil::input_action& action) { return std::holds_alternative<luil::app_message>(action); }) };
            deliver(driver, actions);
            return sent;
        }

        [[nodiscard]] std::vector<std::u8string> row_ids(const std::vector<help_key_group>& groups)
        {
            std::vector<std::u8string> ids {};
            for (const help_key_group& group : groups)
            {
                for (const help_key_row& row : group.rows)
                    ids.push_back(row.id);
            }
            return ids;
        }

        [[nodiscard]] const help_key_row* find_row(const std::vector<help_key_group>& groups, const std::u8string_view id)
        {
            for (const help_key_group& group : groups)
            {
                for (const help_key_row& row : group.rows)
                {
                    if (row.id == id)
                        return &row;
                }
            }
            return nullptr;
        }

        // 요소와 그 아래 전부가 [left, right] 안에 서는지 본다(세로는 흘리는 창이 자르므로 보지 않는다).
        [[nodiscard]] bool inside_horizontally(const luil::ui_element& element, const float left, const float right, std::u8string& offender)
        {
            const luil::rect_f box { element.bounds() };
            if (box.width > 0.0f && (box.x < left - 0.5f || box.x + box.width > right + 0.5f))
            {
                offender = element.id().owner;
                return false;
            }
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
            {
                if (inside_horizontally(*child, left, right, offender) == false)
                    return false;
            }
            return true;
        }
    }

    WSC_TEST("help: every command with a shortcut appears exactly once, and rows follow the command table")
    {
        const std::vector<help_key_group>& groups { help_key_groups() };
        std::map<std::u8string, int> covered {};
        for (const help_key_group& group : groups)
        {
            for (const help_key_row& row : group.rows)
            {
                for (const std::u8string& id : row.covers)
                    ++covered[id];
            }
        }
        for (const luil::app_command& command : command_table())
        {
            if (command_shortcut_text(command.id).empty())
                continue;
            WSC_CHECK_EQ(1, covered[command.id]);
            if (covered[command.id] != 1)
                std::printf("  not covered once: %s\n", reinterpret_cast<const char*>(command.id.c_str()));
        }
        // 덮는 id는 모두 명령 표에 있다(이름이 바뀌면 여기서 걸린다).
        for (const auto& [id, count] : covered)
        {
            const bool known { std::ranges::any_of(command_table(), [&id](const luil::app_command& command) { return command.id == id; }) };
            WSC_CHECK(known);
        }
        // 줄 id는 겹치지 않는다(UIA owner help-keys-row:<id>).
        std::vector<std::u8string> ids { row_ids(groups) };
        std::ranges::sort(ids);
        WSC_CHECK(std::ranges::adjacent_find(ids) == ids.end());

        // 명령 표의 키를 바꾸면 줄도 바뀐다. 키를 빼면 줄이 빠진다.
        const help_shortcut_lookup text = [](const std::u8string_view id) -> std::u8string
        {
            if (id == command_ids::rescan)
                return u8"Ctrl+Alt+R";
            if (id == command_ids::exit || id == command_ids::back)
                return {};
            return command_shortcut_text(id);
        };
        const std::vector<help_key_group> changed { make_help_key_groups(text, [](std::u8string_view) { return std::u8string {}; }) };
        const help_key_row* const rescan { find_row(changed, command_ids::rescan) };
        WSC_CHECK(rescan != nullptr && help_key_text(*rescan) == u8"Ctrl+Alt+R");
        WSC_CHECK(find_row(changed, command_ids::exit) == nullptr);
        WSC_CHECK(find_row(groups, command_ids::exit) != nullptr);

        // 위로는 추가 키 Backspace를 대안으로 함께 보인다.
        const help_key_row* const up { find_row(groups, command_ids::up) };
        WSC_CHECK(up != nullptr && up->chords.size() == 2);
        WSC_CHECK(up != nullptr && help_key_text(*up) == command_shortcut_text(command_ids::up) + u8" 또는 Backspace");

        // 뒤로·앞으로는 마우스 옆 단추를 대안으로 함께 보인다. 단추는 키가 아니라 명령 표에 없다 — 키를 빼도 단추는 들으므로 줄이 남는다.
        const help_key_row* const back { find_row(groups, command_ids::back) };
        WSC_CHECK(back != nullptr && help_key_text(*back) == command_shortcut_text(command_ids::back) + u8" 또는 마우스 뒤로 단추");
        WSC_CHECK(back != nullptr && help_row_access_name(*back) == u8"뒤로, Alt+← 또는 마우스 뒤로 단추");
        const help_key_row* const forward { find_row(groups, command_ids::forward) };
        WSC_CHECK(forward != nullptr && help_key_text(*forward) == command_shortcut_text(command_ids::forward) + u8" 또는 마우스 앞으로 단추");
        const help_key_row* const pressed_only { find_row(changed, command_ids::back) };
        WSC_CHECK(pressed_only != nullptr && help_key_text(*pressed_only) == u8"마우스 뒤로 단추");

        // 분류 강조 여섯은 한 줄 Ctrl+1~6이다.
        const help_key_row* const highlight { find_row(groups, command_ids::highlight) };
        WSC_CHECK(highlight != nullptr && help_key_text(*highlight) == u8"Ctrl+1~6");

        // 우클릭 메뉴는 Shift+F10과 메뉴 키(VK_APPS) 둘 다 연다(luil 키보드 메뉴 규칙).
        const help_key_row* const context_menu { find_row(groups, u8"local.context-menu") };
        WSC_CHECK(context_menu != nullptr && help_key_text(*context_menu) == u8"Shift+F10 또는 메뉴 키");

        // 명령이 없는 키도 있다.
        for (const std::u8string_view id : { u8"local.focus-next", u8"local.focus-previous", u8"local.group-check", u8"local.treemap-check", u8"local.treemap-wheel", u8"local.escape", u8"local.menu-bar", u8"local.context-menu", u8"local.focus-control" })
            WSC_CHECK(find_row(groups, id) != nullptr);
    }

    WSC_TEST("help: chords parse plus keys, and the access name reads description, qualifier, keys and the sub line")
    {
        const help_key_chord plus { parse_help_chord(u8"Ctrl++") };
        WSC_CHECK(plus.parts.size() == 2 && plus.parts.back().keys == std::vector<std::u8string>({ u8"+" }));
        const help_key_chord shifted { parse_help_chord(u8"Ctrl+Shift+P") };
        WSC_CHECK(shifted.parts.size() == 3 && shifted.parts.back().keys == std::vector<std::u8string>({ u8"P" }));

        help_key_row row {};
        row.description = u8"묶음 체크";
        row.qualifier = u8"묶음 행에서";
        row.sub = u8"보조";
        row.chords = { parse_help_chord(u8"Space") };
        WSC_CHECK(help_row_access_name(row) == u8"묶음 체크, 묶음 행에서, Space, 보조");

        // 접기: 대소문자·"+"·빈칸을 가리지 않는다.
        WSC_CHECK(fold_help_text(u8"Ctrl + Shift") == u8"ctrlshift");
        WSC_CHECK(fold_help_text(u8"ctrl+shift") == fold_help_text(u8"CTRL SHIFT"));
    }

    WSC_TEST("help: search filters by description and keys, counts rows, and empties when nothing matches")
    {
        const std::vector<help_key_group>& groups { help_key_groups() };
        const std::size_t total { help_row_count(groups) };
        WSC_CHECK(total > 40);
        WSC_CHECK(help_row_count(filter_help_groups(groups, u8"")) == total);
        WSC_CHECK(help_row_count(filter_help_groups(groups, u8"   ")) == total);

        // 설명으로 찾는다.
        const std::vector<help_key_group> check { filter_help_groups(groups, u8"체크") };
        WSC_CHECK(help_row_count(check) > 0 && help_row_count(check) < total);
        for (const help_key_group& group : check)
            WSC_CHECK(group.rows.empty() == false);

        // 키로 찾는다. "ctrl shift"와 "Ctrl+Shift"가 같다.
        const std::vector<help_key_group> keys { filter_help_groups(groups, u8"Ctrl+Shift") };
        WSC_CHECK(help_row_count(keys) > 0);
        WSC_CHECK(help_row_count(filter_help_groups(groups, u8"ctrl shift")) == help_row_count(keys));
        WSC_CHECK(find_row(keys, command_ids::palette) != nullptr);

        // 마우스 단추로도 찾는다. 뒤로·앞으로 두 줄이다.
        const std::vector<help_key_group> mouse { filter_help_groups(groups, u8"마우스") };
        WSC_CHECK_EQ(std::size_t { 2 }, help_row_count(mouse));
        WSC_CHECK(find_row(mouse, command_ids::back) != nullptr && find_row(mouse, command_ids::forward) != nullptr);

        // 묶음 이름으로 찾으면 그 묶음 전부다.
        const std::vector<help_key_group> treemap { filter_help_groups(groups, u8"크기 지도 안") };
        WSC_CHECK(treemap.size() == 1 && treemap.front().key == u8"treemap");

        WSC_CHECK(filter_help_groups(groups, u8"zzqq-없음").empty());
    }

    WSC_TEST("help: columns balance group heights, and narrow lists use fewer columns")
    {
        WSC_CHECK(help_column_count(1000.0f) == 3);
        WSC_CHECK(help_column_count(880.0f) == 2);
        WSC_CHECK(help_column_count(500.0f) == 1);
        const std::vector<help_key_group>& groups { help_key_groups() };
        for (const std::size_t columns : { std::size_t { 1 }, std::size_t { 2 }, std::size_t { 3 } })
        {
            const std::vector<std::vector<std::size_t>> split { split_help_columns(groups, columns) };
            WSC_CHECK(split.size() <= columns);
            // 차례를 지키고 모든 묶음을 한 번씩 담는다.
            std::vector<std::size_t> flat {};
            for (const std::vector<std::size_t>& column : split)
                flat.insert(flat.end(), column.begin(), column.end());
            WSC_CHECK(flat.size() == groups.size());
            for (std::size_t index = 0; index < flat.size(); ++index)
                WSC_CHECK(flat[index] == index);
        }
        // 세 열이면 가장 높은 열이 한 열보다 크게 낮다.
        const std::vector<std::vector<std::size_t>> three { split_help_columns(groups, 3) };
        float tallest { 0.0f };
        for (const std::vector<std::size_t>& column : three)
            tallest = std::max(tallest, help_column_height(groups, column));
        const float single { help_column_height(groups, split_help_columns(groups, 1).front()) };
        WSC_CHECK(tallest < single * 0.5f);
    }

    WSC_TEST("help: each menu item opens its tab, and an open dialog only switches tabs")
    {
        const help_scratch folder { L"wsc-help-open" };
        cleaner_driver driver { options_in(folder) };
        WSC_CHECK(evaluate_command(driver.state(), command_ids::shortcuts).enabled);
        WSC_CHECK(evaluate_command(driver.state(), command_ids::judgment).enabled);
        WSC_CHECK(evaluate_command(driver.state(), command_ids::about).enabled);

        run(driver, command_ids::judgment);
        WSC_CHECK(driver.state().modal == modal_kind::help);
        WSC_CHECK(tab_of(driver) == help_tab::judgment);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const host { frame->tree->find({ luil::ui_element_kind::modal_host, u8"help" }) };
            WSC_CHECK(host != nullptr && host->focus_entry() == luil::ui_element_id(luil::ui_element_kind::tab, u8"judgment"));
            WSC_CHECK(frame->tree->find({ luil::ui_element_kind::scroll_area, u8"help-judgment" }) != nullptr);
        }

        // 떠 있을 때 다른 메뉴 항목은 탭만 옮긴다(찾기 글은 그대로). 도움말 세 명령은 도움말 위에서 켜져 있다.
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_help_search, .command = luil::text::text_edit_command::insert, .text = u8"체크" } } });
        WSC_CHECK(evaluate_command(driver.state(), command_ids::about).enabled);
        WSC_CHECK(evaluate_command(driver.state(), command_ids::settings).enabled == false);
        run(driver, command_ids::about);
        WSC_CHECK(driver.state().modal == modal_kind::help && tab_of(driver) == help_tab::about);
        WSC_CHECK(driver.state().help->search.text == u8"체크");
        WSC_CHECK(driver.state().focus_target == u8"help-tab");
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->focus.has_value() && frame->focus->target == luil::ui_element_id(luil::ui_element_kind::tab, u8"about"));
            const auto* const name { frame->tree->find({ kind_mark, u8"help-about-name" }) };
            WSC_CHECK(name != nullptr && name->accessibility().name == u8"Plumi");
        }
        // 링크(open_help_intent)도 같은 길이다.
        driver.handle(luil::app_message { open_help_intent { help_tab::judgment, {} } });
        WSC_CHECK(tab_of(driver) == help_tab::judgment);
        run(driver, command_ids::shortcuts);
        WSC_CHECK(tab_of(driver) == help_tab::shortcuts);
        WSC_CHECK(driver.state().help->search.text == u8"체크");
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const host { frame->tree->find({ luil::ui_element_kind::modal_host, u8"help" }) };
            WSC_CHECK(host != nullptr && host->focus_entry() == luil::ui_element_id(kind_help_search, u8"help-keys-search"));
            WSC_CHECK(frame->tree->find({ kind_label, u8"help-keys-count" }) != nullptr);
        }

        // 탭 툴팁은 여는 명령의 이름과 단축키다(시안 세 보드의 탭 줄). 보조 기술에는 도움말로 읽히고 이름은 탭 글 그대로다.
        {
            struct tab_tip
            {
                std::u8string_view key;
                std::u8string_view label;
                std::u8string_view tooltip;
            };
            constexpr tab_tip tips[] {
                { u8"shortcuts", u8"단축키", u8"단축키 (F1)" }
                , { u8"judgment", u8"판정 방식", u8"판정 방식" }
                , { u8"about", u8"정보", u8"Plumi 정보" }
            };
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            for (const tab_tip& item : tips)
            {
                const luil::ui_element* const tab { frame->tree->find({ luil::ui_element_kind::tab, std::u8string { item.key } }) };
                WSC_CHECK(tab != nullptr);
                if (tab == nullptr)
                    continue;
                const luil::access_info info { luil::access_info_of(*tab) };
                WSC_CHECK(tab->tooltip() == item.tooltip);
                WSC_CHECK(info.name == item.label);
                WSC_CHECK(info.help == item.tooltip);
            }
        }

        // 닫기 단추로 닫고, 다시 열면 찾기 글이 비어 있다.
        WSC_CHECK(click(driver, { kind_button, u8"help-close" }));
        WSC_CHECK(driver.state().modal == modal_kind::none && driver.state().help.has_value() == false);
        run(driver, command_ids::about);
        WSC_CHECK(driver.state().help.has_value() && driver.state().help->search.text.empty());
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->tree->find({ kind_label, u8"help-about-principle" }) != nullptr);
            WSC_CHECK(frame->tree->find({ kind_button, u8"help-about-notices" }) != nullptr);
        }
        // 탭을 눌러 옮긴다.
        WSC_CHECK(click(driver, { luil::ui_element_kind::tab, u8"judgment" }));
        WSC_CHECK(tab_of(driver) == help_tab::judgment);
        driver.stop_workers();
    }

    WSC_TEST("help: the search box filters as it types, and the count and empty state follow")
    {
        const help_scratch folder { L"wsc-help-search" };
        cleaner_driver driver { options_in(folder) };
        set_window(driver, 1280.0f, 800.0f);
        run(driver, command_ids::shortcuts);
        const std::size_t total { help_row_count(help_key_groups()) };
        const auto count_text = [&driver]
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const count { frame->tree->find({ kind_label, u8"help-keys-count" }) };
            return count == nullptr ? std::u8string {} : count->accessibility().name;
        };
        const std::u8string all { count_text() };
        WSC_CHECK(all.find(u8"단축키 ") == 0);
        WSC_CHECK(all.find(u8"개") != std::u8string::npos);

        driver.handle(luil::app_message { help_scroll_intent { help_tab::shortcuts, 50.0f, true, 100.0f } });
        WSC_CHECK(driver.state().help->keys_scroll == 50.0f);
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_help_search, .command = luil::text::text_edit_command::insert, .text = u8"ctrl shift" } } });
        // 칠 때마다 맨 위로 흘린다.
        WSC_CHECK(driver.state().help->keys_scroll == 0.0f);
        const std::size_t shown { help_row_count(filter_help_groups(help_key_groups(), u8"ctrl shift")) };
        const std::u8string filtered { count_text() };
        WSC_CHECK(filtered.find(u8"가운데") != std::u8string::npos);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->tree->find({ kind_layout, u8"help-keys-row:" + std::u8string { command_ids::palette } }) != nullptr);
            WSC_CHECK(frame->tree->find({ kind_layout, u8"help-keys-row:" + std::u8string { command_ids::open } }) == nullptr);
            WSC_CHECK(frame->tree->find({ kind_layout, u8"help-keys-empty" }) == nullptr);
            const luil::ui_element* const list { frame->tree->find({ kind_layout, u8"help-keys-list" }) };
            WSC_CHECK(list != nullptr && list->accessibility().role == luil::access_role::list);
            const luil::ui_element* const row { frame->tree->find({ kind_layout, u8"help-keys-row:" + std::u8string { command_ids::palette } }) };
            WSC_CHECK(row != nullptr && row->accessibility().role == luil::access_role::list_item);
            WSC_CHECK(row != nullptr && row->accessibility().name.find(u8"Ctrl+Shift+P") != std::u8string::npos);
        }
        WSC_CHECK(shown > 0 && shown < total);

        // 맞는 것이 없으면 빈 상태와 두 링크다.
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_help_search, .command = luil::text::text_edit_command::insert, .text = u8"zzqq" } } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->tree->find({ kind_layout, u8"help-keys-empty" }) != nullptr);
            WSC_CHECK(frame->tree->find({ kind_layout, u8"help-keys-list" }) == nullptr);
            WSC_CHECK(frame->tree->find({ kind_button, u8"help-keys-palette" }) != nullptr);
        }
        WSC_CHECK(click(driver, { kind_button, u8"help-keys-clear" }));
        WSC_CHECK(driver.state().help->search.text.empty());
        WSC_CHECK(count_text() == all);

        // "명령 찾기에서 찾기"는 도움말을 닫고 명령 찾기를 그 검색어로 연다.
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_help_search, .command = luil::text::text_edit_command::insert, .text = u8"zzqq" } } });
        WSC_CHECK(click(driver, { kind_button, u8"help-keys-palette" }));
        WSC_CHECK(driver.state().modal == modal_kind::none && driver.state().help.has_value() == false);
        WSC_CHECK(driver.state().palette_open && driver.state().palette_query.text == u8"zzqq");
        driver.stop_workers();
    }

    WSC_TEST("help: real keys close with Esc even with search text, cycle tabs with Ctrl+Tab, and F1 or Ctrl+F return to search")
    {
        const help_scratch folder { L"wsc-help-keys" };
        cleaner_driver driver { options_in(folder) };
        set_window(driver, 1280.0f, 800.0f);
        run(driver, command_ids::shortcuts);
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_help_search, .command = luil::text::text_edit_command::insert, .text = u8"체크" } } });

        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        const auto focus_search = [&driver, &controller]
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            controller.set_tree(frame->tree);
            const luil::ui_element* const search { frame->tree->find({ kind_help_search, u8"help-keys-search" }) };
            if (search == nullptr)
                return false;
            const luil::rect_f box { search->bounds() };
            const std::chrono::steady_clock::time_point start {};
            static_cast<void>(controller.process(luil::pointer_pressed_event { box.x + box.width / 2.0f, box.y + box.height / 2.0f, luil::pointer_button::left, start }));
            static_cast<void>(controller.process(luil::pointer_released_event { box.x + box.width / 2.0f, box.y + box.height / 2.0f, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }));
            return controller.snapshot().focused == luil::ui_element_id(kind_help_search, u8"help-keys-search");
        };
        const auto key = [&driver, &controller](const luil::key_code code, const bool control = false, const bool shift = false)
        {
            luil::key_pressed_event event {};
            event.key = code;
            event.control = control;
            event.shift = shift;
            std::vector<luil::input_action> actions { controller.process(event) };
            deliver(driver, actions);
            return actions;
        };
        WSC_CHECK(focus_search());

        // Enter는 찾기 칸이 삼킨다(기본 단추가 없다. 창 명령 "확대"로도 가지 않는다).
        const std::vector<luil::input_action> enter { key(luil::key_code::enter) };
        WSC_CHECK(std::ranges::none_of(enter, [](const luil::input_action& action) { return std::holds_alternative<luil::app_message>(action); }));
        WSC_CHECK(driver.state().modal == modal_kind::help);

        // Ctrl+Tab은 다음 탭, Ctrl+Shift+Tab은 앞 탭이다(끝에서 돈다).
        static_cast<void>(key(luil::key_code::tab, true));
        WSC_CHECK(tab_of(driver) == help_tab::judgment);
        // 찾기 칸이 사라졌다. 초점은 고른 탭으로 간다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->focus.has_value() && frame->focus->target == luil::ui_element_id(luil::ui_element_kind::tab, u8"judgment"));
        }
        controller.set_tree(driver.make_frame()->tree);
        static_cast<void>(key(luil::key_code::tab, true, true));
        WSC_CHECK(tab_of(driver) == help_tab::shortcuts);
        controller.set_tree(driver.make_frame()->tree);
        static_cast<void>(key(luil::key_code::tab, true, true));
        WSC_CHECK(tab_of(driver) == help_tab::about);

        // F1은 단축키 탭의 찾기 칸으로 간다(메뉴의 F1은 모달 아래에서 꺼져 있다).
        controller.set_tree(driver.make_frame()->tree);
        const std::uint64_t before { driver.state().focus_revision };
        static_cast<void>(key(luil::key_code::f1));
        WSC_CHECK(tab_of(driver) == help_tab::shortcuts);
        WSC_CHECK(driver.state().focus_revision == before + 1 && driver.state().focus_target == u8"help-search");
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->focus.has_value() && frame->focus->target == luil::ui_element_id(kind_help_search, u8"help-keys-search"));
        }

        // Ctrl+F는 찾기 칸으로 가며 글을 모두 고른다.
        WSC_CHECK(focus_search());
        static_cast<void>(key(luil::key_code::key_f, true));
        WSC_CHECK(driver.state().help->search.anchor == 0 && driver.state().help->search.caret == driver.state().help->search.text.size());

        // 창 명령(F5 = 다시 스캔)은 대화상자가 삼킨다.
        const std::vector<luil::input_action> f5 { key(luil::key_code::f5) };
        WSC_CHECK(std::ranges::none_of(f5, [](const luil::input_action& action) { return std::holds_alternative<luil::app_message>(action); }));

        // Esc는 찾기 글이 있어도 닫는다.
        WSC_CHECK(driver.state().help->search.text.empty() == false);
        WSC_CHECK(focus_search());
        static_cast<void>(key(luil::key_code::escape));
        WSC_CHECK(driver.state().modal == modal_kind::none && driver.state().help.has_value() == false);
        driver.stop_workers();
    }

    WSC_TEST("help: Tab walks the tab bar, the body and then the close button, and the about buttons keep help open")
    {
        const help_scratch folder { L"wsc-help-tab-order" };
        cleaner_options options { options_in(folder) };
        std::vector<std::u8string> revealed {};
        std::vector<std::u8string> opened {};
        std::vector<std::u8string> copied {};
        options.shell.reveal = [&revealed](const std::u8string& path) { revealed.push_back(path); return true; };
        options.shell.open_folder = [&opened](const std::u8string& path) { opened.push_back(path); return true; };
        options.shell.copy = [&copied](const std::u8string& text) { copied.push_back(text); return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);

        // 초점을 고른 탭에 두고 Tab으로 한 바퀴 돌며 초점이 선 자리를 모은다.
        const auto walk = [&driver](const std::u8string_view tab_key)
        {
            std::vector<luil::ui_element_id> order {};
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            const luil::ui_element* const tab { frame->tree->find({ luil::ui_element_kind::tab, std::u8string { tab_key } }) };
            if (tab == nullptr)
                return order;
            static_cast<void>(controller.process(luil::access_focus_event { .target = tab->id() }));
            order.push_back(controller.snapshot().focused);
            for (int step { 0 }; step < 40; ++step)
            {
                luil::key_pressed_event event {};
                event.key = luil::key_code::tab;
                static_cast<void>(controller.process(event));
                const luil::ui_element_id focused { controller.snapshot().focused };
                if (focused == order.front())
                    break;
                order.push_back(focused);
            }
            return order;
        };
        const auto index_of = [](const std::vector<luil::ui_element_id>& order, const luil::ui_element_id& id) -> std::ptrdiff_t
        {
            const auto found { std::ranges::find(order, id) };
            return found == order.end() ? -1 : found - order.begin();
        };

        // 정보: 판정 방식 보기 → 위치 열기 → 경로 복사 → 로그 폴더 열기 → 닫기(design.md). 꺼진 고지 단추는 건너뛴다.
        run(driver, command_ids::about);
        const std::vector<luil::ui_element_id> about { walk(u8"about") };
        const std::ptrdiff_t judgment { index_of(about, { kind_button, u8"help-about-judgment" }) };
        const std::ptrdiff_t location { index_of(about, { kind_button, u8"help-about-settings-open" }) };
        const std::ptrdiff_t copy { index_of(about, { kind_button, u8"help-about-settings-copy" }) };
        const std::ptrdiff_t logs { index_of(about, { kind_button, u8"help-about-logs" }) };
        const std::ptrdiff_t close { index_of(about, { kind_button, u8"help-close" }) };
        WSC_CHECK(judgment > 0 && judgment < location && location < copy && copy < logs && logs < close);
        WSC_CHECK(index_of(about, { kind_button, u8"help-about-notices" }) == -1);

        // 단축키: 탭 → 찾기 칸 → 닫기. luil은 칸 안의 지우기 단추와 흘리는 창의 막대를 Tab 자리로 두지 않는다.
        run(driver, command_ids::shortcuts);
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_help_search, .command = luil::text::text_edit_command::insert, .text = u8"체크" } } });
        const std::vector<luil::ui_element_id> keys { walk(u8"shortcuts") };
        const std::ptrdiff_t search { index_of(keys, { kind_help_search, u8"help-keys-search" }) };
        WSC_CHECK(search == 1 && index_of(keys, { kind_button, u8"help-close" }) == 2);

        // 위치 열기 · 경로 복사 · 로그 폴더 열기는 도움말을 닫지 않고 셸로 간다(설정의 같은 단추와 같은 intent).
        run(driver, command_ids::about);
        WSC_CHECK(click(driver, { kind_button, u8"help-about-settings-open" }));
        // 아직 저장한 적이 없으면 폴더를 열고, 저장했으면 그 파일을 고른 채로 연다(설정과 같다).
        WSC_CHECK(revealed.size() + opened.size() == 1);
        WSC_CHECK((revealed.empty() == false && revealed.front() == to_utf8(options.settings_path)) || (opened.empty() == false && opened.front() == to_utf8(folder.path().native())));
        WSC_CHECK(click(driver, { kind_button, u8"help-about-settings-copy" }));
        WSC_CHECK(copied.size() == 1 && copied.front() == to_utf8(options.settings_path));
        WSC_CHECK(click(driver, { kind_button, u8"help-about-logs" }));
        WSC_CHECK(driver.state().modal == modal_kind::help && tab_of(driver) == help_tab::about);
        driver.stop_workers();
    }

    WSC_TEST("help: links close help and open the rules builtin tab or settings scrolled to judgment at the minimum window")
    {
        const help_scratch folder { L"wsc-help-links" };
        cleaner_driver driver { options_in(folder) };
        // 1280×800에서는 설정이 흘릴 것이 없어(maximum 0) 흘림을 볼 수 없다. 창 최소에서 본다.
        set_window(driver, 1280.0f, 800.0f);

        run(driver, command_ids::judgment);
        WSC_CHECK(click(driver, { kind_button, u8"help-open-builtin" }));
        WSC_CHECK(driver.state().modal == modal_kind::rules && driver.state().help.has_value() == false);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::builtin);
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        WSC_CHECK(driver.state().modal == modal_kind::none);

        set_window(driver, 960.0f, 600.0f);
        run(driver, command_ids::judgment);
        WSC_CHECK(click(driver, { kind_button, u8"help-open-settings-judgment" }));
        WSC_CHECK(driver.state().modal == modal_kind::settings && driver.state().help.has_value() == false);
        WSC_CHECK(driver.state().settings_view.category == settings_category::judgment);
        float revealed { 0.0f };
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const auto* const area { dynamic_cast<const luil::scroll_area_element*>(frame->tree->find({ luil::ui_element_kind::scroll_area, u8"settings-scroll" })) };
            WSC_CHECK(area != nullptr && area->metrics().maximum_scroll > 0.0f);
            WSC_CHECK(area != nullptr && area->metrics().scroll_offset > 0.0f);
            revealed = area != nullptr ? area->metrics().scroll_offset : 0.0f;
            // 판정 절의 머리가 창 안에 보인다.
            const luil::ui_element* const head { frame->tree->find({ luil::ui_element_kind::check, u8"settings-medium-switch" }) };
            WSC_CHECK(head != nullptr && area != nullptr && head->bounds().y >= area->bounds().y - 0.5f && head->bounds().y < area->bounds().y + area->bounds().height);
        }
        // 휠로 이어 흘리면 그린 자리에서 잇는다(맨 위로 튀지 않는다).
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const auto* const area { dynamic_cast<const luil::scroll_area_element*>(frame->tree->find({ luil::ui_element_kind::scroll_area, u8"settings-scroll" })) };
            WSC_CHECK(area != nullptr);
            if (area != nullptr)
            {
                std::array<float, settings_category_count> tops {};
                tops[static_cast<std::size_t>(settings_category::judgment)] = revealed;
                driver.handle(luil::app_message { settings_scroll_intent { -10.0f, false, area->metrics().maximum_scroll, tops } });
                WSC_CHECK(driver.state().settings_view.reveal.has_value() == false);
                WSC_CHECK(std::abs(driver.state().settings_view.scroll - (revealed - 10.0f)) < 0.5f);
            }
        }

        // 설정 ▸ 정보의 "판정 방식 보기"는 설정을 닫고 도움말 판정 방식 탭을 연다.
        // 그 링크는 판 줄에 붙어 있다. 1280×800에서는 흘리지 않고 보이며, 오른쪽 단추와 겹치지 않는다.
        set_window(driver, 1280.0f, 800.0f);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const link { frame->tree->find({ kind_button, u8"settings-open-judgment" }) };
            const luil::ui_element* const logs { frame->tree->find({ kind_button, u8"settings-open-logs" }) };
            WSC_CHECK(link != nullptr && logs != nullptr && link->bounds().x + link->bounds().width <= logs->bounds().x);
            const luil::ui_element* const stack { frame->tree->find({ kind_label, u8"settings-version-stack" }) };
            WSC_CHECK(stack != nullptr && link != nullptr && stack->bounds().x + stack->bounds().width <= link->bounds().x);
            const auto* const name { frame->tree->find({ kind_mark, u8"settings-version-name" }) };
            WSC_CHECK(name != nullptr && name->accessibility().name == u8"Plumi");
        }
        WSC_CHECK(click(driver, { kind_button, u8"settings-open-judgment" }));
        WSC_CHECK(driver.state().modal == modal_kind::help && tab_of(driver) == help_tab::judgment);

        // 정보 탭의 "판정 방식 보기"는 대화상자 안에서 탭만 옮긴다.
        driver.handle(luil::app_message { help_tab_intent { help_tab::about } });
        WSC_CHECK(click(driver, { kind_button, u8"help-about-judgment" }));
        WSC_CHECK(driver.state().modal == modal_kind::help && tab_of(driver) == help_tab::judgment);
        driver.handle(luil::app_message { close_help_intent {} });

        // 시작 화면의 링크는 도움말 판정 방식 탭을 열고, 닫으면 초점이 그 링크로 돌아간다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const auto* const name { frame->tree->find({ kind_mark, u8"welcome-title" }) };
            WSC_CHECK(name != nullptr && name->accessibility().name == u8"Plumi");
        }
        WSC_CHECK(click(driver, { kind_button, u8"welcome-judgment" }));
        WSC_CHECK(driver.state().modal == modal_kind::help && tab_of(driver) == help_tab::judgment);
        WSC_CHECK(driver.state().help->return_to == luil::ui_element_id(kind_button, u8"welcome-judgment"));
        driver.stop_workers();
    }

    WSC_TEST("help: tabs stay inside the window at scale 1.5 and 2.0 and at the minimum window")
    {
        const help_scratch folder { L"wsc-help-scale" };
        cleaner_driver driver { options_in(folder) };
        struct window_case
        {
            float width { 0.0f };
            float height { 0.0f };
            float scale { 1.0f };
        };
        for (const window_case window : { window_case { 1280.0f, 800.0f, 1.0f }, window_case { 960.0f, 600.0f, 1.0f }, window_case { 1920.0f, 1200.0f, 1.5f }, window_case { 1920.0f, 1200.0f, 2.0f }, window_case { 1440.0f, 900.0f, 1.5f } })
        {
            set_window(driver, window.width, window.height, window.scale);
            for (const std::u8string_view command : { command_ids::shortcuts, command_ids::judgment, command_ids::about })
            {
                run(driver, command);
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(frame != nullptr && frame->tree != nullptr);
                if (frame == nullptr || frame->tree == nullptr)
                    continue;
                const luil::ui_element* const outer { frame->tree->find({ kind_layout, u8"help-outer" }) };
                WSC_CHECK(outer != nullptr);
                if (outer == nullptr)
                    continue;
                const luil::rect_f box { outer->bounds() };
                WSC_CHECK(box.x >= -0.5f && box.x + box.width <= window.width + 0.5f);
                WSC_CHECK(box.y >= -0.5f && box.y + box.height <= window.height + 0.5f);
                std::u8string offender {};
                const bool fits { inside_horizontally(*outer, box.x, box.x + box.width, offender) };
                WSC_CHECK(fits);
                if (fits == false)
                    std::printf("  overflow at %.0fx%.0f@%.1f: %s\n", window.width, window.height, window.scale, reinterpret_cast<const char*>(offender.c_str()));
                // 닫기 단추와 탭 줄이 보인다.
                const luil::ui_element* const close { frame->tree->find({ kind_button, u8"help-close" }) };
                WSC_CHECK(close != nullptr && close->bounds().y + close->bounds().height <= box.y + box.height + 0.5f);
                driver.handle(luil::app_message { close_help_intent {} });
            }
        }
        // 창 최소(960×600)에서 대화상자는 928×532이고 단축키는 두 열이다.
        set_window(driver, 960.0f, 600.0f);
        run(driver, command_ids::shortcuts);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const outer { frame->tree->find({ kind_layout, u8"help-outer" }) };
            WSC_CHECK(outer != nullptr && std::abs(outer->bounds().width - 928.0f) < 1.0f);
            WSC_CHECK(frame->tree->find({ kind_layout, u8"help-keys-column-1" }) != nullptr);
            WSC_CHECK(frame->tree->find({ kind_layout, u8"help-keys-column-2" }) == nullptr);
            const auto* const area { dynamic_cast<const luil::scroll_area_element*>(frame->tree->find({ luil::ui_element_kind::scroll_area, u8"help-keys-scroll" })) };
            WSC_CHECK(area != nullptr && area->metrics().overflowing());
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 도움말 찾기는 IME로 조합 중인 음절로도 거르고 명령 찾기에도 그 글을 넘긴다")
    {
        const help_scratch folder { L"wsc-fix-help-ime" };
        cleaner_driver driver { options_in(folder) };
        set_window(driver, 1280.0f, 800.0f);
        run(driver, command_ids::shortcuts);
        const auto count_text = [&driver]
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const count { frame->tree->find({ kind_label, u8"help-keys-count" }) };
            return count == nullptr ? std::u8string {} : count->accessibility().name;
        };
        const std::u8string all { count_text() };
        driver.handle(luil::app_message { help_scroll_intent { help_tab::shortcuts, 50.0f, true, 100.0f } });

        // "체"를 조합하는 동안(아직 확정 전)에도 칸에 보이는 글로 거른다. 확정 글만 보면 한 음절 늦다(s3n 검토 1 F4).
        luil::text_composition_event composing {};
        composing.target = target_help_search;
        composing.text = u8"체";
        composing.caret = composing.text.size();
        composing.composing_begin = 0;
        composing.composing_end = composing.text.size();
        composing.composing = true;
        driver.handle(luil::app_message { text_composition_intent { composing } });
        const std::u8string while_composing { count_text() };
        WSC_CHECK(while_composing != all);
        WSC_CHECK(while_composing.find(u8"가운데") != std::u8string::npos);
        WSC_CHECK(driver.state().help.has_value() && driver.state().help->keys_scroll == 0.0f);
        {
            // 조합 중에도 지울 글이 보이므로 지우기 단추가 선다.
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const auto* const field { dynamic_cast<const luil::text_input_element*>(frame->tree->find({ kind_help_search, std::u8string { help_search_owner } })) };
            WSC_CHECK(field != nullptr && static_cast<bool>(field->config().clear));
        }

        // 확정하면 같은 값이다.
        luil::text_composition_event done {};
        done.target = target_help_search;
        driver.handle(luil::app_message { text_composition_intent { done } });
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_help_search, .command = luil::text::text_edit_command::insert, .text = u8"체" } } });
        WSC_CHECK(count_text() == while_composing);

        // "명령 찾기에서 찾기"로 넘길 때도 조합 중인 음절까지 넘긴다.
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_help_search, .command = luil::text::text_edit_command::insert, .text = u8"zzq" } } });
        luil::text_composition_event tail {};
        tail.target = target_help_search;
        tail.text = u8"체zzqㅋ";
        tail.caret = tail.text.size();
        tail.composing_begin = std::u8string { u8"체zzq" }.size();
        tail.composing_end = tail.text.size();
        tail.composing = true;
        driver.handle(luil::app_message { text_composition_intent { tail } });
        WSC_CHECK(click(driver, { kind_button, u8"help-keys-palette" }));
        WSC_CHECK(driver.state().palette_open && driver.state().palette_query.text == u8"체zzqㅋ");
        driver.stop_workers();
    }

    WSC_TEST("fix: 우선순위 줄과 판 줄은 조각 글 없이 한 문장으로 읽히고, 이름은 규칙 창 우선순위 줄과 같다")
    {
        const help_scratch folder { L"wsc-fix-help-leaf" };
        cleaner_driver driver { options_in(folder) };
        set_window(driver, 1280.0f, 800.0f);
        // 그 id의 발행 항목과, 그 아래로 매달린 항목 수다.
        const auto published = [&](const luil::ui_element_id& id, std::size_t& children) -> std::optional<luil::access_info>
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::access_snapshot snapshot { luil::make_access_snapshot(*frame->tree) };
            std::optional<luil::access_info> found {};
            children = 0;
            for (const luil::access_snapshot_entry& entry : snapshot.entries)
            {
                if (entry.id == id)
                    found = entry.info;
                if (entry.parent == id)
                    ++children;
                // 조각 하나하나(알약·화살표·"다만")는 따로 읽히지 않는다.
                WSC_CHECK(entry.id.owner.starts_with(u8"help-judgment-priority-0") == false);
                WSC_CHECK(entry.id.owner != u8"help-judgment-priority-but" && entry.id.owner != u8"help-about-version-prefix");
            }
            return found;
        };

        run(driver, command_ids::judgment);
        std::size_t children { 0 };
        const std::optional<luil::access_info> order { published({ kind_layout, u8"help-judgment-priority-order" }, children) };
        WSC_CHECK(order.has_value() && order->role == luil::access_role::static_text && order->name == priority_name());
        WSC_CHECK(children == 0);
        // 보이는 조각은 그대로 그린다(자리를 받는다).
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const leaf { frame->tree->find({ kind_layout, u8"help-judgment-priority-order" }) };
            WSC_CHECK(leaf != nullptr && leaf->bounds().width > 100.0f && leaf->bounds().height > 30.0f);
        }

        driver.handle(luil::app_message { help_tab_intent { help_tab::about } });
        const std::optional<luil::access_info> version { published({ kind_layout, u8"help-about-version" }, children) };
        WSC_CHECK(version.has_value() && version->name.starts_with(u8"판 ") && version->name.ends_with(u8", luil, Skia"));
        WSC_CHECK(children == 0);
        driver.handle(luil::app_message { close_help_intent {} });

        // 규칙·예외 관리의 우선순위 줄도 같은 이름 하나로 읽힌다. ⓘ는 까닭(툴팁 글)을 읽는다.
        run(driver, command_ids::manage_rules);
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        const std::optional<luil::access_info> strip { published({ kind_layout, u8"rules-priority-order" }, children) };
        WSC_CHECK(strip.has_value() && order.has_value() && strip->name == order->name);
        WSC_CHECK(children == 0);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const info { frame->tree->find({ kind_mark, u8"rules-priority-info" }) };
            WSC_CHECK(info != nullptr && info->accessibility().name == priority_tip());
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 설정 파일 없이 돌면 로그 폴더 링크는 꺼지고, 명령은 그 까닭을 말한다")
    {
        const help_scratch folder { L"wsc-fix-help-nologs" };
        {
            cleaner_driver driver { options_in(folder) };
            set_window(driver, 1280.0f, 800.0f);
            run(driver, command_ids::judgment);
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const link { frame->tree->find({ kind_button, u8"help-open-logs" }) };
            WSC_CHECK(link != nullptr && luil::access_info_of(*link).enabled);
            driver.stop_workers();
        }
        cleaner_driver driver { cleaner_options {} };
        set_window(driver, 1280.0f, 800.0f);
        run(driver, command_ids::judgment);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const link { frame->tree->find({ kind_button, u8"help-open-logs" }) };
            WSC_CHECK(link != nullptr && luil::access_info_of(*link).enabled == false);
        }
        driver.handle(luil::app_message { close_help_intent {} });
        // 명령 찾기·메뉴로 부르면 "아직 기록이 없다"가 아니라 남기지 못하는 까닭을 말한다.
        run(driver, command_ids::open_logs);
        WSC_CHECK(driver.state().toasts.empty() == false && driver.state().toasts.back().text == u8"설정 파일 위치를 몰라 로그를 남기지 못합니다");
        driver.stop_workers();
    }

    WSC_TEST("fix: 단축키 탭은 빠졌던 줄을 보이고, 꼬리·메뉴 막대 줄의 키를 명령 표와 메뉴 막대에서 짓는다")
    {
        // 메뉴 막대 접근 키는 막대 항목에서 짓는다.
        std::u8string expected {};
        for (const luil::menu_bar_item_config& item : menu_bar_items(app_state {}))
        {
            if (item.access_key == 0)
                continue;
            if (expected.empty() == false)
                expected += u8" · ";
            expected += static_cast<char8_t>(item.access_key >= U'a' && item.access_key <= U'z' ? item.access_key - U'a' + U'A' : item.access_key);
        }
        WSC_CHECK(menu_access_keys_text() == expected);
        WSC_CHECK(expected.empty() == false);
        bool menu_bar_row { false };
        std::set<std::u8string> ids {};
        for (const help_key_group& group : help_key_groups())
        {
            for (const help_key_row& row : group.rows)
            {
                ids.insert(row.id);
                if (row.id == u8"local.menu-bar")
                    menu_bar_row = row.sub == u8"Alt+" + expected + u8"로 그 메뉴를 바로 엽니다";
            }
        }
        WSC_CHECK(menu_bar_row);
        for (const std::u8string_view id : { u8"local.treemap-double", u8"local.table-fold", u8"local.table-type" })
            WSC_CHECK(ids.contains(std::u8string { id }));

        // 꼬리의 명령 찾기 키는 명령 표의 글이다.
        const help_scratch folder { L"wsc-fix-help-footer" };
        cleaner_driver driver { options_in(folder) };
        set_window(driver, 1280.0f, 800.0f);
        run(driver, command_ids::shortcuts);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const note { frame->tree->find({ kind_label, u8"help-footer-note" }) };
            WSC_CHECK(note != nullptr && note->accessibility().name == u8"단축키가 없는 명령도 명령 찾기(" + command_shortcut_text(command_ids::palette) + u8")로 찾아 실행할 수 있습니다.");
        }
        driver.stop_workers();
    }
}
