#pragma once

// 앱 메시지(intent)다. 요소·delegate·작업 스레드는 상태를 직접 고치지 않고 이 값만 만든다.
// 상태를 바꾸는 곳은 logic thread의 `cleaner_driver::handle` 하나뿐이다.

#include "application/saved_settings.h"
#include "domain/artifact_model.h"
#include "domain/delete_plan.h"
#include "domain/scan_model.h"
#include "domain/user_rules.h"
#include "presentation/app_state.h"
#include "presentation/quick_rule.h"
#include "presentation/rules_editor.h"

#include "luil/app/app_host.h"
#include "luil/theme/appearance.h"
#include "luil/ui/menu_bar_element.h"
#include "luil/ui/ui_interaction.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    // 확인 대화상자에서 휴지통으로 실제로 보내는 단추의 key다. 대화상자를 여는 요약 막대 단추("휴지통으로 이동…")와
    // owner가 겹치지 않게 따로 짓는다 — UI 자동화가 이름이 아니라 owner로 고르기 때문이다.
    inline constexpr std::u8string_view confirm_delete_key { u8"recycle" };
    inline constexpr std::u8string_view cancel_delete_key { u8"cancel" };

    // 창 크기·배율이 정해졌거나 바뀌었다 (물리 픽셀).
    struct metrics_intent
    {
        float width { 0.0f };
        float height { 0.0f };
        float scale { 1.0f };
    };

    // 창을 닫는다 (캡션 닫기, Alt+F4). 라이브러리가 종료 신호로 넣는다.
    struct close_intent
    {
    };

    // 주 창의 닫힘 요청이다(캡션 닫기, Alt+F4, 작업 표시줄 닫기). 저장하지 않은 사본이 있을 때만 frame의 닫힘 훅(`ui_frame::close`)이
    // 낸다. driver는 묻는 상자를 띄우고, 저장했거나 버렸을 때 앱을 끝낸다(`ui_command::application_exit`).
    struct window_close_request_intent
    {
    };

    // 작업 결과 중계 큐에 꺼낼 것이 있다. 내용은 큐에 있고 이 값은 깨우기만 한다.
    struct relay_drain_intent
    {
    };

    // "작업 영역 열기…": 폴더 선택 대화상자를 띄운다.
    struct open_dialog_intent
    {
    };

    // 이 폴더를 그 방식으로 연다 (명령줄 인자). 방식을 모르는 끌어 놓기는 `drop_folder_intent`다.
    struct open_workspace_intent
    {
        std::u8string path {};
        open_mode mode { open_mode::workspace };
    };

    // 창에 폴더를 끌어 놓았다. 방식은 driver가 디스크를 보고 정한다 — 바로 아래에 CMakeLists.txt·*.sln·*.slnx가
    // 있으면 작업 영역, 없으면 폴더 열기(여러 작업 영역)다. 폴더가 아니면 알림만 띄운다.
    struct drop_folder_intent
    {
        std::u8string path {};
    };

    // 시작 화면의 최근 목록이다. 항목은 번호가 아니라 경로(`recent_workspace::path`)로 가리킨다 — 고정·빼기로 순서가 바뀐다.
    //  - 열기: 행 누르기·Enter. 폴더를 찾을 수 없는 항목은 열지 않고 알림에 [빼기]를 단다.
    struct open_recent_intent
    {
        std::u8string path {};
    };

    // 목록에서 뺀다(행의 빼기 단추, Delete, 알림의 [빼기]).
    struct forget_recent_intent
    {
        std::u8string path {};
    };

    // 고정을 이 값으로 한다(행의 고정 단추). 토글이 아니라 절대값이다 — 오래된 frame의 단추가 두 번 뒤집지 않는다.
    struct pin_recent_intent
    {
        std::u8string path {};
        bool pinned { false };
    };

    // 키보드 커서를 그 항목으로 옮긴다(↑↓).
    struct recent_cursor_intent
    {
        std::u8string path {};
    };

    // 휠·막대의 상대 이동이다. maximum은 그 frame의 목록이 정한 최대 흘림이다 — driver는 창 높이를 모른다.
    struct recent_scroll_intent
    {
        float delta { 0.0f };
        float maximum { 0.0f };
    };

    struct recent_scroll_to_intent
    {
        float offset { 0.0f };
    };

    // 창 배치가 바뀌었다(이동·크기 조절 끝, 최대화 전환, 종료 직전). luil이 보고한 값 그대로다.
    struct window_placement_intent
    {
        luil::window_placement placement {};
    };

    struct rescan_intent
    {
    };

    struct settings_intent
    {
    };

    struct cancel_scan_intent
    {
    };

    // 배경 스캔·분류가 끝났다. generation이 지금 스캔과 다르면 취소·재시작으로 버려진 결과다.
    struct scan_finished_intent
    {
        std::uint64_t generation { 0 };
        std::shared_ptr<const scan_result> result {};
        std::shared_ptr<const classification> classes {};
        bool cancelled { false };
        // 비어 있지 않으면 스캔이 실패했다. 사람이 읽는 사유다.
        std::u8string error {};
    };

    // 노드를 고른다 (표의 행, 다음 단계의 트리맵 칸). key는 루트 기준 상대 경로다.
    struct select_node_intent
    {
        std::u8string key {};
    };

    // 산출물 표 행의 체크를 뒤집는다. 보호(P) 행은 driver가 거절한다.
    struct toggle_check_intent
    {
        std::u8string key {};
    };

    // 경로 막대에서 그 단계로 간다 (확대 노드를 바꾼다).
    struct navigate_intent
    {
        std::u8string key {};
    };

    // 확대 노드의 부모로 간다 (위로 버튼).
    struct navigate_up_intent
    {
    };

    // 오른쪽 패널 폭을 바꾼다 (논리 픽셀, + = 넓어진다).
    struct panel_resize_intent
    {
        float delta { 0.0f };
    };

    struct table_scroll_intent
    {
        float delta { 0.0f };
    };

    struct table_scroll_to_intent
    {
        float offset { 0.0f };
    };

    // 정보 막대를 닫는다.
    struct dismiss_notice_intent
    {
        std::u8string key {};
    };

    // "휴지통으로 이동…": 체크한 행으로 삭제 계획을 짓고 확인 대화상자(S3)를 띄운다.
    struct request_delete_intent
    {
    };

    // 확인 대화상자가 닫혔다. key는 눌린 단추다(`confirm_delete_key`면 실행, 그 밖은 취소).
    struct confirm_delete_intent
    {
        std::u8string key {};
    };

    // 확인 대화상자의 "끝나면 다시 스캔" 칸이다.
    struct toggle_rescan_after_intent
    {
    };

    // 확인 대화상자의 "목록을 확인했습니다" 칸이다(수동 파일 의심 묶음이 있을 때만 선다).
    struct toggle_confirm_acknowledged_intent
    {
    };

    // S4 "남은 항목 취소".
    struct cancel_delete_intent
    {
    };

    // 삭제 스레드가 끝났다. generation이 지금 삭제와 다르면 버린다.
    struct delete_finished_intent
    {
        std::uint64_t generation { 0 };
        std::shared_ptr<const std::vector<delete_report_item>> report {};
        // 삭제 기록(계획·결과 줄)을 남기지 못했으면 그 이유다. 비면 남겼다.
        std::u8string log_error {};
    };

    // S5 결과 카드의 "닫기", 결과 정보 막대의 닫기.
    struct close_result_intent
    {
    };

    // S5 결과 카드의 "다시 스캔"이다. 카드를 닫고 늘 다시 스캔한다(이미 다시 스캔했어도).
    struct rescan_from_result_intent
    {
    };

    struct result_scroll_intent
    {
        float delta { 0.0f };
    };

    struct result_scroll_to_intent
    {
        float offset { 0.0f };
    };

    // 트리맵 칸 두 번 누르기·"여기로 확대": 그 폴더로 확대한다. 파일이면 부모로 간다.
    struct zoom_into_intent
    {
        std::u8string key {};
    };

    // 트리맵 칸 위에 포인터가 머물렀다(show) 또는 떠났다. owner는 칸 요소의 owner다.
    struct tile_tooltip_intent
    {
        std::u8string owner {};
        bool show { false };
    };

    // 우클릭 메뉴를 연다. x·y는 창의 물리 픽셀이다.
    struct open_node_menu_intent
    {
        std::u8string key {};
        float x { 0.0f };
        float y { 0.0f };
    };

    struct close_node_menu_intent
    {
    };

    // 명령 표(`presentation/commands.h`)의 명령을 실행한다. 메뉴 막대·우클릭 메뉴·명령 찾기·도구 단추·단축키가 모두 이것을 낸다.
    // 켜졌는지는 driver가 실행할 때 지금 상태로 다시 본다 — 단축키는 상태를 모르는 input thread에서 맞추기 때문이다.
    struct run_command_intent
    {
        std::u8string id {};
        // 키로 왔다(정책의 `match_command`). Esc처럼 키일 때만 하는 차례가 있다.
        bool from_key { false };
    };

    // 메뉴 막대를 이 상태로 한다(`menu_bar_config::set_state`).
    struct menu_bar_state_intent
    {
        luil::menu_bar_state state {};
    };

    // 메뉴 막대 메뉴의 하위 메뉴를 연다. 빈 키는 닫는다.
    struct menu_bar_submenu_intent
    {
        std::u8string key {};
    };

    // 열린 우클릭 메뉴·명령 찾기를 닫는다(정책의 `close_menu`, Esc).
    struct close_menus_intent
    {
    };

    struct palette_close_intent
    {
    };

    // 알림의 동작 단추를 눌렀다.
    struct toast_action_intent
    {
        std::uint64_t id { 0 };
    };

    // 분할 손잡이 끌기가 끝났다. 패널 폭을 이때만 저장한다.
    struct panel_resize_finished_intent
    {
    };

    // 범례 칩을 눌렀다. additive(Ctrl+누르기)면 강조 묶음에 더하고 뺀다.
    struct legend_click_intent
    {
        display_class kind { display_class::other };
        bool additive { false };
    };

    // 빈 표의 "거르기 풀기"다. 검색어와 분류 강조를 모두 푼다(Esc 두 번과 같다).
    struct clear_filters_intent
    {
    };

    // 표 머리글을 눌렀다(정렬).
    struct table_sort_intent
    {
        std::u8string column {};
    };

    // 글 칸(검색 칸, 명령 찾기 칸)의 편집과 IME 조합이다. target으로 칸을 가른다.
    struct text_edit_intent
    {
        luil::text_edit_request request {};
    };

    struct text_composition_intent
    {
        luil::text_composition_event event {};
    };

    // 글 칸의 대상이다(정책의 `text_target_of`).
    inline constexpr luil::text_input_target target_search { 1 };
    inline constexpr luil::text_input_target target_palette { 2 };
    // 규칙·예외 관리의 칸이다. 조건·예외의 패턴 칸은 한 번에 하나만 서므로 한 대상을 같이 쓴다.
    inline constexpr luil::text_input_target target_rules_name { 3 };
    inline constexpr luil::text_input_target target_rules_pattern { 4 };
    inline constexpr luil::text_input_target target_rules_note { 5 };
    inline constexpr luil::text_input_target target_rules_search { 6 };
    // 빠른 지정의 칸이다(조건 이름, 직접 입력 패턴, 예외 메모).
    inline constexpr luil::text_input_target target_quick_name { 7 };
    inline constexpr luil::text_input_target target_quick_pattern { 8 };
    inline constexpr luil::text_input_target target_quick_note { 9 };

    // 설정 대화상자(S7, SettingsV2)의 조작이다. 초안이 없다 — 받는 즉시 `app_state::settings`에 쓰고 저장한다.
    // 값은 뒤집기가 아니라 절대값으로 싣는다(`pin_recent_intent`와 같은 까닭). 메뉴 막대의 같은 명령(보기 ▸ 테마 등)은
    // 모달이 떠 있으면 꺼지므로(`evaluate_command`) 대화상자는 명령이 아니라 이 intent로 driver에 닿는다.
    struct settings_theme_intent
    {
        theme_choice theme { theme_choice::system };
    };

    struct settings_basis_intent
    {
        size_basis basis { size_basis::allocated };
    };

    // 스위치 넷이다.
    enum class settings_switch : std::uint8_t
    {
        rescan_after_delete,
        hide_protected_rows,
        check_medium_by_default,
        check_redownload_by_default,
    };

    struct settings_switch_intent
    {
        settings_switch which { settings_switch::rescan_after_delete };
        bool value { false };
    };

    // 범주를 눌렀다(↑↓도). top은 그 절이 항목 열 맨 위에 오는 흘림, maximum은 그 frame의 최대 흘림이다 — driver는
    // 절의 높이와 창 높이를 모른다(`recent_scroll_intent`와 같은 까닭).
    struct settings_category_intent
    {
        settings_category category { settings_category::general };
        float top { 0.0f };
        float maximum { 0.0f };
    };

    // 항목 열을 흘렸다. tops는 그 frame의 절 머리 자리다 — 맨 위에 걸친 절의 범주를 켠다.
    struct settings_scroll_intent
    {
        float value { 0.0f };
        // 참이면 value가 절대 자리(UIA·막대 끌기)이고, 거짓이면 변화량(휠)이다.
        bool absolute { false };
        float maximum { 0.0f };
        std::array<float, settings_category_count> tops {};
    };

    // "최근 목록 비우기"다. 고정한 것은 남기고 알림에 [되돌리기]를 단다(파일 ▸ 최근 작업 영역 ▸ 목록 지우기와 같은 길).
    struct settings_clear_recents_intent
    {
    };

    // 설정 파일 줄의 "위치 열기"와 "경로 복사"다.
    struct settings_open_location_intent
    {
    };

    struct settings_copy_path_intent
    {
    };

    // 정보 줄의 "로그 폴더 열기"다(도움말 ▸ 로그 폴더 열기와 같다).
    struct settings_open_logs_intent
    {
    };

    // 규칙·예외 줄의 "관리…"다. 설정을 닫고 규칙·예외 관리를 마지막에 본 탭으로 연다(Ctrl+Shift+R과 같다).
    // 요약 칸 셋은 탭이 정해져 있어 `open_rules_intent`를 바로 쓴다.
    struct settings_manage_rules_intent
    {
    };

    // 저장 실패 막대의 "다시 시도"다.
    struct settings_retry_save_intent
    {
    };

    // 설정 대화상자를 닫는다("닫기", Esc, 닫기 단추, 바깥 누름). 바꾼 값은 이미 저장됐다.
    struct close_settings_intent
    {
    };
    // 규칙·예외 관리(S10)를 연다. 다른 화면(상세 카드의 "조건 편집…"·"예외 편집…", 설정의 "관리…")이 쓰는 문이다.
    //  - select가 있으면 그 탭에서 그 항목을 고른다("US-3", "EX-1", 기본 규칙이면 "CM-07"). 없는 id면 첫 항목이다.
    //  - 다른 모달(설정·빠른 지정)이 떠 있으면 그것을 닫고 연다. 삭제 확인·삭제 중에는 열지 않는다.
    struct open_rules_intent
    {
        rules_tab tab { rules_tab::conditions };
        std::u8string select {};
    };

    // 빠른 지정의 "자세히 편집…"이다. 넘긴 항목 하나를 사본에 새 항목으로 더하고 그 탭에서 고른 채로 연다.
    //  - id는 새로 정한다(next_user_rule_id·next_user_exclusion_id). 넘긴 id는 보지 않는다.
    //  - 둘 다 있으면 조건을 쓴다. 둘 다 없으면 open_rules_intent{조건 탭}과 같다.
    struct open_rules_with_draft_intent
    {
        std::optional<user_artifact_rule> rule {};
        std::optional<user_exclusion> exclusion {};
    };

    // 대화상자 안의 조작이다. 모두 사본만 고친다.
    struct rules_tab_intent
    {
        rules_tab tab { rules_tab::conditions };
    };

    struct rules_select_intent
    {
        rules_tab tab { rules_tab::conditions };
        std::u8string id {};
    };

    // "조건 추가"·"예외 추가 ▸ 패턴 직접 입력"(Ctrl+N).
    struct rules_add_intent
    {
        rules_tab tab { rules_tab::conditions };
    };

    // "폴더 고르기…"다. 고른 예외의 패턴을 고른 폴더의 상대 경로로 채운다. new_item이면 새 예외를 더하고 채운다.
    struct rules_pick_folder_intent
    {
        bool new_item { false };
    };

    // 고른 조건을 옮긴다(위로 −1, 아래로 +1, Alt+↑↓).
    struct rules_move_intent
    {
        int delta { 0 };
    };

    struct rules_duplicate_intent
    {
    };

    struct rules_delete_intent
    {
    };

    // 켜짐 스위치다. 절대값이다 — 오래된 frame의 스위치가 두 번 뒤집지 않는다. 기본 규칙이면 id가 규칙 ID다.
    struct rules_set_enabled_intent
    {
        rules_tab tab { rules_tab::conditions };
        std::u8string id {};
        bool enabled { true };
    };

    // Space로 지금 고른 항목을 켜고 끈다. 고른 항목과 지금 값은 driver가 읽는다 — 그린 때의 값을 실으면 새 frame 전에 Space를
    // 두 번 누르거나 ↓ 바로 뒤에 누를 때 한 번만 바뀌거나 앞 행이 바뀐다.
    struct rules_toggle_selected_intent
    {
        rules_tab tab { rules_tab::conditions };
    };

    struct rules_set_kind_intent
    {
        user_match_kind kind { user_match_kind::folder_name };
    };

    // 적용 범위다. this_workspace면 연 작업 영역(폴더 열기면 고른 곳을 품은 작업 영역)으로 묶는다.
    struct rules_set_scope_intent
    {
        bool this_workspace { false };
    };

    struct rules_set_category_intent
    {
        artifact_category category { artifact_category::intermediate };
    };

    struct rules_set_grade_intent
    {
        confidence grade { confidence::high };
    };

    struct rules_set_cost_intent
    {
        regen_cost cost { regen_cost::r1_rebuild };
    };

    struct rules_set_default_checked_intent
    {
        bool checked { false };
    };

    // 분류 드롭다운과 "예외 추가" 메뉴를 열고 닫는다.
    struct rules_category_open_intent
    {
        bool open { false };
    };

    struct rules_add_menu_intent
    {
        bool open { false };
    };

    // "예외 추가" 메뉴에서 고른 것이다("pick" 폴더 고르기…, "pattern" 패턴 직접 입력).
    struct rules_add_menu_select_intent
    {
        std::u8string key {};
    };

    // 기본 규칙 표의 거르기("all", "on", "off")와 "모두 켜기"다.
    struct rules_builtin_filter_intent
    {
        std::u8string filter {};
    };

    struct rules_enable_all_builtin_intent
    {
    };

    // 닫기다.
    enum class rules_close : std::uint8_t
    {
        // "저장"(Ctrl+Enter)
        save,
        // "취소"·Esc·닫기 단추. 바꾼 것이 있으면 먼저 묻는다.
        cancel,
        // 묻는 상자의 "저장 안 함"
        discard,
        // 묻는 상자의 "취소" — 대화상자로 돌아간다.
        keep,
    };

    struct rules_close_intent
    {
        rules_close close { rules_close::cancel };
    };

    // 미리 보기 줄을 눌렀다. 저장한 것만 누를 수 있다 — 대화상자를 닫고 그 폴더를 크기 지도·표에서 고른다.
    struct rules_reveal_intent
    {
        std::u8string key {};
    };

    // 목록·미리 보기·기본 규칙 표의 흘림이다.
    enum class rules_scroll_target : std::uint8_t
    {
        list,
        preview,
        builtin,
        // 조건 폼이다. 창이 낮으면(최소 600) 폼이 대화상자 본문보다 길어 흘린다.
        form,
    };

    struct rules_scroll_intent
    {
        rules_scroll_target target { rules_scroll_target::list };
        float delta { 0.0f };
        // 절대 자리면 참이다(scroll_to).
        bool absolute { false };
    };

    // 미리 보기 작업 스레드가 끝났다. generation이 지금 요청과 다르면 버린다.
    struct rules_preview_finished_intent
    {
        std::uint64_t generation { 0 };
        std::shared_ptr<const rules_preview_result> preview {};
        bool failed { false };
    };

    // 기본 규칙 표의 머리글을 눌렀다. 같은 열이면 차례를 뒤집는다.
    struct rules_builtin_sort_intent
    {
        std::u8string column {};
    };

    // 목록 아래 상태 줄의 "되돌리기" — 방금 지운 항목을 같은 자리에 다시 넣는다.
    struct rules_undo_delete_intent
    {
    };

    // 목록에서 F2 — 이름 칸(예외는 패턴 칸)으로 초점을 옮긴다.
    struct rules_focus_name_intent
    {
    };

    // 빠른 지정(QuickRule)의 조작이다. 모두 `app_state::quick`만 고친다. 저장은 quick_rule_close::save에서만 한다.
    struct quick_rule_choice_intent
    {
        quick_rule_choice choice { quick_rule_choice::this_folder };
    };

    // 직접 입력의 "맞출 것"이다.
    struct quick_rule_kind_intent
    {
        user_match_kind kind { user_match_kind::folder_name };
    };

    // "맞출 것" 드롭다운을 열고 닫는다.
    struct quick_rule_kind_open_intent
    {
        bool open { false };
    };

    struct quick_rule_grade_intent
    {
        confidence grade { confidence::high };
    };

    struct quick_rule_cost_intent
    {
        regen_cost cost { regen_cost::r1_rebuild };
    };

    struct quick_rule_default_checked_intent
    {
        bool checked { true };
    };

    // 적용 범위다. 사용자가 고르면 그 뒤로 선택지를 바꿔도 범위가 따라 바뀌지 않는다.
    struct quick_rule_scope_intent
    {
        bool this_workspace { true };
    };

    enum class quick_rule_close : std::uint8_t
    {
        // "조건 만들기"·"예외로 지정"(Enter, 메모 칸에서는 Ctrl+Enter)
        save,
        // "취소"·Esc·닫기 단추
        cancel,
        // "자세히 편집…" — 지금 값을 새 항목 사본으로 담아 규칙·예외 관리를 연다.
        details,
        // 창을 닫으려다 묻는 상자의 "저장 안 함"과 "취소"(대화상자로 돌아간다)
        discard,
        keep,
    };

    struct quick_rule_close_intent
    {
        quick_rule_close close { quick_rule_close::cancel };
    };
}
