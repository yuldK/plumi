#include "test_support.h"

#include "domain/size_format.h"
#include "infrastructure/win32/settings_store.h"
#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/rules_editor.h"
#include "presentation/views/settings_dialog.h"

#include "luil/ui/scroll_area_element.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <process.h>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

// 설정 대화상자(S7, SettingsV2)의 test다: 바꾸면 바로 적용하고 저장하는 것과 다시 띄워도 남는 것, 기본 체크 스위치의
// 다시 판정(다시 스캔 없이, 손 체크는 지키고)과 되돌리기, 요약 칸이 규칙·예외 관리의 그 탭을 여는 것, 최근 목록 비우기와
// 되돌리기, 저장 실패 막대, 범주와 흘림.
namespace wsc {
    namespace {
        class settings_scratch
        {
        public:
            explicit settings_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            settings_scratch(const settings_scratch&) = delete;
            settings_scratch& operator=(const settings_scratch&) = delete;

            ~settings_scratch()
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

        void put_file(const std::filesystem::path& path, const std::string_view text)
        {
            std::error_code error {};
            std::filesystem::create_directories(path.parent_path(), error);
            std::ofstream stream { path, std::ios::binary };
            stream << text;
        }

        // stage1은 CMakeFiles 없이 CMakeCache.txt만 있는 빌드 트리라 검토(M)다. .vs는 사용자 설정이 없어 확실한 후보다.
        void make_workspace(const std::filesystem::path& workspace)
        {
            put_file(workspace / L"CMakeLists.txt", "project(x)\n");
            put_file(workspace / L"stage1" / L"CMakeCache.txt", "CMAKE_HOME_DIRECTORY:INTERNAL=elsewhere\n");
            put_file(workspace / L"stage1" / L"obj" / L"a.obj", std::string(7000, 'o'));
            put_file(workspace / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
            put_file(workspace / L"src" / L"main.cpp", "int main() {}");
        }

        [[nodiscard]] bool settle(cleaner_driver& driver, const std::function<bool(const app_state&)>& done)
        {
            for (int round { 0 }; round < 1000; ++round)
            {
                driver.handle(luil::app_message { relay_drain_intent {} });
                driver.tick(std::chrono::steady_clock::now() + std::chrono::milliseconds { 10 });
                if (done(driver.state()))
                    return true;
                std::this_thread::sleep_for(std::chrono::milliseconds { 10 });
            }
            return false;
        }

        [[nodiscard]] const app_toast* toast_with(const app_state& state, const toast_action action)
        {
            const auto found { std::ranges::find_if(state.toasts, [action](const app_toast& toast) { return toast.action == action; }) };
            return found == state.toasts.end() ? nullptr : &*found;
        }

        [[nodiscard]] bool has_toast_text(const app_state& state, const std::u8string_view text)
        {
            return std::ranges::any_of(state.toasts, [text](const app_toast& toast) { return toast.text.find(text) != std::u8string::npos; });
        }

        [[nodiscard]] const artifact_row* row_at(const app_state& state, const std::u8string_view key)
        {
            if (state.rows == nullptr)
                return nullptr;
            const auto found { std::ranges::find_if(*state.rows, [key](const artifact_row& row) { return row.key == key; }) };
            return found == state.rows->end() ? nullptr : &*found;
        }

        void open_settings(cleaner_driver& driver)
        {
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::settings } } });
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
            bool sent { false };
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                {
                    driver.handle(*message);
                    sent = true;
                }
            }
            return sent;
        }

        void set_window(cleaner_driver& driver, const float width, const float height)
        {
            driver.handle(luil::app_message { metrics_intent { width, height, 1.0f } });
        }

        // 알림의 동작 단추를 포인터로 누른다. 모달이 떠 있어도 알림 층이 위에 서고, 누름이 모달의 "밖"으로 닫히지 않는지 본다.
        [[nodiscard]] bool click_toast(cleaner_driver& driver, const std::uint64_t id)
        {
            const std::u8string text { reinterpret_cast<const char8_t*>(std::to_string(id).c_str()) };
            return click(driver, { luil::ui_element_kind::toast_action, u8"toast-" + text });
        }
    }

    WSC_TEST("settings: every change applies and saves at once, closing keeps it, and a restart reads it back")
    {
        const settings_scratch folder { L"wsc-settings-apply" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.theme = theme_choice::light;
        {
            cleaner_driver driver { options };
            set_window(driver, 1280.0f, 800.0f);
            open_settings(driver);
            WSC_CHECK(driver.state().modal == modal_kind::settings);
            WSC_CHECK(driver.state().settings_view.category == settings_category::general);
            WSC_CHECK(driver.state().settings_path == to_utf8(options.settings_path));

            WSC_CHECK(read_language_preference(options.settings_path) == language_preference::system);
            driver.handle(luil::app_message { settings_language_intent { language_preference::english } });
            WSC_CHECK(read_language_preference(options.settings_path) == language_preference::english);
            WSC_CHECK(active_ui_language() == ui_language::korean);

            // 고르는 순간 화면의 테마가 바뀌고 명령줄 --theme가 풀린다. 저장도 바로 한다.
            WSC_CHECK(click(driver, { luil::ui_element_kind::list_row, u8"settings-nav-display" }));
            WSC_CHECK(click(driver, { luil::ui_element_kind::choice, u8"settings-theme/dark" }));
            WSC_CHECK(click(driver, { luil::ui_element_kind::choice, u8"settings-accent/indigo" }));
            WSC_CHECK(driver.make_frame()->appearance.accent_id == u8"indigo");
            WSC_CHECK(load_settings(options.settings_path).settings.accent_id == u8"indigo");
            WSC_CHECK(driver.state().theme_override.has_value() == false);
            WSC_CHECK(effective_theme(driver.state()) == theme_choice::dark);
            WSC_CHECK(load_settings(options.settings_path).settings.theme == theme_choice::dark);

            driver.handle(luil::app_message { settings_basis_intent { size_basis::logical } });
            driver.handle(luil::app_message { settings_switch_intent { settings_switch::hide_protected_rows, true } });
            driver.handle(luil::app_message { settings_switch_intent { settings_switch::rescan_after_delete, false } });
            driver.handle(luil::app_message { settings_switch_intent { settings_switch::check_medium_by_default, true } });
            driver.handle(luil::app_message { settings_switch_intent { settings_switch::check_redownload_by_default, true } });
            // 절대값이다. 같은 값을 다시 보내도 뒤집히지 않는다(오래된 frame의 누름).
            driver.handle(luil::app_message { settings_switch_intent { settings_switch::hide_protected_rows, true } });
            const saved_settings saved { load_settings(options.settings_path).settings };
            WSC_CHECK(saved.basis == size_basis::logical);
            WSC_CHECK(saved.hide_protected_rows);
            WSC_CHECK(saved.rescan_after_delete == false);
            WSC_CHECK(saved.check_medium_by_default);
            WSC_CHECK(saved.check_redownload_by_default);
            // 결과가 없으면 다시 판정할 것이 없다. 알림 없이 저장만 한다.
            WSC_CHECK(toast_with(driver.state(), toast_action::undo_judgment) == nullptr);

            // "닫기"는 아무것도 되돌리지 않는다(초안이 없다).
            driver.handle(luil::app_message { close_settings_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::none);
            WSC_CHECK(driver.state().settings.hide_protected_rows);
            // 닫힌 뒤 늦게 온 조작은 받지 않는다.
            driver.handle(luil::app_message { settings_switch_intent { settings_switch::hide_protected_rows, false } });
            WSC_CHECK(driver.state().settings.hide_protected_rows);
            driver.stop_workers();
        }
        // 다시 띄운다. 명령줄 --theme 없이 띄우면 저장한 다크다.
        options.theme.reset();
        cleaner_driver restarted { options };
        WSC_CHECK(effective_theme(restarted.state()) == theme_choice::dark);
        WSC_CHECK(restarted.state().settings.language == language_preference::english);
        WSC_CHECK(restarted.state().settings.basis == size_basis::logical);
        WSC_CHECK(restarted.state().settings.hide_protected_rows);
        WSC_CHECK(restarted.state().settings.rescan_after_delete == false);
        WSC_CHECK(restarted.state().settings.check_medium_by_default);
        WSC_CHECK(restarted.state().settings.check_redownload_by_default);
        // 보기 메뉴도 같은 도우미를 쓴다.
        restarted.handle(luil::app_message { run_command_intent { std::u8string { command_ids::basis_allocated } } });
        WSC_CHECK(load_settings(options.settings_path).settings.basis == size_basis::allocated);
        restarted.stop_workers();
    }

    WSC_TEST("settings: the review switch reclassifies without a rescan, keeps hand checks, says how many, and undo restores")
    {
        const settings_scratch folder { L"wsc-settings-judgment" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        const artifact_row* const stage { row_at(driver.state(), u8"stage1") };
        const artifact_row* const vs { row_at(driver.state(), u8".vs") };
        WSC_CHECK(stage != nullptr && stage->grade == confidence::medium && stage->checkable);
        WSC_CHECK(vs != nullptr && vs->checkable && driver.state().checked.contains(u8".vs"));
        if (stage == nullptr || vs == nullptr)
        {
            driver.stop_workers();
            return;
        }
        WSC_CHECK(driver.state().checked.contains(u8"stage1") == false);
        // 손으로 .vs의 체크를 푼다. 다시 판정해도 판정이 그대로라 이 체크는 지킨다.
        driver.handle(luil::app_message { toggle_check_intent { u8".vs" } });
        WSC_CHECK(driver.state().checked.contains(u8".vs") == false);
        const std::shared_ptr<const scan_result> scanned { driver.state().result };

        open_settings(driver);
        driver.handle(luil::app_message { settings_switch_intent { settings_switch::check_medium_by_default, true } });
        WSC_CHECK(load_settings(options.settings_path).settings.check_medium_by_default);
        WSC_CHECK(settle(driver, [](const app_state& state) { return toast_with(state, toast_action::undo_judgment) != nullptr; }));
        // 다시 스캔하지 않았다(같은 스캔 결과). 판정만 다시 했다.
        WSC_CHECK(driver.state().result == scanned);
        WSC_CHECK(driver.state().checked.contains(u8"stage1"));
        WSC_CHECK(driver.state().checked.contains(u8".vs") == false);
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        const app_toast* const toast { toast_with(driver.state(), toast_action::undo_judgment) };
        WSC_CHECK(toast != nullptr && toast->text == u8"검토(M) 항목 1개를 체크했습니다" && toast->action_label == u8"되돌리기");

        // 설정이 떠 있는 채로 알림의 [되돌리기]를 누른다. 대화상자는 그대로이고 설정값과 체크가 바꾸기 전으로 돌아간다.
        WSC_CHECK(toast != nullptr && click_toast(driver, toast->id));
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        WSC_CHECK(driver.state().settings.check_medium_by_default == false);
        WSC_CHECK(load_settings(options.settings_path).settings.check_medium_by_default == false);
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.checked.contains(u8"stage1") == false && has_toast_text(state, u8"기본 체크 설정을 되돌렸습니다"); }));
        WSC_CHECK(driver.state().checked.contains(u8".vs") == false);
        WSC_CHECK(driver.state().manual_checks.contains(u8".vs"));
        WSC_CHECK(toast_with(driver.state(), toast_action::undo_judgment) == nullptr);

        // 잇달아 두 번 바꿔 처음으로 돌아오면 바뀐 체크가 없다. 알리지 않는다.
        driver.handle(luil::app_message { settings_switch_intent { settings_switch::check_medium_by_default, true } });
        driver.handle(luil::app_message { settings_switch_intent { settings_switch::check_medium_by_default, false } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.classes != nullptr && state.checked.contains(u8"stage1") == false; }));
        for (int round { 0 }; round < 20; ++round)
        {
            driver.handle(luil::app_message { relay_drain_intent {} });
            std::this_thread::sleep_for(std::chrono::milliseconds { 10 });
        }
        WSC_CHECK(toast_with(driver.state(), toast_action::undo_judgment) == nullptr);
        driver.stop_workers();
    }

    WSC_TEST("settings: summary tiles count the rules and open the rules dialog at their tab, manage opens the last tab")
    {
        const settings_scratch folder { L"wsc-settings-rules" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        saved_settings seeded {};
        user_artifact_rule rule {};
        rule.id = u8"US-1";
        rule.pattern = u8"gen-out";
        user_artifact_rule off_rule { rule };
        off_rule.id = u8"US-2";
        off_rule.enabled = false;
        seeded.user_rules.rules = { rule, off_rule };
        user_exclusion keep {};
        keep.id = u8"EX-1";
        keep.pattern = u8"keep";
        seeded.user_rules.exclusions = { keep };
        seeded.user_rules.disabled_rules = { u8"CM-07", u8"PR-01" };
        WSC_CHECK(save_settings(options.settings_path, seeded));

        const rules_summary summary { summarize_rules(seeded.user_rules) };
        WSC_CHECK_EQ(std::size_t { 2 }, summary.conditions);
        WSC_CHECK_EQ(std::size_t { 1 }, summary.conditions_off);
        WSC_CHECK_EQ(std::size_t { 1 }, summary.exclusions);
        WSC_CHECK_EQ(std::size_t { 0 }, summary.exclusions_off);
        const std::size_t total { builtin_rules().size() };
        const std::size_t fixed { static_cast<std::size_t>(std::ranges::count(builtin_rules(), confidence::protected_, &artifact_rule::base_confidence)) };
        WSC_CHECK_EQ(total, summary.builtin);
        // 보호 규칙(PR-01)은 끌 수 없으므로 꺼진 수에 들지 않는다.
        WSC_CHECK_EQ(std::size_t { 1 }, summary.builtin_off);
        WSC_CHECK_EQ(total - fixed, summary.builtin_switchable);

        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        open_settings(driver);
        WSC_CHECK(click(driver, { luil::ui_element_kind::list_row, u8"settings-nav-rules" }));
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && frame->tree != nullptr);
            if (frame != nullptr && frame->tree != nullptr)
            {
                const luil::ui_element* const conditions { frame->tree->find({ kind_button, u8"settings-summary-conditions" }) };
                WSC_CHECK(conditions != nullptr && conditions->accessibility().name == u8"2개 정리 조건 · 1개 꺼짐");
                const luil::ui_element* const exclusions { frame->tree->find({ kind_button, u8"settings-summary-exclusions" }) };
                WSC_CHECK(exclusions != nullptr && exclusions->accessibility().name == u8"1개 예외 폴더");
                const luil::ui_element* const builtin { frame->tree->find({ kind_button, u8"settings-summary-builtin" }) };
                WSC_CHECK(builtin != nullptr && builtin->accessibility().name == format_count(total) + u8"개 기본 규칙 · 1개 꺼짐");
                const std::u8string hint {
                    u8"기본 규칙 " + format_count(total) + u8"개 가운데 " + format_count(total - 1) + u8"개가 켜져 있습니다. 끌 수 있는 규칙은 "
                    + format_count(total - fixed) + u8"개이고 보호(P) 규칙 " + format_count(fixed) + u8"개는 늘 켜져 있습니다"
                };
                WSC_CHECK(builtin != nullptr && builtin->tooltip() == hint);
            }
        }

        // 칸을 누르면 설정을 닫고 그 탭을 연다.
        WSC_CHECK(click(driver, { kind_button, u8"settings-summary-exclusions" }));
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::exclusions);
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        WSC_CHECK(driver.state().modal == modal_kind::none);

        open_settings(driver);
        WSC_CHECK(click(driver, { luil::ui_element_kind::list_row, u8"settings-nav-rules" }));
        WSC_CHECK(click(driver, { kind_button, u8"settings-summary-builtin" }));
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::builtin);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const tab { frame != nullptr && frame->tree != nullptr ? frame->tree->find({ luil::ui_element_kind::tab, u8"builtin" }) : nullptr };
            WSC_CHECK(tab != nullptr && tab->accessibility().name.find(format_count(total - fixed) + u8"개 가운데 1개") != std::u8string::npos);
        }
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });

        // "관리…"는 마지막에 본 탭(기본 규칙)으로 연다 — Ctrl+Shift+R과 같다.
        open_settings(driver);
        WSC_CHECK(click(driver, { luil::ui_element_kind::list_row, u8"settings-nav-rules" }));
        WSC_CHECK(click(driver, { kind_button, u8"settings-manage-rules" }));
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::builtin);
        driver.stop_workers();
    }

    WSC_TEST("settings: clearing recents keeps pinned ones, says how many, and undo puts them back in order")
    {
        const settings_scratch folder { L"wsc-settings-recents" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        saved_settings seeded {};
        seeded.recents = {
            { .path = u8"C:\\pinned", .last_opened = 50, .pinned = true }
            , { .path = u8"C:\\newest", .last_opened = 40 }
            , { .path = u8"C:\\middle", .last_opened = 30 }
            , { .path = u8"C:\\oldest", .last_opened = 20 }
        };
        WSC_CHECK(save_settings(options.settings_path, seeded));
        WSC_CHECK(recents_description(seeded) == u8"최근에 연 폴더가 4개 있습니다. 고정한 1곳은 비워도 남습니다.");

        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        open_settings(driver);
        WSC_CHECK(click(driver, { kind_button, u8"settings-clear-recents" }));
        WSC_CHECK_EQ(std::size_t { 1 }, driver.state().settings.recents.size());
        WSC_CHECK_EQ(std::size_t { 1 }, load_settings(options.settings_path).settings.recents.size());
        const app_toast* const toast { toast_with(driver.state(), toast_action::undo_recents_clear) };
        WSC_CHECK(toast != nullptr && toast->text == u8"최근 목록 3곳을 비웠습니다");
        // 비울 것이 없으면 단추가 꺼진다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const button { frame != nullptr && frame->tree != nullptr ? frame->tree->find({ kind_button, u8"settings-clear-recents" }) : nullptr };
            WSC_CHECK(button != nullptr && button->enabled() == false && button->tooltip() == u8"비울 최근 항목이 없습니다");
        }

        // 뺀 것만 연 때 순서대로 되살린다(고정한 것 뒤). 설정이 떠 있는 채로 알림의 [되돌리기]를 누른다.
        WSC_CHECK(toast != nullptr && click_toast(driver, toast->id));
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        const std::vector<recent_workspace>& recents { driver.state().settings.recents };
        WSC_CHECK_EQ(std::size_t { 4 }, recents.size());
        if (recents.size() == 4)
        {
            WSC_CHECK(recents[0].path == u8"C:\\pinned");
            WSC_CHECK(recents[1].path == u8"C:\\newest");
            WSC_CHECK(recents[2].path == u8"C:\\middle");
            WSC_CHECK(recents[3].path == u8"C:\\oldest");
        }
        WSC_CHECK_EQ(std::size_t { 4 }, load_settings(options.settings_path).settings.recents.size());
        WSC_CHECK(has_toast_text(driver.state(), u8"최근 목록 3곳을 되살렸습니다"));

        // 파일 ▸ 최근 폴더 ▸ 목록 지우기도 같은 길이다(알림의 [되돌리기]까지).
        driver.handle(luil::app_message { close_settings_intent {} });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::recent_clear } } });
        WSC_CHECK_EQ(std::size_t { 1 }, driver.state().settings.recents.size());
        WSC_CHECK(toast_with(driver.state(), toast_action::undo_recents_clear) != nullptr);
        driver.stop_workers();
    }

    WSC_TEST("settings: a failed save shows a bar with retry in the dialog, and closing hands it to a toast")
    {
        const settings_scratch folder { L"wsc-settings-fail" };
        put_file(folder.path() / L"blocker", "x");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"blocker" / L"settings.json").native();
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        open_settings(driver);
        driver.handle(luil::app_message { settings_switch_intent { settings_switch::hide_protected_rows, true } });
        // 값은 화면에 그대로 둔다. 대화상자 안의 막대가 알리고 알림은 띄우지 않는다(같은 말이 두 번 서지 않는다).
        WSC_CHECK(driver.state().settings.hide_protected_rows);
        WSC_CHECK(driver.state().settings_save_error.empty() == false);
        WSC_CHECK(toast_with(driver.state(), toast_action::retry_save) == nullptr);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && frame->tree != nullptr && frame->tree->find({ luil::ui_element_kind::info_bar, u8"settings-save-error" }) != nullptr);
            WSC_CHECK(frame != nullptr && frame->tree != nullptr && frame->tree->find({ luil::ui_element_kind::info_bar_action, u8"settings-save-error" }) != nullptr);
        }
        // 다시 시도해도 실패하면 막대가 남는다.
        WSC_CHECK(click(driver, { luil::ui_element_kind::info_bar_action, u8"settings-save-error" }));
        WSC_CHECK(driver.state().settings_save_error.empty() == false);
        driver.handle(luil::app_message { close_settings_intent {} });
        const app_toast* const toast { toast_with(driver.state(), toast_action::retry_save) };
        WSC_CHECK(toast != nullptr && toast->text.starts_with(u8"설정을 저장하지 못했습니다 — ") && toast->action_label == u8"재시도");

        // 막힌 것을 치우고 재시도하면 저장되고 오류가 걷힌다.
        std::error_code error {};
        std::filesystem::remove(folder.path() / L"blocker", error);
        if (toast != nullptr)
            driver.handle(luil::app_message { toast_action_intent { toast->id } });
        WSC_CHECK(driver.state().settings_save_error.empty());
        WSC_CHECK(load_settings(options.settings_path).settings.hide_protected_rows);
        driver.stop_workers();
    }

    WSC_TEST("locale: settings renders one page at a time and remembers each scroll position until close")
    {
        const settings_scratch folder { L"wsc-settings-nav" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };

        // 창 최소 크기에서 표시 페이지의 아래쪽 항목까지 스크롤한다.
        set_window(driver, 960.0f, 600.0f);
        WSC_CHECK(click(driver, { kind_button, u8"tool-settings" }));
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame == nullptr || frame->tree == nullptr)
        {
            driver.stop_workers();
            return;
        }
        WSC_CHECK(frame->tree->find({ luil::ui_element_kind::list, u8"settings-nav" }) != nullptr);
        const luil::ui_element* const host { frame->tree->find({ luil::ui_element_kind::modal_host, u8"settings" }) };
        WSC_CHECK(host != nullptr && host->focus_entry() == luil::ui_element_id(luil::ui_element_kind::list, u8"settings-nav"));
        WSC_CHECK(frame->tree->find({ luil::ui_element_kind::check, u8"settings-rescan-switch" }) != nullptr);

        constexpr std::array<std::u8string_view, settings_category_count> pages {
            u8"general", u8"display", u8"judgment", u8"rules", u8"ai", u8"about"
        };
        for (std::size_t selected = 0; selected < pages.size(); ++selected)
        {
            if (selected > 0)
                WSC_CHECK(click(driver, { luil::ui_element_kind::list_row, u8"settings-nav-" + std::u8string { pages[selected] } }));
            WSC_CHECK(driver.state().settings_view.category == static_cast<settings_category>(selected));
            const std::shared_ptr<const luil::ui_frame> page { driver.make_frame() };
            for (std::size_t index = 0; index < pages.size(); ++index)
            {
                const luil::ui_element* const element { page->tree->find({ kind_layout, u8"settings-" + std::u8string { pages[index] } }) };
                WSC_CHECK((element != nullptr) == (index == selected));
            }
            const auto* const area { dynamic_cast<const luil::scroll_area_element*>(page->tree->find({ luil::ui_element_kind::scroll_area, u8"settings-scroll" })) };
            WSC_CHECK(area != nullptr && area->metrics().scroll_offset == 0.0f);
            if (driver.state().settings_view.category == settings_category::display && area != nullptr)
            {
                WSC_CHECK(page->tree->find({ luil::ui_element_kind::check, u8"settings-hide-protected-switch" }) != nullptr);
                WSC_CHECK(area->metrics().overflowing());
                const float maximum { area->metrics().maximum_scroll };
                driver.handle(luil::app_message { settings_scroll_intent { 10000.0f, true, maximum, settings_category::display } });
                WSC_CHECK(driver.state().settings_view.scroll[selected] == maximum);
                WSC_CHECK(driver.state().settings_view.category == settings_category::display);
            }
            if (driver.state().settings_view.category == settings_category::judgment)
            {
                WSC_CHECK(page->tree->find({ luil::ui_element_kind::check, u8"settings-medium-switch" }) != nullptr);
                WSC_CHECK(page->tree->find({ luil::ui_element_kind::check, u8"settings-redownload-switch" }) != nullptr);
                // 전환 전에 발생한 휠 이벤트가 새 페이지에 영향을 주지 않는다.
                driver.handle(luil::app_message { settings_scroll_intent { -10000.0f, false, 200.0f, settings_category::display } });
                WSC_CHECK(driver.state().settings_view.category == settings_category::judgment);
                WSC_CHECK(driver.state().settings_view.scroll[selected] == 0.0f);
            }
        }

        WSC_CHECK(click(driver, { luil::ui_element_kind::list_row, u8"settings-nav-display" }));
        const std::shared_ptr<const luil::ui_frame> restored { driver.make_frame() };
        const auto* const area { dynamic_cast<const luil::scroll_area_element*>(restored->tree->find({ luil::ui_element_kind::scroll_area, u8"settings-scroll" })) };
        WSC_CHECK(area != nullptr && area->metrics().overflowing() && area->metrics().scroll_offset == area->metrics().maximum_scroll);
        driver.handle(luil::app_message { close_settings_intent {} });

        set_window(driver, 1280.0f, 800.0f);
        open_settings(driver);
        WSC_CHECK(driver.state().settings_view.category == settings_category::general);
        WSC_CHECK(std::ranges::all_of(driver.state().settings_view.scroll, [](const float value) { return value == 0.0f; }));
        const std::shared_ptr<const luil::ui_frame> large { driver.make_frame() };
        const auto* const large_area { large != nullptr && large->tree != nullptr ? dynamic_cast<const luil::scroll_area_element*>(large->tree->find({ luil::ui_element_kind::scroll_area, u8"settings-scroll" })) : nullptr };
        WSC_CHECK(large_area != nullptr && large_area->metrics().overflowing() == false);
        driver.handle(luil::app_message { close_settings_intent {} });

        // Ctrl+,는 창 명령 표의 설정이다.
        const std::optional<std::u8string> matched { luil::match_command(command_table(), luil::key_pressed_event { .key = luil::key_code::comma, .control = true }, luil::command_scope::window) };
        WSC_CHECK(matched.has_value() && *matched == command_ids::settings);
        driver.stop_workers();
    }

    WSC_TEST("settings: the file line shortens LOCALAPPDATA and the location and copy buttons reach the shell")
    {
        WSC_CHECK(settings_display_path(u8"C:\\Users\\me\\AppData\\Local\\plumi\\settings.json", u8"C:\\Users\\me\\AppData\\Local") == u8"%LOCALAPPDATA%\\plumi\\settings.json");
        WSC_CHECK(settings_display_path(u8"c:/users/me/appdata/local/wc/settings.json", u8"C:\\Users\\me\\AppData\\Local\\") == u8"%LOCALAPPDATA%/wc/settings.json");
        // 이웃 폴더(Local2)는 줄이지 않는다.
        WSC_CHECK(settings_display_path(u8"C:\\Users\\me\\AppData\\Local2\\settings.json", u8"C:\\Users\\me\\AppData\\Local") == u8"C:\\Users\\me\\AppData\\Local2\\settings.json");
        WSC_CHECK(recents_description(saved_settings {}) == u8"최근에 연 폴더가 없습니다.");

        const settings_scratch folder { L"wsc-settings-shell" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        std::vector<std::u8string> revealed {};
        std::vector<std::u8string> opened {};
        std::vector<std::u8string> copied {};
        options.shell.reveal = [&revealed](const std::u8string& path) { revealed.push_back(path); return true; };
        options.shell.open_folder = [&opened](const std::u8string& path) { opened.push_back(path); return true; };
        options.shell.copy = [&copied](const std::u8string& text) { copied.push_back(text); return true; };
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        open_settings(driver);
        // 아직 저장한 적이 없으면 폴더를 연다. 저장한 뒤에는 그 파일을 고른 채로 연다.
        WSC_CHECK(click(driver, { kind_button, u8"settings-open-location" }));
        WSC_CHECK(opened.size() == 1 && opened.front() == to_utf8(folder.path().native()));
        driver.handle(luil::app_message { settings_switch_intent { settings_switch::rescan_after_delete, false } });
        WSC_CHECK(click(driver, { kind_button, u8"settings-open-location" }));
        WSC_CHECK(revealed.size() == 1 && revealed.front() == to_utf8(options.settings_path));
        WSC_CHECK(click(driver, { kind_button, u8"settings-copy-path" }));
        WSC_CHECK(copied.size() == 1 && copied.front() == to_utf8(options.settings_path));
        WSC_CHECK(has_toast_text(driver.state(), u8"경로를 복사했습니다"));
        // 로그 폴더가 아직 없으면 만들지 않고 알린다.
        WSC_CHECK(click(driver, { luil::ui_element_kind::list_row, u8"settings-nav-about" }));
        WSC_CHECK(click(driver, { kind_button, u8"settings-open-logs" }));
        WSC_CHECK(has_toast_text(driver.state(), u8"아직 삭제 기록이 없습니다"));
        // 제3자 고지는 아직 꺼진 자리다.
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        const luil::ui_element* const notices { frame != nullptr && frame->tree != nullptr ? frame->tree->find({ kind_button, u8"settings-third-party" }) : nullptr };
        WSC_CHECK(notices != nullptr && notices->enabled() == false);
        driver.stop_workers();
    }

    WSC_TEST("settings: Esc closes the dialog, and window shortcuts stay inside it")
    {
        const settings_scratch folder { L"wsc-settings-keys" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        set_window(driver, 1280.0f, 800.0f);
        open_settings(driver);
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame == nullptr || frame->tree == nullptr)
        {
            driver.stop_workers();
            return;
        }
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(frame->tree);
        // 범주 목록을 눌러 초점을 대화상자 안에 둔다(열 때 초점이 서는 자리다).
        const luil::ui_element* const nav { frame->tree->find({ luil::ui_element_kind::list_row, u8"settings-nav-display" }) };
        WSC_CHECK(nav != nullptr);
        if (nav != nullptr)
        {
            const luil::rect_f box { nav->bounds() };
            const std::chrono::steady_clock::time_point start {};
            static_cast<void>(controller.process(luil::pointer_pressed_event { box.x + box.width / 2.0f, box.y + box.height / 2.0f, luil::pointer_button::left, start }));
            static_cast<void>(controller.process(luil::pointer_released_event { box.x + box.width / 2.0f, box.y + box.height / 2.0f, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }));
        }
        const auto key = [&controller](const luil::key_code code, const bool control = false)
        {
            luil::key_pressed_event event {};
            event.key = code;
            event.control = control;
            return controller.process(event);
        };
        const auto has = [](const std::vector<luil::input_action>& actions, const auto probe)
        {
            return std::ranges::any_of(actions, [probe](const luil::input_action& action)
            {
                const luil::app_message* const message { std::get_if<luil::app_message>(&action) };
                return message != nullptr && probe(*message);
            });
        };
        const auto is_command = [](const luil::app_message& message) { return message.get<run_command_intent>() != nullptr; };
        // F5(다시 스캔)·Ctrl+E(예외로 지정)·Ctrl+,(설정)는 대화상자 밖으로 새지 않는다.
        WSC_CHECK(has(key(luil::key_code::f5), is_command) == false);
        WSC_CHECK(has(key(luil::key_code::key_e, true), is_command) == false);
        WSC_CHECK(has(key(luil::key_code::comma, true), is_command) == false);
        const std::vector<luil::input_action> escape { key(luil::key_code::escape) };
        WSC_CHECK(has(escape, [](const luil::app_message& message) { return message.get<close_settings_intent>() != nullptr; }));
        for (const luil::input_action& action : escape)
        {
            if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                driver.handle(*message);
        }
        WSC_CHECK(driver.state().modal == modal_kind::none);
        driver.stop_workers();
    }
}
