#pragma once

// 앱 메시지(intent)다. 요소·delegate·작업 스레드는 상태를 직접 고치지 않고 이 값만 만든다.
// 상태를 바꾸는 곳은 logic thread의 `cleaner_driver::handle` 하나뿐이다.

#include "application/saved_settings.h"
#include "domain/artifact_model.h"
#include "domain/delete_plan.h"
#include "domain/scan_model.h"

#include "luil/app/app_host.h"
#include "luil/theme/appearance.h"
#include "luil/ui/menu_bar_element.h"
#include "luil/ui/ui_interaction.h"

#include <cstdint>
#include <memory>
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

    // 설정 대화상자(S7)의 초안을 고친다.
    struct settings_theme_intent
    {
        theme_choice theme { theme_choice::system };
    };

    struct settings_toggle_medium_intent
    {
    };

    struct settings_toggle_redownload_intent
    {
    };

    // 설정 대화상자를 닫는다. save면 초안을 적용한다.
    struct close_settings_intent
    {
        bool save { false };
    };
}
