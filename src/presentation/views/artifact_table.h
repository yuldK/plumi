#pragma once

// 오른쪽 패널 아래의 산출물 표다(docs/design.md 표, spec 4.4): 머리 줄("산출물 후보 6개" + 찾기 칸 + 분류 거르기 · 보호 행
// 숨기기 단추)과 luil `table_element`(체크 · 이름 · 크기(+막대) · 등급 · 비용 · 규칙). 보호(P) 행은 자물쇠를 보이고 보조
// 글자색으로 그리며 체크할 수 없다.
//  - 여러 행 선택이다(Ctrl·Shift 누르기, Ctrl+A, Shift+화살표). 선택은 `app_state::table_selection`이고 누름은
//    table_pick_intent, 키보드는 table_move_intent다. 체크 칸·Space·우클릭 메뉴는 고른 행 모두에 같은 값을 준다.
//  - 체크 열 머리글 자리에 세 상태 체크 상자가 겹쳐 선다(보이는 후보 모두 체크 / 모두 해제).
//  - Space(체크)·Enter(확대)는 명령 표의 단축키다 — 표가 삼키지 않게 `activate`를 두지 않는다. 행을 두 번 누르면 그 항목의
//    부모 폴더로 확대하고 그 칸을 고른다.
//  - 열 보이기·열 폭은 머리글 우클릭 메뉴와 경계 끌기로 바꾸고 설정에 남는다(`saved_settings::table_columns`).
//
// 보이는 행은 `app_state::row_items`다(검색 · 분류 강조 · 보호 행 숨기기로 거르고 머리글 정렬로 늘어놓은 것).

#include "application/saved_settings.h"
#include "presentation/app_state.h"

#include "luil/app/menu_popup.h"
#include "luil/ui/ui_element.h"
#include "luil/ui/ui_tree.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace wsc {
    inline constexpr float table_head_height { 32.0f };
    // 창이 가장 작아도(960×600) 표가 보이는 행 수다. 상세 카드는 이만큼을 남기고 근거 상자를 줄인다(design.md 상세 카드).
    inline constexpr std::size_t minimum_visible_rows { 6 };
    // 머리 줄 찾기 칸의 owner다. 편집 → Ctrl+F가 이 칸으로 초점을 보낸다.
    inline constexpr std::u8string_view search_input_owner { u8"artifact-search" };
    // 머리 줄의 분류 거르기 단추와 보호 행 숨기기 단추의 owner다(kind_button).
    inline constexpr std::u8string_view filter_button_owner { u8"artifact-filter" };
    inline constexpr std::u8string_view hide_protected_button_owner { u8"artifact-hide-protected" };

    // 숨기거나 폭을 바꿀 수 있는 열(크기 · 등급 · 비용 · 규칙)이다. 체크·이름 열은 늘 보인다. 폭은 논리 픽셀이다.
    struct optional_table_column
    {
        std::u8string_view key {};
        std::u8string_view header {};
        float width { 0.0f };
        float min_width { 0.0f };
    };
    [[nodiscard]] std::span<const optional_table_column> optional_table_columns() noexcept;

    // 저장 값으로 본 열의 폭(바꾸지 않았으면 기본 폭)과 숨김이다.
    [[nodiscard]] float table_column_width(const std::vector<saved_table_column>& columns, std::u8string_view key);
    [[nodiscard]] bool table_column_hidden(const std::vector<saved_table_column>& columns, std::u8string_view key);

    // 열 경계 끌기를 저장 값에 더한다. 끈 열이 넓어진 만큼 오른쪽 이웃 열이 좁아진다(전체 폭은 그대로라 패널 안에 남는다).
    //  - 이름 열은 나머지 폭을 가지므로 이름 열의 경계를 끌면 이웃 열의 폭만 바뀐다. 마지막 열의 오른쪽 경계는 끌 수 없다.
    //  - 이웃 열은 제 최소 폭 아래로 줄지 않는다. 끈 열의 최소 폭은 표(luil)가 먼저 지킨다.
    void resize_table_column(std::vector<saved_table_column>& columns, std::u8string_view key, float delta);
    // 열 하나를 숨기거나 다시 보인다. 모르는 키는 무시한다.
    void toggle_table_column(std::vector<saved_table_column>& columns, std::u8string_view key);
    // 열 폭을 모두 기본으로 돌린다(숨김은 그대로).
    void reset_table_column_widths(std::vector<saved_table_column>& columns);
    // 표가 가로로 흐를 수 있는 최대 양이다(논리 픽셀). width는 build_artifact_table에 주는 패널 폭이다.
    [[nodiscard]] float table_scroll_limit(const app_state& state, float width);
    // 표(머리글 + 행 minimum_visible_rows개)가 차지하는 최소 높이다(논리 픽셀). 머리 줄(table_head_height)은 들지 않는다.
    //  - 열이 패널보다 넓어 표가 가로로 흐르면(table_scroll_limit > 0) luil 표가 본문 아래에 가로 막대를 세워 본문이 그만큼
    //    낮아진다. 그 몫을 더한다. width는 build_artifact_table에 주는 패널 폭이다.
    [[nodiscard]] float artifact_table_minimum_height(const app_state& state, float width);

    // 머리 줄 개수 배지의 글이다. 거르지 않으면 후보 수("12"), 검색·분류 강조로 거르면 "보이는 후보 / 전체 후보"("4 / 12")다.
    [[nodiscard]] std::u8string artifact_count_text(const app_state& state);

    // 머리 줄이다. 스캔 중이면 개수 자리에 "—"를 두고 찾기 칸을 세우지 않는다. panel_width(논리 px)가 있으면 작업 영역 칩
    // 이름을 남는 폭에 맞춰 줄인다(0이면 글자 수 상한만 쓴다).
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_artifact_head(const app_state& state, float panel_width = 0.0f);

    // 보일 행이 없을 때 표 자리에 두는 안내다. 검색·분류 강조로 비었으면 "맞는 항목이 없습니다" + "거르기 풀기",
    // 후보가 아예 없으면 "산출물 후보가 없습니다" + "산출물 조건 추가…"다(design.md 결과 없음).
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_artifact_empty(const app_state& state);

    // 표다. width는 패널 폭(논리 픽셀)이고 이름 열이 남는 폭을 가진다. 보일 행이 없으면 build_artifact_empty다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_artifact_table(const app_state& state, float width);

    // 표 행(row)을 배치가 끝난 본문(body)의 목록 창 안에 온전히 들이는 흘림이다(논리 픽셀, 가까운 끝에 붙인다).
    //  - 키·보조 기술로 연 표 메뉴는 그 행을 고르며 상세 카드가 바뀌어 목록 창 높이가 달라진다. driver가 고른 뒤의 첫 배치에서
    //    이것으로 흘림을 다시 잰다(`node_menu_state::reveal_pending`).
    //  - 이미 온전히 보이거나, 행·목록이 없거나, 목록 창 높이가 0이면 비어 있다. 행의 자리는 지어진 행 상자가 아니라
    //    순번 × 행 높이다 — 창 밖의 행은 지어지지 않았을 수 있다.
    [[nodiscard]] std::optional<float> table_row_reveal_scroll(const app_state& state, const luil::ui_element& body, float scale, std::u8string_view row);

    // 머리 줄 분류 거르기 단추의 메뉴다(분류 강조 하위 메뉴와 같은 항목 + 보호 행 숨기기). 단추 아래에 뜬다.
    [[nodiscard]] std::optional<luil::ui_popup> build_filter_menu(const app_state& state, const luil::ui_tree& tree, float scale);
    // 표 머리글 우클릭 메뉴다(열 보이기 · 열 폭 처음으로).
    [[nodiscard]] std::optional<luil::ui_popup> build_column_menu(const app_state& state, float scale);
}
