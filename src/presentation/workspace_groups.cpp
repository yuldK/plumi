#include "presentation/workspace_groups.h"
#include "domain/text_catalog.h"

#include "domain/classifier.h"
#include "domain/delete_plan.h"
#include "domain/size_format.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/workspace_view_model.h"

#include "luil/generated/codicons.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace wsc {
    namespace {
        [[nodiscard]] bool artifact_class(const display_class value) noexcept
        {
            return value == display_class::certain
                || value == display_class::candidate
                || value == display_class::review
                || value == display_class::dependency
            ;
        }

        [[nodiscard]] char8_t fold(const char8_t value) noexcept
        {
            return value >= u8'A' && value <= u8'Z' ? static_cast<char8_t>(value - u8'A' + u8'a') : value;
        }

        // ASCII 대소문자를 가리지 않는 부분 일치다. 한글은 대소문자가 없어 그대로 맞는다.
        [[nodiscard]] bool contains_folded(const std::u8string_view text, const std::u8string_view query)
        {
            if (query.empty())
                return true;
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

        [[nodiscard]] bool less_folded(const std::u8string_view left, const std::u8string_view right)
        {
            const std::size_t length { std::min(left.size(), right.size()) };
            for (std::size_t index = 0; index < length; ++index)
            {
                const char8_t a { fold(left[index]) };
                const char8_t b { fold(right[index]) };
                if (a != b)
                    return a < b;
            }
            return left.size() < right.size();
        }

        // 노드 키가 작업 영역 키 안(같거나 그 아래)인가.
        [[nodiscard]] bool key_within(const std::u8string_view node_key, const std::u8string_view workspace_key)
        {
            if (workspace_key.empty() || node_key.size() < workspace_key.size())
                return false;
            if (node_key.starts_with(workspace_key) == false)
                return false;
            return node_key.size() == workspace_key.size() || node_key[workspace_key.size()] == u8'\\';
        }

        [[nodiscard]] std::size_t kind_slot(const workspace_kind kind) noexcept
        {
            return static_cast<std::size_t>(kind);
        }
    }

    std::vector<std::int32_t> map_workspace_slots(const scan_result& result, const classification& classes)
    {
        std::vector<std::int32_t> slots(result.nodes.size(), workspace_slot_outside);
        if (result.nodes.empty())
            return slots;
        // 작업 영역을 품은 곳부터 표시한다. 루트는 작업 영역이 하나도 없어도 품는 곳으로 둔다(판정하지 않는 자리).
        slots[0] = workspace_slot_container;
        for (const discovered_workspace& workspace : classes.workspaces)
        {
            if (workspace.node >= result.nodes.size())
                continue;
            for (node_index at { result.nodes[workspace.node].parent }; at != no_node && at < result.nodes.size(); at = result.nodes[at].parent)
            {
                if (slots[at] == workspace_slot_container && at != 0)
                    break;
                slots[at] = workspace_slot_container;
            }
        }
        for (std::size_t index = 0; index < classes.workspaces.size(); ++index)
        {
            const node_index node { classes.workspaces[index].node };
            if (node < result.nodes.size())
                slots[node] = static_cast<std::int32_t>(index);
        }
        // 나머지는 부모를 따른다. 작업 영역 안이면 그 작업 영역, 품는 곳의 다른 자식이면 밖이다.
        // 스캐너와 테스트 트리는 부모를 자식보다 앞에 두지만, 그렇지 않아도 맞게 조상을 따라 올라가 정한다.
        std::vector<bool> resolved(result.nodes.size(), false);
        resolved[0] = true;
        for (const discovered_workspace& workspace : classes.workspaces)
        {
            if (workspace.node < result.nodes.size())
                resolved[workspace.node] = true;
        }
        for (std::size_t index = 0; index < result.nodes.size(); ++index)
        {
            if (slots[index] == workspace_slot_container)
                resolved[index] = true;
        }
        std::vector<node_index> chain {};
        for (std::size_t index = 1; index < result.nodes.size(); ++index)
        {
            if (resolved[index])
                continue;
            chain.clear();
            node_index at { static_cast<node_index>(index) };
            while (at != no_node && at < result.nodes.size() && resolved[at] == false)
            {
                chain.push_back(at);
                at = result.nodes[at].parent;
            }
            std::int32_t inherited { workspace_slot_outside };
            if (at != no_node && at < result.nodes.size())
                inherited = slots[at] == workspace_slot_container ? workspace_slot_outside : slots[at];
            for (const node_index node : chain)
            {
                slots[node] = inherited;
                resolved[node] = true;
            }
        }
        return slots;
    }

    bool workspace_groups_active(const app_state& state) noexcept
    {
        return state.mode == open_mode::folder_of_workspaces
            && state.result != nullptr
            && state.classes != nullptr
        ;
    }

    std::u8string group_row_key(const std::u8string_view workspace)
    {
        return u8"|" + std::u8string { workspace };
    }

    std::optional<std::u8string> group_of_row_key(const std::u8string_view key)
    {
        if (key.starts_with(u8"|") == false)
            return std::nullopt;
        return std::u8string { key.substr(1) };
    }

    char32_t workspace_kind_glyph(const workspace_kind kind) noexcept
    {
        switch (kind)
        {
        case workspace_kind::cmake:
            return luil::codicons::icon_tools;
        case workspace_kind::visual_studio:
            return luil::codicons::icon_layers;
        case workspace_kind::project:
            return luil::codicons::icon_code;
        case workspace_kind::repository:
            return luil::codicons::icon_repo;
        }
        return luil::codicons::icon_repo;
    }

    std::u8string_view workspace_kind_short(const workspace_kind kind) noexcept
    {
        switch (kind)
        {
        case workspace_kind::cmake:
            return u8"CMake";
        case workspace_kind::visual_studio:
            return u8"VS";
        case workspace_kind::project:
            return tr(u8"workspace.project");
        case workspace_kind::repository:
            return tr(u8"workspace.repository");
        }
        return tr(u8"workspace.repository");
    }

    std::u8string_view workspace_kind_long(const workspace_kind kind) noexcept
    {
        switch (kind)
        {
        case workspace_kind::cmake:
            return tr(u8"workspace.cmake");
        case workspace_kind::visual_studio:
            return tr(u8"workspace.visual_studio");
        case workspace_kind::project:
            return tr(u8"workspace.project");
        case workspace_kind::repository:
            return tr(u8"workspace.repository");
        }
        return tr(u8"workspace.repository");
    }

    std::shared_ptr<const workspace_overview> build_workspace_base(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const size_basis basis
        , const std::vector<std::int32_t>& slots
    )
    {
        auto overview { std::make_shared<workspace_overview>() };
        if (result.nodes.empty() || slots.size() != result.nodes.size())
            return overview;

        overview->workspaces.reserve(classes.workspaces.size());
        for (std::size_t index = 0; index < classes.workspaces.size(); ++index)
        {
            const discovered_workspace& found { classes.workspaces[index] };
            if (found.node >= result.nodes.size())
                continue;
            workspace_summary summary {};
            summary.key = node_relative_path(result, found.node);
            summary.name = result.nodes[found.node].name;
            summary.node = found.node;
            summary.kind = found.kind;
            summary.has_git = found.has_git;
            summary.order = index;
            summary.total_bytes = node_bytes(result.nodes[found.node], basis);
            overview->largest_bytes = std::max(overview->largest_bytes, summary.total_bytes);
            ++overview->kind_counts[kind_slot(found.kind)];
            overview->workspaces.push_back(std::move(summary));
        }
        // 작업 영역 색인 → 요약 자리다(노드가 범위 밖인 작업 영역은 건넜다).
        std::vector<std::ptrdiff_t> summary_of(classes.workspaces.size(), -1);
        for (std::size_t position = 0; position < overview->workspaces.size(); ++position)
            summary_of[overview->workspaces[position].order] = static_cast<std::ptrdiff_t>(position);
        const auto summary_at = [&](const std::int32_t slot) -> workspace_summary*
        {
            if (slot < 0 || static_cast<std::size_t>(slot) >= summary_of.size() || summary_of[static_cast<std::size_t>(slot)] < 0)
                return nullptr;
            return &overview->workspaces[static_cast<std::size_t>(summary_of[static_cast<std::size_t>(slot)])];
        };

        // 산출물 크기는 compute_totals처럼 노드마다 자식을 뺀 자기 몫을 더한다(판정이 서로 품어도 두 번 세지 않는다).
        const bool classified { classes.node_classes.size() == result.nodes.size() };
        for (std::size_t index = 0; index < result.nodes.size(); ++index)
        {
            const scan_node& node { result.nodes[index] };
            const std::int32_t slot { slots[index] };
            if (slot == workspace_slot_outside)
            {
                // 가장 바깥의 밖 노드만 센다(부모가 품는 곳).
                const node_index parent { node.parent };
                if (parent != no_node && parent < slots.size() && slots[parent] == workspace_slot_container)
                {
                    overview->outside_keys.push_back(node_relative_path(result, static_cast<node_index>(index)));
                    overview->outside_bytes += node_bytes(node, basis);
                    if (node.is_directory())
                        ++overview->outside_count;
                }
                continue;
            }
            workspace_summary* const summary { summary_at(slot) };
            if (summary == nullptr || classified == false || artifact_class(classes.node_classes[index]) == false)
                continue;
            std::uint64_t own { node_bytes(node, basis) };
            for (std::uint32_t position = 0; position < node.child_count; ++position)
            {
                const std::uint64_t child { node_bytes(result.nodes[result.child(node, position)], basis) };
                own = own > child ? own - child : 0;
            }
            summary->artifact_bytes += own;
        }

        for (const artifact_row& row : rows)
        {
            if (row.checkable == false || row.node >= slots.size())
                continue;
            if (workspace_summary* const summary { summary_at(slots[row.node]) }; summary != nullptr)
                ++summary->candidate_count;
        }
        return overview;
    }

    void apply_workspace_checks(
        workspace_overview& overview
        , const std::vector<std::int32_t>& slots
        , const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , const size_basis basis
    )
    {
        apply_workspace_checks(overview, slots, result, classes, checked_delete_plan(result, classes, rows, checked), basis);
    }

    void apply_workspace_checks(
        workspace_overview& overview
        , const std::vector<std::int32_t>& slots
        , const scan_result& result
        , const classification& classes
        , const delete_plan& plan
        , const size_basis basis
    )
    {
        overview.checked_workspaces = 0;
        for (workspace_summary& summary : overview.workspaces)
        {
            summary.checked_bytes = 0;
            summary.checked_count = 0;
        }
        std::vector<std::ptrdiff_t> summary_of(classes.workspaces.size(), -1);
        for (std::size_t position = 0; position < overview.workspaces.size(); ++position)
        {
            if (overview.workspaces[position].order < summary_of.size())
                summary_of[overview.workspaces[position].order] = static_cast<std::ptrdiff_t>(position);
        }
        const auto summary_at = [&](const std::int32_t slot) -> workspace_summary*
        {
            if (slot < 0 || static_cast<std::size_t>(slot) >= summary_of.size() || summary_of[static_cast<std::size_t>(slot)] < 0)
                return nullptr;
            return &overview.workspaces[static_cast<std::size_t>(summary_of[static_cast<std::size_t>(slot)])];
        };
        {
            // 요약 막대와 같은 계획이다. 겹친 항목·걸러 낸 경로가 빠진 항목을 그 항목이 든 작업 영역에 나눈다.
            for (const delete_item& item : plan.items)
            {
                if (item.node >= slots.size())
                    continue;
                workspace_summary* const summary { summary_at(slots[item.node]) };
                if (summary == nullptr)
                    continue;
                summary->checked_bytes += basis == size_basis::logical ? result.nodes[item.node].logical_bytes : item.allocated_bytes;
                ++summary->checked_count;
            }
        }
        for (const workspace_summary& summary : overview.workspaces)
        {
            if (summary.checked_count > 0)
                ++overview.checked_workspaces;
        }
    }

    std::shared_ptr<const workspace_overview> build_workspace_overview(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , const size_basis basis
    )
    {
        const std::vector<std::int32_t> slots { result.nodes.empty() ? std::vector<std::int32_t> {} : map_workspace_slots(result, classes) };
        auto overview { std::make_shared<workspace_overview>(*build_workspace_base(result, classes, rows, basis, slots)) };
        if (result.nodes.empty() == false)
            apply_workspace_checks(*overview, slots, result, classes, rows, checked, basis);
        return overview;
    }

    void assign_row_workspaces(std::vector<artifact_row>& rows, const scan_result& result, const classification& classes)
    {
        if (classes.workspaces.empty())
            return;
        const std::vector<std::int32_t> slots { map_workspace_slots(result, classes) };
        for (artifact_row& row : rows)
        {
            row.workspace.clear();
            row.workspace_label = row.label;
            if (row.node >= slots.size() || slots[row.node] < 0)
                continue;
            const discovered_workspace& found { classes.workspaces[static_cast<std::size_t>(slots[row.node])] };
            if (found.node >= result.nodes.size())
                continue;
            row.workspace = node_relative_path(result, found.node);
            // 작업 영역 루트 기준 이름이다. 보호 이유(" — 이름")는 label 끝에 그대로 남는다.
            if (row.label.size() > row.workspace.size() + 1 && key_within(row.key, row.workspace))
                row.workspace_label = row.label.substr(row.workspace.size() + 1);
        }
    }

    const workspace_summary* find_workspace(const app_state& state, const std::u8string_view key)
    {
        if (state.overview == nullptr || key.empty())
            return nullptr;
        for (const workspace_summary& summary : state.overview->workspaces)
        {
            if (summary.key == key)
                return &summary;
        }
        return nullptr;
    }

    const workspace_summary* containing_workspace(const app_state& state, const std::u8string_view node_key)
    {
        if (workspace_groups_active(state) == false || state.overview == nullptr || node_key.empty())
            return nullptr;
        for (const workspace_summary& summary : state.overview->workspaces)
        {
            if (key_within(node_key, summary.key))
                return &summary;
        }
        return nullptr;
    }

    relative_pick exclusion_pick(const app_state& state, const std::u8string_view chosen)
    {
        relative_pick pick { pick_relative_path(chosen, state.workspace_path, state.mode, state.result.get(), state.classes.get()) };
        if (pick.ok == false || state.mode != open_mode::folder_of_workspaces)
            return pick;
        // 폴더 열기는 찾은 작업 영역이 있어야 어디가 안인지 안다(스캔이 끝나야 찾는다).
        if (workspace_groups_active(state) == false || state.overview == nullptr)
            return {};
        // 안·밖 판단은 절대 경로를 대소문자·구분자를 가리지 않고 견준다(same_path 규칙). 대화상자 주소 칸에 노드 이름과
        // 대소문자를 다르게 적어 고르면 pick_relative_path는 받는데 키 비교(key_within)는 가려서 "밖"으로 거절했다.
        const std::wstring path { to_wide(chosen) };
        for (const workspace_summary& summary : state.overview->workspaces)
        {
            const std::wstring root { to_wide(workspace_absolute_path(state, summary.key)) };
            // 작업 영역 안이거나 루트 자신이다.
            if (is_path_under(path, root))
                return pick;
            // 작업 영역을 품은 폴더다. 예외가 그 안의 작업 영역을 통째로 지킨다.
            if (is_path_under(root, path))
                return pick;
        }
        return {};
    }

    bool exclusion_scope_locked(const app_state& state, const std::u8string_view workspace)
    {
        if (workspace.empty()
            || state.workspace_path.empty())
            return false;
        const std::wstring bound { to_wide(workspace) };
        const std::wstring opened { to_wide(state.workspace_path) };
        // 폴더 열기의 연 폴더 자신(그 안의 루트·품은 폴더를 고른 것)이면 묶여 있다. 작업 영역 하나로 연 곳의 바깥 폴더에 묶인
        // 예외도 그렇다 — 폴더 열기에서 만든 루트 예외를 그 작업 영역만 따로 열고 보는 때다. 작업 영역 하나로 연 곳 자신에
        // 묶인 것은 평범한 "이 작업 영역" 예외다.
        if (same_path(bound, opened))
            return state.mode == open_mode::folder_of_workspaces;
        return is_path_under(opened, bound);
    }

    bool exclusion_scope_locked(const app_state& state, const user_exclusion& exclusion)
    {
        return exclusion.locked_base.empty() == false
            || exclusion_scope_locked(state, exclusion.workspace);
    }

    bool mark_locked_exclusions(const app_state& state, const user_rule_set& before, user_rule_set& rules)
    {
        bool marked { false };
        for (user_exclusion& exclusion : rules.exclusions)
        {
            const auto old { std::ranges::find_if(before.exclusions, [&exclusion](const user_exclusion& item) { return item.id == exclusion.id; }) };
            const bool same_target {
                old != before.exclusions.end()
                && old->kind == exclusion.kind
                && old->pattern == exclusion.pattern
                && old->workspace == exclusion.workspace
            };
            if (exclusion.locked_base.empty() && same_target == false && exclusion_scope_locked(state, exclusion.workspace))
            {
                exclusion.locked_base = exclusion.workspace;
                marked = true;
            }
            // 표시가 있으면 범위는 늘 기준 폴더다(낡은 frame·UIA로 범위가 바뀌어 와도).
            if (exclusion.locked_base.empty() == false)
                exclusion.workspace = exclusion.locked_base;
        }
        return marked;
    }

    bool is_outside_workspaces(const app_state& state, const std::u8string_view node_key)
    {
        if (workspace_groups_active(state) == false || state.overview == nullptr || node_key.empty())
            return false;
        for (const std::u8string& outside : state.overview->outside_keys)
        {
            if (key_within(node_key, outside))
                return true;
        }
        return false;
    }

    std::u8string current_workspace(const app_state& state)
    {
        if (workspace_groups_active(state) == false)
            return {};
        if (const workspace_summary* const zoomed { containing_workspace(state, state.zoom) }; zoomed != nullptr)
            return zoomed->key;
        if (find_workspace(state, state.workspace_filter) != nullptr)
            return state.workspace_filter;
        return {};
    }

    std::optional<std::u8string> scope_workspace_key(const app_state& state)
    {
        if (workspace_groups_active(state) == false)
            return std::nullopt;
        if (state.selected.empty() == false)
        {
            const workspace_summary* const owner { containing_workspace(state, state.selected) };
            if (owner == nullptr)
                return std::nullopt;
            return owner->key;
        }
        const std::u8string current { current_workspace(state) };
        if (current.empty())
            return std::nullopt;
        return current;
    }

    std::u8string workspace_absolute_path(const app_state& state, const std::u8string_view key)
    {
        if (key.empty())
            return state.workspace_path;
        return state.workspace_path + (state.workspace_path.ends_with(u8"\\") ? u8"" : u8"\\") + std::u8string { key };
    }

    std::u8string sidebar_query(const app_state& state)
    {
        const luil::text_input_view view { luil::make_text_input_view(state.sidebar_search, state.sidebar_search_composition, target_sidebar_search) };
        return std::u8string { view.displayed_text() };
    }

    std::vector<const workspace_summary*> sidebar_workspaces(const app_state& state)
    {
        std::vector<const workspace_summary*> shown {};
        if (state.overview == nullptr)
            return shown;
        const std::u8string query { sidebar_query(state) };
        for (const workspace_summary& summary : state.overview->workspaces)
        {
            if (contains_folded(summary.name, query) || contains_folded(summary.key, query))
                shown.push_back(&summary);
        }
        const sidebar_sort order { state.sidebar_order };
        std::ranges::stable_sort(shown, [order](const workspace_summary* left, const workspace_summary* right)
        {
            switch (order)
            {
            case sidebar_sort::name:
                if (less_folded(left->name, right->name) || less_folded(right->name, left->name))
                    return less_folded(left->name, right->name);
                break;
            case sidebar_sort::artifacts:
                if (left->artifact_bytes != right->artifact_bytes)
                    return left->artifact_bytes > right->artifact_bytes;
                break;
            case sidebar_sort::checked:
                if (left->checked_bytes != right->checked_bytes)
                    return left->checked_bytes > right->checked_bytes;
                break;
            case sidebar_sort::kind:
                if (left->kind != right->kind)
                    return left->kind < right->kind;
                break;
            case sidebar_sort::size:
                break;
            }
            if (left->total_bytes != right->total_bytes)
                return left->total_bytes > right->total_bytes;
            return left->order < right->order;
        });
        return shown;
    }

    bool sidebar_finding(const app_state& state) noexcept
    {
        return state.stage == app_stage::scanning
            && state.mode == open_mode::folder_of_workspaces
            ;
    }

    std::vector<const found_workspace*> sidebar_found_workspaces(const app_state& state)
    {
        std::vector<const found_workspace*> shown {};
        if (sidebar_finding(state) == false)
            return shown;
        const std::u8string query { sidebar_query(state) };
        for (const found_workspace& item : state.progress.found)
        {
            if (contains_folded(item.name, query) || contains_folded(item.key, query))
                shown.push_back(&item);
        }
        return shown;
    }

    float workspace_artifact_share(const workspace_summary& summary) noexcept
    {
        if (summary.total_bytes == 0)
            return 0.0f;
        return static_cast<float>(std::min(1.0, static_cast<double>(summary.artifact_bytes) / static_cast<double>(summary.total_bytes)));
    }

    std::u8string percent_text(const std::uint64_t part, const std::uint64_t whole)
    {
        if (whole == 0)
            return u8"0%";
        const auto value { static_cast<long long>(std::llround(std::min(static_cast<double>(part) * 100.0 / static_cast<double>(whole), 1.0e15))) };
        // 0이 아닌 몫이 반올림으로 0%가 되면 "없다"로 읽힌다. 있다는 것을 남긴다("전체의 1% 미만", "산출물 1% 미만").
        if (part > 0 && value <= 0)
            return tr(u8"workspace.percent");
        // 위쪽도 같다. 하나라도 남았는데 반올림으로 100%가 되면 "전부"로 읽힌다(체크 비율 100%인데 남은 후보가 있음). 99%에서 멈춘다.
        if (part < whole && value >= 100)
            return u8"99%";
        return format_count(static_cast<std::uint64_t>(std::max(0LL, value))) + u8"%";
    }
}
