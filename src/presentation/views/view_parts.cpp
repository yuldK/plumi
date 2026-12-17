#include "presentation/views/view_parts.h"
#include "domain/text_catalog.h"

#include "presentation/category_colors.h"
#include "presentation/commands.h"
#include "presentation/intents.h"

#include "luil/generated/codicons.h"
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
#include <cmath>
#include <utility>

namespace wsc {
    namespace {
        // 도구 단추 글리프와 눌린 바탕의 모서리다(Menus 보드).
        constexpr float tool_glyph_size { 14.0f };
        constexpr float tool_corner { 3.0f };
        // 범례 칩과 글의 치수다(논리 픽셀, docs/design.md 탐색 막대).
        constexpr float legend_chip_size { 10.0f };
        constexpr float legend_chip_gap { 5.0f };
        constexpr float legend_font_size { 11.0f };
        constexpr float legend_height { 22.0f };
        constexpr float legend_border { 1.0f };
        constexpr float legend_padding_start { 6.0f };
        constexpr float legend_padding_end { 8.0f };
        // 이름과 크기 사이(글의 빈칸 한 자)다.
        constexpr float legend_size_gap { 4.0f };
        // 강조 중인 칩의 accent 바탕 알파다.
        constexpr float legend_highlight_alpha { 0.16f };
        // 검토 견본의 사선이다(크기 지도 칸과 같은 4px 띠, 8px 주기).
        constexpr float legend_stripe_period { 8.0f };
        constexpr float legend_stripe_width { 2.8f };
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
        // 키 칸이다(도움말 단축키 탭: 높이 20, 최소 폭 20, 좌우 6, 모서리 3, 11px).
        constexpr float key_cap_min_width { 20.0f };
        constexpr float key_cap_padding { 6.0f };
        constexpr float key_cap_corner { 3.0f };
        constexpr float key_cap_font_size { 11.0f };
        // 짝(↑ ↓) 사이 3, "+" 양옆 2, "또는" 양옆 4다.
        constexpr float key_pair_gap { 3.0f };
        constexpr float key_plus_gap { 2.0f };
        constexpr float key_or_gap { 4.0f };
        // 도움말 판정 표의 견본이다(28×16, 보호 줄의 lock 11).
        constexpr float swatch_width { 28.0f };
        constexpr float swatch_height { 16.0f };
        constexpr float swatch_lock_size { 11.0f };
        // 경로 안내의 머리글과 경로 사이다(시안의 빈칸 한 자쯤). 둘이 따로 선 글이라 사이를 줄의 간격으로 둔다.
        constexpr float path_hint_gap { 4.0f };

        [[nodiscard]] SkRect to_sk(const luil::rect_f& box) noexcept
        {
            return SkRect::MakeXYWH(box.x, box.y, box.width, box.height);
        }

        // 글 한 줄이다(make_label·make_path_label). 잘린 글은 툴팁으로 되살리고, 누를 수 없으니 아래 클릭을 먹지 않는다.
        [[nodiscard]] std::unique_ptr<luil::label_element> label_with(
            std::u8string owner
            , std::u8string text
            , const float size
            , const luil::label_color_role role
            , const luil::font_weight weight
            , const luil::text_elide elide
        )
        {
            luil::label_config config {};
            config.text = text;
            config.font_size = size;
            config.weight = weight;
            config.color = role;
            config.elide = elide;
            auto label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, std::move(owner) }, std::move(config)) };
            label->set_tooltip(std::move(text));
            label->set_hit_opaque(false);
            return label;
        }

        // 범례 칩 툴팁의 분류 설명이다(MainV2 범례 칩의 title).
        [[nodiscard]] std::u8string_view legend_description(const display_class kind) noexcept
        {
            switch (kind)
            {
            case display_class::certain:
                return tr(u8"legend.confirmed");
            case display_class::candidate:
                return tr(u8"legend.artifact");
            case display_class::review:
                return tr(u8"legend.review");
            case display_class::dependency:
                return tr(u8"legend.download");
            case display_class::protected_:
                return tr(u8"legend.protected");
            case display_class::other:
                break;
            }
            return tr(u8"legend.other");
        }

        [[nodiscard]] luil::ui_color pick(const theme_color& color, const luil::draw_context& context, const luil::ui_color fallback)
        {
            return color != nullptr ? color(context.palette, context.theme) : fallback;
        }

        // 키 칸 묶음의 배치다. 칸·"+"·"또는"의 자리(논리 픽셀)를 place에 알리고 전체 폭을 돌려준다. place가 비면 폭만 잰다.
        //  - 재기(preferred_size)와 그리기가 같은 차례를 쓴다. 둘이 따로 세면 폭이 어긋나 마지막 칸이 잘린다.
        template <typename measure>
        float layout_key_combo(
            const std::vector<help_key_chord>& chords
            , const measure& width_of
            , const std::function<void(float x, float width, std::u8string_view text, bool cap)>& place
        )
        {
            float x { 0.0f };
            const auto put = [&](const std::u8string_view text, const bool cap)
            {
                const float width { cap ? std::max(key_cap_min_width, width_of(text) + key_cap_padding * 2.0f) : width_of(text) };
                if (place != nullptr)
                    place(x, width, text, cap);
                x += width;
            };
            for (std::size_t chord = 0; chord < chords.size(); ++chord)
            {
                if (chord > 0)
                {
                    x += key_or_gap;
                    put(tr(u8"legend.or"), false);
                    x += key_or_gap;
                }
                const std::vector<help_key_part>& parts { chords[chord].parts };
                for (std::size_t part = 0; part < parts.size(); ++part)
                {
                    if (part > 0)
                    {
                        x += key_plus_gap;
                        put(u8"+", false);
                        x += key_plus_gap;
                    }
                    for (std::size_t key = 0; key < parts[part].keys.size(); ++key)
                    {
                        if (key > 0)
                            x += key_pair_gap;
                        put(parts[part].keys[key], true);
                    }
                }
            }
            return x;
        }

        // 분류 견본을 그린다. 크기 지도 칸과 같은 채움·테·무늬다(검토는 사선, 보호는 점선 테). 범례 칩과 도움말 판정 표가 쓴다.
        void draw_category_chip(luil::draw_context& context, const SkRect chip_rect, const display_class kind)
        {
            const category_paint colors { category_colors(kind, context.theme, context.palette) };
            const SkRRect chip_shape { SkRRect::MakeRectXY(chip_rect, 2.0f * context.scale, 2.0f * context.scale) };
            if (colors.stripe != 0)
            {
                context.canvas.drawRRect(chip_shape, luil::solid_paint(colors.stripe));
                SkPaint stripe { luil::solid_paint(colors.fill) };
                stripe.setStyle(SkPaint::kStroke_Style);
                stripe.setStrokeWidth(legend_stripe_width * context.scale);
                stripe.setAntiAlias(true);
                context.canvas.save();
                context.canvas.clipRRect(chip_shape, true);
                const float period { legend_stripe_period * context.scale };
                for (float start { chip_rect.left() - chip_rect.height() }; start < chip_rect.right(); start += period)
                    context.canvas.drawLine(start, chip_rect.bottom(), start + chip_rect.height(), chip_rect.top(), stripe);
                context.canvas.restore();
            }
            else if (colors.fill != 0)
            {
                context.canvas.drawRRect(chip_shape, luil::solid_paint(colors.fill));
            }
            SkPaint stroke { luil::solid_paint(colors.border != 0 ? colors.border : category_accent(kind, context.theme, context.palette)) };
            stroke.setStyle(SkPaint::kStroke_Style);
            stroke.setStrokeWidth(context.scale);
            const SkRect chip_edge { chip_rect.makeInset(context.scale / 2.0f, context.scale / 2.0f) };
            if (colors.dashed_border)
            {
                // 보호는 점선 테다. 10px 견본에서는 2px 선, 2px 틈으로 그어야 점선으로 읽힌다.
                const float dash { 2.0f * context.scale };
                for (float x { chip_edge.left() }; x < chip_edge.right(); x += dash * 2.0f)
                {
                    const float end { std::min(x + dash, chip_edge.right()) };
                    context.canvas.drawLine(x, chip_edge.top(), end, chip_edge.top(), stroke);
                    context.canvas.drawLine(x, chip_edge.bottom(), end, chip_edge.bottom(), stroke);
                }
                for (float y { chip_edge.top() }; y < chip_edge.bottom(); y += dash * 2.0f)
                {
                    const float end { std::min(y + dash, chip_edge.bottom()) };
                    context.canvas.drawLine(chip_edge.left(), y, chip_edge.left(), end, stroke);
                    context.canvas.drawLine(chip_edge.right(), y, chip_edge.right(), end, stroke);
                }
            }
            else
            {
                context.canvas.drawRRect(SkRRect::MakeRectXY(chip_edge, 2.0f * context.scale, 2.0f * context.scale), stroke);
            }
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
        return label_with(std::move(owner), std::move(text), size, role, weight, luil::text_elide::end);
    }

    std::unique_ptr<luil::label_element> make_path_label(
        std::u8string owner
        , std::u8string text
        , const float size
        , const luil::label_color_role role
        , const luil::font_weight weight
    )
    {
        return label_with(std::move(owner), std::move(text), size, role, weight, luil::text_elide::middle);
    }

    std::unique_ptr<luil::ui_element> make_path_hint(std::u8string owner, std::u8string prefix, std::u8string path, const float size)
    {
        if (path.empty())
            return make_label(std::move(owner), std::move(prefix), size, luil::label_color_role::dim);
        // 머리글을 줄 높이에 맞춘다(stretch). 시스템 글자 크기를 키우면 맞춤 머리글이 줄보다 높아져, 가운데에 세우면 위 줄을 덮고 그 자리의 누름을 받는다.
        luil::stack_config config {};
        config.direction = luil::stack_direction::row;
        config.spacing = path_hint_gap;
        config.cross_alignment = luil::stack_alignment::stretch;
        auto row { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, owner }, config) };
        // 머리글의 툴팁은 안내 전체다. 경로 자리가 좁아 거의 다 줄거나 아예 없어져도(큰 글자 크기) 줄 위에서 전체 경로를 볼 수 있다.
        auto head { make_label(owner + u8"-prefix", prefix, size, luil::label_color_role::dim) };
        head->set_tooltip(prefix + u8" " + path);
        row->add_fit(std::move(head));
        auto text {
            std::make_unique<mono_text>(owner + u8"-path", path, size
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
                , luil::text_elide::middle
            )
        };
        text->set_tooltip(std::move(path));
        row->add_flexible(std::move(text));
        return row;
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

    luil::ui_cursor button_cursor(const bool enabled) noexcept
    {
        return enabled ? luil::ui_cursor::hand : luil::ui_cursor::arrow;
    }

    void disable_choice_group(luil::ui_element& group)
    {
        if (group.id().kind != luil::ui_element_kind::choice_group)
            return;
        // 칸은 luil 묶음이 배치에서 함께 끈다(choice_group_element::arrange). 커서만 앱이 바꾼다.
        group.set_enabled(false);
        for (const std::unique_ptr<luil::ui_element>& cell : group.children())
        {
            if (cell->id().kind != luil::ui_element_kind::choice)
                continue;
            cell->set_cursor(button_cursor(false));
        }
    }

    std::unique_ptr<luil::ui_element> make_icon_button(std::u8string owner, const char32_t glyph, std::u8string name, std::u8string tooltip, luil::ui_action action, const bool enabled)
    {
        luil::button_config config {};
        config.glyph = glyph;
        config.icon_size = 14.0f;
        config.corner_radius = 3.0f;
        auto button { std::make_unique<luil::button_element>(luil::ui_element_id { kind_button, std::move(owner) }, std::move(config)) };
        button->set_access_name(std::move(name));
        button->set_tooltip(std::move(tooltip));
        button->set_cursor(button_cursor(enabled));
        if (action != nullptr)
            button->set_action(luil::ui_trigger::left_click, std::move(action));
        button->set_enabled(enabled);
        return button;
    }

    std::u8string icon_name(const std::u8string_view label)
    {
        std::u8string_view name { label };
        if (name.ends_with(u8"…"))
            name.remove_suffix(std::u8string_view { u8"…" }.size());
        return std::u8string { name };
    }

    access_frame::access_frame(luil::ui_element_id id, const luil::access_role role, std::u8string name, std::unique_ptr<luil::ui_element> content)
        : ui_element(std::move(id))
        , role_ { role }
        , name_ { std::move(name) }
    {
        set_hit_opaque(false);
        add_child(std::move(content));
    }

    void access_frame::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
        for (const std::unique_ptr<luil::ui_element>& child : children())
            child->arrange(context);
    }

    void access_frame::draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const
    {
        draw_children(context, interaction);
    }

    std::optional<luil::size_f> access_frame::preferred_size(const luil::measure_context& context, const float available_width) const
    {
        return children().empty() ? std::nullopt : children().front()->preferred_size(context, available_width);
    }

    luil::access_info access_frame::accessibility() const
    {
        return { .role = role_, .name = name_ };
    }

    std::unique_ptr<luil::ui_element> make_region(std::u8string owner, const luil::access_role role, std::u8string name, std::unique_ptr<luil::ui_element> content)
    {
        return std::make_unique<access_frame>(luil::ui_element_id { kind_layout, std::move(owner) }, role, std::move(name), std::move(content));
    }

    access_leaf::access_leaf(luil::ui_element_id id, const luil::access_role role, std::u8string name, std::unique_ptr<luil::ui_element> content)
        : ui_element(std::move(id))
        , role_ { role }
        , name_ { std::move(name) }
        , content_ { std::move(content) }
    {
        set_hit_opaque(false);
    }

    void access_leaf::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
        if (content_ != nullptr)
            content_->arrange(context);
    }

    void access_leaf::draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const
    {
        if (content_ != nullptr)
            content_->draw(context, interaction);
    }

    std::optional<luil::size_f> access_leaf::preferred_size(const luil::measure_context& context, const float available_width) const
    {
        return content_ == nullptr ? std::nullopt : content_->preferred_size(context, available_width);
    }

    luil::access_info access_leaf::accessibility() const
    {
        return { .role = role_, .name = name_ };
    }

    title_row::title_row(std::u8string owner, const float gap, const float name_minimum)
        : ui_element({ kind_layout, std::move(owner) })
        , gap_ { gap }
        , name_minimum_ { name_minimum }
    {
        set_hit_opaque(false);
    }

    void title_row::set_name(std::unique_ptr<luil::ui_element> name)
    {
        name_ = name.get();
        add_child(std::move(name));
    }

    void title_row::add_badge(std::unique_ptr<luil::ui_element> badge)
    {
        badges_.push_back(badge.get());
        add_child(std::move(badge));
    }

    void title_row::set_trailing(std::unique_ptr<luil::ui_element> trailing, const float gap)
    {
        trailing_ = trailing.get();
        trailing_gap_ = gap;
        add_child(std::move(trailing));
    }

    void title_row::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
        const luil::rect_f box { context.slot };
        const float scale { context.scale > 0.0f ? context.scale : 1.0f };
        const luil::measure_context measure { context.measure() };
        const auto wanted_width = [&](const luil::ui_element& child)
        {
            const std::optional<luil::size_f> size { child.preferred_size(measure, box.width / scale) };
            return size.has_value() ? size->width * scale : 0.0f;
        };
        // 세로는 줄 높이를 다 받는다. 배지·글·체크 상자는 제 높이 안에서 가운데에 그린다(stack의 가운데 맞춤과 같다).
        const auto place = [&](luil::ui_element& child, const float x, const float width)
        {
            const std::optional<luil::size_f> size { child.preferred_size(measure, width / scale) };
            const float height { size.has_value() ? std::min(box.height, size->height * scale) : box.height };
            child.arrange(context.for_child({ x, box.y + (box.height - height) / 2.0f, std::max(0.0f, width), height }));
        };

        float right { box.x + box.width };
        if (trailing_ != nullptr)
        {
            const float width { std::min(wanted_width(*trailing_), box.width) };
            place(*trailing_, right - width, width);
            right -= width + trailing_gap_ * scale;
        }
        const float room { std::max(0.0f, right - box.x) };
        const float gap { gap_ * scale };
        const float name_wanted { name_ != nullptr ? wanted_width(*name_) : 0.0f };
        const float name_floor { std::min(name_wanted, name_minimum_ * scale) };
        std::vector<float> badge_widths {};
        for (const luil::ui_element* badge : badges_)
            badge_widths.push_back(wanted_width(*badge));
        // 이름을 바닥까지 줄여도 들어가는 배지만 남긴다(앞에서부터).
        std::size_t shown { 0 };
        float badges_total { 0.0f };
        while (shown < badges_.size() && name_floor + badges_total + gap + badge_widths[shown] <= room)
        {
            badges_total += gap + badge_widths[shown];
            ++shown;
        }
        const float name_width { std::max(0.0f, std::min(name_wanted, room - badges_total)) };
        float x { box.x };
        if (name_ != nullptr)
        {
            place(*name_, x, name_width);
            x += name_width;
        }
        for (std::size_t index { 0 }; index < badges_.size(); ++index)
        {
            const bool visible { index < shown };
            badges_[index]->set_visible(visible);
            if (visible == false)
            {
                place(*badges_[index], x, 0.0f);
                continue;
            }
            x += gap;
            place(*badges_[index], x, badge_widths[index]);
            x += badge_widths[index];
        }
    }

    void title_row::draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const
    {
        draw_children(context, interaction);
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
        button->set_cursor(button_cursor(enabled));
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

    void set_side_button_commands(luil::ui_element& element)
    {
        element.set_action(luil::ui_trigger::back_click, luil::make_message_action(run_command_intent { std::u8string { command_ids::back } }));
        element.set_action(luil::ui_trigger::forward_click, luil::make_message_action(run_command_intent { std::u8string { command_ids::forward } }));
    }

    void set_caption_glyph(luil::dialog_caption_config& caption, const char32_t glyph)
    {
        caption.glyph = glyph;
        caption.glyph_color = [](const luil::ui_color_palette& palette) { return palette.secondary_foreground; };
    }

    std::unique_ptr<luil::ui_element> make_warning_line(const std::u8string& owner, std::u8string text, const luil::edge_insets padding)
    {
        auto row { make_row(owner + u8"-row", 6.0f, padding) };
        row->add(std::make_unique<glyph_mark>(owner + u8"-glyph", luil::codicons::icon_warning, 13.0f
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
            ), { .length = 16.0f, .cross_length = 16.0f }
        );
        luil::label_config config {};
        config.text = std::move(text);
        config.font_size = 12.0f;
        config.color = luil::label_color_role::primary;
        row->add(std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, owner }, std::move(config)), { .weight = 1.0f, .minimum = 0.0f });
        return row;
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

    tool_button::tool_button(std::u8string owner, const char32_t glyph, std::u8string name, std::u8string tooltip, luil::ui_action action, const bool enabled, const std::optional<bool> pressed, const bool accent)
        : ui_element({ kind_button, std::move(owner) })
        , glyph_ { glyph }
        , name_ { std::move(name) }
        , pressed_ { pressed }
        , accent_ { accent }
    {
        set_tooltip(std::move(tooltip));
        set_cursor(button_cursor(enabled));
        set_enabled(enabled);
        if (action != nullptr)
            set_action(luil::ui_trigger::left_click, std::move(action));
    }

    void tool_button::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    void tool_button::draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const
    {
        const luil::rect_f box { bounds() };
        const float scale { context.scale };
        const bool pressed { pressed_.value_or(false) };
        // 켜진 토글은 중립 눌림 바탕 + 본문색 글리프다(시안 `.ib.on` = 눌림 회색 바탕, 글자색). accent는 "거르는 중"처럼
        // 상태를 알리는 단추(accent_)만 쓴다 — 늘 켜 두는 사이드바·패널 토글까지 accent면 메뉴 막대 줄이 강조로 가득 찬다.
        if (pressed)
        {
            const SkRect rect { SkRect::MakeXYWH(box.x, box.y, box.width, box.height) };
            context.canvas.drawRRect(SkRRect::MakeRectXY(rect, tool_corner * scale, tool_corner * scale), luil::solid_paint(context.palette.button_pressed_background));
        }
        luil::draw_hover_fill(context, box, id(), interaction, enabled(), tool_corner);
        if (context.codicon_typeface == nullptr)
            return;
        const SkFont font { sk_ref_sp(context.codicon_typeface), tool_glyph_size * scale };
        luil::ui_color color { context.palette.secondary_foreground };
        if (enabled() == false)
            color = context.palette.disabled_foreground;
        else if (accent_)
            color = context.palette.accent;
        else if (pressed)
            color = context.palette.button_hover_foreground;
        luil::draw_centered_glyph(context.canvas, glyph_, box, font, luil::solid_paint(color));
    }

    luil::access_info tool_button::accessibility() const
    {
        return { .role = luil::access_role::button, .name = name_, .checked = pressed_ };
    }

    legend_item::legend_item(std::u8string owner, const display_class kind, std::u8string name, std::u8string size, legend_state state)
        : ui_element({ kind_mark, std::move(owner) })
        , kind_ { kind }
        , name_ { std::move(name) }
        , size_ { std::move(size) }
        , clickable_ { state.action != nullptr }
        , highlighted_ { state.highlighted }
        , disabled_ { state.disabled_reason.empty() == false }
    {
        // 꺼진 칩이다(스캔 중). 단추 자리는 지키되 누를 수 없고, 툴팁으로 왜 꺼졌는지 말한다 — hit를 받아야 툴팁이 뜬다.
        if (disabled_)
        {
            clickable_ = false;
            set_enabled(false);
            set_tooltip(name_ + u8" — " + state.disabled_reason);
            return;
        }
        // 툴팁은 분류가 무엇인지와 누르는 법이다(MainV2 범례 칩의 title). 색만으로는 눌리는 것인지 알 수 없다.
        std::u8string tooltip { name_ + u8" — " + std::u8string { legend_description(kind_) } };
        if (clickable_ == false)
        {
            set_hit_opaque(false);
            set_tooltip(std::move(tooltip));
            return;
        }
        tooltip += highlighted_ ? tr(u8"legend.clear") : tr(u8"legend.highlight");
        if (state.shortcut.empty() == false)
            tooltip += u8" (" + state.shortcut + u8")";
        tooltip += tr(u8"legend.multiselect");
        set_tooltip(std::move(tooltip));
        set_cursor(luil::ui_cursor::hand);
        set_tab_stop(true);
        set_action(luil::ui_trigger::left_click, std::move(state.action));
    }

    void legend_item::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    std::optional<luil::size_f> legend_item::preferred_size(const luil::measure_context& context, const float) const
    {
        float width { legend_border + legend_padding_start + legend_chip_size + legend_chip_gap + context.text_width(name_, legend_font_size) + legend_padding_end + legend_border };
        if (size_.empty() == false)
            width += legend_size_gap + context.text_width(size_, legend_font_size);
        return luil::size_f { std::ceil(width), legend_height };
    }

    void legend_item::draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const
    {
        const luil::rect_f slot { bounds() };
        const float scale { context.scale };
        // 칩은 줄 가운데에 높이 22로 선다.
        const float height { std::min(slot.height, legend_height * scale) };
        const luil::rect_f box { slot.x, slot.y + (slot.height - height) / 2.0f, slot.width, height };
        const float radius { box.height / 2.0f };
        const SkRect pill { to_sk(box) };
        const bool high_contrast { context.theme == luil::color_theme::high_contrast };
        // 강조 중인 칩은 옅은 accent 바탕 + accent 테다. 고대비는 바탕을 칠하지 않고 테만 굵게 한다.
        if (highlighted_ && high_contrast == false)
            context.canvas.drawRRect(SkRRect::MakeRectXY(pill, radius, radius), luil::solid_paint(luil::with_alpha(context.palette.accent, legend_highlight_alpha)));
        if (clickable_)
            luil::draw_hover_fill(context, box, id(), interaction, enabled(), legend_height / 2.0f);
        SkPaint edge { luil::solid_paint(highlighted_ ? context.palette.accent : context.palette.divider) };
        edge.setStyle(SkPaint::kStroke_Style);
        edge.setStrokeWidth((highlighted_ && high_contrast ? 2.0f : 1.0f) * scale);
        edge.setAntiAlias(true);
        context.canvas.drawRRect(SkRRect::MakeRectXY(pill.makeInset(scale / 2.0f, scale / 2.0f), radius, radius), edge);

        // 견본: 크기 지도 칸과 같은 채움·테·무늬다(검토는 사선, 보호는 점선 테).
        const float chip { legend_chip_size * scale };
        const float chip_x { box.x + (legend_border + legend_padding_start) * scale };
        const SkRect chip_rect { SkRect::MakeXYWH(chip_x, box.y + (box.height - chip) / 2.0f, chip, chip) };
        draw_category_chip(context, chip_rect, kind_);

        // 이름(보조 색)과 크기(본문 색)다. 강조 밖 칩도 같은 색이다 — 읽어야 하는 글을 흐리게 하지 않는다(design.md 글자 색).
        const luil::text_block_style style { .font = { .size = legend_font_size } };
        float x { chip_x + chip + legend_chip_gap * scale };
        const float right { box.x + box.width - (legend_padding_end + legend_border) * scale };
        const SkFont font { luil::make_text_font(context, style.font) };
        const float name_width { std::min(std::max(0.0f, right - x), luil::measure_text(name_, font) + scale) };
        // 꺼진 칩은 이름·크기 모두 꺼진 색이다(StatesV2 `.lg.dis`) — 누를 수 없는 단추의 공통 모양이다.
        const luil::ui_color name_color { disabled_ ? context.palette.disabled_foreground : (highlighted_ ? context.palette.primary_foreground : context.palette.secondary_foreground) };
        luil::draw_text_block(context, name_, { x, box.y, name_width, box.height }, style, luil::solid_paint(name_color));
        x += name_width - scale + legend_size_gap * scale;
        if (size_.empty() == false && x < right)
        {
            luil::draw_text_block(context, size_, { x, box.y, right - x, box.height }, style
                , luil::solid_paint(disabled_ ? context.palette.disabled_foreground : context.palette.primary_foreground)
            );
        }
    }

    luil::access_info legend_item::accessibility() const
    {
        // 이름은 "<분류> <크기> 강조"이고 켜짐·꺼짐(Toggle)으로 강조 여부를 말한다(design.md 보조 기술 이름).
        std::u8string name { name_ };
        if (size_.empty() == false)
            name += u8" " + size_;
        if (clickable_ || disabled_)
            return { .role = luil::access_role::button, .name = tr(u8"legend.highlight_name", { { u8"name", name } }), .checked = highlighted_ };
        return { .role = luil::access_role::static_text, .name = name };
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

    key_combo::key_combo(std::u8string owner, std::vector<help_key_chord> chords)
        : ui_element({ kind_mark, std::move(owner) })
        , chords_ { std::move(chords) }
    {
        set_hit_opaque(false);
    }

    void key_combo::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    std::optional<luil::size_f> key_combo::preferred_size(const luil::measure_context& context, const float) const
    {
        const auto width_of = [&context](const std::u8string_view text) { return context.text_width(text, key_cap_font_size); };
        return luil::size_f { std::ceil(layout_key_combo(chords_, width_of, nullptr)), height() };
    }

    void key_combo::draw(luil::draw_context& context, const luil::interaction_snapshot&) const
    {
        const luil::rect_f slot { bounds() };
        const float scale { context.scale };
        const SkFont font { luil::make_text_font(context, { .size = key_cap_font_size }) };
        // 그리기와 같은 글꼴로 잰다(논리 픽셀). 배치가 준 폭보다 넓으면 앞에서부터 그리고 넘친 것은 자른다.
        const auto width_of = [&font, scale](const std::u8string_view text) { return luil::measure_text(text, font) / scale; };
        const float cap_height { std::min(slot.height, height() * scale) };
        const float top { slot.y + (slot.height - cap_height) / 2.0f };
        const float corner { key_cap_corner * scale };
        const luil::text_block_style style { .font = { .size = key_cap_font_size }, .align = luil::text_align::center };
        context.canvas.save();
        context.canvas.clipRect(to_sk(slot));
        const auto place = [&](const float x, const float width, const std::u8string_view text, const bool cap)
        {
            const luil::rect_f box { slot.x + x * scale, top, width * scale, cap_height };
            if (cap)
            {
                const SkRect rect { to_sk(box) };
                context.canvas.drawRRect(SkRRect::MakeRectXY(rect, corner, corner), luil::solid_paint(context.palette.raised_background));
                SkPaint edge { luil::solid_paint(context.palette.group_border) };
                edge.setStyle(SkPaint::kStroke_Style);
                edge.setStrokeWidth(scale);
                edge.setAntiAlias(true);
                context.canvas.drawRRect(SkRRect::MakeRectXY(rect.makeInset(scale / 2.0f, scale / 2.0f), corner, corner), edge);
            }
            luil::draw_text_block(context, text, box, style, luil::solid_paint(cap ? context.palette.primary_foreground : context.palette.secondary_foreground));
        };
        static_cast<void>(layout_key_combo(chords_, width_of, place));
        context.canvas.restore();
    }

    luil::access_info key_combo::accessibility() const
    {
        return {};
    }

    category_swatch::category_swatch(std::u8string owner, const display_class kind, const bool lock)
        : ui_element({ kind_mark, std::move(owner) })
        , kind_ { kind }
        , lock_ { lock }
    {
        set_hit_opaque(false);
    }

    void category_swatch::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    void category_swatch::draw(luil::draw_context& context, const luil::interaction_snapshot&) const
    {
        const luil::rect_f slot { bounds() };
        const float scale { context.scale };
        const float width { std::min(slot.width, swatch_width * scale) };
        const float swatch { std::min(slot.height, swatch_height * scale) };
        const SkRect rect { SkRect::MakeXYWH(slot.x, slot.y + (slot.height - swatch) / 2.0f, width, swatch) };
        draw_category_chip(context, rect, kind_);
        if (lock_ && context.codicon_typeface != nullptr)
        {
            const SkFont font { sk_ref_sp(context.codicon_typeface), swatch_lock_size * scale };
            luil::draw_centered_glyph(context.canvas, luil::codicons::icon_lock, { rect.left(), rect.top(), rect.width(), rect.height() }, font
                , luil::solid_paint(context.palette.secondary_foreground)
            );
        }
    }

    luil::access_info category_swatch::accessibility() const
    {
        return {};
    }

    void add_priority_pieces(luil::stack_element& row, const std::u8string_view owner, const std::span<const std::u8string_view> parts, const int current)
    {
        for (std::size_t index { 0 }; index < parts.size(); ++index)
        {
            const std::u8string name { std::u8string { owner } + u8"-" + std::u8string(1, static_cast<char8_t>(u8'0' + index)) };
            if (index > 0)
            {
                row.add(std::make_unique<glyph_mark>(name + u8"-arrow", luil::codicons::icon_chevron_right, 12.0f
                        , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
                    ), { .length = 12.0f, .cross_length = 16.0f }
                );
            }
            theme_color background { static_cast<int>(index) == current
                ? theme_color { [](const luil::ui_color_palette& palette, luil::color_theme) { return luil::with_alpha(palette.accent, 0.18f); } }
                : theme_color { [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.input_background; } }
            };
            row.add_fit(std::make_unique<pill_badge>(name, std::u8string { parts[index] }, std::move(background)
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.primary_foreground; }
            ));
        }
    }

    mono_box::mono_box(std::u8string owner, std::vector<mono_line> lines, const luil::text_elide elide, theme_color lead_color)
        : ui_element({ kind_mark, std::move(owner) })
        , lines_ { std::move(lines) }
        , elide_ { elide }
        , lead_color_ { std::move(lead_color) }
    {
        for (const mono_line& line : lines_)
        {
            // 이어지는 줄은 보조 기술에 원래 한 줄로 읽힌다(나눈 것은 화면의 일이다). 끊은 자리의 공백은 앞 줄 끝에 남아 있다.
            if (joined_.empty() == false && line.continued == false)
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

    std::size_t mono_box::lines_for(const float height) noexcept
    {
        const float room { height - mono_padding_y * 2.0f };
        // 1/100 px 여유는 height_for로 잰 값을 거꾸로 넣었을 때 떠다니는 소수 오차로 한 줄을 잃지 않게 한다.
        return room <= 0.0f ? 0 : static_cast<std::size_t>((room + 0.01f) / mono_line_height);
    }

    void mono_box::set_background(const bool shown) noexcept
    {
        background_ = shown;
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
        if (background_)
            context.canvas.drawRRect(SkRRect::MakeRectXY(to_sk(box), corner, corner), luil::solid_paint(context.palette.window_background));

        context.canvas.save();
        context.canvas.clipRect(to_sk(box));
        const luil::text_block_style style { .font = { .size = mono_font_size, .face = luil::text_layout_face::code }, .elide = elide_ };
        const SkFont font { luil::make_text_font(context, style.font) };
        float y { box.y + mono_padding_y * scale };
        // 이어지는 줄은 앞 줄의 머리 폭만큼 들인다.
        float lead_indent { 0.0f };
        for (std::size_t index = 0; index < lines_.size(); ++index)
        {
            const mono_line& line { lines_[index] };
            float x { box.x + mono_padding_x * scale };
            const float right { box.x + box.width - mono_padding_x * scale };
            if (line.lead.empty() == false)
            {
                // 대체 글꼴까지 따라 잰다. 고정폭 글꼴에 없는 한글("저장소")을 measureText로 재면 그린 폭보다 좁아 본문과 겹친다.
                const float lead_width { luil::measure_text(line.lead, font) };
                luil::draw_text_block(context, line.lead, { x, y, std::max(0.0f, right - x), mono_line_height * scale }, style
                    , luil::solid_paint(pick(lead_color_, context, context.palette.accent))
                );
                lead_indent = lead_width + mono_lead_gap * scale;
                x += lead_indent;
            }
            else if (line.continued)
            {
                x += lead_indent;
            }
            else
            {
                lead_indent = 0.0f;
            }
            // 나눈 줄 끝에 남긴 공백은 그리지 않는다. 재면 폭을 넘어 줄임표가 붙는다.
            std::u8string_view text { line.text };
            while (text.empty() == false && text.back() == u8' ')
                text.remove_suffix(1);
            luil::draw_text_block(context, text, { x, y, std::max(0.0f, right - x), mono_line_height * scale }, style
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

    std::unique_ptr<luil::ui_element> make_class_badge(std::u8string owner, const display_class kind, const confidence grade)
    {
        std::u8string text { std::u8string { display_class_name(kind) } + u8" " + std::u8string { confidence_letter(grade) } };
        if (kind == display_class::certain)
        {
            return std::make_unique<pill_badge>(std::move(owner), std::move(text)
                , [](const luil::ui_color_palette& palette, const luil::color_theme theme) { return certain_badge_background(theme, palette); }
                , [](const luil::ui_color_palette& palette, const luil::color_theme theme) { return certain_badge_foreground(theme, palette); }
            );
        }
        return make_neutral_badge(std::move(owner), std::move(text));
    }

    std::unique_ptr<luil::ui_element> make_cost_badge(std::u8string owner, const regen_cost cost)
    {
        std::u8string text { std::u8string { regen_cost_name(cost) } + u8" " + std::u8string { regen_cost_label(cost) } };
        if (cost == regen_cost::r2_redownload)
        {
            return std::make_unique<pill_badge>(std::move(owner), std::move(text)
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return luil::with_alpha(palette.warning_accent, 0.2f); }
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
            );
        }
        return make_neutral_badge(std::move(owner), std::move(text));
    }

    std::unique_ptr<luil::ui_element> make_neutral_badge(std::u8string owner, std::u8string text)
    {
        return std::make_unique<pill_badge>(std::move(owner), std::move(text)
            , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.input_background; }
            , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
        );
    }

    mono_text::mono_text(std::u8string owner, std::u8string text, const float size, theme_color color, const luil::text_elide elide)
        : ui_element({ kind_label, std::move(owner) })
        , text_ { std::move(text) }
        , size_ { size }
        , color_ { std::move(color) }
        , elide_ { elide }
    {
        set_hit_opaque(false);
    }

    void mono_text::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
    }

    std::vector<mono_line> wrap_mono_lines(const std::vector<mono_line>& lines, const float box_width)
    {
        std::vector<mono_line> wrapped {};
        const float inner { box_width - mono_padding_x * 2.0f };
        for (const mono_line& line : lines)
        {
            const float lead { line.lead.empty() ? 0.0f : mono_text_width(line.lead, mono_font_size) + mono_lead_gap };
            const float room { inner - lead };
            // 자리가 너무 좁으면(패널을 최소로 줄임) 나누지 않고 줄임표에 맡긴다. 한 글자씩 세로로 흐르면 읽을 수 없다.
            if (room < mono_font_size * 8.0f || mono_text_width(line.text, mono_font_size) <= room)
            {
                wrapped.push_back(line);
                continue;
            }
            std::u8string_view rest { line.text };
            bool first { true };
            while (rest.empty() == false)
            {
                // 한 줄은 두 줄까지만 흐른다(design.md). 둘째 줄에 남은 것을 모두 두면 그리는 쪽이 끝을 줄임표로 줄인다.
                if (first == false)
                {
                    wrapped.push_back({ .text = std::u8string { rest }, .continued = true });
                    break;
                }
                // 코드 포인트 단위로 자리에 드는 만큼 센다. mono_text_width의 끝 여유(2)는 한 번만 넣는다.
                float width { 2.0f };
                std::size_t fit { 0 };
                std::size_t soft { 0 };
                std::size_t index { 0 };
                while (index < rest.size())
                {
                    const auto byte { static_cast<unsigned char>(rest[index]) };
                    std::size_t length { 1 };
                    if (byte >= 0xF0u)
                        length = 4;
                    else if (byte >= 0xE0u)
                        length = 3;
                    else if (byte >= 0xC0u)
                        length = 2;
                    length = std::min(length, rest.size() - index);
                    const float advance { byte < 0x80u ? mono_font_size * 0.6f : mono_font_size };
                    if (width + advance > room && fit > 0)
                        break;
                    width += advance;
                    index += length;
                    fit = index;
                    const std::u8string_view unit { rest.substr(index - length, length) };
                    if (unit == u8" " || unit == u8"\\" || unit == u8"," || unit == u8"·" || unit == u8"/")
                        soft = index;
                }
                // 끝까지 들었으면 남은 것이 한 줄이다. 아니면 끊을 자리(공백·구분자 뒤)가 줄의 절반을 넘으면 거기서 끊는다.
                std::size_t cut { fit };
                if (fit < rest.size() && soft > fit / 2)
                    cut = soft;
                // 끊은 자리의 공백은 앞 줄 끝에 남긴다(그려도 보이지 않는다). 이은 줄을 붙이면 원래 글 그대로라
                // 보조 기술이 읽는 이름(joined_)에 없던 공백이 끼지 않는다.
                while (cut < rest.size() && rest[cut] == u8' ')
                    ++cut;
                wrapped.push_back({ .lead = first ? line.lead : std::u8string {}, .text = std::u8string { rest.substr(0, cut) }, .continued = first == false });
                rest.remove_prefix(cut);
                first = false;
            }
        }
        return wrapped;
    }

    float mono_text_width(const std::u8string_view text, const float size) noexcept
    {
        float width { 0.0f };
        for (const char8_t unit : text)
        {
            const auto byte { static_cast<unsigned char>(unit) };
            if (byte < 0x80u)
                width += size * 0.6f;
            else if ((byte & 0xC0u) == 0xC0u)
                width += size;
        }
        return std::ceil(width) + 2.0f;
    }

    std::optional<luil::size_f> mono_text::preferred_size(const luil::measure_context&, float) const
    {
        return luil::size_f { mono_text_width(text_, size_), size_ + 6.0f };
    }

    void mono_text::draw(luil::draw_context& context, const luil::interaction_snapshot&) const
    {
        luil::draw_text_block(context, text_, bounds()
            , { .font = { .size = size_, .face = luil::text_layout_face::code }, .elide = elide_ }
            , luil::solid_paint(pick(color_, context, context.palette.primary_foreground))
        );
    }

    luil::access_info mono_text::accessibility() const
    {
        return { .role = luil::access_role::static_text, .name = text_ };
    }

    colored_text::colored_text(
        luil::ui_element_id id
        , std::u8string text
        , const float size
        , const luil::text_align align
        , theme_color color
        , const luil::font_weight weight
        , const luil::text_elide elide
    )
        : ui_element(std::move(id))
        , text_ { std::move(text) }
        , size_ { size }
        , align_ { align }
        , color_ { std::move(color) }
        , weight_ { weight }
        , elide_ { elide }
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
        luil::draw_text_block(context, text_, text_box, { .font = { .size = size_, .weight = weight_ }, .align = align_, .elide = elide_ }
            , luil::solid_paint(pick(color_, context, context.palette.primary_foreground))
        );
    }

    luil::access_info colored_text::accessibility() const
    {
        return { .role = luil::access_role::static_text, .name = text_ };
    }

    void draw_path_line(
        luil::draw_context& context
        , const std::u8string_view head
        , const std::u8string_view path
        , const std::u8string_view tail
        , const luil::rect_f& box
        , const luil::text_font& font
        , const luil::ui_color color
        , const float path_minimum
    )
    {
        const SkPaint paint { luil::solid_paint(color) };
        const luil::text_block_style plain { .font = font };
        const luil::text_block_style middle { .font = font, .elide = luil::text_elide::middle };
        std::u8string whole { head };
        whole += path;
        whole += tail;
        const SkFont measured { luil::make_text_font(context, font) };
        if (path.empty() || luil::measure_text(whole, measured) <= box.width)
        {
            luil::draw_text_block(context, whole, box, middle, paint);
            return;
        }
        const float head_width { luil::measure_text(head, measured) };
        const float tail_width { luil::measure_text(tail, measured) };
        const float room { box.width - head_width - tail_width };
        if (room < path_minimum * context.scale)
        {
            luil::draw_text_block(context, whole, box, middle, paint);
            return;
        }
        if (head.empty() == false)
            luil::draw_text_block(context, head, box, plain, paint);
        // 뒤 글은 줄인 경로의 바로 뒤에 잇는다. 줄인 경로는 room보다 조금 좁을 수 있어 자리 끝에 붙이면 틈이 생긴다.
        const luil::rect_f drawn { luil::draw_text_block(context, path, { box.x + head_width, box.y, room, box.height }, middle, paint) };
        if (tail.empty())
            return;
        const float right { drawn.x + drawn.width };
        luil::draw_text_block(context, tail, { right, box.y, std::max(0.0f, box.x + box.width - right), box.height }, plain, paint);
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
            , luil::solid_paint(dimmed_ ? context.palette.secondary_foreground : context.palette.primary_foreground)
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
