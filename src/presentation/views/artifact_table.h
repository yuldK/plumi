#pragma once

// 오른쪽 패널 아래의 산출물 표다(docs/design.md 표, spec 4.4): 머리 줄("산출물 후보 6개 · 1.7 GB" + 찾기 칸)과
// luil `table_element`(체크 · 이름 · 크기(+막대) · 등급 · 비용). 보호(P) 행은 자물쇠를 보이고 흐리게 그리며 체크할 수 없다.
// 행을 누르면 고르고(select_node_intent), 체크 칸은 toggle_check_intent를 낸다. Space(체크)·Enter(확대)는 명령 표의 단축키다
// — 표가 삼키지 않게 `activate`를 두지 않는다. 행을 두 번 누르면 그 폴더로 확대한다.
//
// 보이는 행은 `app_state::row_items`다(검색 · 분류 강조 · 보호 행 숨기기로 거르고 머리글 정렬로 늘어놓은 것).

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>
#include <string_view>

namespace wsc {
    inline constexpr float table_head_height { 32.0f };
    // 머리 줄 찾기 칸의 owner다. 편집 → Ctrl+F가 이 칸으로 초점을 보낸다.
    inline constexpr std::u8string_view search_input_owner { u8"artifact-search" };

    // 머리 줄 개수 배지의 글이다. 거르지 않으면 후보 수("12"), 검색·분류 강조로 거르면 "보이는 후보 / 전체 후보"("4 / 12")다.
    [[nodiscard]] std::u8string artifact_count_text(const app_state& state);

    // 머리 줄이다. 스캔 중이면 개수 자리에 "—"를 두고 찾기 칸을 세우지 않는다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_artifact_head(const app_state& state);

    // 보일 행이 없을 때 표 자리에 두는 안내다. 검색·분류 강조로 비었으면 "맞는 항목이 없습니다" + "거르기 풀기",
    // 후보가 아예 없으면 "산출물 후보가 없습니다" + "산출물 조건 추가…"다(design.md 결과 없음).
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_artifact_empty(const app_state& state);

    // 표다. width는 패널 폭(논리 픽셀)이고 이름 열이 남는 폭을 가진다. 보일 행이 없으면 build_artifact_empty다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_artifact_table(const app_state& state, float width);
}
