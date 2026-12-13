#pragma once

// luil과 앱의 경계 세 조각이다.
//   1. cleaner_driver   — logic thread. 앱 상태(`app_state`)를 소유하고, 메시지를 처리하고, frame을 게시한다.
//   2. cleaner_policy   — input thread. 휠·초점 이동·단축키·글 칸 편집을 앱 메시지로 옮긴다.
//   3. cleaner_delegate — UI thread. 창 크기·창 배치·파일 대화상자 결과·끌어 놓은 폴더를 앱 메시지로 바꾼다.
//                         탐색기 열기는 driver가 shell_effects로 한다 — luil의 셸 함수가 부른 thread에서 COM을 연다.
// 셋 모두 상태를 직접 고치지 않는다. 상태를 바꾸는 곳은 `cleaner_driver::handle`·`tick`뿐이다.
//
// 스캔은 `scan_controller`의, 휴지통으로 옮기기는 `delete_controller`의 작업 스레드가 하고, 끝난 결과는
// `result_relay`로 logic thread에 온다. 진행률은 스캔·삭제 중에만 next_tick이 100ms 뒤를 답해 tick에서 원자
// 카운터 스냅숏으로 옮긴다. 알림(토스트)의 만료와 "N분 전 스캔"도 next_tick이 다음 시각을 답한다.
//
// 설정 파일 경로는 `cleaner_options::settings_path` 하나로만 온다(main.cpp가 정한다). driver와 그 아래는 경로를
// 스스로 찾지 않는다 — 비어 있으면 읽지도 쓰지도 않는다(테스트).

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
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    // 셸에 닿는 동작이다. 비어 있으면 luil의 플랫폼 함수를 쓴다. 테스트는 기록만 하는 함수를 넣어 탐색기를 띄우지 않는다.
    struct shell_effects
    {
        // 탐색기를 열고 그 항목을 고른 채로 둔다(탐색기에서 보기).
        std::function<bool(const std::u8string& path)> reveal {};
        // 폴더 자체를 탐색기로 연다(탐색기에서 열기, 로그 폴더 열기).
        std::function<bool(const std::u8string& folder)> open_folder {};
        // 클립보드에 글을 넣는다.
        std::function<bool(const std::u8string& text)> copy {};
    };

    struct cleaner_options
    {
        // 시작하자마자 열 작업 영역이다(명령줄의 첫 위치 인자). 비어 있으면 시작 화면이다.
        std::u8string initial_workspace {};
        // 그 폴더를 여는 방식이다(명령줄 --folder면 폴더 열기). UI 자동화가 대화상자 없이 여러 작업 영역 화면을 띄우는 길이다.
        open_mode initial_mode { open_mode::workspace };
        // 명령줄 --theme다. 있으면 설정의 테마 대신 쓰고 저장하지 않는다.
        std::optional<theme_choice> theme {};
        // 설정 파일 경로다. 비면 설정을 읽지도 쓰지도 않는다. 삭제 기록(logs)도 이 경로의 폴더를 따른다.
        std::wstring settings_path {};
        shell_effects shell {};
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

        // 지금 상태다. 테스트가 읽는다.
        [[nodiscard]] const app_state& state() const noexcept;

    private:
        // 다시 판정한 결과가 올 때 체크를 어떻게 잇는지다.
        enum class check_carry : std::uint8_t
        {
            // 새 작업 영역이다. 판정의 기본 체크다.
            defaults,
            // 다시 스캔이다. 남아 있는 키의 체크를 되살린다.
            keep_keys,
            // 판정만 다시 했다(기본 규칙 켜고 끄기, 기본 체크 설정). `carry_checks`의 정책이다.
            verdict_policy,
        };

        void dispatch(luil::app_message message);
        void run_command(std::u8string_view id, bool from_key);
        void open_workspace(std::u8string_view path, open_mode mode);
        // 폴더 선택 대화상자를 띄운다. 결과가 오면 mode로 연다.
        void open_folder_dialog(open_mode mode);
        void open_recent(std::u8string_view path);
        void forget_recent_entry(std::u8string_view path);
        // 연 곳을 최근 목록 맨 앞에 올린다. 지난 스캔의 크기·작업 영역 수는 남긴다(스캔이 끝나면 `update_recent_sizes`가 갱신한다).
        void record_recent();
        void update_recent_sizes();
        // 시작 화면으로 들어왔다. 최근 항목의 폴더가 남아 있는지 여기서 한 번만 본다.
        void enter_welcome();
        void close_workspace();
        void begin_scan();
        void cancel_scan();
        void finish_scan(const scan_finished_intent& finished);
        void reclassify();
        void refresh_totals();
        void refresh_visible_rows();
        void rebuild_rows();
        void update_progress(std::chrono::steady_clock::time_point now);
        void dismiss_notice(std::u8string_view key);
        void request_delete();
        void confirm_delete(const confirm_delete_intent& confirm);
        void finish_delete(const delete_finished_intent& finished);
        void close_result();
        void set_zoom(const std::u8string& key);
        void zoom_into(const std::u8string& key);
        void toggle_check(const std::u8string& key);
        void set_checks(std::set<std::u8string> checked, const std::vector<std::u8string>& touched);
        void toggle_builtin_group(std::u8string_view key);
        void undo_builtin_rules(std::uint64_t toast);
        void close_settings(bool save);
        void open_palette();
        void edit_text(const luil::text_edit_request& request);
        void compose_text(const luil::text_composition_event& event);
        void sort_by(const std::u8string& column);
        void click_legend(display_class kind, bool additive);
        void run_toast_action(std::uint64_t id);
        void open_log_folder();
        void copy_selected_path();
        void reveal_selected();
        // 설정을 파일에 쓴다. 쓰기는 이 한 곳에서만 한다. 실패하면 알림을 띄운다.
        void persist();
        std::uint64_t push_toast(std::u8string text, luil::ui_severity severity, std::u8string action_label = {}, toast_action action = toast_action::none, std::chrono::milliseconds duration = {}, std::u8string target = {});
        void expire_toasts(std::chrono::steady_clock::time_point now);
        [[nodiscard]] classify_options current_classify_options() const;
        [[nodiscard]] std::u8string absolute_path(const std::u8string& key) const;
        // 모달이 떠 있거나 스캔 중이면 작업 영역을 바꾸는 조작을 받지 않는다.
        [[nodiscard]] bool workspace_locked() const noexcept;
        // 크기 기준이 논리 크기면 그 크기로 바꾼 결과다(트리맵이 쓴다). 할당 크기면 결과 그대로다.
        [[nodiscard]] std::shared_ptr<const scan_result> basis_result();

        cleaner_options options_ {};
        app_state state_ {};
        metrics_intent metrics_ {};
        // 지금 스캔의 번호다. 0이면 기다리는 스캔이 없다 — 늦게 온 결과는 버린다.
        std::uint64_t scan_generation_ { 0 };
        std::chrono::steady_clock::time_point scan_started_ {};
        check_carry carry_ { check_carry::defaults };
        // 다시 스캔하기 전의 체크다. 결과가 오면 남아 있는 키만 되살린다.
        std::set<std::u8string> carried_checked_ {};
        std::set<std::u8string> carried_manual_ {};
        // 되돌리기가 되살릴 체크다. 있으면 판정 결과가 온 뒤 정책 대신 이것을 쓴다.
        std::optional<rules_undo> restore_checks_ {};
        // 판정 옵션의 번호다. 옵션(기본 체크·사용자 규칙)이 바뀔 때마다 늘고, 스캔·판정이 시작할 때의 값을 들고 간다.
        // 결과가 왔을 때 둘이 다르면 그 사이 옵션이 바뀐 것이라 새 옵션으로 다시 판정한다.
        std::uint64_t options_revision_ { 0 };
        std::uint64_t pending_revision_ { 0 };
        // 지금 삭제의 번호다. 0이면 기다리는 삭제가 없다.
        std::uint64_t delete_generation_ { 0 };
        // 확인 대화상자의 "끝나면 다시 스캔"이다. 실행을 누를 때 옮겨 둔다.
        bool rescan_after_delete_ { true };
        // frame마다 칸 배치를 다시 하지 않는다. 결과·판정·확대·크기가 같으면 지난 모델을 쓴다.
        treemap_cache treemap_ {};
        std::shared_ptr<const scan_result> basis_source_ {};
        std::shared_ptr<const scan_result> basis_view_ {};
        std::uint64_t dialog_revision_ { 0 };
        // 띄운 폴더 대화상자가 어느 방식의 열기인가다. 결과(`file_dialog_result`)는 경로만 싣는다.
        open_mode dialog_mode_ { open_mode::workspace };
        std::atomic<bool> closed_ { false };
        // relay가 scanner보다 먼저 서고 나중에 사라진다 — 작업 스레드는 relay에 결과를 넣는다.
        result_relay relay_ {};
        scan_controller scanner_;
        delete_controller deleter_;
    };

    class cleaner_policy final : public luil::interaction_policy
    {
    public:
        [[nodiscard]] std::optional<luil::text_input_target> text_target_of(luil::ui_element_kind kind) const override;
        [[nodiscard]] luil::input_action make_text_edit_action(const luil::text_edit_request& request) const override;
        [[nodiscard]] luil::input_action make_text_composition_action(const luil::text_composition_event& event) const override;
        [[nodiscard]] std::optional<luil::menu_kinds> menu() const override;
        [[nodiscard]] std::vector<luil::input_action> close_menu() const override;
        [[nodiscard]] std::vector<luil::input_action> on_wheel(const luil::ui_tree& tree, const luil::mouse_wheel_event& event, float scroll_delta) override;
        [[nodiscard]] std::vector<luil::input_action> on_focus_moved(const luil::ui_tree& tree, const luil::ui_element_id& focused) override;
        // 명령 표(`command_table`)로 단축키를 맞춘다. 켜졌는지는 driver가 실행할 때 본다.
        [[nodiscard]] std::vector<luil::input_action> on_key(const luil::ui_tree* tree, const luil::key_pressed_event& event, const luil::interaction_snapshot& snapshot) override;
    };

    class cleaner_delegate final : public luil::win32::window_delegate
    {
    public:
        explicit cleaner_delegate(result_relay* relay) noexcept;

        void on_started(luil::app_host& host) override;
        void on_native_window_destroying(luil::app_host& host) override;
        [[nodiscard]] luil::app_message make_file_dialog_message(const luil::file_dialog_result& result) override;
        [[nodiscard]] luil::app_message make_window_metrics_message(float width, float height, float scale) override;
        [[nodiscard]] luil::app_message make_window_placement_message(const luil::window_placement& placement) override;
        [[nodiscard]] bool on_file_dropped(luil::app_host& host, const std::u8string& path) override;

    private:
        result_relay* relay_ { nullptr };
    };
}
