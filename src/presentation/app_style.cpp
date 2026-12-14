#include "presentation/app_style.h"

#include <utility>

namespace wsc {
    const std::shared_ptr<const luil::ui_style>& app_ui_style()
    {
        static const std::shared_ptr<const luil::ui_style> style {
            []
            {
                auto made { std::make_shared<luil::ui_style>(luil::default_ui_style()) };
                const luil::ui_color border { made->light.input_border };
                made->light.input_border = (border & 0x00ffffffU) | (static_cast<luil::ui_color>(light_input_border_alpha) << 24U);
                return std::shared_ptr<const luil::ui_style> { std::move(made) };
            }()
        };
        return style;
    }

    luil::ui_color quiet_border(const luil::ui_color_palette& palette, const luil::color_theme theme) noexcept
    {
        if (theme == luil::color_theme::light)
            return luil::default_ui_style().light.input_border;
        return palette.input_border;
    }
}
