#include "presentation/cleaner_driver.h"
#include "domain/text_catalog.h"

#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/path_text.h"
#include "presentation/views/app_caption.h"
#include "presentation/views/artifact_table.h"
#include "presentation/views/cleanup_locations_dialog.h"
#include "presentation/views/delete_dialogs.h"
#include "presentation/views/help_dialog.h"
#include "presentation/views/main_view.h"
#include "presentation/views/menu_bar_row.h"
#include "presentation/views/node_menu.h"
#include "presentation/views/quick_rule_dialog.h"
#include "presentation/views/result_card.h"
#include "presentation/views/rules_dialog.h"
#include "presentation/views/scan_errors_dialog.h"
#include "presentation/views/settings_dialog.h"
#include "presentation/views/summary_bar.h"
#include "presentation/views/toasts.h"
#include "presentation/views/welcome_view.h"
#include "presentation/views/workspace_sidebar.h"
#include "presentation/workspace_groups.h"
#include "presentation/workspace_view_model.h"

#include "domain/size_format.h"
#include "presentation/rules_editor.h"
#include "infrastructure/win32/cleanup_locations.h"
#include "infrastructure/win32/delete_log.h"
#include "infrastructure/win32/drive_kind.h"
#include "infrastructure/win32/elevation.h"
#include "infrastructure/win32/workspace_scanner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <set>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace wsc {
    namespace {
        constexpr std::uint32_t restart_elevated_command { 1 };
        constexpr std::uint32_t error_cancelled { 1223 };
        constexpr std::uint32_t error_access_denied { 5 };
        // 스캔 중 진행 카드를 다시 그리는 주기다. 메시지를 쏟지 않고 이 주기로 원자 카운터를 읽는다.
        constexpr std::chrono::milliseconds progress_interval { 100 };
        constexpr float table_row_height { 24.0f };
        // 알림이 머무는 시간이다. 동작 단추가 있으면 누를 틈을 더 준다. 깨진 설정 파일은 처음 화면과 함께 읽혀야 해 더 길다.
        constexpr std::chrono::milliseconds toast_short { 3000 };
        constexpr std::chrono::milliseconds toast_with_action { 6000 };
        constexpr std::chrono::milliseconds toast_long { 8000 };
        constexpr std::size_t toast_limit { 3 };
        // 규칙·예외 관리 미리 보기는 마지막 입력 뒤 이만큼 기다렸다 센다(칠 때마다 세지 않는다).
        constexpr std::chrono::milliseconds rules_delete_undo_duration { std::chrono::seconds { 6 } };
        constexpr std::chrono::milliseconds rules_preview_delay { 150 };
        // 확대 기록의 길이다. 끝없이 쌓지 않는다.
        constexpr std::size_t zoom_history_limit { 50 };
        // 분할 손잡이 두 번 누르기의 간격이다. Windows 기본 두 번 누르기 시간(500ms)과 같다.
        constexpr std::chrono::milliseconds panel_double_click_time { 500 };
        // 이만큼(논리 픽셀) 움직이지 않은 누름은 누르기로 센다. 실제 두 번 누르기는 1~2px 흔들린다(Windows 두 번 누르기 칸 4px).
        constexpr float panel_click_slop { 4.0f };
        // 휠 한 칸의 양이다(WHEEL_DELTA).
        constexpr float wheel_notch { 120.0f };

        // 빈 키(루트)와 노드가 실제로 있는 키만 남긴다.
        [[nodiscard]] bool node_exists(const scan_result& result, const std::u8string& key)
        {
            return key.empty() || find_node_by_relative_path(result, key) != no_node;
        }

        [[nodiscard]] review_position* active_review(app_state& state, const review_section section)
        {
            if (section == review_section::result)
                return state.modal == modal_kind::none && state.delete_result.has_value() ? &state.delete_result->outcomes.position : nullptr;
            if (state.modal != modal_kind::confirm_delete || state.confirm.has_value() == false)
                return nullptr;
            return section == review_section::plan ? &state.confirm->targets.position : &state.confirm->suspects.position;
        }

        // 표를 그 자리로 흘린다(논리 픽셀). 행 수만큼의 높이 안으로 자른다.
        void scroll_table_to(app_state& state, const float offset)
        {
            const float limit { state.row_items != nullptr ? static_cast<float>(state.row_items->size()) * table_row_height : 0.0f };
            state.table_scroll = std::clamp(offset, 0.0f, limit);
        }

        // 설정 파일을 읽은 결과가 사용자 규칙·예외 없이 시작하는 까닭인가. 파일이 없으면(처음 실행) 까닭이 아니다.
        [[nodiscard]] settings_trouble trouble_of(const settings_load_result& loaded) noexcept
        {
            if (loaded.found == false || loaded.ok)
                return settings_trouble::none;
            if (loaded.moved_to.empty() == false)
                return settings_trouble::damaged_moved;
            return loaded.damaged ? settings_trouble::damaged_kept : settings_trouble::unreadable;
        }

        // 깨진 설정을 옮긴 표시의 값이 설정 폴더 안의 평범한 파일 이름인가. 구분자·드라이브 콜론·제어 글자·"."·".."이면 아니다 —
        // 손으로 고친 값이 다른 폴더의 파일을 고르게 하지 않는다.
        [[nodiscard]] bool plain_file_name(const std::u8string_view name)
        {
            if (name.empty() || name == u8"." || name == u8"..")
                return false;
            return std::ranges::none_of(name, [](const char8_t unit)
            {
                return unit == u8'\\' || unit == u8'/' || unit == u8':' || unit < 0x20 || unit == 0x7F;
            });
        }

        // 표시가 가리키는 .bad의 실제 경로다. 이름이 평범하지 않거나 그 파일이 설정 폴더에 없으면 비어 있다(이름 모름).
        [[nodiscard]] std::wstring marked_bad_path(const std::wstring& settings_path, const std::u8string_view name)
        {
            if (plain_file_name(name) == false)
                return {};
            const std::wstring wide { to_wide(name) };
            if (wide.empty())
                return {};
            const std::filesystem::path candidate { std::filesystem::path { settings_path }.parent_path() / wide };
            std::error_code error {};
            return std::filesystem::is_regular_file(candidate, error) ? candidate.native() : std::wstring {};
        }

        [[nodiscard]] std::u8string parent_key(const std::u8string& key)
        {
            const std::size_t separator { key.rfind(u8'\\') };
            return separator == std::u8string::npos ? std::u8string {} : key.substr(0, separator);
        }

        bool expand_candidate_parents(app_state& state, const std::u8string& path)
        {
            if (state.settings.candidate_tree == false || state.collapsed_folders.empty())
                return false;
            bool changed { false };
            for (std::u8string parent { parent_key(path) }; parent.empty() == false; parent = parent_key(parent))
            {
                if (state.collapsed_folders.erase(parent) > 0)
                    changed = true;
            }
            return changed;
        }

        [[nodiscard]] std::vector<workspace_notice> make_notices(const scan_result& result, const classification& classes, const open_mode mode, const bool fixed_drive
            , const std::optional<cleanup_location>& cleanup
        )
        {
            std::vector<workspace_notice> notices {};
            if (cleanup)
            {
                notices.push_back({
                    .key = u8"quick-cleanup"
                    , .severity = luil::ui_severity::info
                    , .title = cleanup_location_label(*cleanup)
                    , .message = is_browser_cache(cleanup->kind) ? tr(u8"cleanup_location.cache_hint") : tr(u8"cleanup_location.temp_hint")
                });
            }
            else if (mode == open_mode::folder_of_workspaces)
            {
                // 폴더 열기는 루트가 CMake 작업 영역이 아닌 것이 보통이다. 대신 작업 영역을 하나도 찾지 못했을 때 말한다.
                if (classes.workspaces.empty())
                {
                    notices.push_back({
                        .key = u8"no-workspaces"
                        , .severity = luil::ui_severity::warning
                        , .title = tr(u8"driver.none")
                        , .message = tr(u8"driver.markers")
                        , .action_label = tr(u8"driver.open_single")
                        , .action = notice_action::open_as_workspace
                    });
                }
            }
            else if (classes.root_is_cmake_project == false)
            {
                notices.push_back({
                    .key = u8"not-cmake"
                    , .severity = luil::ui_severity::info
                    , .title = tr(u8"driver.disk_overview")
                    , .message = tr(u8"driver.disk_overview_hint")
                });
            }
            if (classes.in_source_build)
            {
                notices.push_back({
                    .key = u8"in-source"
                    , .severity = luil::ui_severity::warning
                    , .title = tr(u8"driver.in_source")
                    , .message = tr(u8"driver.in_source_hint")
                });
            }
            if (result.error_count > 0)
            {
                // 개수는 목록과 같은 것을 센다(한 폴더에 하나). 목록이 없는 옛 결과는 개수만 말하고 단추를 두지 않는다.
                const std::size_t count { result.failures.empty() ? result.error_count : result.failures.size() };
                const bool listed { result.failures.empty() == false };
                const auto denied { std::ranges::count(result.failures, error_access_denied, &scan_failure::code) };
                std::u8string message { tr(u8"driver.unreadable_count", { { u8"n", format_count(count) } }) };
                if (denied > 0 && static_cast<std::size_t>(denied) == count)
                    message = tr(u8"driver.denied", { { u8"n", format_count(count) } });
                else if (denied > 0)
                    message = tr(u8"driver.mixed", { { u8"n", format_count(count) }, { u8"denied", format_count(static_cast<std::size_t>(denied)) } });
                notices.push_back({
                    .key = u8"access-denied"
                    , .severity = luil::ui_severity::warning
                    , .title = tr(u8"driver.unreadable")
                    , .message = std::move(message)
                    , .action_label = listed ? std::u8string { tr(u8"driver.list") } : std::u8string {}
                    , .action = listed ? notice_action::show_unreadable : notice_action::none
                    , .action_tooltip = listed ? std::u8string { tr(u8"driver.list_hint") } : std::u8string {}
                    , .access_denied = denied > 0
                });
            }
            // 이동식·네트워크 드라이브다. 휴지통 단추가 왜 꺼졌는지 요약 막대의 툴팁보다 먼저 말한다(design.md S6).
            if (fixed_drive == false)
            {
                notices.push_back({
                    .key = u8"not-fixed-drive"
                    , .severity = luil::ui_severity::warning
                    , .title = tr(u8"driver.not_fixed")
                    , .message = tr(u8"driver.no_bin")
                });
            }
            return notices;
        }

        // F6 영역이다. container 안에 초점이 있으면 그 영역에 있는 것이고, 영역으로 옮길 때는 focus 자리로 초점을 보낸다.
        struct focus_pane
        {
            std::u8string_view name;
            luil::ui_element_id container;
            luil::ui_element_id focus;
            // 첫 자리가 없을 때 대신 받을 자리다(빈 표면 검색 칸).
            luil::ui_element_id fallback {};
        };

        [[nodiscard]] std::vector<focus_pane> focus_panes()
        {
            return {
                { u8"pane-sidebar", { luil::ui_element_kind::sidebar, std::u8string { sidebar_owner } }, { luil::ui_element_kind::virtual_list, std::u8string { sidebar_list_owner } } }
                , { u8"pane-treemap", { kind_treemap, u8"treemap" }, { kind_treemap, u8"treemap" } }
                , { u8"pane-detail", { kind_panel, u8"detail-card" }, { kind_button, u8"detail-copy" } }
                , { u8"pane-table", { kind_panel, u8"side-panel" }, { luil::ui_element_kind::virtual_list, u8"artifacts" }, { kind_search_input, std::u8string { search_input_owner } } }
                , { u8"pane-summary", { kind_layout, u8"summary-bar" }, { kind_button, u8"summary-trash" } }
            };
        }

        // 글을 한꺼번에 넣는 편집이다 — 두 글자 이상을 한 번에 넣는 insert(붙여 넣기)와 통째 바꾸기(replace_all: UIA 값 쓰기,
        // IME 확정)다.
        //  - 한 글자씩 치는 insert는 들지 않는다. "C:\ws\o"까지 손으로 치는 중에 칸이 "o"로 바뀌고 캐럿이 뛰면 안 된다.
        [[nodiscard]] bool pastes_text(const luil::text_edit_request& request) noexcept
        {
            if (request.command == luil::text::text_edit_command::replace_all)
                return true;
            if (request.command != luil::text::text_edit_command::insert)
                return false;
            // UTF-8 이어지는 바이트(10xxxxxx)를 빼고 센 글자 수다.
            const std::size_t characters {
                static_cast<std::size_t>(std::ranges::count_if(request.text, [](const char8_t unit) { return (unit & 0xC0) != 0x80; }))
            };
            return characters > 1;
        }

        [[nodiscard]] bool focusable(const luil::ui_tree& tree, const luil::ui_element_id& id)
        {
            if (id.owner.empty())
                return false;
            const luil::ui_element* const element { tree.find(id) };
            return element != nullptr && element->enabled() && element->visible() && element->bounds().width > 0.0f;
        }

        // 지금 초점이 든 영역의 다음(뒤로면 앞) 영역이다. 서 있지 않거나 초점 자리가 꺼진 영역은 건너뛴다.
        //  - 돌려주는 이름은 driver가 frame의 초점 요청으로 옮긴다(`pane_focus_id`). 대신 받는 자리면 "-fallback"을 붙인다.
        [[nodiscard]] std::optional<std::u8string> next_focus_pane(const luil::ui_tree& tree, const luil::ui_element_id& focused, const bool backward)
        {
            const std::vector<focus_pane> panes { focus_panes() };
            const std::size_t count { panes.size() };
            std::optional<std::size_t> current {};
            // 상세 카드는 오른쪽 패널 안이라 표보다 먼저 본다(목록 순서가 그렇다).
            for (std::size_t index = 0; index < count && focused.owner.empty() == false; ++index)
            {
                if (tree.find(panes[index].container) != nullptr && tree.within(panes[index].container, focused))
                {
                    current = index;
                    break;
                }
            }
            for (std::size_t step = 1; step <= count; ++step)
            {
                std::size_t index { 0 };
                if (current.has_value())
                    index = backward ? (*current + count - step) % count : (*current + step) % count;
                else
                    index = backward ? count - step : step - 1;
                if (focusable(tree, panes[index].focus))
                    return std::u8string { panes[index].name };
                if (focusable(tree, panes[index].fallback))
                    return std::u8string { panes[index].name } + u8"-fallback";
            }
            return std::nullopt;
        }

        // F6 영역 이름이 가리키는 초점 자리다. 영역 이름이 아니면 없다.
        [[nodiscard]] std::optional<luil::ui_element_id> pane_focus_id(const std::u8string_view name)
        {
            for (const focus_pane& pane : focus_panes())
            {
                if (name == pane.name)
                    return pane.focus;
                if (name.size() == pane.name.size() + 9 && name.starts_with(pane.name) && name.ends_with(u8"-fallback"))
                    return pane.fallback;
            }
            return std::nullopt;
        }

        // 메시지가 실은 "연 자리"다. 그 메시지가 대화상자를 열면 닫을 때 초점이 이리로 돌아간다.
        struct message_origin
        {
            luil::ui_element_id id {};
            std::u8string pane {};
        };

        [[nodiscard]] message_origin origin_of(const luil::app_message& message)
        {
            if (const auto* const command { message.get<run_command_intent>() }; command != nullptr)
                return { command->origin, command->origin_pane };
            if (const auto* const open { message.get<open_rules_intent>() }; open != nullptr)
                return { open->origin, open->origin_pane };
            if (const auto* const open { message.get<open_help_intent>() }; open != nullptr)
                return { open->return_to, {} };
            // 요약 막대의 "휴지통으로 이동" 단추다.
            if (message.get<request_delete_intent>() != nullptr)
                return { { kind_button, u8"summary-trash" }, u8"pane-summary" };
            // 정보 막대의 "못 연 폴더 보기"다. 닫으면 그 단추로 돌아간다(main_view의 owner "notice-<key>").
            if (const auto* const notice { message.get<notice_action_intent>() }; notice != nullptr)
                return { { luil::ui_element_kind::info_bar_action, u8"notice-" + notice->key }, {} };
            // 설정 경고 막대의 X다. 닫기 확인 창을 취소하면 그 X로 돌아간다.
            if (message.get<request_settings_warning_close_intent>() != nullptr)
                return { { luil::ui_element_kind::info_bar_close, u8"notice-" + std::u8string { settings_notice_key } }, {} };
            return {};
        }

        // 칸·행을 고른 영역이다. 메뉴 막대·명령 찾기로 연 대화상자는 연 자리를 몰라 마지막으로 고른 영역으로 돌아간다.
        [[nodiscard]] std::u8string_view picked_pane(const luil::app_message& message)
        {
            if (message.get<table_pick_intent>() != nullptr || message.get<table_move_intent>() != nullptr || message.get<table_toggle_select_intent>() != nullptr)
                return u8"pane-table";
            if (message.get<select_node_intent>() != nullptr || message.get<tile_check_intent>() != nullptr)
                return u8"pane-treemap";
            if (message.get<select_workspace_intent>() != nullptr || message.get<pick_found_workspace_intent>() != nullptr)
                return u8"pane-sidebar";
            return {};
        }

        // 대화상자마다 정한 마지막 자리다. 연 자리를 모르거나(메뉴 막대·명령 찾기) 그 자리와 영역이 모두 사라졌을 때 간다.
        [[nodiscard]] std::vector<luil::ui_element_id> dialog_defaults(const modal_kind modal)
        {
            std::vector<luil::ui_element_id> ids {};
            switch (modal)
            {
            case modal_kind::confirm_delete:
            case modal_kind::deleting:
                ids.push_back({ kind_button, u8"summary-trash" });
                break;
            case modal_kind::settings:
                ids.push_back({ kind_button, u8"tool-settings" });
                break;
            case modal_kind::rules:
                ids.push_back({ kind_button, u8"tool-rules" });
                break;
            case modal_kind::cleanup_locations:
                ids.push_back({ kind_button, u8"welcome-cleanup-locations" });
                break;
            case modal_kind::scan_errors:
                ids.push_back({ luil::ui_element_kind::info_bar_action, u8"notice-access-denied" });
                break;
            case modal_kind::settings_reload:
                ids.push_back({ luil::ui_element_kind::info_bar_action, u8"notice-" + std::u8string { settings_notice_key } });
                break;
            case modal_kind::settings_warning_close:
                ids.push_back({ luil::ui_element_kind::info_bar_close, u8"notice-" + std::u8string { settings_notice_key } });
                break;
            case modal_kind::none:
            case modal_kind::quick_rule:
            case modal_kind::help:
                break;
            }
            // 크기 지도 → 표 → 메뉴 막대 줄의 설정 단추다. 시작 화면에도 설정 단추는 늘 서 있다.
            ids.push_back({ kind_treemap, u8"treemap" });
            ids.push_back({ luil::ui_element_kind::virtual_list, u8"artifacts" });
            ids.push_back({ kind_button, u8"tool-settings" });
            return ids;
        }

        // 닫을 때 초점이 갈 자리의 차례다: 연 자리 → 그 영역의 초점 자리 → (연 자리를 모르면) 마지막으로 고른 영역 → 대화상자의 자리.
        [[nodiscard]] std::vector<luil::ui_element_id> make_dialog_return(const message_origin& origin, const std::u8string_view last_pane, const modal_kind modal)
        {
            std::vector<luil::ui_element_id> ids {};
            const auto push = [&ids](const luil::ui_element_id& id)
            {
                if (id.owner.empty() == false && std::ranges::find(ids, id) == ids.end())
                    ids.push_back(id);
            };
            const auto push_pane = [&push](const std::u8string_view name)
            {
                for (const focus_pane& pane : focus_panes())
                {
                    if (pane.name == name)
                    {
                        push(pane.focus);
                        push(pane.fallback);
                    }
                }
            };
            push(origin.id);
            push_pane(origin.pane);
            if (origin.id.owner.empty())
                push_pane(last_pane);
            for (const luil::ui_element_id& id : dialog_defaults(modal))
                push(id);
            return ids;
        }

        // 메시지 하나(또는 tick의 작업 결과)를 처리한 뒤 대화상자가 열리고 닫힌 것을 보고 초점을 정한다(design.md 대화상자 공통).
        //  - 떴으면 닫을 때 돌아갈 자리를 적고, 모두 닫혔으면 그 자리로 초점을 청한다.
        //  - 대화상자에서 대화상자로 옮겨 가면(설정 ▸ 관리…, 도움말의 링크, 빠른 지정의 자세히 편집…) 처음 연 자리를 잇는다.
        //  - 닫는 길이 따로 초점을 청했으면(도움말 → 명령 찾기 칸, 휴지통 이동 → 결과 카드) 그 요청이 이긴다.
        //  - handle과 tick이 함께 쓴다. 작업 결과(삭제 끝, 다시 스캔 끝에 닫히는 빠른 지정)는 tick이 먼저 비울 수 있다.
        void settle_dialog_focus(app_state& state, const modal_kind modal_before, const std::uint64_t focus_before, const message_origin& origin)
        {
            if (modal_before == modal_kind::none && state.modal != modal_kind::none)
            {
                state.dialog_return = make_dialog_return(origin, state.last_pane, state.modal);
            }
            else if (modal_before != modal_kind::none && state.modal == modal_kind::none)
            {
                if (state.focus_revision == focus_before && state.dialog_return.empty() == false)
                {
                    state.focus_target = u8"dialog-return";
                    ++state.focus_revision;
                }
            }
        }

        // 초점이 든 F6 영역 이름이다. 영역 밖이면 빈 글이다(메뉴 막대 줄·탐색 막대).
        [[nodiscard]] std::u8string pane_of(const luil::ui_tree& tree, const luil::ui_element_id& focused)
        {
            if (focused.owner.empty())
                return {};
            for (const focus_pane& pane : focus_panes())
            {
                if (tree.find(pane.container) != nullptr && tree.within(pane.container, focused))
                    return std::u8string { pane.name };
            }
            return {};
        }

        [[nodiscard]] bool folder_exists(const std::wstring& path)
        {
            std::error_code error {};
            return path.empty() == false && std::filesystem::is_directory(path, error);
        }

        // [다시 읽기]가 받아들일 설정이다(s3o 검토 B B2).
        //  - 바탕은 파일이다: 사용자 규칙·예외, 최근 목록, 이번 실행이 건드리지 않은 값. 이번 실행의 설정은 기본값에서 시작한 사본이라
        //    통째로 남기면 파일의 테마·최근 목록·창 자리를 기본값으로 덮는다.
        //  - 이번 실행에서 사용자가 바꾼 설정(시작할 때의 사본 started와 다른 값)만 이번 실행 값으로 덮는다. 말없이 버리지 않는다.
        //  - 규칙·예외는 늘 파일 값이다. 이번 실행에서 바꾼 규칙이 있으면 [다시 읽기] 전에 묻는다(reload_settings).
        //  - 깨진 설정을 옮긴 표시(unreviewed_bad_file)도 파일 값이다. 파일에 있으면 남고(unreviewed가 된다), 이 실행이 지울 수는 없다.
        [[nodiscard]] saved_settings merge_reloaded_settings(saved_settings file, const saved_settings& started, const saved_settings& now)
        {
            const auto keep = [](auto& target, const auto& before, const auto& after)
            {
                if (after != before)
                    target = after;
            };
            keep(file.theme, started.theme, now.theme);
            keep(file.language, started.language, now.language);
            keep(file.basis, started.basis, now.basis);
            keep(file.check_medium_by_default, started.check_medium_by_default, now.check_medium_by_default);
            keep(file.check_redownload_by_default, started.check_redownload_by_default, now.check_redownload_by_default);
            keep(file.candidate_tree, started.candidate_tree, now.candidate_tree);
            keep(file.hide_protected_rows, started.hide_protected_rows, now.hide_protected_rows);
            keep(file.rescan_after_delete, started.rescan_after_delete, now.rescan_after_delete);
            keep(file.panel_width, started.panel_width, now.panel_width);
            keep(file.panel_visible, started.panel_visible, now.panel_visible);
            keep(file.sidebar_visible, started.sidebar_visible, now.sidebar_visible);
            keep(file.sidebar_width, started.sidebar_width, now.sidebar_width);
            // 정렬은 열과 방향이 한 짝이다.
            if (now.sort_column != started.sort_column || now.sort_descending != started.sort_descending)
            {
                file.sort_column = now.sort_column;
                file.sort_descending = now.sort_descending;
            }
            keep(file.table_columns, started.table_columns, now.table_columns);
            keep(file.window, started.window, now.window);
            keep(file.last_browse_folder, started.last_browse_folder, now.last_browse_folder);
            return file;
        }

        [[nodiscard]] std::u8string group_label(const builtin_rule_group& group)
        {
            return std::u8string { group.label } + u8"(" + std::u8string { group.rule_text } + u8")";
        }
    }

    cleaner_driver::cleaner_driver(cleaner_options options)
        : options_ { std::move(options) }
        , scanner_ { [this](luil::app_message message) { relay_.post(std::move(message)); }, options_.scan, options_.judge_gate }
        , deleter_ { [this](luil::app_message message) { relay_.post(std::move(message)); }, options_.mover }
        , previewer_ { [this](luil::app_message message) { relay_.post(std::move(message)); }, options_.preview_reader }
        , drive_reader_ { [this](luil::app_message message) { relay_.post(std::move(message)); }, options_.drive_reader }
    {
        if (!options_.discover_locations)
            options_.discover_locations = discover_cleanup_locations;
        if (!options_.validate_location)
            options_.validate_location = is_current_cleanup_location;
        if (options_.fixed_drive == nullptr)
            options_.fixed_drive = [](const std::wstring& path) { return is_fixed_drive(path); };
        if (options_.shell.copy == nullptr)
            options_.shell.copy = [this](const std::u8string& text) { return relay_.post_clipboard(text); };
        if (options_.shell.reveal == nullptr)
            options_.shell.reveal = [](const std::u8string& path) { return luil::reveal_in_file_manager(path).status == luil::platform_status::ok; };
        if (options_.shell.open_folder == nullptr)
        {
            options_.shell.open_folder = [](const std::u8string& folder)
            {
                const std::array<std::u8string, 1> arguments { folder };
                return luil::launch_program(u8"explorer.exe", arguments).status == luil::platform_status::ok;
            };
        }

        state_.is_elevated = options_.is_elevated;
        state_.theme_override = options_.theme;
        // 상대 경로(`--settings=s.json`)면 부모 폴더가 비어 남은 .bad 목록·설정 폴더 열기·삭제 기록 폴더가 빈 폴더를 본다.
        // 남은 .bad를 놓치면 처음 체크가 켜진다(열린 쪽 실패). 그래서 처음에 한 번 절대 경로로 정한다.
        options_.settings_path = absolute_settings_path(options_.settings_path);
        if (options_.settings_path.empty() == false)
        {
            settings_load_result loaded { settings_file_.load(options_.settings_path) };
            state_.settings = std::move(loaded.settings);
            // 사용자 규칙·예외 없이 시작한다. 예외로 지키던 폴더가 후보로 보일 수 있으니 이 실행의 판정은 처음 체크를 모두 끄고
            // (current_classify_options), 주 화면·시작 화면에 경고 막대를 둔다(settings_trouble_notice). 깨진 파일을 옮겼으면 표시를
            // 바로 써 두어, 사용자가 경고를 닫기 전까지 다음 실행도 처음 체크를 끈다(apply_settings_trouble).
            // 옮긴 파일 이름은 settings_store가 실제로 옮긴 것을 쓴다(--settings로 이름이 다를 수 있다).
            apply_settings_trouble(loaded);
        }
        state_.settings.panel_width = std::clamp(state_.settings.panel_width, minimum_panel_width, maximum_panel_width);
        startup_settings_ = state_.settings;
        state_.settings_path = to_utf8(options_.settings_path);
        enter_welcome();
    }

    void cleaner_driver::start()
    {
        if (options_.initial_cleanup)
        {
            // 관리자 계정이 바뀌면 원래 사용자의 브라우저나 임시 폴더를 임의 경로로 열지 않는다.
            const auto locations { options_.discover_locations() };
            const auto found { std::ranges::find(locations, to_wide(options_.initial_workspace), &cleanup_location::path) };
            if (found != locations.end())
                open_workspace(to_utf8(cleanup_scan_root(*found)), open_mode::workspace, *found);
            else
                push_toast(tr(u8"cleanup_location.unavailable"), luil::ui_severity::warning);
        }
        else if (options_.initial_workspace.empty() == false)
            open_workspace(options_.initial_workspace, options_.initial_mode);
    }

    void cleaner_driver::handle(luil::app_message message)
    {
        // 지금 보고 있는 작업 영역(사이드바·확대)이 바뀌면 표의 행이 바뀐다. 바꾸는 길(사이드바, 확대, 뒤로·앞으로, 선택이 따라감)이
        // 여럿이라 메시지 하나를 다 처리한 뒤 한 번 견준다.
        const std::u8string before { current_workspace(state_) };
        const std::u8string selected_before { state_.selected };
        const std::u8string zoom_before { state_.zoom };
        table_selecting_ = false;
        const modal_kind modal_before { state_.modal };
        const std::uint64_t focus_before { state_.focus_revision };
        const message_origin origin { origin_of(message) };
        const std::u8string_view picked { picked_pane(message) };
        // 작업 결과가 먼저다. 깨우기 메시지든 사용자 입력이든 큐에 쌓인 결과를 도착 순서대로 꺼낸다.
        relay_.drain([this](luil::app_message drained) { dispatch(std::move(drained)); });
        dispatch(std::move(message));
        settle_dialog_focus(state_, modal_before, focus_before, origin);
        if (origin.pane.empty() == false)
            state_.last_pane = origin.pane;
        else if (picked.empty() == false)
            state_.last_pane = picked;
        // 사이드바가 작업 영역 A를 고른 채 지도·뒤로·앞으로로 다른 작업 영역 B 안에 확대했으면 사이드바도 B를 고른다.
        // 그러지 않으면 위로 나왔을 때 표가 보지도 않던 A로 되돌아간다. "전체"에서 확대했으면 거르기를 만들지 않는다.
        if (state_.workspace_filter.empty() == false)
        {
            if (const workspace_summary* const zoomed { containing_workspace(state_, state_.zoom) }; zoomed != nullptr && zoomed->key != state_.workspace_filter)
                state_.workspace_filter = zoomed->key;
        }
        if (state_.rows != nullptr && current_workspace(state_) != before)
        {
            state_.table_scroll = 0.0f;
            refresh_visible_rows();
        }
        // 표 밖에서 고른 것이 바뀌었으면 표의 여러 행 선택을 그 하나로 접는다(크기 지도 칸, 사이드바, 표에서 보기).
        if (state_.selected != selected_before && table_selecting_ == false)
            sync_table_to_selected();
        // 근거 상자를 흘린 자리는 그 선택의 것이다. 다른 것을 골랐으면 버려, 돌아와도 새 카드처럼 맨 위부터 보인다.
        if (state_.selected != state_.evidence_scroll_key)
        {
            state_.evidence_scroll = 0.0f;
            state_.evidence_scroll_key.clear();
        }
        // 대화상자가 뜨면 표 머리의 메뉴는 닫는다. 대화상자 아래에 남으면 누를 수 없는 메뉴가 된다.
        if (state_.modal != modal_kind::none)
        {
            state_.filter_menu_open = false;
            state_.column_menu.reset();
            state_.path_menu.reset();
        }
        // 경로 막대 메뉴는 연 자리(조각)에 매인다. 확대가 바뀌면 그 조각이 없거나 다른 자리라 닫는다. 메인이 아니면 막대가 없다.
        if (state_.zoom != zoom_before || state_.stage != app_stage::main)
            state_.path_menu.reset();
        refresh_zoom_info();
        state_.judging = judgment();
        state_.settings_reload_block = settings_reload_block();
        state_.settings_close_block = settings_close_block();
    }

    const app_state& cleaner_driver::state() const noexcept
    {
        return state_;
    }

    void cleaner_driver::dispatch(luil::app_message message)
    {
        // 메시지마다 판정 중 표시를 맞춘다. 앞서 꺼낸 작업 결과가 판정을 끝냈으면 이 메시지(휴지통으로 이동 명령)가 바로 안다.
        state_.judging = judgment();
        if (message.get<close_intent>() != nullptr)
        {
            // 스캔·삭제는 여기서 멈춤만 청한다. join은 종료 순서의 stop_workers가 한다.
            // 삭제는 진행 중인 항목까지만 가고 남은 항목은 하지 않는다.
            scanner_.cancel();
            deleter_.cancel();
            closed_.store(true);
            return;
        }
        if (const auto* const metrics { message.get<metrics_intent>() }; metrics != nullptr)
        {
            metrics_ = *metrics;
            return;
        }
        if (message.get<relay_drain_intent>() != nullptr)
            return;
        if (const auto* const finished { message.get<elevation_finished_intent>() }; finished != nullptr)
        {
            if (state_.elevation_pending == false)
                return;
            if (finished->error == 0 && relay_.post_ui_command(luil::ui_command::application_exit))
                return;
            state_.elevation_pending = false;
            if (finished->error == error_cancelled)
                push_toast(tr(u8"driver.cancelled"), luil::ui_severity::info);
            else if (finished->error != 0)
                push_toast(tr(u8"driver.restart_error", { { u8"code", finished->error } }), luil::ui_severity::error);
            return;
        }
        // UAC에 답하기 전이거나 새 창을 연 뒤 기존 창이 닫히기를 기다린다.
        if (state_.elevation_pending && message.get<drive_space_finished_intent>() == nullptr)
            return;
        if (message.get<window_close_request_intent>() != nullptr)
        {
            request_window_close();
            return;
        }
        if (const auto* const finished { message.get<scan_finished_intent>() }; finished != nullptr)
        {
            finish_scan(*finished);
            return;
        }
        if (const auto* const finished { message.get<delete_finished_intent>() }; finished != nullptr)
        {
            finish_delete(*finished);
            return;
        }
        if (const auto* const finished { message.get<drive_space_finished_intent>() }; finished != nullptr)
        {
            finish_drive_space(*finished);
            return;
        }
        if (const auto* const command { message.get<run_command_intent>() }; command != nullptr)
        {
            run_command(command->id, command->from_key);
            return;
        }
        if (dispatch_help(message))
            return;
        if (dispatch_cleanup_locations(message) || dispatch_scan_errors(message))
            return;
        if (dispatch_rules(message))
            return;
        if (dispatch_quick(message))
            return;
        if (const auto* const bar { message.get<menu_bar_state_intent>() }; bar != nullptr)
        {
            // 막대가 쉬거나 다른 메뉴로 옮기면 열린 하위 메뉴도 닫는다.
            if (bar->state.open == false || bar->state.current != state_.menu_bar.current)
                state_.menu_bar_submenu.clear();
            state_.menu_bar = bar->state;
            if (state_.menu_bar.open)
            {
                state_.menu.reset();
                state_.path_menu.reset();
                state_.palette_open = false;
            }
            return;
        }
        if (const auto* const submenu { message.get<menu_bar_submenu_intent>() }; submenu != nullptr)
        {
            state_.menu_bar_submenu = submenu->key;
            return;
        }
        if (message.get<close_menus_intent>() != nullptr)
        {
            // 규칙·예외 관리 안의 드롭다운·메뉴가 먼저 닫힌다. 대화상자는 Esc가 한 번 더 와야 닫는다.
            if (state_.rules.has_value() && (state_.rules->category_open || state_.rules->add_menu_open))
            {
                state_.rules->category_open = false;
                state_.rules->add_menu_open = false;
                return;
            }
            if (state_.quick.has_value() && state_.quick->kind_open)
            {
                state_.quick->kind_open = false;
                return;
            }
            if (state_.palette_open)
                state_.palette_open = false;
            else if (state_.path_menu.has_value())
                state_.path_menu.reset();
            else if (state_.filter_menu_open)
                state_.filter_menu_open = false;
            else if (state_.column_menu.has_value())
                state_.column_menu.reset();
            else if (state_.menu.has_value())
                state_.menu.reset();
            else if (state_.menu_bar_submenu.empty() == false)
                state_.menu_bar_submenu.clear();
            else
                state_.menu_bar = {};
            return;
        }
        if (message.get<palette_close_intent>() != nullptr)
        {
            state_.palette_open = false;
            return;
        }
        if (const auto* const edit { message.get<text_edit_intent>() }; edit != nullptr)
        {
            edit_text(edit->request);
            return;
        }
        if (const auto* const composition { message.get<text_composition_intent>() }; composition != nullptr)
        {
            compose_text(composition->event);
            return;
        }
        if (const auto* const toast { message.get<toast_action_intent>() }; toast != nullptr)
        {
            run_toast_action(toast->id);
            return;
        }
        if (const auto* const legend { message.get<legend_click_intent>() }; legend != nullptr)
        {
            click_legend(legend->kind, legend->additive);
            return;
        }
        if (message.get<clear_filters_intent>() != nullptr)
        {
            if (state_.modal != modal_kind::none)
                return;
            state_.highlight = 0;
            state_.search = {};
            state_.search_composition.reset();
            refresh_visible_rows();
            return;
        }
        if (const auto* const sort { message.get<table_sort_intent>() }; sort != nullptr)
        {
            sort_by(sort->column);
            return;
        }
        if (message.get<open_dialog_intent>() != nullptr)
        {
            run_command(command_ids::open, false);
            return;
        }
        if (const auto* const result { message.get<luil::file_dialog_result>() }; result != nullptr)
        {
            if (state_.file_dialog.has_value() == false || state_.file_dialog->id != result->id)
                return;
            state_.file_dialog.reset();
            if (dialog_add_exclusion_)
            {
                // 편집 ▸ 예외 폴더 추가…다. 취소하면 아무 일도 없다.
                dialog_add_exclusion_ = false;
                if (result->status == luil::file_dialog_status::chosen && result->paths.empty() == false)
                    finish_add_exclusion(result->paths.front());
                return;
            }
            if (dialog_for_exclusion_)
            {
                // 예외 폴더 고르기다. 작업 영역을 열지 않고, 다음 "작업 영역 열기"의 시작 폴더도 고치지 않는다.
                dialog_for_exclusion_ = false;
                if (result->status == luil::file_dialog_status::chosen && result->paths.empty() == false)
                    apply_exclusion_folder(result->paths.front());
                dialog_new_exclusion_ = false;
                return;
            }
            if (result->status != luil::file_dialog_status::chosen || result->paths.empty())
                return;
            // 다음 대화상자는 고른 폴더 옆(부모)에서 연다. 같은 곳 아래의 다른 작업 영역을 잇달아 여는 일이 흔하다.
            const std::u8string chosen { result->paths.front() };
            const std::size_t separator { chosen.find_last_of(u8"\\/") };
            // "C:\foo"의 부모는 드라이브 루트 "C:\"다(구분자까지 남긴다).
            const std::u8string browse { separator == std::u8string::npos ? chosen : chosen.substr(0, separator < 3 ? separator + 1 : separator) };
            if (browse != state_.settings.last_browse_folder)
            {
                state_.settings.last_browse_folder = browse;
                persist();
            }
            open_workspace(chosen, dialog_mode_);
            return;
        }
        if (const auto* const open { message.get<open_workspace_intent>() }; open != nullptr)
        {
            // 모달 위에서는 받지 않는다. 삭제 중에 작업 영역을 바꾸면 결과가 엉뚱한 곳에 붙는다.
            if (state_.modal != modal_kind::none)
                return;
            open_workspace(open->path, open->mode);
            return;
        }
        if (const auto* const drop { message.get<drop_folder_intent>() }; drop != nullptr)
        {
            // 끌어 놓기는 모달 위에서도 온다(창 전체의 물러섬). 위와 같은 까닭으로 받지 않는다.
            if (state_.modal != modal_kind::none)
                return;
            const std::optional<std::u8string> directory { existing_directory(drop->path) };
            if (directory.has_value() == false)
            {
                push_toast(tr(u8"driver.folders_only", { { u8"path", drop->path } }), luil::ui_severity::warning);
                return;
            }
            open_workspace(*directory, open_mode_for_drop(*directory));
            return;
        }
        if (const auto* const recent { message.get<open_recent_intent>() }; recent != nullptr)
        {
            open_recent(recent->path);
            return;
        }
        if (const auto* const forget { message.get<forget_recent_intent>() }; forget != nullptr)
        {
            forget_recent_entry(forget->path);
            return;
        }
        if (const auto* const pin { message.get<pin_recent_intent>() }; pin != nullptr)
        {
            if (state_.modal != modal_kind::none)
                return;
            const recent_workspace* const found { find_recent(state_.settings, pin->path) };
            if (found == nullptr || found->pinned == pin->pinned)
                return;
            // 폴더가 없어진 곳은 새로 고정하지 않는다. 고정 풀기는 받는다(시작 화면이 그 단추만 둔다).
            if (pin->pinned && state_.missing_recents.contains(found->path))
                return;
            set_recent_pinned(state_.settings, pin->path, pin->pinned);
            persist();
            return;
        }
        if (const auto* const cursor { message.get<recent_cursor_intent>() }; cursor != nullptr)
        {
            if (find_recent(state_.settings, cursor->path) != nullptr)
                state_.recent_cursor = cursor->path;
            return;
        }
        if (const auto* const scroll { message.get<recent_scroll_intent>() }; scroll != nullptr)
        {
            state_.recent_scroll = std::clamp(state_.recent_scroll + scroll->delta, 0.0f, std::max(0.0f, scroll->maximum));
            return;
        }
        if (const auto* const scroll_to { message.get<recent_scroll_to_intent>() }; scroll_to != nullptr)
        {
            state_.recent_scroll = std::max(0.0f, scroll_to->offset);
            return;
        }
        if (const auto* const placement { message.get<window_placement_intent>() }; placement != nullptr)
        {
            // 받은 값 그대로 둔다(작업 영역 좌표). 전체 화면은 이 앱에 없으므로 저장하지 않는다.
            const luil::window_placement& value { placement->placement };
            if (value.valid() == false)
                return;
            const saved_window_placement next {
                .valid = true
                , .x = value.x
                , .y = value.y
                , .width = value.width
                , .height = value.height
                , .maximized = value.maximized
            };
            const saved_window_placement& current { state_.settings.window };
            if (current.valid && current.x == next.x && current.y == next.y && current.width == next.width && current.height == next.height && current.maximized == next.maximized)
                return;
            // 이동·크기 조절이 끝날 때와 최대화를 바꿀 때만 온다(끄는 동안은 오지 않는다). 그때마다 저장해 두면 닫는 순서와
            // 상관없이 마지막 자리가 남는다.
            state_.settings.window = next;
            persist();
            return;
        }
        if (message.get<rescan_intent>() != nullptr)
        {
            run_command(command_ids::rescan, false);
            return;
        }
        if (message.get<cancel_scan_intent>() != nullptr)
        {
            cancel_scan();
            return;
        }
        if (const auto* const select { message.get<select_node_intent>() }; select != nullptr)
        {
            select_node(select->key);
            return;
        }
        if (const auto* const pick { message.get<table_pick_intent>() }; pick != nullptr)
        {
            if (table_ready())
            {
                luil::ui_action_context context {};
                context.control = pick->control;
                context.shift = pick->shift;
                set_table_selection(luil::selection_pick(state_.table_selection, *state_.row_items, pick->key, context));
            }
            return;
        }
        if (const auto* const move { message.get<table_move_intent>() }; move != nullptr)
        {
            if (table_ready())
            {
                const luil::virtual_list_move_context context { .extend = move->extend, .keep_selection = move->keep_selection };
                set_table_selection(luil::selection_move(state_.table_selection, *state_.row_items, move->key, context));
            }
            return;
        }
        if (const auto* const toggle { message.get<table_toggle_select_intent>() }; toggle != nullptr)
        {
            if (table_ready())
                set_table_selection(luil::selection_toggle(state_.table_selection, *state_.row_items, toggle->key));
            return;
        }
        if (const auto* const twice { message.get<table_double_click_intent>() }; twice != nullptr)
        {
            double_click_row(twice->key);
            return;
        }
        if (const auto* const folder { message.get<folder_expand_intent>() }; folder != nullptr)
        {
            if (table_ready() && state_.settings.candidate_tree)
                set_folder_expanded(folder->path, folder->expanded);
            return;
        }
        if (message.get<table_header_check_intent>() != nullptr)
        {
            if (table_ready())
                commit_bulk_check(apply_header_check(state_));
            return;
        }
        if (const auto* const filter { message.get<filter_menu_intent>() }; filter != nullptr)
        {
            state_.filter_menu_open = filter->open && state_.stage == app_stage::main && state_.modal == modal_kind::none && state_.rows != nullptr;
            if (state_.filter_menu_open)
            {
                state_.menu.reset();
                state_.path_menu.reset();
                state_.column_menu.reset();
                state_.palette_open = false;
                state_.menu_bar = {};
            }
            return;
        }
        if (const auto* const column_menu { message.get<column_menu_intent>() }; column_menu != nullptr)
        {
            if (column_menu->open && state_.stage == app_stage::main && state_.modal == modal_kind::none && state_.rows != nullptr)
            {
                state_.column_menu = column_menu_state { column_menu->x, column_menu->y };
                state_.menu.reset();
                state_.path_menu.reset();
                state_.filter_menu_open = false;
                state_.palette_open = false;
                state_.menu_bar = {};
            }
            else
            {
                state_.column_menu.reset();
            }
            return;
        }
        if (const auto* const toggle_column { message.get<toggle_column_intent>() }; toggle_column != nullptr)
        {
            toggle_table_column(state_.settings.table_columns, toggle_column->column);
            // 정렬 중인 열을 숨기면 머리글에 방향 표시가 사라져 순서가 왜 그런지 보이지 않는다. 기본 정렬(크기 내림차순)로,
            // 크기 열을 숨겼으면 늘 보이는 이름 열로 돌린다.
            if (state_.settings.sort_column == toggle_column->column && table_column_hidden(state_.settings.table_columns, toggle_column->column))
            {
                const bool size_shown { table_column_hidden(state_.settings.table_columns, u8"size") == false };
                state_.settings.sort_column = size_shown ? u8"size" : u8"name";
                state_.settings.sort_descending = size_shown;
                refresh_visible_rows();
            }
            state_.table_scroll_x = std::clamp(state_.table_scroll_x, 0.0f, table_scroll_limit(state_, table_panel_width()));
            persist();
            return;
        }
        if (message.get<reset_column_widths_intent>() != nullptr)
        {
            reset_table_column_widths(state_.settings.table_columns);
            state_.table_scroll_x = std::clamp(state_.table_scroll_x, 0.0f, table_scroll_limit(state_, table_panel_width()));
            persist();
            return;
        }
        if (const auto* const resize { message.get<column_resize_intent>() }; resize != nullptr)
        {
            // 끄는 동안은 화면만 따라간다. 저장은 끌기가 끝날 때 한 번이다.
            resize_table_column(state_.settings.table_columns, resize->column, resize->delta);
            return;
        }
        if (message.get<column_resize_finished_intent>() != nullptr)
        {
            persist();
            return;
        }
        if (const auto* const scroll { message.get<table_scroll_x_intent>() }; scroll != nullptr)
        {
            state_.table_scroll_x = std::clamp(state_.table_scroll_x + scroll->delta, 0.0f, table_scroll_limit(state_, table_panel_width()));
            return;
        }
        if (const auto* const scroll_to { message.get<table_scroll_x_to_intent>() }; scroll_to != nullptr)
        {
            state_.table_scroll_x = std::clamp(scroll_to->offset, 0.0f, table_scroll_limit(state_, table_panel_width()));
            return;
        }
        if (const auto* const pick { message.get<select_workspace_intent>() }; pick != nullptr)
        {
            // 다시 스캔 중에는 사이드바가 찾는 중 행(pick_found_workspace_intent)을 낸다. 스캔 전 frame에서 늦게 온 고르기가
            // 앞 결과의 작업 영역 수치로 거르기·확대를 움직이지 않게 한다.
            if (state_.stage != app_stage::scanning)
                select_workspace(pick->key);
            return;
        }
        if (const auto* const found { message.get<pick_found_workspace_intent>() }; found != nullptr)
        {
            // 스캔 중에만 받는다. 늦게 온 메시지(스캔이 끝난 뒤의 낡은 행)는 버린다 — 그때는 판정의 사이드바가 선다.
            const bool listed {
                found->key.empty()
                || std::ranges::any_of(state_.progress.found, [&found](const found_workspace& item) { return item.key == found->key; })
            };
            if (state_.stage == app_stage::scanning
                && state_.mode == open_mode::folder_of_workspaces
                && state_.modal == modal_kind::none
                && listed)
                state_.progress.pick = found->key;
            return;
        }
        if (const auto* const zoom { message.get<zoom_workspace_intent>() }; zoom != nullptr)
        {
            if (state_.modal != modal_kind::none || state_.stage == app_stage::scanning || find_workspace(state_, zoom->key) == nullptr)
                return;
            // 거르기·선택만 바꾸고 확대는 한 번에 간다. 맨 위를 거쳐 가면 뒤로 한 번이 본 적 없는 중간 단계에 선다.
            select_workspace(zoom->key, true);
            set_zoom(zoom->key);
            return;
        }
        if (const auto* const menu { message.get<sidebar_sort_menu_intent>() }; menu != nullptr)
        {
            state_.sidebar_sort_open = menu->open && sidebar_shown(state_) && state_.stage == app_stage::main && state_.modal == modal_kind::none;
            if (state_.sidebar_sort_open)
                state_.path_menu.reset();
            return;
        }
        if (const auto* const sort { message.get<sidebar_sort_intent>() }; sort != nullptr)
        {
            state_.sidebar_order = sort->order;
            state_.sidebar_sort_open = false;
            return;
        }
        if (message.get<toggle_outside_emphasis_intent>() != nullptr)
        {
            if (state_.stage == app_stage::main && state_.overview != nullptr && state_.overview->outside_keys.empty() == false)
                state_.outside_emphasis = state_.outside_emphasis == false;
            return;
        }
        if (const auto* const resize { message.get<sidebar_resize_intent>() }; resize != nullptr)
        {
            // 끄는 동안은 화면만 따라간다. 저장은 끌기가 끝날 때 한 번이다.
            state_.settings.sidebar_width = clamp_sidebar_width(clamp_sidebar_width(state_.settings.sidebar_width) + resize->delta);
            return;
        }
        if (message.get<sidebar_resize_finished_intent>() != nullptr)
        {
            persist();
            return;
        }
        if (const auto* const scroll { message.get<sidebar_scroll_intent>() }; scroll != nullptr)
        {
            // 스캔 중에는 찾는 중 목록의 자리다. 판정의 목록 자리는 다시 스캔이 끝날 때까지 그대로 둔다.
            float& offset { sidebar_finding(state_) ? state_.progress.sidebar_scroll : state_.sidebar_scroll };
            offset = std::max(0.0f, offset + scroll->delta);
            return;
        }
        if (const auto* const scroll_to { message.get<sidebar_scroll_to_intent>() }; scroll_to != nullptr)
        {
            float& offset { sidebar_finding(state_) ? state_.progress.sidebar_scroll : state_.sidebar_scroll };
            offset = std::max(0.0f, scroll_to->offset);
            return;
        }
        if (const auto* const group { message.get<group_check_intent>() }; group != nullptr)
        {
            check_group(group->workspace);
            return;
        }
        if (const auto* const expand { message.get<group_expand_intent>() }; expand != nullptr)
        {
            if (expand->expanded)
                state_.collapsed_groups.erase(expand->workspace);
            else
                state_.collapsed_groups.insert(expand->workspace);
            refresh_visible_rows();
            return;
        }
        if (const auto* const action { message.get<notice_action_intent>() }; action != nullptr)
        {
            run_notice_action(action->key);
            return;
        }
        if (const auto* const answer { message.get<settings_reload_answer_intent>() }; answer != nullptr)
        {
            if (state_.modal != modal_kind::settings_reload)
                return;
            state_.modal = modal_kind::none;
            state_.settings_reload_changes = 0;
            if (answer->accept)
                reload_settings(true);
            return;
        }
        if (message.get<request_settings_warning_close_intent>() != nullptr)
        {
            request_settings_warning_close();
            return;
        }
        if (const auto* const answer { message.get<settings_warning_close_answer_intent>() }; answer != nullptr)
        {
            if (state_.modal != modal_kind::settings_warning_close)
                return;
            state_.modal = modal_kind::none;
            if (answer->accept)
                close_settings_warning();
            return;
        }
        if (const auto* const pane { message.get<focus_pane_intent>() }; pane != nullptr)
        {
            if (state_.modal != modal_kind::none || pane->target.empty())
                return;
            state_.focus_target = pane->target;
            ++state_.focus_revision;
            return;
        }
        if (const auto* const toggle { message.get<toggle_check_intent>() }; toggle != nullptr)
        {
            // 고른 여러 행 가운데 하나의 상자를 누르면 고른 행 모두에 그 상자의 새 값을 준다(design.md 체크 상자).
            if (multi_selected(state_) && luil::selection_contains(state_.table_selection, toggle->key))
                check_selection(state_.checked.contains(toggle->key) == false);
            else
                toggle_check(toggle->key);
            return;
        }
        if (const auto* const navigate { message.get<navigate_intent>() }; navigate != nullptr)
        {
            if (state_.modal == modal_kind::none && state_.result != nullptr && node_exists(*state_.result, navigate->key))
                set_zoom(navigate->key);
            return;
        }
        if (message.get<navigate_up_intent>() != nullptr)
        {
            run_command(command_ids::up, false);
            return;
        }
        if (const auto* const path_menu { message.get<path_menu_intent>() }; path_menu != nullptr)
        {
            open_path_menu(path_menu->menu);
            return;
        }
        if (message.get<close_path_menu_intent>() != nullptr)
        {
            state_.path_menu.reset();
            return;
        }
        if (const auto* const picked { message.get<path_menu_select_intent>() }; picked != nullptr)
        {
            select_path_menu(*picked);
            return;
        }
        if (const auto* const tile { message.get<tile_check_intent>() }; tile != nullptr)
        {
            // 선택은 그대로 두고 그 칸 하나의 체크만 뒤집는다. 후보 칸은 한 행 체크(`toggle_check`)와 같고, 산출물 안쪽 칸은
            // 품은 후보의 체크를 뒤집되 수동 파일 의심 후보는 새로 체크하지 않는다(`toggle_target_check`).
            if (state_.stage == app_stage::main)
                toggle_target_check(tile->key);
            return;
        }
        if (const auto* const wheel { message.get<treemap_wheel_intent>() }; wheel != nullptr)
        {
            wheel_treemap(wheel->owner, wheel->up);
            return;
        }
        if (const auto* const zoom { message.get<zoom_into_intent>() }; zoom != nullptr)
        {
            zoom_into(zoom->key);
            return;
        }
        if (const auto* const tooltip { message.get<tile_tooltip_intent>() }; tooltip != nullptr)
        {
            if (tooltip->show)
                state_.tooltip_tile = tooltip->owner;
            else if (state_.tooltip_tile == tooltip->owner)
                state_.tooltip_tile.clear();
            return;
        }
        if (const auto* const open_menu { message.get<open_node_menu_intent>() }; open_menu != nullptr)
        {
            // 키·보조 기술로 연 표 행 메뉴가 가려진 행을 가리키면 먼저 그 행이 보이게 흘린다. 흘리기를 따로 내던 때와 같은 차례다.
            if (open_menu->table_scroll.has_value())
                scroll_table_to(state_, *open_menu->table_scroll);
            if (state_.stage != app_stage::main || state_.modal != modal_kind::none || state_.result == nullptr || node_exists(*state_.result, open_menu->key) == false)
                return;
            // "작업 영역 밖" 묶음 머리는 노드가 아니다(빈 키가 루트로 읽힌다). 메뉴가 루트 자리에 서서 앞서 고른 다른 행에
            // 명령을 하지 않게 열지 않는다.
            if (const std::optional<std::u8string> group { group_of_row_key(open_menu->row) }; group.has_value() && find_workspace(state_, *group) == nullptr)
                return;
            // 우클릭한 것을 먼저 고른다. 메뉴의 명령은 모두 "선택한 항목"에 대해 하므로, 메뉴가 가리키는 것이 곧 선택이다.
            //  - 표에서 고른 여러 행 가운데 하나를 우클릭하면 선택을 둔 채 여러 행 메뉴를 연다. 고르지 않은 행이면 그 행만 고른다.
            const bool keep { open_menu->row.empty() == false && multi_selected(state_) && luil::selection_contains(state_.table_selection, open_menu->row) };
            if (keep == false)
            {
                if (open_menu->row.empty() == false && table_ready())
                    set_table_selection(luil::item_selection { .anchor = open_menu->row, .cursor = open_menu->row, .keys = { open_menu->row } });
                else
                    state_.selected = open_menu->key;
            }
            state_.filter_menu_open = false;
            state_.column_menu.reset();
            state_.menu = node_menu_state {
                keep ? state_.selected : open_menu->key
                , open_menu->x
                , open_menu->y
                , open_menu->row.empty() == false
                , open_menu->on_row ? open_menu->row : std::u8string {}
                , open_menu->on_row
            };
            state_.path_menu.reset();
            state_.menu_bar = {};
            state_.palette_open = false;
            return;
        }
        if (message.get<close_node_menu_intent>() != nullptr)
        {
            state_.menu.reset();
            return;
        }
        if (const auto* const resize { message.get<panel_resize_intent>() }; resize != nullptr)
        {
            const float scale { metrics_.scale > 0.0f ? metrics_.scale : 1.0f };
            // 끄는 동안은 화면만 따라간다. 저장은 끌기가 끝날 때 한 번이다(`panel_resize_finished_intent`).
            state_.settings.panel_width = clamp_panel_width(state_.settings.panel_width + resize->delta, metrics_.width / scale - sidebar_width(state_));
            panel_moved_ += std::fabs(resize->delta);
            return;
        }
        if (message.get<panel_resize_finished_intent>() != nullptr)
        {
            finish_panel_resize();
            return;
        }
        if (const auto* const scroll { message.get<table_scroll_intent>() }; scroll != nullptr)
        {
            const float limit { state_.row_items != nullptr ? static_cast<float>(state_.row_items->size()) * table_row_height : 0.0f };
            state_.table_scroll = std::clamp(state_.table_scroll + scroll->delta, 0.0f, limit);
            return;
        }
        if (const auto* const scroll_to { message.get<table_scroll_to_intent>() }; scroll_to != nullptr)
        {
            scroll_table_to(state_, scroll_to->offset);
            return;
        }
        if (const auto* const pick { message.get<review_pick_intent>() }; pick != nullptr)
        {
            if (review_position* const position { active_review(state_, pick->section) }; position != nullptr)
                position->cursor = pick->path;
            return;
        }
        if (const auto* const scroll { message.get<review_scroll_intent>() }; scroll != nullptr)
        {
            if (review_position* const position { active_review(state_, scroll->section) }; position != nullptr)
                position->scroll = std::clamp(scroll->absolute ? scroll->offset : position->scroll + scroll->offset, 0.0f, scroll->limit);
            return;
        }
        if (const auto* const scroll { message.get<evidence_scroll_intent>() }; scroll != nullptr)
        {
            // 카드를 지은 뒤 선택이 바뀌었으면 낡은 카드의 메시지다. 새 카드를 흘리지 않는다.
            if (scroll->key != state_.selected)
                return;
            const float maximum { std::max(0.0f, scroll->maximum) };
            const float offset { state_.evidence_scroll_key == scroll->key ? std::min(state_.evidence_scroll, maximum) : 0.0f };
            state_.evidence_scroll = std::clamp(scroll->absolute ? scroll->value : offset + scroll->value, 0.0f, maximum);
            state_.evidence_scroll_key = scroll->key;
            return;
        }
        if (const auto* const dismiss { message.get<dismiss_notice_intent>() }; dismiss != nullptr)
        {
            if (dismiss->key == result_notice_key)
                close_result(false);
            else
                dismiss_notice(dismiss->key);
            return;
        }
        if (message.get<request_delete_intent>() != nullptr)
        {
            request_delete();
            return;
        }
        if (const auto* const confirm { message.get<confirm_delete_intent>() }; confirm != nullptr)
        {
            confirm_delete(*confirm);
            return;
        }
        if (message.get<cancel_delete_intent>() != nullptr)
        {
            if (state_.modal != modal_kind::deleting || delete_generation_ == 0)
                return;
            deleter_.cancel();
            state_.deleting.cancel_requested = true;
            return;
        }
        if (message.get<close_result_intent>() != nullptr)
        {
            close_result(false);
            return;
        }
        if (message.get<rescan_from_result_intent>() != nullptr)
        {
            close_result(true);
            return;
        }
        if (message.get<settings_intent>() != nullptr)
        {
            run_command(command_ids::settings, false);
            return;
        }
        static_cast<void>(dispatch_settings(message));
    }

    bool cleaner_driver::dispatch_settings(const luil::app_message& message)
    {
        // 설정 대화상자 안의 조작이다. 대화상자가 닫힌 뒤 늦게 온 것(오래된 frame의 누름)은 받지 않는다.
        const bool open { state_.modal == modal_kind::settings };
        // 설정 파일·로그 단추는 도움말 ▸ 정보·판정 방식에도 같은 것이 있다(같은 intent, 닫지 않는다).
        const bool shared { open || state_.modal == modal_kind::help };
        if (message.get<close_settings_intent>() != nullptr)
        {
            close_settings();
            return true;
        }
        if (const auto* const language { message.get<settings_language_intent>() }; language != nullptr)
        {
            if (open && state_.settings.language != language->language)
            {
                state_.settings.language = language->language;
                persist();
            }
            return true;
        }
        if (const auto* const theme { message.get<settings_theme_intent>() }; theme != nullptr)
        {
            if (open)
                apply_theme(theme->theme);
            return true;
        }
        if (const auto* const basis { message.get<settings_basis_intent>() }; basis != nullptr)
        {
            if (open)
                apply_basis(basis->basis);
            return true;
        }
        if (const auto* const value { message.get<settings_switch_intent>() }; value != nullptr)
        {
            if (open)
                apply_switch(value->which, value->value);
            return true;
        }
        if (const auto* const category { message.get<settings_category_intent>() }; category != nullptr)
        {
            if (open)
            {
                state_.settings_view.category = category->category;
                state_.settings_view.scroll = std::clamp(category->top, 0.0f, std::max(0.0f, category->maximum));
                state_.settings_view.reveal.reset();
            }
            return true;
        }
        if (const auto* const scroll { message.get<settings_scroll_intent>() }; scroll != nullptr)
        {
            if (open == false)
                return true;
            const float maximum { std::max(0.0f, scroll->maximum) };
            // 절로 흘려 연 뒤 처음 흘렸다. 화면이 그린 자리(그 절의 머리)에서 이어 흘린다.
            if (const std::optional<settings_category> reveal { state_.settings_view.reveal }; reveal.has_value())
            {
                state_.settings_view.scroll = std::clamp(scroll->tops[static_cast<std::size_t>(*reveal)], 0.0f, maximum);
                state_.settings_view.reveal.reset();
            }
            const float next { std::clamp(scroll->absolute ? scroll->value : state_.settings_view.scroll + scroll->value, 0.0f, maximum) };
            state_.settings_view.scroll = next;
            // 손으로 흘렸다. 맨 위에 걸친 절의 범주를 켠다(머리가 1px 안쪽이면 그 절이다).
            std::size_t index { 0 };
            for (std::size_t candidate = 0; candidate < settings_category_count; ++candidate)
            {
                if (scroll->tops[candidate] <= next + 1.0f)
                    index = candidate;
            }
            state_.settings_view.category = static_cast<settings_category>(index);
            return true;
        }
        if (message.get<settings_clear_recents_intent>() != nullptr)
        {
            if (open)
                clear_recents();
            return true;
        }
        if (message.get<settings_open_location_intent>() != nullptr)
        {
            if (shared)
                open_settings_location();
            return true;
        }
        if (message.get<settings_copy_path_intent>() != nullptr)
        {
            if (shared == false || state_.settings_path.empty())
                return true;
            if (options_.shell.copy(state_.settings_path))
                push_toast(tr(u8"driver.copied"), luil::ui_severity::success);
            else
                push_toast(tr(u8"driver.copy_failed"), luil::ui_severity::error);
            return true;
        }
        if (message.get<settings_open_logs_intent>() != nullptr)
        {
            if (shared)
                open_log_folder();
            return true;
        }
        if (message.get<settings_manage_rules_intent>() != nullptr)
        {
            // 설정을 닫고 연다(한 번에 모달 하나). open_rules가 설정을 내린다.
            if (open)
                open_rules(last_rules_tab_, {});
            return true;
        }
        if (message.get<settings_retry_save_intent>() != nullptr)
        {
            if (open)
                persist();
            return true;
        }
        return false;
    }

    void cleaner_driver::apply_theme(const theme_choice theme)
    {
        // 고르면 명령줄 --theme도 풀린다. 사용자가 지금 고른 것이 이긴다(보기 ▸ 테마와 같다).
        const bool same { state_.theme_override.has_value() == false && state_.settings.theme == theme };
        state_.theme_override.reset();
        if (same)
            return;
        state_.settings.theme = theme;
        persist();
    }

    void cleaner_driver::apply_basis(const size_basis basis)
    {
        if (state_.settings.basis == basis)
            return;
        state_.settings.basis = basis;
        persist();
        treemap_.clear();
        rebuild_rows();
    }

    void cleaner_driver::apply_switch(const settings_switch which, const bool value)
    {
        saved_settings& settings { state_.settings };
        switch (which)
        {
        case settings_switch::rescan_after_delete:
            if (settings.rescan_after_delete == value)
                return;
            settings.rescan_after_delete = value;
            persist();
            return;
        case settings_switch::hide_protected_rows:
            if (settings.hide_protected_rows == value)
                return;
            settings.hide_protected_rows = value;
            persist();
            refresh_visible_rows();
            return;
        case settings_switch::check_medium_by_default:
        case settings_switch::check_redownload_by_default:
            break;
        }

        bool& target { which == settings_switch::check_medium_by_default ? settings.check_medium_by_default : settings.check_redownload_by_default };
        if (target == value)
            return;
        // 바꾸기 전의 설정과 체크다. 다시 판정이 끝나면(finish_scan) 늘고 준 체크를 세어 알린다. 잇달아 바꾸면 앞 판정은 버려지므로
        // 첫 변경 전의 것 하나만 든다. 결과가 없거나 스캔 중이면 판정할 것이 없다 — 저장만 한다.
        if (state_.stage == app_stage::main && state_.result != nullptr)
        {
            if (judgment_pending_.has_value() == false)
            {
                judgment_pending_ = judgment_undo {
                    .check_medium_by_default = settings.check_medium_by_default
                    , .check_redownload_by_default = settings.check_redownload_by_default
                    , .checked = state_.checked
                    , .manual_checks = state_.manual_checks
                    , .suspects = state_.rows != nullptr ? suspect_keys(*state_.rows) : std::set<std::u8string> {}
                };
            }
            judgment_last_ = which;
        }
        target = value;
        // 앞선 되돌리기(기본 체크·규칙·묶음 체크)는 이 변경 전의 체크를 든다. 누르면 이 변경까지 지우므로 거둔다(글은 남긴다).
        // 잇달아 바꾸는 기본 체크는 judgment_pending_이 첫 변경 전 것 하나로 묶는다.
        retire_check_undos();
        persist();
        // 판정만 다시 한다. 손대지 않은 행은 새 기본 체크를 따르고, 판정이 그대로인 손 체크는 지킨다(carry_checks).
        reclassify();
    }

    void cleaner_driver::retire_check_undos()
    {
        std::set<std::uint64_t> ids {};
        for (const rules_undo& undo : state_.rule_undos)
            ids.insert(undo.toast);
        for (const check_undo& undo : state_.check_undos)
            ids.insert(undo.toast);
        for (const judgment_undo& undo : state_.judgment_undos)
            ids.insert(undo.toast);
        for (app_toast& toast : state_.toasts)
        {
            if (ids.contains(toast.id))
            {
                toast.action = toast_action::none;
                toast.action_label.clear();
            }
        }
        state_.rule_undos.clear();
        state_.check_undos.clear();
        state_.judgment_undos.clear();
        // 방금 누른 되돌리기의 판정이 늦게 와도 뒤에 한 묶음 체크를 덮지 않는다.
        restore_checks_.reset();
    }

    void cleaner_driver::detach_check_undos()
    {
        // 체크 키는 작업 영역 루트 기준 상대 경로다. "build"·"out\Debug"처럼 흔한 키가 다른 곳의 행과 겹쳐, 그곳에서 체크한 적
        // 없는 행이 체크된다. 규칙·기본 체크는 설정이라 어디서든 되돌릴 뜻이 있으므로 설정 쪽만 남긴다.
        // 건너뛴 의심 행의 [보기]도 같은 까닭으로 거둔다(다른 곳의 같은 이름 행을 고르게 된다).
        std::set<std::uint64_t> ids {};
        for (const check_undo& undo : state_.check_undos)
            ids.insert(undo.toast);
        for (const held_back_reveal& reveal : state_.held_back_reveals)
            ids.insert(reveal.toast);
        strip_toast_actions(ids);
        state_.check_undos.clear();
        state_.held_back_reveals.clear();
        for (rules_undo& undo : state_.rule_undos)
        {
            undo.keep_checks = false;
            undo.checked.clear();
            undo.manual_checks.clear();
            undo.suspects.clear();
        }
        for (judgment_undo& undo : state_.judgment_undos)
        {
            undo.keep_checks = false;
            undo.checked.clear();
            undo.manual_checks.clear();
            undo.suspects.clear();
        }
        restore_checks_.reset();
        judgment_pending_.reset();
    }

    void cleaner_driver::announce_judgment(const std::set<std::u8string>& after)
    {
        if (judgment_pending_.has_value() == false)
            return;
        judgment_undo undo { std::move(*judgment_pending_) };
        judgment_pending_.reset();
        std::size_t added { 0 };
        std::size_t removed { 0 };
        for (const std::u8string& key : after)
        {
            if (undo.checked.contains(key) == false)
                ++added;
        }
        for (const std::u8string& key : undo.checked)
        {
            if (after.contains(key) == false)
                ++removed;
        }
        // 설정이 처음 값으로 돌아왔거나 바뀐 체크가 없으면 알리지 않는다.
        const bool unchanged { undo.check_medium_by_default == state_.settings.check_medium_by_default
            && undo.check_redownload_by_default == state_.settings.check_redownload_by_default
        };
        if (unchanged || (added == 0 && removed == 0))
            return;
        const std::u8string label { judgment_last_ == settings_switch::check_medium_by_default ? tr(u8"driver.medium") : tr(u8"driver.download") };
        std::u8string text {};
        if (removed == 0)
            text = label + tr(u8"driver.checked", { { u8"n", format_count(added) } });
        else if (added == 0)
            text = label + tr(u8"driver.cleared", { { u8"n", format_count(removed) } });
        else
            text = tr(u8"driver.changed", { { u8"add", format_count(added) }, { u8"remove", format_count(removed) } });
        undo.toast = push_toast(std::move(text), luil::ui_severity::info, tr(u8"driver.undo"), toast_action::undo_judgment, toast_with_action);
        state_.judgment_undos.push_back(std::move(undo));
    }

    void cleaner_driver::undo_judgment(const std::uint64_t toast)
    {
        const auto found { std::ranges::find_if(state_.judgment_undos, [toast](const judgment_undo& undo) { return undo.toast == toast; }) };
        if (found == state_.judgment_undos.end())
            return;
        judgment_undo undo { std::move(*found) };
        state_.judgment_undos.erase(found);
        judgment_pending_.reset();
        state_.settings.check_medium_by_default = undo.check_medium_by_default;
        state_.settings.check_redownload_by_default = undo.check_redownload_by_default;
        persist();
        // 체크를 뜬 작업 영역이 아직 열려 있을 때만 체크를 되살린다. 다른 곳이면 그곳 체크는 새 기본 체크를 따른다.
        if (undo.keep_checks && state_.stage == app_stage::main && state_.result != nullptr)
        {
            restore_checks_ = rules_undo {
                .checked = std::move(undo.checked)
                , .manual_checks = std::move(undo.manual_checks)
                , .suspects = std::move(undo.suspects)
            };
        }
        reclassify();
        push_toast(tr(u8"driver.defaults_restored"), luil::ui_severity::info);
    }

    void cleaner_driver::clear_recents()
    {
        // 고정한 곳은 남긴다. 목록 지우기는 "지나간 기록"을 지우는 것이다.
        std::vector<recent_workspace> removed {};
        for (const recent_workspace& item : state_.settings.recents)
        {
            if (item.pinned == false)
                removed.push_back(item);
        }
        if (removed.empty())
            return;
        std::erase_if(state_.settings.recents, [](const recent_workspace& item) { return item.pinned == false; });
        std::erase_if(state_.missing_recents, [this](const std::u8string& path) { return find_recent(state_.settings, path) == nullptr; });
        if (find_recent(state_.settings, state_.recent_cursor) == nullptr)
            state_.recent_cursor.clear();
        state_.recent_scroll = 0.0f;
        persist();
        const std::size_t count { removed.size() };
        const std::uint64_t toast { push_toast(tr(u8"driver.recents_removed", { { u8"n", format_count(count) } }), luil::ui_severity::info, tr(u8"driver.undo"), toast_action::undo_recents_clear, toast_with_action) };
        state_.recents_undos.push_back({ .toast = toast, .removed = std::move(removed) });
    }

    void cleaner_driver::undo_recents_clear(const std::uint64_t toast)
    {
        const auto found { std::ranges::find_if(state_.recents_undos, [toast](const recents_undo& undo) { return undo.toast == toast; }) };
        if (found == state_.recents_undos.end())
            return;
        recents_undo undo { std::move(*found) };
        state_.recents_undos.erase(found);
        // 목록을 통째로 덮지 않는다. 비운 뒤에 연 곳은 그대로 두고 뺀 것만 연 때 순서대로 다시 넣는다(touch_recent가 정렬한다).
        std::size_t restored { 0 };
        for (const recent_workspace& item : undo.removed)
        {
            if (find_recent(state_.settings, item.path) != nullptr)
                continue;
            touch_recent(state_.settings, item);
            ++restored;
        }
        if (restored == 0)
            return;
        persist();
        if (state_.stage == app_stage::welcome)
            enter_welcome();
        push_toast(tr(u8"driver.recents_restored", { { u8"n", format_count(restored) } }), luil::ui_severity::info);
    }

    void cleaner_driver::apply_settings_trouble(const settings_load_result& loaded)
    {
        // 부르는 쪽은 읽은 설정을 이미 state_.settings로 옮겼다(시작, [다시 읽기] 성공). 표시는 그쪽에서 읽고 그쪽에 쓴다.
        state_.settings_issue = trouble_of(loaded);
        settings_bad_path_.clear();
        if (state_.settings_issue == settings_trouble::damaged_moved)
        {
            settings_bad_path_ = loaded.moved_to;
            // 경고를 닫기 전까지 다음 실행도 처음 체크를 끄도록 옮긴 파일 이름을 표시로 둔다. persist는 게으르다 — 이 실행이
            // 아무것도 저장하지 않고 끝나거나 죽으면 설정 파일이 아예 없어 다음 실행이 처음 실행처럼 시작했다. 그래서 바로 쓴다(아래).
            state_.settings.unreviewed_bad_file = to_utf8(std::filesystem::path { settings_bad_path_ }.filename().native());
        }
        else if (state_.settings_issue == settings_trouble::none && options_.settings_path.empty() == false)
        {
            if (loaded.found)
            {
                // 잘 읽었는데 앞 실행이 남긴 표시가 있다. 표시는 저장마다 그대로 따라가고 [경고 닫기]만 지운다.
                if (state_.settings.unreviewed_bad_file.has_value())
                {
                    state_.settings_issue = settings_trouble::unreviewed;
                    settings_bad_path_ = marked_bad_path(options_.settings_path, *state_.settings.unreviewed_bad_file);
                }
            }
            else if (std::optional<std::wstring> orphan { orphan_bad_file(options_.settings_path) }; orphan.has_value())
            {
                // 설정 파일 없이 .bad만 남았다. 처음 실행이 아니다 — 앞 실행의 첫 저장이 실패했거나 사용자가 설정 파일만 지웠다.
                //  - 표시를 메모리에 둔다. 이 실행의 첫 저장이 표시 없는 설정을 쓰면 그다음 실행이 경고 없이 처음 체크를 켠다.
                //  - 시작할 때 파일을 쓰지는 않는다. 이 조건(.bad만 있음)이 디스크에 그대로 남아 다음 실행도 같은 결론을 내리고,
                //    방금 지운(또는 쓰지 못한) 파일을 묻지도 않고 다시 만들지 않는다.
                state_.settings_issue = settings_trouble::unreviewed;
                settings_bad_path_ = std::move(*orphan);
                state_.settings.unreviewed_bad_file = settings_bad_path_.empty() ? std::u8string {} : to_utf8(std::filesystem::path { settings_bad_path_ }.filename().native());
            }
        }
        state_.settings_bad_name = settings_bad_path_.empty() ? std::u8string {} : to_utf8(std::filesystem::path { settings_bad_path_ }.filename().wstring());
        // 읽지 못했거나 깨진 파일을 옮기지 못했으면 원본이 그 자리에 있다. 첫 저장(작업 영역 열기의 최근 목록 등)이 기본값으로
        // 덮으면 사용자 예외 폴더·산출물 조건이 디스크에서 사라진다 — 다음 실행에서 예외가 지키던 곳이 처음 체크된다.
        settings_write_blocked_ = settings_save_blocked(state_.settings_issue);
        if (state_.settings_issue == settings_trouble::damaged_moved)
            persist();
    }

    cleaner_driver::settings_busy cleaner_driver::settings_busy_reason() const
    {
        // 다시 읽기와 경고 닫기는 둘 다 다시 판정한다. 진행 중인 스캔·판정·삭제의 결과와 섞이지 않게 끝난 뒤에만 받는다.
        if (state_.stage == app_stage::scanning)
            return settings_busy::scanning;
        // 멈춘 스캔이 끝나기를 기다리는 동안(cancelled_generation_)도 판정하는 동안이다. 지금 다시 판정하면 scan_controller가 느린
        // IO에 묶인 그 스캔 스레드를 join해 화면이 멈춘다. 그 스캔의 끝 결과가 오면 풀린다.
        if (scan_generation_ != 0 || cancelled_generation_ != 0)
            return settings_busy::judging;
        if (state_.modal == modal_kind::deleting || delete_generation_ != 0)
            return settings_busy::deleting;
        return settings_busy::none;
    }

    std::u8string cleaner_driver::settings_reload_block() const
    {
        switch (settings_busy_reason())
        {
        case settings_busy::scanning:
            return tr(u8"driver.reload_scan");
        case settings_busy::judging:
            return tr(u8"driver.reload_judge");
        case settings_busy::deleting:
            return tr(u8"driver.reload_recycle");
        case settings_busy::none:
            break;
        }
        return {};
    }

    std::u8string cleaner_driver::settings_close_block() const
    {
        switch (settings_busy_reason())
        {
        case settings_busy::scanning:
            return std::u8string { settings_close_scanning_text() };
        case settings_busy::judging:
            return std::u8string { settings_close_judging_text() };
        case settings_busy::deleting:
            return std::u8string { settings_close_deleting_text() };
        case settings_busy::none:
            break;
        }
        return {};
    }

    void cleaner_driver::request_settings_warning_close()
    {
        if (state_.settings_issue != settings_trouble::damaged_moved && state_.settings_issue != settings_trouble::unreviewed)
            return;
        if (state_.modal != modal_kind::none)
            return;
        // X는 꺼져 있어도 낡은 frame·UIA Invoke로 올 수 있다. 까닭을 말하고 받지 않는다([다시 읽기]와 같은 꼴).
        if (const std::u8string blocked { settings_close_block() }; blocked.empty() == false)
        {
            push_toast(blocked, luil::ui_severity::info);
            return;
        }
        state_.menu.reset();
        state_.menu_bar = {};
        state_.menu_bar_submenu.clear();
        state_.palette_open = false;
        state_.modal = modal_kind::settings_warning_close;
    }

    void cleaner_driver::close_settings_warning()
    {
        if (state_.settings_issue != settings_trouble::damaged_moved && state_.settings_issue != settings_trouble::unreviewed)
            return;
        // 확인 창이 떠 있는 사이 스캔·판정이 시작됐을 수 있다. 다시 본다.
        if (const std::u8string blocked { settings_close_block() }; blocked.empty() == false)
        {
            push_toast(blocked, luil::ui_severity::info);
            return;
        }
        // 표시를 지운 설정을 먼저 쓴다(commit_rules와 같은 꼴). 쓰지 못하면 아무것도 바꾸지 않는다 — 막대가 걷혔는데 디스크에 표시가
        // 남으면 다음 실행에서 막대가 되살아나 실행 사이에 화면이 어긋난다. 일반 저장 실패 알림([재시도])은 띄우지 않는다: 재시도는
        // 표시를 지우지 않은 설정을 쓰므로 같은 말이 두 번 서고 뜻도 다르다.
        saved_settings next { state_.settings };
        next.unreviewed_bad_file.reset();
        if (options_.settings_path.empty() == false)
        {
            if (settings_file_.save(options_.settings_path, next) == false)
            {
                push_toast(std::u8string { settings_warning_close_failed_text() }, luil::ui_severity::warning, {}, toast_action::none, toast_long);
                return;
            }
            if (state_.settings_save_error.empty() == false)
                std::erase_if(state_.toasts, [](const app_toast& toast) { return toast.action == toast_action::retry_save; });
            state_.settings_save_error.clear();
        }
        // reload_settings와 같은 차례다. 앞선 되돌리기는 처음 체크를 끈 판정의 체크를 들어, 누르면 새 판정의 처음 체크를 덮는다.
        retire_check_undos();
        judgment_pending_.reset();
        state_.settings = std::move(next);
        startup_settings_.unreviewed_bad_file.reset();
        state_.settings_issue = settings_trouble::none;
        settings_bad_path_.clear();
        state_.settings_bad_name.clear();
        settings_write_blocked_ = false;
        // 처음 체크를 켠 옵션으로 다시 판정한다(주 화면에 결과가 있을 때). 다시 판정하지 않으면 판정 게이트가 판정이 낡았다고 막는다.
        reclassify();
        push_toast(std::u8string { settings_warning_closed_toast_text() }, luil::ui_severity::success);
        // 막대가 걷혀 X에 돌아갈 초점이 사라진다. 시작 화면이면 [작업 영역 열기…], 주 화면이면 표로 간다(시안 SettingsCarryClose).
        // 확인 창이 닫히며 settle_dialog_focus가 이 차례로 초점을 청한다.
        if (state_.stage == app_stage::welcome)
        {
            state_.dialog_return = { { kind_button, u8"welcome-open" }, { kind_button, u8"tool-settings" } };
        }
        else
        {
            state_.dialog_return = {
                { luil::ui_element_kind::virtual_list, u8"artifacts" }
                , { kind_search_input, std::u8string { search_input_owner } }
                , { kind_treemap, u8"treemap" }
                , { kind_button, u8"tool-settings" }
            };
        }
    }

    void cleaner_driver::reload_settings(const bool confirmed)
    {
        if (state_.settings_issue != settings_trouble::unreadable || options_.settings_path.empty() || state_.modal != modal_kind::none)
            return;
        // 단추는 꺼져 있어도 낡은 frame·UIA Invoke로 올 수 있다. 까닭을 말하고 받지 않는다.
        if (const std::u8string blocked { settings_reload_block() }; blocked.empty() == false)
        {
            push_toast(blocked, luil::ui_severity::info);
            return;
        }
        // 이번 실행에서 바꾼 규칙(기본값에서 시작한 사본)은 파일의 규칙으로 덮인다. 말없이 버리지 않고 먼저 묻는다.
        if (confirmed == false)
        {
            if (const std::size_t changes { count_rule_changes(startup_settings_.user_rules, state_.settings.user_rules) }; changes > 0)
            {
                state_.menu.reset();
                state_.menu_bar = {};
                state_.menu_bar_submenu.clear();
                state_.palette_open = false;
                state_.settings_reload_changes = changes;
                state_.modal = modal_kind::settings_reload;
                return;
            }
        }

        // 논리 스레드에서 바로 읽는다(시작할 때와 같은 길). 잠긴 파일은 기다리지 않고 바로 실패하므로 늦게 오는 결과가 없다.
        // 다시 판정은 scan_generation_이 늦게 온 판정을 버린다.
        settings_load_result loaded { settings_file_.load(options_.settings_path) };
        if (loaded.found == false)
        {
            push_toast(tr(u8"driver.no_settings"), luil::ui_severity::warning, {}, toast_action::none, toast_long);
            return;
        }
        if (loaded.ok == false)
        {
            // 아직 잠겨 있으면 그대로다. 그 사이 깨졌으면 까닭만 바뀐다(옮겼으면 [설정 폴더 열기], 못 옮겼으면 저장하지 않음).
            apply_settings_trouble(loaded);
            std::u8string text { tr(u8"driver.unreadable_settings") };
            if (state_.settings_issue == settings_trouble::damaged_moved)
                text = tr(u8"driver.backup", { { u8"path", state_.settings_bad_name } });
            else if (state_.settings_issue == settings_trouble::damaged_kept)
                text = tr(u8"driver.damaged");
            push_toast(std::move(text), luil::ui_severity::warning, {}, toast_action::none, toast_long);
            return;
        }

        // 읽었다. 파일을 바탕으로 받아들인다 — 이번 실행의 규칙·설정은 기본값에서 시작한 임시 사본이었다. 이번 실행에서 바꾼
        // 화면 설정(테마·패널 폭·표 열 등)만 이번 실행 값으로 남긴다(merge_reloaded_settings). 앞선 되돌리기는 그 사본의
        // 규칙·체크를 들어 누르면 파일의 규칙을 덮으므로 거둔다.
        retire_check_undos();
        judgment_pending_.reset();
        state_.settings = merge_reloaded_settings(std::move(loaded.settings), startup_settings_, state_.settings);
        state_.settings.panel_width = std::clamp(state_.settings.panel_width, minimum_panel_width, maximum_panel_width);
        apply_settings_trouble(loaded);
        startup_settings_ = state_.settings;
        // 이번 실행에 연 곳은 저장하지 않았다. 최근 목록에 다시 적고 이제 저장한다.
        record_recent();
        if (state_.stage == app_stage::welcome)
            enter_welcome();
        // 사용자 규칙과 처음 체크를 켠 옵션으로 다시 판정한다(verdict_policy). 손으로 고른 체크는 판정이 그대로인 행만 남고,
        // 새 예외가 지키는 곳은 후보에서 빠지거나 체크할 수 없어 체크가 빠진다. 나머지는 판정의 처음 체크를 따른다.
        reclassify();
        // 읽은 파일에 깨진 설정을 옮긴 표시가 있으면 unreviewed다. 규칙·예외는 되살렸지만 처음 체크는 아직 꺼 두므로 성공이라
        // 말하지 않는다(T7).
        if (state_.settings_issue == settings_trouble::unreviewed)
            push_toast(std::u8string { settings_reloaded_unreviewed_toast_text() }, luil::ui_severity::info);
        else
            push_toast(std::u8string { settings_reloaded_toast_text() }, luil::ui_severity::success);
        // 막대가 걷히면서 그 [다시 읽기]에 있던 초점이 사라진다(luil은 사라진 요소의 초점을 거두기만 한다). 묻는 상자를 거친 길과
        // 같은 차례로 초점을 청한다(dialog_defaults): 막대 단추 → 크기 지도 → 표 → 설정 단추(시작 화면). 막대가 걷혔으면 맨 앞이
        // 없어 크기 지도부터 본다. 묻는 상자를 거쳤으면 닫을 때 settle_dialog_focus가 한다.
        // 읽은 파일에 표시가 있으면(unreviewed) 막대는 걷히지 않고 같은 자리의 info_bar_action이 [설정 폴더 열기]로 바뀐다.
        // 그 차례의 맨 앞이 그 단추라 초점은 그 단추에 선다.
        if (confirmed == false)
        {
            state_.dialog_return = make_dialog_return({}, {}, modal_kind::settings_reload);
            state_.focus_target = u8"dialog-return";
            ++state_.focus_revision;
        }
    }

    void cleaner_driver::reveal_settings_trouble()
    {
        // 옮긴 .bad가 있으면 그 파일을, 없으면(옮기지 못했다) 그 자리의 원본을 탐색기에서 고른다. 둘 다 없으면 폴더를 연다.
        // unreviewed인데 .bad 이름을 모르면 설정 파일을 고르지 않고 폴더를 연다(막대 툴팁 "설정 폴더를 엽니다").
        std::error_code error {};
        if (state_.settings_issue == settings_trouble::unreviewed && settings_bad_path_.empty())
        {
            const std::filesystem::path folder { std::filesystem::path { options_.settings_path }.parent_path() };
            if (folder_exists(folder.native()) == false)
            {
                push_toast(tr(u8"driver.no_settings_dir"), luil::ui_severity::warning);
                return;
            }
            if (options_.shell.open_folder(to_utf8(folder.native())) == false)
                push_toast(tr(u8"driver.explorer_failed"), luil::ui_severity::error);
            return;
        }
        const std::filesystem::path bad { settings_bad_path_ };
        const std::filesystem::path file { settings_bad_path_.empty() == false && std::filesystem::is_regular_file(bad, error) ? bad : std::filesystem::path { options_.settings_path } };
        if (std::filesystem::is_regular_file(file, error))
        {
            if (options_.shell.reveal(to_utf8(file.native())) == false)
                push_toast(tr(u8"driver.explorer_failed"), luil::ui_severity::error);
            return;
        }
        if (folder_exists(file.parent_path().native()))
        {
            if (options_.shell.open_folder(to_utf8(file.parent_path().native())) == false)
                push_toast(tr(u8"driver.explorer_failed"), luil::ui_severity::error);
            return;
        }
        push_toast(tr(u8"driver.no_settings_dir"), luil::ui_severity::warning);
    }

    void cleaner_driver::open_settings_location()
    {
        if (state_.settings_path.empty())
            return;
        const std::filesystem::path file { options_.settings_path };
        std::error_code error {};
        // 파일이 있으면 탐색기에서 그 파일을 고른 채로 연다. 아직 저장한 적이 없으면 폴더만 연다.
        if (std::filesystem::is_regular_file(file, error))
        {
            if (options_.shell.reveal(state_.settings_path) == false)
                push_toast(tr(u8"driver.explorer_failed"), luil::ui_severity::error);
            return;
        }
        if (folder_exists(file.parent_path().native()))
        {
            if (options_.shell.open_folder(to_utf8(file.parent_path().native())) == false)
                push_toast(tr(u8"driver.explorer_failed"), luil::ui_severity::error);
            return;
        }
        push_toast(tr(u8"driver.no_file"), luil::ui_severity::info);
    }

    void cleaner_driver::restart_elevated()
    {
        if (settings_busy_reason() != settings_busy::none || closed_.load())
            return;
        if (settings_write_blocked_ && count_rule_changes(startup_settings_.user_rules, state_.settings.user_rules) != 0)
        {
            push_toast(tr(u8"driver.unsaved"), luil::ui_severity::warning);
            return;
        }
        state_.menu_bar = {};
        state_.menu_bar_submenu.clear();
        state_.palette_open = false;

        // 현재 열어 둔 경로와 방식만 넘긴다. 새 창은 자체 계정의 설정을 읽고 처음부터 스캔한다.
        // 이전 체크, 삭제 계획이나 확인 상태, 쓰기 대상이 되는 설정 경로는 넘기지 않는다.
        std::vector<std::u8string> arguments {};
        if (state_.active_cleanup)
        {
            arguments.push_back(to_utf8(state_.active_cleanup->path));
            arguments.emplace_back(u8"--quick-cleanup");
        }
        else if (state_.workspace_path.empty() == false)
        {
            arguments.push_back(state_.workspace_path);
            if (state_.mode == open_mode::folder_of_workspaces)
                arguments.emplace_back(u8"--folder");
        }
        if (state_.theme_override.has_value())
        {
            const theme_choice theme { *state_.theme_override };
            arguments.emplace_back(theme == theme_choice::dark ? u8"--theme=dark" : (theme == theme_choice::light ? u8"--theme=light" : u8"--theme=system"));
        }
        std::u8string parameters { to_utf8(elevation_parameters(arguments)) };
        if ((arguments.empty() == false && parameters.empty())
            || relay_.post_app_ui_command({ .command = restart_elevated_command, .argument = std::move(parameters) }) == false)
        {
            push_toast(tr(u8"driver.admin_failed"), luil::ui_severity::error);
            return;
        }
        state_.elevation_pending = true;
    }

    void cleaner_driver::run_command(const std::u8string_view id, const bool from_key)
    {
        namespace ids = command_ids;

        // Esc는 키일 때 차례가 있다: 스캔 중이면 멈추고, 아니면 분류 강조를 풀고, 아니면 검색어를 지운다.
        // 메뉴의 "스캔 중지"는 스캔만 멈춘다.
        if (id == ids::stop_scan && from_key && state_.modal == modal_kind::none && state_.stage != app_stage::scanning)
        {
            if (state_.highlight != 0)
            {
                state_.highlight = 0;
                refresh_visible_rows();
                return;
            }
            if (state_.search.text.empty() == false)
            {
                state_.search = {};
                state_.search_composition.reset();
                refresh_visible_rows();
            }
            return;
        }

        // 메뉴에서 흐린 명령은 단축키로도 하지 않는다. 단축키는 상태를 모르는 input thread에서 맞췄으므로 여기서 다시 본다.
        if (evaluate_command(state_, id).enabled == false)
            return;

        if (id == ids::cleanup_locations)
        {
            open_cleanup_locations();
            return;
        }
        if (id == ids::open)
        {
            open_folder_dialog(open_mode::workspace);
            return;
        }
        if (id == ids::open_folder)
        {
            open_folder_dialog(open_mode::folder_of_workspaces);
            return;
        }
        if (id.starts_with(ids::recent_prefix))
        {
            const std::size_t index { static_cast<std::size_t>(id.back() - u8'0') };
            if (index < state_.settings.recents.size())
                open_recent(state_.settings.recents[index].path);
            return;
        }
        if (id == ids::recent_clear)
        {
            // 설정의 "최근 목록 비우기"와 같은 길이다(알림의 [되돌리기]까지).
            clear_recents();
            return;
        }
        if (id == ids::rescan)
        {
            if (workspace_locked())
                return;
            if (state_.stage == app_stage::main)
            {
                carry_ = check_carry::keep_keys;
                carried_checked_ = state_.checked;
                carried_manual_ = state_.manual_checks;
            }
            begin_scan();
            announce_scan_ = true;
            return;
        }
        if (id == ids::stop_scan)
        {
            cancel_scan();
            return;
        }
        if (id == ids::recycle)
        {
            request_delete();
            return;
        }
        if (id == ids::reveal_root)
        {
            if (options_.shell.open_folder(state_.workspace_path) == false)
                push_toast(tr(u8"driver.explorer_failed"), luil::ui_severity::error);
            return;
        }
        if (id == ids::close_workspace)
        {
            close_workspace();
            return;
        }
        if (id == ids::mark_artifact || id == ids::mark_same_name || id == ids::mark_exclusion)
        {
            // 켜졌는지는 위에서 evaluate_command(= assess_quick_rules)로 봤다. 메뉴·우클릭·상세 카드·단축키가 모두 이 길이다.
            const quick_rule_kind kind { id == ids::mark_exclusion ? quick_rule_kind::exclusion : quick_rule_kind::artifact };
            open_quick_rule(kind, id == ids::mark_same_name ? quick_rule_choice::same_name : quick_rule_choice::this_folder);
            return;
        }
        if (id == ids::manage_rules)
        {
            open_rules(last_rules_tab_, {});
            return;
        }
        if (id == ids::builtin_manage)
        {
            open_rules(rules_tab::builtin, {});
            return;
        }
        if (id == ids::add_rule)
        {
            open_rules(rules_tab::conditions, {});
            add_rules_item(rules_tab::conditions);
            return;
        }
        if (id == ids::add_exclusion)
        {
            add_exclusion_by_folder();
            return;
        }
        if (id == ids::settings)
        {
            open_settings(std::nullopt);
            return;
        }
        if (id == ids::shortcuts || id == ids::judgment || id == ids::about)
        {
            // 메뉴·단축키·명령 찾기로 열었다. 그 앞에 초점이 어디 있었는지 driver는 모른다(초점은 luil이 든다).
            const help_tab tab { id == ids::shortcuts ? help_tab::shortcuts : (id == ids::judgment ? help_tab::judgment : help_tab::about) };
            open_help(tab, {});
            return;
        }
        if (id == ids::restart_elevated)
        {
            restart_elevated();
            return;
        }
        if (id == ids::exit)
        {
            static_cast<void>(relay_.post_ui_command(luil::ui_command::window_close));
            return;
        }
        if (id == ids::check_selected)
        {
            // 여러 행이면 고른 행 모두에 같은 값이다. 아직 체크할 수 있는 행이 남았으면 체크, 다 체크돼 있으면 해제다.
            if (multi_selected(state_))
                check_selection((state_.selection_summary.open == 0 && state_.selection_summary.checked > 0) == false);
            else if (const std::optional<std::u8string> group { selected_group(state_) }; group.has_value())
                check_group(*group);
            else
                toggle_target_check(state_.selected);
            return;
        }
        if (id == ids::check_selection || id == ids::uncheck_selection)
        {
            check_selection(id == ids::check_selection);
            return;
        }
        if (id == ids::select_all)
        {
            if (table_ready() == false)
                return;
            // 묶음 행은 산출물이 아니라 고르지 않는다(묶음 체크 상자가 그 몫이다).
            luil::item_selection all { luil::selection_select_all(state_.table_selection, *state_.row_items) };
            std::erase_if(all.keys, [](const std::u8string& key) { return is_folder_row(key) || group_of_row_key(key).has_value(); });
            if (all.keys.empty() == false && (all.cursor.empty() || luil::selection_contains(all, all.cursor) == false))
                all.cursor = all.keys.front();
            if (all.anchor.empty())
                all.anchor = all.cursor;
            set_table_selection(std::move(all));
            return;
        }
        if (id == ids::check_all || id == ids::invert_checks)
        {
            // 보이는 행에만 하고, 수동 파일 의심 행은 새로 체크하지 않는다(apply_bulk_check).
            commit_bulk_check(apply_bulk_check(state_, id == ids::check_all ? bulk_check_kind::check_all : bulk_check_kind::invert));
            return;
        }
        if (id == ids::uncheck_all)
        {
            // 해제는 숨은 행까지 한다. 덜 지우는 쪽이라 보지 못해도 안전하다.
            const std::set<std::u8string> before { state_.checked };
            const std::set<std::u8string> before_manual { state_.manual_checks };
            const std::vector<std::u8string> touched { state_.checked.begin(), state_.checked.end() };
            set_checks({}, touched);
            notify_bulk_check(before, before_manual);
            return;
        }
        if (id.starts_with(ids::check_class_prefix))
        {
            const command_status status { evaluate_command(state_, id) };
            const std::optional<display_class> kind { command_class(id) };
            if (kind.has_value() == false)
                return;
            // 모두 체크돼 있으면 해제하고, 아니면 모두 체크한다(메뉴의 체크 표시와 같은 뜻 — class_fully_checked).
            // 다른 묶음 체크와 같은 길(commit_bulk_check)로 적는다 — 의심 행 건너뜀 알림과 [되돌리기]가 한곳에서 선다.
            commit_bulk_check(apply_bulk_check(state_, bulk_check_kind::check_class, kind, status.checked));
            return;
        }
        if (id == ids::reset_checks)
        {
            const std::set<std::u8string> before { state_.checked };
            const std::set<std::u8string> before_manual { state_.manual_checks };
            state_.checked = default_checked_keys(*state_.rows, *state_.classes);
            state_.manual_checks.clear();
            refresh_totals();
            notify_bulk_check(before, before_manual);
            return;
        }
        if (id == ids::copy_path)
        {
            copy_selected_path();
            return;
        }
        if (id == ids::reveal)
        {
            reveal_selected();
            return;
        }
        if (id == ids::find)
        {
            // 패널이 접혀 있으면 검색 칸이 없다. 펴고 초점을 보낸다.
            if (state_.settings.panel_visible == false)
            {
                state_.settings.panel_visible = true;
                persist();
            }
            state_.focus_target = u8"search";
            ++state_.focus_revision;
            return;
        }
        if (id == ids::zoom)
        {
            zoom_into(state_.selected);
            return;
        }
        if (id == ids::back || id == ids::forward)
        {
            std::vector<std::u8string>& from { id == ids::back ? state_.zoom_back : state_.zoom_forward };
            std::vector<std::u8string>& to { id == ids::back ? state_.zoom_forward : state_.zoom_back };
            // 다시 스캔·판정 뒤 사라진 자리는 건너뛴다.
            while (from.empty() == false)
            {
                std::u8string target { std::move(from.back()) };
                from.pop_back();
                if (node_exists(*state_.result, target) == false || target == state_.zoom)
                    continue;
                to.push_back(state_.zoom);
                state_.zoom = std::move(target);
                state_.tooltip_tile.clear();
                return;
            }
            return;
        }
        if (id == ids::up)
        {
            set_zoom(parent_key(state_.zoom));
            return;
        }
        if (id == ids::home)
        {
            set_zoom({});
            return;
        }
        if (id == ids::highlight_all)
        {
            state_.highlight = 0;
            refresh_visible_rows();
            return;
        }
        if (id.starts_with(ids::highlight_prefix))
        {
            if (const std::optional<display_class> kind { command_class(id) }; kind.has_value())
            {
                state_.highlight ^= highlight_bit(*kind);
                refresh_visible_rows();
            }
            return;
        }
        // 보기 메뉴와 설정 대화상자가 같은 값을 바꾼다. 두 길이 같은 도우미를 쓴다.
        if (id == ids::candidate_tree)
        {
            state_.settings.candidate_tree = state_.settings.candidate_tree == false;
            state_.table_scroll = 0.0f;
            state_.table_scroll_x = 0.0f;
            expand_candidate_parents(state_, state_.selected);
            if (state_.rows != nullptr)
                refresh_visible_rows();
            persist();
            return;
        }
        if (id == ids::hide_protected)
        {
            apply_switch(settings_switch::hide_protected_rows, state_.settings.hide_protected_rows == false);
            return;
        }
        if (id == ids::basis_allocated || id == ids::basis_logical)
        {
            apply_basis(id == ids::basis_logical ? size_basis::logical : size_basis::allocated);
            return;
        }
        if (id == ids::theme_system || id == ids::theme_light || id == ids::theme_dark)
        {
            apply_theme(id == ids::theme_light ? theme_choice::light : (id == ids::theme_dark ? theme_choice::dark : theme_choice::system));
            return;
        }
        if (id == ids::panel)
        {
            if (state_.delete_result.has_value())
            {
                state_.delete_result->panel_visible = state_.delete_result->panel_visible == false;
                return;
            }
            state_.settings.panel_visible = state_.settings.panel_visible == false;
            persist();
            return;
        }
        if (id == ids::sidebar)
        {
            // 켜짐은 위에서 evaluate_command가 봤다(폴더 열기 화면에서만). 바뀔 때 저장해 다음 실행에 되살린다.
            state_.settings.sidebar_visible = state_.settings.sidebar_visible == false;
            state_.sidebar_sort_open = false;
            persist();
            return;
        }
        if (id.starts_with(ids::builtin_prefix))
        {
            toggle_builtin_group(id.substr(ids::builtin_prefix.size()));
            return;
        }
        if (id == ids::palette)
        {
            open_palette();
            return;
        }
        if (id == ids::open_logs)
        {
            open_log_folder();
            return;
        }
    }

    void cleaner_driver::open_folder_dialog(const open_mode mode)
    {
        dialog_mode_ = mode;
        const bool folder { mode == open_mode::folder_of_workspaces };
        state_.menu.reset();
        state_.palette_open = false;
        state_.file_dialog = luil::file_dialog_request {
            .id = ++dialog_revision_
            , .kind = luil::file_dialog_kind::folder
            , .title = folder ? tr(u8"driver.open_folder") : tr(u8"driver.open_workspace")
            , .initial_folder = state_.settings.last_browse_folder.empty() ? state_.workspace_path : state_.settings.last_browse_folder
        };
    }

    void cleaner_driver::open_recent(const std::u8string_view path)
    {
        if (state_.modal != modal_kind::none)
            return;
        const recent_workspace* const found { find_recent(state_.settings, path) };
        if (found == nullptr)
            return;
        // 열면 목록 순서가 바뀐다(touch_recent). 포인터가 무효가 되기 전에 값을 옮겨 둔다.
        const std::u8string stored { found->path };
        const open_mode mode { found->mode };
        // 시작 화면이 "찾을 수 없음"으로 보인 항목, 또는 그 뒤에 사라진 항목이다. 열지 않고 빼는 길을 단다.
        if (state_.missing_recents.contains(stored) || existing_directory(stored).has_value() == false)
        {
            state_.missing_recents.insert(stored);
            std::erase_if(state_.toasts, [&stored](const app_toast& toast) { return toast.action == toast_action::forget_recent && toast.target == stored; });
            push_toast(tr(u8"driver.missing_recent", { { u8"path", stored } }), luil::ui_severity::warning, tr(u8"driver.remove"), toast_action::forget_recent, {}, stored);
            return;
        }
        open_workspace(stored, mode);
    }

    void cleaner_driver::forget_recent_entry(const std::u8string_view path)
    {
        // 여는 것(open_recent)과 같이 대화상자가 떠 있으면 시작 화면의 목록을 고치지 않는다. 뒤 덮개 밖에서 온 UIA·낡은 frame의 누름이다.
        if (state_.modal != modal_kind::none)
            return;
        const recent_workspace* const found { find_recent(state_.settings, path) };
        if (found == nullptr)
            return;
        const std::u8string stored { found->path };
        // 키보드 커서가 빠지는 행에 있었으면 다음 행(없으면 앞 행)으로 옮긴다. Delete를 거듭 눌러 차례로 뺄 수 있게 한다.
        if (state_.recent_cursor == stored)
        {
            const auto position { std::ranges::find_if(state_.settings.recents, [&stored](const recent_workspace& item) { return item.path == stored; }) };
            state_.recent_cursor.clear();
            if (position != state_.settings.recents.end())
            {
                if (position + 1 != state_.settings.recents.end())
                    state_.recent_cursor = (position + 1)->path;
                else if (position != state_.settings.recents.begin())
                    state_.recent_cursor = (position - 1)->path;
            }
        }
        forget_recent(state_.settings, stored);
        state_.missing_recents.erase(stored);
        std::erase_if(state_.toasts, [&stored](const app_toast& toast) { return toast.action == toast_action::forget_recent && toast.target == stored; });
        persist();
    }

    void cleaner_driver::record_recent()
    {
        if (state_.active_cleanup || state_.workspace_path.empty())
            return;
        recent_workspace entry {};
        if (const recent_workspace* const found { find_recent(state_.settings, state_.workspace_path) }; found != nullptr)
        {
            // 방식이 같을 때만 지난 크기를 남긴다. 같은 폴더를 다른 방식으로 열면 수치의 뜻이 다르다.
            if (found->mode == state_.mode)
                entry = *found;
        }
        entry.path = state_.workspace_path;
        entry.mode = state_.mode;
        // 목록은 연 때(초)의 내림차순이다. 같은 초에 둘을 열어도 방금 연 것이 앞에 서도록 앞선 값보다 하나 크게 둔다.
        std::int64_t opened_at { std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() };
        for (const recent_workspace& recent : state_.settings.recents)
        {
            if (recent.path != entry.path)
                opened_at = std::max(opened_at, recent.last_opened + 1);
        }
        entry.last_opened = opened_at;
        touch_recent(state_.settings, entry);
        state_.missing_recents.erase(state_.workspace_path);
        persist();
    }

    void cleaner_driver::update_recent_sizes()
    {
        if (state_.active_cleanup)
            return;
        const recent_workspace* const found { find_recent(state_.settings, state_.workspace_path) };
        if (found == nullptr || found->mode != state_.mode || state_.classes == nullptr)
            return;
        recent_workspace entry { *found };
        entry.total_bytes = state_.totals.total_bytes;
        entry.artifact_bytes = state_.totals.artifact_bytes;
        entry.workspace_count = state_.mode == open_mode::folder_of_workspaces ? static_cast<std::uint32_t>(std::min<std::size_t>(state_.classes->workspaces.size(), 0xFFFF'FFFFu)) : 0;
        if (entry.total_bytes == found->total_bytes && entry.artifact_bytes == found->artifact_bytes && entry.workspace_count == found->workspace_count)
            return;
        // 연 때(last_opened)는 그대로다. touch_recent는 같은 경로를 합치며 순서만 다시 맞춘다.
        touch_recent(state_.settings, entry);
        persist();
    }

    void cleaner_driver::enter_welcome()
    {
        state_.active_cleanup.reset();
        state_.missing_recents.clear();
        for (const recent_workspace& recent : state_.settings.recents)
        {
            if (existing_directory(recent.path).has_value() == false)
                state_.missing_recents.insert(recent.path);
        }
        if (find_recent(state_.settings, state_.recent_cursor) == nullptr)
            state_.recent_cursor.clear();
        state_.recent_scroll = 0.0f;
    }

    void cleaner_driver::open_workspace(const std::u8string_view path, const open_mode mode, std::optional<cleanup_location> cleanup)
    {
        if (cleanup && !options_.validate_location(*cleanup))
        {
            push_toast(tr(u8"cleanup_location.unavailable"), luil::ui_severity::warning);
            return;
        }
        const std::optional<std::u8string> directory { existing_directory(path) };
        if (directory.has_value() == false)
        {
            push_toast(tr(u8"driver.missing", { { u8"path", path } }), luil::ui_severity::error);
            return;
        }
        if (*directory != state_.workspace_path || mode != state_.mode || cleanup != state_.active_cleanup)
        {
            // 다른 작업 영역이거나 같은 폴더를 다른 방식으로 연다. 앞 결과와 화면 상태를 모두 버린다.
            state_.result.reset();
            state_.classes.reset();
            state_.rows.reset();
            state_.row_index.reset();
            state_.checked_view.reset();
            state_.row_items.reset();
            state_.visible_candidates = 0;
            state_.checked.clear();
            state_.manual_checks.clear();
            state_.selected.clear();
            state_.table_selection = {};
            state_.selection_summary = {};
            state_.table_check = luil::check_state::unchecked;
            state_.table_scroll_x = 0.0f;
            state_.filter_menu_open = false;
            state_.column_menu.reset();
            state_.zoom.clear();
            state_.zoom_back.clear();
            state_.zoom_forward.clear();
            state_.highlight = 0;
            state_.search = {};
            state_.search_composition.reset();
            state_.totals = {};
            state_.notices.clear();
            state_.delete_result.reset();
            state_.menu.reset();
            state_.tooltip_tile.clear();
            state_.last_scan_time.reset();
            state_.overview.reset();
            state_.workspace_filter.clear();
            state_.outside_emphasis = false;
            state_.sidebar_scroll = 0.0f;
            state_.collapsed_groups.clear();
            state_.collapsed_folders.clear();
            state_.candidate_depth = 0;
            state_.sidebar_sort_open = false;
            // 앞 작업 영역 드라이브의 게이지다. 늦게 온 읽기도 버린다.
            state_.drive.reset();
            ++drive_generation_;
            state_.dismissed_notices.clear();
            treemap_.clear();
            clear_overview_cache();
            carry_ = check_carry::defaults;
            // 앞 작업 영역의 체크를 든 되돌리기가 이곳 행에 체크를 되살리지 않게 한다.
            detach_check_undos();
        }
        else if (state_.stage == app_stage::main)
        {
            carry_ = check_carry::keep_keys;
            carried_checked_ = state_.checked;
            carried_manual_ = state_.manual_checks;
        }
        state_.workspace_path = *directory;
        state_.active_cleanup = std::move(cleanup);
        state_.workspace_name = state_.active_cleanup ? cleanup_location_label(*state_.active_cleanup) : leaf_name(*directory);
        state_.mode = mode;
        record_recent();
        begin_scan();
    }

    void cleaner_driver::close_workspace()
    {
        scanner_.cancel();
        scan_generation_ = 0;
        cancelled_generation_ = 0;
        ++drive_generation_;
        // 닫은 곳의 체크를 든 되돌리기가 다음에 여는 곳의 행에 체크를 되살리지 않게 한다. 설정 되돌리기는 남는다.
        detach_check_undos();
        // 닫은 곳에 키보드 커서를 둔다. 시작 화면에서 Tab으로 목록에 들어오면 방금 닫은 행에 선다.
        std::u8string closed { state_.workspace_path };
        state_ = app_state {
            .is_elevated = state_.is_elevated
            , .recent_cursor = std::move(closed)
            , .settings = std::move(state_.settings)
            , .settings_path = std::move(state_.settings_path)
            , .settings_save_error = std::move(state_.settings_save_error)
            // 사용자 규칙 없이 시작한 실행은 그 실행 내내 간다. 닫았다고 풀면 다시 연 곳의 처음 체크·확인 게이트·경고 막대가
            // 사라지는데 사용자 예외는 여전히 없다(s3o 검토 A A1).
            , .settings_issue = state_.settings_issue
            , .settings_bad_name = std::move(state_.settings_bad_name)
            , .theme_override = state_.theme_override
            , .toasts = std::move(state_.toasts)
            , .toast_serial = state_.toast_serial
            , .rule_undos = std::move(state_.rule_undos)
            , .recents_undos = std::move(state_.recents_undos)
            , .judgment_undos = std::move(state_.judgment_undos)
            // 사이드바의 정렬·찾기 글은 실행하는 동안 기억한다(design.md "여러 작업 영역 메인").
            , .sidebar_order = state_.sidebar_order
            , .sidebar_search = std::move(state_.sidebar_search)
        };
        treemap_.clear();
        clear_overview_cache();
        carry_ = check_carry::defaults;
        restore_checks_.reset();
        judgment_pending_.reset();
        retired_keys_.clear();
        individual_checks_.clear();
        enter_welcome();
    }

    bool cleaner_driver::check_cleanup_location()
    {
        if (!state_.active_cleanup)
            return true;
        const cleanup_location& location { *state_.active_cleanup };
        if (same_path(to_wide(state_.workspace_path), cleanup_scan_root(location)) && options_.validate_location(location))
            return true;
        push_toast(tr(u8"cleanup_location.unavailable"), luil::ui_severity::warning);
        return false;
    }

    void cleaner_driver::begin_scan()
    {
        if (!check_cleanup_location())
        {
            close_workspace();
            return;
        }
        // 알림은 결과가 올 때 새로 짓는다. 다시 스캔을 취소하면 앞 결과의 알림이 그대로 맞다.
        // "스캔을 마쳤습니다"는 다시 스캔 명령만 켠다(begin_scan 뒤에). 그 스캔이 끝나기 전에 다른 곳을 열면 여기서 내린다.
        announce_scan_ = false;
        // 앞 스캔 끝에 청하려던 초점은 버린다. 이 스캔을 시작한 길이 필요하면 시작한 뒤 다시 적는다.
        focus_after_scan_.clear();
        // 새 스캔이다. 기본 체크를 바꾸기 전 체크와 견줄 것이 없다.
        judgment_pending_.reset();
        // 열지 못한 폴더 목록은 앞 결과의 것이다. 새 스캔이 시작되면 맞지 않으므로 닫는다(대화상자가 떠 있는 동안 명령은 꺼져
        // 있지만, 어느 길로든 스캔이 시작되면 낡은 목록을 남기지 않는다).
        close_scan_errors();
        state_.stage = app_stage::scanning;
        std::erase_if(state_.notices, [](const workspace_notice& notice) { return notice.key == u8"scan-failed"; });
        // 진행률과 함께 찾는 중 사이드바의 행·고른 행도 비운다. 다시 스캔·다른 곳 열기에서 앞 스캔의 행이 남지 않는다.
        state_.progress = {};
        // 연 폴더 자신이 작업 영역이면 판정이 작업 영역 하나로 연다. 스캐너는 그것을 첫 진행 보고(100ms)에야 알려 주므로, 시작하기 전에
        // 표지를 한 번 봐서 첫 frame부터 찾는 중 사이드바를 세우지 않는다(섰다가 사라지지 않는다).
        if (state_.mode == open_mode::folder_of_workspaces)
            state_.progress.root_workspace = folder_has_workspace_marker(to_wide(state_.workspace_path));
        state_.table_scroll = 0.0f;
        state_.sidebar_sort_open = false;
        scan_started_ = std::chrono::steady_clock::now();
        state_.menu.reset();
        state_.tooltip_tile.clear();
        pending_options_ = current_classify_options();
        // 앞서 멈춘 스캔의 늦은 끝 결과는 이 스캔과 상관없다. 늦게 와서 다시 판정을 시작하지 않게 한다.
        cancelled_generation_ = 0;
        scan_generation_ = scanner_.start(to_wide(state_.workspace_path), pending_options_);
        state_.progress.threads = scanner_.thread_count();
    }

    void cleaner_driver::cancel_scan()
    {
        if (state_.stage != app_stage::scanning)
            return;
        // 부분 결과는 보이지 않는다(spec 3.2). 이전 결과가 있으면 그리로, 없으면 시작 화면으로 돌아간다.
        // 멈춤만 청하고 기다리지 않는다. 스캔 스레드가 느린 IO에 묶여 있어도 화면이 바로 돌아온다.
        scanner_.cancel();
        const std::uint64_t cancelled { std::exchange(scan_generation_, 0) };
        carry_ = check_carry::defaults;
        focus_after_scan_.clear();
        // 찾는 중 행은 끝나지 않은 스캔의 것이다. 앞 결과로 돌아가면 그 결과의 사이드바가 앞 자리 그대로 선다.
        state_.progress = {};
        if (state_.result != nullptr)
        {
            state_.stage = app_stage::main;
            // 스캔하는 동안 규칙·예외·기본 체크가 바뀌었으면 그 다시 판정은 스캔 끝(finish_scan)에 맡겨져 있었다. 여기서 바로
            // 다시 판정하면 scan_controller가 멈춘 스캔 스레드를 join한다. 그래서 그 스레드의 끝 결과가 올 때 finish_scan이 잇게
            // 번호만 적어 둔다. 그동안은 judgment()가 휴지통으로 이동을 막고, 판정이 오면 verdict_policy가 새 판정으로 체크를
            // 맞춘다(방금 예외로 지킨 폴더의 체크가 빠진다).
            cancelled_generation_ = cancelled;
        }
        else
        {
            cancelled_generation_ = 0;
            state_.stage = app_stage::welcome;
            state_.workspace_path.clear();
            state_.workspace_name.clear();
            state_.mode = open_mode::workspace;
            enter_welcome();
        }
    }

    void cleaner_driver::reclassify()
    {
        // 스캔 중이면 그 스캔이 끝난 뒤 finish_scan이 들고 간 옵션과 지금 옵션이 다른 것을 보고 다시 판정한다.
        if (state_.stage != app_stage::main || state_.result == nullptr)
            return;
        carry_ = check_carry::verdict_policy;
        pending_options_ = current_classify_options();
        // 이 판정이 지금 옵션을 따라잡는다. 멈춘 스캔의 늦은 끝 결과가 또 다시 판정을 시작하지 않게 한다.
        cancelled_generation_ = 0;
        scan_generation_ = scanner_.reclassify(state_.result, pending_options_);
    }

    void cleaner_driver::finish_scan(const scan_finished_intent& finished)
    {
        // 앞 결과로 돌아가며 멈춘 스캔의 끝 결과다. 그 스레드는 이것을 보낸 뒤 곧 끝나므로 이제 다시 판정해도 join이 기다리지 않는다. 결과·판정·
        // 알림은 받지 않는다 — 멈춘 스캔의 부분 결과는 보이지 않고(spec 3.2), 멈추기 직전에 마친 성공 결과도 사용자가 버린 것이다.
        if (cancelled_generation_ != 0 && finished.generation == cancelled_generation_)
        {
            cancelled_generation_ = 0;
            if (judgment() == judgment_state::stale)
                reclassify();
            return;
        }
        if (finished.generation == 0 || finished.generation != scan_generation_)
            return;
        scan_generation_ = 0;
        const bool announce { std::exchange(announce_scan_, false) };
        if (finished.cancelled)
            return;
        // 스캔 동안 꺼졌던 자리(결과 카드 단추·크기 지도)로 초점을 청한다. 실패해도 앞 결과가 서면 같은 자리가 있다.
        if (std::u8string target { std::exchange(focus_after_scan_, {}) }; target.empty() == false && state_.modal == modal_kind::none)
        {
            state_.focus_target = std::move(target);
            ++state_.focus_revision;
        }

        if (finished.error.empty() == false || finished.result == nullptr || finished.classes == nullptr)
        {
            carry_ = check_carry::defaults;
            restore_checks_.reset();
            state_.progress.found.clear();
            state_.progress.pick.reset();
            state_.progress.root_workspace = false;
            if (state_.result != nullptr)
            {
                state_.stage = app_stage::main;
            }
            else
            {
                state_.stage = app_stage::welcome;
                state_.workspace_path.clear();
                state_.workspace_name.clear();
                state_.mode = open_mode::workspace;
                enter_welcome();
            }
            // 앞 결과가 남아 메인 화면에 서면 [다시 시도]를 단다(StatesV2). 시작 화면으로 돌아갔으면 막대가 보이지 않는다.
            const bool retry { state_.stage == app_stage::main };
            std::erase_if(state_.notices, [](const workspace_notice& notice) { return notice.key == u8"scan-failed"; });
            state_.notices.push_back({
                .key = u8"scan-failed"
                , .severity = luil::ui_severity::error
                , .title = tr(u8"driver.scan_failed")
                , .message = finished.error.empty() ? std::u8string { tr(u8"driver.no_results") } : finished.error
                , .action_label = retry ? std::u8string { tr(u8"driver.retry") } : std::u8string {}
                , .action = retry ? notice_action::retry_scan : notice_action::none
            });
            return;
        }

        // 폴더 열기로 연 곳 자신이 작업 영역이었다(effective_open_mode). 이 한 곳에서 열기 방식·최근 기록·알림을 맞춘다.
        // 방식을 가장 먼저 바꾼다 — 아래의 첫 행 고르기, 최근 크기 갱신, 옵션 비교가 모두 state_.mode를 본다.
        // 다시 스캔·다시 판정은 이미 바뀐 방식으로 돌므로 알림이 다시 뜨지 않는다.
        pending_options_.mode = finished.classes->mode;
        if (finished.classes->mode != state_.mode)
        {
            state_.mode = finished.classes->mode;
            if (const recent_workspace* const found { find_recent(state_.settings, state_.workspace_path) }; found != nullptr && found->mode != state_.mode)
            {
                // 열 때 폴더 열기로 적어 둔 항목이다. 다음에 최근 목록에서 열면 작업 영역 하나로 열도록 고친다.
                recent_workspace entry { *found };
                entry.mode = state_.mode;
                entry.workspace_count = 0;
                touch_recent(state_.settings, entry);
                persist();
            }
            push_toast(tr(u8"driver.single"), luil::ui_severity::info, {}, toast_action::none, toast_long);
        }

        const bool same_result { state_.result == finished.result };
        if (same_result == false)
        {
            retired_keys_.clear();
            // 같은 경로의 임시 파일이나 캐시도 다시 생길 수 있다. 새 스캔마다 직접 고르게 한다.
            if (state_.active_cleanup)
            {
                detach_check_undos();
                carry_ = check_carry::defaults;
            }
            // 같은 경로에 다른 규칙의 후보가 생길 수도 있다. 앞 스캔에서 직접 체크한 항목은 복원 사본에서도 뺀다.
            for (const std::u8string& key : individual_checks_)
            {
                carried_checked_.erase(key);
                carried_manual_.erase(key);
                keep_hand_check_in_undos(key, false);
            }
            individual_checks_.clear();
        }
        const auto rows { std::make_shared<const std::vector<artifact_row>>(build_artifact_rows(*finished.result, *finished.classes, state_.settings.basis, retired_keys_)) };

        if (state_.result != nullptr && state_.result->root_identity != finished.result->root_identity)
        {
            // 같은 경로에 다른 폴더가 들어왔다. 상대 경로가 같아도 앞 폴더에서 고른 항목이 아니다.
            detach_check_undos();
            state_.checked.clear();
            state_.manual_checks.clear();
            // 같은 판을 다시 판정하는 것만으로 처음 체크가 되살아나지 않게 한다.
            for (const artifact_row& row : *rows)
            {
                if (row.checkable)
                    state_.manual_checks.insert(row.key);
            }
            push_toast(tr(u8"driver.identity_changed"), luil::ui_severity::warning, {}, toast_action::none, toast_long);
        }
        else if (restore_checks_.has_value())
        {
            // 되돌리기다. 바꾸기 전의 체크를 되살린다. 이제 체크할 수 없는 행과 그 사이 수동 파일 의심이 새로 선 행은 뺀다.
            carried_checks restored { restore_checks(*rows, restore_checks_->checked, restore_checks_->manual_checks, restore_checks_->suspects, individual_checks_) };
            state_.checked = std::move(restored.checked);
            state_.manual_checks = std::move(restored.manual);
            restore_checks_.reset();
        }
        else if (carry_ == check_carry::verdict_policy && state_.rows != nullptr && state_.classes != nullptr)
        {
            carried_checks carried { carry_checks(*state_.rows, *state_.classes, state_.checked, state_.manual_checks, *rows, *finished.classes) };
            state_.checked = std::move(carried.checked);
            state_.manual_checks = std::move(carried.manual);
        }
        else if (carry_ == check_carry::keep_keys)
        {
            // 다시 스캔이면 사용자가 고른 것을 되살린다. 사라졌거나 이제 체크할 수 없는 행은 뺀다. 이번 스캔에서 수동 파일 의심이
            // 새로 선 행도 뺀다 — 체크했을 때는 없던 경고라 사용자가 보지 못한 채 휴지통으로 가면 안 된다.
            const std::set<std::u8string> suspects { state_.rows != nullptr ? suspect_keys(*state_.rows) : std::set<std::u8string> {} };
            carried_checks restored { restore_checks(*rows, carried_checked_, carried_manual_, suspects) };
            state_.checked = std::move(restored.checked);
            state_.manual_checks = std::move(restored.manual);
        }
        else
        {
            state_.checked = default_checked_keys(*rows, *finished.classes);
            state_.manual_checks.clear();
        }
        carry_ = check_carry::defaults;
        carried_checked_.clear();
        carried_manual_.clear();

        state_.result = finished.result;
        state_.classes = finished.classes;
        judged_options_ = finished.options;
        state_.rows = rows;
        // 확인 창이 떠 있는 사이 판정이 왔다. 그 계획은 옛 판정으로 지은 것이다(지금 길로는 열 수 없지만 늦은 메시지에 대비한다).
        if (state_.modal == modal_kind::confirm_delete && state_.confirm.has_value() && state_.confirm->judged != state_.classes)
            close_stale_confirm();
        if (same_result == false)
        {
            // 정리 후 자동 스캔은 취소·실패할 수 있다. 앞 결과를 재판정한 것만으로는 디스크를 다시 본 것이 아니다.
            if (state_.delete_result.has_value() && finished.result->nodes.empty() == false && finished.result->root().has(node_flag::access_denied) == false)
                state_.delete_result->rescanned = true;
            state_.fixed_drive = options_.fixed_drive(to_wide(state_.workspace_path));
            request_drive_space();
            state_.last_scan_time = std::chrono::system_clock::now();
            state_.last_scan_duration = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - scan_started_);
            // 새 스캔이 막대의 사실을 다시 정한다. 닫아 둔 막대도 다시 선다.
            state_.dismissed_notices.clear();
        }

        if (node_exists(*state_.result, state_.zoom) == false)
            state_.zoom.clear();
        // 빈 선택은 루트다. 작업 영역 하나로 연 곳은 첫 산출물 행을 고른다. 폴더 열기로 연 곳은 루트에 둔다 — 상세 카드가
        // "여러 작업 영역 · 작업 영역 N개"와 찾은 작업 영역을 먼저 보인다(첫 행은 여러 작업 영역 중 하나의 것일 뿐이다).
        if (node_exists(*state_.result, state_.selected) == false)
            state_.selected.clear();
        if (state_.selected.empty() && state_.mode == open_mode::workspace)
            state_.selected = rows->empty() ? std::u8string {} : rows->front().key;

        state_.notices = make_notices(*state_.result, *state_.classes, state_.mode, state_.fixed_drive, state_.active_cleanup);
        // 사용자가 닫은 막대는 다시 판정만으로 되살리지 않는다.
        std::erase_if(state_.notices, [this](const workspace_notice& notice) { return state_.dismissed_notices.contains(notice.key); });
        // 묶음 표·사이드바 거르기는 작업 영역 수치(overview)를 읽는다. 수치를 먼저 센다.
        refresh_totals();
        if (find_workspace(state_, state_.workspace_filter) == nullptr)
            state_.workspace_filter.clear();
        // 찾는 중 사이드바를 판정의 사이드바(크기 순)로 바꾼다. 스캔 중에 고른 행은 판정 뒤에도 남은 작업 영역일 때만 고른다
        // (예외 폴더 안의 저장소처럼 빠졌으면 그대로 둔다). 거르기·선택만 바꾸는 길이라 체크는 건드리지 않는다.
        bool picked_during_scan { false };
        {
            const std::optional<std::u8string> pick { std::exchange(state_.progress.pick, std::nullopt) };
            state_.progress.found.clear();
            state_.progress.root_workspace = false;
            state_.progress.sidebar_scroll = 0.0f;
            // 판정의 목록은 스캔 전 흘린 자리(sidebar_scroll)로 돌아간다. 다시 판정만 한 것(메인 화면)은 고른 것이 없다.
            if (state_.stage == app_stage::scanning && pick.has_value())
            {
                select_workspace(*pick);
                picked_during_scan = true;
            }
        }
        refresh_visible_rows();
        // 결과는 tick에서도 온다(handle의 뒤처리를 거치지 않는다). 사이드바로 고른 것처럼 표 선택을 그 작업 영역에 맞춘다.
        if (picked_during_scan)
            sync_table_to_selected();
        prune_held_back_reveals();
        state_.stage = app_stage::main;
        update_progress(std::chrono::steady_clock::now());
        // 시작 화면 최근 목록의 "마지막 크기"와 산출물 막대다. 다시 판정만 해도 산출물 크기가 바뀌므로 매번 맞춘다.
        update_recent_sizes();

        // 규칙·예외 관리의 "저장"·빠른 지정이 청한 다시 판정이 끝났다. 알림에 새로 잡힌 곳 수를 붙인다.
        //  - 빠른 지정의 조건은 그 조건이 판정하게 된 곳(새 후보 + 짐작 대신)을 센다.
        //  - 규칙·예외 관리의 저장은 새로 생긴 체크 가능 행을 센다.
        if (saved_rules_toast_ != 0 && pending_options_ == current_classify_options())
        {
            std::u8string text {};
            if (saved_rules_count_id_.empty() == false)
            {
                const std::size_t taken {
                    static_cast<std::size_t>(std::ranges::count_if(finished.classes->verdicts, [this](const verdict& value) { return value.rule_id == saved_rules_count_id_; }))
                };
                if (taken > 0)
                    text = tr(u8"driver.new_matches", { { u8"rule", saved_rules_text_ }, { u8"n", format_count(taken) } });
            }
            else
            {
                std::size_t fresh { 0 };
                for (const artifact_row& row : *rows)
                {
                    if (row.checkable && saved_rules_candidates_.contains(row.key) == false)
                        ++fresh;
                }
                if (fresh > 0)
                    text = tr(u8"driver.saved_matches", { { u8"n", format_count(fresh) } });
            }
            const std::uint64_t toast { saved_rules_toast_ };
            if (const auto found { std::ranges::find_if(state_.toasts, [toast](const app_toast& item) { return item.id == toast; }) }; found != state_.toasts.end() && text.empty() == false)
                found->text = std::move(text);
            saved_rules_toast_ = 0;
            saved_rules_candidates_.clear();
            saved_rules_count_id_.clear();
            saved_rules_text_.clear();
        }
        // 설정의 기본 체크를 바꿔 청한 다시 판정이 끝났다. 늘고 준 체크를 알린다(되돌리기로 되살린 것은 알리지 않는다).
        if (pending_options_ == current_classify_options())
            announce_judgment(state_.checked);
        // 대화상자가 떠 있는 사이 스캔·판정이 끝났다. 새 결과로 미리 보기를 다시 센다.
        if (state_.rules.has_value())
            schedule_rules_preview(true);
        if (state_.quick.has_value())
        {
            // 빠른 지정의 대상이 사라졌으면(다시 스캔) 만들 곳이 없다. 쓴 글이 없으면 닫는다. 쓴 글이 있으면 말없이 버리지 않고
            // 대화상자에 남겨 "자세히 편집…"으로 옮기거나 닫게 한다.
            if (node_exists(*state_.result, state_.quick->target) == false || state_.quick->target.empty())
            {
                if (quick_rule_has_typed(*state_.quick))
                {
                    state_.quick->save_error = std::u8string { quick_target_gone_text() };
                }
                else
                {
                    end_quick();
                    // 창 닫기를 묻던 중이었으면 그 물음도 함께 사라졌다. 표시가 남으면 나중의 평범한 닫기가 앱을 끈다.
                    exit_after_close_ = false;
                }
            }
            else
            {
                // 스캔 중에 저장을 눌러 기다리라고 했던 글은 대상이 남아 있으니 걷는다. 다시 누르면 저장된다.
                if (state_.quick->save_error == quick_wait_scan_text())
                    state_.quick->save_error.clear();
                schedule_rules_preview(true);
            }
        }
        // 다시 스캔(F5·다시 스캔 단추)이 끝났다. 다시 판정만 한 것은 알리지 않는다.
        if (announce && same_result == false)
        {
            const auto tenths { (state_.last_scan_duration.count() + 50) / 100 };
            std::u8string seconds { format_count(static_cast<std::uint64_t>(tenths / 10)) + u8"." + format_count(static_cast<std::uint64_t>(tenths % 10)) };
            push_toast(tr(u8"driver.complete", { { u8"time", seconds } }), luil::ui_severity::success);
        }

        // 스캔·판정하는 사이 판정 옵션이 바뀌었으면 새 옵션으로 다시 판정한다. 값으로 견준다(classify_options::operator==).
        // 휴지통으로 이동의 게이트(judgment)와 같은 비교라 둘이 어긋나지 않는다.
        if (judgment() == judgment_state::stale)
            reclassify();
    }

    classify_options cleaner_driver::current_classify_options() const
    {
        return classify_options {
            .check_medium_by_default = state_.settings.check_medium_by_default
            , .check_redownload_by_default = state_.settings.check_redownload_by_default
            , .user_rules = state_.settings.user_rules
            , .mode = state_.mode
            , .suppress_default_checks = state_.is_elevated || state_.settings_issue != settings_trouble::none
            , .cleanup = state_.active_cleanup
        };
    }

    judgment_state cleaner_driver::judgment() const
    {
        // 스캔·다시 판정이 돌고 있다. 결과가 오면 판정과 체크가 맞춰진다.
        if (scan_generation_ != 0)
            return judgment_state::running;
        // 판정이 없으면 체크도 확인 목록도 없다. 막을 것이 없다.
        if (state_.classes == nullptr)
            return judgment_state::current;
        // 메시지·프레임마다 규칙과 예외 목록 전체를 복사하지 않는다.
        if (judged_options_.mode == state_.mode
            && judged_options_.cleanup == state_.active_cleanup
            && judged_options_.check_medium_by_default == state_.settings.check_medium_by_default
            && judged_options_.check_redownload_by_default == state_.settings.check_redownload_by_default
            && judged_options_.suppress_default_checks == (state_.is_elevated || state_.settings_issue != settings_trouble::none)
            && judged_options_.user_rules == state_.settings.user_rules)
            return judgment_state::current;
        // 도는 작업 없이 판정이 지금 옵션과 다르다. 멈춘 스캔이 끝나기를 기다리는 중이면 그 끝 결과가 오는 대로 finish_scan이
        // 다시 판정하므로 "판정하는 동안"이다. 표시는 이 이름표만 바꾸고 막는 것은 그대로다(current로 가는 길은 위의 값 비교뿐).
        // 그 밖에 여기 머무는 것은 판정이 오류로 끝난 때다 — 같은 오류를 되풀이하지 않게 저절로 다시 부르지 않고, 다시 스캔(F5)을
        // 가리킨다.
        return cancelled_generation_ != 0 ? judgment_state::running : judgment_state::stale;
    }

    bool cleaner_driver::workspace_locked() const noexcept
    {
        return state_.modal != modal_kind::none || state_.stage == app_stage::scanning;
    }

    std::u8string cleaner_driver::absolute_path(const std::u8string& key) const
    {
        if (key.empty())
            return state_.workspace_path;
        std::u8string path { state_.workspace_path };
        if (path.empty() == false && path.back() != u8'\\')
            path.push_back(u8'\\');
        return path + key;
    }

    void cleaner_driver::toggle_check(const std::u8string& key)
    {
        if (state_.rows == nullptr || state_.modal != modal_kind::none)
            return;
        // 색인으로 찾는다. 행이 수만 개면 체크 하나에 선형 탐색이 끼지 않게 한다.
        const artifact_row* const row { find_row(state_, key) };
        // 보호 행은 체크 칸을 세우지 않지만 Space·메뉴는 행에서 온다. 여기서 한 번 더 거른다.
        if (row == nullptr || row->checkable == false)
            return;
        std::set<std::u8string> checked { state_.checked };
        const bool now_checked { checked.erase(row->key) == 0 };
        if (now_checked)
        {
            checked.insert(row->key);
            if (row->manual_only)
                individual_checks_.insert(row->key);
        }
        else
            individual_checks_.erase(row->key);
        set_checks(std::move(checked), { row->key });
        keep_hand_check_in_undos(row->key, now_checked);
    }

    void cleaner_driver::toggle_target_check(const std::u8string& key)
    {
        if (state_.rows == nullptr || state_.modal != modal_kind::none)
            return;
        // 후보 자신이면 한 행 체크 그대로다.
        if (find_row(state_, key) != nullptr)
        {
            toggle_check(key);
            return;
        }
        // 산출물 안쪽이면 품은 후보의 체크를 뒤집는다. 안쪽 폴더만 따로 체크하는 길은 없다.
        const artifact_row* const row { enclosing_candidate_row(state_, key) };
        if (row == nullptr || row->checkable == false)
            return;
        // 후보 전체를 직접 확인해야 하는 행은 안쪽 칸에서 새로 체크하지 않는다. 알림의 [보기]로 그 행을 보인다.
        if (row->requires_individual_check() && state_.checked.contains(row->key) == false)
        {
            notify_held_back({ row->key });
            return;
        }
        toggle_check(row->key);
    }

    void cleaner_driver::keep_hand_check_in_undos(const std::u8string& key, const bool checked)
    {
        // 앞선 되돌리기(묶음 체크·규칙·기본 체크)는 그때의 체크를 통째로 되살린다. 그 뒤 손으로 바꾼 행은 사용자가 방금 고른
        // 값이 이긴다 — 지키려고 푼 행이 [되돌리기]로 다시 체크되어 휴지통으로 가면 안 된다. 사본마다 이 행을 지금 값으로 고친다.
        //  - 푼 것이면 그 행의 안쪽·바깥 키도 사본에서 뺀다. 규칙·판정 되돌리기는 행 집합이 바뀐다 — 조건 `out`을 저장해 행이
        //    alpha\out 하나가 된 뒤 그 행을 풀고 되돌리면, 저장 전 사본의 alpha\out\Debug가 되살아나 푼 폴더 안이 지워졌다.
        //    덜 지우는 쪽이다. 체크한 것이면 그 키만 넣는다.
        const auto apply = [&key, checked](std::set<std::u8string>& snapshot, std::set<std::u8string>& manual)
        {
            if (checked)
                snapshot.insert(key);
            else
            {
                // 옮긴 행마다 사본 전체를 훑지 않는다. 조상은 구분자에서 끊고, 자손은 정렬된 범위로 찾는다.
                snapshot.erase(key);
                for (std::size_t end { key.find(u8'\\') }; end != std::u8string::npos; end = key.find(u8'\\', end + 1))
                    snapshot.erase(key.substr(0, end));
                const std::u8string prefix { key + u8"\\" };
                auto first { snapshot.lower_bound(prefix) };
                while (first != snapshot.end() && first->starts_with(prefix))
                    first = snapshot.erase(first);
            }
            manual.insert(key);
        };
        for (check_undo& undo : state_.check_undos)
            apply(undo.checked, undo.manual_checks);
        for (rules_undo& undo : state_.rule_undos)
        {
            if (undo.keep_checks)
                apply(undo.checked, undo.manual_checks);
        }
        for (judgment_undo& undo : state_.judgment_undos)
        {
            if (undo.keep_checks)
                apply(undo.checked, undo.manual_checks);
        }
        if (judgment_pending_.has_value())
            apply(judgment_pending_->checked, judgment_pending_->manual_checks);
        if (restore_checks_.has_value())
            apply(restore_checks_->checked, restore_checks_->manual_checks);
    }

    void cleaner_driver::notify_held_back(const std::vector<std::u8string>& keys)
    {
        if (keys.empty())
            return;
        // 임시 파일처럼 한 행씩 체크하는 항목이 섞여 있으면 모두 수동 파일 의심으로 안내하지 않는다.
        const bool manual_only { std::ranges::any_of(keys, [this](const std::u8string& key)
            {
                const artifact_row* const row { find_row(state_, key) };
                return row != nullptr && row->manual_only;
            })
        };

        // 같은 행들의 알림이 아직 떠 있으면 새로 쌓지 않고 그 알림의 시각만 새로 한다. 같은 안쪽 칸을 거듭 눌러 알림이 세 장을
        // 채우면 앞서 뜬 [되돌리기] 알림(규칙 저장·일괄 체크)이 밀려나 되돌리기까지 사라진다.
        for (const held_back_reveal& reveal : state_.held_back_reveals)
        {
            if (reveal.keys != keys)
                continue;
            const auto shown { std::ranges::find_if(state_.toasts, [&reveal](const app_toast& item) { return item.id == reveal.toast; }) };
            if (shown == state_.toasts.end())
                continue;
            shown->text = held_back_toast_text(keys.size(), manual_only);
            shown->shown_at = std::chrono::steady_clock::now();
            return;
        }
        const std::uint64_t toast { push_toast(held_back_toast_text(keys.size(), manual_only), luil::ui_severity::warning, tr(u8"driver.show"), toast_action::reveal_held_back, toast_long) };
        state_.held_back_reveals.push_back({ .toast = toast, .keys = keys });
    }

    void cleaner_driver::reveal_held_back(const std::uint64_t toast)
    {
        const auto found { std::ranges::find_if(state_.held_back_reveals, [toast](const held_back_reveal& reveal) { return reveal.toast == toast; }) };
        if (found == state_.held_back_reveals.end())
            return;
        // 단추를 누르면 알림이 닫히므로(run_toast_action) 기록도 여기서 끝난다. 남은 단추가 죽은 채 서지 않는다.
        const std::vector<std::u8string> keys { std::move(found->keys) };
        state_.held_back_reveals.erase(found);
        if (table_ready() == false || state_.stage != app_stage::main)
            return;
        // 다시 판정·다시 스캔한 뒤에도 직접 체크해야 하는 행만 고른다.
        std::vector<const artifact_row*> rows {};
        for (const std::u8string& key : keys)
        {
            if (const artifact_row* const row { find_row(state_, key) }; row != nullptr && row->requires_individual_check())
                rows.push_back(row);
        }
        if (rows.empty())
            return;
        // 표에서 가려진 행을 드러낸다. 분류별 체크는 강조·찾기에 가린 행도 다루므로 [보기]가 그 거르기를 푼다.
        //  - 분류 강조와 표 찾기는 보기 거르기라 풀어도 체크는 그대로다. 접은 묶음은 편다.
        //  - 사이드바에서 고른 작업 영역은 그대로 둔다. 묶음 체크는 그 작업 영역 안에서만 일한다. 다만 알림이 뜬 뒤 다른 작업
        //    영역을 골라 건너뛴 행이 하나도 그 안에 없으면, 거르기만 풀고 아무것도 고르지 못했다. 그 행들의 작업 영역으로
        //    옮긴다(여러 곳이면 "전체").
        bool refilter { false };
        if (const std::u8string shown { current_workspace(state_) }; shown.empty() == false
            && std::ranges::none_of(rows, [&shown](const artifact_row* row) { return row->workspace == shown; }))
        {
            const std::u8string& first_workspace { rows.front()->workspace };
            const bool one_workspace { std::ranges::all_of(rows, [&first_workspace](const artifact_row* row) { return row->workspace == first_workspace; }) };
            select_workspace(one_workspace ? first_workspace : std::u8string {}, false);
            refilter = true;
        }
        for (const artifact_row* row : rows)
        {
            if (highlight_shows(state_.highlight, row->kind) == false && state_.highlight != 0)
            {
                state_.highlight = 0;
                refilter = true;
            }
            if (row_matches_search(*row, search_query(state_)) == false)
            {
                state_.search = {};
                state_.search_composition.reset();
                refilter = true;
            }
            if (expand_candidate_parents(state_, row->key))
                refilter = true;
            if (state_.collapsed_groups.erase(row->workspace) > 0)
                refilter = true;
        }
        if (refilter)
            refresh_visible_rows();
        // 표는 오른쪽 패널에 있다. 접혀 있으면 편다(찾기 Ctrl+F와 같다).
        if (state_.settings.panel_visible == false)
        {
            state_.settings.panel_visible = true;
            persist();
        }

        // 표 순서대로 여럿 고르고, 커서는 표에서 처음 오는 행이다.
        std::set<std::u8string> wanted {};
        for (const artifact_row* row : rows)
            wanted.insert(row->key);
        luil::item_selection selection {};
        std::optional<std::size_t> first {};
        for (std::size_t index { 0 }; index < state_.row_items->size(); ++index)
        {
            const std::u8string& key { (*state_.row_items)[index].key };
            if (wanted.contains(key) == false)
                continue;
            if (first.has_value() == false)
                first = index;
            selection.keys.push_back(key);
        }
        if (first.has_value() == false)
            return;
        selection.anchor = selection.keys.front();
        selection.cursor = selection.keys.front();
        set_table_selection(std::move(selection));
        // 첫 행이 표 맨 위에서 한 행 아래에 서게 한다(위 한 행은 앞 맥락이다). 표의 높이는 driver가 모르므로 가장자리에 붙이지 않는다.
        const float limit { static_cast<float>(state_.row_items->size()) * table_row_height };
        state_.table_scroll = std::clamp(static_cast<float>(*first) * table_row_height - table_row_height, 0.0f, limit);
    }

    void cleaner_driver::prune_held_back_reveals()
    {
        // 다시 판정·다시 스캔 뒤 건너뛴 행이 하나도 남지 않았으면 [보기] 단추를 거둔다(글은 남는다).
        //  - 행이 남아 있어도 더는 의심 행이 아니면(손으로 쓴 파일을 치웠다) 건너뛴 까닭이 사라진 것이라 센다.
        std::set<std::uint64_t> gone {};
        for (const held_back_reveal& reveal : state_.held_back_reveals)
        {
            const bool any { state_.rows != nullptr && std::ranges::any_of(reveal.keys, [this](const std::u8string& key)
                {
                    const artifact_row* const row { find_row(state_, key) };
                    return row != nullptr && row->requires_individual_check();
                })
            };
            if (any == false)
                gone.insert(reveal.toast);
        }
        if (gone.empty())
            return;
        strip_toast_actions(gone);
        std::erase_if(state_.held_back_reveals, [&gone](const held_back_reveal& reveal) { return gone.contains(reveal.toast); });
    }

    void cleaner_driver::strip_toast_actions(const std::set<std::uint64_t>& ids)
    {
        for (app_toast& toast : state_.toasts)
        {
            if (ids.contains(toast.id))
            {
                toast.action = toast_action::none;
                toast.action_label.clear();
            }
        }
    }

    void cleaner_driver::set_checks(std::set<std::u8string> checked, const std::vector<std::u8string>& touched)
    {
        // 손으로 바꾼 행이다. 다시 판정해도 판정이 그대로면 이 체크를 지킨다.
        for (const std::u8string& key : touched)
            state_.manual_checks.insert(key);
        state_.checked = std::move(checked);
        // 같은 곳 다시 스캔이 도는 동안이면 스캔 끝에 carried_ 사본으로 체크를 되살린다(finish_scan keep_keys). 스캔이 시작된 뒤
        // 늦게 온 손 체크(F5 직전에 누른 체크 상자의 낡은 frame·UIA)가 사본에 없으면, 지키려고 푼 행이 스캔 끝에 다시 체크된다.
        // 바꾼 행만 사본에 옮긴다.
        if (carry_ == check_carry::keep_keys)
        {
            for (const std::u8string& key : touched)
            {
                if (state_.checked.contains(key))
                    carried_checked_.insert(key);
                else
                    carried_checked_.erase(key);
                carried_manual_.insert(key);
            }
        }
        refresh_totals();
    }

    void cleaner_driver::set_zoom(const std::u8string& key)
    {
        if (state_.modal != modal_kind::none || state_.result == nullptr || key == state_.zoom)
            return;
        state_.zoom_back.push_back(state_.zoom);
        if (state_.zoom_back.size() > zoom_history_limit)
            state_.zoom_back.erase(state_.zoom_back.begin());
        state_.zoom_forward.clear();
        state_.zoom = key;
        state_.tooltip_tile.clear();
    }

    void cleaner_driver::zoom_into(const std::u8string& key)
    {
        if (state_.modal != modal_kind::none || state_.result == nullptr)
            return;
        const node_index node { key.empty() ? 0 : find_node_by_relative_path(*state_.result, key) };
        if (node == no_node)
            return;
        // 파일이나 빈 폴더는 들어갈 것이 없다. 그 부모로 간다(spec 3.1 "파일이면 부모").
        const scan_node& item { state_.result->nodes[node] };
        const bool enterable { item.is_directory() && item.has(node_flag::reparse_point) == false && item.child_count > 0 };
        set_zoom(enterable ? key : parent_key(key));
    }

    void cleaner_driver::toggle_builtin_group(const std::u8string_view key)
    {
        const builtin_rule_group* const group { find_builtin_rule_group(key) };
        if (group == nullptr)
            return;
        rules_undo undo {
            .disabled_rules = state_.settings.user_rules.disabled_rules
            , .checked = state_.checked
            , .manual_checks = state_.manual_checks
            , .suspects = state_.rows != nullptr ? suspect_keys(*state_.rows) : std::set<std::u8string> {}
        };
        const bool enabled { wsc::toggle_builtin_group(state_.settings.user_rules, *group) };
        if (state_.settings.user_rules.disabled_rules == undo.disabled_rules)
            return;
        // 앞선 되돌리기는 이 변경 전의 규칙·체크를 통째로 든다. 누르면 이 변경까지 덮으므로 거둔다(B3).
        retire_check_undos();
        judgment_pending_.reset();
        persist();
        // 묶음 이름 끝이 받침 유무가 제각각이라("캐시(VS-01·03·04)") 조사를 붙이지 않는 꼴로 쓴다.
        const std::u8string text { enabled ? tr(u8"driver.enabled", { { u8"rule", group_label(*group) } }) : tr(u8"driver.disabled", { { u8"rule", group_label(*group) } }) };
        undo.toast = push_toast(text, luil::ui_severity::info, tr(u8"driver.undo"), toast_action::undo_builtin_rules, toast_with_action);
        state_.rule_undos.push_back(std::move(undo));
        reclassify();
    }

    void cleaner_driver::undo_builtin_rules(const std::uint64_t toast)
    {
        const auto found { std::ranges::find_if(state_.rule_undos, [toast](const rules_undo& undo) { return undo.toast == toast; }) };
        if (found == state_.rule_undos.end())
            return;
        rules_undo undo { std::move(*found) };
        state_.rule_undos.erase(found);
        // 규칙·예외 관리의 저장이면 규칙 전체를, 기본 규칙 켜고 끄기면 끈 목록만 되살린다.
        const bool whole { undo.rules.has_value() };
        std::u8string undone { std::move(undo.undone_text) };
        if (undone.empty())
            undone = whole ? tr(u8"driver.rules_restored") : tr(u8"driver.builtin_restored");
        if (whole)
            state_.settings.user_rules = *undo.rules;
        else
            state_.settings.user_rules.disabled_rules = undo.disabled_rules;
        persist();
        // 체크를 뜬 작업 영역이 아직 열려 있을 때만 체크를 되살린다(다른 곳이면 그곳 체크는 판정을 따른다).
        if (undo.keep_checks && state_.stage == app_stage::main && state_.result != nullptr)
            restore_checks_ = std::move(undo);
        reclassify();
        push_toast(std::move(undone), luil::ui_severity::info);
    }

    bool cleaner_driver::check_saved_protection()
    {
        // 읽지 못한 원본은 쓰지 않고 기존의 경고와 직접 확인을 거친다. 정상으로 읽은 뒤 다른 창에서
        // 추가한 예외는 이 창의 판정에 없으므로 예전 목록으로 실행하지 않는다.
        if (options_.settings_path.empty() || settings_write_blocked_)
            return true;
        std::u8string error {};
        if (settings_file_.protection_current(options_.settings_path, &error))
            return true;
        push_toast(std::move(error), luil::ui_severity::warning, {}, toast_action::none, toast_long);
        return false;
    }

    void cleaner_driver::request_delete()
    {
        if (state_.stage != app_stage::main || state_.modal != modal_kind::none || recycle_location_error(state_).empty() == false)
            return;
        if (state_.result == nullptr || state_.classes == nullptr || state_.rows == nullptr)
            return;
        // 다시 판정을 기다리는 중이거나(규칙·예외 저장, [다시 읽기], 기본 체크 바꾸기 뒤) 판정이 지금 옵션보다 낡았다(판정이 오류로
        // 끝났다). 지금 체크는 옛 판정의 것이라, 새 예외가 지킬 폴더가 그대로 확인 목록에 든다. 판정이 와서 체크가 맞춰진 뒤에
        // 받는다. 단추·명령은 꺼져 있어도 키·UIA로 올 수 있다.
        if (const judgment_state judging { judgment() }; judging != judgment_state::current)
        {
            push_toast(std::u8string { judgment_delete_text(judging) }, luil::ui_severity::info);
            return;
        }
        if (!check_cleanup_location() || !check_saved_protection())
            return;
        // 요약 막대가 센 것과 같은 길(checked_delete_plan)로 짓는다. 확인 목록과 합계는 체크한 행과 정확히 같다.
        auto plan { std::make_shared<const delete_plan>(checked_delete_plan(*state_.result, *state_.classes, *state_.rows, state_.checked)) };
        if (plan->items.empty())
            return;
        if (state_.active_cleanup)
        {
            // 확인 창의 계획도 위치 단위와 대조한다. 브라우저에서는 캐시 폴더 하나, 임시 폴더에서는 파일만 허용한다.
            const cleanup_location& location { *state_.active_cleanup };
            const bool valid { is_browser_cache(location.kind)
                ? plan->items.size() == 1 && plan->items.front().path == location.path && plan->items.front().rule_id == u8"QC-01"
                : std::ranges::all_of(plan->items, [&](const delete_item& item)
                {
                    return item.rule_id == u8"QT-01" && is_path_under(item.path, location.path)
                        && item.node < state_.result->nodes.size() && !state_.result->nodes[item.node].is_directory();
                })
            };
            if (!valid)
            {
                push_toast(tr(u8"cleanup_location.unavailable"), luil::ui_severity::warning);
                return;
            }
        }
        state_.menu.reset();
        state_.menu_bar = {};
        state_.palette_open = false;
        state_.confirm = make_confirm_view(*state_.result, *state_.classes, std::move(plan), state_.settings.basis);
        state_.confirm->judged = state_.classes;
        state_.confirm->rescan_after = state_.settings.rescan_after_delete;
        // 거르거나 접어 표에서 사라진 체크도 계획에 남는다. 나눠 옮기는 후보는 표의 한 행으로 센다.
        const std::u8string shown { current_workspace(state_) };
        std::set<std::u8string_view> others {};
        std::unordered_set<std::u8string_view> visible {};
        if (state_.settings.panel_visible && state_.delete_result.has_value() == false && state_.row_items != nullptr)
        {
            visible.reserve(state_.row_items->size());
            for (const luil::virtual_list_item& item : *state_.row_items)
                visible.insert(item.key);
        }
        for (const std::u8string& key : state_.checked)
        {
            if (visible.contains(key))
                continue;
            ++state_.confirm->hidden_count;
            const artifact_row* const row { find_row(state_, key) };
            if (shown.empty() == false && row != nullptr && row->workspace.empty() == false && row->workspace != shown)
                others.insert(row->workspace);
        }
        if (state_.confirm->hidden_count != 0)
        {
            std::u8string warning { tr(u8"driver.hidden", { { u8"n", format_count(state_.confirm->hidden_count) } }) };
            if (others.empty() == false)
                warning += tr(u8"driver.other", { { u8"n", format_count(others.size()) } });
            state_.confirm->warnings.insert(state_.confirm->warnings.begin(), std::move(warning));
        }
        // 사용자 규칙·예외 없이 시작한 실행이다. 예외로 지키던 폴더가 손·묶음 체크로 목록에 들었을 수 있다. 경고 절 맨 앞에 두고
        // 의심 행과 같은 "목록을 확인했습니다"를 켜야 실행된다(delete_confirm_view::can_confirm).
        // 앞 실행이 깨진 설정을 옮긴 뒤 경고를 닫지 않은 실행(unreviewed)은 규칙·예외를 읽었지만 .bad에만 남은 예외가 있을 수 있다.
        if (state_.settings_issue != settings_trouble::none)
        {
            state_.confirm->settings_missing = true;
            state_.confirm->warnings.insert(state_.confirm->warnings.begin()
                , state_.settings_issue == settings_trouble::unreviewed
                    ? std::u8string { settings_unreviewed_delete_text() }
                    : std::u8string { tr(u8"driver.missing_settings") }
            );
        }
        if (state_.active_cleanup)
        {
            state_.confirm->quick_cleanup = true;
            state_.confirm->warnings.insert(state_.confirm->warnings.begin(), is_browser_cache(state_.active_cleanup->kind)
                ? tr(u8"cleanup_location.cache_hint") : tr(u8"cleanup_location.temp_hint"));
        }
        if (state_.is_elevated)
        {
            state_.confirm->elevated = true;
            state_.confirm->warnings.insert(state_.confirm->warnings.begin(), tr(u8"driver.admin_check"));
        }
        state_.modal = modal_kind::confirm_delete;
    }

    void cleaner_driver::confirm_delete(const confirm_delete_intent& confirm)
    {
        if (state_.modal != modal_kind::confirm_delete || state_.confirm.has_value() == false
            || state_.confirm->plan == nullptr || confirm.plan.lock() != state_.confirm->plan)
            return;
        switch (confirm.action)
        {
        case confirm_action::cancel:
            state_.confirm.reset();
            state_.modal = modal_kind::none;
            return;
        case confirm_action::toggle_rescan:
            state_.confirm->rescan_after = state_.confirm->rescan_after == false;
            return;
        case confirm_action::toggle_acknowledged:
            if (state_.confirm->needs_acknowledge())
                state_.confirm->acknowledged = state_.confirm->acknowledged == false;
            return;
        case confirm_action::recycle:
            break;
        default:
            return;
        }
        // 단추가 꺼져 있어도 UIA Invoke·키로 요청이 바로 올 수 있다.
        if (state_.confirm->can_confirm() == false)
            return;
        // 계획을 지은 뒤 판정이 바뀌었거나 다시 판정을 기다리거나 판정이 낡았다. 그 계획은 새 규칙·예외를 모른다 — 실행하지 않고 닫는다.
        if (judgment() != judgment_state::current || state_.confirm->judged != state_.classes)
        {
            close_stale_confirm();
            return;
        }
        if (!check_cleanup_location() || !check_saved_protection())
        {
            state_.confirm.reset();
            state_.modal = modal_kind::none;
            return;
        }
        // 대화상자를 열 때 지은 계획을 그대로 실행한다. 사용자가 본 목록이 곧 지우는 목록이다.
        std::shared_ptr<const delete_plan> plan { state_.confirm->plan };
        const std::uint64_t total_bytes { state_.confirm->total_bytes };
        rescan_after_delete_ = state_.confirm->rescan_after;
        if (state_.settings.rescan_after_delete != rescan_after_delete_)
        {
            state_.settings.rescan_after_delete = rescan_after_delete_;
            persist();
        }
        state_.confirm.reset();
        state_.delete_result.reset();
        state_.deleting = delete_running_view {
            .completed = 0
            , .total = static_cast<std::uint32_t>(plan->items.size())
            , .total_bytes = total_bytes
            , .cancel_requested = false
        };
        state_.modal = modal_kind::deleting;
        delete_protection_check check_protection {};
        if (options_.settings_path.empty() == false && settings_write_blocked_ == false)
            check_protection = settings_file_.make_protection_check(options_.settings_path);
        if (state_.active_cleanup)
        {
            check_protection = [location = *state_.active_cleanup, validate = options_.validate_location, saved = std::move(check_protection)](std::u8string& error)
            {
                if (!validate(location))
                {
                    error = tr(u8"cleanup_location.unavailable");
                    return false;
                }
                return !saved || saved(error);
            };
        }
        delete_generation_ = deleter_.start(std::move(plan), state_.result, delete_log_directory(options_.settings_path)
            , state_.mode, state_.settings.user_rules, std::move(check_protection)
        );
    }

    void cleaner_driver::close_stale_confirm()
    {
        state_.confirm.reset();
        state_.modal = modal_kind::none;
        push_toast(std::u8string { stale_confirm_text() }, luil::ui_severity::warning, {}, toast_action::none, toast_long);
    }

    void cleaner_driver::finish_delete(const delete_finished_intent& finished)
    {
        if (finished.generation == 0 || finished.generation != delete_generation_)
            return;
        delete_generation_ = 0;
        state_.modal = modal_kind::none;
        state_.deleting = {};
        if (finished.log_error.empty() == false)
            push_toast(tr(u8"driver.log_error", { { u8"error", finished.log_error } }), luil::ui_severity::warning, {}, toast_action::none, toast_with_action);
        if (state_.result == nullptr || finished.report == nullptr)
            return;
        state_.delete_result = make_result_view(*state_.result, *finished.report, state_.workspace_path, state_.settings.basis);
        // 결과 카드의 첫 동작으로 초점을 옮긴다. 연 자리(휴지통으로 이동)는 옮긴 행의 체크가 풀려 대개 꺼진다. 결과 요약은 정보
        // 막대(경고 역할 — live region)가 읽는다. 다시 스캔하는 동안 단추가 꺼지면 스캔이 끝날 때 다시 청한다(아래).
        state_.focus_target = u8"result";
        ++state_.focus_revision;
        // 옮겼거나 재검증에 실패한 행은 자동 스캔과 되돌리기에서도 체크를 푼다. 같은 경로에 새로 생긴
        // 파일까지 앞선 확인으로 체크되지 않게, 손으로 체크를 푼 것처럼 기억한다.
        if (state_.rows != nullptr)
        {
            const std::vector<std::u8string> cleared { cleared_check_keys(*state_.result, *state_.rows, state_.checked, *finished.report) };
            for (const std::u8string& key : cleared)
            {
                state_.checked.erase(key);
                state_.manual_checks.insert(key);
                keep_hand_check_in_undos(key, false);
                retired_keys_.insert(key);
            }
            if (cleared.empty() == false)
                rebuild_rows();
        }
        // 휴지통으로 옮긴 뒤 드라이브 게이지를 다시 읽는다. 휴지통을 비우기 전에는 남은 공간이 거의 그대로다 —
        // 툴팁이 그 까닭을 말한다. 다시 스캔하면 끝날 때 또 읽는다(번호가 앞 결과를 버린다).
        request_drive_space();
        // 캐시 폴더 자체가 휴지통으로 옮겨지면 그 위치도 사라진다. 결과 카드를 먼저 보여 준다.
        if (state_.active_cleanup && is_browser_cache(state_.active_cleanup->kind) && !options_.validate_location(*state_.active_cleanup))
            return;
        if (rescan_after_delete_ && closed_.load() == false)
        {
            // 옮긴 항목은 다시 스캔하면 사라져 체크도 함께 빠진다. 모든 단위가 실패·취소된 행만 체크를 유지한다.
            carry_ = check_carry::keep_keys;
            carried_checked_ = state_.checked;
            carried_manual_ = state_.manual_checks;
            begin_scan();
            focus_after_scan_ = u8"result";
        }
    }

    void cleaner_driver::close_result(const bool force_rescan)
    {
        if (state_.delete_result.has_value() == false || state_.stage == app_stage::scanning || state_.modal != modal_kind::none)
            return;
        if (state_.active_cleanup && is_browser_cache(state_.active_cleanup->kind) && !options_.validate_location(*state_.active_cleanup))
        {
            close_workspace();
            open_cleanup_locations();
            return;
        }
        const bool rescanned { state_.delete_result->rescanned };
        state_.delete_result.reset();
        // 닫은 단추가 사라진다. 초점은 크기 지도로 간다 — 옮긴 뒤 무엇이 남았는지 보는 자리다. 다시 스캔하면 스캔 중에는 크기
        // 지도가 없으므로 스캔이 끝날 때 청한다.
        state_.focus_target = u8"pane-treemap";
        ++state_.focus_revision;
        // 다시 스캔하지 않고 끝냈으면 지금 화면은 옮기기 전 그대로다. 닫으면서 다시 스캔한다(spec S5 "닫기 → 재스캔").
        // "다시 스캔" 단추는 이미 다시 스캔했어도 한 번 더 한다 — 건너뛴 까닭(링크·마커 등)을 손으로 고친 뒤 누르는 단추다.
        if ((rescanned == false || force_rescan) && state_.workspace_path.empty() == false)
        {
            carry_ = check_carry::keep_keys;
            carried_checked_ = state_.checked;
            carried_manual_ = state_.manual_checks;
            begin_scan();
            focus_after_scan_ = u8"pane-treemap";
        }
    }

    void cleaner_driver::close_settings()
    {
        if (state_.modal != modal_kind::settings)
            return;
        // 바꾼 값은 이미 적용·저장했다. 닫을 것만 남았다.
        state_.modal = modal_kind::none;
        // 대화상자 안의 오류 막대로 보이던 저장 실패다. 닫으면 막대가 사라지므로 알림의 [재시도]로 넘긴다.
        if (state_.settings_save_error.empty() == false)
            push_save_failure();
    }

    void cleaner_driver::open_settings(const std::optional<settings_category> reveal)
    {
        // 한 번에 모달 하나다. 도움말에서 왔으면 닫고 연다. 그 밖의 모달 위에서는 열지 않는다(메뉴 명령은 이미 꺼져 있다).
        if (state_.modal == modal_kind::help)
            close_help();
        if (state_.modal != modal_kind::none && state_.modal != modal_kind::settings)
            return;
        state_.menu.reset();
        state_.palette_open = false;
        state_.menu_bar = {};
        state_.menu_bar_submenu.clear();
        // 열 때마다 일반에서 시작한다. 지난 흘림이 남으면 범주와 보이는 절이 어긋난다. 절로 흘려 열면 그 절의 범주를 켠다.
        state_.settings_view = {};
        if (reveal.has_value())
        {
            state_.settings_view.category = *reveal;
            state_.settings_view.reveal = reveal;
        }
        state_.modal = modal_kind::settings;
    }

    void cleaner_driver::open_help(const help_tab tab, luil::ui_element_id return_to)
    {
        // 삭제 확인·삭제 중·규칙·빠른 지정 위에서는 열지 않는다. 설정에서 왔으면(설정 ▸ 정보의 "판정 방식 보기") 설정을 닫고 연다.
        if (state_.modal == modal_kind::settings)
            close_settings();
        if (state_.modal != modal_kind::none && state_.modal != modal_kind::help)
            return;
        state_.menu.reset();
        state_.palette_open = false;
        state_.menu_bar = {};
        state_.menu_bar_submenu.clear();
        state_.filter_menu_open = false;
        state_.column_menu.reset();
        state_.path_menu.reset();
        if (state_.modal != modal_kind::help || state_.help.has_value() == false)
        {
            // 찾기 글과 흘림은 기억하지 않는다. 열 때마다 빈 칸이다.
            state_.help = help_view_state {};
            state_.help->return_to = std::move(return_to);
            state_.modal = modal_kind::help;
        }
        else if (state_.help->tab != tab)
        {
            // 떠 있으면 탭만 옮긴다. 초점이 사라질 요소에 있었을 수 있어 고른 탭에 둔다(처음 열 때는 modal_host의 focus_entry).
            state_.focus_target = u8"help-tab";
            ++state_.focus_revision;
        }
        state_.help->tab = tab;
    }

    void cleaner_driver::close_help()
    {
        if (state_.modal != modal_kind::help)
            return;
        state_.modal = modal_kind::none;
        state_.help.reset();
    }

    bool cleaner_driver::dispatch_help(const luil::app_message& message)
    {
        if (const auto* const open { message.get<open_help_intent>() }; open != nullptr)
        {
            // 링크로 왔다(시작 화면·설정 ▸ 정보·도움말 안). 설정·도움말 위에서는 그 자리에서 열거나 탭만 옮기고, 그 밖에는 메뉴 명령과
            // 같은 판단으로 켜졌을 때만 연다(메뉴 막대는 모달 아래에서 꺼진다).
            if (state_.modal == modal_kind::settings || state_.modal == modal_kind::help || evaluate_command(state_, open->tab == help_tab::judgment ? command_ids::judgment : (open->tab == help_tab::about ? command_ids::about : command_ids::shortcuts)).enabled)
                open_help(open->tab, open->return_to);
            return true;
        }
        // 아래는 대화상자 안의 조작이다. 떠 있지 않으면(늦게 온 메시지) 버린다.
        const bool shown { state_.modal == modal_kind::help && state_.help.has_value() };
        if (message.get<close_help_intent>() != nullptr)
        {
            close_help();
            return true;
        }
        if (const auto* const tab { message.get<help_tab_intent>() }; tab != nullptr)
        {
            if (shown == false)
                return true;
            state_.help->tab = tab->tab;
            if (tab->focus_search)
            {
                state_.help->tab = help_tab::shortcuts;
                state_.focus_target = u8"help-search";
                ++state_.focus_revision;
            }
            else
            {
                // 탭을 옮기면 초점이 서 있던 요소(찾기 칸·정보의 링크)가 사라질 수 있다. 고른 탭에 초점을 둔다(탭 줄의 보통 동작).
                state_.focus_target = u8"help-tab";
                ++state_.focus_revision;
            }
            if (tab->select_all)
                luil::apply_text_edit(state_.help->search, luil::text_edit_request { .target = target_help_search, .command = luil::text::text_edit_command::select_all });
            return true;
        }
        if (const auto* const scroll { message.get<help_scroll_intent>() }; scroll != nullptr)
        {
            if (shown == false)
                return true;
            float& offset { scroll->tab == help_tab::judgment ? state_.help->judgment_scroll : state_.help->keys_scroll };
            const float maximum { std::max(0.0f, scroll->maximum) };
            offset = std::clamp(scroll->absolute ? scroll->value : std::min(offset, maximum) + scroll->value, 0.0f, maximum);
            return true;
        }
        if (message.get<help_clear_search_intent>() != nullptr)
        {
            if (shown == false)
                return true;
            state_.help->search = {};
            state_.help->composition.reset();
            state_.help->keys_scroll = 0.0f;
            state_.focus_target = u8"help-search";
            ++state_.focus_revision;
            return true;
        }
        if (const auto* const link { message.get<help_link_intent>() }; link != nullptr)
        {
            if (shown == false)
                return true;
            // 다른 대화상자로 가는 링크는 도움말을 닫고 연다(한 번에 모달 하나).
            // 칸에 보이는 글(조합 중인 음절 포함)을 넘긴다.
            const std::u8string query { luil::make_text_input_view(state_.help->search, state_.help->composition, target_help_search).displayed_text() };
            close_help();
            switch (link->link)
            {
            case help_link::settings_judgment:
                open_settings(settings_category::judgment);
                break;
            case help_link::builtin_rules:
                open_rules(rules_tab::builtin, {});
                break;
            case help_link::palette:
                open_palette(query);
                break;
            }
            return true;
        }
        return false;
    }

    void cleaner_driver::push_save_failure()
    {
        // 같은 실패를 겹쳐 쌓지 않는다. 앞 알림을 새 것으로 바꾼다.
        std::erase_if(state_.toasts, [](const app_toast& toast) { return toast.action == toast_action::retry_save; });
        push_toast(tr(u8"driver.save_failed", { { u8"error", state_.settings_save_error } }), luil::ui_severity::error, tr(u8"driver.retry_save"), toast_action::retry_save, toast_long);
    }

    void cleaner_driver::open_palette(const std::u8string_view query)
    {
        // 열 때마다 빈 질의에서 시작한다 — 지난 질의가 남으면 첫 결과가 엉뚱한 명령이다. 도움말에서 넘긴 글만 채운다.
        state_.palette_open = true;
        state_.palette_query = {};
        if (query.empty() == false)
            luil::apply_text_edit(state_.palette_query, luil::text_edit_request { .target = target_palette, .command = luil::text::text_edit_command::insert, .text = std::u8string { query } });
        state_.palette_composition.reset();
        state_.menu.reset();
        state_.path_menu.reset();
        state_.menu_bar = {};
        state_.focus_target = u8"palette";
        ++state_.focus_revision;
    }

    void cleaner_driver::edit_text(const luil::text_edit_request& request)
    {
        if (request.target == target_quick_name || request.target == target_quick_pattern || request.target == target_quick_note)
        {
            edit_quick_text(request);
            return;
        }
        if (request.target == target_rules_name || request.target == target_rules_pattern || request.target == target_rules_note || request.target == target_rules_search)
        {
            edit_rules_text(request);
            return;
        }
        if (request.target == target_palette)
        {
            luil::apply_text_edit(state_.palette_query, request);
            return;
        }
        if (request.target == target_help_search)
        {
            // 칠 때마다 거르고 목록을 맨 위로 흘린다(열도 다시 나눈다).
            if (state_.modal != modal_kind::help || state_.help.has_value() == false)
                return;
            luil::apply_text_edit(state_.help->search, request);
            state_.help->keys_scroll = 0.0f;
            return;
        }
        if (request.target == target_search)
        {
            const std::u8string before { state_.search.text };
            luil::apply_text_edit(state_.search, request);
            if (state_.settings.candidate_tree && state_.search.text != before)
            {
                state_.collapsed_folders.clear();
                state_.collapsed_groups.clear();
            }
            state_.table_scroll = 0.0f;
            refresh_visible_rows();
            return;
        }
        if (request.target == target_sidebar_search)
        {
            // 사이드바 목록만 거른다. 크기 지도와 표는 그대로다.
            luil::apply_text_edit(state_.sidebar_search, request);
            state_.sidebar_scroll = 0.0f;
            state_.progress.sidebar_scroll = 0.0f;
        }
    }

    void cleaner_driver::compose_text(const luil::text_composition_event& event)
    {
        std::optional<luil::text_composition_event>* slot { nullptr };
        if (event.target == target_rules_name || event.target == target_rules_pattern || event.target == target_rules_note || event.target == target_rules_search)
        {
            if (state_.rules.has_value() == false)
                return;
            slot = &state_.rules->composition;
        }
        else if (event.target == target_quick_name || event.target == target_quick_pattern || event.target == target_quick_note)
        {
            if (state_.quick.has_value() == false)
                return;
            slot = &state_.quick->composition;
        }
        else if (event.target == target_palette)
            slot = &state_.palette_composition;
        else if (event.target == target_help_search)
        {
            if (state_.help.has_value() == false)
                return;
            slot = &state_.help->composition;
        }
        else if (event.target == target_search)
            slot = &state_.search_composition;
        else if (event.target == target_sidebar_search)
            slot = &state_.sidebar_search_composition;
        if (slot == nullptr)
            return;
        if (event.composing)
            *slot = event;
        else
            slot->reset();
        if (event.target == target_search)
            refresh_visible_rows();
        // 도움말 찾기는 조합 중인 음절로도 거른다. 거른 목록을 맨 위부터 보인다(칠 때와 같다).
        if (event.target == target_help_search && state_.help.has_value())
            state_.help->keys_scroll = 0.0f;
    }

    void cleaner_driver::sort_by(const std::u8string& column)
    {
        if (column != u8"name" && column != u8"size" && column != u8"grade" && column != u8"cost" && column != u8"rule")
            return;
        if (state_.settings.sort_column == column)
        {
            state_.settings.sort_descending = state_.settings.sort_descending == false;
        }
        else
        {
            // 크기는 큰 것부터가 처음 기대다. 나머지는 가나다·등급 순(오름차순)부터다.
            state_.settings.sort_column = column;
            state_.settings.sort_descending = column == u8"size";
        }
        persist();
        refresh_visible_rows();
    }

    void cleaner_driver::click_legend(const display_class kind, const bool additive)
    {
        if (state_.stage != app_stage::main || state_.modal != modal_kind::none)
            return;
        const std::uint8_t bit { highlight_bit(kind) };
        if (additive)
            state_.highlight ^= bit;
        else
            state_.highlight = state_.highlight == bit ? std::uint8_t { 0 } : bit;
        refresh_visible_rows();
    }

    void cleaner_driver::run_toast_action(const std::uint64_t id)
    {
        const auto found { std::ranges::find_if(state_.toasts, [id](const app_toast& toast) { return toast.id == id; }) };
        if (found == state_.toasts.end())
            return;
        const toast_action action { found->action };
        const std::u8string target { found->target };
        // 대화상자 때문에 받지 않는 동작이다(까닭은 toast_action_blocked). 화면도 같은 판단으로 단추를 숨긴다.
        if (toast_action_blocked(state_, action))
            return;
        state_.toasts.erase(found);
        if (action == toast_action::undo_recents_clear)
            undo_recents_clear(id);
        else if (action == toast_action::undo_judgment)
            undo_judgment(id);
        else if (action == toast_action::undo_builtin_rules)
            undo_builtin_rules(id);
        else if (action == toast_action::undo_rules_save)
            undo_rules_save(id);
        else if (action == toast_action::undo_checks)
            undo_checks(id);
        else if (action == toast_action::retry_save)
            persist();
        else if (action == toast_action::forget_recent)
            forget_recent_entry(target);
        else if (action == toast_action::reveal_held_back)
            reveal_held_back(id);
    }

    void cleaner_driver::open_log_folder()
    {
        // 설정 파일 없이 돌면 로그를 남기지 않는다. "아직 기록이 없다"는 틀린 까닭이라 화면 단추의 툴팁과 같은 글을 쓴다.
        if (options_.settings_path.empty())
        {
            push_toast(tr(u8"driver.no_log_path"), luil::ui_severity::info);
            return;
        }
        const std::wstring directory { delete_log_directory(options_.settings_path) };
        // 없는 폴더를 만들어 열지 않는다. 빈 폴더를 여는 것보다 아직 기록이 없다고 말하는 쪽이 맞다.
        if (folder_exists(directory) == false)
        {
            push_toast(tr(u8"driver.no_logs"), luil::ui_severity::info);
            return;
        }
        if (options_.shell.open_folder(to_utf8(directory)) == false)
            push_toast(tr(u8"driver.logs_failed"), luil::ui_severity::error);
    }

    void cleaner_driver::copy_selected_path()
    {
        if (multi_selected(state_))
        {
            // 여러 행은 표 순서대로 한 줄에 하나씩 잇는다(design.md 경로 복사).
            const std::vector<const artifact_row*> rows { selected_artifact_rows(state_) };
            std::u8string text {};
            for (const artifact_row* row : rows)
            {
                if (text.empty() == false)
                    text += u8"\r\n";
                text += absolute_path(row->key);
            }
            if (options_.shell.copy(text))
                push_toast(tr(u8"driver.copied_multiple", { { u8"n", format_count(rows.size()) } }), luil::ui_severity::success);
            else
                push_toast(tr(u8"driver.copy_failed"), luil::ui_severity::error);
            return;
        }
        if (options_.shell.copy(absolute_path(state_.selected)))
            push_toast(tr(u8"driver.copied"), luil::ui_severity::success);
        else
            push_toast(tr(u8"driver.copy_failed"), luil::ui_severity::error);
    }

    void cleaner_driver::reveal_selected()
    {
        if (options_.shell.reveal(absolute_path(state_.selected)) == false)
            push_toast(tr(u8"driver.reveal_failed"), luil::ui_severity::error);
    }

    void cleaner_driver::open_path_menu(path_menu_state menu)
    {
        if (state_.stage != app_stage::main || state_.modal != modal_kind::none || state_.result == nullptr)
            return;
        // 조각이 가리키는 폴더가 지금 판에 없으면 열지 않는다(막대는 확대 자리에서 나오므로 보통은 있다).
        if (menu.kind != path_menu_kind::collapsed && node_exists(*state_.result, menu.key) == false)
            return;
        if (menu.kind == path_menu_kind::collapsed && menu.keys.empty())
            return;
        // 한 번에 메뉴 하나다.
        state_.menu.reset();
        state_.filter_menu_open = false;
        state_.column_menu.reset();
        state_.sidebar_sort_open = false;
        state_.palette_open = false;
        state_.menu_bar = {};
        state_.menu_bar_submenu.clear();
        state_.path_menu = std::move(menu);
    }

    void cleaner_driver::select_path_menu(const path_menu_select_intent& selected)
    {
        const std::optional<path_menu_state> open { std::exchange(state_.path_menu, std::nullopt) };
        if (state_.stage != app_stage::main || state_.modal != modal_kind::none || state_.result == nullptr)
            return;
        // "…" 메뉴의 "위 단계 N개…"다. 묶었던 루트 쪽 조각들로 메뉴를 다시 연다(같은 "…" 단추 아래).
        if (selected.kind == path_menu_kind::collapsed)
        {
            if (const std::size_t hidden { path_collapsed_more_count(selected.item) }; hidden > 0)
            {
                if (open.has_value() && open->kind == path_menu_kind::collapsed && hidden < open->keys.size())
                    open_path_menu(path_menu_state { .kind = path_menu_kind::collapsed, .keys = { open->keys.begin(), open->keys.begin() + static_cast<std::ptrdiff_t>(hidden) } });
                return;
            }
        }
        switch (selected.kind)
        {
        case path_menu_kind::children:
            // "N개 더…"는 그 폴더로 들어가 크기 지도에서 모두 보게 한다. 하위 폴더는 그 폴더로 확대한다(파일·빈 폴더는 zoom_into가 거른다).
            if (selected.item == path_menu_more_key)
            {
                if (node_exists(*state_.result, selected.key))
                    set_zoom(selected.key);
                return;
            }
            zoom_into(selected.item);
            return;
        case path_menu_kind::collapsed:
            if (node_exists(*state_.result, selected.item))
                set_zoom(selected.item);
            return;
        case path_menu_kind::segment:
            if (node_exists(*state_.result, selected.key) == false)
                return;
            if (selected.item == path_menu_copy_key)
            {
                if (options_.shell.copy(absolute_path(selected.key)))
                    push_toast(tr(u8"driver.copied"), luil::ui_severity::success);
                else
                    push_toast(tr(u8"driver.copy_failed"), luil::ui_severity::error);
            }
            else if (selected.item == path_menu_reveal_key)
            {
                if (options_.shell.reveal(absolute_path(selected.key)) == false)
                    push_toast(tr(u8"driver.reveal_failed"), luil::ui_severity::error);
            }
            return;
        }
    }

    void cleaner_driver::wheel_treemap(const std::u8string& owner, const bool up)
    {
        if (state_.stage != app_stage::main || state_.modal != modal_kind::none || state_.result == nullptr)
            return;
        if (up == false)
        {
            // 아래로 굴리면 위로 한 단계다. 맨 위면 아무 일도 없다.
            if (state_.zoom.empty() == false)
                set_zoom(parent_key(state_.zoom));
            return;
        }
        // 위로 굴리면 포인터 아래 칸까지 가는 길에서 지금 확대 자리 바로 아래의 폴더로 한 단계 들어간다.
        // "+N" 칸(owner = 부모 키 + `|+`)은 그 부모 쪽이다. 칸 사이 틈이면 owner가 비어 있어 아무 일도 없다.
        std::u8string key { owner };
        if (key.ends_with(u8"|+"))
            key.resize(key.size() - 2);
        if (key.empty())
            return;
        const std::u8string& zoom { state_.zoom };
        std::size_t start { 0 };
        if (zoom.empty() == false)
        {
            if (key.size() <= zoom.size() || key.starts_with(zoom) == false || key[zoom.size()] != u8'\\')
                return;
            start = zoom.size() + 1;
        }
        const std::size_t end { key.find(u8'\\', start) };
        const std::u8string next { end == std::u8string::npos ? key : key.substr(0, end) };
        const node_index node { find_node_by_relative_path(*state_.result, next) };
        if (node == no_node)
            return;
        // 파일·빈 폴더·재분석 지점은 들어갈 것이 없다. 휠은 확대만 하므로 부모로 가지 않고 그대로 둔다.
        const scan_node& item { state_.result->nodes[node] };
        if (item.is_directory() == false || item.has(node_flag::reparse_point) || item.child_count == 0)
            return;
        set_zoom(next);
    }

    void cleaner_driver::finish_panel_resize()
    {
        const auto now { std::chrono::steady_clock::now() };
        const bool clicked { panel_moved_ < panel_click_slop };
        panel_moved_ = 0.0f;
        if (clicked && last_panel_click_.has_value() && now - *last_panel_click_ <= panel_double_click_time)
        {
            // 두 번 눌렀다: 처음 폭(420)으로 돌린다. 창이 좁으면 그 폭에 맞춰 다듬는다.
            const float scale { metrics_.scale > 0.0f ? metrics_.scale : 1.0f };
            const float window { metrics_.width > 0.0f ? metrics_.width / scale : 1280.0f };
            state_.settings.panel_width = clamp_panel_width(default_panel_width, window - sidebar_width(state_));
            last_panel_click_.reset();
        }
        else
        {
            last_panel_click_ = clicked ? std::optional { now } : std::nullopt;
        }
        persist();
    }

    void cleaner_driver::refresh_zoom_info()
    {
        if (state_.result == nullptr || state_.result->nodes.empty())
        {
            state_.zoom_info = {};
            zoom_info_result_.reset();
            zoom_info_key_.clear();
            return;
        }
        if (zoom_info_result_ == state_.result && zoom_info_key_ == state_.zoom && zoom_info_basis_ == state_.settings.basis)
            return;
        zoom_info_result_ = state_.result;
        zoom_info_key_ = state_.zoom;
        zoom_info_basis_ = state_.settings.basis;
        const treemap_measure measure { state_.settings.basis == size_basis::logical ? treemap_measure::logical : treemap_measure::allocated };
        const scan_result& result { *state_.result };
        const node_index node { state_.zoom.empty() ? 0 : find_node_by_relative_path(result, state_.zoom) };
        zoom_figures figures {};
        figures.total_bytes = treemap_bytes(result.root(), measure);
        if (node != no_node)
        {
            const scan_node& item { result.nodes[node] };
            figures.bytes = treemap_bytes(item, measure);
            // 꺾쇠 메뉴가 늘어놓을 폴더(재분석 지점이 아닌 폴더)가 하나라도 있는가. 찾으면 멈춘다.
            for (std::uint32_t position = 0; item.directory_count > 0 && position < item.child_count && figures.has_folders == false; ++position)
            {
                const scan_node& child { result.nodes[result.child(item, position)] };
                figures.has_folders = child.is_directory() && child.has(node_flag::reparse_point) == false;
            }
        }
        state_.zoom_info = figures;
    }

    void cleaner_driver::persist()
    {
        if (options_.settings_path.empty() || settings_write_blocked_)
            return;
        std::u8string error {};
        if (settings_file_.save(options_.settings_path, state_.settings, &error))
        {
            // 다시 시도가 통했다. 남은 [재시도] 알림은 거둔다.
            if (state_.settings_save_error.empty() == false)
                std::erase_if(state_.toasts, [](const app_toast& toast) { return toast.action == toast_action::retry_save; });
            state_.settings_save_error.clear();
            return;
        }
        // 메모리의 값은 되돌리지 않는다. 화면은 바꾼 대로 두고 다음 저장(재시도·다음 변경)이 같은 값을 쓴다.
        state_.settings_save_error = error.empty() ? std::u8string { tr(u8"driver.unknown") } : std::move(error);
        // 설정 대화상자가 떠 있으면 본문 위 오류 막대가 알린다. 알림까지 띄우면 같은 말이 두 번 선다(닫을 때 알림으로 넘긴다).
        if (state_.modal == modal_kind::settings)
            return;
        push_save_failure();
    }

    std::uint64_t cleaner_driver::push_toast(std::u8string text, const luil::ui_severity severity, std::u8string action_label, const toast_action action, const std::chrono::milliseconds duration, std::u8string target)
    {
        const std::chrono::milliseconds lasting { duration.count() > 0 ? duration : (action == toast_action::none ? toast_short : toast_with_action) };
        app_toast toast {
            .id = ++state_.toast_serial
            , .text = std::move(text)
            , .severity = severity
            , .action_label = std::move(action_label)
            , .action = action
            , .target = std::move(target)
            , .shown_at = std::chrono::steady_clock::now()
            , .duration = lasting
        };
        state_.toasts.push_back(std::move(toast));
        // 세 장까지다. 넘치면 가장 오래된 것을 뺀다.
        while (state_.toasts.size() > toast_limit)
            state_.toasts.erase(state_.toasts.begin());
        return state_.toast_serial;
    }

    void cleaner_driver::expire_toasts(const std::chrono::steady_clock::time_point now)
    {
        std::erase_if(state_.toasts, [now](const app_toast& toast) { return toast.shown_at + toast.duration <= now; });
        // 알림이 사라지면 되돌리기도 함께 사라진다.
        std::erase_if(state_.rule_undos, [this](const rules_undo& undo)
        {
            return std::ranges::none_of(state_.toasts, [&undo](const app_toast& toast) { return toast.id == undo.toast; });
        });
        std::erase_if(state_.check_undos, [this](const check_undo& undo)
        {
            return std::ranges::none_of(state_.toasts, [&undo](const app_toast& toast) { return toast.id == undo.toast; });
        });
        std::erase_if(state_.recents_undos, [this](const recents_undo& undo)
        {
            return std::ranges::none_of(state_.toasts, [&undo](const app_toast& toast) { return toast.id == undo.toast; });
        });
        std::erase_if(state_.judgment_undos, [this](const judgment_undo& undo)
        {
            return std::ranges::none_of(state_.toasts, [&undo](const app_toast& toast) { return toast.id == undo.toast; });
        });
        std::erase_if(state_.held_back_reveals, [this](const held_back_reveal& reveal)
        {
            return std::ranges::none_of(state_.toasts, [&reveal](const app_toast& toast) { return toast.id == reveal.toast; });
        });
    }

    void cleaner_driver::refresh_totals()
    {
        // 스캔·판정·크기 기준 중 하나라도 바뀌면 행을 새로 짓는다. 그때만 전체 노드의 분류별 크기를 센다.
        const bool same_rows { state_.row_index != nullptr && state_.row_index->rows == state_.rows };
        ensure_row_index();
        state_.checked_view.reset();
        if (state_.result == nullptr || state_.classes == nullptr || state_.rows == nullptr)
        {
            state_.totals = {};
            state_.overview.reset();
            clear_overview_cache();
            refresh_table_summary();
            return;
        }
        // 체크한 행의 삭제 계획은 한 번만 짓는다. 요약 막대와 작업 영역별 체크 몫이 같은 계획을 나눠 센다(체크 한 번에 두 번 짓지 않는다).
        const delete_plan plan { checked_delete_plan(*state_.result, *state_.classes, *state_.rows, state_.checked) };
        if (same_rows)
            apply_checked_totals(state_.totals, *state_.result, plan, state_.settings.basis);
        else
            state_.totals = compute_totals(*state_.result, *state_.classes, *state_.rows, plan, state_.settings.basis);
        // 폴더 열기면 작업 영역별 수치도 같은 때 센다(사이드바·작업 영역 칸·카드·요약 막대). frame마다 세지 않는다.
        if (state_.mode == open_mode::folder_of_workspaces)
        {
            // 체크가 바뀔 때마다(체크 상자·Space·Ctrl+누르기) 노드 전체를 다시 훑지 않는다. 판이 그대로면 바탕을 다시 쓰고 체크 몫만 센다.
            const bool same_base {
                overview_base_ != nullptr
                && overview_key_.result == state_.result.get()
                && overview_key_.classes == state_.classes.get()
                && overview_key_.rows == state_.rows.get()
                && overview_key_.basis == state_.settings.basis
            };
            if (same_base == false)
            {
                overview_slots_ = state_.result->nodes.empty() ? std::vector<std::int32_t> {} : map_workspace_slots(*state_.result, *state_.classes);
                overview_base_ = build_workspace_base(*state_.result, *state_.classes, *state_.rows, state_.settings.basis, overview_slots_);
                // 키는 주소다. 판을 쥔 공유 포인터(overview_owner_)도 함께 쥐어 주소가 다른 판에 다시 쓰이지 않게 한다.
                overview_key_ = { state_.result.get(), state_.classes.get(), state_.rows.get(), state_.settings.basis };
                overview_owner_ = { state_.result, state_.classes, state_.rows };
            }
            auto overview { std::make_shared<workspace_overview>(*overview_base_) };
            if (state_.result->nodes.empty() == false)
                apply_workspace_checks(*overview, overview_slots_, *state_.result, *state_.classes, plan, state_.settings.basis);
            state_.overview = std::move(overview);
        }
        else
        {
            state_.overview.reset();
            clear_overview_cache();
        }
        refresh_table_summary();
    }

    void cleaner_driver::clear_overview_cache()
    {
        overview_key_ = {};
        overview_owner_ = {};
        overview_base_.reset();
        overview_slots_ = {};
    }

    void cleaner_driver::ensure_row_index()
    {
        if (state_.rows == nullptr)
        {
            state_.row_index.reset();
            return;
        }
        if (state_.row_index == nullptr || state_.row_index->rows != state_.rows)
            state_.row_index = make_row_index(state_.rows);
    }

    void cleaner_driver::refresh_table_summary()
    {
        state_.selection_summary = summarize_selection(state_);
        state_.table_check = visible_check_state(state_);
    }

    bool cleaner_driver::table_ready() const noexcept
    {
        return state_.stage == app_stage::main
            && state_.modal == modal_kind::none
            && state_.result != nullptr
            && state_.rows != nullptr
            && state_.row_items != nullptr;
    }

    void cleaner_driver::set_table_selection(luil::item_selection selection)
    {
        // 여럿을 고를 때 묶음 행은 뺀다. 묶음 행은 산출물이 아니고 그 체크는 묶음 체크 상자의 몫이다.
        if (selection.keys.size() > 1)
            std::erase_if(selection.keys, [](const std::u8string& key) { return is_folder_row(key) || group_of_row_key(key).has_value(); });
        // 상세 카드가 보던 하나가 표에서 고른 것이었는가다(묶음 행이면 그 작업 영역 루트, 산출물 안쪽이면 품은 후보 행).
        const artifact_row* const enclosing { enclosing_candidate_row(state_, state_.selected) };
        const bool owned_by_table {
            state_.selected.empty() == false
            && (luil::selection_contains(state_.table_selection, state_.selected)
                || luil::selection_contains(state_.table_selection, group_row_key(state_.selected))
                || luil::selection_contains(state_.table_selection, folder_row_key(state_.selected))
                || (enclosing != nullptr && luil::selection_contains(state_.table_selection, enclosing->key)))
        };
        state_.table_selection = std::move(selection);
        table_selecting_ = true;
        const luil::item_selection& chosen { state_.table_selection };
        if (chosen.keys.empty() == false)
        {
            const std::u8string primary { luil::selection_contains(chosen, chosen.cursor) ? chosen.cursor : chosen.keys.front() };
            select_node(candidate_row_path(primary));
        }
        else if (owned_by_table)
        {
            // Ctrl+누르기·Ctrl+Space로 마지막 하나를 풀었다. 보이지 않는 선택을 상세 카드와 Space가 계속 쓰지 않게 함께 비운다.
            state_.selected.clear();
        }
        refresh_table_summary();
    }

    void cleaner_driver::sync_table_to_selected()
    {
        std::u8string key {};
        if (state_.selected.empty() == false && state_.rows != nullptr)
        {
            if (expand_candidate_parents(state_, state_.selected))
                refresh_visible_rows();
            if (find_row(state_, state_.selected) != nullptr)
                key = state_.selected;
            else if (workspace_groups_active(state_) && current_workspace(state_).empty() && find_workspace(state_, state_.selected) != nullptr)
                key = group_row_key(state_.selected);
            else if (state_.settings.candidate_tree && state_.row_items != nullptr
                && std::ranges::find(*state_.row_items, folder_row_key(state_.selected), &luil::virtual_list_item::key) != state_.row_items->end())
                key = folder_row_key(state_.selected);
            // 산출물 안쪽 칸을 골랐으면 표는 그것을 품은 후보 행을 고른다. 지도는 안쪽 칸에 선택 테를 두므로 둘이 같은 후보를 가리킨다.
            // 고른 키(state_.selected)는 안쪽 폴더 그대로 둔다 — 상세 카드가 그 폴더를 말하고, Enter·두 번 누르기가 그리로 들어간다.
            else if (const artifact_row* const row { enclosing_candidate_row(state_, state_.selected) }; row != nullptr)
                key = row->key;
        }
        if (key.empty())
            state_.table_selection = {};
        else
            state_.table_selection = luil::item_selection { .anchor = key, .cursor = key, .keys = { key } };
        refresh_table_summary();
    }

    void cleaner_driver::commit_bulk_check(bulk_check_result bulk)
    {
        const std::set<std::u8string> before { state_.checked };
        const std::set<std::u8string> before_manual { state_.manual_checks };
        set_checks(std::move(bulk.checked), bulk.touched);
        notify_bulk_check(before, before_manual);
        notify_held_back(bulk.held_back_keys);
    }

    void cleaner_driver::check_selection(const bool check)
    {
        if (table_ready() == false || state_.selection_summary.rows == 0)
            return;
        commit_bulk_check(apply_selection_check(state_, check));
    }

    void cleaner_driver::set_folder_expanded(const std::u8string& path, const bool expanded)
    {
        if (expanded)
            state_.collapsed_folders.erase(path);
        else
            state_.collapsed_folders.insert(path);
        refresh_visible_rows();
    }

    void cleaner_driver::double_click_row(const std::u8string& key)
    {
        if (table_ready() == false)
            return;
        // 묶음 행은 그 작업 영역으로 확대한다(사이드바에서 고른 것과 같다).
        if (state_.settings.candidate_tree && is_folder_row(key))
        {
            const std::u8string path { candidate_row_path(key) };
            set_folder_expanded(path, state_.collapsed_folders.contains(path));
            return;
        }
        if (const std::optional<std::u8string> workspace { group_of_row_key(key) }; workspace.has_value())
        {
            if (find_workspace(state_, *workspace) == nullptr)
                return;
            select_workspace(*workspace, true);
            set_zoom(*workspace);
            return;
        }
        if (node_exists(*state_.result, key) == false)
            return;
        // 그 항목의 부모 폴더로 확대하고 그 칸을 고른다. 항목 자신으로 들어가면 고른 칸이 지도 전체가 되어 어디 있는지 보이지 않는다.
        set_table_selection(luil::item_selection { .anchor = key, .cursor = key, .keys = { key } });
        set_zoom(parent_key(key));
    }

    float cleaner_driver::table_panel_width() const
    {
        const float scale { metrics_.scale > 0.0f ? metrics_.scale : 1.0f };
        return clamp_panel_width(state_.settings.panel_width, metrics_.width / scale - sidebar_width(state_));
    }

    void cleaner_driver::add_exclusion_by_folder()
    {
        if (state_.file_dialog.has_value() || add_exclusion_available(state_) == false)
            return;
        if (state_.modal != modal_kind::none && state_.modal != modal_kind::rules)
            return;
        state_.menu.reset();
        state_.palette_open = false;
        state_.filter_menu_open = false;
        state_.column_menu.reset();
        dialog_add_exclusion_ = true;
        // 범위 작업 영역(사이드바에서 고른 것, 아니면 고른 항목이 든 곳)에서 연다. 없으면 연 폴더다.
        std::u8string start { scope_workspace() };
        if (start.empty())
            start = state_.workspace_path;
        state_.file_dialog = luil::file_dialog_request {
            .id = ++dialog_revision_
            , .kind = luil::file_dialog_kind::folder
            , .title = tr(u8"driver.choose_exclusion")
            , .initial_folder = start
        };
    }

    void cleaner_driver::finish_add_exclusion(const std::u8string_view chosen)
    {
        if (add_exclusion_available(state_) == false || (state_.modal != modal_kind::none && state_.modal != modal_kind::rules))
            return;
        // 받는 곳과 거절하는 곳은 규칙·예외 관리의 폴더 고르기·빠른 지정과 같은 판단이다(exclusion_pick).
        const relative_pick pick { exclusion_pick(state_, chosen) };
        if (pick.ok == false)
        {
            push_toast(std::u8string { exclusion_outside_text() }, luil::ui_severity::warning);
            return;
        }
        open_rules(rules_tab::exclusions, {});
        if (state_.modal != modal_kind::rules || state_.rules.has_value() == false)
            return;
        user_exclusion exclusion {};
        exclusion.kind = user_match_kind::relative_path;
        exclusion.pattern = pick.pattern;
        exclusion.workspace = pick.workspace;
        add_exclusion_from(std::move(exclusion));
    }

    void cleaner_driver::select_node(const std::u8string& key)
    {
        if (state_.modal != modal_kind::none || state_.result == nullptr)
            return;
        // 묶음 표의 묶음 행이다. 그 작업 영역 루트를 고른다(상세 카드는 작업 영역 요약). 표는 묶음 그대로 둔다.
        if (const std::optional<std::u8string> group { group_of_row_key(key) }; group.has_value())
        {
            if (find_workspace(state_, *group) != nullptr)
                state_.selected = *group;
            return;
        }
        if (node_exists(*state_.result, key) == false)
            return;
        // 크기 지도의 작업 영역 칸(머리 띠)을 누르면 사이드바에서 고른 것과 같다.
        if (workspace_groups_active(state_) && find_workspace(state_, key) != nullptr)
        {
            select_workspace(key);
            return;
        }
        state_.selected = key;
        // 사이드바가 작업 영역 하나를 고른 동안 다른 작업 영역 안을 고르면 사이드바도 따라간다. 사이드바가 고른 것과 규칙의
        // "이 작업 영역"(대상이 속한 작업 영역)이 어긋나지 않게 한다. 작업 영역 밖을 고르면 사이드바는 그대로다.
        if (state_.workspace_filter.empty() == false)
        {
            // 작업 영역 밖을 고르면 "전체"로 돌아간다. 거르기가 남으면 상세 카드는 밖 폴더인데 표는 이전 작업 영역 칩과
            // "0 / N"을 보여 왜 후보가 없는지 알 수 없다. 밖은 어느 작업 영역에도 들지 않으니 사이드바도 "전체"가 맞다.
            if (const workspace_summary* const owner { containing_workspace(state_, key) }; owner != nullptr)
                state_.workspace_filter = owner->key;
            else
                state_.workspace_filter.clear();
        }
    }

    void cleaner_driver::select_workspace(const std::u8string& key, const bool keep_zoom)
    {
        if (state_.modal != modal_kind::none || workspace_groups_active(state_) == false)
            return;
        state_.sidebar_sort_open = false;
        if (key.empty())
        {
            // "전체": 거르기·선택·확대를 모두 풀고 맨 위 단계로 간다.
            state_.workspace_filter.clear();
            state_.selected.clear();
            set_zoom({});
            return;
        }
        if (find_workspace(state_, key) == nullptr)
            return;
        state_.workspace_filter = key;
        state_.selected = key;
        // 다른 작업 영역 안으로 확대해 있었으면 맨 위로 나온다. 확대가 앞서 사이드바가 고른 것과 어긋나 보이지 않게 한다.
        const workspace_summary* const zoomed { containing_workspace(state_, state_.zoom) };
        if (keep_zoom == false && zoomed != nullptr && zoomed->key != key)
            set_zoom({});
    }

    void cleaner_driver::check_group(const std::u8string& workspace)
    {
        if (state_.modal != modal_kind::none || state_.rows == nullptr || find_workspace(state_, workspace) == nullptr)
            return;
        // 묶음 체크 상자도 묶음 체크다: 보이는 행에만 하고, 의심 행은 새로 체크하지 않으며, 알림과 [되돌리기]를 단다.
        commit_bulk_check(apply_group_check(state_, workspace));
    }

    void cleaner_driver::run_notice_action(const std::u8string_view key)
    {
        // 설정 경고 막대는 state_.notices에 없다(스캔이 다시 정하는 막대가 아니다). 까닭이 정한다.
        if (key == settings_notice_key)
        {
            if (state_.modal != modal_kind::none)
                return;
            if (state_.settings_issue == settings_trouble::unreadable)
                reload_settings(false);
            else if (state_.settings_issue != settings_trouble::none)
                reveal_settings_trouble();
            return;
        }
        const auto found { std::ranges::find_if(state_.notices, [key](const workspace_notice& notice) { return notice.key == key; }) };
        if (found == state_.notices.end() || state_.modal != modal_kind::none)
            return;
        if (found->action == notice_action::open_as_workspace)
        {
            const std::u8string path { state_.workspace_path };
            open_workspace(path, open_mode::workspace);
        }
        else if (found->action == notice_action::show_unreadable)
        {
            open_scan_errors();
        }
        else if (found->action == notice_action::retry_scan)
        {
            // 다시 스캔(F5)과 같다. 실패 막대는 결과가 오면 새로 정해진다.
            run_command(command_ids::rescan, false);
        }
    }

    void cleaner_driver::open_cleanup_locations()
    {
        if (state_.modal != modal_kind::none)
            return;
        state_.menu.reset();
        state_.palette_open = false;
        state_.menu_bar = {};
        state_.menu_bar_submenu.clear();
        state_.cleanup_locations = options_.discover_locations();
        state_.cleanup_locations_cursor = state_.cleanup_locations.empty() ? std::u8string {} : to_utf8(state_.cleanup_locations.front().path);
        state_.cleanup_locations_scroll = 0.0f;
        state_.modal = modal_kind::cleanup_locations;
    }

    void cleaner_driver::close_cleanup_locations()
    {
        if (state_.modal != modal_kind::cleanup_locations)
            return;
        state_.modal = modal_kind::none;
        state_.cleanup_locations.clear();
        state_.cleanup_locations_cursor.clear();
        state_.cleanup_locations_scroll = 0.0f;
    }

    bool cleaner_driver::dispatch_cleanup_locations(const luil::app_message& message)
    {
        if (message.get<close_cleanup_locations_intent>() != nullptr)
        {
            close_cleanup_locations();
            return true;
        }
        const bool shown { state_.modal == modal_kind::cleanup_locations };
        if (const auto* const move { message.get<cleanup_locations_move_intent>() }; move != nullptr)
        {
            if (shown && std::ranges::find(state_.cleanup_locations, to_wide(move->path), &cleanup_location::path) != state_.cleanup_locations.end())
                state_.cleanup_locations_cursor = move->path;
            return true;
        }
        if (const auto* const scroll { message.get<cleanup_locations_scroll_intent>() }; scroll != nullptr)
        {
            if (shown)
            {
                const float limit { static_cast<float>(state_.cleanup_locations.size()) * cleanup_location_row_height };
                state_.cleanup_locations_scroll = std::clamp(scroll->absolute ? scroll->offset : state_.cleanup_locations_scroll + scroll->offset, 0.0f, limit);
            }
            return true;
        }
        if (const auto* const open { message.get<open_cleanup_location_intent>() }; open != nullptr)
        {
            if (shown && std::ranges::find(state_.cleanup_locations, open->location) != state_.cleanup_locations.end())
            {
                close_cleanup_locations();
                open_workspace(to_utf8(cleanup_scan_root(open->location)), open_mode::workspace, open->location);
            }
            return true;
        }
        return false;
    }

    void cleaner_driver::open_scan_errors()
    {
        if (state_.result == nullptr || state_.modal != modal_kind::none || state_.result->failures.empty())
            return;
        state_.menu.reset();
        state_.palette_open = false;
        state_.menu_bar = {};
        state_.menu_bar_submenu.clear();
        scan_errors_view view {};
        view.rows = make_scan_error_rows(*state_.result);
        view.cursor = view.rows.empty() ? std::u8string {} : view.rows.front().path;
        state_.scan_errors = std::move(view);
        state_.modal = modal_kind::scan_errors;
    }

    void cleaner_driver::close_scan_errors()
    {
        if (state_.modal != modal_kind::scan_errors)
            return;
        state_.modal = modal_kind::none;
        state_.scan_errors.reset();
    }

    bool cleaner_driver::dispatch_scan_errors(const luil::app_message& message)
    {
        if (message.get<close_scan_errors_intent>() != nullptr)
        {
            close_scan_errors();
            return true;
        }
        const bool shown { state_.modal == modal_kind::scan_errors && state_.scan_errors.has_value() };
        if (const auto* const pick { message.get<scan_errors_pick_intent>() }; pick != nullptr)
        {
            if (shown)
                state_.scan_errors->cursor = pick->path;
            return true;
        }
        if (const auto* const scroll { message.get<scan_errors_scroll_intent>() }; scroll != nullptr)
        {
            if (shown)
            {
                const float limit { static_cast<float>(state_.scan_errors->rows.size()) * scan_error_row_height };
                state_.scan_errors->scroll = std::clamp(scroll->absolute ? scroll->offset : state_.scan_errors->scroll + scroll->offset, 0.0f, limit);
            }
            return true;
        }
        if (const auto* const copy { message.get<scan_errors_copy_intent>() }; copy != nullptr)
        {
            if (shown == false)
                return true;
            std::u8string text {};
            std::size_t count { 0 };
            for (const scan_error_row& row : state_.scan_errors->rows)
            {
                if (copy->all == false && row.path != copy->path)
                    continue;
                if (text.empty() == false)
                    text += u8"\r\n";
                text += row.path;
                ++count;
            }
            if (count == 0)
                return true;
            if (options_.shell.copy(text))
                push_toast(count == 1 ? std::u8string { tr(u8"driver.copied") } : tr(u8"driver.copied_multiple", { { u8"n", format_count(count) } }), luil::ui_severity::success);
            else
                push_toast(tr(u8"driver.copy_failed"), luil::ui_severity::error);
            return true;
        }
        return false;
    }

    void cleaner_driver::refresh_visible_rows()
    {
        ensure_row_index();
        const std::shared_ptr<const std::vector<luil::virtual_list_item>> previous { state_.row_items };
        state_.row_items = std::make_shared<const std::vector<luil::virtual_list_item>>(build_visible_items(state_));
        state_.candidate_depth = 0;
        if (state_.settings.candidate_tree)
        {
            for (const luil::virtual_list_item& item : *state_.row_items)
                state_.candidate_depth = std::max(state_.candidate_depth, item.depth);
            state_.table_scroll_x = std::clamp(state_.table_scroll_x, 0.0f, table_scroll_limit(state_, table_panel_width()));
        }
        // 거르기·정렬·다시 판정으로 행이 바뀌면 고른 것을 새 행에 맞춘다(사라진 행은 빠지고 순서는 새 표의 것이다).
        if (state_.table_selection.keys.empty() == false || state_.table_selection.cursor.empty() == false)
        {
            const std::span<const luil::virtual_list_item> before { previous != nullptr ? std::span<const luil::virtual_list_item> { *previous } : std::span<const luil::virtual_list_item> {} };
            state_.table_selection = luil::selection_reconcile(std::move(state_.table_selection), before, *state_.row_items);
        }
        state_.visible_candidates = 0;
        state_.largest_row_bytes = 0;
        if (state_.rows != nullptr)
        {
            // 접은 묶음의 행도 센다. 묶음 머리가 그 행의 합계와 세 상태를 보이고, 머리 체크 상자·모두 체크·반전도 그 행을 다룬다
            // (apply_bulk_check·visible_check_state와 같은 판단 — row_visible_in). 접었다고 머리 체크 상자가 사라지면 안 된다.
            const std::u8string workspace { current_workspace(state_) };
            const std::u8string query { search_query(state_) };
            for (const artifact_row& row : *state_.rows)
            {
                // 막대 기준은 지금까지처럼 모든 행의 가장 큰 크기다(거르기에 따라 막대 길이가 바뀌지 않게).
                state_.largest_row_bytes = std::max(state_.largest_row_bytes, row.bytes);
                if (row.checkable && row_visible_in(state_, row, workspace, query))
                    ++state_.visible_candidates;
            }
        }
        const float limit { static_cast<float>(state_.row_items->size()) * table_row_height };
        state_.table_scroll = std::clamp(state_.table_scroll, 0.0f, limit);
        refresh_table_summary();
    }

    void cleaner_driver::rebuild_rows()
    {
        if (state_.result == nullptr || state_.classes == nullptr)
            return;
        state_.rows = std::make_shared<const std::vector<artifact_row>>(build_artifact_rows(*state_.result, *state_.classes, state_.settings.basis, retired_keys_));
        refresh_totals();
        refresh_visible_rows();
        prune_held_back_reveals();
    }

    void cleaner_driver::update_progress(const std::chrono::steady_clock::time_point now)
    {
        const scan_progress_snapshot snapshot { scanner_.snapshot() };
        state_.progress.files = snapshot.files;
        state_.progress.directories = snapshot.directories;
        state_.progress.bytes = snapshot.bytes;
        state_.progress.current_path = to_utf8(snapshot.current_path);
        const auto elapsed { std::chrono::duration_cast<std::chrono::seconds>(now - scan_started_) };
        state_.progress.elapsed_seconds = elapsed.count() > 0 ? static_cast<std::uint64_t>(elapsed.count()) : 0;
        // 찾는 중 사이드바다. 스캔하는 동안만 받는다 — 끝(finish_scan)이 이 함수를 다시 불러도 다 비운 목록을 되채우지 않는다.
        // 받은 수 뒤의 꼬리만 가져온다. 진행률은 스캔마다 새것이라 앞 스캔의 행이 섞이지 않는다.
        if (state_.stage == app_stage::scanning)
        {
            // 시작할 때 본 표지(begin_scan)를 스캐너가 아직 알리지 않았다고 되돌리지 않는다.
            state_.progress.root_workspace = state_.progress.root_workspace || snapshot.root_workspace;
            std::vector<found_workspace> fresh { scanner_.found_workspaces_since(state_.progress.found.size()) };
            state_.progress.found.insert(state_.progress.found.end(), std::make_move_iterator(fresh.begin()), std::make_move_iterator(fresh.end()));
        }
    }

    void cleaner_driver::dismiss_notice(const std::u8string_view key)
    {
        // 설정 경고 막대는 여기로 닫지 않는다. X가 있는 막대(damaged_moved·unreviewed)도 확인 창을 거친다(request_settings_warning_close).
        // 낡은 frame·UIA로 와도 받지 않는다.
        if (key == settings_notice_key)
            return;
        std::erase_if(state_.notices, [key](const workspace_notice& notice) { return notice.key == key; });
        state_.dismissed_notices.insert(std::u8string { key });
    }

    std::shared_ptr<const luil::ui_frame> cleaner_driver::make_frame()
    {
        // 단위: arrange의 slot은 물리 픽셀, 요소 설정의 길이는 논리 픽셀이다. scale이 둘을 잇는다.
        const float scale { metrics_.scale > 0.0f ? metrics_.scale : 1.0f };
        const float width { metrics_.width > 0.0f ? metrics_.width : 1280.0f * scale };
        const float height { metrics_.height > 0.0f ? metrics_.height : 800.0f * scale };
        // 체크를 바꾸면 refresh_totals가 사본을 비운다. 그대로인 frame마다 집합 전체를 견주지 않는다.
        if (state_.checked_view == nullptr)
            state_.checked_view = std::make_shared<const std::set<std::u8string>>(state_.checked);
        // 확대 요약·꺾쇠가 읽는 확대 자리 수치다. 확대·판·크기 기준이 같으면 다시 세지 않는다.
        refresh_zoom_info();
        // 설정 경고 막대의 [다시 읽기]·X를 끌 까닭이다(스캔·판정·삭제 중). driver의 세대 번호로 정해 화면이 읽는다.
        state_.settings_reload_block = settings_reload_block();
        state_.settings_close_block = settings_close_block();
        state_.judging = judgment();

        auto root { std::make_unique<luil::root_element>() };
        root->arrange({ { 0.0f, 0.0f, width, height }, scale });

        const float caption_height { add_app_caption(*root, state_, width, scale) };

        // 메뉴 막대 줄은 caption 바로 아래다. 본문 높이는 이 줄을 뺀 것이라 트리맵 배치 캐시도 같은 높이를 본다.
        const float bar_height { menu_bar_row_height * scale };
        menu_bar_row bar_row { build_menu_bar_row(state_, scan_age_text(state_, std::chrono::system_clock::now())) };
        bar_row.element->arrange({ { 0.0f, caption_height, width, bar_height }, scale });
        const luil::menu_bar_element* const bar { bar_row.bar };
        root->add(std::move(bar_row.element));

        const float top { caption_height + bar_height };
        const float body_height { std::max(0.0f, height - top) };
        const luil::rect_f body_slot { 0.0f, top, width, body_height };
        std::unique_ptr<luil::ui_element> body {};
        std::shared_ptr<const treemap_model> treemap {};
        if (state_.stage == app_stage::welcome)
        {
            body = build_welcome_view(state_, width / scale, body_height / scale, std::chrono::system_clock::now());
        }
        else
        {
            if (state_.stage == app_stage::main && state_.result != nullptr)
            {
                const luil::size_f area { treemap_area_size(state_, width / scale, body_height / scale, scale) };
                // 크기 기준은 배치 옵션으로 넘긴다. 결과를 논리 크기로 고쳐 쓴 사본을 따로 들지 않는다.
                const treemap_measure measure { state_.settings.basis == size_basis::logical ? treemap_measure::logical : treemap_measure::allocated };
                treemap = treemap_.get(state_.result, state_.classes, state_.zoom, area.width, area.height, measure);
            }
            body = build_workspace_view(state_, width / scale, body_height / scale, scale, treemap);
        }
        body->arrange({ body_slot, scale });
        // 키·보조 기술로 연 표 메뉴는 그 행을 고른 뒤의 배치에서 행이 목록 창 안에 서야 한다. 고르면 상세 카드 높이가 바뀌어
        // 목록 창이 달라지므로, 연 frame에서 잰 흘림을 이 배치의 창 높이로 한 번 다시 재고 어긋났으면 본문을 다시 짓는다.
        if (state_.menu.has_value() && state_.menu->reveal_pending && state_.stage == app_stage::main)
        {
            state_.menu->reveal_pending = false;
            if (const std::optional<float> reveal { table_row_reveal_scroll(state_, *body, scale, state_.menu->anchor_row) }; reveal.has_value())
            {
                scroll_table_to(state_, *reveal);
                body = build_workspace_view(state_, width / scale, body_height / scale, scale, treemap);
                body->arrange({ body_slot, scale });
            }
        }
        root->add(std::move(body));

        // 모달의 뒤 덮개는 caption 아래 전부다 — 메뉴 막대 줄도 덮어 꺼진 모양으로 보인다(design.md 대화상자 공통 "뒤 덮개").
        // caption은 창 끌기·닫기를 위해 남긴다. 대화상자는 이 자리 가운데에 선다.
        const float modal_height { std::max(0.0f, height - caption_height) };
        const luil::rect_f modal_slot { 0.0f, caption_height, width, modal_height };
        std::unique_ptr<luil::ui_element> modal {};
        if (state_.modal == modal_kind::confirm_delete)
            modal = build_confirm_dialog(state_, width / scale, modal_height / scale);
        else if (state_.modal == modal_kind::deleting)
            modal = build_deleting_dialog(state_, width / scale, modal_height / scale);
        else if (state_.modal == modal_kind::settings)
            modal = build_settings_dialog(state_, width / scale, modal_height / scale);
        else if (state_.modal == modal_kind::rules && state_.rules.has_value())
            modal = build_rules_dialog(state_, width / scale, modal_height / scale);
        else if (state_.modal == modal_kind::quick_rule && state_.quick.has_value())
            modal = build_quick_rule_dialog(state_, width / scale, modal_height / scale);
        else if (state_.modal == modal_kind::help && state_.help.has_value())
            modal = build_help_dialog(state_, width / scale, modal_height / scale);
        else if (state_.modal == modal_kind::cleanup_locations)
            modal = build_cleanup_locations_dialog(state_, width / scale, modal_height / scale);
        else if (state_.modal == modal_kind::scan_errors && state_.scan_errors.has_value())
            modal = build_scan_errors_dialog(state_, width / scale, modal_height / scale);
        else if (state_.modal == modal_kind::settings_reload)
            modal = build_settings_reload_confirm(state_);
        else if (state_.modal == modal_kind::settings_warning_close)
            modal = build_settings_warning_close_confirm(state_);
        // 떠 있는 대화상자다. 알림이 그 안의 컨트롤을 가리지 않게 자리를 고를 때 쓴다(root가 소유한다).
        std::vector<const luil::ui_element*> dialogs {};
        if (modal != nullptr)
        {
            modal->arrange({ modal_slot, scale });
            dialogs.push_back(modal.get());
            root->add(std::move(modal));
        }
        // 닫기 전에 묻는 상자는 대화상자 위의 모달이다(한 번에 하나만 뜬다는 규칙의 예외 — 닫기의 한 단계다).
        if (std::unique_ptr<luil::ui_element> confirm { build_rules_close_confirm(state_) }; confirm != nullptr)
        {
            confirm->arrange({ modal_slot, scale });
            dialogs.push_back(confirm.get());
            root->add(std::move(confirm));
        }
        if (std::unique_ptr<luil::ui_element> confirm { build_quick_close_confirm(state_) }; confirm != nullptr)
        {
            confirm->arrange({ modal_slot, scale });
            dialogs.push_back(confirm.get());
            root->add(std::move(confirm));
        }

        // 알림은 아래 가운데, 요약 막대 위 12다. 쌓을 자리만 잡고 빈 자리는 누름을 아래로 흘린다.
        // 대화상자가 떠 있으면 그 안의 컨트롤을 가리지 않는 자리로 옮긴다(`place_toasts`).
        if (state_.toasts.empty() == false)
        {
            // 장 높이는 글의 줄 수(세 줄까지)에 따라 다르다. 자리를 고를 때 잰 설정 그대로 쌓음을 지어 잰 높이대로 서게 한다.
            std::vector<luil::toast_config> toasts { make_toast_configs(state_) };
            const float bottom { height - (summary_bar_height + toast_bottom_gap) * scale };
            const toast_placement placement { place_toasts(dialogs, { 0.0f, 0.0f, width, height }, top, caption_height, bottom, scale, toasts) };
            if (placement.count > 0)
            {
                auto stack { build_toast_stack(std::move(toasts), placement) };
                stack->arrange({ placement.slot, scale });
                root->add(std::move(stack));
            }
        }

        auto frame { std::make_shared<luil::ui_frame>() };
        frame->tree = std::make_shared<const luil::ui_tree>(std::move(root));
        // 규칙·예외 관리의 드롭다운·메뉴는 자리를 잡은 tree에서 칸의 자리를 읽어 그 아래에 띄운다.
        for (luil::ui_popup& popup : build_rules_popups(state_, *frame->tree, scale, { 0.0f, 0.0f, width, height }))
            frame->popups.push_back(std::move(popup));
        for (luil::ui_popup& popup : build_quick_rule_popups(state_, *frame->tree, scale, { 0.0f, 0.0f, width, height }))
            frame->popups.push_back(std::move(popup));
        frame->appearance = luil::appearance_settings { .theme = to_theme_preference(effective_theme(state_)) };
        // 판정 근거·현재 경로는 열이 맞아야 읽힌다. 한글은 luil이 UI 글꼴로 메운다.
        frame->fonts.code_family = u8"Consolas";
        frame->file_dialog = state_.file_dialog;
        // 저장하지 않은 사본이 있으면 창 닫기(캡션 닫기·Alt+F4·작업 표시줄)가 끝내지 않고 먼저 묻는다(design.md "닫으려 하면 묻는다").
        // UAC에 답하기 전에는 요청이 끝날 때까지 기존 창을 유지한다.
        if (has_unsaved_dialog() || state_.elevation_pending)
            frame->close = [] { return luil::make_app_action(window_close_request_intent {}); };
        if (state_.modal == modal_kind::deleting)
        {
            const float value { state_.deleting.total > 0 ? static_cast<float>(state_.deleting.completed) / static_cast<float>(state_.deleting.total) : 0.0f };
            frame->taskbar.progress = { .state = luil::taskbar_progress_state::normal, .value = value };
        }
        else if (state_.stage == app_stage::scanning)
        {
            frame->taskbar.progress = { .state = luil::taskbar_progress_state::indeterminate };
        }
        if (bar != nullptr)
        {
            for (luil::ui_popup& popup : build_menu_bar_popups(state_, *bar, scale, { 0.0f, 0.0f, width, height }))
                frame->popups.push_back(std::move(popup));
        }
        if (std::optional<luil::ui_popup> menu { build_node_menu(state_, *frame->tree, scale) }; menu.has_value())
            frame->popups.push_back(std::move(*menu));
        if (std::optional<luil::ui_popup> path { build_path_menu(state_, *frame->tree, scale) }; path.has_value())
            frame->popups.push_back(std::move(*path));
        if (std::optional<luil::ui_popup> sort { build_sidebar_sort_menu(state_, *frame->tree, scale) }; sort.has_value())
            frame->popups.push_back(std::move(*sort));
        if (std::optional<luil::ui_popup> filter { build_filter_menu(state_, *frame->tree, scale) }; filter.has_value())
            frame->popups.push_back(std::move(*filter));
        if (std::optional<luil::ui_popup> columns { build_column_menu(state_, scale) }; columns.has_value())
            frame->popups.push_back(std::move(*columns));
        if (std::optional<luil::ui_popup> palette { build_command_palette(state_, width / scale, top / scale, scale) }; palette.has_value())
            frame->popups.push_back(std::move(*palette));
        if (state_.focus_revision > 0)
        {
            if (state_.focus_target == u8"palette" && state_.palette_open)
                frame->focus = luil::focus_request { .id = state_.focus_revision, .surface = std::u8string { palette_popup_id }, .target = { luil::ui_element_kind::command_palette_search, std::u8string { palette_popup_id } } };
            else if (state_.focus_target == u8"search")
                frame->focus = luil::focus_request { .id = state_.focus_revision, .target = { kind_search_input, std::u8string { search_input_owner } } };
            else if (state_.focus_target == u8"rules-pattern" && state_.rules.has_value())
                frame->focus = luil::focus_request { .id = state_.focus_revision, .target = { kind_rules_pattern, std::u8string { rules_pattern_owner } } };
            else if (state_.focus_target == u8"rules-name" && state_.rules.has_value())
                frame->focus = luil::focus_request { .id = state_.focus_revision, .target = { kind_rules_name, u8"rules-name" } };
            else if (state_.focus_target == u8"quick-note" && state_.quick.has_value())
                frame->focus = luil::focus_request { .id = state_.focus_revision, .target = { kind_quick_note, std::u8string { quick_note_owner } } };
            else if (state_.focus_target == u8"help-search" && state_.modal == modal_kind::help && state_.help.has_value())
                frame->focus = luil::focus_request { .id = state_.focus_revision, .target = { kind_help_search, std::u8string { help_search_owner } } };
            else if (state_.focus_target == u8"help-tab" && state_.modal == modal_kind::help && state_.help.has_value())
            {
                const help_tab tab { state_.help->tab };
                const std::u8string key { tab == help_tab::judgment ? u8"judgment" : (tab == help_tab::about ? u8"about" : u8"shortcuts") };
                frame->focus = luil::focus_request { .id = state_.focus_revision, .target = { luil::ui_element_kind::tab, key } };
            }
            else if (state_.focus_target == u8"quick-pattern" && state_.quick.has_value())
                frame->focus = luil::focus_request { .id = state_.focus_revision, .target = { kind_quick_pattern, std::u8string { quick_pattern_owner } } };
            else if (state_.focus_target == u8"result" && state_.modal == modal_kind::none)
            {
                // 결과 카드의 첫 동작(다시 스캔 → 닫기)이다. 둘 다 꺼졌으면(다시 스캔 중) 메인 화면의 자리 차례로 간다.
                std::vector<luil::ui_element_id> ids { { kind_button, u8"result-rescan" }, { kind_button, u8"result-close" } };
                for (const luil::ui_element_id& id : dialog_defaults(modal_kind::none))
                    ids.push_back(id);
                for (const luil::ui_element_id& id : ids)
                {
                    const luil::ui_element* const element { frame->tree->find(id) };
                    if (element != nullptr && element->focusable() && focusable(*frame->tree, id))
                    {
                        frame->focus = luil::focus_request { .id = state_.focus_revision, .target = id };
                        break;
                    }
                }
            }
            else if (state_.focus_target == u8"dialog-return" && state_.modal == modal_kind::none)
            {
                // 닫힌 뒤의 tree에서 초점을 받을 수 있는 첫 자리다. 연 자리가 사라졌거나 꺼졌으면 다음 자리로 간다.
                for (const luil::ui_element_id& id : state_.dialog_return)
                {
                    const luil::ui_element* const element { frame->tree->find(id) };
                    if (element != nullptr && element->focusable() && focusable(*frame->tree, id))
                    {
                        frame->focus = luil::focus_request { .id = state_.focus_revision, .target = id };
                        break;
                    }
                }
            }
            else if (const std::optional<luil::ui_element_id> pane { pane_focus_id(state_.focus_target) }; pane.has_value() && state_.modal == modal_kind::none)
                frame->focus = luil::focus_request { .id = state_.focus_revision, .target = *pane };
        }
        return frame;
    }

    void cleaner_driver::open_rules(const rules_tab tab, const std::u8string_view select)
    {
        // 한 번에 모달 하나다. 삭제 확인·삭제 중에는 열지 않고, 설정은 닫고 연다(초안은 버린다).
        if (state_.modal == modal_kind::confirm_delete || state_.modal == modal_kind::deleting)
            return;
        if (state_.modal == modal_kind::quick_rule)
        {
            end_quick();
            // 빠른 지정이 창 닫기를 묻던 중이었으면 그 물음은 끝났다. 표시가 남으면 규칙·예외 관리의 평범한 닫기가 앱을 끈다.
            exit_after_close_ = false;
        }
        // 설정에서 왔으면 설정을 닫는 길(close_settings)로 닫는다. 그 자리에서 모달만 바꾸면 설정 안의 저장 실패 막대가
        // 사라지면서 [재시도] 알림으로도 넘어가지 않는다.
        if (state_.modal == modal_kind::settings)
            close_settings();
        // 도움말의 "기본 규칙 보기"에서 왔다. 읽는 화면이라 닫기만 한다.
        if (state_.modal == modal_kind::help)
            close_help();
        state_.menu.reset();
        state_.palette_open = false;
        state_.menu_bar = {};
        state_.menu_bar_submenu.clear();
        if (state_.modal != modal_kind::rules || state_.rules.has_value() == false)
        {
            rules_editor_state editor {};
            editor.draft = state_.settings.user_rules;
            if (editor.draft.rules.empty() == false)
                editor.selected_rule = editor.draft.rules.front().id;
            if (editor.draft.exclusions.empty() == false)
                editor.selected_exclusion = editor.draft.exclusions.front().id;
            editor.selected_builtin = builtin_rule_ids().front();
            state_.rules = std::move(editor);
            state_.modal = modal_kind::rules;
            preview_generation_ = 0;
            schedule_rules_preview(true);
        }
        rules_editor_state& editor { *state_.rules };
        editor.tab = tab;
        last_rules_tab_ = tab;
        editor.confirm_close = false;
        if (select.empty() == false)
        {
            if (tab == rules_tab::conditions && find_user_rule(editor.draft, select) != nullptr)
                editor.selected_rule = std::u8string { select };
            else if (tab == rules_tab::exclusions && find_user_exclusion(editor.draft, select) != nullptr)
                editor.selected_exclusion = std::u8string { select };
            else if (tab == rules_tab::builtin && find_rule(select) != nullptr)
                editor.selected_builtin = std::u8string { select };
        }
        refill_rules_fields();
    }

    void cleaner_driver::request_drive_space()
    {
        if (state_.workspace_path.empty())
            return;
        drive_reader_.request({ .generation = ++drive_generation_, .path = to_wide(state_.workspace_path) });
    }

    void cleaner_driver::finish_drive_space(const drive_space_finished_intent& finished)
    {
        // 다른 곳을 열었거나 더 새 요청이 있다. 늦게 온 값은 버린다.
        if (finished.generation != drive_generation_ || state_.workspace_path.empty())
            return;
        state_.drive = finished.space;
    }

    bool cleaner_driver::dispatch_rules(const luil::app_message& message)
    {
        if (const auto* const finished { message.get<rules_preview_finished_intent>() }; finished != nullptr)
        {
            finish_rules_preview(*finished);
            return true;
        }
        // 규칙 창을 여는 링크(상세 카드·표의 "산출물 조건 추가…")는 모달 아래 화면에 있어 낡은 frame·UIA로도 온다. 설정 대화상자의
        // 관리 링크와 이미 떠 있는 규칙 창의 탭 바꾸기만 받는다. 빠른 지정이 떠 있으면 쓴 글을 묻지 않고 버리고, 창 닫기를 묻는 중이면
        // 물음만 거둬 다음 평범한 저장이 앱을 끈다(exit_after_close_).
        const bool accepts_open {
            state_.modal == modal_kind::none
            || state_.modal == modal_kind::settings
            || (state_.modal == modal_kind::rules && state_.rules.has_value() && state_.rules->confirm_close == false)
        };
        if (const auto* const open { message.get<open_rules_intent>() }; open != nullptr)
        {
            if (accepts_open)
                open_rules(open->tab, open->select);
            return true;
        }
        if (const auto* const open { message.get<open_rules_with_draft_intent>() }; open != nullptr)
        {
            if (accepts_open == false)
                return true;
            if (open->rule.has_value())
            {
                open_rules(rules_tab::conditions, {});
                if (state_.rules.has_value())
                    add_rule_from(*open->rule);
            }
            else if (open->exclusion.has_value())
            {
                open_rules(rules_tab::exclusions, {});
                if (state_.rules.has_value())
                    add_exclusion_from(*open->exclusion);
            }
            else
            {
                open_rules(rules_tab::conditions, {});
            }
            return true;
        }
        // 아래는 대화상자 안의 조작이다. 떠 있지 않으면(늦게 온 메시지) 버린다.
        const bool open { state_.modal == modal_kind::rules && state_.rules.has_value() };
        if (const auto* const close { message.get<rules_close_intent>() }; close != nullptr)
        {
            if (open)
                close_rules(close->close);
            settle_window_close();
            return true;
        }
        if (const auto* const tab { message.get<rules_tab_intent>() }; tab != nullptr)
        {
            if (open && state_.rules->tab != tab->tab)
            {
                state_.rules->tab = tab->tab;
                last_rules_tab_ = tab->tab;
                state_.rules->list_scroll = 0.0f;
                state_.rules->preview_scroll = 0.0f;
                state_.rules->form_scroll = 0.0f;
                refill_rules_fields();
            }
            return true;
        }
        if (const auto* const select { message.get<rules_select_intent>() }; select != nullptr)
        {
            if (open)
                select_rules_item(select->tab, select->id);
            return true;
        }
        if (const auto* const add { message.get<rules_add_intent>() }; add != nullptr)
        {
            if (open)
                add_rules_item(add->tab);
            return true;
        }
        if (const auto* const pick { message.get<rules_pick_folder_intent>() }; pick != nullptr)
        {
            if (open)
                pick_exclusion_folder(pick->new_item);
            return true;
        }
        if (const auto* const move { message.get<rules_move_intent>() }; move != nullptr)
        {
            if (open && state_.rules->tab == rules_tab::conditions && move_user_rule(state_.rules->draft, state_.rules->selected_rule, move->delta))
                rules_changed();
            return true;
        }
        if (message.get<rules_duplicate_intent>() != nullptr)
        {
            if (open)
                duplicate_rules_item();
            return true;
        }
        if (message.get<rules_delete_intent>() != nullptr)
        {
            if (open)
                delete_rules_item();
            return true;
        }
        if (const auto* const enabled { message.get<rules_set_enabled_intent>() }; enabled != nullptr)
        {
            if (open)
                set_rules_enabled(*enabled);
            return true;
        }
        if (const auto* const toggle { message.get<rules_toggle_selected_intent>() }; toggle != nullptr)
        {
            if (open == false || toggle->tab != state_.rules->tab)
                return true;
            // 지금 고른 항목과 지금 값을 읽어 뒤집는다(그린 때의 값이 아니다).
            const rules_editor_state& editor { *state_.rules };
            if (toggle->tab == rules_tab::conditions)
            {
                if (const user_artifact_rule* const rule { find_user_rule(editor.draft, editor.selected_rule) }; rule != nullptr)
                    set_rules_enabled({ .tab = toggle->tab, .id = rule->id, .enabled = rule->enabled == false });
            }
            else if (toggle->tab == rules_tab::exclusions)
            {
                if (const user_exclusion* const exclusion { find_user_exclusion(editor.draft, editor.selected_exclusion) }; exclusion != nullptr)
                    set_rules_enabled({ .tab = toggle->tab, .id = exclusion->id, .enabled = exclusion->enabled == false });
            }
            else if (editor.selected_builtin.empty() == false)
            {
                const bool off { std::ranges::find(editor.draft.disabled_rules, editor.selected_builtin) != editor.draft.disabled_rules.end() };
                set_rules_enabled({ .tab = toggle->tab, .id = editor.selected_builtin, .enabled = off });
            }
            return true;
        }
        if (message.get<rules_pattern_left_intent>() != nullptr)
        {
            if (open)
                state_.rules->pattern_checked = true;
            return true;
        }
        if (const auto* const kind { message.get<rules_set_kind_intent>() }; kind != nullptr)
        {
            if (open == false)
                return true;
            // 맞출 것을 고르는 것은 다 친 뒤의 일이다. 바뀐 종류로 생긴 오류(이름에 \)는 바로 보인다.
            state_.rules->pattern_checked = true;
            if (user_artifact_rule* const rule { state_.rules->tab == rules_tab::conditions ? selected_rule() : nullptr }; rule != nullptr)
            {
                if (rule->kind != kind->kind)
                {
                    rule->kind = kind->kind;
                    // 폴더 이름 칸에 붙여 넣은 절대 경로를 "상대 경로로 바꾸기"로 옮기면 그때 작업 영역 기준으로 바꾼다(붙여 넣기와 같은 규칙).
                    if (rule->kind == user_match_kind::relative_path)
                    {
                        relativize_rules_pattern(*rule);
                        rule->pattern = state_.rules->pattern.text;
                    }
                    rules_changed();
                }
            }
            else if (user_exclusion* const exclusion { state_.rules->tab == rules_tab::exclusions ? selected_exclusion() : nullptr }; exclusion != nullptr)
            {
                if (exclusion->kind != kind->kind)
                {
                    exclusion->kind = kind->kind;
                    rules_changed();
                }
            }
            return true;
        }
        if (const auto* const scope { message.get<rules_set_scope_intent>() }; scope != nullptr)
        {
            if (open)
                set_rules_scope(scope->this_workspace);
            return true;
        }
        if (const auto* const category { message.get<rules_set_category_intent>() }; category != nullptr)
        {
            if (open == false)
                return true;
            state_.rules->category_open = false;
            if (user_artifact_rule* const rule { selected_rule() }; rule != nullptr && rule->category != category->category)
            {
                rule->category = category->category;
                rules_changed();
            }
            return true;
        }
        if (const auto* const grade { message.get<rules_set_grade_intent>() }; grade != nullptr)
        {
            if (user_artifact_rule* const rule { open ? selected_rule() : nullptr }; rule != nullptr && rule->grade != grade->grade)
            {
                rule->grade = grade->grade;
                rules_changed();
            }
            return true;
        }
        if (const auto* const cost { message.get<rules_set_cost_intent>() }; cost != nullptr)
        {
            if (user_artifact_rule* const rule { open ? selected_rule() : nullptr }; rule != nullptr && rule->cost != cost->cost)
            {
                rule->cost = cost->cost;
                rules_changed();
            }
            return true;
        }
        if (const auto* const checked { message.get<rules_set_default_checked_intent>() }; checked != nullptr)
        {
            if (user_artifact_rule* const rule { open ? selected_rule() : nullptr }; rule != nullptr && rule->default_checked != checked->checked)
            {
                rule->default_checked = checked->checked;
                rules_changed();
            }
            return true;
        }
        if (const auto* const category_open { message.get<rules_category_open_intent>() }; category_open != nullptr)
        {
            if (open)
            {
                state_.rules->category_open = category_open->open;
                state_.rules->add_menu_open = false;
            }
            return true;
        }
        if (const auto* const add_menu { message.get<rules_add_menu_intent>() }; add_menu != nullptr)
        {
            if (open)
            {
                state_.rules->add_menu_open = add_menu->open;
                state_.rules->category_open = false;
            }
            return true;
        }
        if (const auto* const add_choice { message.get<rules_add_menu_select_intent>() }; add_choice != nullptr)
        {
            if (open == false)
                return true;
            state_.rules->add_menu_open = false;
            if (add_choice->key == u8"pick")
                pick_exclusion_folder(true);
            else if (add_choice->key == u8"pattern")
                add_rules_item(rules_tab::exclusions);
            return true;
        }
        if (const auto* const filter { message.get<rules_builtin_filter_intent>() }; filter != nullptr)
        {
            if (open && (filter->filter == u8"all" || filter->filter == u8"on" || filter->filter == u8"off"))
            {
                state_.rules->builtin_filter = filter->filter;
                state_.rules->builtin_scroll = 0.0f;
            }
            return true;
        }
        if (message.get<rules_enable_all_builtin_intent>() != nullptr)
        {
            if (open && state_.rules->draft.disabled_rules.empty() == false)
            {
                state_.rules->draft.disabled_rules.clear();
                rules_changed();
            }
            return true;
        }
        if (const auto* const reveal { message.get<rules_reveal_intent>() }; reveal != nullptr)
        {
            if (open)
                reveal_rules_row(reveal->key);
            return true;
        }
        if (const auto* const sort { message.get<rules_builtin_sort_intent>() }; sort != nullptr)
        {
            if (open == false)
                return true;
            rules_editor_state& editor { *state_.rules };
            // 같은 열을 다시 누르면 차례를 뒤집는다. 처음 누르면 글은 오름차순, 잡은 크기는 큰 것부터다.
            if (editor.builtin_sort == sort->column)
            {
                editor.builtin_descending = !editor.builtin_descending;
            }
            else
            {
                editor.builtin_sort = sort->column;
                editor.builtin_descending = sort->column == u8"caught";
            }
            editor.builtin_scroll = 0.0f;
            return true;
        }
        if (message.get<rules_undo_delete_intent>() != nullptr)
        {
            if (open)
                undo_rules_delete();
            return true;
        }
        if (message.get<rules_focus_name_intent>() != nullptr)
        {
            if (open && state_.rules->tab != rules_tab::builtin)
            {
                state_.focus_target = state_.rules->tab == rules_tab::conditions ? u8"rules-name" : u8"rules-pattern";
                ++state_.focus_revision;
            }
            return true;
        }
        if (const auto* const scroll { message.get<rules_scroll_intent>() }; scroll != nullptr)
        {
            if (open == false)
                return true;
            float* offset { &state_.rules->list_scroll };
            if (scroll->target == rules_scroll_target::preview)
                offset = &state_.rules->preview_scroll;
            else if (scroll->target == rules_scroll_target::builtin)
                offset = &state_.rules->builtin_scroll;
            else if (scroll->target == rules_scroll_target::form)
                offset = &state_.rules->form_scroll;
            *offset = std::max(0.0f, scroll->absolute ? scroll->delta : *offset + scroll->delta);
            return true;
        }
        return false;
    }

    void cleaner_driver::set_rules_enabled(const rules_set_enabled_intent& enabled)
    {
        user_rule_set& draft { state_.rules->draft };
        if (enabled.tab == rules_tab::conditions)
        {
            const auto found { std::ranges::find_if(draft.rules, [&enabled](const user_artifact_rule& rule) { return rule.id == enabled.id; }) };
            if (found != draft.rules.end() && found->enabled != enabled.enabled)
            {
                found->enabled = enabled.enabled;
                rules_changed();
            }
            return;
        }
        if (enabled.tab == rules_tab::exclusions)
        {
            const auto found { std::ranges::find_if(draft.exclusions, [&enabled](const user_exclusion& exclusion) { return exclusion.id == enabled.id; }) };
            if (found != draft.exclusions.end() && found->enabled != enabled.enabled)
            {
                found->enabled = enabled.enabled;
                rules_changed();
            }
            return;
        }
        // 보호(P) 규칙은 끌 수 없다. 스위치 자리에 자물쇠를 두지만 UIA·키로 와도 여기서 거른다.
        if (can_disable_builtin_rule(enabled.id) == false)
            return;
        const auto found { std::ranges::find(draft.disabled_rules, enabled.id) };
        if (enabled.enabled && found != draft.disabled_rules.end())
        {
            draft.disabled_rules.erase(found);
            rules_changed();
        }
        else if (enabled.enabled == false && found == draft.disabled_rules.end())
        {
            draft.disabled_rules.push_back(enabled.id);
            rules_changed();
        }
    }

    void cleaner_driver::set_rules_scope(const bool this_workspace)
    {
        const std::u8string workspace { this_workspace ? scope_workspace() : std::u8string {} };
        // 이미 묶인 범위는 그대로 둔다("이 작업 영역"을 다시 눌러도 다른 작업 영역으로 옮겨 가지 않는다).
        const auto next_of = [this_workspace, &workspace](const std::u8string& current)
        {
            return this_workspace && current.empty() == false ? current : workspace;
        };
        if (user_artifact_rule* const rule { state_.rules->tab == rules_tab::conditions ? selected_rule() : nullptr }; rule != nullptr)
        {
            const std::u8string next { next_of(rule->workspace) };
            if (rule->workspace != next)
            {
                rule->workspace = next;
                rules_changed();
            }
        }
        else if (user_exclusion* const exclusion { state_.rules->tab == rules_tab::exclusions ? selected_exclusion() : nullptr }; exclusion != nullptr)
        {
            // 범위가 연 폴더 자신인 예외(작업 영역 루트·품은 폴더)는 풀지 않는다. 패턴이 연 폴더 기준이라 "모든 작업 영역"이 되면
            // 그 작업 영역을 따로 열 때 보호가 풀린다(exclusion_scope_locked). 화면은 바꾸기 링크를 숨긴다.
            if (exclusion_scope_locked(state_, *exclusion))
                return;
            const std::u8string next { next_of(exclusion->workspace) };
            if (exclusion->workspace != next)
            {
                exclusion->workspace = next;
                rules_changed();
            }
        }
    }

    void cleaner_driver::reveal_rules_row(const std::u8string& key)
    {
        // 저장하지 않은 변경이 있으면 누를 수 없다(줄은 저장된 판정이 아니라 사본의 것이다).
        if (count_rule_changes(state_.settings.user_rules, state_.rules->draft) != 0)
            return;
        if (state_.result == nullptr || state_.stage != app_stage::main || node_exists(*state_.result, key) == false)
            return;
        end_rules();
        // 확대한 자리 밖이면 루트로 돌아가야 크기 지도에 그 칸이 선다.
        const bool inside_zoom { state_.zoom.empty()
            || key == state_.zoom
            || (key.starts_with(state_.zoom) && key.size() > state_.zoom.size() && key[state_.zoom.size()] == u8'\\')
        };
        if (inside_zoom == false)
            set_zoom({});
        // 표 선택도 이 하나로 접힌다(handle 끝의 sync_table_to_selected).
        state_.selected = key;
    }

    void cleaner_driver::close_rules(const rules_close close)
    {
        rules_editor_state& editor { *state_.rules };
        switch (close)
        {
        case rules_close::save:
            save_rules();
            return;
        case rules_close::cancel:
            // 바꾼 것이 있으면 먼저 묻는다. 묻는 중에 한 번 더 오면(Esc 두 번) 묻는 상자의 취소다.
            if (editor.confirm_close)
            {
                editor.confirm_close = false;
                return;
            }
            // 손대지 않은 새 빈 항목(추가하자마자 닫기)만 있으면 묻지 않고 버린다. 물으면 "패턴 오류가 있어 저장할 수 없습니다"가 뜬다.
            if (count_rule_changes(state_.settings.user_rules, without_blank_new_items(state_.settings.user_rules, editor.draft)) != 0)
            {
                editor.confirm_close = true;
                editor.category_open = false;
                editor.add_menu_open = false;
                return;
            }
            end_rules();
            return;
        case rules_close::discard:
            end_rules();
            return;
        case rules_close::keep:
            editor.confirm_close = false;
            return;
        }
    }

    void cleaner_driver::end_rules()
    {
        state_.rules.reset();
        if (state_.modal == modal_kind::rules)
            state_.modal = modal_kind::none;
        previewer_.cancel();
        preview_due_.reset();
        preview_generation_ = 0;
        // 예외 폴더 고르기가 떠 있던 채 닫혔다. 늦게 온 결과가 "작업 영역 열기"로 흐르지 않게 요청 자체를 거둔다
        // (dispatch는 id가 맞는 요청이 있을 때만 결과를 받는다).
        if (dialog_for_exclusion_)
            state_.file_dialog.reset();
        dialog_for_exclusion_ = false;
        dialog_new_exclusion_ = false;
        if (state_.focus_target == u8"rules-pattern" || state_.focus_target == u8"rules-name")
            state_.focus_target.clear();
    }

    void cleaner_driver::save_rules()
    {
        rules_editor_state& editor { *state_.rules };
        editor.confirm_close = false;
        std::u8string first_error {};
        if (count_pattern_errors(editor.draft, &first_error) > 0)
        {
            // 저장을 누른 뒤부터는 빈 패턴도 오류로 보이고, 첫 오류 항목으로 간다.
            editor.reveal_errors = true;
            editor.pattern_checked = true;
            if (first_error.starts_with(u8"US-"))
                select_rules_item(rules_tab::conditions, first_error);
            else
                select_rules_item(rules_tab::exclusions, first_error);
            editor.tab = first_error.starts_with(u8"US-") ? rules_tab::conditions : rules_tab::exclusions;
            refill_rules_fields();
            return;
        }
        const user_rule_set before { state_.settings.user_rules };
        if (count_rule_changes(before, editor.draft) == 0)
        {
            end_rules();
            return;
        }
        // 먼저 파일에 쓴다. 쓰지 못하면 대화상자와 사본을 그대로 두고 꼬리에 알린다(바꾼 것을 잃지 않는다).
        std::u8string error {};
        if (commit_rules(editor.draft, tr(u8"driver.saved"), {}, {}, &error) == false)
        {
            editor.save_error = std::move(error);
            return;
        }
        end_rules();
    }

    bool cleaner_driver::commit_rules(const user_rule_set& next_rules, std::u8string toast_text, std::u8string undone_text, std::u8string count_id, std::u8string* const error)
    {
        saved_settings next { state_.settings };
        next.user_rules = next_rules;
        // 작업 영역 루트·품은 폴더를 가리켜 범위가 묶인 예외에 표시와 기준 폴더를 적는다. 다음에 연 폴더를 작업 영역 하나로 열거나
        // 그 부모를 폴더 열기로 열어도(추론이 닿지 않는 곳) 범위를 풀 수 없게 한다.
        mark_locked_exclusions(state_, state_.settings.user_rules, next.user_rules);
        // 읽지 못한 원본을 덮지 않는다(settings_write_blocked_). 이번 실행의 메모리에만 둔다 — 시작 알림이 저장하지 않는다고 말했다.
        if (options_.settings_path.empty() == false && settings_write_blocked_ == false)
        {
            std::u8string reason {};
            if (settings_file_.save(options_.settings_path, next, &reason) == false)
            {
                if (error != nullptr)
                    *error = tr(u8"driver.save_failed", { { u8"error", reason.empty() ? tr(u8"driver.unknown_detail") : reason } });
                return false;
            }
        }
        rules_undo undo {
            .disabled_rules = state_.settings.user_rules.disabled_rules
            , .rules = state_.settings.user_rules
            , .checked = state_.checked
            , .manual_checks = state_.manual_checks
            , .suspects = state_.rows != nullptr ? suspect_keys(*state_.rows) : std::set<std::u8string> {}
            , .undone_text = std::move(undone_text)
        };
        // 앞선 되돌리기(저장·빠른 지정·기본 규칙·기본 체크·묶음 체크)는 이 변경 전의 규칙·체크를 든다. 누르면 이 저장까지
        // 덮으므로 거둔다. 앞 알림은 글만 남긴다.
        retire_check_undos();
        judgment_pending_.reset();
        state_.settings = std::move(next);
        state_.settings_save_error.clear();
        std::erase_if(state_.toasts, [](const app_toast& toast) { return toast.action == toast_action::retry_save; });
        undo.toast = push_toast(toast_text, luil::ui_severity::success, tr(u8"driver.undo"), toast_action::undo_rules_save, toast_with_action);
        const std::uint64_t toast { undo.toast };
        // 저장이 막힌 실행이다(settings_write_blocked_). 바꾼 규칙이 이 실행의 메모리에만 있다고 말한다.
        if (settings_write_blocked_)
            push_toast(std::u8string { settings_unsaved_toast_text() }, luil::ui_severity::warning, {}, toast_action::none, toast_long);
        state_.rule_undos.push_back(std::move(undo));
        if (state_.stage == app_stage::main && state_.result != nullptr && state_.rows != nullptr)
        {
            // 다시 스캔하지 않고 판정만 다시 한다. 판정이 그대로인 행의 손 체크는 carry_checks가 지킨다.
            saved_rules_toast_ = toast;
            saved_rules_count_id_ = std::move(count_id);
            saved_rules_text_ = std::move(toast_text);
            saved_rules_candidates_.clear();
            for (const artifact_row& row : *state_.rows)
            {
                if (row.checkable)
                    saved_rules_candidates_.insert(row.key);
            }
            reclassify();
        }
        return true;
    }

    void cleaner_driver::undo_rules_save(const std::uint64_t toast)
    {
        undo_builtin_rules(toast);
    }

    user_artifact_rule* cleaner_driver::selected_rule()
    {
        if (state_.rules.has_value() == false)
            return nullptr;
        rules_editor_state& editor { *state_.rules };
        const auto found { std::ranges::find_if(editor.draft.rules, [&editor](const user_artifact_rule& rule) { return rule.id == editor.selected_rule; }) };
        return found == editor.draft.rules.end() ? nullptr : &*found;
    }

    user_exclusion* cleaner_driver::selected_exclusion()
    {
        if (state_.rules.has_value() == false)
            return nullptr;
        rules_editor_state& editor { *state_.rules };
        const auto found { std::ranges::find_if(editor.draft.exclusions, [&editor](const user_exclusion& exclusion) { return exclusion.id == editor.selected_exclusion; }) };
        return found == editor.draft.exclusions.end() ? nullptr : &*found;
    }

    void cleaner_driver::refill_rules_fields()
    {
        if (state_.rules.has_value() == false)
            return;
        rules_editor_state& editor { *state_.rules };
        const auto fill = [](luil::text::text_edit_state& field, const std::u8string& text)
        {
            field = {};
            field.text = text;
            field.caret = text.size();
            field.anchor = text.size();
        };
        if (editor.tab == rules_tab::conditions)
        {
            const user_artifact_rule* const rule { selected_rule() };
            fill(editor.name, rule != nullptr ? rule->name : std::u8string {});
            fill(editor.pattern, rule != nullptr ? rule->pattern : std::u8string {});
        }
        else if (editor.tab == rules_tab::exclusions)
        {
            const user_exclusion* const exclusion { selected_exclusion() };
            fill(editor.pattern, exclusion != nullptr ? exclusion->pattern : std::u8string {});
            fill(editor.note, exclusion != nullptr ? exclusion->note : std::u8string {});
        }
        editor.composition.reset();
        editor.category_open = false;
        editor.add_menu_open = false;
        // 고른 항목의 저장된 패턴은 이미 다 친 것이라 오류를 바로 보인다(파일에서 읽은 잘못된 패턴 등). 새 빈 항목은 아직 치지 않았다.
        editor.pattern_checked = editor.pattern.text.empty() == false;
    }

    void cleaner_driver::select_rules_item(const rules_tab tab, const std::u8string_view id)
    {
        rules_editor_state& editor { *state_.rules };
        if (tab == rules_tab::conditions && find_user_rule(editor.draft, id) != nullptr)
            editor.selected_rule = std::u8string { id };
        else if (tab == rules_tab::exclusions && find_user_exclusion(editor.draft, id) != nullptr)
            editor.selected_exclusion = std::u8string { id };
        else if (tab == rules_tab::builtin && find_rule(id) != nullptr)
            editor.selected_builtin = std::u8string { id };
        else
            return;
        if (tab == editor.tab)
        {
            editor.preview_scroll = 0.0f;
            editor.form_scroll = 0.0f;
            refill_rules_fields();
        }
    }

    void cleaner_driver::add_rules_item(const rules_tab tab)
    {
        if (state_.rules.has_value() == false)
            return;
        if (tab == rules_tab::conditions)
        {
            // 새 조건은 폴더 이름 · 중간 산출물 · 후보(H) · 재빌드(R1)이고(design.md 조건 폼의 기본값) 처음부터 체크한다 —
            // 시안(Rules·QuickRule)의 체크 상자가 켜진 모양이고, 빠른 지정의 기본값(design.md 빠른 지정 "처음부터 체크 켜짐")과 같다.
            // 같은 조건이 어느 길로 만드냐에 따라 체크가 다르면 안 된다.
            user_artifact_rule rule {};
            rule.default_checked = true;
            add_rule_from(std::move(rule));
        }
        else if (tab == rules_tab::exclusions)
        {
            // 새 예외는 상대 경로이고 범위는 이 작업 영역이다 — 상대 경로는 그 작업 영역 루트 기준이기 때문이다.
            user_exclusion exclusion {};
            exclusion.kind = user_match_kind::relative_path;
            exclusion.workspace = scope_workspace();
            add_exclusion_from(std::move(exclusion));
        }
    }

    void cleaner_driver::add_rule_from(user_artifact_rule rule)
    {
        rules_editor_state& editor { *state_.rules };
        rule.id = fresh_rule_id(state_.settings.user_rules, editor);
        editor.selected_rule = rule.id;
        editor.draft.rules.push_back(std::move(rule));
        editor.tab = rules_tab::conditions;
        refill_rules_fields();
        rules_changed();
        state_.focus_target = u8"rules-pattern";
        ++state_.focus_revision;
    }

    void cleaner_driver::add_exclusion_from(user_exclusion exclusion)
    {
        rules_editor_state& editor { *state_.rules };
        exclusion.id = fresh_exclusion_id(state_.settings.user_rules, editor);
        editor.selected_exclusion = exclusion.id;
        editor.draft.exclusions.push_back(std::move(exclusion));
        editor.tab = rules_tab::exclusions;
        refill_rules_fields();
        rules_changed();
        state_.focus_target = u8"rules-pattern";
        ++state_.focus_revision;
    }

    void cleaner_driver::duplicate_rules_item()
    {
        rules_editor_state& editor { *state_.rules };
        if (editor.tab == rules_tab::conditions)
        {
            const auto at { std::ranges::find_if(editor.draft.rules, [&editor](const user_artifact_rule& item) { return item.id == editor.selected_rule; }) };
            if (at == editor.draft.rules.end())
                return;
            user_artifact_rule copy { *at };
            copy.id = fresh_rule_id(state_.settings.user_rules, editor);
            if (copy.name.empty() == false)
                copy.name += tr(u8"driver.copy_suffix");
            editor.selected_rule = copy.id;
            editor.draft.rules.insert(at + 1, std::move(copy));
        }
        else if (editor.tab == rules_tab::exclusions)
        {
            const auto at { std::ranges::find_if(editor.draft.exclusions, [&editor](const user_exclusion& item) { return item.id == editor.selected_exclusion; }) };
            if (at == editor.draft.exclusions.end())
                return;
            user_exclusion copy { *at };
            copy.id = fresh_exclusion_id(state_.settings.user_rules, editor);
            editor.selected_exclusion = copy.id;
            editor.draft.exclusions.insert(at + 1, std::move(copy));
        }
        else
        {
            return;
        }
        refill_rules_fields();
        rules_changed();
    }

    void cleaner_driver::delete_rules_item()
    {
        rules_editor_state& editor { *state_.rules };
        // 지운 뒤 고를 것은 같은 자리의 다음 항목, 없으면 앞 항목이다.
        const auto next_of = [](const auto& list, const std::ptrdiff_t index) -> std::u8string
        {
            if (list.empty())
                return {};
            const std::ptrdiff_t last { static_cast<std::ptrdiff_t>(list.size()) - 1 };
            return list[static_cast<std::size_t>(std::min(index, last))].id;
        };
        if (editor.tab == rules_tab::conditions)
        {
            const auto found { std::ranges::find_if(editor.draft.rules, [&editor](const user_artifact_rule& rule) { return rule.id == editor.selected_rule; }) };
            if (found == editor.draft.rules.end())
                return;
            const std::ptrdiff_t index { found - editor.draft.rules.begin() };
            editor.deleted = rules_deleted_item {
                .tab = rules_tab::conditions
                , .rule = *found
                , .index = static_cast<std::size_t>(index)
                , .until = std::chrono::steady_clock::now() + rules_delete_undo_duration
            };
            editor.draft.rules.erase(found);
            editor.selected_rule = next_of(editor.draft.rules, index);
        }
        else if (editor.tab == rules_tab::exclusions)
        {
            const auto found { std::ranges::find_if(editor.draft.exclusions, [&editor](const user_exclusion& exclusion) { return exclusion.id == editor.selected_exclusion; }) };
            if (found == editor.draft.exclusions.end())
                return;
            const std::ptrdiff_t index { found - editor.draft.exclusions.begin() };
            editor.deleted = rules_deleted_item {
                .tab = rules_tab::exclusions
                , .exclusion = *found
                , .index = static_cast<std::size_t>(index)
                , .until = std::chrono::steady_clock::now() + rules_delete_undo_duration
            };
            editor.draft.exclusions.erase(found);
            editor.selected_exclusion = next_of(editor.draft.exclusions, index);
        }
        else
        {
            return;
        }
        refill_rules_fields();
        rules_changed();
    }

    void cleaner_driver::undo_rules_delete()
    {
        rules_editor_state& editor { *state_.rules };
        if (editor.deleted.has_value() == false)
            return;
        rules_deleted_item deleted { std::move(*editor.deleted) };
        editor.deleted.reset();
        // 새 항목은 지운 항목의 ID를 피해 정한다(fresh_rule_id). 그래도 겹치면(낡은 상태) 새 ID를 준다 — 같은 ID가 둘이면
        // 둘째 것은 고를 수도 고칠 수도 없고 설정 파일에 둘 다 쓰인다.
        if (deleted.rule.has_value() && find_user_rule(editor.draft, deleted.rule->id) != nullptr)
            deleted.rule->id = fresh_rule_id(state_.settings.user_rules, editor);
        if (deleted.exclusion.has_value() && find_user_exclusion(editor.draft, deleted.exclusion->id) != nullptr)
            deleted.exclusion->id = fresh_exclusion_id(state_.settings.user_rules, editor);
        if (deleted.rule.has_value())
        {
            const std::size_t index { std::min(deleted.index, editor.draft.rules.size()) };
            editor.selected_rule = deleted.rule->id;
            editor.draft.rules.insert(editor.draft.rules.begin() + static_cast<std::ptrdiff_t>(index), std::move(*deleted.rule));
        }
        else if (deleted.exclusion.has_value())
        {
            const std::size_t index { std::min(deleted.index, editor.draft.exclusions.size()) };
            editor.selected_exclusion = deleted.exclusion->id;
            editor.draft.exclusions.insert(editor.draft.exclusions.begin() + static_cast<std::ptrdiff_t>(index), std::move(*deleted.exclusion));
        }
        editor.tab = deleted.tab;
        refill_rules_fields();
        rules_changed();
    }

    void cleaner_driver::pick_exclusion_folder(const bool new_item)
    {
        // 화면이 끈 때(폴더 열기의 첫 스캔 중)도 낡은 frame·UIA로 올 수 있다. 메뉴의 예외 폴더 추가와 같은 조건으로 막는다.
        if (add_exclusion_available(state_) == false || state_.file_dialog.has_value())
            return;
        dialog_for_exclusion_ = true;
        dialog_new_exclusion_ = new_item;
        const user_exclusion* const exclusion { new_item ? nullptr : selected_exclusion() };
        // 묶을 작업 영역이 없으면(폴더 열기의 전체) 연 폴더에서 연다.
        std::u8string start { exclusion != nullptr && exclusion->workspace.empty() == false ? exclusion->workspace : scope_workspace() };
        if (start.empty())
            start = state_.workspace_path;
        state_.file_dialog = luil::file_dialog_request {
            .id = ++dialog_revision_
            , .kind = luil::file_dialog_kind::folder
            , .title = tr(u8"driver.choose_exclusion")
            , .initial_folder = start
        };
    }

    void cleaner_driver::apply_exclusion_folder(const std::u8string_view chosen)
    {
        if (state_.modal != modal_kind::rules || state_.rules.has_value() == false)
            return;
        rules_editor_state& editor { *state_.rules };
        // 받는 곳과 거절하는 곳은 메뉴의 예외 폴더 추가·빠른 지정과 같은 판단이다(exclusion_pick).
        const relative_pick pick { exclusion_pick(state_, chosen) };
        const bool new_item { dialog_new_exclusion_ || selected_exclusion() == nullptr };
        if (pick.ok == false)
        {
            // 작업 영역 밖이다. 새로 더하려던 것이면 빈 예외를 남기지 않고 꼬리에 알리고, 고치던 예외면 그 패턴 칸 아래에 둔다.
            // 고르는 사이 다시 스캔이 시작됐으면(폴더 열기는 찾은 작업 영역이 있어야 안·밖을 안다) 밖이라고 하지 않는다.
            const std::u8string_view outside { add_exclusion_available(state_) ? exclusion_outside_text() : exclusion_wait_scan_text() };
            if (new_item)
            {
                editor.save_error = std::u8string { outside };
                return;
            }
            editor.folder_error = std::u8string { outside };
            editor.folder_error_id = selected_exclusion()->id;
            return;
        }
        if (new_item)
            add_rules_item(rules_tab::exclusions);
        user_exclusion* const exclusion { selected_exclusion() };
        if (exclusion == nullptr)
            return;
        exclusion->kind = user_match_kind::relative_path;
        exclusion->pattern = pick.pattern;
        exclusion->workspace = pick.workspace;
        // 기준 폴더가 다른 곳을 골랐으면 앞 대상의 묶임은 버리고 저장할 때 새 대상으로 다시 정한다(mark_locked_exclusions).
        // 같은 기준 폴더 안에서 다시 고른 것이면 묶임을 둔다 — 연 폴더를 작업 영역 하나로 연 곳에서는 추론이 묶지 못한다.
        if (exclusion->locked_base.empty() == false && same_path(to_wide(exclusion->locked_base), to_wide(pick.workspace)) == false)
            exclusion->locked_base.clear();
        editor.folder_error.clear();
        editor.folder_error_id.clear();
        refill_rules_fields();
        rules_changed();
    }

    void cleaner_driver::relativize_rules_pattern(user_artifact_rule& rule)
    {
        // 범위가 비었으면(모든 작업 영역) 지금 범위로 정해지는 작업 영역 루트를 쓴다. "전체"를 보고 있으면 바꾸지 않는다.
        if (state_.rules.has_value() == false)
            return;
        rules_editor_state& editor { *state_.rules };
        const std::u8string root { rule.workspace.empty() ? scope_workspace_path(state_) : rule.workspace };
        const std::optional<std::u8string> relative { relative_under(editor.pattern.text, root) };
        if (relative.has_value() == false)
            return;
        // 되돌리기 한 덩어리로 바꾼다(text_edit_replace_all). Ctrl+Z 한 번이면 붙여 넣은 절대 경로로, 한 번 더면 붙이기 전으로 간다.
        // 상태를 새로 지으면 칸의 되돌리기 기록이 통째로 사라진다.
        luil::text::text_edit_replace_all(editor.pattern, *relative, relative->size());
        // 붙여 넣은 것은 한 폴더의 경로다. 범위를 그 기준 작업 영역으로 묶는다 — "모든 작업 영역"에 두면 다른 작업 영역의 같은
        // 상대 경로까지 후보가 되고 새 조건의 기본값(처음부터 체크)으로 저장과 함께 체크된다.
        if (rule.workspace.empty())
        {
            rule.workspace = root;
            rules_changed();
        }
    }

    void cleaner_driver::edit_rules_text(const luil::text_edit_request& request)
    {
        if (state_.modal != modal_kind::rules || state_.rules.has_value() == false)
            return;
        rules_editor_state& editor { *state_.rules };
        if (request.target == target_rules_search)
        {
            luil::apply_text_edit(editor.search, request);
            editor.builtin_scroll = 0.0f;
            return;
        }
        if (request.target == target_rules_name)
        {
            user_artifact_rule* const rule { editor.tab == rules_tab::conditions ? selected_rule() : nullptr };
            if (rule == nullptr)
                return;
            luil::apply_text_edit(editor.name, request);
            if (rule->name != editor.name.text)
            {
                rule->name = editor.name.text;
                rules_changed();
            }
            return;
        }
        if (request.target == target_rules_pattern)
        {
            luil::apply_text_edit(editor.pattern, request);
            if (user_artifact_rule* const rule { editor.tab == rules_tab::conditions ? selected_rule() : nullptr }; rule != nullptr)
            {
                // 범위 작업 영역 아래의 절대 경로를 붙여 넣으면 그 기준 상대 경로로 바꿔 넣는다(design.md 패턴 검사 표).
                //  - 조건의 상대 경로 칸만이다. 예외는 절대 경로 하나를 보호할 수 있어 그대로 둔다.
                //  - 범위가 비었으면(모든 작업 영역) 지금 범위로 정해지는 작업 영역 루트를 쓰고, 범위도 그 작업 영역으로 묶는다.
                //    "전체"를 보고 있으면 바꾸지 않는다.
                //  - 붙여 넣기(insert)와 통째 바꾸기(replace_all — UIA 값 쓰기·IME 확정)에서만 본다. 한 글자씩 치는 중에는 바꾸지 않는다.
                if (pastes_text(request) && rule->kind == user_match_kind::relative_path)
                    relativize_rules_pattern(*rule);
                if (pattern_error(rule->kind, editor.pattern.text, false).empty())
                    editor.pattern_checked = false;
                if (rule->pattern != editor.pattern.text)
                {
                    rule->pattern = editor.pattern.text;
                    rules_changed();
                }
            }
            else if (user_exclusion* const exclusion { editor.tab == rules_tab::exclusions ? selected_exclusion() : nullptr }; exclusion != nullptr)
            {
                if (pattern_error(exclusion->kind, editor.pattern.text, true).empty())
                    editor.pattern_checked = false;
                if (exclusion->pattern != editor.pattern.text)
                {
                    exclusion->pattern = editor.pattern.text;
                    if (editor.folder_error_id == exclusion->id)
                    {
                        editor.folder_error.clear();
                        editor.folder_error_id.clear();
                    }
                    rules_changed();
                }
            }
            return;
        }
        if (request.target == target_rules_note)
        {
            user_exclusion* const exclusion { editor.tab == rules_tab::exclusions ? selected_exclusion() : nullptr };
            if (exclusion == nullptr)
                return;
            luil::apply_text_edit(editor.note, request);
            if (exclusion->note != editor.note.text)
            {
                exclusion->note = editor.note.text;
                rules_changed();
            }
        }
    }

    void cleaner_driver::rules_changed()
    {
        rules_editor_state& editor { *state_.rules };
        ++editor.draft_revision;
        editor.save_error.clear();
        schedule_rules_preview(false);
    }

    void cleaner_driver::schedule_rules_preview(const bool immediate)
    {
        const auto now { std::chrono::steady_clock::now() };
        preview_due_ = immediate ? now : now + rules_preview_delay;
    }

    void cleaner_driver::request_rules_preview()
    {
        if (state_.quick.has_value())
        {
            // 빠른 지정이다. 저장된 규칙에 이 항목 하나를 더해 규칙·예외 관리와 같은 계산으로 센다.
            quick_rule_state& quick { *state_.quick };
            if (state_.result == nullptr || state_.classes == nullptr || state_.stage != app_stage::main)
            {
                previewer_.cancel();
                preview_generation_ = 0;
                quick.preview.reset();
                quick.preview_revision = quick.revision;
                return;
            }
            rules_preview_request request {};
            request.generation = ++preview_serial_;
            request.input.result = state_.result;
            // 선택지의 "N곳"은 다 셀 때까지 요청마다 싣는다(앞 요청이 치기에 멈췄을 수 있다).
            if (quick.counts_ready == false)
                request.input.quick_counts = quick_rule_count_request(quick, state_.classes->mode);
            if (quick_rule_error(quick).empty() == false)
            {
                // 패턴이 틀려 미리 보기는 세지 않는다. "N곳"이 남았으면 그것만 센다.
                quick.preview.reset();
                quick.preview_revision = quick.revision;
                if (request.input.quick_counts.has_value() == false)
                {
                    previewer_.cancel();
                    preview_generation_ = 0;
                    return;
                }
                request.input.counts_only = true;
            }
            else
            {
                request.input.saved = state_.classes;
                request.input.checked = state_.checked;
                request.input.options = current_classify_options();
                request.input.options.user_rules = quick_rule_applied(state_.settings.user_rules, quick);
                request.input.basis = state_.settings.basis;
            }
            preview_generation_ = request.generation;
            preview_draft_revision_ = quick.revision;
            previewer_.request(std::move(request));
            return;
        }
        if (state_.rules.has_value() == false)
            return;
        rules_editor_state& editor { *state_.rules };
        // 스캔 결과가 없거나 스캔 중이면 세지 않는다. 화면은 "작업 영역을 열면 …"·"스캔이 끝나면 셉니다"를 보인다.
        if (state_.result == nullptr || state_.stage != app_stage::main)
        {
            previewer_.cancel();
            preview_generation_ = 0;
            editor.preview.reset();
            editor.preview_revision = editor.draft_revision;
            return;
        }
        rules_preview_request request {};
        request.generation = ++preview_serial_;
        request.input.result = state_.result;
        request.input.saved = state_.classes;
        request.input.checked = state_.checked;
        request.input.options = current_classify_options();
        request.input.options.user_rules = editor.draft;
        request.input.basis = state_.settings.basis;
        preview_generation_ = request.generation;
        preview_draft_revision_ = editor.draft_revision;
        previewer_.request(std::move(request));
    }

    void cleaner_driver::finish_rules_preview(const rules_preview_finished_intent& finished)
    {
        if (finished.generation == 0 || finished.generation != preview_generation_)
            return;
        preview_generation_ = 0;
        if (state_.quick.has_value())
        {
            quick_rule_state& quick { *state_.quick };
            if (finished.failed || finished.preview == nullptr)
            {
                quick.preview_revision = preview_draft_revision_;
                return;
            }
            if (finished.preview->result != state_.result)
                return;
            if (const std::optional<quick_rule_counts>& counts { finished.preview->quick_counts }; counts.has_value())
            {
                quick.this_count = counts->this_count;
                quick.same_count = counts->same_count;
                quick.counts_ready = true;
            }
            // "N곳"만 센 결과다. 미리 보기는 패턴이 틀린 채로 비어 있다.
            if (finished.preview->counts_only)
                return;
            quick.preview = finished.preview;
            quick.preview_revision = preview_draft_revision_;
            return;
        }
        if (state_.rules.has_value() == false)
            return;
        rules_editor_state& editor { *state_.rules };
        if (finished.failed || finished.preview == nullptr)
        {
            editor.preview_revision = preview_draft_revision_;
            return;
        }
        // 세는 사이 스캔 결과가 바뀌었다(다시 스캔). 새 결과로 다시 센 것이 곧 온다.
        if (finished.preview->result != state_.result)
            return;
        editor.preview = finished.preview;
        editor.preview_revision = preview_draft_revision_;
    }

    std::u8string cleaner_driver::scope_workspace() const
    {
        // 화면의 힌트(rules_dialog의 scope_hint_path)와 같은 답을 내야 한다. 둘 다 이 함수 하나를 쓴다.
        return scope_workspace_path(state_);
    }

    void cleaner_driver::open_quick_rule(const quick_rule_kind kind, const quick_rule_choice choice)
    {
        if (state_.modal != modal_kind::none || state_.stage != app_stage::main)
            return;
        std::u8string error {};
        std::optional<quick_rule_state> quick { make_quick_rule(state_, kind, choice, &error) };
        if (quick.has_value() == false)
        {
            push_toast(kind == quick_rule_kind::artifact ? tr(u8"driver.artifact_error", { { u8"error", error } }) : tr(u8"driver.exclusion_error", { { u8"error", error } }), luil::ui_severity::warning);
            return;
        }
        state_.menu.reset();
        state_.palette_open = false;
        state_.menu_bar = {};
        state_.menu_bar_submenu.clear();
        state_.quick = std::move(*quick);
        state_.modal = modal_kind::quick_rule;
        preview_generation_ = 0;
        schedule_rules_preview(true);
        // 예외는 선택지가 대개 기본값 그대로이고 남기는 이유를 적는 일이 남는다. 열 때 메모 칸에 선다(design.md).
        if (kind == quick_rule_kind::exclusion)
        {
            state_.focus_target = u8"quick-note";
            ++state_.focus_revision;
        }
    }

    bool cleaner_driver::dispatch_quick(const luil::app_message& message)
    {
        // 대화상자가 떠 있지 않으면(늦게 온 메시지) 버린다. 메시지가 빠른 지정의 것이면 참을 돌려 다른 분기로 흘리지 않는다.
        const bool open { state_.modal == modal_kind::quick_rule && state_.quick.has_value() };
        if (const auto* const close { message.get<quick_rule_close_intent>() }; close != nullptr)
        {
            if (open)
                close_quick(close->close);
            settle_window_close();
            return true;
        }
        if (const auto* const choice { message.get<quick_rule_choice_intent>() }; choice != nullptr)
        {
            if (open == false || state_.quick->choice == choice->choice)
                return true;
            // 예외 쪽에는 직접 입력이 없다("자세히 편집…"으로 간다).
            if (choice->choice == quick_rule_choice::custom && state_.quick->kind == quick_rule_kind::exclusion)
                return true;
            // 작업 영역 밖 대상의 "이 폴더만" 조건은 어디에도 맞지 않는다. 꺼진 선택지가 UIA·낡은 frame으로 와도 받지 않는다.
            if (choice->choice == quick_rule_choice::this_folder && quick_rule_outside(*state_.quick))
                return true;
            set_quick_choice(*state_.quick, choice->choice);
            state_.quick->kind_open = false;
            quick_changed();
            if (choice->choice == quick_rule_choice::custom)
            {
                state_.focus_target = u8"quick-pattern";
                ++state_.focus_revision;
            }
            return true;
        }
        if (const auto* const kind { message.get<quick_rule_kind_intent>() }; kind != nullptr)
        {
            if (open == false)
                return true;
            state_.quick->kind_open = false;
            if (state_.quick->choice != quick_rule_choice::custom || state_.quick->custom_kind == kind->kind)
                return true;
            state_.quick->custom_kind = kind->kind;
            quick_changed();
            return true;
        }
        if (const auto* const kind_open { message.get<quick_rule_kind_open_intent>() }; kind_open != nullptr)
        {
            if (open)
                state_.quick->kind_open = kind_open->open && state_.quick->choice == quick_rule_choice::custom;
            return true;
        }
        if (const auto* const grade { message.get<quick_rule_grade_intent>() }; grade != nullptr)
        {
            // 조건은 확실·후보·검토만 받는다(user_artifact_rule::grade).
            if (open && (grade->grade == confidence::certain || grade->grade == confidence::high || grade->grade == confidence::medium))
                state_.quick->grade = grade->grade;
            return true;
        }
        if (const auto* const cost { message.get<quick_rule_cost_intent>() }; cost != nullptr)
        {
            if (open && (cost->cost == regen_cost::r0_instant || cost->cost == regen_cost::r1_rebuild || cost->cost == regen_cost::r2_redownload))
                state_.quick->cost = cost->cost;
            return true;
        }
        if (const auto* const checked { message.get<quick_rule_default_checked_intent>() }; checked != nullptr)
        {
            if (open)
                state_.quick->default_checked = checked->checked;
            return true;
        }
        if (const auto* const scope { message.get<quick_rule_scope_intent>() }; scope != nullptr)
        {
            if (open == false || state_.quick->this_workspace == scope->this_workspace)
                return true;
            if (scope->this_workspace && quick_rule_outside(*state_.quick))
                return true;
            // 작업 영역 루트·품은 폴더의 예외는 연 폴더에 묶어 둔다(화면은 토글을 끈다. 낡은 frame·UIA로 와도 풀지 않는다).
            if (scope->this_workspace == false && state_.quick->scope_locked)
                return true;
            state_.quick->this_workspace = scope->this_workspace;
            state_.quick->scope_touched = true;
            quick_changed();
            return true;
        }
        return false;
    }

    void cleaner_driver::close_quick(const quick_rule_close close)
    {
        if (close == quick_rule_close::cancel)
        {
            // 창을 닫으려다 묻는 중이면 Esc는 묻는 상자의 취소다(대화상자로 돌아간다).
            if (state_.quick->confirm_close)
            {
                state_.quick->confirm_close = false;
                return;
            }
            end_quick();
            return;
        }
        if (close == quick_rule_close::keep)
        {
            state_.quick->confirm_close = false;
            return;
        }
        if (close == quick_rule_close::discard)
        {
            end_quick();
            return;
        }
        state_.quick->confirm_close = false;
        if (close == quick_rule_close::details)
        {
            // 지금 값을 새 항목 사본으로 담아 규칙·예외 관리를 연다. 설정 파일은 그쪽에서 저장할 때만 바뀐다.
            const quick_rule_state quick { std::move(*state_.quick) };
            end_quick();
            if (quick.kind == quick_rule_kind::artifact)
            {
                open_rules(rules_tab::conditions, {});
                if (state_.rules.has_value())
                    add_rule_from(quick_rule_condition(quick));
            }
            else
            {
                open_rules(rules_tab::exclusions, {});
                if (state_.rules.has_value())
                    add_exclusion_from(quick_rule_exclusion(quick));
            }
            return;
        }

        // 저장이다. 단추가 꺼져 있어도 키·UIA·낡은 frame에서 올 수 있으니 여기서 다시 본다.
        quick_rule_state& quick { *state_.quick };
        if (quick_rule_error(quick).empty() == false)
            return;
        if (state_.result == nullptr || state_.stage != app_stage::main || node_exists(*state_.result, quick.target) == false)
        {
            // 대상이 사라졌거나(다시 스캔) 아직 스캔·판정하는 중이다. 쓴 글을 말없이 버리지 않는다 — 창 닫기 물음의 "저장"이었으면
            // 앱이 그대로 꺼져 글이 사라진다. 대화상자에 남겨 까닭을 알린다(settle_window_close가 닫기를 거둔다).
            //  - 스캔 중이면 대상이 사라졌는지 아직 모른다. 끝나면(finish_scan) 대상을 다시 보고 이 글을 걷거나 "사라졌습니다"로 바꾼다.
            const bool waiting { state_.result != nullptr && state_.stage != app_stage::main };
            quick.save_error = std::u8string { waiting ? quick_wait_scan_text() : quick_target_gone_text() };
            quick.confirm_close = false;
            return;
        }
        // ID는 저장 순간에 다시 정한다. 대화상자가 떠 있는 사이 다른 길(알림의 되돌리기)로 목록이 바뀌었을 수 있다.
        quick.item_id = quick.kind == quick_rule_kind::artifact ? next_user_rule_id(state_.settings.user_rules) : next_user_exclusion_id(state_.settings.user_rules);
        const user_rule_set next { quick_rule_applied(state_.settings.user_rules, quick) };
        const std::u8string text { quick_rule_saved_text(quick) };
        const std::u8string undone {
            quick.kind == quick_rule_kind::artifact
                ? tr(u8"driver.undo_condition", { { u8"id", quick.item_id } })
                : tr(u8"driver.undo_exclusion", { { u8"pattern", quick_rule_pattern(quick) } })
        };
        std::u8string error {};
        if (commit_rules(next, text, undone, quick.kind == quick_rule_kind::artifact ? quick.item_id : std::u8string {}, &error) == false)
        {
            quick.save_error = std::move(error);
            return;
        }
        end_quick();
    }

    bool cleaner_driver::has_unsaved_dialog() const
    {
        if (state_.modal == modal_kind::rules && state_.rules.has_value())
            return count_rule_changes(state_.settings.user_rules, without_blank_new_items(state_.settings.user_rules, state_.rules->draft)) != 0;
        if (state_.modal == modal_kind::quick_rule && state_.quick.has_value())
            return quick_rule_has_typed(*state_.quick);
        return false;
    }

    void cleaner_driver::request_window_close()
    {
        // 낡은 frame의 훅이 사본이 깨끗해진 뒤에 올 수 있다. 그때는 묻지 않고 끝낸다.
        if (has_unsaved_dialog() == false)
        {
            exit_after_close_ = false;
            static_cast<void>(relay_.post_ui_command(luil::ui_command::application_exit));
            return;
        }
        exit_after_close_ = true;
        if (state_.modal == modal_kind::rules)
        {
            state_.rules->confirm_close = true;
            state_.rules->category_open = false;
            state_.rules->add_menu_open = false;
        }
        else
        {
            state_.quick->confirm_close = true;
            state_.quick->kind_open = false;
        }
        state_.menu.reset();
        state_.palette_open = false;
    }

    void cleaner_driver::settle_window_close()
    {
        if (exit_after_close_ == false)
            return;
        const bool rules_open { state_.modal == modal_kind::rules && state_.rules.has_value() };
        const bool quick_open { state_.modal == modal_kind::quick_rule && state_.quick.has_value() };
        // 저장했거나 버려 대화상자가 닫혔다. 사용자가 누른 창 닫기를 마저 한다(훅을 다시 거치지 않는 끝내기).
        if (rules_open == false && quick_open == false)
        {
            exit_after_close_ = false;
            static_cast<void>(relay_.post_ui_command(luil::ui_command::application_exit));
            return;
        }
        // 아직 묻는 중이다.
        if ((rules_open && state_.rules->confirm_close) || (quick_open && state_.quick->confirm_close))
            return;
        // "취소"로 돌아갔거나 저장하지 못했다(패턴 오류·쓰기 실패). 앱은 그대로 둔다 — 표시가 남으면 나중의 평범한 저장이 앱을 끈다.
        exit_after_close_ = false;
    }

    void cleaner_driver::end_quick()
    {
        state_.quick.reset();
        if (state_.modal == modal_kind::quick_rule)
            state_.modal = modal_kind::none;
        previewer_.cancel();
        preview_due_.reset();
        preview_generation_ = 0;
        if (state_.focus_target == u8"quick-note" || state_.focus_target == u8"quick-pattern")
            state_.focus_target.clear();
    }

    void cleaner_driver::quick_changed()
    {
        quick_rule_state& quick { *state_.quick };
        ++quick.revision;
        quick.save_error.clear();
        schedule_rules_preview(false);
    }

    void cleaner_driver::edit_quick_text(const luil::text_edit_request& request)
    {
        if (state_.modal != modal_kind::quick_rule || state_.quick.has_value() == false)
            return;
        quick_rule_state& quick { *state_.quick };
        if (request.target == target_quick_name)
        {
            luil::apply_text_edit(quick.name, request);
            return;
        }
        if (request.target == target_quick_note)
        {
            luil::apply_text_edit(quick.note, request);
            return;
        }
        if (request.target == target_quick_pattern && quick.choice == quick_rule_choice::custom)
        {
            const std::u8string before { quick.pattern.text };
            luil::apply_text_edit(quick.pattern, request);
            // 산출물 조건의 상대 경로 칸에 작업 영역 아래 절대 경로를 붙여 넣으면 상대 경로로 바꿔 넣는다(규칙·예외 관리와 같다).
            if (pastes_text(request) && quick.kind == quick_rule_kind::artifact && quick_rule_match_kind(quick) == user_match_kind::relative_path)
            {
                if (const std::optional<std::u8string> relative { relative_under(quick.pattern.text, quick.workspace) }; relative.has_value())
                {
                    // 되돌리기 한 덩어리로 바꾼다 — Ctrl+Z로 붙여 넣은 절대 경로, 그 앞 글로 차례로 돌아간다(규칙·예외 관리와 같다).
                    luil::text::text_edit_replace_all(quick.pattern, *relative, relative->size());
                    // 한 폴더의 경로였다. 범위를 그 작업 영역으로 묶는다(규칙·예외 관리의 붙여 넣기와 같다). 밖 폴더 대상은
                    // "이 작업 영역"이 어디에도 맞지 않아 묶지 않는다(quick_rule_outside).
                    if (quick_rule_outside(quick) == false && quick.this_workspace == false)
                    {
                        quick.this_workspace = true;
                        quick.scope_touched = true;
                    }
                }
            }
            if (quick.pattern.text != before)
                quick_changed();
        }
    }

    void cleaner_driver::notify_bulk_check(const std::set<std::u8string>& before, const std::set<std::u8string>& before_manual)
    {
        std::size_t added { 0 };
        std::size_t removed { 0 };
        for (const std::u8string& key : state_.checked)
        {
            if (before.contains(key) == false)
                ++added;
        }
        for (const std::u8string& key : before)
        {
            if (state_.checked.contains(key) == false)
                ++removed;
        }
        if (added == 0 && removed == 0)
            return;
        std::u8string text {};
        if (removed == 0)
            text = tr(u8"driver.checked", { { u8"n", format_count(added) } });
        else if (added == 0)
            text = tr(u8"driver.cleared", { { u8"n", format_count(removed) } });
        else
            text = tr(u8"driver.changed", { { u8"add", format_count(added) }, { u8"remove", format_count(removed) } });
        check_undo undo {
            .checked = before
            , .manual_checks = before_manual
            , .suspects = state_.rows != nullptr ? suspect_keys(*state_.rows) : std::set<std::u8string> {}
        };
        // 앞선 되돌리기는 이 묶음 전의 체크·규칙을 통째로 든다. 누르면 이 묶음까지 덮으므로 거둔다(B3).
        retire_check_undos();
        judgment_pending_.reset();
        undo.toast = push_toast(std::move(text), luil::ui_severity::info, tr(u8"driver.undo"), toast_action::undo_checks, toast_with_action);
        state_.check_undos.push_back(std::move(undo));
    }

    void cleaner_driver::undo_checks(const std::uint64_t toast)
    {
        const auto found { std::ranges::find_if(state_.check_undos, [toast](const check_undo& undo) { return undo.toast == toast; }) };
        if (found == state_.check_undos.end())
            return;
        check_undo undo { std::move(*found) };
        state_.check_undos.erase(found);
        if (state_.rows == nullptr || state_.stage != app_stage::main)
            return;
        // 그 사이 판정이 바뀌었거나 다시 스캔했을 수 있다. 아직 체크할 수 있고 새로 의심이 서지 않은 행만 되살린다.
        carried_checks restored { restore_checks(*state_.rows, undo.checked, undo.manual_checks, undo.suspects, individual_checks_) };
        state_.checked = std::move(restored.checked);
        state_.manual_checks = std::move(restored.manual);
        refresh_totals();
    }

    luil::app_message cleaner_driver::make_close_message()
    {
        return luil::app_message { close_intent {} };
    }

    bool cleaner_driver::shutdown_completed() const
    {
        return closed_.load();
    }

    void cleaner_driver::stop_workers()
    {
        relay_.unbind();
        scanner_.stop();
        deleter_.stop();
        previewer_.stop();
        drive_reader_.stop();
    }

    std::optional<std::chrono::steady_clock::time_point> cleaner_driver::next_tick()
    {
        const auto now { std::chrono::steady_clock::now() };
        std::optional<std::chrono::steady_clock::time_point> next {};
        const auto earliest = [&next](const std::chrono::steady_clock::time_point at)
        {
            if (next.has_value() == false || at < *next)
                next = at;
        };
        const bool scanning { state_.stage == app_stage::scanning && scan_generation_ != 0 };
        const bool deleting { state_.modal == modal_kind::deleting && delete_generation_ != 0 };
        if (scanning || deleting)
            earliest(now + progress_interval);
        // 규칙·예외 관리 미리 보기를 셀 때다(마지막 입력 뒤 150ms).
        if (preview_due_.has_value())
            earliest(*preview_due_);
        // 목록 아래 "US-3을 지웠습니다"가 사라지는 때다.
        if (state_.rules.has_value() && state_.rules->deleted.has_value())
            earliest(state_.rules->deleted->until);
        // 알림이 끝나는 때다. luil은 흐리게만 하고 목록에서 빼는 것은 앱이다.
        for (const app_toast& toast : state_.toasts)
            earliest(toast.shown_at + toast.duration);
        // "N분 전 스캔"의 숫자가 바뀌는 때다.
        if (state_.last_scan_time.has_value() && state_.stage == app_stage::main)
        {
            const auto age { std::chrono::system_clock::now() - *state_.last_scan_time };
            const auto minutes { std::chrono::duration_cast<std::chrono::minutes>(age) };
            earliest(now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(minutes + std::chrono::minutes { 1 } - age));
        }
        return next;
    }

    void cleaner_driver::tick(const std::chrono::steady_clock::time_point now)
    {
        const modal_kind modal_before { state_.modal };
        const std::uint64_t focus_before { state_.focus_revision };
        relay_.drain([this](luil::app_message drained) { dispatch(std::move(drained)); });
        // 작업 결과가 대화상자를 닫았으면(삭제 끝, 다시 스캔 끝의 빠른 지정) handle에서와 같이 초점을 돌린다. 연 자리는 없다.
        settle_dialog_focus(state_, modal_before, focus_before, {});
        if (state_.stage == app_stage::scanning)
            update_progress(now);
        if (state_.modal == modal_kind::deleting)
            state_.deleting.completed = deleter_.completed();
        if (preview_due_.has_value() && *preview_due_ <= now)
        {
            preview_due_.reset();
            request_rules_preview();
        }
        if (state_.rules.has_value() && state_.rules->deleted.has_value() && state_.rules->deleted->until <= now)
            state_.rules->deleted.reset();
        expire_toasts(now);
        state_.judging = judgment();
    }

    result_relay& cleaner_driver::relay() noexcept
    {
        return relay_;
    }

    std::optional<luil::text_input_target> cleaner_policy::text_target_of(const luil::ui_element_kind kind) const
    {
        if (kind == kind_search_input)
            return target_search;
        if (kind == kind_rules_name)
            return target_rules_name;
        if (kind == kind_rules_pattern)
            return target_rules_pattern;
        if (kind == kind_rules_note)
            return target_rules_note;
        if (kind == kind_rules_search)
            return target_rules_search;
        if (kind == kind_quick_name)
            return target_quick_name;
        if (kind == kind_quick_pattern)
            return target_quick_pattern;
        if (kind == kind_quick_note)
            return target_quick_note;
        if (kind == kind_sidebar_search)
            return target_sidebar_search;
        if (kind == kind_help_search)
            return target_help_search;
        if (kind == luil::ui_element_kind::command_palette_search)
            return target_palette;
        return std::nullopt;
    }

    luil::input_action cleaner_policy::make_text_edit_action(const luil::text_edit_request& request) const
    {
        return luil::make_app_action(text_edit_intent { request });
    }

    luil::input_action cleaner_policy::make_text_composition_action(const luil::text_composition_event& event) const
    {
        return luil::make_app_action(text_composition_intent { event });
    }

    std::optional<luil::menu_kinds> cleaner_policy::menu() const
    {
        return luil::menu_kinds { luil::ui_element_kind::menu, luil::ui_element_kind::menu_item };
    }

    std::vector<luil::input_action> cleaner_policy::close_menu() const
    {
        return { luil::make_app_action(close_menus_intent {}) };
    }

    std::vector<luil::input_action> cleaner_policy::on_wheel(const luil::ui_tree& tree, const luil::mouse_wheel_event& event, const float scroll_delta)
    {
        // 크기 지도 위의 세로 휠은 흘리지 않고 확대 단계를 옮긴다(design.md 마우스 "크기 지도 휠"). 위로 굴리면 포인터 아래 칸 쪽으로
        // 한 단계, 아래로 굴리면 위로 한 단계다. 한 칸(120)이 찰 때 한 단계이고, 한 번에 여러 칸이 와도 한 단계만 간다.
        //  - 포인터 아래 칸은 luil의 칸 단위 휠(`scroll_source::step`)이 알려 주지 않으므로 여기서 hit test로 찾는다.
        //  - Ctrl·Shift 휠과 가로 휠은 받지 않는다(확대 보기·가로 흘림의 몫이다).
        const luil::ui_element* const hit { event.horizontal || event.control || event.shift ? nullptr : tree.hit_test(event.x, event.y) };
        if (hit != nullptr && (hit->id().kind == kind_tile || hit->id().kind == kind_treemap))
        {
            if (wheel_pending_ != 0.0f && (wheel_pending_ < 0.0f) != (event.delta < 0.0f))
                wheel_pending_ = 0.0f;
            wheel_pending_ += event.delta;
            if (std::fabs(wheel_pending_) < wheel_notch)
                return {};
            const bool up { wheel_pending_ > 0.0f };
            wheel_pending_ = 0.0f;
            return { luil::make_app_action(treemap_wheel_intent { hit->id().kind == kind_tile ? hit->id().owner : std::u8string {}, up }) };
        }
        wheel_pending_ = 0.0f;
        return luil::route_wheel(tree, event, scroll_delta);
    }

    std::vector<luil::input_action> cleaner_policy::on_focus_moved(const luil::ui_tree& tree, const luil::ui_element_id& focused)
    {
        return luil::route_reveal(tree, focused);
    }

    std::vector<luil::input_action> cleaner_policy::on_key(const luil::ui_tree* tree, const luil::key_pressed_event& event, const luil::interaction_snapshot& snapshot)
    {
        // F6·Shift+F6은 영역을 돈다: 사이드바 → 크기 지도 → 상세 카드 → 표 → 요약 막대(design.md 접근성). 앱이 지금 tree에서
        // 초점이 든 영역을 찾고 다음 영역의 초점 자리를 driver에 청한다(focus_pane_intent → frame의 focus 요청).
        //  - luil 7695e7d에 영역 순환(`ui_element::set_focus_region`, `interaction_config::region_cycle_keys`)이 생겼으나 키
        //    스위치를 Win32 host가 앱에 열어 두지 않는다. 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다.
        if (event.key == luil::key_code::f6 && event.control == false && event.alt == false && tree != nullptr)
        {
            const std::optional<std::u8string> target { next_focus_pane(*tree, snapshot.focused, event.shift) };
            if (target.has_value())
                return { luil::make_app_action(focus_pane_intent { *target }) };
        }
        // 사이드바 찾기 칸의 Esc는 그 칸을 비운다. 표의 Esc(검색 지우기·강조 풀기)와 갈라 둔다.
        if (event.key == luil::key_code::escape && snapshot.focused_input.kind == kind_sidebar_search)
        {
            return { luil::make_app_action(text_edit_intent { luil::text_edit_request { .target = target_sidebar_search, .command = luil::text::text_edit_command::clear } }) };
        }
        // 글 칸에 초점이 있으면 수식 키 없는 키(Space·Backspace·Enter·글자)는 칸의 것이다. 칸이 쓰지 않고 흘린 키라도
        // 명령으로 맞추면 검색어를 치다가 체크가 바뀐다. Ctrl·Alt 조합과 기능 키, Esc만 명령으로 간다.
        if (snapshot.focused_input.kind != luil::ui_element_kind::none)
        {
            constexpr std::array<luil::key_code, 12> function_keys {
                luil::key_code::f1, luil::key_code::f2, luil::key_code::f3, luil::key_code::f4, luil::key_code::f5, luil::key_code::f6
                , luil::key_code::f7, luil::key_code::f8, luil::key_code::f9, luil::key_code::f10, luil::key_code::f11, luil::key_code::f12
            };
            const bool function_key { std::ranges::find(function_keys, event.key) != function_keys.end() };
            if (event.control == false && event.alt == false && function_key == false && event.key != luil::key_code::escape)
                return {};
        }
        const std::optional<std::u8string> id { luil::match_command(command_table(), event, luil::command_scope::window) };
        if (id.has_value() == false)
            return {};
        // 단축키를 친 자리를 싣는다. 그 명령이 대화상자를 열면 닫을 때 이 자리(사라졌으면 그 영역)로 돌아간다.
        run_command_intent command { .id = *id, .from_key = true, .origin = snapshot.focused };
        if (tree != nullptr)
            command.origin_pane = pane_of(*tree, snapshot.focused);
        return { luil::make_app_action(std::move(command)) };
    }

    cleaner_delegate::cleaner_delegate(result_relay* const relay) noexcept
        : relay_ { relay }
    {
    }

    void cleaner_delegate::on_native_window_created(luil::app_host&, void* window)
    {
        window_ = window;
    }

    void cleaner_delegate::execute_app_ui_command(luil::app_host&, const luil::app_ui_command& command)
    {
        if (command.command != restart_elevated_command || relay_ == nullptr || window_ == nullptr)
            return;
        const std::uint32_t error { launch_elevated(window_, to_wide(command.argument)) };
        relay_->post(luil::app_message { elevation_finished_intent { error } });
    }

    void cleaner_delegate::on_started(luil::app_host& host)
    {
        if (relay_ != nullptr)
            relay_->bind(host);
    }

    void cleaner_delegate::on_native_window_destroying(luil::app_host&)
    {
        window_ = nullptr;
        if (relay_ != nullptr)
            relay_->unbind();
    }

    luil::app_message cleaner_delegate::make_file_dialog_message(const luil::file_dialog_result& result)
    {
        return luil::app_message { result };
    }

    luil::app_message cleaner_delegate::make_window_metrics_message(const float width, const float height, const float scale)
    {
        return luil::app_message { metrics_intent { width, height, scale } };
    }

    luil::app_message cleaner_delegate::make_window_placement_message(const luil::window_placement& placement)
    {
        return luil::app_message { window_placement_intent { placement } };
    }

    bool cleaner_delegate::on_file_dropped(luil::app_host& host, const std::u8string& path)
    {
        // 본문의 drop 대상(시작 화면·작업 영역 틀)이 받지 않은 자리(caption·메뉴 막대 줄)의 물러섬이다.
        // 폴더인지, 어느 방식으로 열지는 driver가 디스크를 보고 정한다. 여기서는 막지 않고 곧 돌아온다.
        return host.post_app_message_ticketed(luil::app_message { drop_folder_intent { path } }) != 0;
    }
}
