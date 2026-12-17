#include "test_support.h"

#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/rules_editor.h"
#include "presentation/workspace_view_model.h"
#include "presentation/views/main_view.h"
#include "presentation/views/result_card.h"
#include "presentation/views/rules_dialog.h"

#include "domain/size_format.h"

#include "luil/ui/accessibility.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/message_box.h"
#include "luil/ui/text_block.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"

#include <windows.h>
#include <sddl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <process.h>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

// 접근성·대화상자 공통의 test다: 크기 지도 칸·표 행·체크 상자·아이콘 단추·영역의 보조 기술 이름, 대화상자 크기(창 최소·배율
// 1.5·2.0), 대화상자를 닫으면 연 자리로 돌아가는 초점(단추·상세 카드·우클릭 메뉴·단축키·메뉴 막대·대화상자 사이), 확인의 Enter,
// 패턴 검사(붙여 넣은 절대 경로, 절반을 넘게 맞는 패턴, 칸을 떠날 때 보이는 오류), 이름 칸 placeholder.
namespace wsc {
    namespace {
        class access_scratch
        {
        public:
            explicit access_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            access_scratch(const access_scratch&) = delete;
            access_scratch& operator=(const access_scratch&) = delete;

            ~access_scratch()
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

        bool apply_dacl(const std::wstring& path, const wchar_t* sddl)
        {
            PSECURITY_DESCRIPTOR descriptor { nullptr };
            if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &descriptor, nullptr))
                return false;
            const bool applied { SetFileSecurityW(path.c_str(), DACL_SECURITY_INFORMATION, descriptor) != FALSE };
            LocalFree(descriptor);
            return applied;
        }

        // 잠근 폴더다(못 연 폴더 목록을 띄운다). 소멸할 때 되돌린다.
        class locked_folder
        {
        public:
            explicit locked_folder(std::filesystem::path path)
                : path_ { std::move(path) }
            {
                std::error_code error {};
                std::filesystem::create_directories(path_, error);
                locked_ = apply_dacl(path_.native(), L"D:P(D;OICI;FA;;;WD)");
            }

            locked_folder(const locked_folder&) = delete;
            locked_folder& operator=(const locked_folder&) = delete;

            ~locked_folder()
            {
                static_cast<void>(apply_dacl(path_.native(), L"D:P(A;OICI;FA;;;WD)"));
            }

            [[nodiscard]] bool locked() const noexcept
            {
                return locked_;
            }

        private:
            std::filesystem::path path_ {};
            bool locked_ { false };
        };

        void put_file(const std::filesystem::path& path, const std::string_view text)
        {
            std::error_code error {};
            std::filesystem::create_directories(path.parent_path(), error);
            std::ofstream stream { path, std::ios::binary };
            stream << text;
        }

        // CMake 작업 영역 하나다. .vs는 확실 후보, .git은 보호, out\gen은 짐작 후보다. 폴더가 여럿이라 "*"의 모수가 5를 넘는다.
        void make_workspace(const std::filesystem::path& root)
        {
            put_file(root / L"CMakeLists.txt", "project(app)");
            put_file(root / L".git" / L"HEAD", "ref: refs/heads/main");
            put_file(root / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
            put_file(root / L"a" / L"__pycache__" / L"x.pyc", std::string(4000, 'x'));
            put_file(root / L"b" / L"__pycache__" / L"y.pyc", std::string(3000, 'y'));
            put_file(root / L"out" / L"gen" / L"app.bin", std::string(6000, 'a'));
            put_file(root / L"src" / L"main.cpp", "int main() {}");
            put_file(root / L"docs" / L"readme.md", "# docs");
        }

        [[nodiscard]] bool settle(cleaner_driver& driver, const std::function<bool(const app_state&)>& done)
        {
            for (int round { 0 }; round < 1000; ++round)
            {
                driver.handle(luil::app_message { relay_drain_intent {} });
                driver.tick(std::chrono::steady_clock::now() + std::chrono::seconds { 1 });
                if (done(driver.state()))
                    return true;
                std::this_thread::sleep_for(std::chrono::milliseconds { 10 });
            }
            return false;
        }

        [[nodiscard]] bool open_and_wait(cleaner_driver& driver, const std::filesystem::path& root)
        {
            driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()) } });
            return settle(driver, [](const app_state& state)
            {
                return state.stage == app_stage::main && state.classes != nullptr && state.row_items != nullptr;
            });
        }

        [[nodiscard]] bool rules_preview_ready(const app_state& state)
        {
            return state.rules.has_value()
                && state.rules->preview != nullptr
                && state.rules->preview_revision == state.rules->draft_revision
                ;
        }

        void run(cleaner_driver& driver, const std::u8string_view id)
        {
            driver.handle(luil::app_message { run_command_intent { std::u8string { id } } });
        }

        void set_window(cleaner_driver& driver, const float width, const float height, const float scale = 1.0f)
        {
            driver.handle(luil::app_message { metrics_intent { width, height, scale } });
        }

        void deliver(cleaner_driver& driver, const std::vector<luil::input_action>& actions)
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    driver.handle(*message);
            }
        }

        [[nodiscard]] const luil::ui_element* find_owner(const luil::ui_element& element, const std::u8string_view owner)
        {
            if (element.id().owner == owner)
                return &element;
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
            {
                if (const luil::ui_element* const found { find_owner(*child, owner) }; found != nullptr)
                    return found;
            }
            return nullptr;
        }

        [[nodiscard]] std::u8string name_of(const luil::ui_tree& tree, const luil::ui_element_id& id)
        {
            const luil::ui_element* const element { tree.find(id) };
            return element == nullptr ? std::u8string { u8"<없음>" } : element->accessibility().name;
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

        // 새 frame에서 그 자리에 초점을 세우고(없으면 대화상자의 진입 자리) 키 하나를 넣는다. 정책(cleaner_policy)을 거친다.
        void press_at(cleaner_driver& driver, const std::optional<luil::ui_element_id>& at, const luil::key_code key, const bool control = false)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            if (at.has_value())
                static_cast<void>(controller.process(luil::access_focus_event { *at, {}, {} }));
            luil::key_pressed_event event {};
            event.key = key;
            event.control = control;
            deliver(driver, controller.process(event));
        }

        // 지금 frame이 청하는 초점 자리다. 청하지 않으면 빈 id다.
        [[nodiscard]] luil::ui_element_id requested_focus(cleaner_driver& driver)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->focus.has_value() == false)
                return {};
            return frame->focus->target;
        }

        // 크기 지도·표·우클릭 메뉴에서 그 명령을 고른다. 메뉴 항목의 Invoke(보조 기술의 누름)로 낸다.
        [[nodiscard]] bool pick_menu_item(cleaner_driver& driver, const std::u8string_view popup_id, const std::u8string_view command)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const auto popup { std::ranges::find_if(frame->popups, [popup_id](const luil::ui_popup& item) { return item.id == popup_id; }) };
            if (popup == frame->popups.end() || popup->tree == nullptr)
                return false;
            const luil::ui_element* const item { popup->tree->find({ luil::ui_element_kind::menu_item, std::u8string { command } }) };
            if (item == nullptr)
                return false;
            const std::optional<std::vector<luil::input_action>> actions { item->access_actions({ .command = luil::access_command::invoke }) };
            if (actions.has_value() == false)
                return false;
            deliver(driver, *actions);
            return true;
        }

        // 대화상자 몸(모달 판) 밖으로 나간 컨트롤의 owner다. 흘리는 칸(스크롤 영역·목록·표) 안은 흘려 보이므로 보지 않는다.
        void collect_outside(const luil::ui_element& element, const luil::rect_f& surface, std::u8string& offenders)
        {
            if (element.visible() == false)
                return;
            const luil::rect_f box { element.bounds() };
            if ((element.tab_stop() || element.interactive()) && box.width > 0.0f && box.height > 0.0f)
            {
                const bool inside { box.x >= surface.x - 0.5f && box.y >= surface.y - 0.5f && box.x + box.width <= surface.x + surface.width + 0.5f && box.y + box.height <= surface.y + surface.height + 0.5f };
                if (inside == false)
                    offenders += element.id().owner + u8" ";
            }
            const luil::ui_element_kind kind { element.id().kind };
            if (kind == luil::ui_element_kind::scroll_area || kind == luil::ui_element_kind::virtual_list || kind == luil::ui_element_kind::table)
                return;
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
                collect_outside(*child, surface, offenders);
        }

        void collect_hosts(const luil::ui_element& element, std::vector<const luil::ui_element*>& hosts)
        {
            if (element.id().kind == luil::ui_element_kind::modal_host)
                hosts.push_back(&element);
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
                collect_hosts(*child, hosts);
        }

        struct dialog_fit
        {
            std::size_t hosts { 0 };
            float width { 0.0f };
            float height { 0.0f };
            bool inside_window { true };
            // 창 밖으로 나간 판의 자리다(물리 픽셀). inside_window가 거짓일 때만 채우고, 실패 줄도 그때만 숫자를 적는다
            // (컨트롤만 판 밖이면 비어 있다).
            //  - 판이 여럿 나가면 마지막 판을 남긴다. 모달 host는 트리 차례로 모으므로 마지막이 맨 위에 뜬 판(대화상자 위의
            //    확인 상자)이다.
            luil::rect_f escaped {};
            std::u8string outside {};
            // 머리 닫기 단추의 접근 이름이다(툴팁이 곧 이름이다). 단축키를 넣지 않는다.
            std::vector<std::u8string> close_names {};
        };

        void collect_close_names(const luil::ui_element& element, std::vector<std::u8string>& names)
        {
            if (element.id().kind == luil::ui_element_kind::dialog_caption_close)
                names.push_back(element.accessibility().name);
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
                collect_close_names(*child, names);
        }

        // 떠 있는 모달마다 판이 창의 대화상자 자리(caption 아래) 안에 있고, 그 안의 컨트롤이 판 밖으로 나가지 않는지 본다.
        //  - width·height는 set_window가 넘긴 창 크기라 물리 픽셀이고, 요소 bounds도 물리 픽셀이다. 오른쪽·아래는 그대로 견준다.
        //    배율을 곱하면 배율 1.5·2.0에서 창보다 0.5·1배 넓은 자리까지 받아 검사가 빈다.
        //  - caption 높이 36만 논리 픽셀이라 배율을 곱한다.
        [[nodiscard]] dialog_fit check_dialogs(cleaner_driver& driver, const float width, const float height, const float scale)
        {
            dialog_fit fit {};
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr || frame->tree->root() == nullptr)
                return fit;
            std::vector<const luil::ui_element*> hosts {};
            collect_hosts(*frame->tree->root(), hosts);
            fit.hosts = hosts.size();
            for (const luil::ui_element* const host : hosts)
            {
                if (host->children().empty())
                    continue;
                const luil::rect_f surface { host->children().back()->bounds() };
                fit.width = std::max(fit.width, surface.width / scale);
                fit.height = std::max(fit.height, surface.height / scale);
                if (surface.x < -0.5f || surface.y < 36.0f * scale - 0.5f || surface.x + surface.width > width + 0.5f || surface.y + surface.height > height + 0.5f)
                {
                    fit.inside_window = false;
                    fit.escaped = surface;
                }
                collect_outside(*host->children().back(), surface, fit.outside);
                collect_close_names(*host->children().back(), fit.close_names);
            }
            return fit;
        }

        // check_dialogs가 찾은 실패를 한 줄로 적는다. 판 밖으로 나간 컨트롤 이름(outside)과, 판이 창 밖으로 나갔을 때만 그 판의
        // 자리(escaped)다.
        void print_fit_failure(const char* const name, const float width, const float height, const float scale, const dialog_fit& fit)
        {
            if (fit.outside.empty() && fit.inside_window)
                return;
            std::printf("  %s %.0fx%.0f@%.1f outside: %s", name, width, height, scale, reinterpret_cast<const char*>(fit.outside.c_str()));
            if (fit.inside_window == false)
            {
                std::printf(" escaped: %.1f %.1f %.1f %.1f"
                    , static_cast<double>(fit.escaped.x), static_cast<double>(fit.escaped.y), static_cast<double>(fit.escaped.width), static_cast<double>(fit.escaped.height)
                );
            }
            std::printf("\n");
        }

        struct body_fit
        {
            bool found { false };
            // 위에서 잰 본문 아래 끝 + 여백이 실제 첫 단추의 위와 맞는다. 본문이 잘렸거나(줄을 줄이면 단추가 올라간다) 아래 치수를
            // 옮겨 적은 값이 luil과 어긋나면 거짓이다.
            bool matches_buttons { false };
            bool inside { false };
            luil::rect_f body {};
            luil::rect_f surface {};
            std::size_t lines { 0 };
            float line_height { 0.0f };
        };

        // 확인 창(make_message_box) 본문 글의 자리다(물리 픽셀). 본문은 따로 선 요소가 없고 상자 요소(kind message_box, 접근 이름이
        // 본문)가 직접 그리므로, luil message_box_element.cpp의 배치(plan_box)를 공개 측정(measure_text_block)으로 다시 짓는다.
        //  - 치수는 그 파일의 값이다: 안쪽 여백 20, 글리프 칸 24 + 간격 12, 제목-본문 8, 제목 글자 +2. 글리프는 severity가 있을 때
        //    서는데, 이 시험의 두 확인 창은 경고다.
        //  - 드라이버는 배치에 배율만 넘기므로(측정기·치수 없음) 같은 문맥은 measure_context { .scale }이다.
        //  - 위에서 잰 값과 실제 첫 단추의 자리를 맞춰 보아, 옮겨 적은 치수가 낡으면 matches_buttons가 거짓이 된다.
        [[nodiscard]] body_fit measure_message_body(cleaner_driver& driver, const std::u8string_view owner, const std::u8string_view first_key, const std::u8string_view title, const float scale)
        {
            constexpr float padding { 20.0f };
            constexpr float text_left { padding + 24.0f + 12.0f };
            constexpr float title_body_gap { 8.0f };
            constexpr float title_extra_size { 2.0f };
            body_fit fit {};
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr)
                return fit;
            const luil::ui_element* const host { frame->tree->find({ luil::ui_element_kind::modal_host, std::u8string { owner } }) };
            const luil::ui_element* const box { frame->tree->find({ luil::ui_element_kind::message_box, std::u8string { owner } }) };
            const luil::ui_element* const button { frame->tree->find(luil::message_box_button_id(owner, first_key)) };
            if (host == nullptr || host->children().empty() || box == nullptr || button == nullptr)
                return fit;
            const std::u8string body_text { box->accessibility().name };
            if (body_text.empty())
                return fit;
            fit.found = true;
            fit.surface = host->children().back()->bounds();

            const luil::measure_context measure { .scale = scale };
            const luil::ui_metrics& metrics { measure.style_metrics() };
            const luil::rect_f slot { box->bounds() };
            const float text_width { slot.width / scale - text_left - padding };
            const luil::text_block_style title_style {
                .font = { .size = metrics.body_font_size + title_extra_size, .weight = metrics.font_weights.title }
                , .vertical = luil::text_vertical_align::top
                , .wrap = true
            };
            const luil::text_block_style body_style {
                .font = { .size = metrics.body_font_size, .weight = metrics.font_weights.body_text }
                , .vertical = luil::text_vertical_align::top
                , .wrap = true
            };
            const luil::text_block_layout title_layout { luil::measure_text_block(measure, title, title_style, text_width) };
            const luil::text_block_layout body_layout { luil::measure_text_block(measure, body_text, body_style, text_width) };
            const float body_top { padding + title_layout.height + title_body_gap };
            fit.body = { slot.x + text_left * scale, slot.y + body_top * scale, text_width * scale, body_layout.height * scale };
            fit.lines = body_layout.lines.size();
            fit.line_height = luil::text_block_line_height(body_style);
            fit.matches_buttons = std::abs(fit.body.y + fit.body.height + padding * scale - button->bounds().y) <= 0.5f * scale;
            fit.inside = fit.body.width > 0.0f
                && fit.body.height > 0.0f
                && fit.body.x >= fit.surface.x - 0.5f
                && fit.body.y >= fit.surface.y - 0.5f
                && fit.body.x + fit.body.width <= fit.surface.x + fit.surface.width + 0.5f
                && fit.body.y + fit.body.height <= fit.surface.y + fit.surface.height + 0.5f
            ;
            return fit;
        }
    }

    WSC_TEST("access: tiles, table rows and check boxes name their state, regions and icon buttons name their action")
    {
        // 묶음 표의 행: 작업 영역 기준 경로 + 끝에 작업 영역 이름. 보호 행은 이유를 한 번만 읽는다(묶음 이름표는 "경로 — 이유"다).
        {
            artifact_row row {};
            row.key = u8"ws-a\\build\\vs2026";
            row.label = row.key;
            row.workspace = u8"ws-a";
            row.workspace_label = u8"build\\vs2026";
            row.bytes = 1024;
            row.grade = confidence::certain;
            row.cost = regen_cost::r1_rebuild;
            row.rule_id = u8"CM-01";
            WSC_CHECK(row_access_name(row) == u8"ws-a\\build\\vs2026, 1.0 KB, 등급 C, 비용 R1, 규칙 CM-01");
            WSC_CHECK(row_access_name(row, u8"ws-a") == u8"build\\vs2026, 1.0 KB, 등급 C, 비용 R1, 규칙 CM-01, ws-a");
            artifact_row guarded { row };
            guarded.key = u8"ws-a\\.git";
            guarded.label = u8"ws-a\\.git — git 메타데이터";
            guarded.workspace_label = u8".git — git 메타데이터";
            guarded.grade = confidence::protected_;
            guarded.rule_id = u8"PR-01";
            WSC_CHECK(row_access_name(guarded, u8"ws-a") == u8".git, 1.0 KB, 등급 P, git 메타데이터, 규칙 PR-01, ws-a");
        }

        const access_scratch folder { L"wsc-access-names" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        if (driver.state().rows == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const artifact_row* const vs { find_row(*driver.state().rows, u8".vs") };
        WSC_CHECK(vs != nullptr && vs->checkable);
        if (vs == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::u8string size { format_bytes(vs->bytes) };
        const std::u8string letter { confidence_letter(vs->grade) };

        // 표 행 이름: "<상대 경로>, <크기>, 등급 C, 비용 R1, 규칙 VS-03". 글자 탐색은 앞부분 일치라 경로가 맨 앞이다.
        const std::u8string expected_row { u8".vs, " + size + u8", 등급 " + letter + u8", 비용 " + std::u8string { regen_cost_label(vs->cost) } + u8", 규칙 " + vs->rule_id };
        const auto item { std::ranges::find_if(*driver.state().row_items, [](const luil::virtual_list_item& value) { return value.key == u8".vs"; }) };
        WSC_CHECK(item != driver.state().row_items->end() && item->label == expected_row);
        WSC_CHECK(row_access_name(*vs) == expected_row);
        // 보호 행은 비용 대신 보호 이유다.
        if (const artifact_row* const git { find_row(*driver.state().rows, u8".git") }; git != nullptr)
        {
            const std::u8string name { row_access_name(*git) };
            WSC_CHECK(name.starts_with(u8".git, ") && name.find(u8", 등급 P, ") != std::u8string::npos && name.find(u8"비용") == std::u8string::npos);
        }

        driver.handle(luil::app_message { select_node_intent { u8".vs" } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_tree& tree { *frame->tree };
            // 칸: "이름 크기, 등급(글자)". 체크했으면 끝에 "체크됨".
            const std::u8string tile { name_of(tree, { kind_tile, u8".vs" }) };
            const bool checked { driver.state().checked.contains(u8".vs") };
            WSC_CHECK(tile.starts_with(u8".vs " + size + u8", "));
            WSC_CHECK(tile.find(u8"(" + letter + u8")") != std::u8string::npos);
            WSC_CHECK(tile.ends_with(u8", 체크됨") == checked);
            // 체크 상자: "<이름> 체크".
            const luil::ui_element* const row_check { find_owner(*tree.root(), u8"artifact-check:.vs") };
            WSC_CHECK(row_check != nullptr && row_check->accessibility().name == u8".vs 체크");
            const luil::ui_element* const detail_check { find_owner(*tree.root(), u8"detail-check") };
            WSC_CHECK(detail_check != nullptr && detail_check->accessibility().name == u8".vs 체크");
            // 아이콘 단추: 이름은 동작, 툴팁은 이름 + 단축키.
            const luil::ui_element* const copy { tree.find({ kind_button, u8"detail-copy" }) };
            WSC_CHECK(copy != nullptr && copy->accessibility().name == u8"경로 복사" && copy->tooltip() == u8"경로 복사 (Ctrl+Shift+C)");
            WSC_CHECK(name_of(tree, { kind_button, u8"detail-reveal" }) == u8"탐색기에서 보기");
            WSC_CHECK(name_of(tree, { kind_button, u8"tool-rules" }) == u8"규칙·예외 관리");
            WSC_CHECK(name_of(tree, { kind_button, u8"tool-settings" }) == u8"설정");
            WSC_CHECK(name_of(tree, { kind_button, u8"sidebar-collapse" }) == u8"<없음>" || name_of(tree, { kind_button, u8"sidebar-collapse" }) == u8"작업 영역 목록 접기");
            // 영역: 범례 = "분류 강조", 상세 카드 = "선택한 항목"(묶음으로 서야 이름이 남는다).
            const luil::ui_element* const legend { tree.find({ kind_layout, u8"legend-region" }) };
            WSC_CHECK(legend != nullptr && legend->accessibility().role == luil::access_role::group && legend->accessibility().name == u8"분류 강조");
            const luil::ui_element* const detail { tree.find({ kind_layout, u8"detail-region" }) };
            WSC_CHECK(detail != nullptr && detail->accessibility().role == luil::access_role::group && detail->accessibility().name == u8"선택한 항목");
            // 보호 칸: "이름 크기, 보호".
            if (const luil::ui_element* const git { tree.find({ kind_tile, u8".git" }) }; git != nullptr)
                WSC_CHECK(git->accessibility().name.ends_with(u8", 보호"));
        }

        // 체크를 뒤집으면 칸 이름 끝의 "체크됨"이 따라간다.
        const bool before { driver.state().checked.contains(u8".vs") };
        driver.handle(luil::app_message { toggle_check_intent { u8".vs" } });
        WSC_CHECK(driver.state().checked.contains(u8".vs") != before);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(name_of(*frame->tree, { kind_tile, u8".vs" }).ends_with(u8", 체크됨") == (before == false));
        }

        // 메뉴 막대 줄·탐색 막대·상세 카드·사이드바의 모든 단추 이름에는 단축키·꺼진 까닭이 들지 않는다(그것은 툴팁의 몫이다).
        // 글자 단추의 이름은 보이는 글 그대로라 "…"가 남는다("정리 후보로 지정…"). 아이콘 단추(도구 단추)는 위에서 따로 본다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            std::u8string offenders {};
            const std::function<void(const luil::ui_element&)> walk = [&](const luil::ui_element& element)
            {
                if (element.id().kind == kind_button && element.visible())
                {
                    const std::u8string name { element.accessibility().name };
                    if (name.empty() || name.find(u8" (") != std::u8string::npos || name.find(u8" — ") != std::u8string::npos)
                        offenders += element.id().owner + u8"=" + name + u8"; ";
                }
                for (const std::unique_ptr<luil::ui_element>& child : element.children())
                    walk(*child);
            };
            walk(*frame->tree->root());
            WSC_CHECK(offenders.empty());
            if (offenders.empty() == false)
                std::printf("  button names with shortcut or reason: %s\n", reinterpret_cast<const char*>(offenders.c_str()));
        }
        driver.stop_workers();
    }

    WSC_TEST("access: every dialog fits the minimum window and scale 1.5 and 2.0 with its buttons inside")
    {
        const access_scratch folder { L"wsc-access-dialogs" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        const locked_folder locked { root / L"locked" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        driver.handle(luil::app_message { select_node_intent { u8"src" } });

        struct opener
        {
            const char* name;
            std::function<void()> open;
            modal_kind kind;
            // 기본 크기다. 높이 0은 내용에 맞춘다(창이 크면 더 작다).
            float width;
            float height;
            float margin;
        };
        const std::vector<opener> openers {
            { "settings", [&driver] { run(driver, command_ids::settings); }, modal_kind::settings, 864.0f, 648.0f, 16.0f }
            , { "rules", [&driver] { run(driver, command_ids::manage_rules); }, modal_kind::rules, 0.0f, 0.0f, 16.0f }
            , { "quick-rule", [&driver] { run(driver, command_ids::mark_artifact); }, modal_kind::quick_rule, 0.0f, 0.0f, 16.0f }
            , { "quick-exclusion", [&driver] { run(driver, command_ids::mark_exclusion); }, modal_kind::quick_rule, 0.0f, 0.0f, 16.0f }
            , { "help", [&driver] { run(driver, command_ids::shortcuts); }, modal_kind::help, 0.0f, 0.0f, 16.0f }
            , { "help-judgment", [&driver] { run(driver, command_ids::judgment); }, modal_kind::help, 0.0f, 0.0f, 16.0f }
            , { "scan-errors", [&driver] { driver.handle(luil::app_message { notice_action_intent { u8"access-denied" } }); }, modal_kind::scan_errors, 0.0f, 0.0f, 16.0f }
            , { "confirm-delete", [&driver] { run(driver, command_ids::recycle); }, modal_kind::confirm_delete, 0.0f, 0.0f, 16.0f }
        };
        struct window_case
        {
            float width;
            float height;
            float scale;
        };
        std::string summary {};
        for (const window_case window : { window_case { 960.0f, 600.0f, 1.0f }, window_case { 1440.0f, 900.0f, 1.5f }, window_case { 1920.0f, 1200.0f, 2.0f }, window_case { 960.0f * 1.5f, 600.0f * 1.5f, 1.5f }, window_case { 960.0f * 2.0f, 600.0f * 2.0f, 2.0f } })
        {
            set_window(driver, window.width, window.height, window.scale);
            const float logical_width { window.width / window.scale };
            const float logical_height { window.height / window.scale };
            for (const opener& item : openers)
            {
                item.open();
                WSC_CHECK(driver.state().modal == item.kind);
                if (driver.state().modal != item.kind)
                {
                    std::printf("  dialog did not open: %s\n", item.name);
                    continue;
                }
                const auto measure = [&](const char* name, const float margin)
                {
                    const dialog_fit fit { check_dialogs(driver, window.width, window.height, window.scale) };
                    WSC_CHECK(fit.hosts >= 1);
                    WSC_CHECK(fit.inside_window);
                    WSC_CHECK(fit.outside.empty());
                    for (const std::u8string& close : fit.close_names)
                        WSC_CHECK(close == u8"닫기");
                    // 크기 = min(기본, 창 폭 − 32) × min(기본, 창 높이 − 36 − 2·여백)
                    WSC_CHECK(fit.width <= logical_width - 32.0f + 0.5f);
                    WSC_CHECK(fit.height <= logical_height - 36.0f - margin * 2.0f + 0.5f);
                    print_fit_failure(name, window.width, window.height, window.scale, fit);
                    summary += std::string { name } + "@" + std::to_string(static_cast<int>(logical_width)) + "x" + std::to_string(static_cast<int>(window.scale * 10.0f))
                        + "=" + std::to_string(static_cast<int>(fit.width + 0.5f)) + "x" + std::to_string(static_cast<int>(fit.height + 0.5f)) + " "
                    ;
                };
                measure(item.name, item.margin);
                // 창이 최소 크기일 때 두 대화상자 모두 위아래에 여백을 남긴다.
                if (window.scale == 1.0f && item.kind == modal_kind::rules)
                {
                    const dialog_fit fit { check_dialogs(driver, window.width, window.height, window.scale) };
                    WSC_CHECK(std::abs(fit.width - 928.0f) < 1.0f && std::abs(fit.height - 532.0f) < 1.0f);
                }
                if (window.scale == 1.0f && item.kind == modal_kind::settings)
                {
                    const dialog_fit fit { check_dialogs(driver, window.width, window.height, window.scale) };
                    WSC_CHECK(std::abs(fit.width - item.width) < 1.0f && std::abs(fit.height - std::min(item.height, logical_height - 36.0f - 2.0f * item.margin)) < 1.0f);
                }
                // 바꾼 것이 있는 규칙·예외 관리는 닫기([취소]·Esc) 전에, 쓴 글이 있는 빠른 지정은 창 닫기 요청에 묻는다. 그 확인
                // 상자도 창 안이다.
                if (item.kind == modal_kind::rules)
                {
                    driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
                    driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::insert, .text = u8"zz-out" } } });
                    driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
                    WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->confirm_close);
                    measure("rules-confirm", 16.0f);
                    driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
                }
                else if (item.kind == modal_kind::quick_rule)
                {
                    driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_quick_note, .command = luil::text::text_edit_command::insert, .text = u8"메모" } } });
                    driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_quick_name, .command = luil::text::text_edit_command::insert, .text = u8"이름" } } });
                    // 빠른 지정의 [취소]·Esc는 쓴 글이 있어도 묻지 않고 닫는다(close_quick). 묻는 상자는 창 닫기 요청만 띄운다.
                    driver.handle(luil::app_message { window_close_request_intent {} });
                    WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->confirm_close);
                    measure("quick-confirm", 16.0f);
                    // 창 닫기 요청은 끝내기 표시(exit_after_close_)를 켠다. [버리기](discard)로 닫으면 앱 끝내기가 나가므로
                    // [취소](keep)로 대화상자에 돌아간다 — settle_window_close가 표시를 끈다. 대화상자는 아래 Esc가 닫는다.
                    //  - 시험의 relay는 host에 묶이지 않아 끝내기 명령을 받지 못한다(post_ui_command가 거짓). 그래서 묻는 상자가
                    //    걷히고 앱이 끝나지 않았는지를 본다.
                    driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::keep } });
                    WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
                    WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->confirm_close == false);
                    WSC_CHECK(driver.shutdown_completed() == false);
                }
                press_at(driver, std::nullopt, luil::key_code::escape);
                if (driver.state().modal != modal_kind::none)
                    press_at(driver, std::nullopt, luil::key_code::escape);
                WSC_CHECK(driver.state().modal == modal_kind::none);
                if (driver.state().modal != modal_kind::none)
                    std::printf("  dialog did not close: %s\n", item.name);
            }
        }
        std::printf("  dialog sizes: %s\n", summary.c_str());
        driver.stop_workers();
    }

    namespace {
        // 공유 없이 열어 둔 설정 파일이다(백업·동기화·다른 프로그램이 잡고 있음). 시험이 어디서 끝나든 소멸할 때 놓는다.
        class held_file
        {
        public:
            explicit held_file(const std::filesystem::path& path)
                : handle_ { CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) }
            {
            }

            held_file(const held_file&) = delete;
            held_file& operator=(const held_file&) = delete;

            ~held_file()
            {
                release();
            }

            [[nodiscard]] bool held() const noexcept
            {
                return handle_ != INVALID_HANDLE_VALUE;
            }

            void release() noexcept
            {
                if (handle_ != INVALID_HANDLE_VALUE)
                    CloseHandle(handle_);
                handle_ = INVALID_HANDLE_VALUE;
            }

        private:
            HANDLE handle_ { INVALID_HANDLE_VALUE };
        };
    }

    WSC_TEST("access: 설정 경고의 닫기 확인 창과 [다시 읽기] 물음도 창 최소 크기와 배율 1.5·2.0에서 단추까지 창 안에 든다")
    {
        const access_scratch folder { L"wsc-access-settings-confirms" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        // 깨져 옮긴 실행 둘(이름이 짧음·긺)과 읽지 못한 실행 하나다. 서로의 .bad를 보지 않게 설정 폴더를 가른다.
        const std::u8string long_name { u8"a-very-long-settings-file-name-for-wrap-check.json" };
        const std::filesystem::path short_path { folder.path() / L"short" / L"settings.json" };
        const std::filesystem::path long_path { folder.path() / L"long" / std::filesystem::path { long_name } };
        const std::filesystem::path locked_path { folder.path() / L"locked" / L"settings.json" };
        put_file(short_path, "{ broken");
        put_file(long_path, "{ broken");
        put_file(locked_path, "{}");
        held_file held { locked_path };
        WSC_CHECK(held.held());

        const auto options_for = [](const std::filesystem::path& path)
        {
            cleaner_options options {};
            options.settings_path = path.native();
            return options;
        };
        cleaner_driver short_driver { options_for(short_path) };
        cleaner_driver long_driver { options_for(long_path) };
        cleaner_driver locked_driver { options_for(locked_path) };
        WSC_CHECK(short_driver.state().settings_issue == settings_trouble::damaged_moved);
        WSC_CHECK(long_driver.state().settings_issue == settings_trouble::damaged_moved);
        WSC_CHECK(long_driver.state().settings_bad_name == long_name + u8".bad");
        WSC_CHECK(locked_driver.state().settings_issue == settings_trouble::unreadable);
        for (cleaner_driver* const driver : { &short_driver, &long_driver, &locked_driver })
        {
            set_window(*driver, 1280.0f, 800.0f);
            WSC_CHECK(open_and_wait(*driver, root));
        }

        // [다시 읽기]가 먼저 묻게 이번 실행의 규칙 하나를 바꾼다(빠른 지정으로 예외 저장). 다시 판정하는 동안에는 [다시 읽기]를
        // 받지 않으므로 판정이 올 때까지 기다린다. 파일은 잠긴 채라 물음에 [취소]로만 답하면 읽지 않는다.
        locked_driver.handle(luil::app_message { select_node_intent { u8"b\\__pycache__" } });
        run(locked_driver, command_ids::mark_exclusion);
        WSC_CHECK(locked_driver.state().modal == modal_kind::quick_rule);
        {
            const std::shared_ptr<const classification> before { locked_driver.state().classes };
            locked_driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
            WSC_CHECK(locked_driver.state().modal == modal_kind::none);
            WSC_CHECK(settle(locked_driver, [&before](const app_state& state) { return state.classes != before && state.row_items != nullptr; }));
        }

        struct confirm_case
        {
            const char* name;
            cleaner_driver* driver;
            modal_kind kind;
            std::u8string_view owner;
            std::u8string_view first_key;
            std::u8string_view second_key;
            // 본문 자리를 다시 지을 때 제목 높이가 필요하다(main_view.cpp의 확인 창 제목).
            std::u8string_view title;
        };
        const std::vector<confirm_case> cases {
            { "close", &short_driver, modal_kind::settings_warning_close, settings_close_confirm_owner, settings_close_cancel_key, settings_close_accept_key, u8"경고를 닫고 처음 체크를 켤까요?" }
            , { "close-long", &long_driver, modal_kind::settings_warning_close, settings_close_confirm_owner, settings_close_cancel_key, settings_close_accept_key, u8"경고를 닫고 처음 체크를 켤까요?" }
            , { "reload", &locked_driver, modal_kind::settings_reload, u8"settings-reload-confirm", u8"keep", u8"reload", u8"설정 파일을 다시 읽을까요?" }
        };
        struct window_case
        {
            float width;
            float height;
            float scale;
        };
        std::string summary {};
        for (const window_case window : { window_case { 960.0f, 600.0f, 1.0f }, window_case { 1440.0f, 900.0f, 1.5f }, window_case { 1920.0f, 1200.0f, 2.0f }, window_case { 960.0f * 1.5f, 600.0f * 1.5f, 1.5f }, window_case { 960.0f * 2.0f, 600.0f * 2.0f, 2.0f } })
        {
            const float logical_width { window.width / window.scale };
            const float logical_height { window.height / window.scale };
            // 내용에 맞춘 높이가 자리(창 높이 − 36 − 2·여백 16)에 잘리면 본문 줄이 깎인다. 잘리지 않았어야 본문이 다 든다.
            const float room { logical_height - 36.0f - 16.0f * 2.0f };
            float short_height { 0.0f };
            for (const confirm_case& item : cases)
            {
                cleaner_driver& driver { *item.driver };
                set_window(driver, window.width, window.height, window.scale);
                if (item.kind == modal_kind::settings_warning_close)
                    driver.handle(luil::app_message { request_settings_warning_close_intent {} });
                else
                    driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
                WSC_CHECK(driver.state().modal == item.kind);
                if (driver.state().modal != item.kind)
                {
                    std::printf("  confirm did not open: %s\n", item.name);
                    continue;
                }
                const dialog_fit fit { check_dialogs(driver, window.width, window.height, window.scale) };
                WSC_CHECK(fit.hosts >= 1);
                WSC_CHECK(fit.inside_window);
                WSC_CHECK(fit.outside.empty());
                WSC_CHECK(fit.width <= std::min(360.0f, logical_width - 32.0f) + 0.5f);
                WSC_CHECK(fit.height < room - 0.5f);
                {
                    // 두 단추가 다 서 있다(빠진 단추는 collect_outside가 보지 못한다).
                    const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                    WSC_CHECK(frame->tree->find(luil::message_box_button_id(item.owner, item.first_key)) != nullptr);
                    WSC_CHECK(frame->tree->find(luil::message_box_button_id(item.owner, item.second_key)) != nullptr);
                }
                {
                    // 본문 글도 판 안에 든다(collect_outside는 컨트롤만 본다). 본문은 상자 요소가 직접 그려 자리를 다시 짓는다.
                    const body_fit body { measure_message_body(driver, item.owner, item.first_key, item.title, window.scale) };
                    WSC_CHECK(body.found);
                    WSC_CHECK(body.matches_buttons);
                    WSC_CHECK(body.inside);
                    WSC_CHECK(body.lines >= 1);
                    std::printf("  %s %.0fx%.0f@%.1f body %.1f %.1f %.1f %.1f in surface %.1f %.1f %.1f %.1f: height %.1f / line %.1f = %zu lines%s\n", item.name, window.width, window.height, window.scale
                        , static_cast<double>(body.body.x), static_cast<double>(body.body.y), static_cast<double>(body.body.width), static_cast<double>(body.body.height)
                        , static_cast<double>(body.surface.x), static_cast<double>(body.surface.y), static_cast<double>(body.surface.width), static_cast<double>(body.surface.height)
                        , static_cast<double>(body.body.height / window.scale), static_cast<double>(body.line_height), body.lines
                        , body.matches_buttons ? "" : " (button mismatch)"
                    );
                }
                print_fit_failure(item.name, window.width, window.height, window.scale, fit);
                // 긴 이름은 본문이 더 많은 줄로 바뀌어 짧은 이름보다 낮지 않다.
                if (item.driver == &short_driver)
                    short_height = fit.height;
                else if (item.driver == &long_driver)
                    WSC_CHECK(fit.height >= short_height - 0.5f);
                summary += std::string { item.name } + "@" + std::to_string(static_cast<int>(logical_width)) + "x" + std::to_string(static_cast<int>(window.scale * 10.0f))
                    + "=" + std::to_string(static_cast<int>(fit.width + 0.5f)) + "x" + std::to_string(static_cast<int>(fit.height + 0.5f)) + " "
                ;
                if (item.kind == modal_kind::settings_warning_close)
                    driver.handle(luil::app_message { settings_warning_close_answer_intent { false } });
                else
                    driver.handle(luil::app_message { settings_reload_answer_intent { false } });
                WSC_CHECK(driver.state().modal == modal_kind::none);
            }
        }
        std::printf("  settings confirm sizes: %s\n", summary.c_str());
        // [취소]로만 답했으니 경고와 읽지 못함은 그대로다.
        WSC_CHECK(short_driver.state().settings_issue == settings_trouble::damaged_moved);
        WSC_CHECK(locked_driver.state().settings_issue == settings_trouble::unreadable);
        short_driver.stop_workers();
        long_driver.stop_workers();
        locked_driver.stop_workers();
        held.release();
    }

    WSC_TEST("access: closing a dialog returns focus to where it was opened, or the nearest place when that is gone")
    {
        const access_scratch folder { L"wsc-access-focus" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        const locked_folder locked { root / L"locked" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        const luil::ui_element_id artifacts { luil::ui_element_kind::virtual_list, u8"artifacts" };
        const luil::ui_element_id treemap { kind_treemap, u8"treemap" };
        const auto close_with_escape = [&driver]
        {
            press_at(driver, std::nullopt, luil::key_code::escape);
            WSC_CHECK(driver.state().modal == modal_kind::none);
        };

        // 메뉴 막대 줄의 도구 단추로 열었다 → 그 단추.
        WSC_CHECK(click(driver, { kind_button, u8"tool-rules" }));
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        close_with_escape();
        WSC_CHECK(requested_focus(driver) == luil::ui_element_id(kind_button, u8"tool-rules"));
        WSC_CHECK(click(driver, { kind_button, u8"tool-settings" }));
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        close_with_escape();
        WSC_CHECK(requested_focus(driver) == luil::ui_element_id(kind_button, u8"tool-settings"));

        // 설정 ▸ "관리…"로 규칙·예외 관리로 옮겨 갔다 → 처음 연 자리(설정 단추)다. tool-rules가 아니다.
        WSC_CHECK(click(driver, { kind_button, u8"tool-settings" }));
        driver.handle(luil::app_message { settings_manage_rules_intent {} });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        close_with_escape();
        WSC_CHECK(requested_focus(driver) == luil::ui_element_id(kind_button, u8"tool-settings"));

        // 상세 카드의 "정리 후보로 지정…"으로 열었다 → 그 단추.
        driver.handle(luil::app_message { select_node_intent { u8"src" } });
        WSC_CHECK(click(driver, { kind_button, u8"detail-mark-artifact" }));
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        close_with_escape();
        WSC_CHECK(requested_focus(driver) == luil::ui_element_id(kind_button, u8"detail-mark-artifact"));

        // 표 행의 우클릭 메뉴로 열었다 → 표 목록. 크기 지도 칸의 우클릭 메뉴 → 크기 지도.
        driver.handle(luil::app_message { open_node_menu_intent { u8"out\\gen", 100.0f, 100.0f, u8"out\\gen" } });
        WSC_CHECK(pick_menu_item(driver, u8"node-menu", command_ids::mark_exclusion));
        driver.handle(luil::app_message { close_node_menu_intent {} });
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        close_with_escape();
        WSC_CHECK(requested_focus(driver) == artifacts);
        driver.handle(luil::app_message { open_node_menu_intent { u8"src", 100.0f, 100.0f } });
        WSC_CHECK(pick_menu_item(driver, u8"node-menu", command_ids::mark_artifact));
        driver.handle(luil::app_message { close_node_menu_intent {} });
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        close_with_escape();
        WSC_CHECK(requested_focus(driver) == treemap);

        // 단축키(Ctrl+E)를 표 목록에서 쳤다 → 표 목록. 정책이 그때의 초점을 싣는다.
        driver.handle(luil::app_message { table_pick_intent { u8"out\\gen" } });
        press_at(driver, artifacts, luil::key_code::key_e, true);
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        close_with_escape();
        WSC_CHECK(requested_focus(driver) == artifacts);

        // 메뉴 막대·명령 찾기는 연 자리를 모른다 → 마지막으로 고른 영역. 크기 지도에서 고른 뒤 도움말을 메뉴로 열었다.
        driver.handle(luil::app_message { select_node_intent { u8"src" } });
        run(driver, command_ids::shortcuts);
        WSC_CHECK(driver.state().modal == modal_kind::help);
        close_with_escape();
        WSC_CHECK(requested_focus(driver) == treemap);
        driver.handle(luil::app_message { table_pick_intent { u8"out\\gen" } });
        run(driver, command_ids::manage_rules);
        close_with_escape();
        WSC_CHECK(requested_focus(driver) == artifacts);

        // 요약 막대의 "휴지통으로 이동…" → 그 단추(Enter는 기본 단추 "취소"라 지우지 않고 닫는다).
        WSC_CHECK(driver.state().checked.empty() == false);
        WSC_CHECK(click(driver, { kind_button, u8"summary-trash" }));
        WSC_CHECK(driver.state().modal == modal_kind::confirm_delete);
        const std::set<std::u8string> checked_before { driver.state().checked };
        press_at(driver, std::nullopt, luil::key_code::enter);
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(driver.state().checked == checked_before);
        WSC_CHECK(requested_focus(driver) == luil::ui_element_id(kind_button, u8"summary-trash"));

        // 연 자리가 꺼졌다(체크를 모두 풀어 휴지통 단추가 꺼짐) → 그 영역의 다음 자리를 건너 마지막으로 고른 곳 쪽으로 간다.
        WSC_CHECK(click(driver, { kind_button, u8"summary-trash" }));
        WSC_CHECK(driver.state().modal == modal_kind::confirm_delete);
        press_at(driver, std::nullopt, luil::key_code::escape);
        run(driver, command_ids::uncheck_all);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const trash { frame->tree->find({ kind_button, u8"summary-trash" }) };
            WSC_CHECK(trash == nullptr || trash->enabled() == false);
        }
        driver.handle(luil::app_message { open_rules_intent { .tab = rules_tab::conditions, .select = {}, .origin = { kind_button, u8"summary-trash" }, .origin_pane = u8"pane-summary" } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        close_with_escape();
        const luil::ui_element_id fallback { requested_focus(driver) };
        WSC_CHECK(fallback.owner.empty() == false && fallback != luil::ui_element_id(kind_button, u8"summary-trash"));

        // 정보 막대 "목록 보기"로 연 못 연 폴더 목록 → 그 단추. Enter(초점이 "닫기")도 닫는다.
        const luil::ui_element_id notice { luil::ui_element_kind::info_bar_action, u8"notice-access-denied" };
        if (locked.locked())
        {
            WSC_CHECK(click(driver, notice));
            WSC_CHECK(driver.state().modal == modal_kind::scan_errors);
            press_at(driver, luil::ui_element_id { kind_button, u8"scan-errors-close" }, luil::key_code::enter);
            WSC_CHECK(driver.state().modal == modal_kind::none);
            WSC_CHECK(requested_focus(driver) == notice);
        }

        // 설정의 "닫기"에 초점이 있으면 Enter도 닫는다.
        WSC_CHECK(click(driver, { kind_button, u8"tool-settings" }));
        press_at(driver, luil::ui_element_id { kind_button, u8"settings-close" }, luil::key_code::enter);
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(requested_focus(driver) == luil::ui_element_id(kind_button, u8"tool-settings"));
        driver.stop_workers();
    }

    WSC_TEST("access: a pasted absolute path becomes relative to the scope workspace")
    {
        WSC_CHECK(relative_under(u8"C:\\ws\\out\\gen", u8"C:\\ws") == std::optional<std::u8string> { u8"out\\gen" });
        WSC_CHECK(relative_under(u8"c:/WS/out/gen/", u8"C:\\ws\\") == std::optional<std::u8string> { u8"out\\gen" });
        WSC_CHECK(relative_under(u8"\"C:\\ws\\tools\\bin\"", u8"C:\\ws") == std::optional<std::u8string> { u8"tools\\bin" });
        WSC_CHECK(relative_under(u8"C:\\ws", u8"C:\\ws").has_value() == false);
        WSC_CHECK(relative_under(u8"C:\\wsx\\out", u8"C:\\ws").has_value() == false);
        WSC_CHECK(relative_under(u8"D:\\other\\out", u8"C:\\ws").has_value() == false);
        WSC_CHECK(relative_under(u8"out\\gen", u8"C:\\ws").has_value() == false);
        WSC_CHECK(relative_under(u8"C:\\ws\\out", u8"").has_value() == false);
        // fix(검토 2 L): UNC·긴 경로 접두를 받고, "."·".." 마디를 접은 뒤 견준다.
        WSC_CHECK(relative_under(u8"\\\\server\\share\\ws\\out", u8"\\\\server\\share\\ws") == std::optional<std::u8string> { u8"out" });
        WSC_CHECK(relative_under(u8"\\\\?\\C:\\ws\\out\\gen", u8"C:\\ws") == std::optional<std::u8string> { u8"out\\gen" });
        WSC_CHECK(relative_under(u8"\\\\?\\UNC\\server\\share\\ws\\out", u8"\\\\server\\share\\ws") == std::optional<std::u8string> { u8"out" });
        WSC_CHECK(relative_under(u8"C:\\ws\\sub\\..\\out", u8"C:\\ws") == std::optional<std::u8string> { u8"out" });
        WSC_CHECK(relative_under(u8"C:\\ws\\.\\out", u8"C:\\ws") == std::optional<std::u8string> { u8"out" });
        WSC_CHECK(relative_under(u8"C:\\ws\\..\\other\\out", u8"C:\\ws").has_value() == false);
        WSC_CHECK(relative_under(u8"\\\\server\\share\\other", u8"C:\\ws").has_value() == false);

        const access_scratch folder { L"wsc-access-paste" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        const std::u8string absolute { driver.state().workspace_path + u8"\\out\\gen" };

        // 규칙·예외 관리의 조건(상대 경로)에 붙여 넣으면 상대 경로가 된다. 오류가 아니다.
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        driver.handle(luil::app_message { rules_set_kind_intent { user_match_kind::relative_path } });
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::insert, .text = absolute } } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text == u8"out\\gen");
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.rules.back().pattern == u8"out\\gen");
        // fix(검토 2 I): 바꿈은 되돌리기 한 덩어리다. Ctrl+Z 한 번이면 붙여 넣은 절대 경로로, 한 번 더면 빈 칸으로 간다.
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::undo } } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text == absolute);
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::undo } } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text.empty());
        // 한 글자씩 치는 동안은 바꾸지 않는다 — 친 글 그대로다.
        for (const char8_t unit : absolute)
            driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::insert, .text = std::u8string { unit } } } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text == absolute);
        // 폴더 이름 칸에는 바꾸지 않는다(이름 칸의 \ 오류가 그대로 선다).
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::insert, .text = absolute } } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text == absolute);
        // 그 자리의 "상대 경로로 바꾸기"(같은 intent)를 누르면 그때 작업 영역 기준으로 바뀐다 — 다음 오류로 넘기지 않는다.
        driver.handle(luil::app_message { rules_set_kind_intent { user_match_kind::relative_path } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text == u8"out\\gen");
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.rules.back().pattern == u8"out\\gen");
        WSC_CHECK(driver.state().rules.has_value() && pattern_error(user_match_kind::relative_path, driver.state().rules->pattern.text, false).empty());
        // 통째 바꾸기(UIA 값 쓰기·IME 확정이 쓰는 replace_all)도 붙여 넣기와 같다.
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        driver.handle(luil::app_message { rules_set_kind_intent { user_match_kind::relative_path } });
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::replace_all, .offset = absolute.size(), .text = absolute } } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text == u8"out\\gen");
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });

        // 빠른 지정의 직접 입력(상대 경로)도 같다.
        driver.handle(luil::app_message { select_node_intent { u8"out\\gen" } });
        run(driver, command_ids::mark_artifact);
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        if (driver.state().quick.has_value())
        {
            driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::this_folder } });
            driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::custom } });
            WSC_CHECK(quick_rule_match_kind(*driver.state().quick) == user_match_kind::relative_path);
            driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_quick_pattern, .command = luil::text::text_edit_command::select_all } } });
            driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_quick_pattern, .command = luil::text::text_edit_command::insert, .text = absolute } } });
            WSC_CHECK(driver.state().quick->pattern.text == u8"out\\gen");
            WSC_CHECK(quick_rule_error(*driver.state().quick).empty());
        }
        driver.stop_workers();
    }

    WSC_TEST("access: pattern errors wait for leaving the field, vanish while fixing, and a broad pattern warns by count")
    {
        rules_item_preview item {};
        item.population = 10;
        item.reach = 6;
        WSC_CHECK(pattern_matches_most(item));
        item.reach = 5;
        WSC_CHECK(pattern_matches_most(item) == false);
        item.population = 4;
        item.reach = 4;
        WSC_CHECK(pattern_matches_most(item) == false);

        const access_scratch folder { L"wsc-access-pattern" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        const auto shown_error = [&driver]
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const auto* const field { dynamic_cast<const luil::text_input_element*>(frame->tree->find({ kind_rules_pattern, std::u8string { rules_pattern_owner } })) };
            return field == nullptr ? std::u8string { u8"<없음>" } : field->config().error;
        };
        const auto hint = [&driver]
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const label { frame->tree->find({ kind_label, u8"rules-pattern-hint" }) };
            return label == nullptr ? std::u8string {} : label->accessibility().name;
        };
        const auto type = [&driver](const std::u8string_view text)
        {
            driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::select_all } } });
            if (text.empty())
                driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::backspace } } });
            else
                driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::insert, .text = std::u8string { text } } } });
        };

        // 이름 칸 placeholder.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const auto* const name { dynamic_cast<const luil::text_input_element*>(frame->tree->find({ kind_rules_name, u8"rules-name" })) };
            WSC_CHECK(name != nullptr && name->config().placeholder == u8"비워 두면 패턴이 이름이 됩니다");
        }
        // 꼬리 글과 저장 단추 켜짐이다(fix 검토 2 D: 칸에 보이지 않는 오류로 꼬리가 "고칠 곳"을 말하거나 저장이 꺼지지 않는다).
        const auto footer = [&driver]
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const status { frame->tree->find({ kind_label, u8"rules-footer-status" }) };
            const luil::ui_element* const link { frame->tree->find({ kind_button, u8"rules-footer-status" }) };
            const luil::ui_element* const save { frame->tree->find({ kind_button, u8"rules-save" }) };
            const luil::ui_element* const shown { status != nullptr ? status : link };
            return std::pair { shown == nullptr ? std::u8string {} : shown->accessibility().name, save != nullptr && luil::access_info_of(*save).enabled };
        };
        // 새 빈 항목: 빈 패턴 오류는 아직 없다. 꼬리도 "고칠 곳"을 말하지 않고 저장은 켜져 있다(누르면 드러난다).
        WSC_CHECK(shown_error().empty());
        WSC_CHECK(footer().first.find(u8"고칠 곳") == std::u8string::npos);
        WSC_CHECK(footer().second);
        // 치는 동안 생긴 형식 오류는 칸을 떠날 때 보인다. 꼬리·저장도 그때까지 그대로다.
        type(u8"..");
        WSC_CHECK(shown_error().empty());
        WSC_CHECK(footer().first.find(u8"고칠 곳") == std::u8string::npos);
        WSC_CHECK(footer().second);
        {
            // 칸에서 이름 칸으로 초점을 옮기면 칸이 떠남을 알린다.
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            static_cast<void>(controller.process(luil::access_focus_event { { kind_rules_pattern, std::u8string { rules_pattern_owner } }, {}, {} }));
            const std::vector<luil::input_action> actions { controller.process(luil::access_focus_event { { kind_rules_name, u8"rules-name" }, {}, {} }) };
            const bool left {
                std::ranges::any_of(actions, [](const luil::input_action& action)
                {
                    const luil::app_message* const message { std::get_if<luil::app_message>(&action) };
                    return message != nullptr && message->get<rules_pattern_left_intent>() != nullptr;
                })
            };
            WSC_CHECK(left);
            deliver(driver, actions);
        }
        WSC_CHECK(shown_error() == u8"..은 쓸 수 없습니다");
        // 칸에 보이면 꼬리도 "고칠 곳"을 말하고 저장이 꺼진다.
        WSC_CHECK(footer().first.find(u8"고칠 곳이 1개 있습니다") != std::u8string::npos);
        WSC_CHECK(footer().second == false);
        // 보이는 오류는 고치는 동안 따라 바뀌고(다른 오류), 맞는 순간 사라진다. 사라진 뒤 새로 생긴 오류는 다시 떠날 때까지 기다린다.
        type(u8"..\\o");
        WSC_CHECK(shown_error() == u8"이름에는 \\ 를 쓸 수 없습니다");
        type(u8"out");
        WSC_CHECK(shown_error().empty());
        type(u8"..");
        WSC_CHECK(shown_error().empty());
        type(u8"out");
        // 비우면 저장을 누를 때까지 보이지 않는다.
        type(u8"");
        WSC_CHECK(shown_error().empty());
        driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(shown_error() == u8"패턴을 입력해 주세요");

        // "*"와 "?*"는 모두 거의 모든 폴더에 맞는다 — 글자가 아니라 미리 보기 개수로 경고한다.
        for (const std::u8string_view pattern : { std::u8string_view { u8"*" }, std::u8string_view { u8"?*" } })
        {
            type(pattern);
            WSC_CHECK(settle(driver, rules_preview_ready));
            const std::u8string text { hint() };
            WSC_CHECK(text.starts_with(u8"모든 폴더가 맞습니다 — ") || text.starts_with(u8"폴더 대부분이 맞습니다 — "));
            if ((text.starts_with(u8"모든 폴더가") || text.starts_with(u8"폴더 대부분이")) == false)
                std::printf("  hint for %s: %s\n", reinterpret_cast<const char*>(std::u8string { pattern }.c_str()), reinterpret_cast<const char*>(text.c_str()));
        }
        // 좁은 패턴은 경고하지 않는다. 고친 직후 다시 세기 전에도 옛 수로 경고하지 않는다(검토 2 E).
        type(u8"out");
        WSC_CHECK(hint().find(u8"맞습니다 — ") == std::u8string::npos);
        WSC_CHECK(settle(driver, rules_preview_ready));
        WSC_CHECK(hint().find(u8"맞습니다 — ") == std::u8string::npos);
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });

        // 빠른 지정 이름 칸 placeholder.
        driver.handle(luil::app_message { select_node_intent { u8"src" } });
        run(driver, command_ids::mark_artifact);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const auto* const name { dynamic_cast<const luil::text_input_element*>(frame->tree->find({ kind_quick_name, u8"quick-name" })) };
            WSC_CHECK(name != nullptr && name->config().placeholder == u8"비워 두면 패턴이 이름이 됩니다");
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 휴지통 이동이 끝나면 초점은 결과 카드로, 결과 요약은 경고로 읽히고, 닫으면 크기 지도로 간다")
    {
        const access_scratch folder { L"wsc-fix-result-focus" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        // 파일을 건드리지 않는 가짜 옮기기다. 계획(확인 목록)은 그대로 짓고 결과만 "옮김"으로 돌려준다.
        options.mover = [](const std::vector<delete_item>& items, const std::wstring&, delete_progress&, std::stop_token) -> std::vector<delete_report_item>
        {
            std::vector<delete_report_item> report {};
            for (const delete_item& item : items)
                report.push_back({ .item = item, .outcome = delete_outcome::recycled });
            return report;
        };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        const luil::ui_element_id treemap { kind_treemap, u8"treemap" };
        const luil::ui_element_id result_close { kind_button, u8"result-close" };
        const auto recycle = [&driver]
        {
            if (driver.state().checked.empty())
                run(driver, command_ids::check_all);
            WSC_CHECK(driver.state().checked.empty() == false);
            WSC_CHECK(click(driver, { kind_button, u8"summary-trash" }));
            WSC_CHECK(driver.state().modal == modal_kind::confirm_delete);
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::recycle } });
            WSC_CHECK(driver.state().modal == modal_kind::deleting);
        };
        // 결과 요약(정보 막대)이 경고 역할로 서서 live region으로 읽힌다.
        const auto summary_is_live = [&driver]
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const bar { frame->tree->find({ luil::ui_element_kind::info_bar, u8"notice-" + std::u8string { result_notice_key } }) };
            if (bar == nullptr)
                return false;
            const luil::access_info info { luil::access_info_of(*bar) };
            return info.live != luil::access_live::off && info.name.find(u8"휴지통으로 옮겼습니다") != std::u8string::npos;
        };

        // (가) 다시 스캔이 켜져 있다(기본). 결과는 tick이 먼저 비운다(handle을 거치지 않는다).
        recycle();
        for (int round { 0 }; round < 500 && driver.state().modal == modal_kind::deleting; ++round)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds { 10 });
            driver.tick(std::chrono::steady_clock::now());
        }
        WSC_CHECK(driver.state().modal == modal_kind::none && driver.state().delete_result.has_value());
        // 다시 스캔하는 동안 결과 카드 단추는 꺼진다. 초점 요청은 꺼진 휴지통 단추가 아니라 받을 수 있는 자리다.
        {
            const luil::ui_element_id during { requested_focus(driver) };
            WSC_CHECK(during.owner.empty() == false && during != luil::ui_element_id(kind_button, u8"summary-trash"));
        }
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        // 스캔이 끝나면 결과 카드의 "닫기"로 간다.
        WSC_CHECK(requested_focus(driver) == result_close);
        WSC_CHECK(summary_is_live());
        // 닫으면(이미 다시 스캔했다) 크기 지도로 간다.
        driver.handle(luil::app_message { close_result_intent {} });
        WSC_CHECK(driver.state().delete_result.has_value() == false);
        WSC_CHECK(requested_focus(driver) == treemap);

        // (나) 다시 스캔을 끈다. 결과는 handle이 비운다. 결과 카드가 서면 곧바로 "닫기"이고, 닫으면 다시 스캔한 뒤 크기 지도다.
        run(driver, command_ids::settings);
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        driver.handle(luil::app_message { settings_switch_intent { settings_switch::rescan_after_delete, false } });
        press_at(driver, std::nullopt, luil::key_code::escape);
        WSC_CHECK(driver.state().modal == modal_kind::none);
        recycle();
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.modal == modal_kind::none && state.delete_result.has_value(); }));
        WSC_CHECK(driver.state().stage == app_stage::main);
        WSC_CHECK(requested_focus(driver) == result_close);
        WSC_CHECK(summary_is_live());
        driver.handle(luil::app_message { close_result_intent {} });
        WSC_CHECK(driver.state().stage == app_stage::scanning);
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        WSC_CHECK(requested_focus(driver) == treemap);
        driver.stop_workers();
    }

    WSC_TEST("fix: 휴지통으로 옮긴 행은 이동 전에 받은 [되돌리기]와 결과 화면 동안의 다시 판정으로 다시 체크되지 않는다")
    {
        const access_scratch folder { L"wsc-fix-stale-undo" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        // 검토(M) 후보다(다른 곳에서 옮겨 온 빌드 트리, CM-03). 기본 체크(M)를 켜면 체크가 늘어 [되돌리기]가 선다.
        put_file(root / L"stage1" / L"CMakeCache.txt", "CMAKE_HOME_DIRECTORY:INTERNAL=elsewhere\n");
        put_file(root / L"stage1" / L"obj" / L"a.obj", std::string(7000, 'o'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        // 파일을 건드리지 않는 가짜 옮기기다. 옮긴 행이 다시 판정해도 표에 그대로 남아 다시 체크되는지 드러난다.
        options.mover = [](const std::vector<delete_item>& items, const std::wstring&, delete_progress&, std::stop_token) -> std::vector<delete_report_item>
        {
            std::vector<delete_report_item> report {};
            for (const delete_item& item : items)
                report.push_back({ .item = item, .outcome = delete_outcome::recycled });
            return report;
        };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        // 결과 화면이 떠 있는 동안(다시 스캔하지 않음)을 본다.
        run(driver, command_ids::settings);
        driver.handle(luil::app_message { settings_switch_intent { settings_switch::rescan_after_delete, false } });
        press_at(driver, std::nullopt, luil::key_code::escape);
        WSC_CHECK(driver.state().modal == modal_kind::none);

        std::vector<std::u8string> keys {};
        if (driver.state().rows != nullptr)
        {
            for (const artifact_row& row : *driver.state().rows)
            {
                if (row.checkable && row.handwritten_suspect == false)
                    keys.push_back(row.key);
            }
        }
        WSC_CHECK(keys.size() >= 2);
        if (keys.size() < 2)
        {
            driver.stop_workers();
            return;
        }
        const std::u8string moved { keys[0] };
        const std::u8string kept { keys[1] };
        const auto toast_of = [&driver](const toast_action action) -> std::uint64_t
        {
            for (const app_toast& toast : driver.state().toasts)
            {
                if (toast.action == action)
                    return toast.id;
            }
            return 0;
        };
        // 다시 판정이 끝날 때까지 돈다(판정 판이 바뀐다).
        const auto rejudged = [&driver](const classification* before)
        {
            return settle(driver, [before](const app_state& state) { return state.classes != nullptr && state.classes.get() != before; });
        };
        // 손으로 체크를 moved 하나로 맞춘다(되돌리기는 거두지 않는다).
        const auto keep_only_moved = [&driver, &moved]
        {
            const std::set<std::u8string> now { driver.state().checked };
            for (const std::u8string& key : now)
            {
                if (key != moved)
                    driver.handle(luil::app_message { toggle_check_intent { key } });
            }
            if (driver.state().checked.contains(moved) == false)
                driver.handle(luil::app_message { toggle_check_intent { moved } });
            WSC_CHECK(driver.state().checked == std::set<std::u8string> { moved });
        };
        // 휴지통으로 옮기고 결과가 올 때까지 기다린다. 옮긴 행은 체크에서 빠진다.
        const auto recycle = [&driver, &moved]
        {
            WSC_CHECK(click(driver, { kind_button, u8"summary-trash" }));
            WSC_CHECK(driver.state().modal == modal_kind::confirm_delete);
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::recycle } });
            WSC_CHECK(settle(driver, [](const app_state& state) { return state.modal == modal_kind::none && state.delete_result.has_value(); }));
            WSC_CHECK(driver.state().checked.contains(moved) == false);
        };
        // 결과 카드를 닫는다(다시 스캔한다). 가짜 옮기기라 행은 그대로 돌아온다.
        const auto close_and_rescan = [&driver]
        {
            driver.handle(luil::app_message { close_result_intent {} });
            WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr && state.delete_result.has_value() == false; }));
        };

        // (가) 묶음 체크 [되돌리기]. 모두 체크 → 모두 해제(되돌리기는 모두 체크된 상태를 든다) → moved만 손으로 체크 → 옮김 → 되돌리기.
        run(driver, command_ids::check_all);
        run(driver, command_ids::uncheck_all);
        const std::uint64_t check_toast { toast_of(toast_action::undo_checks) };
        WSC_CHECK(check_toast != 0);
        keep_only_moved();
        recycle();
        driver.handle(luil::app_message { toast_action_intent { check_toast } });
        WSC_CHECK(driver.state().checked.contains(moved) == false);
        // 되돌리기는 실제로 돌았다(다른 행은 되살았다).
        WSC_CHECK(driver.state().checked.contains(kept));
        close_and_rescan();

        // (나) 기본 규칙 켜고 끄기 [되돌리기]. moved·kept를 체크한 채 묶음을 끄고, moved만 남겨 옮긴 뒤 되돌린다.
        run(driver, command_ids::check_all);
        {
            const classification* const before { driver.state().classes.get() };
            run(driver, std::u8string { command_ids::builtin_prefix } + u8"python");
            WSC_CHECK(rejudged(before));
        }
        const std::uint64_t rules_toast { toast_of(toast_action::undo_builtin_rules) };
        WSC_CHECK(rules_toast != 0);
        keep_only_moved();
        recycle();
        {
            const classification* const before { driver.state().classes.get() };
            driver.handle(luil::app_message { toast_action_intent { rules_toast } });
            WSC_CHECK(rejudged(before));
        }
        WSC_CHECK(driver.state().checked.contains(moved) == false);
        close_and_rescan();

        // (다) 설정 기본 체크(M) [되돌리기]. 처음 체크에서 시작한다(손 체크가 없어야 기본 체크를 바꿀 때 체크가 늘어 알림이 선다).
        run(driver, command_ids::uncheck_all);
        run(driver, command_ids::reset_checks);
        {
            const classification* const before { driver.state().classes.get() };
            run(driver, command_ids::settings);
            driver.handle(luil::app_message { settings_switch_intent { settings_switch::check_medium_by_default, driver.state().settings.check_medium_by_default == false } });
            press_at(driver, std::nullopt, luil::key_code::escape);
            WSC_CHECK(rejudged(before));
        }
        const std::uint64_t judgment_toast { toast_of(toast_action::undo_judgment) };
        WSC_CHECK(judgment_toast != 0);
        keep_only_moved();
        recycle();
        {
            const classification* const before { driver.state().classes.get() };
            driver.handle(luil::app_message { toast_action_intent { judgment_toast } });
            WSC_CHECK(rejudged(before));
        }
        WSC_CHECK(driver.state().checked.contains(moved) == false);
        close_and_rescan();

        // (라) 결과 화면이 떠 있는 동안 다시 판정한다(기본 규칙 끄기·기본 체크 바꾸기). 옮긴 행이 처음 체크로 되살면 안 된다 —
        // 그 행은 디스크에 없는데 확인 목록에 다시 든다.
        run(driver, command_ids::uncheck_all);
        run(driver, command_ids::reset_checks);
        WSC_CHECK(driver.state().checked.empty() == false);
        const std::set<std::u8string> defaults { driver.state().checked };
        recycle();
        for (const std::u8string& key : defaults)
            WSC_CHECK(driver.state().checked.contains(key) == false);
        {
            const classification* const before { driver.state().classes.get() };
            run(driver, std::u8string { command_ids::builtin_prefix } + u8"python");
            WSC_CHECK(rejudged(before));
        }
        for (const std::u8string& key : defaults)
            WSC_CHECK(driver.state().checked.contains(key) == false);
        {
            const classification* const before { driver.state().classes.get() };
            run(driver, command_ids::settings);
            driver.handle(luil::app_message { settings_switch_intent { settings_switch::check_medium_by_default, driver.state().settings.check_medium_by_default == false } });
            press_at(driver, std::nullopt, luil::key_code::escape);
            WSC_CHECK(rejudged(before));
        }
        for (const std::u8string& key : defaults)
            WSC_CHECK(driver.state().checked.contains(key) == false);
        // 결과 화면 동안에도 모두 체크·처음 체크로·크기 지도 칸 체크 명령은 온다. 옮긴 행은 체크되지 않는다.
        const auto none_checked = [&driver, &defaults]
        {
            return std::ranges::none_of(defaults, [&driver](const std::u8string& key) { return driver.state().checked.contains(key); });
        };
        run(driver, command_ids::check_all);
        WSC_CHECK(none_checked());
        run(driver, command_ids::uncheck_all);
        run(driver, command_ids::reset_checks);
        WSC_CHECK(none_checked());
        for (const std::u8string& key : defaults)
            driver.handle(luil::app_message { tile_check_intent { key } });
        WSC_CHECK(none_checked());
        // 닫아 다시 스캔하면 새 판이다. 그때부터는 판정을 따른다(가짜 옮기기라 행이 남아 있다).
        close_and_rescan();
        driver.stop_workers();
    }

    WSC_TEST("fix: 크기 지도에서 Shift+F10은 고른 칸의 우클릭 메뉴를 열고, 안쪽 칸은 품은 후보의 체크를 말한다")
    {
        const access_scratch folder { L"wsc-fix-map-menu" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        put_file(root / L"out" / L"gen" / L"deep" / L"more.bin", std::string(5000, 'm'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        const luil::ui_element_id treemap { kind_treemap, u8"treemap" };

        driver.handle(luil::app_message { select_node_intent { u8".vs" } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            static_cast<void>(controller.process(luil::access_focus_event { treemap, {}, {} }));
            luil::key_pressed_event event {};
            event.key = luil::key_code::f10;
            event.shift = true;
            deliver(driver, controller.process(event));
        }
        WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == u8".vs");
        // 메뉴는 그 칸 위에 선다.
        if (driver.state().menu.has_value())
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const tile { frame->tree->find({ kind_tile, u8".vs" }) };
            WSC_CHECK(tile != nullptr);
            if (tile != nullptr)
                WSC_CHECK(tile->bounds().contains(driver.state().menu->x, driver.state().menu->y));
        }
        driver.handle(luil::app_message { close_node_menu_intent {} });

        // 후보 out\gen을 체크하고 그 안으로 확대하면 안쪽 칸 이름이 후보의 체크를 말한다. 풀면 사라진다.
        const auto inner_name = [&driver]() -> std::u8string
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::access_snapshot snapshot { luil::make_access_snapshot(*frame->tree) };
            for (const luil::access_snapshot_entry& entry : snapshot.entries)
            {
                if (entry.id.kind == kind_tile && entry.info.name.starts_with(u8"deep"))
                    return entry.info.name;
            }
            return {};
        };
        const bool candidate { driver.state().rows != nullptr && std::ranges::any_of(*driver.state().rows, [](const artifact_row& row) { return row.key == u8"out\\gen" && row.checkable; }) };
        WSC_CHECK(candidate);
        if (candidate)
        {
            if (driver.state().checked.contains(u8"out\\gen") == false)
                driver.handle(luil::app_message { tile_check_intent { u8"out\\gen" } });
            WSC_CHECK(driver.state().checked.contains(u8"out\\gen"));
            driver.handle(luil::app_message { zoom_into_intent { u8"out\\gen" } });
            const std::u8string checked_name { inner_name() };
            WSC_CHECK(checked_name.ends_with(u8", 후보 체크됨"));
            driver.handle(luil::app_message { tile_check_intent { u8"out\\gen" } });
            WSC_CHECK(driver.state().checked.contains(u8"out\\gen") == false);
            const std::u8string unchecked_name { inner_name() };
            WSC_CHECK(unchecked_name.empty() == false && unchecked_name.find(u8"체크됨") == std::u8string::npos);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 표에서 Shift+F10은 커서 행의 우클릭 메뉴를 그 행 자리에 연다(커서가 없으면 첫 보이는 행)")
    {
        const access_scratch folder { L"wsc-fix-table-menu-key" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        // 표가 흘러야 하므로 행을 늘린다(1280x800에서 보이는 행보다 많게).
        for (int index { 0 }; index < 40; ++index)
            put_file(root / (L"m" + std::to_wstring(index)) / L"__pycache__" / L"z.pyc", std::string(1000 + index, 'z'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        const luil::ui_element_id table { luil::ui_element_kind::virtual_list, u8"artifacts" };
        // 표에 초점을 두고 키를 친다. 앱 메시지를 driver에 넣고 나온 동작 수를 돌려준다.
        const auto press_on_table = [&driver, &table](const luil::key_code key, const bool shift) -> std::vector<luil::input_action>
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            static_cast<void>(controller.process(luil::access_focus_event { table, {}, {} }));
            luil::key_pressed_event event {};
            event.key = key;
            event.shift = shift;
            std::vector<luil::input_action> actions { controller.process(event) };
            deliver(driver, actions);
            return actions;
        };
        const auto row_box = [&driver](const std::u8string& key) -> std::optional<luil::rect_f>
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (const luil::ui_element* const element { frame->tree->find(luil::virtual_list_row_id(u8"artifacts", key)) }; element != nullptr)
                return element->bounds();
            return std::nullopt;
        };
        const auto rows { driver.state().row_items };
        WSC_CHECK(rows != nullptr && rows->size() >= 40);
        if (rows == nullptr || rows->size() < 40)
        {
            driver.stop_workers();
            return;
        }

        // 초점이 정말 표에 섰는지 본다. ↓가 표의 커서 이동이 된다.
        {
            driver.handle(luil::app_message { table_pick_intent { (*rows)[0].key } });
            const std::vector<luil::input_action> moved { press_on_table(luil::key_code::arrow_down, false) };
            const bool table_moved { std::ranges::any_of(moved, [](const luil::input_action& action)
                {
                    const luil::app_message* const message { std::get_if<luil::app_message>(&action) };
                    return message != nullptr && message->get<table_move_intent>() != nullptr;
                })
            };
            WSC_CHECK(table_moved);
        }

        // (가) 고른 행이 없다(크기 지도에서 행이 아닌 폴더를 골랐다). 첫 보이는 행의 메뉴를 그 행 위에 연다.
        driver.handle(luil::app_message { select_node_intent { u8"src" } });
        WSC_CHECK(driver.state().table_selection.cursor.empty());
        {
            const std::u8string first { (*rows)[0].key };
            const std::optional<luil::rect_f> box { row_box(first) };
            const std::vector<luil::input_action> actions { press_on_table(luil::key_code::f10, true) };
            std::printf("  table Shift+F10 actions: %zu\n", actions.size());
            WSC_CHECK(box.has_value());
            WSC_CHECK(driver.state().menu.has_value());
            if (driver.state().menu.has_value())
            {
                WSC_CHECK(driver.state().menu->key == first);
                WSC_CHECK(driver.state().menu->from_table);
                WSC_CHECK(box.has_value() && box->contains(driver.state().menu->x, driver.state().menu->y));
            }
            driver.handle(luil::app_message { close_node_menu_intent {} });
        }

        // (나) 커서가 둘째 행에 있다. 메뉴는 그 행의 메뉴(표에서 연 것)이고 그 행 위에 선다.
        {
            const std::u8string second { (*rows)[1].key };
            driver.handle(luil::app_message { table_pick_intent { second } });
            WSC_CHECK(driver.state().table_selection.cursor == second);
            const std::optional<luil::rect_f> box { row_box(second) };
            static_cast<void>(press_on_table(luil::key_code::f10, true));
            WSC_CHECK(box.has_value());
            WSC_CHECK(driver.state().menu.has_value());
            if (driver.state().menu.has_value())
            {
                WSC_CHECK(driver.state().menu->key == second);
                WSC_CHECK(driver.state().menu->from_table);
                WSC_CHECK(box.has_value() && box->contains(driver.state().menu->x, driver.state().menu->y));
            }
            driver.handle(luil::app_message { close_node_menu_intent {} });
        }

        // (다) 커서 행이 흘러 보이지 않는다. 그 행을 보이게 흘리고 그 행 자리에 연다.
        {
            const std::u8string first { (*rows)[0].key };
            driver.handle(luil::app_message { table_pick_intent { first } });
            driver.handle(luil::app_message { table_scroll_to_intent { 100000.0f } });
            WSC_CHECK(driver.state().table_scroll > 24.0f);
            WSC_CHECK(row_box(first).has_value() == false || row_box(first)->y + row_box(first)->height <= 0.0f);
            static_cast<void>(press_on_table(luil::key_code::f10, true));
            WSC_CHECK(driver.state().menu.has_value());
            if (driver.state().menu.has_value())
            {
                WSC_CHECK(driver.state().menu->key == first);
                WSC_CHECK(driver.state().table_scroll <= 0.5f);
                const std::optional<luil::rect_f> box { row_box(first) };
                WSC_CHECK(box.has_value() && box->contains(driver.state().menu->x, driver.state().menu->y));
            }
            driver.handle(luil::app_message { close_node_menu_intent {} });
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 메뉴 키와 보조 기술의 ShowContextMenu도 Shift+F10처럼 표·크기 지도·경로 막대의 우클릭 메뉴를 연다")
    {
        const access_scratch folder { L"wsc-fix-menu-key" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        // 표가 흘러야 하므로 행을 늘린다(1280x800에서 보이는 행보다 많게).
        for (int index { 0 }; index < 40; ++index)
            put_file(root / (L"m" + std::to_wstring(index)) / L"__pycache__" / L"z.pyc", std::string(1000 + index, 'z'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        const luil::ui_element_id table { luil::ui_element_kind::virtual_list, u8"artifacts" };
        const luil::ui_element_id treemap { kind_treemap, u8"treemap" };
        const luil::ui_element_id path_root { kind_button, std::u8string { path_root_owner } };
        // 그 자리에 초점을 두고 메뉴 키(VK_APPS)를 친다.
        const auto menu_key = [&driver](const luil::ui_element_id& at)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            static_cast<void>(controller.process(luil::access_focus_event { at, {}, {} }));
            luil::key_pressed_event event {};
            event.key = luil::key_code::context_menu;
            deliver(driver, controller.process(event));
        };
        // 보조 기술이 그 요소에 ShowContextMenu를 부른다(UIA provider가 타는 plan_access_request). 할 수 없으면 거짓이다.
        const auto show_context_menu = [&driver](const luil::ui_element_id& at) -> bool
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const element { frame->tree->find(at) };
            if (element == nullptr)
                return false;
            const std::optional<std::vector<luil::input_action>> actions { luil::plan_access_request(*element, { .command = luil::access_command::show_context_menu }) };
            if (actions.has_value() == false || actions->empty())
                return false;
            deliver(driver, *actions);
            return true;
        };
        const auto box_of = [&driver](const luil::ui_element_id& id) -> std::optional<luil::rect_f>
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (const luil::ui_element* const element { frame->tree->find(id) }; element != nullptr)
                return element->bounds();
            return std::nullopt;
        };
        const auto rows { driver.state().row_items };
        WSC_CHECK(rows != nullptr && rows->size() >= 40);
        if (rows == nullptr || rows->size() < 40)
        {
            driver.stop_workers();
            return;
        }

        // 표: 커서 행이 흘러 가려졌으면 메뉴 키도, 목록 자리의 ShowContextMenu도 그 행을 보이게 흘리고 그 행 자리에 연다.
        const std::u8string first { (*rows)[0].key };
        for (const bool assistive : { false, true })
        {
            driver.handle(luil::app_message { table_pick_intent { first } });
            driver.handle(luil::app_message { table_scroll_to_intent { 100000.0f } });
            WSC_CHECK(driver.state().table_scroll > 24.0f);
            if (assistive)
                WSC_CHECK(show_context_menu(table));
            else
                menu_key(table);
            WSC_CHECK(driver.state().menu.has_value());
            if (driver.state().menu.has_value())
            {
                WSC_CHECK(driver.state().menu->key == first);
                WSC_CHECK(driver.state().menu->from_table);
                WSC_CHECK(driver.state().table_scroll <= 0.5f);
                const std::optional<luil::rect_f> box { box_of(luil::virtual_list_row_id(u8"artifacts", first)) };
                WSC_CHECK(box.has_value() && box->contains(driver.state().menu->x, driver.state().menu->y));
            }
            driver.handle(luil::app_message { close_node_menu_intent {} });
        }
        // 보이는 행 자리의 ShowContextMenu는 커서와 상관없이 그 행의 메뉴를 그 행 위에 연다(그 행을 우클릭한 것과 같다).
        //  - 앞 경우가 흘림을 되돌리지 못해도 이 경우를 따로 보도록 맨 위로 흘려 둔다(가려진 행은 tree에 없다).
        {
            driver.handle(luil::app_message { table_scroll_to_intent { 0.0f } });
            const std::u8string third { (*rows)[2].key };
            const luil::ui_element_id row { luil::virtual_list_row_id(u8"artifacts", third) };
            const std::optional<luil::rect_f> box { box_of(row) };
            WSC_CHECK(show_context_menu(row));
            WSC_CHECK(driver.state().menu.has_value());
            if (driver.state().menu.has_value())
            {
                WSC_CHECK(driver.state().menu->key == third);
                WSC_CHECK(driver.state().menu->from_table);
                WSC_CHECK(box.has_value() && box->contains(driver.state().menu->x, driver.state().menu->y));
            }
            driver.handle(luil::app_message { close_node_menu_intent {} });
        }

        // 크기 지도: 고른 칸의 메뉴를 그 칸 위에 연다.
        driver.handle(luil::app_message { select_node_intent { u8".vs" } });
        for (const bool assistive : { false, true })
        {
            if (assistive)
                WSC_CHECK(show_context_menu(treemap));
            else
                menu_key(treemap);
            WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == u8".vs" && driver.state().menu->from_table == false);
            if (driver.state().menu.has_value())
            {
                const std::optional<luil::rect_f> tile { box_of({ kind_tile, u8".vs" }) };
                WSC_CHECK(tile.has_value() && tile->contains(driver.state().menu->x, driver.state().menu->y));
            }
            driver.handle(luil::app_message { close_node_menu_intent {} });
        }

        // 경로 막대: 루트 조각의 메뉴(경로 복사 · 탐색기에서 보기)다.
        for (const bool assistive : { false, true })
        {
            if (assistive)
                WSC_CHECK(show_context_menu(path_root));
            else
                menu_key(path_root);
            WSC_CHECK(driver.state().path_menu.has_value() && driver.state().path_menu->kind == path_menu_kind::segment && driver.state().path_menu->key.empty());
            driver.handle(luil::app_message { close_path_menu_intent {} });
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 키·보조 기술로 연 표 메뉴는 연 뒤의 그 행 자리에 선다(커서 없음·창 밖·지어지지 않은 행, 배율 1·1.5·2)")
    {
        const access_scratch folder { L"wsc-fix-table-menu-anchor" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        // 표가 흘러야 하므로 행을 늘린다(1280x800에서 보이는 행보다 많게).
        for (int index { 0 }; index < 40; ++index)
            put_file(root / (L"m" + std::to_wstring(index)) / L"__pycache__" / L"z.pyc", std::string(1000 + index, 'z'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        const luil::ui_element_id table { luil::ui_element_kind::virtual_list, u8"artifacts" };
        // 표에 초점을 두고 키(Shift+F10 또는 메뉴 키)를 친다.
        const auto press_on_table = [&driver, &table](const luil::key_code key, const bool shift)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            static_cast<void>(controller.process(luil::access_focus_event { table, {}, {} }));
            luil::key_pressed_event event {};
            event.key = key;
            event.shift = shift;
            deliver(driver, controller.process(event));
        };
        // 보조 기술이 ShowContextMenu를 부른다(UIA provider가 타는 plan_access_request). 할 수 없으면 거짓이다.
        const auto show_context_menu = [&driver](const luil::ui_element& element) -> bool
        {
            const std::optional<std::vector<luil::input_action>> actions { luil::plan_access_request(element, { .command = luil::access_command::show_context_menu }) };
            if (actions.has_value() == false || actions->empty())
                return false;
            deliver(driver, *actions);
            return true;
        };
        // tree에 선 행에 부른다. 커서 행은 창 밖에 있어도 tree에 선다(luil 가상 목록) — 그 상자 가운데는 창 밖이다.
        const auto show_on_row = [&driver, &show_context_menu](const std::u8string& key) -> bool
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const row { frame->tree->find(luil::virtual_list_row_id(u8"artifacts", key)) };
            return row != nullptr && show_context_menu(*row);
        };
        // 지어지지 않은 행에 부른다. UIA provider는 그 행을 tree 밖에 따로 지어(access_item_probe) 묻는다 — 배치 전이라 상자가
        // (0,0)이다.
        const auto show_on_probe = [&driver, &table, &show_context_menu](const std::size_t index) -> bool
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const list { frame->tree->find(table) };
            const luil::access_item_model* const model { list != nullptr ? list->access_items() : nullptr };
            if (model == nullptr || frame->tree->find(model->access_item_id(index)) != nullptr)
                return false;
            const std::unique_ptr<luil::ui_element> probe { model->access_item_probe(index) };
            return probe != nullptr && show_context_menu(*probe);
        };
        // 연 뒤의 frame에서 잰다: 그 행이 목록 창 안에 온전히 보이고 메뉴 popup의 자리가 그 행 상자 안인가.
        //  - 메뉴를 열며 그 행을 고르면 상세 카드가 바뀌어 표가 움직인다. 누르기 전의 상자로 재면 그 움직임을 보지 못한다.
        const auto menu_on_row = [&driver, &table](const std::u8string& key, const float scale) -> bool
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const list { frame->tree->find(table) };
            const luil::ui_element* const row { frame->tree->find(luil::virtual_list_row_id(u8"artifacts", key)) };
            const auto popup { std::ranges::find_if(frame->popups, [](const luil::ui_popup& item) { return item.id == u8"node-menu"; }) };
            if (list == nullptr || row == nullptr || popup == frame->popups.end())
                return false;
            const luil::rect_f view { list->bounds() };
            const luil::rect_f box { row->bounds() };
            const float x { popup->x * scale };
            const float y { popup->y * scale };
            std::printf("  menu (%.1f, %.1f) row [%.1f, %.1f] view [%.1f, %.1f] @%.1f\n", x, y, box.y, box.y + box.height, view.y, view.y + view.height, scale);
            const bool shown { box.y >= view.y - 0.5f && box.y + box.height <= view.y + view.height + 0.5f };
            return shown && box.contains(x, y);
        };
        const auto rows { driver.state().row_items };
        WSC_CHECK(rows != nullptr && rows->size() >= 40);
        if (rows == nullptr || rows->size() < 40)
        {
            driver.stop_workers();
            return;
        }
        const std::size_t count { rows->size() };

        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            // set_window는 물리 픽셀을 받는다. 논리 크기는 1280x800 그대로다.
            set_window(driver, 1280.0f * scale, 800.0f * scale, scale);

            // (가) 고른 것이 행이 아니다(폴더 src·루트) — 커서가 없다. 반 행이 걸친 흘림 127에서는 맨 위에 온전히 보이는 행(rows[6])의
            //     메뉴를 흘림 그대로 연다. 그 행을 고르며 상세 카드가 바뀌어 표가 움직여도 메뉴는 그 행 위에 선다.
            for (const std::u8string_view picked : { std::u8string_view { u8"src" }, std::u8string_view {} })
            {
                for (const bool menu_key : { false, true })
                {
                    driver.handle(luil::app_message { select_node_intent { std::u8string { picked } } });
                    driver.handle(luil::app_message { table_scroll_to_intent { 127.0f } });
                    WSC_CHECK(driver.state().table_selection.cursor.empty());
                    press_on_table(menu_key ? luil::key_code::context_menu : luil::key_code::f10, menu_key == false);
                    WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == (*rows)[6].key);
                    WSC_CHECK(std::abs(driver.state().table_scroll - 127.0f) <= 0.5f);
                    WSC_CHECK(menu_on_row((*rows)[6].key, scale));
                    driver.handle(luil::app_message { close_node_menu_intent {} });
                }
            }

            // (나) 커서 행이 아래로 흘러 가려졌다. 그 행이 보이게 흘리고 그 행 위에 연다.
            {
                const std::u8string last { (*rows)[count - 1].key };
                driver.handle(luil::app_message { table_pick_intent { last } });
                driver.handle(luil::app_message { table_scroll_to_intent { 0.0f } });
                press_on_table(luil::key_code::f10, true);
                WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == last);
                WSC_CHECK(driver.state().table_scroll > 24.0f);
                WSC_CHECK(menu_on_row(last, scale));
                driver.handle(luil::app_message { close_node_menu_intent {} });
            }

            // (다) 보조 기술이 창 밖에 지어진 커서 행에 ShowContextMenu를 부른다. 그 행을 흘려 들이고 그 행 위에 연다.
            {
                const std::u8string first { (*rows)[0].key };
                driver.handle(luil::app_message { table_pick_intent { first } });
                driver.handle(luil::app_message { table_scroll_to_intent { 100000.0f } });
                WSC_CHECK(show_on_row(first));
                WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == first);
                WSC_CHECK(driver.state().table_scroll <= 0.5f);
                WSC_CHECK(menu_on_row(first, scale));
                driver.handle(luil::app_message { close_node_menu_intent {} });
            }

            // (라) 보조 기술이 지어지지 않은 행(rows[35])에 ShowContextMenu를 부른다. 그 행을 흘려 들이고 그 행 위에 연다.
            {
                const std::u8string target { (*rows)[35].key };
                driver.handle(luil::app_message { table_pick_intent { (*rows)[0].key } });
                driver.handle(luil::app_message { table_scroll_to_intent { 0.0f } });
                WSC_CHECK(show_on_probe(35));
                WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == target);
                WSC_CHECK(driver.state().table_scroll > 24.0f);
                WSC_CHECK(menu_on_row(target, scale));
                driver.handle(luil::app_message { close_node_menu_intent {} });
            }
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 루트를 고른 채 아래쪽 행에 연 표 메뉴도 고른 뒤 줄어든 목록 창 안의 그 행 위에 선다(배율 1·1.5·2)")
    {
        // 루트(빈 키)를 고르면 상세 카드가 작업 영역 요약이라 낮다. 메뉴를 열며 행을 고르면 카드가 높아져 목록 창이 줄어든다.
        // 연 frame의 창 높이로 잰 흘림과 자리는 고른 뒤의 배치에서 그 행을 창 아래로 밀어낸다(C1).
        const access_scratch folder { L"wsc-fix-table-menu-shrink" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        for (int index { 0 }; index < 40; ++index)
            put_file(root / (L"m" + std::to_wstring(index)) / L"__pycache__" / L"z.pyc", std::string(1000 + index, 'z'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        const luil::ui_element_id table { luil::ui_element_kind::virtual_list, u8"artifacts" };
        const auto press_on_table = [&driver, &table]()
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            static_cast<void>(controller.process(luil::access_focus_event { table, {}, {} }));
            luil::key_pressed_event event {};
            event.key = luil::key_code::f10;
            event.shift = true;
            deliver(driver, controller.process(event));
        };
        const auto show_context_menu = [&driver](const luil::ui_element& element) -> bool
        {
            const std::optional<std::vector<luil::input_action>> actions { luil::plan_access_request(element, { .command = luil::access_command::show_context_menu }) };
            if (actions.has_value() == false || actions->empty())
                return false;
            deliver(driver, *actions);
            return true;
        };
        const auto show_on_row = [&driver, &show_context_menu](const std::u8string& key) -> bool
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const row { frame->tree->find(luil::virtual_list_row_id(u8"artifacts", key)) };
            return row != nullptr && show_context_menu(*row);
        };
        const auto show_on_probe = [&driver, &table, &show_context_menu](const std::size_t index) -> bool
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const list { frame->tree->find(table) };
            const luil::access_item_model* const model { list != nullptr ? list->access_items() : nullptr };
            if (model == nullptr || frame->tree->find(model->access_item_id(index)) != nullptr)
                return false;
            const std::unique_ptr<luil::ui_element> probe { model->access_item_probe(index) };
            return probe != nullptr && show_context_menu(*probe);
        };
        // 연 뒤의 frame에서 그 행이 목록 창 안에 온전히 보이고 메뉴 자리가 그 행 상자 안인가.
        const auto menu_on_row = [&driver, &table](const char* label, const std::u8string& key, const float scale) -> bool
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const list { frame->tree->find(table) };
            const luil::ui_element* const row { frame->tree->find(luil::virtual_list_row_id(u8"artifacts", key)) };
            const auto popup { std::ranges::find_if(frame->popups, [](const luil::ui_popup& item) { return item.id == u8"node-menu"; }) };
            if (list == nullptr || row == nullptr || popup == frame->popups.end())
            {
                std::printf("  %s @%.1f: list %d row %d popup %d\n", label, scale, list != nullptr, row != nullptr, popup != frame->popups.end());
                return false;
            }
            const luil::rect_f view { list->bounds() };
            const luil::rect_f box { row->bounds() };
            const float x { popup->x * scale };
            const float y { popup->y * scale };
            std::printf("  %s @%.1f: menu (%.1f, %.1f) row [%.1f, %.1f] view [%.1f, %.1f] scroll %.1f\n", label, scale, x, y, box.y, box.y + box.height, view.y, view.y + view.height, driver.state().table_scroll);
            const bool shown { box.y >= view.y - 0.5f && box.y + box.height <= view.y + view.height + 0.5f };
            return shown && box.contains(x, y);
        };
        const auto rows { driver.state().row_items };
        WSC_CHECK(rows != nullptr && rows->size() >= 40);
        if (rows == nullptr || rows->size() < 40)
        {
            driver.stop_workers();
            return;
        }

        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            set_window(driver, 1280.0f * scale, 800.0f * scale, scale);

            // (가) 보조 기술이 지어지지 않은 아래쪽 행(rows[35])에 ShowContextMenu를 부른다.
            {
                driver.handle(luil::app_message { select_node_intent { std::u8string {} } });
                driver.handle(luil::app_message { table_scroll_to_intent { 0.0f } });
                WSC_CHECK(show_on_probe(35));
                WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == (*rows)[35].key);
                WSC_CHECK(menu_on_row("probe 35", (*rows)[35].key, scale));
                driver.handle(luil::app_message { close_node_menu_intent {} });
            }

            // (나) 고르기 전 창에 온전히 보이던 마지막 행에 보조 기술이 ShowContextMenu를 부른다. 흘릴 자리가 없던 행도
            //     고른 뒤 줄어든 창 아래로 빠지지 않는다.
            {
                driver.handle(luil::app_message { select_node_intent { std::u8string {} } });
                driver.handle(luil::app_message { table_scroll_to_intent { 0.0f } });
                std::size_t index { 0 };
                {
                    const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                    const luil::ui_element* const list { frame->tree->find(table) };
                    WSC_CHECK(list != nullptr);
                    if (list != nullptr)
                        index = static_cast<std::size_t>(std::floor(list->bounds().height / scale / 24.0f)) - 1;
                }
                WSC_CHECK(show_on_row((*rows)[index].key));
                WSC_CHECK(menu_on_row("last shown", (*rows)[index].key, scale));
                driver.handle(luil::app_message { close_node_menu_intent {} });
            }

            // (다) 커서 없이 끝까지 흘린 표에서 Shift+F10을 친다. 맨 위에 온전히 보이던 행이 고른 뒤에도 창 안에 있다.
            {
                driver.handle(luil::app_message { select_node_intent { std::u8string {} } });
                driver.handle(luil::app_message { table_scroll_to_intent { 100000.0f } });
                press_on_table();
                WSC_CHECK(driver.state().menu.has_value());
                if (driver.state().menu.has_value())
                    WSC_CHECK(menu_on_row("end no cursor", driver.state().menu->anchor_row, scale));
                driver.handle(luil::app_message { close_node_menu_intent {} });
            }
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 메뉴를 연 표 행이 흘러 목록 창 밖에 서면 메뉴는 목록 창 안의 가장 가까운 끝에 선다(배율 1·1.5)")
    {
        // 1455014가 더한 node_menu_point의 끝 갈래다. 메뉴를 연 뒤 표를 흘려 그 행(커서 행이라 tree에 남는다)이 목록 창 밖에
        // 서면, 메뉴는 연 때 잰 자리(이제 다른 행 위)가 아니라 목록 창의 위·아래 끝에 선다. 이 갈래를 걷어도 다른 시험은 모두
        // 통과했다.
        const access_scratch folder { L"wsc-fix-table-menu-clamp" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        for (int index { 0 }; index < 40; ++index)
            put_file(root / (L"m" + std::to_wstring(index)) / L"__pycache__" / L"z.pyc", std::string(1000 + index, 'z'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        WSC_CHECK(open_and_wait(driver, root));
        const luil::ui_element_id table { luil::ui_element_kind::virtual_list, u8"artifacts" };
        const auto rows { driver.state().row_items };
        WSC_CHECK(rows != nullptr && rows->size() >= 40);
        if (rows == nullptr || rows->size() < 40)
        {
            driver.stop_workers();
            return;
        }
        // 보조 기술이 지어진 행에 ShowContextMenu를 부르고, 연 뒤 첫 frame을 지어 흘림을 다시 재는 표지를 쓴다.
        const auto open_on_row = [&driver](const std::u8string& key) -> bool
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const row { frame->tree->find(luil::virtual_list_row_id(u8"artifacts", key)) };
            if (row == nullptr)
                return false;
            const std::optional<std::vector<luil::input_action>> actions { luil::plan_access_request(*row, { .command = luil::access_command::show_context_menu }) };
            if (actions.has_value() == false || actions->empty())
                return false;
            deliver(driver, *actions);
            static_cast<void>(driver.make_frame());
            return driver.state().menu.has_value() && driver.state().menu->anchor_row == key;
        };
        // 흘린 뒤의 frame에서 그 행이 목록 창 밖(위 또는 아래)에 지어져 있고 메뉴가 그 쪽 목록 창 끝에 섰는가.
        const auto menu_on_edge = [&driver, &table](const char* label, const std::u8string& key, const float scale, const bool above) -> bool
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const list { frame->tree->find(table) };
            const luil::ui_element* const row { frame->tree->find(luil::virtual_list_row_id(u8"artifacts", key)) };
            const auto popup { std::ranges::find_if(frame->popups, [](const luil::ui_popup& item) { return item.id == u8"node-menu"; }) };
            if (list == nullptr || row == nullptr || popup == frame->popups.end())
            {
                std::printf("  %s @%.1f: list %d row %d popup %d\n", label, scale, list != nullptr, row != nullptr, popup != frame->popups.end());
                return false;
            }
            const luil::rect_f view { list->bounds() };
            const luil::rect_f box { row->bounds() };
            const float x { popup->x * scale };
            const float y { popup->y * scale };
            std::printf("  %s @%.1f: menu (%.1f, %.1f) row [%.1f, %.1f] view [%.1f, %.1f]\n", label, scale, x, y, box.y, box.y + box.height, view.y, view.y + view.height);
            const bool outside { above ? box.y + box.height <= view.y : box.y >= view.y + view.height };
            const float edge { above ? view.y : view.y + view.height };
            const bool inside_x { x >= view.x - 0.5f && x <= view.x + view.width + 0.5f };
            return outside && inside_x && std::abs(y - edge) < 1.0f;
        };

        for (const float scale : { 1.0f, 1.5f })
        {
            set_window(driver, 1280.0f * scale, 800.0f * scale, scale);

            // (가) 위쪽 행(rows[3])에 연 뒤 표를 아래로 흘려 그 행이 목록 창 위로 나간다.
            {
                driver.handle(luil::app_message { select_node_intent { std::u8string {} } });
                driver.handle(luil::app_message { table_scroll_to_intent { 0.0f } });
                WSC_CHECK(open_on_row((*rows)[3].key));
                driver.handle(luil::app_message { table_scroll_to_intent { 20.0f * 24.0f } });
                WSC_CHECK(driver.state().menu.has_value());
                WSC_CHECK(menu_on_edge("scrolled above", (*rows)[3].key, scale, true));
                driver.handle(luil::app_message { close_node_menu_intent {} });
            }

            // (나) 아래쪽 행(rows[31])에 연 뒤 표를 맨 위로 흘려 그 행이 목록 창 아래로 나간다.
            {
                driver.handle(luil::app_message { select_node_intent { std::u8string {} } });
                driver.handle(luil::app_message { table_scroll_to_intent { 30.0f * 24.0f } });
                WSC_CHECK(open_on_row((*rows)[31].key));
                driver.handle(luil::app_message { table_scroll_to_intent { 0.0f } });
                WSC_CHECK(driver.state().menu.has_value());
                WSC_CHECK(menu_on_edge("scrolled below", (*rows)[31].key, scale, false));
                driver.handle(luil::app_message { close_node_menu_intent {} });
            }
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 묶음 표의 묶음 행과 경로 막대 조각에서도 Shift+F10이 그 자리의 메뉴를 연다")
    {
        const access_scratch folder { L"wsc-fix-group-menu-key" };
        make_workspace(folder.path() / L"many" / L"ws-a");
        make_workspace(folder.path() / L"many" / L"ws-b");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        driver.handle(luil::app_message { open_workspace_intent { to_utf8((folder.path() / L"many").native()), open_mode::folder_of_workspaces } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr && state.row_items != nullptr; }));
        const auto shift_f10 = [&driver](const luil::ui_element_id& at)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            static_cast<void>(controller.process(luil::access_focus_event { at, {}, {} }));
            luil::key_pressed_event event {};
            event.key = luil::key_code::f10;
            event.shift = true;
            deliver(driver, controller.process(event));
        };

        // 묶음 행(작업 영역)이 커서면 그 작업 영역의 메뉴다.
        const std::u8string group { u8"|ws-a" };
        const bool has_group { driver.state().row_items != nullptr && std::ranges::any_of(*driver.state().row_items, [&group](const luil::virtual_list_item& item) { return item.key == group; }) };
        WSC_CHECK(has_group);
        if (has_group)
        {
            driver.handle(luil::app_message { table_pick_intent { group } });
            shift_f10({ luil::ui_element_kind::virtual_list, u8"artifacts" });
            WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == u8"ws-a" && driver.state().menu->from_table);
            driver.handle(luil::app_message { close_node_menu_intent {} });
        }

        // 경로 막대: 확대한 조각과 루트 조각에 초점이 있으면 그 조각의 메뉴(경로 복사 · 탐색기에서 보기)다.
        driver.handle(luil::app_message { zoom_into_intent { u8"ws-a\\out" } });
        WSC_CHECK(driver.state().zoom == u8"ws-a\\out");
        shift_f10(luil::breadcrumb_segment_id(path_bar_owner, u8"ws-a"));
        WSC_CHECK(driver.state().path_menu.has_value() && driver.state().path_menu->kind == path_menu_kind::segment && driver.state().path_menu->key == u8"ws-a");
        driver.handle(luil::app_message { close_path_menu_intent {} });
        shift_f10({ kind_button, std::u8string { path_root_owner } });
        WSC_CHECK(driver.state().path_menu.has_value() && driver.state().path_menu->kind == path_menu_kind::segment && driver.state().path_menu->key.empty());
        driver.handle(luil::app_message { close_path_menu_intent {} });
        driver.stop_workers();
    }
}
