#pragma once

// S0 시작 화면이다(docs/design.md, Welcome 시안): 가운데 카드와 그 아래 판정 방식 안내.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>

namespace wsc {
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_welcome_view(const app_state& state);
}
