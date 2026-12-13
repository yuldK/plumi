#include "presentation/workspace_view_model.h"

#include "domain/delete_plan.h"
#include "presentation/intents.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace wsc {
    namespace {
        [[nodiscard]] std::size_t class_slot(const display_class value) noexcept
        {
            return static_cast<std::size_t>(value);
        }

        [[nodiscard]] std::u8string row_label(const std::u8string& key, const verdict& value)
        {
            if (value.grade != confidence::protected_)
                return key;
            // 보호 행은 왜 지울 수 없는지를 이름 뒤에 붙인다. 색만으로 말하지 않는다.
            const artifact_rule* const rule { find_rule(value.rule_id) };
            if (rule == nullptr)
                return key;
            return key + u8" — " + std::u8string { rule->name };
        }

        // 위에 이미 보호 판정이 선 노드인가. 보호 경계 안의 보호 행은 바깥 경계가 이미 말해 표에서 뺀다.
        [[nodiscard]] bool under_protected(const scan_result& result, const classification& classes, const node_index node)
        {
            for (node_index at { result.nodes[node].parent }; at != no_node && at != 0; at = result.nodes[at].parent)
            {
                if (at >= classes.node_verdicts.size() || classes.node_verdicts[at] < 0)
                    continue;
                const auto verdict_index { static_cast<std::size_t>(classes.node_verdicts[at]) };
                if (verdict_index < classes.verdicts.size()
                    && classes.verdicts[verdict_index].node == at
                    && classes.verdicts[verdict_index].grade == confidence::protected_)
                    return true;
            }
            return false;
        }
    }

    std::vector<artifact_row> build_artifact_rows(const scan_result& result, const classification& classes, const size_basis basis)
    {
        std::vector<artifact_row> rows {};
        rows.reserve(classes.verdicts.size());
        for (std::size_t index = 0; index < classes.verdicts.size(); ++index)
        {
            const verdict& value { classes.verdicts[index] };
            if (value.node == no_node || value.node == 0 || value.node >= result.nodes.size())
                continue;

            artifact_row row {};
            row.key = node_relative_path(result, value.node);
            row.label = row_label(row.key, value);
            row.verdict_index = index;
            row.node = value.node;
            row.bytes = node_bytes(result.nodes[value.node], basis);
            row.rule_id = value.rule_id;
            row.grade = value.grade;
            row.cost = value.contains_redownload && value.cost < regen_cost::r2_redownload ? regen_cost::r2_redownload : value.cost;
            row.kind = display_class_of(value);
            row.checkable = value.grade != confidence::protected_ && value.unit != delete_unit_kind::none;
            row.handwritten_suspect = row.checkable && value.handwritten_suspect;
            if (row.checkable == false && under_protected(result, classes, value.node))
                continue;
            rows.push_back(std::move(row));
        }
        // 고를 수 있는 행이 먼저, 그 안에서 큰 것부터다(시안). 보호 행은 왜 빠졌는지 알리는 몫이라 아래에 모은다.
        std::ranges::stable_sort(rows, [](const artifact_row& left, const artifact_row& right)
        {
            if (left.checkable != right.checkable)
                return left.checkable;
            return left.bytes > right.bytes;
        });
        return rows;
    }

    std::vector<luil::virtual_list_item> build_row_items(const std::vector<artifact_row>& rows)
    {
        std::vector<luil::virtual_list_item> items {};
        items.reserve(rows.size());
        for (const artifact_row& row : rows)
            items.push_back(luil::virtual_list_item { .key = row.key, .label = row.label });
        return items;
    }

    std::set<std::u8string> default_checked_keys(const std::vector<artifact_row>& rows, const classification& classes)
    {
        std::set<std::u8string> keys {};
        for (const artifact_row& row : rows)
        {
            if (row.checkable && classes.verdicts[row.verdict_index].default_checked)
                keys.insert(row.key);
        }
        return keys;
    }

    workspace_totals compute_totals(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , const size_basis basis
    )
    {
        workspace_totals totals {};
        if (result.nodes.empty())
            return totals;

        totals.total_bytes = node_bytes(result.root(), basis);
        totals.total_files = result.root().file_count;

        // 판정은 서로 품을 수 있다(서브모듈 경계 안의 의존성 캐시). 판정 크기를 더하면 두 번 세므로,
        // 노드마다 자식을 뺀 자기 몫을 그 노드의 화면 분류에 더한다. 합은 루트 크기와 같다.
        if (classes.node_classes.size() == result.nodes.size())
        {
            for (std::size_t index = 0; index < result.nodes.size(); ++index)
            {
                const scan_node& node { result.nodes[index] };
                std::uint64_t own { node_bytes(node, basis) };
                for (std::uint32_t position = 0; position < node.child_count; ++position)
                {
                    const std::uint64_t child { node_bytes(result.nodes[result.child(node, position)], basis) };
                    own = own > child ? own - child : 0;
                }
                totals.class_bytes[class_slot(classes.node_classes[index])] += own;
            }
        }
        totals.artifact_bytes = totals.class_bytes[class_slot(display_class::certain)]
            + totals.class_bytes[class_slot(display_class::candidate)]
            + totals.class_bytes[class_slot(display_class::review)]
            + totals.class_bytes[class_slot(display_class::dependency)]
        ;

        std::vector<std::size_t> checked_verdicts {};
        for (const artifact_row& row : rows)
        {
            if (row.checkable)
            {
                ++totals.candidate_count;
                totals.candidate_bytes += row.bytes;
            }
            if (row.checkable && checked.contains(row.key))
                checked_verdicts.push_back(row.verdict_index);
        }
        // 선택은 삭제 계획으로 센다. 겹친 항목·걸러 낸 경로가 빠져 확인 대화상자의 수치와 같다.
        const delete_plan plan { make_delete_plan(result, classes, checked_verdicts) };
        // 크기 기준이 할당 크기면 계획의 합계 그대로다. 논리 크기면 같은 항목을 논리 크기로 다시 센다.
        totals.selected_bytes = plan.total_bytes;
        if (basis == size_basis::logical)
        {
            totals.selected_bytes = 0;
            for (const delete_item& item : plan.items)
                totals.selected_bytes += item.node < result.nodes.size() ? result.nodes[item.node].logical_bytes : item.allocated_bytes;
        }
        totals.selected_count = plan.items.size();
        return totals;
    }

    const artifact_row* find_row(const std::vector<artifact_row>& rows, const std::u8string_view key)
    {
        for (const artifact_row& row : rows)
        {
            if (row.key == key)
                return &row;
        }
        return nullptr;
    }

    std::u8string search_query(const app_state& state)
    {
        const luil::text_input_view view { luil::make_text_input_view(state.search, state.search_composition, target_search) };
        return std::u8string { view.displayed_text() };
    }

    bool row_matches_search(const artifact_row& row, const std::u8string_view query)
    {
        if (query.empty())
            return true;
        const auto fold = [](const char8_t value)
        {
            return value >= u8'A' && value <= u8'Z' ? static_cast<char8_t>(value - u8'A' + u8'a') : value;
        };
        // 이름(label)에 경로와 보호 이유가 함께 든다. 바이트 단위로 접어 맞춘다 — 한글은 대소문자가 없어 그대로 맞는다.
        const std::u8string& text { row.label };
        if (query.size() > text.size())
            return false;
        for (std::size_t start = 0; start + query.size() <= text.size(); ++start)
        {
            std::size_t matched { 0 };
            while (matched < query.size() && fold(text[start + matched]) == fold(query[matched]))
                ++matched;
            if (matched == query.size())
                return true;
        }
        return false;
    }

    bool row_visible(const app_state& state, const artifact_row& row)
    {
        if (state.settings.hide_protected_rows && row.grade == confidence::protected_)
            return false;
        if (highlight_shows(state.highlight, row.kind) == false)
            return false;
        return row_matches_search(row, search_query(state));
    }

    std::vector<luil::virtual_list_item> build_visible_items(const app_state& state)
    {
        std::vector<luil::virtual_list_item> items {};
        if (state.rows == nullptr)
            return items;

        const std::u8string query { search_query(state) };
        std::vector<const artifact_row*> visible {};
        visible.reserve(state.rows->size());
        for (const artifact_row& row : *state.rows)
        {
            if (state.settings.hide_protected_rows && row.grade == confidence::protected_)
                continue;
            if (highlight_shows(state.highlight, row.kind) == false)
                continue;
            if (row_matches_search(row, query) == false)
                continue;
            visible.push_back(&row);
        }

        const std::u8string& column { state.settings.sort_column };
        const bool descending { state.settings.sort_descending };
        // 모르는 열 키는 크기로 읽는다(saved_settings 주석).
        const auto compare = [&column](const artifact_row& left, const artifact_row& right) -> int
        {
            if (column == u8"name")
                return left.key < right.key ? -1 : (right.key < left.key ? 1 : 0);
            if (column == u8"grade")
                return static_cast<int>(right.grade) - static_cast<int>(left.grade);
            if (column == u8"cost")
                return static_cast<int>(left.cost) - static_cast<int>(right.cost);
            if (column == u8"rule")
                return left.rule_id < right.rule_id ? -1 : (right.rule_id < left.rule_id ? 1 : 0);
            return left.bytes < right.bytes ? -1 : (right.bytes < left.bytes ? 1 : 0);
        };
        std::ranges::stable_sort(visible, [&](const artifact_row* left, const artifact_row* right)
        {
            // 보호 행은 정렬과 상관없이 맨 아래 묶음이다(docs/design.md 산출물 표).
            if (left->checkable != right->checkable)
                return left->checkable;
            const int order { compare(*left, *right) };
            if (order != 0)
                return descending ? order > 0 : order < 0;
            return left->bytes > right->bytes;
        });

        items.reserve(visible.size());
        for (const artifact_row* row : visible)
            items.push_back(luil::virtual_list_item { .key = row->key, .label = row->label });
        return items;
    }

    carried_checks carry_checks(
        const std::vector<artifact_row>& before_rows
        , const classification& before
        , const std::set<std::u8string>& checked
        , const std::set<std::u8string>& manual
        , const std::vector<artifact_row>& after_rows
        , const classification& after
    )
    {
        carried_checks carried {};
        for (const artifact_row& row : after_rows)
        {
            if (row.checkable == false)
                continue;
            const verdict& now { after.verdicts[row.verdict_index] };
            const artifact_row* const old_row { find_row(before_rows, row.key) };
            bool same { false };
            if (old_row != nullptr
                && old_row->checkable
                && old_row->verdict_index < before.verdicts.size())
            {
                const verdict& then { before.verdicts[old_row->verdict_index] };
                // 수동 파일 표시가 새로 섰으면 판정이 바뀐 것으로 본다. 손으로 체크해 두었어도 새 표시를 본 뒤 다시 고르게 한다.
                same = then.node == now.node
                    && then.rule_id == now.rule_id
                    && then.unit == now.unit
                    && then.split_units == now.split_units
                    && then.handwritten_suspect == now.handwritten_suspect;
            }
            if (same && manual.contains(row.key))
            {
                carried.manual.insert(row.key);
                if (checked.contains(row.key))
                    carried.checked.insert(row.key);
                continue;
            }
            if (now.default_checked)
                carried.checked.insert(row.key);
        }
        return carried;
    }

    std::set<std::u8string> suspect_keys(const std::vector<artifact_row>& rows)
    {
        std::set<std::u8string> keys {};
        for (const artifact_row& row : rows)
        {
            if (row.handwritten_suspect)
                keys.insert(row.key);
        }
        return keys;
    }

    carried_checks restore_checks(
        const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , const std::set<std::u8string>& manual
        , const std::set<std::u8string>& suspects
    )
    {
        // 행이 수만 개일 수 있다. 키마다 행을 선형으로 찾지 않고 한 번 색인을 짓는다.
        std::unordered_map<std::u8string_view, const artifact_row*> index {};
        index.reserve(rows.size());
        for (const artifact_row& row : rows)
            index.emplace(row.key, &row);
        carried_checks restored {};
        for (const std::u8string& key : checked)
        {
            const auto found { index.find(key) };
            if (found == index.end() || found->second->checkable == false)
                continue;
            // 체크했을 때는 없던 경고다. 사용자가 보지 못한 채 휴지통으로 가면 안 된다.
            if (found->second->handwritten_suspect && suspects.contains(key) == false)
                continue;
            restored.checked.insert(key);
        }
        for (const std::u8string& key : manual)
        {
            if (index.contains(key))
                restored.manual.insert(key);
        }
        return restored;
    }

    bulk_check_result apply_bulk_check(
        const app_state& state
        , const bulk_check_kind kind
        , const std::optional<display_class> only_class
        , const bool uncheck_class
    )
    {
        bulk_check_result output {};
        output.checked = state.checked;
        if (state.rows == nullptr)
            return output;
        for (const artifact_row& row : *state.rows)
        {
            if (row.checkable == false)
                continue;
            if (kind == bulk_check_kind::check_class)
            {
                // 분류별 체크는 메뉴의 개수·크기와 같은 행(그 분류 전부)을 본다.
                if (only_class.has_value() == false || row.kind != *only_class)
                    continue;
            }
            else if (row_visible(state, row) == false)
            {
                // 걸러서 보이는 행에만 한다. 숨은 행을 몰래 체크하면 휴지통으로 갈 것을 사용자가 보지 못한다.
                continue;
            }

            const bool was_checked { output.checked.contains(row.key) };
            bool want { was_checked };
            switch (kind)
            {
            case bulk_check_kind::check_all:
                want = true;
                break;
            case bulk_check_kind::invert:
                want = was_checked == false;
                break;
            case bulk_check_kind::check_class:
                want = uncheck_class == false;
                break;
            }
            // 수동 파일 의심 행은 묶음으로 새로 체크하지 않는다. 해제는 한다(덜 지우는 쪽).
            if (want
                && was_checked == false
                && row.handwritten_suspect)
            {
                ++output.held_back;
                continue;
            }
            if (want == was_checked)
            {
                // 바뀌지 않은 행도 묶음이 다룬 행이다(지금 값을 손으로 고른 값으로 남긴다).
                output.touched.push_back(row.key);
                continue;
            }
            output.touched.push_back(row.key);
            if (want)
                output.checked.insert(row.key);
            else
                output.checked.erase(row.key);
        }
        return output;
    }

    bool class_fully_checked(const app_state& state, const display_class kind)
    {
        if (state.rows == nullptr)
            return false;
        bool any_checked { false };
        for (const artifact_row& row : *state.rows)
        {
            if (row.checkable == false || row.kind != kind)
                continue;
            const bool checked { state.checked.contains(row.key) };
            any_checked = any_checked || checked;
            // 묶음이 체크할 수 있는 행이 하나라도 비어 있으면 아직 "모두"가 아니다. 의심 행은 묶음이 체크하지 않으므로 세지 않는다.
            if (row.handwritten_suspect == false && checked == false)
                return false;
        }
        return any_checked;
    }
}
