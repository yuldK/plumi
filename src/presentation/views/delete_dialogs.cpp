#include "presentation/views/delete_dialogs.h"

#include "domain/size_format.h"
#include "presentation/category_colors.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/check_element.h"
#include "luil/ui/modal_host_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/progress_element.h"
#include "luil/ui/spinner_element.h"

#include <algorithm>
#include <utility>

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
        constexpr float grade_column_width { 40.0f };
        constexpr float cost_column_width { 40.0f };
        constexpr float buttons_height { 32.0f };
        // 표에 보일 상위 항목 수다(spec 4.1 S3 "상위 5개").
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

        [[nodiscard]] std::unique_ptr<luil::ui_element> table_cell(std::u8string owner, std::u8string text, const luil::text_align align, theme_color color, const luil::font_weight weight = luil::font_weight::regular)
        {
            return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, std::move(owner) }, std::move(text), 12.0f, align, std::move(color), weight);
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> table_line(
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

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_plan_table(const delete_confirm_view& confirm, float& height)
        {
            auto column { make_column(u8"confirm-table-column", 0.0f, luil::edge_insets::symmetric(2.0f, 2.0f)) };
            height = 4.0f;

            auto header { table_line(u8"confirm-table-header"
                , table_cell(u8"confirm-head-path", u8"경로", luil::text_align::start, dim_color())
                , table_cell(u8"confirm-head-size", u8"크기", luil::text_align::end, dim_color())
                , table_cell(u8"confirm-head-grade", u8"등급", luil::text_align::start, dim_color())
                , table_cell(u8"confirm-head-cost", u8"비용", luil::text_align::start, dim_color())
            )
            };
            luil::panel_config header_panel {};
            header_panel.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            header_panel.border_sides = { .top = false, .right = false, .bottom = true, .left = false };
            auto header_frame { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"confirm-table-header-panel" }, std::move(header_panel)) };
            header_frame->set_content(std::move(header));
            column->add(std::move(header_frame), table_header_height);
            height += table_header_height;

            const std::size_t count { std::min(shown_rows, confirm.rows.size()) };
            for (std::size_t index = 0; index < count; ++index)
            {
                const confirm_row& row { confirm.rows[index] };
                const std::u8string owner { u8"confirm-row-" + format_count(index) };
                const confidence grade { row.grade };
                const regen_cost cost { row.cost };
                column->add(table_line(owner
                        , table_cell(owner + u8"-path", row.path, luil::text_align::start, primary_color())
                        , table_cell(owner + u8"-size", format_bytes(row.bytes), luil::text_align::end, primary_color())
                        , table_cell(owner + u8"-grade", std::u8string { confidence_letter(grade) }, luil::text_align::start
                            , [grade](const luil::ui_color_palette& palette, const luil::color_theme theme) { return grade_color(grade, theme, palette); }
                        )
                        , table_cell(owner + u8"-cost", std::u8string { regen_cost_label(cost) }, luil::text_align::start
                            , [cost](const luil::ui_color_palette& palette, luil::color_theme) { return cost_color(cost, palette); }
                        )
                    ), table_row_height
                );
                height += table_row_height;
            }
            if (confirm.rows.size() > count)
            {
                std::uint64_t rest_bytes { 0 };
                for (std::size_t index = count; index < confirm.rows.size(); ++index)
                    rest_bytes += confirm.rows[index].bytes;
                const std::u8string text { u8"외 " + format_count(confirm.rows.size() - count) + u8"개 항목 · " + format_bytes(rest_bytes) };
                column->add(table_cell(u8"confirm-row-more", text, luil::text_align::start, dim_color()), table_row_height);
                height += table_row_height;
            }

            luil::panel_config frame {};
            frame.background = [](const luil::ui_color_palette& palette) { return palette.window_background; };
            frame.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            frame.corner_radius = 4.0f;
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"confirm-table" }, std::move(frame)) };
            panel->set_content(std::move(column));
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

    delete_confirm_view make_confirm_view(const scan_result& result, const classification& classes, std::shared_ptr<const delete_plan> plan)
    {
        delete_confirm_view view {};
        if (plan == nullptr)
            return view;

        bool visual_studio { false };
        std::vector<std::u8string> redownload_names {};
        for (const delete_item& item : plan->items)
        {
            confirm_row row {};
            row.path = item.node < result.nodes.size() ? node_relative_path(result, item.node) : to_utf8(item.path);
            row.bytes = item.allocated_bytes;
            if (const verdict* const value { covering_verdict(classes, item.node) }; value != nullptr)
            {
                row.grade = value->grade;
                row.cost = value->contains_redownload && value->cost < regen_cost::r2_redownload ? regen_cost::r2_redownload : value->cost;
                if (row.cost == regen_cost::r2_redownload)
                    redownload_names.push_back(item.node < result.nodes.size() ? result.nodes[item.node].name : row.path);
                if (value->rule_id.starts_with(u8"VS-"))
                    visual_studio = true;
                for (const std::u8string& line : value->evidence)
                {
                    if (line.find(u8"Visual Studio") != std::u8string::npos)
                        visual_studio = true;
                }
            }
            view.rows.push_back(std::move(row));
        }
        std::ranges::stable_sort(view.rows, [](const confirm_row& left, const confirm_row& right) { return left.bytes > right.bytes; });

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
                names += u8" 외";
            std::u8string text { u8"다시 받아야 하는 항목 " + format_count(plan->redownload_count) + u8"개" };
            if (names.empty() == false)
                text += u8" — " + names + u8"은(는) 네트워크에서 다시 받아야 합니다";
            view.warnings.push_back(std::move(text));
        }
        if (plan->foreign_repository_count > 0)
            view.warnings.push_back(u8"다른 저장소에 속한 빌드 트리 " + format_count(plan->foreign_repository_count) + u8"개가 들어 있습니다");
        view.warnings.push_back(u8"휴지통 용량을 넘는 항목은 영구 삭제될 수 있습니다");
        if (visual_studio)
            view.warnings.push_back(u8"Visual Studio가 열려 있으면 일부 파일이 잠겨 실패할 수 있습니다");
        view.plan = std::move(plan);
        return view;
    }

    delete_result_view make_result_view(const scan_result& result, const std::vector<delete_report_item>& report, std::u8string workspace_path)
    {
        delete_result_view view {};
        view.workspace_path = std::move(workspace_path);
        for (const delete_report_item& entry : report)
        {
            result_row row {};
            row.path = entry.item.node < result.nodes.size() ? node_relative_path(result, entry.item.node) : to_utf8(entry.item.path);
            row.bytes = entry.item.allocated_bytes;
            row.outcome = entry.outcome;
            row.message = entry.message;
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
            view.rows.push_back(std::move(row));
        }
        // 실패·건너뜀을 먼저 보인다. 사용자가 손댈 것이 그쪽이다.
        std::ranges::stable_sort(view.rows, [](const result_row& left, const result_row& right)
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
        return view;
    }

    std::unique_ptr<luil::ui_element> build_confirm_dialog(const app_state& state, const float width, const float height)
    {
        if (state.confirm.has_value() == false || state.confirm->plan == nullptr)
            return nullptr;
        const delete_confirm_view& confirm { *state.confirm };

        luil::modal_host_config config {};
        config.owner = u8"confirm-delete";
        config.name = u8"휴지통으로 이동";
        config.outside = luil::make_message_action(confirm_delete_intent { std::u8string { cancel_delete_key } });
        config.dismiss = luil::make_message_action(confirm_delete_intent { std::u8string { cancel_delete_key } });
        config.focus_entry = { kind_button, std::u8string { cancel_owner } };
        config.focus_return = { kind_button, u8"summary-trash" };
        config.surface = dialog_surface();
        config.content_width = std::min(confirm_width, std::max(0.0f, width - screen_margin * 2.0f));
        config.edge_margin = screen_margin;

        auto column { make_column(u8"confirm-column", dialog_spacing, luil::edge_insets::all(dialog_padding)) };
        float content_height { dialog_padding * 2.0f };
        const auto add = [&](std::unique_ptr<luil::ui_element> element, const float length)
        {
            if (content_height > dialog_padding * 2.0f)
                content_height += dialog_spacing;
            content_height += length;
            column->add(std::move(element), length);
        };

        add(make_title(u8"confirm-title", u8"휴지통으로 이동", luil::codicons::icon_warning
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
            ), title_height
        );
        add(make_label(u8"confirm-summary"
                , format_count(confirm.plan->items.size()) + u8"개 항목, " + format_bytes(confirm.plan->total_bytes) + u8"를 휴지통으로 옮깁니다."
                , 13.0f
            ), 20.0f
        );
        float table_height { 0.0f };
        auto table { make_plan_table(confirm, table_height) };
        add(std::move(table), table_height);

        auto warnings { make_column(u8"confirm-warnings", 4.0f) };
        float warnings_height { 0.0f };
        const float text_width { config.content_width - dialog_padding * 2.0f - 22.0f };
        const luil::measure_context measure {};
        for (std::size_t index = 0; index < confirm.warnings.size(); ++index)
        {
            luil::label_config probe {};
            probe.text = confirm.warnings[index];
            probe.font_size = 12.0f;
            probe.wrap = true;
            probe.max_lines = 3;
            const float line_height { std::max(18.0f, luil::label_element::measure_wrap(probe, measure, text_width).height + 2.0f) };
            if (warnings_height > 0.0f)
                warnings_height += 4.0f;
            warnings_height += line_height;
            warnings->add(make_warning(confirm.warnings[index], index), line_height);
        }
        add(std::move(warnings), warnings_height);

        luil::check_config check {};
        check.owner = u8"confirm-rescan";
        check.label = u8"끝나면 다시 스캔";
        check.checked = confirm.rescan_after;
        check.toggle = luil::make_message_action(toggle_rescan_after_intent {});
        add(std::make_unique<luil::check_element>(std::move(check)), luil::check_row_height);

        auto buttons { make_row(u8"confirm-buttons", 8.0f) };
        buttons->add_flexible_gap();
        // "취소"가 기본 단추다(design.md S3). Enter가 되돌릴 수 없는 동작으로 가지 않게 한다.
        buttons->add_fit(make_text_button(std::u8string { cancel_owner }, u8"취소", luil::text_button_visual::normal, 0
            , luil::make_message_action(confirm_delete_intent { std::u8string { cancel_delete_key } })
            , true
            , true
        ));
        // 실행 단추는 요약 막대의 "휴지통으로 이동…"과 이름이 거의 같다. owner를 따로 지어 자동화가 헷갈리지 않게 한다.
        buttons->add_fit(make_text_button(u8"confirm-recycle", u8"휴지통으로 이동", luil::text_button_visual::danger, luil::codicons::icon_trash
            , luil::make_message_action(confirm_delete_intent { std::u8string { confirm_delete_key } })
        ));
        add(std::move(buttons), buttons_height);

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
        config.name = u8"휴지통으로 옮기는 중";
        // Esc·바깥 누름으로 닫지 않는다. 멈추는 길은 "남은 항목 취소" 하나다.
        config.focus_entry = { kind_button, std::u8string { deleting_cancel_owner } };
        config.surface = dialog_surface();
        config.content_width = std::min(deleting_width, std::max(0.0f, width - screen_margin * 2.0f));
        config.edge_margin = screen_margin;

        auto column { make_column(u8"deleting-column", dialog_spacing, luil::edge_insets::all(dialog_padding)) };
        auto title { make_row(u8"deleting-title-row", 8.0f) };
        auto spinner { std::make_unique<luil::spinner_element>(luil::ui_element_id { kind_mark, u8"deleting-spinner" }, luil::spinner_config { .name = u8"옮기는 중", .size = 16.0f }) };
        title->add(std::move(spinner), { .length = 18.0f, .cross_length = 18.0f });
        title->add_flexible(make_label(u8"deleting-title"
            , running.cancel_requested ? std::u8string { u8"남은 항목을 취소하는 중…" } : std::u8string { u8"휴지통으로 옮기는 중…" }
            , 14.0f, luil::label_color_role::primary, luil::font_weight::bold
        ));
        column->add(std::move(title), title_height);

        const float fraction { running.total > 0 ? static_cast<float>(running.completed) / static_cast<float>(running.total) : 0.0f };
        auto bar { std::make_unique<luil::progress_element>(luil::ui_element_id { kind_mark, u8"deleting-progress" }, luil::progress_config { .value = fraction, .thickness = 6.0f }) };
        bar->set_access_name(u8"옮긴 항목");
        column->add(std::move(bar), 6.0f);
        column->add(make_label(u8"deleting-count"
                , format_count(running.completed) + u8" / " + format_count(running.total) + u8"개 항목 · 합계 " + format_bytes(running.total_bytes)
                , 12.0f, luil::label_color_role::dim
            ), 18.0f
        );
        column->add(make_label(u8"deleting-hint", u8"항목마다 직전에 다시 확인한 뒤 옮깁니다. 진행 중인 항목은 끝까지 갑니다.", 11.0f, luil::label_color_role::dim), 16.0f);

        auto buttons { make_row(u8"deleting-buttons", 8.0f) };
        buttons->add_flexible_gap();
        buttons->add_fit(make_text_button(std::u8string { deleting_cancel_owner }, u8"남은 항목 취소", luil::text_button_visual::normal, luil::codicons::icon_debug_stop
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
