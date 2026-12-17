#include "presentation/views/workspace_sidebar.h"
#include "domain/text_catalog.h"

#include "domain/size_format.h"
#include "presentation/app_style.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/views/view_parts.h"
#include "presentation/workspace_groups.h"

#include "luil/generated/codicons.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/sidebar_element.h"
#include "luil/ui/text_block.h"
#include "luil/ui/virtual_list_element.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRect.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkTypeface.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 사이드바의 치수다(논리 픽셀, docs/design.md "여러 작업 영역 메인").
        constexpr float header_height { 36.0f };
        constexpr float header_padding_x { 12.0f };
        constexpr float header_button_size { 26.0f };
        constexpr float search_height { 26.0f };
        constexpr float search_padding_x { 8.0f };
        constexpr float search_padding_bottom { 6.0f };
        constexpr float row_height { 42.0f };
        // 행의 바깥 여백과 안쪽 여백이다. 목록이 행 바탕을 그리므로 글이 바깥 + 안쪽만큼 들어선다.
        constexpr float row_margin_x { 6.0f };
        constexpr float row_padding_x { 8.0f };
        constexpr float separator_height { 9.0f };
        constexpr float separator_inset { 12.0f };
        constexpr float footer_height { 29.0f };
        constexpr float glyph_size { 14.0f };
        constexpr float glyph_gap { 6.0f };
        // 둘째 줄은 글리프 폭 + 간격만큼 들인다.
        constexpr float second_indent { 20.0f };
        constexpr float bar_width { 72.0f };
        constexpr float bar_height { 4.0f };
        constexpr float bar_minimum { 4.0f };
        constexpr float bar_gap { 8.0f };
        // 찾는 중 행의 막대 자리다. 막대 자리(72)를 다 그리면 "가장 큰 작업 영역"으로 읽혀 짧게 둔다.
        constexpr float finding_bar_width { 24.0f };
        constexpr float check_glyph_size { 12.0f };
        constexpr float name_font_size { 12.0f };
        constexpr float small_font_size { 11.0f };
        constexpr float first_line_top { 5.0f };
        constexpr float first_line_height { 16.0f };
        constexpr float second_line_top { 23.0f };
        constexpr float second_line_height { 14.0f };
        constexpr float empty_padding { 14.0f };
        // 스캔 중 크기 자리다(design.md "여러 작업 영역 메인 ▸ 스캔 중").
        constexpr std::u8string_view finding_size_text { u8"…" };

        // 행 한 줄의 값이다. "전체" 행과 작업 영역 행이 같은 모양으로 그린다.
        struct row_values
        {
            char32_t glyph { 0 };
            std::u8string name {};
            // 이름 뒤 11px 보조 글이다(종류, "전체"의 경로).
            std::u8string tag {};
            std::u8string size {};
            // 막대 길이(0~1, 가장 큰 작업 영역 기준)와 그 안의 산출물 몫(0~1)이다.
            float bar { 0.0f };
            float share { 0.0f };
            bool has_artifacts { false };
            std::u8string share_text {};
            // 체크한 크기다. 비면 "—"다.
            std::u8string checked {};
            // 스캔 중의 "찾는 중" 행이다. 크기 자리는 보조 색 "…"이고, 둘째 줄은 채우지 않은 막대 자리만 둔다 —
            // 끝나서 수치가 들어와도 행 높이·글 자리가 그대로라 목록이 출렁이지 않는다.
            bool finding { false };
        };

        // 사이드바 목록 행의 내용이다. 목록이 행 바탕·선택·초점을 그리고, 이 요소는 글·막대만 그린다.
        // 누름은 목록 행이 받도록 hit를 내준다. 툴팁은 이 요소에 달지 않고 행 자신의 것(`virtual_list_item::tooltip`, make_list)으로
        // 둔다 — 이 요소에 달면 luil이 이 요소를 hit로 삼아(ui_element::interactive) 누름이 행에 닿지 않는다. 수치는 보조 기술
        // 이름이, 경로와 후보 수는 행 툴팁이 말한다.
        class workspace_row_element final : public luil::ui_element
        {
        public:
            workspace_row_element(std::u8string owner, row_values values)
                : ui_element({ kind_mark, std::move(owner) })
                , values_ { std::move(values) }
            {
                set_hit_opaque(false);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const luil::rect_f box { bounds() };
                const float scale { context.scale };
                const float left { box.x + (row_margin_x + row_padding_x) * scale };
                const float right { box.x + box.width - (row_margin_x + row_padding_x) * scale };
                if (right <= left)
                    return;
                const luil::text_block_style bold { .font = { .size = name_font_size, .weight = luil::font_weight::semibold } };
                const luil::text_block_style regular { .font = { .size = name_font_size } };
                const luil::text_block_style small { .font = { .size = small_font_size } };
                const luil::text_block_style small_end { .font = { .size = small_font_size }, .align = luil::text_align::end };
                const luil::text_block_style regular_end { .font = { .size = name_font_size }, .align = luil::text_align::end };
                const SkFont bold_font { luil::make_text_font(context, bold.font) };
                const SkFont regular_font { luil::make_text_font(context, regular.font) };
                const SkFont small_font { luil::make_text_font(context, small.font) };
                const bool icons { context.codicon_typeface != nullptr };

                // 첫 줄: 글리프 + 이름 굵게 + 보조 글 + 오른쪽 크기.
                const float line1 { box.y + first_line_top * scale };
                const float line1_height { first_line_height * scale };
                if (icons && values_.glyph != 0)
                {
                    const SkFont glyph_font { sk_ref_sp(context.codicon_typeface), glyph_size * scale };
                    luil::draw_centered_glyph(context.canvas, values_.glyph, { left, line1, glyph_size * scale, line1_height }, glyph_font
                        , luil::solid_paint(context.palette.secondary_foreground)
                    );
                }
                const float size_width { luil::measure_text(values_.size, regular_font) + scale };
                luil::draw_text_block(context, values_.size, { right - size_width, line1, size_width, line1_height }, regular_end
                    , luil::solid_paint(values_.finding ? context.palette.secondary_foreground : context.palette.primary_foreground)
                );
                float x { left + (glyph_size + glyph_gap) * scale };
                const float text_right { right - size_width - glyph_gap * scale };
                if (text_right > x)
                {
                    const float name_width { std::min(text_right - x, luil::measure_text(values_.name, bold_font) + scale) };
                    luil::draw_text_block(context, values_.name, { x, line1, name_width, line1_height }, bold, luil::solid_paint(context.palette.primary_foreground));
                    x += name_width + glyph_gap * scale;
                    if (values_.tag.empty() == false && text_right > x)
                    {
                        // "전체" 행의 꼬리는 연 폴더 경로다. 끝을 줄이면 "C:\Users\…"만 남아 어느 폴더인지 모른다. 가운데를 줄여
                        // 드라이브와 끝 폴더 이름을 함께 남긴다(종류 꼬리 "CMake"는 짧아 줄지 않는다).
                        luil::text_block_style tag_style { small };
                        tag_style.elide = luil::text_elide::middle;
                        luil::draw_text_block(context, values_.tag, { x, line1 + scale, text_right - x, line1_height }, tag_style
                            , luil::solid_paint(context.palette.secondary_foreground)
                        );
                    }
                }

                // 둘째 줄: 막대 72×4 + "산출물 81%" + 오른쪽 체크 표시와 체크한 크기.
                const float line2 { box.y + second_line_top * scale };
                const float line2_height { second_line_height * scale };
                const float bar_left { left + second_indent * scale };
                if (values_.finding)
                {
                    // 아직 크기를 모른다. 막대가 설 자리만 옅게 둔다(길이를 말하지 않게 짧은 고정 폭, 산출물 몫·체크 글 없음).
                    const float bar_y { line2 + (line2_height - bar_height * scale) / 2.0f };
                    const float corner { bar_height * scale / 2.0f };
                    const SkRect track { SkRect::MakeXYWH(bar_left, bar_y, finding_bar_width * scale, bar_height * scale) };
                    context.canvas.drawRRect(SkRRect::MakeRectXY(track, corner, corner), luil::solid_paint(quiet_border(context.palette, context.theme)));
                    return;
                }
                float text_x { bar_left };
                if (values_.has_artifacts)
                {
                    const float length { std::max(bar_minimum, bar_width * std::clamp(values_.bar, 0.0f, 1.0f)) * scale };
                    const float bar_y { line2 + (line2_height - bar_height * scale) / 2.0f };
                    const float corner { bar_height * scale / 2.0f };
                    const SkRect track { SkRect::MakeXYWH(bar_left, bar_y, length, bar_height * scale) };
                    context.canvas.drawRRect(SkRRect::MakeRectXY(track, corner, corner), luil::solid_paint(quiet_border(context.palette, context.theme)));
                    const float filled { length * std::clamp(values_.share, 0.0f, 1.0f) };
                    if (filled > 0.0f)
                    {
                        const SkRect fill { SkRect::MakeXYWH(bar_left, bar_y, std::max(filled, corner * 2.0f), bar_height * scale) };
                        context.canvas.drawRRect(SkRRect::MakeRectXY(fill, corner, corner), luil::solid_paint(context.palette.accent));
                    }
                    text_x = bar_left + (bar_width + bar_gap) * scale;
                }
                const std::u8string checked { values_.checked.empty() ? std::u8string { u8"—" } : values_.checked };
                const float checked_width { luil::measure_text(checked, small_font) + scale };
                luil::draw_text_block(context, checked, { right - checked_width, line2, checked_width, line2_height }, small_end
                    , luil::solid_paint(values_.checked.empty() ? context.palette.secondary_foreground : context.palette.primary_foreground)
                );
                float share_right { right - checked_width - glyph_gap * scale };
                if (values_.checked.empty() == false && icons)
                {
                    const SkFont check_font { sk_ref_sp(context.codicon_typeface), check_glyph_size * scale };
                    const float glyph_left { right - checked_width - (check_glyph_size + 2.0f) * scale };
                    luil::draw_centered_glyph(context.canvas, luil::codicons::icon_check, { glyph_left, line2, check_glyph_size * scale, line2_height }, check_font
                        , luil::solid_paint(context.palette.accent)
                    );
                    share_right = glyph_left - glyph_gap * scale;
                }
                if (share_right > text_x)
                {
                    luil::draw_text_block(context, values_.share_text, { text_x, line2, share_right - text_x, line2_height }, small
                        , luil::solid_paint(context.palette.secondary_foreground)
                    );
                }
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                // 행(목록 항목)이 이름을 가진다. 내용은 장식이다.
                return {};
            }

        private:
            row_values values_ {};
        };

        // 목록의 구분선이다(1px, 좌우 12, 위아래 4).
        class separator_element final : public luil::ui_element
        {
        public:
            separator_element()
                : ui_element({ kind_mark, u8"workspace-list-separator" })
            {
                set_hit_opaque(false);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const luil::rect_f box { bounds() };
                const float scale { context.scale };
                const float y { box.y + std::floor(box.height / 2.0f) };
                context.canvas.drawRect(SkRect::MakeXYWH(box.x + separator_inset * scale, y, std::max(0.0f, box.width - separator_inset * 2.0f * scale), scale)
                    , luil::solid_paint(context.palette.divider)
                );
            }
        };

        // 아래 줄 "작업 영역 밖 N곳"이다. 누르면 크기 지도에서 그 칸들만 또렷하게 보이고, 다시 누르면 푼다.
        class outside_row_element final : public luil::ui_element
        {
        public:
            outside_row_element(std::u8string text, std::u8string size, const bool pressed, const bool enabled)
                : ui_element({ kind_button, u8"sidebar-outside" })
                , text_ { std::move(text) }
                , size_ { std::move(size) }
                , pressed_ { pressed }
            {
                set_enabled(enabled);
                if (enabled)
                {
                    set_cursor(luil::ui_cursor::hand);
                    set_action(luil::ui_trigger::left_click, luil::make_message_action(toggle_outside_emphasis_intent {}));
                    set_tooltip(pressed ? tr(u8"sidebar.clear") : tr(u8"sidebar.outside_hint"));
                }
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                const luil::rect_f box { bounds() };
                const float scale { context.scale };
                // 위 1px 경계선이다.
                context.canvas.drawRect(SkRect::MakeXYWH(box.x, box.y, box.width, scale), luil::solid_paint(context.palette.divider));
                const bool hovered { interaction.hovered == id() && enabled() };
                if (pressed_ || hovered)
                {
                    const luil::ui_color fill { pressed_ ? context.palette.active_toggle_background : context.palette.button_hover_background };
                    context.canvas.drawRect(SkRect::MakeXYWH(box.x, box.y + scale, box.width, box.height - scale), luil::solid_paint(fill));
                }
                const float left { box.x + header_padding_x * scale };
                const float right { box.x + box.width - header_padding_x * scale };
                const luil::rect_f line { left, box.y + scale, std::max(0.0f, right - left), box.height - scale };
                const luil::ui_color foreground { enabled() ? context.palette.secondary_foreground : context.palette.disabled_foreground };
                if (context.codicon_typeface != nullptr)
                {
                    const SkFont glyph_font { sk_ref_sp(context.codicon_typeface), glyph_size * scale };
                    luil::draw_centered_glyph(context.canvas, luil::codicons::icon_folder, { line.x, line.y, glyph_size * scale, line.height }, glyph_font, luil::solid_paint(foreground));
                }
                const luil::text_block_style small { .font = { .size = small_font_size } };
                const luil::text_block_style small_end { .font = { .size = small_font_size }, .align = luil::text_align::end };
                const SkFont small_font { luil::make_text_font(context, small.font) };
                const float size_width { luil::measure_text(size_, small_font) + scale };
                luil::draw_text_block(context, size_, { right - size_width, line.y, size_width, line.height }, small_end, luil::solid_paint(foreground));
                const float text_left { line.x + (glyph_size + glyph_gap) * scale };
                if (right - size_width > text_left)
                    luil::draw_text_block(context, text_, { text_left, line.y, right - size_width - text_left, line.height }, small, luil::solid_paint(foreground));
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                // 누를 때마다 켜고 끄는 단추다(토글). 고르기(selected)로 말하면 보조 기술이 누를 길을 잃는다.
                // 스캔 중의 "…"는 보조 기술이 말줄임표로 읽는다. 행과 같은 말("찾는 중")로 읽힌다.
                luil::access_info info { .role = luil::access_role::button, .name = text_ + u8", " + (size_ == finding_size_text ? std::u8string { tr(u8"sidebar.finding") } : size_) };
                info.checked = pressed_;
                return info;
            }

        private:
            std::u8string text_ {};
            std::u8string size_ {};
            bool pressed_ { false };
        };

        // 사이드바 전체를 보조 기술의 영역 하나("작업 영역 목록")로 묶는다. luil 사이드바는 이름을 받지 않는다.
        class sidebar_region final : public luil::ui_element
        {
        public:
            explicit sidebar_region(std::unique_ptr<luil::ui_element> content)
                : ui_element({ kind_layout, u8"workspace-sidebar-region" })
            {
                content_ = content.get();
                add_child(std::move(content));
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
                content_->arrange(context.for_child(context.slot));
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                draw_children(context, interaction);
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::pane, .name = tr(u8"sidebar.title") };
            }

        private:
            luil::ui_element* content_ { nullptr };
        };

        [[nodiscard]] row_values all_values(const app_state& state)
        {
            row_values values {};
            values.glyph = luil::codicons::icon_folder_library;
            values.name = tr(u8"sidebar.all");
            values.tag = state.workspace_path;
            // 다시 스캔 중에는 앞 결과의 합계가 남아 있다. 새 스캔의 행과 섞어 보이지 않는다.
            if (sidebar_finding(state))
            {
                values.size = std::u8string { finding_size_text };
                values.finding = true;
                return values;
            }
            const workspace_totals& totals { state.totals };
            values.size = format_bytes(totals.total_bytes);
            values.bar = 1.0f;
            values.has_artifacts = totals.artifact_bytes > 0;
            values.share = totals.total_bytes > 0 ? static_cast<float>(static_cast<double>(totals.artifact_bytes) / static_cast<double>(totals.total_bytes)) : 0.0f;
            values.share_text = values.has_artifacts ? tr(u8"sidebar.share") + percent_text(totals.artifact_bytes, totals.total_bytes) : std::u8string { tr(u8"sidebar.none") };
            if (totals.selected_count > 0)
                values.checked = format_bytes(totals.selected_bytes);
            return values;
        }

        [[nodiscard]] row_values workspace_values(const workspace_summary& summary, const std::uint64_t largest)
        {
            row_values values {};
            values.glyph = workspace_kind_glyph(summary.kind);
            values.name = summary.name;
            values.tag = std::u8string { workspace_kind_short(summary.kind) };
            values.size = format_bytes(summary.total_bytes);
            values.bar = largest > 0 ? static_cast<float>(static_cast<double>(summary.total_bytes) / static_cast<double>(largest)) : 0.0f;
            values.share = workspace_artifact_share(summary);
            values.has_artifacts = summary.artifact_bytes > 0;
            values.share_text = values.has_artifacts ? tr(u8"sidebar.share") + percent_text(summary.artifact_bytes, summary.total_bytes) : std::u8string { tr(u8"sidebar.none") };
            if (summary.checked_count > 0)
                values.checked = format_bytes(summary.checked_bytes);
            return values;
        }

        [[nodiscard]] row_values found_values(const found_workspace& item)
        {
            row_values values {};
            values.glyph = workspace_kind_glyph(item.kind);
            values.name = item.name;
            values.tag = std::u8string { workspace_kind_short(item.kind) };
            values.size = std::u8string { finding_size_text };
            values.finding = true;
            return values;
        }

        [[nodiscard]] std::u8string all_access_name(const app_state& state)
        {
            if (sidebar_finding(state))
                return tr(u8"sidebar.all_name") + state.workspace_path + tr(u8"sidebar.searching");
            const workspace_totals& totals { state.totals };
            std::u8string name { tr(u8"sidebar.all_name") + state.workspace_path + tr(u8"sidebar.total") + format_bytes(totals.total_bytes) };
            name += tr(u8"sidebar.artifact_size") + format_bytes(totals.artifact_bytes) + u8" " + percent_text(totals.artifact_bytes, totals.total_bytes);
            if (totals.selected_count > 0)
                name += tr(u8"sidebar.selected") + format_bytes(totals.selected_bytes);
            return name;
        }

        // 작업 영역 행의 툴팁이다(시안 WorkspacesV2): "<절대 경로> — <종류> · 후보 N개". 종류는 보조 기술 이름과 같은 긴 이름이고,
        // 후보 수는 상세 카드의 "후보 N개"와 같은 값(체크할 수 있는 행 수)이다. 후보가 없어도 "후보 0개"라 쓴다.
        [[nodiscard]] std::u8string workspace_tooltip(const app_state& state, const workspace_summary& summary)
        {
            return workspace_absolute_path(state, summary.key) + u8" — " + std::u8string { workspace_kind_long(summary.kind) }
                + tr(u8"sidebar.candidates", { { u8"count", format_count(summary.candidate_count) } })
            ;
        }

        // "전체" 행의 툴팁이다. 스캔 중에도 같다 — 고르면 모든 작업 영역을 함께 보는 것은 스캔 전후가 같다.
        [[nodiscard]] std::u8string all_tooltip(const app_state& state)
        {
            return state.workspace_path + tr(u8"sidebar.all_hint");
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_header(const app_state& state)
        {
            auto row { make_row(u8"sidebar-head", 6.0f, luil::edge_insets { .left = header_padding_x, .top = 0.0f, .right = 6.0f, .bottom = 0.0f }) };
            row->add_fit(make_label(u8"sidebar-title", tr(u8"sidebar.workspace"), 12.0f, luil::label_color_role::primary, luil::font_weight::bold));
            const bool finding { sidebar_finding(state) };
            const std::size_t count { state.overview != nullptr ? state.overview->workspaces.size() : 0 };
            std::u8string count_text { state.overview != nullptr ? format_count(count) : std::u8string { u8"—" } };
            // 스캔 중에는 지금까지 찾은 수다. 찾기 글로 거른 수가 아니라 찾은 수 전부다(끝난 뒤의 배지와 같다).
            if (finding)
                count_text = tr(u8"sidebar.progress", { { u8"count", format_count(state.progress.found.size()) } });
            auto badge { make_neutral_badge(u8"sidebar-count", std::move(count_text)) };
            auto badge_column { make_column(u8"sidebar-count-column", 0.0f) };
            badge_column->add_flexible_gap();
            badge_column->add(std::move(badge), pill_badge::height());
            badge_column->add_flexible_gap();
            row->add_fit(std::move(badge_column));
            row->add_flexible_gap();
            // 스캔 중에는 정렬 단추를 두지 않는다. 행이 찾은 차례로 서고 크기가 없어 고를 정렬이 없다 — 그 자리를 넓어진
            // 배지("찾는 중 N곳")가 쓴다. 가장 좁은 폭(200)에서도 접기 단추와 겹치지 않는다.
            if (finding == false)
            {
                const bool ready { state.overview != nullptr && count > 1 };
                row->add(make_icon_button(std::u8string { sidebar_sort_owner }, luil::codicons::icon_sort_precedence, tr(u8"sidebar.sort"), tr(u8"sidebar.sort")
                        , luil::make_message_action(sidebar_sort_menu_intent { state.sidebar_sort_open == false }), ready
                    ), { .length = header_button_size, .cross_length = header_button_size }
                );
            }
            row->add(make_icon_button(u8"sidebar-collapse", luil::codicons::icon_layout_sidebar_left, tr(u8"sidebar.collapse"), tr(u8"sidebar.collapse_hint")
                    , luil::make_message_action(run_command_intent { std::u8string { command_ids::sidebar } })
                ), { .length = header_button_size, .cross_length = header_button_size }
            );
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_search(const app_state& state)
        {
            luil::text_input_config search {};
            search.placeholder = tr(u8"sidebar.search");
            search.leading_glyph = luil::codicons::icon_search;
            luil::text_input_view search_view { luil::make_text_input_view(state.sidebar_search, state.sidebar_search_composition, target_sidebar_search) };
            // 지울 글이 있을 때만 지우기 단추를 세운다(시안 WorkspacesV2: 빈 칸에는 없다, 표·도움말 찾기 칸과 같다).
            if (search_view.displayed_text().empty() == false)
            {
                search.clear = luil::make_message_action(text_edit_intent { luil::text_edit_request { .target = target_sidebar_search, .command = luil::text::text_edit_command::clear } });
                search.clear_tooltip = tr(u8"sidebar.clear_search");
            }
            auto field { std::make_unique<luil::text_input_element>(luil::ui_element_id { kind_sidebar_search, std::u8string { sidebar_search_owner } }, std::move(search_view), std::move(search)) };
            field->set_access_name(tr(u8"sidebar.search"));
            auto column { make_column(u8"sidebar-search-row", 0.0f, luil::edge_insets { .left = search_padding_x, .top = 0.0f, .right = search_padding_x, .bottom = search_padding_bottom }) };
            column->add(std::move(field), search_height);
            return column;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_empty(std::u8string text)
        {
            auto column { make_column(u8"sidebar-empty", 0.0f, luil::edge_insets::all(empty_padding)) };
            luil::label_config label {};
            label.text = std::move(text);
            label.font_size = small_font_size;
            label.color = luil::label_color_role::dim;
            label.wrap = true;
            label.max_lines = 3;
            auto element { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"sidebar-empty-text" }, std::move(label)) };
            element->set_hit_opaque(false);
            column->add(std::move(element), 48.0f);
            column->add_flexible_gap();
            return column;
        }

        // 스캔 중의 목록이다. "전체" + 찾은 차례의 "찾는 중" 행이다. 고르면 적어 두었다가 끝나면 그 작업 영역을 고른다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_found_list(const app_state& state)
        {
            const std::vector<const found_workspace*> shown { sidebar_found_workspaces(state) };
            auto items { std::make_shared<std::vector<luil::virtual_list_item>>() };
            items->push_back({ .key = std::u8string { sidebar_all_key }, .label = all_access_name(state), .height = row_height, .tooltip = all_tooltip(state) });
            items->push_back({ .key = std::u8string { sidebar_separator_key }, .label = {}, .height = separator_height, .enabled = false });
            auto values { std::make_shared<std::vector<std::pair<row_values, std::u8string>>>() };
            for (const found_workspace* item : shown)
            {
                // 찾는 중 행에는 툴팁을 달지 않는다(시안 StatesV2). 후보 수를 아직 모르고, 끝나면 판정의 행이 툴팁과 함께 선다.
                items->push_back({ .key = item->key, .label = item->name + tr(u8"sidebar.searching"), .height = row_height });
                values->emplace_back(found_values(*item), item->key);
            }
            const auto all { std::make_shared<const row_values>(all_values(state)) };

            luil::virtual_list_config list {};
            list.owner = std::u8string { sidebar_list_owner };
            list.shared_items = items;
            list.row_height = row_height;
            // 고른 행이 앞선다. 고른 것이 없으면 다시 스캔 전의 거르기(끝나면 그대로 남는다)가 찾은 목록에 섰을 때 그 행이다.
            const std::optional<std::u8string>& pick { state.progress.pick };
            std::u8string selected { pick.value_or(state.workspace_filter) };
            const bool listed {
                selected.empty() == false
                && std::ranges::any_of(shown, [&selected](const found_workspace* item) { return item->key == selected; })
            };
            list.selected = listed ? std::move(selected) : std::u8string { sidebar_all_key };
            list.scroll_offset = state.progress.sidebar_scroll;
            list.build_row = [values, all](const luil::virtual_list_item& item, std::size_t, bool) -> std::unique_ptr<luil::ui_element>
            {
                if (item.key == sidebar_separator_key)
                    return std::make_unique<separator_element>();
                if (item.key == sidebar_all_key)
                    return std::make_unique<workspace_row_element>(u8"workspace-row:*", *all);
                for (const auto& [value, key] : *values)
                {
                    if (key == item.key)
                        return std::make_unique<workspace_row_element>(u8"workspace-row:" + key, value);
                }
                return nullptr;
            };
            // 누르기·화살표·Enter·두 번 누르기가 모두 고르기다. 판정이 없어 확대할 곳이 아직 없다.
            const auto pick_found = [](const std::u8string& key)
            {
                return luil::make_app_action(pick_found_workspace_intent { key == sidebar_all_key ? std::u8string {} : key });
            };
            list.select = pick_found;
            list.move = pick_found;
            list.activate = pick_found;
            list.double_click = pick_found;
            list.scroll = [](const float delta) { return luil::make_app_action(sidebar_scroll_intent { delta }); };
            list.scroll_to = [](const float offset) { return luil::make_app_action(sidebar_scroll_to_intent { offset }); };
            auto element { std::make_unique<luil::virtual_list_element>(std::move(list)) };
            element->set_access_name(tr(u8"sidebar.workspace"));

            if (shown.empty())
            {
                auto column { make_column(u8"sidebar-list-column", 0.0f) };
                column->add(std::move(element), row_height + separator_height);
                const bool searching { sidebar_query(state).empty() == false && state.progress.found.empty() == false };
                column->add_flexible(make_empty(searching ? tr(u8"sidebar.no_matches") : tr(u8"sidebar.searching_workspaces")));
                return column;
            }
            return element;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_list(const app_state& state)
        {
            if (sidebar_finding(state))
                return make_found_list(state);
            const std::vector<const workspace_summary*> shown { sidebar_workspaces(state) };
            const std::u8string current { current_workspace(state) };
            const std::uint64_t largest { state.overview != nullptr ? state.overview->largest_bytes : 0 };

            // 행 툴팁은 행 자신의 것이라 누르기·두 번 누르기가 그대로 행에 닿는다(workspace_row_element 주석).
            auto items { std::make_shared<std::vector<luil::virtual_list_item>>() };
            items->push_back({ .key = std::u8string { sidebar_all_key }, .label = all_access_name(state), .height = row_height, .tooltip = all_tooltip(state) });
            items->push_back({ .key = std::u8string { sidebar_separator_key }, .label = {}, .height = separator_height, .enabled = false });
            auto values { std::make_shared<std::vector<std::pair<row_values, std::u8string>>>() };
            for (const workspace_summary* summary : shown)
            {
                items->push_back({ .key = summary->key, .label = workspace_access_name(*summary), .height = row_height, .tooltip = workspace_tooltip(state, *summary) });
                values->emplace_back(workspace_values(*summary, largest), summary->key);
            }
            const auto all { std::make_shared<const row_values>(all_values(state)) };

            luil::virtual_list_config list {};
            list.owner = std::u8string { sidebar_list_owner };
            list.shared_items = items;
            list.row_height = row_height;
            list.selected = current.empty() ? std::u8string { sidebar_all_key } : current;
            list.scroll_offset = state.sidebar_scroll;
            list.build_row = [values, all](const luil::virtual_list_item& item, std::size_t, bool) -> std::unique_ptr<luil::ui_element>
            {
                if (item.key == sidebar_separator_key)
                    return std::make_unique<separator_element>();
                if (item.key == sidebar_all_key)
                    return std::make_unique<workspace_row_element>(u8"workspace-row:*", *all);
                for (const auto& [value, key] : *values)
                {
                    if (key == item.key)
                        return std::make_unique<workspace_row_element>(u8"workspace-row:" + key, value);
                }
                return nullptr;
            };
            const auto pick = [](const std::u8string& key)
            {
                return luil::make_app_action(select_workspace_intent { key == sidebar_all_key ? std::u8string {} : key });
            };
            list.select = pick;
            list.move = pick;
            const auto zoom = [](const std::u8string& key)
            {
                if (key == sidebar_all_key)
                    return luil::make_app_action(select_workspace_intent {});
                return luil::make_app_action(zoom_workspace_intent { key });
            };
            list.activate = zoom;
            list.double_click = zoom;
            list.scroll = [](const float delta) { return luil::make_app_action(sidebar_scroll_intent { delta }); };
            list.scroll_to = [](const float offset) { return luil::make_app_action(sidebar_scroll_to_intent { offset }); };
            auto element { std::make_unique<luil::virtual_list_element>(std::move(list)) };
            element->set_access_name(tr(u8"sidebar.workspace"));

            if (shown.empty())
            {
                // 목록 아래에 왜 비었는지를 둔다. "전체" 행은 그대로 남아 맨 위 단계로 돌아갈 길이다.
                auto column { make_column(u8"sidebar-list-column", 0.0f) };
                column->add(std::move(element), row_height + separator_height);
                const bool searching { sidebar_query(state).empty() == false };
                column->add_flexible(make_empty(searching ? tr(u8"sidebar.no_matches") : tr(u8"sidebar.empty")));
                return column;
            }
            return element;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_footer(const app_state& state)
        {
            // 작업 영역 밖은 판정이 끝나야 안다. 행과 같이 크기 자리를 "…"로 두고 누를 수 없다.
            if (sidebar_finding(state))
                return std::make_unique<outside_row_element>(tr(u8"sidebar.outside"), std::u8string { finding_size_text }, false, false);
            const workspace_overview* const overview { state.overview.get() };
            const std::size_t count { overview != nullptr ? overview->outside_count : 0 };
            const std::uint64_t bytes { overview != nullptr ? overview->outside_bytes : 0 };
            const bool enabled { overview != nullptr && overview->outside_keys.empty() == false };
            return std::make_unique<outside_row_element>(tr(u8"sidebar.outside_count", { { u8"count", format_count(count) } }), format_bytes(bytes), state.outside_emphasis && enabled, enabled);
        }
    }

    bool sidebar_shown(const app_state& state) noexcept
    {
        // 스캔 중에도 선다(찾는 중 행). 연 폴더 자신이 작업 영역이면 판정이 작업 영역 하나로 열므로 세우지 않는다.
        const bool stage_ready {
            state.stage == app_stage::main
            || (state.stage == app_stage::scanning && state.progress.root_workspace == false)
        };
        return state.mode == open_mode::folder_of_workspaces
            && stage_ready
            && state.settings.sidebar_visible
        ;
    }

    float clamp_sidebar_width(const float width) noexcept
    {
        return std::clamp(width, minimum_sidebar_width, maximum_sidebar_width);
    }

    float sidebar_width(const app_state& state) noexcept
    {
        return sidebar_shown(state) ? clamp_sidebar_width(state.settings.sidebar_width) : 0.0f;
    }

    std::u8string workspace_access_name(const workspace_summary& summary)
    {
        std::u8string name { summary.name + u8", " + std::u8string { workspace_kind_long(summary.kind) } + tr(u8"sidebar.total") + format_bytes(summary.total_bytes) };
        if (summary.artifact_bytes > 0)
            name += tr(u8"sidebar.artifact_size") + format_bytes(summary.artifact_bytes) + u8" " + percent_text(summary.artifact_bytes, summary.total_bytes);
        else
            name += tr(u8"sidebar.no_artifacts");
        if (summary.checked_count > 0)
            name += tr(u8"sidebar.selected") + format_bytes(summary.checked_bytes);
        return name;
    }

    std::unique_ptr<luil::ui_element> build_workspace_sidebar(const app_state& state)
    {
        auto column { make_column(u8"sidebar-column", 0.0f) };
        column->add(make_header(state), header_height);
        column->add(make_search(state), search_height + search_padding_bottom);
        column->add_flexible(make_list(state));
        column->add(make_footer(state), footer_height);

        luil::sidebar_config config {};
        config.owner = std::u8string { sidebar_owner };
        config.side = luil::sidebar_side::left;
        config.expanded_width = sidebar_width(state);
        // 접으면 완전히 사라진다. 다시 펴는 길은 메뉴 막대 줄의 단추와 Ctrl+Shift+B다.
        config.collapsed_width = 0.0f;
        config.collapsed = sidebar_shown(state) == false;
        config.resize = [](const float delta) { return luil::make_app_action(sidebar_resize_intent { delta }); };
        config.resize_finish = [] { return luil::make_app_action(sidebar_resize_finished_intent {}); };
        config.handle_access_name = tr(u8"sidebar.width");
        return std::make_unique<sidebar_region>(std::make_unique<luil::sidebar_element>(std::move(config), std::move(column)));
    }

    std::optional<luil::ui_popup> build_sidebar_sort_menu(const app_state& state, const luil::ui_tree& tree, const float scale)
    {
        if (state.sidebar_sort_open == false || sidebar_shown(state) == false || sidebar_finding(state))
            return std::nullopt;
        const luil::ui_element* const button { tree.find(luil::ui_element_id { kind_button, std::u8string { sidebar_sort_owner } }) };
        if (button == nullptr)
            return std::nullopt;
        struct choice
        {
            sidebar_sort order;
            std::u8string_view key;
            std::u8string_view label;
        };
        const std::array<choice, 5> choices {
            choice { sidebar_sort::size, u8"size", tr(u8"sidebar.size") }
            , choice { sidebar_sort::name, u8"name", tr(u8"sidebar.name") }
            , choice { sidebar_sort::artifacts, u8"artifacts", tr(u8"sidebar.sort_artifacts") }
            , choice { sidebar_sort::checked, u8"checked", tr(u8"sidebar.sort_selection") }
            , choice { sidebar_sort::kind, u8"kind", tr(u8"sidebar.type") }
        };
        luil::menu_config menu {};
        menu.owner = u8"sidebar-sort-menu";
        for (const choice& value : choices)
        {
            luil::menu_item_config item {};
            item.key = std::u8string { value.key };
            item.label = std::u8string { value.label };
            item.kind = luil::menu_item_kind::radio;
            item.checked = state.sidebar_order == value.order;
            menu.items.push_back(std::move(item));
        }
        menu.select = [](const std::u8string& key)
        {
            sidebar_sort order { sidebar_sort::size };
            if (key == u8"name")
                order = sidebar_sort::name;
            else if (key == u8"artifacts")
                order = sidebar_sort::artifacts;
            else if (key == u8"checked")
                order = sidebar_sort::checked;
            else if (key == u8"kind")
                order = sidebar_sort::kind;
            return luil::make_app_action(sidebar_sort_intent { order });
        };
        menu.after_select = luil::make_message_action(sidebar_sort_menu_intent { false });

        const luil::rect_f box { button->bounds() };
        luil::menu_popup_config popup {};
        popup.id = u8"sidebar-sort-menu";
        popup.x = box.x / scale;
        popup.y = (box.y + box.height) / scale + 2.0f;
        popup.scale = scale;
        popup.dismiss = [](luil::popup_dismiss_reason) { return luil::make_app_action(sidebar_sort_menu_intent { false }); };
        return luil::make_menu_popup(std::move(menu), std::move(popup));
    }
}
