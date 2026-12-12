#pragma once

// 트리맵 칸·표 행의 우클릭 메뉴다: 탐색기에서 보기, 경로 복사, 여기로 확대, 고르기/빼기, (꺼 둔) AI에게 판정 요청.
// 탐색기·복사는 메뉴가 UI 명령으로 곧바로 낸다(logic을 거치지 않는다). 확대·고르기는 `node_menu_select_intent`로 온다.

#include "presentation/app_state.h"

#include "luil/app/menu_popup.h"

#include <optional>

namespace wsc {
    inline constexpr std::u8string_view menu_item_zoom { u8"zoom" };
    inline constexpr std::u8string_view menu_item_check { u8"check" };

    // 메뉴가 열려 있지 않거나 노드가 사라졌으면 비어 있다.
    [[nodiscard]] std::optional<luil::ui_popup> build_node_menu(const app_state& state, float scale);
}
