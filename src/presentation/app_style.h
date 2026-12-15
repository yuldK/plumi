#pragma once

// 앱이 직접 그리는 옅은 테의 색이다. 입력 칸 테두리는 luil 내장 스타일(assets/style.json)을 그대로 쓴다.
//  - luil 7695e7d의 내장 라이트 `input_border`는 #1f1f1f80(흰 표면 위 3.23:1)이다. 예전 판의 #1f1f1f59(2.14:1)일 때는 앱이 `ui_frame::style`로
//    알파만 올려 덮었는데, luil이 12.6을 받아 내장값이 같아져 덮기를 걷었다.
//  - 입력 칸이 아닌 앱 그리기의 테(크기 지도 작업 영역 칸, 끌어 놓기 칸 점선, 사이드바 막대 바탕)는 시안대로 옅은 #1f1f1f59다
//    (design.md 색). 입력 칸과 같은 슬롯을 읽으면 그만큼 짙어져 누를 수 있는 칸처럼 보인다.
//  - 다크·고대비는 팔레트의 `input_border` 그대로다. 고대비는 스타일을 쓰지 않고 시스템 색으로 합성된다(`color_palette_for`).

#include "luil/theme/ui_theme.h"

namespace wsc {
    // 라이트 테마에서 입력 칸이 아닌 테의 색이다(ARGB, #1f1f1f59). 시안의 값이라 luil 내장값이 바뀌어도 따라가지 않는다.
    inline constexpr luil::ui_color light_quiet_border { 0x591f1f1fU };

    // 입력 칸이 아닌 앱 그리기의 옅은 테 색이다. 라이트는 `light_quiet_border`, 그 밖은 팔레트의 `input_border`다.
    [[nodiscard]] luil::ui_color quiet_border(const luil::ui_color_palette& palette, luil::color_theme theme) noexcept;
}
