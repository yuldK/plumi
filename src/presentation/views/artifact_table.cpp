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
        // 고른 행 왼쪽의 accent 표식이다(시안 "왼쪽 3px accent 표식"). 체크 칸이 왼쪽 끝을 내준다.
        constexpr float selection_mark_width { 3.0f };
        constexpr float check_mark_gap { 5.0f };
        // 세로 막대가 서면 본문이 그만큼 좁아진다. 비용 열이 잘리지 않게 미리 비운다.
        constexpr float scrollbar_reserve { 12.0f };
        constexpr float minimum_name_width { 120.0f };
        constexpr float row_height { 24.0f };
        constexpr float search_field_height { 24.0f };
        constexpr float minimum_search_width { 120.0f };

        constexpr std::u8string_view table_owner { u8"artifacts" };

        [[nodiscard]] std::vector<luil::table_column> make_columns(const app_state& state, const float width)
        {
            const float name_width {
                std::max(minimum_name_width, width - check_column_width - size_column_width - grade_column_width - cost_column_width - scrollbar_reserve)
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

    std::unique_ptr<luil::ui_element> build_artifact_head(const app_state& state)
    {
        const bool ready { state.stage == app_stage::main && state.rows != nullptr };
        auto row { make_row(u8"artifact-head", 8.0f, luil::edge_insets::symmetric(14.0f, 0.0f)) };
        row->add_fit(make_label(u8"artifact-head-title", u8"산출물 후보", 13.0f, luil::label_color_role::primary, luil::font_weight::semibold));
        row->add_fit(make_label(u8"artifact-head-count"
            , ready ? format_count(state.totals.candidate_count) + u8"개 · " + format_bytes(state.totals.candidate_bytes) : std::u8string { u8"—" }
            , 12.0f, luil::label_color_role::dim
        ));
        if (ready == false)
        {
            row->add_flexible_gap();
            return row;
        }
        // 찾기 칸이다. 이름·경로 부분 일치로 표의 행을 좁힌다(숨은 행의 체크는 그대로 남는다).
        luil::text_input_config search {};
        search.placeholder = u8"찾기 (Ctrl+F)";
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
            if (rows == nullptr || column.key != u8"name")
                return {};
            const artifact_row* const row { find_row(*rows, item.key) };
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
            return nullptr;
        };

        auto element { std::make_unique<luil::table_element>(std::move(table)) };
        // 머리글과 막대가 표의 이름을 물려받는다.
        element->set_access_name(u8"산출물 후보");
        return element;
    }
}
