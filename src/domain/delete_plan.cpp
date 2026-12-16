#include "domain/delete_plan.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cwctype>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace wsc {
    namespace {
        // 체크된 판정 하나에서 나온 삭제 단위 후보다. 겹침 제거와 순서 조정에 비교 열쇠가 필요해 따로 든다.
        struct pending_item
        {
            delete_item item {};
            std::size_t verdict_position { 0 };
            std::wstring key {};
            bool holds_marker { false };
        };

        // 비교용 열쇠다(research.md 3.5의 norm): `/` → `\`, `\\?\` 접두 제거, 끝 구분자 제거, 대문자화.
        // 파일 시스템은 대소문자를 가리지 않으므로 `C:\WS`와 `c:\ws`가 같은 대상으로 걸러져야 한다.
        [[nodiscard]] std::wstring path_key(const std::wstring_view path)
        {
            std::wstring output { path };
            std::replace(output.begin(), output.end(), L'/', L'\\');
            if (output.starts_with(LR"(\\?\UNC\)"))
                output = L"\\\\" + output.substr(8);
            else if (output.starts_with(LR"(\\?\)"))
                output.erase(0, 4);

            while (!output.empty()
                && output.back() == L'\\')
                output.pop_back();
            for (wchar_t& character : output)
                character = static_cast<wchar_t>(std::towupper(static_cast<std::wint_t>(character)));
            return output;
        }

        [[nodiscard]] bool is_same_or_under(const std::wstring_view child, const std::wstring_view parent)
        {
            if (parent.empty()
                || !child.starts_with(parent))
                return false;
            return child.size() == parent.size()
                || child[parent.size()] == L'\\';
        }

        [[nodiscard]] bool is_strictly_under(const std::wstring_view child, const std::wstring_view parent)
        {
            return child.size() > parent.size()
                && is_same_or_under(child, parent);
        }

        [[nodiscard]] std::vector<std::wstring_view> split_components(const std::wstring_view key)
        {
            std::vector<std::wstring_view> components {};
            std::size_t start { 0 };
            while (start <= key.size())
            {
                std::size_t end { key.find(L'\\', start) };
                if (end == std::wstring_view::npos)
                    end = key.size();
                if (end > start)
                    components.push_back(key.substr(start, end - start));
                start = end + 1;
            }
            return components;
        }

        [[nodiscard]] bool is_drive_root(const std::wstring_view key)
        {
            if (key.size() == 2
                && key[1] == L':')
                return true;
            // UNC 공유 루트(`\\server\share`)도 드라이브 루트와 같은 무게로 다룬다.
            return key.starts_with(L"\\\\")
                && split_components(key).size() <= 2;
        }

        // 프로필 위치는 환경 변수가 가장 정확하지만 비어 있거나 다른 계정을 가리킬 수 있으므로
        // `X:\Users`와 그 바로 아래 폴더도 모양만으로 막는다.
        [[nodiscard]] bool looks_like_profile_root(const std::wstring_view key)
        {
            const std::vector<std::wstring_view> components { split_components(key) };
            return (components.size() == 2 || components.size() == 3)
                && components[0].size() == 2
                && components[0][1] == L':'
                && components[1] == L"USERS";
        }

        [[nodiscard]] bool has_git_component(const std::wstring_view key)
        {
            const std::vector<std::wstring_view> components { split_components(key) };
            return std::find(components.begin(), components.end(), std::wstring_view { L".GIT" }) != components.end();
        }

        [[nodiscard]] std::wstring user_profile_key()
        {
            wchar_t* value { nullptr };
            std::size_t length { 0 };
            std::wstring output {};
            if (_wdupenv_s(&value, &length, L"USERPROFILE") == 0
                && value != nullptr)
                output = path_key(value);
            std::free(value);
            return output;
        }

        [[nodiscard]] bool is_forbidden_target(
            const std::wstring_view key
            , const std::wstring_view root_key
            , const std::wstring_view profile_key
        )
        {
            if (key.empty()
                || is_drive_root(key))
                return true;
            // 루트 자신과 조상, 작업 영역 밖을 한 번에 막는다.
            if (!is_strictly_under(key, root_key))
                return true;
            if (has_git_component(key)
                || looks_like_profile_root(key))
                return true;
            return !profile_key.empty()
                && is_same_or_under(profile_key, key);
        }

        [[nodiscard]] bool is_blocked_node(const scan_node& node)
        {
            // 재분석 지점은 대상을 지우지 않고(8.2-1), 링크를 품은 후보는 v0.1에서 통째로 보내지 않는다(8.3-5).
            // 바로 아래 .git이 있으면 다른 저장소의 경계이고 실행 직전 재검증에서도 어차피 막힌다.
            return node.has(node_flag::reparse_point)
                || node.has(node_flag::contains_reparse_point)
                || node.has(node_flag::has_git_marker)
                || node.has(node_flag::access_denied)
                || node.has(node_flag::cloud_placeholder)
            ;
        }

        // 분류기의 마커는 판정 폴더 바로 아래의 CMakeCache.txt다. 상대 경로를 그대로 이어 붙이면 '..'로
        // 다른 트리의 마커를 가리킬 수 있다. 노드에서 거꾸로 지은 경로와 대조하고 스캔한 파일을 찾는다.
        [[nodiscard]] std::optional<node_index> resolve_marker(const scan_result& result, const verdict& value)
        {
            if (value.expected_marker.empty())
                return no_node;

            std::u8string relative { value.expected_marker };
            std::replace(relative.begin(), relative.end(), u8'/', u8'\\');
            if (relative != node_relative_path(result, value.node) + u8"\\CMakeCache.txt")
                return std::nullopt;

            const scan_node& tree { result.nodes[value.node] };
            for (std::uint32_t position { 0 }; position < tree.child_count; ++position)
            {
                const node_index child { result.child(tree, position) };
                const scan_node& file { result.nodes[child] };
                if (file.is_directory() || is_blocked_node(file))
                    continue;
                constexpr std::u8string_view marker_name { u8"cmakecache.txt" };
                if (std::ranges::equal(file.name, marker_name, [](const char8_t letter, const char8_t expected)
                    {
                        return std::tolower(letter) == expected;
                    }))
                    return child;
            }
            return std::nullopt;
        }

        // 폴더 열기(S8)에서 찾은 작업 영역 루트들이다. 각 루트는 연 폴더처럼 다룬다: 루트와 그 조상은 지울 수 없고,
        // 루트 자신의 .git은 그 작업 영역의 저장소라 다른 저장소 소속을 셀 때 경계로 보지 않는다.
        struct workspace_roots
        {
            std::unordered_set<node_index> roots {};
            std::unordered_set<node_index> roots_and_ancestors {};
        };

        [[nodiscard]] workspace_roots collect_workspace_roots(const scan_result& result, const classification& classes)
        {
            workspace_roots output {};
            for (const discovered_workspace& workspace : classes.workspaces)
            {
                if (workspace.node >= result.nodes.size())
                    continue;
                output.roots.insert(workspace.node);
                for (node_index current { workspace.node }; current != no_node && current < result.nodes.size(); current = result.nodes[current].parent)
                {
                    if (!output.roots_and_ancestors.insert(current).second)
                        break;
                }
            }
            return output;
        }

        [[nodiscard]] bool is_foreign_repository(const scan_result& result, const verdict& value, const workspace_roots& workspaces)
        {
            // "다른 저장소의 경계"(PR-02 보호 근거)와 섞이지 않게 "소속"까지 맞춘다.
            constexpr std::u8string_view foreign_prefix { u8"다른 저장소 소속" };
            for (const std::u8string& evidence : value.evidence)
            {
                if (evidence.starts_with(foreign_prefix))
                    return true;
            }

            // 루트 자신의 .git은 작업 영역의 저장소이므로 세지 않는다. 그 아래의 .git은 PR-02 경계다.
            node_index current { result.nodes[value.node].parent };
            while (current != no_node
                && current < result.nodes.size()
                && current != 0
                && !workspaces.roots.contains(current))
            {
                if (result.nodes[current].has(node_flag::has_git_marker))
                    return true;
                current = result.nodes[current].parent;
            }
            return false;
        }

        // 보호(P) 판정으로 계획을 한 번 더 거른다(헤더 주석의 "마지막 막").
        struct protected_nodes
        {
            // 보호 판정 노드 자신과 그 조상이다. 같은 노드에 잘못 붙은 후보 판정도 지킬 수 있다.
            std::unordered_set<node_index> holds_protected {};
            // 그 아래 전부가 보호인 판정 노드다(예외, .git, 링크). 경계(PR-02)·소스 루트(PR-07)·인소스(CM-04) 아래에는
            // 그 저장소·소스의 산출물 후보가 정상으로 있으므로 넣지 않는다.
            std::unordered_set<node_index> covering {};
        };

        [[nodiscard]] protected_nodes collect_protected_nodes(const scan_result& result, const classification& classes)
        {
            protected_nodes output {};
            for (const verdict& value : classes.verdicts)
            {
                if (value.grade != confidence::protected_
                    || value.node >= result.nodes.size())
                    continue;
                for (node_index current { value.node }; current != no_node && current < result.nodes.size(); current = result.nodes[current].parent)
                {
                    if (!output.holds_protected.insert(current).second)
                        break;
                }
                if (value.rule_id.starts_with(u8"EX-")
                    || value.rule_id == u8"PR-01"
                    || value.rule_id == u8"PR-05")
                    output.covering.insert(value.node);
            }
            return output;
        }

        // 단위 자신이나 그 조상이 예외·.git·링크 판정 노드인지 본다.
        [[nodiscard]] bool is_under_covering(const scan_result& result, const protected_nodes& guarded, const node_index unit)
        {
            for (node_index current { unit }; current != no_node && current < result.nodes.size(); current = result.nodes[current].parent)
            {
                if (guarded.covering.contains(current))
                    return true;
            }
            return false;
        }

        [[nodiscard]] delete_plan build_plan(
            const scan_result& result
            , const classification& classes
            , const std::vector<std::size_t>& checked_verdicts
            , const std::wstring_view profile_key
        )
        {
            delete_plan plan {};
            if (result.cancelled || result.nodes.empty() || checked_verdicts.empty())
                return plan;

            const std::wstring root_key { path_key(result.root_path) };
            const workspace_roots workspaces { collect_workspace_roots(result, classes) };
            const protected_nodes guarded { collect_protected_nodes(result, classes) };
            std::vector<bool> seen_verdicts(classes.verdicts.size(), false);
            std::vector<pending_item> candidates {};

            for (const std::size_t position : checked_verdicts)
            {
                if (position >= classes.verdicts.size()
                    || seen_verdicts[position])
                    continue;
                seen_verdicts[position] = true;

                const verdict& value { classes.verdicts[position] };
                if (value.unit == delete_unit_kind::none
                    || value.grade == confidence::protected_
                    || value.node >= result.nodes.size()
                    || workspaces.roots_and_ancestors.contains(value.node))
                    continue;

                const std::wstring node_key { value.unit == delete_unit_kind::split ? path_key(node_absolute_path(result, value.node)) : std::wstring {} };
                const std::optional<node_index> marker_node { resolve_marker(result, value) };
                if (!marker_node)
                    continue;
                const std::wstring marker { node_absolute_path(result, *marker_node) };
                const std::wstring marker_key { path_key(marker) };

                std::vector<node_index> units {};
                if (value.unit == delete_unit_kind::split)
                    units = value.split_units;
                else
                    units.push_back(value.node);

                std::vector<pending_item> group {};
                for (const node_index unit : units)
                {
                    if (unit >= result.nodes.size()
                        || is_blocked_node(result.nodes[unit])
                        || workspaces.roots_and_ancestors.contains(unit)
                        || guarded.holds_protected.contains(unit)
                        || is_under_covering(result, guarded, unit))
                        continue;

                    std::wstring path { node_absolute_path(result, unit) };
                    std::wstring key { path_key(path) };
                    if (is_forbidden_target(key, root_key, profile_key)
                        || (value.unit == delete_unit_kind::split && !is_strictly_under(key, node_key)))
                        continue;

                    pending_item pending {};
                    pending.item.path = std::move(path);
                    pending.item.node = unit;
                    pending.item.allocated_bytes = result.nodes[unit].allocated_bytes;
                    pending.item.rule_id = std::u8string { value.rule_id };
                    pending.item.expected_marker = marker;
                    pending.item.marker_node = *marker_node;
                    pending.verdict_position = position;
                    pending.holds_marker = !marker_key.empty()
                        && is_same_or_under(marker_key, key);
                    pending.key = std::move(key);
                    group.push_back(std::move(pending));
                }

                // 분할 단위에 마커 파일(또는 그것을 품은 폴더)이 끼어 있으면 먼저 지워진 마커 때문에
                // 나머지 단위가 재검증에서 모두 건너뛰어진다. 마커를 품은 단위를 그 판정의 맨 뒤로 보낸다.
                std::stable_partition(group.begin(), group.end()
                    , [](const pending_item& item)
                    {
                        return !item.holds_marker;
                    }
                );
                for (pending_item& pending : group)
                    candidates.push_back(std::move(pending));
            }

            // 분할 단위가 많을 때 모든 쌍을 대조하면 체크 한 번에 화면이 멈춘다. 각 경로의 첫 자리만 기록해
            // 나중에 나온 조상도 찾되, 사용자에게 보인 순서와 마커를 마지막으로 옮기는 순서는 그대로 둔다.
            std::unordered_map<std::wstring_view, std::size_t> first {};
            first.reserve(candidates.size());
            for (std::size_t index { 0 }; index < candidates.size(); ++index)
                first.emplace(candidates[index].key, index);

            std::vector<bool> seen_positions(classes.verdicts.size(), false);
            for (std::size_t index { 0 }; index < candidates.size(); ++index)
            {
                std::wstring_view key { candidates[index].key };
                bool covered { first.at(key) != index };
                while (!covered)
                {
                    const std::size_t separator { key.rfind(L'\\') };
                    if (separator == std::wstring_view::npos || separator <= root_key.size())
                        break;
                    key = key.substr(0, separator);
                    covered = first.contains(key);
                }
                if (covered)
                    continue;

                plan.total_bytes += candidates[index].item.allocated_bytes;
                seen_positions[candidates[index].verdict_position] = true;
                plan.items.push_back(std::move(candidates[index].item));
            }

            for (std::size_t position { 0 }; position < seen_positions.size(); ++position)
            {
                if (!seen_positions[position])
                    continue;

                const verdict& value { classes.verdicts[position] };
                if (value.cost == regen_cost::r2_redownload
                    || value.contains_redownload)
                    ++plan.redownload_count;
                if (is_foreign_repository(result, value, workspaces))
                    ++plan.foreign_repository_count;
            }
            return plan;
        }
    }

    delete_plan make_delete_plan(
        const scan_result& result
        , const classification& classes
        , const std::vector<std::size_t>& checked_verdicts
    )
    {
        return build_plan(result, classes, checked_verdicts, user_profile_key());
    }

    void delete_progress::set_total(const std::uint32_t total)
    {
        completed_.store(0, std::memory_order_relaxed);
        total_.store(total, std::memory_order_relaxed);
    }

    void delete_progress::complete_one()
    {
        completed_.fetch_add(1, std::memory_order_relaxed);
    }

    std::uint32_t delete_progress::completed() const
    {
        return completed_.load(std::memory_order_relaxed);
    }

    std::uint32_t delete_progress::total() const
    {
        return total_.load(std::memory_order_relaxed);
    }

    std::u8string_view delete_outcome_name(const delete_outcome value) noexcept
    {
        switch (value)
        {
        case delete_outcome::recycled:
            return u8"휴지통으로 이동";
        case delete_outcome::permanent_fallback:
            return u8"영구 삭제됨";
        case delete_outcome::failed:
            return u8"실패";
        case delete_outcome::skipped_revalidation:
            return u8"건너뜀(재검증 실패)";
        case delete_outcome::cancelled:
            return u8"취소됨";
        }
        return u8"알 수 없음";
    }

    std::string_view delete_skip_reason_key(const delete_skip_reason value) noexcept
    {
        switch (value)
        {
        case delete_skip_reason::none:
            return {};
        case delete_skip_reason::missing:
            return "missing";
        case delete_skip_reason::reparse_point:
            return "reparse_point";
        case delete_skip_reason::outside_workspace:
            return "outside_workspace";
        case delete_skip_reason::marker_missing:
            return "marker_missing";
        case delete_skip_reason::git_appeared:
            return "git_appeared";
        case delete_skip_reason::kind_changed:
            return "kind_changed";
        case delete_skip_reason::new_child:
            return "new_child";
        case delete_skip_reason::file_changed:
            return "file_changed";
        case delete_skip_reason::workspace_changed:
            return "workspace_changed";
        case delete_skip_reason::protection_unverified:
            return "protection_unverified";
        case delete_skip_reason::other:
            return "other";
        }
        return "other";
    }

    delete_skip_reason parse_delete_skip_reason(const std::string_view key) noexcept
    {
        if (key.empty())
            return delete_skip_reason::none;
        constexpr delete_skip_reason known[] {
            delete_skip_reason::missing
            , delete_skip_reason::reparse_point
            , delete_skip_reason::outside_workspace
            , delete_skip_reason::marker_missing
            , delete_skip_reason::git_appeared
            , delete_skip_reason::kind_changed
            , delete_skip_reason::new_child
            , delete_skip_reason::file_changed
            , delete_skip_reason::workspace_changed
            , delete_skip_reason::protection_unverified
        };
        for (const delete_skip_reason value : known)
        {
            if (delete_skip_reason_key(value) == key)
                return value;
        }
        return delete_skip_reason::other;
    }

    bool rescan_resolves(const delete_skip_reason value) noexcept
    {
        switch (value)
        {
        case delete_skip_reason::missing:
        case delete_skip_reason::reparse_point:
        case delete_skip_reason::marker_missing:
        case delete_skip_reason::git_appeared:
        case delete_skip_reason::kind_changed:
        case delete_skip_reason::new_child:
        case delete_skip_reason::file_changed:
        case delete_skip_reason::workspace_changed:
            return true;
        default:
            return false;
        }
    }
}
