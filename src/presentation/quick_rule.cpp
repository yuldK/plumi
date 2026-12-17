#include "presentation/quick_rule.h"

#include "domain/classifier.h"
#include "domain/size_format.h"
#include "domain/text_catalog.h"
#include "presentation/app_state.h"
#include "presentation/path_text.h"
#include "presentation/workspace_groups.h"
#include "presentation/workspace_view_model.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        [[nodiscard]] const verdict* covering_verdict(const classification& classes, const node_index node) noexcept
        {
            if (node >= classes.node_verdicts.size() || classes.node_verdicts[node] < 0)
                return nullptr;
            const auto index { static_cast<std::size_t>(classes.node_verdicts[node]) };
            return index < classes.verdicts.size() ? &classes.verdicts[index] : nullptr;
        }

        [[nodiscard]] user_match_kind name_kind(const quick_rule_state& quick) noexcept
        {
            return quick.directory ? user_match_kind::folder_name : user_match_kind::file_name;
        }

        // 지금 판정을 한 조각 글로 쓴다("지금 판정 없음(기타)", "지금 검토 A(CM-06 짐작)").
        [[nodiscard]] std::u8string judgment_text(const quick_rule_state& quick)
        {
            switch (quick.target_state)
            {
            case quick_rule_target_state::none:
                return tr(u8"quick.no_verdict");
            case quick_rule_target_state::protected_:
                return tr(u8"quick.protected", { { u8"rule", quick.verdict_rule } });
            case quick_rule_target_state::inside_candidate:
                return tr(u8"quick.inside", { { u8"path", quick.covering }, { u8"rule", quick.verdict_rule } });
            case quick_rule_target_state::candidate:
                break;
            }
            const bool guess { user_rule_overrides_builtin(quick.verdict_rule) };
            return tr(u8"quick.candidate", { { u8"category", quick.verdict_class }, { u8"grade", confidence_letter(quick.verdict_grade) }, { u8"rule", quick.verdict_rule }, { u8"estimate", guess ? tr(u8"quick.estimate") : std::u8string {} } });
        }

        [[nodiscard]] const rules_preview_group_view* group_of(const rules_item_preview& item, const rules_preview_group_kind kind) noexcept
        {
            const auto found { std::ranges::find_if(item.groups, [kind](const rules_preview_group_view& group) { return group.kind == kind; }) };
            return found == item.groups.end() ? nullptr : &*found;
        }

        [[nodiscard]] std::size_t count_of(const rules_item_preview& item, const rules_preview_group_kind kind) noexcept
        {
            const rules_preview_group_view* const group { group_of(item, kind) };
            return group != nullptr ? group->count : 0;
        }

        void append_piece(std::u8string& text, const std::u8string& piece)
        {
            if (text.empty() == false)
                text += u8" · ";
            text += piece;
        }
    }

    std::optional<quick_rule_state> make_quick_rule(const app_state& state, const quick_rule_kind kind, const quick_rule_choice choice, std::u8string* const error)
    {
        const auto fail = [error](std::u8string_view text) -> std::optional<quick_rule_state>
        {
            if (error != nullptr)
                *error = std::u8string { text };
            return std::nullopt;
        };
        if (state.result == nullptr || state.classes == nullptr || state.selected.empty())
            return fail(tr(u8"quick.choose_folder"));
        const scan_result& result { *state.result };
        const classification& classes { *state.classes };
        const node_index node { find_node_by_relative_path(result, state.selected) };
        if (node == no_node || node == 0 || node >= result.nodes.size())
            return fail(tr(u8"quick.choose_folder"));

        quick_rule_state quick {};
        quick.kind = kind;
        quick.target = state.selected;
        quick.absolute = to_utf8(node_absolute_path(result, node));
        // 예외는 메뉴의 예외 폴더 추가·규칙·예외 관리의 폴더 고르기와 같은 판단으로 받는다(밖 폴더는 지킬 것이 없다).
        const relative_pick pick {
            kind == quick_rule_kind::exclusion
                ? exclusion_pick(state, quick.absolute)
                : pick_relative_path(quick.absolute, state.workspace_path, state.mode, &result, &classes)
        };
        if (pick.ok == false)
            return fail(kind == quick_rule_kind::exclusion ? exclusion_outside_text() : std::u8string_view { tr(u8"quick.choose_folder") });
        quick.workspace = pick.workspace;
        quick.scope_locked = kind == quick_rule_kind::exclusion && exclusion_scope_locked(state, pick.workspace);
        quick.relative = pick.pattern;
        const scan_node& item { result.nodes[node] };
        quick.leaf = item.name;
        quick.directory = item.is_directory();
        quick.checked = state.checked.contains(state.selected);
        if (classes.mode == open_mode::folder_of_workspaces && classes.workspaces.empty() == false)
        {
            // 작업 영역 루트 자신은 판정하지 않으므로 안이 아니다. 부모부터 위로 찾는다.
            quick.outside_workspaces = true;
            for (node_index cursor { item.parent }; cursor != no_node && cursor < result.nodes.size(); cursor = result.nodes[cursor].parent)
            {
                if (std::ranges::any_of(classes.workspaces, [cursor](const discovered_workspace& workspace) { return workspace.node == cursor; }))
                {
                    quick.outside_workspaces = false;
                    break;
                }
            }
        }

        if (const verdict* const value { covering_verdict(classes, node) }; value != nullptr)
        {
            quick.verdict_rule = value->rule_id;
            quick.verdict_grade = value->grade;
            quick.verdict_cost = value->cost;
            quick.verdict_class = std::u8string { display_class_name(display_class_of(*value)) };
            if (value->grade == confidence::protected_)
                quick.target_state = quick_rule_target_state::protected_;
            else if (value->node == node)
                quick.target_state = quick_rule_target_state::candidate;
            else
            {
                quick.target_state = quick_rule_target_state::inside_candidate;
                quick.covering = node_relative_path(result, value->node);
            }
        }

        quick.facts = format_bytes(node_bytes(item, state.settings.basis));
        if (quick.directory)
            quick.facts += tr(u8"quick.file_count", { { u8"count", format_count(item.file_count) } });
        // 예외 대화상자는 지금 판정을 배지로 보인다(시안). 산출물 쪽은 덧글로 말한다.
        if (kind == quick_rule_kind::artifact)
            quick.facts += u8" · " + judgment_text(quick);

        // 선택지마다 맞는 곳의 수("N곳")는 여기서 세지 않는다. 노드 전체를 네 번 걸어 큰 폴더에서 창이 멈칫하므로 미리 보기
        // 작업 스레드가 센다(`quick_rule_count_request`, 결과는 `counts_ready`).
        quick.item_id = kind == quick_rule_kind::artifact ? next_user_rule_id(state.settings.user_rules) : next_user_exclusion_id(state.settings.user_rules);

        quick.choice = quick_rule_choice::this_folder;
        quick.this_workspace = true;
        quick_rule_choice first { kind == quick_rule_kind::exclusion && choice == quick_rule_choice::custom ? quick_rule_choice::this_folder : choice };
        if (quick_rule_outside(quick) && first == quick_rule_choice::this_folder)
            first = quick_rule_choice::same_name;
        set_quick_choice(quick, first);
        return quick;
    }

    quick_count_request quick_rule_count_request(const quick_rule_state& quick, const open_mode mode)
    {
        // "이 폴더만"은 이 작업 영역, "같은 이름 모두"는 모든 작업 영역 범위로 센다(각 선택지의 기본 범위).
        quick_count_request request {};
        request.exclusion = quick.kind == quick_rule_kind::exclusion;
        request.workspace = quick.workspace;
        request.relative = quick.relative;
        request.same_kind = request.exclusion ? user_match_kind::folder_name : name_kind(quick);
        request.leaf = quick.leaf;
        request.mode = mode;
        return request;
    }

    void set_quick_choice(quick_rule_state& quick, const quick_rule_choice choice)
    {
        if (choice == quick_rule_choice::custom && quick.choice != quick_rule_choice::custom)
        {
            // 고르는 순간 직전 선택지의 종류·패턴으로 채운다(design.md). 고쳐 쓰는 출발점이다.
            quick.custom_kind = quick_rule_match_kind(quick);
            const std::u8string pattern { quick_rule_pattern(quick) };
            quick.pattern = {};
            quick.pattern.text = pattern;
            quick.pattern.caret = pattern.size();
            quick.pattern.anchor = pattern.size();
        }
        quick.choice = choice;
        if (quick.scope_touched == false && choice != quick_rule_choice::custom)
            quick.this_workspace = choice == quick_rule_choice::this_folder;
        if (quick_rule_outside(quick))
            quick.this_workspace = false;
        if (quick.scope_locked)
            quick.this_workspace = true;
        ++quick.revision;
    }

    bool quick_rule_has_typed(const quick_rule_state& quick) noexcept
    {
        return quick.name.text.empty() == false
            || quick.note.text.empty() == false
            || quick.choice == quick_rule_choice::custom
            ;
    }

    bool quick_rule_outside(const quick_rule_state& quick) noexcept
    {
        return quick.kind == quick_rule_kind::artifact && quick.outside_workspaces;
    }

    user_match_kind quick_rule_match_kind(const quick_rule_state& quick) noexcept
    {
        switch (quick.choice)
        {
        case quick_rule_choice::this_folder:
            return user_match_kind::relative_path;
        case quick_rule_choice::same_name:
            return quick.kind == quick_rule_kind::exclusion ? user_match_kind::folder_name : name_kind(quick);
        case quick_rule_choice::custom:
            return quick.custom_kind;
        }
        return user_match_kind::relative_path;
    }

    std::u8string quick_rule_pattern(const quick_rule_state& quick)
    {
        switch (quick.choice)
        {
        case quick_rule_choice::this_folder:
            return quick.relative;
        case quick_rule_choice::same_name:
            return quick.leaf;
        case quick_rule_choice::custom:
            return quick.pattern.text;
        }
        return {};
    }

    std::u8string quick_rule_error(const quick_rule_state& quick)
    {
        // 꺼진 선택지도 UIA·낡은 frame으로 올 수 있다. 어디에도 맞지 않는 조건을 만들지 않는다.
        if (quick_rule_outside(quick) && (quick.choice == quick_rule_choice::this_folder || quick.this_workspace))
            return tr(u8"quick.workspace_only");
        const std::u8string pattern { quick_rule_pattern(quick) };
        std::u8string error { pattern_error(quick_rule_match_kind(quick), pattern, quick.kind == quick_rule_kind::exclusion) };
        if (error.empty() && pattern_matches_everything(pattern))
            error = tr(u8"quick.too_broad");
        return error;
    }

    user_artifact_rule quick_rule_condition(const quick_rule_state& quick)
    {
        user_artifact_rule rule {};
        rule.id = quick.item_id;
        rule.name = quick.name.text;
        rule.kind = quick_rule_match_kind(quick);
        rule.pattern = quick_rule_pattern(quick);
        // 분류는 묻지 않는다(design.md). 바꾸려면 "자세히 편집…"으로 간다.
        rule.category = artifact_category::intermediate;
        rule.grade = quick.grade;
        rule.cost = quick.cost;
        rule.default_checked = quick.default_checked;
        rule.workspace = quick.this_workspace ? quick.workspace : std::u8string {};
        return rule;
    }

    user_exclusion quick_rule_exclusion(const quick_rule_state& quick)
    {
        user_exclusion exclusion {};
        exclusion.id = quick.item_id;
        exclusion.kind = quick_rule_match_kind(quick);
        exclusion.pattern = quick_rule_pattern(quick);
        // 묶인 범위는 낡은 frame·UIA로 범위가 풀려 와도 연 폴더에 둔다(scope_locked).
        exclusion.workspace = quick.this_workspace || quick.scope_locked ? quick.workspace : std::u8string {};
        exclusion.note = quick.note.text;
        return exclusion;
    }

    user_rule_set quick_rule_applied(const user_rule_set& saved, const quick_rule_state& quick)
    {
        user_rule_set next { saved };
        if (quick.kind == quick_rule_kind::artifact)
            next.rules.push_back(quick_rule_condition(quick));
        else
            next.exclusions.push_back(quick_rule_exclusion(quick));
        return next;
    }

    std::u8string quick_rule_broad_warning(const quick_rule_state& quick)
    {
        if (quick.kind != quick_rule_kind::artifact || quick.choice != quick_rule_choice::custom || quick_rule_error(quick).empty() == false)
            return {};
        if (quick.preview == nullptr || quick.preview_revision != quick.revision)
            return {};
        const auto found { quick.preview->items.find(quick.item_id) };
        if (found == quick.preview->items.end())
            return {};
        return broad_pattern_warning(quick.custom_kind, quick.pattern.text, found->second);
    }

    quick_rule_preview_line quick_rule_preview_text(const quick_rule_state& quick)
    {
        quick_rule_preview_line line {};
        if (quick_rule_error(quick).empty() == false)
        {
            line.headline = tr(u8"quick.invalid");
            line.warning = true;
            return line;
        }
        if (quick.preview == nullptr || quick.preview_revision != quick.revision)
        {
            line.headline = tr(u8"quick.counting");
            line.pending = true;
            return line;
        }
        const auto found { quick.preview->items.find(quick.item_id) };
        if (found == quick.preview->items.end())
        {
            line.headline = tr(u8"quick.empty");
            line.warning = true;
            return line;
        }
        const rules_item_preview& item { found->second };
        if (quick.kind == quick_rule_kind::artifact)
        {
            if (item.count == 0)
            {
                line.headline = tr(u8"quick.empty");
                line.warning = true;
                return line;
            }
            const bool files { quick_rule_match_kind(quick) == user_match_kind::file_name };
            line.headline = files
                ? tr(u8"quick.matching_files", { { u8"count", format_count(item.count) }, { u8"size", format_bytes(item.bytes) } })
                : tr(u8"quick.matching_folders", { { u8"count", format_count(item.count) }, { u8"size", format_bytes(item.bytes) } })
            ;
            // 0곳인 조각은 뺀다. 짐작을 대신하는 곳은 새 후보와 다른 규칙 사이에 선다(design.md).
            const std::size_t fresh { count_of(item, rules_preview_group_kind::fresh) };
            const std::size_t guess { count_of(item, rules_preview_group_kind::guess) };
            const std::size_t other { count_of(item, rules_preview_group_kind::other_rule) };
            const std::size_t idle { count_of(item, rules_preview_group_kind::idle) };
            if (fresh > 0)
                append_piece(line.detail, tr(u8"quick.count_fresh", { { u8"count", format_count(fresh) } }));
            if (guess > 0)
                append_piece(line.detail, tr(u8"quick.count_guess", { { u8"count", format_count(guess) } }));
            if (other > 0)
                append_piece(line.detail, tr(u8"quick.count_other", { { u8"count", format_count(other) } }));
            if (idle > 0)
                append_piece(line.detail, tr(u8"quick.count_idle", { { u8"count", format_count(idle) } }));
            return line;
        }
        const rules_preview_group_view* const guarded { group_of(item, rules_preview_group_kind::guarded) };
        if (guarded == nullptr || guarded->count == 0)
        {
            line.headline = count_of(item, rules_preview_group_kind::other_rule) > 0 ? tr(u8"quick.already_protected") : tr(u8"quick.empty");
            line.warning = true;
            return line;
        }
        line.headline = tr(u8"quick.protected_folders", { { u8"count", format_count(guarded->count) }, { u8"size", format_bytes(guarded->bytes) } });
        if (const std::size_t released { count_of(item, rules_preview_group_kind::released) }; released > 0)
            append_piece(line.detail, tr(u8"quick.count_released", { { u8"count", format_count(released) } }));
        if (const std::size_t split { count_of(item, rules_preview_group_kind::split) }; split > 0)
            append_piece(line.detail, tr(u8"quick.count_split", { { u8"count", format_count(split) } }));
        return line;
    }

    std::optional<quick_rule_notice> quick_rule_notice_of(const quick_rule_state& quick)
    {
        switch (quick.target_state)
        {
        case quick_rule_target_state::candidate:
            return quick_rule_notice {
                .title = tr(u8"quick.no_longer_candidate")
                , .body = (quick.checked ? std::u8string { tr(u8"quick.unchecked") } : std::u8string {})
                    + tr(u8"quick.protection")
            };
        case quick_rule_target_state::inside_candidate:
            return quick_rule_notice {
                .title = tr(u8"quick.split_cleanup", { { u8"path", quick.covering } })
                , .body = tr(u8"quick.remains")
                , .title_path = quick.covering
            };
        case quick_rule_target_state::none:
        case quick_rule_target_state::protected_:
            break;
        }
        return std::nullopt;
    }

    std::u8string quick_rule_saved_text(const quick_rule_state& quick)
    {
        if (quick.kind == quick_rule_kind::artifact)
            return tr(u8"quick.created", { { u8"id", quick.item_id } });
        return tr(u8"quick.excluded", { { u8"pattern", quick_rule_pattern(quick) } });
    }
}
