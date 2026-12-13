#include "presentation/cleaner_driver.h"

#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/path_text.h"
#include "presentation/views/app_caption.h"
#include "presentation/views/artifact_table.h"
#include "presentation/views/delete_dialogs.h"
#include "presentation/views/main_view.h"
#include "presentation/views/menu_bar_row.h"
#include "presentation/views/node_menu.h"
#include "presentation/views/result_card.h"
#include "presentation/views/settings_dialog.h"
#include "presentation/views/summary_bar.h"
#include "presentation/views/toasts.h"
#include "presentation/views/welcome_view.h"
#include "presentation/workspace_view_model.h"

#include "domain/size_format.h"
#include "infrastructure/win32/delete_log.h"
#include "infrastructure/win32/drive_kind.h"
#include "infrastructure/win32/settings_store.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <system_error>
#include <utility>

namespace wsc {
    namespace {
        // 스캔 중 진행 카드를 다시 그리는 주기다. 메시지를 쏟지 않고 이 주기로 원자 카운터를 읽는다.
        constexpr std::chrono::milliseconds progress_interval { 100 };
        constexpr float table_row_height { 24.0f };
        constexpr float result_row_height { 48.0f };
        // 알림이 머무는 시간이다. 동작 단추가 있으면 누를 틈을 더 준다. 깨진 설정 파일은 처음 화면과 함께 읽혀야 해 더 길다.
        constexpr std::chrono::milliseconds toast_short { 3000 };
        constexpr std::chrono::milliseconds toast_with_action { 6000 };
        constexpr std::chrono::milliseconds toast_long { 8000 };
        constexpr std::u8string_view folder_is_workspace_toast { u8"이 폴더는 작업 영역입니다 — 작업 영역 하나로 열었습니다" };
        constexpr std::size_t toast_limit { 3 };
        // 확대 기록의 길이다. 끝없이 쌓지 않는다.
        constexpr std::size_t zoom_history_limit { 50 };

        // 빈 키(루트)와 노드가 실제로 있는 키만 남긴다.
        [[nodiscard]] bool node_exists(const scan_result& result, const std::u8string& key)
        {
            return key.empty() || find_node_by_relative_path(result, key) != no_node;
        }

        [[nodiscard]] std::u8string parent_key(const std::u8string& key)
        {
            const std::size_t separator { key.rfind(u8'\\') };
            return separator == std::u8string::npos ? std::u8string {} : key.substr(0, separator);
        }

        [[nodiscard]] std::vector<workspace_notice> make_notices(const scan_result& result, const classification& classes)
        {
            std::vector<workspace_notice> notices {};
            if (classes.root_is_cmake_project == false)
            {
                notices.push_back({
                    .key = u8"not-cmake"
                    , .severity = luil::ui_severity::info
                    , .title = u8"CMake 작업 영역이 아닙니다"
                    , .message = u8"크기만 보고, 산출물은 마커가 있는 빌드 트리만 판정합니다."
                });
            }
            if (classes.in_source_build)
            {
                notices.push_back({
                    .key = u8"in-source"
                    , .severity = luil::ui_severity::warning
                    , .title = u8"인소스 빌드를 감지했습니다"
                    , .message = u8"작업 영역 루트에 CMakeCache.txt가 있습니다. 인소스 빌드는 다음 판에서 파일 단위로 정리합니다."
                });
            }
            if (result.error_count > 0)
            {
                notices.push_back({
                    .key = u8"access-denied"
                    , .severity = luil::ui_severity::warning
                    , .title = u8"일부 폴더를 열지 못했습니다"
                    , .message = u8"폴더 " + format_count(result.error_count) + u8"개를 열지 못해 그 아래 크기는 합계에서 빠졌습니다."
                });
            }
            return notices;
        }

        [[nodiscard]] bool folder_exists(const std::wstring& path)
        {
            std::error_code error {};
            return path.empty() == false && std::filesystem::is_directory(path, error);
        }

        [[nodiscard]] std::u8string group_label(const builtin_rule_group& group)
        {
            return std::u8string { group.label } + u8"(" + std::u8string { group.rule_text } + u8")";
        }
    }

    cleaner_driver::cleaner_driver(cleaner_options options)
        : options_ { std::move(options) }
        , scanner_ { [this](luil::app_message message) { relay_.post(std::move(message)); } }
        , deleter_ { [this](luil::app_message message) { relay_.post(std::move(message)); } }
    {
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

        state_.theme_override = options_.theme;
        if (options_.settings_path.empty() == false)
        {
            settings_load_result loaded { load_settings(options_.settings_path) };
            state_.settings = std::move(loaded.settings);
            // 깨진 파일은 settings_store가 .bad로 옮겨 두었다. 한 번만 알린다 — 다음 저장이 새 파일을 쓴다.
            if (loaded.ok == false)
            {
                push_toast(u8"설정 파일이 깨져 기본값으로 시작했습니다. 원래 파일은 settings.json.bad로 옮겼습니다."
                    , luil::ui_severity::warning, {}, toast_action::none, toast_long
                );
            }
        }
        state_.settings.panel_width = std::clamp(state_.settings.panel_width, minimum_panel_width, maximum_panel_width);
        state_.settings_draft = state_.settings;
        enter_welcome();
    }

    void cleaner_driver::start()
    {
        if (options_.initial_workspace.empty() == false)
            open_workspace(options_.initial_workspace, options_.initial_mode);
    }

    void cleaner_driver::handle(luil::app_message message)
    {
        // 작업 결과가 먼저다. 깨우기 메시지든 사용자 입력이든 큐에 쌓인 결과를 도착 순서대로 꺼낸다.
        relay_.drain([this](luil::app_message drained) { dispatch(std::move(drained)); });
        dispatch(std::move(message));
    }

    const app_state& cleaner_driver::state() const noexcept
    {
        return state_;
    }

    void cleaner_driver::dispatch(luil::app_message message)
    {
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
        if (const auto* const command { message.get<run_command_intent>() }; command != nullptr)
        {
            run_command(command->id, command->from_key);
            return;
        }
        if (const auto* const bar { message.get<menu_bar_state_intent>() }; bar != nullptr)
        {
            // 막대가 쉬거나 다른 메뉴로 옮기면 열린 하위 메뉴도 닫는다.
            if (bar->state.open == false || bar->state.current != state_.menu_bar.current)
                state_.menu_bar_submenu.clear();
            state_.menu_bar = bar->state;
            if (state_.menu_bar.open)
            {
                state_.menu.reset();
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
            if (state_.palette_open)
                state_.palette_open = false;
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
                push_toast(u8"폴더만 열 수 있습니다 — " + drop->path, luil::ui_severity::warning);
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
            const recent_workspace* const found { find_recent(state_.settings, pin->path) };
            if (found == nullptr || found->pinned == pin->pinned)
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
            if (state_.modal == modal_kind::none && state_.result != nullptr && node_exists(*state_.result, select->key))
                state_.selected = select->key;
            return;
        }
        if (const auto* const toggle { message.get<toggle_check_intent>() }; toggle != nullptr)
        {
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
            if (state_.stage != app_stage::main || state_.modal != modal_kind::none || state_.result == nullptr || node_exists(*state_.result, open_menu->key) == false)
                return;
            // 우클릭한 것을 먼저 고른다. 메뉴의 명령은 모두 "선택한 항목"에 대해 하므로, 메뉴가 가리키는 것이 곧 선택이다.
            state_.selected = open_menu->key;
            state_.menu = node_menu_state { open_menu->key, open_menu->x, open_menu->y };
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
            state_.settings.panel_width = clamp_panel_width(state_.settings.panel_width + resize->delta, metrics_.width / scale);
            return;
        }
        if (message.get<panel_resize_finished_intent>() != nullptr)
        {
            persist();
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
            const float limit { state_.row_items != nullptr ? static_cast<float>(state_.row_items->size()) * table_row_height : 0.0f };
            state_.table_scroll = std::clamp(scroll_to->offset, 0.0f, limit);
            return;
        }
        if (const auto* const scroll { message.get<result_scroll_intent>() }; scroll != nullptr)
        {
            const float limit { state_.delete_result.has_value() ? static_cast<float>(state_.delete_result->rows.size()) * result_row_height : 0.0f };
            state_.result_scroll = std::clamp(state_.result_scroll + scroll->delta, 0.0f, limit);
            return;
        }
        if (const auto* const scroll_to { message.get<result_scroll_to_intent>() }; scroll_to != nullptr)
        {
            const float limit { state_.delete_result.has_value() ? static_cast<float>(state_.delete_result->rows.size()) * result_row_height : 0.0f };
            state_.result_scroll = std::clamp(scroll_to->offset, 0.0f, limit);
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
        if (message.get<toggle_rescan_after_intent>() != nullptr)
        {
            if (state_.confirm.has_value())
                state_.confirm->rescan_after = state_.confirm->rescan_after == false;
            return;
        }
        if (message.get<toggle_confirm_acknowledged_intent>() != nullptr)
        {
            if (state_.confirm.has_value() && state_.confirm->suspects.empty() == false)
                state_.confirm->acknowledged = state_.confirm->acknowledged == false;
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
        if (const auto* const theme { message.get<settings_theme_intent>() }; theme != nullptr)
        {
            if (state_.modal == modal_kind::settings)
                state_.settings_draft.theme = theme->theme;
            return;
        }
        if (message.get<settings_toggle_medium_intent>() != nullptr)
        {
            if (state_.modal == modal_kind::settings)
                state_.settings_draft.check_medium_by_default = state_.settings_draft.check_medium_by_default == false;
            return;
        }
        if (message.get<settings_toggle_redownload_intent>() != nullptr)
        {
            if (state_.modal == modal_kind::settings)
                state_.settings_draft.check_redownload_by_default = state_.settings_draft.check_redownload_by_default == false;
            return;
        }
        if (const auto* const close { message.get<close_settings_intent>() }; close != nullptr)
        {
            close_settings(close->save);
            return;
        }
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
            // 고정한 곳은 남긴다. 목록 지우기는 "지나간 기록"을 지우는 것이다.
            std::erase_if(state_.settings.recents, [](const recent_workspace& item) { return item.pinned == false; });
            std::erase_if(state_.missing_recents, [this](const std::u8string& path) { return find_recent(state_.settings, path) == nullptr; });
            if (find_recent(state_.settings, state_.recent_cursor) == nullptr)
                state_.recent_cursor.clear();
            state_.recent_scroll = 0.0f;
            persist();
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
                push_toast(u8"탐색기를 열지 못했습니다", luil::ui_severity::error);
            return;
        }
        if (id == ids::close_workspace)
        {
            close_workspace();
            return;
        }
        if (id == ids::settings)
        {
            state_.menu.reset();
            state_.palette_open = false;
            state_.menu_bar = {};
            state_.settings_draft = state_.settings;
            state_.modal = modal_kind::settings;
            return;
        }
        if (id == ids::exit)
        {
            static_cast<void>(relay_.post_ui_command(luil::ui_command::window_close));
            return;
        }
        if (id == ids::check_selected)
        {
            toggle_check(state_.selected);
            return;
        }
        if (id == ids::check_all || id == ids::invert_checks)
        {
            // 보이는 행에만 하고, 수동 파일 의심 행은 새로 체크하지 않는다(apply_bulk_check).
            bulk_check_result bulk { apply_bulk_check(state_, id == ids::check_all ? bulk_check_kind::check_all : bulk_check_kind::invert) };
            set_checks(std::move(bulk.checked), bulk.touched);
            notify_held_back(bulk.held_back);
            return;
        }
        if (id == ids::uncheck_all)
        {
            // 해제는 숨은 행까지 한다. 덜 지우는 쪽이라 보지 못해도 안전하다.
            const std::vector<std::u8string> touched { state_.checked.begin(), state_.checked.end() };
            set_checks({}, touched);
            return;
        }
        if (id.starts_with(ids::check_class_prefix))
        {
            const command_status status { evaluate_command(state_, id) };
            const std::optional<display_class> kind { command_class(id) };
            if (kind.has_value() == false)
                return;
            // 모두 체크돼 있으면 해제하고, 아니면 모두 체크한다(메뉴의 체크 표시와 같은 뜻 — class_fully_checked).
            bulk_check_result bulk { apply_bulk_check(state_, bulk_check_kind::check_class, kind, status.checked) };
            set_checks(std::move(bulk.checked), bulk.touched);
            notify_held_back(bulk.held_back);
            return;
        }
        if (id == ids::reset_checks)
        {
            state_.checked = default_checked_keys(*state_.rows, *state_.classes);
            state_.manual_checks.clear();
            refresh_totals();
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
        if (id == ids::hide_protected)
        {
            state_.settings.hide_protected_rows = state_.settings.hide_protected_rows == false;
            persist();
            refresh_visible_rows();
            return;
        }
        if (id == ids::basis_allocated || id == ids::basis_logical)
        {
            const size_basis basis { id == ids::basis_logical ? size_basis::logical : size_basis::allocated };
            if (state_.settings.basis == basis)
                return;
            state_.settings.basis = basis;
            persist();
            treemap_.clear();
            rebuild_rows();
            return;
        }
        if (id == ids::theme_system || id == ids::theme_light || id == ids::theme_dark)
        {
            // 메뉴로 고르면 명령줄 --theme도 풀린다. 사용자가 지금 고른 것이 이긴다.
            state_.theme_override.reset();
            state_.settings.theme = id == ids::theme_light ? theme_choice::light : (id == ids::theme_dark ? theme_choice::dark : theme_choice::system);
            persist();
            return;
        }
        if (id == ids::panel)
        {
            state_.settings.panel_visible = state_.settings.panel_visible == false;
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
            , .title = folder ? u8"폴더 열기(여러 작업 영역)" : u8"작업 영역 열기"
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
            push_toast(u8"폴더를 찾을 수 없습니다 — " + stored, luil::ui_severity::warning, u8"빼기", toast_action::forget_recent, {}, stored);
            return;
        }
        open_workspace(stored, mode);
    }

    void cleaner_driver::forget_recent_entry(const std::u8string_view path)
    {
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
        if (state_.workspace_path.empty())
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

    void cleaner_driver::open_workspace(const std::u8string_view path, const open_mode mode)
    {
        const std::optional<std::u8string> directory { existing_directory(path) };
        if (directory.has_value() == false)
        {
            push_toast(u8"폴더를 찾지 못했습니다: " + std::u8string { path }, luil::ui_severity::error);
            return;
        }
        if (*directory != state_.workspace_path || mode != state_.mode)
        {
            // 다른 작업 영역이거나 같은 폴더를 다른 방식으로 연다. 앞 결과와 화면 상태를 모두 버린다.
            state_.result.reset();
            state_.classes.reset();
            state_.rows.reset();
            state_.row_items.reset();
            state_.checked.clear();
            state_.manual_checks.clear();
            state_.selected.clear();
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
            treemap_.clear();
            carry_ = check_carry::defaults;
        }
        else if (state_.stage == app_stage::main)
        {
            carry_ = check_carry::keep_keys;
            carried_checked_ = state_.checked;
            carried_manual_ = state_.manual_checks;
        }
        state_.workspace_path = *directory;
        state_.workspace_name = leaf_name(*directory);
        state_.mode = mode;
        record_recent();
        begin_scan();
    }

    void cleaner_driver::close_workspace()
    {
        scanner_.cancel();
        scan_generation_ = 0;
        // 닫은 곳에 키보드 커서를 둔다. 시작 화면에서 Tab으로 목록에 들어오면 방금 닫은 행에 선다.
        std::u8string closed { state_.workspace_path };
        state_ = app_state {
            .recent_cursor = std::move(closed)
            , .settings = std::move(state_.settings)
            , .theme_override = state_.theme_override
            , .toasts = std::move(state_.toasts)
            , .toast_serial = state_.toast_serial
            , .rule_undos = std::move(state_.rule_undos)
        };
        state_.settings_draft = state_.settings;
        treemap_.clear();
        carry_ = check_carry::defaults;
        restore_checks_.reset();
        enter_welcome();
    }

    void cleaner_driver::begin_scan()
    {
        // 알림은 결과가 올 때 새로 짓는다. 다시 스캔을 취소하면 앞 결과의 알림이 그대로 맞다.
        state_.stage = app_stage::scanning;
        std::erase_if(state_.notices, [](const workspace_notice& notice) { return notice.key == u8"scan-failed"; });
        state_.progress = {};
        state_.table_scroll = 0.0f;
        scan_started_ = std::chrono::steady_clock::now();
        state_.menu.reset();
        state_.tooltip_tile.clear();
        pending_options_ = current_classify_options();
        scan_generation_ = scanner_.start(to_wide(state_.workspace_path), pending_options_);
        state_.progress.threads = scanner_.thread_count();
    }

    void cleaner_driver::cancel_scan()
    {
        if (state_.stage != app_stage::scanning)
            return;
        // 부분 결과는 보이지 않는다(spec 3.2). 이전 결과가 있으면 그리로, 없으면 시작 화면으로 돌아간다.
        scanner_.cancel();
        scan_generation_ = 0;
        carry_ = check_carry::defaults;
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
    }

    void cleaner_driver::reclassify()
    {
        // 스캔 중이면 그 스캔이 끝난 뒤 finish_scan이 들고 간 옵션과 지금 옵션이 다른 것을 보고 다시 판정한다.
        if (state_.stage != app_stage::main || state_.result == nullptr)
            return;
        carry_ = check_carry::verdict_policy;
        pending_options_ = current_classify_options();
        scan_generation_ = scanner_.reclassify(state_.result, pending_options_);
    }

    void cleaner_driver::finish_scan(const scan_finished_intent& finished)
    {
        if (finished.generation == 0 || finished.generation != scan_generation_)
            return;
        scan_generation_ = 0;
        if (finished.cancelled)
            return;

        if (finished.error.empty() == false || finished.result == nullptr || finished.classes == nullptr)
        {
            carry_ = check_carry::defaults;
            restore_checks_.reset();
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
            state_.notices.push_back({
                .key = u8"scan-failed"
                , .severity = luil::ui_severity::error
                , .title = u8"스캔하지 못했습니다"
                , .message = finished.error.empty() ? std::u8string { u8"결과를 받지 못했습니다." } : finished.error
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
            push_toast(std::u8string { folder_is_workspace_toast }, luil::ui_severity::info, {}, toast_action::none, toast_long);
        }

        const bool same_result { state_.result == finished.result };
        const auto rows { std::make_shared<const std::vector<artifact_row>>(build_artifact_rows(*finished.result, *finished.classes, state_.settings.basis)) };

        if (restore_checks_.has_value())
        {
            // 되돌리기다. 바꾸기 전의 체크를 그대로 되살린다(이제 체크할 수 없는 행만 뺀다).
            state_.checked.clear();
            state_.manual_checks.clear();
            for (const std::u8string& key : restore_checks_->checked)
            {
                if (const artifact_row* const row { find_row(*rows, key) }; row != nullptr && row->checkable)
                    state_.checked.insert(key);
            }
            for (const std::u8string& key : restore_checks_->manual_checks)
            {
                if (find_row(*rows, key) != nullptr)
                    state_.manual_checks.insert(key);
            }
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
            const std::shared_ptr<const std::vector<artifact_row>> before_rows { state_.rows };
            state_.checked.clear();
            state_.manual_checks.clear();
            for (const std::u8string& key : carried_checked_)
            {
                const artifact_row* const row { find_row(*rows, key) };
                if (row == nullptr || row->checkable == false)
                    continue;
                if (row->handwritten_suspect)
                {
                    const artifact_row* const old_row { before_rows != nullptr ? find_row(*before_rows, key) : nullptr };
                    if (old_row == nullptr || old_row->handwritten_suspect == false)
                        continue;
                }
                state_.checked.insert(key);
            }
            for (const std::u8string& key : carried_manual_)
            {
                if (find_row(*rows, key) != nullptr)
                    state_.manual_checks.insert(key);
            }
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
        state_.rows = rows;
        if (same_result == false)
        {
            state_.fixed_drive = is_fixed_drive(to_wide(state_.workspace_path));
            state_.last_scan_time = std::chrono::system_clock::now();
            state_.last_scan_duration = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - scan_started_);
        }

        if (node_exists(*state_.result, state_.zoom) == false)
            state_.zoom.clear();
        // 빈 선택은 루트다. 작업 영역 하나로 연 곳은 첫 산출물 행을 고른다. 폴더 열기로 연 곳은 루트에 둔다 — 상세 카드가
        // "여러 작업 영역 · 작업 영역 N개"와 찾은 작업 영역을 먼저 보인다(첫 행은 여러 작업 영역 중 하나의 것일 뿐이다).
        if (node_exists(*state_.result, state_.selected) == false)
            state_.selected.clear();
        if (state_.selected.empty() && state_.mode == open_mode::workspace)
            state_.selected = rows->empty() ? std::u8string {} : rows->front().key;

        state_.notices = make_notices(*state_.result, *state_.classes);
        refresh_visible_rows();
        refresh_totals();
        state_.stage = app_stage::main;
        update_progress(std::chrono::steady_clock::now());
        // 시작 화면 최근 목록의 "마지막 크기"와 산출물 막대다. 다시 판정만 해도 산출물 크기가 바뀌므로 매번 맞춘다.
        update_recent_sizes();

        // 스캔·판정하는 사이 판정 옵션이 바뀌었으면 새 옵션으로 다시 판정한다. 값으로 견준다(classify_options::operator==).
        if (pending_options_ != current_classify_options())
        {
            carry_ = check_carry::verdict_policy;
            pending_options_ = current_classify_options();
            scan_generation_ = scanner_.reclassify(state_.result, pending_options_);
        }
    }

    classify_options cleaner_driver::current_classify_options() const
    {
        return classify_options {
            .check_medium_by_default = state_.settings.check_medium_by_default
            , .check_redownload_by_default = state_.settings.check_redownload_by_default
            , .user_rules = state_.settings.user_rules
            , .mode = state_.mode
        };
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
        const artifact_row* const row { find_row(*state_.rows, key) };
        // 보호 행은 체크 칸을 세우지 않지만 Space·메뉴는 행에서 온다. 여기서 한 번 더 거른다.
        if (row == nullptr || row->checkable == false)
            return;
        std::set<std::u8string> checked { state_.checked };
        if (checked.erase(row->key) == 0)
            checked.insert(row->key);
        set_checks(std::move(checked), { row->key });
    }

    void cleaner_driver::notify_held_back(const std::size_t count)
    {
        if (count == 0)
            return;
        push_toast(u8"손으로 쓴 파일이 의심되는 항목 " + format_count(count) + u8"개는 체크하지 않았습니다 — 한 행씩 확인하고 체크하세요"
            , luil::ui_severity::warning, {}, toast_action::none, toast_long
        );
    }

    void cleaner_driver::set_checks(std::set<std::u8string> checked, const std::vector<std::u8string>& touched)
    {
        // 손으로 바꾼 행이다. 다시 판정해도 판정이 그대로면 이 체크를 지킨다.
        for (const std::u8string& key : touched)
            state_.manual_checks.insert(key);
        state_.checked = std::move(checked);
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
        };
        const bool enabled { wsc::toggle_builtin_group(state_.settings.user_rules, *group) };
        if (state_.settings.user_rules.disabled_rules == undo.disabled_rules)
            return;
        persist();
        // 묶음 이름 끝이 받침 유무가 제각각이라("캐시(VS-01·03·04)") 조사를 붙이지 않는 꼴로 쓴다.
        const std::u8string text { (enabled ? u8"기본 규칙을 켰습니다: " : u8"기본 규칙을 껐습니다: ") + group_label(*group) };
        undo.toast = push_toast(text, luil::ui_severity::info, u8"되돌리기", toast_action::undo_builtin_rules, toast_with_action);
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
        state_.settings.user_rules.disabled_rules = undo.disabled_rules;
        persist();
        if (state_.stage == app_stage::main && state_.result != nullptr)
            restore_checks_ = std::move(undo);
        reclassify();
        push_toast(u8"기본 규칙을 되돌렸습니다", luil::ui_severity::info);
    }

    void cleaner_driver::request_delete()
    {
        if (state_.stage != app_stage::main || state_.modal != modal_kind::none || state_.fixed_drive == false)
            return;
        if (state_.result == nullptr || state_.classes == nullptr || state_.rows == nullptr)
            return;
        std::vector<std::size_t> checked_verdicts {};
        for (const artifact_row& row : *state_.rows)
        {
            if (row.checkable && state_.checked.contains(row.key))
                checked_verdicts.push_back(row.verdict_index);
        }
        auto plan { std::make_shared<const delete_plan>(make_delete_plan(*state_.result, *state_.classes, checked_verdicts)) };
        if (plan->items.empty())
            return;
        state_.menu.reset();
        state_.menu_bar = {};
        state_.palette_open = false;
        state_.confirm = make_confirm_view(*state_.result, *state_.classes, std::move(plan));
        state_.confirm->rescan_after = state_.settings.rescan_after_delete;
        state_.modal = modal_kind::confirm_delete;
    }

    void cleaner_driver::confirm_delete(const confirm_delete_intent& confirm)
    {
        if (state_.modal != modal_kind::confirm_delete || state_.confirm.has_value() == false)
            return;
        if (confirm.key != confirm_delete_key)
        {
            state_.confirm.reset();
            state_.modal = modal_kind::none;
            return;
        }
        // 수동 파일 의심 묶음이 있으면 "목록을 확인했습니다"가 켜져야 한다. 단추가 꺼져 있어도 UIA Invoke·키로 intent가 바로 올 수 있다.
        if (state_.confirm->can_confirm() == false)
            return;
        // 대화상자를 열 때 지은 계획을 그대로 실행한다. 사용자가 본 목록이 곧 지우는 목록이다.
        std::shared_ptr<const delete_plan> plan { state_.confirm->plan };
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
            , .total_bytes = plan->total_bytes
            , .cancel_requested = false
        };
        state_.modal = modal_kind::deleting;
        delete_generation_ = deleter_.start(std::move(plan), to_wide(state_.workspace_path), delete_log_directory(options_.settings_path), state_.mode);
    }

    void cleaner_driver::finish_delete(const delete_finished_intent& finished)
    {
        if (finished.generation == 0 || finished.generation != delete_generation_)
            return;
        delete_generation_ = 0;
        state_.modal = modal_kind::none;
        state_.deleting = {};
        if (finished.log_error.empty() == false)
            push_toast(u8"삭제 기록을 남기지 못했습니다: " + finished.log_error, luil::ui_severity::warning, {}, toast_action::none, toast_with_action);
        if (state_.result == nullptr || finished.report == nullptr)
            return;
        state_.delete_result = make_result_view(*state_.result, *finished.report, state_.workspace_path);
        state_.result_scroll = 0.0f;
        if (rescan_after_delete_ && closed_.load() == false)
        {
            // 옮긴 항목은 다시 스캔하면 사라져 체크도 함께 빠진다. 남은(실패·취소) 항목의 체크는 그대로 둔다.
            carry_ = check_carry::keep_keys;
            carried_checked_ = state_.checked;
            carried_manual_ = state_.manual_checks;
            state_.delete_result->rescanned = true;
            begin_scan();
        }
    }

    void cleaner_driver::close_result(const bool force_rescan)
    {
        if (state_.delete_result.has_value() == false || state_.stage == app_stage::scanning || state_.modal != modal_kind::none)
            return;
        const bool rescanned { state_.delete_result->rescanned };
        state_.delete_result.reset();
        state_.result_scroll = 0.0f;
        // 다시 스캔하지 않고 끝냈으면 지금 화면은 옮기기 전 그대로다. 닫으면서 다시 스캔한다(spec S5 "닫기 → 재스캔").
        // "다시 스캔" 단추는 이미 다시 스캔했어도 한 번 더 한다 — 건너뛴 까닭(링크·마커 등)을 손으로 고친 뒤 누르는 단추다.
        if ((rescanned == false || force_rescan) && state_.workspace_path.empty() == false)
        {
            carry_ = check_carry::keep_keys;
            carried_checked_ = state_.checked;
            carried_manual_ = state_.manual_checks;
            begin_scan();
        }
    }

    void cleaner_driver::close_settings(const bool save)
    {
        if (state_.modal != modal_kind::settings)
            return;
        state_.modal = modal_kind::none;
        if (save == false)
        {
            state_.settings_draft = state_.settings;
            return;
        }
        const bool judgment_changed { state_.settings.check_medium_by_default != state_.settings_draft.check_medium_by_default
            || state_.settings.check_redownload_by_default != state_.settings_draft.check_redownload_by_default
        };
        if (state_.settings_draft.theme != state_.settings.theme)
            state_.theme_override.reset();
        state_.settings = state_.settings_draft;
        persist();
        // 기본 체크 설정이 바뀌었으면 판정만 다시 한다. 손대지 않은 행은 새 기본 체크를 따르고, 손으로 바꾼 행은 그대로다.
        if (judgment_changed)
            reclassify();
    }

    void cleaner_driver::open_palette()
    {
        // 열 때마다 빈 질의에서 시작한다 — 지난 질의가 남으면 첫 결과가 엉뚱한 명령이다.
        state_.palette_open = true;
        state_.palette_query = {};
        state_.palette_composition.reset();
        state_.menu.reset();
        state_.menu_bar = {};
        state_.focus_target = u8"palette";
        ++state_.focus_revision;
    }

    void cleaner_driver::edit_text(const luil::text_edit_request& request)
    {
        if (request.target == target_palette)
        {
            luil::apply_text_edit(state_.palette_query, request);
            return;
        }
        if (request.target == target_search)
        {
            luil::apply_text_edit(state_.search, request);
            state_.table_scroll = 0.0f;
            refresh_visible_rows();
        }
    }

    void cleaner_driver::compose_text(const luil::text_composition_event& event)
    {
        std::optional<luil::text_composition_event>* slot { nullptr };
        if (event.target == target_palette)
            slot = &state_.palette_composition;
        else if (event.target == target_search)
            slot = &state_.search_composition;
        if (slot == nullptr)
            return;
        if (event.composing)
            *slot = event;
        else
            slot->reset();
        if (event.target == target_search)
            refresh_visible_rows();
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
        state_.toasts.erase(found);
        if (action == toast_action::undo_builtin_rules)
            undo_builtin_rules(id);
        else if (action == toast_action::retry_save)
            persist();
        else if (action == toast_action::forget_recent)
            forget_recent_entry(target);
    }

    void cleaner_driver::open_log_folder()
    {
        const std::wstring directory { delete_log_directory(options_.settings_path) };
        // 없는 폴더를 만들어 열지 않는다. 빈 폴더를 여는 것보다 아직 기록이 없다고 말하는 쪽이 맞다.
        if (folder_exists(directory) == false)
        {
            push_toast(u8"아직 삭제 기록이 없습니다", luil::ui_severity::info);
            return;
        }
        if (options_.shell.open_folder(to_utf8(directory)) == false)
            push_toast(u8"로그 폴더를 열지 못했습니다", luil::ui_severity::error);
    }

    void cleaner_driver::copy_selected_path()
    {
        if (options_.shell.copy(absolute_path(state_.selected)))
            push_toast(u8"경로를 복사했습니다", luil::ui_severity::success);
        else
            push_toast(u8"경로를 복사하지 못했습니다", luil::ui_severity::error);
    }

    void cleaner_driver::reveal_selected()
    {
        if (options_.shell.reveal(absolute_path(state_.selected)) == false)
            push_toast(u8"탐색기에서 보지 못했습니다", luil::ui_severity::error);
    }

    void cleaner_driver::persist()
    {
        if (options_.settings_path.empty())
            return;
        std::u8string error {};
        if (save_settings(options_.settings_path, state_.settings, &error))
            return;
        // 같은 실패를 겹쳐 쌓지 않는다. 앞 알림을 새 것으로 바꾼다.
        std::erase_if(state_.toasts, [](const app_toast& toast) { return toast.action == toast_action::retry_save; });
        push_toast(u8"설정을 저장하지 못했습니다: " + error, luil::ui_severity::error, u8"재시도", toast_action::retry_save, toast_long);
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
    }

    void cleaner_driver::refresh_totals()
    {
        if (state_.result == nullptr || state_.classes == nullptr || state_.rows == nullptr)
        {
            state_.totals = {};
            return;
        }
        state_.totals = compute_totals(*state_.result, *state_.classes, *state_.rows, state_.checked, state_.settings.basis);
    }

    void cleaner_driver::refresh_visible_rows()
    {
        state_.row_items = std::make_shared<const std::vector<luil::virtual_list_item>>(build_visible_items(state_));
        const float limit { static_cast<float>(state_.row_items->size()) * table_row_height };
        state_.table_scroll = std::clamp(state_.table_scroll, 0.0f, limit);
    }

    void cleaner_driver::rebuild_rows()
    {
        if (state_.result == nullptr || state_.classes == nullptr)
            return;
        state_.rows = std::make_shared<const std::vector<artifact_row>>(build_artifact_rows(*state_.result, *state_.classes, state_.settings.basis));
        refresh_visible_rows();
        refresh_totals();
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
    }

    void cleaner_driver::dismiss_notice(const std::u8string_view key)
    {
        std::erase_if(state_.notices, [key](const workspace_notice& notice) { return notice.key == key; });
    }

    std::shared_ptr<const luil::ui_frame> cleaner_driver::make_frame()
    {
        // 단위: arrange의 slot은 물리 픽셀, 요소 설정의 길이는 논리 픽셀이다. scale이 둘을 잇는다.
        const float scale { metrics_.scale > 0.0f ? metrics_.scale : 1.0f };
        const float width { metrics_.width > 0.0f ? metrics_.width : 1280.0f * scale };
        const float height { metrics_.height > 0.0f ? metrics_.height : 800.0f * scale };

        auto root { std::make_unique<luil::root_element>() };
        root->arrange({ { 0.0f, 0.0f, width, height }, scale });

        const luil::caption_config caption_config { make_app_caption(&state_) };
        const float caption_height { luil::caption_element::height_for(caption_config) * scale };
        auto caption { std::make_unique<luil::caption_element>(caption_config) };
        caption->arrange({ { 0.0f, 0.0f, width, caption_height }, scale });
        root->add(std::move(caption));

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
        if (state_.stage == app_stage::welcome)
        {
            body = build_welcome_view(state_, width / scale, body_height / scale, std::chrono::system_clock::now());
        }
        else
        {
            std::shared_ptr<const treemap_model> treemap {};
            if (state_.stage == app_stage::main && state_.result != nullptr)
            {
                const luil::size_f area { treemap_area_size(state_, width / scale, body_height / scale, scale) };
                // 크기 기준은 배치 옵션으로 넘긴다. 결과를 논리 크기로 고쳐 쓴 사본을 따로 들지 않는다.
                const treemap_measure measure { state_.settings.basis == size_basis::logical ? treemap_measure::logical : treemap_measure::allocated };
                treemap = treemap_.get(state_.result, state_.classes, state_.zoom, area.width, area.height, measure);
            }
            body = build_workspace_view(state_, width / scale, scale, std::move(treemap));
        }
        body->arrange({ body_slot, scale });
        root->add(std::move(body));

        // 모달은 메뉴 막대 줄 아래 작업 영역을 덮는다. caption은 창 끌기·닫기를 위해 남기고 막대는 끈다.
        std::unique_ptr<luil::ui_element> modal {};
        if (state_.modal == modal_kind::confirm_delete)
            modal = build_confirm_dialog(state_, width / scale, body_height / scale);
        else if (state_.modal == modal_kind::deleting)
            modal = build_deleting_dialog(state_, width / scale, body_height / scale);
        else if (state_.modal == modal_kind::settings)
            modal = build_settings_dialog(state_, width / scale, body_height / scale);
        if (modal != nullptr)
        {
            modal->arrange({ body_slot, scale });
            root->add(std::move(modal));
        }

        // 알림은 아래 가운데, 요약 막대 위 12다. 쌓을 자리만 잡고 빈 자리는 누름을 아래로 흘린다.
        if (state_.toasts.empty() == false)
        {
            const float stack_width { std::min(toast_stack_width * scale, width) };
            const float stack_height { toast_stack_height() * scale };
            const float bottom { height - (summary_bar_height + toast_bottom_gap) * scale };
            auto stack { build_toast_stack(state_) };
            stack->arrange({ { (width - stack_width) / 2.0f, std::max(top, bottom - stack_height), stack_width, std::min(stack_height, std::max(0.0f, bottom - top)) }, scale });
            root->add(std::move(stack));
        }

        auto frame { std::make_shared<luil::ui_frame>() };
        frame->tree = std::make_shared<const luil::ui_tree>(std::move(root));
        frame->appearance = luil::appearance_settings { .theme = to_theme_preference(effective_theme(state_)) };
        // 판정 근거·현재 경로는 열이 맞아야 읽힌다. 한글은 luil이 UI 글꼴로 메운다.
        frame->fonts.code_family = u8"Consolas";
        frame->file_dialog = state_.file_dialog;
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
        if (std::optional<luil::ui_popup> menu { build_node_menu(state_, scale) }; menu.has_value())
            frame->popups.push_back(std::move(*menu));
        if (std::optional<luil::ui_popup> palette { build_command_palette(state_, width / scale, top / scale, scale) }; palette.has_value())
            frame->popups.push_back(std::move(*palette));
        if (state_.focus_revision > 0)
        {
            if (state_.focus_target == u8"palette" && state_.palette_open)
                frame->focus = luil::focus_request { .id = state_.focus_revision, .surface = std::u8string { palette_popup_id }, .target = { luil::ui_element_kind::command_palette_search, std::u8string { palette_popup_id } } };
            else if (state_.focus_target == u8"search")
                frame->focus = luil::focus_request { .id = state_.focus_revision, .target = { kind_search_input, std::u8string { search_input_owner } } };
        }
        return frame;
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
        relay_.drain([this](luil::app_message drained) { dispatch(std::move(drained)); });
        if (state_.stage == app_stage::scanning)
            update_progress(now);
        if (state_.modal == modal_kind::deleting)
            state_.deleting.completed = deleter_.completed();
        expire_toasts(now);
    }

    result_relay& cleaner_driver::relay() noexcept
    {
        return relay_;
    }

    std::optional<luil::text_input_target> cleaner_policy::text_target_of(const luil::ui_element_kind kind) const
    {
        if (kind == kind_search_input)
            return target_search;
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
        return luil::route_wheel(tree, event, scroll_delta);
    }

    std::vector<luil::input_action> cleaner_policy::on_focus_moved(const luil::ui_tree& tree, const luil::ui_element_id& focused)
    {
        return luil::route_reveal(tree, focused);
    }

    std::vector<luil::input_action> cleaner_policy::on_key(const luil::ui_tree*, const luil::key_pressed_event& event, const luil::interaction_snapshot& snapshot)
    {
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
        return { luil::make_app_action(run_command_intent { *id, true }) };
    }

    cleaner_delegate::cleaner_delegate(result_relay* const relay) noexcept
        : relay_ { relay }
    {
    }

    void cleaner_delegate::on_started(luil::app_host& host)
    {
        if (relay_ != nullptr)
            relay_->bind(host);
    }

    void cleaner_delegate::on_native_window_destroying(luil::app_host&)
    {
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
