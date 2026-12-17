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

#include "infrastructure/win32/settings_store.h"
#include "presentation/app_state.h"
#include "presentation/delete_controller.h"
#include "presentation/drive_space_controller.h"
#include "presentation/intents.h"
#include "presentation/result_relay.h"
#include "presentation/rules_preview_controller.h"
#include "presentation/scan_controller.h"
#include "presentation/treemap_model.h"
#include "presentation/workspace_view_model.h"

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
        bool is_elevated { false };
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
        // 드라이브 남은 공간 읽기(작업 스레드)와 고정 드라이브 판단이다. 비면 실제 드라이브를 본다. 테스트가 바꿔 끼운다 —
        // 네트워크·이동식 드라이브와 사용량 90% 경계를 실제 드라이브 없이 본다.
        drive_space_controller::reader_function drive_reader {};
        std::function<bool(const std::wstring& path)> fixed_drive {};
        // 휴지통으로 옮기기다. 비면 실제 휴지통이다. 테스트가 파일을 건드리지 않는 가짜를 끼운다(delete_controller::mover_function).
        delete_controller::mover_function mover {};
        // 폴더를 훑는 함수다. 비면 실제 스캐너다. 테스트가 스캔 도중(찾는 중 사이드바)을 붙잡아 두려고 바꿔 끼운다.
        scan_controller::scan_function scan {};
        // 다시 판정을 붙잡는 갈고리다(scan_controller::judge_gate). 비면 붙잡지 않는다. 테스트만 쓴다.
        scan_controller::judge_gate judge_gate {};
        // 관리자 재시작 때도 이 계정에서 찾은 위치만 다시 연다. 테스트는 격리된 폴더를 넣는다.
        bool initial_cleanup { false };
        std::function<std::vector<cleanup_location>()> discover_locations {};
        std::function<bool(const cleanup_location&)> validate_location {};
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
        void restart_elevated();
        void open_workspace(std::u8string_view path, open_mode mode, std::optional<cleanup_location> cleanup = {});
        void open_cleanup_locations();
        void close_cleanup_locations();
        [[nodiscard]] bool dispatch_cleanup_locations(const luil::app_message& message);
        [[nodiscard]] bool check_cleanup_location();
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
        // 노드·묶음 행·작업 영역 칸을 고른다. 사이드바가 고른 작업 영역과 고른 대상의 작업 영역이 어긋나지 않게 맞춘다.
        void select_node(const std::u8string& key);
        // 사이드바에서 작업 영역을 고른다. 빈 키는 "전체"다.
        // keep_zoom이 참이면 다른 작업 영역 안의 확대를 풀지 않는다 — 곧이어 그 작업 영역으로 확대하는 길(두 번 누르기)이
        // 기록을 두 칸 쌓지 않게 한다.
        void select_workspace(const std::u8string& key, bool keep_zoom = false);
        // 묶음 표의 묶음 체크 상자다(apply_group_check · 알림 · 되돌리기).
        void check_group(const std::u8string& workspace);
        // 표의 여러 행 선택을 바꾼다. 묶음 행은 여럿을 고를 때 뺀다. 상세 카드가 보는 하나(selected)는 커서(고른 것 안이면)나 첫 행이다.
        void set_table_selection(luil::item_selection selection);
        // 표 밖(크기 지도·사이드바·규칙 관리의 "표에서 보기")에서 고른 하나로 표 선택을 접는다.
        void sync_table_to_selected();
        // 여러 행 선택의 수치와 머리 체크 상자 상태를 다시 센다. 선택·체크·보이는 행이 바뀔 때 부른다.
        void refresh_table_summary();
        void ensure_row_index();
        [[nodiscard]] bool table_ready() const noexcept;
        // 묶음 체크의 공통 순서다: 체크를 바꾸고, [되돌리기] 알림을 달고, 건너뛴 의심 행을 알린다.
        void commit_bulk_check(bulk_check_result bulk);
        // 고른 여러 행 모두에 같은 체크 값을 준다(apply_bulk_check — 의심 행은 새로 체크하지 않는다).
        void check_selection(bool check);
        void set_folder_expanded(const std::u8string& path, bool expanded);
        void double_click_row(const std::u8string& key);
        // 편집 ▸ 예외 폴더 추가…다. 폴더를 먼저 고르고, 작업 영역 안이면 그 루트 기준 상대 경로 예외로 규칙·예외 관리를 연다.
        void add_exclusion_by_folder();
        void finish_add_exclusion(std::u8string_view chosen);
        [[nodiscard]] float table_panel_width() const;
        void run_notice_action(std::u8string_view key);
        // 설정 파일을 읽은 결과로 사용자 규칙·예외 없이 시작한 까닭(경고 막대·처음 체크 끄기·저장 막힘)을 정한다.
        void apply_settings_trouble(const settings_load_result& loaded);
        // 설정 경고 막대의 [다시 읽기]다. confirmed가 거짓이고 이번 실행에서 바꾼 규칙이 있으면 먼저 묻는다.
        void reload_settings(bool confirmed);
        // [다시 읽기]·경고 닫기를 지금 받을 수 없는 까닭이다. 둘 다 다시 판정하므로 스캔·판정(멈춘 스캔을 기다리는 동안 포함)·삭제
        // 중에는 받지 않는다.
        enum class settings_busy : std::uint8_t
        {
            none,
            scanning,
            judging,
            deleting,
        };
        [[nodiscard]] settings_busy settings_busy_reason() const;
        // [다시 읽기]를 지금 할 수 없는 까닭 글이다. 비면 할 수 있다.
        [[nodiscard]] std::u8string settings_reload_block() const;
        // 설정 경고 막대의 X를 지금 받을 수 없는 까닭 글이다(T6). 비면 받는다.
        [[nodiscard]] std::u8string settings_close_block() const;
        // 설정 경고 막대(damaged_moved·unreviewed)의 X다. 막혔으면 까닭을 알리고, 아니면 닫기 확인 창을 연다.
        void request_settings_warning_close();
        // 닫기 확인 창의 [경고 닫기]다. 표시를 지운 설정을 먼저 쓰고, 쓰면 까닭을 none으로 두고 처음 체크를 켠 옵션으로 다시 판정한다.
        // 쓰지 못하면 아무것도 바꾸지 않고 경고(T10)만 띄운다.
        void close_settings_warning();
        // 설정 경고 막대의 [설정 폴더 열기]다. 옮긴 .bad(없으면 그 자리의 원본)를 탐색기에서 고른다. 이름 모르는 unreviewed면 폴더를 연다.
        void reveal_settings_trouble();
        // 열지 못한 폴더 대화상자다(주의 막대의 [목록 보기]).
        void open_scan_errors();
        void close_scan_errors();
        [[nodiscard]] bool dispatch_scan_errors(const luil::app_message& message);
        void refresh_visible_rows();
        void rebuild_rows();
        void update_progress(std::chrono::steady_clock::time_point now);
        void dismiss_notice(std::u8string_view key);
        [[nodiscard]] bool check_saved_protection();
        void request_delete();
        void confirm_delete(const confirm_delete_intent& confirm);
        // 판정이 바뀌어 낡은 확인 창을 실행하지 않고 닫는다. 사용자는 새 판정의 체크로 다시 연다.
        void close_stale_confirm();
        void finish_delete(const delete_finished_intent& finished);
        void close_result(bool force_rescan);
        void set_zoom(const std::u8string& key);
        void zoom_into(const std::u8string& key);
        void toggle_check(const std::u8string& key);
        // 크기 지도 칸·고른 항목의 체크다. 후보면 toggle_check, 산출물 안쪽이면 품은 후보를 뒤집되 수동 파일 의심 후보는 새로 체크하지 않는다.
        void toggle_target_check(const std::u8string& key);
        // 한 행을 손으로 바꾸면 살아 있는 되돌리기 사본에도 그 값을 적는다(되돌려도 방금 고른 값이 남는다).
        void keep_hand_check_in_undos(const std::u8string& key, bool checked);
        // 폴더 열기 개관의 캐시(바탕·자리·판을 쥔 공유 포인터)를 비운다. 판이 바뀌거나 개관을 쓰지 않게 되면 부른다 — 남기면
        // 닫거나 바꾼 작업 영역의 판(노드 수백만이면 수백 MB)을 다음 폴더 열기 판정이 끝날 때까지 쥔다.
        void clear_overview_cache();
        void set_checks(std::set<std::u8string> checked, const std::vector<std::u8string>& touched);
        // 묶음 체크가 건너뛴 행을 알린다. [보기]가 그 행들을 표에서 골라 보인다.
        void notify_held_back(const std::vector<std::u8string>& keys);
        void reveal_held_back(std::uint64_t toast);
        // 다시 판정·다시 스캔 뒤 건너뛴 행이 모두 사라진 [보기]를 거둔다.
        void prune_held_back_reveals();
        // 그 알림들의 단추를 거둔다. 글은 남는다.
        void strip_toast_actions(const std::set<std::uint64_t>& ids);
        void toggle_builtin_group(std::u8string_view key);
        void undo_builtin_rules(std::uint64_t toast);
        // 설정(S7)이다. 초안 없이 받는 즉시 `state_.settings`에 쓰고 저장한다. 메뉴의 같은 명령(테마·크기 기준·보호 행 숨기기·
        // 목록 지우기)도 아래 도우미를 쓴다.
        [[nodiscard]] bool dispatch_settings(const luil::app_message& message);
        // 기본은 일반 페이지다. 도움말에서 판정 페이지를 바로 열 수도 있다.
        void open_settings(settings_category category = settings_category::general);
        void close_settings();
        // 도움말이다. 탭은 여는 길이 정한다. return_to는 닫을 때 초점이 돌아갈 자리다(비면 luil이 되돌리지 않는다).
        void open_help(help_tab tab, luil::ui_element_id return_to);
        void close_help();
        [[nodiscard]] bool dispatch_help(const luil::app_message& message);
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
        // 작업 영역 드라이브의 남은 공간을 다시 읽게 한다(스캔이 끝났을 때, 휴지통으로 옮긴 뒤). 결과는 작업 스레드가 relay로 보낸다.
        void request_drive_space();
        void finish_drive_space(const drive_space_finished_intent& finished);
        // 고른 항목이 바뀌었다. 글 칸 초안을 사본에서 다시 채운다.
        void refill_rules_fields();
        [[nodiscard]] user_artifact_rule* selected_rule();
        [[nodiscard]] user_exclusion* selected_exclusion();
        // "이 작업 영역"이 가리킬 루트다. 폴더 열기면 고른 노드를 품은 찾은 작업 영역이다.
        [[nodiscard]] std::u8string scope_workspace() const;
        void edit_rules_text(const luil::text_edit_request& request);
        // 패턴 칸의 글이 조건 범위 작업 영역 아래 절대 경로면 그 기준 상대 경로로 바꾼다. 조건(rule.pattern)에 옮기는 것은 부르는 쪽이다.
        void relativize_rules_pattern(user_artifact_rule& rule);
        // 명령 찾기를 연다. query가 있으면 그 글로 채워 연다(도움말 빈 상태의 "명령 찾기에서 찾기").
        void open_palette(std::u8string_view query = {});
        void edit_text(const luil::text_edit_request& request);
        void compose_text(const luil::text_composition_event& event);
        void sort_by(const std::u8string& column);
        void click_legend(display_class kind, bool additive);
        void run_toast_action(std::uint64_t id);
        void open_log_folder();
        void copy_selected_path();
        void reveal_selected();
        // 경로 막대(design.md 우클릭 메뉴 "경로 막대 조각·꺾쇠", 마우스 "경로 막대")다.
        void open_path_menu(path_menu_state menu);
        void select_path_menu(const path_menu_select_intent& selected);
        // 크기 지도 휠 한 칸이다. 위로면 포인터 아래 칸 쪽으로 한 단계 확대, 아래로면 위로 한 단계다.
        void wheel_treemap(const std::u8string& owner, bool up);
        // 분할 손잡이 끌기가 끝났다. 움직이지 않은 누름이 짧은 간격에 두 번 오면 두 번 누르기로 보고 패널 폭을 처음 폭으로 둔다.
        void finish_panel_resize();
        // 지금 확대 자리의 크기·하위 폴더 여부를 확대·판·크기 기준이 바뀌었을 때만 다시 센다(`app_state::zoom_info`).
        void refresh_zoom_info();
        // 설정을 파일에 쓴다. 쓰기는 이 한 곳에서만 한다. 실패하면 알림을 띄운다.
        void persist();
        std::uint64_t push_toast(std::u8string text, luil::ui_severity severity, std::u8string action_label = {}, toast_action action = toast_action::none, std::chrono::milliseconds duration = {}, std::u8string target = {});
        void expire_toasts(std::chrono::steady_clock::time_point now);
        [[nodiscard]] classify_options current_classify_options() const;
        // 화면의 판정이 지금 판정 옵션의 것인가다. current가 아니면 휴지통으로 이동을 받지 않는다. 저장한 표시가 아니라 부를
        // 때마다 판정이 실제로 지어진 옵션(judged_options_)과 지금 옵션을 견준다 — 옵션을 바꾸는 길 하나가 다시 판정을 빠뜨려도
        // 옛 판정으로 지우지 않는다. 판정이 없으면 current다(지울 것이 없다).
        [[nodiscard]] judgment_state judgment() const;
        [[nodiscard]] std::u8string absolute_path(const std::u8string& key) const;
        // 모달이 떠 있거나 스캔 중이면 작업 영역을 바꾸는 조작을 받지 않는다.
        [[nodiscard]] bool workspace_locked() const noexcept;

        cleaner_options options_ {};
        app_state state_ {};
        metrics_intent metrics_ {};
        // 지금 스캔의 번호다. 0이면 기다리는 스캔이 없다 — 늦게 온 결과는 버린다.
        std::uint64_t scan_generation_ { 0 };
        // 앞 결과로 돌아가며 멈춘 스캔의 번호다. 0이면 없다. 멈춘 스캔 스레드는 느린 IO에 묶여 있을 수 있어 중지가 그것을 기다리지
        // 않는다 — 그 스레드가 끝 결과를 보내면(취소·오류·성공 어느 때나 보낸다) finish_scan이 이 번호로 알아보고, 판정이 낡았으면
        // 그때 다시 판정한다. 그 결과의 내용은 받지 않는다. 판정이 낡은 동안 휴지통으로 이동의 까닭을 "판정하는 동안"으로 둘 뿐이고
        // judgment()를 current로 만들지 않는다. begin_scan·reclassify·close_workspace가 지운다.
        std::uint64_t cancelled_generation_ { 0 };
        std::chrono::steady_clock::time_point scan_started_ {};
        check_carry carry_ { check_carry::defaults };
        // 설정 파일을 읽지 못했거나(잠김·권한) 깨졌는데 옮기지 못했다. 이번 실행은 그 파일에 쓰지 않는다 — 기본값으로 덮으면
        // 사용자 예외·조건이 디스크에서 사라진다.
        bool settings_write_blocked_ { false };
        // 깨진 설정 파일을 옮긴 실제 경로다(damaged_moved, 또는 unreviewed에서 표시가 가리키는 파일이 설정 폴더에 있을 때).
        // [설정 폴더 열기]가 이 파일을 고른다. unreviewed인데 비면 이름을 모르는 것이라 폴더를 연다.
        std::wstring settings_bad_path_ {};
        // 시작할 때 읽은(문제가 있으면 기본값인) 설정이다. [다시 읽기]가 이번 실행에서 바꾼 규칙 수를 세고, 바꾼 화면 설정을
        // 가려 남길 때 이것과 견준다.
        saved_settings startup_settings_ {};
        settings_session settings_file_ {};
        // 다시 스캔하기 전의 체크다. 결과가 오면 남아 있는 키만 되살린다.
        std::set<std::u8string> carried_checked_ {};
        std::set<std::u8string> carried_manual_ {};
        // 이번 스캔에서 직접 체크한 manual_only 행이다. 같은 스캔 안에서만 알림의 [되돌리기]가 다시 체크할 수 있다.
        std::set<std::u8string> individual_checks_ {};
        // 지금 판에서 옮겼거나 재검증을 통과하지 못한 행의 키다. 다시 스캔하지 않은 채 다시 판정하면(결과 화면 동안 기본 규칙·기본
        // 체크를 바꾸기) 판은 옮기기 전 그대로라 옮긴 행이 처음 체크로 되살아난다 — 디스크에 없는 행이 확인 목록에 다시 든다.
        // 같은 판의 판정이 오면 이 키를 체크에서 뺀다. 새 판(다시 스캔·다른 곳)이 오거나 닫으면 비운다.
        std::set<std::u8string> retired_keys_ {};
        // 되돌리기가 되살릴 체크다. 있으면 판정 결과가 온 뒤 정책 대신 이것을 쓴다.
        std::optional<rules_undo> restore_checks_ {};
        // 지금 스캔·판정이 들고 간 판정 옵션이다. 결과가 왔을 때 지금 옵션과 값이 다르면 그 사이 옵션(기본 체크·사용자 규칙)이
        // 바뀐 것이라 새 옵션으로 다시 판정한다. 열기 방식은 결과가 정한 실제 방식(classification::mode)으로 맞춘 뒤 견준다.
        classify_options pending_options_ {};
        // 화면의 판정(state_.classes)을 실제로 지은 판정 옵션이다. 작업 스레드가 판정과 함께 돌려준 것(scan_finished_intent::options)을
        // state_.classes와 같은 자리에서 받는다. 취소·오류로 끝난 작업은 둘 다 바꾸지 않으므로 짝이 어긋나지 않는다.
        classify_options judged_options_ {};
        // 지금 삭제의 번호다. 0이면 기다리는 삭제가 없다.
        std::uint64_t delete_generation_ { 0 };
        // 확인 대화상자의 "끝나면 다시 스캔"이다. 실행을 누를 때 옮겨 둔다.
        bool rescan_after_delete_ { true };
        // frame마다 칸 배치를 다시 하지 않는다. 결과·판정·확대·크기가 같으면 지난 모델을 쓴다.
        treemap_cache treemap_ {};
        // 폴더 열기 작업 영역 개관의 바탕(체크와 상관없는 값)과 노드별 작업 영역 자리다. 판(결과·판정·행·크기 기준)이 그대로면
        // 체크가 바뀌어도 다시 짓지 않는다(refresh_totals). 키는 주소이고, 판을 쥐어 그 주소가 다른 판에 다시 쓰이지 않게 한다.
        struct overview_key
        {
            const scan_result* result { nullptr };
            const classification* classes { nullptr };
            const std::vector<artifact_row>* rows { nullptr };
            size_basis basis { size_basis::allocated };
        };
        struct overview_owner
        {
            std::shared_ptr<const scan_result> result {};
            std::shared_ptr<const classification> classes {};
            std::shared_ptr<const std::vector<artifact_row>> rows {};
        };
        overview_key overview_key_ {};
        overview_owner overview_owner_ {};
        std::shared_ptr<const workspace_overview> overview_base_ {};
        std::vector<std::int32_t> overview_slots_ {};
        std::uint64_t dialog_revision_ { 0 };
        // 띄운 폴더 대화상자가 어느 방식의 열기인가다. 결과(`file_dialog_result`)는 경로만 싣는다.
        open_mode dialog_mode_ { open_mode::workspace };
        // 띄운 폴더 대화상자가 예외 폴더 고르기인가다. 그 결과는 작업 영역을 열지 않고 마지막 폴더도 고치지 않는다.
        bool dialog_for_exclusion_ { false };
        bool dialog_new_exclusion_ { false };
        // 띄운 폴더 대화상자가 편집 ▸ 예외 폴더 추가…의 것이다. 결과로 규칙·예외 관리를 연다.
        bool dialog_add_exclusion_ { false };
        // 이번 메시지에서 표가 선택을 정했다. 거짓인데 selected가 바뀌었으면 표 밖에서 고른 것이라 표 선택을 접는다.
        bool table_selecting_ { false };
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
        // 스캔이 끝나면 초점을 청할 자리다(`state_.focus_target`의 이름). 휴지통 이동 뒤 결과 카드의 단추와, 결과 카드를 닫은 뒤의
        // 크기 지도는 그 다시 스캔 동안 꺼지거나 없어서 그 자리에서 청할 수 없다. 새 스캔·스캔 취소가 지운다.
        std::u8string focus_after_scan_ {};
        // 분할 손잡이의 두 번 누르기를 가른다. luil 손잡이는 끌기 대상이라 누름이 클릭(두 번 누르기)이 되지 않고 끝(finish)만 온다.
        //  - luil 7695e7d에 손잡이가 두 번 누르기를 가르는 `split_handle_config::reset`이 생겼다. 앱은 아직 쓰지 않는다 — 시안·결정이
        //    먼저다.
        //  - panel_moved_: 이번 누름에서 폭이 움직인 양의 합이다(논리 픽셀). 몇 px 안쪽이면 누르기로 센다.
        //  - last_panel_click_: 앞선 누르기의 끝 시각이다.
        float panel_moved_ { 0.0f };
        std::optional<std::chrono::steady_clock::time_point> last_panel_click_ {};
        // `state_.zoom_info`를 센 열쇠다. 같으면 다시 세지 않는다.
        // 판을 붙들어 둔다. 주소만 기억하면 다시 스캔한 판이 같은 주소에 서면 낡은 수치가 남는다.
        std::shared_ptr<const scan_result> zoom_info_result_ {};
        std::u8string zoom_info_key_ {};
        size_basis zoom_info_basis_ { size_basis::allocated };
        std::atomic<bool> closed_ { false };
        // 창 닫기를 누른 뒤 묻는 상자를 띄웠다. 저장하거나 버려 대화상자가 닫히면 끝낸다.
        bool exit_after_close_ { false };
        // relay가 scanner보다 먼저 서고 나중에 사라진다 — 작업 스레드는 relay에 결과를 넣는다.
        result_relay relay_ {};
        scan_controller scanner_;
        delete_controller deleter_;
        rules_preview_controller previewer_;
        // 드라이브 게이지의 읽기 번호다. 결과의 번호가 이것과 같을 때만 받는다. 다른 곳을 열거나 닫으면 하나 올려 늦게 온 결과를 버린다.
        std::uint64_t drive_generation_ { 0 };
        drive_space_controller drive_reader_;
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

    private:
        // 크기 지도 위에서 굴린 휠의 쌓인 양이다(WHEEL_DELTA 120이 한 칸). 터치패드처럼 잘게 오는 휠을 모아 한 칸이 차면 한 단계를 낸다.
        // 정책은 input thread 하나에서만 불리므로 여기에 둔다(tree는 frame마다 새로 선다).
        float wheel_pending_ { 0.0f };
    };

    class cleaner_delegate final : public luil::win32::window_delegate
    {
    public:
        explicit cleaner_delegate(result_relay* relay) noexcept;

        void on_native_window_created(luil::app_host& host, void* window) override;
        void on_started(luil::app_host& host) override;
        void on_native_window_destroying(luil::app_host& host) override;
        void execute_app_ui_command(luil::app_host& host, const luil::app_ui_command& command) override;
        [[nodiscard]] luil::app_message make_file_dialog_message(const luil::file_dialog_result& result) override;
        [[nodiscard]] luil::app_message make_window_metrics_message(float width, float height, float scale) override;
        [[nodiscard]] luil::app_message make_window_placement_message(const luil::window_placement& placement) override;
        [[nodiscard]] bool on_file_dropped(luil::app_host& host, const std::u8string& path) override;

    private:
        result_relay* relay_ { nullptr };
        void* window_ { nullptr };
    };
}
