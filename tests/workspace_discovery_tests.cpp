#include "classifier_test_tree.h"
#include "test_support.h"

#include "domain/artifact_model.h"
#include "domain/classifier.h"
#include "domain/user_rules.h"

#include <cstddef>
#include <string>

namespace wsc {
    namespace {
        using namespace classifier_test;

        // tests/fixtures/make_multi_fixture.ps1이 만드는 폴더와 같은 모양이다.
        //  - alpha: .git + CMakeLists.txt, build\vs2026(소스 루트 = alpha), install\(설치 위치), .vs, 중첩 저장소 third_party\nested와 그 빌드 트리
        //  - beta: .git만, tools\__pycache__
        //  - gamma: .git + gamma.sln, x64\Debug(MSBuild 마커)
        //  - loose: 작업 영역 표식 없음. __pycache__와 x64\Debug가 있지만 작업 영역 밖이다
        struct multi_tree
        {
            scan_result result {};
            fake_files files {};
            node_index alpha { no_node };
            node_index alpha_git { no_node };
            node_index alpha_tree { no_node };
            node_index alpha_install { no_node };
            node_index alpha_vs { no_node };
            node_index alpha_tools { no_node };
            node_index nested { no_node };
            node_index nested_tree { no_node };
            node_index beta { no_node };
            node_index beta_cache { no_node };
            node_index gamma { no_node };
            node_index gamma_debug { no_node };
            node_index loose { no_node };
            node_index loose_cache { no_node };
            node_index loose_debug { no_node };
        };

        [[nodiscard]] multi_tree make_multi_tree()
        {
            multi_tree output {};
            tree_builder tree { L"C:\\ws" };

            output.alpha = tree.directory(0, u8"alpha", node_flag::has_cmake_lists);
            output.alpha_git = tree.directory(output.alpha, u8".git");
            tree.file(output.alpha_git, u8"HEAD", 10);
            tree.file(output.alpha, u8"CMakeLists.txt", 100);
            tree.file(tree.directory(output.alpha, u8"src", node_flag::has_handwritten_file), u8"main.cpp", 100);
            const node_index alpha_build { tree.directory(output.alpha, u8"build") };
            output.alpha_tree = tree.directory(alpha_build, u8"vs2026", cmake_tree_flags);
            tree.file(output.alpha_tree, u8"CMakeCache.txt", 50);
            tree.file(output.alpha_tree, u8"main.obj", 30000);
            output.alpha_install = tree.directory(output.alpha, u8"install");
            tree.file(tree.directory(output.alpha_install, u8"bin"), u8"alpha.exe", 9000);
            output.alpha_vs = tree.directory(output.alpha, u8".vs");
            tree.file(output.alpha_vs, u8"Browse.VC.db", 2000);
            output.alpha_tools = tree.directory(output.alpha, u8"tools");
            tree.file(output.alpha_tools, u8"gen.exe", 500);
            const node_index third_party { tree.directory(output.alpha, u8"third_party") };
            output.nested = tree.directory(third_party, u8"nested", node_flag::has_cmake_lists);
            tree.file(output.nested, u8".git", 40);
            tree.file(output.nested, u8"CMakeLists.txt", 100);
            output.nested_tree = tree.directory(output.nested, u8"build", cmake_tree_flags);
            tree.file(output.nested_tree, u8"CMakeCache.txt", 50);
            tree.file(output.nested_tree, u8"nested.lib", 7000);

            output.beta = tree.directory(0, u8"beta");
            tree.file(tree.directory(output.beta, u8".git"), u8"HEAD", 10);
            const node_index tools { tree.directory(output.beta, u8"tools", node_flag::has_handwritten_file) };
            tree.file(tools, u8"run.py", 100);
            output.beta_cache = tree.directory(tools, u8"__pycache__");
            tree.file(output.beta_cache, u8"run.pyc", 600);

            output.gamma = tree.directory(0, u8"gamma", node_flag::has_handwritten_file);
            tree.file(tree.directory(output.gamma, u8".git"), u8"HEAD", 10);
            tree.file(output.gamma, u8"gamma.sln", 100);
            tree.file(output.gamma, u8"main.cpp", 100);
            const node_index gamma_x64 { tree.directory(output.gamma, u8"x64") };
            output.gamma_debug = tree.directory(gamma_x64, u8"Debug", node_flag::has_msbuild_marker);
            tree.file(output.gamma_debug, u8"main.obj", 20000);

            output.loose = tree.directory(0, u8"loose");
            tree.file(output.loose, u8"notes.txt", 100);
            output.loose_cache = tree.directory(output.loose, u8"__pycache__");
            tree.file(output.loose_cache, u8"notes.pyc", 300);
            const node_index loose_x64 { tree.directory(output.loose, u8"x64") };
            output.loose_debug = tree.directory(loose_x64, u8"Debug", node_flag::has_msbuild_marker);
            tree.file(output.loose_debug, u8"loose.obj", 5000);

            output.result = tree.build();
            output.files.add(L"C:\\ws\\alpha\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/alpha", "C:/ws/alpha/build/vs2026", "C:/ws/alpha/install"));
            output.files.add(L"C:\\ws\\alpha\\third_party\\nested\\build\\CMakeCache.txt", make_cache("C:/ws/alpha/third_party/nested", "C:/ws/alpha/third_party/nested/build", "C:/ws/alpha/third_party/nested/install"));
            return output;
        }

        [[nodiscard]] classify_options folder_options()
        {
            classify_options options {};
            options.mode = open_mode::folder_of_workspaces;
            return options;
        }

        WSC_TEST("workspaces: default open mode is a single workspace")
        {
            const classify_options options {};
            WSC_CHECK(options.mode == open_mode::workspace);
            WSC_CHECK(options.user_rules.empty());

            const multi_tree tree { make_multi_tree() };
            const classification output { classify(tree.result, options, tree.files.reader()) };
            check_invariants(tree.result, output);
            WSC_CHECK(output.mode == open_mode::workspace);
            WSC_CHECK(output.workspaces.empty());
            // 한 작업 영역으로 열면 각 저장소는 경계이고 그 안의 빌드 트리는 다른 저장소 소속이다(v0.1 동작).
            WSC_CHECK(find_verdict(output, tree.alpha) != nullptr && find_verdict(output, tree.alpha)->rule_id == u8"PR-02");
            const verdict* const alpha_tree { find_verdict(output, tree.alpha_tree) };
            WSC_CHECK(alpha_tree != nullptr && alpha_tree->grade == confidence::high && !alpha_tree->default_checked);
            const verdict* const loose_cache { find_verdict(output, tree.loose_cache) };
            WSC_CHECK(loose_cache != nullptr && loose_cache->default_checked);
        }

        WSC_TEST("workspaces: 폴더 아래 작업 영역을 찾고 크기 순으로 종류·.git을 채운다")
        {
            const multi_tree tree { make_multi_tree() };
            const classification output { classify(tree.result, folder_options(), tree.files.reader()) };
            check_invariants(tree.result, output);

            WSC_CHECK(output.mode == open_mode::folder_of_workspaces);
            WSC_CHECK_EQ(std::size_t { 3 }, output.workspaces.size());
            if (output.workspaces.size() == 3)
            {
                WSC_CHECK(output.workspaces[0].node == tree.alpha);
                WSC_CHECK(output.workspaces[0].kind == workspace_kind::cmake);
                WSC_CHECK(output.workspaces[0].has_git);
                WSC_CHECK(output.workspaces[1].node == tree.gamma);
                WSC_CHECK(output.workspaces[1].kind == workspace_kind::visual_studio);
                WSC_CHECK(output.workspaces[1].has_git);
                WSC_CHECK(output.workspaces[2].node == tree.beta);
                WSC_CHECK(output.workspaces[2].kind == workspace_kind::repository);
            }
            WSC_CHECK(output.root_is_cmake_project);
            WSC_CHECK(!output.in_source_build);
            // 작업 영역 루트에는 판정이 없다. 루트 자신의 .git은 경계가 아니다.
            WSC_CHECK(find_verdict(output, tree.alpha) == nullptr);
            WSC_CHECK(find_verdict(output, tree.beta) == nullptr);
            WSC_CHECK(find_verdict(output, tree.gamma) == nullptr);
            WSC_CHECK(find_verdict(output, tree.alpha_git) != nullptr && find_verdict(output, tree.alpha_git)->rule_id == u8"PR-01");
        }

        WSC_TEST("workspaces: 각 작업 영역을 그것만 연 것처럼 판정한다(PR-07, 중첩 저장소, 설치 위치)")
        {
            const multi_tree tree { make_multi_tree() };
            const classification output { classify(tree.result, folder_options(), tree.files.reader()) };
            check_invariants(tree.result, output);

            const verdict* const alpha_tree { find_verdict(output, tree.alpha_tree) };
            WSC_CHECK(alpha_tree != nullptr);
            if (alpha_tree != nullptr)
            {
                WSC_CHECK(alpha_tree->rule_id == u8"CM-01");
                WSC_CHECK(alpha_tree->grade == confidence::certain);
                WSC_CHECK(alpha_tree->default_checked);
                WSC_CHECK(alpha_tree->expected_marker == u8"alpha\\build\\vs2026\\CMakeCache.txt");
                WSC_CHECK(!has_evidence(*alpha_tree, u8"다른 저장소 소속"));
            }
            const verdict* const nested_verdict { find_verdict(output, tree.nested) };
            WSC_CHECK(nested_verdict != nullptr && nested_verdict->rule_id == u8"PR-02");
            const verdict* const nested_tree { find_verdict(output, tree.nested_tree) };
            WSC_CHECK(nested_tree != nullptr);
            if (nested_tree != nullptr)
            {
                WSC_CHECK(nested_tree->grade == confidence::high);
                WSC_CHECK(!nested_tree->default_checked);
                WSC_CHECK(has_evidence(*nested_tree, u8"다른 저장소 소속(nested)"));
            }
            const verdict* const install { find_verdict(output, tree.alpha_install) };
            WSC_CHECK(install != nullptr);
            if (install != nullptr)
            {
                WSC_CHECK(install->rule_id == u8"CM-07");
                WSC_CHECK(install->grade == confidence::medium);
                WSC_CHECK(!install->default_checked);
            }
            const verdict* const vs { find_verdict(output, tree.alpha_vs) };
            WSC_CHECK(vs != nullptr && vs->rule_id == u8"VS-03" && vs->default_checked);
            const verdict* const beta_cache { find_verdict(output, tree.beta_cache) };
            WSC_CHECK(beta_cache != nullptr && beta_cache->rule_id == u8"OT-09" && beta_cache->default_checked);
            const verdict* const gamma_debug { find_verdict(output, tree.gamma_debug) };
            WSC_CHECK(gamma_debug != nullptr && gamma_debug->rule_id == u8"VS-07" && gamma_debug->default_checked);
        }

        WSC_TEST("workspaces: 작업 영역 밖 노드에는 후보를 내지 않는다")
        {
            const multi_tree tree { make_multi_tree() };
            const classification output { classify(tree.result, folder_options(), tree.files.reader()) };
            check_invariants(tree.result, output);
            WSC_CHECK(find_verdict(output, tree.loose) == nullptr);
            WSC_CHECK(find_verdict(output, tree.loose_cache) == nullptr);
            WSC_CHECK(find_verdict(output, tree.loose_debug) == nullptr);
            WSC_CHECK(output.node_classes[tree.loose_cache] == display_class::other);
            WSC_CHECK(output.node_classes[tree.loose_debug] == display_class::other);

            // 사용자 조건도 작업 영역 밖에는 걸지 않는다. 예외는 어디서나 건다.
            user_rule_set rules {};
            user_artifact_rule notes {};
            notes.id = u8"US-1";
            notes.kind = user_match_kind::folder_name;
            notes.pattern = u8"x64";
            notes.default_checked = true;
            rules.rules.push_back(notes);
            user_exclusion keep {};
            keep.id = u8"EX-1";
            keep.kind = user_match_kind::folder_name;
            keep.pattern = u8"__pycache__";
            rules.exclusions.push_back(keep);
            classify_options options { folder_options() };
            options.user_rules = rules;
            const classification ruled { classify(tree.result, options, tree.files.reader()) };
            check_invariants(tree.result, ruled, rules);
            WSC_CHECK(find_verdict(ruled, tree.result.nodes[tree.loose_debug].parent) == nullptr);
            const verdict* const loose_keep { find_verdict(ruled, tree.loose_cache) };
            WSC_CHECK(loose_keep != nullptr && loose_keep->rule_id == u8"EX-1");
            const verdict* const beta_keep { find_verdict(ruled, tree.beta_cache) };
            WSC_CHECK(beta_keep != nullptr && beta_keep->rule_id == u8"EX-1");
            // gamma의 x64는 작업 영역 안이라 조건이 맞는다. 안의 Debug는 그 후보가 품는다.
            const node_index gamma_x64 { tree.result.nodes[tree.gamma_debug].parent };
            const verdict* const gamma_x64_verdict { find_verdict(ruled, gamma_x64) };
            WSC_CHECK(gamma_x64_verdict != nullptr && gamma_x64_verdict->rule_id == u8"US-1");
        }

        WSC_TEST("workspaces: 이웃 작업 영역의 소스를 가리킨 트리는 작업 영역 밖 소스로 본다")
        {
            tree_builder tree { L"C:\\ws" };
            const node_index app { tree.directory(0, u8"app", node_flag::has_cmake_lists) };
            tree.file(app, u8"CMakeLists.txt", 100);
            const node_index app_tree { tree.directory(app, u8"build-lib", cmake_tree_flags) };
            tree.file(app_tree, u8"CMakeCache.txt", 50);
            tree.file(app_tree, u8"lib.lib", 9000);
            const node_index lib { tree.directory(0, u8"lib", node_flag::has_cmake_lists) };
            tree.file(lib, u8"CMakeLists.txt", 100);
            const node_index lib_part { tree.directory(lib, u8"part", node_flag::has_cmake_lists) };
            tree.file(lib_part, u8"CMakeLists.txt", 100);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\app\\build-lib\\CMakeCache.txt", make_cache("C:/ws/lib/part", "C:/ws/app/build-lib"));
            files.add(L"C:\\ws\\lib\\part\\CMakeLists.txt", "add_library(part part.cpp)\n");
            const classification output { classify(result, folder_options(), files.reader()) };
            check_invariants(result, output);

            const verdict* const value { find_verdict(output, app_tree) };
            WSC_CHECK(value != nullptr);
            if (value != nullptr)
            {
                WSC_CHECK(value->grade == confidence::high);
                WSC_CHECK(!value->default_checked);
                WSC_CHECK(has_evidence(*value, u8"소스 루트가 작업 영역 밖입니다"));
            }
            WSC_CHECK(find_verdict(output, lib_part) == nullptr);

            // 한 작업 영역으로 열면 같은 소스는 작업 영역 안이라 PR-07로 지키고 트리는 C다.
            const classification single { classify(result, {}, files.reader()) };
            check_invariants(result, single);
            WSC_CHECK(find_verdict(single, lib_part) != nullptr && find_verdict(single, lib_part)->rule_id == u8"PR-07");
            WSC_CHECK(find_verdict(single, app_tree) != nullptr && find_verdict(single, app_tree)->grade == confidence::certain);
        }

        WSC_TEST("workspaces: 링크·클라우드·접근 불가 파일은 새 프로젝트 표지로 쓰지 않는다")
        {
            tree_builder tree { L"C:\\ws" };
            tree.set_flags(tree.file(0, u8"package.json"), node_flag::reparse_point);
            tree.set_flags(tree.file(0, u8"App.csproj"), node_flag::cloud_placeholder);
            tree.set_flags(tree.file(0, u8"go.mod"), node_flag::access_denied);
            const node_index loose { tree.directory(0, u8"loose") };
            tree.set_flags(tree.file(loose, u8"App.vbproj"), node_flag::reparse_point);
            tree.set_flags(tree.file(loose, u8"pyproject.toml"), node_flag::cloud_placeholder);
            const node_index project { tree.directory(loose, u8"rust") };
            tree.file(project, u8"Cargo.toml");
            const scan_result result { tree.build() };
            WSC_CHECK(effective_open_mode(result, open_mode::folder_of_workspaces) == open_mode::folder_of_workspaces);
            const classification output { classify(result, folder_options(), {}) };
            check_invariants(result, output);
            WSC_CHECK_EQ(std::size_t { 1 }, output.workspaces.size());
            if (!output.workspaces.empty())
            {
                WSC_CHECK(output.workspaces.front().node == project);
                WSC_CHECK(output.workspaces.front().kind == workspace_kind::project);
            }
        }

        WSC_TEST("workspaces: 찾은 작업 영역 안으로는 더 찾지 않고 재분석 지점으로 들어가지 않는다")
        {
            tree_builder tree { L"C:\\ws" };
            tree.file(tree.directory(0, u8".git"), u8"HEAD", 10);
            const node_index group { tree.directory(0, u8"group") };
            const node_index inner { tree.directory(group, u8"inner") };
            tree.file(inner, u8"inner.slnx", 100);
            const node_index deeper { tree.directory(inner, u8"deeper", node_flag::has_cmake_lists) };
            tree.file(deeper, u8"CMakeLists.txt", 100);
            const node_index link { tree.link(0, u8"elsewhere") };
            const node_index in_source { tree.directory(0, u8"inplace", node_flag::has_cmake_lists | cmake_tree_flags) };
            tree.file(in_source, u8"CMakeLists.txt", 100);
            tree.file(in_source, u8"CMakeCache.txt", 50);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\inplace\\CMakeCache.txt", make_cache("C:/ws/inplace", "C:/ws/inplace"));
            const classification output { classify(result, folder_options(), files.reader()) };
            check_invariants(result, output);

            WSC_CHECK_EQ(std::size_t { 2 }, output.workspaces.size());
            bool found_inner { false };
            bool found_in_source { false };
            for (const discovered_workspace& workspace : output.workspaces)
            {
                WSC_CHECK(workspace.node != deeper);
                WSC_CHECK(workspace.node != group);
                WSC_CHECK(workspace.node != link);
                WSC_CHECK(workspace.node != 0);
                if (workspace.node == inner)
                {
                    found_inner = true;
                    WSC_CHECK(workspace.kind == workspace_kind::visual_studio);
                    WSC_CHECK(!workspace.has_git);
                }
                if (workspace.node == in_source)
                    found_in_source = true;
            }
            WSC_CHECK(found_inner && found_in_source);
            WSC_CHECK(output.in_source_build);
            const verdict* const in_source_verdict { find_verdict(output, in_source) };
            WSC_CHECK(in_source_verdict != nullptr && in_source_verdict->rule_id == u8"CM-04");
            WSC_CHECK(in_source_verdict != nullptr && in_source_verdict->expected_marker == u8"inplace\\CMakeCache.txt");
            WSC_CHECK(find_verdict(output, link) != nullptr && find_verdict(output, link)->rule_id == u8"PR-05");
            // 연 폴더 자신의 .git은 작업 영역 밖의 git 메타데이터다.
            const node_index root_git { tree_child(result, 0, u8".git") };
            WSC_CHECK(find_verdict(output, root_git) != nullptr && find_verdict(output, root_git)->rule_id == u8"PR-01");
        }

        WSC_TEST("workspaces: 예외가 작업 영역을 덮으면 안을 판정하지 않고, 범위는 작업 영역별로 건다")
        {
            const multi_tree tree { make_multi_tree() };
            user_rule_set rules {};
            user_exclusion whole {};
            whole.id = u8"EX-1";
            whole.kind = user_match_kind::folder_name;
            whole.pattern = u8"gamma";
            rules.exclusions.push_back(whole);
            // 범위가 beta인 조건은 beta 안에서만 쓴다. 연 폴더 자신은 작업 영역이 아니므로 그것을 범위로 둔 조건은 어디에도
            // 쓰지 않는다(후보를 계약보다 넓히지 않는다). 예외는 연 폴더가 범위여도 쓴다(보호를 잃지 않는다).
            user_artifact_rule beta_only {};
            beta_only.id = u8"US-1";
            beta_only.kind = user_match_kind::relative_path;
            beta_only.pattern = u8"tools";
            beta_only.workspace = u8"C:\\ws\\beta";
            rules.rules.push_back(beta_only);
            user_artifact_rule everywhere {};
            everywhere.id = u8"US-2";
            everywhere.kind = user_match_kind::relative_path;
            everywhere.pattern = u8"alpha\\src";
            everywhere.workspace = u8"C:\\ws";
            rules.rules.push_back(everywhere);
            user_exclusion opened_folder {};
            opened_folder.id = u8"EX-2";
            opened_folder.kind = user_match_kind::relative_path;
            opened_folder.pattern = u8"alpha\\install";
            opened_folder.workspace = u8"C:\\ws\\";
            rules.exclusions.push_back(opened_folder);
            // 범위 없는 예외의 상대 경로는 작업 영역 기준("tools\__pycache__")으로도, 연 폴더 기준("alpha\.vs")으로도 맞는다.
            user_exclusion workspace_relative {};
            workspace_relative.id = u8"EX-3";
            workspace_relative.kind = user_match_kind::relative_path;
            workspace_relative.pattern = u8"tools\\__pycache__";
            rules.exclusions.push_back(workspace_relative);
            user_exclusion folder_relative {};
            folder_relative.id = u8"EX-4";
            folder_relative.kind = user_match_kind::relative_path;
            folder_relative.pattern = u8"alpha\\.vs";
            rules.exclusions.push_back(folder_relative);

            classify_options options { folder_options() };
            options.user_rules = rules;
            const classification output { classify(tree.result, options, tree.files.reader()) };
            check_invariants(tree.result, output, rules);

            WSC_CHECK_EQ(std::size_t { 3 }, output.workspaces.size());
            const verdict* const gamma { find_verdict(output, tree.gamma) };
            WSC_CHECK(gamma != nullptr && gamma->rule_id == u8"EX-1");
            WSC_CHECK(find_verdict(output, tree.gamma_debug) == nullptr);
            WSC_CHECK(output.node_classes[tree.gamma_debug] == display_class::protected_);

            const node_index tools { tree.result.nodes[tree.beta_cache].parent };
            const verdict* const tools_verdict { find_verdict(output, tools) };
            WSC_CHECK(tools_verdict != nullptr && tools_verdict->rule_id == u8"US-1");
            WSC_CHECK(tools_verdict != nullptr && tools_verdict->unit == delete_unit_kind::split);
            WSC_CHECK(tools_verdict != nullptr && contains(tools_verdict->blockers, tree.beta_cache));
            const verdict* const beta_cache { find_verdict(output, tree.beta_cache) };
            WSC_CHECK(beta_cache != nullptr && beta_cache->rule_id == u8"EX-3");
            const node_index alpha_src { tree_child(tree.result, tree.alpha, u8"src") };
            WSC_CHECK(find_verdict(output, alpha_src) == nullptr);
            const verdict* const install { find_verdict(output, tree.alpha_install) };
            WSC_CHECK(install != nullptr && install->rule_id == u8"EX-2");
            const verdict* const vs { find_verdict(output, tree.alpha_vs) };
            WSC_CHECK(vs != nullptr && vs->rule_id == u8"EX-4");
            // 같은 상대 경로라도 범위 밖 작업 영역에는 쓰지 않는다.
            WSC_CHECK(find_verdict(output, tree.alpha_tools) == nullptr);
        }

        WSC_TEST("workspaces: 솔루션만 있는 작업 영역의 상대 예외는 상위를 하나로 열어도 지킨다")
        {
            tree_builder tree { L"C:\\ws" };
            const node_index first { tree.directory(0, u8"first") };
            tree.file(first, u8"app.sln");
            const node_index second { tree.directory(0, u8"second") };
            tree.file(second, u8"app.SLNX");
            const node_index loose { tree.directory(0, u8"loose") };
            tree.file(loose, u8"app.sln.bak");
            std::vector<node_index> protected_files {};
            for (const node_index project : { first, second, loose })
            {
                const node_index debug { tree.directory(project, u8"Debug", node_flag::has_msbuild_marker) };
                tree.file(debug, u8"app.obj");
                const node_index keep { tree.file(debug, u8"keep.dat") };
                if (project != loose)
                    protected_files.push_back(keep);
            }
            const scan_result result { tree.build() };
            classify_options options {};
            const user_exclusion item { .id = u8"EX-1", .pattern = u8"Debug\\keep.dat" };
            options.user_rules.exclusions.push_back(item);
            for (const open_mode mode : { open_mode::workspace, open_mode::folder_of_workspaces })
            {
                options.mode = mode;
                const classification output { classify(result, options, {}) };
                check_invariants(result, output, options.user_rules);
                WSC_CHECK(user_exclusion_matches(result, item, mode) == protected_files);
                for (const node_index keep : protected_files)
                {
                    const verdict* const file { find_verdict(output, keep) };
                    const verdict* const parent { find_verdict(output, result.nodes[keep].parent) };
                    WSC_CHECK(file != nullptr && file->rule_id == item.id);
                    WSC_CHECK(parent != nullptr && parent->unit == delete_unit_kind::split && !contains(parent->split_units, keep));
                }
            }
        }

        WSC_TEST("workspaces: 절대 경로 예외 자신이나 그 아래를 열어도 예외가 풀리지 않는다")
        {
            for (const auto root : { L"C:\\ws\\keep", L"C:\\ws\\keep\\child", L"C:\\ws\\keeper" })
            {
                tree_builder tree { root };
                const node_index debug { tree.directory(0, u8"Debug", node_flag::has_msbuild_marker) };
                tree.file(debug, u8"file.obj");
                const scan_result result { tree.build() };
                for (const auto scope : { u8"", u8"C:\\ws" })
                {
                    classify_options options {};
                    const user_exclusion item { .id = u8"EX-1", .pattern = u8"c:/WS/KEEP/", .workspace = scope };
                    options.user_rules.exclusions.push_back(item);
                    const classification output { classify(result, options, {}) };
                    check_invariants(result, output, options.user_rules);
                    const verdict* const value { find_verdict(output, debug) };
                    const bool covered { !same_path(root, L"C:\\ws\\keeper") };
                    WSC_CHECK(value != nullptr && (value->rule_id == item.id) == covered);
                    WSC_CHECK(value != nullptr && value->default_checked != covered);
                    WSC_CHECK(user_exclusion_matches(result, item, options.mode).empty() != covered);
                }
            }
        }

        WSC_TEST("workspaces: 모든 작업 영역에 둔 폴더 이름과 표지 예외는 따로 열 때도 지킨다")
        {
            for (const auto root : { L"C:\\ws\\Keep", L"C:/ws/KEEP/src", L"C:\\ws\\other" })
            {
                tree_builder tree { root };
                const node_index cache { tree.directory(0, u8"__pycache__") };
                tree.file(cache, u8"tool.pyc");
                tree.file(0, u8".preserve");
                const scan_result result { tree.build() };
                classify_options options {};
                options.user_rules.exclusions.push_back({ .id = u8"EX-1", .kind = user_match_kind::folder_name, .pattern = u8"keep" });
                options.user_rules.exclusions.push_back({ .id = u8"EX-2", .kind = user_match_kind::contains_file, .pattern = u8".preserve" });
                const classification output { classify(result, options, {}) };
                check_invariants(result, output, options.user_rules);
                const verdict* const value { find_verdict(output, cache) };
                const bool other { same_path(root, L"C:\\ws\\other") };
                WSC_CHECK(value != nullptr && value->rule_id == (other ? u8"EX-2" : u8"EX-1"));
                WSC_CHECK(user_exclusion_matches(result, options.user_rules.exclusions.front(), options.mode).empty() == other);
            }
        }

        WSC_TEST("workspaces: 폴더 이름과 표지 예외로 보호한 작업 영역은 미리 보기에서 한 번만 센다")
        {
            tree_builder tree { L"C:\\ws" };
            const node_index alpha { tree.directory(0, u8"alpha", node_flag::has_cmake_lists) };
            tree.file(alpha, u8".preserve");
            const node_index first { tree.directory(alpha, u8"__pycache__") };
            tree.file(first, u8"tool.pyc");
            const node_index beta { tree.directory(0, u8"beta", node_flag::has_cmake_lists) };
            const node_index second { tree.directory(beta, u8"__pycache__") };
            tree.file(second, u8"tool.pyc");
            const scan_result result { tree.build() };
            for (const user_match_kind kind : { user_match_kind::folder_name, user_match_kind::contains_file })
            {
                const user_exclusion item { .id = u8"EX-1", .kind = kind, .pattern = kind == user_match_kind::folder_name ? u8"alpha" : u8".preserve" };
                classify_options options {};
                options.user_rules.exclusions.push_back(item);
                for (const open_mode mode : { open_mode::workspace, open_mode::folder_of_workspaces })
                {
                    options.mode = mode;
                    const classification output { classify(result, options, {}) };
                    check_invariants(result, output, options.user_rules);
                    WSC_CHECK(user_exclusion_matches(result, item, mode) == std::vector<node_index> { alpha });
                    WSC_CHECK(output.node_classes[first] == display_class::protected_);
                    const verdict* const other { find_verdict(output, second) };
                    WSC_CHECK(other != nullptr && other->default_checked);
                }
            }
        }

        WSC_TEST("workspaces: .git 안을 직접 열어도 후보와 정리 조건 미리 보기가 없다")
        {
            for (const auto root : { L"C:\\ws\\.git", L"C:/ws/.GIT/objects", L"C:\\ws\\.github" })
            {
                tree_builder tree { root };
                const node_index cache { tree.directory(0, u8"__pycache__") };
                tree.file(cache, u8"test.pyc");
                const scan_result result { tree.build() };
                const user_artifact_rule rule { .id = u8"US-1", .pattern = u8"*" };
                const classification output { classify(result, {}, {}) };
                check_invariants(result, output);
                const bool metadata { !same_path(root, L"C:\\ws\\.github") };
                WSC_CHECK(user_rule_matches(result, rule, open_mode::workspace).empty() == metadata);
                WSC_CHECK((output.node_classes[cache] == display_class::protected_) == metadata);
                WSC_CHECK((find_verdict(output, cache) == nullptr) == metadata);
            }
        }

        WSC_TEST("workspaces: 이웃 작업 영역의 정리 후보가 빌드 소스나 로컬 의존성이면 지킨다")
        {
            tree_builder tree { L"C:\\ws" };
            const node_index lib { tree.directory(0, u8"lib", node_flag::has_cmake_lists) };
            const node_index local { tree.directory(lib, u8"Debug", node_flag::has_msbuild_marker) };
            const node_index home { tree.directory(lib, u8"Release", node_flag::has_msbuild_marker) };
            const node_index other { tree.directory(lib, u8"__pycache__") };
            tree.file(other, u8"tool.pyc");
            const node_index app { tree.directory(0, u8"app", node_flag::has_cmake_lists) };
            tree.directory(app, u8"out", cmake_tree_flags);
            const scan_result result { tree.build() };
            fake_files files {};
            files.add(L"C:\\ws\\app\\out\\CMakeCache.txt", make_cache("C:/ws/lib/Release", "C:/ws/app/out")
                + "FETCHCONTENT_SOURCE_DIR_LOCAL:PATH=C:/ws/app/../lib/Debug\n"
                + "FETCHCONTENT_SOURCE_DIR_WHOLE:PATH=C:/ws/lib\n"
            );
            classify_options options { folder_options() };
            options.user_rules.disabled_rules.push_back(u8"CM-07");
            for (const bool excluded : { false, true })
            {
                if (excluded)
                    options.user_rules.exclusions.push_back({ .id = u8"EX-1", .pattern = u8"out" });
                const classification output { classify(result, options, files.reader()) };
                check_invariants(result, output, options.user_rules);
                WSC_CHECK(output.node_classes[local] == display_class::protected_);
                WSC_CHECK(output.node_classes[home] == display_class::protected_);
                WSC_CHECK(find_verdict(output, lib) == nullptr);
                const verdict* const cache { find_verdict(output, other) };
                WSC_CHECK(cache != nullptr && cache->default_checked);
            }
        }

        WSC_TEST("workspaces: 소스 루트(PR-07)는 작업 영역별로 지키고 작업 영역 루트에는 판정을 두지 않는다")
        {
            tree_builder tree { L"C:\\ws" };
            const node_index tool { tree.directory(0, u8"tool", node_flag::has_cmake_lists) };
            tree.file(tool, u8"CMakeLists.txt", 100);
            const node_index core { tree.directory(tool, u8"core", node_flag::has_cmake_lists | node_flag::has_handwritten_file) };
            tree.file(core, u8"CMakeLists.txt", 100);
            tree.file(core, u8"core.cpp", 300);
            const node_index build { tree.directory(tool, u8"build") };
            const node_index core_tree { tree.directory(build, u8"core", cmake_tree_flags) };
            tree.file(core_tree, u8"CMakeCache.txt", 50);
            tree.file(core_tree, u8"core.lib", 9000);
            const node_index tool_tree { tree.directory(build, u8"all", cmake_tree_flags) };
            tree.file(tool_tree, u8"CMakeCache.txt", 50);
            tree.file(tool_tree, u8"tool.exe", 7000);
            const node_index other { tree.directory(0, u8"other") };
            tree.file(tree.directory(other, u8".git"), u8"HEAD", 10);
            const node_index other_core { tree.directory(other, u8"core", node_flag::has_cmake_lists) };
            tree.file(other_core, u8"CMakeLists.txt", 100);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\tool\\build\\core\\CMakeCache.txt", make_cache("C:/ws/tool/core", "C:/ws/tool/build/core"));
            files.add(L"C:\\ws\\tool\\build\\all\\CMakeCache.txt", make_cache("C:/ws/tool", "C:/ws/tool/build/all"));
            const classification output { classify(result, folder_options(), files.reader()) };
            check_invariants(result, output);

            const verdict* const core_verdict { find_verdict(output, core) };
            WSC_CHECK(core_verdict != nullptr);
            if (core_verdict != nullptr)
            {
                WSC_CHECK(core_verdict->rule_id == u8"PR-07");
                WSC_CHECK(has_evidence(*core_verdict, u8"tool\\build\\core"));
            }
            WSC_CHECK(find_verdict(output, tool) == nullptr);
            WSC_CHECK(find_verdict(output, other_core) == nullptr);
            const verdict* const core_tree_verdict { find_verdict(output, core_tree) };
            WSC_CHECK(core_tree_verdict != nullptr && core_tree_verdict->grade == confidence::certain && core_tree_verdict->default_checked);
            const verdict* const tool_tree_verdict { find_verdict(output, tool_tree) };
            WSC_CHECK(tool_tree_verdict != nullptr && tool_tree_verdict->grade == confidence::certain && tool_tree_verdict->default_checked);
        }
    }
}
