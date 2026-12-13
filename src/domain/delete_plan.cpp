#include "domain/delete_plan.h"

#include <algorithm>
#include <cstdlib>
#include <cwctype>
#include <optional>
#include <string_view>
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

        // 공용 헤더의 node_absolute_path는 다른 모듈이 정의한다. 계획 작성이 그 구현 순서에 묶이지 않게
        // UTF-8 → UTF-16 변환과 경로 조립을 여기서 따로 한다. 잘못된 바이트는 U+FFFD로 바꾼다.
        [[nodiscard]] std::wstring widen(const std::u8string_view text)
        {
            std::wstring output {};
            output.reserve(text.size());
            std::size_t position { 0 };
            while (position < text.size())
            {
                const auto lead { static_cast<std::uint32_t>(text[position]) };
                std::uint32_t code_point { 0xFFFDU };
                std::size_t length { 1 };
                if (lead < 0x80U)
                {
                    code_point = lead;
                }
                else if ((lead & 0xE0U) == 0xC0U)
                {
                    length = 2;
                    code_point = lead & 0x1FU;
                }
                else if ((lead & 0xF0U) == 0xE0U)
                {
                    length = 3;
                    code_point = lead & 0x0FU;
                }
                else if ((lead & 0xF8U) == 0xF0U)
                {
                    length = 4;
                    code_point = lead & 0x07U;
                }
                else
                {
                    length = 0;
                }

                bool valid { length != 0 && position + length <= text.size() };
                for (std::size_t offset { 1 }; valid && offset < length; ++offset)
                {
                    const auto next { static_cast<std::uint32_t>(text[position + offset]) };
                    if ((next & 0xC0U) != 0x80U)
                        valid = false;
                    else
                        code_point = (code_point << 6U) | (next & 0x3FU);
                }
                if (valid
                    && length > 1
                    && (code_point > 0x10FFFFU
                        || (code_point >= 0xD800U && code_point <= 0xDFFFU)))
                    valid = false;

                if (!valid)
                {
                    output.push_back(L'\uFFFD');
                    ++position;
                    continue;
                }

                if (code_point >= 0x10000U)
                {
                    code_point -= 0x10000U;
                    output.push_back(static_cast<wchar_t>(0xD800U + (code_point >> 10U)));
                    output.push_back(static_cast<wchar_t>(0xDC00U + (code_point & 0x3FFU)));
                }
                else
                {
                    output.push_back(static_cast<wchar_t>(code_point));
                }
                position += length;
            }
            return output;
        }

        [[nodiscard]] std::wstring join_path(const std::wstring_view parent, const std::wstring_view child)
        {
            std::wstring output { parent };
            if (!output.empty()
                && output.back() != L'\\'
                && output.back() != L'/')
                output.push_back(L'\\');
            output.append(child);
            return output;
        }

        [[nodiscard]] std::wstring absolute_path_of(const scan_result& result, const node_index index)
        {
            std::vector<node_index> chain {};
            node_index current { index };
            while (current != no_node
                && current < result.nodes.size()
                && result.nodes[current].parent != no_node)
            {
                chain.push_back(current);
                current = result.nodes[current].parent;
            }

            std::wstring output { result.root_path };
            for (auto position { chain.rbegin() }; position != chain.rend(); ++position)
                output = join_path(output, widen(result.nodes[*position].name));
            return output;
        }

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
                || node.has(node_flag::has_git_marker);
        }

        [[nodiscard]] bool is_absolute(const std::wstring_view path)
        {
            return path.starts_with(L"\\\\")
                || (path.size() >= 3
                    && path[1] == L':'
                    && path[2] == L'\\');
        }

        // verdict.expected_marker는 루트 기준 상대 경로다(분류기는 relative_path(0, 트리) + "\CMakeCache.txt"로 쓴다).
        // 기준을 두 가지로 받으면 다른 파일이 우연히 맞아 재검증을 통과할 수 있으므로 하나로 못 박는다.
        // 풀어 낸 마커가 판정 노드 아래가 아니면 계약 위반이라 nullopt를 돌려 그 판정을 계획에서 뺀다.
        [[nodiscard]] std::optional<std::wstring> resolve_marker(const std::u8string_view marker, const std::wstring& root_path, const std::wstring& node_path)
        {
            if (marker.empty())
                return std::wstring {};

            std::wstring relative { widen(marker) };
            std::replace(relative.begin(), relative.end(), L'/', L'\\');
            if (is_absolute(relative))
                return std::nullopt;

            std::wstring from_root { join_path(root_path, relative) };
            if (!is_strictly_under(path_key(from_root), path_key(node_path)))
                return std::nullopt;
            return from_root;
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

        [[nodiscard]] delete_plan build_plan(
            const scan_result& result
            , const classification& classes
            , const std::vector<std::size_t>& checked_verdicts
            , const std::wstring_view profile_key
        )
        {
            delete_plan plan {};
            if (result.nodes.empty())
                return plan;

            const std::wstring root_key { path_key(result.root_path) };
            const workspace_roots workspaces { collect_workspace_roots(result, classes) };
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

                const std::wstring node_path { absolute_path_of(result, value.node) };
                const std::optional<std::wstring> resolved_marker { resolve_marker(value.expected_marker, result.root_path, node_path) };
                if (!resolved_marker)
                    continue;
                const std::wstring& marker { *resolved_marker };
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
                        || workspaces.roots_and_ancestors.contains(unit))
                        continue;

                    std::wstring path { absolute_path_of(result, unit) };
                    std::wstring key { path_key(path) };
                    if (is_forbidden_target(key, root_key, profile_key))
                        continue;

                    pending_item pending {};
                    pending.item.path = std::move(path);
                    pending.item.node = unit;
                    pending.item.allocated_bytes = result.nodes[unit].allocated_bytes;
                    pending.item.rule_id = std::u8string { value.rule_id };
                    pending.item.expected_marker = marker;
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

            // 판정이 서로 겹치면(같은 노드, 바깥과 안쪽) 바깥 것만 남겨 합계를 두 번 세지 않는다.
            std::vector<bool> seen_positions(classes.verdicts.size(), false);
            for (std::size_t index { 0 }; index < candidates.size(); ++index)
            {
                bool covered { false };
                for (std::size_t other { 0 }; other < candidates.size() && !covered; ++other)
                {
                    if (other == index)
                        continue;
                    const std::wstring& key { candidates[index].key };
                    const std::wstring& other_key { candidates[other].key };
                    covered = (key == other_key && other < index)
                        || is_strictly_under(key, other_key);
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
}
