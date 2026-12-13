#include "presentation/views/detail_card.h"

#include "domain/size_format.h"
#include "domain/classifier.h"
#include "presentation/category_colors.h"
#include "presentation/commands.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/rules_editor.h"
#include "presentation/views/view_parts.h"
#include "presentation/workspace_view_model.h"

#include "luil/generated/codicons.h"
#include "luil/ui/check_element.h"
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
        constexpr float hint_height { 16.0f };
        constexpr float actions_height { 28.0f };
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
                const bool directory { state.result->nodes[node].is_directory() };
                lines.push_back({ .text = directory ? u8"어떤 규칙도 이 폴더를 판정하지 않았습니다" : u8"어떤 규칙도 이 파일을 판정하지 않았습니다" });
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

        [[nodiscard]] std::u8string_view workspace_kind_text(const workspace_kind kind) noexcept
        {
            switch (kind)
            {
            case workspace_kind::cmake:
                return u8"CMake";
            case workspace_kind::visual_studio:
                return u8"Visual Studio";
            case workspace_kind::repository:
                return u8"저장소";
            }
            return u8"저장소";
        }

        // 폴더 열기로 연 루트의 근거 상자다: 찾은 작업 영역을 크기 순으로 몇 곳 보인다(다음 단계의 사이드바가 전부를 보인다).
        [[nodiscard]] std::vector<mono_line> workspace_lines(const app_state& state)
        {
            constexpr std::size_t shown_limit { 5 };
            std::vector<mono_line> lines {};
            const std::vector<discovered_workspace>& workspaces { state.classes->workspaces };
            if (workspaces.empty())
            {
                lines.push_back({ .text = u8"이 폴더 아래에서 작업 영역을 찾지 못했습니다(CMakeLists.txt·*.sln·.git)" });
                return lines;
            }
            lines.push_back({ .text = u8"찾은 작업 영역 " + format_count(workspaces.size()) + u8"곳을 각자의 루트로 판정했습니다" });
            for (std::size_t index = 0; index < workspaces.size() && index < shown_limit; ++index)
            {
                const discovered_workspace& workspace { workspaces[index] };
                if (workspace.node >= state.result->nodes.size())
                    continue;
                lines.push_back({
                    .lead = std::u8string { workspace_kind_text(workspace.kind) }
                    , .text = node_relative_path(*state.result, workspace.node) + u8" · " + format_bytes(state.result->nodes[workspace.node].allocated_bytes)
                });
            }
            if (workspaces.size() > shown_limit)
                lines.push_back({ .text = u8"… " + format_count(workspaces.size() - shown_limit) + u8"곳 더" });
            return lines;
        }

        // 안내 줄이다(lightbulb, 주의 색). 무엇을 하면 좋은지 한 줄로 말한다(design.md 상세 카드).
        [[nodiscard]] std::u8string advice_text(const app_state& state, const scan_node& item, const node_index node, const verdict* const value)
        {
            if (value == nullptr)
            {
                if (item.is_directory() == false)
                    return {};
                // 아래 "산출물로 지정…"이 꺼진 곳(여러 작업 영역 모드의 작업 영역 밖·작업 영역 루트)에서 그것을 권하지 않는다.
                const quick_rule_availability availability { assess_quick_rules(state) };
                if (availability.mark_artifact)
                    return u8"빌드가 만든 폴더면 산출물로 지정하세요. 다음부터 자동으로 찾습니다.";
                // 작업 영역 밖의 폴더는 "같은 이름 모두"만 뜻이 있다(assess_quick_rules). 작업 영역 루트 같은 다른 까닭이면 말하지 않는다.
                if (availability.mark_same_name && availability.mark_artifact_reason.ends_with(u8"작업 영역 밖입니다"))
                    return u8"작업 영역 밖입니다 — 규칙 ▸ 같은 이름 모두 산출물로…";
                return {};
            }
            if (value->node != node || value->grade == confidence::protected_)
                return {};
            if (user_rule_overrides_builtin(value->rule_id))
                return u8"산출물이면 산출물로, 남길 폴더면 예외로 지정해 두세요.";
            if (value->grade == confidence::medium)
                return u8"지워도 되면 체크하고, 남길 폴더면 예외로 지정하세요.";
            return {};
        }

        // 아이콘 하나와 흐린 11px 글 한 줄이다(권고 💡, 요약 카드의 안내 ⓘ). 글의 id는 owner + "-text"다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> glyph_line(const std::u8string& owner, const std::u8string& text_owner, std::u8string text, const char32_t glyph, theme_color color)
        {
            auto row { make_row(owner, 6.0f) };
            auto glyph_column { make_column(owner + u8"-glyph-column", 0.0f) };
            glyph_column->add_gap(1.0f);
            glyph_column->add(std::make_unique<glyph_mark>(owner + u8"-glyph", glyph, 14.0f, std::move(color)), 14.0f);
            glyph_column->add_flexible_gap();
            row->add(std::move(glyph_column), { .length = 14.0f });
            row->add_flexible(make_label(text_owner, std::move(text), 11.0f, luil::label_color_role::dim));
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_advice(std::u8string text)
        {
            return glyph_line(u8"detail-advice", u8"detail-advice-text", std::move(text), luil::codicons::icon_lightbulb
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
            );
        }

        // 명령을 부르는 카드 단추다. 켜짐·꺼진 이유는 메뉴 막대·우클릭 메뉴와 같은 판단이고, 글은 명령 표의 짧은 글이다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> command_button(const app_state& state, std::u8string owner, const std::u8string_view id, const char32_t glyph)
        {
            auto button {
                make_text_button(std::move(owner), command_surface_label(state, id, command_surface::detail_card), luil::text_button_visual::normal, glyph
                    , luil::make_message_action(run_command_intent { std::u8string { id } })
                    , evaluate_command(state, id).enabled
                )
            };
            button->set_tooltip(command_card_tooltip(state, id));
            return button;
        }

        // 조건·예외가 판정한 곳에서 그 항목을 규칙·예외 관리로 여는 단추다("조건 편집…", "예외 편집…").
        [[nodiscard]] std::unique_ptr<luil::ui_element> edit_button(std::u8string owner, std::u8string label, const rules_tab tab, const std::u8string& id, std::u8string tooltip)
        {
            auto button {
                make_text_button(std::move(owner), std::move(label), luil::text_button_visual::normal, luil::codicons::icon_edit
                    , luil::make_message_action(open_rules_intent { tab, id })
                )
            };
            button->set_tooltip(std::move(tooltip));
            return button;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> wrap_panel(std::unique_ptr<luil::ui_element> column)
        {
            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"detail-card" }, std::move(config)) };
            panel->set_content(std::move(column));
            return panel;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_path_row(const app_state& state, const std::u8string& absolute)
        {
            auto path { make_row(u8"detail-path-row", 2.0f) };
            luil::label_config path_config {};
            path_config.text = absolute;
            path_config.font_size = 11.0f;
            path_config.elide = luil::text_elide::start;
            auto path_label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"detail-path" }, std::move(path_config)) };
            path_label->set_tooltip(absolute);
            path_label->set_hit_opaque(false);
            path->add_flexible(std::move(path_label));
            // 복사·탐색기는 메뉴·단축키와 같은 명령이다(복사하면 알림이 뜬다).
            path->add(make_icon_button(u8"detail-copy", luil::codicons::icon_copy, command_tooltip_text(state, command_ids::copy_path)
                    , luil::make_message_action(run_command_intent { std::u8string { command_ids::copy_path } })
                ), { .length = path_button_size, .cross_length = path_button_size }
            );
            path->add(make_icon_button(u8"detail-reveal", luil::codicons::icon_link_external, command_tooltip_text(state, command_ids::reveal)
                    , luil::make_message_action(run_command_intent { std::u8string { command_ids::reveal } })
                ), { .length = path_button_size, .cross_length = path_button_size }
            );
            return path;
        }

        // 선택이 없을 때의 요약이다: 연 곳의 이름·종류, 경로, 전체·산출물·체크·후보, 누르면 근거가 보인다는 안내.
        // 근거 상자의 줄을 카드 안쪽 폭에 맞춰 나눈다. 폭을 모르면(0) 그대로 두고 줄임표에 맡긴다.
        [[nodiscard]] std::vector<mono_line> fit_lines(std::vector<mono_line> lines, const float panel_width)
        {
            if (panel_width <= 0.0f)
                return lines;
            return wrap_mono_lines(lines, panel_width - padding_x * 2.0f);
        }

        [[nodiscard]] detail_card_view build_summary(const app_state& state, const float panel_width)
        {
            const scan_result& result { *state.result };
            const bool folder_root { state.mode == open_mode::folder_of_workspaces && state.classes != nullptr };
            auto column { make_column(u8"detail-column", line_gap, luil::edge_insets::symmetric(padding_x, padding_y)) };
            float height { padding_y * 2.0f };

            auto title { make_row(u8"detail-title-row", 6.0f) };
            title->add_fit(make_label(u8"detail-name", state.workspace_name, 13.0f, luil::label_color_role::primary, luil::font_weight::bold));
            if (folder_root)
            {
                title->add_fit(make_neutral_badge(u8"detail-badge-mode", u8"여러 작업 영역"));
                title->add_fit(make_neutral_badge(u8"detail-badge-workspaces", u8"작업 영역 " + format_count(state.classes->workspaces.size()) + u8"개"));
            }
            else
            {
                title->add_fit(make_neutral_badge(u8"detail-badge-mode", u8"작업 영역"));
            }
            title->add_flexible_gap();
            column->add(std::move(title), title_height);
            height += title_height;

            column->add(make_path_row(state, to_utf8(node_absolute_path(result, 0))), path_height);
            height += line_gap + path_height;

            const workspace_totals& totals { state.totals };
            auto numbers { make_row(u8"detail-numbers", 12.0f) };
            numbers->add_flexible(number_column(u8"detail-total", u8"전체", format_bytes(totals.total_bytes)));
            numbers->add_flexible(number_column(u8"detail-artifacts", u8"산출물", format_bytes(totals.artifact_bytes)));
            numbers->add_flexible(number_column(u8"detail-checked", u8"체크", format_bytes(totals.selected_bytes)));
            numbers->add_flexible(number_column(u8"detail-candidates", u8"후보", format_count(totals.candidate_count) + u8"곳"));
            column->add(std::move(numbers), numbers_height);
            height += line_gap + numbers_height;

            if (folder_root)
            {
                std::vector<mono_line> lines { fit_lines(workspace_lines(state), panel_width) };
                const float evidence_height { mono_box::height_for(lines.size()) };
                column->add(std::make_unique<mono_box>(u8"detail-evidence", std::move(lines), luil::text_elide::end), evidence_height);
                height += line_gap + evidence_height;
            }

            // 시안(StatesV2)의 ⓘ 아이콘을 앞에 둔다. 글의 id는 그대로 detail-empty-hint다.
            column->add(glyph_line(u8"detail-empty-hint-row", u8"detail-empty-hint", u8"칸이나 행을 누르면 판정 근거가 보입니다.", luil::codicons::icon_info
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            ), hint_height);
            height += line_gap + hint_height;

            detail_card_view view {};
            view.element = wrap_panel(std::move(column));
            view.height = height;
            return view;
        }
    }

    detail_card_view build_detail_card(const app_state& state, const float panel_width)
    {
        detail_card_view view {};
        if (state.result == nullptr || state.result->nodes.empty())
            return view;

        const scan_result& result { *state.result };
        const node_index node { state.selected.empty() ? no_node : find_node_by_relative_path(result, state.selected) };
        if (node == no_node || node == 0)
            return build_summary(state, panel_width);
        const scan_node& item { result.nodes[node] };
        const verdict* const value { covering_verdict(state, node) };
        const std::u8string absolute { to_utf8(node_absolute_path(result, node)) };
        const bool exclusion { value != nullptr && value->rule_id.starts_with(u8"EX-") };
        const bool condition { value != nullptr && value->rule_id.starts_with(u8"US-") };

        auto column { make_column(u8"detail-column", line_gap, luil::edge_insets::symmetric(padding_x, padding_y)) };
        float height { padding_y * 2.0f };

        // 제목 줄: 이름 + 배지들 + 오른쪽 끝 "체크". 체크 상자는 표의 그 행 체크와 같은 값이고, 체크할 수 없는 곳(보호·후보 밖)에는 두지 않는다.
        auto title { make_row(u8"detail-title-row", 6.0f) };
        auto name { make_label(u8"detail-name", item.name, 13.0f, luil::label_color_role::primary, luil::font_weight::bold) };
        name->set_tooltip(item.name);
        title->add_fit(std::move(name));
        if (value == nullptr)
        {
            title->add_fit(make_neutral_badge(u8"detail-badge-class", u8"기타"));
            title->add_fit(make_neutral_badge(u8"detail-badge-rule", u8"판정 없음"));
        }
        else if (exclusion)
        {
            title->add_fit(make_class_badge(u8"detail-badge-class", display_class_of(*value), value->grade));
            title->add_fit(make_neutral_badge(u8"detail-badge-rule", u8"예외 폴더"));
        }
        else
        {
            title->add_fit(make_class_badge(u8"detail-badge-class", display_class_of(*value), value->grade));
            if (value->grade != confidence::protected_)
                title->add_fit(make_cost_badge(u8"detail-badge-cost", value->cost));
            if (condition)
                title->add_fit(make_neutral_badge(u8"detail-badge-rule", u8"산출물 조건"));
            else if (const artifact_rule* const rule { find_rule(value->rule_id) }; rule != nullptr)
                title->add_fit(make_neutral_badge(u8"detail-badge-rule", std::u8string { rule->name }));
        }
        title->add_flexible_gap();
        if (const artifact_row* const row { state.rows != nullptr ? find_row(*state.rows, state.selected) : nullptr }; row != nullptr && row->checkable)
        {
            luil::check_config check {};
            check.owner = u8"detail-check";
            check.label = u8"체크";
            check.checked = state.checked.contains(row->key);
            check.toggle = luil::make_message_action(toggle_check_intent { row->key });
            check.tooltip = check.checked ? u8"이 항목의 체크를 풉니다 (Space)" : u8"이 항목을 휴지통으로 보낼 목록에 넣습니다 (Space)";
            title->add_fit(std::make_unique<luil::check_element>(std::move(check)));
        }
        column->add(std::move(title), title_height);
        height += title_height;

        column->add(make_path_row(state, absolute), path_height);
        height += line_gap + path_height;

        auto numbers { make_row(u8"detail-numbers", 12.0f) };
        numbers->add_flexible(number_column(u8"detail-allocated", u8"할당 크기", format_bytes(item.allocated_bytes)));
        numbers->add_flexible(number_column(u8"detail-logical", u8"논리 크기", format_bytes(item.logical_bytes)));
        numbers->add_flexible(number_column(u8"detail-files", u8"파일", item.is_directory() ? format_count(item.file_count) + u8"개" : u8"—"));
        numbers->add_flexible(number_column(u8"detail-folders", u8"폴더", item.is_directory() ? format_count(item.directory_count) + u8"개" : u8"—"));
        column->add(std::move(numbers), numbers_height);
        height += line_gap + numbers_height;

        std::vector<mono_line> lines { fit_lines(evidence_lines(state, node, value), panel_width) };
        const float evidence_height { mono_box::height_for(lines.size()) };
        const confidence grade { value != nullptr ? value->grade : confidence::needs_ai };
        column->add(std::make_unique<mono_box>(u8"detail-evidence", std::move(lines), luil::text_elide::end
                , [grade](const luil::ui_color_palette& palette, const luil::color_theme theme) { return grade_color(grade, theme, palette); }
            ), evidence_height
        );
        height += line_gap + evidence_height;

        if (std::u8string advice { advice_text(state, item, node, value) }; advice.empty() == false)
        {
            column->add(make_advice(std::move(advice)), hint_height);
            height += line_gap + hint_height;
        }

        // 단추 줄: "예외로 지정…" → "산출물로 지정…" · 오른쪽 끝 "여기로 확대". 예외·조건이 판정한 곳은 그 자리에 "예외 편집…"·"조건 편집…"을 둔다
        // — 잘못 지정한 것을 그 자리에서 되돌리는 길이다. 같은 곳에 조건을 하나 더 만들어도 앞선 조건이 이기므로 "산출물로 지정…"은 두지 않는다.
        auto actions { make_row(u8"detail-actions", 6.0f) };
        if (exclusion)
            actions->add_fit(edit_button(u8"detail-edit-exclusion", u8"예외 편집…", rules_tab::exclusions, value->rule_id, u8"규칙·예외 관리에서 예외 " + value->rule_id + std::u8string { object_particle(value->rule_id) } + u8" 엽니다"));
        else
            actions->add_fit(command_button(state, u8"detail-mark-exclusion", command_ids::mark_exclusion, luil::codicons::icon_shield));
        if (condition)
            actions->add_fit(edit_button(u8"detail-edit-condition", u8"조건 편집…", rules_tab::conditions, value->rule_id, u8"규칙·예외 관리에서 조건 " + value->rule_id + std::u8string { object_particle(value->rule_id) } + u8" 엽니다"));
        else if (exclusion == false)
            actions->add_fit(command_button(state, u8"detail-mark-artifact", command_ids::mark_artifact, luil::codicons::icon_add));
        actions->add_flexible_gap();
        actions->add_fit(command_button(state, u8"detail-zoom", command_ids::zoom, luil::codicons::icon_zoom_in));
        column->add(std::move(actions), actions_height);
        height += line_gap + actions_height;

        view.element = wrap_panel(std::move(column));
        view.height = height;
        return view;
    }
}
