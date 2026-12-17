#include "test_support.h"
#include "classifier_test_tree.h"

#include "application/null_advisor.h"
#include "domain/classifier.h"
#include "infrastructure/win32/cleanup_locations.h"
#include "infrastructure/win32/marker_file_reader.h"
#include "infrastructure/win32/recycle_bin.h"
#include "infrastructure/win32/settings_store.h"
#include "infrastructure/win32/workspace_scanner.h"
#include "presentation/app_state.h"
#include "presentation/app_style.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/treemap_model.h"
#include "presentation/ui/treemap_element.h"
#include "presentation/views/artifact_table.h"
#include "presentation/views/delete_dialogs.h"
#include "presentation/views/detail_card.h"
#include "presentation/views/main_view.h"
#include "presentation/views/node_menu.h"
#include "presentation/views/result_card.h"
#include "presentation/views/toasts.h"
#include "presentation/views/view_parts.h"
#include "presentation/views/welcome_view.h"
#include "presentation/workspace_view_model.h"

#include "luil/theme/appearance.h"
#include "luil/theme/ui_style.h"
#include "luil/theme/ui_theme.h"
#include "luil/ui/commands.h"
#include "luil/ui/menu_bar_element.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"
#include "luil/ui/virtual_list_element.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <process.h>
#include <set>
#include <stop_token>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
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

        // 산출물·git 판정이 든 작은 작업 영역이다.
        // root > build > vs2026(CM-01) > src > obj > a.obj, root > .git(PR-01) > objects > pack
        struct closed_fixture
        {
            scan_result result {};
            classification classes {};
        };

        [[nodiscard]] closed_fixture make_closed_fixture()
        {
            closed_fixture fixture {};
            scan_result& result { fixture.result };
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
            const node_index second_object { add(obj, u8"b.obj", false, 150u << 20) };
            const node_index header_file { add(src, u8"b.pch", false, 200u << 20) };
            const node_index git { add(root, u8".git", true, 0) };
            const node_index objects { add(git, u8"objects", true, 0) };
            const node_index pack { add(objects, u8"pack", false, 300u << 20) };
            const node_index index_file { add(objects, u8"index", false, 100u << 20) };
            finish_tree(result);

            classification& classes { fixture.classes };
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
            for (const node_index node : { vs, src, obj, object_file, second_object, header_file })
                classes.node_verdicts[node] = 0;
            for (const node_index node : { git, objects, pack, index_file })
                classes.node_verdicts[node] = 1;
            return fixture;
        }

        // 후보 안에 FetchContent 클론이 든 작은 작업 영역이다(검토 2 M). 클론의 .git은 자기 판정이 없고 바깥 후보를 가리킨다.
        // root > build > vs2026(CM-01) > _deps > x-src > .git > objects > pack, x-src > src.cpp
        [[nodiscard]] closed_fixture make_clone_fixture()
        {
            closed_fixture fixture {};
            scan_result& result { fixture.result };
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
            const node_index deps { add(vs, u8"_deps", true, 0) };
            const node_index clone { add(deps, u8"x-src", true, 0) };
            const node_index git { add(clone, u8".Git", true, 0) };
            const node_index objects { add(git, u8"objects", true, 0) };
            const node_index pack { add(objects, u8"pack", false, 500u << 20) };
            const node_index source { add(clone, u8"src.cpp", false, 300u << 20) };
            finish_tree(result);

            classification& classes { fixture.classes };
            classes.node_classes.assign(result.nodes.size(), display_class::other);
            classes.node_verdicts.assign(result.nodes.size(), -1);
            verdict artifact {};
            artifact.node = vs;
            artifact.rule_id = u8"CM-01";
            artifact.grade = confidence::high;
            artifact.cost = regen_cost::r1_rebuild;
            classes.verdicts.push_back(artifact);
            for (const node_index node : { vs, deps, clone, git, objects, pack, source })
                classes.node_verdicts[node] = 0;
            return fixture;
        }

        // 키 처리기에 키 하나를 넣고 나온 앱 메시지를 돌려준다.
        template<typename intent_type>
        [[nodiscard]] const intent_type* press(const luil::ui_element& element, const luil::key_code key, std::vector<luil::input_action>& storage)
        {
            const luil::key_handler* const handler { element.key_handler_of() };
            if (handler == nullptr || *handler == nullptr)
                return nullptr;
            luil::key_pressed_event event {};
            event.key = key;
            const std::optional<std::vector<luil::input_action>> actions { (*handler)(event) };
            if (actions.has_value() == false || actions->empty())
                return nullptr;
            storage = *actions;
            const luil::app_message* const message { std::get_if<luil::app_message>(&storage.front()) };
            return message != nullptr ? message->get<intent_type>() : nullptr;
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
        // 30 + 30×45 = 1,380칸이다.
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

    WSC_TEST("presentation: treemap opens artifact interiors until the tiles get small, and keeps git metadata closed")
    {
        const closed_fixture fixture { make_closed_fixture() };
        const auto model { build_treemap_model(fixture.result, fixture.classes, u8"", 1200.0f, 800.0f) };
        WSC_CHECK(model->by_owner.contains(u8"build\\vs2026"));
        // 툴팁 둘째 줄은 등급 낱말 + 글자다("후보(H)"). 화면 분류 이름("의존성(H)")과 섞지 않는다.
        const std::u8string& tooltip_class { model->cells[model->by_owner.at(u8"build\\vs2026")].tooltip_class };
        WSC_CHECK(tooltip_class.find(u8"후보(H)") != std::u8string::npos);
        WSC_CHECK(tooltip_class.find(u8"의존성(H)") == std::u8string::npos);
        // 산출물 안은 단계 수로 멈추지 않는다. 칸이 크면 src › obj › a.obj까지 여러 단계를 그린다(MainV2).
        const std::array<std::u8string_view, 4> drawn {
            u8"build\\vs2026\\src"
            , u8"build\\vs2026\\src\\obj"
            , u8"build\\vs2026\\src\\obj\\a.obj"
            , u8"build\\vs2026\\src\\b.pch"
        };
        for (const std::u8string_view key : drawn)
        {
            WSC_CHECK(model->by_owner.contains(std::u8string { key }));
        }
        if (model->by_owner.contains(u8"build\\vs2026\\src\\obj"))
        {
            WSC_CHECK(model->cells[model->by_owner.at(u8"build\\vs2026\\src")].tile.is_group);
            WSC_CHECK(model->cells[model->by_owner.at(u8"build\\vs2026\\src\\obj")].tile.is_group);
        }
        // 안쪽 칸은 품은 후보를 말한다: 옅은 색(inner), 품은 후보 키, 툴팁 둘째 줄, 접근 이름.
        if (model->by_owner.contains(u8"build\\vs2026\\src\\obj"))
        {
            const treemap_cell& inner { model->cells[model->by_owner.at(u8"build\\vs2026\\src\\obj")] };
            WSC_CHECK(inner.inner);
            WSC_CHECK(inner.container == u8"build\\vs2026");
            WSC_CHECK(inner.tooltip_class == u8"정리 후보 안쪽 — vs2026(후보(H))에 포함");
            WSC_CHECK(inner.access_name == u8"obj " + inner.size_text + u8", 정리 후보 안쪽, vs2026에 포함");
            // 후보 칸 자신은 안쪽이 아니다.
            WSC_CHECK(model->cells[model->by_owner.at(u8"build\\vs2026")].container.empty());
        }
        // git 메타데이터(보호 P)는 지금처럼 한 칸이다. 크기가 커도 열지 않는다.
        WSC_CHECK(model->by_owner.contains(u8".git"));
        WSC_CHECK(model->cells[model->by_owner.at(u8".git")].tile.is_group == false);
        WSC_CHECK(model->by_owner.contains(u8".git\\objects") == false);
        // 닫힌 칸도 들어갈 수 있는 폴더다(두 번 누르기·Enter·UIA 펼치기).
        WSC_CHECK(model->cells[model->by_owner.at(u8".git")].zoomable);

        // fix(검토 2 M): 후보 안 FetchContent 클론의 .git도 자기 판정 없이 한 칸으로 닫는다. 그 안으로 확대하면 연다.
        {
            const closed_fixture clone { make_clone_fixture() };
            const auto overview { build_treemap_model(clone.result, clone.classes, u8"", 1200.0f, 800.0f) };
            const std::u8string git_key { u8"build\\vs2026\\_deps\\x-src\\.Git" };
            WSC_CHECK(overview->by_owner.contains(u8"build\\vs2026\\_deps\\x-src\\src.cpp"));
            WSC_CHECK(overview->by_owner.contains(git_key));
            if (overview->by_owner.contains(git_key))
                WSC_CHECK(overview->cells[overview->by_owner.at(git_key)].tile.is_group == false);
            WSC_CHECK(overview->by_owner.contains(git_key + u8"\\objects") == false);
            const auto zoomed { build_treemap_model(clone.result, clone.classes, git_key, 1200.0f, 800.0f) };
            WSC_CHECK(zoomed->by_owner.contains(git_key + u8"\\objects"));
        }

        // fix(검토 2 B): 나눠 지우는 후보가 피해 가는 안쪽 폴더는 "포함"이 아니라 "지우지 않음"이다. 지울 단위 안은 그대로 "포함"이다.
        {
            closed_fixture clone { make_clone_fixture() };
            verdict& candidate { clone.classes.verdicts.front() };
            const node_index clone_folder { find_node_by_relative_path(clone.result, u8"build\\vs2026\\_deps\\x-src") };
            const node_index source { find_node_by_relative_path(clone.result, u8"build\\vs2026\\_deps\\x-src\\src.cpp") };
            const node_index deps { find_node_by_relative_path(clone.result, u8"build\\vs2026\\_deps") };
            WSC_CHECK(candidate_leaves_behind(clone.result, candidate, clone_folder) == false);
            candidate.unit = delete_unit_kind::split;
            candidate.split_units = { source };
            WSC_CHECK(candidate_leaves_behind(clone.result, candidate, clone_folder));
            WSC_CHECK(candidate_leaves_behind(clone.result, candidate, deps));
            WSC_CHECK(candidate_leaves_behind(clone.result, candidate, source) == false);
            WSC_CHECK(candidate_leaves_behind(clone.result, candidate, candidate.node) == false);
            const auto split_model { build_treemap_model(clone.result, clone.classes, u8"", 1200.0f, 800.0f) };
            const std::u8string kept { u8"build\\vs2026\\_deps\\x-src" };
            const std::u8string gone { kept + u8"\\src.cpp" };
            WSC_CHECK(split_model->by_owner.contains(kept) && split_model->by_owner.contains(gone));
            if (split_model->by_owner.contains(kept) && split_model->by_owner.contains(gone))
            {
                const treemap_cell& kept_cell { split_model->cells[split_model->by_owner.at(kept)] };
                const treemap_cell& gone_cell { split_model->cells[split_model->by_owner.at(gone)] };
                WSC_CHECK(kept_cell.tooltip_class.ends_with(u8" 안, 지우지 않음"));
                WSC_CHECK(kept_cell.access_name.ends_with(u8"vs2026 안, 지우지 않음"));
                WSC_CHECK(gone_cell.tooltip_class.ends_with(u8"에 포함"));
                WSC_CHECK(gone_cell.access_name.ends_with(u8"vs2026에 포함"));
            }
        }

        // 검토 후보(M·A)는 개관에서 닫는다(MainV2의 video-benchmark). 그 후보로 확대하면 연다.
        for (const confidence grade : { confidence::medium, confidence::needs_ai })
        {
            closed_fixture review { make_closed_fixture() };
            review.classes.verdicts.front().grade = grade;
            const auto overview { build_treemap_model(review.result, review.classes, u8"", 1200.0f, 800.0f) };
            WSC_CHECK(overview->by_owner.contains(u8"build\\vs2026"));
            WSC_CHECK(overview->by_owner.contains(u8"build\\vs2026\\src") == false);
            const auto zoomed { build_treemap_model(review.result, review.classes, u8"build\\vs2026", 1200.0f, 800.0f) };
            WSC_CHECK(zoomed->by_owner.contains(u8"build\\vs2026\\src\\obj"));
        }

        // 칸 크기로 멈춘다. 작은 지도에서는 안쪽 폴더 칸이 내용 칸 문턱(28×20, 1,600px²) 아래라 닫힌 칸이 된다.
        // 열린 폴더 칸은 모두 문턱 위이고, "+N"이 아닌 칸은 모두 폭·높이 4 이상이다.
        for (const auto& [width, height] : { std::pair { 1200.0f, 800.0f }, std::pair { 160.0f, 110.0f }, std::pair { 90.0f, 60.0f } })
        {
            const auto sized { build_treemap_model(fixture.result, fixture.classes, u8"", width, height) };
            for (const treemap_cell& cell : sized->cells)
            {
                if (cell.tile.is_other == false)
                {
                    WSC_CHECK(cell.tile.rect.width >= treemap_min_tile - 0.01f);
                    WSC_CHECK(cell.tile.rect.height >= treemap_min_tile - 0.01f);
                }
                if (cell.tile.is_group)
                {
                    WSC_CHECK(cell.tile.content.width >= treemap_group_min_width - 0.01f);
                    WSC_CHECK(cell.tile.content.height >= treemap_group_min_height - 0.01f);
                    WSC_CHECK(cell.tile.content.width * cell.tile.content.height >= treemap_group_min_area - 0.5f);
                }
            }
        }
        const auto small { build_treemap_model(fixture.result, fixture.classes, u8"", 90.0f, 60.0f) };
        WSC_CHECK(small->by_owner.contains(u8"build\\vs2026\\src\\obj\\a.obj") == false);

        // 큰 산출물 안의 작은 파일은 그 부모의 "+N"으로 묶이고, 한 화면은 1,500칸을 넘지 않는다.
        // root > out(CM-01) > dir0..dir59 > file0..file59 (3,600개 파일)
        scan_result wide {};
        const auto add { [&wide](const node_index parent, std::u8string name, const bool directory, const std::uint64_t bytes)
            {
                scan_node node {};
                node.parent = parent;
                node.name = std::move(name);
                node.flags = directory ? node_flag::directory : 0;
                node.allocated_bytes = bytes;
                node.logical_bytes = bytes;
                wide.nodes.push_back(node);
                return static_cast<node_index>(wide.nodes.size() - 1);
            }
        };
        const node_index wide_root { add(no_node, u8"root", true, 0) };
        const node_index out { add(wide_root, u8"out", true, 0) };
        for (int group = 0; group < 60; ++group)
        {
            const node_index directory { add(out, u8"dir" + std::u8string(reinterpret_cast<const char8_t*>(std::to_string(group).c_str())), true, 0) };
            for (int file = 0; file < 60; ++file)
                add(directory, u8"f" + std::u8string(reinterpret_cast<const char8_t*>(std::to_string(file).c_str())), false, 4096ULL * (1 + (group * 7 + file * 13) % 97));
        }
        finish_tree(wide);
        classification wide_classes {};
        wide_classes.node_classes.assign(wide.nodes.size(), display_class::certain);
        wide_classes.node_classes[wide_root] = display_class::other;
        wide_classes.node_verdicts.assign(wide.nodes.size(), 0);
        wide_classes.node_verdicts[wide_root] = -1;
        verdict build_tree {};
        build_tree.node = out;
        build_tree.rule_id = u8"CM-01";
        build_tree.grade = confidence::certain;
        wide_classes.verdicts.push_back(build_tree);
        const auto crowded { build_treemap_model(wide, wide_classes, u8"", 1200.0f, 800.0f) };
        WSC_CHECK(crowded->cells.size() <= treemap_max_tiles);
        WSC_CHECK(crowded->cells.size() > 100);
        std::size_t inner_others { 0 };
        std::uint16_t deepest { 0 };
        for (const treemap_cell& cell : crowded->cells)
        {
            deepest = std::max(deepest, cell.tile.depth);
            // "+N"은 정리 후보 안쪽 폴더(dirN)의 몫이다. 그 칸의 키는 묶인 칸들의 부모다.
            if (cell.tile.is_other && cell.key.starts_with(u8"out\\dir"))
                ++inner_others;
        }
        WSC_CHECK(inner_others > 0);
        // out › dirN › fN — 산출물 안이 두 단계 이상 열린다.
        WSC_CHECK(deepest >= 2);
    }

    WSC_TEST("presentation: zooming into a closed node draws its inside at every depth")
    {
        const closed_fixture fixture { make_closed_fixture() };
        // git 메타데이터로 들어가면 그 안이 끝까지 보인다.
        const auto git { build_treemap_model(fixture.result, fixture.classes, u8".git", 1200.0f, 800.0f) };
        WSC_CHECK(git->by_owner.contains(u8".git\\objects"));
        WSC_CHECK(git->by_owner.contains(u8".git\\objects\\pack"));
        WSC_CHECK(git->by_owner.contains(u8".git\\objects\\index"));
        if (git->by_owner.contains(u8".git\\objects"))
            WSC_CHECK(git->cells[git->by_owner.at(u8".git\\objects")].tile.is_group);

        // 산출물 판정 노드로 들어가도 안쪽(obj)과 그 아래 파일까지 그린다.
        const auto artifact { build_treemap_model(fixture.result, fixture.classes, u8"build\\vs2026", 1200.0f, 800.0f) };
        WSC_CHECK(artifact->by_owner.contains(u8"build\\vs2026\\src"));
        WSC_CHECK(artifact->by_owner.contains(u8"build\\vs2026\\src\\obj"));
        WSC_CHECK(artifact->by_owner.contains(u8"build\\vs2026\\src\\obj\\a.obj"));
        if (artifact->by_owner.contains(u8"build\\vs2026\\src"))
            WSC_CHECK(artifact->cells[artifact->by_owner.at(u8"build\\vs2026\\src")].tile.is_group);

        // 판정 안쪽으로 더 들어가도 그 아래가 그려진다. 칸이 비지 않는다.
        for (const std::u8string_view key : { std::u8string_view { u8"build\\vs2026\\src" }, std::u8string_view { u8"build\\vs2026\\src\\obj" } })
        {
            const auto inner { build_treemap_model(fixture.result, fixture.classes, key, 1200.0f, 800.0f) };
            WSC_CHECK(inner->cells.empty() == false);
            for (const treemap_cell& cell : inner->cells)
                WSC_CHECK(cell.key.starts_with(key));
        }
        const auto deepest { build_treemap_model(fixture.result, fixture.classes, u8"build\\vs2026\\src", 1200.0f, 800.0f) };
        WSC_CHECK(deepest->by_owner.contains(u8"build\\vs2026\\src\\obj\\b.obj"));
        // 확대 루트 바로 아래의 "+N"은 들어갈 곳이 지금 자리라 확대 대상이 아니다.
        for (const treemap_cell& cell : deepest->cells)
        {
            if (cell.tile.is_other && cell.key == u8"build\\vs2026\\src")
                WSC_CHECK(cell.zoomable == false);
        }
    }

    WSC_TEST("presentation: treemap Enter zooms into the selection and arrows move it")
    {
        const auto result { make_wide_tree(6, 6) };
        const auto classes { make_plain_classes(*result) };
        const auto model { build_treemap_model(*result, *classes, u8"", 1200.0f, 800.0f) };
        WSC_CHECK(model->by_owner.contains(u8"dir1"));
        WSC_CHECK(model->by_owner.contains(u8"dir1\\file1"));

        treemap_view view {};
        view.model = model;
        view.selected = u8"dir1";
        const treemap_element element { std::move(view) };
        // 크기 지도 전체가 Tab의 자리이고 칸은 자리가 아니다. 칸을 눌러도 초점은 크기 지도로 온다.
        WSC_CHECK(element.tab_stop());
        for (const std::unique_ptr<luil::ui_element>& child : element.children())
        {
            WSC_CHECK(child->tab_stop() == false);
            WSC_CHECK(child->pointer_focus_target() == element.id());
        }

        std::vector<luil::input_action> storage {};
        const zoom_into_intent* const zoom { press<zoom_into_intent>(element, luil::key_code::enter, storage) };
        WSC_CHECK(zoom != nullptr && zoom->key == u8"dir1");

        // 아래 = 첫 자식, 위 = 부모.
        const select_node_intent* const down { press<select_node_intent>(element, luil::key_code::arrow_down, storage) };
        WSC_CHECK(down != nullptr && down->key.starts_with(u8"dir1\\"));

        treemap_view child_view {};
        child_view.model = model;
        child_view.selected = u8"dir1\\file1";
        const treemap_element child_element { std::move(child_view) };
        const select_node_intent* const up { press<select_node_intent>(child_element, luil::key_code::arrow_up, storage) };
        WSC_CHECK(up != nullptr && up->key == u8"dir1");
        const select_node_intent* const right { press<select_node_intent>(child_element, luil::key_code::arrow_right, storage) };
        WSC_CHECK(right != nullptr && right->key.starts_with(u8"dir1\\") && right->key != u8"dir1\\file1");

        // 고른 것이 없으면 Enter는 흘려보내고 화살표는 첫 칸을 고른다. Backspace는 언제나 위로 흘려보낸다.
        treemap_view empty_view {};
        empty_view.model = model;
        const treemap_element empty { std::move(empty_view) };
        WSC_CHECK(press<zoom_into_intent>(empty, luil::key_code::enter, storage) == nullptr);
        const select_node_intent* const first { press<select_node_intent>(empty, luil::key_code::arrow_down, storage) };
        WSC_CHECK(first != nullptr && first->key == model->cells.front().key);
        WSC_CHECK(press<zoom_into_intent>(element, luil::key_code::backspace, storage) == nullptr);
    }

    WSC_TEST("presentation: clicking a tile focuses the map so Enter zooms and Backspace goes up")
    {
        // 실제 작업 영역 화면을 짓고 luil의 입력 처리(interaction_controller)에 누름·키를 넣는다. 키 처리기를 곧바로
        // 부르면 실행 키(Enter)가 처리기보다 먼저 칸의 누름으로 가는지를 볼 수 없다.
        const auto result { make_wide_tree(6, 6) };
        const auto classes { make_plain_classes(*result) };
        app_state state {};
        state.stage = app_stage::main;
        state.workspace_name = u8"root";
        state.result = result;
        state.classes = classes;
        state.rows = std::make_shared<const std::vector<artifact_row>>();
        state.zoom = u8"dir1";
        state.selected = u8"dir1\\file1";
        constexpr float width { 1280.0f };
        constexpr float height { 800.0f };
        const luil::size_f area { treemap_area_size(state, width, height, 1.0f) };
        const auto model { build_treemap_model(*result, *classes, state.zoom, area.width, area.height) };
        WSC_CHECK(model->by_owner.contains(u8"dir1\\file1"));
        const auto tree { std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(build_workspace_view(state, width, height, 1.0f, model), { 0.0f, 0.0f, width, height }, 1.0f)) };
        // 앱 정책을 끼운다. Backspace(위로)는 화면이 아니라 정책의 명령 표가 받는다.
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(tree);

        const luil::ui_element* const tile { tree->find(luil::ui_element_id { kind_tile, u8"dir1\\file1" }) };
        WSC_CHECK(tile != nullptr);
        if (tile == nullptr)
            return;
        const luil::rect_f box { tile->bounds() };
        const float x { box.x + box.width / 2.0f };
        const float y { box.y + box.height / 2.0f };
        const std::chrono::steady_clock::time_point start {};
        static_cast<void>(controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }));
        const std::vector<luil::input_action> clicked { controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }) };
        // 누름은 그 칸을 고르고, 초점은 칸이 아니라 크기 지도에 선다.
        WSC_CHECK(controller.snapshot().focused == luil::ui_element_id(kind_treemap, u8"treemap"));
        const auto first_message { [](const std::vector<luil::input_action>& actions) -> const luil::app_message*
            {
                for (const luil::input_action& action : actions)
                {
                    if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                        return message;
                }
                return nullptr;
            }
        };
        const luil::app_message* const select { first_message(clicked) };
        WSC_CHECK(select != nullptr && select->get<select_node_intent>() != nullptr && select->get<select_node_intent>()->key == u8"dir1\\file1");

        // Enter는 칸의 누름(고르기)이 아니라 크기 지도의 처리기로 가서 고른 칸으로 확대한다(파일이면 driver가 부모로 보낸다).
        luil::key_pressed_event enter {};
        enter.key = luil::key_code::enter;
        const std::vector<luil::input_action> entered { controller.process(enter) };
        const luil::app_message* const zoom { first_message(entered) };
        WSC_CHECK(zoom != nullptr && zoom->get<zoom_into_intent>() != nullptr && zoom->get<zoom_into_intent>()->key == u8"dir1\\file1");

        // 화살표는 크기 지도 안에서 고른 칸을 옮긴다.
        luil::key_pressed_event right {};
        right.key = luil::key_code::arrow_right;
        const std::vector<luil::input_action> stepped { controller.process(right) };
        const luil::app_message* const moved { first_message(stepped) };
        WSC_CHECK(moved != nullptr && moved->get<select_node_intent>() != nullptr);

        // Backspace는 크기 지도가 받지 않고 정책으로 흘러 명령 표의 "위로"(둘째 단축키)가 된다.
        luil::key_pressed_event back {};
        back.key = luil::key_code::backspace;
        const std::vector<luil::input_action> went_up { controller.process(back) };
        const luil::app_message* const parent { first_message(went_up) };
        WSC_CHECK(parent != nullptr && parent->get<run_command_intent>() != nullptr && parent->get<run_command_intent>()->id == command_ids::up);
    }

    WSC_TEST("presentation: only labelled tiles are exposed to assistive technology")
    {
        const auto result { make_wide_tree(40, 40) };
        const auto classes { make_plain_classes(*result) };
        const auto model { build_treemap_model(*result, *classes, u8"", 1200.0f, 800.0f) };
        treemap_view view {};
        view.model = model;
        const treemap_element element { std::move(view) };
        std::size_t exposed { 0 };
        for (std::size_t index = 0; index < element.children().size(); ++index)
        {
            const layout_rect& rect { model->cells[index].tile.rect };
            const luil::access_info info { element.children()[index]->accessibility() };
            // 라벨 문턱(폭 48·높이 15, "+N"은 폭 24)과 같다. 이름이 그려지지 않는 칸은 부모 칸이 대신 선다.
            const bool labelled { rect.width >= (model->cells[index].tile.is_other ? 24.0f : 48.0f) && rect.height >= 15.0f };
            WSC_CHECK_EQ(labelled, info.role == luil::access_role::list_item);
            if (labelled)
            {
                ++exposed;
                WSC_CHECK(info.name.empty() == false);
            }
        }
        WSC_CHECK(exposed > 0);
    }

    // 실제 폴더로 크기 지도 짓기 비용을 잰다. WSC_TREEMAP_BENCH에 폴더를 `;`로 나눠 주면 돈다(기본은 건너뛴다).
    WSC_TEST("presentation: treemap frame cost on real folders (WSC_TREEMAP_BENCH)")
    {
        char* raw { nullptr };
        std::size_t length { 0 };
        if (_dupenv_s(&raw, &length, "WSC_TREEMAP_BENCH") != 0 || raw == nullptr)
            return;
        const std::string list { raw };
        std::free(raw);
        constexpr float width { 1100.0f };
        constexpr float height { 700.0f };
        std::size_t start { 0 };
        while (start < list.size())
        {
            std::size_t end { list.find(';', start) };
            if (end == std::string::npos)
                end = list.size();
            // "폴더|확대 키"면 그 노드로 확대한 화면을 잰다(개관은 .git·산출물 안을 닫아 칸이 적다).
            const std::string entry { list.substr(start, end - start) };
            start = end + 1;
            const std::size_t bar { entry.find('|') };
            const std::string path { entry.substr(0, bar) };
            const std::string zoom_text { bar == std::string::npos ? std::string {} : entry.substr(bar + 1) };
            const std::u8string zoom(zoom_text.begin(), zoom_text.end());
            if (path.empty())
                continue;

            scan_progress progress {};
            std::stop_source stop {};
            const std::wstring wide_path(path.begin(), path.end());
            const auto scanned { std::make_shared<const scan_result>(scan_workspace({ wide_path, 8 }, progress, stop.get_token())) };
            const auto classes { std::make_shared<const classification>(classify(*scanned, {}, make_marker_file_reader())) };

            const auto model_started { std::chrono::steady_clock::now() };
            treemap_cache cache {};
            const auto model { cache.get(scanned, classes, zoom, width, height) };
            const double model_ms { std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - model_started).count() };

            // hover·선택처럼 키가 그대로인 frame은 캐시한 모델을 그대로 받는다.
            const auto hit_started { std::chrono::steady_clock::now() };
            const auto again { cache.get(scanned, classes, zoom, width, height) };
            const double hit_ms { std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - hit_started).count() };
            WSC_CHECK(again == model);

            constexpr int rounds { 10 };
            double build_ms { 0 };
            double tree_ms { 0 };
            for (int round = 0; round < rounds; ++round)
            {
                const auto built { std::chrono::steady_clock::now() };
                treemap_view view {};
                view.model = model;
                auto element { std::make_unique<treemap_element>(std::move(view)) };
                const auto arranged { std::chrono::steady_clock::now() };
                static_cast<void>(luil::make_arranged_tree(std::move(element), { 0.0f, 0.0f, width, height }, 1.0f));
                const auto done { std::chrono::steady_clock::now() };
                build_ms += std::chrono::duration<double, std::milli>(arranged - built).count();
                tree_ms += std::chrono::duration<double, std::milli>(done - arranged).count();
            }
            int max_depth { 0 };
            std::size_t groups { 0 };
            std::size_t others { 0 };
            for (const treemap_cell& cell : model->cells)
            {
                max_depth = std::max(max_depth, static_cast<int>(cell.tile.depth));
                groups += cell.tile.is_group ? 1 : 0;
                others += cell.tile.is_other ? 1 : 0;
            }
            std::fprintf(stdout, "  bench %s: nodes %zu, tiles %zu (groups %zu, +N %zu, depth %d), model %.2f ms, cache hit %.4f ms, element %.2f ms, tree+arrange %.2f ms/frame\n"
                , entry.c_str(), scanned->nodes.size(), model->cells.size(), groups, others, max_depth, model_ms, hit_ms, build_ms / rounds, tree_ms / rounds
            );
        }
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

    namespace {
        // 명령·판정 테스트가 함께 쓰는 손 트리와 상태다.
        using classifier_test::fake_files;
        using classifier_test::make_cache;
        using classifier_test::tree_builder;

        [[nodiscard]] bool has_text(const std::u8string& text, const std::u8string_view part)
        {
            return text.find(part) != std::u8string::npos;
        }

        [[nodiscard]] user_artifact_rule quick_user_rule(const std::u8string_view id, const user_match_kind kind, const std::u8string_view pattern, const confidence grade, const bool checked)
        {
            user_artifact_rule rule {};
            rule.id = std::u8string { id };
            rule.kind = kind;
            rule.pattern = std::u8string { pattern };
            rule.grade = grade;
            rule.default_checked = checked;
            return rule;
        }

        [[nodiscard]] classify_options rules_options(user_rule_set rules)
        {
            classify_options options {};
            options.user_rules = std::move(rules);
            return options;
        }

        // 판정이 끝난 작업 화면 상태를 세운다. selected만 바꿔 가며 판단을 본다.
        [[nodiscard]] app_state judged_state(const std::shared_ptr<const scan_result>& result, const std::shared_ptr<const classification>& classes)
        {
            app_state state {};
            state.stage = app_stage::main;
            state.workspace_path = u8"C:\\ws\\proj";
            state.workspace_name = u8"proj";
            state.result = result;
            state.classes = classes;
            state.rows = std::make_shared<const std::vector<artifact_row>>(build_artifact_rows(*result, *classes));
            return state;
        }

        // 테스트마다 따로 쓰는 임시 폴더다. 사용자 설정(%LOCALAPPDATA%)을 건드리지 않게 설정·로그·작업 영역을 모두 여기에 둔다.
        class scratch_folder
        {
        public:
            explicit scratch_folder(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            scratch_folder(const scratch_folder&) = delete;
            scratch_folder& operator=(const scratch_folder&) = delete;

            ~scratch_folder()
            {
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
            }

            [[nodiscard]] const std::filesystem::path& path() const noexcept
            {
                return path_;
            }

        private:
            std::filesystem::path path_ {};
        };

        void write_file(const std::filesystem::path& path, const std::string_view text)
        {
            std::error_code error {};
            std::filesystem::create_directories(path.parent_path(), error);
            std::ofstream stream { path, std::ios::binary };
            stream << text;
        }

        // 작업 스레드(스캔·다시 판정)의 결과를 relay에서 꺼내며 조건이 설 때까지 기다린다.
        [[nodiscard]] bool pump_until(cleaner_driver& driver, const std::function<bool(const app_state&)>& done)
        {
            for (int round { 0 }; round < 1000; ++round)
            {
                driver.handle(luil::app_message { relay_drain_intent {} });
                if (done(driver.state()))
                    return true;
                std::this_thread::sleep_for(std::chrono::milliseconds { 10 });
            }
            return false;
        }

        [[nodiscard]] const verdict* own_verdict(const app_state& state, const std::u8string_view key)
        {
            if (state.result == nullptr || state.classes == nullptr)
                return nullptr;
            const node_index node { find_node_by_relative_path(*state.result, key) };
            if (node == no_node || node >= state.classes->node_verdicts.size() || state.classes->node_verdicts[node] < 0)
                return nullptr;
            const verdict& value { state.classes->verdicts[static_cast<std::size_t>(state.classes->node_verdicts[node])] };
            return value.node == node ? &value : nullptr;
        }

        [[nodiscard]] bool disables(const saved_settings& settings, const std::u8string_view rule)
        {
            return std::ranges::find(settings.user_rules.disabled_rules, std::u8string { rule }) != settings.user_rules.disabled_rules.end();
        }
    }

    WSC_TEST("commands: shortcuts and menu access keys do not collide")
    {
        // 같은 범위에서 두 명령이 한 단축키를 쓰면 먼저 맞은 것만 돈다. 표 전체(정적 + 하위 메뉴 명령)를 본다.
        const std::vector<luil::chord_conflict> conflicts { luil::find_conflicts(command_table()) };
        for (const luil::chord_conflict& conflict : conflicts)
            std::fprintf(stdout, "  conflict: %s / %s\n", reinterpret_cast<const char*>(conflict.first.c_str()), reinterpret_cast<const char*>(conflict.second.c_str()));
        WSC_CHECK(conflicts.empty());

        // Alt+글자 명령이 막대 접근 키(F·E·V·R·H)를 가리지 않는다.
        const app_state state {};
        luil::menu_bar_config bar {};
        bar.items = menu_bar_items(state);
        WSC_CHECK_EQ(std::size_t { 5 }, bar.items.size());
        WSC_CHECK(luil::menu_bar_access_conflicts(bar, command_table()).empty());

        // 명령 id는 겹치지 않고, 메뉴의 모든 잎 항목은 표에 있는 명령이다(메뉴·단축키·팔레트·우클릭 메뉴가 한 표를 쓴다).
        std::set<std::u8string> ids {};
        for (const luil::app_command& command : command_table())
            WSC_CHECK(ids.insert(command.id).second);
        const std::function<void(const std::vector<luil::menu_item_config>&)> visit = [&](const std::vector<luil::menu_item_config>& items)
        {
            for (const luil::menu_item_config& item : items)
            {
                if (item.children.empty() == false)
                {
                    visit(item.children);
                    continue;
                }
                if (item.key.starts_with(command_ids::recent_prefix) || item.key == command_ids::builtin_note)
                    continue;
                if (ids.contains(item.key) == false)
                    std::fprintf(stdout, "  menu item without command: %s\n", reinterpret_cast<const char*>(item.key.c_str()));
                WSC_CHECK(ids.contains(item.key));
            }
        };
        for (const luil::menu_bar_item_config& menu : bar.items)
        {
            const std::vector<luil::menu_item_config> items { menu_items(state, menu.key) };
            WSC_CHECK(items.empty() == false);
            visit(items);
        }

        // 화면에 보이는 단축키 글이다(design.md 메뉴 표).
        WSC_CHECK(command_shortcut_text(command_ids::back) == u8"Alt+←");
        WSC_CHECK(command_shortcut_text(command_ids::copy_path) == u8"Ctrl+Shift+C");
        WSC_CHECK(command_shortcut_text(command_ids::reveal) == u8"Ctrl+Shift+E");
        WSC_CHECK(command_shortcut_text(command_ids::find) == u8"Ctrl+F");
    }

    WSC_TEST("commands: quick rule assessment follows user_rule_overrides_builtin and the selection")
    {
        tree_builder tree { L"C:\\ws\\proj" };
        const node_index vs { tree.directory(0, u8".vs") };
        tree.file(vs, u8"Browse.VC.db", 900);
        const node_index ipch { tree.directory(vs, u8"ipch") };
        tree.file(ipch, u8"x.ipch", 400);
        const node_index build { tree.directory(0, u8"build") };
        const node_index other { tree.directory(build, u8"other") };
        tree.file(other, u8"data.bin", 300);
        const node_index docs { tree.directory(0, u8"docs") };
        tree.file(docs, u8"readme.md", 20);
        const node_index git { tree.directory(0, u8".git") };
        tree.file(git, u8"HEAD", 10);
        const node_index keep { tree.directory(0, u8"keep") };
        tree.file(keep, u8"a.txt", 30);
        const node_index gen { tree.directory(0, u8"gen") };
        tree.file(gen, u8"x.bin", 50);
        const auto result { std::make_shared<const scan_result>(tree.build()) };

        user_rule_set rules {};
        rules.rules.push_back(quick_user_rule(u8"US-1", user_match_kind::folder_name, u8"gen", confidence::high, true));
        user_exclusion exclusion {};
        exclusion.id = u8"EX-1";
        exclusion.kind = user_match_kind::folder_name;
        exclusion.pattern = u8"keep";
        rules.exclusions.push_back(exclusion);
        const auto classes { std::make_shared<const classification>(classify(*result, rules_options(rules), read_text_file {})) };
        app_state state { judged_state(result, classes) };

        const auto assess = [&state](const std::u8string_view key)
        {
            state.selected = std::u8string { key };
            return assess_quick_rules(state);
        };

        // 판정 전제가 맞는지부터 본다.
        WSC_CHECK(own_verdict(state, u8".vs") != nullptr && own_verdict(state, u8".vs")->rule_id == u8"VS-03");
        WSC_CHECK(own_verdict(state, u8"build\\other") != nullptr && own_verdict(state, u8"build\\other")->rule_id == u8"CM-06");
        WSC_CHECK(own_verdict(state, u8"gen") != nullptr && own_verdict(state, u8"gen")->rule_id == u8"US-1");
        WSC_CHECK(own_verdict(state, u8"docs") == nullptr);

        // 루트·고른 것 없음은 모두 꺼진다.
        const quick_rule_availability root { assess(u8"") };
        WSC_CHECK(!root.mark_artifact && !root.mark_same_name && !root.mark_exclusion);
        WSC_CHECK(has_text(root.mark_artifact_reason, u8"고르세요"));

        // 판정 없는 폴더: 셋 다 켜진다.
        const quick_rule_availability plain { assess(u8"docs") };
        WSC_CHECK(plain.mark_artifact && plain.mark_same_name && plain.mark_exclusion);

        // 파일: 산출물·예외 지정은 폴더만, 같은 이름은 파일도 된다.
        const quick_rule_availability file { assess(u8"docs\\readme.md") };
        WSC_CHECK(!file.mark_artifact && file.mark_same_name && !file.mark_exclusion);

        // 짐작 판정(CM-06)에는 조건이 앞선다.
        const quick_rule_availability guessed { assess(u8"build\\other") };
        WSC_CHECK(guessed.mark_artifact && guessed.mark_same_name && guessed.mark_exclusion);

        // 확인한 기본 판정(VS-03)에는 조건이 지고, 예외는 걸 수 있다.
        const quick_rule_availability confirmed { assess(u8".vs") };
        WSC_CHECK(!confirmed.mark_artifact && !confirmed.mark_same_name && confirmed.mark_exclusion);
        WSC_CHECK(has_text(confirmed.mark_artifact_reason, u8"기본 규칙 VS-03"));

        // 다른 후보 안쪽이다.
        const quick_rule_availability inside { assess(u8".vs\\ipch") };
        WSC_CHECK(!inside.mark_artifact && inside.mark_exclusion);
        WSC_CHECK(has_text(inside.mark_artifact_reason, u8"후보 안"));

        // 정리 조건이 이미 잡은 폴더다.
        const quick_rule_availability user { assess(u8"gen") };
        WSC_CHECK(!user.mark_artifact && has_text(user.mark_artifact_reason, u8"정리 조건 US-1"));

        // 보호: .git과 예외 폴더. 예외 폴더면 그 ID를 돌려준다.
        const quick_rule_availability guarded { assess(u8".git") };
        WSC_CHECK(!guarded.mark_artifact && !guarded.mark_same_name && !guarded.mark_exclusion);
        WSC_CHECK(has_text(guarded.mark_exclusion_reason, u8"이미 보호하는"));
        const quick_rule_availability excluded { assess(u8"keep") };
        WSC_CHECK(!excluded.mark_artifact && !excluded.mark_exclusion);
        WSC_CHECK(excluded.exclusion_id == u8"EX-1");

        // 메뉴·우클릭 메뉴·상세 카드가 보는 명령 상태다. 켜짐과 꺼진 이유는 판단(assess_quick_rules)을 그대로 따른다.
        state.selected = u8"docs";
        WSC_CHECK(evaluate_command(state, command_ids::mark_artifact).enabled);
        WSC_CHECK(evaluate_command(state, command_ids::mark_exclusion).enabled);
        WSC_CHECK(evaluate_command(state, command_ids::mark_same_name).enabled);
        state.selected = u8".vs";
        WSC_CHECK(evaluate_command(state, command_ids::mark_artifact).enabled == false);
        WSC_CHECK(evaluate_command(state, command_ids::mark_artifact).reason == assess_quick_rules(state).mark_artifact_reason);
        WSC_CHECK(evaluate_command(state, command_ids::mark_artifact).reason != dialog_not_ready_reason());
        state.selected = u8".git";
        bool found { false };
        for (const luil::menu_item_config& item : node_menu_items(state))
        {
            if (item.key == command_ids::mark_exclusion)
            {
                found = true;
                WSC_CHECK(item.enabled == false);
            }
        }
        WSC_CHECK(found);
        state.selected = u8"docs";
        found = false;
        for (const luil::menu_item_config& item : node_menu_items(state))
        {
            if (item.key == command_ids::mark_exclusion)
            {
                found = true;
                WSC_CHECK(item.enabled);
            }
        }
        WSC_CHECK(found);
        // 대화상자가 떠 있으면 다른 명령처럼 꺼진다.
        state.modal = modal_kind::settings;
        WSC_CHECK(evaluate_command(state, command_ids::mark_artifact).enabled == false);
        state.modal = modal_kind::none;
    }

    WSC_TEST("commands: install location (CM-07) can be marked as an artifact")
    {
        tree_builder tree { L"C:\\ws\\proj" };
        tree.set_flags(0, node_flag::has_cmake_lists);
        tree.file(0, u8"CMakeLists.txt", 100);
        const node_index build { tree.directory(0, u8"build") };
        const node_index tree_root { tree.directory(build, u8"vs2026", classifier_test::cmake_tree_flags) };
        tree.file(tree_root, u8"CMakeCache.txt", 50);
        const node_index install { tree.directory(0, u8"install") };
        tree.file(install, u8"app.exe", 700);
        const auto result { std::make_shared<const scan_result>(tree.build()) };
        fake_files files {};
        files.add(L"C:\\ws\\proj\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/build/vs2026", "C:/ws/proj/install"));
        const auto classes { std::make_shared<const classification>(classify(*result, rules_options({}), files.reader())) };
        app_state state { judged_state(result, classes) };
        state.selected = u8"install";
        WSC_CHECK(own_verdict(state, u8"install") != nullptr && own_verdict(state, u8"install")->rule_id == u8"CM-07");
        const quick_rule_availability availability { assess_quick_rules(state) };
        WSC_CHECK(availability.mark_artifact && availability.mark_same_name && availability.mark_exclusion);
    }

    WSC_TEST("presentation: reclassifying keeps manual checks only where the verdict did not change")
    {
        tree_builder tree { L"C:\\ws\\proj" };
        const node_index vs { tree.directory(0, u8".vs") };
        tree.file(vs, u8"Browse.VC.db", 900);
        const node_index x64 { tree.directory(0, u8"x64") };
        const node_index debug { tree.directory(x64, u8"Debug", node_flag::has_msbuild_marker) };
        tree.file(debug, u8"app.exe", 800);
        const node_index build { tree.directory(0, u8"build") };
        const node_index trial { tree.directory(build, u8"trial") };
        tree.file(trial, u8"run.log", 300);
        const node_index other { tree.directory(build, u8"other") };
        tree.file(other, u8"data.bin", 300);
        const scan_result result { tree.build() };

        const classification before { classify(result, rules_options({}), read_text_file {}) };
        const std::vector<artifact_row> before_rows { build_artifact_rows(result, before) };
        std::set<std::u8string> checked { default_checked_keys(before_rows, before) };
        WSC_CHECK(checked.contains(u8".vs"));
        WSC_CHECK(checked.contains(u8"build\\trial") == false);
        // 손으로: .vs를 끄고, 검토(M) 두 폴더를 켠다.
        checked.erase(u8".vs");
        checked.insert(u8"build\\trial");
        checked.insert(u8"build\\other");
        const std::set<std::u8string> manual { u8".vs", u8"build\\trial", u8"build\\other" };

        // 판정을 바꾼다: *.log를 품은 폴더를 기본 체크하지 않는 정리 조건으로 잡는다 → trial만 US-1로 바뀐다.
        user_rule_set rules {};
        rules.rules.push_back(quick_user_rule(u8"US-1", user_match_kind::contains_file, u8"*.log", confidence::medium, false));
        const classification after { classify(result, rules_options(rules), read_text_file {}) };
        const std::vector<artifact_row> after_rows { build_artifact_rows(result, after) };
        const carried_checks carried { carry_checks(before_rows, before, checked, manual, after_rows, after) };

        // 판정이 그대로인 행: 손으로 바꾼 체크를 지킨다.
        WSC_CHECK(carried.checked.contains(u8".vs") == false);
        WSC_CHECK(carried.manual.contains(u8".vs"));
        WSC_CHECK(carried.checked.contains(u8"build\\other"));
        WSC_CHECK(carried.manual.contains(u8"build\\other"));
        // 판정이 바뀐 행: 새 기본(체크 안 함)을 따르고 손 표시를 지운다.
        WSC_CHECK(carried.checked.contains(u8"build\\trial") == false);
        WSC_CHECK(carried.manual.contains(u8"build\\trial") == false);
        // 손대지 않은 행: 새 판정의 기본 체크다.
        const std::set<std::u8string> defaults { default_checked_keys(after_rows, after) };
        WSC_CHECK(carried.checked.contains(u8"x64\\Debug") == defaults.contains(u8"x64\\Debug"));

        // 기본 규칙(VS-03)을 끄면 .vs 행이 사라진다. 체크와 손 표시가 함께 빠진다.
        user_rule_set off {};
        off.disabled_rules = { u8"VS-03" };
        const classification without { classify(result, rules_options(off), read_text_file {}) };
        const std::vector<artifact_row> without_rows { build_artifact_rows(result, without) };
        const carried_checks dropped { carry_checks(before_rows, before, checked, manual, without_rows, without) };
        WSC_CHECK(dropped.checked.contains(u8".vs") == false);
        WSC_CHECK(dropped.manual.contains(u8".vs") == false);
        WSC_CHECK(dropped.checked.contains(u8"build\\other"));

        // 기본 체크 설정(검토 M)을 바꾸면 손대지 않은 행은 모두 새 기본을 따르고, 손댄 행은 그대로다.
        classify_options medium_on {};
        medium_on.check_medium_by_default = true;
        const classification medium { classify(result, medium_on, read_text_file {}) };
        const std::vector<artifact_row> medium_rows { build_artifact_rows(result, medium) };
        const std::set<std::u8string> untouched_manual {};
        const std::set<std::u8string> untouched_checked { default_checked_keys(before_rows, before) };
        const carried_checks flipped { carry_checks(before_rows, before, untouched_checked, untouched_manual, medium_rows, medium) };
        WSC_CHECK(flipped.checked == default_checked_keys(medium_rows, medium));
        WSC_CHECK(flipped.manual.empty());
        const carried_checks kept { carry_checks(before_rows, before, checked, manual, medium_rows, medium) };
        WSC_CHECK(kept.checked.contains(u8".vs") == false);
    }

    WSC_TEST("elevation: the file menu and palette request elevation only from an idle non-admin window")
    {
        const auto has_restart = [](const app_state& state)
        {
            const auto items { menu_items(state, menu_file) };
            const auto commands { palette_commands(state) };
            const auto item { std::ranges::find(items, command_ids::restart_elevated, &luil::menu_item_config::key) };
            const auto command { std::ranges::find(commands, command_ids::restart_elevated, &luil::app_command::id) };
            WSC_CHECK((item == items.end()) == (command == commands.end()));
            return item != items.end() && item->enabled && item->icon != 0 && item->label == u8"관리자 권한으로 다시 시작";
        };
        app_state state {};
        WSC_CHECK(has_restart(state));
        state.stage = app_stage::scanning;
        WSC_CHECK(evaluate_command(state, command_ids::restart_elevated).enabled == false);
        state.stage = app_stage::main;
        state.modal = modal_kind::deleting;
        WSC_CHECK(evaluate_command(state, command_ids::restart_elevated).enabled == false);
        state.modal = modal_kind::none;
        state.is_elevated = true;
        WSC_CHECK(has_restart(state) == false);
        WSC_CHECK(evaluate_command(state, command_ids::restart_elevated).enabled == false);
    }

    WSC_TEST("elevation: only a successful launch closes the old window, cancellation preserves the selection")
    {
        const scratch_folder folder { L"wsc-elevation" };
        const std::filesystem::path root { folder.path() / L"여러 작업 영역" };
        write_file(root / L"ws" / L"CMakeLists.txt", "project(ws)");
        write_file(root / L"ws" / L".vs" / L"Browse.VC.db", "v");
        cleaner_options options {};
        options.theme = theme_choice::dark;
        options.settings_path = (folder.path() / L"test-settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { root.u8string(), open_mode::folder_of_workspaces } });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main; }));
        const auto checked { driver.state().checked };
        WSC_CHECK(checked.empty() == false);
        const auto result { driver.state().result };

        // 실제 host의 양방향 큐를 쓰되 UI 명령을 여기서 받아 UAC를 띄우지 않고 Windows의 응답만 보낸다.
        luil::app_host::config config {};
        config.wake.app_ui_command = [] {};
        config.wake.ui_command = [] {};
        luil::app_host host { std::move(config), driver, nullptr };
        driver.relay().bind(host);
        const auto send = [&host](luil::app_message message)
        {
            const auto ticket { host.post_app_message_ticketed(std::move(message)) };
            for (int round { 0 }; round < 500; ++round)
            {
                if (ticket != 0 && host.acquire_ui_tree() != nullptr && host.acquired_tree_ticket() >= ticket)
                    return true;
                std::this_thread::sleep_for(std::chrono::milliseconds { 5 });
            }
            return false;
        };
        const run_command_intent restart { std::u8string { command_ids::restart_elevated } };
        for (const std::uint32_t error : { 1223u, 5u, 0u })
        {
            WSC_CHECK(send(luil::app_message { restart }));
            WSC_CHECK(send(luil::app_message { restart }));
            WSC_CHECK(send(luil::app_message { run_command_intent { std::u8string { command_ids::close_workspace } } }));
            const auto requests { host.take_app_ui_commands() };
            WSC_CHECK(requests.size() == 1);
            if (requests.size() == 1)
            {
                const std::u8string expected { u8"\"" + root.u8string() + u8"\" \"--folder\" \"--theme=dark\"" };
                WSC_CHECK(requests.front().argument == expected);
            }
            WSC_CHECK(host.take_ui_commands().empty());
            driver.relay().post(luil::app_message { elevation_finished_intent { error } });
            WSC_CHECK(send(luil::app_message { relay_drain_intent {} }));
            const auto commands { host.take_ui_commands() };
            if (error == 0)
                WSC_CHECK(commands.size() == 1 && commands.front() == luil::ui_command::application_exit);
            else
                WSC_CHECK(commands.empty());
        }
        host.shutdown();
        WSC_CHECK(driver.state().checked == checked && driver.state().result == result);
        WSC_CHECK(driver.state().workspace_path == root.u8string());
    }

    WSC_TEST("locale: quick cleanup discovers on request and reviews one cache without scanning siblings")
    {
        const scratch_folder folder { L"plumi-quick-cache" };
        const auto profile { std::filesystem::canonical(folder.path()) / LR"(Google\Chrome\User Data\Default)" };
        const auto cache { profile / L"Cache" / L"Cache_Data" };
        write_file(cache / L"index", "index");
        write_file(cache / L"index-dir" / L"the-real-index", "data");
        write_file(profile / L"Cache" / L"Other" / L"secret.tmp", "sibling");
        write_file(profile / L"Cookies", "cookies");
        write_file(profile / L"History", "history");

        const cleanup_location_roots roots { std::filesystem::canonical(folder.path()).native(), {} };
        const cleanup_location location { cleanup_location_kind::chrome, cache.native(), u8"Default" };
        int discoveries {};
        bool available { true };
        cleaner_options options {};
        options.discover_locations = [&] { ++discoveries; return discover_cleanup_locations_in(roots); };
        options.validate_location = [&](const cleanup_location& value) { return available && is_current_cleanup_location_in(value, roots); };
        options.mover = [](const auto&, const auto&, delete_progress&, std::stop_token) { return std::vector<delete_report_item> {}; };
        cleaner_driver driver { options };
        driver.start();
        const auto& state { driver.state() };
        WSC_CHECK(discoveries == 0);
        const run_command_intent show { std::u8string { command_ids::cleanup_locations } };
        driver.handle(luil::app_message { show });
        WSC_CHECK(discoveries == 1 && state.modal == modal_kind::cleanup_locations);
        WSC_CHECK(state.cleanup_locations == std::vector<cleanup_location> { location });
        cleanup_location forged { location };
        forged.path = profile.native();
        driver.handle(luil::app_message { open_cleanup_location_intent { forged } });
        WSC_CHECK(state.modal == modal_kind::cleanup_locations && state.stage == app_stage::welcome);
        driver.handle(luil::app_message { close_cleanup_locations_intent {} });
        driver.handle(luil::app_message { open_cleanup_location_intent { location } });
        WSC_CHECK(state.stage == app_stage::welcome && !state.active_cleanup);

        driver.handle(luil::app_message { show });
        driver.handle(luil::app_message { open_cleanup_location_intent { location } });
        WSC_CHECK(pump_until(driver, [](const app_state& now) { return now.stage == app_stage::main; }));
        WSC_CHECK(state.active_cleanup == location && state.modal == modal_kind::none);
        WSC_CHECK(state.workspace_name == cleanup_location_label(location));
        WSC_CHECK(state.result && state.result->nodes.size() == 5);
        WSC_CHECK(state.result && find_node_by_relative_path(*state.result, u8"Other") == no_node);
        WSC_CHECK(state.settings.recents.empty() && state.checked.empty());
        driver.handle(luil::app_message { toggle_check_intent { u8"Cache_Data" } });
        WSC_CHECK(state.checked.size() == 1);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::rescan } } });
        WSC_CHECK(pump_until(driver, [](const app_state& now) { return now.stage == app_stage::main; }));
        WSC_CHECK(state.checked.empty());
        driver.handle(luil::app_message { toggle_check_intent { u8"Cache_Data" } });
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(state.confirm && state.confirm->quick_cleanup && !state.confirm->can_confirm());
        if (state.confirm && state.confirm->plan && state.confirm->plan->items.size() == 1)
        {
            delete_report_item report { .item = state.confirm->plan->items.front() };
            WSC_CHECK(report.item.path == cache.native() && report.item.rule_id == u8"QC-01");
            WSC_CHECK(revalidate_delete_item(report, *state.result, {}));
            std::filesystem::rename(cache / L"index", profile / L"removed-index");
            WSC_CHECK(!revalidate_delete_item(report, *state.result, {}));
            WSC_CHECK(report.skip_reason == delete_skip_reason::missing);
            std::filesystem::rename(profile / L"removed-index", cache / L"index");
            write_file(cache / L"new-entry", "changed after review");
            WSC_CHECK(!revalidate_delete_item(report, *state.result, {}));
        }
        else
            WSC_CHECK(false);
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::recycle } });
        WSC_CHECK(state.modal == modal_kind::confirm_delete);
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::toggle_acknowledged } });
        WSC_CHECK(state.confirm && state.confirm->can_confirm());
        available = false;
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::recycle } });
        WSC_CHECK(state.modal == modal_kind::none && !state.confirm && !state.delete_result);

        // 같은 상위 폴더를 직접 열면 빠른 정리의 단일 자식 제한과 별도 판정은 남지 않는다.
        driver.handle(luil::app_message { open_workspace_intent { cache.parent_path().u8string(), open_mode::workspace } });
        WSC_CHECK(pump_until(driver, [](const app_state& now) { return now.stage == app_stage::main; }));
        WSC_CHECK(!state.active_cleanup && state.settings.recents.size() == 1);
        WSC_CHECK(state.result && find_node_by_relative_path(*state.result, u8"Other") != no_node);
        driver.stop_workers();
    }

    WSC_TEST("locale: a completed browser cleanup keeps its report and refreshes the picker")
    {
        const scratch_folder folder { L"plumi-quick-report" };
        const auto root { std::filesystem::canonical(folder.path()) };
        const auto profile { root / LR"(Mozilla\Firefox\Profiles\abc.default-release)" };
        const auto cache { profile / L"cache2" / L"entries" };
        write_file(cache / L"ABC123", "cache");
        write_file(profile / L"cache2" / L"index", "sibling");
        write_file(profile / L"cookies.sqlite", "profile");
        const cleanup_location_roots roots { root.native(), {} };
        cleaner_options options {};
        options.initial_cleanup = true;
        options.initial_workspace = cache.u8string();
        options.discover_locations = [&] { return discover_cleanup_locations_in(roots); };
        options.validate_location = [&](const cleanup_location& value) { return is_current_cleanup_location_in(value, roots); };
        // 실제 휴지통 대신 테스트 폴더 안에서 캐시의 위치만 바꾼다.
        options.mover = [&](const std::vector<delete_item>& items, const std::wstring&, delete_progress&, std::stop_token)
        {
            if (items.size() != 1 || items.front().path != cache.native())
                return std::vector<delete_report_item> {};
            std::filesystem::rename(cache, root / L"moved");
            return std::vector<delete_report_item> { { .item = items.front(), .outcome = delete_outcome::recycled } };
        };
        cleaner_driver driver { options };
        driver.start();
        const auto& state { driver.state() };
        WSC_CHECK(pump_until(driver, [](const app_state& now) { return now.stage == app_stage::main; }));
        driver.handle(luil::app_message { toggle_check_intent { u8"entries" } });
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(state.confirm && !state.confirm->can_confirm());
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::toggle_acknowledged } });
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::recycle } });
        WSC_CHECK(pump_until(driver, [](const app_state& now) { return now.delete_result.has_value(); }));
        WSC_CHECK(state.delete_result && state.delete_result->moved_count == 1);
        WSC_CHECK(std::filesystem::exists(root / L"moved" / L"ABC123"));
        WSC_CHECK(std::filesystem::exists(profile / L"cache2" / L"index"));
        WSC_CHECK(std::filesystem::exists(profile / L"cookies.sqlite"));
        driver.handle(luil::app_message { close_result_intent {} });
        WSC_CHECK(state.stage == app_stage::welcome && state.modal == modal_kind::cleanup_locations);
        WSC_CHECK(!state.active_cleanup && state.cleanup_locations.empty() && state.settings.recents.empty());
        driver.stop_workers();
    }

    WSC_TEST("locale: quick cleanup validates restart paths and limits Temp to old files")
    {
        const scratch_folder folder { L"plumi-quick-temp" };
        const auto root { std::filesystem::canonical(folder.path()) };
        const auto temp { root / L"Temp" };
        write_file(temp / L"old.tmp", "old");
        write_file(temp / L"recent.tmp", "still in use");
        write_file(temp / L"notes.txt", "notes");
        const auto old { std::filesystem::file_time_type::clock::now() - std::chrono::hours { 24 * 8 } };
        std::filesystem::last_write_time(temp / L"old.tmp", old);
        std::filesystem::last_write_time(temp / L"notes.txt", old);

        const cleanup_location_roots roots { root.native(), {} };
        cleaner_options options {};
        options.is_elevated = true;
        options.initial_cleanup = true;
        options.initial_workspace = root.u8string();
        options.discover_locations = [&] { return discover_cleanup_locations_in(roots); };
        options.validate_location = [&](const cleanup_location& value) { return is_current_cleanup_location_in(value, roots); };
        options.mover = [](const auto&, const auto&, delete_progress&, std::stop_token) { return std::vector<delete_report_item> {}; };
        {
            cleaner_driver invalid { options };
            invalid.start();
            WSC_CHECK(invalid.state().stage == app_stage::welcome && !invalid.state().active_cleanup);
            WSC_CHECK(invalid.state().workspace_path.empty() && !invalid.state().toasts.empty());
            invalid.stop_workers();
        }
        options.initial_workspace = temp.u8string();
        cleaner_driver driver { options };
        driver.start();
        const auto& state { driver.state() };
        WSC_CHECK(pump_until(driver, [](const app_state& now) { return now.stage == app_stage::main; }));
        WSC_CHECK(state.active_cleanup && state.active_cleanup->kind == cleanup_location_kind::user_temp);
        WSC_CHECK(state.settings.recents.empty() && state.checked.empty());
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::check_all } } });
        WSC_CHECK(state.checked.size() == 1 && state.checked.contains(u8"old.tmp"));
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(state.confirm && state.confirm->quick_cleanup && state.confirm->elevated && !state.confirm->can_confirm());
        if (state.confirm && state.confirm->plan && state.confirm->plan->items.size() == 1)
        {
            delete_report_item report { .item = state.confirm->plan->items.front() };
            WSC_CHECK(report.item.path == (temp / L"old.tmp").native() && report.item.rule_id == u8"QT-01");
            WSC_CHECK(revalidate_delete_item(report, *state.result, {}));
            write_file(temp / L"old.tmp", "file changed after scan");
            WSC_CHECK(!revalidate_delete_item(report, *state.result, {}));
        }
        else
            WSC_CHECK(false);
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::cancel } });
        driver.stop_workers();
    }

    WSC_TEST("elevation: administrator scans start unchecked and recycling requires fresh acknowledgement")
    {
        const scratch_folder folder { L"wsc-admin-review" };
        write_file(folder.path() / L"CMakeLists.txt", "project(ws)");
        write_file(folder.path() / L".vs" / L"Browse.VC.db", "v");
        cleaner_options options {};
        options.is_elevated = true;
        options.initial_workspace = folder.path().u8string();
        options.fixed_drive = [](const std::wstring&) { return true; };
        options.mover = [](const auto&, const auto&, delete_progress&, std::stop_token) { return std::vector<delete_report_item> {}; };
        cleaner_driver driver { options };
        driver.start();
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main; }));
        const auto& state { driver.state() };
        WSC_CHECK(state.checked.empty());
        driver.handle(luil::app_message { toggle_check_intent { u8".vs" } });
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(state.confirm.has_value() && state.confirm->elevated && state.confirm->can_confirm() == false);
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::recycle } });
        WSC_CHECK(state.modal == modal_kind::confirm_delete);
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::toggle_acknowledged } });
        WSC_CHECK(state.confirm.has_value() && state.confirm->can_confirm());
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::cancel } });
        driver.stop_workers();
    }

    WSC_TEST("driver: key color applies immediately and survives theme changes and restart")
    {
        const scratch_folder folder { L"wsc-driver-accent" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.theme = theme_choice::light;
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.make_frame()->appearance.accent_id == luil::default_accent_id);
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::settings } } });
            driver.handle(luil::app_message { settings_accent_intent { u8"indigo" } });
            WSC_CHECK(driver.make_frame()->appearance.accent_id == u8"indigo");
            WSC_CHECK(driver.state().theme_override == theme_choice::light);
            WSC_CHECK(load_settings(options.settings_path).settings.accent_id == u8"indigo");

            driver.handle(luil::app_message { settings_accent_intent { u8"unknown" } });
            driver.handle(luil::app_message { close_settings_intent {} });
            driver.handle(luil::app_message { settings_accent_intent { u8"blue" } });
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::theme_dark } } });
            WSC_CHECK(driver.make_frame()->appearance.accent_id == u8"indigo");
            driver.stop_workers();
        }
        options.theme.reset();
        cleaner_driver relaunched { options };
        const auto frame { relaunched.make_frame() };
        WSC_CHECK(frame->appearance.theme == luil::theme_preference::dark);
        WSC_CHECK(frame->appearance.accent_id == u8"indigo");
        relaunched.stop_workers();
    }

    WSC_TEST("driver: settings load at start, every change saves, and a relaunch keeps it")
    {
        const scratch_folder folder { L"wsc-driver-settings" };
        const std::wstring settings_path { (folder.path() / L"settings.json").native() };
        std::vector<std::u8string> opened {};
        cleaner_options options {};
        options.settings_path = settings_path;
        options.shell.open_folder = [&opened](const std::u8string& path)
        {
            opened.push_back(path);
            return true;
        };
        options.shell.reveal = [](const std::u8string&) { return true; };
        options.shell.copy = [](const std::u8string&) { return true; };

        {
            cleaner_driver driver { options };
            // 없는 파일은 기본값이고 알리지 않는다.
            WSC_CHECK(driver.state().toasts.empty());

            // 규칙 ▸ 기본 규칙 ▸ Visual Studio 캐시를 끈다 → 저장하고 되돌리기 알림을 띄운다.
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::builtin_prefix } + u8"vs-cache" } });
            WSC_CHECK(disables(driver.state().settings, u8"VS-03"));
            const settings_load_result saved { load_settings(settings_path) };
            WSC_CHECK(saved.found && saved.ok && disables(saved.settings, u8"VS-03"));
            WSC_CHECK_EQ(std::size_t { 1 }, driver.state().toasts.size());
            if (driver.state().toasts.empty() == false)
            {
                const app_toast toast { driver.state().toasts.back() };
                WSC_CHECK(toast.action == toast_action::undo_builtin_rules);
                WSC_CHECK(toast.action_label == u8"되돌리기");
                driver.handle(luil::app_message { toast_action_intent { toast.id } });
                WSC_CHECK(disables(driver.state().settings, u8"VS-03") == false);
                WSC_CHECK(disables(load_settings(settings_path).settings, u8"VS-03") == false);
            }

            // 보호 규칙은 끄지 않는다(can_disable_builtin_rule). 다시 끄고 그대로 둔다.
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::builtin_prefix } + u8"vs-cache" } });
            WSC_CHECK(std::ranges::all_of(driver.state().settings.user_rules.disabled_rules, [](const std::u8string& rule) { return can_disable_builtin_rule(rule); }));

            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::hide_protected } } });
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::theme_dark } } });
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::basis_logical } } });
            const settings_load_result changed { load_settings(settings_path) };
            WSC_CHECK(changed.settings.hide_protected_rows);
            WSC_CHECK(changed.settings.theme == theme_choice::dark);
            WSC_CHECK(changed.settings.basis == size_basis::logical);

            // 도움말 ▸ 로그 폴더 열기: 없으면 만들지 않고 알린다.
            const std::filesystem::path logs { folder.path() / L"logs" };
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::open_logs } } });
            WSC_CHECK(opened.empty());
            WSC_CHECK(std::filesystem::exists(logs) == false);
            WSC_CHECK(driver.state().toasts.empty() == false && has_text(driver.state().toasts.back().text, u8"삭제 기록"));
            std::filesystem::create_directories(logs);
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::open_logs } } });
            WSC_CHECK_EQ(std::size_t { 1 }, opened.size());
            driver.stop_workers();
        }

        // 다시 띄우면 그대로다.
        {
            cleaner_driver relaunched { options };
            WSC_CHECK(relaunched.state().toasts.empty());
            WSC_CHECK(disables(relaunched.state().settings, u8"VS-03"));
            WSC_CHECK(relaunched.state().settings.hide_protected_rows);
            WSC_CHECK(relaunched.state().settings.theme == theme_choice::dark);
            WSC_CHECK(effective_theme(relaunched.state()) == theme_choice::dark);
            relaunched.stop_workers();
        }

        // 깨진 파일은 경고 막대(닫을 수 없음)로 알리고 기본값으로 시작한다. 시작 토스트는 없다.
        write_file(settings_path, "{ broken");
        {
            cleaner_driver broken { options };
            WSC_CHECK(broken.state().toasts.empty());
            WSC_CHECK(broken.state().settings_issue == settings_trouble::damaged_moved);
            WSC_CHECK(broken.state().settings.hide_protected_rows == false);
            broken.stop_workers();
        }

        // 경로가 비면(테스트 기본) 읽지도 쓰지도 않는다.
        {
            cleaner_options none {};
            cleaner_driver driver { none };
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::hide_protected } } });
            WSC_CHECK(driver.state().settings.hide_protected_rows);
            WSC_CHECK(driver.state().toasts.empty());
            driver.stop_workers();
        }
    }

    WSC_TEST("driver: turning a built-in rule off re-classifies without a rescan and keeps manual checks")
    {
        const scratch_folder folder { L"wsc-driver-reclassify" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        write_file(workspace / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
        write_file(workspace / L"build" / L"other" / L"data.bin", std::string(3000, 'd'));
        write_file(workspace / L"src" / L"main.cpp", "int main() {}");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };

        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        WSC_CHECK(own_verdict(driver.state(), u8".vs") != nullptr && own_verdict(driver.state(), u8".vs")->rule_id == u8"VS-03");
        const std::shared_ptr<const scan_result> scanned { driver.state().result };
        const verdict* const guess { own_verdict(driver.state(), u8"build\\other") };
        WSC_CHECK(guess != nullptr);
        const bool other_default { driver.state().checked.contains(u8"build\\other") };
        // 손으로 build\other의 체크를 뒤집는다.
        driver.handle(luil::app_message { toggle_check_intent { u8"build\\other" } });
        WSC_CHECK(driver.state().checked.contains(u8"build\\other") != other_default);

        const std::shared_ptr<const classification> first { driver.state().classes };
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::builtin_prefix } + u8"vs-cache" } });
        WSC_CHECK(pump_until(driver, [&first](const app_state& state) { return state.classes != first && state.stage == app_stage::main; }));
        // 스캔 결과는 그대로이고 판정만 바뀌었다.
        WSC_CHECK(driver.state().result == scanned);
        WSC_CHECK(own_verdict(driver.state(), u8".vs") == nullptr);
        WSC_CHECK(driver.state().checked.contains(u8".vs") == false);
        WSC_CHECK(driver.state().checked.contains(u8"build\\other") != other_default);
        WSC_CHECK(disables(load_settings(options.settings_path).settings, u8"VS-03"));

        // 되돌리면 .vs가 돌아오고 앞의 체크가 그대로 돌아온다.
        const std::shared_ptr<const classification> second { driver.state().classes };
        const std::uint64_t toast { driver.state().toasts.empty() ? 0 : driver.state().toasts.front().id };
        driver.handle(luil::app_message { toast_action_intent { toast } });
        WSC_CHECK(pump_until(driver, [&second](const app_state& state) { return state.classes != second && state.stage == app_stage::main; }));
        WSC_CHECK(own_verdict(driver.state(), u8".vs") != nullptr);
        WSC_CHECK(driver.state().checked.contains(u8".vs"));
        WSC_CHECK(driver.state().checked.contains(u8"build\\other") != other_default);
        WSC_CHECK(driver.state().result == scanned);
        driver.stop_workers();
    }

    WSC_TEST("presentation: table keys go through the command table and the search box keeps its own keys")
    {
        // 실제 작업 화면을 짓고 앱 정책을 끼운 입력 처리에 누름·키를 넣는다. 표가 Space·Enter를 삼키지 않아야
        // 명령 표의 체크(Space)와 확대(Enter)가 갈린다. 찾기 칸에 초점이 있으면 수식 없는 키는 칸의 것이다.
        tree_builder tree { L"C:\\ws\\proj" };
        const node_index vs { tree.directory(0, u8".vs") };
        tree.file(vs, u8"Browse.VC.db", 900000);
        const node_index pycache { tree.directory(0, u8"__pycache__") };
        tree.file(pycache, u8"a.pyc", 300000);
        const node_index src { tree.directory(0, u8"src") };
        tree.file(src, u8"main.cpp", 100000);
        const auto result { std::make_shared<const scan_result>(tree.build()) };
        const auto classes { std::make_shared<const classification>(classify(*result, rules_options({}), read_text_file {})) };
        app_state state { judged_state(result, classes) };
        state.workspace_name = u8"proj";
        state.row_items = std::make_shared<const std::vector<luil::virtual_list_item>>(build_visible_items(state));
        WSC_CHECK(state.row_items->empty() == false);

        constexpr float width { 1280.0f };
        constexpr float height { 800.0f };
        const luil::size_f area { treemap_area_size(state, width, height, 1.0f) };
        const auto model { build_treemap_model(*result, *classes, state.zoom, area.width, area.height) };
        const auto tree_view { std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(build_workspace_view(state, width, height, 1.0f, model), { 0.0f, 0.0f, width, height }, 1.0f)) };
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(tree_view);

        const auto command_of = [](const std::vector<luil::input_action>& actions) -> std::optional<std::u8string>
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                {
                    if (const run_command_intent* const run { message->get<run_command_intent>() }; run != nullptr)
                        return run->id;
                }
            }
            return std::nullopt;
        };
        const auto key = [&controller](const luil::key_code code, const bool control = false)
        {
            luil::key_pressed_event event {};
            event.key = code;
            event.control = control;
            return controller.process(event);
        };
        const auto click = [&controller](const luil::ui_element& element)
        {
            const luil::rect_f box { element.bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            const std::chrono::steady_clock::time_point start {};
            static_cast<void>(controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }));
            return controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } });
        };

        // 표의 한 행(크기 칸)을 누르면 그 행을 고르고 초점이 표에 선다.
        const luil::ui_element* const cell { tree_view->find(luil::ui_element_id { kind_cell, u8"size:.vs" }) };
        WSC_CHECK(cell != nullptr);
        if (cell == nullptr)
            return;

        // 작업 영역을 연 뒤에도 폴더를 표·트리맵 위에 놓으면 받는다(표는 작업 영역 틀, 크기 지도는 자기).
        {
            luil::drag_payload files {};
            files.files.push_back(u8"C:\\other");
            const luil::rect_f cell_box { cell->bounds() };
            const luil::drop_hit_result over_table { tree_view->drop_hit_test(cell_box.x + cell_box.width / 2.0f, cell_box.y + cell_box.height / 2.0f, files) };
            WSC_CHECK(over_table.target != nullptr && over_table.target->id().owner == u8"workspace");
            const luil::drop_hit_result over_map { tree_view->drop_hit_test(width / 4.0f, height / 2.0f, files) };
            // 크기 지도는 불투명해 틀까지 가리므로 자기가 받는다(같은 drop_folder_intent).
            WSC_CHECK(over_map.target != nullptr && (over_map.target->id().owner == u8"treemap" || over_map.target->id().owner == u8"workspace"));
        }
        static_cast<void>(click(*cell));
        WSC_CHECK(controller.snapshot().focused.kind == luil::ui_element_kind::virtual_list);

        // Space는 체크, Enter는 확대다. 둘이 한 메시지로 합쳐지지 않는다.
        WSC_CHECK(command_of(key(luil::key_code::space)) == std::u8string { command_ids::check_selected });
        WSC_CHECK(command_of(key(luil::key_code::enter)) == std::u8string { command_ids::zoom });
        WSC_CHECK(command_of(key(luil::key_code::key_f, true)) == std::u8string { command_ids::find });

        // 찾기 칸에 초점이 있으면 Space·Backspace·글자는 명령이 아니고, Ctrl+A는 칸의 전체 선택이다.
        const luil::ui_element* const search { tree_view->find(luil::ui_element_id { kind_search_input, std::u8string { search_input_owner } }) };
        WSC_CHECK(search != nullptr);
        if (search == nullptr)
            return;
        static_cast<void>(click(*search));
        WSC_CHECK(controller.snapshot().focused == luil::ui_element_id(kind_search_input, std::u8string { search_input_owner }));
        WSC_CHECK(command_of(key(luil::key_code::space)).has_value() == false);
        WSC_CHECK(command_of(key(luil::key_code::backspace)).has_value() == false);
        WSC_CHECK(command_of(key(luil::key_code::enter)).has_value() == false);
        WSC_CHECK(command_of(key(luil::key_code::key_a, true)).has_value() == false);
        // Ctrl 조합과 기능 키는 칸 안에서도 명령이다.
        WSC_CHECK(command_of(key(luil::key_code::f5)) == std::u8string { command_ids::rescan });
    }

    WSC_TEST("welcome: recent date text says today, yesterday, the day, or the year")
    {
        const auto at = [](const int year, const int month, const int day, const int hour, const int minute)
        {
            std::tm value {};
            value.tm_year = year - 1900;
            value.tm_mon = month - 1;
            value.tm_mday = day;
            value.tm_hour = hour;
            value.tm_min = minute;
            return value;
        };
        const std::tm today { at(2026, 12, 13, 9, 0) };
        WSC_CHECK(recent_date_text(at(2026, 12, 13, 14, 32), today) == u8"오늘 14:32");
        WSC_CHECK(recent_date_text(at(2026, 12, 12, 21, 5), today) == u8"어제 21:05");
        WSC_CHECK(recent_date_text(at(2026, 12, 9, 8, 0), today) == u8"12월 9일");
        WSC_CHECK(recent_date_text(at(2025, 12, 9, 8, 0), today) == u8"2025년 12월 9일");
        // 해를 넘긴 어제는 "어제"다(날짜로 센다).
        WSC_CHECK(recent_date_text(at(2025, 12, 31, 23, 59), at(2026, 1, 1, 0, 1)) == u8"어제 23:59");
        WSC_CHECK(recent_date_text(0, std::chrono::system_clock::now()) == u8"—");
    }

    WSC_TEST("fix: 제목 줄은 끝 요소를 늘 오른쪽 끝에 두고, 좁으면 이름을 줄인 뒤 배지를 뒤에서부터 숨긴다")
    {
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            for (const float width : { 420.0f, 260.0f, 180.0f })
            {
                auto row { std::make_unique<title_row>(u8"t-row", 6.0f) };
                row->set_name(make_label(u8"t-name", u8"very-long-generated-output-folder-name-that-does-not-fit", 13.0f));
                row->add_badge(make_neutral_badge(u8"t-badge-1", u8"후보 B"));
                row->add_badge(make_neutral_badge(u8"t-badge-2", u8"재빌드 R1"));
                row->add_badge(make_neutral_badge(u8"t-badge-3", u8"CMake 빌드 트리"));
                row->set_trailing(make_label(u8"t-end", u8"체크", 12.0f), 12.0f);
                const luil::rect_f box { 0.0f, 0.0f, width * scale, 20.0f * scale };
                const luil::ui_tree tree { luil::make_arranged_tree(std::move(row), box, scale) };
                const luil::ui_element* const name { tree.find({ kind_label, u8"t-name" }) };
                const luil::ui_element* const end { tree.find({ kind_label, u8"t-end" }) };
                WSC_CHECK(name != nullptr && end != nullptr);
                if (name == nullptr || end == nullptr)
                    continue;
                // 끝 요소는 오른쪽 끝에 붙고 제 폭을 다 받는다.
                WSC_CHECK(std::abs(end->bounds().x + end->bounds().width - box.width) < 0.5f);
                WSC_CHECK(end->bounds().width > 8.0f * scale);
                // 보이는 것은 모두 끝 요소 앞(빈 자리 12)에서 멈추고 서로 겹치지 않는다.
                float right { name->bounds().x + name->bounds().width };
                WSC_CHECK(name->bounds().width >= std::min(72.0f * scale, box.width) - 0.5f || width < 120.0f);
                int hidden { 0 };
                for (const std::u8string_view owner : { u8"t-badge-1", u8"t-badge-2", u8"t-badge-3" })
                {
                    const luil::ui_element* const badge { tree.find({ kind_mark, std::u8string { owner } }) };
                    WSC_CHECK(badge != nullptr);
                    if (badge == nullptr)
                        continue;
                    if (badge->visible() == false)
                    {
                        ++hidden;
                        continue;
                    }
                    // 앞 배지가 숨었는데 뒤 배지가 보이면 안 된다(뒤에서부터 숨긴다).
                    WSC_CHECK(hidden == 0);
                    WSC_CHECK(badge->bounds().x >= right - 0.5f);
                    right = badge->bounds().x + badge->bounds().width;
                }
                WSC_CHECK(right <= end->bounds().x - 12.0f * scale + 0.5f);
                // 넓으면 배지를 다 보이고, 아주 좁으면 적어도 하나는 숨긴다.
                if (width >= 420.0f)
                    WSC_CHECK(hidden == 0);
                if (width <= 180.0f)
                    WSC_CHECK(hidden > 0);
            }
        }
    }

    WSC_TEST("fix: 확인 목록과 요약 막대·작업 영역별 체크 몫은 체크한 행의 한 계획이다(나눠 지우는 후보·의심 행·사이드바 거르기)")
    {
        const scratch_folder folder { L"wsc-fix-one-plan" };
        const std::filesystem::path root { folder.path() / L"many" };
        const auto slashed = [](const std::filesystem::path& path)
        {
            const std::u8string wide { to_utf8(path.native()) };
            std::string text { wide.begin(), wide.end() };
            std::ranges::replace(text, '\\', '/');
            return text;
        };
        // ws-a: 빌드 트리 안에 중첩 작업 트리(wt\.git 파일)가 있어 나눠 지운다. ws-b: 손으로 쓴 글이 든 정리 조건 후보(의심)와 .vs.
        const std::filesystem::path alpha { root / L"ws-a" };
        const std::filesystem::path tree { alpha / L"build" / L"vs2026" };
        write_file(alpha / L"CMakeLists.txt", "project(a)");
        write_file(alpha / L".git" / L"HEAD", "ref: refs/heads/main");
        write_file(tree / L"CMakeCache.txt", "CMAKE_CACHEFILE_DIR:INTERNAL=" + slashed(tree) + "\r\nCMAKE_HOME_DIRECTORY:INTERNAL=" + slashed(alpha) + "\r\n");
        write_file(tree / L"CMakeFiles" / L"cmake.check_cache", "x");
        write_file(tree / L"app.lib", std::string(7000, 'l'));
        write_file(tree / L"tools" / L"out" / L"t.exe", std::string(3000, 't'));
        write_file(tree / L"tools" / L"wt" / L".git", "gitdir: elsewhere");
        write_file(tree / L"tools" / L"wt" / L"keep.cpp", "int keep;");
        write_file(alpha / L".vs" / L"Browse.VC.db", std::string(4000, 'v'));
        const std::filesystem::path beta { root / L"ws-b" };
        write_file(beta / L"CMakeLists.txt", "project(b)");
        write_file(beta / L".git" / L"HEAD", "ref: refs/heads/main");
        write_file(beta / L".vs" / L"Browse.VC.db", std::string(5000, 'w'));
        write_file(beta / L"gen" / L"out.bin", std::string(6000, 'g'));
        write_file(beta / L"gen" / L"notes.md", "hand-written");
        saved_settings seed {};
        seed.user_rules.rules.push_back(quick_user_rule(u8"US-1", user_match_kind::folder_name, u8"gen", confidence::high, true));
        const std::wstring settings_path { (folder.path() / L"settings.json").native() };
        WSC_CHECK(save_settings(settings_path, seed));
        cleaner_options options {};
        options.settings_path = settings_path;
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        const app_state& state { driver.state() };
        if (state.rows == nullptr || state.overview == nullptr)
        {
            WSC_CHECK(false);
            driver.stop_workers();
            return;
        }
        // 확인 목록 · 요약 막대 · 작업 영역별 몫이 체크한 행의 계획 하나와 같은지 본다.
        const auto agrees = [&driver, &state]
        {
            const delete_plan expected { checked_delete_plan(*state.result, *state.classes, *state.rows, state.checked) };
            WSC_CHECK_EQ(expected.items.size(), state.totals.selected_count);
            WSC_CHECK_EQ(expected.total_bytes, state.totals.selected_bytes);
            std::size_t count { 0 };
            std::uint64_t bytes { 0 };
            for (const workspace_summary& summary : state.overview->workspaces)
            {
                count += summary.checked_count;
                bytes += summary.checked_bytes;
            }
            WSC_CHECK_EQ(expected.items.size(), count);
            WSC_CHECK_EQ(expected.total_bytes, bytes);
            // 계획의 항목은 모두 체크한 행(체크할 수 있는 행) 안이고, 체크한 행은 모두 계획에 한 항목 이상을 낸다(서로 품지 않으면).
            std::set<std::u8string> checked_rows {};
            for (const artifact_row& row : *state.rows)
            {
                if (row.checkable && state.checked.contains(row.key))
                    checked_rows.insert(row.key);
            }
            for (const delete_item& item : expected.items)
            {
                const std::u8string key { node_relative_path(*state.result, item.node) };
                const bool inside { std::ranges::any_of(checked_rows, [&key](const std::u8string& row) { return key == row || key.starts_with(row + u8"\\"); }) };
                WSC_CHECK(inside);
            }
            for (const std::u8string& row : checked_rows)
            {
                const bool has_item { std::ranges::any_of(expected.items, [&](const delete_item& item)
                    {
                        const std::u8string key { node_relative_path(*state.result, item.node) };
                        return key == row || key.starts_with(row + u8"\\");
                    })
                };
                WSC_CHECK(has_item);
            }
            if (expected.items.empty())
                return;
            driver.handle(luil::app_message { request_delete_intent {} });
            WSC_CHECK(state.modal == modal_kind::confirm_delete && state.confirm.has_value() && state.confirm->plan != nullptr);
            if (state.confirm.has_value() && state.confirm->plan != nullptr)
            {
                WSC_CHECK_EQ(expected.items.size(), state.confirm->plan->items.size());
                WSC_CHECK_EQ(expected.total_bytes, state.confirm->plan->total_bytes);
                for (std::size_t index = 0; index < expected.items.size() && index < state.confirm->plan->items.size(); ++index)
                    WSC_CHECK(expected.items[index].node == state.confirm->plan->items[index].node);
                // fix(verify F7): 사이드바로 한 작업 영역만 보는데 다른 작업 영역의 체크가 들었으면 경고 절 맨 앞이 그것을 말한다.
                const bool hidden_rows {
                    state.workspace_filter.empty() == false
                    && std::ranges::any_of(checked_rows, [&state](const std::u8string& key) { return key.starts_with(state.workspace_filter + u8"\\") == false; })
                };
                const bool warned { state.confirm->warnings.empty() == false && state.confirm->warnings.front().find(u8"다른 작업 영역 1곳") != std::u8string::npos };
                WSC_CHECK(warned == hidden_rows);
            }
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
            WSC_CHECK(state.modal == modal_kind::none);
        };

        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::check_all } } });
        // 나눠 지우는 후보가 들었는지 본다(이 시험이 그 길을 탄다).
        const artifact_row* const split { find_row(*state.rows, u8"ws-a\\build\\vs2026") };
        WSC_CHECK(split != nullptr && split->checkable && state.checked.contains(u8"ws-a\\build\\vs2026"));
        if (split != nullptr)
            WSC_CHECK(state.classes->verdicts[split->verdict_index].unit == delete_unit_kind::split);
        // 의심 행은 일괄로 체크되지 않는다.
        const artifact_row* const suspect { find_row(*state.rows, u8"ws-b\\gen") };
        WSC_CHECK(suspect != nullptr && suspect->handwritten_suspect && state.checked.contains(u8"ws-b\\gen") == false);
        agrees();
        // 의심 행을 한 행 체크로 더한다.
        driver.handle(luil::app_message { toggle_check_intent { u8"ws-b\\gen" } });
        WSC_CHECK(state.checked.contains(u8"ws-b\\gen"));
        agrees();
        // 사이드바로 ws-a만 보아도 체크와 확인 목록은 그대로다(보이지 않는 ws-b 행도 든다).
        driver.handle(luil::app_message { select_workspace_intent { u8"ws-a" } });
        WSC_CHECK(state.workspace_filter == u8"ws-a");
        agrees();
        // 한 행을 풀면 셋이 함께 준다.
        driver.handle(luil::app_message { toggle_check_intent { u8"ws-a\\build\\vs2026" } });
        WSC_CHECK(state.checked.contains(u8"ws-a\\build\\vs2026") == false);
        agrees();
        driver.stop_workers();
    }

    WSC_TEST("presentation: the root of a folder of workspaces says how many it found")
    {
        tree_builder tree { L"C:\\ws\\many" };
        const node_index alpha { tree.directory(0, u8"alpha", node_flag::has_cmake_lists) };
        tree.file(alpha, u8"CMakeLists.txt", 100);
        const node_index beta { tree.directory(0, u8"beta") };
        tree.file(beta, u8"app.sln", 100);
        const auto result { std::make_shared<const scan_result>(tree.build()) };
        classify_options options { rules_options({}) };
        options.mode = open_mode::folder_of_workspaces;
        const auto classes { std::make_shared<const classification>(classify(*result, options, read_text_file {})) };
        app_state state { judged_state(result, classes) };
        state.workspace_name = u8"many";
        state.mode = open_mode::folder_of_workspaces;
        WSC_CHECK_EQ(std::size_t { 2 }, classes->workspaces.size());

        const auto has_badge = [](const app_state& value, const std::u8string_view owner) -> std::optional<std::u8string>
        {
            detail_card_view card { build_detail_card(value) };
            if (card.element == nullptr)
                return std::nullopt;
            const luil::ui_tree arranged { luil::make_arranged_tree(std::move(card.element), { 0.0f, 0.0f, 360.0f, card.height }, 1.0f) };
            const luil::ui_element* const badge { arranged.find(luil::ui_element_id { kind_mark, std::u8string { owner } }) };
            if (badge == nullptr)
                return std::nullopt;
            return badge->accessibility().name;
        };
        WSC_CHECK(has_badge(state, u8"detail-badge-mode") == u8"여러 작업 영역");
        WSC_CHECK(has_badge(state, u8"detail-badge-workspaces") == u8"작업 영역 2개");
        // 작업 영역 하나로 연 루트에는 달지 않는다.
        state.mode = open_mode::workspace;
        WSC_CHECK(has_badge(state, u8"detail-badge-workspaces").has_value() == false);
    }

    WSC_TEST("driver: open modes record recents, keep their sizes, and fill the workspace count")
    {
        const scratch_folder folder { L"wsc-driver-recents" };
        const std::filesystem::path single { folder.path() / L"single" };
        write_file(single / L"CMakeLists.txt", "project(single)");
        write_file(single / L"build" / L"CMakeCache.txt", "CMAKE_HOME_DIRECTORY:INTERNAL=x");
        write_file(single / L"build" / L"out.bin", std::string(8000, 'b'));
        const std::filesystem::path many { folder.path() / L"many" };
        write_file(many / L"a" / L"CMakeLists.txt", "project(a)");
        write_file(many / L"a" / L"src" / L"a.cpp", "int a;");
        write_file(many / L"b" / L"app.sln", "sln");
        write_file(many / L"b" / L"x.cpp", "int x;");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };

        // 끌어 놓은 폴더: 바로 아래에 CMakeLists.txt가 있으면 작업 영역, 없으면 폴더 열기다.
        WSC_CHECK(open_mode_for_drop(to_utf8(single.native())) == open_mode::workspace);
        WSC_CHECK(open_mode_for_drop(to_utf8(many.native())) == open_mode::folder_of_workspaces);
        WSC_CHECK(open_mode_for_drop(to_utf8((many / L"b").native())) == open_mode::workspace);

        driver.handle(luil::app_message { drop_folder_intent { to_utf8(many.native()) } });
        WSC_CHECK(driver.state().mode == open_mode::folder_of_workspaces);
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        WSC_CHECK_EQ(std::size_t { 1 }, driver.state().settings.recents.size());
        if (driver.state().settings.recents.empty() == false)
        {
            const recent_workspace& recent { driver.state().settings.recents.front() };
            WSC_CHECK(recent.mode == open_mode::folder_of_workspaces);
            WSC_CHECK_EQ(std::uint32_t { 2 }, recent.workspace_count);
            WSC_CHECK(recent.total_bytes > 0);
            WSC_CHECK(recent.last_opened > 0);
        }
        // 메뉴의 오른쪽 글은 찾은 작업 영역 수다.
        WSC_CHECK(evaluate_command(driver.state(), std::u8string { command_ids::recent_prefix } + u8"0").detail == u8"작업 영역 2개");

        // 작업 영역 하나를 열면 그것이 앞에 선다. 크기는 스캔이 끝나면 채운다.
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(single.native()) } });
        WSC_CHECK(driver.state().mode == open_mode::workspace);
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        const saved_settings saved { load_settings(options.settings_path).settings };
        WSC_CHECK_EQ(std::size_t { 2 }, saved.recents.size());
        if (saved.recents.size() == 2)
        {
            WSC_CHECK(saved.recents[0].path == to_utf8(single.native()));
            WSC_CHECK(saved.recents[0].artifact_bytes > 0);
            WSC_CHECK_EQ(std::uint32_t { 0 }, saved.recents[0].workspace_count);
            WSC_CHECK(saved.recents[1].workspace_count == 2);
        }

        // 최근 항목을 다시 열면 저장한 방식으로 열고, 다시 스캔하기 전에도 지난 크기를 잃지 않는다.
        const std::u8string many_path { to_utf8(many.native()) };
        const std::uint64_t many_total { find_recent(driver.state().settings, many_path) != nullptr ? find_recent(driver.state().settings, many_path)->total_bytes : 0 };
        driver.handle(luil::app_message { open_recent_intent { many_path } });
        WSC_CHECK(driver.state().mode == open_mode::folder_of_workspaces);
        if (const recent_workspace* const reopened { find_recent(driver.state().settings, many_path) }; reopened != nullptr)
        {
            WSC_CHECK_EQ(many_total, reopened->total_bytes);
            WSC_CHECK_EQ(std::uint32_t { 2 }, reopened->workspace_count);
            WSC_CHECK(driver.state().settings.recents.front().path == many_path);
        }
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));

        // 작업 영역 닫기(Ctrl+W)는 시작 화면으로 돌아가고 닫은 곳에 커서를 둔다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::close_workspace } } });
        WSC_CHECK(driver.state().stage == app_stage::welcome);
        WSC_CHECK(driver.state().recent_cursor == many_path);
        WSC_CHECK(driver.state().mode == open_mode::workspace);
        WSC_CHECK(driver.state().missing_recents.empty());
        driver.stop_workers();
    }

    WSC_TEST("driver: missing recents do not open, offer removal, and pins and clearing persist")
    {
        const scratch_folder folder { L"wsc-driver-missing" };
        const std::filesystem::path kept { folder.path() / L"kept" };
        write_file(kept / L"CMakeLists.txt", "project(kept)");
        const std::u8string kept_path { to_utf8(kept.native()) };
        const std::u8string gone_path { to_utf8((folder.path() / L"gone").native()) };
        const std::u8string other_path { to_utf8((folder.path() / L"other").native()) };
        std::filesystem::create_directories(folder.path() / L"other");
        const std::wstring settings_path { (folder.path() / L"settings.json").native() };
        saved_settings seed {};
        seed.recents.push_back({ .path = kept_path, .last_opened = 100 });
        seed.recents.push_back({ .path = gone_path, .mode = open_mode::folder_of_workspaces, .last_opened = 90, .total_bytes = 5000, .workspace_count = 3 });
        seed.recents.push_back({ .path = other_path, .last_opened = 80 });
        WSC_CHECK(save_settings(settings_path, seed));
        cleaner_options options {};
        options.settings_path = settings_path;
        cleaner_driver driver { options };

        // 시작할 때 한 번 본다: 없어진 곳만 표시된다.
        WSC_CHECK(driver.state().stage == app_stage::welcome);
        WSC_CHECK(driver.state().missing_recents.contains(gone_path));
        WSC_CHECK_EQ(std::size_t { 1 }, driver.state().missing_recents.size());

        // 없어진 곳은 열지 않고 [빼기]를 단 알림을 띄운다. 같은 항목을 거듭 눌러도 알림은 하나다.
        driver.handle(luil::app_message { open_recent_intent { gone_path } });
        driver.handle(luil::app_message { open_recent_intent { gone_path } });
        WSC_CHECK(driver.state().stage == app_stage::welcome);
        WSC_CHECK_EQ(std::size_t { 1 }, driver.state().toasts.size());
        if (driver.state().toasts.empty() == false)
        {
            const app_toast toast { driver.state().toasts.back() };
            WSC_CHECK(toast.action == toast_action::forget_recent);
            WSC_CHECK(toast.action_label == u8"빼기");
            WSC_CHECK(toast.target == gone_path);
            WSC_CHECK(has_text(toast.text, u8"폴더를 찾을 수 없습니다"));
            driver.handle(luil::app_message { toast_action_intent { toast.id } });
        }
        WSC_CHECK(find_recent(driver.state().settings, gone_path) == nullptr);
        WSC_CHECK(driver.state().missing_recents.empty());
        WSC_CHECK(find_recent(load_settings(settings_path).settings, gone_path) == nullptr);

        // 고정은 절대값이다. 같은 값을 다시 보내도 뒤집히지 않는다. 고정한 것은 목록 앞에 선다.
        driver.handle(luil::app_message { pin_recent_intent { other_path, true } });
        driver.handle(luil::app_message { pin_recent_intent { other_path, true } });
        WSC_CHECK(driver.state().settings.recents.front().path == other_path && driver.state().settings.recents.front().pinned);
        WSC_CHECK(load_settings(settings_path).settings.recents.front().pinned);

        // 목록 지우기는 고정한 것을 남긴다.
        driver.handle(luil::app_message { recent_cursor_intent { kept_path } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::recent_clear } } });
        WSC_CHECK_EQ(std::size_t { 1 }, driver.state().settings.recents.size());
        WSC_CHECK(find_recent(driver.state().settings, other_path) != nullptr);
        WSC_CHECK(driver.state().recent_cursor.empty());

        // 빼기(Delete)는 커서를 이웃으로 옮긴다. 마지막 하나를 빼면 커서가 빈다.
        driver.handle(luil::app_message { recent_cursor_intent { other_path } });
        driver.handle(luil::app_message { forget_recent_intent { other_path } });
        WSC_CHECK(driver.state().settings.recents.empty());
        WSC_CHECK(driver.state().recent_cursor.empty());
        WSC_CHECK(load_settings(settings_path).settings.recents.empty());

        // 폴더가 아닌 것을 끌어 놓으면 열지 않고 알린다.
        write_file(folder.path() / L"note.txt", "x");
        driver.handle(luil::app_message { drop_folder_intent { to_utf8((folder.path() / L"note.txt").native()) } });
        WSC_CHECK(driver.state().stage == app_stage::welcome);
        WSC_CHECK(driver.state().toasts.empty() == false && has_text(driver.state().toasts.back().text, u8"폴더만 열 수 있습니다"));
        driver.stop_workers();
    }

    WSC_TEST("driver: window placement is stored as reported and survives a relaunch")
    {
        const scratch_folder folder { L"wsc-driver-placement" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings.window.valid == false);
            driver.handle(luil::app_message { window_placement_intent { { .x = -1800, .y = 40, .width = 1500, .height = 900, .maximized = true } } });
            const saved_window_placement& window { driver.state().settings.window };
            WSC_CHECK(window.valid && window.x == -1800 && window.y == 40 && window.width == 1500 && window.height == 900 && window.maximized);
            // 빈 값(크기 0)은 버린다.
            driver.handle(luil::app_message { window_placement_intent { {} } });
            WSC_CHECK(driver.state().settings.window.width == 1500);
            driver.stop_workers();
        }
        cleaner_driver relaunched { options };
        const saved_window_placement& window { relaunched.state().settings.window };
        WSC_CHECK(window.valid && window.x == -1800 && window.width == 1500 && window.maximized);
        relaunched.stop_workers();
    }

    WSC_TEST("driver: Ctrl+O and Ctrl+Shift+O open the chosen folder in their own mode")
    {
        const scratch_folder folder { L"wsc-driver-dialog" };
        const std::filesystem::path many { folder.path() / L"many" };
        write_file(many / L"a" / L"CMakeLists.txt", "project(a)");
        const std::filesystem::path single { folder.path() / L"single" };
        write_file(single / L"CMakeLists.txt", "project(single)");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };

        const auto choose = [&driver](const std::u8string_view command, const std::filesystem::path& path)
        {
            driver.handle(luil::app_message { run_command_intent { std::u8string { command } } });
            WSC_CHECK(driver.state().file_dialog.has_value());
            if (driver.state().file_dialog.has_value() == false)
                return;
            luil::file_dialog_result result {};
            result.id = driver.state().file_dialog->id;
            result.status = luil::file_dialog_status::chosen;
            result.paths.push_back(to_utf8(path.native()));
            driver.handle(luil::app_message { std::move(result) });
            WSC_CHECK(driver.state().file_dialog.has_value() == false);
        };

        choose(command_ids::open_folder, many);
        WSC_CHECK(driver.state().mode == open_mode::folder_of_workspaces);
        WSC_CHECK(driver.state().workspace_path == to_utf8(many.native()));
        // 다음 대화상자는 고른 폴더의 부모에서 연다. 저장도 한다.
        WSC_CHECK(driver.state().settings.last_browse_folder == to_utf8(folder.path().native()));
        WSC_CHECK(load_settings(options.settings_path).settings.last_browse_folder == to_utf8(folder.path().native()));
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        // 폴더 열기로 연 곳은 루트에 선다(상세 카드가 찾은 작업 영역 수를 보인다).
        WSC_CHECK(driver.state().selected.empty());

        // 앞의 방식이 남지 않는다.
        choose(command_ids::open, single);
        WSC_CHECK(driver.state().mode == open_mode::workspace);
        WSC_CHECK(driver.state().workspace_path == to_utf8(single.native()));
        WSC_CHECK(driver.state().file_dialog.has_value() == false);
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));

        // 최근 메뉴로 없어진 곳을 고르면 열지 않고 [빼기] 알림을 띄운다.
        std::filesystem::remove_all(many);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::recent_prefix } + u8"1" } });
        WSC_CHECK(driver.state().workspace_path == to_utf8(single.native()));
        WSC_CHECK(driver.state().toasts.empty() == false && driver.state().toasts.back().action == toast_action::forget_recent);
        driver.stop_workers();
    }

    WSC_TEST("welcome: the recent list opens with Enter, moves with arrows, and forgets with Delete")
    {
        const scratch_folder folder { L"wsc-welcome-keys" };
        app_state state {};
        state.stage = app_stage::welcome;
        const std::u8string first { to_utf8((folder.path() / L"first").native()) };
        const std::u8string second { to_utf8((folder.path() / L"second").native()) };
        const std::u8string third { to_utf8((folder.path() / L"third").native()) };
        state.settings.recents.push_back({ .path = first, .total_bytes = 1000, .artifact_bytes = 810, .pinned = true });
        state.settings.recents.push_back({ .path = second, .mode = open_mode::folder_of_workspaces, .workspace_count = 4 });
        state.settings.recents.push_back({ .path = third });
        state.missing_recents.insert(third);
        state.recent_cursor = second;

        constexpr float width { 1280.0f };
        constexpr float height { 760.0f };
        const auto tree_view { std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(build_welcome_view(state, width, height, std::chrono::system_clock::now()), { 0.0f, 0.0f, width, height }, 1.0f)) };
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(tree_view);

        // 묶음 머리 둘과 행 셋이 선다. 행의 이름은 상태를 함께 말한다.
        const luil::ui_element* const row { tree_view->find(luil::virtual_list_row_id(recent_list_owner, second)) };
        WSC_CHECK(row != nullptr);
        WSC_CHECK(tree_view->find(luil::virtual_list_row_id(recent_list_owner, recent_group_pinned_key)) != nullptr);
        WSC_CHECK(tree_view->find(luil::virtual_list_row_id(recent_list_owner, recent_group_recent_key)) != nullptr);
        // 묶음 머리 글은 시안(WelcomeV2)대로 "고정"·"최근"이다. 보조 기술이 읽는 행 이름도 같다.
        if (const luil::ui_element* const pinned_text { tree_view->find({ kind_label, u8"welcome-group-pinned-text" }) }; pinned_text != nullptr)
            WSC_CHECK(pinned_text->accessibility().name == u8"고정");
        else
            WSC_CHECK(false);
        if (const luil::ui_element* const pinned_head { tree_view->find(luil::virtual_list_row_id(recent_list_owner, recent_group_pinned_key)) }; pinned_head != nullptr)
            WSC_CHECK(pinned_head->accessibility().name == u8"고정");
        if (row != nullptr)
            WSC_CHECK(has_text(row->accessibility().name, u8"작업 영역 4개"));
        if (const luil::ui_element* const missing { tree_view->find(luil::virtual_list_row_id(recent_list_owner, third)) }; missing != nullptr)
            WSC_CHECK(has_text(missing->accessibility().name, u8"찾을 수 없음"));
        WSC_CHECK(tree_view->find(luil::ui_element_id { kind_button, u8"welcome-recent-pin:" + first }) != nullptr);
        WSC_CHECK(tree_view->find(luil::ui_element_id { kind_button, u8"welcome-recent-forget:" + third }) != nullptr);

        // 액션 목록에서 그 intent의 경로를 꺼낸다. 받은 목록을 먼저 붙들어 둔다 — 범위 for에 임시 목록을 그대로 넣으면
        // 꺼낸 포인터가 본문 전에 사라진다(C++20의 임시 수명).
        const auto path_of = []<typename intent_type>(const std::vector<luil::input_action>& actions, const intent_type*) -> std::optional<std::u8string>
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                {
                    if (const intent_type* const intent { message->get<intent_type>() }; intent != nullptr)
                        return intent->path;
                }
            }
            return std::nullopt;
        };
        const auto key = [&controller](const luil::key_code code)
        {
            luil::key_pressed_event event {};
            event.key = code;
            return controller.process(event);
        };
        if (row == nullptr)
            return;

        // OS에서 끌어 온 폴더는 행·단추·주 동작 위에 놓아도 시작 화면 전체(drop 대상)가 받는다.
        luil::drag_payload files {};
        files.files.push_back(first);
        const auto drop_owner_at = [&tree_view, &files](const luil::ui_element* const element) -> std::u8string
        {
            if (element == nullptr)
                return u8"(없음)";
            const luil::rect_f area { element->bounds() };
            const luil::drop_hit_result hit { tree_view->drop_hit_test(area.x + area.width / 2.0f, area.y + area.height / 2.0f, files) };
            return hit.target == nullptr ? (hit.blocked ? u8"(가림)" : u8"(없음)") : hit.target->id().owner;
        };
        WSC_CHECK(drop_owner_at(row) == u8"welcome");
        WSC_CHECK(drop_owner_at(tree_view->find(luil::ui_element_id { kind_button, u8"welcome-recent-pin:" + first })) == u8"welcome");
        WSC_CHECK(drop_owner_at(tree_view->find(luil::ui_element_id { kind_button, u8"welcome-open" })) == u8"welcome");
        WSC_CHECK(drop_owner_at(tree_view->find(luil::ui_element_id { kind_mark, u8"welcome-drop-zone" })) == u8"welcome");

        // 행을 누르면 연다(저장한 방식은 driver가 고른다). 초점은 목록에 선다.
        const luil::rect_f box { row->bounds() };
        const float x { box.x + 40.0f };
        const float y { box.y + box.height / 2.0f };
        const std::chrono::steady_clock::time_point start {};
        static_cast<void>(controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }));
        const std::vector<luil::input_action> released { controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }) };
        WSC_CHECK(path_of(released, static_cast<const open_recent_intent*>(nullptr)) == second);
        WSC_CHECK(controller.snapshot().focused.kind == luil::ui_element_kind::virtual_list);

        // ↓는 커서를 다음 행으로, Enter는 커서 행을 열고, Delete는 커서 행을 뺀다(tree는 그대로라 커서는 second다).
        const std::vector<luil::input_action> down { key(luil::key_code::arrow_down) };
        WSC_CHECK(path_of(down, static_cast<const recent_cursor_intent*>(nullptr)) == third);
        const std::vector<luil::input_action> enter { key(luil::key_code::enter) };
        WSC_CHECK(path_of(enter, static_cast<const open_recent_intent*>(nullptr)) == second);
        const std::vector<luil::input_action> remove { key(luil::key_code::delete_forward) };
        WSC_CHECK(path_of(remove, static_cast<const forget_recent_intent*>(nullptr)) == second);
    }

    WSC_TEST("driver: panel width saves only at drag end, sort persists, and a failed save offers a retry")
    {
        const scratch_folder folder { L"wsc-driver-panel" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });

        const float start { driver.state().settings.panel_width };
        driver.handle(luil::app_message { panel_resize_intent { 40.0f } });
        WSC_CHECK(driver.state().settings.panel_width != start);
        // 끄는 동안은 저장하지 않는다.
        WSC_CHECK(load_settings(options.settings_path).found == false);
        driver.handle(luil::app_message { panel_resize_finished_intent {} });
        const settings_load_result saved { load_settings(options.settings_path) };
        WSC_CHECK(saved.found);
        WSC_CHECK_EQ(driver.state().settings.panel_width, saved.settings.panel_width);

        // 머리글 정렬은 열을 바꾸면 그 열의 처음 방향, 같은 열이면 뒤집는다. 매번 저장한다.
        driver.handle(luil::app_message { table_sort_intent { u8"name" } });
        WSC_CHECK(load_settings(options.settings_path).settings.sort_column == u8"name");
        WSC_CHECK(load_settings(options.settings_path).settings.sort_descending == false);
        driver.handle(luil::app_message { table_sort_intent { u8"name" } });
        WSC_CHECK(load_settings(options.settings_path).settings.sort_descending);

        // 쓸 수 없는 경로(부모가 파일)면 알리고 재시도를 준다.
        write_file(folder.path() / L"blocker", "x");
        cleaner_options broken {};
        broken.settings_path = (folder.path() / L"blocker" / L"settings.json").native();
        cleaner_driver failing { broken };
        failing.handle(luil::app_message { run_command_intent { std::u8string { command_ids::hide_protected } } });
        WSC_CHECK_EQ(std::size_t { 1 }, failing.state().toasts.size());
        if (failing.state().toasts.empty() == false)
        {
            const app_toast& toast { failing.state().toasts.front() };
            WSC_CHECK(toast.action == toast_action::retry_save);
            WSC_CHECK(toast.action_label == u8"재시도");
            WSC_CHECK(toast.severity == luil::ui_severity::error);
        }
        // 다시 실패해도 알림을 겹쳐 쌓지 않는다.
        failing.handle(luil::app_message { run_command_intent { std::u8string { command_ids::hide_protected } } });
        WSC_CHECK_EQ(std::size_t { 1 }, failing.state().toasts.size());
        driver.stop_workers();
        failing.stop_workers();
    }

    WSC_TEST("driver: context menu, zoom history and check commands run through the command table")
    {
        const scratch_folder folder { L"wsc-driver-commands" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        write_file(workspace / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
        write_file(workspace / L"tools" / L"__pycache__" / L"a.pyc", std::string(4000, 'p'));
        write_file(workspace / L"build" / L"other" / L"data.bin", std::string(3000, 'd'));
        write_file(workspace / L"src" / L"main.cpp", "int main() {}");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        std::vector<std::u8string> copied {};
        std::vector<std::u8string> revealed {};
        options.shell.copy = [&copied](const std::u8string& text)
        {
            copied.push_back(text);
            return true;
        };
        options.shell.reveal = [&revealed](const std::u8string& path)
        {
            revealed.push_back(path);
            return true;
        };
        options.shell.open_folder = [](const std::u8string&) { return true; };
        cleaner_driver driver { options };
        const auto run = [&driver](const std::u8string_view id) { driver.handle(luil::app_message { run_command_intent { std::u8string { id } } }); };

        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        if (driver.state().rows == nullptr)
        {
            driver.stop_workers();
            return;
        }

        // 우클릭 메뉴: 연 항목을 고르고, 항목은 명령 표의 것이며, 고른 명령이 그 항목에 대해 돈다.
        driver.handle(luil::app_message { open_node_menu_intent { u8".vs", 100.0f, 100.0f } });
        WSC_CHECK(driver.state().selected == u8".vs");
        WSC_CHECK(build_node_menu(driver.state(), *driver.make_frame()->tree, 1.0f).has_value());
        std::set<std::u8string> menu_keys {};
        for (const luil::menu_item_config& item : node_menu_items(driver.state()))
            menu_keys.insert(item.key);
        WSC_CHECK(menu_keys.contains(std::u8string { command_ids::check_selected }));
        WSC_CHECK(menu_keys.contains(std::u8string { command_ids::copy_path }));
        WSC_CHECK(menu_keys.contains(std::u8string { command_ids::mark_exclusion }));
        const bool vs_checked { driver.state().checked.contains(u8".vs") };
        run(command_ids::check_selected);
        driver.handle(luil::app_message { close_node_menu_intent {} });
        WSC_CHECK(driver.state().checked.contains(u8".vs") != vs_checked);
        WSC_CHECK(driver.state().menu.has_value() == false);
        run(command_ids::copy_path);
        WSC_CHECK_EQ(std::size_t { 1 }, copied.size());
        WSC_CHECK(copied.empty() == false && copied.front().ends_with(u8"\\.vs"));
        run(command_ids::reveal);
        WSC_CHECK_EQ(std::size_t { 1 }, revealed.size());

        // 확대 기록: 확대 → 뒤로 → 앞으로 → 위로 → 처음으로.
        driver.handle(luil::app_message { select_node_intent { u8"tools\\__pycache__" } });
        run(command_ids::zoom);
        WSC_CHECK(driver.state().zoom == u8"tools\\__pycache__");
        run(command_ids::back);
        WSC_CHECK(driver.state().zoom.empty());
        WSC_CHECK(evaluate_command(driver.state(), command_ids::forward).enabled);
        run(command_ids::forward);
        WSC_CHECK(driver.state().zoom == u8"tools\\__pycache__");
        run(command_ids::up);
        WSC_CHECK(driver.state().zoom == u8"tools");
        run(command_ids::home);
        WSC_CHECK(driver.state().zoom.empty());
        WSC_CHECK(evaluate_command(driver.state(), command_ids::up).enabled == false);

        // 체크 명령: 모두 해제 → 반전(보이는 체크 가능 행 모두) → 분류별 → 기본으로.
        std::size_t checkable { 0 };
        for (const artifact_row& row : *driver.state().rows)
            checkable += row.checkable ? 1 : 0;
        run(command_ids::uncheck_all);
        WSC_CHECK(driver.state().checked.empty());
        run(command_ids::invert_checks);
        WSC_CHECK_EQ(checkable, driver.state().checked.size());
        run(command_ids::invert_checks);
        WSC_CHECK(driver.state().checked.empty());
        run(std::u8string { command_ids::check_class_prefix } + u8"candidate");
        bool all_candidates { driver.state().checked.empty() == false };
        for (const std::u8string& key : driver.state().checked)
        {
            const artifact_row* const row { find_row(*driver.state().rows, key) };
            all_candidates = all_candidates && row != nullptr && row->kind == display_class::candidate;
        }
        WSC_CHECK(all_candidates);
        run(command_ids::reset_checks);
        WSC_CHECK(driver.state().checked == default_checked_keys(*driver.state().rows, *driver.state().classes));
        WSC_CHECK(driver.state().manual_checks.empty());

        // 분류 강조(Ctrl+0~6)와 범례가 같은 값이다. 강조하면 표도 그 분류만 보인다.
        run(std::u8string { command_ids::highlight_prefix } + u8"certain");
        WSC_CHECK(driver.state().highlight == highlight_bit(display_class::certain));
        for (const luil::virtual_list_item& item : *driver.state().row_items)
        {
            const artifact_row* const row { find_row(*driver.state().rows, item.key) };
            WSC_CHECK(row != nullptr && row->kind == display_class::certain);
        }
        driver.handle(luil::app_message { legend_click_intent { display_class::candidate, true } });
        WSC_CHECK(driver.state().highlight == (highlight_bit(display_class::certain) | highlight_bit(display_class::candidate)));
        run(command_ids::highlight_all);
        WSC_CHECK(driver.state().highlight == 0);
        driver.stop_workers();
    }

    WSC_TEST("presentation: visible rows follow the search, the sort column and hidden protected rows")
    {
        tree_builder tree { L"C:\\ws\\proj" };
        const node_index vs { tree.directory(0, u8".vs") };
        tree.file(vs, u8"Browse.VC.db", 900);
        const node_index pycache { tree.directory(0, u8"__pycache__") };
        tree.file(pycache, u8"a.pyc", 300);
        const node_index x64 { tree.directory(0, u8"x64") };
        const node_index debug { tree.directory(x64, u8"Debug", node_flag::has_msbuild_marker) };
        tree.file(debug, u8"app.exe", 600);
        const node_index git { tree.directory(0, u8".git") };
        tree.file(git, u8"HEAD", 10);
        const auto result { std::make_shared<const scan_result>(tree.build()) };
        const auto classes { std::make_shared<const classification>(classify(*result, rules_options({}), read_text_file {})) };
        app_state state { judged_state(result, classes) };

        const auto keys = [&state]()
        {
            std::vector<std::u8string> list {};
            for (const luil::virtual_list_item& item : build_visible_items(state))
                list.push_back(item.key);
            return list;
        };

        // 기본은 크기 큰 것부터이고 보호 행은 늘 아래다.
        const std::vector<std::u8string> by_size { keys() };
        WSC_CHECK(by_size.size() >= 4);
        if (by_size.size() >= 4)
        {
            WSC_CHECK(by_size[0] == u8".vs");
            WSC_CHECK(by_size[1] == u8"x64\\Debug");
            WSC_CHECK(by_size.back() == u8".git");
        }
        // 이름 오름차순이다. 보호 행은 여전히 아래다.
        state.settings.sort_column = u8"name";
        state.settings.sort_descending = false;
        const std::vector<std::u8string> by_name { keys() };
        WSC_CHECK(by_name.empty() == false && by_name.front() == u8".vs");
        WSC_CHECK(by_name.empty() == false && by_name.back() == u8".git");
        state.settings.sort_descending = true;
        const std::vector<std::u8string> by_name_down { keys() };
        WSC_CHECK(by_name_down.empty() == false && by_name_down.front() == u8"x64\\Debug");

        // 찾기는 대소문자를 가리지 않는 부분 일치다.
        state.search.text = u8"DEBUG";
        WSC_CHECK(keys() == std::vector<std::u8string> { u8"x64\\Debug" });
        state.search.text.clear();

        // 보호 행 숨기기다.
        state.settings.hide_protected_rows = true;
        const std::vector<std::u8string> hidden { keys() };
        WSC_CHECK(std::ranges::find(hidden, std::u8string { u8".git" }) == hidden.end());
    }

    WSC_TEST("fix: 크기·정렬 열 값이 같은 표 행은 키 오름차순으로 늘 같은 차례에 선다")
    {
        // 크기가 같은 __pycache__ 셋을 키의 거꾸로 차례(zz, mm, aa)로 짓는다. 동률이면 앞 판은 판정 차례(지은 차례)를
        // 그대로 두어, 같은 폴더를 다시 열 때 차례가 판정·스캔 차례에 따라 달라질 수 있었다(B2).
        tree_builder tree { L"C:\\ws\\proj" };
        for (const std::u8string_view name : { u8"zz", u8"mm", u8"aa" })
        {
            const node_index parent { tree.directory(0, name) };
            const node_index pycache { tree.directory(parent, u8"__pycache__") };
            tree.file(pycache, u8"a.pyc", 300);
        }
        const auto result { std::make_shared<const scan_result>(tree.build()) };
        const auto classes { std::make_shared<const classification>(classify(*result, rules_options({}), read_text_file {})) };
        const std::vector<std::u8string> sorted { u8"aa\\__pycache__", u8"mm\\__pycache__", u8"zz\\__pycache__" };
        std::vector<std::u8string> built {};
        for (const artifact_row& row : build_artifact_rows(*result, *classes))
            built.push_back(row.key);
        WSC_CHECK(built == sorted);
        app_state state { judged_state(result, classes) };
        // 보이는 행의 정렬은 받은 행 차례에 기대지 않는다. 행을 키 차례도 그 거꾸로도 아닌 차례(mm, zz, aa)로 넣어 본다.
        std::vector<artifact_row> shuffled {};
        for (const std::u8string_view key : { u8"mm\\__pycache__", u8"zz\\__pycache__", u8"aa\\__pycache__" })
        {
            const artifact_row* const row { find_row(*state.rows, key) };
            WSC_CHECK(row != nullptr);
            if (row != nullptr)
                shuffled.push_back(*row);
        }
        state.rows = std::make_shared<const std::vector<artifact_row>>(std::move(shuffled));
        const auto keys = [&state]()
        {
            std::vector<std::u8string> list {};
            for (const luil::virtual_list_item& item : build_visible_items(state))
                list.push_back(item.key);
            return list;
        };
        // 크기 큰 순과 등급(모두 같다)의 두 방향 모두 동률은 키 오름차순이다.
        WSC_CHECK(keys() == sorted);
        state.settings.sort_column = u8"grade";
        for (const bool descending : { true, false })
        {
            state.settings.sort_descending = descending;
            WSC_CHECK(keys() == sorted);
        }
    }
    namespace {
        // 수동 파일 의심 행 둘(x64\Debug의 main.cpp, 정리 조건 gen 아래 notes.md)과 의심 없는 행(.vs)을 둔 손 트리다.
        [[nodiscard]] app_state suspect_state()
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index vs { tree.directory(0, u8".vs") };
            tree.file(vs, u8"Browse.VC.db", 9000);
            const node_index debug { tree.directory(tree.directory(0, u8"x64"), u8"Debug", node_flag::has_msbuild_marker | node_flag::has_handwritten_file) };
            tree.file(debug, u8"main.cpp", 100);
            tree.file(debug, u8"app.exe", 7000);
            const node_index gen { tree.directory(0, u8"gen") };
            tree.file(gen, u8"out.bin", 5000);
            tree.file(tree.directory(gen, u8"sub"), u8"notes.md", 10);
            const node_index pycache { tree.directory(0, u8"__pycache__") };
            tree.file(pycache, u8"a.pyc", 300);
            const auto result { std::make_shared<const scan_result>(tree.build()) };
            user_rule_set rules {};
            rules.rules.push_back(quick_user_rule(u8"US-1", user_match_kind::folder_name, u8"gen", confidence::high, true));
            const auto classes { std::make_shared<const classification>(classify(*result, rules_options(rules), read_text_file {})) };
            app_state state { judged_state(result, classes) };
            state.checked = default_checked_keys(*state.rows, *classes);
            return state;
        }

        [[nodiscard]] std::set<std::u8string> keys(std::initializer_list<std::u8string_view> list)
        {
            std::set<std::u8string> output {};
            for (const std::u8string_view key : list)
                output.insert(std::u8string { key });
            return output;
        }

        // 지은 요소 트리에서 단추를 찾는다.
        [[nodiscard]] std::optional<bool> button_enabled(std::unique_ptr<luil::ui_element> element, const std::u8string_view owner, const float width, const float height)
        {
            if (element == nullptr)
                return std::nullopt;
            const luil::ui_tree arranged { luil::make_arranged_tree(std::move(element), { 0.0f, 0.0f, width, height }, 1.0f) };
            const luil::ui_element* const button { arranged.find(luil::ui_element_id { kind_button, std::u8string { owner } }) };
            if (button == nullptr)
                return std::nullopt;
            return button->enabled();
        }
    }

    WSC_TEST("presentation: manual-only items stay out of bulk checks and do not count as open rows")
    {
        tree_builder tree { L"C:\\ws\\proj" };
        const node_index workspace { tree.directory(0, u8"project") };
        const node_index cache { tree.directory(workspace, u8"cache") };
        const node_index temporary { tree.file(workspace, u8"scratch.tmp", 100) };
        const node_index regular { tree.directory(workspace, u8"Debug") };
        const auto result { std::make_shared<const scan_result>(tree.build()) };
        auto classes { std::make_shared<classification>() };
        classes->mode = open_mode::folder_of_workspaces;
        classes->workspaces.push_back({ .node = workspace });
        classes->verdicts.push_back({ .node = cache, .rule_id = u8"FS-03", .grade = confidence::medium, .manual_only = true });
        classes->verdicts.push_back({ .node = temporary, .rule_id = u8"FS-01", .grade = confidence::medium, .manual_only = true });
        classes->verdicts.push_back({ .node = regular, .rule_id = u8"VS-08", .grade = confidence::medium });
        app_state state { judged_state(result, classes) };
        state.mode = classes->mode;
        state.table_selection.keys = { u8"project\\cache", u8"project\\scratch.tmp", u8"project\\Debug" };
        const auto expected { keys({ u8"project\\Debug" }) };
        WSC_CHECK(suspect_keys(*state.rows).empty());
        WSC_CHECK_EQ(std::size_t { 1 }, summarize_selection(state).open);
        WSC_CHECK(apply_bulk_check(state, bulk_check_kind::check_all).checked == expected);
        WSC_CHECK(apply_bulk_check(state, bulk_check_kind::invert).checked == expected);
        WSC_CHECK(apply_bulk_check(state, bulk_check_kind::check_class, display_class::review).checked == expected);
        WSC_CHECK(apply_group_check(state, u8"project").checked == expected);
        WSC_CHECK(apply_header_check(state).checked == expected);
        const bulk_check_result selection { apply_selection_check(state, true) };
        WSC_CHECK(selection.checked == expected);
        WSC_CHECK_EQ(std::size_t { 2 }, selection.held_back);
        WSC_CHECK_EQ(std::size_t { 1 }, selection.touched.size());

        state.checked = expected;
        WSC_CHECK_EQ(std::size_t { 0 }, summarize_selection(state).open);
        WSC_CHECK(class_fully_checked(state, display_class::review));
        WSC_CHECK(group_check_state(state, u8"project") == luil::check_state::checked);
        WSC_CHECK(visible_check_state(state) == luil::check_state::checked);
        state.checked.insert(u8"project\\cache");
        WSC_CHECK(apply_header_check(state).checked.empty());
        WSC_CHECK(restore_checks(*state.rows, state.checked, state.checked, {}).checked == expected);
    }

    WSC_TEST("presentation: bulk checks never newly check hand-written suspect rows, but uncheck them")
    {
        app_state state { suspect_state() };
        const artifact_row* const debug { find_row(*state.rows, u8"x64\\Debug") };
        const artifact_row* const gen { find_row(*state.rows, u8"gen") };
        const artifact_row* const vs { find_row(*state.rows, u8".vs") };
        WSC_CHECK(debug != nullptr && debug->handwritten_suspect && debug->kind == display_class::review);
        WSC_CHECK(gen != nullptr && gen->handwritten_suspect && gen->kind == display_class::review);
        WSC_CHECK(vs != nullptr && vs->handwritten_suspect == false);
        // 기본 체크(= 기본 체크로 되돌리기)는 의심 행을 고르지 않는다.
        WSC_CHECK(state.checked == keys({ u8".vs", u8"__pycache__" }));

        // 모두 체크: 의심 행 둘을 건너뛰고 센다.
        state.checked.clear();
        const bulk_check_result all { apply_bulk_check(state, bulk_check_kind::check_all) };
        WSC_CHECK(all.checked == keys({ u8".vs", u8"__pycache__" }));
        WSC_CHECK_EQ(std::size_t { 2 }, all.held_back);
        WSC_CHECK(std::ranges::find(all.touched, std::u8string { u8"gen" }) == all.touched.end());

        // 반전: 비어 있으면 의심 행은 체크하지 않고, 손으로 체크해 둔 의심 행은 해제한다.
        const bulk_check_result invert_empty { apply_bulk_check(state, bulk_check_kind::invert) };
        WSC_CHECK(invert_empty.checked == keys({ u8".vs", u8"__pycache__" }));
        WSC_CHECK_EQ(std::size_t { 2 }, invert_empty.held_back);
        state.checked = keys({ u8".vs", u8"gen" });
        const bulk_check_result invert_some { apply_bulk_check(state, bulk_check_kind::invert) };
        WSC_CHECK(invert_some.checked == keys({ u8"__pycache__" }));
        WSC_CHECK_EQ(std::size_t { 1 }, invert_some.held_back);

        // 분류별(검토 = 의심 행 둘뿐): 체크는 아무것도 하지 않는다. 손으로 하나 체크해 두면 메뉴는 "모두 체크됨"이라 해제로 일한다.
        state.checked.clear();
        WSC_CHECK(class_fully_checked(state, display_class::review) == false);
        const std::u8string review_id { std::u8string { command_ids::check_class_prefix } + u8"review" };
        WSC_CHECK(evaluate_command(state, review_id).enabled);
        WSC_CHECK(evaluate_command(state, review_id).checked == false);
        const bulk_check_result review { apply_bulk_check(state, bulk_check_kind::check_class, display_class::review, false) };
        WSC_CHECK(review.checked.empty());
        WSC_CHECK_EQ(std::size_t { 2 }, review.held_back);
        state.checked = keys({ u8"gen" });
        WSC_CHECK(class_fully_checked(state, display_class::review));
        WSC_CHECK(evaluate_command(state, review_id).checked);
        const bulk_check_result review_off { apply_bulk_check(state, bulk_check_kind::check_class, display_class::review, true) };
        WSC_CHECK(review_off.checked.empty());
        WSC_CHECK_EQ(std::size_t { 0 }, review_off.held_back);

        // 후보 분류(.vs·__pycache__)는 의심 행이 없어 그대로다.
        state.checked.clear();
        const bulk_check_result candidates { apply_bulk_check(state, bulk_check_kind::check_class, display_class::candidate, false) };
        WSC_CHECK(candidates.held_back == 0);
        for (const std::u8string& key : candidates.checked)
            WSC_CHECK(find_row(*state.rows, key) != nullptr && find_row(*state.rows, key)->handwritten_suspect == false);

        // 걸러서 숨은 행은 모두 체크·반전이 건드리지 않는다.
        state.checked.clear();
        state.search.text = u8"vs";
        const bulk_check_result filtered { apply_bulk_check(state, bulk_check_kind::check_all) };
        WSC_CHECK(filtered.checked == keys({ u8".vs" }));
        WSC_CHECK_EQ(std::size_t { 0 }, filtered.held_back);
    }

    WSC_TEST("presentation: 확인된 빌드 트리 안의 Git 복제본은 미커밋 변경 경고를 확인해야 옮길 수 있다")
    {
        tree_builder tree { L"C:\\ws\\proj" };
        tree.set_flags(0, node_flag::has_cmake_lists);
        tree.file(0, u8"CMakeLists.txt", 100);
        const node_index build { tree.directory(0, u8"build", classifier_test::cmake_tree_flags) };
        tree.file(build, u8"CMakeCache.txt", 50);
        const node_index deps { tree.directory(build, u8"_deps") };
        const node_index clone { tree.directory(deps, u8"lib-src") };
        tree.directory(clone, u8".git");
        tree.file(clone, u8"local.cpp", 100);
        const scan_result result { tree.build() };
        fake_files files {};
        files.add(L"C:\\ws\\proj\\build\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/build"));
        const classification classes { classify(result, rules_options({}), files.reader()) };
        const auto rows { build_artifact_rows(result, classes) };
        const auto plan { std::make_shared<const delete_plan>(checked_delete_plan(result, classes, rows, { u8"build" })) };
        WSC_CHECK_EQ(std::size_t { 1 }, plan->items.size());
        delete_confirm_view view { make_confirm_view(result, classes, plan) };
        WSC_CHECK(view.contains_fetchcontent_clone && view.suspects.rows().empty());
        WSC_CHECK(view.warnings.empty() == false && view.warnings.front().find(u8"미커밋") != std::u8string::npos);
        WSC_CHECK(view.can_confirm() == false);
        view.acknowledged = true;
        WSC_CHECK(view.can_confirm());
    }

    WSC_TEST("presentation: the confirm dialog lists suspect rows and keeps recycle off until the list is acknowledged")
    {
        app_state state { suspect_state() };
        std::vector<std::size_t> checked_verdicts {};
        for (const artifact_row& row : *state.rows)
        {
            if (row.key == u8".vs" || row.key == u8"gen")
                checked_verdicts.push_back(row.verdict_index);
        }
        auto plan { std::make_shared<const delete_plan>(make_delete_plan(*state.result, *state.classes, checked_verdicts)) };
        WSC_CHECK_EQ(std::size_t { 2 }, plan->items.size());
        state.confirm = make_confirm_view(*state.result, *state.classes, plan);
        state.modal = modal_kind::confirm_delete;
        WSC_CHECK_EQ(std::size_t { 1 }, state.confirm->suspects.rows().size());
        if (state.confirm->suspects.rows().empty() == false)
        {
            WSC_CHECK(state.confirm->suspects.rows().front().path == u8"gen");
            WSC_CHECK(state.confirm->suspects.rows().front().names == std::vector<std::u8string> { u8"sub\\notes.md" });
        }
        WSC_CHECK(state.confirm->can_confirm() == false);
        // 창 최소(960×600)에서도 단추가 대화상자 안에 선다.
        WSC_CHECK(button_enabled(build_confirm_dialog(state, 960.0f, 540.0f), u8"confirm-recycle", 960.0f, 540.0f) == std::optional<bool> { false });
        WSC_CHECK(button_enabled(build_confirm_dialog(state, 960.0f, 540.0f), u8"confirm-cancel", 960.0f, 540.0f) == std::optional<bool> { true });
        state.confirm->acknowledged = true;
        WSC_CHECK(state.confirm->can_confirm());
        WSC_CHECK(button_enabled(build_confirm_dialog(state, 960.0f, 540.0f), u8"confirm-recycle", 960.0f, 540.0f) == std::optional<bool> { true });

        // 의심 행이 없는 계획에는 묶음도 확인 칸도 없고 단추는 처음부터 켜진다.
        const artifact_row* const vs { find_row(*state.rows, u8".vs") };
        auto plain_plan { std::make_shared<const delete_plan>(make_delete_plan(*state.result, *state.classes, { vs != nullptr ? vs->verdict_index : 0 })) };
        state.confirm = make_confirm_view(*state.result, *state.classes, plain_plan);
        WSC_CHECK(state.confirm->suspects.rows().empty() && state.confirm->can_confirm());
        WSC_CHECK(button_enabled(build_confirm_dialog(state, 1280.0f, 760.0f), u8"confirm-recycle", 1280.0f, 760.0f) == std::optional<bool> { true });
    }

    WSC_TEST("presentation: the result notice distinguishes cancellation, permanent deletion and successful empty folders")
    {
        const app_state state { suspect_state() };
        const auto summarize = [&state](const std::vector<delete_report_item>& report)
        {
            return make_result_notice(make_result_view(*state.result, report, {}));
        };
        const delete_report_item cancelled { .outcome = delete_outcome::cancelled };
        const delete_report_item failed { .outcome = delete_outcome::failed };
        const delete_report_item permanent { .outcome = delete_outcome::permanent_fallback };
        const delete_report_item moved { .outcome = delete_outcome::recycled };
        const workspace_notice none { summarize({ cancelled, failed }) };
        WSC_CHECK(none.severity == luil::ui_severity::warning);
        WSC_CHECK(none.title.find(u8"옮겼습니다") == std::u8string::npos);
        WSC_CHECK(none.title.find(u8"실패 1개") != std::u8string::npos);
        WSC_CHECK(none.title.find(u8"취소·건너뜀 1개") != std::u8string::npos);
        WSC_CHECK(none.message.find(u8"비워") == std::u8string::npos);
        WSC_CHECK(summarize({}).severity == luil::ui_severity::warning);
        const workspace_notice lost { summarize({ permanent }) };
        WSC_CHECK(lost.title == u8"영구 삭제 1개" && lost.severity == luil::ui_severity::warning);
        WSC_CHECK(lost.message.find(u8"되살릴 수 없습니다") != std::u8string::npos);
        const delete_report_item stopped { .outcome = delete_outcome::skipped_revalidation, .skip_reason = delete_skip_reason::protection_unverified };
        const workspace_notice changed { summarize({ moved, stopped }) };
        WSC_CHECK(changed.message.find(u8"보호 설정") != std::u8string::npos && changed.severity == luil::ui_severity::warning);
        const workspace_notice mixed { summarize({ moved, permanent }) };
        WSC_CHECK(mixed.title.find(u8"영구 삭제 1개") != std::u8string::npos && mixed.severity == luil::ui_severity::warning);
        const workspace_notice success { summarize({ moved }) };
        WSC_CHECK(success.title.find(u8"휴지통으로 옮겼습니다") != std::u8string::npos && success.severity == luil::ui_severity::success);
    }

    WSC_TEST("presentation: the result card names the skip reason and offers a rescan only for reasons a rescan resolves")
    {
        app_state state { suspect_state() };
        const auto item_for = [&state](const std::u8string_view key)
        {
            delete_item item {};
            item.node = find_node_by_relative_path(*state.result, key);
            item.path = L"C:\\ws\\proj\\" + std::wstring { key.begin(), key.end() };
            item.allocated_bytes = 100;
            return item;
        };
        delete_report_item moved {};
        moved.item = item_for(u8".vs");
        moved.outcome = delete_outcome::recycled;
        delete_report_item fresh {};
        fresh.item = item_for(u8"gen");
        fresh.outcome = delete_outcome::skipped_revalidation;
        fresh.message = u8"스캔 뒤 새로 생긴 항목(new.txt)이 있습니다.";
        fresh.skip_reason = delete_skip_reason::new_child;
        fresh.skip_detail = L"new.txt";
        delete_report_item outside {};
        outside.item = item_for(u8"__pycache__");
        outside.outcome = delete_outcome::skipped_revalidation;
        outside.message = u8"작업 영역 밖의 경로입니다.";
        outside.skip_reason = delete_skip_reason::outside_workspace;

        const delete_result_view view { make_result_view(*state.result, { moved, fresh, outside }, u8"C:\\ws\\proj") };
        WSC_CHECK_EQ(std::size_t { 1 }, view.rescan_resolvable_count);
        WSC_CHECK_EQ(std::size_t { 2 }, view.skipped_count);
        bool found { false };
        for (const result_row& row : view.outcomes.rows())
        {
            if (row.path == u8"gen")
            {
                found = true;
                WSC_CHECK(row.skip_reason == delete_skip_reason::new_child && row.skip_detail == u8"new.txt");
            }
        }
        WSC_CHECK(found);
        WSC_CHECK(skip_reason_text(delete_skip_reason::new_child, u8"new.txt") == u8"새 항목이 생김(new.txt)");
        WSC_CHECK(skip_reason_text(delete_skip_reason::file_changed, u8"sub\\main.cc") == u8"파일이 바뀜(sub\\main.cc)");
        WSC_CHECK(skip_reason_text(delete_skip_reason::workspace_changed, {}) == u8"작업 영역 폴더가 바뀜");
        WSC_CHECK(skip_reason_text(delete_skip_reason::none, u8"").empty());

        state.delete_result = view;
        WSC_CHECK(button_enabled(build_result_card(state), u8"result-rescan", 420.0f, 360.0f) == std::optional<bool> { true });
        WSC_CHECK(button_enabled(build_result_card(state), u8"result-close", 420.0f, 360.0f).has_value());
        // 다시 스캔으로 풀리지 않는 까닭뿐이면 단추가 없다.
        state.delete_result = make_result_view(*state.result, { moved, outside }, u8"C:\\ws\\proj");
        WSC_CHECK(button_enabled(build_result_card(state), u8"result-rescan", 420.0f, 360.0f).has_value() == false);
    }

    WSC_TEST("driver: 검색으로 숨은 체크는 확인을 요구하고 마지막 행까지 같은 크기 기준으로 보인다")
    {
        const scratch_folder folder { L"wsc-confirm-list" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        write_file(workspace / L"CMakeLists.txt", "project(ws)");
        for (int index { 1 }; index <= 18; ++index)
            write_file(workspace / std::to_wstring(index) / L"__pycache__" / L"test.pyc", std::string(static_cast<std::size_t>(index), 'x'));
        saved_settings settings {};
        settings.basis = size_basis::logical;
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        options.mover = [](const auto&, const auto&, delete_progress&, std::stop_token)
        {
            return std::vector<delete_report_item> {};
        };
        WSC_CHECK(save_settings(options.settings_path, settings));
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main; }));
        const app_state& state { driver.state() };
        WSC_CHECK_EQ(std::size_t { 18 }, state.checked.size());
        const workspace_totals before { state.totals };
        static_cast<void>(driver.make_frame());
        const auto old_checks { state.checked_view };
        driver.handle(luil::app_message { toggle_check_intent { u8"1\\__pycache__" } });
        WSC_CHECK(state.totals.selected_bytes + 1 == before.selected_bytes);
        WSC_CHECK(state.totals.class_bytes == before.class_bytes && state.totals.total_bytes == before.total_bytes);
        driver.handle(luil::app_message { toggle_check_intent { u8"1\\__pycache__" } });
        static_cast<void>(driver.make_frame());
        WSC_CHECK(old_checks != state.checked_view && state.checked_view != nullptr && *state.checked_view == state.checked);
        driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_search, .command = luil::text::text_edit_command::insert, .text = u8"18\\" } } });
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(state.confirm.has_value());
        if (state.confirm.has_value())
        {
            WSC_CHECK_EQ(std::size_t { 17 }, state.confirm->hidden_count);
            WSC_CHECK(state.confirm->can_confirm() == false && state.confirm->suspects.rows().empty());
            WSC_CHECK_EQ(std::uint64_t { 171 }, state.confirm->total_bytes);
            WSC_CHECK_EQ(state.totals.selected_bytes, state.confirm->total_bytes);
            WSC_CHECK(state.confirm->targets.rows().size() == 18 && state.confirm->targets.rows().back().bytes == 1);
            const auto first { driver.make_frame() };
            const luil::ui_element_id last { kind_cell, u8"confirm-row-17-path" };
            WSC_CHECK(first->tree->find(last) == nullptr);
            driver.handle(luil::app_message { review_scroll_intent { review_section::plan, 312.0f, true, 432.0f } });
            const auto bottom { driver.make_frame() };
            const luil::ui_element* const cell { bottom->tree->find(last) };
            WSC_CHECK(cell != nullptr && cell->tooltip() == u8"1\\__pycache__");
            WSC_CHECK(first->tree->find(last) == nullptr);
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::recycle } });
            WSC_CHECK(state.modal == modal_kind::confirm_delete);
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::toggle_acknowledged } });
            WSC_CHECK(state.confirm.has_value() && state.confirm->can_confirm());
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
        }
        driver.stop_workers();
    }

    WSC_TEST("driver: 앞선 확인 창에서 늦게 온 입력은 새 계획의 선택과 실행에 영향을 주지 않는다")
    {
        const scratch_folder folder { L"wsc-late-confirm" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        write_file(workspace / L"CMakeLists.txt", "project(ws)");
        write_file(workspace / L".vs" / L"Browse.VC.db", "v");
        write_file(workspace / L"tmp" / L"__pycache__" / L"test.pyc", "py");
        bool moved { false };
        cleaner_options options {};
        options.fixed_drive = [](const std::wstring&) { return true; };
        options.mover = [&moved](const auto&, const auto&, delete_progress&, std::stop_token)
        {
            moved = true;
            return std::vector<delete_report_item> {};
        };
        cleaner_driver driver { options };
        const app_state& state { driver.state() };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(pump_until(driver, [](const app_state& value) { return value.stage == app_stage::main; }));
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::panel } } });
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(state.confirm.has_value() && state.confirm->hidden_count == 2);
        const confirm_delete_intent acknowledge { state, confirm_action::toggle_acknowledged };
        const confirm_delete_intent rescan { state, confirm_action::toggle_rescan };
        const confirm_delete_intent cancel { state, confirm_action::cancel };
        driver.handle(luil::app_message { acknowledge });
        WSC_CHECK(state.confirm.has_value() && state.confirm->can_confirm());
        const confirm_delete_intent previous { state, confirm_action::recycle };
        driver.handle(luil::app_message { cancel });
        driver.handle(luil::app_message { toggle_check_intent { u8".vs" } });
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(state.confirm.has_value() && state.confirm->hidden_count == 1);
        driver.handle(luil::app_message { acknowledge });
        driver.handle(luil::app_message { rescan });
        driver.handle(luil::app_message { cancel });
        WSC_CHECK(state.confirm.has_value() && state.confirm->rescan_after && !state.confirm->can_confirm());
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::toggle_acknowledged } });
        driver.handle(luil::app_message { previous });
        WSC_CHECK(state.confirm.has_value() && state.confirm->can_confirm());
        driver.handle(luil::app_message { confirm_delete_intent { state, confirm_action::cancel } });
        WSC_CHECK(state.modal == modal_kind::none);
        driver.stop_workers();
        WSC_CHECK(moved == false);
    }

    WSC_TEST("presentation: 재검증한 행이 부모에 흡수되거나 하위 후보로 나뉘어도 같은 스캔에서는 체크할 수 없다")
    {
        tree_builder tree { L"C:\\ws" };
        for (const auto* const name : { u8"pkg", u8"pkg-old", u8"other" })
        {
            const node_index folder { tree.directory(0, name) };
            tree.file(tree.directory(folder, u8"__pycache__"), u8"test.pyc", 123);
        }
        const scan_result result { tree.build() };
        const classification classes { classify(result, rules_options({}), read_text_file {}) };
        const std::set<std::u8string> retired { u8"pkg", u8"other\\__pycache__\\test.pyc" };
        const auto rows { build_artifact_rows(result, classes, size_basis::allocated, retired) };
        const auto checked { default_checked_keys(rows, classes) };
        WSC_CHECK(checked == std::set<std::u8string> { u8"pkg-old\\__pycache__" });
        WSC_CHECK_EQ(2, std::ranges::count_if(rows, [](const artifact_row& row) { return row.needs_rescan && !row.checkable; }));
        WSC_CHECK_EQ(std::size_t { 3 }, default_checked_keys(build_artifact_rows(result, classes), classes).size());
    }

    WSC_TEST("driver: 확인 창이 열린 뒤 다른 창이 추가한 예외를 덮어쓰거나 예전 계획으로 옮기지 않는다")
    {
        const scratch_folder folder { L"wsc-settings-changed" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        write_file(workspace / L"CMakeLists.txt", "project(ws)");
        write_file(workspace / L".vs" / L"Browse.VC.db", "v");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        bool moved { false };
        options.mover = [&moved](const auto&, const auto&, delete_progress&, std::stop_token)
        {
            moved = true;
            return std::vector<delete_report_item> {};
        };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main; }));
        WSC_CHECK(driver.state().checked.contains(u8".vs"));
        settings_session other {};
        saved_settings next { other.load(options.settings_path).settings };
        // 창 크기만 바뀐 것은 판정 충돌이 아니다.
        next.panel_width = 500.0f;
        WSC_CHECK(other.save(options.settings_path, next));
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(driver.state().confirm.has_value());

        next.user_rules.exclusions.push_back({ .id = u8"EX-1", .kind = user_match_kind::folder_name, .pattern = u8".vs" });
        WSC_CHECK(other.save(options.settings_path, next));
        driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::recycle } });
        WSC_CHECK(driver.state().modal == modal_kind::none && driver.state().confirm.has_value() == false);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::panel } } });
        WSC_CHECK(driver.state().settings_save_error.empty() == false);
        WSC_CHECK(load_settings(options.settings_path).settings.user_rules == next.user_rules);
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(driver.state().confirm.has_value() == false);
        driver.stop_workers();
        WSC_CHECK(moved == false);
    }

    WSC_TEST("driver: 같은 경로의 다른 폴더에는 앞 체크와 되돌리기를 적용하지 않고 식별자 없이는 옮기지 않는다")
    {
        const scratch_folder folder { L"wsc-root-change" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        write_file(workspace / L"CMakeLists.txt", "project(ws)");
        write_file(workspace / L".vs" / L"Browse.VC.db", "v");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        int scans { 0 };
        options.scan = [&scans](const scan_options& request, scan_progress& progress, const std::stop_token stop)
        {
            scan_result result { scan_workspace(request, progress, stop) };
            if (++scans == 2 && result.root_identity)
                result.root_identity->file[0] ^= 1;
            if (scans == 3)
                result.root_identity.reset();
            return result;
        };
        cleaner_driver driver { options };
        const auto run = [&driver](const std::u8string_view id) { driver.handle(luil::app_message { run_command_intent { std::u8string { id } } }); };
        const auto ready = [](const app_state& state) { return state.stage == app_stage::main; };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(pump_until(driver, ready));
        run(command_ids::uncheck_all);
        run(command_ids::check_all);
        WSC_CHECK(driver.state().checked.contains(u8".vs"));
        WSC_CHECK(driver.state().check_undos.empty() == false);
        run(command_ids::rescan);
        WSC_CHECK(pump_until(driver, ready));
        WSC_CHECK(driver.state().checked.empty());
        WSC_CHECK(driver.state().check_undos.empty());
        const auto before { driver.state().classes };
        run(std::u8string { command_ids::builtin_prefix } + u8"python");
        WSC_CHECK(pump_until(driver, [&before](const app_state& state) { return state.classes != before; }));
        WSC_CHECK(driver.state().checked.empty());
        run(command_ids::rescan);
        WSC_CHECK(pump_until(driver, ready));
        run(command_ids::check_all);
        WSC_CHECK(driver.state().checked.contains(u8".vs"));
        WSC_CHECK(evaluate_command(driver.state(), command_ids::recycle).enabled == false);
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(driver.state().confirm.has_value() == false);
        driver.stop_workers();
    }

    WSC_TEST("driver: 재검증을 통과하지 못한 행은 자동 체크되지 않고 실패한 재스캔은 닫을 때 다시 시도한다")
    {
        const scratch_folder folder { L"wsc-rescan-result" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        write_file(workspace / L"CMakeLists.txt", "project(ws)");
        write_file(workspace / L".vs" / L"Browse.VC.db", "v");
        cleaner_options options {};
        options.fixed_drive = [](const std::wstring&) { return true; };
        int scans { 0 };
        options.scan = [&scans](const scan_options& request, scan_progress& progress, const std::stop_token stop)
        {
            if (++scans == 2)
                throw std::runtime_error { "rescan failed" };
            return scan_workspace(request, progress, stop);
        };
        options.mover = [](const std::vector<delete_item>& items, const std::wstring&, delete_progress&, std::stop_token)
        {
            std::vector<delete_report_item> report {};
            for (const delete_item& item : items)
                report.push_back({ .item = item, .outcome = delete_outcome::skipped_revalidation, .skip_reason = delete_skip_reason::file_changed });
            return report;
        };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main; }));
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::panel } } });
        WSC_CHECK(right_panel_visible(driver.state()) == false);
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(driver.state().confirm.has_value() && driver.state().confirm->rescan_after);
        WSC_CHECK(driver.state().confirm.has_value() && driver.state().confirm->hidden_count == 1 && !driver.state().confirm->can_confirm());
        driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::toggle_acknowledged } });
        driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::recycle } });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.delete_result.has_value(); }));
        WSC_CHECK(driver.state().delete_result.has_value() && driver.state().delete_result->rescanned == false);
        WSC_CHECK(driver.state().checked.empty());
        WSC_CHECK(right_panel_visible(driver.state()) && !driver.state().settings.panel_visible);
        WSC_CHECK(driver.make_frame()->tree->find({ kind_button, u8"result-rescan" }) != nullptr);
        WSC_CHECK(evaluate_command(driver.state(), command_ids::find).enabled == false);
        const artifact_row* const stale { find_row(driver.state(), u8".vs") };
        WSC_CHECK(stale != nullptr && !stale->checkable && stale->needs_rescan);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::check_all } } });
        WSC_CHECK(driver.state().checked.empty());
        driver.handle(luil::app_message { close_result_intent {} });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && !state.delete_result.has_value(); }));
        WSC_CHECK(right_panel_visible(driver.state()) == false);
        const artifact_row* const fresh { find_row(driver.state(), u8".vs") };
        WSC_CHECK(fresh != nullptr && fresh->checkable && !fresh->needs_rescan);
        driver.stop_workers();
        WSC_CHECK_EQ(3, scans);
        WSC_CHECK(driver.state().checked.empty());
        WSC_CHECK(std::filesystem::exists(workspace / L".vs" / L"Browse.VC.db"));
    }

    WSC_TEST("driver: bulk commands hold back suspect rows, one row still checks, and recycle waits for the acknowledgement")
    {
        const scratch_folder folder { L"wsc-driver-suspects" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        write_file(workspace / L"CMakeLists.txt", "project(ws)");
        write_file(workspace / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
        write_file(workspace / L"gen" / L"out.bin", std::string(5000, 'g'));
        write_file(workspace / L"gen" / L"sub" / L"notes.md", "notes");
        write_file(workspace / L"x64" / L"Debug" / L"app.tlog" / L"x.tlog", "t");
        write_file(workspace / L"x64" / L"Debug" / L"app.exe", std::string(7000, 'e'));
        write_file(workspace / L"x64" / L"Debug" / L"main.cpp", "int main() {}");
        saved_settings seed {};
        seed.user_rules.rules.push_back(quick_user_rule(u8"US-1", user_match_kind::folder_name, u8"gen", confidence::high, true));
        const std::wstring settings_path { (folder.path() / L"settings.json").native() };
        WSC_CHECK(save_settings(settings_path, seed));
        cleaner_options options {};
        options.settings_path = settings_path;
        cleaner_driver driver { options };
        const auto run = [&driver](const std::u8string_view id) { driver.handle(luil::app_message { run_command_intent { std::u8string { id } } }); };

        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        if (driver.state().rows == nullptr)
        {
            driver.stop_workers();
            return;
        }
        WSC_CHECK(driver.state().checked == keys({ u8".vs" }));

        run(command_ids::uncheck_all);
        run(command_ids::check_all);
        WSC_CHECK(driver.state().checked == keys({ u8".vs" }));
        WSC_CHECK(driver.state().toasts.empty() == false && has_text(driver.state().toasts.back().text, u8"2개는 체크하지 않았습니다"));
        run(command_ids::uncheck_all);
        run(command_ids::invert_checks);
        WSC_CHECK(driver.state().checked == keys({ u8".vs" }));
        run(command_ids::uncheck_all);
        run(std::u8string { command_ids::check_class_prefix } + u8"review");
        WSC_CHECK(driver.state().checked.empty());
        run(command_ids::reset_checks);
        WSC_CHECK(driver.state().checked == keys({ u8".vs" }));

        // 한 행씩은 체크할 수 있다.
        driver.handle(luil::app_message { select_node_intent { u8"gen" } });
        run(command_ids::check_selected);
        WSC_CHECK(driver.state().checked == keys({ u8".vs", u8"gen" }));

        // 확인 대화상자: 확인 칸이 꺼져 있으면 실행 intent가 와도 지우지 않는다.
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(driver.state().modal == modal_kind::confirm_delete);
        WSC_CHECK(driver.state().confirm.has_value() && driver.state().confirm->suspects.rows().size() == 1);
        driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::recycle } });
        WSC_CHECK(driver.state().modal == modal_kind::confirm_delete);
        WSC_CHECK(driver.state().confirm.has_value());
        driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::toggle_acknowledged } });
        WSC_CHECK(driver.state().confirm.has_value() && driver.state().confirm->can_confirm());
        driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::toggle_acknowledged } });
        WSC_CHECK(driver.state().confirm.has_value() && driver.state().confirm->can_confirm() == false);
        // 실제 휴지통을 건드리지 않도록 취소로 닫는다.
        driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
        WSC_CHECK(driver.state().modal == modal_kind::none);

        // 다시 스캔: 체크해 둔 행에 의심이 새로 서면 그 체크는 되살리지 않는다. 전부터 의심이던 행(gen)의 손 체크는 남는다.
        WSC_CHECK(driver.state().checked.contains(u8".vs"));
        write_file(workspace / L".vs" / L"notes.md", "now hand-written");
        run(command_ids::rescan);
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        const artifact_row* const vs_row { driver.state().rows != nullptr ? find_row(*driver.state().rows, u8".vs") : nullptr };
        WSC_CHECK(vs_row != nullptr && vs_row->handwritten_suspect);
        WSC_CHECK(driver.state().checked == keys({ u8"gen" }));
        driver.stop_workers();
    }

    WSC_TEST("driver: a temporary file must be checked individually after every scan, including undo")
    {
        const scratch_folder folder { L"wsc-driver-manual-only" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        write_file(workspace / L"CMakeLists.txt", "project(ws)");
        write_file(workspace / L".vs" / L"Browse.VC.db", "v");
        write_file(workspace / L"scratch.tmp", std::string(4096, 't'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        saved_settings seed {};
        seed.user_rules.rules.push_back(quick_user_rule(u8"US-1", user_match_kind::folder_name, u8"scratch.tmp", confidence::medium, false));
        WSC_CHECK(save_settings(options.settings_path, seed));
        cleaner_driver driver { options };
        const auto run = [&driver](const std::u8string_view id) { driver.handle(luil::app_message { run_command_intent { std::u8string { id } } }); };
        const auto ready = [](const app_state& state) { return state.stage == app_stage::main && state.rows != nullptr; };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(pump_until(driver, ready));
        const artifact_row* const row { find_row(driver.state(), u8"scratch.tmp") };
        WSC_CHECK(row != nullptr && row->manual_only && row->checkable && !row->handwritten_suspect);
        run(command_ids::uncheck_all);
        run(command_ids::check_all);
        WSC_CHECK(driver.state().checked == keys({ u8".vs" }));
        WSC_CHECK(!driver.state().toasts.empty() && driver.state().toasts.back().text == held_back_toast_text(1, true));
        if (!driver.state().toasts.empty())
            driver.handle(luil::app_message { toast_action_intent { driver.state().toasts.back().id } });
        WSC_CHECK(driver.state().selected == u8"scratch.tmp");
        run(command_ids::check_selected);
        WSC_CHECK(driver.state().checked.contains(u8"scratch.tmp"));

        // 같은 스캔에서 직접 체크한 항목은 일괄 해제를 되돌리면 다시 체크된다.
        run(command_ids::uncheck_all);
        WSC_CHECK(!driver.state().check_undos.empty());
        if (!driver.state().check_undos.empty())
            driver.handle(luil::app_message { toast_action_intent { driver.state().check_undos.back().toast } });
        WSC_CHECK(driver.state().checked == keys({ u8".vs", u8"scratch.tmp" }));
        run(command_ids::rescan);
        WSC_CHECK(pump_until(driver, ready));
        WSC_CHECK(driver.state().checked == keys({ u8".vs" }));

        // 같은 경로가 임시 파일에서 다른 조건의 폴더로 바뀌었어도 앞 스캔의 [되돌리기]로 다시 체크하지 않는다.
        driver.handle(luil::app_message { toggle_check_intent { u8"scratch.tmp" } });
        WSC_CHECK(driver.state().checked.contains(u8"scratch.tmp"));
        run(command_ids::uncheck_all);
        WSC_CHECK(!driver.state().check_undos.empty());
        std::filesystem::rename(workspace / L"scratch.tmp", folder.path() / L"previous.tmp");
        write_file(workspace / L"scratch.tmp" / L"item.bin", "data");
        run(command_ids::rescan);
        WSC_CHECK(pump_until(driver, ready));
        const artifact_row* const replacement { find_row(driver.state(), u8"scratch.tmp") };
        WSC_CHECK(replacement != nullptr && replacement->rule_id == u8"US-1" && replacement->checkable && !replacement->manual_only);
        WSC_CHECK(!driver.state().check_undos.empty());
        if (!driver.state().check_undos.empty())
            driver.handle(luil::app_message { toast_action_intent { driver.state().check_undos.back().toast } });
        WSC_CHECK(driver.state().checked == keys({ u8".vs" }));
        driver.stop_workers();
    }

    WSC_TEST("driver: opening a folder that is itself a workspace opens it as one workspace, once, with the toast")
    {
        const scratch_folder folder { L"wsc-driver-f4a" };
        const std::filesystem::path root { folder.path() / L"f4a" };
        write_file(root / L".git" / L"HEAD", "ref: refs/heads/main");
        write_file(root / L"CMakeLists.txt", "project(f4a)");
        write_file(root / L"src" / L"main.cpp", "int main() {}");
        const std::filesystem::path luil { root / L"third_party" / L"luil" };
        write_file(luil / L".git", "gitdir: ../../.git/modules/luil");
        write_file(luil / L"CMakeLists.txt", "project(luil)");
        write_file(luil / L"src" / L"l.cpp", "int l;");
        const std::filesystem::path x { luil / L"build" / L"x" };
        // CMakeCache.txt는 앞으로 빗금을 쓴다.
        std::string luil_slash { reinterpret_cast<const char*>(to_utf8(luil.native()).c_str()) };
        std::replace(luil_slash.begin(), luil_slash.end(), '\\', '/');
        write_file(x / L"CMakeCache.txt", "CMAKE_HOME_DIRECTORY:INTERNAL=" + luil_slash + "\r\nCMAKE_CACHEFILE_DIR:INTERNAL=" + luil_slash + "/build/x\r\n");
        write_file(x / L"CMakeFiles" / L"cmake.check_cache", "x");
        write_file(x / L"bin" / L"app.exe", std::string(6000, 'a'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };

        const std::u8string root_path { to_utf8(root.native()) };
        driver.handle(luil::app_message { open_workspace_intent { root_path, open_mode::folder_of_workspaces } });
        WSC_CHECK(driver.state().mode == open_mode::folder_of_workspaces);
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        WSC_CHECK(driver.state().mode == open_mode::workspace);
        WSC_CHECK(driver.state().classes != nullptr && driver.state().classes->mode == open_mode::workspace);
        const auto toast_count = [&driver]()
        {
            std::size_t count { 0 };
            for (const app_toast& toast : driver.state().toasts)
                count += toast.text == u8"이 폴더는 작업 영역입니다 — 작업 영역 하나로 열었습니다" ? 1 : 0;
            return count;
        };
        WSC_CHECK_EQ(std::size_t { 1 }, toast_count());
        // 최근 기록과 저장한 설정이 실제로 쓴 방식을 든다.
        const recent_workspace* const recent { find_recent(driver.state().settings, root_path) };
        WSC_CHECK(recent != nullptr && recent->mode == open_mode::workspace && recent->workspace_count == 0);
        const saved_settings stored { load_settings(options.settings_path).settings };
        const recent_workspace* const saved { find_recent(stored, root_path) };
        WSC_CHECK(saved != nullptr && saved->mode == open_mode::workspace);
        WSC_CHECK(saved != nullptr && saved->total_bytes > 0);
        WSC_CHECK_EQ(std::size_t { 1 }, driver.state().settings.recents.size());

        // build\x는 다른 저장소(luil) 소속 H이고 체크되지 않는다.
        const verdict* const tree { own_verdict(driver.state(), u8"third_party\\luil\\build\\x") };
        WSC_CHECK(tree != nullptr && tree->rule_id == u8"CM-01" && tree->grade == confidence::high);
        WSC_CHECK(tree != nullptr && std::ranges::any_of(tree->evidence, [](const std::u8string& line) { return line.starts_with(u8"다른 저장소 소속"); }));
        WSC_CHECK(driver.state().checked.contains(u8"third_party\\luil\\build\\x") == false);
        // 작업 영역 하나로 열었으니 첫 산출물 행을 고른다.
        WSC_CHECK(driver.state().selected.empty() == false);

        // 다시 스캔·다시 판정은 바뀐 방식으로 돌아 알림이 다시 뜨지 않는다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::rescan } } });
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        WSC_CHECK(driver.state().mode == open_mode::workspace);
        WSC_CHECK_EQ(std::size_t { 1 }, toast_count());
        // 최근 목록으로 다시 열면 작업 영역 방식이다.
        driver.handle(luil::app_message { open_recent_intent { root_path } });
        WSC_CHECK(driver.state().mode == open_mode::workspace);
        WSC_CHECK(pump_until(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        WSC_CHECK_EQ(std::size_t { 1 }, toast_count());
        driver.stop_workers();
    }

    WSC_TEST("detail card: long evidence lines flow onto a second line instead of being cut at panel width 420")
    {
        // 머리 "규칙" 뒤의 긴 근거다. 420 패널(안쪽 392)에서 한 줄에 들지 않는다.
        const std::vector<mono_line> lines {
            { .lead = u8"규칙", .text = u8"US-2 배포 출력 · 폴더 이름 deploy-output-for-release · 모든 작업 영역" }
            , { .lead = u8"크기", .text = u8"12 MB" }
        };
        const std::vector<mono_line> wrapped { wrap_mono_lines(lines, 420.0f - 28.0f) };
        WSC_CHECK(wrapped.size() == 3);
        if (wrapped.size() != 3)
            return;
        WSC_CHECK(wrapped[0].lead == u8"규칙" && wrapped[0].continued == false);
        WSC_CHECK(wrapped[1].lead.empty() && wrapped[1].continued);
        WSC_CHECK(wrapped[2].lead == u8"크기" && wrapped[2].text == u8"12 MB");
        // 나눈 두 줄을 이으면 원래 글 그대로다(끊은 자리의 공백은 앞 줄 끝에 남는다). 보조 기술 이름도 원래 글이다.
        WSC_CHECK(wrapped[0].text + wrapped[1].text == lines[0].text);
        WSC_CHECK(wrapped[1].text.starts_with(u8" ") == false);
        const mono_box box { u8"evidence", wrapped, luil::text_elide::end };
        WSC_CHECK(box.accessibility().name == u8"규칙 " + lines[0].text + u8"\n크기 12 MB");
        // 줄마다 머리 뒤 자리에 든다.
        const float room { 420.0f - 28.0f - 16.0f - mono_text_width(u8"규칙", 11.0f) - 7.0f };
        const auto shown = [](std::u8string text)
        {
            while (text.empty() == false && text.back() == u8' ')
                text.pop_back();
            return text;
        };
        WSC_CHECK(mono_text_width(shown(wrapped[0].text), 11.0f) <= room + 1.0f);
        WSC_CHECK(mono_text_width(shown(wrapped[1].text), 11.0f) <= room + 1.0f);
        // 폭을 모르면(0) 나누지 않는다.
        WSC_CHECK(wrap_mono_lines(lines, 0.0f).size() == 2);
        // 아주 긴 줄도 두 줄까지만 흐르고, 둘째 줄이 나머지를 모두 든다(그릴 때 끝을 줄인다).
        const std::vector<mono_line> long_line {
            { .lead = u8"근거", .text = u8"CMAKE_HOME_DIRECTORY = C:/work/demo/projects/desktop/third_party/components/renderer/examples/preview/build/vs2026/very/deep/path" }
        };
        const std::vector<mono_line> capped { wrap_mono_lines(long_line, 420.0f - 28.0f) };
        WSC_CHECK(capped.size() == 2);
        WSC_CHECK(capped.size() == 2 && capped[0].text + capped[1].text == long_line[0].text);
    }

    WSC_TEST("fix: 라이트 테마 입력 칸 테두리는 luil 내장값이 흰 표면·창 바탕 위 3:1을 넘고, 입력 칸 아닌 테는 시안의 옅은 색 그대로다")
    {
        // WCAG 대비다. 반투명 테두리는 그 칸이 놓이는 바탕에 겹친 색으로 잰다.
        const auto channel = [](const luil::ui_color color, const unsigned shift) { return static_cast<float>((color >> shift) & 0xffU); };
        const auto composite = [&channel](const luil::ui_color top, const luil::ui_color base)
        {
            const float alpha { channel(top, 24) / 255.0f };
            const auto mix = [&](const unsigned shift)
            {
                return static_cast<std::uint8_t>(channel(top, shift) * alpha + channel(base, shift) * (1.0f - alpha) + 0.5f);
            };
            return luil::make_ui_color(mix(16), mix(8), mix(0));
        };
        const auto contrast = [&composite](const luil::ui_color border, const luil::ui_color background)
        {
            const float lighter { luil::relative_luminance(background) };
            const float darker { luil::relative_luminance(composite(border, background)) };
            return (std::max(lighter, darker) + 0.05f) / (std::min(lighter, darker) + 0.05f);
        };

        const luil::ui_style& builtin { luil::default_ui_style() };
        const luil::accent_definition accent { luil::accent_for(luil::default_accent_id) };
        const luil::ui_color_palette light { luil::color_palette_for(builtin, luil::color_theme::light, accent) };

        // 찾기 칸(표면)·규칙 칸(창 바탕)이 서는 두 바탕 모두에서 3:1을 넘는다. luil 12.6 앞의 내장값(#1f1f1f59)은 약 2.1:1이었다.
        const float on_surface { contrast(light.input_border, light.surface_background) };
        const float on_window { contrast(light.input_border, light.window_background) };
        std::printf("    light input border: %.2f on surface, %.2f on window\n", static_cast<double>(on_surface), static_cast<double>(on_window));
        WSC_CHECK(on_surface >= 3.0f);
        WSC_CHECK(on_window >= 3.0f);
        // 꺼진 체크 상자 고리(control_border)보다는 옅다(ui_theme.h의 약속).
        WSC_CHECK((light.input_border >> 24U) < (light.control_border >> 24U));

        // 입력 칸이 아닌 앱 그리기(크기 지도 작업 영역 테·끌어 놓기 점선·사이드바 막대 바탕)는 라이트에서 시안의 #1f1f1f59다.
        //  - 입력 칸 테두리보다 옅어 누를 수 있는 칸처럼 보이지 않는다. 팔레트가 무엇이든 그 값이다.
        WSC_CHECK(quiet_border(light, luil::color_theme::light) == 0x591f1f1fU);
        WSC_CHECK((quiet_border(light, luil::color_theme::light) >> 24U) < (light.input_border >> 24U));
        // 다크·고대비는 팔레트의 입력 칸 테두리다. 내장값과 겹치지 않는 값을 실어 그 칸을 읽는지 본다.
        luil::ui_color_palette probe { light };
        probe.input_border = 0x2a123456U;
        WSC_CHECK(quiet_border(probe, luil::color_theme::dark) == 0x2a123456U);
        WSC_CHECK(quiet_border(probe, luil::color_theme::high_contrast) == 0x2a123456U);
        WSC_CHECK(quiet_border(probe, luil::color_theme::light) == 0x591f1f1fU);

        // 앱은 frame에 스타일을 싣지 않아 luil 내장 스타일로 그린다(창과 화면 밖 PNG가 같은 값을 그린다).
        const scratch_folder folder { L"wsc-fix-input-border" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.theme = theme_choice::light;
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->style == nullptr);
        driver.stop_workers();
    }
}
