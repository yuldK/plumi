#pragma once

#include "luil/ui/image_element.h"

#include <memory>
#include <string>

namespace wsc {
    [[nodiscard]] const luil::ui_image& app_icon();

    // 곁의 앱 이름이 이미 읽히므로 그림은 장식으로만 둔다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_app_icon(std::u8string owner);
}
