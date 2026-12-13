#include "presentation/views/artifact_table.h"

#include "domain/size_format.h"
#include "presentation/category_colors.h"
#include "presentation/intents.h"
#include "presentation/views/view_parts.h"
#include "presentation/workspace_view_model.h"

#include "luil/generated/codicons.h"
#include "luil/ui/check_element.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/table_element.h"

#include <algorithm>
#include <set>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 열 폭이다(논리 픽셀, docs/design.md 표). 이름 열은 패널 폭에서 나머지를 뺀다.
        constexpr float check_column_width { 30.0f };
        constexpr float size_column_width { 96.0f };
        // 시안은 34지만 머리글 "등급"이 칸 여백(좌우 8) 안에 들지 않아 38로 둔다.
        constexpr float grade_column_width { 38.0f };
        constexpr float cost_column_width { 38.0f };
        // 규칙 ID(CM-01, US-12, EX-3) 한 개가 11px로 들어가는 폭이다(design.md 표).
        constexpr float rule_column_width { 50.0f };
        // 고른 행 왼쪽의 accent 표식이다(시안 "왼쪽 3px accent 표식"). 체크 칸이 왼쪽 끝을 내준다.
        constexpr float selection_mark_width { 3.0f };
        constexpr float check_mark_gap { 5.0f };
        // 세로 막대가 서면 본문이 그만큼 좁아진다. 비용 열이 잘리지 않게 미리 비운다.
        constexpr float scrollbar_reserve { 12.0f };
        constexpr float minimum_name_width { 120.0f };
        constexpr float row_height { 24.0f };
        constexpr float search_field_height { 24.0f };
        constexpr float minimum_search_width { 120.0f };

        // 빈 표 안내의 줄 높이다(제목 한 줄, 본문 두 줄, 단추 한 줄).
        constexpr float empty_title_height { 18.0f };
        constexpr float empty_body_height { 32.0f };
        constexpr float empty_action_height { 28.0f };

        constexpr std::u8string_view table_owner { u8"artifacts" };

        [[nodiscard]] std::vector<luil::table_column> make_columns(const app_state& state, const float width)
        {
            const float name_width {
                std::max(minimum_name_width, width - check_column_width - size_column_width - grade_column_width - cost_column_width - rule_column_width - scrollbar_reserve)
            };
            // 정렬은 앱이 한다(`build_visible_items`). 표는 머리글의 방향 표시만 그린다.
            const auto sort_of = [&state](const std::u8string_view key)
            {
                if (state.settings.sort_column != key)
                    return luil::sort_direction::none;
                return state.settings.sort_descending ? luil::sort_direction::descending : luil::sort_direction::ascending;
            };
            std::vector<luil::table_column> columns {};
            columns.push_back({ .key = u8"check", .header = u8"", .width = check_column_width, .min_width = check_column_width, .resizable = false, .sortable = false });
            columns.push_back({ .key = u8"name", .header = u8"이름", .width = name_width, .min_width = minimum_name_width, .elide = luil::text_elide::end, .sort = sort_of(u8"name"), .resizable = false });
            columns.push_back({ .key = u8"size", .header = u8"크기", .width = size_column_width, .align = luil::column_align::end, .sort = sort_of(u8"size"), .resizable = false });
            columns.push_back({ .key = u8"grade", .header = u8"등급", .width = grade_column_width, .min_width = grade_column_width, .sort = sort_of(u8"grade"), .resizable = false });
            columns.push_back({ .key = u8"cost", .header = u8"비용", .width = cost_column_width, .min_width = cost_column_width, .sort = sort_of(u8"cost"), .resizable = false });
            columns.push_back({ .key = u8"rule", .header = u8"규칙", .width = rule_column_width, .min_width = rule_column_width, .elide = luil::text_elide::end, .sort = sort_of(u8"rule"), .resizable = false });
            return columns;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_check_mark(const artifact_row& row, const bool checked)
        {
            if (row.checkable == false)
            {
                return std::make_unique<glyph_mark>(u8"artifact-lock:" + row.key, luil::codicons::icon_lock, 13.0f
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.disabled_foreground; }
                    , u8"보호 — 체크할 수 없습니다"
                );
            }
            luil::check_config config {};
            config.owner = u8"artifact-check:" + row.key;
            config.checked = checked;
            config.tooltip = row.label;
            config.toggle = luil::make_message_action(toggle_check_intent { row.key });
            auto check { std::make_unique<luil::check_element>(std::move(config)) };
            // 눌러도 초점은 표 본문에 남긴다 — 체크가 초점을 가져가면 그 뒤의 ↓가 표의 것이 아니다.
            check->set_tab_stop(false);
            check->set_pointer_focus_target({ luil::ui_element_kind::virtual_list, std::u8string { table_owner } });
            return check;
        }

        // [표식 3 | 여백 | 체크]다. 표식은 고른 행에만 칠하고, 안 고른 행도 자리는 비워 체크가 흔들리지 않는다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_check_cell(const artifact_row& row, const bool checked, const bool selected)
        {
            auto cell { make_row(u8"artifact-check-cell:" + row.key, 0.0f) };
            cell->set_hit_opaque(false);
            if (selected)
            {
                luil::panel_config mark {};
                mark.background = [](const luil::ui_color_palette& palette) { return palette.accent; };
                cell->add(std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"artifact-selected-mark" }, std::move(mark))
                    , { .length = selection_mark_width, .cross_length = row_height }
                );
            }
            else
            {
                cell->add_gap(selection_mark_width);
            }
            cell->add_gap(check_mark_gap);
            // 체크는 행 높이를 꽉 받아야 상자가 행 가운데에 선다.
            cell->add(make_check_mark(row, checked), { .weight = 1.0f, .cross_length = row_height });
            return cell;
        }
    }

    std::unique_ptr<luil::ui_element> build_artifact_empty(const app_state& state)
    {
        const bool filtering { state.search.text.empty() == false || state.highlight != 0 };
        auto column { make_column(u8"artifact-empty", 4.0f, luil::edge_insets::symmetric(16.0f, 14.0f)) };
        column->add_flexible_gap();

        auto glyph_row { make_row(u8"artifact-empty-glyph-row", 0.0f) };
        glyph_row->add_flexible_gap();
        glyph_row->add(std::make_unique<glyph_mark>(u8"artifact-empty-glyph", filtering ? luil::codicons::icon_search_stop : luil::codicons::icon_pass, 20.0f
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            ), 20.0f
        );
        glyph_row->add_flexible_gap();
        column->add(std::move(glyph_row), 22.0f);

        luil::label_config head {};
        head.text = filtering ? u8"맞는 항목이 없습니다" : u8"산출물 후보가 없습니다";
        head.font_size = 12.0f;
        head.weight = luil::font_weight::semibold;
        head.color = luil::label_color_role::primary;
        head.align = luil::text_align::center;
        auto title { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"artifact-empty-title" }, std::move(head)) };
        title->set_hit_opaque(false);
        column->add(std::move(title), empty_title_height);

        std::u8string text {};
        if (filtering == false)
            text = u8"정리할 빌드 산출물을 찾지 못했습니다. 기본 규칙이 놓친 폴더가 있으면 조건으로 더해 두세요.";
        else if (state.search.text.empty())
            text = u8"고른 분류에 맞는 후보가 없습니다.";
        else
            text = u8"“" + state.search.text + u8"”와 맞는 후보가 없습니다.";
        luil::label_config body {};
        body.text = text;
        body.font_size = 11.0f;
        body.color = luil::label_color_role::dim;
        body.align = luil::text_align::center;
        body.wrap = true;
        body.max_lines = 2;
        auto body_label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"artifact-empty-text" }, std::move(body)) };
        body_label->set_tooltip(std::move(text));
        body_label->set_hit_opaque(false);
        column->add(std::move(body_label), empty_body_height);

        auto action_row { make_row(u8"artifact-empty-action-row", 0.0f) };
        action_row->add_flexible_gap();
        if (filtering)
        {
            auto link { make_text_button(u8"artifact-empty-clear", u8"거르기 풀기", luil::text_button_visual::link, 0, luil::make_message_action(clear_filters_intent {})) };
            link->set_cursor(luil::ui_cursor::hand);
            link->set_tooltip(u8"검색어와 분류 거르기를 모두 풉니다 (Esc)");
            action_row->add_fit(std::move(link));
        }
        else
        {
            // 새 조건은 규칙·예외 관리의 "조건 추가"와 같은 기본값이다(처음부터 체크).
            user_artifact_rule rule {};
            rule.default_checked = true;
            auto add { make_text_button(u8"artifact-empty-add", u8"산출물 조건 추가…", luil::text_button_visual::normal, luil::codicons::icon_add
                    , luil::make_message_action(open_rules_with_draft_intent { .rule = std::move(rule) })
                )
            };
            add->set_tooltip(u8"규칙·예외 관리의 산출물 조건 탭에서 새 조건을 만듭니다");
            action_row->add_fit(std::move(add));
        }
        action_row->add_flexible_gap();
        column->add_gap(4.0f);
        column->add(std::move(action_row), empty_action_height);
        column->add_flexible_gap();
        return column;
    }

    std::u8string artifact_count_text(const app_state& state)
    {
        const std::u8string total { format_count(state.totals.candidate_count) };
        const bool filtering { state.search.text.empty() == false || state.highlight != 0 };
        if (filtering == false || state.rows == nullptr || state.row_items == nullptr)
            return total;
        // 보이는 후보 수는 row_items를 지을 때 센 값이다(refresh_visible_rows). frame마다 세지 않는다.
        return format_count(state.visible_candidates) + u8" / " + total;
    }

    std::unique_ptr<luil::ui_element> build_artifact_head(const app_state& state)
    {
        const bool ready { state.stage == app_stage::main && state.rows != nullptr };
        auto row { make_row(u8"artifact-head", 8.0f, luil::edge_insets::symmetric(14.0f, 0.0f)) };
        row->add_fit(make_label(u8"artifact-head-title", u8"산출물 후보", 13.0f, luil::label_color_role::primary, luil::font_weight::semibold));
        // 개수 배지다. 검색·분류 강조로 거르는 중이면 "보이는 후보 / 전체 후보"다(design.md 표 머리 막대).
        auto count { make_neutral_badge(u8"artifact-head-count", ready ? artifact_count_text(state) : std::u8string { u8"—" }) };
        if (ready)
            count->set_tooltip(u8"후보 " + format_count(state.totals.candidate_count) + u8"개 · " + format_bytes(state.totals.candidate_bytes));
        auto count_column { make_column(u8"artifact-head-count-column", 0.0f) };
        count_column->add_flexible_gap();
        count_column->add(std::move(count), pill_badge::height());
        count_column->add_flexible_gap();
        row->add_fit(std::move(count_column));
        if (ready == false)
        {
            row->add_flexible_gap();
            return row;
        }
        // 찾기 칸이다. 이름·경로 부분 일치로 표의 행을 좁힌다(숨은 행의 체크는 그대로 남는다).
        luil::text_input_config search {};
        search.placeholder = u8"이름·경로 찾기 (Ctrl+F)";
        search.leading_glyph = luil::codicons::icon_search;
        search.clear = luil::make_message_action(text_edit_intent { luil::text_edit_request { .target = target_search, .command = luil::text::text_edit_command::clear } });
        search.clear_tooltip = u8"찾기 지우기";
        auto field { std::make_unique<luil::text_input_element>(luil::ui_element_id { kind_search_input, std::u8string { search_input_owner } }
            , luil::make_text_input_view(state.search, state.search_composition, target_search), std::move(search)
        )
        };
        field->set_access_name(u8"산출물 찾기");
        row->add(std::move(field), { .weight = 1.0f, .cross_length = search_field_height, .minimum = minimum_search_width });
        return row;
    }

    std::unique_ptr<luil::ui_element> build_artifact_table(const app_state& state, const float width)
    {
        // 보일 행이 없으면 빈 머리글 대신 왜 비었는지와 다음 할 일을 보인다(design.md 결과 없음, 시안 StatesV2).
        if (state.rows != nullptr && state.row_items != nullptr && state.row_items->empty())
            return build_artifact_empty(state);

        luil::table_config table {};
        table.owner = std::u8string { table_owner };
        table.columns = make_columns(state, width);
        table.sort_request = [](const std::u8string& column) { return luil::make_app_action(table_sort_intent { column }); };

        // 칸 짓기는 tree를 짓는 동안 여러 번 불린다. 모델은 공유 포인터로만 잡고 frame마다 복사하지 않는다.
        const std::shared_ptr<const std::vector<artifact_row>> rows { state.rows };
        const auto checked { std::make_shared<const std::set<std::u8string>>(state.checked) };
        std::uint64_t largest { 0 };
        if (rows != nullptr)
        {
            for (const artifact_row& row : *rows)
                largest = std::max(largest, row.bytes);
        }

        luil::virtual_list_config& body { table.rows };
        body.shared_items = state.row_items;
        body.row_height = row_height;
        if (rows != nullptr && find_row(*rows, state.selected) != nullptr)
        {
            body.selected = state.selected;
            body.cursor = state.selected;
        }
        body.scroll_offset = state.table_scroll;
        body.select = [](const std::u8string& key) { return luil::make_app_action(select_node_intent { key }); };
        body.move = [](const std::u8string& key) { return luil::make_app_action(select_node_intent { key }); };
        // activate(Space·Enter)를 두지 않는다. 두면 표가 두 키를 삼켜 하나의 메시지로 만든다 — 명령 표의 Space(체크)와
        // Enter(확대)가 갈리지 않는다(luil virtual_list_config::activate).
        body.double_click = [](const std::u8string& key) { return luil::make_app_action(zoom_into_intent { key }); };
        body.context_menu = [](const std::u8string& key, const luil::ui_action_context& context)
        {
            return luil::make_app_action(open_node_menu_intent { key, context.x, context.y });
        };
        body.scroll = [](const float delta) { return luil::make_app_action(table_scroll_intent { delta }); };
        body.scroll_to = [](const float offset) { return luil::make_app_action(table_scroll_to_intent { offset }); };

        table.cell_text = [rows](const luil::virtual_list_item& item, std::size_t, const luil::table_column& column) -> std::u8string
        {
            if (rows == nullptr || (column.key != u8"name" && column.key != u8"rule"))
                return {};
            const artifact_row* const row { find_row(*rows, item.key) };
            if (column.key == u8"rule")
                return row != nullptr ? row->rule_id : std::u8string {};
            return row != nullptr ? row->label : item.label;
        };
        table.build_cell = [rows, checked, largest](const luil::virtual_list_item& item, std::size_t, const luil::table_column& column, const bool selected) -> std::unique_ptr<luil::ui_element>
        {
            if (rows == nullptr)
                return nullptr;
            const artifact_row* const row { find_row(*rows, item.key) };
            if (row == nullptr)
                return nullptr;
            const std::u8string id { column.key + u8":" + row->key };
            if (column.key == u8"check")
                return make_check_cell(*row, checked->contains(row->key), selected);
            if (column.key == u8"name")
            {
                // 체크할 수 없는 행만 흐리게 따로 짓는다. 나머지는 표가 글 한 줄로 그린다.
                if (row->checkable)
                    return nullptr;
                return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, row->label, 12.0f, luil::text_align::start
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.disabled_foreground; }
                );
            }
            if (column.key == u8"size")
            {
                const float fraction { largest > 0 ? static_cast<float>(static_cast<double>(row->bytes) / static_cast<double>(largest)) : 0.0f };
                return std::make_unique<size_cell>(luil::ui_element_id { kind_cell, id }, format_bytes(row->bytes), fraction, row->kind, row->checkable == false);
            }
            if (column.key == u8"grade")
            {
                const confidence grade { row->grade };
                return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, std::u8string { confidence_letter(grade) }, 12.0f, luil::text_align::start
                    , [grade](const luil::ui_color_palette& palette, const luil::color_theme theme) { return grade_color(grade, theme, palette); }
                );
            }
            if (column.key == u8"cost")
            {
                const regen_cost cost { row->cost };
                const bool dimmed { row->checkable == false };
                // 보호 행은 지울 일이 없어 비용을 말하지 않는다(시안).
                std::u8string text { dimmed ? std::u8string {} : std::u8string { regen_cost_label(cost) } };
                return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, std::move(text), 12.0f, luil::text_align::start
                    , [cost, dimmed](const luil::ui_color_palette& palette, luil::color_theme) { return dimmed ? palette.disabled_foreground : cost_color(cost, palette); }
                );
            }
            if (column.key == u8"rule")
            {
                // 툴팁을 달지 않는다. luil은 툴팁 있는 element를 hit 대상으로 삼아(ui_element::interactive) 그 칸의 누름이
                // 행에 닿지 않는다 — 조건·예외 행만 규칙 열에서 고르기·두 번 누르기·우클릭이 죽는다. 행을 고르면 상세 카드의 근거 상자가 규칙을 보인다.
                return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, row->rule_id, 11.0f, luil::text_align::start
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
                );
            }
            return nullptr;
        };

        auto element { std::make_unique<luil::table_element>(std::move(table)) };
        // 머리글과 막대가 표의 이름을 물려받는다.
        element->set_access_name(u8"산출물 후보");
        return element;
    }
}
