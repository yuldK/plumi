#include "test_support.h"

#include "domain/text_catalog.h"
#include "presentation/app_state.h"
#include "presentation/views/settings_appearance.h"

#include "luil/ui/ui_tree.h"

#include <utility>

namespace wsc {
    WSC_TEST("locale: appearance cards and swatches follow the active language, theme override and accent")
    {
        app_state state {};
        state.settings.theme = theme_choice::dark;
        state.theme_override = theme_choice::light;
        state.settings.accent_id = u8"indigo";
        const bool english { active_ui_language() == ui_language::english };

        for (const float width : { 584.0f, 270.0f })
        {
            for (const float scale : { 1.0f, 1.25f, 2.0f })
            {
                auto [content, height] { make_settings_appearance(state, width) };
                const luil::rect_f slot { 0.0f, 0.0f, width * scale, height * scale };
                const luil::ui_tree tree { luil::make_arranged_tree(std::move(content), slot, scale) };
                const auto* const themes { tree.find({ luil::ui_element_kind::choice_group, u8"settings-theme" }) };
                const auto* const colors { tree.find({ luil::ui_element_kind::choice_group, u8"settings-accent" }) };
                const auto* const light { tree.find({ luil::ui_element_kind::choice, u8"settings-theme/light" }) };
                const auto* const dark { tree.find({ luil::ui_element_kind::choice, u8"settings-theme/dark" }) };
                const auto* const indigo { tree.find({ luil::ui_element_kind::choice, u8"settings-accent/indigo" }) };
                const bool found { themes && colors && light && dark && indigo };
                WSC_CHECK(found);
                if (found == false)
                    continue;

                WSC_CHECK_EQ(light->id(), themes->focus_entry());
                WSC_CHECK_EQ(indigo->id(), colors->focus_entry());
                WSC_CHECK_EQ(true, light->accessibility().selected);
                WSC_CHECK_EQ(false, dark->accessibility().selected);
                WSC_CHECK_EQ(true, indigo->accessibility().selected);
                WSC_CHECK_EQ(tr(u8"settings.light"), light->accessibility().name);
                WSC_CHECK_EQ(tr(u8"settings.accent"), colors->accessibility().name);
                WSC_CHECK_EQ(english ? u8"Indigo" : u8"인디고", indigo->tooltip());
                WSC_CHECK_EQ(indigo->tooltip(), indigo->accessibility().name);

                WSC_CHECK_EQ(width == 584.0f, light->bounds().y == dark->bounds().y);
                WSC_CHECK(themes->bounds().y + themes->bounds().height < colors->bounds().y);
                WSC_CHECK(colors->bounds().y + colors->bounds().height < slot.height);
                for (const auto* const group : { themes, colors })
                {
                    const auto& box { group->bounds() };
                    for (const auto& choice : group->children())
                    {
                        const auto& item { choice->bounds() };
                        WSC_CHECK(item.width > 0.0f && item.height > 0.0f);
                        WSC_CHECK(item.x >= box.x && item.x + item.width <= box.x + box.width + 0.01f);
                        WSC_CHECK(item.y >= box.y && item.y + item.height <= box.y + box.height + 0.01f);
                    }
                }
            }
        }
    }
}
