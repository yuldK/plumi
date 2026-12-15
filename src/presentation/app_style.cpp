#include "presentation/app_style.h"

namespace wsc {
    luil::ui_color quiet_border(const luil::ui_color_palette& palette, const luil::color_theme theme) noexcept
    {
        if (theme == luil::color_theme::light)
            return light_quiet_border;
        return palette.input_border;
    }
}
