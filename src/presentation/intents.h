#pragma once

// 앱 메시지(intent)다. 요소·delegate·작업 스레드는 상태를 직접 고치지 않고 이 값만 만든다.
// 상태를 바꾸는 곳은 logic thread의 `cleaner_driver::handle` 하나뿐이다.

#include "domain/artifact_model.h"
#include "domain/delete_plan.h"
#include "domain/scan_model.h"

#include "luil/theme/appearance.h"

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

    // 이 폴더를 작업 영역으로 연다 (명령줄 인자, 창에 끌어 놓은 폴더).
    struct open_workspace_intent
    {
        std::u8string path {};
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

    // S4 "남은 항목 취소".
    struct cancel_delete_intent
    {
    };

    // 삭제 스레드가 끝났다. generation이 지금 삭제와 다르면 버린다.
    struct delete_finished_intent
    {
        std::uint64_t generation { 0 };
        std::shared_ptr<const std::vector<delete_report_item>> report {};
    };

    // S5 결과 카드의 "닫기", 결과 정보 막대의 닫기.
    struct close_result_intent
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

    // 우클릭 메뉴에서 앱이 처리할 항목을 골랐다(확대, 고르기/빼기). 탐색기·복사는 메뉴가 곧바로 UI 명령으로 낸다.
    struct node_menu_select_intent
    {
        std::u8string item {};
    };

    struct close_node_menu_intent
    {
    };

    // 설정 대화상자(S7)의 초안을 고친다.
    struct settings_theme_intent
    {
        luil::theme_preference theme { luil::theme_preference::system };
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
