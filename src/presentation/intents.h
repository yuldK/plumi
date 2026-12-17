#pragma once

// 앱 메시지(intent)다. 요소·delegate·작업 스레드는 상태를 직접 고치지 않고 이 값만 만든다.
// 상태를 바꾸는 곳은 logic thread의 `cleaner_driver::handle` 하나뿐이다.

#include "application/saved_settings.h"
#include "domain/artifact_model.h"
#include "domain/classifier.h"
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

    // 창 스레드가 Windows의 관리자 권한 요청을 마쳤다. 성공한 경우에만 원래 창을 닫는다.
    struct elevation_finished_intent
    {
        std::uint32_t error {};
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

    struct open_cleanup_location_intent
    {
        cleanup_location location {};
    };

    struct close_cleanup_locations_intent
    {
    };

    struct cleanup_locations_move_intent
    {
        std::u8string path {};
    };

    struct cleanup_locations_scroll_intent
    {
        float offset { 0.0f };
        bool absolute { false };
    };

    // 창에 폴더를 끌어 놓았다. 방식은 driver가 디스크를 보고 정한다 — 바로 아래에 프로젝트 파일·솔루션·.git이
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
        // classes를 실제로 지은 판정 옵션이다(mode는 effective_open_mode로 맞춘 것). 판정과 함께 와야 driver가 "지금 판정이
        // 지금 옵션의 것인가"를 세대 짝 맞추기 없이 안다.
        classify_options options {};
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

    // 경로 막대의 메뉴를 연다: 꺾쇠(하위 폴더), "…"(접힌 앞 조각), 조각 우클릭(경로 복사 · 탐색기에서 보기).
    struct path_menu_intent
    {
        path_menu_state menu {};
    };

    struct close_path_menu_intent
    {
    };

    // 경로 막대 메뉴의 항목을 골랐다. kind·key는 연 메뉴의 것이고 item은 고른 항목의 키다
    // (하위 폴더·접힌 조각은 그 폴더의 키, "N개 더…"는 `path_menu_more_key`, 우클릭 메뉴는 `path_menu_copy_key`·`path_menu_reveal_key`).
    struct path_menu_select_intent
    {
        path_menu_kind kind { path_menu_kind::children };
        std::u8string key {};
        std::u8string item {};
    };

    // 경로 막대 메뉴 항목 가운데 폴더가 아닌 것의 키다. `|`는 파일 이름에 쓸 수 없어 폴더 키와 겹치지 않는다.
    inline constexpr std::u8string_view path_menu_more_key { u8"|more" };
    inline constexpr std::u8string_view path_menu_copy_key { u8"|copy" };
    inline constexpr std::u8string_view path_menu_reveal_key { u8"|reveal" };

    // 크기 지도 칸을 Ctrl+누르기·가운데 누르기 했다. 선택을 바꾸지 않고 그 칸의 체크만 뒤집는다(체크할 수 없는 칸은 아무 일도 없다).
    // 표의 여러 행 선택과 상관없이 그 칸 하나다 — `toggle_check_intent`는 고른 여러 행 가운데 하나면 모두를 바꾼다.
    struct tile_check_intent
    {
        std::u8string key {};
    };

    // 크기 지도 위에서 휠을 한 칸 굴렸다. 위로면 포인터 아래 칸(owner) 쪽으로 한 단계 확대하고, 아래로면 위로 한 단계 간다.
    // owner는 포인터 아래 칸 요소의 owner다("+N" 칸은 부모 키 + `|+`). 칸 사이 틈이면 비어 있다.
    struct treemap_wheel_intent
    {
        std::u8string owner {};
        bool up { false };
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

    enum class confirm_action : std::uint8_t
    {
        cancel,
        toggle_rescan,
        toggle_acknowledged,
        recycle,
    };

    // 단추 이름은 다시 열어도 같다. 메시지는 그 화면에 표시한 계획에만 적용한다.
    struct confirm_delete_intent
    {
        confirm_delete_intent(const app_state& state, const confirm_action choice)
            : action { choice }
        {
            if (state.confirm.has_value())
                plan = state.confirm->plan;
        }

        confirm_action action { confirm_action::cancel };
        std::weak_ptr<const delete_plan> plan {};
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

    // 확인 목록·수동 파일 의심 목록·정리 결과에서 읽을 행을 고른다. 실제 체크와는 무관하다.
    struct review_pick_intent
    {
        review_section section {};
        std::u8string path {};
    };

    struct review_scroll_intent
    {
        review_section section {};
        float offset { 0.0f };
        bool absolute { false };
        float limit { 0.0f };
    };

    // 상세 카드 근거 상자를 흘린다(휠·막대·키·UIA Scroll). 창이 작아 근거가 높이 상한을 넘을 때만 흘리는 창이 선다.
    //  - key는 그 카드를 지을 때의 선택(app_state::selected)이다. 선택이 바뀐 뒤 늦게 온 메시지는 새 카드를 흘리지 않는다.
    //  - absolute면 value가 자리, 아니면 변화량이다. maximum은 카드를 지을 때 잰 흘릴 수 있는 양이다(도움말 흘림과 같은 꼴).
    struct evidence_scroll_intent
    {
        std::u8string key {};
        float value { 0.0f };
        bool absolute { false };
        float maximum { 0.0f };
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
        // 표 행에서 열었으면 그 표 행 키다(묶음 행은 "|"+작업 영역). 고른 여러 행 가운데 하나면 선택을 둔 채 여러 행 메뉴를 연다.
        std::u8string row {};
        // 키·보조 기술로 연 표 행 메뉴가 흘러 가려진 행을 가리키면 먼저 표를 이 자리로 흘린다(논리 픽셀, `table_scroll_to_intent`와
        // 같다). x·y는 흘린 뒤의 그 행 자리다. luil 행 메뉴 factory는 동작을 하나만 돌려주므로 흘리기를 따로 내지 못한다.
        std::optional<float> table_scroll {};
        // 메뉴가 x·y가 아니라 그 표 행(row)에 붙는다(키·보조 기술로 연 표 메뉴). 메뉴를 열며 그 행을 고르면 상세 카드가 바뀌어
        // 표가 움직이므로, 연 뒤의 frame에 배치된 행 자리에 세운다(node_menu.cpp). x·y는 그 행이 tree에 없을 때 쓴다.
        bool on_row { false };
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
        // 명령을 낸 자리다. 이 명령이 대화상자를 열면 닫을 때 초점이 이리로 돌아간다(design.md 대화상자 공통).
        //  - 단추는 자기 id를, 단축키는 그때 초점이 있던 자리(정책이 snapshot에서 읽는다)를 싣는다.
        //  - 메뉴 막대·명령 찾기는 비어 있다. driver가 마지막으로 고른 영역으로 대신한다. 메뉴의 고르기(select)는 키만 받는다.
        //    (luil 7695e7d에서는 메뉴가 끝 항목을 고르면 같은 문맥으로 `after_select`를 부르고, 그 문맥에 고른 항목(`element`)과
        //    그 순간의 초점(`focused`)이 함께 온다. 키로 고르면 메뉴는 초점을 옮기지 않아 명령을 시킨 자리다(코드로 읽음, 실행으로는 보지 않았다). 포인터로 누르면
        //    메뉴 popup 항목은 누름의 초점 보존(`preserves_pointer_focus`)이 없어 누를 때 초점이 거둬지고 `focused`가 빈 id다 —
        //    luil 헤더 주석·문서와 다르다(docs/luil-requests.md 1부 2.5). 명령 찾기는 검색 칸이 초점을 쥐므로 연 자리를 열 때
        //    기억해야 한다. 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다.)
        luil::ui_element_id origin {};
        // 그 자리가 든 F6 영역 이름이다("pane-table" 등). 닫을 때 그 자리가 사라졌으면 이 영역의 초점 자리로 간다.
        std::u8string origin_pane {};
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

    // 표 행을 눌렀다. Ctrl은 더하고 빼기, Shift는 기준점부터 범위다(luil selection_pick 규칙).
    struct table_pick_intent
    {
        std::u8string key {};
        bool control { false };
        bool shift { false };
    };

    // 표의 키보드가 커서를 옮겼다. extend(Shift)는 범위, keep_selection(Ctrl)은 고른 것을 두고 커서만 옮긴다(selection_move).
    struct table_move_intent
    {
        std::u8string key {};
        bool extend { false };
        bool keep_selection { false };
    };

    // Ctrl+Space·보조 기술의 더하기/빼기다. 그 행을 고른 것에 더하거나 뺀다.
    struct table_toggle_select_intent
    {
        std::u8string key {};
    };

    // 표 행 두 번 누르기다. 그 항목의 부모 폴더로 확대하고 그 칸을 고른다(묶음 행은 그 작업 영역으로 확대).
    struct table_double_click_intent
    {
        std::u8string key {};
    };

    // 정리 후보 트리에서 폴더의 전체 상대 경로로 접기 상태를 바꾼다.
    struct folder_expand_intent
    {
        std::u8string path {};
        bool expanded { false };
    };

    // 표 머리 체크 상자다(세 상태). 보이는 행 가운데 체크할 수 있는 행을 모두 체크하거나(일부·없음) 모두 푼다(모두).
    struct table_header_check_intent
    {
    };

    // 표 머리 막대의 분류 거르기 메뉴를 열고 닫는다.
    struct filter_menu_intent
    {
        bool open { false };
    };

    // 표 머리글 우클릭 메뉴를 연다(x·y는 창의 물리 픽셀). open이 거짓이면 닫는다.
    struct column_menu_intent
    {
        bool open { false };
        float x { 0.0f };
        float y { 0.0f };
    };

    // 열 보이기(크기 · 등급 · 비용 · 규칙)를 켜고 끈다.
    struct toggle_column_intent
    {
        std::u8string column {};
    };

    // 열 폭을 처음 값으로 돌린다.
    struct reset_column_widths_intent
    {
    };

    // 표 열 경계 끌기다(논리 픽셀, + = 그 열이 넓어진다). 끝날 때만 저장한다.
    struct column_resize_intent
    {
        std::u8string column {};
        float delta { 0.0f };
    };

    struct column_resize_finished_intent
    {
    };

    // 표의 가로 흘림이다(열이 패널보다 넓을 때).
    struct table_scroll_x_intent
    {
        float delta { 0.0f };
    };

    struct table_scroll_x_to_intent
    {
        float offset { 0.0f };
    };

    // 사이드바에서 작업 영역을 고른다(행 누르기, 크기 지도의 작업 영역 칸 머리). 빈 키는 "전체"다 —
    // 거르기·선택·확대를 모두 풀고 맨 위 단계로 간다.
    struct select_workspace_intent
    {
        std::u8string key {};
    };

    // 스캔 중 사이드바의 "찾는 중" 행을 고른다(누르기·화살표·Enter). 빈 키는 "전체"다. 판정이 없어 거르기·확대는 하지 않고
    // 고른 것만 적어 두었다가 스캔이 끝나면 그 작업 영역을 고른다. select_workspace_intent와 나눈 것은 다시 스캔 중에 남은
    // 앞 결과의 작업 영역 수치로 거르기·확대가 움직이지 않게 하려는 것이다.
    struct pick_found_workspace_intent
    {
        std::u8string key {};
    };

    // 사이드바 행 두 번 누르기·Enter, 상세 카드의 "여기로 확대": 그 작업 영역을 고르고 그 안으로 확대한다.
    struct zoom_workspace_intent
    {
        std::u8string key {};
    };

    // 사이드바 정렬 메뉴를 열고 닫고, 고른다.
    struct sidebar_sort_menu_intent
    {
        bool open { false };
    };

    struct sidebar_sort_intent
    {
        sidebar_sort order { sidebar_sort::size };
    };

    // 사이드바 아래 줄 "작업 영역 밖 N곳"이다. 크기 지도에서 그 칸들만 또렷하게 보이고, 다시 누르면 푼다.
    struct toggle_outside_emphasis_intent
    {
    };

    // 사이드바 폭 끌기(논리 픽셀, + = 넓어진다)와 끝이다. 끝날 때만 저장한다.
    struct sidebar_resize_intent
    {
        float delta { 0.0f };
    };

    struct sidebar_resize_finished_intent
    {
    };

    struct sidebar_scroll_intent
    {
        float delta { 0.0f };
    };

    struct sidebar_scroll_to_intent
    {
        float offset { 0.0f };
    };

    // 묶음 표의 묶음 체크 상자다. 그 작업 영역에서 보이는 체크 가능 행을 모두 체크하거나(덜 찼으면) 모두 푼다(다 찼으면).
    // `apply_group_check`를 거쳐 의심 행은 새로 체크하지 않는다.
    struct group_check_intent
    {
        std::u8string workspace {};
    };

    // 묶음 행을 펼치고 접는다.
    struct group_expand_intent
    {
        std::u8string workspace {};
        bool expanded { true };
    };

    // 정보 막대의 동작 단추다.
    struct notice_action_intent
    {
        std::u8string key {};
    };

    // 설정 [다시 읽기] 전의 물음(이번 실행에서 바꾼 규칙을 버린다)에 답했다. accept면 다시 읽는다.
    struct settings_reload_answer_intent
    {
        bool accept { false };
    };

    // 설정 경고 막대(damaged_moved·unreviewed)의 X다. 바로 닫지 않고 확인 창(modal_kind::settings_warning_close)을 연다.
    struct request_settings_warning_close_intent
    {
    };

    // 설정 경고 닫기 확인 창에 답했다. accept면 표시를 지워 저장하고 처음 체크를 켠다.
    struct settings_warning_close_answer_intent
    {
        bool accept { false };
    };

    // F6·Shift+F6: 다음·앞 영역으로 초점을 옮긴다. target은 정책이 고른 영역 이름이다(`pane_*`).
    struct focus_pane_intent
    {
        std::u8string target {};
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
    // 사이드바의 "작업 영역 찾기" 칸이다.
    inline constexpr luil::text_input_target target_sidebar_search { 10 };
    // 도움말 단축키 탭의 찾기 칸이다.
    inline constexpr luil::text_input_target target_help_search { 11 };

    // 도움말 대화상자의 조작이다. 메뉴 막대의 도움말 명령은 모달이 떠 있으면 꺼지므로(`evaluate_command`), 대화상자 안의
    // F1·Ctrl+F·Ctrl+Tab과 링크는 명령이 아니라 이 intent로 driver에 닿는다.
    //  - focus_search면 단축키 탭으로 옮기고 찾기 칸에 초점을 준다(F1·Ctrl+F). select_all이면 칸의 글을 모두 고른다(Ctrl+F).
    struct help_tab_intent
    {
        help_tab tab { help_tab::shortcuts };
        bool focus_search { false };
        bool select_all { false };
    };

    // 도움말을 닫는다("닫기", Esc, 머리 닫기 단추, 바깥 누름).
    struct close_help_intent
    {
    };

    // 단축키 목록·판정 방식 본문을 흘렸다. 최대치는 그 frame이 잰 값이다(driver는 높이를 모른다).
    struct help_scroll_intent
    {
        help_tab tab { help_tab::shortcuts };
        float value { 0.0f };
        bool absolute { false };
        float maximum { 0.0f };
    };

    // 빈 상태의 "검색어 지우기"다. 칸을 비우고 초점을 칸에 둔다.
    struct help_clear_search_intent
    {
    };

    // 다른 대화상자로 가는 링크다. 도움말을 닫고 연다(한 번에 모달 하나).
    enum class help_link : std::uint8_t
    {
        // 설정을 판정 절로 흘려 연다.
        settings_judgment,
        // 규칙·예외 관리를 기본 규칙 탭으로 연다.
        builtin_rules,
        // 명령 찾기를 찾기 글로 연다.
        palette,
    };

    struct help_link_intent
    {
        help_link link { help_link::settings_judgment };
    };

    // 도움말을 그 탭으로 여는 링크다(시작 화면·설정 ▸ 정보의 "판정 방식 보기"). 메뉴 명령과 달리 연 자리를 안다 —
    // return_to가 있으면 닫을 때 초점이 그리로 돌아간다. 설정이 떠 있으면 설정을 닫고 연다(한 번에 모달 하나).
    struct open_help_intent
    {
        help_tab tab { help_tab::judgment };
        luil::ui_element_id return_to {};
    };

    // 설정 대화상자(S7, SettingsV2)의 조작이다. 초안이 없다 — 받는 즉시 `app_state::settings`에 쓰고 저장한다.
    // 값은 뒤집기가 아니라 절대값으로 싣는다(`pin_recent_intent`와 같은 까닭). 메뉴 막대의 같은 명령(보기 ▸ 테마 등)은
    // 모달이 떠 있으면 꺼지므로(`evaluate_command`) 대화상자는 명령이 아니라 이 intent로 driver에 닿는다.
    struct settings_language_intent
    {
        language_preference language { language_preference::system };
    };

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
        // 연 단추다(상세 카드의 "조건 편집…" 등). 닫으면 초점이 이리로 돌아간다(`run_command_intent::origin`).
        luil::ui_element_id origin {};
        std::u8string origin_pane {};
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

    // 키보드 초점이 패턴 칸을 떠났다(`set_focus_leave_action`). 그때부터 그 패턴의 형식 오류를 보인다.
    struct rules_pattern_left_intent
    {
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

    // 열지 못한 폴더 대화상자(`modal_kind::scan_errors`)의 메시지다.
    struct close_scan_errors_intent
    {
    };

    // 목록 커서를 옮겼다.
    struct scan_errors_pick_intent
    {
        std::u8string path {};
    };

    // 목록을 흘렸다. absolute면 offset이 절대 자리다.
    struct scan_errors_scroll_intent
    {
        float offset { 0.0f };
        bool absolute { false };
    };

    // 경로를 클립보드에 넣는다. all이면 모든 줄을 한 줄에 하나씩이다.
    struct scan_errors_copy_intent
    {
        std::u8string path {};
        bool all { false };
    };

    // 드라이브 남은 공간을 다 읽었다(`drive_space_controller`). generation이 지금 요청과 다르면 버린다.
    // space가 없으면 읽지 못했거나 드라이브 문자가 없는 볼륨이다 — 게이지를 세우지 않는다.
    struct drive_space_finished_intent
    {
        std::uint64_t generation { 0 };
        std::optional<drive_usage> space {};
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
        // 창을 닫으려다 묻는 상자의 "버리기"와 "취소"(대화상자로 돌아간다)
        discard,
        keep,
    };

    struct quick_rule_close_intent
    {
        quick_rule_close close { quick_rule_close::cancel };
    };
}
