#pragma once

// caption 아래 메뉴 막대 줄이다: [파일 편집 보기 규칙 도움말] ··· "N분 전 스캔" [다시 스캔] [규칙·예외 관리] [오른쪽 패널] [설정].
// 막대의 메뉴 popup·하위 메뉴 popup과 명령 찾기(팔레트) popup도 여기서 짓는다. 항목·켜짐·체크는 모두 명령 표
// (`presentation/commands.h`)의 것이고, 고르면 `run_command_intent`를 낸다.

#include "presentation/app_state.h"

#include "luil/app/app_host.h"
#include "luil/ui/menu_bar_element.h"
#include "luil/ui/ui_element.h"

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    // 줄의 높이다(docs/design.md "틀의 치수"). luil 막대 높이와 같다.
    inline constexpr float menu_bar_row_height { 28.0f };
    inline constexpr std::u8string_view menu_bar_popup_id { u8"menu-bar" };
    inline constexpr std::u8string_view palette_popup_id { u8"palette" };

    struct menu_bar_row
    {
        std::unique_ptr<luil::ui_element> element {};
        // 줄 안의 막대다. 메뉴 popup이 이 막대 항목 아래에 선다(줄을 배치한 뒤에 쓴다).
        const luil::menu_bar_element* bar { nullptr };
    };

    // scan_age는 오른쪽 끝의 "N분 전 스캔" 글이다. 비면 그리지 않는다.
    [[nodiscard]] menu_bar_row build_menu_bar_row(const app_state& state, std::u8string scan_age);

    // "방금 스캔", "N분 전 스캔", "N시간 전 스캔"이다. 스캔한 적이 없거나 메인 화면이 아니면 빈 글이다.
    [[nodiscard]] std::u8string scan_age_text(const app_state& state, std::chrono::system_clock::time_point now);

    // 열린 막대 메뉴와 하위 메뉴의 popup이다. limit은 주 창 client 사각형(물리 픽셀)이다.
    [[nodiscard]] std::vector<luil::ui_popup> build_menu_bar_popups(const app_state& state, const luil::menu_bar_element& bar, float scale, luil::rect_f limit);

    // 명령 찾기 popup이다. 창 위쪽 가운데, top(논리 픽셀) 아래에 선다. 닫혀 있으면 nullopt다.
    [[nodiscard]] std::optional<luil::ui_popup> build_command_palette(const app_state& state, float window_width, float top, float scale);
}
