#include "presentation/views/detail_card.h"

#include "domain/size_format.h"
#include "domain/classifier.h"
#include "domain/text_catalog.h"
#include "presentation/category_colors.h"
#include "presentation/commands.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/rules_editor.h"
#include "presentation/views/view_parts.h"
#include "presentation/workspace_groups.h"
#include "presentation/workspace_view_model.h"

#include "luil/generated/codicons.h"
#include "luil/ui/check_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/scroll_area_element.h"

#include <algorithm>
#include <array>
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
        // 제목 줄 끝 "체크"와 그 앞 배지 사이의 최소 빈 자리다.
        constexpr float title_trailing_gap { 12.0f };
        constexpr float path_height { 22.0f };
        constexpr float path_button_size { 22.0f };
        constexpr float numbers_height { 36.0f };
        constexpr float hint_height { 16.0f };
        constexpr float actions_height { 28.0f };
        // 근거 상자가 한 번에 보이는 줄 수의 상한이다(나눈 줄 기준). 넘는 줄은 상자 안에서 흘린다 — 1280×800에서 흔한 CMake 빌드
        // 트리 근거(10줄 안팎)는 흘리지 않고 다 보인다. 창이 낮으면 표가 행 6개를 보일 자리를 남기도록 이보다 더 줄인다.
        constexpr std::size_t maximum_evidence_lines { 12 };
        // 근거 상자를 흘리는 창의 모서리다. mono_box의 바탕과 같은 값이라 흘리지 않는 상자와 같은 모양이다.
        constexpr float evidence_corner { 3.0f };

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
                lines.push_back({ .text = directory ? tr(u8"detail.no_rule_folder") : tr(u8"detail.no_rule_file") });
                return lines;
            }
            if (value->node != node)
                lines.push_back({ .text = tr(u8"detail.parent", { { u8"path", node_relative_path(*state.result, value->node) } }) });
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
                    names += tr(u8"detail.more_names");
                lines.push_back({ .text = tr(u8"detail.blocked", { { u8"count", format_count(value->blockers.size()) }, { u8"names", names } }) });
            }
            // 줄을 자르지 않는다. 보이는 줄 수는 make_evidence가 묶고, 넘는 줄은 상자 안에서 흘려 본다.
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
            case workspace_kind::project:
                return tr(u8"workspace.project");
            case workspace_kind::repository:
                return tr(u8"detail.repository");
            }
            return tr(u8"detail.repository");
        }

        // 폴더 열기로 연 루트의 근거 상자다: 찾은 작업 영역을 크기 순으로 몇 곳 보인다(다음 단계의 사이드바가 전부를 보인다).
        [[nodiscard]] std::vector<mono_line> workspace_lines(const app_state& state)
        {
            constexpr std::size_t shown_limit { 5 };
            std::vector<mono_line> lines {};
            const std::vector<discovered_workspace>& workspaces { state.classes->workspaces };
            if (workspaces.empty())
            {
                lines.push_back({ .text = tr(u8"detail.no_workspace") });
                return lines;
            }
            lines.push_back({ .text = tr(u8"detail.classified", { { u8"count", format_count(workspaces.size()) } }) });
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
                lines.push_back({ .text = tr(u8"detail.more_workspaces", { { u8"count", format_count(workspaces.size() - shown_limit) } }) });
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
                    return tr(u8"detail.artifact_hint");
                // 작업 영역 밖의 폴더는 "같은 이름 모두"만 뜻이 있다(assess_quick_rules). 작업 영역 루트 같은 다른 까닭이면 말하지 않는다.
                if (availability.mark_same_name && availability.outside_workspaces)
                    return tr(u8"detail.outside_hint");
                return {};
            }
            if (value->node != node || value->grade == confidence::protected_)
                return {};
            if (user_rule_overrides_builtin(value->rule_id))
                return tr(u8"detail.classify_hint");
            if (value->grade == confidence::medium)
                return tr(u8"detail.cleanup_hint");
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
                make_text_button(owner, command_surface_label(state, id, command_surface::detail_card), luil::text_button_visual::normal, glyph
                    , luil::make_message_action(run_command_intent { .id = std::u8string { id }, .origin = { kind_button, owner }, .origin_pane = u8"pane-detail" })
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
                make_text_button(owner, std::move(label), luil::text_button_visual::normal, luil::codicons::icon_edit
                    , luil::make_message_action(open_rules_intent { .tab = tab, .select = id, .origin = { kind_button, owner }, .origin_pane = u8"pane-detail" })
                )
            };
            button->set_tooltip(std::move(tooltip));
            return button;
        }

        // 제목 줄 끝의 "체크" 상자다. 보조 기술 이름은 "<이름> 체크"다(design.md 보조 기술 이름).
        //  - 앞 판 luil check_element는 보이는 글(label)을 접근 이름보다 먼저 읽었다. 그래서 상자는 글 없이 두고 이름을 따로
        //    주며, 옆의 "체크" 글은 그냥 글이다 — 눌러도 같은 동작이라 누르는 자리는 그대로다.
        //  - luil 7695e7d는 set_access_name을 보이는 글보다 먼저 읽는다(check_element.cpp:344-346). 앱은 아직 나눈 그대로 둔다 —
        //    시안·결정이 먼저다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> labeled_check(luil::check_config check, std::u8string name)
        {
            const std::u8string owner { check.owner };
            const luil::ui_action toggle { check.toggle };
            const std::u8string tooltip { check.tooltip };
            check.label.clear();
            // 상자와 글 사이는 6이다(MainV2). 4면 상자 테와 "체"가 1px로 붙어 보인다.
            auto row { make_row(owner + u8"-row", 6.0f) };
            auto box { std::make_unique<luil::check_element>(std::move(check)) };
            box->set_access_name(std::move(name));
            // 글은 상자의 누르는 자리를 넓힐 뿐이다. 상자가 꺼져 있으면 글도 누를 수 없다 — 상자 밖으로 새 체크 길을 내지 않는다.
            const bool enabled { box->enabled() };
            row->add(std::move(box), { .length = luil::check_box_size, .cross_length = luil::check_row_height });
            auto text { make_label(owner + u8"-label", tr(u8"detail.check"), 12.0f) };
            text->set_tooltip(tooltip);
            if (toggle != nullptr && enabled)
            {
                text->set_hit_opaque(true);
                text->set_cursor(luil::ui_cursor::hand);
                text->set_action(luil::ui_trigger::left_click, toggle);
            }
            row->add_fit(std::move(text));
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> wrap_panel(std::unique_ptr<luil::ui_element> column)
        {
            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"detail-card" }, std::move(config)) };
            panel->set_content(std::move(column));
            // 보조 기술에 "선택한 항목" 영역으로 선다(design.md 보조 기술 이름). panel은 구조라 이름을 주어도 접힌다.
            return make_region(u8"detail-region", luil::access_role::group, tr(u8"detail.selection"), std::move(panel));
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
            path->add(make_icon_button(u8"detail-copy", luil::codicons::icon_copy, icon_name(command_label(state, command_ids::copy_path)), command_tooltip_text(state, command_ids::copy_path)
                    , luil::make_message_action(run_command_intent { std::u8string { command_ids::copy_path } })
                ), { .length = path_button_size, .cross_length = path_button_size }
            );
            path->add(make_icon_button(u8"detail-reveal", luil::codicons::icon_link_external, icon_name(command_label(state, command_ids::reveal)), command_tooltip_text(state, command_ids::reveal)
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

        struct evidence_view
        {
            std::unique_ptr<luil::ui_element> element {};
            float height { 0.0f };
        };

        // 근거 상자다. room은 상자가 쓸 수 있는 높이(논리 픽셀)이고 0이면 상한이 없다(maximum_evidence_lines만 묶는다).
        //  - 줄이 다 들면 지금까지와 같은 상자 하나다 — Tab 자리도 늘지 않는다.
        //  - 넘치면 상자를 높이 상한에 묶고 안에서 흘린다(흘림 막대·휠·막대의 키·UIA Scroll). 접고 펴는 토글 대신 흘림을 고른 까닭:
        //    펴면 표가 다시 6행 아래로 내려가고, 접힌 상태가 선택마다 따로 남아야 한다. 흘림은 카드 높이를 바꾸지 않고 모든 줄을 그 자리에서
        //    읽게 한다. 이름·경로·수치·단추 줄은 늘 보인다.
        //  - 보조 기술에는 흘리는 창 "판정 근거" 안의 글 하나로 선다. 글의 이름은 잘린 줄 없이 모든 근거다.
        [[nodiscard]] evidence_view make_evidence(const app_state& state, const std::vector<mono_line>& raw, const float panel_width, const float room, theme_color lead_color)
        {
            std::vector<mono_line> lines { fit_lines(raw, panel_width) };
            std::size_t visible { maximum_evidence_lines };
            if (room > 0.0f)
                visible = std::clamp<std::size_t>(mono_box::lines_for(room), 1, maximum_evidence_lines);
            evidence_view view {};
            if (lines.size() <= visible)
            {
                view.height = mono_box::height_for(lines.size());
                view.element = std::make_unique<mono_box>(u8"detail-evidence", std::move(lines), luil::text_elide::end, std::move(lead_color));
                return view;
            }

            // 막대가 선 만큼 좁아진 폭으로 다시 나눈다. 그러지 않으면 줄 끝이 막대 밑으로 들어가 줄임표가 붙는다.
            if (panel_width > 0.0f)
                lines = wrap_mono_lines(raw, panel_width - padding_x * 2.0f - luil::scroll_area_bar_width);
            const float content_height { mono_box::height_for(lines.size()) };
            view.height = mono_box::height_for(visible);
            const float maximum { std::max(0.0f, content_height - view.height) };
            const std::u8string key { state.selected };
            auto box { std::make_unique<mono_box>(u8"detail-evidence", std::move(lines), luil::text_elide::end, std::move(lead_color)) };
            box->set_background(false);

            luil::scroll_area_config scroll {};
            scroll.owner = u8"detail-evidence-scroll";
            scroll.content_height = content_height;
            scroll.scroll_offset = state.evidence_scroll_key == key ? std::min(state.evidence_scroll, maximum) : 0.0f;
            scroll.scroll = [key, maximum](const float delta) { return luil::make_app_action(evidence_scroll_intent { key, delta, false, maximum }); };
            scroll.scroll_to = [key, maximum](const float offset) { return luil::make_app_action(evidence_scroll_intent { key, offset, true, maximum }); };
            scroll.scroll_to_percent = [key, maximum](const float percent)
            {
                return luil::make_app_action(evidence_scroll_intent { key, maximum * std::clamp(percent, 0.0f, 100.0f) / 100.0f, true, maximum });
            };
            // 흘린 쪽에 그림자를 드리워 위·아래에 줄이 더 있다는 것을 보인다(도움말 단축키 목록과 같다).
            scroll.edges = { .shadows = true };
            auto area { std::make_unique<luil::scroll_area_element>(std::move(scroll)) };
            area->set_content(std::move(box));
            area->set_access_name(tr(u8"detail.explanation"));

            luil::panel_config frame {};
            frame.background = [](const luil::ui_color_palette& palette) { return palette.window_background; };
            frame.corner_radius = evidence_corner;
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"detail-evidence-frame" }, std::move(frame)) };
            panel->set_content(std::move(area));
            view.element = std::move(panel);
            return view;
        }

        // 근거 상자가 쓸 수 있는 높이다. available은 카드 전체의 상한(0이면 없음), used는 근거 상자 밖의 높이다.
        // 상한이 있는데 남는 것이 없으면 아주 작은 값을 돌려 상자가 한 줄로 선다(0은 "상한 없음"이라 쓰지 않는다).
        [[nodiscard]] float evidence_room(const float available, const float used) noexcept
        {
            if (available <= 0.0f)
                return 0.0f;
            return std::max(0.01f, available - used);
        }

        // 두 줄까지 감싸는 흐린 안내 글이다(ⓘ 앞).
        [[nodiscard]] std::unique_ptr<luil::ui_element> wrapped_hint(const std::u8string& owner, std::u8string text)
        {
            auto row { make_row(owner + u8"-row", 6.0f) };
            auto glyph_column { make_column(owner + u8"-glyph-column", 0.0f) };
            glyph_column->add_gap(1.0f);
            glyph_column->add(std::make_unique<glyph_mark>(owner + u8"-glyph", luil::codicons::icon_info, 14.0f
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            ), 14.0f);
            glyph_column->add_flexible_gap();
            row->add(std::move(glyph_column), { .length = 14.0f });
            luil::label_config label {};
            label.text = std::move(text);
            label.font_size = 11.0f;
            label.color = luil::label_color_role::dim;
            label.wrap = true;
            label.max_lines = 2;
            auto element { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, owner }, std::move(label)) };
            element->set_hit_opaque(false);
            row->add_flexible(std::move(element));
            return row;
        }

        // 폴더 열기의 "전체" 요약이다: 연 폴더 이름 + "여러 작업 영역" + 종류별 수, 경로, 작업 영역 · 전체 · 산출물 · 작업 영역 밖, 안내.
        [[nodiscard]] detail_card_view build_folder_summary(const app_state& state)
        {
            const workspace_overview& overview { *state.overview };
            auto column { make_column(u8"detail-column", line_gap, luil::edge_insets::symmetric(padding_x, padding_y)) };
            float height { padding_y * 2.0f };

            auto title { make_row(u8"detail-title-row", 6.0f) };
            title->add_fit(make_label(u8"detail-name", state.workspace_name, 13.0f, luil::label_color_role::primary, luil::font_weight::bold));
            title->add_fit(make_neutral_badge(u8"detail-badge-mode", tr(u8"detail.multiple")));
            std::u8string kinds {};
            constexpr std::array order { workspace_kind::cmake, workspace_kind::visual_studio, workspace_kind::project, workspace_kind::repository };
            for (const workspace_kind kind : order)
            {
                const std::size_t count { overview.kind_counts[static_cast<std::size_t>(kind)] };
                if (count == 0)
                    continue;
                if (kinds.empty() == false)
                    kinds += u8" · ";
                kinds += std::u8string { workspace_kind_short(kind) } + u8" " + format_count(count);
            }
            if (kinds.empty() == false)
                title->add_fit(make_neutral_badge(u8"detail-badge-workspaces", std::move(kinds)));
            title->add_flexible_gap();
            column->add(std::move(title), title_height);
            height += title_height;

            column->add(make_path_row(state, state.workspace_path), path_height);
            height += line_gap + path_height;

            auto numbers { make_row(u8"detail-numbers", 12.0f) };
            numbers->add_flexible(number_column(u8"detail-workspaces", tr(u8"detail.workspaces"), tr(u8"detail.number", { { u8"count", format_count(overview.workspaces.size()) } })));
            numbers->add_flexible(number_column(u8"detail-total", tr(u8"detail.total"), format_bytes(state.totals.total_bytes)));
            numbers->add_flexible(number_column(u8"detail-artifacts", tr(u8"detail.artifacts"), format_bytes(state.totals.artifact_bytes)));
            numbers->add_flexible(number_column(u8"detail-outside", tr(u8"detail.outside"), format_bytes(overview.outside_bytes)));
            column->add(std::move(numbers), numbers_height);
            height += line_gap + numbers_height;

            const std::u8string hint { overview.workspaces.empty()
                ? tr(u8"detail.empty_hint")
                : tr(u8"detail.filter_hint")
            };
            column->add(wrapped_hint(u8"detail-empty-hint", hint), hint_height * 2.0f);
            height += line_gap + hint_height * 2.0f;

            detail_card_view view {};
            view.element = wrap_panel(std::move(column));
            view.height = height;
            return view;
        }

        // 작업 영역 하나의 요약이다: 이름 + 종류(+ git), 경로, 전체 · 산출물 · 체크 · 후보, "여기로 확대" · "이 작업 영역만 열기".
        [[nodiscard]] detail_card_view build_workspace_summary(const app_state& state, const workspace_summary& summary)
        {
            auto column { make_column(u8"detail-column", line_gap, luil::edge_insets::symmetric(padding_x, padding_y)) };
            float height { padding_y * 2.0f };

            auto title { make_row(u8"detail-title-row", 6.0f) };
            auto name { make_label(u8"detail-name", summary.name, 13.0f, luil::label_color_role::primary, luil::font_weight::bold) };
            name->set_tooltip(summary.name);
            title->add_fit(std::move(name));
            title->add_fit(make_neutral_badge(u8"detail-badge-kind", std::u8string { workspace_kind_long(summary.kind) }));
            if (summary.has_git)
                title->add_fit(make_neutral_badge(u8"detail-badge-git", u8"git"));
            title->add_flexible_gap();
            column->add(std::move(title), title_height);
            height += title_height;

            const std::u8string absolute { workspace_absolute_path(state, summary.key) };
            column->add(make_path_row(state, absolute), path_height);
            height += line_gap + path_height;

            auto numbers { make_row(u8"detail-numbers", 12.0f) };
            numbers->add_flexible(number_column(u8"detail-total", tr(u8"detail.total"), format_bytes(summary.total_bytes)));
            numbers->add_flexible(number_column(u8"detail-artifacts", tr(u8"detail.artifacts")
                , summary.artifact_bytes > 0 ? format_bytes(summary.artifact_bytes) + u8" (" + percent_text(summary.artifact_bytes, summary.total_bytes) + u8")" : std::u8string { tr(u8"detail.none") }
            ));
            numbers->add_flexible(number_column(u8"detail-checked", tr(u8"editor.checked"), summary.checked_count > 0 ? format_bytes(summary.checked_bytes) : std::u8string { u8"—" }));
            numbers->add_flexible(number_column(u8"detail-candidates", tr(u8"detail.candidates"), tr(u8"detail.number", { { u8"count", format_count(summary.candidate_count) } })));
            column->add(std::move(numbers), numbers_height);
            height += line_gap + numbers_height;

            auto actions { make_row(u8"detail-actions", 6.0f) };
            auto zoom { make_text_button(u8"detail-zoom-workspace", tr(u8"detail.zoom"), luil::text_button_visual::normal, luil::codicons::icon_zoom_in
                , luil::make_message_action(zoom_workspace_intent { summary.key })
                , state.zoom != summary.key
            )
            };
            zoom->set_tooltip(tr(u8"detail.zoom_tip"));
            actions->add_fit(std::move(zoom));
            auto open { make_text_button(u8"detail-open-workspace", tr(u8"detail.open"), luil::text_button_visual::normal, luil::codicons::icon_folder_opened
                , luil::make_message_action(open_workspace_intent { absolute, open_mode::workspace })
            )
            };
            open->set_tooltip(tr(u8"detail.reopen", { { u8"path", absolute } }));
            actions->add_fit(std::move(open));
            actions->add_flexible_gap();
            column->add(std::move(actions), actions_height);
            height += line_gap + actions_height;

            detail_card_view view {};
            view.element = wrap_panel(std::move(column));
            view.height = height;
            return view;
        }

        // 표에서 여러 행을 골랐을 때다(StatesV2 여러 행 선택): "N개 선택" + "M개 체크됨", 세 상태 "체크", "<첫 경로> 외 N개" + 경로 복사,
        // 할당 크기 · 체크한 크기 · 파일 · 폴더. 근거와 빠른 지정 단추는 한 항목의 것이라 두지 않는다.
        //  - 수치는 선택이나 체크가 바뀔 때 센 값(selection_summary)이다. frame마다 고른 행을 돌지 않는다.
        [[nodiscard]] detail_card_view build_selection_summary(const app_state& state)
        {
            const table_selection_summary& summary { state.selection_summary };
            auto column { make_column(u8"detail-column", line_gap, luil::edge_insets::symmetric(padding_x, padding_y)) };
            float height { padding_y * 2.0f };

            auto title { std::make_unique<title_row>(u8"detail-title-row", 6.0f) };
            title->set_name(make_label(u8"detail-name", tr(u8"detail.selected", { { u8"count", format_count(summary.rows) } }), 13.0f, luil::label_color_role::primary, luil::font_weight::bold));
            title->add_badge(make_neutral_badge(u8"detail-badge-checked", tr(u8"detail.checked_count", { { u8"count", format_count(summary.checked) } })));
            if (summary.checkable > 0)
            {
                // 고른 행 모두에 같은 값을 준다(Space와 같은 명령). 다 체크돼 있으면 풀고, 아니면 체크한다(의심 행은 건너뛴다).
                const bool all { summary.checked > 0 && summary.open == 0 };
                luil::check_config check {};
                check.owner = u8"detail-check";
                check.label = tr(u8"detail.check");
                check.checked = all;
                check.mixed = summary.checked > 0 && all == false;
                check.toggle = luil::make_message_action(run_command_intent { std::u8string { command_ids::check_selected } });
                check.tooltip = all ? tr(u8"detail.uncheck_selected") : tr(u8"detail.check_selected");
                // 보이는 글은 "체크" 하나지만 보조 기술에는 무엇을 체크하는지 말한다(design.md 보조 기술 이름 "<이름> 체크").
                title->set_trailing(labeled_check(std::move(check), tr(u8"detail.check_count", { { u8"count", format_count(summary.rows) } })), title_trailing_gap);
            }
            column->add(std::move(title), title_height);
            height += title_height;

            // "<첫 경로> 외 N개"다(시안 "build\vs2026 외 4개"). 경로는 연 곳 기준 상대 경로라 짧고, 절대 경로는 툴팁에 둔다.
            // 길면 앞을 줄이고 "외 N개"는 늘 보인다.
            const std::u8string first { state.workspace_path.empty() ? summary.first : state.workspace_path + (state.workspace_path.ends_with(u8'\\') ? u8"" : u8"\\") + summary.first };
            auto path { make_row(u8"detail-path-row", 4.0f) };
            luil::label_config path_config {};
            path_config.text = summary.first;
            path_config.font_size = 11.0f;
            path_config.elide = luil::text_elide::start;
            auto path_label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"detail-path" }, std::move(path_config)) };
            path_label->set_tooltip(first);
            path_label->set_hit_opaque(false);
            path->add_flexible(std::move(path_label));
            path->add_fit(make_label(u8"detail-path-more", tr(u8"detail.more", { { u8"count", format_count(summary.rows - 1) } }), 11.0f, luil::label_color_role::dim));
            path->add(make_icon_button(u8"detail-copy", luil::codicons::icon_copy, icon_name(command_label(state, command_ids::copy_path)), command_tooltip_text(state, command_ids::copy_path)
                    , luil::make_message_action(run_command_intent { std::u8string { command_ids::copy_path } })
                ), { .length = path_button_size, .cross_length = path_button_size }
            );
            column->add(std::move(path), path_height);
            height += line_gap + path_height;

            auto numbers { make_row(u8"detail-numbers", 12.0f) };
            numbers->add_flexible(number_column(u8"detail-allocated", tr(u8"detail.allocated"), format_bytes(summary.allocated_bytes)));
            numbers->add_flexible(number_column(u8"detail-checked", tr(u8"detail.checked_size"), summary.checked > 0 ? format_bytes(summary.checked_bytes) : std::u8string { u8"—" }));
            numbers->add_flexible(number_column(u8"detail-files", tr(u8"detail.files"), tr(u8"detail.number", { { u8"count", format_count(summary.files) } })));
            numbers->add_flexible(number_column(u8"detail-folders", tr(u8"detail.folders"), tr(u8"detail.number", { { u8"count", format_count(summary.folders) } })));
            column->add(std::move(numbers), numbers_height);
            height += line_gap + numbers_height;

            detail_card_view view {};
            view.element = wrap_panel(std::move(column));
            view.height = height;
            return view;
        }

        // 작업 영역 밖 폴더다: 이름·경로·크기와 "판정하지 않습니다".
        [[nodiscard]] detail_card_view build_outside_summary(const app_state& state, const node_index node)
        {
            const scan_node& item { state.result->nodes[node] };
            auto column { make_column(u8"detail-column", line_gap, luil::edge_insets::symmetric(padding_x, padding_y)) };
            float height { padding_y * 2.0f };

            auto title { make_row(u8"detail-title-row", 6.0f) };
            auto name { make_label(u8"detail-name", item.name, 13.0f, luil::label_color_role::primary, luil::font_weight::bold) };
            name->set_tooltip(item.name);
            title->add_fit(std::move(name));
            title->add_fit(make_neutral_badge(u8"detail-badge-rule", tr(u8"detail.outside_workspace")));
            title->add_flexible_gap();
            column->add(std::move(title), title_height);
            height += title_height;

            column->add(make_path_row(state, to_utf8(node_absolute_path(*state.result, node))), path_height);
            height += line_gap + path_height;

            auto numbers { make_row(u8"detail-numbers", 12.0f) };
            numbers->add_flexible(number_column(u8"detail-allocated", tr(u8"detail.allocated"), format_bytes(item.allocated_bytes)));
            numbers->add_flexible(number_column(u8"detail-logical", tr(u8"detail.logical"), format_bytes(item.logical_bytes)));
            numbers->add_flexible(number_column(u8"detail-files", tr(u8"detail.files"), item.is_directory() ? tr(u8"detail.number", { { u8"count", format_count(item.file_count) } }) : u8"—"));
            numbers->add_flexible(number_column(u8"detail-folders", tr(u8"detail.folders"), item.is_directory() ? tr(u8"detail.number", { { u8"count", format_count(item.directory_count) } }) : u8"—"));
            column->add(std::move(numbers), numbers_height);
            height += line_gap + numbers_height;

            column->add(glyph_line(u8"detail-outside-row", u8"detail-outside-text", tr(u8"detail.outside_rule"), luil::codicons::icon_info
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            ), hint_height);
            height += line_gap + hint_height;
            // 판정이 없으니 "산출물로 지정…"은 꺼져 있다. 대신 켜진 길("같은 이름 모두")을 가리킨다(design.md 583행).
            column->add(make_advice(tr(u8"detail.outside_hint")), hint_height);
            height += line_gap + hint_height;

            detail_card_view view {};
            view.element = wrap_panel(std::move(column));
            view.height = height;
            return view;
        }

        // 산출물 안쪽 폴더·파일이다(후보가 아니고 바깥 후보에 흡수된 근거). 이 폴더를 말하되 체크는 품은 후보의 것이다.
        //  - 제목 줄의 체크 상자는 후보의 체크다. 이름이 "<후보 이름> 체크"라 무엇을 바꾸는지 말한다. 크기 지도의 Space·Ctrl+누르기와 같은
        //    길(tile_check_intent)이라 수동 파일 의심 후보는 새로 체크하지 않는다.
        //  - 안쪽 폴더만 따로 체크하는 길은 없다. [후보 고르기]가 표·지도에서 그 후보로 옮긴다.
        [[nodiscard]] detail_card_view build_inner_summary(const app_state& state, const node_index node, const artifact_row& owner)
        {
            const scan_result& result { *state.result };
            const scan_node& item { result.nodes[node] };
            const std::u8string& owner_name { result.nodes[owner.node].name };
            const verdict* const candidate { enclosing_candidate(*state.classes, node) };
            const bool split { candidate != nullptr && candidate->unit == delete_unit_kind::split };
            auto column { make_column(u8"detail-column", line_gap, luil::edge_insets::symmetric(padding_x, padding_y)) };
            float height { padding_y * 2.0f };

            auto title { std::make_unique<title_row>(u8"detail-title-row", 6.0f) };
            auto name { make_label(u8"detail-name", item.name, 13.0f, luil::label_color_role::primary, luil::font_weight::bold) };
            name->set_tooltip(item.name);
            title->set_name(std::move(name));
            title->add_badge(make_neutral_badge(u8"detail-badge-rule", tr(u8"detail.inside")));
            if (owner.checkable)
            {
                luil::check_config check {};
                check.owner = u8"detail-check";
                check.label = tr(u8"detail.check_name", { { u8"name", owner_name } });
                check.checked = state.checked.contains(owner.key);
                check.toggle = luil::make_message_action(tile_check_intent { state.selected });
                check.tooltip = check.checked
                    ? tr(u8"detail.uncheck_candidate", { { u8"name", owner_name } })
                    : owner.handwritten_suspect
                    ? tr(u8"detail.review_tip")
                    : owner.manual_only
                    ? tr(u8"detail.manual_only")
                    : (split
                        ? tr(u8"detail.mark_split", { { u8"name", owner_name } })
                        : tr(u8"detail.mark_whole", { { u8"name", owner_name } }))
                ;
                title->set_trailing(std::make_unique<luil::check_element>(std::move(check)), title_trailing_gap);
            }
            column->add(std::move(title), title_height);
            height += title_height;

            column->add(make_path_row(state, to_utf8(node_absolute_path(result, node))), path_height);
            height += line_gap + path_height;

            auto numbers { make_row(u8"detail-numbers", 12.0f) };
            numbers->add_flexible(number_column(u8"detail-allocated", tr(u8"detail.allocated"), format_bytes(item.allocated_bytes)));
            numbers->add_flexible(number_column(u8"detail-logical", tr(u8"detail.logical"), format_bytes(item.logical_bytes)));
            numbers->add_flexible(number_column(u8"detail-files", tr(u8"detail.files"), item.is_directory() ? tr(u8"detail.number", { { u8"count", format_count(item.file_count) } }) : u8"—"));
            numbers->add_flexible(number_column(u8"detail-folders", tr(u8"detail.folders"), item.is_directory() ? tr(u8"detail.number", { { u8"count", format_count(item.directory_count) } }) : u8"—"));
            column->add(std::move(numbers), numbers_height);
            height += line_gap + numbers_height;

            // 후보가 체크할 수 없는 판정이면(나눠 지울 단위가 없다) "함께 정리됩니다"가 거짓이 된다. 체크 상자도 두지 않았다.
            // 나눠 지우는 후보가 피해 가는 곳(열지 못한 폴더, 저장소·링크를 품은 조상)도 거짓이다 — 이 폴더는 남는다.
            const bool left { split && candidate_leaves_behind(result, *candidate, node) };
            std::u8string inner_line {};
            if (owner.checkable == false)
                inner_line = tr(u8"detail.locked", { { u8"name", owner_name } });
            else if (left)
                inner_line = tr(u8"detail.keep", { { u8"name", owner_name } });
            else
                inner_line = tr(u8"detail.remove", { { u8"name", owner_name } });
            column->add(glyph_line(u8"detail-inner-row", u8"detail-inner-text", inner_line, luil::codicons::icon_info
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            ), hint_height);
            height += line_gap + hint_height;

            // [후보 고르기]는 표·지도의 선택을 그 후보로 옮긴다. 오른쪽 끝은 다른 카드와 같은 "여기로 확대"다.
            auto actions { make_row(u8"detail-actions", 6.0f) };
            auto pick {
                make_text_button(u8"detail-pick-candidate", tr(u8"detail.pick"), luil::text_button_visual::link, luil::codicons::icon_arrow_up
                    , luil::make_message_action(select_node_intent { owner.key })
                )
            };
            pick->set_tooltip(tr(u8"detail.pick_tip", { { u8"name", owner_name } }));
            actions->add_fit(std::move(pick));
            actions->add_flexible_gap();
            actions->add_fit(command_button(state, u8"detail-zoom", command_ids::zoom, luil::codicons::icon_zoom_in));
            column->add(std::move(actions), actions_height);
            height += line_gap + actions_height;

            detail_card_view view {};
            view.element = wrap_panel(std::move(column));
            view.height = height;
            return view;
        }

        [[nodiscard]] detail_card_view build_summary(const app_state& state, const float panel_width, const float available_height)
        {
            const scan_result& result { *state.result };
            const bool folder_root { state.mode == open_mode::folder_of_workspaces && state.classes != nullptr };
            auto column { make_column(u8"detail-column", line_gap, luil::edge_insets::symmetric(padding_x, padding_y)) };
            float height { padding_y * 2.0f };

            if (folder_root && state.overview != nullptr)
                return build_folder_summary(state);

            auto title { make_row(u8"detail-title-row", 6.0f) };
            title->add_fit(make_label(u8"detail-name", state.workspace_name, 13.0f, luil::label_color_role::primary, luil::font_weight::bold));
            if (folder_root)
            {
                title->add_fit(make_neutral_badge(u8"detail-badge-mode", tr(u8"detail.multiple")));
                title->add_fit(make_neutral_badge(u8"detail-badge-workspaces", tr(u8"detail.workspace_count", { { u8"count", format_count(state.classes->workspaces.size()) } })));
            }
            else
            {
                title->add_fit(make_neutral_badge(u8"detail-badge-mode", tr(u8"detail.workspace")));
            }
            title->add_flexible_gap();
            column->add(std::move(title), title_height);
            height += title_height;

            column->add(make_path_row(state, to_utf8(node_absolute_path(result, 0))), path_height);
            height += line_gap + path_height;

            const workspace_totals& totals { state.totals };
            auto numbers { make_row(u8"detail-numbers", 12.0f) };
            numbers->add_flexible(number_column(u8"detail-total", tr(u8"detail.total"), format_bytes(totals.total_bytes)));
            numbers->add_flexible(number_column(u8"detail-artifacts", tr(u8"detail.artifacts"), format_bytes(totals.artifact_bytes)));
            numbers->add_flexible(number_column(u8"detail-checked", tr(u8"editor.checked"), format_bytes(totals.selected_bytes)));
            numbers->add_flexible(number_column(u8"detail-candidates", tr(u8"detail.candidates"), tr(u8"detail.locations", { { u8"count", format_count(totals.candidate_count) } })));
            column->add(std::move(numbers), numbers_height);
            height += line_gap + numbers_height;

            if (folder_root)
            {
                // 아래 안내 줄까지 뺀 자리가 근거 상자의 높이 상한이다.
                const float room { evidence_room(available_height, height + line_gap + line_gap + hint_height) };
                evidence_view evidence { make_evidence(state, workspace_lines(state), panel_width, room, {}) };
                column->add(std::move(evidence.element), evidence.height);
                height += line_gap + evidence.height;
            }

            // 시안(StatesV2)의 ⓘ 아이콘을 앞에 둔다. 글의 id는 그대로 detail-empty-hint다.
            column->add(glyph_line(u8"detail-empty-hint-row", u8"detail-empty-hint", tr(u8"detail.select_hint"), luil::codicons::icon_info
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            ), hint_height);
            height += line_gap + hint_height;

            detail_card_view view {};
            view.element = wrap_panel(std::move(column));
            view.height = height;
            return view;
        }
    }

    detail_card_view build_detail_card(const app_state& state, const float panel_width, const float available_height)
    {
        detail_card_view view {};
        if (state.result == nullptr || state.result->nodes.empty())
            return view;

        if (multi_selected(state))
            return build_selection_summary(state);
        const scan_result& result { *state.result };
        const node_index node { state.selected.empty() ? no_node : find_node_by_relative_path(result, state.selected) };
        if (node == no_node || node == 0)
        {
            // 고른 것이 없어도 작업 영역 하나를 보고 있으면(지도에서 확대, 사이드바) 표·사이드바와 같이 그 작업 영역의 요약이다.
            // "전체" 요약을 두면 표는 작업 영역 하나인데 카드는 연 폴더 전체를 말해 서로 맞지 않는다.
            if (const workspace_summary* const workspace { find_workspace(state, current_workspace(state)) }; workspace != nullptr)
                return build_workspace_summary(state, *workspace);
            return build_summary(state, panel_width, available_height);
        }
        // 폴더 열기에서 작업 영역 루트를 골랐으면 그 작업 영역의 요약, 작업 영역 밖이면 밖 폴더의 요약이다.
        if (const workspace_summary* const workspace { find_workspace(state, state.selected) }; workspace != nullptr && workspace_groups_active(state))
            return build_workspace_summary(state, *workspace);
        if (is_outside_workspaces(state, state.selected))
            return build_outside_summary(state, node);
        if (const artifact_row* const owner { enclosing_candidate_row(state, state.selected) }; owner != nullptr)
            return build_inner_summary(state, node, *owner);
        const scan_node& item { result.nodes[node] };
        const verdict* const value { covering_verdict(state, node) };
        const std::u8string absolute { to_utf8(node_absolute_path(result, node)) };
        const bool exclusion { value != nullptr && value->rule_id.starts_with(u8"EX-") };
        const bool condition { value != nullptr && value->rule_id.starts_with(u8"US-") };

        auto column { make_column(u8"detail-column", line_gap, luil::edge_insets::symmetric(padding_x, padding_y)) };
        float height { padding_y * 2.0f };

        // 제목 줄: 이름 + 배지들 + 오른쪽 끝 "체크". 체크 상자는 표의 그 행 체크와 같은 값이고, 체크할 수 없는 곳(보호·후보 밖)에는 두지 않는다.
        // 폭이 모자라면 이름을 먼저 줄이고 배지를 뒤(규칙 이름)부터 숨긴다. "체크"는 늘 오른쪽 끝에 선다(title_row).
        auto title { std::make_unique<title_row>(u8"detail-title-row", 6.0f) };
        auto name { make_label(u8"detail-name", item.name, 13.0f, luil::label_color_role::primary, luil::font_weight::bold) };
        name->set_tooltip(item.name);
        title->set_name(std::move(name));
        if (value == nullptr)
        {
            title->add_badge(make_neutral_badge(u8"detail-badge-class", tr(u8"detail.other")));
            title->add_badge(make_neutral_badge(u8"detail-badge-rule", tr(u8"editor.no_verdict")));
        }
        else if (exclusion)
        {
            title->add_badge(make_class_badge(u8"detail-badge-class", display_class_of(*value), value->grade));
            title->add_badge(make_neutral_badge(u8"detail-badge-rule", tr(u8"detail.exclusion")));
        }
        else
        {
            title->add_badge(make_class_badge(u8"detail-badge-class", display_class_of(*value), value->grade));
            // 비용은 표·크기 지도와 같은 값이다 — 다시 받을 의존성(_deps)을 품은 빌드 트리는 R2로 읽는다(표의 비용 칸이 R2인데 카드만
            // "재빌드 R1"이면 둘 중 하나가 틀린 것으로 읽힌다).
            if (value->grade != confidence::protected_)
                title->add_badge(make_cost_badge(u8"detail-badge-cost", value->contains_redownload && value->cost < regen_cost::r2_redownload ? regen_cost::r2_redownload : value->cost));
            if (condition)
                title->add_badge(make_neutral_badge(u8"detail-badge-rule", tr(u8"detail.condition")));
            else if (const artifact_rule* const rule { find_rule(value->rule_id) }; rule != nullptr)
                title->add_badge(make_neutral_badge(u8"detail-badge-rule", std::u8string { rule->name }));
        }
        if (const artifact_row* const row { find_row(state, state.selected) }; row != nullptr && row->checkable)
        {
            luil::check_config check {};
            check.owner = u8"detail-check";
            check.label = tr(u8"detail.check");
            check.checked = state.checked.contains(row->key);
            check.toggle = luil::make_message_action(toggle_check_intent { row->key });
            check.tooltip = check.checked ? tr(u8"detail.uncheck") : (row->manual_only ? tr(u8"detail.manual_only") : tr(u8"detail.mark"));
            title->set_trailing(labeled_check(std::move(check), tr(u8"detail.check_name", { { u8"name", item.name } })), title_trailing_gap);
        }
        column->add(std::move(title), title_height);
        height += title_height;

        column->add(make_path_row(state, absolute), path_height);
        height += line_gap + path_height;

        auto numbers { make_row(u8"detail-numbers", 12.0f) };
        numbers->add_flexible(number_column(u8"detail-allocated", tr(u8"detail.allocated"), format_bytes(item.allocated_bytes)));
        numbers->add_flexible(number_column(u8"detail-logical", tr(u8"detail.logical"), format_bytes(item.logical_bytes)));
        numbers->add_flexible(number_column(u8"detail-files", tr(u8"detail.files"), item.is_directory() ? tr(u8"detail.number", { { u8"count", format_count(item.file_count) } }) : u8"—"));
        numbers->add_flexible(number_column(u8"detail-folders", tr(u8"detail.folders"), item.is_directory() ? tr(u8"detail.number", { { u8"count", format_count(item.directory_count) } }) : u8"—"));
        column->add(std::move(numbers), numbers_height);
        height += line_gap + numbers_height;

        // 근거 상자 아래(안내 줄·단추 줄)를 먼저 센다. 근거 상자는 카드 상한에서 나머지를 뺀 자리 안에서 줄 수를 정한다.
        std::u8string advice { advice_text(state, item, node, value) };
        const float below { (advice.empty() ? 0.0f : line_gap + hint_height) + line_gap + actions_height };
        const float room { evidence_room(available_height, height + line_gap + below) };
        const confidence grade { value != nullptr ? value->grade : confidence::needs_ai };
        evidence_view evidence {
            make_evidence(state, evidence_lines(state, node, value), panel_width, room
                , [grade](const luil::ui_color_palette& palette, const luil::color_theme theme) { return grade_color(grade, theme, palette); }
            )
        };
        column->add(std::move(evidence.element), evidence.height);
        height += line_gap + evidence.height;

        if (advice.empty() == false)
        {
            column->add(make_advice(std::move(advice)), hint_height);
            height += line_gap + hint_height;
        }

        // 단추 줄: "예외로 지정…" → "산출물로 지정…" · 오른쪽 끝 "여기로 확대". 예외·조건이 판정한 곳은 그 자리에 "예외 편집…"·"조건 편집…"을 둔다
        // — 잘못 지정한 것을 그 자리에서 되돌리는 길이다. 같은 곳에 조건을 하나 더 만들어도 앞선 조건이 이기므로 "산출물로 지정…"은 두지 않는다.
        auto actions { make_row(u8"detail-actions", 6.0f) };
        if (exclusion)
            actions->add_fit(edit_button(u8"detail-edit-exclusion", tr(u8"detail.edit_exclusion"), rules_tab::exclusions, value->rule_id, tr(u8"detail.open_exclusion", { { u8"id", value->rule_id } })));
        else
            actions->add_fit(command_button(state, u8"detail-mark-exclusion", command_ids::mark_exclusion, luil::codicons::icon_shield));
        if (condition)
            actions->add_fit(edit_button(u8"detail-edit-condition", tr(u8"detail.edit_condition"), rules_tab::conditions, value->rule_id, tr(u8"detail.open_condition", { { u8"id", value->rule_id } })));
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
