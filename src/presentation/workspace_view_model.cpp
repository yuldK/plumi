#include "presentation/workspace_view_model.h"

#include "domain/delete_plan.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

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

    std::vector<artifact_row> build_artifact_rows(const scan_result& result, const classification& classes)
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
            row.bytes = result.nodes[value.node].allocated_bytes;
            row.grade = value.grade;
            row.cost = value.contains_redownload && value.cost < regen_cost::r2_redownload ? regen_cost::r2_redownload : value.cost;
            row.kind = display_class_of(value);
            row.checkable = value.grade != confidence::protected_ && value.unit != delete_unit_kind::none;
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
    )
    {
        workspace_totals totals {};
        if (result.nodes.empty())
            return totals;

        totals.total_bytes = result.root().allocated_bytes;
        totals.total_files = result.root().file_count;

        // 판정은 서로 품을 수 있다(서브모듈 경계 안의 의존성 캐시). 판정 크기를 더하면 두 번 세므로,
        // 노드마다 자식을 뺀 자기 몫을 그 노드의 화면 분류에 더한다. 합은 루트 크기와 같다.
        if (classes.node_classes.size() == result.nodes.size())
        {
            for (std::size_t index = 0; index < result.nodes.size(); ++index)
            {
                const scan_node& node { result.nodes[index] };
                std::uint64_t own { node.allocated_bytes };
                for (std::uint32_t position = 0; position < node.child_count; ++position)
                {
                    const std::uint64_t child { result.nodes[result.child(node, position)].allocated_bytes };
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
        totals.selected_bytes = plan.total_bytes;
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
}
