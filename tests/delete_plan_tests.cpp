#include "classifier_test_tree.h"
#include "test_support.h"

#include "domain/classifier.h"
#include "domain/delete_plan.h"
#include "domain/user_rules.h"
#include "infrastructure/win32/recycle_bin.h"
#include "infrastructure/win32/settings_store.h"
#include "infrastructure/win32/workspace_scanner.h"

#include <windows.h>
#include <sherrors.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <stop_token>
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

        // 마커를 대조할 트리만 자식 구간을 채운다.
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
            result.child_indices = { cache_node, obj_node, lib_node };
            result.nodes[tree_node].child_count = 3;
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
            foreign.foreign_repository = true;
            foreign.default_checked = false;
            classes.verdicts.push_back(foreign);                                                     // 4

            classes.verdicts.push_back(make_verdict(root_node, u8"CM-04", confidence::medium));      // 5
            classes.verdicts.push_back(make_verdict(git_node, u8"PR-01", confidence::medium));       // 6
            classes.verdicts.push_back(make_verdict(link_node, u8"PR-05", confidence::medium));      // 7
            classes.verdicts.push_back(make_verdict(sub_node, u8"PR-02", confidence::medium));       // 8

            verdict none { make_verdict(debug_node, u8"VS-07", confidence::high) };
            none.unit = delete_unit_kind::none;
            classes.verdicts.push_back(none);                                                        // 9

            classes.verdicts.push_back(make_verdict(x64_node, u8"PR-06", confidence::protected_));    // 10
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

    classes.verdicts[0].expected_marker = u8"build\\vs2026\\..\\other\\CMakeCache.txt";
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

    // 판정에 표시가 없어도 조상에 .git 경계가 있으면 다른 저장소 소속으로 센다.
    classes.verdicts[4].foreign_repository = false;
    classes.verdicts[1].cost = wsc::regen_cost::r2_redownload;
    const wsc::delete_plan structural { wsc::make_delete_plan(scan, classes, { 1, 4 }) };
    WSC_CHECK_EQ(std::uint32_t { 1 }, structural.foreign_repository_count);
    WSC_CHECK_EQ(std::uint32_t { 1 }, structural.redownload_count);
}

WSC_TEST("delete_plan: 작업 영역 밖을 소스로 쓰는 빌드 트리는 근거 문구 없이도 다른 저장소 소속으로 센다")
{
    using namespace wsc;
    using namespace wsc::classifier_test;

    tree_builder tree { L"C:\\ws" };
    const node_index build { tree.directory(0, u8"build", cmake_tree_flags) };
    tree.file(build, u8"CMakeCache.txt");
    const scan_result scan { tree.build() };
    fake_files files {};
    files.add(L"C:\\ws\\build\\CMakeCache.txt", make_cache("D:/other", "C:/ws/build"));
    files.add(L"D:\\other\\CMakeLists.txt", "project(external)");
    classification classes { classify(scan, {}, files.reader()) };
    WSC_CHECK(classes.verdicts.size() == 1);
    if (classes.verdicts.empty())
        return;
    classes.verdicts.front().evidence.clear();
    WSC_CHECK_EQ(std::uint32_t { 1 }, make_delete_plan(scan, classes, { 0 }).foreign_repository_count);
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

WSC_TEST("delete_plan: 같은 노드의 보호 판정과 판정 바깥을 가리키는 잘못된 분할 단위를 막는다")
{
    using namespace wsc;
    scan_result scan { make_fake_scan(L"S:\\ws") };
    classification classes { make_fake_classes() };
    classes.verdicts.push_back(make_verdict(vs_node, u8"PR-07", confidence::protected_));
    WSC_CHECK(make_delete_plan(scan, classes, { 1 }).items.empty());

    classes.verdicts[3].split_units = { debug_node, tree_node, obj_node, obj_node };
    const delete_plan plan { make_delete_plan(scan, classes, { 3 }) };
    WSC_CHECK_EQ(std::size_t { 1 }, plan.items.size());
    if (!plan.items.empty())
        WSC_CHECK(plan.items.front().node == obj_node);

    scan.nodes[obj_node].flags |= node_flag::access_denied;
    WSC_CHECK(make_delete_plan(scan, classes, { 3 }).items.empty());
    scan.cancelled = true;
    WSC_CHECK(make_delete_plan(scan, classes, { 2 }).items.empty());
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

WSC_TEST("delete_plan: 많은 분할 단위에서 같은 이름과 조상만 거르고 비슷한 접두와 입력 순서는 지킨다")
{
    using namespace wsc;
    classifier_test::tree_builder tree { L"S:\\ws" };
    const node_index out { tree.directory(0, u8"out") };
    const node_index obj { tree.directory(out, u8"obj") };
    const node_index first { tree.file(obj, u8"a.obj", 10) };
    const node_index other { tree.file(out, u8"obj2", 100) };
    verdict split { make_verdict(out, u8"US-1", confidence::high) };
    split.unit = delete_unit_kind::split;
    split.split_units = { first, other, obj, other };
    for (int index { 0 }; index < 2048; ++index)
    {
        const std::string suffix { std::to_string(index) };
        split.split_units.push_back(tree.file(out, u8"x" + std::u8string { suffix.begin(), suffix.end() }, 1));
    }
    classification classes {};
    classes.verdicts.push_back(split);
    const delete_plan plan { make_delete_plan(tree.build(), classes, { 0 }) };
    WSC_CHECK_EQ(std::size_t { 2050 }, plan.items.size());
    WSC_CHECK_EQ(std::uint64_t { 2158 }, plan.total_bytes);
    if (plan.items.size() >= 2)
    {
        WSC_CHECK(plan.items[0].node == other);
        WSC_CHECK(plan.items[1].node == obj);
    }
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
        , delete_skip_reason::file_changed
        , delete_skip_reason::workspace_changed
        , delete_skip_reason::protection_unverified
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
    WSC_CHECK(rescan_resolves(delete_skip_reason::file_changed));
    WSC_CHECK(rescan_resolves(delete_skip_reason::workspace_changed));
    WSC_CHECK(!rescan_resolves(delete_skip_reason::protection_unverified));
    WSC_CHECK(!rescan_resolves(delete_skip_reason::other));
    WSC_CHECK(!rescan_resolves(delete_skip_reason::none));
}

WSC_TEST("recycle: 셸에 보내지 않고 깊은 곳의 새 항목·Git·링크와 같은 이름의 변경을 검사한다")
{
    using namespace wsc;
    namespace fs = std::filesystem;

    // 새 임시 폴더에서만 쓰고, 만든 이름만 하나씩 거둔다. 이 테스트는 recycle_items를 호출하지 않는다.
    const fs::path root { fs::temp_directory_path() / (L"wsc-check-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64())) };
    const bool created { fs::create_directory(root) };
    WSC_CHECK(created);
    if (!created)
        return;

    const fs::path build { root / L"build" };
    const fs::path marker { build / L"CMakeCache.txt" };
    const fs::path sub { build / L"obj" };
    const fs::path nested { sub / L"nested" };
    const fs::path object { nested / L"main.obj" };
    const fs::path added { nested / L"새 파일.cpp" };
    const fs::path git { nested / L".git" };
    const fs::path link { nested / L"link" };
    fs::create_directories(nested);
    std::ofstream { marker } << "marker";
    std::ofstream { object } << "object";

    scan_progress progress {};
    scan_result scan { scan_workspace({ .root_path = root.wstring() }, progress, {}) };
    const node_index tree { find_node_by_relative_path(scan, u8"build") };
    const node_index obj { find_node_by_relative_path(scan, u8"build\\obj") };
    const node_index leaf { find_node_by_relative_path(scan, u8"build\\obj\\nested\\main.obj") };
    verdict value { make_verdict(tree, u8"CM-01", confidence::certain) };
    value.expected_marker = u8"build\\CMakeCache.txt";
    classification classes {};
    classes.verdicts.push_back(value);
    const delete_plan whole { make_delete_plan(scan, classes, { 0 }) };
    classes.verdicts[0].unit = delete_unit_kind::split;
    classes.verdicts[0].split_units = { obj };
    const delete_plan split { make_delete_plan(scan, classes, { 0 }) };
    classes.verdicts = { make_verdict(leaf, u8"US-1", confidence::high) };
    const delete_plan file { make_delete_plan(scan, classes, { 0 }) };

    WSC_CHECK(whole.items.size() == 1 && split.items.size() == 1 && file.items.size() == 1);
    if (whole.items.size() == 1 && split.items.size() == 1 && file.items.size() == 1)
    {
        const auto check = [&](const delete_plan& plan, const delete_skip_reason reason, const std::wstring_view detail = {})
        {
            delete_report_item report {};
            report.item = plan.items.front();
            const bool passed { revalidate_delete_item(report, scan, {}) };
            WSC_CHECK(passed == (reason == delete_skip_reason::none));
            WSC_CHECK(report.skip_reason == reason);
            if (!passed)
                WSC_CHECK(report.outcome == delete_outcome::skipped_revalidation);
            if (!detail.empty())
                WSC_CHECK(report.skip_detail == detail);
        };

        check(whole, delete_skip_reason::none);
        check(split, delete_skip_reason::none);
        check(file, delete_skip_reason::none);
        WSC_CHECK(scan.root_identity.has_value());
        if (scan.root_identity)
        {
            scan.root_identity->file.front() ^= 1;
            check(whole, delete_skip_reason::workspace_changed);
            scan.root_identity->file.front() ^= 1;
            ++scan.root_identity->volume;
            check(file, delete_skip_reason::workspace_changed);
            --scan.root_identity->volume;
        }

        std::stop_source source {};
        source.request_stop();
        delete_report_item cancelled {};
        cancelled.item = whole.items.front();
        WSC_CHECK(!revalidate_delete_item(cancelled, scan, source.get_token()));
        WSC_CHECK(cancelled.outcome == delete_outcome::cancelled);

        std::ofstream { added } << "manual source";
        check(whole, delete_skip_reason::new_child, L"obj\\nested\\새 파일.cpp");
        check(split, delete_skip_reason::new_child, L"nested\\새 파일.cpp");
        fs::remove(added);
        std::ofstream { git } << "gitdir";
        check(whole, delete_skip_reason::git_appeared, L"obj\\nested\\.git");
        fs::remove(git);
        std::ofstream { build / L".git" } << "gitdir";
        check(split, delete_skip_reason::git_appeared);
        check(file, delete_skip_reason::git_appeared);
        // 스캔 때 이미 알던 중첩 저장소의 산출물은 경계 아래에서 따로 정리할 수 있다.
        scan.nodes[tree].flags |= node_flag::has_git_marker;
        check(split, delete_skip_reason::none);
        check(file, delete_skip_reason::none);
        scan.nodes[tree].flags &= ~node_flag::has_git_marker;
        fs::remove(build / L".git");

        // split의 형제 표지가 상위 폴더를 새로 보호한다. 범위가 그 폴더 자신이거나 다른 곳이면 적용하지 않는다.
        const fs::path keep { build / L".keep" };
        std::ofstream { keep } << "manual";
        user_rule_set rules {};
        user_exclusion marker_rule {};
        marker_rule.kind = user_match_kind::contains_file;
        marker_rule.pattern = u8".keep";
        rules.exclusions.push_back(marker_rule);
        const auto allowed = [&](const fs::path& expected = {})
        {
            delete_report_item report {};
            report.item = split.items.front();
            const bool passed { revalidate_delete_item(report, scan, {}, rules) };
            if (!passed)
                WSC_CHECK(report.skip_reason == delete_skip_reason::new_child && report.skip_detail == (expected.empty() ? keep : expected).wstring());
            return passed;
        };
        WSC_CHECK(!allowed());
        rules.exclusions.front().enabled = false;
        WSC_CHECK(allowed());
        rules.exclusions.front().enabled = true;
        rules.exclusions.front().workspace = (root / L"other").u8string();
        WSC_CHECK(allowed());
        rules.exclusions.front().workspace = build.u8string();
        WSC_CHECK(allowed());
        rules.exclusions.front().workspace = root.u8string();
        rules.exclusions.front().pattern = u8".k?e*";
        WSC_CHECK(!allowed());
        fs::remove(keep);
        WSC_CHECK(allowed());

        // '?'는 UTF-16 두 단위를 쓰는 글자도 하나로 센다. 파일뿐 아니라 새로 생긴 폴더 역시 예외 표지다.
        const fs::path unicode_marker { build / L".K\U0001F4C1Ep" };
        fs::create_directory(unicode_marker);
        WSC_CHECK(!allowed(unicode_marker));
        rules.exclusions.front().pattern = u8".k\U0001F4C1ep";
        WSC_CHECK(!allowed(unicode_marker));
        rules.exclusions.front().pattern = u8"*.";
        WSC_CHECK(allowed());
        rules.exclusions.front().pattern = u8"*.*";
        fs::remove(unicode_marker);
        WSC_CHECK(!allowed(marker));
        const fs::path top_marker { root / L".KEEP" };
        rules.exclusions.front().pattern = u8".keep";
        std::ofstream { top_marker } << "keep";
        WSC_CHECK(allowed());
        rules.exclusions.front().workspace.clear();
        WSC_CHECK(!allowed(top_marker));
        fs::remove(top_marker);
        WSC_CHECK(allowed());

        // 대응하는 짝이 없는 UTF-16을 실제 U+FFFD 글자로 바꾸면 엉뚱한 이름이 정리 대상이 된다.
        // 이런 이름을 허용하는 파일 시스템에서만 검증한다.
        const std::wstring malformed { nested.wstring() + L"\\broken-" + static_cast<wchar_t>(0xD800) };
        const HANDLE bad { CreateFileW(malformed.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr) };
        if (bad != INVALID_HANDLE_VALUE)
        {
            CloseHandle(bad);
            check(whole, delete_skip_reason::other);
            scan_progress another {};
            const scan_result invalid { scan_workspace({ .root_path = root.wstring() }, another, {}) };
            const node_index folder { find_node_by_relative_path(invalid, u8"build\\obj\\nested") };
            WSC_CHECK(folder != no_node && invalid.nodes[folder].has(node_flag::access_denied));
            WSC_CHECK(find_node_by_relative_path(invalid, u8"build\\obj\\nested\\broken-\uFFFD") == no_node);
            WSC_CHECK(DeleteFileW(malformed.c_str()) != FALSE);
        }

        // 개발자 모드나 심볼릭 링크 만들기 권한이 있는 PC에서는 링크도 확인한다.
        if (CreateSymbolicLinkW(link.c_str(), root.c_str(), SYMBOLIC_LINK_FLAG_DIRECTORY | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE))
        {
            check(whole, delete_skip_reason::reparse_point);
            fs::remove(link);
        }

        --scan.nodes[leaf].newest_write_time;
        check(file, delete_skip_reason::file_changed);
        check(whole, delete_skip_reason::file_changed, L"obj\\nested\\main.obj");
        ++scan.nodes[leaf].newest_write_time;
        ++scan.nodes[leaf].logical_bytes;
        check(whole, delete_skip_reason::file_changed);
        --scan.nodes[leaf].logical_bytes;
        fs::remove(object);
        check(whole, delete_skip_reason::none);
        check(file, delete_skip_reason::missing);
        fs::create_directory(object);
        check(whole, delete_skip_reason::kind_changed);
        check(file, delete_skip_reason::kind_changed);
        fs::remove(object);
        std::ofstream { marker } << "changed marker";
        check(split, delete_skip_reason::file_changed);
        fs::remove(marker);
        check(whole, delete_skip_reason::marker_missing);
        fs::create_directory(marker);
        check(split, delete_skip_reason::marker_missing);
    }

    for (const fs::path& path : { object, nested, sub, marker, build, root })
        fs::remove(path);
}

WSC_TEST("recycle: 분할 단위의 실패·건너뜀 때 마커를 남기고 셸의 취소를 다음 항목에도 적용한다")
{
    using namespace wsc;
    namespace fs = std::filesystem;

    // 실제 셸을 부르는 함수는 쓰지 않는다. 재검증을 지난 단위의 이동 결과만 아래 콜백에서 돌려준다.
    const fs::path root { fs::temp_directory_path() / (L"wsc-batch-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64())) };
    const bool created { fs::create_directory(root) };
    WSC_CHECK(created);
    if (!created)
        return;

    const fs::path build { root / L"build" };
    const fs::path marker { build / L"CMakeCache.txt" };
    const fs::path a { build / L"a.obj" };
    const fs::path b { build / L"b.obj" };
    const fs::path keep { build / L".keep" };
    const fs::path independent { root / L"d.obj" };
    fs::create_directory(build);
    for (const fs::path& path : { marker, a, b, independent })
        std::ofstream { path } << "test";

    scan_progress progress {};
    const scan_result scan { scan_workspace({ .root_path = root.wstring() }, progress, {}) };
    const node_index first { find_node_by_relative_path(scan, u8"build\\a.obj") };
    const node_index second { find_node_by_relative_path(scan, u8"build\\b.obj") };
    const node_index cache { find_node_by_relative_path(scan, u8"build\\CMakeCache.txt") };
    const node_index other { find_node_by_relative_path(scan, u8"d.obj") };
    verdict tree { make_verdict(find_node_by_relative_path(scan, u8"build"), u8"CM-01", confidence::certain) };
    tree.expected_marker = u8"build\\CMakeCache.txt";
    tree.unit = delete_unit_kind::split;
    tree.split_units = { cache, first, second };
    classification classes {};
    classes.verdicts = { tree, make_verdict(other, u8"US-1", confidence::high) };
    const delete_plan plan { make_delete_plan(scan, classes, { 0, 1 }) };
    WSC_CHECK_EQ(std::size_t { 4 }, plan.items.size());
    if (plan.items.size() == 4)
    {
        delete_progress completed {};
        std::vector<node_index> calls {};
        const auto run = [&](const HRESULT code, const bool add_marker = false)
        {
            calls.clear();
            user_rule_set rules {};
            rules.exclusions.push_back({ .id = u8"EX-1", .kind = user_match_kind::contains_file, .pattern = u8".kee?" });
            return process_delete_items(plan.items, scan, completed, {}, rules, [&](delete_report_item& report)
            {
                calls.push_back(report.item.node);
                if (report.item.node == first && add_marker)
                    std::ofstream { keep } << "new";
                if (report.item.node == first && FAILED(code))
                {
                    report.outcome = delete_outcome::failed;
                    report.hresult = code;
                }
                else
                    report.outcome = delete_outcome::recycled;
            });
        };

        const auto success { run(S_OK) };
        WSC_CHECK((calls == std::vector<node_index> { first, second, cache, other }));
        WSC_CHECK(success.size() == 4 && success[2].outcome == delete_outcome::recycled);
        WSC_CHECK_EQ(std::uint32_t { 4 }, completed.completed());

        const auto failed { run(E_ACCESSDENIED) };
        WSC_CHECK((calls == std::vector<node_index> { first, second, other }));
        WSC_CHECK(failed.size() == 4 && failed[2].outcome == delete_outcome::failed && !failed[2].message.empty());
        WSC_CHECK_EQ(std::uint32_t { 4 }, completed.completed());

        for (const HRESULT code : { HRESULT_FROM_WIN32(ERROR_CANCELLED), COPYENGINE_E_USER_CANCELLED })
        {
            const auto cancelled { run(code) };
            WSC_CHECK(calls.size() == 1 && calls.front() == first);
            for (const auto& report : cancelled)
                WSC_CHECK(report.outcome == delete_outcome::cancelled);
            WSC_CHECK_EQ(std::uint32_t { 0 }, completed.completed());
        }

        // 선행 권한 오류가 있어도 GetAnyOperationsAborted 플래그나 FinishOperations에만 온 중단을 따른다.
        const auto denied { shell_stop_reason(S_OK, E_ACCESSDENIED) };
        WSC_CHECK(denied == S_OK);
        for (const auto reason : {
            shell_stop_reason(denied, S_OK, true)
            , shell_stop_reason(denied, E_ABORT)
            , shell_stop_reason(denied, COPYENGINE_E_CANCELLED)
        })
        {
            const auto aborted { run(shell_stop_reason(reason, E_ACCESSDENIED)) };
            WSC_CHECK(calls.size() == 1 && calls.front() == first);
            WSC_CHECK(aborted.size() == 4 && aborted[0].outcome == delete_outcome::failed && aborted[3].outcome == delete_outcome::cancelled);
        }
        WSC_CHECK(shell_stop_reason(E_ABORT, COPYENGINE_E_USER_CANCELLED) == COPYENGINE_E_USER_CANCELLED);
        WSC_CHECK(shell_stop_reason(COPYENGINE_E_USER_CANCELLED, E_ABORT) == COPYENGINE_E_USER_CANCELLED);

        // 첫 셸 작업이 끝날 때 다른 창에서 예외를 추가한다. 다음 단위와 캐시, 다른 그룹까지 멈춘다.
        const fs::path settings { root / L"settings.json" };
        settings_session window {};
        WSC_CHECK(!window.load(settings.native()).found);
        WSC_CHECK(window.save(settings.native(), {}));
        calls.clear();
        const auto move_and_exclude = [&](delete_report_item& report)
        {
            calls.push_back(report.item.node);
            report.outcome = delete_outcome::recycled;
            settings_session other_window {};
            auto next { other_window.load(settings.native()).settings };
            next.user_rules.exclusions.push_back({ .id = u8"EX-1", .pattern = u8"build" });
            WSC_CHECK(other_window.save(settings.native(), next));
        };
        const auto guarded { process_delete_items(plan.items, scan, completed, {}, {}, move_and_exclude, window.make_protection_check(settings.native())) };
        WSC_CHECK(calls.size() == 1 && calls.front() == first);
        WSC_CHECK(guarded.size() == 4 && guarded.front().outcome == delete_outcome::recycled);
        for (std::size_t index { 1 }; index < guarded.size(); ++index)
        {
            WSC_CHECK(guarded[index].outcome == delete_outcome::skipped_revalidation);
            WSC_CHECK(guarded[index].skip_reason == delete_skip_reason::protection_unverified);
            WSC_CHECK(!guarded[index].message.empty());
        }
        WSC_CHECK_EQ(std::uint32_t { 4 }, completed.completed());
        fs::remove(settings);

        // 같은 실행에서 첫 항목 뒤에 나타난 와일드카드 예외도 다음 항목에서 잡아야 한다.
        const auto changed { run(S_OK, true) };
        WSC_CHECK((calls == std::vector<node_index> { first, other }));
        WSC_CHECK(changed.size() == 4 && changed[1].skip_reason == delete_skip_reason::new_child);
        fs::remove(keep);
        fs::remove(a);
        const auto missing { run(S_OK) };
        WSC_CHECK((calls == std::vector<node_index> { second, other }));
        WSC_CHECK(missing.size() == 4 && missing[0].skip_reason == delete_skip_reason::missing && missing[2].outcome == delete_outcome::failed);
    }

    for (const fs::path& path : { a, b, marker, independent, build, root })
        fs::remove(path);
}
