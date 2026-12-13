#include "presentation/views/view_parts.h"

#include "presentation/category_colors.h"
#include "presentation/intents.h"

#include "luil/ui/button_element.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/table_element.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRect.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkTypeface.h"

#include <algorithm>
#include <utility>

namespace wsc {
    namespace {
        // 범례 칩과 글의 치수다(논리 픽셀, docs/design.md 탐색 막대).
        constexpr float legend_chip_size { 10.0f };
        constexpr float legend_chip_gap { 5.0f };
        constexpr float legend_font_size { 11.0f };
        // 배지의 치수다.
        constexpr float badge_font_size { 11.0f };
        constexpr float badge_padding { 7.0f };
        // 고정폭 상자의 치수다(근거 상자: 11px, 줄 높이 17, 모서리 3).
        constexpr float mono_font_size { 11.0f };
        constexpr float mono_line_height { 17.0f };
        constexpr float mono_padding_x { 8.0f };
        constexpr float mono_padding_y { 7.0f };
        constexpr float mono_corner { 3.0f };
        constexpr float mono_lead_gap { 7.0f };
        // 표 크기 칸의 막대다(4px 높이, 글 왼쪽에 최대 36px).
        constexpr float size_bar_height { 4.0f };
        constexpr float size_bar_max_width { 36.0f };
        constexpr float size_text_width { 52.0f };
        constexpr float size_bar_gap { 6.0f };

        [[nodiscard]] SkRect to_sk(const luil::rect_f& box) noexcept
        {
            return SkRect::MakeXYWH(box.x, box.y, box.width, box.height);
        }

        [[nodiscard]] luil::ui_color pick(const theme_color& color, const luil::draw_context& context, const luil::ui_color fallback)
        {
            return color != nullptr ? color(context.palette, context.theme) : fallback;
        }
    }

    std::unique_ptr<luil::label_element> make_label(
        std::u8string owner
        , std::u8string text
        , const float size
        , const luil::label_color_role role
        , const luil::font_weight weight
    )
    {
        luil::label_config config {};
        config.text = text;
        config.font_size = size;
        config.weight = weight;
        config.color = role;
        auto label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, std::move(owner) }, std::move(config)) };
        label->set_tooltip(std::move(text));
        label->set_hit_opaque(false);
        return label;
    }

    std::unique_ptr<luil::stack_element> make_row(std::u8string owner, const float spacing, const luil::edge_insets padding)
    {
        luil::stack_config config {};
        config.direction = luil::stack_direction::row;
        config.spacing = spacing;
        config.padding = padding;
        config.cross_alignment = luil::stack_alignment::center;
        return std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, std::move(owner) }, config);
    }

    std::unique_ptr<luil::stack_element> make_column(std::u8string owner, const float spacing, const luil::edge_insets padding)
    {
        luil::stack_config config {};
        config.direction = luil::stack_direction::column;
        config.spacing = spacing;
        config.padding = padding;
        return std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, std::move(owner) }, config);
    }

    std::unique_ptr<luil::ui_element> make_icon_button(std::u8string owner, const char32_t glyph, std::u8string tooltip, luil::ui_action action, const bool enabled)
    {
        luil::button_config config {};
        config.glyph = glyph;
        config.icon_size = 14.0f;
        config.corner_radius = 3.0f;
        auto button { std::make_unique<luil::button_element>(luil::ui_element_id { kind_button, std::move(owner) }, std::move(config)) };
        button->set_tooltip(std::move(tooltip));
        button->set_cursor(luil::ui_cursor::hand);
        if (action != nullptr)
            button->set_action(luil::ui_trigger::left_click, std::move(action));
        button->set_enabled(enabled);
        return button;
    }

    std::unique_ptr<luil::ui_element> make_text_button(
        std::u8string owner
        , std::u8string text
        , const luil::text_button_visual visual
        , const char32_t glyph
        , luil::ui_action action
        , const bool enabled
        , const bool default_button
    )
    {
        luil::text_button_config config {};
        config.text = std::move(text);
        config.visual = visual;
        config.glyph = glyph;
        config.default_button = default_button;
        auto button { std::make_unique<luil::text_button_element>(luil::ui_element_id { kind_button, std::move(owner) }, std::move(config)) };
        button->set_cursor(luil::ui_cursor::hand);
        if (action != nullptr)
            button->set_action(luil::ui_trigger::left_click, std::move(action));
        button->set_enabled(enabled);
        return button;
    }

    luil::drop_target make_folder_drop_target()
    {
        return luil::drop_target {
            .accepts = [](const luil::drag_payload& payload) { return payload.files.empty() == false; }
            , .on_drop = [](const luil::drag_payload& payload, const luil::ui_action_context&) -> std::vector<luil::input_action>
            {
                if (payload.files.empty())
                    return {};
                return { luil::make_app_action(drop_folder_intent { payload.files.front() }) };
            }
        };
    }

    glyph_mark::glyph_mark(std::u8string owner, const char32_t glyph, const float size, theme_color color, std::u8string description)
        : ui_element({ kind_mark, std::move(owner) })
        , glyph_ { glyph }
        , size_ { size }
        , color_ { std::move(color) }
        , description_ { std::move(description) }
    {
        set_hit_opaque(false);
        if (description_.empty() == false)
            set_tooltip(description_);
    }

    void glyph_mark::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    void glyph_mark::draw(luil::draw_context& context, const luil::interaction_snapshot&) const
    {
        if (context.codicon_typeface == nullptr || glyph_ == 0)
            return;
        // codicon은 시스템 글자 크기를 따르지 않는 아이콘이라 배율만 곱한다.
        const SkFont font { sk_ref_sp(context.codicon_typeface), size_ * context.scale };
        luil::draw_centered_glyph(context.canvas, glyph_, bounds(), font, luil::solid_paint(pick(color_, context, context.palette.secondary_foreground)));
    }

    luil::access_info glyph_mark::accessibility() const
    {
        if (description_.empty())
            return {};
        return { .role = luil::access_role::image, .name = description_ };
    }

    legend_item::legend_item(std::u8string owner, const display_class kind, std::u8string text, legend_state state)
        : ui_element({ kind_mark, std::move(owner) })
        , kind_ { kind }
        , text_ { std::move(text) }
        , clickable_ { state.action != nullptr }
        , highlighted_ { state.highlighted }
        , dimmed_ { state.dimmed }
    {
        if (clickable_)
        {
            // 칩이 분류 강조의 단추다. 툴팁이 누르는 법을 말한다 — 색만으로는 눌리는 것인지 알 수 없다.
            set_cursor(luil::ui_cursor::hand);
            set_action(luil::ui_trigger::left_click, std::move(state.action));
            set_tooltip(text_ + u8" — 눌러 이 분류만 강조, Ctrl+누르기로 더하기");
            return;
        }
        set_hit_opaque(false);
        set_tooltip(text_);
    }

    void legend_item::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    std::optional<luil::size_f> legend_item::preferred_size(const luil::measure_context& context, const float) const
    {
        return luil::size_f { legend_chip_size + legend_chip_gap + context.text_width(text_, legend_font_size), 16.0f };
    }

    void legend_item::draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const
    {
        const luil::rect_f box { bounds() };
        const float scale { context.scale };
        if (clickable_)
            luil::draw_hover_fill(context, box, id(), interaction, enabled(), 3.0f * scale);
        const float chip { legend_chip_size * scale };
        const SkRect chip_rect { SkRect::MakeXYWH(box.x + 0.5f * scale, box.y + (box.height - chip) / 2.0f, chip - scale, chip - scale) };
        const category_paint colors { category_colors(kind_, context.theme, context.palette) };
        context.canvas.drawRRect(SkRRect::MakeRectXY(chip_rect, 2.0f * scale, 2.0f * scale), luil::solid_paint(colors.fill));
        SkPaint stroke { luil::solid_paint(category_accent(kind_, context.theme, context.palette)) };
        stroke.setStyle(SkPaint::kStroke_Style);
        stroke.setStrokeWidth(scale);
        context.canvas.drawRRect(SkRRect::MakeRectXY(chip_rect, 2.0f * scale, 2.0f * scale), stroke);

        const float text_left { (legend_chip_size + legend_chip_gap) * scale };
        const luil::rect_f text_box { box.x + text_left, box.y, std::max(0.0f, box.width - text_left), box.height };
        if (highlighted_)
        {
            // 강조한 분류는 칩 둘레에 강조 테를 한 겹 더 두른다.
            SkPaint ring { luil::solid_paint(context.palette.accent) };
            ring.setStyle(SkPaint::kStroke_Style);
            ring.setStrokeWidth(1.5f * scale);
            context.canvas.drawRRect(SkRRect::MakeRectXY(chip_rect.makeOutset(2.0f * scale, 2.0f * scale), 3.0f * scale, 3.0f * scale), ring);
        }
        const luil::ui_color text_color { dimmed_ ? context.palette.disabled_foreground : (highlighted_ ? context.palette.primary_foreground : context.palette.secondary_foreground) };
        luil::draw_text_block(context, text_, text_box, { .font = { .size = legend_font_size } }, luil::solid_paint(text_color));
    }

    luil::access_info legend_item::accessibility() const
    {
        if (clickable_)
            return { .role = luil::access_role::button, .name = text_, .checked = highlighted_ };
        return { .role = luil::access_role::static_text, .name = text_ };
    }

    pill_badge::pill_badge(std::u8string owner, std::u8string text, theme_color background, theme_color foreground)
        : ui_element({ kind_mark, std::move(owner) })
        , text_ { std::move(text) }
        , background_ { std::move(background) }
        , foreground_ { std::move(foreground) }
    {
        set_hit_opaque(false);
    }

    void pill_badge::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    std::optional<luil::size_f> pill_badge::preferred_size(const luil::measure_context& context, const float) const
    {
        return luil::size_f { context.text_width(text_, badge_font_size) + badge_padding * 2.0f, height() };
    }

    void pill_badge::draw(luil::draw_context& context, const luil::interaction_snapshot&) const
    {
        const luil::rect_f box { bounds() };
        const float radius { box.height / 2.0f };
        context.canvas.drawRRect(SkRRect::MakeRectXY(to_sk(box), radius, radius), luil::solid_paint(pick(background_, context, context.palette.input_background)));
        luil::draw_text_block(context, text_, box, { .font = { .size = badge_font_size }, .align = luil::text_align::center }
            , luil::solid_paint(pick(foreground_, context, context.palette.secondary_foreground))
        );
    }

    luil::access_info pill_badge::accessibility() const
    {
        return { .role = luil::access_role::static_text, .name = text_ };
    }

    mono_box::mono_box(std::u8string owner, std::vector<mono_line> lines, const luil::text_elide elide, theme_color lead_color)
        : ui_element({ kind_mark, std::move(owner) })
        , lines_ { std::move(lines) }
        , elide_ { elide }
        , lead_color_ { std::move(lead_color) }
    {
        for (const mono_line& line : lines_)
        {
            if (joined_.empty() == false)
                joined_ += u8"\n";
            joined_ += line.lead.empty() ? line.text : line.lead + u8" " + line.text;
        }
        set_tooltip(joined_);
        set_hit_opaque(false);
    }

    float mono_box::height_for(const std::size_t line_count) noexcept
    {
        return mono_padding_y * 2.0f + mono_line_height * static_cast<float>(std::max<std::size_t>(line_count, 1));
    }

    void mono_box::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    void mono_box::draw(luil::draw_context& context, const luil::interaction_snapshot&) const
    {
        const luil::rect_f box { bounds() };
        const float scale { context.scale };
        const float corner { mono_corner * scale };
        context.canvas.drawRRect(SkRRect::MakeRectXY(to_sk(box), corner, corner), luil::solid_paint(context.palette.window_background));

        context.canvas.save();
        context.canvas.clipRect(to_sk(box));
        const luil::text_block_style style { .font = { .size = mono_font_size, .face = luil::text_layout_face::code }, .elide = elide_ };
        const SkFont font { luil::make_text_font(context, style.font) };
        float y { box.y + mono_padding_y * scale };
        for (std::size_t index = 0; index < lines_.size(); ++index)
        {
            const mono_line& line { lines_[index] };
            float x { box.x + mono_padding_x * scale };
            const float right { box.x + box.width - mono_padding_x * scale };
            if (line.lead.empty() == false)
            {
                const float lead_width { font.measureText(line.lead.data(), line.lead.size(), SkTextEncoding::kUTF8) };
                luil::draw_text_block(context, line.lead, { x, y, std::max(0.0f, right - x), mono_line_height * scale }, style
                    , luil::solid_paint(pick(lead_color_, context, context.palette.accent))
                );
                x += lead_width + mono_lead_gap * scale;
            }
            luil::draw_text_block(context, line.text, { x, y, std::max(0.0f, right - x), mono_line_height * scale }, style
                , luil::solid_paint(context.palette.primary_foreground)
            );
            y += mono_line_height * scale;
        }
        context.canvas.restore();
    }

    luil::access_info mono_box::accessibility() const
    {
        return { .role = luil::access_role::static_text, .name = joined_ };
    }

    colored_text::colored_text(
        luil::ui_element_id id
        , std::u8string text
        , const float size
        , const luil::text_align align
        , theme_color color
        , const luil::font_weight weight
    )
        : ui_element(std::move(id))
        , text_ { std::move(text) }
        , size_ { size }
        , align_ { align }
        , color_ { std::move(color) }
        , weight_ { weight }
    {
        set_hit_opaque(false);
    }

    void colored_text::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    std::optional<luil::size_f> colored_text::preferred_size(const luil::measure_context& context, const float) const
    {
        return luil::size_f { context.text_width(text_, size_, luil::font_style { weight_, luil::font_slant::upright }), size_ + 6.0f };
    }

    void colored_text::draw(luil::draw_context& context, const luil::interaction_snapshot&) const
    {
        const luil::rect_f box { bounds() };
        const float padding { luil::table_cell_padding * context.scale };
        const luil::rect_f text_box { box.x + padding, box.y, std::max(0.0f, box.width - padding * 2.0f), box.height };
        luil::draw_text_block(context, text_, text_box, { .font = { .size = size_, .weight = weight_ }, .align = align_ }
            , luil::solid_paint(pick(color_, context, context.palette.primary_foreground))
        );
    }

    luil::access_info colored_text::accessibility() const
    {
        return { .role = luil::access_role::static_text, .name = text_ };
    }

    size_cell::size_cell(luil::ui_element_id id, std::u8string text, const float fraction, const display_class kind, const bool dimmed)
        : ui_element(std::move(id))
        , text_ { std::move(text) }
        , fraction_ { std::clamp(fraction, 0.0f, 1.0f) }
        , kind_ { kind }
        , dimmed_ { dimmed }
    {
        set_hit_opaque(false);
    }

    void size_cell::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    void size_cell::draw(luil::draw_context& context, const luil::interaction_snapshot&) const
    {
        const luil::rect_f box { bounds() };
        const float scale { context.scale };
        const float padding { luil::table_cell_padding * scale };
        const luil::rect_f text_box { box.x + padding, box.y, std::max(0.0f, box.width - padding * 2.0f), box.height };
        luil::draw_text_block(context, text_, text_box, { .font = { .size = context.metrics.body_font_size }, .align = luil::text_align::end }
            , luil::solid_paint(dimmed_ ? context.palette.disabled_foreground : context.palette.primary_foreground)
        );
        if (dimmed_ || fraction_ <= 0.0f)
            return;

        // 막대는 글 자리 왼쪽에 오른쪽 끝을 맞춘다. 아주 작은 행도 점 하나는 보이게 최소 2px을 둔다.
        const float bar_right { box.x + box.width - padding - (size_text_width + size_bar_gap) * scale };
        const float bar_width { std::max(2.0f * scale, size_bar_max_width * scale * fraction_) };
        const float bar_height { size_bar_height * scale };
        const SkRect bar { SkRect::MakeXYWH(bar_right - bar_width, box.y + (box.height - bar_height) / 2.0f, bar_width, bar_height) };
        context.canvas.drawRRect(SkRRect::MakeRectXY(bar, bar_height / 2.0f, bar_height / 2.0f), luil::solid_paint(category_accent(kind_, context.theme, context.palette)));
    }

    luil::access_info size_cell::accessibility() const
    {
        return { .role = luil::access_role::static_text, .name = text_ };
    }
}
