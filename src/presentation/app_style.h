#pragma once

// 앱 스타일(`ui_frame::style`)이다. luil 내장 스타일(assets/style.json)을 그대로 쓰되, 라이트 테마의 입력 칸 테두리만 짙게 한다.
//  - 까닭: 내장 라이트 `input_border`(#1f1f1f, 알파 0x59)는 흰 표면 위에서 약 2.1:1이라, 찾기 칸·규칙 칸의 테두리가 WCAG 1.4.11
//    (컨트롤 경계 3:1)에 못 미친다. 앱이 고칠 수 있는 길은 스타일의 중립 색 하나뿐이다(luil 요청 12.6).
//    luil이 12.6을 받아 내장값을 3:1 넘게 올리면 이 덮어쓰기와 `quiet_border`를 걷고 내장 스타일로 돌아간다.
//  - 다크·고대비는 바꾸지 않는다. 고대비는 스타일을 쓰지 않고 시스템 색으로 합성된다(`color_palette_for`).
//  - luil에서 `input_border`를 읽는 것은 입력 칸(글 칸·여러 줄 칸·드롭다운·날짜·색 고르기)뿐이다. 앱이 직접 그리는 입력 칸 아닌 테
//    (크기 지도 작업 영역 칸, 끌어 놓기 칸 점선, 사이드바 막대 바탕)는 `quiet_border`로 옛 색을 그대로 쓴다.

#include "luil/theme/ui_style.h"
#include "luil/theme/ui_theme.h"

#include <cstdint>
#include <memory>

namespace wsc {
    // 라이트 테마 입력 칸 테두리의 알파다(색은 내장 #1f1f1f 그대로). 흰 표면 3.25:1, 창 바탕(#f8f8f8) 3.2:1이다.
    //  - 꺼진 체크 상자 고리(`control_border`, 0x8c)보다는 옅다 — luil의 약속(ui_theme.h: 표시의 윤곽이 칸 테두리보다 진하다)을 지킨다.
    inline constexpr std::uint8_t light_input_border_alpha { 0x80 };

    // 앱이 frame마다 싣는 스타일이다. 한 번 지어 같은 포인터를 돌려준다.
    [[nodiscard]] const std::shared_ptr<const luil::ui_style>& app_ui_style();

    // 입력 칸이 아닌 앱 그리기의 옅은 테 색이다. 라이트는 luil 내장 `input_border`, 그 밖은 팔레트 값이다.
    [[nodiscard]] luil::ui_color quiet_border(const luil::ui_color_palette& palette, luil::color_theme theme) noexcept;
}
