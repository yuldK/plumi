#pragma once

// 분류기 테스트가 함께 쓰는 손 트리 도구다. 판정 규칙·사용자 조건·폴더 열기 테스트가 같은 가짜 스캔 트리와
// 같은 불변식 검사를 쓰게 해, 한쪽에서 고친 불변식이 다른 쪽에서 빠지지 않게 한다.

#include "test_support.h"

#include "domain/artifact_model.h"
#include "domain/classifier.h"
#include "domain/scan_model.h"
#include "domain/user_rules.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wsc::classifier_test {
    // 손으로 짓는 가짜 스캔 트리다. 스캐너가 세우는 것과 같은 모양(자식 구간·크기 롤업·할당 크기
    // 내림차순 정렬)을 만들어 분류기가 실제 결과와 같은 입력을 받게 한다.
    class tree_builder
    {
    public:
        explicit tree_builder(std::wstring root_path)
        {
            result_.root_path = std::move(root_path);
            scan_node root {};
            root.flags = node_flag::directory;
            result_.nodes.push_back(std::move(root));
            children_.emplace_back();
        }

        node_index directory(const node_index parent, const std::u8string_view name, const std::uint32_t flags = 0)
        {
            return add(parent, name, flags | node_flag::directory, 0);
        }

        node_index file(const node_index parent, const std::u8string_view name, const std::uint64_t bytes = 4096)
        {
            return add(parent, name, 0, bytes);
        }

        // 재분석 지점 폴더다. 스캐너처럼 크기 0, 자식 없음으로 둔다.
        node_index link(const node_index parent, const std::u8string_view name)
        {
            return add(parent, name, node_flag::directory | node_flag::reparse_point, 0);
        }

        void set_flags(const node_index index, const std::uint32_t flags)
        {
            result_.nodes[index].flags |= flags;
        }

        [[nodiscard]] scan_result build()
        {
            roll_up(0);
            result_.child_indices.clear();
            for (std::size_t index { 0 }; index < result_.nodes.size(); ++index)
            {
                std::vector<node_index> list { children_[index] };
                std::sort(list.begin(), list.end(), [&](const node_index a, const node_index b)
                {
                    if (result_.nodes[a].allocated_bytes != result_.nodes[b].allocated_bytes)
                        return result_.nodes[a].allocated_bytes > result_.nodes[b].allocated_bytes;
                    return result_.nodes[a].name < result_.nodes[b].name;
                });
                result_.nodes[index].first_child = static_cast<std::uint32_t>(result_.child_indices.size());
                result_.nodes[index].child_count = static_cast<std::uint32_t>(list.size());
                result_.child_indices.insert(result_.child_indices.end(), list.begin(), list.end());
            }
            return result_;
        }

    private:
        node_index add(const node_index parent, const std::u8string_view name, const std::uint32_t flags, const std::uint64_t bytes)
        {
            scan_node value {};
            value.parent = parent;
            value.name = std::u8string { name };
            value.flags = flags;
            value.logical_bytes = bytes;
            value.allocated_bytes = bytes;
            const auto index { static_cast<node_index>(result_.nodes.size()) };
            result_.nodes.push_back(std::move(value));
            children_.emplace_back();
            children_[parent].push_back(index);
            // 스캐너는 .git을 만나면 부모에 표식을 세운다.
            if (name == u8".git")
                result_.nodes[parent].flags |= node_flag::has_git_marker;
            return index;
        }

        void roll_up(const node_index index)
        {
            scan_node& value { result_.nodes[index] };
            if (!value.is_directory())
                return;
            std::uint64_t total { 0 };
            for (const node_index child : children_[index])
            {
                roll_up(child);
                const scan_node& child_node { result_.nodes[child] };
                total += child_node.allocated_bytes;
                if (child_node.has(node_flag::reparse_point)
                    || child_node.has(node_flag::contains_reparse_point))
                    result_.nodes[index].flags |= node_flag::contains_reparse_point;
                if (child_node.has(node_flag::has_git_marker)
                    || child_node.has(node_flag::contains_git_marker))
                    result_.nodes[index].flags |= node_flag::contains_git_marker;
            }
            result_.nodes[index].allocated_bytes = total;
            result_.nodes[index].logical_bytes = total;
        }

        scan_result result_ {};
        std::vector<std::vector<node_index>> children_ {};
    };

    // 경로 → 내용 표로 read_text_file을 흉내 낸다. 경로는 same_path로 찾아 대소문자·구분자 차이를 견딘다.
    class fake_files
    {
    public:
        void add(std::wstring path, std::string content)
        {
            files_.emplace_back(std::move(path), std::move(content));
        }

        [[nodiscard]] read_text_file reader() const
        {
            return [this](const std::wstring& path) -> std::optional<std::string>
            {
                for (const auto& [stored_path, content] : files_)
                {
                    if (same_path(stored_path, path))
                        return content;
                }
                return std::nullopt;
            };
        }

    private:
        std::vector<std::pair<std::wstring, std::string>> files_ {};
    };

    // 설치 위치(CM-07) 기본값은 일부러 트리에 없는 폴더를 가리킨다. 설치 위치를 보는 테스트만 실재 폴더를 넘긴다.
    [[nodiscard]] inline std::string make_cache(
        const std::string_view home
        , const std::string_view cache_directory
        , const std::string_view install_prefix = "C:/ws/proj/bin"
    )
    {
        std::string text {};
        text += "# This is the CMakeCache file.\r\n";
        text += "// Install path prefix\r\n";
        text += "CMAKE_INSTALL_PREFIX:PATH=";
        text += install_prefix;
        text += "\r\n\r\n";
        text += "CMAKE_CACHEFILE_DIR:INTERNAL=";
        text += cache_directory;
        text += "\r\n";
        text += "CMAKE_GENERATOR:INTERNAL=Visual Studio 18 2026\r\n";
        text += "CMAKE_HOME_DIRECTORY:INTERNAL=";
        text += home;
        text += "\r\n";
        return text;
    }

    inline constexpr std::uint32_t cmake_tree_flags { node_flag::has_cmake_cache | node_flag::has_cmake_files };

    [[nodiscard]] inline const verdict* find_verdict(const classification& output, const node_index node)
    {
        for (const verdict& value : output.verdicts)
        {
            if (value.node == node)
                return &value;
        }
        return nullptr;
    }

    // 이름으로 자식 노드를 찾는다. 없으면 no_node다.
    [[nodiscard]] inline node_index tree_child(const scan_result& result, const node_index parent, const std::u8string_view name)
    {
        const scan_node& node { result.nodes[parent] };
        for (std::uint32_t position { 0 }; position < node.child_count; ++position)
        {
            const node_index child { result.child(node, position) };
            if (result.nodes[child].name == name)
                return child;
        }
        return no_node;
    }

    [[nodiscard]] inline bool has_evidence(const verdict& value, const std::u8string_view part)
    {
        return std::any_of(value.evidence.begin(), value.evidence.end(), [&](const std::u8string& line)
        {
            return line.find(part) != std::u8string::npos;
        });
    }

    [[nodiscard]] inline bool contains(const std::vector<node_index>& list, const node_index value)
    {
        return std::find(list.begin(), list.end(), value) != list.end();
    }

    [[nodiscard]] inline bool is_ancestor_or_self(const scan_result& result, const node_index ancestor, node_index index)
    {
        for (; index != no_node; index = result.nodes[index].parent)
        {
            if (index == ancestor)
                return true;
        }
        return false;
    }

    // 모든 판정에 공통인 불변식이다: 표 순서, 노드 → 판정 색인, 규칙 ID와 근거, 보호와 후보의 관계.
    // 사용자 조건·예외(US-…, EX-…)는 카탈로그에 없으므로 넘겨받은 규칙 묶음에서 찾는다.
    inline void check_invariants(const scan_result& result, const classification& output, const user_rule_set& rules = {})
    {
        WSC_CHECK_EQ(result.nodes.size(), output.node_classes.size());
        WSC_CHECK_EQ(result.nodes.size(), output.node_verdicts.size());
        for (std::size_t position { 1 }; position < output.verdicts.size(); ++position)
        {
            WSC_CHECK(result.nodes[output.verdicts[position - 1].node].allocated_bytes
                >= result.nodes[output.verdicts[position].node].allocated_bytes
            );
        }
        for (std::size_t index { 0 }; index < output.node_verdicts.size(); ++index)
        {
            const std::int32_t slot { output.node_verdicts[index] };
            if (slot < 0)
            {
                WSC_CHECK(output.node_classes[index] == display_class::other);
                continue;
            }
            WSC_CHECK(static_cast<std::size_t>(slot) < output.verdicts.size());
            const verdict& value { output.verdicts[static_cast<std::size_t>(slot)] };
            WSC_CHECK(is_ancestor_or_self(result, value.node, static_cast<node_index>(index)));
            WSC_CHECK(output.node_classes[index] == display_class_of(value));
        }
        for (const verdict& value : output.verdicts)
        {
            WSC_CHECK(!value.rule_id.empty());
            // 수동 파일 의심 표시가 선 판정은 처음부터 체크되지 않는다. 기본 체크·되돌리기·다시 판정이 의심 행을 고르지 않는 근거다.
            WSC_CHECK(!(value.handwritten_suspect && value.default_checked));
            WSC_CHECK(!(value.manual_only && value.default_checked));
            WSC_CHECK(value.handwritten_names.size() <= 5);
            const artifact_rule* const rule { find_rule(value.rule_id) };
            if (rule != nullptr)
                WSC_CHECK(rule->id == value.rule_id);
            else if (value.rule_id.starts_with(u8"EX-"))
                WSC_CHECK(find_user_exclusion(rules, value.rule_id) != nullptr && value.grade == confidence::protected_);
            else
                WSC_CHECK(find_user_rule(rules, value.rule_id) != nullptr && value.grade != confidence::protected_);
            WSC_CHECK(!value.evidence.empty());
            if (value.grade == confidence::protected_)
            {
                WSC_CHECK(!value.default_checked);
                WSC_CHECK(value.unit == delete_unit_kind::none);
            }

            // 같은 노드에 판정이 둘 생기지 않는다.
            const auto same_node {
                std::count_if(output.verdicts.begin(), output.verdicts.end(), [&](const verdict& other)
                {
                    return other.node == value.node;
                })
            };
            WSC_CHECK_EQ(1, static_cast<int>(same_node));

            // 후보는 사용자 예외 안에 생기지 않고, 예외를 품은 후보는 그 노드를 삭제 단위로 내놓지 않는다.
            if (value.grade == confidence::protected_)
                continue;
            for (const verdict& other : output.verdicts)
            {
                if (!other.rule_id.starts_with(u8"EX-"))
                    continue;
                WSC_CHECK(!is_ancestor_or_self(result, other.node, value.node));
                for (const node_index unit : value.split_units)
                    WSC_CHECK(!is_ancestor_or_self(result, unit, other.node));
                if (is_ancestor_or_self(result, value.node, other.node))
                    WSC_CHECK(value.unit != delete_unit_kind::whole);
            }
            // 폴더 열기에서 찾은 작업 영역 루트와 그 조상에는 후보가 서지 않는다.
            for (const discovered_workspace& workspace : output.workspaces)
                WSC_CHECK(!is_ancestor_or_self(result, value.node, workspace.node));
        }
        for (std::size_t position { 1 }; position < output.workspaces.size(); ++position)
        {
            WSC_CHECK(result.nodes[output.workspaces[position - 1].node].allocated_bytes
                >= result.nodes[output.workspaces[position].node].allocated_bytes
            );
        }
    }
}
