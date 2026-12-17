#include "presentation/views/cleanup_locations_dialog.h"

#include "domain/cleanup_location.h"
#include "domain/text_catalog.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/commands.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/modal_host_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/virtual_list_element.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        constexpr float dialog_width { 640.0f };
        constexpr float margin { 16.0f };
        constexpr float intro_height { 42.0f };
        constexpr float footer_height { 68.0f };
        constexpr float list_gap { 6.0f };
        constexpr std::size_t visible_rows { 7 };

        struct location_row
        {
            cleanup_location location {};
            std::u8string path {};
            std::u8string name {};
        };

        [[nodiscard]] theme_color secondary_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; };
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_location_row(const location_row& row)
        {
            auto line { make_row(u8"location-row:" + row.path, 12.0f, luil::edge_insets::symmetric(12.0f, 0.0f)) };
            const char32_t icon { is_browser_cache(row.location.kind) ? luil::codicons::icon_browser : luil::codicons::icon_folder };
            line->add(std::make_unique<glyph_mark>(u8"location-icon:" + row.path, icon, 20.0f, secondary_color()), { .length = 22.0f, .cross_length = 22.0f });

            auto text { make_column(u8"location-text:" + row.path, 0.0f) };
            text->add_flexible_gap();
            auto name { make_label(u8"location-name:" + row.path, row.name, 13.0f, luil::label_color_role::primary, luil::font_weight::semibold) };
            name->set_tooltip_passthrough(true);
            text->add(std::move(name), 21.0f);
            text->add(std::make_unique<mono_text>(u8"location-path:" + row.path, row.path, 11.0f, secondary_color(), luil::text_elide::middle), 17.0f);
            text->add_flexible_gap();
            line->add_flexible(std::move(text));

            // 행 전체가 한 번에 눌리는 동작이다. 오른쪽 글과 돋보기도 같은 행으로 누름을 넘긴다.
            auto scan { make_row(u8"location-action:" + row.path, 5.0f) };
            scan->add(std::make_unique<glyph_mark>(u8"location-search:" + row.path, luil::codicons::icon_search, 15.0f
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.accent; }
                ), { .length = 16.0f, .cross_length = 16.0f }
            );
            auto label { make_label(u8"location-scan:" + row.path, tr(u8"locations.scan"), 12.0f, luil::label_color_role::primary) };
            label->set_tooltip_passthrough(true);
            scan->add_fit(std::move(label));
            line->add_fit(std::move(scan));
            return line;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_location_list(const app_state& state)
        {
            luil::virtual_list_config list {};
            list.owner = std::u8string { cleanup_locations_list_owner };
            list.row_height = cleanup_location_row_height;
            list.scroll_offset = state.cleanup_locations_scroll;
            std::vector<location_row> entries {};
            entries.reserve(state.cleanup_locations.size());
            for (const cleanup_location& location : state.cleanup_locations)
            {
                location_row row { location, to_utf8(location.path), cleanup_location_label(location) };
                const std::u8string description { tr(u8"locations.scan_path", { { u8"name", row.name }, { u8"path", row.path } }) };
                list.items.push_back({ .key = row.path, .label = description, .tooltip = description });
                entries.push_back(std::move(row));
            }
            list.cursor = state.cleanup_locations_cursor.empty() ? entries.front().path : state.cleanup_locations_cursor;
            const auto rows { std::make_shared<const std::vector<location_row>>(std::move(entries)) };
            list.build_row = [rows](const luil::virtual_list_item&, const std::size_t index, bool)
            {
                return make_location_row((*rows)[index]);
            };
            // 방향키와 글자 탐색은 커서만 옮긴다. 클릭과 Enter·Space가 같은 위치를 스캔한다.
            list.move = [](const std::u8string& key) { return luil::make_app_action(cleanup_locations_move_intent { key }); };
            list.select = [rows](const std::u8string& key)
            {
                const auto found { std::ranges::find(*rows, key, &location_row::path) };
                if (found == rows->end())
                    return luil::input_action {};
                return luil::make_app_action(open_cleanup_location_intent { found->location });
            };
            list.activate = list.select;
            list.scroll = [](const float delta) { return luil::make_app_action(cleanup_locations_scroll_intent { delta, false }); };
            list.scroll_to = [](const float offset) { return luil::make_app_action(cleanup_locations_scroll_intent { offset, true }); };
            auto element { std::make_unique<luil::virtual_list_element>(std::move(list)) };
            element->set_access_name(tr(u8"locations.list"));
            return element;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_hint(const std::u8string& owner, const char32_t icon, const std::u8string& text)
        {
            auto line { make_row(owner, 7.0f) };
            line->add(std::make_unique<glyph_mark>(owner + u8"-icon", icon, 14.0f, secondary_color()), { .length = 16.0f, .cross_length = 16.0f });
            line->add_flexible(make_label(owner + u8"-text", text, 11.0f, luil::label_color_role::dim));
            return line;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_footer()
        {
            auto footer { make_row(u8"cleanup-locations-footer", 12.0f, luil::edge_insets::symmetric(margin, 0.0f)) };
            auto hints { make_column(u8"cleanup-locations-hints", 0.0f) };
            hints->add_flexible_gap();
            hints->add(make_hint(u8"cleanup-locations-temporary", luil::codicons::icon_clock, tr(u8"locations.temporary")), 21.0f);
            hints->add(make_hint(u8"cleanup-locations-browser", luil::codicons::icon_browser, tr(u8"locations.browser")), 21.0f);
            hints->add_flexible_gap();
            footer->add_flexible(std::move(hints));
            auto close { make_text_button(u8"cleanup-locations-close", tr(u8"help.close"), luil::text_button_visual::normal, 0, luil::make_message_action(close_cleanup_locations_intent {})) };
            close->set_tooltip(tr(u8"help.close_hint"));
            footer->add_fit(std::move(close));
            luil::panel_config panel {};
            panel.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            panel.border_sides = { .top = true, .right = false, .bottom = false, .left = false };
            auto result { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"cleanup-locations-footer-panel" }, std::move(panel)) };
            result->set_content(std::move(footer));
            return result;
        }
    }

    std::unique_ptr<luil::ui_element> build_cleanup_locations_dialog(const app_state& state, const float width, const float height)
    {
        const bool empty { state.cleanup_locations.empty() };
        luil::modal_host_config config {};
        config.owner = std::u8string { cleanup_locations_dialog_owner };
        config.name = tr(u8"locations.title");
        config.outside = luil::make_message_action(close_cleanup_locations_intent {});
        config.dismiss = luil::make_message_action(close_cleanup_locations_intent {});
        config.focus_entry = empty
            ? luil::ui_element_id { kind_button, u8"cleanup-locations-close" }
            : luil::ui_element_id { luil::ui_element_kind::virtual_list, std::u8string { cleanup_locations_list_owner } };
        config.focus_return = dialog_focus_return(state, { kind_button, u8"welcome-cleanup-locations" });
        luil::panel_config surface {};
        surface.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
        surface.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        surface.corner_radius = 8.0f;
        surface.shadow = 0.4f;
        config.surface = std::move(surface);

        luil::dialog_caption_config caption {};
        caption.owner = u8"cleanup-locations-caption";
        caption.title = config.name;
        caption.title_font_size = 13.0f;
        set_caption_glyph(caption, luil::codicons::icon_sparkle);
        caption.close = luil::make_message_action(close_cleanup_locations_intent {});
        caption.close_tooltip = tr(u8"help.close");
        const float caption_height { luil::dialog_caption_element::height_for(caption) };
        const float rows { static_cast<float>(std::min(visible_rows, state.cleanup_locations.size())) };
        const float wanted { caption_height + intro_height + rows * cleanup_location_row_height + list_gap + footer_height };
        config.edge_margin = margin;
        config.content_width = std::min(dialog_width, std::max(0.0f, width - margin * 2.0f));
        config.content_height = std::min(wanted, std::max(0.0f, height - margin * 2.0f));

        auto content { make_column(u8"cleanup-locations-content", 0.0f) };
        content->add(std::make_unique<luil::dialog_caption_element>(std::move(caption)), caption_height);
        auto intro { make_row(u8"cleanup-locations-intro", 0.0f, luil::edge_insets::symmetric(margin, 0.0f)) };
        intro->add_flexible(make_label(u8"cleanup-locations-description", empty ? tr(u8"locations.empty") : tr(u8"locations.intro"), 12.0f, luil::label_color_role::primary));
        content->add(std::move(intro), intro_height);
        if (empty == false)
        {
            auto body { make_column(u8"cleanup-locations-body", 0.0f, luil::edge_insets::symmetric(4.0f, 0.0f)) };
            body->add_flexible(make_location_list(state));
            content->add_flexible(std::move(body));
        }
        content->add_gap(list_gap);
        content->add(make_footer(), footer_height);
        content->set_key_handler([](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
        {
            if (event.key != luil::key_code::escape && luil::match_command(command_table(), event, luil::command_scope::window).has_value())
                return std::vector<luil::input_action> {};
            return std::nullopt;
        });
        auto host { std::make_unique<luil::modal_host_element>(std::move(config)) };
        host->set_content(std::move(content));
        return host;
    }
}
