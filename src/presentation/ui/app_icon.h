#pragma once

#include "luil/ui/image_element.h"

#include <memory>
#include <string>

namespace wsc {
    inline constexpr char8_t app_name[] { u8"Plumi" };

    [[nodiscard]] const luil::ui_image& app_icon();

    // 곁의 앱 이름이 이미 읽히므로 그림은 장식으로만 둔다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_app_icon(std::u8string owner);

    // 고대비에서는 제목 표시줄과 본문의 밝기가 다를 수 있다.
    enum class title_surface
    {
        caption,
        window,
        dialog,
    };

    [[nodiscard]] float app_title_width(float height);
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_app_title(std::u8string owner, title_surface surface);
}
