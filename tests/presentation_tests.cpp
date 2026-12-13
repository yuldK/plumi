#include "test_support.h"

#include "application/null_advisor.h"
#include "domain/classifier.h"
#include "infrastructure/win32/marker_file_reader.h"
#include "infrastructure/win32/workspace_scanner.h"
#include "presentation/app_state.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/treemap_model.h"
#include "presentation/ui/treemap_element.h"
#include "presentation/views/main_view.h"

#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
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

    WSC_TEST("presentation: treemap keeps git metadata and artifact interiors closed")
    {
        const closed_fixture fixture { make_closed_fixture() };
        const auto model { build_treemap_model(fixture.result, fixture.classes, u8"", 1200.0f, 800.0f) };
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
        // 닫힌 칸도 들어갈 수 있는 폴더다(두 번 누르기·Enter·UIA 펼치기).
        WSC_CHECK(model->cells[model->by_owner.at(u8".git")].zoomable);
        WSC_CHECK(model->cells[model->by_owner.at(u8"build\\vs2026\\src")].zoomable);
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

        // 산출물 판정 노드로 들어가면 개관에서 닫았던 한 단계 아래(obj)와 그 아래 파일까지 그린다.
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
        const auto tree { std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(build_workspace_view(state, width, 1.0f, model), { 0.0f, 0.0f, width, height }, 1.0f)) };
        luil::interaction_controller controller {};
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

        // Backspace는 크기 지도가 받지 않고 작업 영역으로 흘러 상위 폴더로 간다.
        luil::key_pressed_event back {};
        back.key = luil::key_code::backspace;
        const std::vector<luil::input_action> went_up { controller.process(back) };
        const luil::app_message* const parent { first_message(went_up) };
        WSC_CHECK(parent != nullptr && parent->get<navigate_up_intent>() != nullptr);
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
            const bool labelled { rect.width >= 22.0f && rect.height >= 14.0f };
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
}
