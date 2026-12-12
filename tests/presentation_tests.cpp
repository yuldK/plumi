#include "test_support.h"

#include "application/null_advisor.h"
#include "presentation/treemap_model.h"
#include "presentation/ui/treemap_element.h"

#include "luil/ui/ui_tree.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <set>
#include <stop_token>
#include <string>
#include <vector>

namespace wsc {
    namespace {
        // 부모가 앞에 오는 노드 목록에서 폴더 크기와 자식 목록(크기 내림차순)을 채운다.
        void finish_tree(scan_result& result)
        {
            for (std::size_t index { result.nodes.size() }; index-- > 1;)
                result.nodes[result.nodes[index].parent].allocated_bytes += result.nodes[index].allocated_bytes;

            std::vector<std::vector<node_index>> children(result.nodes.size());
            for (std::size_t index { 1 }; index < result.nodes.size(); ++index)
                children[result.nodes[index].parent].push_back(static_cast<node_index>(index));
            for (std::size_t index { 0 }; index < result.nodes.size(); ++index)
            {
                std::vector<node_index>& list { children[index] };
                std::ranges::sort(list, [&result](const node_index left, const node_index right)
                    {
                        const scan_node& a { result.nodes[left] };
                        const scan_node& b { result.nodes[right] };
                        if (a.allocated_bytes != b.allocated_bytes)
                            return a.allocated_bytes > b.allocated_bytes;
                        return a.name < b.name;
                    }
                );
                result.nodes[index].first_child = static_cast<std::uint32_t>(result.child_indices.size());
                result.nodes[index].child_count = static_cast<std::uint32_t>(list.size());
                result.child_indices.insert(result.child_indices.end(), list.begin(), list.end());
            }
        }

        // 칸이 많은 작업 영역을 손으로 세운다. 폴더 groups개 아래 파일 files개씩, 크기는 조금씩 다르다.
        [[nodiscard]] std::shared_ptr<scan_result> make_wide_tree(const std::size_t groups, const std::size_t files)
        {
            auto result { std::make_shared<scan_result>() };
            scan_node root {};
            root.name = u8"root";
            root.flags = node_flag::directory;
            result->nodes.push_back(root);
            for (std::size_t group = 0; group < groups; ++group)
            {
                scan_node directory {};
                directory.parent = 0;
                directory.name = u8"dir" + std::u8string(reinterpret_cast<const char8_t*>(std::to_string(group).c_str()));
                directory.flags = node_flag::directory;
                const node_index directory_index { static_cast<node_index>(result->nodes.size()) };
                result->nodes.push_back(directory);
                for (std::size_t file = 0; file < files; ++file)
                {
                    scan_node leaf {};
                    leaf.parent = directory_index;
                    leaf.name = u8"file" + std::u8string(reinterpret_cast<const char8_t*>(std::to_string(file).c_str()));
                    leaf.allocated_bytes = 4096 * (1 + (group * 7 + file * 13) % 97);
                    leaf.logical_bytes = leaf.allocated_bytes;
                    result->nodes.push_back(leaf);
                }
            }
            finish_tree(*result);
            return result;
        }


        [[nodiscard]] std::shared_ptr<classification> make_plain_classes(const scan_result& result)
        {
            auto classes { std::make_shared<classification>() };
            classes->node_classes.assign(result.nodes.size(), display_class::other);
            classes->node_verdicts.assign(result.nodes.size(), -1);
            return classes;
        }
    }

    WSC_TEST("presentation: treemap model owners are unique and capped")
    {
        const auto result { make_wide_tree(60, 60) };
        const auto classes { make_plain_classes(*result) };
        const auto model { build_treemap_model(*result, *classes, u8"", 1200.0f, 800.0f) };
        WSC_CHECK(model->cells.empty() == false);
        WSC_CHECK(model->cells.size() <= 1500);
        std::set<std::u8string> owners {};
        for (std::size_t index = 0; index < model->cells.size(); ++index)
        {
            const treemap_cell& cell { model->cells[index] };
            WSC_CHECK(owners.insert(cell.owner).second);
            WSC_CHECK(model->by_owner.at(cell.owner) == index);
            WSC_CHECK(cell.access_name.empty() == false);
            if (cell.tile.is_other)
                WSC_CHECK(cell.owner == treemap_other_owner(cell.key));
        }
    }

    WSC_TEST("presentation: treemap cache reuses the model until the key changes")
    {
        std::shared_ptr<const scan_result> result { make_wide_tree(10, 10) };
        std::shared_ptr<const classification> classes { make_plain_classes(*result) };
        treemap_cache cache {};
        const auto first { cache.get(result, classes, u8"", 800.0f, 600.0f) };
        // 배율을 나눈 크기의 반올림 오차는 같은 크기로 본다.
        WSC_CHECK(cache.get(result, classes, u8"", 800.2f, 600.0f) == first);
        WSC_CHECK(cache.get(result, classes, u8"", 820.0f, 600.0f) != first);
        WSC_CHECK(cache.get(result, classes, u8"dir1", 820.0f, 600.0f)->cells.front().key.starts_with(u8"dir1\\"));
        std::shared_ptr<const classification> other { make_plain_classes(*result) };
        const auto again { cache.get(result, classes, u8"", 800.0f, 600.0f) };
        WSC_CHECK(cache.get(result, other, u8"", 800.0f, 600.0f) != again);
    }

    WSC_TEST("presentation: treemap element hit test finds the deepest tile")
    {
        // 30 + 30×45 = 1,380칸이다. 칸 상한(1,500)을 넘으면 깊은 단계가 통째로 빠지므로 그 아래로 맞춘다.
        const auto result { make_wide_tree(30, 45) };
        const auto classes { make_plain_classes(*result) };
        const auto model { build_treemap_model(*result, *classes, u8"", 1200.0f, 800.0f) };
        WSC_CHECK(model->cells.size() > 1000);

        // frame마다 짓는 비용을 잰다. 칸 수천 개라도 요소 하나 + 얇은 칸 자식이라 짧아야 한다.
        constexpr int rounds { 20 };
        const auto started { std::chrono::steady_clock::now() };
        for (int round = 0; round < rounds; ++round)
        {
            treemap_view view {};
            view.model = model;
            view.selected = model->cells.back().key;
            auto element { std::make_unique<treemap_element>(std::move(view)) };
            static_cast<void>(luil::make_arranged_tree(std::move(element), { 0.0f, 0.0f, 1200.0f, 800.0f }, 1.0f));
        }
        const auto elapsed { std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() };
        std::fprintf(stdout, "  treemap element build+arrange: %zu tiles, %.2f ms/frame\n", model->cells.size(), elapsed / rounds);

        treemap_view view {};
        view.model = model;
        auto element { std::make_unique<treemap_element>(std::move(view)) };
        const treemap_element* const raw { element.get() };
        const luil::ui_tree tree { luil::make_arranged_tree(std::move(element), { 0.0f, 0.0f, 1200.0f, 800.0f }, 1.0f) };
        // 가장 깊은 칸(파일)의 가운데를 누르면 그 칸이 잡혀야 한다. 폴더 칸이 위에 그려져도 가로채지 않는다.
        for (const treemap_cell& cell : model->cells)
        {
            if (cell.tile.is_group || cell.tile.rect.width < 4.0f || cell.tile.rect.height < 4.0f)
                continue;
            const float x { cell.tile.rect.x + cell.tile.rect.width / 2.0f };
            const float y { cell.tile.rect.y + cell.tile.rect.height / 2.0f };
            const luil::ui_element* const hit { raw->hit_test(x, y) };
            WSC_CHECK(hit != nullptr && hit->id().owner == cell.owner);
            break;
        }
        WSC_CHECK(raw->accessibility().role == luil::access_role::list);
    }

    WSC_TEST("presentation: treemap keeps git metadata and artifact interiors closed")
    {
        // root > build > vs2026(C) > src > obj > a.obj, root > .git(PR-01) > objects > pack
        scan_result result {};
        const auto add { [&result](const node_index parent, const char8_t* name, const bool directory, const std::uint64_t bytes)
            {
                scan_node node {};
                node.parent = parent;
                node.name = name;
                node.flags = directory ? node_flag::directory : 0;
                node.allocated_bytes = bytes;
                node.logical_bytes = bytes;
                result.nodes.push_back(node);
                return static_cast<node_index>(result.nodes.size() - 1);
            }
        };
        const node_index root { add(no_node, u8"root", true, 0) };
        const node_index build { add(root, u8"build", true, 0) };
        const node_index vs { add(build, u8"vs2026", true, 0) };
        const node_index src { add(vs, u8"src", true, 0) };
        const node_index obj { add(src, u8"obj", true, 0) };
        const node_index object_file { add(obj, u8"a.obj", false, 400u << 20) };
        const node_index header_file { add(src, u8"b.pch", false, 200u << 20) };
        const node_index git { add(root, u8".git", true, 0) };
        const node_index objects { add(git, u8"objects", true, 0) };
        const node_index pack { add(objects, u8"pack", false, 300u << 20) };
        finish_tree(result);

        classification classes {};
        classes.node_classes.assign(result.nodes.size(), display_class::other);
        classes.node_verdicts.assign(result.nodes.size(), -1);
        verdict artifact {};
        artifact.node = vs;
        artifact.rule_id = u8"CM-01";
        // 다시 받아야 하는 후보다. 화면 분류는 의존성이지만 툴팁은 등급 낱말(후보)을 쓴다.
        artifact.grade = confidence::high;
        artifact.cost = regen_cost::r2_redownload;
        classes.verdicts.push_back(artifact);
        verdict metadata {};
        metadata.node = git;
        metadata.rule_id = u8"PR-01";
        metadata.grade = confidence::protected_;
        classes.verdicts.push_back(metadata);
        for (const node_index node : { vs, src, obj, object_file, header_file })
            classes.node_verdicts[node] = 0;
        for (const node_index node : { git, objects, pack })
            classes.node_verdicts[node] = 1;

        const auto model { build_treemap_model(result, classes, u8"", 1200.0f, 800.0f) };
        WSC_CHECK(model->by_owner.contains(u8"build\\vs2026"));
        // 툴팁 둘째 줄은 등급 낱말 + 글자다("후보(H)"). 화면 분류 이름("의존성(H)")과 섞지 않는다.
        const std::u8string& tooltip_class { model->cells[model->by_owner.at(u8"build\\vs2026")].tooltip_class };
        WSC_CHECK(tooltip_class.find(u8"후보(H)") != std::u8string::npos);
        WSC_CHECK(tooltip_class.find(u8"의존성(H)") == std::u8string::npos);
        // 산출물 안은 한 단계(src)만 보이고, 그 칸은 안을 펼치지 않는다.
        WSC_CHECK(model->by_owner.contains(u8"build\\vs2026\\src"));
        WSC_CHECK(model->by_owner.contains(u8"build\\vs2026\\src\\obj") == false);
        WSC_CHECK(model->cells[model->by_owner.at(u8"build\\vs2026\\src")].tile.is_group == false);
        // git 메타데이터는 한 칸이다.
        WSC_CHECK(model->by_owner.contains(u8".git"));
        WSC_CHECK(model->cells[model->by_owner.at(u8".git")].tile.is_group == false);
        WSC_CHECK(model->by_owner.contains(u8".git\\objects") == false);
        // 그 폴더로 확대하면 안이 보인다.
        const auto zoomed { build_treemap_model(result, classes, u8".git", 1200.0f, 800.0f) };
        WSC_CHECK(zoomed->by_owner.contains(u8".git\\objects"));
        static_cast<void>(pack);
    }

    WSC_TEST("application: null advisor reports that AI is off")
    {
        null_advisor advisor {};
        WSC_CHECK(advisor.available() == false);
        WSC_CHECK(advisor.name() == u8"사용 안 함");
        bool called { false };
        advisor.request({}, std::stop_token {}, [&called](const ai_result result)
            {
                called = true;
                WSC_CHECK(result.ok == false);
                WSC_CHECK(result.error.empty() == false);
            }
        );
        WSC_CHECK(called);
    }
}
