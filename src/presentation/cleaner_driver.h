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
#include "presentation/rules_preview_controller.h"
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
        // 규칙·예외 관리 미리 보기의 마커 읽기다. 비면 실제 파일을 읽는다. 테스트가 바꿔 끼운다.
        rules_preview_controller::reader_factory preview_reader {};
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
        void close_result(bool force_rescan);
        void set_zoom(const std::u8string& key);
        void zoom_into(const std::u8string& key);
        void toggle_check(const std::u8string& key);
        void set_checks(std::set<std::u8string> checked, const std::vector<std::u8string>& touched);
        // 묶음 체크가 수동 파일 의심 행을 건너뛰었으면 알린다.
        void notify_held_back(std::size_t count);
        void toggle_builtin_group(std::u8string_view key);
        void undo_builtin_rules(std::uint64_t toast);
        // 설정(S7)이다. 초안 없이 받는 즉시 `state_.settings`에 쓰고 저장한다. 메뉴의 같은 명령(테마·크기 기준·보호 행 숨기기·
        // 목록 지우기)도 아래 도우미를 쓴다.
        [[nodiscard]] bool dispatch_settings(const luil::app_message& message);
        void close_settings();
        void apply_theme(theme_choice theme);
        void apply_basis(size_basis basis);
        // 스위치를 그 값으로 한다. 기본 체크 둘은 다시 판정하고, 끝나면 늘고 준 체크를 알린다(`announce_judgment`).
        void apply_switch(settings_switch which, bool value);
        // 체크를 담은 되돌리기(규칙·기본 규칙·기본 체크·묶음 체크)를 모두 거둔다. 알림은 글만 남긴다.
        //  - 체크나 규칙을 새로 바꿀 때 부른다. 앞선 되돌리기는 이 변경 전의 체크·규칙을 통째로 들어, 누르면 뒤 변경까지 덮는다.
        //  - 그래서 체크를 담은 되돌리기는 한 번에 하나만 산다.
        void retire_check_undos();
        // 다른 곳을 열거나 닫는다. 묶음 체크 되돌리기는 거두고, 규칙·기본 체크 되돌리기는 체크를 버려 설정만 되살리게 한다.
        void detach_check_undos();
        // 다시 판정이 끝났다. after는 새 체크다. 기본 체크를 바꾸기 전 체크와 견줘 알림에 [되돌리기]를 단다.
        void announce_judgment(const std::set<std::u8string>& after);
        void undo_judgment(std::uint64_t toast);
        // 고정하지 않은 최근 항목을 뺀다. 설정의 "최근 목록 비우기"와 파일 ▸ 최근 작업 영역 ▸ 목록 지우기가 같이 쓴다.
        void clear_recents();
        void undo_recents_clear(std::uint64_t toast);
        void open_settings_location();
        // 저장 실패 알림([재시도])을 띄운다. 이유는 `state_.settings_save_error`다.
        void push_save_failure();
        // 규칙·예외 관리(S10)다. 사본은 `state_.rules`이고 저장할 때만 설정으로 옮긴다.
        void open_rules(rules_tab tab, std::u8string_view select);
        [[nodiscard]] bool dispatch_rules(const luil::app_message& message);
        void close_rules(rules_close close);
        void set_rules_enabled(const rules_set_enabled_intent& enabled);
        void set_rules_scope(bool this_workspace);
        void reveal_rules_row(const std::u8string& key);
        void end_rules();
        void save_rules();
        void undo_rules_save(std::uint64_t toast);
        // 설정의 규칙을 next로 바꾸고 다시 판정한다(규칙·예외 관리의 저장, 빠른 지정이 함께 쓴다).
        //  - 먼저 파일에 쓴다. 쓰지 못하면 아무것도 바꾸지 않고 거짓을 돌려주며 error에 이유를 넣는다(대화상자는 그대로 남는다).
        //  - 알림 toast_text에 [되돌리기]를 단다. count_id가 있으면 다시 판정이 끝난 뒤 그 ID가 판정한 곳 수를 글에 붙인다.
        bool commit_rules(const user_rule_set& next, std::u8string toast_text, std::u8string undone_text, std::u8string count_id, std::u8string* error);
        // 빠른 지정(QuickRule)이다. 상태는 `state_.quick`이고 저장할 때만 설정으로 옮긴다.
        void open_quick_rule(quick_rule_kind kind, quick_rule_choice choice);
        [[nodiscard]] bool dispatch_quick(const luil::app_message& message);
        void close_quick(quick_rule_close close);
        void end_quick();
        // 규칙·예외 관리나 빠른 지정에 저장하지 않은 것이 있다. 있으면 frame의 닫힘 훅을 달아 창 닫기가 먼저 묻는다.
        [[nodiscard]] bool has_unsaved_dialog() const;
        // 창 닫기 요청(`window_close_request_intent`)이다. 묻는 상자를 띄우고 끝내려던 중임을 적는다.
        void request_window_close();
        // 묻는 상자의 답을 처리한 뒤에 부른다. 대화상자가 닫혔으면 앱을 끝내고, 돌아갔거나 저장하지 못했으면 표시를 내린다.
        void settle_window_close();
        void quick_changed();
        void edit_quick_text(const luil::text_edit_request& request);
        // 묶음 체크의 되돌리기다.
        void undo_checks(std::uint64_t toast);
        // 묶음 체크가 체크를 늘렸으면 "N개를 체크했습니다" [되돌리기]를 띄운다. before는 묶음 전 체크다.
        void notify_bulk_check(const std::set<std::u8string>& before, const std::set<std::u8string>& before_manual);
        void select_rules_item(rules_tab tab, std::u8string_view id);
        void add_rules_item(rules_tab tab);
        void add_rule_from(user_artifact_rule rule);
        void add_exclusion_from(user_exclusion exclusion);
        void pick_exclusion_folder(bool new_item);
        void apply_exclusion_folder(std::u8string_view chosen);
        void delete_rules_item();
        void undo_rules_delete();
        void duplicate_rules_item();
        void rules_changed();
        // 미리 보기를 셀 때를 정한다. immediate가 아니면 마지막 입력 뒤 150ms다(칠 때마다 세지 않는다).
        void schedule_rules_preview(bool immediate);
        void request_rules_preview();
        void finish_rules_preview(const rules_preview_finished_intent& finished);
        // 고른 항목이 바뀌었다. 글 칸 초안을 사본에서 다시 채운다.
        void refill_rules_fields();
        [[nodiscard]] user_artifact_rule* selected_rule();
        [[nodiscard]] user_exclusion* selected_exclusion();
        // "이 작업 영역"이 가리킬 루트다. 폴더 열기면 고른 노드를 품은 찾은 작업 영역이다.
        [[nodiscard]] std::u8string scope_workspace() const;
        void edit_rules_text(const luil::text_edit_request& request);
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
        // 지금 스캔·판정이 들고 간 판정 옵션이다. 결과가 왔을 때 지금 옵션과 값이 다르면 그 사이 옵션(기본 체크·사용자 규칙)이
        // 바뀐 것이라 새 옵션으로 다시 판정한다. 열기 방식은 결과가 정한 실제 방식(classification::mode)으로 맞춘 뒤 견준다.
        classify_options pending_options_ {};
        // 지금 삭제의 번호다. 0이면 기다리는 삭제가 없다.
        std::uint64_t delete_generation_ { 0 };
        // 확인 대화상자의 "끝나면 다시 스캔"이다. 실행을 누를 때 옮겨 둔다.
        bool rescan_after_delete_ { true };
        // frame마다 칸 배치를 다시 하지 않는다. 결과·판정·확대·크기가 같으면 지난 모델을 쓴다.
        treemap_cache treemap_ {};
        std::uint64_t dialog_revision_ { 0 };
        // 띄운 폴더 대화상자가 어느 방식의 열기인가다. 결과(`file_dialog_result`)는 경로만 싣는다.
        open_mode dialog_mode_ { open_mode::workspace };
        // 띄운 폴더 대화상자가 예외 폴더 고르기인가다. 그 결과는 작업 영역을 열지 않고 마지막 폴더도 고치지 않는다.
        bool dialog_for_exclusion_ { false };
        bool dialog_new_exclusion_ { false };
        // 규칙·예외 관리 미리 보기의 번호와 그 요청이 든 사본 판이다. 0이면 기다리는 결과가 없다.
        std::uint64_t preview_serial_ { 0 };
        std::uint64_t preview_generation_ { 0 };
        std::uint64_t preview_draft_revision_ { 0 };
        std::optional<std::chrono::steady_clock::time_point> preview_due_ {};
        // 마지막에 본 탭이다(실행하는 동안만). 규칙 ▸ 규칙·예외 관리…는 이 탭으로 연다.
        rules_tab last_rules_tab_ { rules_tab::conditions };
        // 규칙을 저장하고 다시 판정하는 중이다. 결과가 오면 그 알림 글에 새로 잡힌 후보 수를 붙인다.
        std::uint64_t saved_rules_toast_ { 0 };
        std::set<std::u8string> saved_rules_candidates_ {};
        // 빠른 지정이 만든 조건의 ID와 알림 글 머리다. 다시 판정이 끝나면 그 ID가 판정한 곳 수를 붙인다(새 후보 + 짐작 대신).
        std::u8string saved_rules_count_id_ {};
        std::u8string saved_rules_text_ {};
        // 설정의 기본 체크를 바꾸기 전의 값과 체크다. 다시 판정이 끝나면 알림으로 옮긴다. 잇달아 바꾸면 첫 변경 전 것 하나다.
        std::optional<judgment_undo> judgment_pending_ {};
        // 마지막으로 바꾼 기본 체크다. 알림 글의 "검토(M) 항목"·"다시 받아야 하는(R2) 항목"을 고른다.
        settings_switch judgment_last_ { settings_switch::check_medium_by_default };
        // 다시 스캔을 청했다. 결과가 오면 "스캔을 마쳤습니다 — N초"를 띄운다(다시 판정만 한 것은 알리지 않는다).
        bool announce_scan_ { false };
        std::atomic<bool> closed_ { false };
        // 창 닫기를 누른 뒤 묻는 상자를 띄웠다. 저장하거나 버려 대화상자가 닫히면 끝낸다.
        bool exit_after_close_ { false };
        // relay가 scanner보다 먼저 서고 나중에 사라진다 — 작업 스레드는 relay에 결과를 넣는다.
        result_relay relay_ {};
        scan_controller scanner_;
        delete_controller deleter_;
        rules_preview_controller previewer_;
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
