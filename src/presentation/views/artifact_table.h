#pragma once

// 오른쪽 패널 아래의 산출물 표다(docs/design.md 표, spec 4.4): 머리 줄("산출물 후보 6개 · 1.7 GB")과
// luil `table_element`(체크 · 이름 · 크기(+막대) · 등급 · 비용). 보호(P) 행은 자물쇠를 보이고 흐리게 그리며 체크할 수 없다.
// 행을 누르면 고르고(select_node_intent), 체크는 toggle_check_intent를 낸다. Space·Enter도 체크를 뒤집는다.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>

namespace wsc {
    inline constexpr float table_head_height { 32.0f };

    // 머리 줄이다. 스캔 중이면 개수 자리에 "—"를 둔다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_artifact_head(const app_state& state);

    // 표다. width는 패널 폭(논리 픽셀)이고 이름 열이 남는 폭을 가진다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_artifact_table(const app_state& state, float width);
}
