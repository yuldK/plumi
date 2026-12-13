#pragma once

// 화면 분류(확실·후보·검토·의존성·보호·기타)의 색이다 (docs/design.md "범주 색").
//
// 다크·라이트에서 알파가 다르므로 팔레트만으로는 정할 수 없다. 그래서 팔레트와 테마를 함께 받는 선택자이고,
// 직접 그리는 요소(범례 칩, 표의 크기 막대·등급 글자, 다음 단계의 트리맵 칸)가 `draw_context`의 둘을 넘겨 부른다.
// 색을 값으로 캡처해 두지 않는다 — 테마를 바꾸면 그 자리만 옛 색으로 남는다.
// 고대비에서는 팔레트가 OS 시스템 색으로 접히므로 고정 색을 쓰지 않고 팔레트 역할로 물러선다.

#include "domain/artifact_model.h"

#include "luil/theme/ui_theme.h"

namespace wsc {
    struct category_paint
    {
        luil::ui_color fill { 0 };
        luil::ui_color border { 0 };
        // 검토(M·A)의 사선 무늬 둘째 색이다. 0이면 무늬가 없다.
        luil::ui_color stripe { 0 };
        // 테를 점선으로 긋는다(보호).
        bool dashed_border { false };
    };

    // 칸 채움과 테다. inner는 산출물 안쪽 자식 칸(한 단 옅게)이다 — 확실·후보·의존성에 따로 값이 있다(design.md 안쪽 자식 표).
    [[nodiscard]] category_paint category_colors(display_class value, luil::color_theme theme, const luil::ui_color_palette& palette, bool inner = false);

    // 범례 칩·표의 크기 막대처럼 작은 표시에 쓰는 진한 색이다(칸의 테 색).
    [[nodiscard]] luil::ui_color category_accent(display_class value, luil::color_theme theme, const luil::ui_color_palette& palette);

    // 표의 등급 글자 색이다. C는 다크에서 옅은 분홍, H·R2는 경고색, M은 보조, P는 비활성 글자다.
    [[nodiscard]] luil::ui_color grade_color(confidence value, luil::color_theme theme, const luil::ui_color_palette& palette);

    // 표의 비용 글자 색이다. R2는 경고색, 나머지는 보조 글자다.
    [[nodiscard]] luil::ui_color cost_color(regen_cost value, const luil::ui_color_palette& palette);

    // 확실(C) 배지의 바탕과 글자다. 다크는 `#e06c7533` 바탕 + `#f1a7ad` 글자다.
    [[nodiscard]] luil::ui_color certain_badge_background(luil::color_theme theme, const luil::ui_color_palette& palette);
    [[nodiscard]] luil::ui_color certain_badge_foreground(luil::color_theme theme, const luil::ui_color_palette& palette);
}
