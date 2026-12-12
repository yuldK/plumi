#include "presentation/views/scanning_view.h"

#include "domain/size_format.h"
#include "presentation/intents.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/spinner_element.h"

#include <string>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 진행 카드의 치수다(논리 픽셀, Scanning 시안).
        constexpr float card_width { 460.0f };
        constexpr float card_padding { 24.0f };
        constexpr float heading_height { 20.0f };
        constexpr float counts_height { 26.0f };
        constexpr float caption_height { 16.0f };
        constexpr float footer_height { 36.0f };

        [[nodiscard]] std::u8string elapsed_text(const std::uint64_t seconds)
        {
            if (seconds < 60)
                return format_count(seconds) + u8"초";
            return format_count(seconds / 60) + u8"분 " + format_count(seconds % 60) + u8"초";
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> stat_column(std::u8string owner, std::u8string label, std::u8string value)
        {
            auto column { make_column(owner, 0.0f) };
            column->add(make_label(owner + u8"-label", std::move(label), 11.0f, luil::label_color_role::dim), 16.0f);
            column->add(make_label(owner + u8"-value", std::move(value), 12.0f, luil::label_color_role::primary, luil::font_weight::semibold), 18.0f);
            return column;
        }

        [[nodiscard]] float card_height() noexcept
        {
            return card_padding * 2.0f + heading_height + 10.0f + counts_height + 12.0f + caption_height + 6.0f + mono_box::height_for(1) + 14.0f + footer_height;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_card(const app_state& state)
        {
            const scan_view_progress& progress { state.progress };
            auto column { make_column(u8"scan-card-column", 0.0f, luil::edge_insets::all(card_padding)) };

            auto heading { make_row(u8"scan-heading", 8.0f) };
            heading->add(std::make_unique<luil::spinner_element>(luil::ui_element_id { kind_mark, u8"scan-spinner" }, luil::spinner_config { .name = u8"스캔하는 중", .size = 14.0f })
                , { .length = 16.0f, .cross_length = 16.0f }
            );
            heading->add_flexible(make_label(u8"scan-heading-text", u8"스캔하는 중…", 13.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            column->add(std::move(heading), heading_height);
            column->add_gap(10.0f);

            const std::u8string counts {
                u8"파일 " + format_count(progress.files) + u8"개 · 폴더 " + format_count(progress.directories) + u8"개 · " + format_bytes(progress.bytes)
            };
            column->add(make_label(u8"scan-counts", counts, 17.0f, luil::label_color_role::primary, luil::font_weight::bold), counts_height);
            column->add_gap(12.0f);
            column->add(make_label(u8"scan-path-caption", u8"현재 경로", 11.0f, luil::label_color_role::dim), caption_height);
            column->add_gap(6.0f);
            std::vector<mono_line> path { { .text = progress.current_path.empty() ? state.workspace_path : progress.current_path } };
            column->add(std::make_unique<mono_box>(u8"scan-path", std::move(path), luil::text_elide::middle), mono_box::height_for(1));
            column->add_gap(14.0f);

            auto footer { make_row(u8"scan-footer", 24.0f) };
            footer->add_fit(stat_column(u8"scan-elapsed", u8"경과", elapsed_text(progress.elapsed_seconds)));
            footer->add_fit(stat_column(u8"scan-threads", u8"스레드", format_count(progress.threads) + u8"개"));
            footer->add_flexible_gap();
            footer->add_fit(make_text_button(u8"scan-cancel", u8"취소", luil::text_button_visual::normal, luil::codicons::icon_primitive_square
                , luil::make_message_action(cancel_scan_intent {})
            ));
            column->add(std::move(footer), footer_height);

            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
            config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            config.corner_radius = 6.0f;
            auto card { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"scan-card" }, std::move(config)) };
            card->set_content(std::move(column));
            return card;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_note()
        {
            luil::stack_config config {};
            config.direction = luil::stack_direction::row;
            config.spacing = 6.0f;
            config.main_alignment = luil::stack_main_alignment::center;
            config.cross_alignment = luil::stack_alignment::center;
            auto row { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"scan-note" }, config) };
            row->add(std::make_unique<glyph_mark>(u8"scan-note-glyph", luil::codicons::icon_info, 12.0f, theme_color {}), { .length = 14.0f, .cross_length = 14.0f });
            row->add_fit(make_label(u8"scan-note-text", u8"정션과 심볼릭 링크는 따라가지 않습니다 · 클라우드 전용 파일은 내려받지 않습니다", 11.0f, luil::label_color_role::dim));
            return row;
        }
    }

    std::unique_ptr<luil::ui_element> build_scanning_area(const app_state& state)
    {
        luil::stack_config config {};
        config.direction = luil::stack_direction::column;
        config.main_alignment = luil::stack_main_alignment::center;
        config.cross_alignment = luil::stack_alignment::center;
        auto area { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"scan-area" }, config) };
        area->add(make_card(state), { .length = card_height(), .cross_length = card_width });
        area->add_gap(12.0f);
        area->add(make_note(), { .length = 18.0f, .cross_length = card_width + 80.0f });
        return area;
    }

    std::unique_ptr<luil::ui_element> build_scanning_panel_body()
    {
        luil::stack_config config {};
        config.direction = luil::stack_direction::column;
        config.spacing = 10.0f;
        config.main_alignment = luil::stack_main_alignment::center;
        config.cross_alignment = luil::stack_alignment::center;
        auto body { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"scan-panel-empty" }, config) };
        body->add(std::make_unique<glyph_mark>(u8"scan-panel-glyph", luil::codicons::icon_package, 20.0f, theme_color {}), { .length = 22.0f, .cross_length = 22.0f });
        body->add_fit(make_label(u8"scan-panel-text", u8"스캔이 끝나면 산출물 후보가 여기에 보입니다", 12.0f, luil::label_color_role::primary));
        return body;
    }
}
