#include "presentation/views/scanning_view.h"

#include "domain/size_format.h"
#include "domain/text_catalog.h"
#include "presentation/intents.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/spinner_element.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace wsc {
    std::u8string scan_elapsed_text(const std::uint64_t seconds)
    {
        if (seconds < 60)
            return tr(u8"scanning.seconds", { { u8"seconds", format_count(seconds) } });
        return tr(u8"scanning.minutes", { { u8"minutes", format_count(seconds / 60) }, { u8"seconds", format_count(seconds % 60) } });
    }

    namespace {
        // 진행 카드의 치수다(논리 픽셀, Scanning 시안).
        constexpr float card_width { 460.0f };
        constexpr float card_padding { 24.0f };
        constexpr float heading_height { 20.0f };
        constexpr float counts_height { 26.0f };
        constexpr float caption_height { 16.0f };
        constexpr float footer_height { 36.0f };
        // 좁은 자리의 카드다. 수치 줄을 "파일 · 폴더"와 크기 두 줄로 나누고 글을 줄인다 — 17px 한 줄은 460 카드에서만 다 든다.
        constexpr float card_side_margin { 16.0f };
        constexpr float compact_counts_line { 18.0f };
        constexpr float compact_counts_font { 13.0f };
        constexpr float note_extra_width { 80.0f };

        [[nodiscard]] std::unique_ptr<luil::ui_element> stat_column(std::u8string owner, std::u8string label, std::u8string value)
        {
            auto column { make_column(owner, 0.0f) };
            column->add(make_label(owner + u8"-label", std::move(label), 11.0f, luil::label_color_role::dim), 16.0f);
            column->add(make_label(owner + u8"-value", std::move(value), 12.0f, luil::label_color_role::primary, luil::font_weight::semibold), 18.0f);
            return column;
        }

        [[nodiscard]] float counts_block_height(const bool compact) noexcept
        {
            return compact ? compact_counts_line * 2.0f : counts_height;
        }

        [[nodiscard]] float card_height(const bool compact) noexcept
        {
            return card_padding * 2.0f + heading_height + 10.0f + counts_block_height(compact) + 12.0f + caption_height + 6.0f + mono_box::height_for(1) + 14.0f + footer_height;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_card(const app_state& state, const bool compact)
        {
            const scan_view_progress& progress { state.progress };
            auto column { make_column(u8"scan-card-column", 0.0f, luil::edge_insets::all(card_padding)) };

            auto heading { make_row(u8"scan-heading", 8.0f) };
            heading->add(std::make_unique<luil::spinner_element>(luil::ui_element_id { kind_mark, u8"scan-spinner" }, luil::spinner_config { .name = tr(u8"scanning.active"), .size = 14.0f })
                , { .length = 16.0f, .cross_length = 16.0f }
            );
            heading->add_flexible(make_label(u8"scan-heading-text", tr(u8"scanning.heading"), 13.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            column->add(std::move(heading), heading_height);
            column->add_gap(10.0f);

            const std::u8string items { tr(u8"scanning.counts", { { u8"files", format_count(progress.files) }, { u8"folders", format_count(progress.directories) } }) };
            if (compact)
            {
                // owner는 한 줄일 때와 같다(보조 기술·시험이 수치 줄을 같은 이름으로 찾는다). 크기는 둘째 줄이다.
                column->add(make_label(u8"scan-counts", items, compact_counts_font, luil::label_color_role::primary, luil::font_weight::bold), compact_counts_line);
                column->add(make_label(u8"scan-counts-bytes", format_bytes(progress.bytes), compact_counts_font, luil::label_color_role::primary, luil::font_weight::bold), compact_counts_line);
            }
            else
            {
                column->add(make_label(u8"scan-counts", items + u8" · " + format_bytes(progress.bytes), 17.0f, luil::label_color_role::primary, luil::font_weight::bold), counts_height);
            }
            column->add_gap(12.0f);
            column->add(make_label(u8"scan-path-caption", tr(u8"scanning.path"), 11.0f, luil::label_color_role::dim), caption_height);
            column->add_gap(6.0f);
            std::vector<mono_line> path { { .text = progress.current_path.empty() ? state.workspace_path : progress.current_path } };
            column->add(std::make_unique<mono_box>(u8"scan-path", std::move(path), luil::text_elide::middle), mono_box::height_for(1));
            column->add_gap(14.0f);

            auto footer { make_row(u8"scan-footer", 24.0f) };
            footer->add_fit(stat_column(u8"scan-elapsed", tr(u8"scanning.elapsed"), scan_elapsed_text(progress.elapsed_seconds)));
            footer->add_fit(stat_column(u8"scan-threads", tr(u8"scanning.threads"), tr(u8"scanning.thread_count", { { u8"count", format_count(progress.threads) } })));
            footer->add_flexible_gap();
            footer->add_fit(make_text_button(u8"scan-cancel", tr(u8"scanning.cancel"), luil::text_button_visual::normal, luil::codicons::icon_primitive_square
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

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_note(const bool compact)
        {
            luil::stack_config config {};
            config.direction = luil::stack_direction::row;
            config.spacing = 6.0f;
            config.main_alignment = luil::stack_main_alignment::center;
            config.cross_alignment = luil::stack_alignment::center;
            auto row { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"scan-note" }, config) };
            row->add(std::make_unique<glyph_mark>(u8"scan-note-glyph", luil::codicons::icon_info, 12.0f, theme_color {}), { .length = 14.0f, .cross_length = 14.0f });
            auto text { make_label(u8"scan-note-text", tr(u8"scanning.note"), 11.0f, luil::label_color_role::dim) };
            // 좁으면 남은 폭을 받아 끝을 줄인다(전체 글은 툴팁). 넓으면 글 폭만큼 가운데에 선다.
            if (compact)
                row->add_flexible(std::move(text));
            else
                row->add_fit(std::move(text));
            return row;
        }
    }

    std::unique_ptr<luil::ui_element> build_scanning_area(const app_state& state, const float available_width)
    {
        luil::stack_config config {};
        config.direction = luil::stack_direction::column;
        config.main_alignment = luil::stack_main_alignment::center;
        config.cross_alignment = luil::stack_alignment::center;
        auto area { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"scan-area" }, config) };
        const float room { std::max(0.0f, available_width - card_side_margin * 2.0f) };
        const float width { std::min(card_width, room) };
        const bool compact { width < card_width };
        area->add(make_card(state, compact), { .length = card_height(compact), .cross_length = width });
        area->add_gap(12.0f);
        area->add(make_note(compact || room < card_width + note_extra_width), { .length = 18.0f, .cross_length = std::min(card_width + note_extra_width, room) });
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
        body->add_fit(make_label(u8"scan-panel-text", tr(u8"scanning.results"), 12.0f, luil::label_color_role::primary));
        return body;
    }
}
