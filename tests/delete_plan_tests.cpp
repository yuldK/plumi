#include "classifier_test_tree.h"
#include "test_support.h"

#include "domain/classifier.h"
#include "domain/delete_plan.h"
#include "domain/user_rules.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace wsc {
    namespace {
        // 노드 번호를 이름으로 불러 테스트가 읽히게 한다.
        enum fake_node : node_index
        {
            root_node = 0,
            build_node,
            tree_node,
            cache_node,
            obj_node,
            vs_node,
            x64_node,
            debug_node,
            link_node,
            third_party_node,
            sub_node,
            sub_build_node,
            git_node,
            lib_node,
        };

        [[nodiscard]] scan_node make_node(const node_index parent, const std::u8string& name, const std::uint64_t bytes, const std::uint32_t flags)
        {
            scan_node node {};
            node.parent = parent;
            node.name = name;
            node.logical_bytes = bytes;
            node.allocated_bytes = bytes;
            node.flags = flags;
            return node;
        }

        // 계획 작성은 부모 연결과 플래그만 읽는다. 자식 구간은 비워 둔다.
        [[nodiscard]] scan_result make_fake_scan(const std::wstring& root_path)
        {
            scan_result result {};
            result.root_path = root_path;
            result.nodes = {
                make_node(no_node, u8"ws", 2000, node_flag::directory | node_flag::has_git_marker | node_flag::has_cmake_lists)
                , make_node(root_node, u8"build", 1000, node_flag::directory | node_flag::contains_reparse_point)
                , make_node(build_node, u8"vs2026", 1000, node_flag::directory | node_flag::has_cmake_cache | node_flag::has_cmake_files)
                , make_node(tree_node, u8"CMakeCache.txt", 10, 0)
                , make_node(tree_node, u8"obj", 900, node_flag::directory)
                , make_node(root_node, u8".vs", 300, node_flag::directory)
                , make_node(root_node, u8"x64", 200, node_flag::directory)
                , make_node(x64_node, u8"Debug", 200, node_flag::directory | node_flag::has_msbuild_marker)
                , make_node(build_node, u8"link", 0, node_flag::directory | node_flag::reparse_point)
                , make_node(root_node, u8"third_party", 50, node_flag::directory | node_flag::contains_git_marker)
                , make_node(third_party_node, u8"sub", 50, node_flag::directory | node_flag::has_git_marker)
                , make_node(sub_node, u8"build", 50, node_flag::directory | node_flag::has_cmake_cache)
                , make_node(root_node, u8".git", 5, node_flag::directory)
                , make_node(tree_node, u8"Lib", 90, node_flag::directory)
            };
            return result;
        }

        [[nodiscard]] verdict make_verdict(const node_index node, const std::u8string_view rule_id, const confidence grade)
        {
            verdict value {};
            value.node = node;
            value.rule_id = rule_id;
            value.grade = grade;
            value.unit = delete_unit_kind::whole;
            value.default_checked = true;
            return value;
        }

        // 판정 순서가 곧 인덱스다. 테스트마다 필요한 인덱스만 체크한다.
        [[nodiscard]] classification make_fake_classes()
        {
            classification classes {};

            verdict tree { make_verdict(tree_node, u8"CM-01", confidence::certain) };
            tree.expected_marker = u8"build\\vs2026\\CMakeCache.txt";
            tree.contains_redownload = true;
            classes.verdicts.push_back(tree);                                                        // 0

            classes.verdicts.push_back(make_verdict(vs_node, u8"VS-01", confidence::high));          // 1
            classes.verdicts.push_back(make_verdict(debug_node, u8"VS-07", confidence::high));       // 2

            verdict split { make_verdict(tree_node, u8"CM-01", confidence::certain) };
            split.unit = delete_unit_kind::split;
            split.split_units = { cache_node, obj_node, lib_node };
            split.expected_marker = u8"build/vs2026/CMakeCache.txt";
            classes.verdicts.push_back(split);                                                       // 3

            verdict foreign { make_verdict(sub_build_node, u8"CM-01", confidence::high) };
            foreign.evidence.push_back(u8"다른 저장소 소속(third_party\\sub)");
            foreign.default_checked = false;
            classes.verdicts.push_back(foreign);                                                     // 4

            classes.verdicts.push_back(make_verdict(root_node, u8"CM-04", confidence::medium));      // 5
            classes.verdicts.push_back(make_verdict(git_node, u8"PR-01", confidence::medium));       // 6
            classes.verdicts.push_back(make_verdict(link_node, u8"PR-05", confidence::medium));      // 7
            classes.verdicts.push_back(make_verdict(sub_node, u8"PR-02", confidence::medium));       // 8

            verdict none { make_verdict(debug_node, u8"VS-07", confidence::high) };
            none.unit = delete_unit_kind::none;
            classes.verdicts.push_back(none);                                                        // 9

            classes.verdicts.push_back(make_verdict(vs_node, u8"PR-06", confidence::protected_));    // 10
            classes.verdicts.push_back(make_verdict(obj_node, u8"CM-13", confidence::certain));      // 11
            return classes;
        }
    }
}

WSC_TEST("delete_plan: whole 판정은 노드 하나씩 들어가고 합계가 맞다")
{
    const wsc::scan_result scan { wsc::make_fake_scan(L"S:\\ws") };
    const wsc::classification classes { wsc::make_fake_classes() };
    const wsc::delete_plan plan { wsc::make_delete_plan(scan, classes, { 0, 1, 2 }) };

    WSC_CHECK_EQ(std::size_t { 3 }, plan.items.size());
    WSC_CHECK_EQ(std::uint64_t { 1500 }, plan.total_bytes);
    if (plan.items.size() != 3)
        return;

    WSC_CHECK(plan.items[0].path == L"S:\\ws\\build\\vs2026");
    WSC_CHECK_EQ(wsc::node_index { wsc::tree_node }, plan.items[0].node);
    WSC_CHECK(plan.items[0].rule_id == u8"CM-01");
    WSC_CHECK(plan.items[0].expected_marker == L"S:\\ws\\build\\vs2026\\CMakeCache.txt");
    WSC_CHECK(plan.items[1].path == L"S:\\ws\\.vs");
    WSC_CHECK(plan.items[1].expected_marker.empty());
    WSC_CHECK(plan.items[2].path == L"S:\\ws\\x64\\Debug");
    WSC_CHECK_EQ(std::uint64_t { 200 }, plan.items[2].allocated_bytes);
}

WSC_TEST("delete_plan: split은 단위마다 펼치고 마커를 품은 단위를 맨 뒤에 둔다")
{
    const wsc::scan_result scan { wsc::make_fake_scan(L"S:\\ws") };
    const wsc::classification classes { wsc::make_fake_classes() };
    const wsc::delete_plan plan { wsc::make_delete_plan(scan, classes, { 3 }) };

    WSC_CHECK_EQ(std::size_t { 3 }, plan.items.size());
    WSC_CHECK_EQ(std::uint64_t { 1000 }, plan.total_bytes);
    if (plan.items.size() != 3)
        return;

    WSC_CHECK_EQ(wsc::node_index { wsc::obj_node }, plan.items[0].node);
    WSC_CHECK_EQ(wsc::node_index { wsc::lib_node }, plan.items[1].node);
    WSC_CHECK_EQ(wsc::node_index { wsc::cache_node }, plan.items[2].node);
    WSC_CHECK(plan.items[2].path == L"S:\\ws\\build\\vs2026\\CMakeCache.txt");
    // `/` 구분 마커도 루트 기준 절대 경로로 풀린다.
    for (const wsc::delete_item& item : plan.items)
        WSC_CHECK(item.expected_marker == L"S:\\ws\\build\\vs2026\\CMakeCache.txt");
}

WSC_TEST("delete_plan: 마커는 루트 기준으로만 풀고, 판정 노드 밖이나 절대 경로면 그 판정을 뺀다")
{
    const wsc::scan_result scan { wsc::make_fake_scan(L"S:\\ws") };
    wsc::classification classes { wsc::make_fake_classes() };

    // 판정 노드 기준으로 쓴 마커는 루트 바로 아래를 가리키게 되어 트리 밖이다.
    classes.verdicts[0].expected_marker = u8"CMakeCache.txt";
    WSC_CHECK(wsc::make_delete_plan(scan, classes, { 0 }).items.empty());

    classes.verdicts[0].expected_marker = u8"S:\\ws\\build\\vs2026\\CMakeCache.txt";
    WSC_CHECK(wsc::make_delete_plan(scan, classes, { 0 }).items.empty());

    // 형제 트리를 가리키는 마커도 받지 않는다.
    classes.verdicts[0].expected_marker = u8"build\\vs2026-other\\CMakeCache.txt";
    WSC_CHECK(wsc::make_delete_plan(scan, classes, { 0 }).items.empty());

    classes.verdicts[0].expected_marker = u8"build\\vs2026\\CMakeCache.txt";
    WSC_CHECK_EQ(std::size_t { 1 }, wsc::make_delete_plan(scan, classes, { 0 }).items.size());
}

WSC_TEST("delete_plan: 금지 경로·링크·경계·none·보호 판정은 걸러 낸다")
{
    const wsc::scan_result scan { wsc::make_fake_scan(L"S:\\ws") };
    const wsc::classification classes { wsc::make_fake_classes() };
    const wsc::delete_plan plan { wsc::make_delete_plan(scan, classes, { 5, 6, 7, 8, 9, 10 }) };

    WSC_CHECK(plan.items.empty());
    WSC_CHECK_EQ(std::uint64_t { 0 }, plan.total_bytes);
    WSC_CHECK_EQ(std::uint32_t { 0 }, plan.redownload_count);
    WSC_CHECK_EQ(std::uint32_t { 0 }, plan.foreign_repository_count);
}

WSC_TEST("delete_plan: 겹치는 판정은 바깥 것만, 중복·범위 밖 인덱스는 무시한다")
{
    const wsc::scan_result scan { wsc::make_fake_scan(L"S:\\ws") };
    const wsc::classification classes { wsc::make_fake_classes() };
    const wsc::delete_plan plan { wsc::make_delete_plan(scan, classes, { 11, 0, 0, 999, 3 }) };

    WSC_CHECK_EQ(std::size_t { 1 }, plan.items.size());
    WSC_CHECK_EQ(std::uint64_t { 1000 }, plan.total_bytes);
    if (!plan.items.empty())
        WSC_CHECK_EQ(wsc::node_index { wsc::tree_node }, plan.items[0].node);
}

WSC_TEST("delete_plan: 재다운로드와 다른 저장소 소속을 센다")
{
    const wsc::scan_result scan { wsc::make_fake_scan(L"S:\\ws") };
    wsc::classification classes { wsc::make_fake_classes() };
    const wsc::delete_plan plan { wsc::make_delete_plan(scan, classes, { 0, 1, 4 }) };

    WSC_CHECK_EQ(std::size_t { 3 }, plan.items.size());
    WSC_CHECK_EQ(std::uint32_t { 1 }, plan.redownload_count);
    WSC_CHECK_EQ(std::uint32_t { 1 }, plan.foreign_repository_count);

    // 근거 문자열이 없어도 조상에 .git 경계가 있으면 다른 저장소 소속으로 센다.
    classes.verdicts[4].evidence.clear();
    classes.verdicts[1].cost = wsc::regen_cost::r2_redownload;
    const wsc::delete_plan structural { wsc::make_delete_plan(scan, classes, { 1, 4 }) };
    WSC_CHECK_EQ(std::uint32_t { 1 }, structural.foreign_repository_count);
    WSC_CHECK_EQ(std::uint32_t { 1 }, structural.redownload_count);
}

WSC_TEST("delete_plan: 루트 끝 구분자와 대소문자가 달라도 루트 자신은 걸러진다")
{
    const wsc::scan_result scan { wsc::make_fake_scan(L"s:\\WS\\") };
    const wsc::classification classes { wsc::make_fake_classes() };
    const wsc::delete_plan plan { wsc::make_delete_plan(scan, classes, { 5, 1 }) };

    WSC_CHECK_EQ(std::size_t { 1 }, plan.items.size());
    if (!plan.items.empty())
        WSC_CHECK(plan.items[0].path == L"s:\\WS\\.vs");
}

WSC_TEST("delete_plan: 사용자 프로필 루트 모양과 드라이브 루트는 걸러 낸다")
{
    wsc::scan_result scan {};
    scan.root_path = L"C:\\Users";
    scan.nodes = {
        wsc::make_node(wsc::no_node, u8"Users", 100, wsc::node_flag::directory)
        , wsc::make_node(0, u8"someone", 100, wsc::node_flag::directory)
        , wsc::make_node(1, u8"build", 40, wsc::node_flag::directory)
    };

    wsc::classification classes {};
    classes.verdicts.push_back(wsc::make_verdict(1, u8"CM-06", wsc::confidence::needs_ai));
    classes.verdicts.push_back(wsc::make_verdict(2, u8"CM-01", wsc::confidence::certain));
    const wsc::delete_plan plan { wsc::make_delete_plan(scan, classes, { 0, 1 }) };

    WSC_CHECK_EQ(std::size_t { 1 }, plan.items.size());
    if (!plan.items.empty())
        WSC_CHECK(plan.items[0].path == L"C:\\Users\\someone\\build");

    wsc::scan_result drive {};
    drive.root_path = L"D:\\";
    drive.nodes = {
        wsc::make_node(wsc::no_node, u8"", 10, wsc::node_flag::directory)
        , wsc::make_node(0, u8"out", 10, wsc::node_flag::directory)
    };
    wsc::classification drive_classes {};
    drive_classes.verdicts.push_back(wsc::make_verdict(0, u8"CM-04", wsc::confidence::medium));
    drive_classes.verdicts.push_back(wsc::make_verdict(1, u8"VS-07", wsc::confidence::medium));
    const wsc::delete_plan drive_plan { wsc::make_delete_plan(drive, drive_classes, { 0, 1 }) };

    WSC_CHECK_EQ(std::size_t { 1 }, drive_plan.items.size());
    if (!drive_plan.items.empty())
        WSC_CHECK(drive_plan.items[0].path == L"D:\\out");
}

WSC_TEST("delete_plan: 빈 스캔과 빈 체크 목록은 빈 계획이다")
{
    const wsc::scan_result empty_scan {};
    const wsc::classification empty_classes {};
    WSC_CHECK(wsc::make_delete_plan(empty_scan, empty_classes, { 0 }).items.empty());

    const wsc::scan_result scan { wsc::make_fake_scan(L"S:\\ws") };
    const wsc::classification classes { wsc::make_fake_classes() };
    const wsc::delete_plan plan { wsc::make_delete_plan(scan, classes, {}) };
    WSC_CHECK(plan.items.empty());
    WSC_CHECK_EQ(std::uint64_t { 0 }, plan.total_bytes);
}

WSC_TEST("delete_progress: 총수와 완료 수를 센다")
{
    wsc::delete_progress progress {};
    progress.set_total(3);
    progress.complete_one();
    progress.complete_one();
    WSC_CHECK_EQ(std::uint32_t { 3 }, progress.total());
    WSC_CHECK_EQ(std::uint32_t { 2 }, progress.completed());

    progress.set_total(1);
    WSC_CHECK_EQ(std::uint32_t { 0 }, progress.completed());
    WSC_CHECK(!wsc::delete_outcome_name(wsc::delete_outcome::permanent_fallback).empty());
}

WSC_TEST("delete_plan: 분류 결과를 모두 체크해도 보호·예외 노드와 그 아래는 계획에 들지 않는다")
{
    using namespace wsc;
    using namespace wsc::classifier_test;

    tree_builder tree { L"C:\\ws\\proj" };
    const node_index x64 { tree.directory(0, u8"x64") };
    const node_index debug { tree.directory(x64, u8"Debug", node_flag::has_msbuild_marker) };
    const node_index objects { tree.directory(debug, u8"obj") };
    tree.file(objects, u8"a.obj", 5000);
    const node_index golden { tree.directory(debug, u8"golden") };
    const node_index golden_file { tree.file(golden, u8"expected.bin", 900) };
    const node_index nested { tree.directory(debug, u8"nested") };
    tree.file(nested, u8".git", 40);
    tree.file(nested, u8"lib.cpp", 300);
    const node_index exe { tree.file(debug, u8"app.exe", 800) };
    const node_index git { tree.directory(0, u8".git") };
    tree.file(git, u8"HEAD", 10);
    const scan_result scan { tree.build() };

    user_rule_set rules {};
    user_exclusion keep {};
    keep.id = u8"EX-1";
    keep.kind = user_match_kind::folder_name;
    keep.pattern = u8"golden";
    rules.exclusions.push_back(keep);
    classify_options options {};
    options.user_rules = rules;
    const classification classes { classify(scan, options, read_text_file {}) };
    check_invariants(scan, classes, rules);

    std::vector<std::size_t> everything(classes.verdicts.size());
    for (std::size_t position { 0 }; position < everything.size(); ++position)
        everything[position] = position;
    const delete_plan plan { make_delete_plan(scan, classes, everything) };

    WSC_CHECK_EQ(std::size_t { 2 }, plan.items.size());
    bool has_objects { false };
    bool has_exe { false };
    for (const delete_item& item : plan.items)
    {
        WSC_CHECK(!is_ancestor_or_self(scan, golden, item.node));
        WSC_CHECK(!is_ancestor_or_self(scan, item.node, golden_file));
        WSC_CHECK(!is_ancestor_or_self(scan, nested, item.node));
        WSC_CHECK(!is_ancestor_or_self(scan, git, item.node));
        WSC_CHECK(item.rule_id == u8"VS-07");
        has_objects = has_objects || item.node == objects;
        has_exe = has_exe || item.node == exe;
    }
    WSC_CHECK(has_objects && has_exe);
}

WSC_TEST("delete_plan: 판정이 보호 노드를 품거나 예외 아래를 가리켜도 그 단위는 넣지 않는다")
{
    using namespace wsc;
    using namespace wsc::classifier_test;

    tree_builder tree { L"C:\\ws\\proj" };
    const node_index out { tree.directory(0, u8"out") };
    const node_index objects { tree.directory(out, u8"obj") };
    tree.file(objects, u8"a.obj", 5000);
    const node_index keep { tree.directory(out, u8"keep") };
    const node_index keep_file { tree.file(keep, u8"important.txt", 500) };
    const node_index tools { tree.directory(0, u8"tools") };
    const node_index source { tree.directory(tools, u8"gen") };
    tree.file(source, u8"gen.cpp", 300);
    const node_index scratch { tree.directory(tools, u8"scratch") };
    tree.file(scratch, u8"x.bin", 700);
    const scan_result scan { tree.build() };

    // 분류기가 나누지 못한 판정(계약 위반)을 손으로 만든다: 예외를 품은 통째 후보, 예외 안 후보, 소스 루트를 품은 통째 후보.
    classification classes {};
    const auto candidate {
        [](const node_index node)
        {
            verdict value {};
            value.node = node;
            value.rule_id = u8"US-1";
            value.grade = confidence::high;
            value.unit = delete_unit_kind::whole;
            value.evidence.push_back(u8"test");
            return value;
        }
    };
    const auto guard {
        [](const node_index node, const std::u8string_view rule_id)
        {
            verdict value {};
            value.node = node;
            value.rule_id = std::u8string { rule_id };
            value.grade = confidence::protected_;
            value.unit = delete_unit_kind::none;
            value.evidence.push_back(u8"test");
            return value;
        }
    };
    classes.verdicts.push_back(candidate(out));                // 0
    classes.verdicts.push_back(candidate(keep_file));          // 1
    classes.verdicts.push_back(candidate(tools));              // 2
    classes.verdicts.push_back(candidate(scratch));            // 3
    classes.verdicts.push_back(guard(keep, u8"EX-1"));         // 4
    classes.verdicts.push_back(guard(source, u8"PR-07"));      // 5
    verdict split { candidate(out) };
    split.unit = delete_unit_kind::split;
    split.split_units = { objects, keep };
    classes.verdicts.push_back(split);                         // 6

    const delete_plan plan { make_delete_plan(scan, classes, { 0, 1, 2, 3, 6 }) };
    for (const delete_item& item : plan.items)
    {
        WSC_CHECK(!is_ancestor_or_self(scan, item.node, keep_file));
        WSC_CHECK(!is_ancestor_or_self(scan, item.node, source));
    }
    // 보호를 품지 않은 단위(소스 루트 옆의 폴더, 예외를 피한 분할 단위)는 그대로 들어간다.
    WSC_CHECK_EQ(std::size_t { 2 }, plan.items.size());
    bool has_scratch { false };
    bool has_objects { false };
    for (const delete_item& item : plan.items)
    {
        has_scratch = has_scratch || item.node == scratch;
        has_objects = has_objects || item.node == objects;
    }
    WSC_CHECK(has_scratch && has_objects);
}

WSC_TEST("delete_plan: 마커 없는 폴더 단위는 종류와 바로 아래 이름을 들고 가고, 새 이름을 찾는다")
{
    using namespace wsc;
    using namespace wsc::classifier_test;

    tree_builder tree { L"C:\\ws\\proj" };
    const node_index out { tree.directory(0, u8"gen_out") };
    tree.file(out, u8"a.bin", 500);
    tree.file(tree.directory(out, u8"Sub"), u8"b.bin", 300);
    const node_index pdb { tree.file(0, u8"app.pdb", 900) };
    const node_index build { tree.directory(0, u8"build") };
    const node_index vs2026 { tree.directory(build, u8"vs2026", cmake_tree_flags) };
    tree.file(vs2026, u8"CMakeCache.txt", 50);
    const scan_result scan { tree.build() };

    classification classes {};
    verdict folder {};
    folder.node = out;
    folder.rule_id = u8"US-1";
    folder.grade = confidence::high;
    folder.evidence.push_back(u8"test");
    classes.verdicts.push_back(folder);
    verdict file { folder };
    file.node = pdb;
    classes.verdicts.push_back(file);
    verdict tree_verdict { folder };
    tree_verdict.node = vs2026;
    tree_verdict.rule_id = u8"CM-01";
    tree_verdict.expected_marker = u8"build\\vs2026\\CMakeCache.txt";
    classes.verdicts.push_back(tree_verdict);

    const delete_plan plan { make_delete_plan(scan, classes, { 0, 1, 2 }) };
    WSC_CHECK_EQ(std::size_t { 3 }, plan.items.size());
    for (const delete_item& item : plan.items)
    {
        if (item.node == out)
        {
            WSC_CHECK(item.expected_kind == delete_item_kind::directory);
            WSC_CHECK(item.verify_children);
            WSC_CHECK_EQ(std::size_t { 2 }, item.expected_children.size());
            // 이름이 사라지거나 대소문자만 다르면 괜찮고, 새 이름이 보이면 그 이름을 돌려준다.
            WSC_CHECK(!find_unexpected_child(item, { L"a.bin" }).has_value());
            WSC_CHECK(!find_unexpected_child(item, { L"SUB", L"A.BIN" }).has_value());
            WSC_CHECK(!find_unexpected_child(item, {}).has_value());
            const std::optional<std::wstring> added { find_unexpected_child(item, { L"a.bin", L"CMakeLists.txt", L"main.cpp" }) };
            WSC_CHECK(added.has_value() && *added == L"CMakeLists.txt");
        }
        else if (item.node == pdb)
        {
            WSC_CHECK(item.expected_kind == delete_item_kind::file);
            WSC_CHECK(!item.verify_children);
        }
        else
        {
            // 마커로 다시 확인하는 빌드 트리는 실행 중 빌드로 이름이 늘 수 있어 이름을 들고 가지 않는다.
            WSC_CHECK(item.node == vs2026);
            WSC_CHECK(item.expected_kind == delete_item_kind::directory);
            WSC_CHECK(!item.verify_children);
            WSC_CHECK(!find_unexpected_child(item, { L"new.obj" }).has_value());
        }
    }
}

WSC_TEST("delete_plan: 폴더 열기의 작업 영역 루트는 지우지 않고, 루트 자신의 .git은 다른 저장소로 세지 않는다")
{
    using namespace wsc;
    using namespace wsc::classifier_test;

    tree_builder tree { L"C:\\ws" };
    const node_index alpha { tree.directory(0, u8"alpha") };
    tree.file(tree.directory(alpha, u8".git"), u8"HEAD", 10);
    const node_index x64 { tree.directory(alpha, u8"x64") };
    const node_index debug { tree.directory(x64, u8"Debug", node_flag::has_msbuild_marker) };
    tree.file(debug, u8"app.exe", 800);
    const node_index sub { tree.directory(alpha, u8"sub") };
    tree.file(sub, u8".git", 40);
    const node_index cache { tree.directory(sub, u8"__pycache__") };
    tree.file(cache, u8"a.pyc", 300);
    const node_index cmake_only { tree.directory(0, u8"beta", node_flag::has_cmake_lists) };
    tree.file(cmake_only, u8"CMakeLists.txt", 100);
    tree.file(cmake_only, u8"notes.bin", 1000);
    const scan_result scan { tree.build() };

    classify_options options {};
    options.mode = open_mode::folder_of_workspaces;
    classification classes { classify(scan, options, read_text_file {}) };
    check_invariants(scan, classes);
    WSC_CHECK_EQ(std::size_t { 2 }, classes.workspaces.size());

    std::vector<std::size_t> everything(classes.verdicts.size());
    for (std::size_t position { 0 }; position < everything.size(); ++position)
        everything[position] = position;
    const delete_plan plan { make_delete_plan(scan, classes, everything) };
    WSC_CHECK_EQ(std::size_t { 2 }, plan.items.size());
    WSC_CHECK_EQ(std::uint32_t { 1 }, plan.foreign_repository_count);

    // 작업 영역 루트(.git이 없어 경계 검사로는 걸리지 않는 CMake 폴더)를 가리키는 판정이 끼어도 계획에 넣지 않는다.
    verdict forged {};
    forged.node = cmake_only;
    forged.rule_id = u8"US-1";
    forged.grade = confidence::high;
    forged.unit = delete_unit_kind::whole;
    forged.evidence.push_back(u8"test");
    classes.verdicts.push_back(forged);
    verdict ancestor { forged };
    ancestor.node = 0;
    classes.verdicts.push_back(ancestor);
    const delete_plan guarded { make_delete_plan(scan, classes, { classes.verdicts.size() - 2, classes.verdicts.size() - 1 }) };
    WSC_CHECK(guarded.items.empty());
}

WSC_TEST("delete_plan: 바로 아래 이름 대조는 산출물 조건과 짐작 판정(CM-06·CM-07)에만 한다")
{
    using namespace wsc;
    using namespace wsc::classifier_test;

    // 이름 규칙(.vs·x64\Debug·__pycache__)은 도구가 늘 새 파일을 쓰는 자리라 대조하면 거의 늘 건너뛰었다(실측).
    WSC_CHECK(needs_child_check(u8"US-1"));
    WSC_CHECK(needs_child_check(u8"US-12"));
    WSC_CHECK(needs_child_check(u8"CM-06"));
    WSC_CHECK(needs_child_check(u8"CM-07"));
    WSC_CHECK(!needs_child_check(u8"VS-03"));
    WSC_CHECK(!needs_child_check(u8"VS-07"));
    WSC_CHECK(!needs_child_check(u8"VS-08"));
    WSC_CHECK(!needs_child_check(u8"OT-09"));
    WSC_CHECK(!needs_child_check(u8"CM-01"));
    WSC_CHECK(!needs_child_check(u8""));

    tree_builder tree { L"C:\\ws\\proj" };
    const node_index vs { tree.directory(0, u8".vs") };
    tree.file(vs, u8"Browse.VC.db", 900);
    const node_index debug { tree.directory(tree.directory(0, u8"x64"), u8"Debug", node_flag::has_msbuild_marker) };
    tree.file(debug, u8"app.exe", 800);
    const node_index build { tree.directory(0, u8"build") };
    const node_index other { tree.directory(build, u8"other") };
    tree.file(other, u8"data.bin", 300);
    const scan_result scan { tree.build() };
    const classification classes { classify(scan, {}, read_text_file {}) };
    std::vector<std::size_t> all {};
    for (std::size_t index { 0 }; index < classes.verdicts.size(); ++index)
        all.push_back(index);
    const delete_plan plan { make_delete_plan(scan, classes, all) };
    std::size_t seen { 0 };
    for (const delete_item& item : plan.items)
    {
        // 종류 검사는 모든 항목에 그대로다.
        WSC_CHECK(item.expected_kind == delete_item_kind::directory);
        if (item.node == vs || item.node == debug)
        {
            ++seen;
            WSC_CHECK(!item.verify_children);
            WSC_CHECK(!find_unexpected_child(item, { L"new.txt" }).has_value());
        }
        else if (item.node == other)
        {
            ++seen;
            WSC_CHECK(item.rule_id == u8"CM-06");
            WSC_CHECK(item.verify_children);
            WSC_CHECK(find_unexpected_child(item, { L"data.bin", L"new.txt" }) == std::optional<std::wstring> { L"new.txt" });
        }
    }
    WSC_CHECK_EQ(std::size_t { 3 }, seen);
}

WSC_TEST("delete_plan: 건너뛴 까닭의 이름은 왕복하고, 다시 스캔으로 풀리는 까닭만 참이다")
{
    using namespace wsc;
    constexpr delete_skip_reason all[] {
        delete_skip_reason::missing
        , delete_skip_reason::reparse_point
        , delete_skip_reason::outside_workspace
        , delete_skip_reason::marker_missing
        , delete_skip_reason::git_appeared
        , delete_skip_reason::kind_changed
        , delete_skip_reason::new_child
        , delete_skip_reason::other
    };
    for (const delete_skip_reason value : all)
    {
        WSC_CHECK(delete_skip_reason_key(value).empty() == false);
        WSC_CHECK(parse_delete_skip_reason(delete_skip_reason_key(value)) == value);
    }
    WSC_CHECK(delete_skip_reason_key(delete_skip_reason::none).empty());
    WSC_CHECK(parse_delete_skip_reason("") == delete_skip_reason::none);
    // 새 판이 더한 이름을 옛 판이 읽으면 "그 밖"이다.
    WSC_CHECK(parse_delete_skip_reason("future_reason") == delete_skip_reason::other);
    WSC_CHECK(delete_skip_reason_key(delete_skip_reason::new_child) == "new_child");

    WSC_CHECK(rescan_resolves(delete_skip_reason::missing));
    WSC_CHECK(rescan_resolves(delete_skip_reason::reparse_point));
    WSC_CHECK(rescan_resolves(delete_skip_reason::marker_missing));
    WSC_CHECK(rescan_resolves(delete_skip_reason::git_appeared));
    WSC_CHECK(rescan_resolves(delete_skip_reason::kind_changed));
    WSC_CHECK(rescan_resolves(delete_skip_reason::new_child));
    WSC_CHECK(!rescan_resolves(delete_skip_reason::outside_workspace));
    WSC_CHECK(!rescan_resolves(delete_skip_reason::other));
    WSC_CHECK(!rescan_resolves(delete_skip_reason::none));
}
