#include "presentation/views/delete_dialogs.h"

#include "domain/size_format.h"
#include "domain/text_catalog.h"
#include "presentation/category_colors.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/workspace_view_model.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/check_element.h"
#include "luil/ui/modal_host_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/progress_element.h"
#include "luil/ui/spinner_element.h"

#include <algorithm>
#include <unordered_set>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 대화상자의 치수다(논리 픽셀, Confirm 시안).
        constexpr float confirm_width { 520.0f };
        constexpr float deleting_width { 440.0f };
        constexpr float dialog_padding { 20.0f };
        constexpr float dialog_spacing { 10.0f };
        constexpr float screen_margin { 16.0f };
        constexpr float title_height { 24.0f };
        constexpr float table_header_height { 26.0f };
        constexpr float table_row_height { 24.0f };
        constexpr float size_column_width { 76.0f };
        constexpr float grade_column_width { 52.0f };
        constexpr float cost_column_width { 40.0f };
        constexpr float buttons_height { 32.0f };
        // 한 번에 보일 행 수다. 나머지는 같은 표에서 스크롤해 확인한다.
        constexpr std::size_t shown_rows { 5 };

        constexpr std::u8string_view cancel_owner { u8"confirm-cancel" };
        constexpr std::u8string_view deleting_cancel_owner { u8"deleting-cancel" };

        [[nodiscard]] const verdict* covering_verdict(const classification& classes, const node_index node)
        {
            if (node >= classes.node_verdicts.size())
                return nullptr;
            const std::int32_t index { classes.node_verdicts[node] };
            if (index < 0 || static_cast<std::size_t>(index) >= classes.verdicts.size())
                return nullptr;
            return &classes.verdicts[static_cast<std::size_t>(index)];
        }

        [[nodiscard]] luil::panel_config dialog_surface()
        {
            luil::panel_config surface {};
            surface.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
            surface.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            surface.corner_radius = 8.0f;
            surface.shadow = 0.4f;
            return surface;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_title(std::u8string owner, std::u8string text, const char32_t glyph, theme_color color)
        {
            auto row { make_row(owner + u8"-row", 8.0f) };
            row->add(std::make_unique<glyph_mark>(owner + u8"-glyph", glyph, 16.0f, std::move(color)), { .length = 18.0f, .cross_length = 18.0f });
            row->add_flexible(make_label(std::move(owner), std::move(text), 14.0f, luil::label_color_role::primary, luil::font_weight::bold));
            return row;
        }

        [[nodiscard]] std::unique_ptr<colored_text> table_cell(
            std::u8string owner
            , std::u8string text
            , const luil::text_align align
            , theme_color color
            , const luil::font_weight weight = luil::font_weight::regular
            , const luil::text_elide elide = luil::text_elide::end
        )
        {
            return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, std::move(owner) }, std::move(text), 12.0f, align, std::move(color), weight, elide);
        }

        [[nodiscard]] std::unique_ptr<luil::stack_element> table_line(
            std::u8string owner
            , std::unique_ptr<luil::ui_element> path
            , std::unique_ptr<luil::ui_element> size
            , std::unique_ptr<luil::ui_element> grade
            , std::unique_ptr<luil::ui_element> cost
        )
        {
            auto row { make_row(std::move(owner), 0.0f) };
            row->add(std::move(path), { .weight = 1.0f, .cross_length = table_row_height, .minimum = 0.0f });
            row->add(std::move(size), { .length = size_column_width, .cross_length = table_row_height });
            row->add(std::move(grade), { .length = grade_column_width, .cross_length = table_row_height });
            row->add(std::move(cost), { .length = cost_column_width, .cross_length = table_row_height });
            return row;
        }

        [[nodiscard]] theme_color dim_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; };
        }

        [[nodiscard]] theme_color primary_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.primary_foreground; };
        }

        // 계획 표의 경로 칸이다. 길면 가운데를 줄여 지울 폴더 이름(끝)을 남기고, 툴팁이 줄이지 않은 경로(연 폴더 기준 상대 경로)다.
        //  - 끝을 줄이면 같은 부모 아래의 여러 폴더가 모두 같은 "C:\…\부모…"로 보여 무엇을 지우는지 가릴 수 없었다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> path_cell(std::u8string owner, const std::u8string& path)
        {
            auto cell { table_cell(std::move(owner), path, luil::text_align::start, primary_color(), luil::font_weight::regular, luil::text_elide::middle) };
            cell->set_tooltip(path);
            cell->set_tooltip_passthrough(true);
            return cell;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_plan_table(const delete_confirm_view& confirm, const std::size_t max_rows, float& height)
        {
            auto column { make_column(u8"confirm-table-column", 0.0f, luil::edge_insets::symmetric(2.0f, 2.0f)) };
            height = 4.0f;

            auto header { table_line(u8"confirm-table-header"
                , table_cell(u8"confirm-head-path", tr(u8"cleanup.column.path"), luil::text_align::start, dim_color())
                , table_cell(u8"confirm-head-size", tr(u8"cleanup.column.size"), luil::text_align::end, dim_color())
                , table_cell(u8"confirm-head-grade", tr(u8"cleanup.column.grade"), luil::text_align::start, dim_color())
                , table_cell(u8"confirm-head-cost", tr(u8"cleanup.column.cost"), luil::text_align::start, dim_color())
            )
            };
            if (confirm.targets.rows().size() > max_rows)
                header->add_gap(luil::scroll_area_bar_width);
            luil::panel_config header_panel {};
            header_panel.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            header_panel.border_sides = { .top = false, .right = false, .bottom = true, .left = false };
            auto header_frame { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"confirm-table-header-panel" }, std::move(header_panel)) };
            header_frame->set_content(std::move(header));
            column->add(std::move(header_frame), table_header_height);
            height += table_header_height;

            const std::size_t count { std::min(max_rows, confirm.targets.rows().size()) };
            const float viewport { static_cast<float>(count) * table_row_height };
            const auto build_row = [rows = confirm.targets.data](const luil::virtual_list_item&, const std::size_t index, bool)
            {
                const confirm_row& row { (*rows)[index] };
                const std::u8string owner { u8"confirm-row-" + format_count(index) };
                return table_line(owner
                    , path_cell(owner + u8"-path", row.path)
                    , table_cell(owner + u8"-size", format_bytes(row.bytes), luil::text_align::end, primary_color())
                    , table_cell(owner + u8"-grade", std::u8string { confidence_letter(row.grade) }, luil::text_align::start
                        , [grade = row.grade](const luil::ui_color_palette& palette, const luil::color_theme theme) { return grade_color(grade, theme, palette); }
                    )
                    , table_cell(owner + u8"-cost", std::u8string { regen_cost_label(row.cost) }, luil::text_align::start
                        , [cost = row.cost](const luil::ui_color_palette& palette, luil::color_theme) { return cost_color(cost, palette); }
                    )
                );
            };
            column->add(make_review_list(review_section::plan, u8"confirm-targets", tr(u8"cleanup.targets")
                    , confirm.targets.position, confirm.targets.items, table_row_height, build_row
                ), viewport
            );
            height += viewport;

            luil::panel_config frame {};
            frame.background = [](const luil::ui_color_palette& palette) { return palette.window_background; };
            frame.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            frame.corner_radius = 4.0f;
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"confirm-table" }, std::move(frame)) };
            panel->set_content(std::move(column));
            return panel;
        }

        // 줄바꿈 글의 높이다. 확인 대화상자는 흘리지 않고 높이를 미리 세어 단추가 잘리지 않게 한다.
        [[nodiscard]] float wrapped_height(const std::u8string& text, const float font_size, const float width, const std::size_t max_lines, const float minimum)
        {
            luil::label_config probe {};
            probe.text = text;
            probe.font_size = font_size;
            probe.wrap = true;
            probe.max_lines = max_lines;
            const luil::measure_context measure {};
            return std::max(minimum, luil::label_element::measure_wrap(probe, measure, width).height + 2.0f);
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_wrapped_label(std::u8string owner, std::u8string text, const float font_size, const luil::label_color_role role, const luil::font_weight weight, const std::size_t max_lines)
        {
            luil::label_config config {};
            config.text = std::move(text);
            config.font_size = font_size;
            config.color = role;
            config.weight = weight;
            config.wrap = true;
            config.max_lines = max_lines;
            auto label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, std::move(owner) }, std::move(config)) };
            label->set_hit_opaque(false);
            return label;
        }

        // 수동 파일 의심 줄 하나다: "<경로> — 이름, 이름 …". 경로는 가운데를, 이름 목록은 끝을 줄인다. 높이는 한 줄 그대로다.
        //  - 한 덩이 글로 끝을 줄이면 긴 경로가 후보 폴더 이름과 의심한 파일 이름을 함께 밀어냈다.
        //  - 이름 목록은 제 폭과 줄 폭의 절반 중 작은 쪽까지 남기고, 나머지 폭을 경로가 쓴다(경로는 suspect_path_minimum까지 준다).
        //  - 보조 기술에는 한 문장으로 읽히고(access_leaf), 툴팁이 전체 글이다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_suspect_line(std::u8string owner, const std::u8string& path, const std::u8string& names, const float width)
        {
            constexpr float suspect_path_minimum { 48.0f };
            if (names.empty())
                return make_path_label(std::move(owner), path, 12.0f, luil::label_color_role::primary);
            const std::u8string tail { u8" — " + names };
            const std::u8string text { path + tail };
            const float tail_width { luil::measure_context {}.text_width(tail, 12.0f) };
            auto row { make_row(owner + u8"-parts", 0.0f) };
            row->add(make_path_label(owner + u8"-path", path, 12.0f, luil::label_color_role::primary), { .minimum = suspect_path_minimum, .fit = true, .shrink = true });
            row->add(make_label(owner + u8"-names", tail, 12.0f, luil::label_color_role::primary), { .minimum = std::min(tail_width, width / 2.0f), .fit = true, .shrink = true });
            row->add_flexible_gap();
            auto line { std::make_unique<access_leaf>(luil::ui_element_id { kind_label, std::move(owner) }, luil::access_role::static_text, text, std::move(row)) };
            line->set_tooltip(text);
            return line;
        }

        [[nodiscard]] std::u8string suspect_names(const confirm_suspect& suspect)
        {
            std::u8string names {};
            for (const std::u8string& name : suspect.names)
            {
                if (names.empty() == false)
                    names += u8", ";
                names += name;
            }
            return names;
        }

        // 의심 목록도 스크롤로 끝까지 확인할 수 있다. 툴팁과 보조 기술은 줄이기 전의 이름을 모두 읽는다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_suspect_group(const delete_confirm_view& confirm, const float width, float& height)
        {
            constexpr float inset_x { 10.0f };
            constexpr float inset_y { 8.0f };
            constexpr float line_gap { 2.0f };
            constexpr std::size_t shown_suspects { 3 };
            constexpr float suspect_height { 20.0f };
            const float text_width { std::max(0.0f, width - inset_x * 2.0f - 22.0f) };

            auto column { make_column(u8"confirm-suspects-column", line_gap, luil::edge_insets::symmetric(inset_x, inset_y)) };
            height = inset_y * 2.0f;
            const auto add = [&](std::unique_ptr<luil::ui_element> element, const float length)
            {
                if (height > inset_y * 2.0f)
                    height += line_gap;
                height += length;
                column->add(std::move(element), length);
            };

            const std::u8string heading { tr(u8"cleanup.warning.suspects", { { u8"count", format_count(confirm.suspects.rows().size()) } }) };
            const float heading_height { wrapped_height(heading, 12.0f, text_width, 2, 18.0f) };
            auto head { make_row(u8"confirm-suspects-head", 6.0f) };
            head->set_hit_opaque(false);
            head->add(std::make_unique<glyph_mark>(u8"confirm-suspects-glyph", luil::codicons::icon_warning, 14.0f
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
                ), { .length = 16.0f, .cross_length = 16.0f }
            );
            head->add(make_wrapped_label(u8"confirm-suspects-title", heading, 12.0f, luil::label_color_role::primary, luil::font_weight::semibold, 2), { .weight = 1.0f, .minimum = 0.0f });
            add(std::move(head), heading_height);

            const auto build_row = [rows = confirm.suspects.data, text_width](const luil::virtual_list_item&, const std::size_t index, bool)
            {
                const confirm_suspect& suspect { (*rows)[index] };
                auto line { make_row(u8"confirm-suspect-" + format_count(index) + u8"-row", 0.0f, luil::edge_insets { .left = 22.0f }) };
                line->set_hit_opaque(false);
                auto label { make_suspect_line(u8"confirm-suspect-" + format_count(index), suspect.path, suspect_names(suspect), text_width) };
                label->set_tooltip_passthrough(true);
                line->add_flexible(std::move(label));
                return line;
            };
            const std::size_t count { std::min(shown_suspects, confirm.suspects.rows().size()) };
            add(make_review_list(review_section::suspects, u8"confirm-suspects-list", heading
                    , confirm.suspects.position, confirm.suspects.items, suspect_height, build_row
                ), static_cast<float>(count) * suspect_height
            );

            luil::panel_config frame {};
            frame.background = [](const luil::ui_color_palette& palette) { return luil::with_alpha(palette.warning_accent, 0.12f); };
            frame.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            frame.corner_radius = 4.0f;
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"confirm-suspects" }, std::move(frame)) };
            panel->set_content(std::move(column));
            panel->set_access_name(heading);
            return panel;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_warning(const std::u8string& text, const std::size_t index)
        {
            const std::u8string owner { u8"confirm-warning-" + format_count(index) };
            auto row { make_row(owner + u8"-row", 6.0f) };
            row->set_hit_opaque(false);
            row->add(std::make_unique<glyph_mark>(owner + u8"-glyph", luil::codicons::icon_warning, 13.0f
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
                ), { .length = 16.0f, .cross_length = 16.0f }
            );
            luil::label_config config {};
            config.text = text;
            config.font_size = 12.0f;
            config.color = luil::label_color_role::primary;
            config.wrap = true;
            config.max_lines = 3;
            auto label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, owner }, std::move(config)) };
            label->set_hit_opaque(false);
            row->add(std::move(label), { .weight = 1.0f, .minimum = 0.0f });
            return row;
        }
    }

    std::unique_ptr<luil::ui_element> make_review_list(
        const review_section section
        , std::u8string owner
        , std::u8string name
        , const review_position& position
        , const std::shared_ptr<const std::vector<luil::virtual_list_item>>& items
        , const float row_height
        , luil::virtual_row_builder build_row
    )
    {
        const float limit { items != nullptr ? row_height * static_cast<float>(items->size()) : 0.0f };
        luil::virtual_list_config list {};
        list.owner = std::move(owner);
        list.shared_items = items;
        list.row_height = row_height;
        list.cursor = position.cursor;
        list.selected = position.cursor;
        list.scroll_offset = position.scroll;
        list.build_row = std::move(build_row);
        list.move = [section](const std::u8string& path) { return luil::make_app_action(review_pick_intent { section, path }); };
        list.select = list.move;
        list.scroll = [section, limit](const float delta) { return luil::make_app_action(review_scroll_intent { section, delta, false, limit }); };
        list.scroll_to = [section, limit](const float offset) { return luil::make_app_action(review_scroll_intent { section, offset, true, limit }); };
        auto element { std::make_unique<luil::virtual_list_element>(std::move(list)) };
        element->set_access_name(std::move(name));
        return element;
    }

    std::u8string confirm_row::access_name() const
    {
        return tr(u8"cleanup.item_access", { { u8"path", path }, { u8"size", format_bytes(bytes) }, { u8"grade", confidence_letter(grade) }, { u8"cost", regen_cost_label(cost) } });
    }

    std::u8string confirm_suspect::access_name() const
    {
        return names.empty() ? path : path + u8" — " + suspect_names(*this);
    }

    delete_confirm_view make_confirm_view(const scan_result& result, const classification& classes, std::shared_ptr<const delete_plan> plan, const size_basis basis)
    {
        delete_confirm_view view {};
        if (plan == nullptr)
            return view;

        bool visual_studio { false };
        std::vector<std::u8string> redownload_names {};
        std::unordered_set<const verdict*> suspect_verdicts {};
        std::vector<confirm_suspect> suspects {};
        std::vector<confirm_row> rows {};
        rows.reserve(plan->items.size());
        for (const delete_item& item : plan->items)
        {
            confirm_row row {};
            row.path = item.node < result.nodes.size() ? node_relative_path(result, item.node) : to_utf8(item.path);
            row.bytes = item.node < result.nodes.size() ? node_bytes(result.nodes[item.node], basis) : item.allocated_bytes;
            view.total_bytes += row.bytes;
            if (const verdict* const value { covering_verdict(classes, item.node) }; value != nullptr)
            {
                row.grade = value->grade;
                if (value->contains_fetchcontent_clone)
                    view.contains_fetchcontent_clone = true;
                row.cost = value->contains_redownload && value->cost < regen_cost::r2_redownload ? regen_cost::r2_redownload : value->cost;
                if (row.cost == regen_cost::r2_redownload)
                    redownload_names.push_back(item.node < result.nodes.size() ? result.nodes[item.node].name : row.path);
                if (value->rule_id.starts_with(u8"VS-"))
                    visual_studio = true;
                // 나눠 지우는 판정은 항목이 여럿이다. 경고 묶음은 판정 하나를 한 줄로 보인다.
                if (value->handwritten_suspect && suspect_verdicts.insert(value).second)
                {
                    suspects.push_back({
                        .path = value->node < result.nodes.size() ? node_relative_path(result, value->node) : row.path
                        , .names = value->handwritten_names
                    });
                }
                for (const std::u8string& line : value->evidence)
                {
                    if (line.find(u8"Visual Studio") != std::u8string::npos)
                        visual_studio = true;
                }
            }
            rows.push_back(std::move(row));
        }
        std::ranges::stable_sort(rows, [](const confirm_row& left, const confirm_row& right) { return left.bytes > right.bytes; });
        view.targets.assign(std::move(rows));
        view.suspects.assign(std::move(suspects));

        if (view.contains_fetchcontent_clone)
            view.warnings.push_back(tr(u8"cleanup.warning.git_clone"));
        if (plan->redownload_count > 0)
        {
            std::u8string names {};
            for (std::size_t index = 0; index < redownload_names.size() && index < 2; ++index)
            {
                if (names.empty() == false)
                    names += u8", ";
                names += redownload_names[index];
            }
            if (redownload_names.size() > 2)
                names = tr(u8"cleanup.warning.more_names", { { u8"names", names } });
            const auto count { format_count(plan->redownload_count) };
            view.warnings.push_back(names.empty()
                ? tr(u8"cleanup.warning.download", { { u8"count", count } })
                : tr(u8"cleanup.warning.download_named", { { u8"count", count }, { u8"names", names } })
            );
        }
        if (plan->foreign_repository_count > 0)
            view.warnings.push_back(tr(u8"cleanup.warning.foreign", { { u8"count", format_count(plan->foreign_repository_count) } }));
        view.warnings.push_back(tr(u8"cleanup.warning.capacity"));
        if (visual_studio)
            view.warnings.push_back(tr(u8"cleanup.warning.visual_studio"));
        view.plan = std::move(plan);
        return view;
    }

    std::u8string skip_reason_text(const delete_skip_reason reason, const std::u8string_view detail)
    {
        switch (reason)
        {
        case delete_skip_reason::none:
            return {};
        case delete_skip_reason::missing:
            return tr(u8"cleanup.skip.missing");
        case delete_skip_reason::reparse_point:
            return tr(u8"cleanup.skip.link");
        case delete_skip_reason::outside_workspace:
            return tr(u8"cleanup.skip.outside");
        case delete_skip_reason::marker_missing:
            return tr(u8"cleanup.skip.marker");
        case delete_skip_reason::git_appeared:
            return tr(u8"cleanup.skip.git");
        case delete_skip_reason::kind_changed:
            return tr(u8"cleanup.skip.kind");
        case delete_skip_reason::new_child:
            return detail.empty() ? tr(u8"cleanup.skip.new") : tr(u8"cleanup.skip.new_detail", { { u8"detail", detail } });
        case delete_skip_reason::file_changed:
            return detail.empty() ? tr(u8"cleanup.skip.changed") : tr(u8"cleanup.skip.changed_detail", { { u8"detail", detail } });
        case delete_skip_reason::workspace_changed:
            return tr(u8"cleanup.skip.workspace");
        case delete_skip_reason::protection_unverified:
            return tr(u8"cleanup.skip.protection");
        case delete_skip_reason::other:
            break;
        }
        return tr(u8"cleanup.skip.other");
    }

    delete_result_view make_result_view(const scan_result& result, const std::vector<delete_report_item>& report, std::u8string workspace_path, const size_basis basis)
    {
        delete_result_view view {};
        std::vector<result_row> rows {};
        rows.reserve(report.size());
        view.workspace_path = std::move(workspace_path);
        for (const delete_report_item& entry : report)
        {
            result_row row {};
            row.path = entry.item.node < result.nodes.size() ? node_relative_path(result, entry.item.node) : to_utf8(entry.item.path);
            row.bytes = entry.item.node < result.nodes.size() ? node_bytes(result.nodes[entry.item.node], basis) : entry.item.allocated_bytes;
            row.outcome = entry.outcome;
            row.message = entry.message;
            row.skip_reason = entry.skip_reason;
            if (entry.skip_reason == delete_skip_reason::protection_unverified)
                view.protection_unverified = true;
            row.skip_detail = to_utf8(entry.skip_detail);
            if (entry.outcome == delete_outcome::skipped_revalidation
                && rescan_resolves(entry.skip_reason))
                ++view.rescan_resolvable_count;
            switch (entry.outcome)
            {
            case delete_outcome::recycled:
                ++view.moved_count;
                view.moved_bytes += row.bytes;
                break;
            case delete_outcome::permanent_fallback:
                ++view.permanent_count;
                break;
            case delete_outcome::failed:
                ++view.failed_count;
                break;
            case delete_outcome::skipped_revalidation:
            case delete_outcome::cancelled:
                ++view.skipped_count;
                break;
            }
            rows.push_back(std::move(row));
        }
        // 실패·건너뜀을 먼저 보인다. 사용자가 손댈 것이 그쪽이다.
        std::ranges::stable_sort(rows, [](const result_row& left, const result_row& right)
            {
                const auto rank = [](const delete_outcome outcome)
                {
                    switch (outcome)
                    {
                    case delete_outcome::failed:
                        return 0;
                    case delete_outcome::skipped_revalidation:
                        return 1;
                    case delete_outcome::permanent_fallback:
                        return 2;
                    case delete_outcome::cancelled:
                        return 3;
                    case delete_outcome::recycled:
                        break;
                    }
                    return 4;
                };
                return rank(left.outcome) < rank(right.outcome);
            }
        );
        view.outcomes.assign(std::move(rows));
        return view;
    }

    std::unique_ptr<luil::ui_element> build_confirm_dialog(const app_state& state, const float width, const float height)
    {
        if (state.confirm.has_value() == false || state.confirm->plan == nullptr)
            return nullptr;
        const delete_confirm_view& confirm { *state.confirm };

        luil::modal_host_config config {};
        config.owner = u8"confirm-delete";
        config.name = tr(u8"cleanup.recycle");
        config.outside = luil::make_message_action(confirm_delete_intent { state, confirm_action::cancel });
        config.dismiss = luil::make_message_action(confirm_delete_intent { state, confirm_action::cancel });
        config.focus_entry = { kind_button, std::u8string { cancel_owner } };
        config.focus_return = dialog_focus_return(state, { kind_button, u8"summary-trash" });
        config.surface = dialog_surface();
        config.content_width = std::min(confirm_width, std::max(0.0f, width - screen_margin * 2.0f));
        config.edge_margin = screen_margin;

        // 칸을 먼저 다 짓고 높이를 센 뒤 항목 표의 줄 수를 정한다. 대화상자는 흘리지 않으므로(높이를 창에 맞춰 자른다)
        // 창이 낮으면 표를 줄여 경고와 단추를 지킨다. 표는 적어도 한 줄은 보인다.
        struct part
        {
            std::unique_ptr<luil::ui_element> element {};
            float length { 0.0f };
        };
        const float inner_width { config.content_width - dialog_padding * 2.0f };
        std::vector<part> head {};
        std::vector<part> tail {};

        head.push_back({ make_title(u8"confirm-title", tr(u8"cleanup.recycle"), luil::codicons::icon_warning
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
            ), title_height
        });
        if (confirm.suspects.rows().empty() == false)
        {
            float suspects_height { 0.0f };
            auto suspects { make_suspect_group(confirm, inner_width, suspects_height) };
            head.push_back({ std::move(suspects), suspects_height });
        }
        // 설정과 숨은 행 경고가 겹쳐도 무엇을 확인해야 하는지 모두 읽은 다음 확인 칸에 닿는다.
        const std::size_t warning_count {
            static_cast<std::size_t>(confirm.settings_missing)
            + static_cast<std::size_t>(confirm.elevated)
            + static_cast<std::size_t>(confirm.hidden_count != 0)
            + static_cast<std::size_t>(confirm.contains_fetchcontent_clone)
        };
        const std::size_t reasons { std::min(confirm.warnings.size(), warning_count) };
        for (std::size_t index = 0; index < reasons; ++index)
        {
            const float text_width { inner_width - 22.0f };
            head.push_back({ make_warning(confirm.warnings[index], index), wrapped_height(confirm.warnings[index], 12.0f, text_width, 3, 18.0f) });
        }
        // 의심 행·숨은 체크·설정 경고가 겹쳐도 확인 칸은 하나다.
        if (confirm.needs_acknowledge())
        {
            luil::check_config acknowledge {};
            acknowledge.owner = u8"confirm-acknowledge";
            acknowledge.label = tr(u8"cleanup.acknowledge");
            acknowledge.checked = confirm.acknowledged;
            acknowledge.toggle = luil::make_message_action(confirm_delete_intent { state, confirm_action::toggle_acknowledged });
            head.push_back({ std::make_unique<luil::check_element>(std::move(acknowledge)), luil::check_row_height });
        }
        const auto count { format_count(confirm.plan->items.size()) };
        const auto total { format_bytes(confirm.total_bytes) };
        head.push_back({ make_label(u8"confirm-summary"
                , confirm.plan->items.size() == 1
                    ? tr(u8"cleanup.confirmation_one", { { u8"count", count }, { u8"size", total } })
                    : tr(u8"cleanup.confirmation", { { u8"count", count }, { u8"size", total } })
                , 13.0f
            ), 20.0f
        });

        auto warnings { make_column(u8"confirm-warnings", 4.0f) };
        float warnings_height { 0.0f };
        const float text_width { inner_width - 22.0f };
        for (std::size_t index = reasons; index < confirm.warnings.size(); ++index)
        {
            const float line_height { wrapped_height(confirm.warnings[index], 12.0f, text_width, 3, 18.0f) };
            if (warnings_height > 0.0f)
                warnings_height += 4.0f;
            warnings_height += line_height;
            warnings->add(make_warning(confirm.warnings[index], index), line_height);
        }
        if (warnings_height > 0.0f)
            tail.push_back({ std::move(warnings), warnings_height });

        luil::check_config check {};
        check.owner = u8"confirm-rescan";
        check.label = tr(u8"cleanup.rescan_after");
        check.checked = confirm.rescan_after;
        check.toggle = luil::make_message_action(confirm_delete_intent { state, confirm_action::toggle_rescan });
        tail.push_back({ std::make_unique<luil::check_element>(std::move(check)), luil::check_row_height });

        auto buttons { make_row(u8"confirm-buttons", 8.0f) };
        buttons->add_flexible_gap();
        // "취소"가 기본 단추다(design.md S3). Enter가 되돌릴 수 없는 동작으로 가지 않게 한다.
        buttons->add_fit(make_text_button(std::u8string { cancel_owner }, tr(u8"cleanup.cancel"), luil::text_button_visual::normal, 0
            , luil::make_message_action(confirm_delete_intent { state, confirm_action::cancel })
            , true
            , true
        ));
        // 실행 단추는 요약 막대의 "휴지통으로 이동…"과 이름이 거의 같다. owner를 따로 지어 자동화가 헷갈리지 않게 한다.
        // 수동 파일 의심 묶음이 있으면 "목록을 확인했습니다"를 켜야 켜진다(driver도 같은 값으로 한 번 더 막는다).
        buttons->add_fit(make_text_button(u8"confirm-recycle", tr(u8"cleanup.recycle"), luil::text_button_visual::danger, luil::codicons::icon_trash
            , luil::make_message_action(confirm_delete_intent { state, confirm_action::recycle })
            , confirm.can_confirm()
        ));
        tail.push_back({ std::move(buttons), buttons_height });

        const float available { std::max(0.0f, height - screen_margin * 2.0f) };
        float fixed { dialog_padding * 2.0f };
        for (const part& item : head)
            fixed += item.length;
        for (const part& item : tail)
            fixed += item.length;
        // 설정 경고·숨은 행·의심 목록이 겹치면 간격부터 줄여 마지막 단추까지 창 안에 둔다.
        const float gaps { static_cast<float>(head.size() + tail.size()) };
        const float minimum_table { 4.0f + table_header_height + table_row_height };
        const float spacing { std::clamp((available - fixed - minimum_table) / gaps, 0.0f, dialog_spacing) };
        fixed += spacing * gaps;
        // 표의 머리와 테(4)를 뺀 자리에 들어가는 줄 수다.
        const float table_room { available - fixed - 4.0f - table_header_height };
        const std::size_t fit_rows { table_room > 0.0f ? static_cast<std::size_t>(table_room / table_row_height) : 0 };
        const std::size_t max_rows { std::clamp<std::size_t>(fit_rows, 1, shown_rows) };
        float table_height { 0.0f };
        auto table { make_plan_table(confirm, max_rows, table_height) };

        auto column { make_column(u8"confirm-column", spacing, luil::edge_insets::all(dialog_padding)) };
        float content_height { dialog_padding * 2.0f };
        const auto add = [&](std::unique_ptr<luil::ui_element> element, const float length)
        {
            if (content_height > dialog_padding * 2.0f)
                content_height += spacing;
            content_height += length;
            column->add(std::move(element), length);
        };
        for (part& item : head)
            add(std::move(item.element), item.length);
        add(std::move(table), table_height);
        for (part& item : tail)
            add(std::move(item.element), item.length);
        config.content_height = std::min(content_height, std::max(0.0f, height - screen_margin * 2.0f));
        auto host { std::make_unique<luil::modal_host_element>(std::move(config)) };
        host->set_content(std::move(column));
        return host;
    }

    std::unique_ptr<luil::ui_element> build_deleting_dialog(const app_state& state, const float width, const float height)
    {
        const delete_running_view& running { state.deleting };

        luil::modal_host_config config {};
        config.owner = u8"deleting";
        config.name = tr(u8"cleanup.progress.title");
        // Esc·바깥 누름으로 닫지 않는다. 멈추는 길은 "남은 항목 취소" 하나다.
        config.focus_entry = { kind_button, std::u8string { deleting_cancel_owner } };
        config.surface = dialog_surface();
        config.content_width = std::min(deleting_width, std::max(0.0f, width - screen_margin * 2.0f));
        config.edge_margin = screen_margin;

        auto column { make_column(u8"deleting-column", dialog_spacing, luil::edge_insets::all(dialog_padding)) };
        auto title { make_row(u8"deleting-title-row", 8.0f) };
        auto spinner { std::make_unique<luil::spinner_element>(luil::ui_element_id { kind_mark, u8"deleting-spinner" }, luil::spinner_config { .name = tr(u8"cleanup.progress.spinner"), .size = 16.0f }) };
        title->add(std::move(spinner), { .length = 18.0f, .cross_length = 18.0f });
        title->add_flexible(make_label(u8"deleting-title"
            , running.cancel_requested ? tr(u8"cleanup.progress.cancelling") : tr(u8"cleanup.progress.moving")
            , 14.0f, luil::label_color_role::primary, luil::font_weight::bold
        ));
        column->add(std::move(title), title_height);

        const float fraction { running.total > 0 ? static_cast<float>(running.completed) / static_cast<float>(running.total) : 0.0f };
        auto bar { std::make_unique<luil::progress_element>(luil::ui_element_id { kind_mark, u8"deleting-progress" }, luil::progress_config { .value = fraction, .thickness = 6.0f }) };
        bar->set_access_name(tr(u8"cleanup.progress.moved"));
        column->add(std::move(bar), 6.0f);
        column->add(make_label(u8"deleting-count"
                , tr(u8"cleanup.progress.count", { { u8"completed", format_count(running.completed) }, { u8"total", format_count(running.total) }, { u8"size", format_bytes(running.total_bytes) } })
                , 12.0f, luil::label_color_role::dim
            ), 18.0f
        );
        column->add(make_label(u8"deleting-hint", tr(u8"cleanup.progress.hint"), 11.0f, luil::label_color_role::dim), 16.0f);

        auto buttons { make_row(u8"deleting-buttons", 8.0f) };
        buttons->add_flexible_gap();
        buttons->add_fit(make_text_button(std::u8string { deleting_cancel_owner }, tr(u8"cleanup.progress.cancel"), luil::text_button_visual::normal, luil::codicons::icon_debug_stop
            , luil::make_message_action(cancel_delete_intent {})
            , running.cancel_requested == false
        ));
        column->add(std::move(buttons), buttons_height);

        const float content_height { dialog_padding * 2.0f + title_height + 6.0f + 18.0f + 16.0f + buttons_height + dialog_spacing * 4.0f };
        config.content_height = std::min(content_height, std::max(0.0f, height - screen_margin * 2.0f));
        auto host { std::make_unique<luil::modal_host_element>(std::move(config)) };
        host->set_content(std::move(column));
        return host;
    }
}
