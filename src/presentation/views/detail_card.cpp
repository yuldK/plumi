#include "presentation/views/detail_card.h"

#include "domain/size_format.h"
#include "presentation/category_colors.h"
#include "presentation/path_text.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/panel_element.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 카드의 치수다(논리 픽셀, docs/design.md 상세 카드).
        constexpr float padding_x { 14.0f };
        constexpr float padding_y { 12.0f };
        constexpr float line_gap { 8.0f };
        constexpr float title_height { 20.0f };
        constexpr float path_height { 22.0f };
        constexpr float path_button_size { 22.0f };
        constexpr float numbers_height { 36.0f };
        // 근거 상자가 카드를 끝없이 키우지 않게 줄 수를 묶는다. 잘린 줄은 상자 툴팁에 전부 있다.
        constexpr std::size_t maximum_evidence_lines { 8 };

        [[nodiscard]] const verdict* covering_verdict(const app_state& state, const node_index node)
        {
            if (state.classes == nullptr || node >= state.classes->node_verdicts.size())
                return nullptr;
            const std::int32_t index { state.classes->node_verdicts[node] };
            if (index < 0 || static_cast<std::size_t>(index) >= state.classes->verdicts.size())
                return nullptr;
            return &state.classes->verdicts[static_cast<std::size_t>(index)];
        }

        [[nodiscard]] theme_color neutral_background()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.input_background; };
        }

        [[nodiscard]] theme_color neutral_foreground()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; };
        }

        // 분류 배지다. 확실은 붉은 배지, 나머지는 중립 배지다(docs/design.md 배지).
        [[nodiscard]] std::unique_ptr<luil::ui_element> class_badge(const display_class kind, const confidence grade)
        {
            const std::u8string text { std::u8string { display_class_name(kind) } + u8" " + std::u8string { confidence_letter(grade) } };
            if (kind == display_class::certain)
            {
                return std::make_unique<pill_badge>(u8"detail-badge-class", text
                    , [](const luil::ui_color_palette& palette, const luil::color_theme theme) { return certain_badge_background(theme, palette); }
                    , [](const luil::ui_color_palette& palette, const luil::color_theme theme) { return certain_badge_foreground(theme, palette); }
                );
            }
            return std::make_unique<pill_badge>(u8"detail-badge-class", text, neutral_background(), neutral_foreground());
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> cost_badge(const regen_cost cost)
        {
            const std::u8string text { std::u8string { regen_cost_name(cost) } + u8" " + std::u8string { regen_cost_label(cost) } };
            if (cost == regen_cost::r2_redownload)
            {
                return std::make_unique<pill_badge>(u8"detail-badge-cost", text
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return luil::with_alpha(palette.warning_accent, 0.2f); }
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
                );
            }
            return std::make_unique<pill_badge>(u8"detail-badge-cost", text, neutral_background(), neutral_foreground());
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> number_column(std::u8string owner, std::u8string label, std::u8string value)
        {
            auto column { make_column(owner, 2.0f) };
            column->add(make_label(owner + u8"-label", std::move(label), 11.0f, luil::label_color_role::dim), 16.0f);
            column->add(make_label(owner + u8"-value", std::move(value), 13.0f, luil::label_color_role::primary, luil::font_weight::semibold), 18.0f);
            return column;
        }

        [[nodiscard]] std::vector<mono_line> evidence_lines(const app_state& state, const node_index node, const verdict* const value)
        {
            std::vector<mono_line> lines {};
            if (value == nullptr)
            {
                lines.push_back({ .text = u8"판정 없음 — 산출물 규칙에 맞는 표식이 없습니다" });
                return lines;
            }
            if (value->node != node)
                lines.push_back({ .text = u8"상위 " + node_relative_path(*state.result, value->node) + u8"의 판정을 따릅니다" });
            for (std::size_t index = 0; index < value->evidence.size(); ++index)
            {
                if (lines.empty())
                    lines.push_back({ .lead = std::u8string { value->rule_id }, .text = value->evidence[index] });
                else
                    lines.push_back({ .text = value->evidence[index] });
            }
            if (lines.empty())
                lines.push_back({ .lead = std::u8string { value->rule_id }, .text = std::u8string {} });
            if (value->blockers.empty() == false)
            {
                std::u8string names {};
                for (std::size_t index = 0; index < value->blockers.size() && index < 3; ++index)
                {
                    if (names.empty() == false)
                        names += u8", ";
                    names += state.result->nodes[value->blockers[index]].name;
                }
                if (value->blockers.size() > 3)
                    names += u8" 외";
                lines.push_back({ .text = u8"통째로 지울 수 없음 — 막는 항목 " + format_count(value->blockers.size()) + u8"개(" + names + u8")" });
            }
            if (lines.size() > maximum_evidence_lines)
            {
                const std::size_t hidden { lines.size() - (maximum_evidence_lines - 1) };
                lines.resize(maximum_evidence_lines - 1);
                lines.push_back({ .text = u8"… " + format_count(hidden) + u8"줄 더" });
            }
            return lines;
        }
    }

    detail_card_view build_detail_card(const app_state& state)
    {
        detail_card_view view {};
        if (state.result == nullptr || state.result->nodes.empty())
            return view;

        const scan_result& result { *state.result };
        node_index node { state.selected.empty() ? 0 : find_node_by_relative_path(result, state.selected) };
        if (node == no_node)
            node = 0;
        const scan_node& item { result.nodes[node] };
        const verdict* const value { covering_verdict(state, node) };
        const std::u8string name { node == 0 ? state.workspace_name : item.name };
        const std::u8string absolute { to_utf8(node_absolute_path(result, node)) };

        auto column { make_column(u8"detail-column", line_gap, luil::edge_insets::symmetric(padding_x, padding_y)) };

        auto title { make_row(u8"detail-title-row", 6.0f) };
        title->add_fit(make_label(u8"detail-name", name, 13.0f, luil::label_color_role::primary, luil::font_weight::bold));
        if (value != nullptr)
        {
            title->add_fit(class_badge(display_class_of(*value), value->grade));
            title->add_fit(cost_badge(value->cost));
            if (const artifact_rule* const rule { find_rule(value->rule_id) }; rule != nullptr)
                title->add_fit(std::make_unique<pill_badge>(u8"detail-badge-rule", std::u8string { rule->name }, neutral_background(), neutral_foreground()));
        }
        else
        {
            title->add_fit(std::make_unique<pill_badge>(u8"detail-badge-class", u8"기타", neutral_background(), neutral_foreground()));
        }
        title->add_flexible_gap();
        column->add(std::move(title), title_height);

        auto path { make_row(u8"detail-path-row", 2.0f) };
        luil::label_config path_config {};
        path_config.text = absolute;
        path_config.font_size = 11.0f;
        path_config.elide = luil::text_elide::start;
        auto path_label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"detail-path" }, std::move(path_config)) };
        path_label->set_tooltip(absolute);
        path_label->set_hit_opaque(false);
        path->add_flexible(std::move(path_label));
        path->add(make_icon_button(u8"detail-copy", luil::codicons::icon_copy, u8"경로 복사"
                , [absolute](const luil::ui_action_context&) -> std::vector<luil::input_action> { return { luil::clipboard_copy_request { absolute } }; }
            ), { .length = path_button_size, .cross_length = path_button_size }
        );
        path->add(make_icon_button(u8"detail-reveal", luil::codicons::icon_link_external, u8"탐색기에서 보기"
                , [absolute](const luil::ui_action_context&) -> std::vector<luil::input_action> { return { luil::app_ui_command { reveal_command, absolute } }; }
            ), { .length = path_button_size, .cross_length = path_button_size }
        );
        column->add(std::move(path), path_height);

        auto numbers { make_row(u8"detail-numbers", 12.0f) };
        numbers->add_flexible(number_column(u8"detail-allocated", u8"할당 크기", format_bytes(item.allocated_bytes)));
        numbers->add_flexible(number_column(u8"detail-files", u8"파일", item.is_directory() ? format_count(item.file_count) + u8"개" : u8"—"));
        numbers->add_flexible(number_column(u8"detail-folders", u8"폴더", item.is_directory() ? format_count(item.directory_count) + u8"개" : u8"—"));
        column->add(std::move(numbers), numbers_height);

        std::vector<mono_line> lines { evidence_lines(state, node, value) };
        const float evidence_height { mono_box::height_for(lines.size()) };
        const confidence grade { value != nullptr ? value->grade : confidence::needs_ai };
        column->add(std::make_unique<mono_box>(u8"detail-evidence", std::move(lines), luil::text_elide::end
                , [grade](const luil::ui_color_palette& palette, const luil::color_theme theme) { return grade_color(grade, theme, palette); }
            ), evidence_height
        );

        luil::panel_config config {};
        config.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
        auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"detail-card" }, std::move(config)) };
        panel->set_content(std::move(column));
        view.element = std::move(panel);
        view.height = padding_y * 2.0f + title_height + path_height + numbers_height + evidence_height + line_gap * 3.0f;
        return view;
    }
}
