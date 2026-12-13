#include "test_support.h"

#include "domain/size_format.h"
#include "infrastructure/win32/settings_store.h"
#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/views/artifact_table.h"
#include "presentation/workspace_groups.h"
#include "presentation/workspace_view_model.h"

#include "luil/ui/selection_model.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <process.h>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

// 산출물 표의 여러 행 선택과 남은 편집 명령의 test다: Ctrl·Shift 누르기와 키보드 범위, Ctrl+A, 머리 세 상태 체크 상자,
// 여러 행 체크 상자·Space·우클릭 명령, 경로 여러 줄 복사, 예외 폴더 추가(취소·밖·안), 두 번 누르기의 부모 확대,
// 열 보이기·폭 저장, 배율 1.5, 행 색인(행 5만 개).
namespace wsc {
    namespace {
        class selection_scratch
        {
        public:
            explicit selection_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            selection_scratch(const selection_scratch&) = delete;
            selection_scratch& operator=(const selection_scratch&) = delete;

            ~selection_scratch()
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

        // CMake 작업 영역 하나다. 후보는 .vs, 파이썬 캐시 셋, 손으로 쓴 메모가 든 짐작 후보(out\gen, 수동 파일 의심 행)다.
        void make_workspace(const std::filesystem::path& root)
        {
            put_file(root / L"CMakeLists.txt", "project(app)");
            put_file(root / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
            put_file(root / L"a" / L"__pycache__" / L"x.pyc", std::string(4000, 'x'));
            put_file(root / L"b" / L"__pycache__" / L"y.pyc", std::string(3000, 'y'));
            put_file(root / L"c" / L"__pycache__" / L"z.pyc", std::string(2000, 'z'));
            put_file(root / L"out" / L"gen" / L"app.bin", std::string(6000, 'a'));
            put_file(root / L"out" / L"gen" / L"notes.md", "# 손으로 쓴 메모");
            put_file(root / L"src" / L"main.cpp", "int main() {}");
        }

        // 폴더 열기 fixture다. CMake 둘(alpha·beta)과 작업 영역 밖 폴더(loose)다.
        void make_folder(const std::filesystem::path& root)
        {
            put_file(root / L"alpha" / L"CMakeLists.txt", "project(alpha)");
            put_file(root / L"alpha" / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
            put_file(root / L"alpha" / L"out" / L"gen" / L"app.bin", std::string(6000, 'a'));
            put_file(root / L"alpha" / L"out" / L"gen" / L"notes.md", "# 손으로 쓴 메모");
            put_file(root / L"alpha" / L"src" / L"main.cpp", "int main() {}");
            put_file(root / L"beta" / L"CMakeLists.txt", "project(beta)");
            put_file(root / L"beta" / L".vs" / L"Browse.VC.db", std::string(5000, 'b'));
            put_file(root / L"loose" / L"gen-out" / L"z.bin", std::string(3000, 'z'));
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

        [[nodiscard]] bool open_and_wait(cleaner_driver& driver, const std::filesystem::path& root, const open_mode mode = open_mode::workspace)
        {
            driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), mode } });
            return settle(driver, [mode](const app_state& state)
            {
                return state.stage == app_stage::main
                    && state.classes != nullptr
                    && state.row_items != nullptr
                    && (mode == open_mode::workspace || state.overview != nullptr);
            });
        }

        void run(cleaner_driver& driver, const std::u8string_view id)
        {
            driver.handle(luil::app_message { run_command_intent { std::u8string { id } } });
        }

        void type_search(cleaner_driver& driver, const std::u8string_view text)
        {
            luil::text_edit_request insert {};
            insert.target = target_search;
            insert.command = luil::text::text_edit_command::insert;
            insert.text = std::u8string { text };
            driver.handle(luil::app_message { text_edit_intent { insert } });
        }

        // 보이는 산출물 행의 키다(표 순서, 묶음 행 제외).
        [[nodiscard]] std::vector<std::u8string> visible_keys(const app_state& state)
        {
            std::vector<std::u8string> keys {};
            if (state.row_items == nullptr)
                return keys;
            for (const luil::virtual_list_item& item : *state.row_items)
            {
                if (group_of_row_key(item.key).has_value() == false)
                    keys.push_back(item.key);
            }
            return keys;
        }

        [[nodiscard]] const artifact_row* suspect_row(const app_state& state)
        {
            if (state.rows == nullptr)
                return nullptr;
            const auto found { std::ranges::find_if(*state.rows, [](const artifact_row& row) { return row.handwritten_suspect; }) };
            return found == state.rows->end() ? nullptr : &*found;
        }

        [[nodiscard]] bool has_toast(const app_state& state, const std::u8string_view text)
        {
            return std::ranges::any_of(state.toasts, [text](const app_toast& toast) { return toast.text.find(text) != std::u8string::npos; });
        }

        [[nodiscard]] bool has_toast_action(const app_state& state, const toast_action action)
        {
            return std::ranges::any_of(state.toasts, [action](const app_toast& toast) { return toast.action == action; });
        }

        void answer_dialog(cleaner_driver& driver, const luil::file_dialog_status status, const std::filesystem::path& path = {})
        {
            if (driver.state().file_dialog.has_value() == false)
                return;
            luil::file_dialog_result result {};
            result.id = driver.state().file_dialog->id;
            result.status = status;
            if (path.empty() == false)
                result.paths.push_back(to_utf8(path.native()));
            driver.handle(luil::app_message { result });
        }

        // 컨트롤러가 낸 앱 메시지를 driver에 넘긴다.
        void forward(cleaner_driver& driver, const std::vector<luil::input_action>& actions)
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    driver.handle(*message);
            }
        }

        // 그 행의 크기 칸 가운데를 누른다(Ctrl·Shift 수식 키 포함).
        [[nodiscard]] bool click_row(cleaner_driver& driver, luil::interaction_controller& controller, const std::u8string& key, const bool control, const bool shift, const std::chrono::steady_clock::time_point at)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            controller.set_tree(frame->tree);
            const luil::ui_element* const cell { frame->tree->find({ kind_cell, u8"size:" + key }) };
            if (cell == nullptr)
                return false;
            const luil::rect_f box { cell->bounds() };
            luil::pointer_pressed_event press {};
            press.x = box.x + box.width / 2.0f;
            press.y = box.y + box.height / 2.0f;
            press.time = at;
            press.shift = shift;
            press.control = control;
            forward(driver, controller.process(press));
            // 클릭은 뗀 순간의 수식 키로 실행한다(luil pointer_released_event).
            luil::pointer_released_event release {};
            release.x = press.x;
            release.y = press.y;
            release.time = at + std::chrono::milliseconds { 30 };
            release.shift = shift;
            release.control = control;
            forward(driver, controller.process(release));
            return true;
        }

        void press_key(cleaner_driver& driver, luil::interaction_controller& controller, const luil::key_code key, const bool control = false, const bool shift = false)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            controller.set_tree(frame->tree);
            luil::key_pressed_event event {};
            event.key = key;
            event.control = control;
            event.shift = shift;
            forward(driver, controller.process(event));
        }

        [[nodiscard]] bool has_popup(const luil::ui_frame& frame, const std::u8string_view id)
        {
            return std::ranges::any_of(frame.popups, [id](const luil::ui_popup& popup) { return popup.id == id; });
        }
    }

    WSC_TEST("table selection: Ctrl·Shift 누르기, Shift+화살표, Ctrl+A가 고르고 밖에서 고르면 하나로 접힌다")
    {
        const selection_scratch folder { L"wsc-table-pick" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        const std::vector<std::u8string> keys { visible_keys(driver.state()) };
        WSC_CHECK(keys.size() >= 5);
        if (keys.size() < 5)
        {
            driver.stop_workers();
            return;
        }

        // 마우스: 그냥 누르기 → 하나, Shift → 기준점부터 범위, Ctrl → 하나 빼기.
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        std::chrono::steady_clock::time_point at {};
        WSC_CHECK(click_row(driver, controller, keys[0], false, false, at));
        WSC_CHECK(driver.state().table_selection.keys == std::vector<std::u8string> { keys[0] });
        WSC_CHECK(driver.state().selected == keys[0]);
        at += std::chrono::seconds { 2 };
        WSC_CHECK(click_row(driver, controller, keys[2], false, true, at));
        WSC_CHECK(driver.state().table_selection.keys == (std::vector<std::u8string> { keys[0], keys[1], keys[2] }));
        WSC_CHECK(driver.state().selection_summary.rows == 3);
        WSC_CHECK(multi_selected(driver.state()));
        // 상세 카드가 보는 하나는 커서(마지막으로 누른 행)다.
        WSC_CHECK(driver.state().selected == keys[2]);
        at += std::chrono::seconds { 2 };
        WSC_CHECK(click_row(driver, controller, keys[1], true, false, at));
        WSC_CHECK(driver.state().table_selection.keys == (std::vector<std::u8string> { keys[0], keys[2] }));

        // 키보드: Shift+↓는 기준점부터 커서까지 고른다(목록의 키).
        at += std::chrono::seconds { 2 };
        WSC_CHECK(click_row(driver, controller, keys[0], false, false, at));
        press_key(driver, controller, luil::key_code::arrow_down, false, true);
        press_key(driver, controller, luil::key_code::arrow_down, false, true);
        WSC_CHECK(driver.state().table_selection.keys == (std::vector<std::u8string> { keys[0], keys[1], keys[2] }));

        // Ctrl+A(초점이 표에 있음)는 보이는 행을 모두 고른다.
        press_key(driver, controller, luil::key_code::key_a, true, false);
        WSC_CHECK(driver.state().table_selection.keys.size() == keys.size());
        WSC_CHECK(evaluate_command(driver.state(), command_ids::select_all).enabled);
        WSC_CHECK(driver.state().selection_summary.rows == keys.size());

        // 여러 행이면 한 항목 명령은 꺼진다(탐색기에서 보기, 빠른 지정). 경로 복사는 켜진다.
        WSC_CHECK(evaluate_command(driver.state(), command_ids::reveal).enabled == false);
        WSC_CHECK(evaluate_command(driver.state(), command_ids::mark_artifact).enabled == false);
        WSC_CHECK(evaluate_command(driver.state(), command_ids::mark_exclusion).enabled == false);
        WSC_CHECK(evaluate_command(driver.state(), command_ids::copy_path).enabled);

        // 여러 행 상세 카드: "N개 선택" + "M개 체크됨", "<첫 경로> 외 N개", 수치 4열. 탐색기 단추·근거는 없다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const name { frame->tree->find({ kind_label, u8"detail-name" }) };
            WSC_CHECK(name != nullptr && name->accessibility().name == format_count(keys.size()) + u8"개 선택");
            const luil::ui_element* const more { frame->tree->find({ kind_label, u8"detail-path-more" }) };
            WSC_CHECK(more != nullptr && more->accessibility().name == u8"외 " + format_count(keys.size() - 1) + u8"개");
            WSC_CHECK(frame->tree->find({ kind_button, u8"detail-copy" }) != nullptr);
            WSC_CHECK(frame->tree->find({ kind_button, u8"detail-reveal" }) == nullptr);
        }

        // 크기 지도에서 고르면(표 밖) 표 선택이 그 하나로 접힌다.
        driver.handle(luil::app_message { select_node_intent { keys[3] } });
        WSC_CHECK(driver.state().table_selection.keys == std::vector<std::u8string> { keys[3] });
        WSC_CHECK(multi_selected(driver.state()) == false);

        // 찾기로 고른 행이 숨으면 고른 것에서 빠진다(selection_reconcile).
        run(driver, command_ids::select_all);
        type_search(driver, u8"__pycache__");
        WSC_CHECK(driver.state().table_selection.keys.empty() == false);
        for (const std::u8string& key : driver.state().table_selection.keys)
            WSC_CHECK(key.find(u8"__pycache__") != std::u8string::npos);

        // Ctrl+↓는 고른 것을 둔 채 커서만 옮기고, Ctrl+Space는 커서 행을 고른 것에 넣고 뺀다(luil toggle_at_cursor).
        const std::vector<std::u8string> shown { visible_keys(driver.state()) };
        WSC_CHECK(shown.size() >= 2);
        if (shown.size() >= 2)
        {
            at += std::chrono::seconds { 2 };
            WSC_CHECK(click_row(driver, controller, shown[0], false, false, at));
            press_key(driver, controller, luil::key_code::arrow_down, true, false);
            WSC_CHECK(driver.state().table_selection.keys == std::vector<std::u8string> { shown[0] });
            press_key(driver, controller, luil::key_code::space, true, false);
            WSC_CHECK(driver.state().table_selection.keys == (std::vector<std::u8string> { shown[0], shown[1] }));
            press_key(driver, controller, luil::key_code::space, true, false);
            WSC_CHECK(driver.state().table_selection.keys == std::vector<std::u8string> { shown[0] });

            // 찾기 칸에 초점이 있으면 Ctrl+A는 그 칸의 글 전체를 고르고 표 선택은 그대로다.
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            controller.set_tree(frame->tree);
            const luil::ui_element* const search { frame->tree->find({ kind_search_input, std::u8string { search_input_owner } }) };
            WSC_CHECK(search != nullptr);
            if (search != nullptr)
            {
                const luil::rect_f box { search->bounds() };
                at += std::chrono::seconds { 2 };
                luil::pointer_pressed_event press {};
                press.x = box.x + box.width / 2.0f;
                press.y = box.y + box.height / 2.0f;
                press.time = at;
                forward(driver, controller.process(press));
                luil::pointer_released_event release {};
                release.x = press.x;
                release.y = press.y;
                release.time = at + std::chrono::milliseconds { 30 };
                forward(driver, controller.process(release));
                press_key(driver, controller, luil::key_code::key_a, true, false);
                WSC_CHECK(driver.state().table_selection.keys == std::vector<std::u8string> { shown[0] });
                const std::size_t length { driver.state().search.text.size() };
                WSC_CHECK(length > 0);
                WSC_CHECK((std::min)(driver.state().search.caret, driver.state().search.anchor) == 0);
                WSC_CHECK((std::max)(driver.state().search.caret, driver.state().search.anchor) == length);
            }
        }
        driver.stop_workers();
    }

    WSC_TEST("table selection: 머리 체크 상자는 보이는 후보 기준 세 상태이고 의심 행을 새로 체크하지 않는다")
    {
        const selection_scratch folder { L"wsc-table-head" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        const artifact_row* const suspect { suspect_row(driver.state()) };
        WSC_CHECK(suspect != nullptr);
        if (suspect == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::u8string suspect_key { suspect->key };
        run(driver, command_ids::uncheck_all);
        WSC_CHECK(driver.state().checked.empty());
        WSC_CHECK(driver.state().table_check == luil::check_state::unchecked);
        // 머리 체크 상자는 체크 열 머리글 자리(표 본문 위, 체크 열 안)에 선다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const head { frame->tree->find({ luil::ui_element_kind::check, u8"artifact-head-check" }) };
            const luil::ui_element* const table { frame->tree->find({ luil::ui_element_kind::virtual_list, u8"artifacts" }) };
            WSC_CHECK(head != nullptr && table != nullptr);
            if (head != nullptr && table != nullptr)
            {
                WSC_CHECK(head->bounds().y + head->bounds().height <= table->bounds().y + 0.5f);
                WSC_CHECK(head->bounds().x >= table->bounds().x - 0.5f);
                WSC_CHECK(head->bounds().x + head->bounds().width <= table->bounds().x + 30.5f);
            }
        }

        // 없음 → 모두 체크: 의심 행은 건너뛰고 알린다. [되돌리기]가 붙는다.
        const std::size_t toasts_before { driver.state().toasts.size() };
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(driver.state().checked.contains(suspect_key) == false);
        WSC_CHECK(driver.state().checked.empty() == false);
        // 의심 행은 "모두"를 셀 때 빠지므로 모두다.
        WSC_CHECK(driver.state().table_check == luil::check_state::checked);
        WSC_CHECK(driver.state().toasts.size() >= toasts_before + 2);
        WSC_CHECK(has_toast(driver.state(), u8"의심되는 항목 1개"));
        WSC_CHECK(has_toast_action(driver.state(), toast_action::undo_checks));

        // 하나를 풀면 일부다. 일부 → 모두 체크다.
        const std::u8string first { *driver.state().checked.begin() };
        driver.handle(luil::app_message { toggle_check_intent { first } });
        WSC_CHECK(driver.state().table_check == luil::check_state::mixed);
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(driver.state().checked.contains(first));
        WSC_CHECK(driver.state().table_check == luil::check_state::checked);

        // 모두 → 모두 해제다. 손으로 체크한 의심 행도 푼다(덜 지우는 쪽).
        driver.handle(luil::app_message { toggle_check_intent { suspect_key } });
        WSC_CHECK(driver.state().checked.contains(suspect_key));
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(driver.state().checked.empty());

        // 찾기로 좁히면 보이는 행만 체크한다. 숨은 행은 그대로다.
        type_search(driver, u8"__pycache__");
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(driver.state().checked.empty() == false);
        for (const std::u8string& key : driver.state().checked)
            WSC_CHECK(key.find(u8"__pycache__") != std::u8string::npos);
        driver.stop_workers();
    }

    WSC_TEST("table selection: 여러 행의 체크 상자·Space·우클릭 명령은 고른 행 모두에 같은 값을 주고 경로를 여러 줄로 복사한다")
    {
        const selection_scratch folder { L"wsc-table-bulk" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        std::vector<std::u8string> copied {};
        options.shell.copy = [&copied](const std::u8string& text)
        {
            copied.push_back(text);
            return true;
        };
        options.shell.reveal = [](const std::u8string&) { return true; };
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        const artifact_row* const suspect { suspect_row(driver.state()) };
        const std::vector<std::u8string> keys { visible_keys(driver.state()) };
        WSC_CHECK(suspect != nullptr && keys.size() >= 5);
        if (suspect == nullptr || keys.size() < 5)
        {
            driver.stop_workers();
            return;
        }
        const std::u8string suspect_key { suspect->key };
        run(driver, command_ids::uncheck_all);

        // Space(선택한 항목 체크)는 여러 행 모두를 체크한다. 의심 행은 건너뛰고 알린다.
        run(driver, command_ids::select_all);
        run(driver, command_ids::check_selected);
        WSC_CHECK(driver.state().checked.contains(suspect_key) == false);
        WSC_CHECK(driver.state().checked.size() + 1 == driver.state().selection_summary.checkable);
        WSC_CHECK(has_toast(driver.state(), u8"의심되는 항목 1개"));
        WSC_CHECK(has_toast_action(driver.state(), toast_action::undo_checks));
        // 다 체크돼 있으면(의심 행은 세지 않는다) 같은 명령이 모두 푼다.
        WSC_CHECK(command_label(driver.state(), command_ids::check_selected) == u8"선택한 항목 체크 해제");
        run(driver, command_ids::check_selected);
        WSC_CHECK(driver.state().checked.empty());

        // 체크 상자: 고른 행 가운데 하나를 누르면 고른 행 모두가 그 새 값을 받는다.
        driver.handle(luil::app_message { table_pick_intent { keys[0] } });
        driver.handle(luil::app_message { table_pick_intent { keys[1], true } });
        driver.handle(luil::app_message { table_pick_intent { keys[2], true } });
        WSC_CHECK(driver.state().selection_summary.rows == 3);
        driver.handle(luil::app_message { toggle_check_intent { keys[1] } });
        for (std::size_t index = 0; index < 3; ++index)
            WSC_CHECK(driver.state().checked.contains(keys[index]) || keys[index] == suspect_key);
        WSC_CHECK(driver.state().checked.contains(keys[3]) == false);
        driver.handle(luil::app_message { toggle_check_intent { keys[0] } });
        WSC_CHECK(driver.state().checked.empty());

        // 우클릭: 고른 행이면 선택을 둔 채 여러 행 메뉴다 — "N개 항목 체크" · "N개 항목 체크 해제" │ "경로 N개 복사".
        driver.handle(luil::app_message { open_node_menu_intent { keys[2], 100.0f, 100.0f, keys[2] } });
        WSC_CHECK(driver.state().selection_summary.rows == 3);
        WSC_CHECK(driver.state().menu.has_value());
        {
            const std::vector<luil::menu_item_config> items { node_menu_items(driver.state()) };
            WSC_CHECK(items.size() == 3);
            if (items.size() == 3)
            {
                WSC_CHECK(items[0].label == u8"3개 항목 체크" && items[0].key == command_ids::check_selection);
                WSC_CHECK(items[1].label == u8"3개 항목 체크 해제" && items[1].key == command_ids::uncheck_selection);
                WSC_CHECK(items[1].enabled == false);
                WSC_CHECK(items[2].label == u8"경로 3개 복사" && items[2].separator_above);
            }
        }
        run(driver, command_ids::check_selection);
        driver.handle(luil::app_message { close_node_menu_intent {} });
        WSC_CHECK(driver.state().selection_summary.checked >= 2);
        run(driver, command_ids::uncheck_selection);
        WSC_CHECK(driver.state().selection_summary.checked == 0);

        // 경로 여러 줄 복사: 표 순서대로 한 줄에 하나, "경로 N개를 복사했습니다".
        run(driver, command_ids::copy_path);
        WSC_CHECK(copied.size() == 1);
        if (copied.size() == 1)
        {
            const std::u8string base { driver.state().workspace_path + u8"\\" };
            WSC_CHECK(copied.front() == base + keys[0] + u8"\r\n" + base + keys[1] + u8"\r\n" + base + keys[2]);
        }
        WSC_CHECK(has_toast(driver.state(), u8"경로 3개를 복사했습니다"));

        // 고르지 않은 행을 우클릭하면 그 행만 고르고 평소 메뉴다.
        driver.handle(luil::app_message { open_node_menu_intent { keys[4], 100.0f, 100.0f, keys[4] } });
        WSC_CHECK(driver.state().table_selection.keys == std::vector<std::u8string> { keys[4] });
        WSC_CHECK(driver.state().selected == keys[4]);
        WSC_CHECK(node_menu_items(driver.state()).size() > 3);
        driver.handle(luil::app_message { close_node_menu_intent {} });
        driver.stop_workers();
    }

    WSC_TEST("table selection: 예외 폴더 추가는 폴더부터 고르고 취소·밖·안을 가른다")
    {
        const selection_scratch folder { L"wsc-table-exclusion" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, root));
            const std::u8string browse { driver.state().settings.last_browse_folder };

            // 취소하면 아무 일도 없다.
            run(driver, command_ids::add_exclusion);
            WSC_CHECK(driver.state().file_dialog.has_value());
            WSC_CHECK(driver.state().rules.has_value() == false);
            const std::size_t toasts { driver.state().toasts.size() };
            answer_dialog(driver, luil::file_dialog_status::cancelled);
            WSC_CHECK(driver.state().file_dialog.has_value() == false);
            WSC_CHECK(driver.state().rules.has_value() == false);
            WSC_CHECK(driver.state().toasts.size() == toasts);

            // 작업 영역 밖이면 알리고 규칙·예외 관리를 열지 않는다.
            run(driver, command_ids::add_exclusion);
            answer_dialog(driver, luil::file_dialog_status::chosen, folder.path());
            WSC_CHECK(driver.state().rules.has_value() == false);
            WSC_CHECK(has_toast(driver.state(), u8"작업 영역 안의 폴더만 예외로 둘 수 있습니다"));

            // 안이면 그 루트 기준 상대 경로 예외로 예외 탭에 넘겨 연다. 작업 영역 열기의 시작 폴더는 그대로다.
            run(driver, command_ids::add_exclusion);
            answer_dialog(driver, luil::file_dialog_status::chosen, root / L"src");
            WSC_CHECK(driver.state().modal == modal_kind::rules && driver.state().rules.has_value());
            if (driver.state().rules.has_value())
            {
                WSC_CHECK(driver.state().rules->tab == rules_tab::exclusions);
                WSC_CHECK(driver.state().rules->draft.exclusions.size() == 1);
                if (driver.state().rules->draft.exclusions.size() == 1)
                {
                    const user_exclusion& fresh { driver.state().rules->draft.exclusions.front() };
                    WSC_CHECK(fresh.kind == user_match_kind::relative_path);
                    WSC_CHECK(fresh.pattern == u8"src");
                    WSC_CHECK(fresh.workspace == driver.state().workspace_path);
                }
            }
            WSC_CHECK(driver.state().settings.last_browse_folder == browse);
            // 규칙·예외 관리가 떠 있는 동안에는 메뉴 명령이 꺼져 있어(모달 하나) 저장 전 초안을 덮을 길이 없다.
            WSC_CHECK(evaluate_command(driver.state(), command_ids::add_exclusion).enabled == false);
            driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
            driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
            driver.stop_workers();
        }

        // 폴더 열기: 어느 작업 영역에도 들지 않은 곳과 작업 영역 루트 자신은 밖이다. 안이면 그 작업 영역 루트 기준이다.
        const std::filesystem::path many { folder.path() / L"many" };
        make_folder(many);
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        run(driver, command_ids::add_exclusion);
        answer_dialog(driver, luil::file_dialog_status::chosen, many / L"loose" / L"gen-out");
        WSC_CHECK(driver.state().rules.has_value() == false);
        run(driver, command_ids::add_exclusion);
        answer_dialog(driver, luil::file_dialog_status::chosen, many / L"alpha");
        WSC_CHECK(driver.state().rules.has_value() == false);
        run(driver, command_ids::add_exclusion);
        answer_dialog(driver, luil::file_dialog_status::chosen, many / L"alpha" / L"src");
        WSC_CHECK(driver.state().rules.has_value());
        if (driver.state().rules.has_value() && driver.state().rules->draft.exclusions.size() == 1)
        {
            const user_exclusion& fresh { driver.state().rules->draft.exclusions.front() };
            WSC_CHECK(fresh.pattern == u8"src");
            WSC_CHECK(fresh.workspace == driver.state().workspace_path + u8"\\alpha");
        }
        driver.stop_workers();
    }

    WSC_TEST("table selection: 두 번 누르기는 부모 폴더로 확대하고 그 칸을 고르며, 묶음 표도 같은 규칙이다")
    {
        const selection_scratch folder { L"wsc-table-double" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, root));
            driver.handle(luil::app_message { table_double_click_intent { u8"a\\__pycache__" } });
            WSC_CHECK(driver.state().zoom == u8"a");
            WSC_CHECK(driver.state().selected == u8"a\\__pycache__");
            WSC_CHECK(driver.state().table_selection.keys == std::vector<std::u8string> { u8"a\\__pycache__" });
            // 맨 위 항목의 부모는 루트다.
            driver.handle(luil::app_message { table_double_click_intent { u8".vs" } });
            WSC_CHECK(driver.state().zoom.empty());
            WSC_CHECK(driver.state().selected == u8".vs");
            driver.stop_workers();
        }

        // 묶음 행은 그 작업 영역으로 확대한다.
        const std::filesystem::path many { folder.path() / L"many" };
        make_folder(many);
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        driver.handle(luil::app_message { table_double_click_intent { group_row_key(u8"alpha") } });
        WSC_CHECK(driver.state().zoom == u8"alpha");
        // 묶음 표에서도 Ctrl+A는 묶음 행을 빼고 고르며, 머리 체크 상자는 같은 규칙이다(의심 행 제외).
        driver.handle(luil::app_message { select_workspace_intent {} });
        run(driver, command_ids::uncheck_all);
        run(driver, command_ids::select_all);
        WSC_CHECK(driver.state().table_selection.keys.empty() == false);
        for (const std::u8string& key : driver.state().table_selection.keys)
            WSC_CHECK(group_of_row_key(key).has_value() == false);
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\out\\gen") == false);
        WSC_CHECK(driver.state().checked.contains(u8"beta\\.vs"));
        WSC_CHECK(has_toast_action(driver.state(), toast_action::undo_checks));
        driver.stop_workers();
    }

    WSC_TEST("table selection: 열 보이기와 열 폭은 바꾼 대로 그리고 다음 실행에 되살린다")
    {
        // 순수 함수: 끈 열이 넓어진 만큼 이웃이 좁아지고, 최소 폭 아래로 가지 않으며, 마지막 열은 끌 수 없다.
        std::vector<saved_table_column> columns {};
        resize_table_column(columns, u8"name", 10.0f);
        WSC_CHECK_EQ(86.0f, table_column_width(columns, u8"size"));
        resize_table_column(columns, u8"size", -10.0f);
        WSC_CHECK_EQ(76.0f, table_column_width(columns, u8"size"));
        WSC_CHECK_EQ(48.0f, table_column_width(columns, u8"grade"));
        resize_table_column(columns, u8"size", -100.0f);
        WSC_CHECK_EQ(64.0f, table_column_width(columns, u8"size"));
        resize_table_column(columns, u8"rule", 30.0f);
        WSC_CHECK_EQ(50.0f, table_column_width(columns, u8"rule"));
        toggle_table_column(columns, u8"rule");
        WSC_CHECK(table_column_hidden(columns, u8"rule"));
        // 규칙을 숨기면 비용이 마지막 열이라 끌 수 없다.
        resize_table_column(columns, u8"cost", 10.0f);
        WSC_CHECK_EQ(38.0f, table_column_width(columns, u8"cost"));
        reset_table_column_widths(columns);
        WSC_CHECK_EQ(96.0f, table_column_width(columns, u8"size"));
        WSC_CHECK(table_column_hidden(columns, u8"rule"));

        const selection_scratch folder { L"wsc-table-columns" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        std::u8string any_key {};
        {
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, root));
            driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
            const std::vector<std::u8string> keys { visible_keys(driver.state()) };
            any_key = keys.empty() ? std::u8string {} : keys.front();
            // 머리글 우클릭 메뉴(열 보이기 · 열 폭 처음으로)가 뜬다.
            driver.handle(luil::app_message { column_menu_intent { true, 300.0f, 300.0f } });
            WSC_CHECK(has_popup(*driver.make_frame(), u8"artifact-column-menu"));
            driver.handle(luil::app_message { toggle_column_intent { u8"cost" } });
            driver.handle(luil::app_message { column_menu_intent { false } });
            WSC_CHECK(has_popup(*driver.make_frame(), u8"artifact-column-menu") == false);

            // 거르기 단추 메뉴는 분류 강조와 같은 항목 + 보호 행 숨기기다. 자물쇠는 켜고 끄는 단추다.
            driver.handle(luil::app_message { filter_menu_intent { true } });
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(has_popup(*frame, u8"artifact-filter-menu"));
                const luil::ui_element* const filter { frame->tree->find({ kind_button, std::u8string { filter_button_owner } }) };
                const luil::ui_element* const lock { frame->tree->find({ kind_button, std::u8string { hide_protected_button_owner } }) };
                WSC_CHECK(filter != nullptr && filter->accessibility().name == u8"분류 거르기");
                WSC_CHECK(lock != nullptr && lock->accessibility().checked == std::optional<bool> { false });
            }
            const std::vector<luil::menu_item_config> filter_items { filter_menu_items(driver.state()) };
            WSC_CHECK(filter_items.empty() == false && filter_items.back().key == command_ids::hide_protected && filter_items.back().separator_above);
            driver.handle(luil::app_message { filter_menu_intent { false } });
            run(driver, command_ids::hide_protected);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const lock { frame->tree->find({ kind_button, std::u8string { hide_protected_button_owner } }) };
                WSC_CHECK(lock != nullptr && lock->accessibility().checked == std::optional<bool> { true });
            }
            run(driver, command_ids::hide_protected);

            // 이름 열 경계를 끌면 이웃(크기) 열이 좁아진다. 저장은 끌기가 끝날 때다.
            driver.handle(luil::app_message { column_resize_intent { u8"name", 16.0f } });
            driver.handle(luil::app_message { column_resize_finished_intent {} });
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->tree->find({ kind_cell, u8"cost:" + any_key }) == nullptr);
            const luil::ui_element* const size { frame->tree->find({ kind_cell, u8"size:" + any_key }) };
            WSC_CHECK(size != nullptr && std::abs(size->bounds().width - 80.0f) < 0.5f);
            driver.stop_workers();
        }
        const saved_settings saved { load_settings(options.settings_path).settings };
        WSC_CHECK(table_column_hidden(saved.table_columns, u8"cost"));
        WSC_CHECK_EQ(80.0f, table_column_width(saved.table_columns, u8"size"));
        {
            // 다음 실행이 되살린다.
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, root));
            driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->tree->find({ kind_cell, u8"cost:" + any_key }) == nullptr);
            const luil::ui_element* const size { frame->tree->find({ kind_cell, u8"size:" + any_key }) };
            WSC_CHECK(size != nullptr && std::abs(size->bounds().width - 80.0f) < 0.5f);
            driver.handle(luil::app_message { reset_column_widths_intent {} });
            WSC_CHECK_EQ(96.0f, table_column_width(driver.state().settings.table_columns, u8"size"));
            WSC_CHECK(table_column_hidden(driver.state().settings.table_columns, u8"cost"));
            driver.stop_workers();
        }
    }

    WSC_TEST("table selection: 배율 1.5에서 머리 체크 상자·거르기 단추·표가 제자리에 선다")
    {
        const selection_scratch folder { L"wsc-table-scale" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        const float scale { 1.5f };
        const float width { 1280.0f * scale };
        driver.handle(luil::app_message { metrics_intent { width, 800.0f * scale, scale } });
        run(driver, command_ids::select_all);
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        const luil::ui_element* const head { frame->tree->find({ luil::ui_element_kind::check, u8"artifact-head-check" }) };
        const luil::ui_element* const table { frame->tree->find({ luil::ui_element_kind::virtual_list, u8"artifacts" }) };
        const luil::ui_element* const filter { frame->tree->find({ kind_button, std::u8string { filter_button_owner } }) };
        const luil::ui_element* const lock { frame->tree->find({ kind_button, std::u8string { hide_protected_button_owner } }) };
        WSC_CHECK(head != nullptr && table != nullptr && filter != nullptr && lock != nullptr);
        if (head != nullptr && table != nullptr && filter != nullptr && lock != nullptr)
        {
            // 체크 열(30)과 머리글 높이(28)는 배율을 곱한 자리다.
            WSC_CHECK(head->bounds().x + head->bounds().width <= table->bounds().x + 30.0f * scale + 0.5f);
            WSC_CHECK(head->bounds().height <= 28.0f * scale + 0.5f);
            WSC_CHECK(std::abs(filter->bounds().width - 26.0f * scale) < 0.5f);
            WSC_CHECK(lock->bounds().x + lock->bounds().width <= width + 0.5f);
            WSC_CHECK(table->bounds().x + table->bounds().width <= width + 0.5f);
        }
        driver.stop_workers();
    }

    WSC_TEST("table selection: 행 5만 개에서 모두 선택·표 짓기·체크·복사가 선형이다")
    {
        // 판정 없이 행만 세운 상태다. 행 색인이 있어 칸·선택·체크가 키로 행을 찾는 일이 선형 탐색이 아니다.
        const auto measure = [](const std::size_t count)
        {
            app_state state {};
            state.stage = app_stage::main;
            state.workspace_path = u8"C:\\ws";
            auto rows { std::make_shared<std::vector<artifact_row>>() };
            rows->reserve(count);
            for (std::size_t index = 0; index < count; ++index)
            {
                const std::string number { std::to_string(index) };
                artifact_row row {};
                row.key = u8"d" + std::u8string { number.begin(), number.end() } + u8"\\out";
                row.label = row.key;
                row.bytes = 1000 + index;
                row.grade = confidence::certain;
                row.kind = display_class::certain;
                row.rule_id = u8"CM-01";
                row.checkable = true;
                rows->push_back(std::move(row));
            }
            state.rows = rows;
            state.row_index = make_row_index(state.rows);
            state.row_items = std::make_shared<const std::vector<luil::virtual_list_item>>(build_visible_items(state));
            const auto start { std::chrono::steady_clock::now() };
            state.table_selection = luil::selection_select_all({}, *state.row_items);
            state.selection_summary = summarize_selection(state);
            bulk_check_result bulk { apply_selection_check(state, true) };
            state.checked = std::move(bulk.checked);
            state.table_check = visible_check_state(state);
            state.selection_summary = summarize_selection(state);
            // driver가 frame마다 하는 것과 같다: 체크 사본은 체크가 바뀔 때만 뜬다.
            state.checked_view = std::make_shared<const std::set<std::u8string>>(state.checked);
            for (int frame { 0 }; frame < 3; ++frame)
            {
                const std::unique_ptr<luil::ui_element> table { build_artifact_table(state, 600.0f) };
                table->arrange({ { 0.0f, 0.0f, 600.0f, 800.0f }, 1.0f });
            }
            std::u8string text {};
            for (const artifact_row* row : selected_artifact_rows(state))
            {
                text += row->key;
                text += u8"\r\n";
            }
            const auto elapsed { std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start) };
            WSC_CHECK(state.checked.size() == count);
            WSC_CHECK(state.table_check == luil::check_state::checked);
            WSC_CHECK(state.selection_summary.rows == count);
            WSC_CHECK(text.empty() == false);
            return static_cast<long long>(elapsed.count());
        };
        const long long small { std::max<long long>(1, measure(10000)) };
        const long long large { measure(50000) };
        // 5배 행에 제곱이면 25배다. 디버그 빌드의 흔들림을 감안해 넉넉히 12배와 절대 한도를 둔다.
        WSC_CHECK(large < small * 12 + 200);
        WSC_CHECK(large < 8000);
    }
}
