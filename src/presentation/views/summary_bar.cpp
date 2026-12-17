#include "presentation/views/summary_bar.h"

#include "domain/size_format.h"
#include "domain/text_catalog.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/views/view_parts.h"
#include "presentation/workspace_groups.h"

#include "luil/generated/codicons.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/progress_element.h"
#include "luil/ui/text_block.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRect.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkTypeface.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        constexpr float ratio_bar_width { 160.0f };
        constexpr float ratio_bar_thickness { 6.0f };
        constexpr float group_gap { 22.0f };
        constexpr float summary_font_size { 12.0f };
        constexpr float row_padding_x { 14.0f };
        constexpr float item_spacing { 5.0f };
        // 드라이브 게이지의 치수다(design.md 요약 막대: `database` 14 + 글 + 막대 72×6).
        constexpr float drive_glyph_size { 14.0f };
        constexpr float drive_gap { 8.0f };
        constexpr float drive_bar_width { 72.0f };
        constexpr float drive_bar_thickness { 6.0f };
        constexpr float drive_trash_gap { 16.0f };
        // 휴지통 단추의 안쪽(글리프 14 + 틈 6 + 좌우 여백 12·12)이다. 폭을 미리 셀 때만 쓴다.
        constexpr float trash_chrome_width { 14.0f + 6.0f + 24.0f };
        // 여러 줄 툴팁이다(design.md 툴팁: 폭 264, 11px, 줄 높이 16). 내용 폭은 luil 툴팁의 안쪽 여백(8)을 뺀 것이다.
        constexpr float tooltip_width { 264.0f - 16.0f };
        constexpr float tooltip_line_height { 16.0f };
        constexpr float tooltip_font_size { 11.0f };

        // 상태 줄은 보조 기술에 status_bar로 선다. 안의 글은 그대로 읽힌다.
        class status_bar_panel final : public luil::ui_element
        {
        public:
            explicit status_bar_panel(std::unique_ptr<luil::ui_element> content)
                : ui_element({ kind_layout, u8"summary-bar" })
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
                return { .role = luil::access_role::status_bar, .name = tr(u8"summary.name") };
            }

        private:
            luil::ui_element* content_ { nullptr };
        };

        // 여러 줄 툴팁의 내용이다. 첫 줄은 굵은 제목, 다음 줄들은 보조 글자다.
        class tooltip_lines final : public luil::ui_element
        {
        public:
            tooltip_lines(std::u8string title, std::vector<std::u8string> lines)
                : ui_element({ kind_mark, u8"summary-drive-tooltip" })
                , title_ { std::move(title) }
                , lines_ { std::move(lines) }
            {
            }

            [[nodiscard]] float height() const noexcept
            {
                return tooltip_line_height * static_cast<float>(lines_.size() + 1);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const luil::rect_f box { bounds() };
                const float line { tooltip_line_height * context.scale };
                luil::draw_text_block(context, title_, { box.x, box.y, box.width, line }
                    , { .font = { .size = tooltip_font_size, .weight = luil::font_weight::bold } }
                    , luil::solid_paint(context.palette.primary_foreground)
                );
                float y { box.y + line };
                for (const std::u8string& text : lines_)
                {
                    luil::draw_text_block(context, text, { box.x, y, box.width, line }, { .font = { .size = tooltip_font_size } }
                        , luil::solid_paint(context.palette.secondary_foreground)
                    );
                    y += line;
                }
            }

        private:
            std::u8string title_ {};
            std::vector<std::u8string> lines_ {};
        };

        // 드라이브 게이지다: `database` 글리프 + "S: 남은 공간"(흐리게) + "41.2 GB"(굵게) + 사용량 막대 72×6.
        //  - 막대는 쓴 몫이다. 90% 이상이면 `warning_accent`, 아니면 `secondary_foreground`다(design.md 요약 막대).
        //  - 보조 기술에는 진행 막대로 선다. 이름이 "S: 드라이브 사용량 96%"이고, 남은 공간·전체는 도움말이 말한다.
        //  - 툴팁만 위해 hit를 받는다(누를 수 없다).
        class drive_gauge final : public luil::ui_element
        {
        public:
            drive_gauge(drive_summary summary, const bool compact)
                : ui_element({ kind_mark, u8"summary-drive" })
                , summary_ { std::move(summary) }
                , compact_ { compact }
            {
                auto content { std::make_unique<tooltip_lines>(summary_.tooltip_title, summary_.tooltip_lines) };
                set_side_button_commands(*content);
                const float height { content->height() };
                luil::tooltip_config tooltip {};
                tooltip.content = std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(std::move(content), { 0.0f, 0.0f, tooltip_width, height }, 1.0f));
                set_tooltip_content(std::move(tooltip));
            }

            [[nodiscard]] std::optional<luil::size_f> preferred_size(const luil::measure_context& context, const float) const override
            {
                return luil::size_f { std::ceil(content_width(context)), summary_bar_height };
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const luil::rect_f box { bounds() };
                const float scale { context.scale };
                float x { box.x };
                if (context.codicon_typeface != nullptr)
                {
                    const SkFont glyph_font { sk_ref_sp(context.codicon_typeface), drive_glyph_size * scale };
                    luil::draw_centered_glyph(context.canvas, luil::codicons::icon_database, { x, box.y, drive_glyph_size * scale, box.height }, glyph_font
                        , luil::solid_paint(context.palette.secondary_foreground)
                    );
                }
                x += (drive_glyph_size + item_spacing) * scale;
                const luil::text_block_style label_style { .font = { .size = summary_font_size } };
                const luil::text_block_style value_style { .font = { .size = summary_font_size, .weight = luil::font_weight::semibold } };
                const float bar_left { box.x + box.width - drive_bar_width * scale };
                const std::u8string label { compact_ ? summary_.label : tr(u8"summary.drive.free", { { u8"drive", summary_.label } }) };
                const luil::rect_f label_drawn {
                    luil::draw_text_block(context, label, { x, box.y, std::max(0.0f, bar_left - x), box.height }, label_style
                        , luil::solid_paint(context.palette.secondary_foreground)
                    )
                };
                x = label_drawn.x + label_drawn.width + item_spacing * scale;
                if (bar_left - drive_gap * scale > x)
                {
                    luil::draw_text_block(context, summary_.free_text, { x, box.y, bar_left - drive_gap * scale - x, box.height }, value_style
                        , luil::solid_paint(context.palette.primary_foreground)
                    );
                }
                const float thickness { drive_bar_thickness * scale };
                const SkRect track { SkRect::MakeXYWH(bar_left, box.y + (box.height - thickness) / 2.0f, drive_bar_width * scale, thickness) };
                context.canvas.drawRRect(SkRRect::MakeRectXY(track, thickness / 2.0f, thickness / 2.0f), luil::solid_paint(context.palette.input_background));
                if (summary_.used > 0.0f)
                {
                    const SkRect fill { SkRect::MakeXYWH(track.x(), track.y(), std::max(thickness, track.width() * summary_.used), thickness) };
                    const luil::ui_color color { summary_.warning ? context.palette.warning_accent : context.palette.secondary_foreground };
                    context.canvas.drawRRect(SkRRect::MakeRectXY(fill, thickness / 2.0f, thickness / 2.0f), luil::solid_paint(color));
                }
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                luil::access_info info { .role = luil::access_role::progress, .name = summary_.access_name };
                info.range = luil::access_range { 0.0f, 1.0f, summary_.used };
                info.help = summary_.access_help;
                return info;
            }

        private:
            [[nodiscard]] float content_width(const luil::measure_context& context) const
            {
                const std::u8string label { compact_ ? summary_.label : tr(u8"summary.drive.free", { { u8"drive", summary_.label } }) };
                return drive_glyph_size + item_spacing
                    + context.text_width(label, summary_font_size) + item_spacing
                    + context.text_width(summary_.free_text, summary_font_size, luil::font_style { luil::font_weight::semibold, luil::font_slant::upright })
                    + drive_gap + drive_bar_width
                ;
            }

            drive_summary summary_ {};
            bool compact_ { false };
        };

        void add_text(luil::stack_element& row, std::u8string owner, std::u8string text, const bool strong)
        {
            row.add_fit(make_label(std::move(owner), std::move(text), summary_font_size
                , strong ? luil::label_color_role::primary : luil::label_color_role::dim
                , strong ? luil::font_weight::semibold : luil::font_weight::regular
            ));
        }

        // 요약 막대 한 조각의 글이다. 폭을 미리 세는 것과 담는 것이 같은 목록을 쓴다.
        struct summary_piece
        {
            std::u8string owner {};
            std::u8string text {};
            bool strong { false };
            // 앞에 둘 틈이다(그룹 사이 22, 같은 그룹 안 5).
            float gap { item_spacing };
        };
    }

    std::optional<drive_summary> make_drive_summary(const app_state& state)
    {
        if (state.drive.has_value() == false || state.drive->total_bytes == 0)
            return std::nullopt;
        const drive_usage& drive { *state.drive };
        const std::uint64_t free { std::min(drive.free_bytes, drive.total_bytes) };
        const std::uint64_t used { drive.total_bytes - free };
        drive_summary summary {};
        summary.label = drive.label;
        summary.free_text = format_bytes(free);
        summary.used = static_cast<float>(static_cast<double>(used) / static_cast<double>(drive.total_bytes));
        // 색과 글이 같은 반올림 값을 본다. "사용량 90%"라고 말하면서 경고 색이 아니면 안 된다.
        const auto rounded { static_cast<long long>(std::llround(static_cast<double>(used) * 100.0 / static_cast<double>(drive.total_bytes))) };
        summary.warning = rounded >= drive_warning_percent;
        const std::u8string percent { percent_text(used, drive.total_bytes) };
        summary.access_name = tr(u8"summary.drive.used", { { u8"drive", drive.label }, { u8"percent", percent } });
        summary.tooltip_title = tr(u8"summary.drive.total", { { u8"drive", drive.label }, { u8"total", format_bytes(drive.total_bytes) } });
        summary.tooltip_lines = {
            tr(u8"summary.drive.usage", { { u8"used", format_bytes(used) }, { u8"percent", percent }, { u8"free", summary.free_text } })
            , tr(u8"summary.drive.empty_bin")
        };
        summary.access_help = tr(u8"summary.drive.help", { { u8"free", summary.free_text }, { u8"total", format_bytes(drive.total_bytes) } });
        return summary;
    }

    std::unique_ptr<luil::ui_element> build_summary_bar(const app_state& state, const float width, const float scale)
    {
        const bool ready { state.stage == app_stage::main && state.result != nullptr };
        const workspace_totals& totals { state.totals };
        const std::u8string none { u8"—" };
        const luil::measure_context measure { .scale = scale };

        // 폴더 열기면 작업 영역 수와 체크가 든 작업 영역 수를 함께 말한다(design.md "여러 작업 영역 메인" 요약 막대).
        const workspace_overview* const overview { ready && state.mode == open_mode::folder_of_workspaces ? state.overview.get() : nullptr };
        std::vector<summary_piece> pieces {};
        pieces.push_back({ u8"summary-total-label", tr(u8"summary.total"), false, 0.0f });
        pieces.push_back({ u8"summary-total", ready ? format_bytes(totals.total_bytes) : none, ready });
        if (overview != nullptr)
            pieces.push_back({ u8"summary-workspaces", tr(u8"summary.workspaces", { { u8"count", format_count(overview->workspaces.size()) } }), false });
        pieces.push_back({ u8"summary-files", ready ? tr(u8"summary.files", { { u8"count", format_count(totals.total_files) } }) : tr(u8"summary.files_unknown"), false });
        pieces.push_back({ u8"summary-artifact-label", tr(u8"summary.artifacts"), false, group_gap });
        pieces.push_back({ u8"summary-artifact", ready ? format_bytes(totals.artifact_bytes) : none, ready });
        if (ready)
            pieces.push_back({ u8"summary-artifact-ratio", u8"(" + percent_text(totals.artifact_bytes, totals.total_bytes) + u8")", false });
        pieces.push_back({ u8"summary-selected-label", tr(u8"summary.selected"), false, group_gap });
        pieces.push_back({ u8"summary-selected", ready ? format_bytes(totals.selected_bytes) : none, ready });
        if (ready)
        {
            const auto count { format_count(totals.selected_count) };
            const auto items { totals.selected_count == 1 ? tr(u8"summary.items_one", { { u8"count", count } }) : tr(u8"summary.items", { { u8"count", count } }) };
            pieces.push_back({ u8"summary-selected-count", items, false });
        }
        if (overview != nullptr)
            pieces.push_back({ u8"summary-selected-workspaces", tr(u8"summary.selected_workspaces", { { u8"count", format_count(overview->checked_workspaces) } }), false });

        // 폭이 모자라면 덜 중요한 것부터 접는다: 드라이브 글 "남은 공간" → 체크 비율 막대 → 드라이브 게이지. 휴지통 단추는 끝까지 남는다.
        const luil::font_style semibold { luil::font_weight::semibold, luil::font_slant::upright };
        float left_width { 0.0f };
        for (const summary_piece& piece : pieces)
        {
            const float gap { piece.gap >= group_gap ? group_gap + item_spacing * 2.0f : (piece.gap > 0.0f ? item_spacing : 0.0f) };
            left_width += gap + (piece.strong ? measure.text_width(piece.text, summary_font_size, semibold) : measure.text_width(piece.text, summary_font_size));
        }
        const float trash_width { trash_chrome_width + measure.text_width(tr(u8"summary.recycle"), summary_font_size) };
        const std::optional<drive_summary> drive { ready ? make_drive_summary(state) : std::nullopt };
        const auto drive_width = [&](const bool compact)
        {
            if (drive.has_value() == false)
                return 0.0f;
            const std::u8string label { compact ? drive->label : tr(u8"summary.drive.free", { { u8"drive", drive->label } }) };
            return drive_glyph_size + item_spacing + measure.text_width(label, summary_font_size) + item_spacing
                + measure.text_width(drive->free_text, summary_font_size, semibold) + drive_gap + drive_bar_width + drive_trash_gap;
        };
        // 가변 틈 앞뒤의 사이와 조금의 여유다. 막대가 단추에 붙어 보이지 않게 한다.
        const float room { width - row_padding_x * 2.0f - 24.0f };
        bool show_ratio { true };
        bool show_drive { drive.has_value() };
        bool compact_drive { false };
        const auto used_width = [&]()
        {
            return left_width + (show_ratio ? 8.0f + item_spacing * 2.0f + ratio_bar_width : 0.0f) + (show_drive ? drive_width(compact_drive) + item_spacing * 2.0f : 0.0f) + trash_width;
        };
        if (used_width() > room && show_drive)
            compact_drive = true;
        if (used_width() > room)
            show_ratio = false;
        if (used_width() > room)
            show_drive = false;

        // 줄 안의 사이는 5다. 그룹 사이는 틈 22를 더 넣는다(틈 앞뒤로 사이 5가 붙는다).
        auto row { make_row(u8"summary-row", item_spacing, luil::edge_insets::symmetric(row_padding_x, 0.0f)) };
        for (summary_piece& piece : pieces)
        {
            if (piece.gap >= group_gap)
                row->add_gap(group_gap);
            add_text(*row, std::move(piece.owner), std::move(piece.text), piece.strong);
        }
        if (show_ratio)
        {
            row->add_gap(8.0f);
            // 산출물 가운데 체크한 몫이다(design.md "막대 그림은 값을 말로 준다").
            const float ratio { ready && totals.artifact_bytes > 0 ? std::clamp(static_cast<float>(static_cast<double>(totals.selected_bytes) / static_cast<double>(totals.artifact_bytes)), 0.0f, 1.0f) : 0.0f };
            auto bar { std::make_unique<luil::progress_element>(luil::ui_element_id { kind_mark, u8"summary-selected-bar" }, luil::progress_config { .value = ratio, .thickness = ratio_bar_thickness }) };
            bar->set_access_name(tr(u8"summary.selection_ratio", { { u8"percent", ready ? percent_text(totals.selected_bytes, totals.artifact_bytes) : none } }));
            row->add(std::move(bar), { .length = ratio_bar_width, .cross_length = ratio_bar_thickness });
        }
        row->add_flexible_gap();
        if (show_drive)
        {
            row->add_fit(std::make_unique<drive_gauge>(*drive, compact_drive));
            row->add_gap(drive_trash_gap);
        }

        // 이동식·네트워크 드라이브에는 휴지통이 없어 "휴지통으로 이동"이 곧 영구 삭제가 된다(spec 3.2). 단추를 끈다.
        // 판정이 오는 중이거나 지금 옵션보다 낡았으면 끈다. 지금 체크는 옛 판정의 것이다(app_state::judging).
        const std::u8string_view location_error { recycle_location_error(state) };
        const bool can_delete { ready && totals.selected_count > 0 && location_error.empty() && state.modal == modal_kind::none && state.judging == judgment_state::current };
        auto trash { make_text_button(u8"summary-trash", tr(u8"summary.recycle"), luil::text_button_visual::danger, luil::codicons::icon_trash
            , luil::make_message_action(request_delete_intent {})
            , can_delete
        )
        };
        if (ready && location_error.empty() == false)
            trash->set_tooltip(std::u8string { location_error });
        else if (ready && state.judging != judgment_state::current && totals.selected_count > 0)
            trash->set_tooltip(std::u8string { judgment_delete_text(state.judging) });
        else if (ready && totals.selected_count > 0)
            trash->set_tooltip(tr(u8"summary.recycle_hint", { { u8"count", format_count(totals.selected_count) }, { u8"size", format_bytes(totals.selected_bytes) } }));
        else
            trash->set_tooltip(tr(u8"summary.recycle_disabled"));
        row->add_fit(std::move(trash));

        luil::panel_config config {};
        // 바탕은 caption 색이다(design.md 요약 막대). 창 위아래 띠가 같은 색이라 작업 영역이 그 사이에 놓인다.
        config.background = [](const luil::ui_color_palette& palette) { return palette.caption.background; };
        config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        config.border_sides = { .top = true, .right = false, .bottom = false, .left = false };
        auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"summary-panel" }, std::move(config)) };
        panel->set_content(std::move(row));
        return std::make_unique<status_bar_panel>(std::move(panel));
    }
}
