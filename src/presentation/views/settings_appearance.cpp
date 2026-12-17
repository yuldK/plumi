#include "presentation/views/settings_appearance.h"

#include "domain/text_catalog.h"
#include "presentation/app_state.h"
#include "presentation/intents.h"
#include "presentation/views/view_parts.h"

#include "luil/theme/ui_theme.h"
#include "luil/ui/theme_picker_element.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace wsc {
    namespace {
        constexpr float title_height { 22.0f };
        constexpr float hint_height { 18.0f };
        constexpr float picker_gap { 6.0f };
        constexpr float section_gap { 16.0f };

        [[nodiscard]] theme_choice theme_from_picker(const luil::theme_preference value) noexcept
        {
            switch (value)
            {
            case luil::theme_preference::light:
                return theme_choice::light;
            case luil::theme_preference::dark:
                return theme_choice::dark;
            case luil::theme_preference::system:
            default:
                return theme_choice::system;
            }
        }
    }

    std::pair<std::unique_ptr<luil::ui_element>, float> make_settings_appearance(const app_state& state, const float width)
    {
        const luil::accent_definition accent { luil::accent_for(state.settings.accent_id) };

        luil::theme_picker_config theme {};
        theme.owner = u8"settings-theme";
        theme.name = tr(u8"settings.theme");
        theme.labels = { tr(u8"settings.light"), tr(u8"settings.system"), tr(u8"settings.dark") };
        theme.selected = to_theme_preference(effective_theme(state));
        theme.accent_id = accent.id;
        theme.card_width = std::clamp(std::floor((width - 2.0f * theme.gap) / 3.0f), 112.0f, 184.0f);
        theme.preview_height = std::round(theme.card_width * 0.55f);
        theme.select = [](const luil::theme_preference value)
        {
            return luil::make_app_action(settings_theme_intent { theme_from_picker(value) });
        };

        luil::accent_picker_config colors {};
        colors.owner = u8"settings-accent";
        colors.name = tr(u8"settings.accent");
        colors.selected = accent.id;
        colors.select = [](const std::u8string& value)
        {
            return luil::make_app_action(settings_accent_intent { value });
        };

        const float theme_height { luil::theme_picker_element::height_for(theme, width) };
        const float colors_height { luil::accent_picker_element::height_for(colors, width) };
        auto column { make_column(u8"settings-appearance", 0.0f) };
        column->add(make_label(u8"settings-theme-title", theme.name, 13.0f, luil::label_color_role::primary, luil::font_weight::semibold), title_height);
        column->add_gap(picker_gap);
        column->add(std::make_unique<luil::theme_picker_element>(std::move(theme)), theme_height);
        column->add(make_label(u8"settings-theme-hint", tr(u8"settings.theme_hint"), 12.0f, luil::label_color_role::dim), hint_height);
        column->add_gap(section_gap);

        auto heading { make_row(u8"settings-accent-heading", 8.0f) };
        heading->add_flexible(make_label(u8"settings-accent-title", colors.name, 13.0f, luil::label_color_role::primary, luil::font_weight::semibold));
        heading->add_fit(make_label(u8"settings-accent-value", std::u8string { luil::accent_label(accent) }, 12.0f, luil::label_color_role::dim));
        column->add(std::move(heading), title_height);
        column->add_gap(picker_gap);
        column->add(std::make_unique<luil::accent_picker_element>(std::move(colors)), colors_height);
        column->add_gap(picker_gap);
        column->add(make_label(u8"settings-accent-hint", tr(u8"settings.accent_hint"), 12.0f, luil::label_color_role::dim), hint_height);

        const float height { theme_height + colors_height + 2.0f * (title_height + hint_height) + 3.0f * picker_gap + section_gap };
        return { std::move(column), height };
    }
}
