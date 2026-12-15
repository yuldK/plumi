#pragma once

// 트리맵 칸·표 행의 우클릭 메뉴다: 탐색기에서 보기, 경로 복사, 여기로 확대, 체크, 예외로 지정…, 산출물로 지정…,
// 같은 이름 모두 산출물로…, (꺼 둔) AI 판정 요청. 항목은 명령 표(`node_menu_items`)의 것이고 고르면 `run_command_intent`다.

#include "presentation/app_state.h"

#include "luil/app/menu_popup.h"
#include "luil/ui/ui_tree.h"

#include <optional>

namespace wsc {
    // 메뉴가 열려 있지 않거나 노드가 사라졌으면 비어 있다.
    //  - tree는 이 frame의 배치가 끝난 주 tree다. 표 행에 붙은 메뉴(`node_menu_state::anchor_row`)는 그 행 자리에 선다.
    [[nodiscard]] std::optional<luil::ui_popup> build_node_menu(const app_state& state, const luil::ui_tree& tree, float scale);
}
