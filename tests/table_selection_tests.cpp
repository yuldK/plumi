#include "test_support.h"

#include "domain/classifier.h"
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
        WSC_CHECK(has_toast(driver.state(), u8"의심 항목 1개"));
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
        WSC_CHECK(has_toast(driver.state(), u8"의심 항목 1개"));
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

        // 폴더 열기: 어느 작업 영역에도 들지 않은 밖 폴더는 거절한다(판정하지 않는 곳이라 지킬 것이 없다). 작업 영역 루트 자신은
        // 그 작업 영역을 통째로 지키는 예외로 받는다(연 폴더 기준, 판정이 그 작업 영역을 건너뛴다). 안이면 그 작업 영역 루트 기준이다.
        // 규칙·예외 관리의 폴더 고르기·빠른 지정도 같은 판단이다(exclusion_pick).
        const std::filesystem::path many { folder.path() / L"many" };
        make_folder(many);
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        run(driver, command_ids::add_exclusion);
        answer_dialog(driver, luil::file_dialog_status::chosen, many / L"loose" / L"gen-out");
        WSC_CHECK(driver.state().rules.has_value() == false);
        WSC_CHECK(exclusion_pick(driver.state(), to_utf8((many / L"loose").native())).ok == false);
        run(driver, command_ids::add_exclusion);
        answer_dialog(driver, luil::file_dialog_status::chosen, many / L"alpha");
        WSC_CHECK(driver.state().rules.has_value());
        if (driver.state().rules.has_value() && driver.state().rules->draft.exclusions.size() == 1)
        {
            const user_exclusion& fresh { driver.state().rules->draft.exclusions.front() };
            WSC_CHECK(fresh.pattern == u8"alpha");
            WSC_CHECK(fresh.workspace == driver.state().workspace_path);
        }
        // 규칙·예외 관리의 폴더 고르기도 같다: 밖이면 거절 글, 루트면 받는다.
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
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
        // 규칙·예외 관리의 "폴더 고르기…"도 같은 판단이다: 밖 폴더는 거절 글을 남기고 새 예외를 만들지 않으며, 루트 자신은 받는다.
        const auto pick_in_dialog = [&driver](const std::filesystem::path& path)
        {
            driver.handle(luil::app_message { rules_pick_folder_intent { true } });
            answer_dialog(driver, luil::file_dialog_status::chosen, path);
        };
        if (driver.state().rules.has_value())
        {
            pick_in_dialog(many / L"loose" / L"gen-out");
            WSC_CHECK(driver.state().rules->draft.exclusions.size() == 1);
            WSC_CHECK(driver.state().rules->save_error == exclusion_outside_text());
            pick_in_dialog(many / L"beta");
            WSC_CHECK(driver.state().rules->draft.exclusions.size() == 2);
            if (driver.state().rules->draft.exclusions.size() == 2)
            {
                const user_exclusion& root_item { driver.state().rules->draft.exclusions.back() };
                WSC_CHECK(root_item.pattern == u8"beta");
                WSC_CHECK(root_item.workspace == driver.state().workspace_path);
            }
            driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
            driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        }

        // 빠른 지정("선택한 폴더를 예외로 지정…")도 같다: 밖 폴더에서는 꺼지고 까닭을 말하며, 작업 영역 루트에서는 켜진다(s3 검증 틀림 2).
        driver.handle(luil::app_message { select_node_intent { u8"loose" } });
        WSC_CHECK(driver.state().selected == u8"loose");
        {
            const command_status status { evaluate_command(driver.state(), command_ids::mark_exclusion) };
            WSC_CHECK(status.enabled == false);
            WSC_CHECK(status.reason.find(u8"작업 영역 밖") != std::u8string::npos);
            // 꺼진 명령이 낡은 frame·UIA로 와도 대화상자를 열지 않는다.
            run(driver, command_ids::mark_exclusion);
            WSC_CHECK(driver.state().quick.has_value() == false);
        }
        driver.handle(luil::app_message { select_workspace_intent { u8"alpha" } });
        WSC_CHECK(evaluate_command(driver.state(), command_ids::mark_exclusion).enabled);
        driver.stop_workers();
    }

    WSC_TEST("table selection: 작업 영역 하나로 연 곳은 스캔 중에도 예외 폴더 추가가 켜지고 누르면 폴더를 고른다")
    {
        // 켜진 명령이 눌러도 조용히 아무 일도 하지 않으면 안 된다(s3 검토 7). 명령 표와 driver가 같은 판단(add_exclusion_available)을 쓴다.
        app_state state {};
        state.stage = app_stage::scanning;
        state.mode = open_mode::workspace;
        state.workspace_path = u8"C:\\ws";
        WSC_CHECK(evaluate_command(state, command_ids::add_exclusion).enabled);
        WSC_CHECK(add_exclusion_available(state));
        // 폴더 열기는 작업 영역을 찾아야(판정이 끝나야) 어디가 안인지 안다.
        state.mode = open_mode::folder_of_workspaces;
        WSC_CHECK(evaluate_command(state, command_ids::add_exclusion).enabled == false);
        WSC_CHECK(add_exclusion_available(state) == false);

        const selection_scratch folder { L"wsc-table-exclusion-scan" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        // 스캔이 오래 걸리도록 파일을 많이 둔다. 그래도 끝났으면 스캔 중 단계는 확인하지 못한 것이라 건너뛴다.
        for (int index { 0 }; index < 3000; ++index)
            put_file(root / L"bulk" / (L"f" + std::to_wstring(index) + L".txt"), "x");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::workspace } });
        if (driver.state().stage == app_stage::scanning)
        {
            WSC_CHECK(evaluate_command(driver.state(), command_ids::add_exclusion).enabled);
            run(driver, command_ids::add_exclusion);
            WSC_CHECK(driver.state().file_dialog.has_value());
            answer_dialog(driver, luil::file_dialog_status::chosen, root / L"src");
            WSC_CHECK(driver.state().modal == modal_kind::rules);
            if (driver.state().rules.has_value() && driver.state().rules->draft.exclusions.size() == 1)
                WSC_CHECK(driver.state().rules->draft.exclusions.front().pattern == u8"src");
            driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
            driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        }
        driver.stop_workers();
    }

    WSC_TEST("candidate tree: 경로만 묶고 접기·보기 전환·검색 뒤에도 실제 후보의 체크를 유지한다")
    {
        const selection_scratch folder { L"wsc-table-tree" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        put_file(root / L"a" / L"lib" / L"__pycache__" / L"z.pyc", std::string(3000, 'z'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        const app_state& state { driver.state() };
        const auto depth = [&state](const std::u8string_view key)
        {
            const auto& items { *state.row_items };
            const auto found { std::ranges::find(items, key, &luil::virtual_list_item::key) };
            return found == items.end() ? -1 : found->depth;
        };
        const std::u8string leaf { u8"a\\lib\\__pycache__" };
        const std::u8string parent { folder_row_key(u8"a") };
        const std::size_t count { state.visible_candidates };
        WSC_CHECK(state.settings.candidate_tree == false && depth(leaf) == 0);
        run(driver, command_ids::uncheck_all);
        run(driver, command_ids::candidate_tree);
        WSC_CHECK(depth(parent) == 0 && depth(folder_row_key(u8"a\\lib")) == 1 && depth(leaf) == 2);
        WSC_CHECK(depth(u8"a\\__pycache__") == 1 && depth(u8"b\\__pycache__") == 1);
        WSC_CHECK(std::ranges::count(*state.row_items, parent, &luil::virtual_list_item::key) == 1);
        const auto frame { driver.make_frame() };
        const auto* const button { frame->tree->find({ kind_button, u8"artifact-tree" }) };
        WSC_CHECK(button != nullptr && button->accessibility().checked == std::optional<bool> { true });
        WSC_CHECK(frame->tree->find({ luil::ui_element_kind::check, u8"artifact-check:" + parent }) == nullptr);

        driver.handle(luil::app_message { table_pick_intent { parent } });
        WSC_CHECK(state.selected == u8"a" && state.selection_summary.rows == 0);
        run(driver, command_ids::select_all);
        WSC_CHECK(std::ranges::none_of(state.table_selection.keys, is_folder_row));
        driver.handle(luil::app_message { folder_expand_intent { u8"a", false } });
        WSC_CHECK(depth(leaf) == -1 && depth(parent) == 0 && state.visible_candidates == count);
        const auto collapsed { driver.make_frame() };
        const auto* const head { collapsed->tree->find({ luil::ui_element_kind::check, u8"artifact-head-check" }) };
        WSC_CHECK(head != nullptr && head->tooltip().find(u8"접은 폴더 안의 후보 포함") != std::u8string::npos);
        WSC_CHECK(evaluate_command(state, command_ids::candidate_tree).checked);
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(state.checked.contains(leaf) && state.checked.contains(parent) == false);
        const auto checked { state.checked };
        driver.handle(luil::app_message { table_double_click_intent { parent } });
        WSC_CHECK(depth(leaf) == 2 && state.checked == checked);
        run(driver, command_ids::candidate_tree);
        WSC_CHECK(depth(parent) == -1 && depth(leaf) == 0 && state.checked == checked);
        run(driver, command_ids::candidate_tree);
        driver.handle(luil::app_message { folder_expand_intent { u8"a", false } });
        type_search(driver, u8"lib");
        WSC_CHECK(depth(leaf) == 2 && depth(folder_row_key(u8"b")) == -1 && state.checked == checked);
        driver.stop_workers();

        cleaner_driver restored { options };
        WSC_CHECK(restored.state().settings.candidate_tree);
        restored.stop_workers();
    }

    WSC_TEST("candidate tree: 작업 영역별로 같은 이름의 폴더를 독립적으로 접고 펼친다")
    {
        const selection_scratch folder { L"wsc-table-tree-workspaces" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        for (const auto* const workspace : { L"alpha", L"beta" })
            put_file(root / workspace / L"lib" / L"__pycache__" / L"z.pyc", std::string(3000, 'z'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root, open_mode::folder_of_workspaces));
        run(driver, command_ids::candidate_tree);
        driver.handle(luil::app_message { folder_expand_intent { u8"alpha\\lib", false } });
        const auto& items { *driver.state().row_items };
        const auto left { std::ranges::find(items, folder_row_key(u8"alpha\\lib"), &luil::virtual_list_item::key) };
        const auto right { std::ranges::find(items, u8"beta\\lib\\__pycache__", &luil::virtual_list_item::key) };
        WSC_CHECK(left != items.end() && left->depth == 1 && left->label == u8"lib" && left->expansion == luil::list_expansion::collapsed);
        WSC_CHECK(right != items.end() && right->depth == 2);
        WSC_CHECK(std::ranges::find(items, u8"alpha\\lib\\__pycache__", &luil::virtual_list_item::key) == items.end());
        WSC_CHECK(std::ranges::find(items, folder_row_key(u8"alpha"), &luil::virtual_list_item::key) == items.end());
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

    namespace {
        // s3 고침 시험의 폴더 열기 fixture다. make_folder(alpha·beta·loose)에 VS 작업 영역 gamma와 이름이 긴 작업 영역을 더한다.
        void make_wide_folder(const std::filesystem::path& root)
        {
            make_folder(root);
            put_file(root / L"gamma" / L"gamma.sln", "Microsoft Visual Studio Solution File");
            put_file(root / L"gamma" / L".vs" / L"Browse.VC.db", std::string(4000, 'g'));
            put_file(root / L"a-really-long-workspace-folder-name-for-review-purposes" / L"CMakeLists.txt", "project(long)");
            put_file(root / L"a-really-long-workspace-folder-name-for-review-purposes" / L".vs" / L"Browse.VC.db", std::string(2000, 'l'));
        }

        [[nodiscard]] const app_toast* toast_of(const app_state& state, const toast_action action)
        {
            // 가장 최근 알림이다(같은 동작의 알림이 여럿이면 마지막 것).
            for (auto toast { state.toasts.rbegin() }; toast != state.toasts.rend(); ++toast)
            {
                if (toast->action == action)
                    return &*toast;
            }
            return nullptr;
        }

        [[nodiscard]] bool is_checked(const cleaner_driver& driver, const std::u8string_view key)
        {
            return driver.state().checked.contains(std::u8string { key });
        }
    }

    namespace {
        // 스캔이 한 메시지 사이에 끝나지 않을 만큼 파일을 더한다(작은 파일 count개). 스캔 중에 온 메시지를 보는 시험이 쓴다.
        void add_bulk(const std::filesystem::path& folder, const int count)
        {
            std::error_code error {};
            std::filesystem::create_directories(folder, error);
            for (int index { 0 }; index < count; ++index)
            {
                std::ofstream stream { folder / (L"f" + std::to_wstring(index) + L".txt"), std::ios::binary };
                stream << "x";
            }
        }

        void type_into(cleaner_driver& driver, const luil::text_input_target target, const std::u8string_view text)
        {
            driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target, .command = luil::text::text_edit_command::insert, .text = std::u8string { text } } } });
        }

        [[nodiscard]] bool wait_new_classes(cleaner_driver& driver, const std::shared_ptr<const classification>& before)
        {
            return settle(driver, [&before](const app_state& state) { return state.classes != before && state.stage == app_stage::main && state.row_items != nullptr; });
        }
    }

    WSC_TEST("fix: 묶음 체크·규칙의 [되돌리기]는 그 뒤 손으로 바꾼 행을 되살리지 않는다")
    {
        const selection_scratch folder { L"wsc-fix-undo" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));

        // s3 검토 T1: 모두 해제 → alpha\.vs 손 체크 → 모두 체크 → 지키려고 alpha\.vs를 손으로 풂 → [되돌리기].
        // 되돌린 뒤 alpha\.vs가 다시 체크되면 사용자가 일부러 푼 행이 휴지통으로 간다.
        run(driver, command_ids::uncheck_all);
        driver.handle(luil::app_message { toggle_check_intent { u8"alpha\\.vs" } });
        run(driver, command_ids::check_all);
        const app_toast* const bulk { toast_of(driver.state(), toast_action::undo_checks) };
        WSC_CHECK(bulk != nullptr);
        const std::uint64_t bulk_id { bulk != nullptr ? bulk->id : 0 };
        WSC_CHECK(is_checked(driver, u8"beta\\.vs"));
        driver.handle(luil::app_message { toggle_check_intent { u8"alpha\\.vs" } });
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs") == false);
        // [되돌리기]는 그대로 살아 있다(손 체크 하나로 거두지 않는다).
        WSC_CHECK(toast_of(driver.state(), toast_action::undo_checks) != nullptr);
        driver.handle(luil::app_message { toast_action_intent { bulk_id } });
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs") == false);
        WSC_CHECK(is_checked(driver, u8"beta\\.vs") == false);

        // 반대 방향: 모두 해제 뒤 손으로 체크한 행은 되돌려도 체크로 남는다(사용자가 방금 고른 값이 이긴다).
        run(driver, command_ids::check_all);
        run(driver, command_ids::uncheck_all);
        const app_toast* const cleared { toast_of(driver.state(), toast_action::undo_checks) };
        const std::uint64_t cleared_id { cleared != nullptr ? cleared->id : 0 };
        driver.handle(luil::app_message { toggle_check_intent { u8"gamma\\.vs" } });
        driver.handle(luil::app_message { toggle_check_intent { u8"beta\\.vs" } });
        driver.handle(luil::app_message { toggle_check_intent { u8"beta\\.vs" } });
        driver.handle(luil::app_message { toast_action_intent { cleared_id } });
        WSC_CHECK(is_checked(driver, u8"gamma\\.vs"));
        WSC_CHECK(is_checked(driver, u8"beta\\.vs") == false);
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs"));
        // 의심 행은 되돌리기로도 새로 체크하지 않는다(restore_checks 규칙 그대로).
        if (const artifact_row* const suspect { suspect_row(driver.state()) }; suspect != nullptr)
            WSC_CHECK(is_checked(driver, suspect->key) == false);

        // 규칙(기본 규칙 켜고 끄기)의 [되돌리기]도 같다. 다시 판정을 거쳐 체크를 통째로 되살리는 길이다.
        run(driver, command_ids::check_all);
        const std::shared_ptr<const classification> before_toggle { driver.state().classes };
        run(driver, std::u8string { command_ids::builtin_prefix } + u8"python");
        WSC_CHECK(settle(driver, [&before_toggle](const app_state& state) { return state.classes != before_toggle && state.stage == app_stage::main; }));
        const app_toast* const rules { toast_of(driver.state(), toast_action::undo_builtin_rules) };
        WSC_CHECK(rules != nullptr);
        const std::uint64_t rules_id { rules != nullptr ? rules->id : 0 };
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs"));
        driver.handle(luil::app_message { toggle_check_intent { u8"alpha\\.vs" } });
        const std::shared_ptr<const classification> before_undo { driver.state().classes };
        driver.handle(luil::app_message { toast_action_intent { rules_id } });
        WSC_CHECK(settle(driver, [&before_undo](const app_state& state) { return state.classes != before_undo && state.stage == app_stage::main; }));
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs") == false);
        WSC_CHECK(is_checked(driver, u8"beta\\.vs"));
        driver.stop_workers();
    }

    WSC_TEST("fix: 접은 묶음의 행도 보이는 후보로 세고, 분류별 체크는 보고 있는 작업 영역 안만 다룬다")
    {
        const selection_scratch folder { L"wsc-fix-groups" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });

        // s3 검토 T2: 묶음을 모두 접어도 보이는 후보 수와 머리 체크 상자가 그대로다(머리 상자·모두 체크가 접힌 행을 다루는 것과 맞춘다).
        run(driver, command_ids::uncheck_all);
        const std::size_t expanded { driver.state().visible_candidates };
        WSC_CHECK(expanded >= 4);
        for (const std::u8string_view name : { u8"alpha", u8"beta", u8"gamma", u8"a-really-long-workspace-folder-name-for-review-purposes" })
            driver.handle(luil::app_message { group_expand_intent { std::u8string { name }, false } });
        WSC_CHECK(driver.state().visible_candidates == expanded);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const head { frame != nullptr ? frame->tree->find({ luil::ui_element_kind::check, u8"artifact-head-check" }) : nullptr };
            WSC_CHECK(head != nullptr);
            if (head != nullptr)
                WSC_CHECK(head->tooltip().find(u8"접은 묶음 포함") != std::u8string::npos);
        }
        // 머리 상자는 접힌 묶음의 행도 체크하고(의심 행은 건너뜀), 묶음 머리의 세 상태가 그것을 보인다.
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs") && is_checked(driver, u8"beta\\.vs") && is_checked(driver, u8"gamma\\.vs"));
        WSC_CHECK(group_check_state(driver.state(), u8"beta") == luil::check_state::checked);
        for (const std::u8string_view name : { u8"alpha", u8"beta", u8"gamma", u8"a-really-long-workspace-folder-name-for-review-purposes" })
            driver.handle(luil::app_message { group_expand_intent { std::u8string { name }, true } });

        // s3 검토 T5: 사이드바로 beta를 고른 채 분류별 체크를 하면 beta의 행만 다룬다. 메뉴의 개수·크기도 beta 기준이다.
        run(driver, command_ids::uncheck_all);
        driver.handle(luil::app_message { select_workspace_intent { u8"beta" } });
        const artifact_row* const alpha_row { find_row(driver.state(), u8"alpha\\.vs") };
        WSC_CHECK(alpha_row != nullptr);
        if (alpha_row != nullptr)
        {
            std::u8string id {};
            for (const std::u8string_view suffix : { u8"certain", u8"candidate", u8"review", u8"dependency" })
            {
                const std::u8string probe { std::u8string { command_ids::check_class_prefix } + std::u8string { suffix } };
                if (command_class(probe) == alpha_row->kind)
                    id = probe;
            }
            WSC_CHECK(id.empty() == false);
            const command_status status { evaluate_command(driver.state(), id) };
            WSC_CHECK(status.detail.starts_with(u8"1개 · "));
            run(driver, id);
            WSC_CHECK(is_checked(driver, u8"beta\\.vs"));
            WSC_CHECK(is_checked(driver, u8"alpha\\.vs") == false);
            WSC_CHECK(is_checked(driver, u8"gamma\\.vs") == false);
            // 체크 표시도 beta 안만 본다.
            WSC_CHECK(evaluate_command(driver.state(), id).checked);
            // "전체"로 돌아가면 메뉴는 다시 모든 작업 영역을 센다.
            driver.handle(luil::app_message { select_workspace_intent {} });
            WSC_CHECK(evaluate_command(driver.state(), id).checked == false);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 묶음 행·선택·기록·밖 묶음 머리 — Space는 묶음 체크, Ctrl+누르기로 비우면 카드도 비고, 두 번 누르기는 기록 한 칸")
    {
        const selection_scratch folder { L"wsc-fix-rows" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));

        // s3 검토 11: 묶음 행을 고르고 Space를 누르면 그 묶음의 보이는 후보를 체크한다(의심 행은 건너뛰고 알린다, [되돌리기] 있음).
        run(driver, command_ids::uncheck_all);
        driver.handle(luil::app_message { table_pick_intent { group_row_key(u8"alpha") } });
        {
            const command_status status { evaluate_command(driver.state(), command_ids::check_selected) };
            WSC_CHECK(status.enabled);
            WSC_CHECK(status.label == u8"이 작업 영역 후보 모두 체크");
        }
        run(driver, command_ids::check_selected);
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs"));
        WSC_CHECK(is_checked(driver, u8"beta\\.vs") == false);
        if (const artifact_row* const suspect { suspect_row(driver.state()) }; suspect != nullptr)
            WSC_CHECK(is_checked(driver, suspect->key) == false);
        WSC_CHECK(has_toast(driver.state(), u8"의심 항목 1개"));
        WSC_CHECK(has_toast_action(driver.state(), toast_action::undo_checks));
        WSC_CHECK(evaluate_command(driver.state(), command_ids::check_selected).label == u8"이 작업 영역 후보 체크 해제");
        run(driver, command_ids::check_selected);
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs") == false);

        // s3 검증 10: 여러 행을 고른 카드의 첫 경로는 연 곳 기준 상대 경로이고, 절대 경로는 툴팁에 둔다.
        driver.handle(luil::app_message { table_pick_intent { u8"alpha\\.vs" } });
        driver.handle(luil::app_message { table_pick_intent { u8"beta\\.vs", true, false } });
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const path { frame != nullptr ? frame->tree->find({ kind_label, u8"detail-path" }) : nullptr };
            const luil::ui_element* const more { frame != nullptr ? frame->tree->find({ kind_label, u8"detail-path-more" }) : nullptr };
            WSC_CHECK(path != nullptr && more != nullptr);
            if (path != nullptr && more != nullptr)
            {
                const std::u8string shown { path->accessibility().name };
                WSC_CHECK(shown == u8"alpha\\.vs" || shown == u8"beta\\.vs");
                WSC_CHECK(path->tooltip().size() > shown.size() && path->tooltip().ends_with(shown));
                WSC_CHECK(same_path(to_wide(path->tooltip().substr(0, path->tooltip().size() - shown.size() - 1)), to_wide(driver.state().workspace_path)));
                WSC_CHECK(more->accessibility().name == u8"외 1개");
            }
        }

        // s3 검토 T3: 하나뿐인 선택을 Ctrl+누르기로 풀면 상세 카드의 대상도 비운다. Space가 보이지 않는 선택을 뒤집지 않는다.
        driver.handle(luil::app_message { table_pick_intent { u8"beta\\.vs" } });
        WSC_CHECK(driver.state().selected == u8"beta\\.vs");
        driver.handle(luil::app_message { table_pick_intent { u8"beta\\.vs", true, false } });
        WSC_CHECK(driver.state().table_selection.keys.empty());
        WSC_CHECK(driver.state().selected.empty());
        run(driver, command_ids::check_selected);
        WSC_CHECK(is_checked(driver, u8"beta\\.vs") == false);

        // s3 검토 T4: "작업 영역 밖" 묶음 머리("|")를 우클릭해도 루트 자리 메뉴를 열지 않고 앞선 선택을 바꾸지 않는다.
        driver.handle(luil::app_message { table_pick_intent { u8"beta\\.vs" } });
        driver.handle(luil::app_message { open_node_menu_intent { u8"", 10.0f, 10.0f, u8"|" } });
        WSC_CHECK(driver.state().menu.has_value() == false);
        WSC_CHECK(driver.state().selected == u8"beta\\.vs");
        // 작업 영역 묶음 머리 우클릭은 그 작업 영역 메뉴다.
        driver.handle(luil::app_message { open_node_menu_intent { u8"alpha", 10.0f, 10.0f, group_row_key(u8"alpha") } });
        WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == u8"alpha");
        driver.handle(luil::app_message { close_menus_intent {} });

        // s3 검토 T8: beta 안에 확대한 채 사이드바 두 번 누르기로 alpha에 가면 기록은 한 칸이고, 뒤로 한 번에 beta\.vs로 돌아온다.
        driver.handle(luil::app_message { select_workspace_intent {} });
        driver.handle(luil::app_message { zoom_into_intent { u8"beta\\.vs" } });
        const std::u8string deep { driver.state().zoom };
        WSC_CHECK(deep.starts_with(u8"beta"));
        const std::size_t history { driver.state().zoom_back.size() };
        driver.handle(luil::app_message { zoom_workspace_intent { u8"alpha" } });
        WSC_CHECK(driver.state().zoom == u8"alpha");
        WSC_CHECK(driver.state().workspace_filter == u8"alpha");
        WSC_CHECK(driver.state().zoom_back.size() == history + 1);
        run(driver, command_ids::back);
        WSC_CHECK(driver.state().zoom == deep);
        WSC_CHECK(current_workspace(driver.state()) == u8"beta");

        // s3 검증 4: 고른 것 없이 지도에서 작업 영역을 확대하면 상세 카드도 그 작업 영역 요약이다(표·사이드바와 같은 대상).
        driver.handle(luil::app_message { select_workspace_intent {} });
        driver.handle(luil::app_message { zoom_into_intent { u8"gamma" } });
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(driver.state().selected.empty());
            WSC_CHECK(frame != nullptr && frame->tree->find({ kind_button, u8"detail-open-workspace" }) != nullptr);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 표 머리의 작업 영역 칩은 가운데를 줄여 거르기·자물쇠 단추를 창 안에 둔다(배율 1.0·1.5·2.0)")
    {
        const selection_scratch folder { L"wsc-fix-chip" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        put_file(many / L"plumi" / L"CMakeLists.txt", "project(plumi)");
        put_file(many / L"plumi" / L".vs" / L"Browse.VC.db", std::string(2500, 'c'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        for (const std::u8string_view name : { std::u8string_view { u8"plumi" }, std::u8string_view { u8"a-really-long-workspace-folder-name-for-review-purposes" } })
        {
            driver.handle(luil::app_message { select_workspace_intent { std::u8string { name } } });
            for (const float panel_delta : { 0.0f, -2000.0f })
            {
                if (panel_delta != 0.0f)
                {
                    driver.handle(luil::app_message { panel_resize_intent { panel_delta } });
                    driver.handle(luil::app_message { panel_resize_finished_intent {} });
                }
                for (const float scale : { 1.0f, 1.5f, 2.0f })
                {
                    const float width { 1280.0f * scale };
                    driver.handle(luil::app_message { metrics_intent { width, 800.0f * scale, scale } });
                    const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                    WSC_CHECK(frame != nullptr && frame->tree != nullptr);
                    if (frame == nullptr || frame->tree == nullptr)
                        continue;
                    const luil::ui_element* const lock { frame->tree->find({ kind_button, u8"artifact-hide-protected" }) };
                    const luil::ui_element* const filter { frame->tree->find({ kind_button, u8"artifact-filter" }) };
                    const luil::ui_element* const chip { frame->tree->find({ kind_button, u8"artifact-head-workspace" }) };
                    WSC_CHECK(lock != nullptr && filter != nullptr && chip != nullptr);
                    if (lock == nullptr || filter == nullptr || chip == nullptr)
                        continue;
                    WSC_CHECK(lock->bounds().x + lock->bounds().width <= width + 0.5f);
                    WSC_CHECK(filter->bounds().x + filter->bounds().width <= lock->bounds().x + 0.5f);
                    // 줄인 칩의 전체 이름은 툴팁에 남는다.
                    WSC_CHECK(chip->tooltip().starts_with(std::u8string { name } + u8" — "));
                }
            }
            driver.handle(luil::app_message { panel_resize_intent { 100.0f } });
            driver.handle(luil::app_message { panel_resize_finished_intent {} });
        }

        // fix(c8b F6): 찾는 중이면 배지가 "n / N"으로 넓어진다. 배지 몫을 글로 어림해 최소 패널에서도 단추가 창 안에 남는다.
        driver.handle(luil::app_message { select_workspace_intent { u8"a-really-long-workspace-folder-name-for-review-purposes" } });
        driver.handle(luil::app_message { panel_resize_intent { -2000.0f } });
        driver.handle(luil::app_message { panel_resize_finished_intent {} });
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_search, .command = luil::text::text_edit_command::insert, .text = u8"." } } });
        WSC_CHECK(artifact_count_text(driver.state()).find(u8" / ") != std::u8string::npos);
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            const float width { 1280.0f * scale };
            driver.handle(luil::app_message { metrics_intent { width, 800.0f * scale, scale } });
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const lock { frame != nullptr ? frame->tree->find({ kind_button, u8"artifact-hide-protected" }) : nullptr };
            const luil::ui_element* const filter { frame != nullptr ? frame->tree->find({ kind_button, u8"artifact-filter" }) : nullptr };
            WSC_CHECK(lock != nullptr && filter != nullptr);
            if (lock == nullptr || filter == nullptr)
                continue;
            WSC_CHECK(lock->bounds().x + lock->bounds().width <= width + 0.5f);
            WSC_CHECK(filter->bounds().x + filter->bounds().width <= lock->bounds().x + 0.5f);
        }
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_search, .command = luil::text::text_edit_command::clear } } });
        driver.handle(luil::app_message { panel_resize_intent { 100.0f } });
        driver.handle(luil::app_message { panel_resize_finished_intent {} });

        // "전체"의 묶음 표에서도 긴 작업 영역 이름은 이름 열 안에서 가운데를 줄인다. 줄이지 않으면 크기 칸 위로 겹쳐 그려진다.
        driver.handle(luil::app_message { select_workspace_intent {} });
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        {
            const std::u8string long_name { u8"a-really-long-workspace-folder-name-for-review-purposes" };
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const title { frame != nullptr ? frame->tree->find({ kind_label, u8"artifact-group-title:" + group_row_key(long_name) }) : nullptr };
            WSC_CHECK(title != nullptr);
            if (title != nullptr)
            {
                WSC_CHECK(title->tooltip() == long_name);
                WSC_CHECK(title->accessibility().name != long_name);
                WSC_CHECK(title->accessibility().name.find(u8"…") != std::u8string::npos);
            }
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 기본 체크 설정의 [되돌리기]도 그 뒤 손으로 바꾼 행을 되살리지 않는다(판정이 끝난 뒤와 도는 중)")
    {
        const selection_scratch folder { L"wsc-fix-judgment" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        // 검토(M) 행을 둔다. 기본 체크 설정을 켜면 새로 체크되고, 되돌리면 다시 풀린다.
        put_file(many / L"alpha" / L"build" / L"CMakeCache.txt", "CMAKE_PROJECT_NAME:STATIC=alpha");
        put_file(many / L"alpha" / L"build" / L"obj" / L"a.obj", std::string(7000, 'o'));
        put_file(many / L"beta" / L"build" / L"CMakeCache.txt", "CMAKE_PROJECT_NAME:STATIC=beta");
        put_file(many / L"beta" / L"build" / L"obj" / L"b.obj", std::string(7000, 'p'));
        // 판정이 한 메시지 사이에 끝나지 않을 만큼 노드를 더한다(판정이 도는 중의 길을 실제로 타게 한다).
        add_bulk(many / L"loose" / L"bulk", 3000);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        const artifact_row* const build_row { find_row(driver.state(), u8"beta\\build") };
        WSC_CHECK(build_row != nullptr);
        if (build_row == nullptr)
        {
            driver.stop_workers();
            return;
        }
        WSC_CHECK(is_checked(driver, u8"beta\\build") == false);
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs") && is_checked(driver, u8"beta\\.vs"));

        // (가) 판정이 끝난 뒤: 설정을 켬 → 새로 체크된 걸 보고 alpha\.vs를 지키려고 손으로 풂 → [되돌리기].
        // 되돌린 뒤 alpha\.vs가 다시 체크되면 사용자가 일부러 푼 행이 휴지통으로 간다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::settings } } });
        {
            const std::shared_ptr<const classification> before { driver.state().classes };
            driver.handle(luil::app_message { settings_switch_intent { settings_switch::check_medium_by_default, true } });
            WSC_CHECK(settle(driver, [&before](const app_state& state) { return state.classes != before && state.stage == app_stage::main; }));
        }
        driver.handle(luil::app_message { close_settings_intent {} });
        WSC_CHECK(is_checked(driver, u8"beta\\build"));
        const app_toast* const judged { toast_of(driver.state(), toast_action::undo_judgment) };
        WSC_CHECK(judged != nullptr);
        const std::uint64_t judged_id { judged != nullptr ? judged->id : 0 };
        driver.handle(luil::app_message { toggle_check_intent { u8"alpha\\.vs" } });
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs") == false);
        {
            const std::shared_ptr<const classification> before { driver.state().classes };
            driver.handle(luil::app_message { toast_action_intent { judged_id } });
            WSC_CHECK(settle(driver, [&before](const app_state& state) { return state.classes != before && state.stage == app_stage::main; }));
        }
        WSC_CHECK(driver.state().settings.check_medium_by_default == false);
        WSC_CHECK(is_checked(driver, u8"beta\\build") == false);
        WSC_CHECK(is_checked(driver, u8"beta\\.vs"));
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs") == false);

        // (나) 판정이 도는 중: 설정을 켠 직후 결과가 오기 전에 beta\.vs를 손으로 푼다. 그 값은 판정이 끝나며 만드는
        // [되돌리기] 사본(judgment_pending_)에도 들어가야 한다.
        driver.handle(luil::app_message { toggle_check_intent { u8"alpha\\.vs" } });
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs"));
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::settings } } });
        const std::shared_ptr<const classification> before_switch { driver.state().classes };
        driver.handle(luil::app_message { settings_switch_intent { settings_switch::check_medium_by_default, true } });
        driver.handle(luil::app_message { close_settings_intent {} });
        driver.handle(luil::app_message { toggle_check_intent { u8"beta\\.vs" } });
        // handle()은 메시지마다 결과를 먼저 비운다. 토글 뒤에도 판정이 그대로면 손 체크가 판정이 도는 중(judgment_pending_ 사본)에
        // 들어간 것이다. 아니면 "판정이 끝난 뒤" 길을 탄 것이라 이 시험이 보려는 길이 아니다(s3n review_c8b F4).
        const bool toggled_while_judging { driver.state().classes == before_switch && is_checked(driver, u8"beta\\.vs") == false };
        std::printf("    judgment while running: toggled=%d\n", toggled_while_judging ? 1 : 0);
        WSC_CHECK(toggled_while_judging);
        WSC_CHECK(settle(driver, [&before_switch](const app_state& state) { return state.classes != before_switch && state.stage == app_stage::main; }));
        WSC_CHECK(is_checked(driver, u8"beta\\.vs") == false);
        const app_toast* const pending { toast_of(driver.state(), toast_action::undo_judgment) };
        WSC_CHECK(pending != nullptr);
        const std::uint64_t pending_id { pending != nullptr ? pending->id : 0 };
        // [되돌리기]를 누른 직후 되돌리는 판정이 도는 동안(restore_checks_ 사본) alpha\.vs를 손으로 푼다. 되돌린 뒤에도 풀린 채여야 한다.
        const std::shared_ptr<const classification> before { driver.state().classes };
        driver.handle(luil::app_message { toast_action_intent { pending_id } });
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs"));
        driver.handle(luil::app_message { toggle_check_intent { u8"alpha\\.vs" } });
        const bool toggled_while_restoring { driver.state().classes == before && is_checked(driver, u8"alpha\\.vs") == false };
        std::printf("    undo while running: toggled=%d\n", toggled_while_restoring ? 1 : 0);
        WSC_CHECK(toggled_while_restoring);
        WSC_CHECK(settle(driver, [&before](const app_state& state) { return state.classes != before && state.stage == app_stage::main; }));
        WSC_CHECK(is_checked(driver, u8"beta\\.vs") == false);
        WSC_CHECK(is_checked(driver, u8"alpha\\.vs") == false);
        WSC_CHECK(is_checked(driver, u8"beta\\build") == false);

        // 되돌리는 판정이 도는 중에 [모두 체크 해제]를 누르면 앞선 되돌리기 사본이 뒤늦게 체크를 덮지 않는다.
        driver.handle(luil::app_message { toggle_check_intent { u8"alpha\\.vs" } });
        run(driver, std::u8string { command_ids::builtin_prefix } + u8"python");
        const auto changed { driver.state().classes };
        const app_toast* const rules { toast_of(driver.state(), toast_action::undo_builtin_rules) };
        WSC_CHECK(rules != nullptr);
        if (rules != nullptr)
        {
            driver.handle(luil::app_message { toast_action_intent { rules->id } });
            run(driver, command_ids::uncheck_all);
            WSC_CHECK(driver.state().checked.empty());
            WSC_CHECK(settle(driver, [&changed](const app_state& state) { return state.classes != changed && state.judging == judgment_state::current; }));
            WSC_CHECK(is_checked(driver, u8"alpha\\.vs") == false);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 열 폭은 위 한계에서 멈추고, 정렬 중인 열을 숨기면 정렬이 보이는 열로 돌아간다")
    {
        // 깨진 설정 값(1e9)이나 이름 열 경계를 왼쪽으로 끝없이 끌어도 열이 표를 끝없이 늘이지 않는다(s3 검토 14).
        std::vector<saved_table_column> columns { saved_table_column { .key = u8"size", .width = 1.0e9f } };
        WSC_CHECK(table_column_width(columns, u8"size") <= 600.0f);
        columns.clear();
        resize_table_column(columns, u8"name", -5000.0f);
        WSC_CHECK(table_column_width(columns, u8"size") <= 600.0f);
        resize_table_column(columns, u8"size", 5000.0f);
        WSC_CHECK(table_column_width(columns, u8"size") <= 600.0f);
        WSC_CHECK(table_column_width(columns, u8"grade") >= 38.0f);

        const selection_scratch folder { L"wsc-fix-sort" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        driver.handle(luil::app_message { table_sort_intent { u8"cost" } });
        WSC_CHECK(driver.state().settings.sort_column == u8"cost");
        driver.handle(luil::app_message { toggle_column_intent { u8"cost" } });
        WSC_CHECK(driver.state().settings.sort_column == u8"size");
        WSC_CHECK(driver.state().settings.sort_descending);
        {
            // 값만이 아니라 표 행 순서도 크기 내림차순으로 돌아온다(s3n review_c8b — 정렬 되돌림 시험 약점).
            const std::vector<std::u8string> keys { visible_keys(driver.state()) };
            WSC_CHECK(keys.size() >= 2);
            std::uint64_t previous { UINT64_MAX };
            for (const std::u8string& key : keys)
            {
                const artifact_row* const row { find_row(driver.state(), key) };
                WSC_CHECK(row != nullptr && row->bytes <= previous);
                previous = row != nullptr ? row->bytes : previous;
            }
        }
        driver.handle(luil::app_message { table_sort_intent { u8"size" } });
        driver.handle(luil::app_message { toggle_column_intent { u8"size" } });
        WSC_CHECK(driver.state().settings.sort_column == u8"name");
        driver.stop_workers();
    }

    WSC_TEST("fix: 작업 영역 루트를 지킨 예외는 범위를 풀 수 없고, 그 작업 영역을 따로 열어도 지킨다")
    {
        const selection_scratch folder { L"wsc-fix-root-exclusion" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));

            // (가) 빠른 지정 "이 폴더만": 범위를 "모든 작업 영역"으로 바꾸려 해도 연 폴더에 묶인다(s3n review_c8b F3).
            driver.handle(luil::app_message { select_node_intent { u8"alpha" } });
            run(driver, command_ids::mark_exclusion);
            WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
            if (driver.state().quick.has_value())
            {
                driver.handle(luil::app_message { quick_rule_scope_intent { false } });
                WSC_CHECK(driver.state().quick->this_workspace);
                const std::shared_ptr<const classification> before { driver.state().classes };
                driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
                WSC_CHECK(wait_new_classes(driver, before));
            }
            // (나) 빠른 지정 "같은 이름 모두"(폴더 이름)도 루트 대상이면 연 폴더에 묶인다.
            driver.handle(luil::app_message { select_node_intent { u8"beta" } });
            run(driver, command_ids::mark_exclusion);
            WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
            if (driver.state().quick.has_value())
            {
                driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::same_name } });
                WSC_CHECK(driver.state().quick->this_workspace);
                const std::shared_ptr<const classification> before { driver.state().classes };
                driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
                WSC_CHECK(wait_new_classes(driver, before));
            }
            const std::vector<user_exclusion>& saved { driver.state().settings.user_rules.exclusions };
            WSC_CHECK(saved.size() == 2);
            for (const user_exclusion& item : saved)
                WSC_CHECK(same_path(to_wide(item.workspace), many.native()));

            // (다) 규칙·예외 관리의 "모든 작업 영역으로 바꾸기"도 그 예외에는 없고, 와도 범위를 풀지 않는다.
            driver.handle(luil::app_message { open_rules_intent { rules_tab::exclusions, {} } });
            WSC_CHECK(driver.state().modal == modal_kind::rules);
            if (driver.state().rules.has_value() && saved.empty() == false)
            {
                driver.handle(luil::app_message { rules_select_intent { rules_tab::exclusions, saved.front().id } });
                {
                    const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                    WSC_CHECK(frame->tree->find({ kind_button, u8"rules-scope-all" }) == nullptr);
                }
                driver.handle(luil::app_message { rules_set_scope_intent { false } });
                const user_exclusion* const draft { find_user_exclusion(driver.state().rules->draft, saved.front().id) };
                WSC_CHECK(draft != nullptr && draft->workspace.empty() == false);
                driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
            }
            driver.stop_workers();
        }

        // (라) 같은 설정으로 alpha·beta를 따로 열면 루트를 지킨 예외가 그 작업 영역 전체를 지킨다(.vs가 체크되지 않는다).
        for (const wchar_t* const name : { L"alpha", L"beta" })
        {
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, many / name));
            WSC_CHECK(is_checked(driver, u8".vs") == false);
            const artifact_row* const row { find_row(driver.state(), u8".vs") };
            WSC_CHECK(row == nullptr || row->checkable == false);
            // 작업 영역 하나로 연 이곳에서도 연 폴더(many)에 묶인 예외는 범위를 풀 수 없다. 풀면 바로 이 보호가 사라진다.
            driver.handle(luil::app_message { open_rules_intent { rules_tab::exclusions, {} } });
            const std::vector<user_exclusion>& kept { driver.state().settings.user_rules.exclusions };
            WSC_CHECK(driver.state().rules.has_value() && kept.size() == 2);
            if (driver.state().rules.has_value())
            {
                for (const user_exclusion& item : kept)
                {
                    driver.handle(luil::app_message { rules_select_intent { rules_tab::exclusions, item.id } });
                    {
                        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                        WSC_CHECK(frame->tree->find({ kind_button, u8"rules-scope-all" }) == nullptr);
                    }
                    driver.handle(luil::app_message { rules_set_scope_intent { false } });
                    const user_exclusion* const draft { find_user_exclusion(driver.state().rules->draft, item.id) };
                    WSC_CHECK(draft != nullptr && same_path(to_wide(draft->workspace), many.native()));
                }
                driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
            }
            driver.stop_workers();
        }

        // (마) 작업 영역 하나로 연 곳 자신에 묶인 평범한 예외는 전처럼 범위를 바꿀 수 있다.
        {
            // 위 예외가 alpha를 통째로 지키니 빈 설정으로 연다.
            cleaner_options plain { options };
            plain.settings_path = (folder.path() / L"plain.json").native();
            cleaner_driver driver { plain };
            WSC_CHECK(open_and_wait(driver, many / L"alpha"));
            driver.handle(luil::app_message { select_node_intent { u8".vs" } });
            run(driver, command_ids::mark_exclusion);
            WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->scope_locked == false);
            if (driver.state().quick.has_value())
            {
                driver.handle(luil::app_message { quick_rule_scope_intent { false } });
                WSC_CHECK(driver.state().quick->this_workspace == false);
                driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
            }
            driver.stop_workers();
        }
    }

    WSC_TEST("fix: 루트 예외는 연 폴더를 작업 영역 하나로 열거나 그 부모를 폴더 열기로 열어도 범위를 풀 수 없다")
    {
        const selection_scratch folder { L"wsc-fix-root-lock-mark" };
        const std::filesystem::path top { folder.path() / L"top" };
        const std::filesystem::path many { top / L"many" };
        make_wide_folder(many);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        // 폴더 열기(many)에서 작업 영역 루트 alpha를 예외로 둔다(빠른 지정 "이 폴더만").
        {
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
            driver.handle(luil::app_message { select_node_intent { u8"alpha" } });
            run(driver, command_ids::mark_exclusion);
            WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->scope_locked);
            if (driver.state().quick.has_value())
            {
                const std::shared_ptr<const classification> before { driver.state().classes };
                driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
                WSC_CHECK(wait_new_classes(driver, before));
            }
            WSC_CHECK(driver.state().settings.user_rules.exclusions.size() == 1);
            driver.stop_workers();
        }
        // 만든 예외에는 묶임 표시와 기준 폴더(many)가 저장되고 다시 읽어도 남는다.
        {
            const settings_load_result loaded { load_settings(options.settings_path) };
            WSC_CHECK(loaded.ok && loaded.settings.user_rules.exclusions.size() == 1);
            if (loaded.settings.user_rules.exclusions.size() == 1)
            {
                const user_exclusion& item { loaded.settings.user_rules.exclusions.front() };
                WSC_CHECK(same_path(to_wide(item.locked_base), many.native()));
                WSC_CHECK(same_path(to_wide(item.workspace), many.native()));
                // 손으로 범위를 비운 파일이어도 표시가 있으면 범위는 기준 폴더로 읽힌다.
                saved_settings edited { loaded.settings };
                edited.user_rules.exclusions.front().workspace.clear();
                const std::filesystem::path hand { folder.path() / L"hand.json" };
                WSC_CHECK(save_settings(hand.native(), edited));
                const settings_load_result reread { load_settings(hand.native()) };
                WSC_CHECK(reread.ok && reread.settings.user_rules.exclusions.size() == 1);
                if (reread.settings.user_rules.exclusions.size() == 1)
                    WSC_CHECK(same_path(to_wide(reread.settings.user_rules.exclusions.front().workspace), many.native()));
            }
        }
        // 두 꼴을 따로 보려고 만든 직후의 설정을 떠 둔다.
        const std::filesystem::path made { folder.path() / L"made.json" };
        std::filesystem::copy_file(options.settings_path, made, std::filesystem::copy_options::overwrite_existing);

        // 열어 보고 범위를 "모든 작업 영역"으로 바꾸려 한 뒤 저장한다. 범위는 many에 남고, 그 뒤 alpha를 따로 열어도 지킨다.
        //  - (가) many를 작업 영역 하나로 연다. (나) many의 부모 top을 폴더 열기로 연다.
        const auto try_unlock = [&options, &many, &made](const std::filesystem::path& opened, const open_mode mode, const std::u8string& vs_key)
        {
            std::filesystem::copy_file(made, options.settings_path, std::filesystem::copy_options::overwrite_existing);
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, opened, mode));
            // 예외가 alpha를 통째로 지킨다.
            WSC_CHECK(is_checked(driver, vs_key) == false);
            const artifact_row* const row { find_row(driver.state(), vs_key) };
            WSC_CHECK(row == nullptr || row->checkable == false);
            driver.handle(luil::app_message { open_rules_intent { rules_tab::exclusions, {} } });
            const std::vector<user_exclusion> kept { driver.state().settings.user_rules.exclusions };
            WSC_CHECK(driver.state().rules.has_value() && kept.size() == 1);
            if (driver.state().rules.has_value() && kept.size() == 1)
            {
                driver.handle(luil::app_message { rules_select_intent { rules_tab::exclusions, kept.front().id } });
                {
                    const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                    WSC_CHECK(frame->tree->find({ kind_button, u8"rules-scope-all" }) == nullptr);
                }
                driver.handle(luil::app_message { rules_set_scope_intent { false } });
                const user_exclusion* const draft { find_user_exclusion(driver.state().rules->draft, kept.front().id) };
                WSC_CHECK(draft != nullptr && same_path(to_wide(draft->workspace), many.native()));
                driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
            }
            driver.stop_workers();
            const settings_load_result loaded { load_settings(options.settings_path) };
            WSC_CHECK(loaded.ok && loaded.settings.user_rules.exclusions.size() == 1);
            if (loaded.settings.user_rules.exclusions.size() == 1)
                WSC_CHECK(same_path(to_wide(loaded.settings.user_rules.exclusions.front().workspace), many.native()));
            cleaner_driver alone { options };
            WSC_CHECK(open_and_wait(alone, many / L"alpha"));
            WSC_CHECK(is_checked(alone, u8".vs") == false);
            alone.stop_workers();
        };
        try_unlock(many, open_mode::workspace, u8"alpha\\.vs");
        try_unlock(top, open_mode::folder_of_workspaces, u8"many\\alpha\\.vs");
    }

    WSC_TEST("fix: 작업 영역에 묶인 평범한 예외는 그 하위 폴더를 연 실행에서 다른 규칙을 저장해도 묶임 표시가 붙지 않는다")
    {
        const selection_scratch folder { L"wsc-fix-plain-exclusion-mark" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_folder(many);
        const std::filesystem::path alpha { many / L"alpha" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        // alpha를 작업 영역 하나로 열고 out\gen을 "이 작업 영역" 예외로 둔다(범위 alpha, 묶이지 않음).
        {
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, alpha));
            driver.handle(luil::app_message { select_node_intent { u8"out\\gen" } });
            run(driver, command_ids::mark_exclusion);
            WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->scope_locked == false);
            if (driver.state().quick.has_value())
            {
                driver.handle(luil::app_message { quick_rule_scope_intent { true } });
                const std::shared_ptr<const classification> before { driver.state().classes };
                driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
                WSC_CHECK(wait_new_classes(driver, before));
            }
            const std::vector<user_exclusion>& saved { driver.state().settings.user_rules.exclusions };
            WSC_CHECK(saved.size() == 1 && saved.front().locked_base.empty());
            driver.stop_workers();
        }
        // alpha\out을 열면 추론이 범위를 묶는다. 그 실행에서 다른 규칙(기본 규칙 끄기)을 저장해도 그 예외에 표시가 붙지 않는다.
        {
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, alpha / L"out"));
            driver.handle(luil::app_message { open_rules_intent { rules_tab::builtin, {} } });
            driver.handle(luil::app_message { rules_set_enabled_intent { rules_tab::builtin, u8"VS-03", false } });
            driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
            WSC_CHECK(driver.state().modal == modal_kind::none);
            driver.stop_workers();
        }
        {
            const settings_load_result loaded { load_settings(options.settings_path) };
            WSC_CHECK(loaded.ok && loaded.settings.user_rules.exclusions.size() == 1);
            if (loaded.settings.user_rules.exclusions.size() == 1)
                WSC_CHECK(loaded.settings.user_rules.exclusions.front().locked_base.empty());
        }
        // alpha를 다시 열면 전처럼 범위를 "모든 작업 영역"으로 바꿀 수 있다.
        {
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, alpha));
            driver.handle(luil::app_message { open_rules_intent { rules_tab::exclusions, {} } });
            const std::vector<user_exclusion> kept { driver.state().settings.user_rules.exclusions };
            WSC_CHECK(driver.state().rules.has_value() && kept.size() == 1);
            if (driver.state().rules.has_value() && kept.size() == 1)
            {
                driver.handle(luil::app_message { rules_select_intent { rules_tab::exclusions, kept.front().id } });
                driver.handle(luil::app_message { rules_set_scope_intent { false } });
                const user_exclusion* const draft { find_user_exclusion(driver.state().rules->draft, kept.front().id) };
                WSC_CHECK(draft != nullptr && draft->workspace.empty());
                driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
            }
            driver.stop_workers();
        }
    }

    WSC_TEST("fix: 다시 스캔 중 늦게 온 손 체크 해제는 스캔 끝에 되살아나지 않는다")
    {
        const selection_scratch folder { L"wsc-fix-carried" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        add_bulk(root / L"src" / L"bulk", 3000);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        WSC_CHECK(is_checked(driver, u8".vs"));

        // F5 직전에 누른 체크 상자의 메시지(낡은 frame·UIA)가 다시 스캔이 시작된 뒤에 온다(s3n review_c8b F9).
        const std::shared_ptr<const classification> before { driver.state().classes };
        run(driver, command_ids::rescan);
        driver.handle(luil::app_message { toggle_check_intent { u8".vs" } });
        const bool during_scan { driver.state().stage == app_stage::scanning };
        WSC_CHECK(wait_new_classes(driver, before));
        if (during_scan)
            WSC_CHECK(is_checked(driver, u8".vs") == false);
        std::printf("    toggle during rescan: %d\n", during_scan ? 1 : 0);
        WSC_CHECK(during_scan);
        driver.stop_workers();
    }

    WSC_TEST("fix: 규칙 [되돌리기]는 손으로 푼 폴더의 안쪽 행을 되살리지 않는다")
    {
        const selection_scratch folder { L"wsc-fix-nested-undo" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        // 마커로 확인한 빌드 트리 둘(CM-01 확실, 처음부터 체크)이다. CMakeFiles가 있고 캐시가 가리키는 소스·자기 위치가 실제와
        // 같아야 확실이다.
        for (const wchar_t* const config : { L"Debug", L"Release" })
        {
            const std::filesystem::path tree { root / L"out" / config };
            const std::string cache {
                "CMAKE_HOME_DIRECTORY:INTERNAL=" + tree.parent_path().parent_path().generic_string() + "\r\n"
                + "CMAKE_CACHEFILE_DIR:INTERNAL=" + tree.generic_string() + "\r\n"
            };
            put_file(tree / L"CMakeCache.txt", cache);
            put_file(tree / L"CMakeFiles" / L"cmake.check_cache", "# generated");
            put_file(tree / L"obj" / L"a.obj", std::string(7000, 'd'));
        }
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        WSC_CHECK(is_checked(driver, u8"out\\Debug") && is_checked(driver, u8"out\\Release"));

        // 조건 `out`(상대 경로)을 저장하면 행이 out 하나로 바뀐다(s3n review_c8b F5).
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        driver.handle(luil::app_message { rules_set_kind_intent { user_match_kind::relative_path } });
        type_into(driver, target_rules_pattern, u8"out");
        {
            const std::shared_ptr<const classification> before { driver.state().classes };
            driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
            WSC_CHECK(driver.state().modal == modal_kind::none);
            WSC_CHECK(wait_new_classes(driver, before));
        }
        WSC_CHECK(find_row(driver.state(), u8"out") != nullptr);
        WSC_CHECK(find_row(driver.state(), u8"out\\Debug") == nullptr);
        const app_toast* const saved { toast_of(driver.state(), toast_action::undo_rules_save) };
        WSC_CHECK(saved != nullptr);
        const std::uint64_t saved_id { saved != nullptr ? saved->id : 0 };
        // 지키려고 out을 손으로 푼다.
        if (is_checked(driver, u8"out") == false)
            driver.handle(luil::app_message { toggle_check_intent { u8"out" } });
        driver.handle(luil::app_message { toggle_check_intent { u8"out" } });
        WSC_CHECK(is_checked(driver, u8"out") == false);
        {
            const std::shared_ptr<const classification> before { driver.state().classes };
            driver.handle(luil::app_message { toast_action_intent { saved_id } });
            WSC_CHECK(wait_new_classes(driver, before));
        }
        WSC_CHECK(find_row(driver.state(), u8"out\\Debug") != nullptr);
        WSC_CHECK(is_checked(driver, u8"out\\Debug") == false);
        WSC_CHECK(is_checked(driver, u8"out\\Release") == false);
        // 관계없는 행은 되돌린 값 그대로다.
        WSC_CHECK(is_checked(driver, u8".vs"));
        driver.stop_workers();
    }

    WSC_TEST("fix: 창 닫기를 묻는 중 늦게 온 규칙 열기는 물음을 거두지 않고, 빠른 지정의 쓴 글을 버리지 않는다")
    {
        const selection_scratch folder { L"wsc-fix-late-open-rules" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));

        // 규칙·예외 관리: 초안을 바꾼 채 창 닫기 → 묻는 중에 상세 카드 링크(낡은 frame·UIA)가 온다(s3n review_c8b F8).
        run(driver, command_ids::manage_rules);
        driver.handle(luil::app_message { rules_add_intent { rules_tab::exclusions } });
        type_into(driver, target_rules_pattern, u8"keep-me");
        driver.handle(luil::app_message { window_close_request_intent {} });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->confirm_close);
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->confirm_close);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::exclusions);
        driver.handle(luil::app_message { open_rules_with_draft_intent { .rule = user_artifact_rule { .pattern = u8"late" } } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->confirm_close);
        WSC_CHECK(driver.state().rules.has_value() && std::ranges::none_of(driver.state().rules->draft.rules, [](const user_artifact_rule& rule) { return rule.pattern == u8"late"; }));
        driver.handle(luil::app_message { rules_close_intent { rules_close::keep } });
        // 묻지 않는 동안의 규칙 창에서는 탭 바꾸기 링크를 받는다.
        driver.handle(luil::app_message { open_rules_intent { rules_tab::builtin, {} } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::builtin);
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        WSC_CHECK(driver.state().modal == modal_kind::none);

        // 빠른 지정: 메모를 쓴 채 늦게 온 링크가 대화상자를 말없이 바꾸지 않는다.
        driver.handle(luil::app_message { select_node_intent { u8"out\\gen" } });
        run(driver, command_ids::mark_exclusion);
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        type_into(driver, target_quick_note, u8"손으로 받은 것");
        driver.handle(luil::app_message { window_close_request_intent {} });
        WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->confirm_close);
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->note.text == u8"손으로 받은 것");
        WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->confirm_close);

        // 설정 대화상자의 관리 링크는 그대로 연다.
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
        driver.stop_workers();
    }

    WSC_TEST("fix: 폴더 열기 첫 스캔 중에는 규칙 창의 폴더 고르기가 꺼지고, 고른 경로의 대소문자가 달라도 같은 폴더로 받는다")
    {
        const selection_scratch folder { L"wsc-fix-pick-scan" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        add_bulk(many / L"loose" / L"bulk", 3000);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };

        // (가) 첫 스캔이 도는 동안: 폴더 고르기를 거절 글("밖")로 받지 않는다(s3n review_c8b F1).
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(many.native()), open_mode::folder_of_workspaces } });
        run(driver, command_ids::manage_rules);
        driver.handle(luil::app_message { rules_tab_intent { rules_tab::exclusions } });
        driver.handle(luil::app_message { rules_pick_folder_intent { true } });
        const bool during_scan { driver.state().stage == app_stage::scanning };
        if (during_scan)
        {
            WSC_CHECK(driver.state().file_dialog.has_value() == false);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const pick { frame->tree->find({ kind_button, u8"rules-pick-folder" }) };
                WSC_CHECK(pick == nullptr || pick->enabled() == false);
            }
            answer_dialog(driver, luil::file_dialog_status::chosen, many / L"alpha" / L"src");
            WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->save_error != exclusion_outside_text());
        }
        std::printf("    pick during first scan: %d\n", during_scan ? 1 : 0);
        WSC_CHECK(during_scan);
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.overview != nullptr; }));

        // (나) 스캔이 끝나면 고를 수 있다. 대소문자를 바꿔 적어도 작업 영역 안으로 받는다(s3n review_c8b F10).
        const std::filesystem::path shouting { many / L"ALPHA" / L"SRC" };
        WSC_CHECK(exclusion_pick(driver.state(), to_utf8(shouting.native())).ok);
        WSC_CHECK(exclusion_pick(driver.state(), to_utf8((many / L"LOOSE").native())).ok == false);
        driver.handle(luil::app_message { rules_pick_folder_intent { true } });
        WSC_CHECK(driver.state().file_dialog.has_value());
        answer_dialog(driver, luil::file_dialog_status::chosen, shouting);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->save_error.empty());
        if (driver.state().rules.has_value() && driver.state().rules->draft.exclusions.empty() == false)
        {
            const user_exclusion& added { driver.state().rules->draft.exclusions.back() };
            WSC_CHECK(same_path(to_wide(added.pattern), L"src"));
            WSC_CHECK(same_path(to_wide(added.workspace), (many / L"alpha").native()));
        }
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        driver.stop_workers();
    }

    WSC_TEST("fix: 붙여 넣은 절대 경로는 범위도 그 작업 영역으로 묶어 다른 작업 영역의 같은 경로를 잡지 않는다")
    {
        const selection_scratch folder { L"wsc-fix-paste-scope" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        put_file(many / L"alpha" / L"tools" / L"gen" / L"x.bin", std::string(3000, 'x'));
        put_file(many / L"beta" / L"tools" / L"gen" / L"y.bin", std::string(3000, 'y'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        const std::u8string alpha { to_utf8((many / L"alpha").native()) };
        const std::u8string absolute { to_utf8((many / L"alpha" / L"tools" / L"gen").native()) };

        // (가) 규칙·예외 관리의 조건(상대 경로)에 붙여 넣기(s3n 검토 2 A).
        driver.handle(luil::app_message { select_node_intent { u8"alpha\\src" } });
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        driver.handle(luil::app_message { rules_set_kind_intent { user_match_kind::relative_path } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.rules.back().workspace.empty());
        type_into(driver, target_rules_pattern, absolute);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.rules.back().pattern == u8"tools\\gen");
        WSC_CHECK(driver.state().rules.has_value() && same_path(to_wide(driver.state().rules->draft.rules.back().workspace), to_wide(alpha)));
        // (나) 폴더 이름 칸에 붙여 넣은 뒤 "상대 경로로 바꾸기"도 같다.
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        type_into(driver, target_rules_pattern, absolute);
        driver.handle(luil::app_message { rules_set_kind_intent { user_match_kind::relative_path } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.rules.back().pattern == u8"tools\\gen");
        WSC_CHECK(driver.state().rules.has_value() && same_path(to_wide(driver.state().rules->draft.rules.back().workspace), to_wide(alpha)));
        // 저장하면 beta의 같은 경로는 후보가 아니고 체크되지 않는다.
        {
            const std::shared_ptr<const classification> before { driver.state().classes };
            driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
            WSC_CHECK(wait_new_classes(driver, before));
        }
        WSC_CHECK(find_row(driver.state(), u8"alpha\\tools\\gen") != nullptr);
        WSC_CHECK(find_row(driver.state(), u8"beta\\tools\\gen") == nullptr);
        WSC_CHECK(is_checked(driver, u8"beta\\tools\\gen") == false);

        // (다) 빠른 지정 직접 입력: 범위를 "모든 작업 영역"으로 둔 채 붙여 넣어도 그 작업 영역으로 묶는다.
        driver.handle(luil::app_message { select_node_intent { u8"alpha\\src" } });
        run(driver, command_ids::mark_artifact);
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        if (driver.state().quick.has_value())
        {
            driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::this_folder } });
            driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::custom } });
            driver.handle(luil::app_message { quick_rule_scope_intent { false } });
            WSC_CHECK(driver.state().quick->this_workspace == false);
            driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_quick_pattern, .command = luil::text::text_edit_command::select_all } } });
            type_into(driver, target_quick_pattern, absolute);
            WSC_CHECK(driver.state().quick->pattern.text == u8"tools\\gen");
            WSC_CHECK(driver.state().quick->this_workspace);
            driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 의심 행 [보기]는 다시 스캔 중에는 기다리고, 다른 작업 영역을 고른 뒤에는 그 행의 작업 영역으로 간다")
    {
        const selection_scratch folder { L"wsc-fix-reveal" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        add_bulk(many / L"loose" / L"bulk", 3000);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        const artifact_row* const suspect { suspect_row(driver.state()) };
        WSC_CHECK(suspect != nullptr && suspect->workspace == u8"alpha");
        const std::u8string suspect_key { suspect != nullptr ? suspect->key : std::u8string {} };
        const auto held_toast = [&driver]
        {
            run(driver, command_ids::uncheck_all);
            run(driver, command_ids::check_all);
            const app_toast* const toast { toast_of(driver.state(), toast_action::reveal_held_back) };
            return toast != nullptr ? toast->id : std::uint64_t { 0 };
        };

        // (가) 다시 스캔 중에 누르면 알림과 기록이 남는다(s3n 검토 1 F5).
        {
            const std::uint64_t toast { held_toast() };
            WSC_CHECK(toast != 0);
            const std::shared_ptr<const classification> before { driver.state().classes };
            run(driver, command_ids::rescan);
            driver.handle(luil::app_message { toast_action_intent { toast } });
            const bool during_scan { driver.state().stage == app_stage::scanning };
            if (during_scan)
            {
                WSC_CHECK(std::ranges::any_of(driver.state().toasts, [toast](const app_toast& item) { return item.id == toast; }));
                WSC_CHECK(driver.state().held_back_reveals.empty() == false);
            }
            std::printf("    reveal during rescan: %d\n", during_scan ? 1 : 0);
            WSC_CHECK(during_scan);
            WSC_CHECK(wait_new_classes(driver, before));
        }

        // (나) 사이드바에서 beta를 고른 뒤 누르면 alpha로 가서 그 행을 고른다.
        {
            const std::uint64_t toast { held_toast() };
            WSC_CHECK(toast != 0);
            driver.handle(luil::app_message { select_workspace_intent { u8"beta" } });
            WSC_CHECK(driver.state().workspace_filter == u8"beta");
            driver.handle(luil::app_message { toast_action_intent { toast } });
            WSC_CHECK(driver.state().workspace_filter == u8"alpha");
            WSC_CHECK(std::ranges::find(driver.state().table_selection.keys, suspect_key) != driver.state().table_selection.keys.end());
            WSC_CHECK(is_checked(driver, suspect_key) == false);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 작업 영역을 닫거나 다른 곳을 열면 개관 캐시가 옛 판을 놓는다")
    {
        const selection_scratch folder { L"wsc-fix-overview-cache" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };

        // (가) 닫기(s3n review_c8b F2).
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        {
            const std::weak_ptr<const scan_result> old { driver.state().result };
            const std::weak_ptr<const classification> old_classes { driver.state().classes };
            run(driver, command_ids::close_workspace);
            WSC_CHECK(driver.state().stage == app_stage::welcome);
            WSC_CHECK(old.expired());
            WSC_CHECK(old_classes.expired());
        }
        // (나) 다른 곳을 작업 영역 하나로 연다.
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        {
            const std::weak_ptr<const scan_result> old { driver.state().result };
            WSC_CHECK(open_and_wait(driver, many / L"alpha"));
            WSC_CHECK(old.expired());
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 분할 정리에서 실패·취소만 있으면 체크를 유지하고 일부 이동 또는 재검증 실패가 있으면 다시 검토한다")
    {
        const selection_scratch folder { L"wsc-fix-moved-keys" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        const app_state& state { driver.state() };
        const artifact_row* const vs { find_row(state, u8".vs") };
        const artifact_row* const pa { find_row(state, u8"a\\__pycache__") };
        const artifact_row* const pb { find_row(state, u8"b\\__pycache__") };
        WSC_CHECK(vs != nullptr && pa != nullptr && pb != nullptr);
        if (vs == nullptr || pa == nullptr || pb == nullptr || state.result == nullptr || state.rows == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const scan_result& result { *state.result };
        const auto child_of = [&result](const node_index parent)
        {
            return result.nodes[parent].child_count > 0 ? result.child(result.nodes[parent], 0) : no_node;
        };
        const std::set<std::u8string> checked { u8".vs", u8"a\\__pycache__", u8"b\\__pycache__" };
        std::vector<delete_report_item> report {};
        // .vs는 통째로 옮겼다.
        report.push_back({ .item = { .node = vs->node }, .outcome = delete_outcome::recycled });
        // a\__pycache__는 안의 항목으로 나눠 지웠고 모두 옮겨졌다(하나는 영구 삭제로).
        report.push_back({ .item = { .node = child_of(pa->node) }, .outcome = delete_outcome::permanent_fallback });
        // b\__pycache__는 실패와 취소뿐이다.
        report.push_back({ .item = { .node = child_of(pb->node) }, .outcome = delete_outcome::cancelled });
        report.push_back({ .item = { .node = pb->node }, .outcome = delete_outcome::failed });
        // 체크하지 않은 행의 항목은 보지 않는다.
        report.push_back({ .item = { .node = 0 }, .outcome = delete_outcome::recycled });
        const std::vector<std::u8string> moved { cleared_check_keys(result, *state.rows, checked, report) };
        WSC_CHECK((moved == std::vector<std::u8string> { u8".vs", u8"a\\__pycache__" }));
        // 나머지가 실패했어도 첫 단위가 옮겨졌거나 바뀌었으면 앞선 체크는 유효하지 않다.
        for (const auto outcome : { delete_outcome::recycled, delete_outcome::permanent_fallback, delete_outcome::skipped_revalidation })
        {
            report[2].outcome = outcome;
            WSC_CHECK_EQ(checked.size(), cleared_check_keys(result, *state.rows, checked, report).size());
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 작업 영역을 품은 폴더를 예외로 두면 그 안의 작업 영역을 통째로 지킨다")
    {
        const selection_scratch folder { L"wsc-fix-group-exclusion" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_wide_folder(many);
        put_file(many / L"group" / L"inner" / L"CMakeLists.txt", "project(inner)");
        put_file(many / L"group" / L"inner" / L".vs" / L"Browse.VC.db", std::string(5000, 'i'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
        WSC_CHECK(is_checked(driver, u8"group\\inner\\.vs"));

        // 편집 ▸ 예외 폴더 추가…로 group(작업 영역 inner를 품은 폴더)을 고른다(s3n review_c8b "문제없다고 본 것"의 빈 시험).
        run(driver, command_ids::add_exclusion);
        answer_dialog(driver, luil::file_dialog_status::chosen, many / L"group");
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        if (driver.state().rules.has_value() && driver.state().rules->draft.exclusions.empty() == false)
        {
            const user_exclusion& added { driver.state().rules->draft.exclusions.back() };
            WSC_CHECK(added.pattern == u8"group");
            WSC_CHECK(same_path(to_wide(added.workspace), many.native()));
        }
        const std::shared_ptr<const classification> before { driver.state().classes };
        driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
        WSC_CHECK(wait_new_classes(driver, before));
        WSC_CHECK(find_row(driver.state(), u8"group\\inner\\.vs") == nullptr);
        WSC_CHECK(is_checked(driver, u8"group\\inner\\.vs") == false);
        WSC_CHECK(std::ranges::none_of(driver.state().checked, [](const std::u8string& key) { return key.starts_with(u8"group\\"); }));
        // 다른 작업 영역은 그대로다.
        WSC_CHECK(is_checked(driver, u8"beta\\.vs"));
        driver.stop_workers();
    }
}
