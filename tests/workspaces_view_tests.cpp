#include "test_support.h"

#include "domain/size_format.h"
#include "infrastructure/win32/workspace_scanner.h"
#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/scan_controller.h"
#include "presentation/treemap_model.h"
#include "presentation/views/artifact_table.h"
#include "presentation/views/toasts.h"
#include "presentation/views/workspace_sidebar.h"
#include "presentation/workspace_groups.h"
#include "presentation/workspace_view_model.h"

#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <process.h>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

// 폴더 열기(여러 작업 영역) 화면의 test다: 사이드바 수치·정렬·찾기, 고르기·확대·전체, 묶음 표와 묶음 체크, 규칙의
// "이 작업 영역", 작업 영역 목록 켜고 끄기와 저장, 못 찾음 막대, F6 영역 순서, 큰 배율에서 넘치지 않음.
namespace wsc {
    namespace {
        class workspaces_scratch
        {
        public:
            explicit workspaces_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            workspaces_scratch(const workspaces_scratch&) = delete;
            workspaces_scratch& operator=(const workspaces_scratch&) = delete;

            ~workspaces_scratch()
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

        // CMake 둘(alpha·beta), Visual Studio 하나(gamma), 저장소 하나(delta), 작업 영역 밖 폴더 둘(loose·notes).
        // alpha\out\gen은 손으로 쓴 메모가 든 짐작 후보(수동 파일 의심 행)다.
        void make_folder(const std::filesystem::path& root)
        {
            put_file(root / L"alpha" / L"CMakeLists.txt", "project(alpha)");
            put_file(root / L"alpha" / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
            put_file(root / L"alpha" / L"out" / L"gen" / L"app.bin", std::string(6000, 'a'));
            put_file(root / L"alpha" / L"out" / L"gen" / L"notes.md", "# 손으로 쓴 메모");
            put_file(root / L"alpha" / L"src" / L"main.cpp", "int main() {}");
            put_file(root / L"beta" / L"CMakeLists.txt", "project(beta)");
            put_file(root / L"beta" / L".vs" / L"Browse.VC.db", std::string(5000, 'b'));
            put_file(root / L"gamma" / L"gamma.sln", "Microsoft Visual Studio Solution File");
            put_file(root / L"gamma" / L".vs" / L"Browse.VC.db", std::string(4000, 'g'));
            put_file(root / L"delta" / L".git" / L"HEAD", "ref: refs/heads/main");
            put_file(root / L"delta" / L".vs" / L"Browse.VC.db", std::string(3000, 'd'));
            put_file(root / L"loose" / L"gen-out" / L"z.bin", std::string(3000, 'z'));
            put_file(root / L"notes" / L"todo.txt", "할 일");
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

        [[nodiscard]] bool open_folder_and_wait(cleaner_driver& driver, const std::filesystem::path& root)
        {
            driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
            return settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr && state.overview != nullptr; });
        }

        [[nodiscard]] const app_toast* toast_with(const app_state& state, const toast_action action)
        {
            const auto found { std::ranges::find_if(state.toasts, [action](const app_toast& toast) { return toast.action == action; }) };
            return found == state.toasts.end() ? nullptr : &*found;
        }

        [[nodiscard]] bool has_group_rows(const app_state& state)
        {
            if (state.row_items == nullptr)
                return false;
            return std::ranges::any_of(*state.row_items, [](const luil::virtual_list_item& item) { return group_of_row_key(item.key).has_value(); });
        }

        // 보이는 후보 행이 모두 그 작업 영역의 것인가.
        [[nodiscard]] bool rows_only_in(const app_state& state, const std::u8string_view workspace)
        {
            if (state.row_items == nullptr || state.rows == nullptr)
                return false;
            for (const luil::virtual_list_item& item : *state.row_items)
            {
                const auto found { std::ranges::find_if(*state.rows, [&item](const artifact_row& row) { return row.key == item.key; }) };
                if (found == state.rows->end() || found->workspace != workspace)
                    return false;
            }
            return true;
        }

        [[nodiscard]] std::u8string access_name(const luil::ui_frame& frame, const luil::ui_element_id& id)
        {
            const luil::ui_element* const element { frame.tree != nullptr ? frame.tree->find(id) : nullptr };
            return element != nullptr ? element->accessibility().name : std::u8string {};
        }

        void type_sidebar(cleaner_driver& driver, const std::u8string_view text)
        {
            luil::text_edit_request select_all {};
            select_all.target = target_sidebar_search;
            select_all.command = luil::text::text_edit_command::select_all;
            driver.handle(luil::app_message { text_edit_intent { select_all } });
            luil::text_edit_request insert {};
            insert.target = target_sidebar_search;
            insert.command = luil::text::text_edit_command::insert;
            insert.text = std::u8string { text };
            driver.handle(luil::app_message { text_edit_intent { insert } });
        }

        [[nodiscard]] std::vector<std::u8string> sidebar_names(const app_state& state)
        {
            std::vector<std::u8string> names {};
            for (const workspace_summary* const summary : sidebar_workspaces(state))
                names.push_back(summary->name);
            return names;
        }
    }

    WSC_TEST("workspaces view: 작업 영역별 수치를 세고 행마다 작업 영역을 단다")
    {
        const workspaces_scratch folder { L"wsc-ws-overview" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        const app_state& state { driver.state() };
        if (state.overview == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const workspace_overview& overview { *state.overview };
        WSC_CHECK(overview.workspaces.size() == 4);
        WSC_CHECK(overview.kind_counts[static_cast<std::size_t>(workspace_kind::cmake)] == 2);
        WSC_CHECK(overview.kind_counts[static_cast<std::size_t>(workspace_kind::visual_studio)] == 1);
        WSC_CHECK(overview.kind_counts[static_cast<std::size_t>(workspace_kind::repository)] == 1);
        // 작업 영역 밖은 가장 바깥 폴더 둘(loose·notes)이다.
        WSC_CHECK(overview.outside_count == 2);
        WSC_CHECK(std::ranges::find(overview.outside_keys, u8"loose") != overview.outside_keys.end());
        WSC_CHECK(is_outside_workspaces(state, u8"loose\\gen-out"));
        WSC_CHECK(is_outside_workspaces(state, u8"alpha\\out") == false);
        const workspace_summary* const alpha { find_workspace(state, u8"alpha") };
        WSC_CHECK(alpha != nullptr && alpha->kind == workspace_kind::cmake && alpha->candidate_count >= 2);
        WSC_CHECK(alpha != nullptr && alpha->artifact_bytes > 0 && alpha->artifact_bytes <= alpha->total_bytes);
        const workspace_summary* const delta { find_workspace(state, u8"delta") };
        WSC_CHECK(delta != nullptr && delta->kind == workspace_kind::repository && delta->has_git);
        WSC_CHECK(containing_workspace(state, u8"alpha\\out\\gen") == alpha);
        // 행은 든 작업 영역과 그 루트 기준 이름을 단다.
        bool labelled { false };
        for (const artifact_row& row : *state.rows)
        {
            if (row.key == u8"alpha\\out\\gen")
                labelled = row.workspace == u8"alpha" && row.workspace_label == u8"out\\gen";
        }
        WSC_CHECK(labelled);
        // 사이드바 접근 이름은 이름 · 종류 · 전체 · 산출물 · 체크다.
        if (alpha != nullptr)
        {
            const std::u8string name { workspace_access_name(*alpha) };
            WSC_CHECK(name.starts_with(u8"alpha, CMake 작업 영역, 전체 "));
            WSC_CHECK(name.find(u8", 정리 후보 ") != std::u8string::npos);
        }
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 고르기는 표를 거르고, 확대는 그 작업 영역으로 가고, 전체는 모두 푼다")
    {
        const workspaces_scratch folder { L"wsc-ws-select" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        if (driver.state().overview == nullptr)
        {
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        // 처음은 "전체"다: 묶음 표이고 고른 작업 영역이 없다.
        WSC_CHECK(driver.state().workspace_filter.empty());
        WSC_CHECK(has_group_rows(driver.state()));
        WSC_CHECK(current_workspace(driver.state()).empty());

        // 사이드바 행을 누르면 그 작업 영역을 고른다. 표는 그 작업 영역 후보만 평평하게 보인다.
        driver.handle(luil::app_message { select_workspace_intent { u8"alpha" } });
        WSC_CHECK(driver.state().workspace_filter == u8"alpha");
        WSC_CHECK(driver.state().selected == u8"alpha");
        WSC_CHECK(has_group_rows(driver.state()) == false);
        WSC_CHECK(rows_only_in(driver.state(), u8"alpha"));
        // 제목 뒤 칩 "alpha ×"가 선다. 상세 카드는 작업 영역 요약(여기로 확대·이 작업 영역만 열기)이다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && access_name(*frame, { kind_button, u8"artifact-head-workspace" }) == u8"alpha ×");
            WSC_CHECK(frame != nullptr && frame->tree->find({ kind_button, u8"detail-zoom-workspace" }) != nullptr);
            WSC_CHECK(frame != nullptr && frame->tree->find({ kind_button, u8"detail-open-workspace" }) != nullptr);
        }

        // 다른 작업 영역 안의 노드를 고르면 사이드바도 따라간다. 밖을 고르면 "전체"로 돌아간다 — 거르기가 남으면 카드는 밖 폴더인데
        // 표는 이전 작업 영역 칩과 "0 / N"을 보여 왜 후보가 없는지 알 수 없다(s3 검증 3).
        driver.handle(luil::app_message { select_node_intent { u8"beta\\.vs" } });
        WSC_CHECK(driver.state().workspace_filter == u8"beta");
        driver.handle(luil::app_message { select_node_intent { u8"loose" } });
        WSC_CHECK(driver.state().workspace_filter.empty());
        WSC_CHECK(driver.state().selected == u8"loose");
        WSC_CHECK(has_group_rows(driver.state()));

        // 확대(두 번 누르기·Enter·"여기로 확대")는 그 작업 영역으로 들어가고 사이드바도 그 행을 고른다.
        driver.handle(luil::app_message { zoom_workspace_intent { u8"gamma" } });
        WSC_CHECK(driver.state().zoom == u8"gamma");
        WSC_CHECK(driver.state().workspace_filter == u8"gamma");
        WSC_CHECK(rows_only_in(driver.state(), u8"gamma"));
        // 다른 작업 영역을 고르면 맨 위로 나온다.
        driver.handle(luil::app_message { select_workspace_intent { u8"alpha" } });
        WSC_CHECK(driver.state().zoom.empty());

        // 칩 ×("전체")는 거르기·선택·확대를 모두 풀고 묶음 표로 돌아간다.
        driver.handle(luil::app_message { zoom_workspace_intent { u8"alpha" } });
        driver.handle(luil::app_message { select_workspace_intent {} });
        WSC_CHECK(driver.state().workspace_filter.empty());
        WSC_CHECK(driver.state().zoom.empty());
        WSC_CHECK(driver.state().selected.empty());
        WSC_CHECK(has_group_rows(driver.state()));

        // 표의 묶음 행을 고르면 그 작업 영역 루트를 고르고(상세 카드) 표는 묶음 그대로다.
        driver.handle(luil::app_message { select_node_intent { group_row_key(u8"delta") } });
        WSC_CHECK(driver.state().selected == u8"delta");
        WSC_CHECK(driver.state().workspace_filter.empty());
        WSC_CHECK(has_group_rows(driver.state()));

        // 지도에서 작업 영역 안으로 확대해도(전체에서) 표는 그 작업 영역이고, 위로 나오면 전체로 돌아간다.
        driver.handle(luil::app_message { select_workspace_intent {} });
        driver.handle(luil::app_message { zoom_into_intent { u8"beta\\.vs" } });
        WSC_CHECK(current_workspace(driver.state()) == u8"beta");
        WSC_CHECK(rows_only_in(driver.state(), u8"beta"));
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::home } } });
        WSC_CHECK(driver.state().zoom.empty());
        WSC_CHECK(current_workspace(driver.state()).empty());
        WSC_CHECK(has_group_rows(driver.state()));
        // 사이드바가 alpha를 고른 채 지도에서 gamma 안으로 확대하면 사이드바도 gamma를 고른다. 위로 나와도 gamma다.
        driver.handle(luil::app_message { select_workspace_intent { u8"alpha" } });
        driver.handle(luil::app_message { zoom_into_intent { u8"gamma\\.vs" } });
        WSC_CHECK(driver.state().workspace_filter == u8"gamma");
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::home } } });
        WSC_CHECK(current_workspace(driver.state()) == u8"gamma");
        WSC_CHECK(rows_only_in(driver.state(), u8"gamma"));
        driver.handle(luil::app_message { select_workspace_intent {} });

        // 표 검색은 작업 영역 이름도 본다: "gamma"로 찾으면 gamma 묶음만 남는다.
        {
            luil::text_edit_request insert {};
            insert.target = target_search;
            insert.command = luil::text::text_edit_command::insert;
            insert.text = u8"gamma";
            driver.handle(luil::app_message { text_edit_intent { insert } });
            WSC_CHECK(has_group_rows(driver.state()));
            bool only_gamma { driver.state().row_items != nullptr && driver.state().row_items->empty() == false };
            for (const luil::virtual_list_item& item : *driver.state().row_items)
            {
                const std::optional<std::u8string> group { group_of_row_key(item.key) };
                if (group.has_value() ? *group != u8"gamma" : item.key.starts_with(u8"gamma\\") == false)
                    only_gamma = false;
            }
            WSC_CHECK(only_gamma);
            luil::text_edit_request clear {};
            clear.target = target_search;
            clear.command = luil::text::text_edit_command::clear;
            driver.handle(luil::app_message { text_edit_intent { clear } });
        }

        // 묶음 접기는 그 묶음의 후보 행만 숨긴다.
        const std::size_t before { driver.state().row_items->size() };
        driver.handle(luil::app_message { group_expand_intent { u8"alpha", false } });
        WSC_CHECK(driver.state().row_items->size() < before);
        driver.handle(luil::app_message { group_expand_intent { u8"alpha", true } });
        WSC_CHECK(driver.state().row_items->size() == before);
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 사이드바 정렬과 찾기는 목록만 바꾸고 다시 열어도 남는다")
    {
        const workspaces_scratch folder { L"wsc-ws-sort" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        if (driver.state().overview == nullptr)
        {
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        // 처음은 크기 순이다(alpha가 가장 크다).
        WSC_CHECK(driver.state().sidebar_order == sidebar_sort::size);
        WSC_CHECK(sidebar_names(driver.state()).front() == u8"alpha");
        driver.handle(luil::app_message { sidebar_sort_intent { sidebar_sort::name } });
        WSC_CHECK((sidebar_names(driver.state()) == std::vector<std::u8string> { u8"alpha", u8"beta", u8"delta", u8"gamma" }));
        driver.handle(luil::app_message { sidebar_sort_intent { sidebar_sort::kind } });
        // 종류 순: CMake(alpha·beta) → VS(gamma) → 저장소(delta).
        WSC_CHECK(sidebar_names(driver.state()).back() == u8"delta");

        // 정렬 메뉴는 정렬 단추 아래에 라디오로 뜬다.
        driver.handle(luil::app_message { sidebar_sort_menu_intent { true } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && frame->popups.empty() == false);
        }
        driver.handle(luil::app_message { sidebar_sort_menu_intent { false } });

        // 찾기는 이름의 부분 일치로 목록만 거른다. 표와 지도는 그대로다.
        const std::size_t rows { driver.state().row_items->size() };
        type_sidebar(driver, u8"ET");
        WSC_CHECK((sidebar_names(driver.state()) == std::vector<std::u8string> { u8"beta" }));
        WSC_CHECK(driver.state().row_items->size() == rows);
        type_sidebar(driver, u8"zzz");
        WSC_CHECK(sidebar_names(driver.state()).empty());
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && access_name(*frame, { kind_label, u8"sidebar-empty-text" }) == u8"맞는 작업 영역이 없습니다");
        }
        // 찾기 칸의 Esc는 그 칸을 비운다(정책).
        {
            cleaner_policy policy {};
            luil::interaction_snapshot snapshot {};
            snapshot.focused_input.kind = kind_sidebar_search;
            luil::key_pressed_event escape {};
            escape.key = luil::key_code::escape;
            const std::vector<luil::input_action> actions { policy.on_key(nullptr, escape, snapshot) };
            WSC_CHECK(actions.size() == 1);
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    driver.handle(*message);
            }
            WSC_CHECK(sidebar_query(driver.state()).empty());
        }

        // 정렬과 찾기 글은 실행하는 동안 기억한다: 닫고 다시 열어도 남는다.
        type_sidebar(driver, u8"a");
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::close_workspace } } });
        WSC_CHECK(open_folder_and_wait(driver, root));
        WSC_CHECK(driver.state().sidebar_order == sidebar_sort::kind);
        WSC_CHECK(sidebar_query(driver.state()) == u8"a");
        driver.stop_workers();
    }

    WSC_TEST("fix: 표와 사이드바의 찾기 칸은 지울 글이 있을 때만 지우기 단추를 세운다")
    {
        // 시안(MainV2·WorkspacesV2)의 빈 찾기 칸에는 지우기 단추가 없다. 도움말 찾기 칸처럼 글이 있을 때만 세운다(BUG-2).
        // 앞 판은 빈 칸에도 늘 ×를 세워, 누를 것 없는 단추가 자리를 먹고 hover에 툴팁을 띄웠다.
        const workspaces_scratch folder { L"wsc-ws-search-clear" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        if (driver.state().overview == nullptr)
        {
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        const auto clear_shown = [&driver](const std::u8string_view owner)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && frame->tree != nullptr);
            if (frame == nullptr || frame->tree == nullptr)
                return false;
            return frame->tree->find({ luil::ui_element_kind::text_input_clear, std::u8string { owner } }) != nullptr;
        };
        const auto type_into = [&driver](const luil::text_input_target target, const std::u8string_view text)
        {
            luil::text_edit_request select_all {};
            select_all.target = target;
            select_all.command = luil::text::text_edit_command::select_all;
            driver.handle(luil::app_message { text_edit_intent { select_all } });
            luil::text_edit_request insert {};
            insert.target = target;
            insert.command = luil::text::text_edit_command::insert;
            insert.text = std::u8string { text };
            driver.handle(luil::app_message { text_edit_intent { insert } });
        };
        for (const auto& [target, owner] : { std::pair { target_search, search_input_owner }, std::pair { target_sidebar_search, sidebar_search_owner } })
        {
            WSC_CHECK(clear_shown(owner) == false);
            type_into(target, u8"a");
            WSC_CHECK(clear_shown(owner));
            luil::text_edit_request clear {};
            clear.target = target;
            clear.command = luil::text::text_edit_command::clear;
            driver.handle(luil::app_message { text_edit_intent { clear } });
            WSC_CHECK(clear_shown(owner) == false);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 정렬 값이 같은 작업 영역 묶음은 이름, 그다음 작업 영역 키 오름차순으로 선다")
    {
        // e87bd48이 더한 묶음 정렬의 동률 기준이다(design.md 산출물 표 정렬). 후보 합계가 모두 같고, 둘은 이름까지 같다(다른
        // 폴더의 같은 이름). 행은 기대 차례와 다른 차례로 넣는다 — 묶음 정렬은 안정 정렬이라 동률 기준이 없으면 묶음이 처음
        // 들어온 차례에 선다.
        app_state state {};
        auto overview { std::make_shared<workspace_overview>() };
        for (const auto& [key, name] : std::initializer_list<std::pair<std::u8string_view, std::u8string_view>> {
            { u8"c\\zed", u8"zed" }
            , { u8"b\\app", u8"app" }
            , { u8"d\\base", u8"base" }
            , { u8"a\\app", u8"app" }
        })
        {
            workspace_summary summary {};
            summary.key = key;
            summary.name = name;
            overview->workspaces.push_back(std::move(summary));
        }
        state.overview = overview;
        std::vector<artifact_row> rows {};
        for (const workspace_summary& summary : overview->workspaces)
        {
            artifact_row row {};
            row.key = summary.key + u8"\\obj";
            row.label = row.key;
            row.bytes = 500;
            row.checkable = true;
            row.workspace = summary.key;
            row.workspace_label = u8"obj";
            rows.push_back(std::move(row));
        }
        std::vector<const artifact_row*> sorted {};
        for (const artifact_row& row : rows)
            sorted.push_back(&row);
        const auto group_keys = [&state, &sorted]()
        {
            std::vector<std::u8string> keys {};
            for (const luil::virtual_list_item& item : group_visible_items(state, sorted))
            {
                if (item.depth == 0)
                    keys.push_back(item.key);
            }
            return keys;
        };
        const std::vector<std::u8string> by_name_then_key {
            group_row_key(u8"a\\app")
            , group_row_key(u8"b\\app")
            , group_row_key(u8"d\\base")
            , group_row_key(u8"c\\zed")
        };
        // 합계 열은 모두 같아 두 방향 모두 (이름, 키) 오름차순이다.
        for (const std::u8string_view column : { u8"size", u8"grade" })
        {
            state.settings.sort_column = std::u8string { column };
            for (const bool descending : { true, false })
            {
                state.settings.sort_descending = descending;
                WSC_CHECK(group_keys() == by_name_then_key);
            }
        }
        // 이름 열은 방향을 따르되, 이름이 같은 두 묶음은 어느 방향에서도 키 오름차순이다.
        state.settings.sort_column = u8"name";
        state.settings.sort_descending = false;
        WSC_CHECK(group_keys() == by_name_then_key);
        state.settings.sort_descending = true;
        const std::vector<std::u8string> by_name_descending {
            group_row_key(u8"c\\zed")
            , group_row_key(u8"d\\base")
            , group_row_key(u8"a\\app")
            , group_row_key(u8"b\\app")
        };
        WSC_CHECK(group_keys() == by_name_descending);
    }

    WSC_TEST("workspaces view: 묶음 체크는 의심 행을 건너뛰고 알리며 되돌릴 수 있다")
    {
        const workspaces_scratch folder { L"wsc-ws-group-check" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        if (driver.state().overview == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const auto suspect_row = [&driver]() -> const artifact_row*
        {
            for (const artifact_row& row : *driver.state().rows)
            {
                if (row.key == u8"alpha\\out\\gen")
                    return &row;
            }
            return nullptr;
        };
        const artifact_row* const suspect { suspect_row() };
        WSC_CHECK(suspect != nullptr && suspect->checkable && suspect->handwritten_suspect);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::uncheck_all } } });
        WSC_CHECK(driver.state().checked.empty());
        WSC_CHECK(group_check_state(driver.state(), u8"alpha") == luil::check_state::unchecked);
        const std::size_t toasts_before { driver.state().toasts.size() };

        // 묶음 체크: 의심 행은 새로 체크하지 않는다. 건너뛴 것을 알리고 [되돌리기]를 단다.
        driver.handle(luil::app_message { group_check_intent { u8"alpha" } });
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\.vs"));
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\out\\gen") == false);
        WSC_CHECK(driver.state().checked.contains(u8"beta\\.vs") == false);
        WSC_CHECK(group_check_state(driver.state(), u8"alpha") == luil::check_state::checked);
        WSC_CHECK(driver.state().toasts.size() >= toasts_before + 2);
        const bool warned { std::ranges::any_of(driver.state().toasts, [](const app_toast& toast) { return toast.text.find(u8"의심 항목 1개") != std::u8string::npos; }) };
        WSC_CHECK(warned);
        const app_toast* const undo { toast_with(driver.state(), toast_action::undo_checks) };
        WSC_CHECK(undo != nullptr);
        // 요약 막대가 체크가 든 작업 영역 수를 센다.
        WSC_CHECK(driver.state().overview->checked_workspaces == 1);

        // 되돌리기는 묶음 체크 전으로 돌린다.
        if (undo != nullptr)
            driver.handle(luil::app_message { toast_action_intent { undo->id } });
        WSC_CHECK(driver.state().checked.empty());

        // 다 찬 묶음을 다시 누르면 푼다. 의심 행을 손으로 체크했어도 해제는 한다(덜 지우는 쪽).
        driver.handle(luil::app_message { group_check_intent { u8"alpha" } });
        driver.handle(luil::app_message { toggle_check_intent { u8"alpha\\out\\gen" } });
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\out\\gen"));
        driver.handle(luil::app_message { group_check_intent { u8"alpha" } });
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\.vs") == false);
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\out\\gen") == false);

        // 사이드바가 고른 작업 영역 아래의 "모두 체크"는 그 작업 영역의 보이는 행만 체크한다.
        driver.handle(luil::app_message { select_workspace_intent { u8"beta" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::check_all } } });
        WSC_CHECK(driver.state().checked.contains(u8"beta\\.vs"));
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\.vs") == false);
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 의심 후보의 안쪽 칸 Ctrl+누르기·Space는 새로 체크하지 않고 [보기] 알림을 띄운다")
    {
        const workspaces_scratch folder { L"wsc-ws-inner-suspect" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        const artifact_row* const suspect { driver.state().rows != nullptr ? find_row(driver.state(), u8"alpha\\out\\gen") : nullptr };
        WSC_CHECK(suspect != nullptr && suspect->checkable && suspect->handwritten_suspect);
        if (suspect == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::u8string inner { u8"alpha\\out\\gen\\app.bin" };
        WSC_CHECK(enclosing_candidate_row(driver.state(), inner) == suspect);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::uncheck_all } } });
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\out\\gen") == false);

        // Ctrl+누르기(가운데 누르기도 같은 메시지): 의심 후보는 새로 체크하지 않고 [보기] 알림을 띄운다.
        const std::size_t reveals { driver.state().held_back_reveals.size() };
        driver.handle(luil::app_message { tile_check_intent { inner } });
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\out\\gen") == false);
        WSC_CHECK(driver.state().held_back_reveals.size() == reveals + 1);
        WSC_CHECK(toast_with(driver.state(), toast_action::reveal_held_back) != nullptr);
        WSC_CHECK(std::ranges::any_of(driver.state().toasts, [](const app_toast& toast) { return toast.text == held_back_toast_text(1); }));
        // 안쪽 칸을 고르고 Space를 눌러도 같다. 표는 품은 후보 행을 고른다.
        driver.handle(luil::app_message { select_node_intent { inner } });
        WSC_CHECK(driver.state().table_selection.keys == std::vector<std::u8string> { u8"alpha\\out\\gen" });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::check_selected } } });
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\out\\gen") == false);
        // fix(검토 2 K): 같은 행의 알림이 떠 있으면 새로 쌓지 않는다 — 거듭 눌러 [되돌리기] 알림을 밀어내지 않는다.
        driver.handle(luil::app_message { tile_check_intent { inner } });
        WSC_CHECK(driver.state().held_back_reveals.size() == reveals + 1);
        WSC_CHECK(std::ranges::count_if(driver.state().toasts, [](const app_toast& toast) { return toast.action == toast_action::reveal_held_back; }) == 1);
        // 명령 이름과 카드 체크 상자 툴팁이 실제 동작(체크하지 않고 표에서 확인)을 말한다.
        WSC_CHECK(evaluate_command(driver.state(), command_ids::check_selected).label == u8"후보 gen 체크 — 표에서 확인");
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const box { frame->tree->find({ luil::ui_element_kind::check, u8"detail-check" }) };
            WSC_CHECK(box != nullptr && box->tooltip().starts_with(u8"수동 파일 의심 후보입니다 — 표에서 행을 보고 체크하세요"));
        }

        // 표·카드에서 후보 행을 직접 체크하는 한 행 체크는 그대로 된다(행을 보고 고른 것). 그 뒤 안쪽 칸의 Ctrl+누르기는 푼다.
        driver.handle(luil::app_message { toggle_check_intent { u8"alpha\\out\\gen" } });
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\out\\gen"));
        driver.handle(luil::app_message { tile_check_intent { inner } });
        WSC_CHECK(driver.state().checked.contains(u8"alpha\\out\\gen") == false);
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 규칙의 이 작업 영역은 고른 작업 영역이고 전체·밖이면 묶지 않는다")
    {
        const workspaces_scratch folder { L"wsc-ws-scope" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        if (driver.state().overview == nullptr)
        {
            driver.stop_workers();
            return;
        }
        // "전체"(루트)를 보고 있으면 묶지 않는다(2차 A2).
        WSC_CHECK(scope_workspace_key(driver.state()).has_value() == false);
        // 사이드바에서 고른 작업 영역이다.
        driver.handle(luil::app_message { select_workspace_intent { u8"gamma" } });
        WSC_CHECK(scope_workspace_key(driver.state()) == std::optional<std::u8string> { u8"gamma" });
        WSC_CHECK(workspace_absolute_path(driver.state(), u8"gamma").ends_with(u8"many\\gamma"));
        // 대상이 속한 작업 영역이 앞선다.
        driver.handle(luil::app_message { select_node_intent { u8"alpha\\out\\gen" } });
        WSC_CHECK(scope_workspace_key(driver.state()) == std::optional<std::u8string> { u8"alpha" });
        // 대상이 작업 영역 밖이면 묶지 않는다.
        driver.handle(luil::app_message { select_node_intent { u8"loose\\gen-out" } });
        WSC_CHECK(scope_workspace_key(driver.state()).has_value() == false);
        // 빠른 지정의 "이 작업 영역"도 같은 값이다.
        driver.handle(luil::app_message { select_node_intent { u8"beta" } });
        driver.handle(luil::app_message { select_node_intent { u8"alpha\\src" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
        WSC_CHECK(driver.state().quick.has_value());
        if (driver.state().quick.has_value())
        {
            WSC_CHECK(driver.state().quick->workspace.ends_with(u8"many\\alpha"));
            driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
        }
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 작업 영역 목록은 Ctrl+Shift+B로 접고 펴며 폭과 함께 저장한다")
    {
        const workspaces_scratch folder { L"wsc-ws-sidebar" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        const std::wstring settings { (folder.path() / L"settings.json").native() };
        {
            cleaner_options options {};
            options.settings_path = settings;
            cleaner_driver driver { options };
            // 작업 영역 하나로 연 화면에서는 꺼져 있다.
            driver.handle(luil::app_message { open_workspace_intent { to_utf8((root / L"alpha").native()) } });
            WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
            WSC_CHECK(evaluate_command(driver.state(), command_ids::sidebar).enabled == false);
            WSC_CHECK(sidebar_width(driver.state()) == 0.0f);
            WSC_CHECK(open_folder_and_wait(driver, root));
            driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
            const command_status status { evaluate_command(driver.state(), command_ids::sidebar) };
            WSC_CHECK(status.enabled && status.checked);
            WSC_CHECK(sidebar_width(driver.state()) == default_sidebar_width);
            // 메뉴 막대 줄의 작업 영역 목록 단추는 켜짐(눌린 바탕)이다.
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const tool { frame != nullptr ? frame->tree->find({ kind_button, u8"tool-sidebar" }) : nullptr };
                WSC_CHECK(tool != nullptr && tool->accessibility().checked == true);
            }

            // 끌기는 200~360 안에서만 따라가고 끝날 때 저장한다.
            driver.handle(luil::app_message { sidebar_resize_intent { 400.0f } });
            WSC_CHECK(driver.state().settings.sidebar_width == maximum_sidebar_width);
            driver.handle(luil::app_message { sidebar_resize_intent { -100.0f } });
            driver.handle(luil::app_message { sidebar_resize_finished_intent {} });
            WSC_CHECK(driver.state().settings.sidebar_width == 260.0f);

            // Ctrl+Shift+B(보기 ▸ 작업 영역 목록)는 접고 폭을 0으로 만든다.
            cleaner_policy policy {};
            luil::key_pressed_event chord {};
            chord.key = luil::key_code::key_b;
            chord.control = true;
            chord.shift = true;
            const std::vector<luil::input_action> actions { policy.on_key(nullptr, chord, luil::interaction_snapshot {}) };
            bool sent { false };
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                {
                    sent = true;
                    driver.handle(*message);
                }
            }
            WSC_CHECK(sent);
            WSC_CHECK(driver.state().settings.sidebar_visible == false);
            WSC_CHECK(sidebar_width(driver.state()) == 0.0f);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(frame != nullptr && frame->tree->find({ luil::ui_element_kind::virtual_list, u8"workspace-list" }) == nullptr);
            }
            driver.stop_workers();
        }
        // 다음 실행이 되살린다.
        {
            cleaner_options options {};
            options.settings_path = settings;
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings.sidebar_visible == false);
            WSC_CHECK(driver.state().settings.sidebar_width == 260.0f);
            driver.stop_workers();
        }
    }

    WSC_TEST("workspaces view: 작업 영역을 못 찾으면 주의 막대가 작업 영역으로 열기를 권한다")
    {
        const workspaces_scratch folder { L"wsc-ws-none" };
        const std::filesystem::path root { folder.path() / L"plain" };
        put_file(root / L"docs" / L"readme.txt", "글");
        put_file(root / L"data" / L"a.bin", std::string(2000, 'a'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        const auto notice { std::ranges::find_if(driver.state().notices, [](const workspace_notice& item) { return item.key == u8"no-workspaces"; }) };
        WSC_CHECK(notice != driver.state().notices.end());
        WSC_CHECK(std::ranges::none_of(driver.state().notices, [](const workspace_notice& item) { return item.key == u8"not-cmake"; }));
        if (notice != driver.state().notices.end())
        {
            WSC_CHECK(notice->severity == luil::ui_severity::warning);
            WSC_CHECK(notice->action_label == u8"이 폴더만 스캔");
        }
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && access_name(*frame, { kind_label, u8"sidebar-empty-text" }) == u8"찾은 작업 영역이 없습니다");
        }
        // 사이드바 아래 줄이 "작업 영역 밖 2곳"이라 말하는 두 폴더는 크기 지도에서도 밖 칸(점선, 안을 그리지 않음)이다.
        WSC_CHECK(driver.state().overview != nullptr && driver.state().overview->outside_count == 2);
        if (driver.state().result != nullptr && driver.state().classes != nullptr)
        {
            const auto model { build_treemap_model(*driver.state().result, *driver.state().classes, u8"", 800.0f, 600.0f) };
            for (const std::u8string_view key : { std::u8string_view { u8"docs" }, std::u8string_view { u8"data" } })
            {
                const auto found { model->by_owner.find(std::u8string { key }) };
                WSC_CHECK(found != model->by_owner.end());
                if (found == model->by_owner.end())
                    continue;
                const treemap_cell& cell { model->cells[found->second] };
                WSC_CHECK(cell.role == treemap_role::outside);
                WSC_CHECK(cell.tile.is_group == false);
                WSC_CHECK(cell.access_name.ends_with(u8"작업 영역 밖"));
            }
            WSC_CHECK(model->by_owner.contains(u8"docs\\readme.txt") == false);
        }
        // [작업 영역으로 열기]는 같은 폴더를 작업 영역 하나로 다시 연다.
        driver.handle(luil::app_message { notice_action_intent { u8"no-workspaces" } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        WSC_CHECK(driver.state().mode == open_mode::workspace);
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: F6은 사이드바 → 크기 지도 → 상세 카드 → 표 → 요약 막대를 돈다")
    {
        const workspaces_scratch folder { L"wsc-ws-f6" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        if (driver.state().overview == nullptr)
        {
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        const auto step = [&](const bool backward) -> luil::ui_element_id
        {
            std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            controller.set_tree(frame->tree);
            luil::key_pressed_event key {};
            key.key = luil::key_code::f6;
            key.shift = backward;
            for (const luil::input_action& action : controller.process(key))
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    driver.handle(*message);
            }
            // driver가 다음 frame에 초점 요청을 싣는다. controller가 그것을 받아 초점을 옮긴다.
            frame = driver.make_frame();
            controller.set_tree(frame->tree);
            // host가 초점 요청을 이행하는 길(보조 기술의 초점과 같은 사건)로 넣는다.
            if (frame->focus.has_value())
                static_cast<void>(controller.process(luil::access_focus_event { .target = frame->focus->target }));
            return controller.snapshot().focused;
        };
        const luil::ui_element_id sidebar { luil::ui_element_kind::virtual_list, u8"workspace-list" };
        const luil::ui_element_id map { kind_treemap, u8"treemap" };
        const luil::ui_element_id card { kind_button, u8"detail-copy" };
        const luil::ui_element_id table { luil::ui_element_kind::virtual_list, u8"artifacts" };
        const luil::ui_element_id summary { kind_button, u8"summary-trash" };
        WSC_CHECK(step(false) == sidebar);
        WSC_CHECK(step(false) == map);
        WSC_CHECK(step(false) == card);
        WSC_CHECK(step(false) == table);
        WSC_CHECK(step(false) == summary);
        WSC_CHECK(step(false) == sidebar);
        WSC_CHECK(step(true) == summary);
        WSC_CHECK(step(true) == table);
        // 영역 이름: 사이드바는 "작업 영역 목록", 목록은 "작업 영역"이다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(access_name(*frame, { kind_layout, u8"workspace-sidebar-region" }) == u8"작업 영역 목록");
            WSC_CHECK(access_name(*frame, sidebar) == u8"작업 영역");
        }
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 배율 1.5·2.0에서 사이드바와 표가 창 밖으로 넘치지 않는다")
    {
        const workspaces_scratch folder { L"wsc-ws-scale" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        if (driver.state().overview == nullptr)
        {
            driver.stop_workers();
            return;
        }
        for (const float scale : { 1.5f, 2.0f })
        {
            const float width { 1280.0f * scale };
            const float height { 800.0f * scale };
            driver.handle(luil::app_message { metrics_intent { width, height, scale } });
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && frame->tree != nullptr);
            if (frame == nullptr || frame->tree == nullptr)
                continue;
            const luil::ui_element* const sidebar { frame->tree->find({ luil::ui_element_kind::sidebar, u8"workspace-sidebar" }) };
            const luil::ui_element* const list { frame->tree->find({ luil::ui_element_kind::virtual_list, u8"workspace-list" }) };
            const luil::ui_element* const table { frame->tree->find({ luil::ui_element_kind::virtual_list, u8"artifacts" }) };
            const luil::ui_element* const map { frame->tree->find({ kind_treemap, u8"treemap" }) };
            WSC_CHECK(sidebar != nullptr && list != nullptr && table != nullptr && map != nullptr);
            if (sidebar == nullptr || list == nullptr || table == nullptr || map == nullptr)
                continue;
            const luil::rect_f side { sidebar->bounds() };
            WSC_CHECK(std::abs(side.width - default_sidebar_width * scale) < 1.0f);
            WSC_CHECK(list->bounds().x + list->bounds().width <= side.x + side.width + 0.5f);
            WSC_CHECK(map->bounds().x >= side.x + side.width - 0.5f);
            WSC_CHECK(table->bounds().x + table->bounds().width <= width + 0.5f);
            WSC_CHECK(table->bounds().width > 0.0f && map->bounds().width > 0.0f);
            // 지도와 패널 사이 폭: 지도 + 사이드바 + 패널이 창 폭을 넘지 않는다.
            WSC_CHECK(map->bounds().x + map->bounds().width <= table->bounds().x + 0.5f);
        }
        // 가장 좁은 창(960)에 가장 넓은 사이드바(360)여도 지도가 남고 표가 창 안에 선다.
        driver.handle(luil::app_message { sidebar_resize_intent { 400.0f } });
        for (const float scale : { 1.0f, 1.5f })
        {
            const float width { 960.0f * scale };
            driver.handle(luil::app_message { metrics_intent { width, 600.0f * scale, scale } });
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const map { frame->tree->find({ kind_treemap, u8"treemap" }) };
            const luil::ui_element* const table { frame->tree->find({ luil::ui_element_kind::virtual_list, u8"artifacts" }) };
            WSC_CHECK(map != nullptr && map->bounds().width > 100.0f * scale);
            WSC_CHECK(table != nullptr && table->bounds().x + table->bounds().width <= width + 0.5f);
        }
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 요약 막대·머리 요약·지도 칸이 작업 영역 수를 보인다")
    {
        const workspaces_scratch folder { L"wsc-ws-summary" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_folder_and_wait(driver, root));
        if (driver.state().overview == nullptr)
        {
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        driver.handle(luil::app_message { group_check_intent { u8"beta" } });
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(access_name(*frame, { kind_label, u8"summary-workspaces" }) == u8"· 작업 영역 4개");
        WSC_CHECK(access_name(*frame, { kind_label, u8"head-workspaces" }) == u8"4개");
        WSC_CHECK(frame->tree->find({ kind_layout, u8"navigation-head-summary" }) != nullptr);
        // 크기 지도: 작업 영역 칸과 밖 칸이 칸 역할을 단다.
        const std::shared_ptr<const treemap_model> model { build_treemap_model(*driver.state().result, *driver.state().classes, u8"", 800.0f, 600.0f) };
        bool workspace_cell { false };
        bool outside_cell { false };
        for (const treemap_cell& cell : model->cells)
        {
            if (cell.key == u8"alpha")
                workspace_cell = cell.role == treemap_role::workspace && cell.workspace == workspace_kind::cmake;
            if (cell.key == u8"loose")
                outside_cell = cell.role == treemap_role::outside;
        }
        WSC_CHECK(workspace_cell);
        WSC_CHECK(outside_cell);
        // 작업 영역 밖 N곳을 누르면 강조하고, 다시 누르면 푼다.
        driver.handle(luil::app_message { toggle_outside_emphasis_intent {} });
        WSC_CHECK(driver.state().outside_emphasis);
        driver.handle(luil::app_message { toggle_outside_emphasis_intent {} });
        WSC_CHECK(driver.state().outside_emphasis == false);
        driver.stop_workers();
    }

    namespace {
        // 스캔 도중을 붙잡아 두는 가짜 스캐너다(cleaner_options::scan).
        //  - 찾은 작업 영역을 정한 차례대로 하나씩 내놓고, 하나를 내놓을 때마다 시험이 풀어 줄 때까지 기다린다.
        //  - 다 내놓은 뒤 한 번 더 기다렸다가 실제 스캐너로 폴더를 훑어 판정할 결과를 돌려준다. 실제 스캐너가 찾은 목록은
        //    따로 받아 버린다 — 차례를 시험이 정한다.
        //  - 기다림은 멈춤 요청에 깬다(중지·다시 스캔·다른 곳 열기). 그러면 실제 스캐너도 곧바로 취소로 끝난다.
        class scan_gate
        {
        public:
            explicit scan_gate(std::vector<found_workspace> steps)
                : steps_ { std::move(steps) }
            {
            }

            [[nodiscard]] scan_controller::scan_function function()
            {
                return [this](const scan_options& options, scan_progress& progress, const std::stop_token stop) { return run(options, progress, stop); };
            }

            // count개를 내놓게 한다. 마지막 하나 더(steps + 1)가 스캔을 끝낸다.
            void release(const std::size_t count)
            {
                {
                    std::scoped_lock lock { mutex_ };
                    released_ = count;
                }
                wake_.notify_all();
            }

            void finish()
            {
                release(steps_.size() + 1);
            }

        private:
            [[nodiscard]] scan_result run(const scan_options& options, scan_progress& progress, const std::stop_token stop)
            {
                for (std::size_t index { 0 }; index <= steps_.size(); ++index)
                {
                    if (index < steps_.size())
                        progress.add_workspace(steps_[index]);
                    std::unique_lock lock { mutex_ };
                    if (wake_.wait(lock, stop, [this, index] { return released_ > index; }) == false)
                        break;
                }
                scan_progress ignored {};
                return scan_workspace(options, ignored, stop);
            }

            std::vector<found_workspace> steps_ {};
            std::mutex mutex_ {};
            std::condition_variable_any wake_ {};
            std::size_t released_ { 0 };
        };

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

        [[nodiscard]] const luil::ui_element* find_owner(const luil::ui_frame& frame, const std::u8string_view owner)
        {
            return frame.tree == nullptr || frame.tree->root() == nullptr ? nullptr : find_owner(*frame.tree->root(), owner);
        }

        [[nodiscard]] const luil::ui_element* sidebar_row(const luil::ui_frame& frame, const std::u8string_view key)
        {
            return frame.tree == nullptr ? nullptr : frame.tree->find(luil::virtual_list_row_id(std::u8string { sidebar_list_owner }, std::u8string { key }));
        }

        [[nodiscard]] std::vector<std::u8string> found_keys(const app_state& state)
        {
            std::vector<std::u8string> keys {};
            for (const found_workspace& item : state.progress.found)
                keys.push_back(item.key);
            return keys;
        }

        // gamma(VS) → alpha(CMake) → loose\ghost 차례로 찾은 것으로 한다. ghost는 판정에 없는 곳이다 — 예외 폴더 안의 저장소처럼
        // 스캔 중에 섰다가 판정 뒤 빠지는 행이다.
        [[nodiscard]] std::vector<found_workspace> gate_steps()
        {
            return {
                { .key = u8"gamma", .name = u8"gamma", .kind = workspace_kind::visual_studio }
                , { .key = u8"alpha", .name = u8"alpha", .kind = workspace_kind::cmake }
                , { .key = u8"loose\\ghost", .name = u8"ghost", .kind = workspace_kind::repository }
            };
        }

        [[nodiscard]] bool settle_found(cleaner_driver& driver, const std::size_t count)
        {
            return settle(driver, [count](const app_state& state) { return state.stage == app_stage::scanning && state.progress.found.size() == count; });
        }
    }

    WSC_TEST("workspaces view: 스캔 중 사이드바는 찾은 차례대로 행을 늘리고, 끝나면 판정의 크기 순으로 바뀐다(판정·체크는 그대로)")
    {
        const workspaces_scratch folder { L"wsc-ws-finding" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        scan_gate gate { gate_steps() };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.scan = gate.function();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
        WSC_CHECK(driver.state().stage == app_stage::scanning);

        // 하나를 찾았다: 머리는 "찾는 중 1곳", 행은 이름 · 종류 · "…"이고 이름은 "<이름>, 찾는 중"이다. 정렬 단추는 없다.
        WSC_CHECK(settle_found(driver, 1));
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(find_owner(*frame, u8"sidebar-column") != nullptr);
            WSC_CHECK(access_name(*frame, { kind_layout, u8"workspace-sidebar-region" }) == u8"작업 영역 목록");
            const luil::ui_element* const count { find_owner(*frame, u8"sidebar-count") };
            WSC_CHECK(count != nullptr && count->accessibility().name == u8"찾는 중 1곳");
            WSC_CHECK(find_owner(*frame, u8"sidebar-sort") == nullptr);
            const luil::ui_element* const gamma { sidebar_row(*frame, u8"gamma") };
            WSC_CHECK(gamma != nullptr && gamma->accessibility().name == u8"gamma, 찾는 중");
            const luil::ui_element* const all { sidebar_row(*frame, u8"*") };
            WSC_CHECK(all != nullptr && all->accessibility().name.ends_with(u8", 찾는 중"));
            WSC_CHECK(all != nullptr && all->accessibility().selected);
            // 찾는 중 행에는 툴팁이 없다(시안 StatesV2 — 후보 수를 아직 모른다). "전체"는 끝난 뒤와 같은 툴팁이다.
            WSC_CHECK(gamma != nullptr && gamma->has_tooltip() == false);
            WSC_CHECK(all != nullptr && all->tooltip() == to_utf8(root.native()) + u8" — 모든 작업 영역의 후보를 함께 봅니다");
            // 아래 줄은 판정이 끝나야 아는 "작업 영역 밖"이라 누를 수 없다.
            const luil::ui_element* const outside { find_owner(*frame, u8"sidebar-outside") };
            WSC_CHECK(outside != nullptr && outside->enabled() == false && outside->accessibility().name == u8"작업 영역 밖, 찾는 중");
        }
        // 찾은 차례대로 늘어난다(앞 목록이 뒤 목록의 앞부분이다).
        gate.release(1);
        WSC_CHECK(settle_found(driver, 2));
        WSC_CHECK((found_keys(driver.state()) == std::vector<std::u8string> { u8"gamma", u8"alpha" }));
        gate.release(2);
        WSC_CHECK(settle_found(driver, 3));
        WSC_CHECK((found_keys(driver.state()) == std::vector<std::u8string> { u8"gamma", u8"alpha", u8"loose\\ghost" }));
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const count { find_owner(*frame, u8"sidebar-count") };
            WSC_CHECK(count != nullptr && count->accessibility().name == u8"찾는 중 3곳");
            WSC_CHECK(sidebar_row(*frame, u8"loose\\ghost") != nullptr);
        }
        // 찾기 글은 찾는 중 행도 거른다(차례는 그대로).
        type_sidebar(driver, u8"a");
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(sidebar_row(*frame, u8"alpha") != nullptr && sidebar_row(*frame, u8"gamma") != nullptr);
            WSC_CHECK(sidebar_row(*frame, u8"loose\\ghost") == nullptr);
        }
        type_sidebar(driver, u8"");

        // 고르기: 목록에 없는 키는 받지 않고, 찾은 행은 적어 두기만 한다(거르기·선택·확대는 그대로).
        driver.handle(luil::app_message { pick_found_workspace_intent { u8"nope" } });
        WSC_CHECK(driver.state().progress.pick.has_value() == false);
        driver.handle(luil::app_message { pick_found_workspace_intent { u8"alpha" } });
        WSC_CHECK(driver.state().progress.pick == std::optional<std::u8string> { u8"alpha" });
        WSC_CHECK(driver.state().workspace_filter.empty() && driver.state().zoom.empty());
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const alpha { sidebar_row(*frame, u8"alpha") };
            WSC_CHECK(alpha != nullptr && alpha->accessibility().selected);
        }

        // 끝나면: 찾는 중 행은 비고, 판정의 작업 영역이 크기 순으로 서고, 스캔 중에 고른 alpha가 골라져 있다.
        gate.finish();
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.overview != nullptr; }));
        const app_state& state { driver.state() };
        WSC_CHECK(state.progress.found.empty());
        WSC_CHECK(state.progress.pick.has_value() == false);
        WSC_CHECK(state.workspace_filter == u8"alpha");
        WSC_CHECK(rows_only_in(state, u8"alpha"));
        std::vector<const workspace_summary*> shown { sidebar_workspaces(state) };
        WSC_CHECK(shown.size() == 4);
        WSC_CHECK(std::ranges::is_sorted(shown, [](const workspace_summary* left, const workspace_summary* right) { return left->total_bytes > right->total_bytes; }));
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(sidebar_row(*frame, u8"loose\\ghost") == nullptr);
            const luil::ui_element* const alpha { sidebar_row(*frame, u8"alpha") };
            WSC_CHECK(alpha != nullptr && alpha->accessibility().name.find(u8"찾는 중") == std::u8string::npos);
            // 끝나면 행 툴팁이 선다: "<절대 경로> — <종류> · 후보 N개".
            WSC_CHECK(alpha != nullptr && alpha->tooltip().starts_with(to_utf8(root.native()) + u8"\\alpha — CMake 작업 영역 · 후보 "));
            WSC_CHECK(find_owner(*frame, u8"sidebar-sort") != nullptr);
            const luil::ui_element* const count { find_owner(*frame, u8"sidebar-count") };
            WSC_CHECK(count != nullptr && count->accessibility().name == u8"4");
        }

        // 판정·체크·삭제 계획은 찾는 중 목록과 무관하다: 실제 스캐너로 연 driver와 같다.
        {
            cleaner_options plain_options {};
            plain_options.settings_path = (folder.path() / L"plain.json").native();
            cleaner_driver plain { plain_options };
            WSC_CHECK(open_folder_and_wait(plain, root));
            if (plain.state().classes != nullptr && state.classes != nullptr && plain.state().rows != nullptr && state.rows != nullptr)
            {
                WSC_CHECK_EQ(plain.state().classes->verdicts.size(), state.classes->verdicts.size());
                WSC_CHECK_EQ(plain.state().classes->workspaces.size(), state.classes->workspaces.size());
                WSC_CHECK(plain.state().checked == state.checked);
                WSC_CHECK(plain.state().checked == default_checked_keys(*state.rows, *state.classes));
                WSC_CHECK_EQ(plain.state().rows->size(), state.rows->size());
            }
            plain.stop_workers();
        }
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 다시 스캔·중지·다른 곳 열기는 찾는 중 행을 깨끗이 비우고, 앞 결과로 거르기를 움직이지 않는다")
    {
        const workspaces_scratch folder { L"wsc-ws-finding-reset" };
        const std::filesystem::path root { folder.path() / L"many" };
        const std::filesystem::path other { folder.path() / L"other" };
        make_folder(root);
        make_folder(other);
        scan_gate gate { gate_steps() };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.scan = gate.function();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });

        // 첫 스캔을 중지하면 시작 화면이고 찾는 중 행·고른 행이 없다.
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
        WSC_CHECK(settle_found(driver, 1));
        driver.handle(luil::app_message { pick_found_workspace_intent { u8"gamma" } });
        driver.handle(luil::app_message { cancel_scan_intent {} });
        WSC_CHECK(driver.state().stage == app_stage::welcome);
        WSC_CHECK(driver.state().progress.found.empty() && driver.state().progress.pick.has_value() == false);

        // 다시 열어 끝까지 간다. 다음 단계를 위해 gamma를 고른다.
        gate.release(0);
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
        gate.finish();
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.overview != nullptr; }));
        driver.handle(luil::app_message { select_workspace_intent { u8"gamma" } });
        WSC_CHECK(driver.state().workspace_filter == u8"gamma");
        driver.handle(luil::app_message { sidebar_scroll_to_intent { 30.0f } });

        // 다시 스캔: 앞 결과의 행(beta 등)은 사라지고 "찾는 중 0곳"부터 다시 는다.
        gate.release(0);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::rescan } } });
        WSC_CHECK(driver.state().stage == app_stage::scanning);
        WSC_CHECK(driver.state().progress.found.empty());
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(sidebar_row(*frame, u8"beta") == nullptr);
            const luil::ui_element* const count { find_owner(*frame, u8"sidebar-count") };
            WSC_CHECK(count != nullptr && count->accessibility().name == u8"찾는 중 0곳");
            const luil::ui_element* const empty { find_owner(*frame, u8"sidebar-empty-text") };
            WSC_CHECK(empty != nullptr && empty->accessibility().name == u8"작업 영역을 찾는 중입니다");
        }
        // 스캔 전 frame에서 늦게 온 고르기·확대는 앞 결과로 거르기·확대를 움직이지 않는다.
        driver.handle(luil::app_message { select_workspace_intent { u8"alpha" } });
        driver.handle(luil::app_message { zoom_workspace_intent { u8"alpha" } });
        WSC_CHECK(driver.state().workspace_filter == u8"gamma");
        WSC_CHECK(driver.state().zoom.empty());
        // 찾는 중 목록은 자기 흘린 자리를 쓴다. 판정 목록의 자리(30)는 끝날 때까지 그대로다.
        driver.handle(luil::app_message { sidebar_scroll_to_intent { 10.0f } });
        WSC_CHECK(driver.state().sidebar_scroll == 30.0f && driver.state().progress.sidebar_scroll == 10.0f);
        WSC_CHECK(settle_found(driver, 1));
        {
            // 고른 행이 없으면 다시 스캔 전의 거르기(gamma)가 찾은 목록에 서는 대로 그 행이 골라져 보인다.
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const gamma { sidebar_row(*frame, u8"gamma") };
            WSC_CHECK(gamma != nullptr && gamma->accessibility().selected);
        }
        gate.release(2);
        WSC_CHECK(settle_found(driver, 3));
        // 판정 뒤 빠지는 행(ghost)을 고르고 끝나면 아무것도 바꾸지 않는다 — 다시 스캔 전의 gamma 거르기와 흘린 자리가 그대로다.
        driver.handle(luil::app_message { pick_found_workspace_intent { u8"loose\\ghost" } });
        gate.finish();
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.overview != nullptr; }));
        WSC_CHECK(driver.state().workspace_filter == u8"gamma");
        WSC_CHECK(driver.state().sidebar_scroll == 30.0f);
        WSC_CHECK(driver.state().progress.found.empty() && driver.state().progress.pick.has_value() == false);

        // 다른 곳 열기: 도는 스캔의 행은 곧바로 비고 새 곳의 행만 는다.
        gate.release(0);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::rescan } } });
        WSC_CHECK(settle_found(driver, 1));
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(other.native()), open_mode::folder_of_workspaces } });
        WSC_CHECK(driver.state().stage == app_stage::scanning);
        WSC_CHECK(driver.state().progress.found.empty());
        WSC_CHECK(driver.state().workspace_path == to_utf8(other.native()));
        gate.finish();
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.overview != nullptr; }));
        WSC_CHECK(driver.state().progress.found.empty());
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 휴지통 이동 뒤 다시 스캔하는 좁은 창에서도 결과 카드가 남고 진행 카드가 줄어 든다")
    {
        const workspaces_scratch folder { L"wsc-ws-finding-result" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        scan_gate gate { gate_steps() };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.scan = gate.function();
        // 파일을 건드리지 않는 가짜 휴지통이다.
        options.mover = [](const std::vector<delete_item>& items, const std::wstring&, delete_progress&, std::stop_token) -> std::vector<delete_report_item>
        {
            std::vector<delete_report_item> report {};
            for (const delete_item& item : items)
                report.push_back({ .item = item, .outcome = delete_outcome::recycled });
            return report;
        };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 960.0f, 600.0f, 1.0f } });
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
        gate.finish();
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.overview != nullptr; }));
        WSC_CHECK(driver.state().checked.empty() == false);

        // 옮긴 뒤 다시 스캔(기본)이 찾는 중 단계에서 멈춰 있다.
        gate.release(0);
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(driver.state().modal == modal_kind::confirm_delete);
        driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::recycle } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.modal == modal_kind::none && state.delete_result.has_value() && state.stage == app_stage::scanning; }));
        WSC_CHECK(settle_found(driver, 1));
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            const float width { 960.0f * scale };
            driver.handle(luil::app_message { metrics_intent { width, 600.0f * scale, scale } });
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const side { frame->tree->find({ luil::ui_element_kind::sidebar, std::u8string { sidebar_owner } }) };
            const luil::ui_element* const panel { find_owner(*frame, u8"side-panel") };
            const luil::ui_element* const result { find_owner(*frame, u8"result-close") };
            const luil::ui_element* const card { find_owner(*frame, u8"scan-card") };
            const luil::ui_element* const counts { find_owner(*frame, u8"scan-counts") };
            WSC_CHECK(side != nullptr && panel != nullptr && result != nullptr && card != nullptr && counts != nullptr);
            if (side == nullptr || panel == nullptr || card == nullptr || counts == nullptr)
                continue;
            // 결과 카드가 든 패널은 자리를 내주지 않는다. 진행 카드는 사이드바와 패널 사이에 줄어 서고 수치 줄도 그 안이다.
            WSC_CHECK(card->bounds().x >= side->bounds().x + side->bounds().width - 0.5f);
            WSC_CHECK(card->bounds().x + card->bounds().width <= panel->bounds().x + 0.5f);
            WSC_CHECK(counts->bounds().x + counts->bounds().width <= card->bounds().x + card->bounds().width + 0.5f);
            WSC_CHECK(find_owner(*frame, u8"scan-counts-bytes") != nullptr);
        }
        gate.finish();
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        WSC_CHECK(driver.state().delete_result.has_value());
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 스캔 중에도 F6은 사이드바를 돌고, 배율 1.5·2.0에서 머리·행·진행 카드가 넘치지 않는다")
    {
        const workspaces_scratch folder { L"wsc-ws-finding-layout" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_folder(root);
        scan_gate gate { gate_steps() };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.scan = gate.function();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
        gate.release(2);
        WSC_CHECK(settle_found(driver, 3));

        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        const auto step = [&](const bool backward) -> luil::ui_element_id
        {
            std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            controller.set_tree(frame->tree);
            luil::key_pressed_event key {};
            key.key = luil::key_code::f6;
            key.shift = backward;
            for (const luil::input_action& action : controller.process(key))
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    driver.handle(*message);
            }
            frame = driver.make_frame();
            controller.set_tree(frame->tree);
            if (frame->focus.has_value())
                static_cast<void>(controller.process(luil::access_focus_event { .target = frame->focus->target }));
            return controller.snapshot().focused;
        };
        const luil::ui_element_id list { luil::ui_element_kind::virtual_list, std::u8string { sidebar_list_owner } };
        WSC_CHECK(step(false) == list);
        // 스캔 중에 서 있는 다른 영역을 거쳐 사이드바로 돌아온다(서 있지 않은 크기 지도·상세 카드·표는 건너뛴다).
        bool returned { false };
        for (int round { 0 }; round < 5 && returned == false; ++round)
            returned = step(false) == list;
        WSC_CHECK(returned);
        bool returned_back { false };
        for (int round { 0 }; round < 5 && returned_back == false; ++round)
            returned_back = step(true) == list;
        WSC_CHECK(returned_back);

        for (const float sidebar : { default_sidebar_width, minimum_sidebar_width })
        {
            driver.handle(luil::app_message { sidebar_resize_intent { sidebar - clamp_sidebar_width(driver.state().settings.sidebar_width) } });
            for (const float scale : { 1.0f, 1.5f, 2.0f })
            {
                for (const luil::size_f window : { luil::size_f { 1280.0f, 800.0f }, luil::size_f { 960.0f, 600.0f } })
                {
                    const float width { window.width * scale };
                    driver.handle(luil::app_message { metrics_intent { width, window.height * scale, scale } });
                    const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                    const luil::ui_element* const side { frame->tree->find({ luil::ui_element_kind::sidebar, std::u8string { sidebar_owner } }) };
                    const luil::ui_element* const count { find_owner(*frame, u8"sidebar-count") };
                    const luil::ui_element* const collapse { find_owner(*frame, u8"sidebar-collapse") };
                    const luil::ui_element* const row { find_owner(*frame, u8"workspace-row:gamma") };
                    const luil::ui_element* const card { find_owner(*frame, u8"scan-card") };
                    WSC_CHECK(side != nullptr && count != nullptr && collapse != nullptr && row != nullptr && card != nullptr);
                    if (side == nullptr || count == nullptr || collapse == nullptr || row == nullptr || card == nullptr)
                        continue;
                    const float side_right { side->bounds().x + side->bounds().width };
                    WSC_CHECK(std::abs(side->bounds().width - sidebar * scale) < 1.0f);
                    // 넓어진 배지("찾는 중 3곳")가 접기 단추와 겹치지 않는다.
                    WSC_CHECK(count->bounds().x + count->bounds().width <= collapse->bounds().x + 0.5f);
                    WSC_CHECK(collapse->bounds().x + collapse->bounds().width <= side_right + 0.5f);
                    WSC_CHECK(row->bounds().x + row->bounds().width <= side_right + 0.5f);
                    // 진행 카드는 사이드바 오른쪽, 창 안에 다 선다. 좁은 창이면 패널이 자리를 내준다.
                    WSC_CHECK(card->bounds().x >= side_right - 0.5f);
                    WSC_CHECK(card->bounds().x + card->bounds().width <= width + 0.5f);
                    if (const luil::ui_element* const panel { find_owner(*frame, u8"side-panel") }; panel != nullptr)
                        WSC_CHECK(card->bounds().x + card->bounds().width <= panel->bounds().x + 0.5f);
                }
            }
        }
        gate.finish();
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.overview != nullptr; }));
        driver.stop_workers();
    }

    WSC_TEST("workspaces view: 프로젝트 폴더를 끌어 놓으면 하나로 열고 상위 폴더에서는 프로젝트 종류별로 센다")
    {
        const workspaces_scratch folder { L"wsc-drop-project" };
        const std::filesystem::path root { folder.path() / L"many" };
        const std::filesystem::path web { root / L"web" };
        put_file(web / L"package.json", "{}");
        put_file(web / L"nested" / L"go.mod", "module nested");
        put_file(root / L"dotnet" / L"App.FSPROJ", "<Project />");
        put_file(root / L"loose" / L"node_modules" / L"pkg" / L"package.json", "{}");
        WSC_CHECK(open_mode_for_drop(to_utf8(web.native())) == open_mode::workspace);
        WSC_CHECK(open_mode_for_drop(to_utf8((root / L"dotnet").native())) == open_mode::workspace);
        WSC_CHECK(open_mode_for_drop(to_utf8((root / L"loose").native())) == open_mode::folder_of_workspaces);

        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { drop_folder_intent { to_utf8(root.native()) } });
        WSC_CHECK(driver.state().mode == open_mode::folder_of_workspaces);
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.overview != nullptr; }));
        if (driver.state().overview != nullptr)
        {
            const workspace_overview& overview { *driver.state().overview };
            WSC_CHECK(overview.workspaces.size() == 2);
            WSC_CHECK(overview.kind_counts[static_cast<std::size_t>(workspace_kind::project)] == 1);
            WSC_CHECK(overview.kind_counts[static_cast<std::size_t>(workspace_kind::visual_studio)] == 1);
        }
        driver.handle(luil::app_message { drop_folder_intent { to_utf8(web.native()) } });
        WSC_CHECK(driver.state().mode == open_mode::workspace);
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        WSC_CHECK(driver.state().mode == open_mode::workspace);
        driver.stop_workers();
    }

    WSC_TEST("fix: 연 폴더 자신이 작업 영역인 폴더 열기는 첫 frame부터 찾는 중 사이드바를 세우지 않는다(표지를 스캔 전에 본다)")
    {
        const workspaces_scratch folder { L"wsc-fix-root-marker" };
        // 표지 판단은 스캔과 같다: .git 폴더·파일, CMakeLists.txt 파일, *.sln·*.slnx 파일. 같은 이름의 폴더나 다른 확장자는 아니다.
        const std::filesystem::path cmake { folder.path() / L"cmake" };
        put_file(cmake / L"CMakeLists.txt", "project(app)");
        const std::filesystem::path git_folder { folder.path() / L"git-folder" };
        put_file(git_folder / L".git" / L"HEAD", "ref: refs/heads/main");
        const std::filesystem::path git_file { folder.path() / L"git-file" };
        put_file(git_file / L".git", "gitdir: ../.git/worktrees/x");
        const std::filesystem::path solution { folder.path() / L"solution" };
        put_file(solution / L"App.SLNX", "<Solution />");
        const std::filesystem::path plain { folder.path() / L"plain" };
        put_file(plain / L"alpha" / L"CMakeLists.txt", "project(alpha)");
        put_file(plain / L"CMakeLists.txt" / L"keep.txt", "folder, not a file");
        put_file(plain / L"old.sln.bak", "backup");
        put_file(plain / L"slnx" / L"x.txt", "x");
        for (const std::filesystem::path& root : { cmake, git_folder, git_file, solution })
            WSC_CHECK(folder_has_workspace_marker(root.native()));
        WSC_CHECK(folder_has_workspace_marker(plain.native()) == false);
        WSC_CHECK(folder_has_workspace_marker((folder.path() / L"missing").native()) == false);
        // 끝의 구분자·`/`도 받는다(스캔의 정규화와 같다).
        WSC_CHECK(folder_has_workspace_marker(cmake.native() + L"\\"));
        WSC_CHECK(folder_has_workspace_marker(cmake.generic_wstring()));

        for (const bool workspace_root : { true, false })
        {
            const std::filesystem::path root { workspace_root ? cmake : plain };
            // 스캔을 붙잡아 진행 보고가 표지를 알리지 않는 동안을 본다(고치기 전에는 이 사이에 사이드바가 섰다).
            scan_gate gate { std::vector<found_workspace> {} };
            cleaner_options options {};
            options.settings_path = (folder.path() / (workspace_root ? L"root.json" : L"plain.json")).native();
            options.scan = gate.function();
            cleaner_driver driver { options };
            driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
            driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
            WSC_CHECK(driver.state().stage == app_stage::scanning);
            WSC_CHECK(driver.state().progress.root_workspace == workspace_root);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK((find_owner(*frame, u8"sidebar-column") != nullptr) == (workspace_root == false));
            }
            // 진행 보고가 몇 번 지나도(스캐너는 아직 표지를 알리지 않았다) 미리 본 값을 되돌리지 않는다.
            for (int round { 0 }; round < 3; ++round)
            {
                driver.handle(luil::app_message { relay_drain_intent {} });
                driver.tick(std::chrono::steady_clock::now() + std::chrono::seconds { 1 });
            }
            WSC_CHECK(driver.state().stage == app_stage::scanning);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK((find_owner(*frame, u8"sidebar-column") != nullptr) == (workspace_root == false));
            }
            gate.finish();
            WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
            // 끝나면 연 폴더 자신이 작업 영역인 쪽은 작업 영역 하나로 열린다(사이드바 없음).
            if (workspace_root)
            {
                WSC_CHECK(driver.state().mode == open_mode::workspace);
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(find_owner(*frame, u8"sidebar-column") == nullptr);
            }
            driver.stop_workers();
        }
    }
}
