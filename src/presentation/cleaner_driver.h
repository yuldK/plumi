#pragma once

// luil과 앱의 경계 세 조각이다.
//   1. cleaner_driver   — logic thread. 앱 상태(`app_state`)를 소유하고, 메시지를 처리하고, frame을 게시한다.
//   2. cleaner_policy   — input thread. 휠·초점 이동을 흘리는 창의 메시지로 옮긴다.
//   3. cleaner_delegate — UI thread. 창 크기·파일 대화상자 결과·끌어 놓은 폴더를 앱 메시지로 바꾸고,
//                         탐색기 열기처럼 UI thread에서 해야 하는 명령을 한다.
// 셋 모두 상태를 직접 고치지 않는다. 상태를 바꾸는 곳은 `cleaner_driver::handle`·`tick`뿐이다.
//
// 스캔은 `scan_controller`의, 휴지통으로 옮기기는 `delete_controller`의 작업 스레드가 하고, 끝난 결과는
// `result_relay`로 logic thread에 온다. 진행률은 스캔·삭제 중에만 next_tick이 100ms 뒤를 답해 tick에서 원자
// 카운터 스냅숏으로 옮긴다.

#include "presentation/app_state.h"
#include "presentation/delete_controller.h"
#include "presentation/intents.h"
#include "presentation/result_relay.h"
#include "presentation/scan_controller.h"
#include "presentation/treemap_model.h"

#include "luil/luil.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    struct cleaner_options
    {
        // 시작하자마자 열 작업 영역이다(명령줄의 첫 위치 인자). 비어 있으면 시작 화면이다.
        std::u8string initial_workspace {};
        luil::theme_preference theme { luil::theme_preference::system };
    };

    class cleaner_driver final : public luil::logic_driver
    {
    public:
        explicit cleaner_driver(cleaner_options options);

        void start() override;
        void handle(luil::app_message message) override;
        [[nodiscard]] std::shared_ptr<const luil::ui_frame> make_frame() override;
        [[nodiscard]] luil::app_message make_close_message() override;
        [[nodiscard]] bool shutdown_completed() const override;
        void stop_workers() override;
        [[nodiscard]] std::optional<std::chrono::steady_clock::time_point> next_tick() override;
        void tick(std::chrono::steady_clock::time_point now) override;

        // delegate가 host에 묶는다.
        [[nodiscard]] result_relay& relay() noexcept;

    private:
        void dispatch(luil::app_message message);
        void open_workspace(std::u8string_view path);
        void begin_scan();
        void finish_scan(const scan_finished_intent& finished);
        void refresh_totals();
        void update_progress(std::chrono::steady_clock::time_point now);
        void dismiss_notice(std::u8string_view key);
        void request_delete();
        void confirm_delete(const confirm_delete_intent& confirm);
        void finish_delete(const delete_finished_intent& finished);
        void close_result();
        void zoom_into(const std::u8string& key);
        void toggle_check(const std::u8string& key);
        void close_settings(bool save);
        [[nodiscard]] classify_options current_classify_options() const noexcept;
        // 모달이 떠 있거나 스캔 중이면 작업 영역을 바꾸는 조작을 받지 않는다.
        [[nodiscard]] bool workspace_locked() const noexcept;

        cleaner_options options_ {};
        app_state state_ {};
        metrics_intent metrics_ {};
        // 지금 스캔의 번호다. 0이면 기다리는 스캔이 없다 — 늦게 온 결과는 버린다.
        std::uint64_t scan_generation_ { 0 };
        std::chrono::steady_clock::time_point scan_started_ {};
        // 다시 스캔하기 전의 체크·선택이다. 결과가 오면 남아 있는 키만 되살린다.
        std::optional<std::set<std::u8string>> carried_checked_ {};
        // 지금 스캔·분류가 쓴 판정 옵션이다. 그 사이 설정이 바뀌었으면 결과가 온 뒤 다시 분류한다.
        classify_options pending_options_ {};
        // 지금 삭제의 번호다. 0이면 기다리는 삭제가 없다.
        std::uint64_t delete_generation_ { 0 };
        // 확인 대화상자의 "끝나면 다시 스캔"이다. 실행을 누를 때 옮겨 둔다.
        bool rescan_after_delete_ { true };
        // frame마다 칸 배치를 다시 하지 않는다. 결과·판정·확대·크기가 같으면 지난 모델을 쓴다.
        treemap_cache treemap_ {};
        std::uint64_t dialog_revision_ { 0 };
        std::atomic<bool> closed_ { false };
        // relay가 scanner보다 먼저 서고 나중에 사라진다 — 작업 스레드는 relay에 결과를 넣는다.
        result_relay relay_ {};
        scan_controller scanner_;
        delete_controller deleter_;
    };

    class cleaner_policy final : public luil::interaction_policy
    {
    public:
        [[nodiscard]] std::vector<luil::input_action> on_wheel(const luil::ui_tree& tree, const luil::mouse_wheel_event& event, float scroll_delta) override;
        [[nodiscard]] std::vector<luil::input_action> on_focus_moved(const luil::ui_tree& tree, const luil::ui_element_id& focused) override;
    };

    class cleaner_delegate final : public luil::win32::window_delegate
    {
    public:
        explicit cleaner_delegate(result_relay* relay) noexcept;

        void on_started(luil::app_host& host) override;
        void on_native_window_destroying(luil::app_host& host) override;
        void execute_app_ui_command(luil::app_host& host, const luil::app_ui_command& command) override;
        [[nodiscard]] luil::app_message make_file_dialog_message(const luil::file_dialog_result& result) override;
        [[nodiscard]] luil::app_message make_window_metrics_message(float width, float height, float scale) override;
        [[nodiscard]] bool on_file_dropped(luil::app_host& host, const std::u8string& path) override;

    private:
        result_relay* relay_ { nullptr };
    };
}
