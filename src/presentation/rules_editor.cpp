#include "presentation/rules_editor.h"

#include "domain/size_format.h"
#include "presentation/path_text.h"
#include "presentation/workspace_view_model.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <initializer_list>
#include <iterator>
#include <unordered_set>
#include <utility>

namespace wsc {
    namespace {
        // 맞은 노드 가운데 다른 맞은 노드의 안쪽이 아닌 것만 센다. 판정은 맞은 곳에서 멈추므로 바깥 하나가 "한 곳"이다.
        [[nodiscard]] std::size_t count_outermost(const scan_result& result, const std::vector<node_index>& matched)
        {
            const std::unordered_set<node_index> set { matched.begin(), matched.end() };
            std::size_t count { 0 };
            for (const node_index node : matched)
            {
                bool nested { false };
                for (node_index cursor { node < result.nodes.size() ? result.nodes[node].parent : no_node }; cursor != no_node && cursor < result.nodes.size(); cursor = result.nodes[cursor].parent)
                {
                    if (set.contains(cursor))
                    {
                        nested = true;
                        break;
                    }
                }
                if (nested == false)
                    ++count;
            }
            return count;
        }

        // 기본 규칙 표의 설명이다(시안 RulesBuiltin, docs/design/generator/rules.py BUILTIN). 카탈로그 요약은 했다체라 따로 둔다.
        struct builtin_description
        {
            std::u8string_view id {};
            std::u8string_view text {};
        };

        constexpr std::array<builtin_description, 19> builtin_descriptions {
            builtin_description { u8"CM-01", u8"CMakeCache.txt와 CMakeFiles/가 있고 캐시의 위치·소스 루트가 실제와 맞는 폴더" }
            , builtin_description { u8"CM-02", u8"CMAKE_HOME_DIRECTORY의 소스 루트가 없어 다시 빌드할 수 없는 빌드 트리" }
            , builtin_description { u8"CM-03", u8"CMAKE_CACHEFILE_DIR이 실제 위치와 달라 CMake가 다시 쓰지 않는 빌드 트리" }
            , builtin_description { u8"CM-04", u8"소스 폴더 안에서 구성한 빌드 — 통째로 지우면 소스가 사라지므로 보호합니다" }
            , builtin_description { u8"CM-06", u8"build·out 같은 이름의 마커 없는 폴더 아래 — 이름만으로는 알 수 없어 검토로 둡니다" }
            , builtin_description { u8"CM-07", u8"빌드 트리의 CMAKE_INSTALL_PREFIX가 가리키는 작업 영역 안 폴더" }
            , builtin_description { u8"CM-11", u8"빌드 트리 안 _deps/ — 네트워크에서 다시 받습니다" }
            , builtin_description { u8"CM-12", u8"빌드 트리 안 vcpkg_installed/ — 네트워크에서 다시 받습니다" }
            , builtin_description { u8"VS-01", u8".vs/ 아래의 IntelliSense 데이터베이스와 색인" }
            , builtin_description { u8"VS-03", u8"Visual Studio가 다시 만드는 캐시 폴더 — 사용자 설정 파일이 있으면 검토로 낮춥니다" }
            , builtin_description { u8"VS-04", u8"VS2010~2013의 ipch/ 폴더" }
            , builtin_description { u8"VS-07", u8"<플랫폼>\\<구성> 모양의 OutDir — MSBuild 마커가 없으면 검토로 낮춥니다" }
            , builtin_description { u8"VS-08", u8"Debug·Release 모양의 IntDir·OutDir — MSBuild 마커가 없으면 검토로 낮춥니다" }
            , builtin_description { u8"OT-08", u8"같은 이름의 .json 고정 파일을 둔 *-prep 폴더 — 패키지 스크립트로 다시 받습니다" }
            , builtin_description { u8"OT-09", u8"__pycache__/ — 실행하면 저절로 다시 생깁니다" }
            , builtin_description { u8"PR-01", u8".git과 그 안 — 절대 대상이 아닙니다" }
            , builtin_description { u8"PR-02", u8"서브모듈·worktree·중첩 저장소 — 상위를 통째로 지우지 못하게 막습니다" }
            , builtin_description { u8"PR-05", u8"정션·심볼릭 링크 — 따라가지 않고, 크기에 넣지 않고, 대상을 지우지 않습니다" }
            , builtin_description { u8"PR-07", u8"열린 작업 영역 루트와 각 빌드 트리의 소스 루트" }
        };

        [[nodiscard]] std::u8string normalized_path(std::u8string_view path)
        {
            std::u8string text { path };
            std::ranges::replace(text, u8'/', u8'\\');
            while (text.size() > 3 && text.back() == u8'\\')
                text.pop_back();
            return text;
        }

        [[nodiscard]] std::u8string join_path(const std::u8string& root, const std::u8string& relative)
        {
            if (relative.empty())
                return root;
            if (root.empty() == false && root.back() == u8'\\')
                return root + relative;
            return root + u8"\\" + relative;
        }

        // 루트 아래 상대 경로다. 루트 자신이거나 바깥이면 비어 있다.
        [[nodiscard]] std::u8string relative_under(const std::u8string& chosen, const std::u8string& root)
        {
            if (is_path_under(to_wide(chosen), to_wide(root)) == false)
                return {};
            std::size_t start { root.size() };
            while (start < chosen.size() && chosen[start] == u8'\\')
                ++start;
            return start >= chosen.size() ? std::u8string {} : chosen.substr(start);
        }

        [[nodiscard]] bool same_path(const std::u8string& left, const std::u8string& right)
        {
            const std::wstring a { to_wide(normalized_path(left)) };
            const std::wstring b { to_wide(normalized_path(right)) };
            return is_path_under(a, b) && is_path_under(b, a);
        }

        // 미리 보기 계산 한 번이 쓰는 문맥이다. 노드 → 그 노드를 품은 작업 영역 이름(폴더 열기)을 한 번 센다.
        class preview_context
        {
        public:
            preview_context(const scan_result& result, const classification& draft, const size_basis basis)
                : result_ { result }
                , draft_ { draft }
                , basis_ { basis }
                , root_ { to_utf8(result.root_path) }
            {
                if (draft.mode != open_mode::folder_of_workspaces)
                    return;
                for (const discovered_workspace& workspace : draft.workspaces)
                {
                    const std::u8string relative { node_relative_path(result, workspace.node) };
                    workspace_nodes_.insert(workspace.node);
                    workspace_roots_.push_back(join_path(root_, relative));
                }
            }

            [[nodiscard]] std::uint64_t bytes(const node_index node) const noexcept
            {
                return node < result_.nodes.size() ? node_bytes(result_.nodes[node], basis_) : 0;
            }

            // 줄에 보일 경로다. 폴더 열기면 품은 작업 영역의 이름을 앞에 두고 그 아래 경로를 쓴다.
            [[nodiscard]] std::u8string display_path(const node_index node) const
            {
                const std::u8string relative { node_relative_path(result_, node) };
                if (workspace_nodes_.empty())
                    return relative;
                for (node_index cursor { node }; cursor != no_node && cursor < result_.nodes.size(); cursor = result_.nodes[cursor].parent)
                {
                    if (workspace_nodes_.contains(cursor) == false)
                        continue;
                    const std::u8string prefix { node_relative_path(result_, cursor) };
                    std::u8string rest { relative.size() > prefix.size() ? relative.substr(prefix.size() + 1) : std::u8string {} };
                    return result_.nodes[cursor].name + u8" › " + rest;
                }
                return relative;
            }

            [[nodiscard]] rules_preview_row row(const node_index node, const rules_preview_mark mark, std::u8string tag, std::u8string tooltip) const
            {
                rules_preview_row value {};
                value.key = node_relative_path(result_, node);
                value.path = display_path(node);
                value.bytes = bytes(node);
                value.directory = result_.nodes[node].is_directory();
                value.mark = mark;
                value.tag = std::move(tag);
                value.tooltip = tooltip.empty() ? value.path : std::move(tooltip);
                return value;
            }

            // 범위(workspace)가 이 판정에 쓰이는가. 조건은 판정 루트(연 곳, 폴더 열기면 찾은 작업 영역)와 같을 때만,
            // 예외는 그 경로가 연 곳 안이거나 연 곳을 품을 때 쓰인다(user_rules.h).
            [[nodiscard]] bool scope_applies(const std::u8string& workspace, const bool exclusion) const
            {
                if (workspace.empty())
                    return true;
                if (exclusion)
                {
                    const std::wstring scope { to_wide(workspace) };
                    return is_path_under(scope, result_.root_path) || is_path_under(result_.root_path, scope);
                }
                if (workspace_roots_.empty())
                    return same_path(workspace, root_);
                return std::ranges::any_of(workspace_roots_, [&workspace](const std::u8string& root) { return same_path(workspace, root); });
            }

            [[nodiscard]] const verdict* verdict_at(const node_index node) const noexcept
            {
                if (node >= draft_.node_verdicts.size() || draft_.node_verdicts[node] < 0)
                    return nullptr;
                return &draft_.verdicts[static_cast<std::size_t>(draft_.node_verdicts[node])];
            }

        private:
            const scan_result& result_;
            const classification& draft_;
            size_basis basis_ { size_basis::allocated };
            std::u8string root_ {};
            std::unordered_set<node_index> workspace_nodes_ {};
            std::vector<std::u8string> workspace_roots_ {};
        };

        void add_row(rules_preview_group_view& group, rules_preview_row row)
        {
            ++group.count;
            group.bytes += row.bytes;
            if (group.rows.size() < rules_preview_row_limit)
                group.rows.push_back(std::move(row));
        }

        void count_match(rules_item_preview& item, const rules_preview_row& row)
        {
            ++item.count;
            item.bytes += row.bytes;
            if (row.directory)
                ++item.directories;
            else
                ++item.files;
        }

        [[nodiscard]] std::u8string rule_name_of(const user_rule_set& rules, const std::u8string_view id)
        {
            if (const user_artifact_rule* const rule { find_user_rule(rules, id) }; rule != nullptr)
                return rule_display_name(*rule);
            if (const artifact_rule* const builtin { find_rule(id) }; builtin != nullptr)
                return std::u8string { builtin->name };
            return {};
        }

        // "다른 규칙이 먼저입니다" 줄의 오른쪽 글과 툴팁이다(design.md 미리 보기 묶음).
        [[nodiscard]] std::pair<std::u8string, std::u8string> other_rule_text(const user_rule_set& rules, const std::u8string& id, const bool inside)
        {
            const std::u8string name { rule_name_of(rules, id) };
            const bool user { id.starts_with(u8"US-") };
            const bool exclusion { id.starts_with(u8"EX-") };
            const artifact_rule* const builtin { find_rule(id) };
            const bool guard { builtin != nullptr && builtin->base_confidence == confidence::protected_ };
            if (inside)
            {
                const std::u8string owner { user ? u8"조건 " + id : u8"기본 규칙 " + id };
                return { id + u8" 안", owner + u8"이 판정한 후보 안입니다. 그 후보에 이미 들어 있습니다" };
            }
            if (user)
                return { id + u8" 먼저", u8"목록에서 위에 있는 조건 " + id + (name.empty() ? std::u8string {} : u8"(" + name + u8")") + u8"이 먼저 잡았습니다" };
            if (exclusion)
                return { u8"예외 " + id, u8"예외 " + id + u8"이 보호합니다" };
            if (guard)
                return { u8"보호 " + id, u8"보호 규칙 " + id + (name.empty() ? std::u8string {} : u8"(" + name + u8")") + u8"이 막습니다" };
            return { id, u8"기본 규칙 " + id + (name.empty() ? std::u8string {} : u8"(" + name + u8")") + u8"이 먼저 판정했습니다" };
        }

        [[nodiscard]] std::u8string suspect_tooltip(const verdict& value)
        {
            std::u8string names {};
            for (const std::u8string& name : value.handwritten_names)
            {
                if (names.empty() == false)
                    names += u8", ";
                names += name;
            }
            return u8"손으로 쓴 파일이 의심됩니다" + (names.empty() ? std::u8string {} : u8": " + names) + u8" — 처음부터 체크하지 않습니다. 한 행씩 확인하세요";
        }

        [[nodiscard]] rules_item_preview preview_rule(
            const preview_context& context
            , const scan_result& result
            , const classification& draft
            , const classify_options& options
            , const user_artifact_rule& rule
            , const std::stop_token& cancel
        )
        {
            rules_item_preview item {};
            item.out_of_scope = context.scope_applies(rule.workspace, false) == false;
            const std::vector<node_index> matched { user_rule_matches(result, rule, options.mode, cancel) };
            item.reach = matched.size();
            const std::vector<rule_preview_entry> entries { group_rule_preview(draft, rule.id, matched) };

            rules_preview_group_view fresh { .kind = rules_preview_group_kind::fresh, .title = u8"새로 후보가 됩니다", .trailing = u8"처음 체크" };
            rules_preview_group_view guess { .kind = rules_preview_group_kind::guess, .title = u8"짐작 판정을 대신합니다", .trailing = u8"처음 체크" };
            rules_preview_group_view other { .kind = rules_preview_group_kind::other_rule, .title = u8"다른 규칙이 먼저입니다", .dim = true };
            rules_preview_group_view idle { .kind = rules_preview_group_kind::idle, .title = u8"판정하지 않습니다", .dim = true };
            std::uint64_t taken_bytes { 0 };
            for (const rule_preview_entry& entry : entries)
            {
                if (entry.group == rule_preview_group::inside_own_candidate)
                    continue;
                if (entry.group == rule_preview_group::new_candidate || entry.group == rule_preview_group::replaces_guess)
                {
                    const verdict* const value { entry.verdict_index < draft.verdicts.size() ? &draft.verdicts[entry.verdict_index] : nullptr };
                    const bool suspect { value != nullptr && value->handwritten_suspect };
                    rules_preview_mark mark { entry.default_checked ? rules_preview_mark::checked : rules_preview_mark::unchecked };
                    std::u8string tag { entry.default_checked ? u8"체크" : u8"체크 안 함" };
                    std::u8string tooltip {};
                    if (suspect)
                    {
                        mark = rules_preview_mark::suspect;
                        tag = u8"수동 파일 의심";
                        tooltip = suspect_tooltip(*value);
                        ++item.suspects;
                    }
                    if (entry.group == rule_preview_group::replaces_guess)
                    {
                        const std::u8string name { rule_name_of(options.user_rules, entry.rule_id) };
                        tag = entry.rule_id + u8" 대신";
                        tooltip = u8"기본 규칙 " + entry.rule_id + (name.empty() ? std::u8string {} : u8"(" + name + u8")") + u8"의 짐작보다 산출물 조건이 앞섭니다"
                            + (suspect ? u8" — " + suspect_tooltip(*value) : std::u8string {});
                    }
                    rules_preview_row row { context.row(entry.node, mark, std::move(tag), std::move(tooltip)) };
                    count_match(item, row);
                    taken_bytes += row.bytes;
                    add_row(entry.group == rule_preview_group::replaces_guess ? guess : fresh, std::move(row));
                    continue;
                }
                if (entry.group == rule_preview_group::other_rule_first)
                {
                    auto [tag, tooltip] { other_rule_text(options.user_rules, entry.rule_id, entry.inside) };
                    rules_preview_row row { context.row(entry.node, rules_preview_mark::other_rule, std::move(tag), std::move(tooltip)) };
                    count_match(item, row);
                    add_row(other, std::move(row));
                    continue;
                }
                rules_preview_row row {
                    context.row(entry.node, rules_preview_mark::other_rule, u8"판정 없음"
                        , u8"프로젝트 정의·설정 파일이거나 경계 안이라 판정하지 않습니다. 지울 대상이 되지 않습니다"
                    )
                };
                count_match(item, row);
                add_row(idle, std::move(row));
            }
            if (item.bytes > 0)
                item.fraction = static_cast<double>(taken_bytes) / static_cast<double>(item.bytes);
            for (rules_preview_group_view* group : { &fresh, &guess, &other, &idle })
            {
                if (group->count > 0)
                    item.groups.push_back(std::move(*group));
            }
            if (item.count == 0 && item.out_of_scope == false)
                item.note = u8"이 작업 영역에서는 아무것도 잡지 않습니다. 다른 작업 영역에서는 맞을 수 있습니다.";
            return item;
        }

        [[nodiscard]] bool under_any(const scan_result& result, node_index node, const std::unordered_set<node_index>& roots)
        {
            for (; node != no_node && node < result.nodes.size(); node = result.nodes[node].parent)
            {
                if (roots.contains(node))
                    return true;
            }
            return false;
        }

        [[nodiscard]] rules_item_preview preview_exclusion(
            const preview_context& context
            , const scan_result& result
            , const classification& draft
            , const rules_preview_input& input
            , const classify_options& options
            , const user_exclusion& exclusion
            , const std::stop_token& cancel
        )
        {
            rules_item_preview item {};
            item.out_of_scope = context.scope_applies(exclusion.workspace, true) == false;
            const std::vector<node_index> matched { user_exclusion_matches(result, exclusion, options.mode, cancel) };

            rules_preview_group_view guarded { .kind = rules_preview_group_kind::guarded, .title = u8"보호합니다" };
            rules_preview_group_view other { .kind = rules_preview_group_kind::other_rule, .title = u8"다른 규칙이 먼저입니다", .dim = true };
            std::unordered_set<node_index> protected_nodes {};
            for (const node_index node : matched)
            {
                const verdict* const value { context.verdict_at(node) };
                if (value != nullptr && value->rule_id == exclusion.id)
                {
                    // 같은 예외가 이미 보호한 곳의 안쪽은 바깥 줄에 들어 있다.
                    if (value->node != node)
                        continue;
                    protected_nodes.insert(node);
                    rules_preview_row row { context.row(node, rules_preview_mark::protect, u8"보호", {}) };
                    count_match(item, row);
                    add_row(guarded, std::move(row));
                    continue;
                }
                if (value != nullptr && value->grade == confidence::protected_)
                {
                    auto [tag, tooltip] { other_rule_text(options.user_rules, value->rule_id, false) };
                    rules_preview_row row { context.row(node, rules_preview_mark::other_rule, std::move(tag), std::move(tooltip)) };
                    count_match(item, row);
                    add_row(other, std::move(row));
                }
            }

            // 이 예외를 품고 나눠 지우는 후보다. 지우는 양에서 빠지는 것은 그 안의 보호한 곳이다.
            rules_preview_group_view split { .kind = rules_preview_group_kind::split, .title = u8"이 예외를 품은 후보", .unit = u8"개" };
            std::uint64_t kept_bytes { 0 };
            for (const verdict& value : draft.verdicts)
            {
                if (value.unit != delete_unit_kind::split || value.grade == confidence::protected_)
                    continue;
                std::uint64_t kept { 0 };
                for (const node_index blocker : value.blockers)
                {
                    if (protected_nodes.contains(blocker))
                        kept += context.bytes(blocker);
                }
                if (kept == 0)
                    continue;
                kept_bytes += kept;
                const std::u8string pattern { exclusion.pattern };
                add_row(split, context.row(value.node, rules_preview_mark::split, u8"나눠 지움"
                    , pattern + std::u8string { object_particle(pattern) } + u8" 남기고 나머지를 여러 단위로 나눠 휴지통으로 보냅니다"
                ));
            }

            // 저장된 판정에서 후보였는데 이 예외 안이라 빠지는 곳이다.
            rules_preview_group_view released { .kind = rules_preview_group_kind::released, .title = u8"후보에서 빠집니다", .unit = u8"개", .dim = true };
            std::size_t released_checks { 0 };
            if (input.saved != nullptr && protected_nodes.empty() == false)
            {
                for (const verdict& value : input.saved->verdicts)
                {
                    if (value.grade == confidence::protected_ || under_any(result, value.node, protected_nodes) == false)
                        continue;
                    rules_preview_row row {
                        context.row(value.node, rules_preview_mark::released, u8"후보 아님"
                            , u8"저장된 규칙에서는 " + value.rule_id + u8" 후보였습니다. 이 예외 안이라 후보에서 빠집니다"
                        )
                    };
                    if (input.checked.contains(row.key))
                        ++released_checks;
                    add_row(released, std::move(row));
                }
            }

            if (split.count > 0)
                item.note = u8"지우는 양은 " + format_bytes(kept_bytes) + u8" 줄어듭니다. 체크는 그대로 남습니다.";
            if (released_checks > 0)
                item.note += (item.note.empty() ? std::u8string {} : std::u8string { u8" " }) + u8"체크 " + format_count(released_checks) + u8"개가 풀립니다.";
            for (rules_preview_group_view* group : { &guarded, &split, &released, &other })
            {
                if (group->count > 0)
                    item.groups.push_back(std::move(*group));
            }
            return item;
        }

        [[nodiscard]] std::vector<std::u8string> sorted_ids(std::vector<std::u8string> ids)
        {
            std::ranges::sort(ids);
            ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
            return ids;
        }

        // 남은 id끼리의 순서다. 새것·지운 것은 빼고 견준다.
        template <typename item_type>
        [[nodiscard]] bool order_changed(const std::vector<item_type>& saved, const std::vector<item_type>& draft)
        {
            std::vector<std::u8string> left {};
            std::vector<std::u8string> right {};
            for (const item_type& item : saved)
            {
                if (std::ranges::any_of(draft, [&item](const item_type& other) { return other.id == item.id; }))
                    left.push_back(item.id);
            }
            for (const item_type& item : draft)
            {
                if (std::ranges::any_of(saved, [&item](const item_type& other) { return other.id == item.id; }))
                    right.push_back(item.id);
            }
            return left != right;
        }

        template <typename item_type>
        [[nodiscard]] std::size_t item_changes(const std::vector<item_type>& saved, const std::vector<item_type>& draft)
        {
            std::size_t count { 0 };
            for (const item_type& item : draft)
            {
                const auto found { std::ranges::find_if(saved, [&item](const item_type& other) { return other.id == item.id; }) };
                if (found == saved.end() || *found != item)
                    ++count;
            }
            for (const item_type& item : saved)
            {
                if (std::ranges::none_of(draft, [&item](const item_type& other) { return other.id == item.id; }))
                    ++count;
            }
            if (order_changed(saved, draft))
                ++count;
            return count;
        }
    }

    quick_rule_counts count_quick_rule(const scan_result& result, const quick_count_request& request, const std::stop_token cancel)
    {
        quick_rule_counts counts {};
        if (request.exclusion)
        {
            user_exclusion probe {};
            probe.kind = user_match_kind::relative_path;
            probe.pattern = request.relative;
            probe.workspace = request.workspace;
            counts.this_count = count_outermost(result, user_exclusion_matches(result, probe, request.mode, cancel));
            probe.kind = request.same_kind;
            probe.pattern = request.leaf;
            probe.workspace.clear();
            counts.same_count = count_outermost(result, user_exclusion_matches(result, probe, request.mode, cancel));
            return counts;
        }
        user_artifact_rule probe {};
        probe.kind = user_match_kind::relative_path;
        probe.pattern = request.relative;
        probe.workspace = request.workspace;
        counts.this_count = count_outermost(result, user_rule_matches(result, probe, request.mode, cancel));
        probe.kind = request.same_kind;
        probe.pattern = request.leaf;
        probe.workspace.clear();
        counts.same_count = count_outermost(result, user_rule_matches(result, probe, request.mode, cancel));
        return counts;
    }

    rules_preview_result compute_rules_preview(const rules_preview_input& input, const read_text_file& read_file, const std::stop_token cancel)
    {
        rules_preview_result out {};
        out.result = input.result;
        if (input.result == nullptr || input.result->nodes.empty())
            return out;
        const scan_result& result { *input.result };
        // 대화상자가 열자마자 보일 "N곳"을 먼저 센다.
        if (input.quick_counts.has_value())
            out.quick_counts = count_quick_rule(result, *input.quick_counts, cancel);
        out.counts_only = input.counts_only;
        if (input.counts_only || cancel.stop_requested())
            return out;
        classify_options options { input.options };
        options.mode = effective_open_mode(result, options.mode);
        const classification draft { classify(result, options, read_file, cancel) };
        if (cancel.stop_requested())
            return out;
        const preview_context context { result, draft, input.basis };

        for (const verdict& value : draft.verdicts)
        {
            if (find_rule(value.rule_id) == nullptr)
                continue;
            rules_builtin_count& count { out.builtin[value.rule_id] };
            ++count.count;
            count.bytes += context.bytes(value.node);
        }
        // "*"가 맞는 곳의 수다(종류·범위마다 한 번 센다). 조건이 거의 모든 곳에 맞는지 견줄 모수다.
        //  - 같은 걸음(user_rule_matches)으로 세므로 .git 안처럼 판정이 내려가지 않는 곳은 모수에도 들지 않는다.
        std::map<std::pair<user_match_kind, std::u8string>, std::size_t> populations {};
        const auto population = [&](const user_artifact_rule& rule)
        {
            const user_match_kind kind { rule.kind == user_match_kind::contains_file ? user_match_kind::folder_name : rule.kind };
            const auto key { std::pair { kind, rule.workspace } };
            if (const auto found { populations.find(key) }; found != populations.end())
                return found->second;
            user_artifact_rule probe {};
            probe.id = u8"US-0";
            probe.kind = kind;
            probe.pattern = kind == user_match_kind::relative_path ? u8"**" : u8"*";
            probe.workspace = rule.workspace;
            const std::size_t count { user_rule_matches(result, probe, options.mode, cancel).size() };
            populations.emplace(key, count);
            return count;
        };
        // 조건·예외마다 노드를 다시 걷는다. 사이마다 멈춤을 본다.
        for (const user_artifact_rule& rule : options.user_rules.rules)
        {
            if (cancel.stop_requested())
                return out;
            rules_item_preview item { preview_rule(context, result, draft, options, rule, cancel) };
            item.population = population(rule);
            out.items[rule.id] = std::move(item);
        }
        for (const user_exclusion& exclusion : options.user_rules.exclusions)
        {
            if (cancel.stop_requested())
                return out;
            out.items[exclusion.id] = preview_exclusion(context, result, draft, input, options, exclusion, cancel);
        }
        return out;
    }

    bool same_disabled_rules(const std::vector<std::u8string>& left, const std::vector<std::u8string>& right)
    {
        return sorted_ids(left) == sorted_ids(right);
    }

    std::size_t count_rule_changes(const user_rule_set& saved, const user_rule_set& draft)
    {
        std::size_t count { item_changes(saved.rules, draft.rules) + item_changes(saved.exclusions, draft.exclusions) };
        const std::vector<std::u8string> before { sorted_ids(saved.disabled_rules) };
        const std::vector<std::u8string> after { sorted_ids(draft.disabled_rules) };
        std::vector<std::u8string> difference {};
        std::ranges::set_symmetric_difference(before, after, std::back_inserter(difference));
        return count + difference.size();
    }

    bool rules_reordered(const user_rule_set& saved, const user_rule_set& draft)
    {
        return order_changed(saved.rules, draft.rules);
    }

    bool rule_item_dirty(const user_rule_set& saved, const user_rule_set& draft, const std::u8string_view id)
    {
        if (const user_artifact_rule* const rule { find_user_rule(draft, id) }; rule != nullptr)
        {
            const user_artifact_rule* const before { find_user_rule(saved, id) };
            return before == nullptr || *before != *rule;
        }
        if (const user_exclusion* const exclusion { find_user_exclusion(draft, id) }; exclusion != nullptr)
        {
            const user_exclusion* const before { find_user_exclusion(saved, id) };
            return before == nullptr || *before != *exclusion;
        }
        return false;
    }

    std::u8string pattern_error(const user_match_kind kind, const std::u8string_view pattern, const bool exclusion)
    {
        if (pattern.find_first_not_of(u8" \t") == std::u8string_view::npos)
            return u8"패턴을 입력해 주세요";
        const bool name_kind { kind != user_match_kind::relative_path };
        if (name_kind && pattern.find_first_of(u8"\\/") != std::u8string_view::npos)
            return u8"이름에는 \\ 를 쓸 수 없습니다";
        if (name_kind == false)
        {
            const bool absolute { pattern.find(u8':') != std::u8string_view::npos || pattern.starts_with(u8"\\") || pattern.starts_with(u8"/") };
            // 예외는 절대 경로 하나를 보호할 수 있다(user_exclusion::pattern). 조건은 작업 영역 기준이어야 한다.
            if (absolute && exclusion == false)
                return u8"작업 영역 기준 상대 경로로 써 주세요";
        }
        // ".." 조각은 작업 영역 밖을 가리킨다.
        std::size_t start { 0 };
        while (start <= pattern.size())
        {
            const std::size_t end { std::min(pattern.find_first_of(u8"\\/", start), pattern.size()) };
            if (pattern.substr(start, end - start) == u8"..")
                return u8"..은 쓸 수 없습니다";
            start = end + 1;
        }
        return {};
    }

    bool pattern_matches_everything(const std::u8string_view pattern) noexcept
    {
        return pattern.empty() == false
            && pattern.find_first_not_of(u8"*\\/") == std::u8string_view::npos;
    }

    bool pattern_matches_most(const rules_item_preview& item) noexcept
    {
        constexpr std::size_t minimum_population { 5 };
        return item.population >= minimum_population
            && item.reach * 2 > item.population
            ;
    }

    std::u8string broad_pattern_warning(const user_match_kind kind, const std::u8string_view pattern, const rules_item_preview& item)
    {
        if (pattern_matches_most(item) == false && (pattern_matches_everything(pattern) == false || item.reach == 0))
            return {};
        const std::u8string_view noun { kind == user_match_kind::file_name ? u8"파일" : (kind == user_match_kind::relative_path ? u8"항목" : u8"폴더") };
        const std::u8string_view subject { kind == user_match_kind::file_name ? u8"파일이" : (kind == user_match_kind::relative_path ? u8"항목이" : u8"폴더가") };
        if (item.reach >= item.population)
            return u8"모든 " + std::u8string { subject } + u8" 맞습니다 — " + format_count(item.reach) + u8"곳";
        return std::u8string { noun } + u8" 대부분이 맞습니다 — " + format_count(item.population) + u8"곳 가운데 " + format_count(item.reach) + u8"곳";
    }

    std::optional<std::u8string> relative_under(const std::u8string_view pattern, const std::u8string_view root)
    {
        // 앞뒤 공백·따옴표는 탐색기 "경로 복사"가 붙인다("C:\ws\out\gen"). 떼고 본다.
        std::u8string_view text { pattern };
        while (text.empty() == false && (text.front() == u8' ' || text.front() == u8'"'))
            text.remove_prefix(1);
        while (text.empty() == false && (text.back() == u8' ' || text.back() == u8'"'))
            text.remove_suffix(1);
        if (root.empty() || text.size() < 3)
            return std::nullopt;
        // 드라이브 경로("C:\…"), UNC("\\server\share\…"), 긴 경로 접두("\\?\C:\…", "\\?\UNC\server\…")를 받는다.
        // "."·".." 마디는 접은 뒤 견준다 — "C:\ws\sub\..\out"이 "sub\..\out"(오류)이 되거나 "C:\ws\.\out"이
        // ".\out"(아무것에도 맞지 않음)이 되지 않게 한다.
        const auto plain = [](std::wstring value)
        {
            std::ranges::replace(value, L'/', L'\\');
            if (value.starts_with(L"\\\\?\\UNC\\"))
                value = L"\\\\" + value.substr(8);
            else if (value.starts_with(L"\\\\?\\"))
                value = value.substr(4);
            return value;
        };
        std::wstring path { plain(to_wide(text)) };
        const bool drive { path.size() >= 3 && path[1] == L':' && path[2] == L'\\' };
        const bool unc { path.starts_with(L"\\\\") && path.size() > 2 && path[2] != L'\\' };
        if (drive == false && unc == false)
            return std::nullopt;
        path = std::filesystem::path { path }.lexically_normal().native();
        std::wstring base { std::filesystem::path { plain(to_wide(root)) }.lexically_normal().native() };
        while (base.empty() == false && base.back() == L'\\')
            base.pop_back();
        if (path.size() <= base.size() + 1 || is_path_under(path, base) == false)
            return std::nullopt;
        std::wstring rest { path.substr(base.size()) };
        std::ranges::replace(rest, L'/', L'\\');
        while (rest.empty() == false && rest.front() == L'\\')
            rest.erase(rest.begin());
        while (rest.empty() == false && rest.back() == L'\\')
            rest.pop_back();
        if (rest.empty())
            return std::nullopt;
        return to_utf8(rest);
    }

    std::u8string duplicate_rule_of(const user_rule_set& draft, const std::u8string_view id)
    {
        const user_artifact_rule* const rule { find_user_rule(draft, id) };
        if (rule == nullptr || rule->pattern.empty())
            return {};
        for (const user_artifact_rule& other : draft.rules)
        {
            if (other.id == id)
                break;
            if (other.kind == rule->kind && other.workspace == rule->workspace && match_wildcard(other.pattern, rule->pattern, false) && match_wildcard(rule->pattern, other.pattern, false))
                return other.id;
        }
        return {};
    }

    std::size_t count_pattern_errors(const user_rule_set& draft, std::u8string* const first, const std::u8string_view skip)
    {
        std::size_t count { 0 };
        for (const user_artifact_rule& rule : draft.rules)
        {
            if ((skip.empty() == false && rule.id == skip) || pattern_error(rule.kind, rule.pattern, false).empty())
                continue;
            if (count == 0 && first != nullptr)
                *first = rule.id;
            ++count;
        }
        for (const user_exclusion& exclusion : draft.exclusions)
        {
            if ((skip.empty() == false && exclusion.id == skip) || pattern_error(exclusion.kind, exclusion.pattern, true).empty())
                continue;
            if (count == 0 && first != nullptr)
                *first = exclusion.id;
            ++count;
        }
        return count;
    }

    std::u8string rules_unshown_error_id(const rules_editor_state& editor)
    {
        std::u8string_view id {};
        user_match_kind kind { user_match_kind::folder_name };
        std::u8string_view pattern {};
        bool exclusion { false };
        if (editor.tab == rules_tab::conditions)
        {
            const user_artifact_rule* const rule { find_user_rule(editor.draft, editor.selected_rule) };
            if (rule == nullptr)
                return {};
            id = rule->id;
            kind = rule->kind;
            pattern = rule->pattern;
        }
        else if (editor.tab == rules_tab::exclusions)
        {
            const auto found { std::ranges::find(editor.draft.exclusions, editor.selected_exclusion, &user_exclusion::id) };
            if (found == editor.draft.exclusions.end())
                return {};
            id = found->id;
            kind = found->kind;
            pattern = found->pattern;
            exclusion = true;
        }
        else
        {
            return {};
        }
        const bool hidden { pattern.empty() ? editor.reveal_errors == false : editor.pattern_checked == false };
        if (hidden == false || pattern_error(kind, pattern, exclusion).empty())
            return {};
        return std::u8string { id };
    }

    std::u8string rule_display_name(const user_artifact_rule& rule)
    {
        if (rule.name.empty() == false)
            return rule.name;
        if (rule.pattern.empty() == false)
            return rule.pattern;
        return rule.id;
    }

    std::u8string_view object_particle(const std::u8string_view word) noexcept
    {
        // 끝 글자가 받침으로 끝나면 "을", 아니면 "를"이다. 숫자는 읽는 소리(영·일·삼·육·칠·팔은 받침)로 가른다.
        // 영문·기호로 끝나면 "를"이다(대부분 모음으로 읽힌다).
        if (word.empty())
            return u8"를";
        std::size_t start { word.size() - 1 };
        while (start > 0 && (static_cast<unsigned char>(word[start]) & 0xC0u) == 0x80u)
            --start;
        const auto lead { static_cast<unsigned char>(word[start]) };
        if (lead < 0x80u)
        {
            switch (lead)
            {
            case '0':
            case '1':
            case '3':
            case '6':
            case '7':
            case '8':
                return u8"을";
            default:
                return u8"를";
            }
        }
        if ((lead & 0xF0u) != 0xE0u || word.size() - start != 3)
            return u8"를";
        const char32_t code {
            static_cast<char32_t>((lead & 0x0Fu) << 12u)
            | static_cast<char32_t>((static_cast<unsigned char>(word[start + 1]) & 0x3Fu) << 6u)
            | static_cast<char32_t>(static_cast<unsigned char>(word[start + 2]) & 0x3Fu)
        };
        if (code < 0xAC00u || code > 0xD7A3u)
            return u8"를";
        return (code - 0xAC00u) % 28u == 0 ? u8"를" : u8"을";
    }

    std::u8string rules_footer_text(const user_rule_set& saved, const user_rule_set& draft, const rules_tab tab, const std::u8string_view skip)
    {
        const std::u8string_view lock_suffix { u8" 보호(P) 규칙은 끌 수 없습니다." };
        const auto finish = [tab, lock_suffix](std::u8string text)
        {
            if (tab == rules_tab::builtin)
                text += lock_suffix;
            return text;
        };

        std::u8string first {};
        if (const std::size_t errors { count_pattern_errors(draft, &first, skip) }; errors > 0)
        {
            // 조건은 이름(없으면 ID)으로, 예외는 이름이 없어 ID로 말한다.
            const user_artifact_rule* const rule { find_user_rule(draft, first) };
            const std::u8string name { rule != nullptr && rule->name.empty() == false ? rule->name : first };
            return finish(u8"고칠 곳이 " + format_count(errors) + u8"개 있습니다 — " + name + u8"의 패턴");
        }
        const std::size_t changes { count_rule_changes(saved, draft) };
        if (changes == 0)
            return finish(u8"바꾼 내용이 없습니다.");
        const std::u8string head { u8"저장하지 않은 변경 " + format_count(changes) + u8"개 — " };
        if (changes == 1 && rules_reordered(saved, draft))
            return finish(head + u8"조건의 순서를 바꿨습니다. 저장하면 다시 판정합니다.");
        if (changes == 1 && tab == rules_tab::builtin && same_disabled_rules(saved.disabled_rules, draft.disabled_rules) == false)
        {
            // 하나만 켜거나 껐다. 그 규칙을 이름으로 말한다("CM-07 설치 위치를 껐습니다").
            std::vector<std::u8string> difference {};
            const std::vector<std::u8string> before { sorted_ids(saved.disabled_rules) };
            const std::vector<std::u8string> after { sorted_ids(draft.disabled_rules) };
            std::ranges::set_symmetric_difference(before, after, std::back_inserter(difference));
            if (difference.size() == 1)
            {
                const std::u8string& id { difference.front() };
                const artifact_rule* const rule { find_rule(id) };
                const bool off { std::ranges::find(after, id) != after.end() };
                const std::u8string name { rule != nullptr ? id + u8" " + std::u8string { rule->name } : id };
                return finish(head + name + std::u8string { object_particle(name) } + (off ? u8" 껐습니다." : u8" 켰습니다."));
            }
        }
        return finish(head + u8"저장하면 다시 판정합니다. 다시 스캔하지 않습니다.");
    }

    user_rule_set without_blank_new_items(const user_rule_set& saved, const user_rule_set& draft)
    {
        user_rule_set kept { draft };
        std::erase_if(kept.rules, [&saved](const user_artifact_rule& rule)
        {
            return rule.pattern.empty() && rule.name.empty() && find_user_rule(saved, rule.id) == nullptr;
        });
        std::erase_if(kept.exclusions, [&saved](const user_exclusion& exclusion)
        {
            return exclusion.pattern.empty() && exclusion.note.empty() && find_user_exclusion(saved, exclusion.id) == nullptr;
        });
        return kept;
    }

    std::u8string fresh_rule_id(const user_rule_set& saved, const rules_editor_state& editor)
    {
        user_rule_set ids {};
        for (const user_artifact_rule& rule : editor.draft.rules)
            ids.rules.push_back({ .id = rule.id });
        for (const user_artifact_rule& rule : saved.rules)
            ids.rules.push_back({ .id = rule.id });
        if (editor.deleted.has_value() && editor.deleted->rule.has_value())
            ids.rules.push_back({ .id = editor.deleted->rule->id });
        return next_user_rule_id(ids);
    }

    std::u8string fresh_exclusion_id(const user_rule_set& saved, const rules_editor_state& editor)
    {
        user_rule_set ids {};
        for (const user_exclusion& exclusion : editor.draft.exclusions)
            ids.exclusions.push_back({ .id = exclusion.id });
        for (const user_exclusion& exclusion : saved.exclusions)
            ids.exclusions.push_back({ .id = exclusion.id });
        if (editor.deleted.has_value() && editor.deleted->exclusion.has_value())
            ids.exclusions.push_back({ .id = editor.deleted->exclusion->id });
        return next_user_exclusion_id(ids);
    }

    bool move_user_rule(user_rule_set& draft, const std::u8string_view id, const int delta)
    {
        const auto found { std::ranges::find_if(draft.rules, [id](const user_artifact_rule& rule) { return rule.id == id; }) };
        if (found == draft.rules.end() || delta == 0)
            return false;
        const std::ptrdiff_t index { found - draft.rules.begin() };
        const std::ptrdiff_t target { index + (delta < 0 ? -1 : 1) };
        if (target < 0 || target >= static_cast<std::ptrdiff_t>(draft.rules.size()))
            return false;
        std::swap(draft.rules[static_cast<std::size_t>(index)], draft.rules[static_cast<std::size_t>(target)]);
        return true;
    }

    relative_pick pick_relative_path(const std::u8string_view chosen, const std::u8string_view opened, const open_mode mode, const scan_result* const result, const classification* const classes)
    {
        const std::u8string path { normalized_path(chosen) };
        const std::u8string root { normalized_path(opened) };
        if (path.empty() || root.empty())
            return {};
        if (mode == open_mode::folder_of_workspaces && result != nullptr && classes != nullptr)
        {
            for (const discovered_workspace& workspace : classes->workspaces)
            {
                const std::u8string workspace_root { join_path(root, node_relative_path(*result, workspace.node)) };
                if (std::u8string relative { relative_under(path, workspace_root) }; relative.empty() == false)
                    return { .ok = true, .pattern = std::move(relative), .workspace = workspace_root };
            }
        }
        std::u8string relative { relative_under(path, root) };
        if (relative.empty())
            return {};
        return { .ok = true, .pattern = std::move(relative), .workspace = root };
    }

    std::u8string_view builtin_rule_description(const std::u8string_view id) noexcept
    {
        for (const builtin_description& entry : builtin_descriptions)
        {
            if (entry.id == id)
                return entry.text;
        }
        return {};
    }

    bool builtin_rule_is_guess(const std::u8string_view id) noexcept
    {
        return user_rule_overrides_builtin(id);
    }

    const std::vector<std::u8string>& builtin_rule_ids()
    {
        static const std::vector<std::u8string> ids {
            []()
            {
                std::vector<std::u8string> list {};
                for (const builtin_description& entry : builtin_descriptions)
                    list.emplace_back(entry.id);
                return list;
            }()
        };
        return ids;
    }

    rules_summary summarize_rules(const user_rule_set& rules)
    {
        rules_summary summary {};
        summary.conditions = rules.rules.size();
        summary.conditions_off = static_cast<std::size_t>(std::ranges::count_if(rules.rules, [](const user_artifact_rule& rule) { return rule.enabled == false; }));
        summary.exclusions = rules.exclusions.size();
        summary.exclusions_off = static_cast<std::size_t>(std::ranges::count_if(rules.exclusions, [](const user_exclusion& item) { return item.enabled == false; }));
        for (const std::u8string& id : builtin_rule_ids())
        {
            ++summary.builtin;
            if (can_disable_builtin_rule(id) == false)
                continue;
            ++summary.builtin_switchable;
            if (std::ranges::find(rules.disabled_rules, id) != rules.disabled_rules.end())
                ++summary.builtin_off;
        }
        return summary;
    }
}
