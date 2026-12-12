#include "presentation/cleaner_driver.h"

#include "presentation/path_text.h"
#include "presentation/views/app_caption.h"
#include "presentation/views/delete_dialogs.h"
#include "presentation/views/detail_card.h"
#include "presentation/views/main_view.h"
#include "presentation/views/node_menu.h"
#include "presentation/views/result_card.h"
#include "presentation/views/settings_dialog.h"
#include "presentation/views/welcome_view.h"
#include "presentation/workspace_view_model.h"

#include "domain/size_format.h"
#include "infrastructure/win32/drive_kind.h"

#include <algorithm>
#include <utility>

namespace wsc {
    namespace {
        // 스캔 중 진행 카드를 다시 그리는 주기다. 메시지를 쏟지 않고 이 주기로 원자 카운터를 읽는다.
        constexpr std::chrono::milliseconds progress_interval { 100 };
        constexpr float table_row_height { 24.0f };
        constexpr float result_row_height { 48.0f };

        [[nodiscard]] bool same_options(const classify_options& left, const classify_options& right) noexcept
        {
            return left.check_medium_by_default == right.check_medium_by_default
                && left.check_redownload_by_default == right.check_redownload_by_default;
        }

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
    }

    cleaner_driver::cleaner_driver(cleaner_options options)
        : options_ { std::move(options) }
        , scanner_ { [this](luil::app_message message) { relay_.post(std::move(message)); } }
        , deleter_ { [this](luil::app_message message) { relay_.post(std::move(message)); } }
    {
        state_.theme = options_.theme;
        state_.settings.theme = options_.theme;
        state_.settings_draft = state_.settings;
    }

    void cleaner_driver::start()
    {
        if (options_.initial_workspace.empty() == false)
            open_workspace(options_.initial_workspace);
    }

    void cleaner_driver::handle(luil::app_message message)
    {
        // 작업 결과가 먼저다. 깨우기 메시지든 사용자 입력이든 큐에 쌓인 결과를 도착 순서대로 꺼낸다.
        relay_.drain([this](luil::app_message drained) { dispatch(std::move(drained)); });
        dispatch(std::move(message));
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
        if (message.get<open_dialog_intent>() != nullptr)
        {
            if (state_.modal != modal_kind::none)
                return;
            state_.file_dialog = luil::file_dialog_request {
                .id = ++dialog_revision_
                , .kind = luil::file_dialog_kind::folder
                , .title = u8"작업 영역 열기"
                , .initial_folder = state_.workspace_path
            };
            return;
        }
        if (const auto* const result { message.get<luil::file_dialog_result>() }; result != nullptr)
        {
            if (state_.file_dialog.has_value() == false || state_.file_dialog->id != result->id)
                return;
            state_.file_dialog.reset();
            if (result->status == luil::file_dialog_status::chosen && result->paths.empty() == false)
                open_workspace(result->paths.front());
            return;
        }
        if (const auto* const open { message.get<open_workspace_intent>() }; open != nullptr)
        {
            // 끌어 놓기는 모달 위에서도 온다. 삭제 중에 작업 영역을 바꾸면 결과가 엉뚱한 곳에 붙는다.
            if (state_.modal != modal_kind::none)
                return;
            open_workspace(open->path);
            return;
        }
        if (message.get<rescan_intent>() != nullptr)
        {
            if (state_.workspace_path.empty() || workspace_locked())
                return;
            if (state_.stage == app_stage::main)
                carried_checked_ = state_.checked;
            begin_scan();
            return;
        }
        if (message.get<cancel_scan_intent>() != nullptr)
        {
            if (state_.stage != app_stage::scanning)
                return;
            // 부분 결과는 보이지 않는다(spec 3.2). 이전 결과가 있으면 그리로, 없으면 시작 화면으로 돌아간다.
            scanner_.cancel();
            scan_generation_ = 0;
            carried_checked_.reset();
            if (state_.result != nullptr)
            {
                state_.stage = app_stage::main;
            }
            else
            {
                state_.stage = app_stage::welcome;
                state_.workspace_path.clear();
                state_.workspace_name.clear();
            }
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
                state_.zoom = navigate->key;
            return;
        }
        if (message.get<navigate_up_intent>() != nullptr)
        {
            if (state_.modal == modal_kind::none)
                state_.zoom = parent_key(state_.zoom);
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
            // 우클릭한 것을 먼저 고른다. 메뉴가 무엇에 대한 것인지 표·트리맵·상세 카드가 함께 보인다.
            state_.selected = open_menu->key;
            state_.menu = node_menu_state { open_menu->key, open_menu->x, open_menu->y };
            return;
        }
        if (const auto* const menu_select { message.get<node_menu_select_intent>() }; menu_select != nullptr)
        {
            if (state_.menu.has_value() == false)
                return;
            const std::u8string key { state_.menu->key };
            state_.menu.reset();
            if (menu_select->item == menu_item_zoom)
                zoom_into(key);
            else if (menu_select->item == menu_item_check)
                toggle_check(key);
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
            state_.panel_width = clamp_panel_width(state_.panel_width + resize->delta, metrics_.width / scale);
            return;
        }
        if (const auto* const scroll { message.get<table_scroll_intent>() }; scroll != nullptr)
        {
            const float limit { state_.rows != nullptr ? static_cast<float>(state_.rows->size()) * table_row_height : 0.0f };
            state_.table_scroll = std::clamp(state_.table_scroll + scroll->delta, 0.0f, limit);
            return;
        }
        if (const auto* const scroll_to { message.get<table_scroll_to_intent>() }; scroll_to != nullptr)
        {
            const float limit { state_.rows != nullptr ? static_cast<float>(state_.rows->size()) * table_row_height : 0.0f };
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
                close_result();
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
            close_result();
            return;
        }
        if (message.get<settings_intent>() != nullptr)
        {
            if (state_.modal != modal_kind::none)
                return;
            state_.menu.reset();
            state_.settings_draft = state_.settings;
            state_.modal = modal_kind::settings;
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
                state_.settings_draft.check_medium = state_.settings_draft.check_medium == false;
            return;
        }
        if (message.get<settings_toggle_redownload_intent>() != nullptr)
        {
            if (state_.modal == modal_kind::settings)
                state_.settings_draft.check_redownload = state_.settings_draft.check_redownload == false;
            return;
        }
        if (const auto* const close { message.get<close_settings_intent>() }; close != nullptr)
        {
            close_settings(close->save);
            return;
        }
    }

    void cleaner_driver::open_workspace(const std::u8string_view path)
    {
        const std::optional<std::u8string> directory { existing_directory(path) };
        if (directory.has_value() == false)
            return;
        if (*directory != state_.workspace_path)
        {
            // 다른 작업 영역이다. 앞 결과와 화면 상태를 모두 버린다.
            state_.result.reset();
            state_.classes.reset();
            state_.rows.reset();
            state_.row_items.reset();
            state_.checked.clear();
            state_.selected.clear();
            state_.zoom.clear();
            state_.totals = {};
            state_.notices.clear();
            state_.delete_result.reset();
            state_.menu.reset();
            state_.tooltip_tile.clear();
            treemap_.clear();
            carried_checked_.reset();
        }
        else if (state_.stage == app_stage::main)
        {
            carried_checked_ = state_.checked;
        }
        state_.workspace_path = *directory;
        state_.workspace_name = leaf_name(*directory);
        begin_scan();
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

    void cleaner_driver::finish_scan(const scan_finished_intent& finished)
    {
        if (finished.generation == 0 || finished.generation != scan_generation_)
            return;
        scan_generation_ = 0;
        if (finished.cancelled)
            return;

        if (finished.error.empty() == false || finished.result == nullptr || finished.classes == nullptr)
        {
            carried_checked_.reset();
            if (state_.result != nullptr)
            {
                state_.stage = app_stage::main;
            }
            else
            {
                state_.stage = app_stage::welcome;
                state_.workspace_path.clear();
                state_.workspace_name.clear();
            }
            state_.notices.push_back({
                .key = u8"scan-failed"
                , .severity = luil::ui_severity::error
                , .title = u8"스캔하지 못했습니다"
                , .message = finished.error.empty() ? std::u8string { u8"결과를 받지 못했습니다." } : finished.error
            });
            return;
        }

        const bool same_result { state_.result == finished.result };
        state_.result = finished.result;
        state_.classes = finished.classes;
        if (same_result == false)
            state_.fixed_drive = is_fixed_drive(to_wide(state_.workspace_path));
        auto rows { std::make_shared<std::vector<artifact_row>>(build_artifact_rows(*state_.result, *state_.classes)) };
        state_.row_items = std::make_shared<const std::vector<luil::virtual_list_item>>(build_row_items(*rows));
        state_.rows = rows;

        if (carried_checked_.has_value())
        {
            // 다시 스캔이면 사용자가 고른 것을 되살린다. 사라졌거나 이제 체크할 수 없는 행은 뺀다.
            state_.checked.clear();
            for (const std::u8string& key : *carried_checked_)
            {
                const artifact_row* const row { find_row(*rows, key) };
                if (row != nullptr && row->checkable)
                    state_.checked.insert(key);
            }
            carried_checked_.reset();
        }
        else
        {
            state_.checked = default_checked_keys(*rows, *state_.classes);
        }

        if (node_exists(*state_.result, state_.zoom) == false)
            state_.zoom.clear();
        if (state_.selected.empty() || node_exists(*state_.result, state_.selected) == false)
            state_.selected = rows->empty() ? std::u8string {} : rows->front().key;

        state_.notices = make_notices(*state_.result, *state_.classes);
        refresh_totals();
        state_.stage = app_stage::main;
        update_progress(std::chrono::steady_clock::now());

        // 스캔하는 사이 설정에서 판정 옵션을 바꿨으면 새 옵션으로 다시 분류한다.
        if (same_options(pending_options_, current_classify_options()) == false)
        {
            pending_options_ = current_classify_options();
            scan_generation_ = scanner_.reclassify(state_.result, pending_options_);
        }
    }

    classify_options cleaner_driver::current_classify_options() const noexcept
    {
        return classify_options {
            .check_medium_by_default = state_.settings.check_medium
            , .check_redownload_by_default = state_.settings.check_redownload
        };
    }

    bool cleaner_driver::workspace_locked() const noexcept
    {
        return state_.modal != modal_kind::none || state_.stage == app_stage::scanning;
    }

    void cleaner_driver::toggle_check(const std::u8string& key)
    {
        if (state_.rows == nullptr || state_.modal != modal_kind::none)
            return;
        const artifact_row* const row { find_row(*state_.rows, key) };
        // 보호 행은 체크 칸을 세우지 않지만 Space·Enter·메뉴는 행에서 온다. 여기서 한 번 더 거른다.
        if (row == nullptr || row->checkable == false)
            return;
        if (state_.checked.erase(row->key) == 0)
            state_.checked.insert(row->key);
        refresh_totals();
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
        state_.zoom = enterable ? key : parent_key(key);
        state_.tooltip_tile.clear();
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
        state_.confirm = make_confirm_view(*state_.result, *state_.classes, std::move(plan));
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
        // 대화상자를 열 때 지은 계획을 그대로 실행한다. 사용자가 본 목록이 곧 지우는 목록이다.
        std::shared_ptr<const delete_plan> plan { state_.confirm->plan };
        rescan_after_delete_ = state_.confirm->rescan_after;
        state_.confirm.reset();
        state_.delete_result.reset();
        state_.deleting = delete_running_view {
            .completed = 0
            , .total = static_cast<std::uint32_t>(plan->items.size())
            , .total_bytes = plan->total_bytes
            , .cancel_requested = false
        };
        state_.modal = modal_kind::deleting;
        delete_generation_ = deleter_.start(std::move(plan), to_wide(state_.workspace_path));
    }

    void cleaner_driver::finish_delete(const delete_finished_intent& finished)
    {
        if (finished.generation == 0 || finished.generation != delete_generation_)
            return;
        delete_generation_ = 0;
        state_.modal = modal_kind::none;
        state_.deleting = {};
        if (state_.result == nullptr || finished.report == nullptr)
            return;
        state_.delete_result = make_result_view(*state_.result, *finished.report, state_.workspace_path);
        state_.result_scroll = 0.0f;
        if (rescan_after_delete_ && closed_.load() == false)
        {
            // 옮긴 항목은 다시 스캔하면 사라져 체크도 함께 빠진다. 남은(실패·취소) 항목의 체크는 그대로 둔다.
            carried_checked_ = state_.checked;
            state_.delete_result->rescanned = true;
            begin_scan();
        }
    }

    void cleaner_driver::close_result()
    {
        if (state_.delete_result.has_value() == false || state_.stage == app_stage::scanning || state_.modal != modal_kind::none)
            return;
        const bool rescanned { state_.delete_result->rescanned };
        state_.delete_result.reset();
        state_.result_scroll = 0.0f;
        // 다시 스캔하지 않고 끝냈으면 지금 화면은 옮기기 전 그대로다. 닫으면서 다시 스캔한다(spec S5 "닫기 → 재스캔").
        if (rescanned == false && state_.workspace_path.empty() == false)
        {
            carried_checked_ = state_.checked;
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
        const bool judgment_changed { state_.settings.check_medium != state_.settings_draft.check_medium
            || state_.settings.check_redownload != state_.settings_draft.check_redownload
        };
        state_.settings = state_.settings_draft;
        state_.theme = state_.settings.theme;
        // 판정 옵션이 바뀌었으면 지금 결과를 다시 분류한다. 체크는 새 기본값으로 되돌린다 — 옵션을 바꾼 까닭이 기본 체크다.
        // 스캔 중이면 그 스캔이 끝난 뒤 finish_scan이 다시 분류한다.
        if (judgment_changed && state_.stage == app_stage::main && state_.result != nullptr)
        {
            carried_checked_.reset();
            pending_options_ = current_classify_options();
            scan_generation_ = scanner_.reclassify(state_.result, pending_options_);
        }
    }

    void cleaner_driver::refresh_totals()
    {
        if (state_.result == nullptr || state_.classes == nullptr || state_.rows == nullptr)
        {
            state_.totals = {};
            return;
        }
        state_.totals = compute_totals(*state_.result, *state_.classes, *state_.rows, state_.checked);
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

        const float body_height { std::max(0.0f, height - caption_height) };
        const luil::rect_f body_slot { 0.0f, caption_height, width, body_height };
        std::unique_ptr<luil::ui_element> body {};
        if (state_.stage == app_stage::welcome)
        {
            body = build_welcome_view(state_);
        }
        else
        {
            std::shared_ptr<const treemap_model> treemap {};
            if (state_.stage == app_stage::main && state_.result != nullptr)
            {
                const luil::size_f area { treemap_area_size(state_, width / scale, body_height / scale, scale) };
                treemap = treemap_.get(state_.result, state_.classes, state_.zoom, area.width, area.height);
            }
            body = build_workspace_view(state_, width / scale, scale, std::move(treemap));
        }
        body->arrange({ body_slot, scale });
        root->add(std::move(body));

        // 모달은 caption 아래 작업 영역을 덮는다. caption은 창 끌기·닫기를 위해 남기고 앱 단추만 끈다.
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

        auto frame { std::make_shared<luil::ui_frame>() };
        frame->tree = std::make_shared<const luil::ui_tree>(std::move(root));
        frame->appearance = luil::appearance_settings { .theme = state_.theme };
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
        if (std::optional<luil::ui_popup> menu { build_node_menu(state_, scale) }; menu.has_value())
            frame->popups.push_back(std::move(*menu));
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
        const bool scanning { state_.stage == app_stage::scanning && scan_generation_ != 0 };
        const bool deleting { state_.modal == modal_kind::deleting && delete_generation_ != 0 };
        if (scanning == false && deleting == false)
            return std::nullopt;
        return std::chrono::steady_clock::now() + progress_interval;
    }

    void cleaner_driver::tick(const std::chrono::steady_clock::time_point now)
    {
        relay_.drain([this](luil::app_message drained) { dispatch(std::move(drained)); });
        if (state_.stage == app_stage::scanning)
            update_progress(now);
        if (state_.modal == modal_kind::deleting)
            state_.deleting.completed = deleter_.completed();
    }

    result_relay& cleaner_driver::relay() noexcept
    {
        return relay_;
    }

    std::vector<luil::input_action> cleaner_policy::on_wheel(const luil::ui_tree& tree, const luil::mouse_wheel_event& event, const float scroll_delta)
    {
        return luil::route_wheel(tree, event, scroll_delta);
    }

    std::vector<luil::input_action> cleaner_policy::on_focus_moved(const luil::ui_tree& tree, const luil::ui_element_id& focused)
    {
        return luil::route_reveal(tree, focused);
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

    void cleaner_delegate::execute_app_ui_command(luil::app_host&, const luil::app_ui_command& command)
    {
        // 탐색기 열기는 셸 호출이라 COM STA인 UI thread에서 한다. 실패해도 알릴 자리가 없어 조용히 둔다.
        if (command.command == reveal_command)
            static_cast<void>(luil::reveal_in_file_manager(command.argument));
    }

    luil::app_message cleaner_delegate::make_file_dialog_message(const luil::file_dialog_result& result)
    {
        return luil::app_message { result };
    }

    luil::app_message cleaner_delegate::make_window_metrics_message(const float width, const float height, const float scale)
    {
        return luil::app_message { metrics_intent { width, height, scale } };
    }

    bool cleaner_delegate::on_file_dropped(luil::app_host& host, const std::u8string& path)
    {
        // 폴더인지는 driver가 본다(폴더가 아니면 아무 일도 없다). 여기서는 막지 않고 곧 돌아온다.
        return host.post_app_message_ticketed(luil::app_message { open_workspace_intent { path } }) != 0;
    }
}
