#pragma once

// 삭제 흐름의 모달 둘이다.
//  - S3 확인(Confirm 시안): 건수·합계, 전체 항목 표, 경고 절, "끝나면 다시 스캔", 단추 "취소"(첫 초점) · "휴지통으로 이동"(위험).
//    계획에 수동 파일 의심 판정이 있으면 맨 위에 경고 묶음(그 항목과 의심한 이름)과 "목록을 확인했습니다" 칸을 세우고,
//    그 칸을 켜야 "휴지통으로 이동"이 켜진다(delete_confirm_view::can_confirm). 창이 낮으면 항목 표의 줄 수를 줄여 단추를 지킨다.
//    Esc·바깥 누름은 취소다. 위험 단추는 Enter의 대상이 되지 않는다 — 첫 초점이 "취소"라 뜨자마자 친 Enter도 취소다.
//  - S4 삭제 중: 진행 막대(끝난 항목 / 전체), "남은 항목 취소". Esc로 닫히지 않는다.
// 둘 다 caption 아래 작업 영역 전체를 덮는다. scrim이 트리맵·표를 막는다.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>

namespace wsc {
    // width·height는 모달이 덮을 자리의 크기(논리 픽셀)다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_confirm_dialog(const app_state& state, float width, float height);
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_deleting_dialog(const app_state& state, float width, float height);

    // 확인과 결과에서 쓰는 읽기 전용 목록이다. 초점·휠·스크롤 막대가 같은 위치를 읽는다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_review_list(
        review_section section
        , std::u8string owner
        , std::u8string name
        , const review_position& position
        , const std::shared_ptr<const std::vector<luil::virtual_list_item>>& items
        , float row_height
        , luil::virtual_row_builder build_row
    );

    // 확인 대화상자의 내용을 짓는다. 합계와 순서는 요약 막대와 같은 크기 기준을 따른다.
    [[nodiscard]] delete_confirm_view make_confirm_view(
        const scan_result& result
        , const classification& classes
        , std::shared_ptr<const delete_plan> plan
        , size_basis basis = size_basis::allocated
    );

    // 건너뛴 까닭의 화면 글이다("새 항목이 생김(new.txt)" 같은 것). none이면 빈 값이다.
    [[nodiscard]] std::u8string skip_reason_text(delete_skip_reason reason, std::u8string_view detail);

    // 삭제 결과를 결과 카드의 줄로 옮긴다.
    [[nodiscard]] delete_result_view make_result_view(const scan_result& result, const std::vector<delete_report_item>& report, std::u8string workspace_path, size_basis basis = size_basis::allocated);
}
