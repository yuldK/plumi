#pragma once

#include "luil/ui/ui_element.h"

#include <memory>
#include <utility>

namespace wsc {
    struct app_state;

    // 좁은 창에서는 테마 카드와 색상 견본이 여러 줄로 배치되므로 실제로 필요한 높이도 함께 돌려준다.
    [[nodiscard]] std::pair<std::unique_ptr<luil::ui_element>, float> make_settings_appearance(const app_state& state, float width);
}
