#include "presentation/views/welcome_view.h"

#include "domain/size_format.h"
#include "domain/text_catalog.h"
#include "presentation/app_style.h"
#include "presentation/commands.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/ui/app_icon.h"
#include "presentation/views/main_view.h"
#include "presentation/views/view_parts.h"
#include "presentation/workspace_groups.h"

#include "luil/generated/codicons.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/text_block.h"
#include "luil/ui/virtual_list_element.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathEffect.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRect.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkTypeface.h"
#include "include/effects/SkDashPathEffect.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <string>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 본문 자리의 치수다(논리 픽셀, docs/design.md 시작 화면 표).
        constexpr float content_max_width { 920.0f };
        constexpr float side_margin { 24.0f };
        constexpr float top_margin { 44.0f };
        constexpr float bottom_margin { 24.0f };
        constexpr float app_title_height { 60.0f };
        constexpr float description_height { 20.0f };
        constexpr float header_height { app_title_height + description_height };
        constexpr float app_icon_size { 72.0f };
        constexpr float actions_gap { 24.0f };
        constexpr float action_height { 40.0f };
        constexpr float action_maximum_width { 300.0f };
        constexpr float action_spacing { 16.0f };
        constexpr float hint_gap { 6.0f };
        constexpr float hint_height { 16.0f };
        constexpr float recents_gap { 28.0f };
        constexpr float title_row_height { 28.0f };
        constexpr float column_header_height { 26.0f };
        constexpr float group_row_height { 26.0f };
        constexpr float recent_row_height { 32.0f };
        constexpr float footer_gap { 14.0f };
        constexpr float footer_height { 20.0f };
        constexpr float empty_height { 64.0f };
        // 창이 낮아도 최근 목록이 이만큼은 선다(묶음 머리 하나와 행 셋). 넘치는 것은 목록 안에서 흐른다.
        constexpr float list_minimum_height { group_row_height + recent_row_height * 3.0f };

        // 최근 행의 열이다(왼쪽부터). 경로 열만 남는 폭을 갖는다.
        constexpr float column_icon { 32.0f };
        constexpr float column_name { 190.0f };
        constexpr float column_size { 84.0f };
        constexpr float column_artifact { 180.0f };
        constexpr float column_date { 110.0f };
        constexpr float column_buttons { 60.0f };
        constexpr float column_padding { 8.0f };
        constexpr float artifact_bar_width { 64.0f };
        constexpr float artifact_bar_height { 4.0f };
        constexpr float artifact_bar_gap { 8.0f };
        constexpr float row_button_size { 22.0f };
        constexpr float row_button_gap { 4.0f };
        constexpr float badge_height { 16.0f };
        constexpr float badge_padding { 6.0f };
        constexpr float badge_gap { 6.0f };
        constexpr float drop_zone_corner { 4.0f };
        constexpr float drop_zone_dash { 4.0f };

        [[nodiscard]] SkRect to_sk(const luil::rect_f& box) noexcept
        {
            return SkRect::MakeXYWH(box.x, box.y, box.width, box.height);
        }

        // 열의 왼쪽 끝(물리 픽셀)이다. 머리글 줄과 행이 같은 값을 쓰므로 둘의 열이 맞는다.
        struct recent_columns
        {
            float icon { 0.0f };
            float name { 0.0f };
            float path { 0.0f };
            float path_width { 0.0f };
            float size { 0.0f };
            float artifact { 0.0f };
            float date { 0.0f };
            float buttons { 0.0f };
        };

        [[nodiscard]] recent_columns columns_for(const luil::rect_f& box, const float scale) noexcept
        {
            const float fixed { (column_icon + column_name + column_size + column_artifact + column_date + column_buttons) * scale };
            recent_columns columns {};
            columns.icon = box.x;
            columns.name = columns.icon + column_icon * scale;
            columns.path = columns.name + column_name * scale;
            columns.path_width = std::max(0.0f, box.width - fixed);
            columns.size = columns.path + columns.path_width;
            columns.artifact = columns.size + column_size * scale;
            columns.date = columns.artifact + column_artifact * scale;
            columns.buttons = columns.date + column_date * scale;
            return columns;
        }

        // 칸 하나에 한 줄 글을 놓는다. 칸 양옆에 column_padding을 둔다.
        void draw_cell_text(
            luil::draw_context& context
            , const std::u8string_view text
            , const float left
            , const float width
            , const luil::rect_f& row
            , const luil::text_font& font
            , const luil::ui_color color
            , const luil::text_align align = luil::text_align::start
            , const luil::text_elide elide = luil::text_elide::end
        )
        {
            const float padding { column_padding * context.scale };
            const float inner { width - padding * 2.0f };
            if (inner <= 0.0f || text.empty())
                return;
            luil::draw_text_block(context, text, { left + padding, row.y, inner, row.height }
                , { .font = font, .align = align, .elide = elide }
                , luil::solid_paint(color)
            );
        }

    }

    recent_row_model make_recent_row_model(const app_state& state, const recent_workspace& recent, const std::chrono::system_clock::time_point now)
    {
        recent_row_model model {};
        model.path = recent.path;
        model.name = leaf_name(recent.path);
        model.folder = recent.mode == open_mode::folder_of_workspaces;
        model.missing = state.missing_recents.contains(recent.path);
        model.scanned = recent.total_bytes > 0;
        model.pinned = recent.pinned;
        if (model.folder)
            model.badge = recent.workspace_count > 0 ? tr(u8"menu.workspace_count", { { u8"count", format_count(recent.workspace_count) } }) : tr(u8"menu.multiple_workspaces");
        // 폴더가 없어진 곳의 지난 크기는 이제 맞지 않는다. 크기는 "—"이고 산출물 칸은 그 사실을 말한다(WelcomeV2).
        model.size = model.scanned && model.missing == false ? format_bytes(recent.total_bytes) : std::u8string { u8"—" };
        if (model.missing)
        {
            model.artifact = tr(u8"welcome.missing");
        }
        else if (model.scanned)
        {
            model.artifact = format_bytes(recent.artifact_bytes) + u8" · " + percent_text(recent.artifact_bytes, recent.total_bytes);
            model.fraction = std::clamp(static_cast<float>(static_cast<double>(recent.artifact_bytes) / static_cast<double>(recent.total_bytes)), 0.0f, 1.0f);
        }
        else
        {
            model.artifact = tr(u8"welcome.not_scanned");
        }
        model.date = recent_date_text(recent.last_opened, now);
        return model;
    }

    namespace {
        // 목록 행의 이름이다(UIA Name, 글자 탐색). 이름으로 시작해야 글자 탐색이 맞는다.
        [[nodiscard]] std::u8string row_label(const recent_row_model& model)
        {
            std::u8string label { model.name };
            if (model.pinned)
                label += tr(u8"welcome.pinned_status");
            if (model.missing)
                label += tr(u8"welcome.missing_status");
            if (model.badge.empty() == false)
                label += u8", " + model.badge;
            label += u8", " + model.path;
            return label;
        }

        // 최근 행의 내용이다: 아이콘·이름(배지)·경로·마지막 크기·산출물 막대·연 날짜. 단추 열은 비워 둔다(단추는 형제 요소다).
        //  - 누를 수 없다. 누름은 그 아래의 목록 행이 받는다(열기).
        class recent_row_view final : public luil::ui_element
        {
        public:
            explicit recent_row_view(recent_row_model model)
                : ui_element({ kind_cell, u8"recent-row-view" })
                , model_ { std::move(model) }
            {
                set_hit_opaque(false);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const float scale { context.scale };
                const luil::rect_f box { bounds() };
                const recent_columns columns { columns_for(box, scale) };
                const luil::ui_color_palette& palette { context.palette };
                // 읽어야 하는 글은 보조 색까지만 쓴다(design.md 글자 색). 폴더가 없어진 곳도 흐리게 하지 않고 굵기·글리프로 말한다.
                const luil::ui_color quiet { palette.secondary_foreground };

                if (context.codicon_typeface != nullptr)
                {
                    const char32_t glyph { model_.folder ? luil::codicons::icon_folder_library : luil::codicons::icon_root_folder };
                    const SkFont font { sk_ref_sp(context.codicon_typeface), 16.0f * scale };
                    luil::draw_centered_glyph(context.canvas, glyph, { columns.icon, box.y, column_icon * scale, box.height }, font, luil::solid_paint(quiet));
                }

                // 이름 칸: 이름(굵게) 바로 뒤에 폴더 열기의 "작업 영역 N개" 배지를 둔다(WelcomeV2). 폴더가 없어진 곳은 굵게 하지 않는다.
                const luil::text_block_style name_style { .font = { .size = 12.0f, .weight = model_.missing ? luil::font_weight::regular : luil::font_weight::bold } };
                const float name_left { columns.name + column_padding * scale };
                const float name_right { columns.name + column_name * scale - column_padding * scale };
                float badge_width { 0.0f };
                const luil::text_block_style badge_style { .font = { .size = 11.0f } };
                const float badge_pad { badge_padding * scale };
                if (model_.badge.empty() == false)
                {
                    // 글 폭은 그려서 잰다. SkFont::measureText는 첫 글꼴로만 재므로 대체 글꼴로 그리는 한글을 좁게 잰다.
                    const luil::rect_f measured { luil::draw_text_block(context, model_.badge, { name_left, box.y, std::max(0.0f, name_right - name_left), box.height }, badge_style, luil::solid_paint(luil::ui_color { 0 })) };
                    badge_width = measured.width + badge_pad * 2.0f;
                }
                // 이름이 먼저 자리를 잡되 배지가 설 폭은 남긴다. 그래도 모자라면 배지를 그리지 않는다(이름은 줄여 둔다).
                const float badge_room { badge_width > 0.0f ? badge_width + badge_gap * scale : 0.0f };
                const float name_room { std::max(0.0f, name_right - name_left - badge_room) };
                const bool show_badge { badge_width > 0.0f && name_room >= 48.0f * scale };
                const luil::rect_f name_drawn {
                    luil::draw_text_block(context, model_.name, { name_left, box.y, show_badge ? name_room : std::max(0.0f, name_right - name_left), box.height }
                        , name_style, luil::solid_paint(model_.missing ? palette.secondary_foreground : palette.primary_foreground)
                    )
                };
                if (show_badge)
                {
                    const float badge_h { badge_height * scale };
                    const float badge_x { name_drawn.x + name_drawn.width + badge_gap * scale };
                    const luil::rect_f badge { badge_x, box.y + (box.height - badge_h) / 2.0f, std::min(badge_width, name_right - badge_x), badge_h };
                    context.canvas.drawRRect(SkRRect::MakeRectXY(to_sk(badge), badge_h / 2.0f, badge_h / 2.0f), luil::solid_paint(palette.input_background));
                    luil::draw_text_block(context, model_.badge, { badge.x + badge_pad, box.y, std::max(0.0f, badge.width - badge_pad * 2.0f), box.height }
                        , badge_style, luil::solid_paint(palette.secondary_foreground)
                    );
                }

                // 경로 칸은 경로만이다(가운데를 줄인다).
                const float path_left { columns.path + column_padding * scale };
                const float path_right { columns.path + columns.path_width - column_padding * scale };
                if (path_right > path_left)
                {
                    luil::draw_text_block(context, model_.path, { path_left, box.y, path_right - path_left, box.height }
                        , { .font = { .size = 11.0f }, .elide = luil::text_elide::middle }
                        , luil::solid_paint(quiet)
                    );
                }

                draw_cell_text(context, model_.size, columns.size, column_size * scale, box, { .size = 12.0f }
                    , model_.scanned && model_.missing == false ? palette.primary_foreground : quiet
                    , luil::text_align::end
                );

                // 산출물 칸: 64×4 막대(산출물/전체) + "15.0 GB · 81%". 폴더가 없어진 곳은 막대 없이 `warning` 글리프 + "폴더를 찾을 수 없습니다"다.
                float artifact_left { columns.artifact + column_padding * scale };
                if (model_.missing)
                {
                    const float glyph { 14.0f * scale };
                    if (context.codicon_typeface != nullptr)
                    {
                        const SkFont font { sk_ref_sp(context.codicon_typeface), glyph };
                        luil::draw_centered_glyph(context.canvas, luil::codicons::icon_warning, { artifact_left, box.y, glyph, box.height }, font, luil::solid_paint(palette.warning_accent));
                    }
                    const float text_left { artifact_left + glyph + 6.0f * scale };
                    luil::draw_text_block(context, model_.artifact, { text_left, box.y, std::max(0.0f, columns.date - column_padding * scale - text_left), box.height }
                        , { .font = { .size = 11.0f } }, luil::solid_paint(palette.warning_accent)
                    );
                }
                else if (model_.shows_bar())
                {
                    const float bar_width { artifact_bar_width * scale };
                    const float bar_height { artifact_bar_height * scale };
                    const SkRect track { SkRect::MakeXYWH(artifact_left, box.y + (box.height - bar_height) / 2.0f, bar_width, bar_height) };
                    context.canvas.drawRRect(SkRRect::MakeRectXY(track, bar_height / 2.0f, bar_height / 2.0f), luil::solid_paint(palette.divider));
                    if (model_.fraction > 0.0f)
                    {
                        const SkRect fill { SkRect::MakeXYWH(track.x(), track.y(), std::max(bar_height, bar_width * model_.fraction), bar_height) };
                        context.canvas.drawRRect(SkRRect::MakeRectXY(fill, bar_height / 2.0f, bar_height / 2.0f), luil::solid_paint(palette.accent));
                    }
                    artifact_left += bar_width + artifact_bar_gap * scale - column_padding * scale;
                    draw_cell_text(context, model_.artifact, artifact_left, columns.date - artifact_left, box, { .size = 11.0f }, quiet);
                }
                else
                {
                    artifact_left -= column_padding * scale;
                    draw_cell_text(context, model_.artifact, artifact_left, columns.date - artifact_left, box, { .size = 11.0f }, quiet);
                }

                draw_cell_text(context, model_.date, columns.date, column_date * scale, box, { .size = 11.0f }, quiet);
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                // 행(목록 항목)의 이름이 이미 모두 말한다. 같은 말을 두 번 읽지 않게 이 요소는 접는다.
                return {};
            }

        private:
            recent_row_model model_ {};
        };

        // 행 끝의 고정·빼기 단추다. 행에 포인터가 있거나 목록 커서가 그 행에 설 때만 그린다(늘 tree에는 있다).
        //  - `always`면 늘 그린다: 고정한 행의 고정 표시, 폴더가 없어진 행의 빼기.
        //  - 같은 행의 형제 단추에 포인터가 있어도 행에 있는 것으로 본다(`group`).
        class row_button final : public luil::ui_element
        {
        public:
            row_button(std::u8string owner, const char32_t glyph, std::u8string name, luil::ui_action action, std::vector<luil::ui_element_id> group, const bool cursor_row, const bool always, const bool accent)
                : ui_element({ kind_button, std::move(owner) })
                , glyph_ { glyph }
                , name_ { std::move(name) }
                , group_ { std::move(group) }
                , cursor_row_ { cursor_row }
                , always_ { always }
                , accent_ { accent }
            {
                set_tooltip(name_);
                set_cursor(luil::ui_cursor::hand);
                set_action(luil::ui_trigger::left_click, std::move(action));
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                const bool self_hovered { interaction.hovered == id() };
                const bool row_hovered { std::ranges::find(group_, interaction.hovered) != group_.end() };
                const bool keyboard { cursor_row_ && interaction.focused == luil::ui_element_id { luil::ui_element_kind::virtual_list, std::u8string { recent_list_owner } } };
                if (always_ == false && self_hovered == false && row_hovered == false && keyboard == false && interaction.focused != id())
                    return;

                const float scale { context.scale };
                const luil::rect_f box { bounds() };
                if (interaction.pressed == id() || self_hovered)
                {
                    const luil::ui_color fill { interaction.pressed == id() ? context.palette.button_pressed_background : context.palette.button_hover_background };
                    context.canvas.drawRRect(SkRRect::MakeRectXY(to_sk(box), 3.0f * scale, 3.0f * scale), luil::solid_paint(fill));
                }
                if (context.codicon_typeface == nullptr)
                    return;
                const SkFont font { sk_ref_sp(context.codicon_typeface), 14.0f * scale };
                luil::draw_centered_glyph(context.canvas, glyph_, box, font
                    , luil::solid_paint(accent_ ? context.palette.accent : (self_hovered ? context.palette.primary_foreground : context.palette.secondary_foreground))
                );
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::button, .name = name_ };
            }

        private:
            char32_t glyph_ { 0 };
            std::u8string name_ {};
            std::vector<luil::ui_element_id> group_ {};
            bool cursor_row_ { false };
            bool always_ { false };
            bool accent_ { false };
        };

        // 목록 위의 머리글 줄이다. 열 자리는 행과 같은 계산이다(`columns_for`). 아래에 1px 구분선을 긋는다.
        class recent_header_row final : public luil::ui_element
        {
        public:
            recent_header_row()
                : ui_element({ kind_cell, u8"welcome-recent-header" })
            {
                set_hit_opaque(false);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const float scale { context.scale };
                const luil::rect_f box { bounds() };
                const recent_columns columns { columns_for(box, scale) };
                const luil::text_font font { .size = 11.0f };
                const luil::ui_color color { context.palette.secondary_foreground };
                draw_cell_text(context, tr(u8"welcome.name"), columns.name, column_name * scale, box, font, color);
                draw_cell_text(context, tr(u8"welcome.path"), columns.path, columns.path_width, box, font, color);
                draw_cell_text(context, tr(u8"welcome.size"), columns.size, column_size * scale, box, font, color, luil::text_align::end);
                draw_cell_text(context, tr(u8"welcome.artifact"), columns.artifact, column_artifact * scale, box, font, color);
                draw_cell_text(context, tr(u8"welcome.opened"), columns.date, column_date * scale, box, font, color);
                context.canvas.drawRect(SkRect::MakeXYWH(box.x, box.y + box.height - scale, box.width, scale), luil::solid_paint(context.palette.divider));
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::static_text, .name = tr(u8"welcome.columns") };
            }
        };

        // 끌어 놓기 안내 칸이다. 점선 테두리 안에 글리프와 안내 글을 둔다. 폴더를 끄는 동안은 테두리를 강조색으로 그린다.
        //  - 받는 것은 이 칸이 아니라 시작 화면 전체다(`make_folder_drop_target`). 칸은 "여기에도 놓을 수 있다"를 보일 뿐이다.
        class drop_zone final : public luil::ui_element
        {
        public:
            drop_zone()
                : ui_element({ kind_mark, u8"welcome-drop-zone" })
            {
                set_hit_opaque(false);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                const float scale { context.scale };
                const luil::rect_f box { bounds() };
                const bool dragging { interaction.drag.has_value() && interaction.drag->payload.files.empty() == false };
                SkPaint border { luil::solid_paint(dragging ? context.palette.accent : quiet_border(context.palette, context.theme)) };
                border.setStyle(SkPaint::kStroke_Style);
                border.setStrokeWidth(scale);
                border.setAntiAlias(true);
                const std::array<SkScalar, 2> intervals { drop_zone_dash * scale, drop_zone_dash * scale };
                border.setPathEffect(SkDashPathEffect::Make({ intervals.data(), intervals.size() }, 0.0f));
                const float inset { scale * 0.5f };
                const SkRect shape { SkRect::MakeXYWH(box.x + inset, box.y + inset, box.width - scale, box.height - scale) };
                if (dragging)
                    context.canvas.drawRRect(SkRRect::MakeRectXY(shape, drop_zone_corner * scale, drop_zone_corner * scale), luil::solid_paint(context.palette.drop_target_background));
                context.canvas.drawRRect(SkRRect::MakeRectXY(shape, drop_zone_corner * scale, drop_zone_corner * scale), border);

                const float glyph_size { 16.0f * scale };
                const float padding { 12.0f * scale };
                if (context.codicon_typeface != nullptr)
                {
                    const SkFont font { sk_ref_sp(context.codicon_typeface), glyph_size };
                    luil::draw_centered_glyph(context.canvas, luil::codicons::icon_inbox, { box.x + padding, box.y, glyph_size, box.height }, font
                        , luil::solid_paint(context.palette.secondary_foreground)
                    );
                }
                const float text_left { box.x + padding + glyph_size + 8.0f * scale };
                luil::draw_text_block(context, text(), { text_left, box.y, std::max(0.0f, box.x + box.width - padding - text_left), box.height }
                    , { .font = { .size = 12.0f } }
                    , luil::solid_paint(context.palette.secondary_foreground)
                );
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::static_text, .name = std::u8string { text() } };
            }

        private:
            [[nodiscard]] static std::u8string_view text() noexcept
            {
                return tr(u8"welcome.drop");
            }
        };

        // 주 동작 아래의 한 줄: 보조 글 + 끝에 단축키(본문 색).
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_action_hint(std::u8string owner, std::u8string text, std::u8string shortcut)
        {
            auto row { make_row(owner + u8"-row", 6.0f) };
            row->add_fit(make_label(owner, std::move(text), 11.0f, luil::label_color_role::dim));
            if (shortcut.empty() == false)
                row->add_fit(make_label(owner + u8"-shortcut", std::move(shortcut), 11.0f, luil::label_color_role::primary));
            row->add_flexible_gap();
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_action_column(std::u8string owner, std::unique_ptr<luil::ui_element> top, std::unique_ptr<luil::ui_element> hint)
        {
            auto column { make_column(std::move(owner), 0.0f) };
            column->add(std::move(top), action_height);
            column->add_gap(hint_gap);
            column->add(std::move(hint), hint_height);
            return column;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_header(const float width)
        {
            auto row { make_row(u8"welcome-header", 12.0f) };
            row->add(make_app_icon(u8"welcome-icon"), { .length = app_icon_size, .cross_length = app_icon_size });
            auto names { make_column(u8"welcome-names", 0.0f) };
            names->add(make_app_title(u8"welcome-title", title_surface::window), { .length = app_title_height, .cross_length = app_title_width(app_title_height) });
            names->add(make_label(u8"welcome-description", tr(u8"app.description"), 12.0f, luil::label_color_role::dim), description_height);
            row->add_flexible(std::move(names));

            // 오른쪽 아래의 단추와 폭을 맞춘다. 폴더를 놓는 동작은 시작 화면 전체에서 받는다.
            const float drop_width { std::max(0.0f, (width - action_spacing * 2.0f) / 3.0f) };
            row->add(make_action_column(u8"welcome-drop-column"
                    , std::make_unique<drop_zone>()
                    , make_action_hint(u8"welcome-drop-hint", tr(u8"welcome.drop_hint"), {})
                ), { .length = drop_width, .cross_length = action_height + hint_gap + hint_height }
            );
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_actions()
        {
            auto row { make_row(u8"welcome-actions", action_spacing) };
            row->add(make_action_column(u8"welcome-open-column"
                    , make_text_button(u8"welcome-open", tr(u8"menu.open"), luil::text_button_visual::accent, luil::codicons::icon_folder_opened
                        , luil::make_message_action(run_command_intent { std::u8string { command_ids::open } }), true, true
                    )
                    , make_action_hint(u8"welcome-open-hint", tr(u8"welcome.open_hint"), u8"Ctrl+O")
                ), { .weight = 1.0f, .cross_length = action_height + hint_gap + hint_height, .maximum = action_maximum_width }
            );
            row->add(make_action_column(u8"welcome-cleanup-column"
                    , make_text_button(u8"welcome-cleanup-locations", tr(u8"locations.command"), luil::text_button_visual::normal, luil::codicons::icon_sparkle
                        , luil::make_message_action(run_command_intent { .id = std::u8string { command_ids::cleanup_locations }, .origin = { kind_button, u8"welcome-cleanup-locations" } })
                    )
                    , make_action_hint(u8"welcome-cleanup-hint", tr(u8"locations.hint"), {})
                ), { .weight = 1.0f, .cross_length = action_height + hint_gap + hint_height, .maximum = action_maximum_width }
            );
            row->add(make_action_column(u8"welcome-open-folder-column"
                    , make_text_button(u8"welcome-open-folder", tr(u8"menu.open_folder"), luil::text_button_visual::normal, luil::codicons::icon_folder_library
                        , luil::make_message_action(run_command_intent { std::u8string { command_ids::open_folder } })
                    )
                    , make_action_hint(u8"welcome-open-folder-hint", tr(u8"welcome.open_folder_hint"), u8"Ctrl+Shift+O")
                ), { .weight = 1.0f, .cross_length = action_height + hint_gap + hint_height }
            );
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_recents_title(const app_state& state)
        {
            auto row { make_row(u8"welcome-recents-title", 8.0f) };
            row->add_fit(make_label(u8"welcome-recents-heading", tr(u8"menu.recent"), 13.0f, luil::label_color_role::primary, luil::font_weight::bold));
            if (state.settings.recents.empty() == false)
                row->add_fit(make_label(u8"welcome-recents-count", tr(u8"welcome.recent_count", { { u8"count", format_count(state.settings.recents.size()) } }), 11.0f, luil::label_color_role::dim));
            row->add_flexible_gap();
            if (state.settings.recents.empty() == false)
            {
                const command_status clear { evaluate_command(state, command_ids::recent_clear) };
                auto button {
                    make_text_button(u8"welcome-recents-clear", tr(u8"menu.recent_clear"), luil::text_button_visual::link, 0
                        , luil::make_message_action(run_command_intent { std::u8string { command_ids::recent_clear } }), clear.enabled
                    )
                };
                button->set_tooltip(clear.enabled ? tr(u8"welcome.clear_hint") : clear.reason);
                row->add_fit(std::move(button));
            }
            return row;
        }

        // 빈 상태다: 목록 자리에 문구 두 줄만 둔다(삽화를 두지 않는다).
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_empty_recents()
        {
            const auto centered = [](std::u8string owner, std::u8string text, const float size, const luil::label_color_role role, const luil::font_weight weight)
            {
                luil::label_config label {};
                label.text = std::move(text);
                label.font_size = size;
                label.weight = weight;
                label.align = luil::text_align::center;
                label.color = role;
                auto element { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, std::move(owner) }, std::move(label)) };
                element->set_hit_opaque(false);
                return element;
            };
            auto column { make_column(u8"welcome-recents-empty", 4.0f, luil::edge_insets::symmetric(0.0f, 12.0f)) };
            column->add(centered(u8"welcome-recents-empty-title", tr(u8"welcome.no_workspaces"), 13.0f, luil::label_color_role::primary, luil::font_weight::semibold), 20.0f);
            column->add(centered(u8"welcome-recents-empty-text", tr(u8"welcome.empty_hint"), 12.0f, luil::label_color_role::dim, luil::font_weight::regular), 18.0f);
            return column;
        }

        // 목록 한 칸이다: 묶음 머리 또는 최근 행.
        struct recent_entry
        {
            bool group { false };
            bool pinned_group { false };
            recent_row_model model {};
        };

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_group_row(const bool pinned)
        {
            const std::u8string owner { pinned ? u8"welcome-group-pinned" : u8"welcome-group-recent" };
            auto row { make_row(owner, 6.0f, luil::edge_insets::symmetric(column_padding, 0.0f)) };
            row->add(std::make_unique<glyph_mark>(owner + u8"-glyph", pinned ? luil::codicons::icon_pinned : luil::codicons::icon_history, 13.0f, theme_color {})
                , { .length = 16.0f, .cross_length = 16.0f }
            );
            row->add_fit(make_label(owner + u8"-text", pinned ? tr(u8"welcome.pinned") : tr(u8"welcome.recent"), 11.0f, luil::label_color_role::dim, luil::font_weight::semibold));
            row->add_flexible_gap();
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_recent_row(const recent_row_model& model, const bool cursor_row)
        {
            const luil::ui_element_id row_id { luil::virtual_list_row_id(recent_list_owner, model.path) };
            const std::u8string pin_owner { u8"welcome-recent-pin:" + model.path };
            const std::u8string forget_owner { u8"welcome-recent-forget:" + model.path };
            const std::vector<luil::ui_element_id> group {
                row_id
                , luil::ui_element_id { kind_button, pin_owner }
                , luil::ui_element_id { kind_button, forget_owner }
            };

            auto row { make_row(u8"welcome-recent-content:" + model.path, 0.0f) };
            row->add_flexible(std::make_unique<recent_row_view>(model));
            auto buttons { make_row(u8"welcome-recent-buttons:" + model.path, row_button_gap) };
            // 폴더가 없어진 곳은 새로 고정하지 않는다(고정해 둘 까닭이 없다). 다만 이미 고정한 곳은 고정을 풀 수 있어야 한다 —
            // 풀지 못하면 "목록 지우기"에도 남아 목록에서 빼는 수밖에 없다. 자리는 비워 빼기 단추가 같은 열에 선다.
            if (model.missing && model.pinned == false)
            {
                buttons->add_gap(row_button_size);
            }
            else
            {
                buttons->add(std::make_unique<row_button>(pin_owner
                        , model.pinned ? luil::codicons::icon_pinned : luil::codicons::icon_pin
                        , model.pinned ? tr(u8"welcome.unpin") : tr(u8"welcome.pin")
                        , luil::make_message_action(pin_recent_intent { model.path, model.pinned == false })
                        , group, cursor_row, model.pinned, model.pinned
                    ), { .length = row_button_size, .cross_length = row_button_size }
                );
            }
            auto forget {
                std::make_unique<row_button>(forget_owner
                    , luil::codicons::icon_close
                    , tr(u8"welcome.remove")
                    , luil::make_message_action(forget_recent_intent { model.path })
                    , group, cursor_row, model.missing, false
                )
            };
            // 툴팁은 시안대로 키를 함께 알린다 — 목록의 Delete가 커서 행을 뺀다(make_recent_list). 접근 이름은 단추 이름 그대로다.
            forget->set_tooltip(tr(u8"welcome.remove_hint"));
            buttons->add(std::move(forget), { .length = row_button_size, .cross_length = row_button_size });
            buttons->add_flexible_gap();
            row->add(std::move(buttons), column_buttons);
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_recent_list(
            const app_state& state
            , std::vector<luil::virtual_list_item> items
            , std::shared_ptr<const std::vector<recent_entry>> entries
            , const float list_height
            , const float content_height
        )
        {
            // 키보드 커서다. 비었거나 목록에 없으면 첫 최근 항목이다(묶음 머리에 서지 않게).
            std::u8string cursor { state.recent_cursor };
            if (cursor.empty() || find_recent(state.settings, cursor) == nullptr)
                cursor = state.settings.recents.empty() ? std::u8string {} : state.settings.recents.front().path;
            const float maximum { std::max(0.0f, content_height - list_height) };

            luil::virtual_list_config config {};
            config.owner = std::u8string { recent_list_owner };
            config.items = std::move(items);
            config.cursor = cursor;
            config.row_height = recent_row_height;
            config.scroll_offset = std::min(state.recent_scroll, maximum);
            config.overscan = 2;
            config.build_row = [entries, cursor](const luil::virtual_list_item&, const std::size_t index, bool) -> std::unique_ptr<luil::ui_element>
            {
                if (index >= entries->size())
                    return nullptr;
                const recent_entry& entry { (*entries)[index] };
                if (entry.group)
                    return make_group_row(entry.pinned_group);
                return make_recent_row(entry.model, entry.model.path == cursor);
            };
            config.select = [](const std::u8string& key) { return luil::make_app_action(open_recent_intent { key }); };
            config.activate = [](const std::u8string& key) { return luil::make_app_action(open_recent_intent { key }); };
            config.move = [](const std::u8string& key) { return luil::make_app_action(recent_cursor_intent { key }); };
            config.scroll = [maximum](const float delta) { return luil::make_app_action(recent_scroll_intent { delta, maximum }); };
            config.scroll_to = [](const float offset) { return luil::make_app_action(recent_scroll_to_intent { offset }); };
            auto list { std::make_unique<luil::virtual_list_element>(std::move(config)) };
            // 보조 기술의 영역 이름이다(design.md 보조 기술 이름). 머리의 "최근 작업 영역" 글과 같다.
            list->set_access_name(tr(u8"menu.recent"));
            // Delete는 커서 항목을 목록에서 뺀다(폴더는 그대로). 수식 키가 붙은 Delete는 명령 표(Ctrl+Shift+Delete 등)의 것이다.
            list->set_key_handler([cursor](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
            {
                if (event.key != luil::key_code::delete_forward || event.control || event.shift || event.alt || cursor.empty())
                    return std::nullopt;
                return std::vector<luil::input_action> { luil::make_app_action(forget_recent_intent { cursor }) };
            });
            return list;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_footer(const app_state& state)
        {
            auto row { make_row(u8"welcome-footer", 6.0f) };
            row->add(std::make_unique<glyph_mark>(u8"welcome-footer-glyph", luil::codicons::icon_pass, 13.0f
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.accent; }
                ), { .length = 16.0f, .cross_length = 16.0f }
            );
            // 안전 원칙 한 줄이다. 도움말 ▸ 정보와 같은 글이다(후보 H도 처음 체크하므로 "확실한 것만"이라고 하지 않는다, spec 3.1).
            row->add_fit(make_label(u8"welcome-footer-text", tr(u8"help.principle"), 11.0f, luil::label_color_role::dim));
            const command_status judgment { evaluate_command(state, command_ids::judgment) };
            // 닫으면 초점이 이 링크로 돌아온다(design.md "시작 화면 링크로 열었으면 그 링크").
            auto link {
                make_text_button(u8"welcome-judgment", tr(u8"help.view_classification"), luil::text_button_visual::link, 0
                    , luil::make_message_action(open_help_intent { help_tab::judgment, { kind_button, u8"welcome-judgment" } }), judgment.enabled
                )
            };
            link->set_tooltip(judgment.enabled ? tr(u8"welcome.classification_hint") : judgment.reason);
            row->add_fit(std::move(link));
            row->add_flexible_gap();
            return row;
        }

        [[nodiscard]] std::u8string two_digits(const int value)
        {
            std::string text { std::to_string(value) };
            if (text.size() < 2)
                text.insert(text.begin(), '0');
            return std::u8string(text.begin(), text.end());
        }
    }

    std::u8string recent_date_text(const std::tm& when, const std::tm& today)
    {
        using namespace std::chrono;
        const auto day_of = [](const std::tm& value)
        {
            return sys_days { year { value.tm_year + 1900 } / month { static_cast<unsigned>(value.tm_mon + 1) } / day { static_cast<unsigned>(value.tm_mday) } };
        };
        const auto difference { (day_of(today) - day_of(when)).count() };
        if (difference == 0 || difference == 1)
        {
            const std::u8string time { two_digits(when.tm_hour) + u8":" + two_digits(when.tm_min) };
            if (difference == 0)
                return tr(u8"welcome.today", { { u8"time", time } });
            return tr(u8"welcome.yesterday", { { u8"time", time } });
        }
        const int month_number { when.tm_mon + 1 };
        if (when.tm_year == today.tm_year)
            return tr(u8"welcome.month_day", { { u8"month", month_number }, { u8"day", when.tm_mday } });
        return tr(u8"welcome.full_date", { { u8"year", when.tm_year + 1900 }, { u8"month", month_number }, { u8"day", when.tm_mday } });
    }

    std::u8string recent_date_text(const std::int64_t seconds, const std::chrono::system_clock::time_point now)
    {
        if (seconds <= 0)
            return u8"—";
        const std::time_t when_time { static_cast<std::time_t>(seconds) };
        const std::time_t now_time { std::chrono::system_clock::to_time_t(now) };
        std::tm when {};
        std::tm today {};
        if (localtime_s(&when, &when_time) != 0 || localtime_s(&today, &now_time) != 0)
            return u8"—";
        return recent_date_text(when, today);
    }

    std::unique_ptr<luil::ui_element> build_welcome_view(const app_state& state, const float width, const float height, const std::chrono::system_clock::time_point now)
    {
        const float content_width { std::max(0.0f, std::min(content_max_width, width - side_margin * 2.0f)) };
        auto column { make_column(u8"welcome-column", 0.0f) };
        column->add_gap(top_margin);
        column->add(make_header(content_width), header_height);
        column->add_gap(actions_gap);
        column->add(make_actions(), action_height + hint_gap + hint_height);
        column->add_gap(recents_gap);
        column->add(make_recents_title(state), title_row_height);

        if (state.settings.recents.empty())
        {
            column->add(make_empty_recents(), empty_height);
        }
        else
        {
            // 고정 묶음과 최근 묶음이다. 저장 순서가 이미 고정이 먼저다(saved_settings의 정렬).
            auto entries { std::make_shared<std::vector<recent_entry>>() };
            std::vector<luil::virtual_list_item> items {};
            for (const bool pinned : { true, false })
            {
                bool header { false };
                for (const recent_workspace& recent : state.settings.recents)
                {
                    if (recent.pinned != pinned)
                        continue;
                    if (header == false)
                    {
                        header = true;
                        const std::u8string_view key { pinned ? recent_group_pinned_key : recent_group_recent_key };
                        items.push_back({ .key = std::u8string { key }, .label = pinned ? tr(u8"welcome.pinned") : tr(u8"welcome.recent"), .height = group_row_height, .enabled = false });
                        entries->push_back({ .group = true, .pinned_group = pinned });
                    }
                    recent_row_model model { make_recent_row_model(state, recent, now) };
                    // 행 툴팁은 "<경로> 열기"다(시안 WelcomeV2). 고정한 행·폴더가 없어진 행도 같다 — 누르면 여는 것은 같고, 없어진
                    // 곳은 열려 할 때 알림이 말한다. 행 자신의 툴팁이라 누름을 가로채지 않고, 단추 위에서는 단추의 툴팁이 선다.
                    items.push_back({ .key = recent.path, .label = row_label(model), .height = recent_row_height, .tooltip = tr(u8"welcome.open_path", { { u8"path", model.path } }) });
                    entries->push_back({ .model = std::move(model) });
                }
            }
            const float content_height { luil::virtual_list_content_height(items, recent_row_height) };
            const float fixed {
                top_margin + header_height + actions_gap + action_height + hint_gap + hint_height + recents_gap + title_row_height
                + column_header_height + footer_gap + footer_height + bottom_margin
            };
            const float available { std::max(list_minimum_height, height - fixed) };
            const float list_height { std::min(content_height, available) };
            column->add(std::make_unique<recent_header_row>(), column_header_height);
            column->add(make_recent_list(state, std::move(items), std::move(entries), list_height, content_height), list_height);
        }
        column->add_gap(footer_gap);
        column->add(make_footer(state), footer_height);

        // 덩어리를 가로 가운데에 둔다. 폭은 920이 상한이고 창이 좁으면 양옆 여백만 남긴다.
        luil::stack_config config {};
        config.direction = luil::stack_direction::row;
        config.main_alignment = luil::stack_main_alignment::center;
        auto page { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"welcome" }, config) };
        page->add(std::move(column), { .length = content_width });
        page->set_drop_target(make_folder_drop_target());
        const std::optional<workspace_notice> settings { settings_trouble_notice(state) };
        if (state.notices.empty() && settings.has_value() == false)
            return page;

        // 사용자 규칙·예외 없이 시작한 실행이면 작업 영역을 열기 전에도 같은 경고 막대를 맨 위에 둔다. 스캔이 실패해 돌아온
        // 시작 화면이면 왜 돌아왔는지를 그 아래 정보 막대로 남긴다.
        auto frame { make_column(u8"welcome-frame", 0.0f) };
        if (settings.has_value())
            frame->add_fit(make_notice_bar(*settings));
        for (const workspace_notice& notice : state.notices)
            frame->add_fit(make_notice_bar(notice));
        frame->add_flexible(std::move(page));
        return frame;
    }
}
