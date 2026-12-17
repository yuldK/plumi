#include "presentation/workspace_view_model.h"
#include "domain/text_catalog.h"

#include "domain/delete_plan.h"
#include "domain/size_format.h"
#include "presentation/intents.h"
#include "presentation/workspace_groups.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>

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

        // 다시 판정하면 이전 후보가 부모에 흡수되거나 여러 자식으로 갈라질 수 있다.
        // 경로 구분자에서만 끊어 build와 build-old처럼 앞부분만 같은 이웃은 막지 않는다.
        [[nodiscard]] bool needs_rescan(const std::set<std::u8string>& retired, const std::u8string& key)
        {
            if (retired.empty())
                return false;
            if (retired.contains(key))
                return true;
            for (std::size_t end { key.find(u8'\\') }; end != std::u8string::npos; end = key.find(u8'\\', end + 1))
            {
                if (retired.contains(key.substr(0, end)))
                    return true;
            }
            const std::u8string prefix { key + u8"\\" };
            const auto first { retired.lower_bound(prefix) };
            return first != retired.end() && first->starts_with(prefix);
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

    std::vector<artifact_row> build_artifact_rows(
        const scan_result& result
        , const classification& classes
        , const size_basis basis
        , const std::set<std::u8string>& retired
    )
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
            row.manual_only = row.checkable && value.manual_only;
            if (row.checkable == false && under_protected(result, classes, value.node))
                continue;
            if (row.checkable && needs_rescan(retired, row.key))
            {
                row.needs_rescan = true;
                row.checkable = false;
                row.label += tr(u8"row.rescan");
            }
            rows.push_back(std::move(row));
        }
        // 고를 수 있는 행이 먼저, 그 안에서 큰 것부터다(시안). 보호 행은 왜 빠졌는지 알리는 몫이라 아래에 모은다.
        // 크기가 같으면 키 오름차순이다. 판정 차례에 기대면 같은 폴더를 다시 열 때 차례가 바뀔 수 있다.
        std::ranges::stable_sort(rows, [](const artifact_row& left, const artifact_row& right)
        {
            if (left.checkable != right.checkable)
                return left.checkable;
            if (left.bytes != right.bytes)
                return left.bytes > right.bytes;
            return left.key < right.key;
        });
        // 폴더 열기면 행마다 든 작업 영역을 적는다(묶음 표, 사이드바 거르기).
        assign_row_workspaces(rows, result, classes);
        return rows;
    }

    std::vector<luil::virtual_list_item> build_row_items(const std::vector<artifact_row>& rows)
    {
        std::vector<luil::virtual_list_item> items {};
        items.reserve(rows.size());
        for (const artifact_row& row : rows)
            items.push_back(luil::virtual_list_item { .key = row.key, .label = row_access_name(row) });
        return items;
    }

    std::u8string row_access_name(const artifact_row& row, const std::u8string_view workspace_name)
    {
        const bool relative { workspace_name.empty() == false && row.workspace.empty() == false };
        // 묶음 표에서는 작업 영역 기준 경로다. workspace_label은 보호 행에서 "경로 — 이유"라 키에서 잘라 쓴다(이유는 아래에서 한 번만 읽는다).
        std::u8string name { row.key };
        if (relative)
            name = row.key.size() > row.workspace.size() && row.key.starts_with(row.workspace) && row.key[row.workspace.size()] == u8'\\'
                ? row.key.substr(row.workspace.size() + 1)
                : row.workspace_label
                ;
        name += u8", " + format_bytes(row.bytes) + tr(u8"row.grade") + std::u8string { confidence_letter(row.grade) };
        // 보호 행의 label은 "경로 — 보호 이유"다(row_label). 비용은 지울 수 없는 행에 뜻이 없어 이유를 대신 읽는다.
        constexpr std::u8string_view separator { u8" — " };
        if ((row.grade == confidence::protected_ || row.needs_rescan) && row.label.size() > row.key.size() + separator.size() && row.label.starts_with(row.key))
            name += u8", " + row.label.substr(row.key.size() + separator.size());
        else if (row.grade != confidence::protected_)
            name += tr(u8"row.cost") + std::u8string { regen_cost_label(row.cost) };
        if (row.rule_id.empty() == false)
            name += tr(u8"row.rule") + row.rule_id;
        if (relative)
            name += u8", " + std::u8string { workspace_name };
        return name;
    }

    std::set<std::u8string> default_checked_keys(const std::vector<artifact_row>& rows, const classification& classes)
    {
        std::set<std::u8string> keys {};
        for (const artifact_row& row : rows)
        {
            if (row.checkable && !row.manual_only && classes.verdicts[row.verdict_index].default_checked)
                keys.insert(row.key);
        }
        return keys;
    }

    delete_plan checked_delete_plan(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
    )
    {
        std::vector<std::size_t> checked_verdicts {};
        for (const artifact_row& row : rows)
        {
            if (row.checkable && checked.contains(row.key))
                checked_verdicts.push_back(row.verdict_index);
        }
        return make_delete_plan(result, classes, checked_verdicts);
    }

    workspace_totals compute_totals(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , const size_basis basis
    )
    {
        return compute_totals(result, classes, rows, checked_delete_plan(result, classes, rows, checked), basis);
    }

    workspace_totals compute_totals(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const delete_plan& plan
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

        for (const artifact_row& row : rows)
        {
            if (row.checkable)
            {
                ++totals.candidate_count;
                totals.candidate_bytes += row.bytes;
            }
        }
        apply_checked_totals(totals, result, plan, basis);
        return totals;
    }

    void apply_checked_totals(workspace_totals& totals, const scan_result& result, const delete_plan& plan, const size_basis basis)
    {
        // 선택은 삭제 계획으로 센다. 겹친 항목·걸러 낸 경로가 빠져 확인 대화상자의 수치와 같다.
        // 크기 기준이 할당 크기면 계획의 합계 그대로다. 논리 크기면 같은 항목을 논리 크기로 다시 센다.
        totals.selected_bytes = plan.total_bytes;
        if (basis == size_basis::logical)
        {
            totals.selected_bytes = 0;
            for (const delete_item& item : plan.items)
                totals.selected_bytes += item.node < result.nodes.size() ? result.nodes[item.node].logical_bytes : item.allocated_bytes;
        }
        totals.selected_count = plan.items.size();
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

    const artifact_row* find_row(const app_state& state, const std::u8string_view key)
    {
        if (state.rows == nullptr)
            return nullptr;
        if (state.row_index != nullptr && state.row_index->rows == state.rows)
            return state.row_index->find(key);
        return find_row(*state.rows, key);
    }

    const verdict* enclosing_candidate(const classification& classes, const node_index node)
    {
        if (node >= classes.node_verdicts.size())
            return nullptr;
        const std::int32_t index { classes.node_verdicts[node] };
        if (index < 0 || static_cast<std::size_t>(index) >= classes.verdicts.size())
            return nullptr;
        const verdict& value { classes.verdicts[static_cast<std::size_t>(index)] };
        if (value.node == node || value.node == 0 || value.node == no_node || value.grade == confidence::protected_)
            return nullptr;
        return &value;
    }

    bool candidate_leaves_behind(const scan_result& result, const verdict& candidate, const node_index node)
    {
        if (candidate.unit != delete_unit_kind::split || node == candidate.node)
            return false;
        // 노드에서 후보 쪽으로 올라가며 지울 단위를 찾는다. 단위 자신이나 그 안이면 함께 지워진다.
        for (node_index current { node }; current != no_node && current < result.nodes.size() && current != candidate.node; current = result.nodes[current].parent)
        {
            if (std::ranges::find(candidate.split_units, current) != candidate.split_units.end())
                return false;
        }
        return true;
    }

    const artifact_row* enclosing_candidate_row(const app_state& state, const std::u8string_view key)
    {
        if (state.result == nullptr || state.classes == nullptr || state.rows == nullptr || key.empty())
            return nullptr;
        const node_index node { find_node_by_relative_path(*state.result, key) };
        if (node == no_node)
            return nullptr;
        const verdict* const value { enclosing_candidate(*state.classes, node) };
        if (value == nullptr)
            return nullptr;
        return find_row(state, node_relative_path(*state.result, value->node));
    }

    const artifact_row* check_target_row(const app_state& state, const std::u8string_view key)
    {
        if (const artifact_row* const row { find_row(state, key) }; row != nullptr)
            return row;
        return enclosing_candidate_row(state, key);
    }

    std::shared_ptr<const artifact_row_index> make_row_index(std::shared_ptr<const std::vector<artifact_row>> rows)
    {
        auto index { std::make_shared<artifact_row_index>() };
        index->rows = std::move(rows);
        if (index->rows != nullptr)
        {
            index->by_key.reserve(index->rows->size());
            for (std::size_t position = 0; position < index->rows->size(); ++position)
                index->by_key.emplace((*index->rows)[position].key, position);
        }
        return index;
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
        return row_visible_in(state, row, current_workspace(state), search_query(state));
    }

    bool row_visible_in(const app_state& state, const artifact_row& row, const std::u8string_view workspace, const std::u8string_view query)
    {
        if (state.settings.hide_protected_rows && row.grade == confidence::protected_)
            return false;
        if (highlight_shows(state.highlight, row.kind) == false)
            return false;
        // 사이드바에서 작업 영역 하나를 골랐으면 그 작업 영역의 행만 보인다. 모두 체크·반전·묶음 체크가 이 판단을 함께 쓴다 —
        // 보이지 않는 다른 작업 영역의 행을 몰래 체크하지 않는다.
        if (workspace.empty() == false && row.workspace != workspace)
            return false;
        // 이름(label)은 연 폴더 기준 경로라 작업 영역 이름을 품는다. 작업 영역 이름이 맞으면 그 묶음 전체가 남는다.
        return row_matches_search(row, query);
    }

    std::u8string folder_row_key(const std::u8string_view path)
    {
        return u8">" + std::u8string { path };
    }

    bool is_folder_row(const std::u8string_view key) noexcept
    {
        return key.starts_with(u8'>');
    }

    std::u8string candidate_row_path(const std::u8string& key)
    {
        return is_folder_row(key) ? key.substr(1) : key;
    }

    namespace {
        struct candidate_branch
        {
            std::u8string_view path {};
            const artifact_row* row {};
            std::vector<std::size_t> children {};
        };

        void append_candidate_rows(std::vector<luil::virtual_list_item>& items, const app_state& state
            , const std::vector<const artifact_row*>& rows, const int depth, const std::u8string_view workspace_name
        )
        {
            if (state.settings.candidate_tree == false)
            {
                for (const artifact_row* row : rows)
                    items.push_back({ .key = row->key, .label = row_access_name(*row, workspace_name), .depth = depth });
                return;
            }

            // 정렬한 후보의 첫 등장 순서를 형제 순서로 쓴다. 경로 조각은 원본 행의 키를 빌린다.
            std::vector<candidate_branch> branches(1);
            std::unordered_map<std::u8string_view, std::size_t> by_path {};
            for (const artifact_row* row : rows)
            {
                const std::u8string_view key { row->key };
                std::size_t parent { 0 };
                std::size_t start { workspace_name.empty() || row->workspace.empty() ? 0 : row->workspace.size() + 1 };
                for (;;)
                {
                    const std::size_t end { key.find(u8'\\', start) };
                    const std::u8string_view path { key.substr(0, end) };
                    const auto [it, inserted] { by_path.try_emplace(path, branches.size()) };
                    if (inserted)
                    {
                        branches[parent].children.push_back(it->second);
                        branches.push_back({ .path = path });
                    }
                    parent = it->second;
                    if (end == std::u8string_view::npos)
                        break;
                    start = end + 1;
                }
                // 폴더 자체도 판정된 경우에는 별도 중간 행을 만들지 않는다.
                branches[parent].row = row;
            }

            // 파일 시스템 깊이만큼 호출 스택이 늘지 않도록 직접 순회한다.
            std::vector<std::pair<std::size_t, int>> pending {};
            pending.emplace_back(0, depth - 1);
            while (pending.empty() == false)
            {
                const auto [index, level] { pending.back() };
                pending.pop_back();
                const candidate_branch& branch { branches[index] };
                if (index != 0)
                {
                    const bool folder { branch.row == nullptr };
                    const bool collapsed { branch.children.empty() == false && state.collapsed_folders.contains(branch.path) };
                    luil::virtual_list_item item {};
                    item.key = folder ? folder_row_key(branch.path) : branch.row->key;
                    item.label = folder ? std::u8string { branch.path.substr(branch.path.rfind(u8'\\') + 1) } : row_access_name(*branch.row, workspace_name);
                    item.depth = level;
                    if (branch.children.empty() == false)
                        item.expansion = collapsed ? luil::list_expansion::collapsed : luil::list_expansion::expanded;
                    items.push_back(std::move(item));
                    if (collapsed)
                        continue;
                }
                for (auto it { branch.children.rbegin() }; it != branch.children.rend(); ++it)
                    pending.emplace_back(*it, level + 1);
            }
        }
    }

    std::vector<luil::virtual_list_item> build_visible_items(const app_state& state)
    {
        std::vector<luil::virtual_list_item> items {};
        if (state.rows == nullptr)
            return items;

        const std::u8string query { search_query(state) };
        const std::u8string workspace { current_workspace(state) };
        std::vector<const artifact_row*> visible {};
        visible.reserve(state.rows->size());
        for (const artifact_row& row : *state.rows)
        {
            if (row_visible_in(state, row, workspace, query))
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
            // 동률은 방향과 상관없이 크기 큰 순, 그다음 키 오름차순이다. 받은 행 차례에 기대지 않는다.
            if (left->bytes != right->bytes)
                return left->bytes > right->bytes;
            return left->key < right->key;
        });

        // 폴더 열기의 "전체"는 작업 영역별 묶음 트리다. 작업 영역 하나를 골랐거나 작업 영역 하나로 열었으면 평평한 표다.
        if (workspace_groups_active(state) && workspace.empty() && state.overview != nullptr)
            return group_visible_items(state, visible);

        // 폴더 열기에서 작업 영역 하나를 골랐으면 행 이름은 그 작업 영역 기준이다(표가 그렇게 보인다). 보조 기술 이름도 맞춘다.
        items.reserve(visible.size());
        const workspace_summary* const summary { workspace.empty() ? nullptr : find_workspace(state, workspace) };
        append_candidate_rows(items, state, visible, 0, summary != nullptr ? std::u8string_view { summary->name } : std::u8string_view {});
        return items;
    }

    std::vector<luil::virtual_list_item> group_visible_items(const app_state& state, const std::vector<const artifact_row*>& sorted)
    {
        struct group
        {
            std::u8string workspace {};
            std::u8string name {};
            std::uint64_t bytes { 0 };
            std::vector<const artifact_row*> rows {};
        };
        std::vector<group> groups {};
        std::unordered_map<std::u8string, std::size_t> by_key {};
        for (const artifact_row* row : sorted)
        {
            auto found { by_key.find(row->workspace) };
            if (found == by_key.end())
            {
                group next {};
                next.workspace = row->workspace;
                const workspace_summary* const summary { find_workspace(state, row->workspace) };
                next.name = summary != nullptr ? summary->name : std::u8string { tr(u8"row.outside") };
                found = by_key.emplace(row->workspace, groups.size()).first;
                groups.push_back(std::move(next));
            }
            group& target { groups[found->second] };
            target.rows.push_back(row);
            if (row->checkable)
                target.bytes += row->bytes;
        }
        // 묶음끼리도 같은 열·방향으로 정렬한다. 이름은 작업 영역 이름, 그 밖의 열은 묶음의 후보 합계다.
        // 작업 영역 밖(보호 행만 있다)은 늘 맨 아래다.
        const std::u8string& column { state.settings.sort_column };
        const bool descending { state.settings.sort_descending };
        std::ranges::stable_sort(groups, [&column, descending](const group& left, const group& right)
        {
            if (left.workspace.empty() != right.workspace.empty())
                return right.workspace.empty();
            int order { 0 };
            if (column == u8"name")
                order = left.name < right.name ? -1 : (right.name < left.name ? 1 : 0);
            else
                order = left.bytes < right.bytes ? -1 : (right.bytes < left.bytes ? 1 : 0);
            if (order != 0)
                return descending ? order > 0 : order < 0;
            // 이름도 같으면(다른 폴더의 같은 이름 작업 영역) 작업 영역 키 오름차순이다.
            if (left.name != right.name)
                return left.name < right.name;
            return left.workspace < right.workspace;
        });

        std::vector<luil::virtual_list_item> items {};
        items.reserve(sorted.size() + groups.size());
        for (const group& value : groups)
        {
            const bool collapsed { state.collapsed_groups.contains(value.workspace) };
            items.push_back(luil::virtual_list_item {
                .key = group_row_key(value.workspace)
                , .label = value.name
                , .depth = 0
                , .expansion = collapsed ? luil::list_expansion::collapsed : luil::list_expansion::expanded
            });
            if (collapsed)
                continue;
            append_candidate_rows(items, state, value.rows, 1, value.name);
        }
        return items;
    }

    luil::check_state group_check_state(const app_state& state, const std::u8string_view workspace)
    {
        if (state.rows == nullptr)
            return luil::check_state::unchecked;
        const std::u8string query { search_query(state) };
        bool any_checked { false };
        bool any_open { false };
        for (const artifact_row& row : *state.rows)
        {
            if (row.checkable == false || row.workspace != workspace || row_visible_in(state, row, {}, query) == false)
                continue;
            const bool checked { state.checked.contains(row.key) };
            any_checked = any_checked || checked;
            // 한 행씩만 체크하는 항목은 묶음의 "모두" 판정에서 뺀다(class_fully_checked와 같다).
            if (row.requires_individual_check() == false && checked == false)
                any_open = true;
        }
        if (any_checked == false)
            return luil::check_state::unchecked;
        return any_open ? luil::check_state::mixed : luil::check_state::checked;
    }

    std::vector<const artifact_row*> selected_artifact_rows(const app_state& state)
    {
        std::vector<const artifact_row*> rows {};
        if (state.rows == nullptr)
            return rows;
        rows.reserve(state.table_selection.keys.size());
        for (const std::u8string& key : state.table_selection.keys)
        {
            if (const artifact_row* const row { find_row(state, key) }; row != nullptr)
                rows.push_back(row);
        }
        return rows;
    }

    table_selection_summary summarize_selection(const app_state& state)
    {
        table_selection_summary summary {};
        const std::vector<const artifact_row*> rows { selected_artifact_rows(state) };
        summary.rows = rows.size();
        if (rows.empty())
            return summary;
        summary.first = rows.front()->key;
        // 고른 행끼리 품으면(바깥 판정과 그 안쪽 판정) 크기·파일 수를 두 번 센다. 바깥에 고른 행이 있는 행은 빼고 센다.
        std::unordered_set<node_index> nodes {};
        std::unordered_set<node_index> checked_nodes {};
        for (const artifact_row* row : rows)
        {
            nodes.insert(row->node);
            if (row->checkable && state.checked.contains(row->key))
                checked_nodes.insert(row->node);
        }
        const auto covered = [&state](const node_index node, const std::unordered_set<node_index>& set)
        {
            if (state.result == nullptr || node >= state.result->nodes.size())
                return false;
            for (node_index at { state.result->nodes[node].parent }; at != no_node; at = state.result->nodes[at].parent)
            {
                if (set.contains(at))
                    return true;
                if (at == 0)
                    break;
            }
            return false;
        };
        for (const artifact_row* row : rows)
        {
            const bool checked { row->checkable && state.checked.contains(row->key) };
            if (row->checkable)
                ++summary.checkable;
            if (checked)
                ++summary.checked;
            if (row->checkable && checked == false && row->requires_individual_check() == false)
                ++summary.open;
            if (state.result == nullptr || row->node >= state.result->nodes.size())
                continue;
            const scan_node& node { state.result->nodes[row->node] };
            if (covered(row->node, nodes) == false)
            {
                summary.allocated_bytes += node.allocated_bytes;
                summary.files += node.is_directory() ? node.file_count : 1;
                summary.folders += node.is_directory() ? node.directory_count : 0;
            }
            if (checked && covered(row->node, checked_nodes) == false)
                summary.checked_bytes += node.allocated_bytes;
        }
        return summary;
    }

    luil::check_state visible_check_state(const app_state& state)
    {
        if (state.rows == nullptr)
            return luil::check_state::unchecked;
        const std::u8string workspace { current_workspace(state) };
        const std::u8string query { search_query(state) };
        bool any_checked { false };
        bool any_open { false };
        for (const artifact_row& row : *state.rows)
        {
            if (row.checkable == false || row_visible_in(state, row, workspace, query) == false)
                continue;
            const bool checked { state.checked.contains(row.key) };
            any_checked = any_checked || checked;
            // 머리 체크 상자로 체크할 수 없는 항목은 "모두"를 셀 때 뺀다(group_check_state와 같다).
            if (row.requires_individual_check() == false && checked == false)
                any_open = true;
        }
        if (any_checked == false)
            return luil::check_state::unchecked;
        return any_open ? luil::check_state::mixed : luil::check_state::checked;
    }

    bulk_check_result apply_header_check(const app_state& state)
    {
        const bool uncheck { visible_check_state(state) == luil::check_state::checked };
        return apply_bulk_check(state, bulk_check_kind::check_visible, std::nullopt, uncheck);
    }

    bulk_check_result apply_selection_check(const app_state& state, const bool check)
    {
        return apply_bulk_check(state, bulk_check_kind::check_selection, std::nullopt, check == false);
    }

    bulk_check_result apply_group_check(const app_state& state, const std::u8string_view workspace)
    {
        // 다 찼으면 풀고, 아니면 채운다(세 상태 체크 상자의 한 번 누르기). 행 고르기·의심 행 건너뛰기·touched는 다른 묶음 체크와 한 함수다.
        const bool uncheck { group_check_state(state, workspace) == luil::check_state::checked };
        return apply_bulk_check(state, bulk_check_kind::check_workspace, std::nullopt, uncheck, workspace);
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
        // 행이 수만 개일 수 있다. 새 행마다 옛 행을 선형으로 찾으면 제곱이 되므로 한 번 색인을 짓는다.
        std::unordered_map<std::u8string_view, const artifact_row*> before_index {};
        before_index.reserve(before_rows.size());
        for (const artifact_row& row : before_rows)
            before_index.emplace(row.key, &row);
        for (const artifact_row& row : after_rows)
        {
            if (row.checkable == false)
                continue;
            const verdict& now { after.verdicts[row.verdict_index] };
            const auto old_found { before_index.find(row.key) };
            const artifact_row* const old_row { old_found != before_index.end() ? old_found->second : nullptr };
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
                    && then.handwritten_suspect == now.handwritten_suspect
                    && then.manual_only == now.manual_only
                ;
            }
            if (same && manual.contains(row.key))
            {
                carried.manual.insert(row.key);
                if (checked.contains(row.key))
                    carried.checked.insert(row.key);
                continue;
            }
            if (!now.manual_only && now.default_checked)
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
        , const std::set<std::u8string>& individual_checks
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
            if (found->second->manual_only && !individual_checks.contains(key))
                continue;
            // 체크했을 때는 없던 경고다. 사용자가 보지 못한 채 휴지통으로 가면 안 된다.
            if (found->second->handwritten_suspect && suspects.contains(key) == false)
                continue;
            restored.checked.insert(key);
        }
        for (const std::u8string& key : manual)
        {
            const auto found { index.find(key) };
            if (found != index.end() && (!found->second->manual_only || individual_checks.contains(key)))
                restored.manual.insert(key);
        }
        return restored;
    }

    std::vector<std::u8string> cleared_check_keys(
        const scan_result& result
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , const std::vector<delete_report_item>& report
    )
    {
        std::unordered_map<node_index, const std::u8string*> by_node {};
        for (const artifact_row& row : rows)
        {
            if (row.node != no_node && checked.contains(row.key))
                by_node.emplace(row.node, &row.key);
        }
        std::vector<std::u8string> keys {};
        for (const delete_report_item& entry : report)
        {
            // 분할 정리가 일부만 성공해도 이전 계획의 경로와 합계는 이미 틀렸다. 나머지만 실패한
            // 상태에서 같은 이름으로 새로 생긴 항목을 재시도 대상으로 삼지 않는다.
            if (entry.outcome == delete_outcome::failed || entry.outcome == delete_outcome::cancelled)
                continue;
            for (node_index cursor { entry.item.node }; cursor != no_node && cursor < result.nodes.size(); cursor = result.nodes[cursor].parent)
            {
                if (const auto found { by_node.find(cursor) }; found != by_node.end())
                {
                    if (found->second != nullptr)
                    {
                        keys.push_back(*found->second);
                        found->second = nullptr;
                    }
                    break;
                }
            }
        }
        std::ranges::sort(keys);
        return keys;
    }

    bulk_check_result apply_bulk_check(
        const app_state& state
        , const bulk_check_kind kind
        , const std::optional<display_class> only_class
        , const bool uncheck_class
        , const std::u8string_view only_workspace
    )
    {
        bulk_check_result output {};
        output.checked = state.checked;
        if (state.rows == nullptr)
            return output;
        // 보이는지는 행마다 같은 작업 영역·질의로 본다. 행마다 다시 지으면 수만 행에서 느려진다.
        const std::u8string workspace { current_workspace(state) };
        const std::u8string query { search_query(state) };
        std::unordered_set<std::u8string_view> chosen {};
        if (kind == bulk_check_kind::check_selection)
            chosen.insert(state.table_selection.keys.begin(), state.table_selection.keys.end());
        for (const artifact_row& row : *state.rows)
        {
            if (row.checkable == false)
                continue;
            if (kind == bulk_check_kind::check_workspace && (only_workspace.empty() || row.workspace != only_workspace))
                continue;
            if (kind == bulk_check_kind::check_selection && chosen.contains(row.key) == false)
                continue;
            if (kind == bulk_check_kind::check_class)
            {
                // 분류별 체크는 메뉴의 개수·크기와 같은 행(그 분류 전부, 작업 영역 하나를 보고 있으면 그 안)을 본다.
                if (only_class.has_value() == false || class_check_covers(row, *only_class, workspace) == false)
                    continue;
            }
            else if (row_visible_in(state, row, workspace, query) == false)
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
            case bulk_check_kind::check_workspace:
            case bulk_check_kind::check_selection:
            case bulk_check_kind::check_visible:
                want = uncheck_class == false;
                break;
            }
            // 한 행씩 확인할 항목은 묶음으로 새로 체크하지 않는다. 해제는 한다(덜 지우는 쪽).
            if (want
                && was_checked == false
                && row.requires_individual_check())
            {
                ++output.held_back;
                output.held_back_keys.push_back(row.key);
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

    std::optional<std::u8string> selected_group(const app_state& state)
    {
        if (state.rows == nullptr || state.table_selection.keys.size() != 1)
            return std::nullopt;
        std::optional<std::u8string> group { group_of_row_key(state.table_selection.keys.front()) };
        if (group.has_value() == false || find_workspace(state, *group) == nullptr)
            return std::nullopt;
        return group;
    }

    bool class_check_covers(const artifact_row& row, const display_class kind, const std::u8string_view workspace)
    {
        // 사이드바·확대로 작업 영역 하나를 보고 있으면 그 작업 영역의 행만이다. 표에 보이지 않는 다른 작업 영역의 행을 몰래
        // 체크하지 않는다(모두 체크·반전과 같은 거르기). 검색·분류 강조는 보지 않는다 — 분류별 체크는 그 분류 전부가 뜻이다.
        return row.checkable
            && row.kind == kind
            && (workspace.empty() || row.workspace == workspace)
            ;
    }

    bool class_fully_checked(const app_state& state, const display_class kind)
    {
        if (state.rows == nullptr)
            return false;
        const std::u8string workspace { current_workspace(state) };
        bool any_checked { false };
        for (const artifact_row& row : *state.rows)
        {
            if (class_check_covers(row, kind, workspace) == false)
                continue;
            const bool checked { state.checked.contains(row.key) };
            any_checked = any_checked || checked;
            if (row.requires_individual_check() == false && checked == false)
                return false;
        }
        return any_checked;
    }
}
