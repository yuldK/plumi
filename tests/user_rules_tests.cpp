#include "classifier_test_tree.h"
#include "test_support.h"

#include "domain/artifact_model.h"
#include "domain/classifier.h"
#include "domain/delete_plan.h"
#include "domain/text_catalog.h"
#include "domain/user_rules.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        using namespace classifier_test;

        [[nodiscard]] user_artifact_rule make_rule(
            const std::u8string_view id
            , const user_match_kind kind
            , const std::u8string_view pattern
            , const confidence grade = confidence::high
            , const bool checked = true
        )
        {
            user_artifact_rule rule {};
            rule.id = std::u8string { id };
            rule.kind = kind;
            rule.pattern = std::u8string { pattern };
            rule.grade = grade;
            rule.default_checked = checked;
            return rule;
        }

        [[nodiscard]] user_exclusion make_exclusion(const std::u8string_view id, const user_match_kind kind, const std::u8string_view pattern)
        {
            user_exclusion item {};
            item.id = std::u8string { id };
            item.kind = kind;
            item.pattern = std::u8string { pattern };
            return item;
        }

        [[nodiscard]] classify_options with_rules(user_rule_set rules)
        {
            classify_options options {};
            options.user_rules = std::move(rules);
            return options;
        }

        WSC_TEST("locale: a cleanup rule and exclusion work in a plain folder in both languages")
        {
            tree_builder tree { L"C:\\photos" };
            const node_index cache { tree.directory(0, u8"thumbnails") };
            tree.file(cache, u8"image.jpg", 256);
            const node_index keep { tree.directory(0, u8"originals") };
            tree.file(keep, u8"original.jpg", 512);
            const scan_result result { tree.build() };
            user_rule_set rules {};
            rules.rules.push_back(make_rule(u8"US-1", user_match_kind::folder_name, u8"*s"));
            rules.exclusions.push_back(make_exclusion(u8"EX-1", user_match_kind::folder_name, u8"originals"));
            const classification output { classify(result, with_rules(rules), read_text_file {}) };
            check_invariants(result, output, rules);
            const auto* const candidate { find_verdict(output, cache) };
            const auto* const protected_folder { find_verdict(output, keep) };
            WSC_CHECK(candidate != nullptr && candidate->rule_id == u8"US-1" && candidate->default_checked);
            WSC_CHECK(protected_folder != nullptr && protected_folder->grade == confidence::protected_ && !protected_folder->default_checked);
            const auto* const prefix { active_ui_language() == ui_language::english ? u8"Cleanup rule" : u8"정리 조건" };
            WSC_CHECK(candidate != nullptr && !candidate->evidence.empty() && candidate->evidence.front().starts_with(prefix));
        }

        WSC_TEST("user rules: name wildcard")
        {
            WSC_CHECK(match_wildcard(u8"cmake-build-*", u8"cmake-build-debug", false));
            WSC_CHECK(match_wildcard(u8"CMAKE-BUILD-*", u8"cmake-build-Release", false));
            WSC_CHECK(match_wildcard(u8"*.pdb", u8"app.PDB", false));
            WSC_CHECK(match_wildcard(u8"out", u8"out", false));
            WSC_CHECK(!match_wildcard(u8"out", u8"output", false));
            WSC_CHECK(match_wildcard(u8"?ut", u8"out", false));
            WSC_CHECK(!match_wildcard(u8"", u8"", false));
            WSC_CHECK(match_wildcard(u8"빌드?", u8"빌드폴", false));
            WSC_CHECK(!match_wildcard(u8"빌드?", u8"빌드폴더", false));
        }

        WSC_TEST("user rules: path wildcard")
        {
            WSC_CHECK(match_wildcard(u8"build", u8"build", true));
            WSC_CHECK(!match_wildcard(u8"build", u8"src\\build", true));
            WSC_CHECK(match_wildcard(u8"**/build", u8"src\\build", true));
            WSC_CHECK(match_wildcard(u8"**\\build", u8"build", true));
            WSC_CHECK(match_wildcard(u8"tools\\*\\bin", u8"tools/cmake/bin", true));
            WSC_CHECK(!match_wildcard(u8"tools\\*\\bin", u8"tools\\a\\b\\bin", true));
            WSC_CHECK(match_wildcard(u8"tools\\**\\bin", u8"tools\\a\\b\\bin", true));
            WSC_CHECK(match_wildcard(u8".\\Build\\", u8"build", true));
            WSC_CHECK(match_wildcard(u8"**", u8"anything\\deep", true));
            WSC_CHECK(!match_wildcard(u8"", u8"build", true));
        }

        WSC_TEST("user rules: ids and builtin switches")
        {
            user_rule_set rules {};
            WSC_CHECK(next_user_rule_id(rules) == u8"US-1");
            rules.rules.push_back({ .id = u8"US-3" });
            rules.rules.push_back({ .id = u8"US-1" });
            WSC_CHECK(next_user_rule_id(rules) == u8"US-4");
            WSC_CHECK(next_user_exclusion_id(rules) == u8"EX-1");
            WSC_CHECK(find_user_rule(rules, u8"US-3") != nullptr);
            WSC_CHECK(find_user_rule(rules, u8"US-9") == nullptr);
            WSC_CHECK(can_disable_builtin_rule(u8"OT-09"));
            WSC_CHECK(can_disable_builtin_rule(u8"CM-06"));
            WSC_CHECK(!can_disable_builtin_rule(u8"PR-01"));
            // 인소스 빌드(CM-04)는 PR-*가 아니어도 카탈로그 등급이 P라 끌 수 없다.
            WSC_CHECK(!can_disable_builtin_rule(u8"CM-04"));
            WSC_CHECK(!can_disable_builtin_rule(u8"ZZ-99"));
            WSC_CHECK(user_rule_overrides_builtin(u8"CM-06"));
            WSC_CHECK(user_rule_overrides_builtin(u8"CM-07"));
            WSC_CHECK(!user_rule_overrides_builtin(u8"CM-03"));
            WSC_CHECK(!user_rule_overrides_builtin(u8"VS-07"));
            WSC_CHECK(!user_rule_overrides_builtin(u8"PR-07"));
        }

        WSC_TEST("user rules: 조건은 .git·소스 루트·링크·예외를 넘지 않는다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);

            // 조건 "artifacts"가 잡는 폴더 안에 중첩 저장소, 링크, 예외 폴더, 빌드 트리와 그 소스가 있다.
            const node_index artifacts { tree.directory(0, u8"artifacts") };
            const node_index objects { tree.directory(artifacts, u8"obj") };
            tree.file(objects, u8"a.obj", 5000);
            const node_index repo { tree.directory(artifacts, u8"vendored") };
            tree.file(tree.directory(repo, u8".git"), u8"HEAD", 10);
            tree.file(repo, u8"lib.cpp", 300);
            const node_index link { tree.link(artifacts, u8"shared") };
            const node_index keep { tree.directory(artifacts, u8"keep") };
            tree.file(keep, u8"sdk.zip", 2000);
            const node_index bench { tree.directory(artifacts, u8"bench", node_flag::has_cmake_lists) };
            tree.file(bench, u8"CMakeLists.txt", 100);
            const node_index bench_tree { tree.directory(bench, u8"bin", cmake_tree_flags) };
            tree.file(bench_tree, u8"CMakeCache.txt", 50);
            tree.file(bench_tree, u8"bench.exe", 700);

            // 조건이 경계 자신, 링크 자신, 예외 안, 소스 루트 자신을 직접 가리켜도 후보가 되지 않는다.
            const node_index boundary { tree.directory(0, u8"third_party") };
            const node_index submodule { tree.directory(boundary, u8"sub") };
            tree.file(submodule, u8".git", 40);
            const node_index outer_link { tree.link(0, u8"artifacts-link") };
            const node_index guarded { tree.directory(0, u8"guarded") };
            const node_index guarded_artifacts { tree.directory(guarded, u8"artifacts") };
            tree.file(guarded_artifacts, u8"x.bin", 900);
            const node_index source { tree.directory(0, u8"tool-src", node_flag::has_cmake_lists) };
            tree.file(source, u8"CMakeLists.txt", 100);
            const node_index source_tree { tree.directory(0, u8"tool-build", cmake_tree_flags) };
            tree.file(source_tree, u8"CMakeCache.txt", 50);
            tree.file(source_tree, u8"tool.exe", 600);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\artifacts\\bench\\bin\\CMakeCache.txt", make_cache("C:/ws/proj/artifacts/bench", "C:/ws/proj/artifacts/bench/bin"));
            files.add(L"C:\\ws\\proj\\tool-build\\CMakeCache.txt", make_cache("C:/ws/proj/tool-src", "C:/ws/proj/tool-build"));

            user_rule_set rules {};
            rules.rules.push_back(make_rule(u8"US-1", user_match_kind::folder_name, u8"artifacts"));
            rules.rules.push_back(make_rule(u8"US-2", user_match_kind::folder_name, u8"sub"));
            rules.rules.push_back(make_rule(u8"US-3", user_match_kind::relative_path, u8"artifacts-link"));
            rules.rules.push_back(make_rule(u8"US-4", user_match_kind::folder_name, u8"tool-src"));
            rules.exclusions.push_back(make_exclusion(u8"EX-1", user_match_kind::folder_name, u8"keep"));
            rules.exclusions.push_back(make_exclusion(u8"EX-2", user_match_kind::relative_path, u8"guarded"));
            const classify_options options { with_rules(rules) };
            const classification output { classify(result, options, files.reader()) };
            check_invariants(result, output, rules);

            const verdict* const value { find_verdict(output, artifacts) };
            WSC_CHECK(value != nullptr);
            if (value != nullptr)
            {
                WSC_CHECK(value->rule_id == u8"US-1");
                WSC_CHECK(value->unit == delete_unit_kind::split);
                WSC_CHECK(contains(value->split_units, objects));
                WSC_CHECK(contains(value->blockers, repo));
                WSC_CHECK(contains(value->blockers, link));
                WSC_CHECK(contains(value->blockers, keep));
                WSC_CHECK(contains(value->blockers, bench));
                WSC_CHECK(!contains(value->split_units, repo));
                WSC_CHECK(!contains(value->split_units, link));
                WSC_CHECK(!contains(value->split_units, keep));
                WSC_CHECK(!contains(value->split_units, bench));
                WSC_CHECK(has_evidence(*value, u8"하위에 git 저장소 1개(vendored)"));
                WSC_CHECK(has_evidence(*value, u8"예외 폴더 1개(keep)"));
                WSC_CHECK(has_evidence(*value, u8"소스 루트 포함(bench)"));
            }
            const verdict* const keep_verdict { find_verdict(output, keep) };
            WSC_CHECK(keep_verdict != nullptr && keep_verdict->rule_id == u8"EX-1");
            WSC_CHECK(output.node_classes[keep] == display_class::protected_);
            const verdict* const bench_verdict { find_verdict(output, bench) };
            WSC_CHECK(bench_verdict != nullptr && bench_verdict->rule_id == u8"PR-07");
            WSC_CHECK(find_verdict(output, repo) != nullptr && find_verdict(output, repo)->rule_id == u8"PR-02");

            const verdict* const submodule_verdict { find_verdict(output, submodule) };
            WSC_CHECK(submodule_verdict != nullptr && submodule_verdict->rule_id == u8"PR-02");
            const verdict* const link_verdict { find_verdict(output, outer_link) };
            WSC_CHECK(link_verdict != nullptr && link_verdict->rule_id == u8"PR-05");
            const verdict* const guarded_verdict { find_verdict(output, guarded) };
            WSC_CHECK(guarded_verdict != nullptr && guarded_verdict->rule_id == u8"EX-2");
            WSC_CHECK(find_verdict(output, guarded_artifacts) == nullptr);
            WSC_CHECK(output.node_classes[guarded_artifacts] == display_class::protected_);

            // 소스 루트를 가리킨 조건은 PR-07로 바뀌고 지울 수 없다.
            const verdict* const source_verdict { find_verdict(output, source) };
            WSC_CHECK(source_verdict != nullptr);
            if (source_verdict != nullptr)
            {
                WSC_CHECK(source_verdict->rule_id == u8"PR-07");
                WSC_CHECK(source_verdict->unit == delete_unit_kind::none);
                WSC_CHECK(!source_verdict->default_checked);
            }
        }

        WSC_TEST("user rules: 예외가 내장 후보 안에 있으면 후보를 나눈다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            const node_index x64 { tree.directory(0, u8"x64") };
            const node_index debug { tree.directory(x64, u8"Debug", node_flag::has_msbuild_marker) };
            const node_index objects { tree.directory(debug, u8"obj") };
            tree.file(objects, u8"a.obj", 5000);
            const node_index keep { tree.directory(debug, u8"golden") };
            tree.file(keep, u8"expected.bin", 900);
            const node_index pdb { tree.file(debug, u8"app.pdb", 3000) };
            const node_index exe { tree.file(debug, u8"app.exe", 800) };
            const scan_result result { tree.build() };

            user_rule_set rules {};
            user_exclusion golden { make_exclusion(u8"EX-1", user_match_kind::relative_path, u8"x64\\*\\golden") };
            golden.note = u8"손으로 고른 기대 출력";
            rules.exclusions.push_back(std::move(golden));
            rules.exclusions.push_back(make_exclusion(u8"EX-2", user_match_kind::file_name, u8"*.pdb"));
            const classification output { classify(result, with_rules(rules), read_text_file {}) };
            check_invariants(result, output, rules);

            const verdict* const value { find_verdict(output, debug) };
            WSC_CHECK(value != nullptr);
            if (value != nullptr)
            {
                WSC_CHECK(value->rule_id == u8"VS-07");
                WSC_CHECK(value->unit == delete_unit_kind::split);
                WSC_CHECK(contains(value->split_units, objects));
                WSC_CHECK(contains(value->split_units, exe));
                WSC_CHECK(!contains(value->split_units, keep));
                WSC_CHECK(!contains(value->split_units, pdb));
                WSC_CHECK(has_evidence(*value, u8"예외 폴더 2개"));
                WSC_CHECK(value->default_checked);
            }
            const verdict* const keep_verdict { find_verdict(output, keep) };
            WSC_CHECK(keep_verdict != nullptr);
            if (keep_verdict != nullptr)
            {
                WSC_CHECK(keep_verdict->grade == confidence::protected_);
                WSC_CHECK(keep_verdict->unit == delete_unit_kind::none);
                WSC_CHECK(keep_verdict->evidence.front() == u8"예외 폴더 · 상대 경로 = x64\\*\\golden");
                WSC_CHECK(has_evidence(*keep_verdict, u8"메모: 손으로 고른 기대 출력"));
            }
            const verdict* const pdb_verdict { find_verdict(output, pdb) };
            WSC_CHECK(pdb_verdict != nullptr && pdb_verdict->rule_id == u8"EX-2");
            WSC_CHECK(pdb_verdict != nullptr && pdb_verdict->evidence.front() == u8"예외 폴더 · 파일 이름 = *.pdb");
            WSC_CHECK(output.node_classes[pdb] == display_class::protected_);
            WSC_CHECK(output.node_classes[objects] == display_class::candidate);

            // 꺼 둔 예외는 없는 것과 같다.
            rules.exclusions[0].enabled = false;
            rules.exclusions[1].enabled = false;
            const classification plain { classify(result, with_rules(rules), read_text_file {}) };
            const verdict* const whole { find_verdict(plain, debug) };
            WSC_CHECK(whole != nullptr && whole->unit == delete_unit_kind::whole);
            WSC_CHECK(find_verdict(plain, keep) == nullptr);
        }

        WSC_TEST("user rules: 범위가 다른 작업 영역인 조건·예외는 효과가 없다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            const node_index out { tree.directory(0, u8"artifacts") };
            tree.file(out, u8"a.bin", 1000);
            const node_index x64 { tree.directory(0, u8"x64") };
            const node_index debug { tree.directory(x64, u8"Debug", node_flag::has_msbuild_marker) };
            tree.file(debug, u8"app.exe", 800);
            const scan_result result { tree.build() };

            user_rule_set rules {};
            user_artifact_rule rule { make_rule(u8"US-1", user_match_kind::folder_name, u8"artifacts") };
            rule.workspace = u8"C:\\ws\\other";
            rules.rules.push_back(rule);
            user_exclusion exclusion { make_exclusion(u8"EX-1", user_match_kind::folder_name, u8"Debug") };
            exclusion.workspace = u8"C:\\ws\\other";
            rules.exclusions.push_back(exclusion);
            const classification elsewhere { classify(result, with_rules(rules), read_text_file {}) };
            check_invariants(result, elsewhere, rules);
            WSC_CHECK(find_verdict(elsewhere, out) == nullptr);
            const verdict* const debug_verdict { find_verdict(elsewhere, debug) };
            WSC_CHECK(debug_verdict != nullptr && debug_verdict->rule_id == u8"VS-07");

            // 같은 작업 영역이면 대소문자·구분자·끝 구분자가 달라도 쓴다(same_path).
            rules.rules[0].workspace = u8"c:/WS/proj/";
            rules.exclusions[0].workspace = u8"C:\\WS\\PROJ";
            const classification here { classify(result, with_rules(rules), read_text_file {}) };
            check_invariants(result, here, rules);
            const verdict* const out_verdict { find_verdict(here, out) };
            WSC_CHECK(out_verdict != nullptr && out_verdict->rule_id == u8"US-1");
            const verdict* const excluded { find_verdict(here, debug) };
            WSC_CHECK(excluded != nullptr && excluded->rule_id == u8"EX-1");
        }

        WSC_TEST("user rules: 끈 내장 규칙은 판정을 내지 않고, 보호 규칙은 꺼지지 않는다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index cache { tree.directory(0, u8"__pycache__") };
            tree.file(cache, u8"a.pyc", 100);
            const node_index vs { tree.directory(0, u8".vs") };
            const node_index ipch { tree.directory(vs, u8"ipch") };
            tree.file(ipch, u8"x.ipch", 4000);
            const node_index git { tree.directory(0, u8".git") };
            tree.file(git, u8"HEAD", 10);
            const node_index sub { tree.directory(0, u8"sub") };
            tree.file(sub, u8".git", 40);
            const node_index link { tree.link(0, u8"media") };
            // CM-01을 꺼도 그 트리의 소스 루트(PR-07)는 지킨다.
            const node_index build { tree.directory(0, u8"build") };
            const node_index bench { tree.directory(build, u8"bench", node_flag::has_cmake_lists) };
            tree.file(bench, u8"CMakeLists.txt", 100);
            const node_index bench_tree { tree.directory(bench, u8"bin", cmake_tree_flags) };
            tree.file(bench_tree, u8"CMakeCache.txt", 50);
            const node_index in_source { tree.directory(0, u8"inplace", cmake_tree_flags | node_flag::has_cmake_lists) };
            tree.file(in_source, u8"CMakeCache.txt", 50);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\build\\bench\\bin\\CMakeCache.txt", make_cache("C:/ws/proj/build/bench", "C:/ws/proj/build/bench/bin"));
            files.add(L"C:\\ws\\proj\\inplace\\CMakeCache.txt", make_cache("C:/ws/proj/inplace", "C:/ws/proj/inplace"));

            user_rule_set rules {};
            rules.disabled_rules = { u8"OT-09", u8"VS-03", u8"CM-01", u8"CM-06", u8"PR-01", u8"PR-02", u8"PR-05", u8"PR-07", u8"CM-04" };
            const classification output { classify(result, with_rules(rules), files.reader()) };
            check_invariants(result, output, rules);

            WSC_CHECK(find_verdict(output, cache) == nullptr);
            WSC_CHECK(output.node_classes[cache] == display_class::other);
            // .vs를 끄면 그 안을 이어서 보아 ipch(VS-04)가 따로 잡힌다.
            WSC_CHECK(find_verdict(output, vs) == nullptr);
            const verdict* const ipch_verdict { find_verdict(output, ipch) };
            WSC_CHECK(ipch_verdict != nullptr && ipch_verdict->rule_id == u8"VS-04");
            WSC_CHECK(find_verdict(output, bench_tree) == nullptr);
            const verdict* const bench_verdict { find_verdict(output, bench) };
            WSC_CHECK(bench_verdict != nullptr && bench_verdict->rule_id == u8"PR-07");

            WSC_CHECK(find_verdict(output, git) != nullptr && find_verdict(output, git)->rule_id == u8"PR-01");
            WSC_CHECK(find_verdict(output, sub) != nullptr && find_verdict(output, sub)->rule_id == u8"PR-02");
            WSC_CHECK(find_verdict(output, link) != nullptr && find_verdict(output, link)->rule_id == u8"PR-05");
            const verdict* const in_source_verdict { find_verdict(output, in_source) };
            WSC_CHECK(in_source_verdict != nullptr && in_source_verdict->rule_id == u8"CM-04");
            WSC_CHECK(in_source_verdict != nullptr && in_source_verdict->grade == confidence::protected_);
            WSC_CHECK(!can_disable_builtin_rule(u8"PR-07"));
        }

        WSC_TEST("user rules: 확인한 기본 판정은 조건보다 앞서고, 짐작 판정(CM-06)에는 조건이 앞선다")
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

            user_rule_set rules {};
            rules.rules.push_back(make_rule(u8"US-1", user_match_kind::folder_name, u8".vs", confidence::medium, false));
            rules.rules.push_back(make_rule(u8"US-2", user_match_kind::relative_path, u8"x64\\Debug", confidence::medium, false));
            rules.rules.push_back(make_rule(u8"US-3", user_match_kind::contains_file, u8"*.log"));
            const classification output { classify(result, with_rules(rules), read_text_file {}) };
            check_invariants(result, output, rules);
            WSC_CHECK(find_verdict(output, vs) != nullptr && find_verdict(output, vs)->rule_id == u8"VS-03");
            WSC_CHECK(find_verdict(output, debug) != nullptr && find_verdict(output, debug)->rule_id == u8"VS-07");
            // 조건이 맞지 않은 이웃은 그대로 CM-06 검토다.
            WSC_CHECK(find_verdict(output, other) != nullptr && find_verdict(output, other)->rule_id == u8"CM-06");
            const verdict* const trial_verdict { find_verdict(output, trial) };
            WSC_CHECK(trial_verdict != nullptr);
            if (trial_verdict != nullptr)
            {
                WSC_CHECK(trial_verdict->rule_id == u8"US-3");
                WSC_CHECK(trial_verdict->grade == confidence::high);
                WSC_CHECK(trial_verdict->default_checked);
                WSC_CHECK(trial_verdict->evidence.front() == u8"정리 조건 · *.log · 안에 든 파일 = *.log");
                WSC_CHECK(has_evidence(*trial_verdict, u8"기본 규칙 CM-06(흔한 빌드 폴더 이름)의 짐작보다 정리 조건이 앞섭니다"));
            }

            // CM-06을 끄면 자리를 내준 판정이 없으니 근거에도 남기지 않는다.
            rules.disabled_rules.push_back(u8"CM-06");
            const classification without_container { classify(result, with_rules(rules), read_text_file {}) };
            check_invariants(result, without_container, rules);
            const verdict* const plain { find_verdict(without_container, trial) };
            WSC_CHECK(plain != nullptr && plain->rule_id == u8"US-3");
            WSC_CHECK(plain != nullptr && !has_evidence(*plain, u8"짐작보다"));
            WSC_CHECK(find_verdict(without_container, other) == nullptr);
        }

        WSC_TEST("user rules: 설치 위치(CM-07)에도 조건이 앞서고, 여러 조건·예외는 목록에서 앞선 켜진 것을 쓴다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);
            const node_index build { tree.directory(0, u8"build") };
            const node_index tree_root { tree.directory(build, u8"vs2026", cmake_tree_flags) };
            tree.file(tree_root, u8"CMakeCache.txt", 50);
            const node_index install { tree.directory(0, u8"install") };
            tree.file(install, u8"app.exe", 700);
            const node_index logs { tree.directory(0, u8"logs") };
            tree.file(logs, u8"a.log", 30);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/build/vs2026", "C:/ws/proj/install"));

            const classification plain { classify(result, with_rules({}), files.reader()) };
            const verdict* const guessed { find_verdict(plain, install) };
            WSC_CHECK(guessed != nullptr && guessed->rule_id == u8"CM-07");

            user_rule_set rules {};
            user_artifact_rule off { make_rule(u8"US-1", user_match_kind::folder_name, u8"install", confidence::certain) };
            off.enabled = false;
            rules.rules.push_back(off);
            rules.rules.push_back(make_rule(u8"US-2", user_match_kind::relative_path, u8"install", confidence::high, false));
            rules.rules.push_back(make_rule(u8"US-3", user_match_kind::folder_name, u8"inst*", confidence::certain));
            rules.rules.push_back(make_rule(u8"US-4", user_match_kind::folder_name, u8"logs"));
            rules.exclusions.push_back(make_exclusion(u8"EX-1", user_match_kind::folder_name, u8"log*"));
            rules.exclusions.push_back(make_exclusion(u8"EX-2", user_match_kind::relative_path, u8"logs"));
            const classification output { classify(result, with_rules(rules), files.reader()) };
            check_invariants(result, output, rules);

            const verdict* const install_verdict { find_verdict(output, install) };
            WSC_CHECK(install_verdict != nullptr);
            if (install_verdict != nullptr)
            {
                // 꺼진 US-1을 건너뛰고, 함께 맞는 US-2·US-3 중 목록에서 앞선 US-2를 쓴다.
                WSC_CHECK(install_verdict->rule_id == u8"US-2");
                WSC_CHECK(install_verdict->grade == confidence::high);
                WSC_CHECK(!install_verdict->default_checked);
                WSC_CHECK(has_evidence(*install_verdict, u8"기본 규칙 CM-07(설치 위치)의 짐작보다 정리 조건이 앞섭니다"));
            }
            // 예외는 조건보다 앞서고, 두 예외가 맞으면 앞선 EX-1을 근거로 쓴다.
            const verdict* const logs_verdict { find_verdict(output, logs) };
            WSC_CHECK(logs_verdict != nullptr && logs_verdict->rule_id == u8"EX-1");
            WSC_CHECK(logs_verdict != nullptr && logs_verdict->grade == confidence::protected_);
            // 마커로 확인한 빌드 트리는 조건과 상관없이 CM-01이다.
            const verdict* const tree_verdict { find_verdict(output, tree_root) };
            WSC_CHECK(tree_verdict != nullptr && tree_verdict->rule_id == u8"CM-01");
        }

        WSC_TEST("user rules: 등급·비용 범위, 기본 체크, 파일 조건, 다른 저장소 소속, 수동 파일 의심")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            const node_index logs { tree.directory(0, u8"logs") };
            tree.file(logs, u8"a.log", 300);
            const node_index cache { tree.directory(0, u8"downloads") };
            tree.file(cache, u8"pkg.zip", 3000);
            const node_index pdb { tree.file(0, u8"app.pdb", 2000) };
            const node_index sub { tree.directory(0, u8"sub") };
            tree.file(sub, u8".git", 40);
            const node_index sub_pdb { tree.file(sub, u8"lib.pdb", 1000) };
            const node_index generated { tree.directory(0, u8"generated") };
            tree.file(generated, u8"api.h", 200);
            tree.file(generated, u8"api.bin", 2000);
            const node_index script { tree.file(0, u8"tool.py", 100) };
            const scan_result result { tree.build() };

            user_rule_set rules {};
            user_artifact_rule weird { make_rule(u8"US-1", user_match_kind::folder_name, u8"logs", confidence::protected_) };
            weird.name = u8"로그";
            weird.cost = regen_cost::r3_irreplaceable;
            rules.rules.push_back(weird);
            user_artifact_rule downloads { make_rule(u8"US-2", user_match_kind::folder_name, u8"downloads", confidence::certain) };
            downloads.cost = regen_cost::r2_redownload;
            downloads.category = artifact_category::dependency_cache;
            rules.rules.push_back(downloads);
            rules.rules.push_back(make_rule(u8"US-3", user_match_kind::file_name, u8"*.pdb", confidence::certain));
            user_artifact_rule build_like { make_rule(u8"US-4", user_match_kind::folder_name, u8"generated", confidence::certain) };
            build_like.category = artifact_category::build_tree;
            rules.rules.push_back(build_like);
            rules.rules.push_back(make_rule(u8"US-5", user_match_kind::file_name, u8"*.py", confidence::certain));
            const classification output { classify(result, with_rules(rules), read_text_file {}) };
            check_invariants(result, output, rules);

            const verdict* const logs_verdict { find_verdict(output, logs) };
            WSC_CHECK(logs_verdict != nullptr);
            if (logs_verdict != nullptr)
            {
                // A·P·R3는 사용자 후보가 가질 수 없어 M·R1로 읽는다.
                WSC_CHECK(logs_verdict->grade == confidence::medium);
                WSC_CHECK(logs_verdict->cost == regen_cost::r1_rebuild);
                WSC_CHECK(logs_verdict->default_checked);
                WSC_CHECK(logs_verdict->evidence.front() == u8"정리 조건 · 로그 · 폴더 이름 = logs");
            }
            const verdict* const downloads_verdict { find_verdict(output, cache) };
            WSC_CHECK(downloads_verdict != nullptr);
            if (downloads_verdict != nullptr)
            {
                WSC_CHECK(downloads_verdict->cost == regen_cost::r2_redownload);
                WSC_CHECK(!downloads_verdict->default_checked);
                WSC_CHECK(display_class_of(*downloads_verdict) == display_class::dependency);
            }
            const verdict* const pdb_verdict { find_verdict(output, pdb) };
            WSC_CHECK(pdb_verdict != nullptr);
            if (pdb_verdict != nullptr)
            {
                WSC_CHECK(pdb_verdict->grade == confidence::certain);
                WSC_CHECK(pdb_verdict->unit == delete_unit_kind::whole);
                WSC_CHECK(pdb_verdict->default_checked);
            }
            const verdict* const sub_pdb_verdict { find_verdict(output, sub_pdb) };
            WSC_CHECK(sub_pdb_verdict != nullptr);
            if (sub_pdb_verdict != nullptr)
            {
                WSC_CHECK(sub_pdb_verdict->grade == confidence::high);
                WSC_CHECK(!sub_pdb_verdict->default_checked);
                WSC_CHECK(has_evidence(*sub_pdb_verdict, u8"다른 저장소 소속(sub)"));
            }
            // 분류를 빌드 트리로 골라도 마커로 확인한 트리가 아니므로 수동 파일 의심에 걸리면 M으로 내리고 해제한다.
            const verdict* const generated_verdict { find_verdict(output, generated) };
            WSC_CHECK(generated_verdict != nullptr);
            if (generated_verdict != nullptr)
            {
                WSC_CHECK(generated_verdict->grade == confidence::medium);
                WSC_CHECK(!generated_verdict->default_checked);
                WSC_CHECK(has_evidence(*generated_verdict, u8"수동 파일 의심: api.h"));
            }
            const verdict* const script_verdict { find_verdict(output, script) };
            WSC_CHECK(script_verdict != nullptr && script_verdict->grade == confidence::medium && !script_verdict->default_checked);

            classify_options generous { with_rules(rules) };
            generous.check_redownload_by_default = true;
            generous.check_medium_by_default = true;
            const classification checked { classify(result, generous, read_text_file {}) };
            WSC_CHECK(find_verdict(checked, cache) != nullptr && find_verdict(checked, cache)->default_checked);
            // 수동 파일 의심은 "검토(M)도 처음부터 체크"가 켜져 있어도 해제다. 그 설정은 이름만 맞는 후보를 위한 것이다.
            WSC_CHECK(find_verdict(checked, generated) != nullptr && !find_verdict(checked, generated)->default_checked);
            // 조건이 처음부터 체크하지 않기로 했으면 설정이 켜도 해제다.
            rules.rules[0].default_checked = false;
            const classification unchecked { classify(result, with_rules(rules), read_text_file {}) };
            WSC_CHECK(find_verdict(unchecked, logs) != nullptr && !find_verdict(unchecked, logs)->default_checked);
        }

        WSC_TEST("user rules: 같은 이름 조건은 확실 트리를 품은 바깥 폴더를 잡고, 다른 저장소 안의 같은 이름은 체크하지 않는다")
        {
            // 루트의 build는 CMake 트리(CM-01)를 품고, 서브모듈 sub 안에도 build가 있다. "build" 폴더 이름 조건을 처음부터
            // 체크로 두면 가장 바깥 후보만 남기는 규칙(spec 5.3)대로 루트 build가 안쪽 트리를 흡수한다. 같은 노드가 아니므로
            // "기본 규칙 > 정리 조건" 순서와 부딪히지 않는다. 서브모듈 안의 build는 다른 저장소 소속이라 체크하지 않는다.
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);
            tree.file(tree.directory(0, u8".git"), u8"HEAD", 10);
            const node_index build { tree.directory(0, u8"build") };
            const node_index vs2026 { tree.directory(build, u8"vs2026", cmake_tree_flags) };
            tree.file(vs2026, u8"CMakeCache.txt", 50);
            tree.file(tree.directory(vs2026, u8"CMakeFiles"), u8"main.obj", 4000);
            const node_index third_party { tree.directory(0, u8"third_party") };
            const node_index sub { tree.directory(third_party, u8"sub") };
            tree.file(sub, u8".git", 40);
            tree.file(sub, u8"CMakeLists.txt", 100);
            const node_index sub_build { tree.directory(sub, u8"build") };
            tree.file(sub_build, u8"lib.obj", 3000);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/build/vs2026"));

            // 조건이 없으면 안쪽 트리가 확실(C)로 체크된다. 조건이 그 트리를 잃게 하지 않는지 아래에서 본다.
            const classification plain { classify(result, classify_options {}, files.reader()) };
            const verdict* const tree_verdict { find_verdict(plain, vs2026) };
            WSC_CHECK(tree_verdict != nullptr && tree_verdict->rule_id == u8"CM-01" && tree_verdict->grade == confidence::certain);
            WSC_CHECK(tree_verdict != nullptr && tree_verdict->default_checked);

            user_rule_set rules {};
            rules.rules.push_back(make_rule(u8"US-1", user_match_kind::folder_name, u8"build"));
            const classification output { classify(result, with_rules(rules), files.reader()) };
            check_invariants(result, output, rules);

            const verdict* const outer { find_verdict(output, build) };
            WSC_CHECK(outer != nullptr);
            if (outer != nullptr)
            {
                WSC_CHECK(outer->rule_id == u8"US-1");
                WSC_CHECK(outer->default_checked);
                WSC_CHECK(!outer->handwritten_suspect);
            }
            WSC_CHECK(find_verdict(output, vs2026) == nullptr);

            const verdict* const inner { find_verdict(output, sub_build) };
            WSC_CHECK(inner != nullptr);
            if (inner != nullptr)
            {
                WSC_CHECK(inner->rule_id == u8"US-1");
                WSC_CHECK(!inner->default_checked);
                WSC_CHECK(has_evidence(*inner, u8"다른 저장소 소속(sub)"));
            }
            const verdict* const boundary { find_verdict(output, sub) };
            WSC_CHECK(boundary != nullptr && boundary->rule_id == u8"PR-02");
        }

        WSC_TEST("user rules: 작업 영역 루트 자신은 조건·예외가 잡지 않는다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            const node_index out { tree.directory(0, u8"out") };
            tree.file(out, u8"x.bin", 300);
            const scan_result result { tree.build() };

            user_rule_set rules {};
            rules.rules.push_back(make_rule(u8"US-1", user_match_kind::relative_path, u8"**"));
            rules.rules.push_back(make_rule(u8"US-2", user_match_kind::folder_name, u8"proj"));
            const classification output { classify(result, with_rules(rules), read_text_file {}) };
            check_invariants(result, output, rules);
            WSC_CHECK(find_verdict(output, 0) == nullptr);
            const verdict* const out_verdict { find_verdict(output, out) };
            WSC_CHECK(out_verdict != nullptr && out_verdict->rule_id == u8"US-1");
        }

        WSC_TEST("user rules: CM-01을 끄면 트리를 없는 것으로 보고 안을 이어서 판정한다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index tree_root { tree.directory(0, u8"cmake-out", cmake_tree_flags) };
            tree.file(tree_root, u8"CMakeCache.txt", 50);
            const node_index deps { tree.directory(tree_root, u8"_deps") };
            tree.file(tree.directory(deps, u8"fmt-src"), u8"format.cc", 900);
            const node_index debug { tree.directory(tree_root, u8"Debug", node_flag::has_msbuild_marker) };
            tree.file(debug, u8"app.exe", 3000);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\cmake-out\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/cmake-out"));
            user_rule_set rules {};
            rules.disabled_rules.push_back(u8"CM-01");
            const classification output { classify(result, with_rules(rules), files.reader()) };
            check_invariants(result, output, rules);

            // 계약("끈 규칙은 없는 것으로 본다")대로 트리 행은 없고, 안의 Debug는 이름 규칙(VS-08)으로 따로 잡힌다.
            // _deps는 트리 안에서만 뜻이 있는 규칙(CM-11)이라 따로 행이 생기지 않는다.
            WSC_CHECK(find_verdict(output, tree_root) == nullptr);
            const verdict* const debug_verdict { find_verdict(output, debug) };
            WSC_CHECK(debug_verdict != nullptr);
            if (debug_verdict != nullptr)
            {
                WSC_CHECK(debug_verdict->rule_id == u8"VS-08");
                WSC_CHECK(debug_verdict->grade == confidence::high);
                WSC_CHECK(debug_verdict->default_checked);
            }
            WSC_CHECK(find_verdict(output, deps) == nullptr);
            WSC_CHECK(output.node_classes[deps] == display_class::other);
        }

        // 판정을 모두 체크해 만든 계획이다. 사람이 표에서 손으로 체크하는 길이다.
        [[nodiscard]] delete_plan plan_everything(const scan_result& result, const classification& output)
        {
            std::vector<std::size_t> everything {};
            for (std::size_t position { 0 }; position < output.verdicts.size(); ++position)
            {
                if (output.verdicts[position].grade != confidence::protected_)
                    everything.push_back(position);
            }
            return make_delete_plan(result, output, everything);
        }

        [[nodiscard]] bool plan_touches(const scan_result& result, const delete_plan& plan, const node_index node)
        {
            return std::any_of(plan.items.begin(), plan.items.end(), [&](const delete_item& item)
            {
                return is_ancestor_or_self(result, item.node, node);
            });
        }

        WSC_TEST("user rules: 넓은 패턴은 손으로 관리하는 파일을 품은 폴더를 설정과 상관없이 처음부터 체크하지 않는다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists | node_flag::has_handwritten_file);
            const node_index lists { tree.file(0, u8"CMakeLists.txt", 100) };
            const node_index src { tree.directory(0, u8"src", node_flag::has_handwritten_file) };
            const node_index main_file { tree.file(src, u8"main.cpp", 300) };
            // 최상위에는 파일이 없고 한 단계 아래에 프로젝트가 있다.
            const node_index libs { tree.directory(0, u8"libs") };
            const node_index foo { tree.directory(libs, u8"foo", node_flag::has_cmake_lists | node_flag::has_handwritten_file) };
            tree.file(foo, u8"CMakeLists.txt", 100);
            tree.file(foo, u8"foo.cpp", 500);
            const node_index apps { tree.directory(0, u8"apps") };
            const node_index app { tree.directory(apps, u8"a") };
            tree.file(tree.directory(app, u8"src", node_flag::has_handwritten_file), u8"x.cpp", 200);
            const node_index settings { tree.directory(0, u8".vscode") };
            const node_index settings_file { tree.file(settings, u8"settings.json", 50) };
            // 스캐너가 파일 노드를 남기지 않은 폴더는 플래그로 본다.
            const node_index vendor { tree.directory(0, u8"vendor") };
            tree.directory(vendor, u8"core", node_flag::has_cmake_lists);
            const node_index data { tree.directory(0, u8"data") };
            const node_index big { tree.file(data, u8"big.bin", 9000) };
            const scan_result result { tree.build() };

            struct wide_case
            {
                user_match_kind kind {};
                std::u8string_view pattern {};
            };
            constexpr wide_case cases[] {
                { user_match_kind::folder_name, u8"*" }
                , { user_match_kind::relative_path, u8"**" }
                , { user_match_kind::contains_file, u8"*" }
                , { user_match_kind::relative_path, u8"*\\*" }
                , { user_match_kind::file_name, u8"*" }
            };
            for (const wide_case& item : cases)
            {
                for (const bool medium : { false, true })
                {
                    user_rule_set rules {};
                    rules.rules.push_back(make_rule(u8"US-1", item.kind, item.pattern, confidence::certain));
                    classify_options options { with_rules(rules) };
                    options.check_medium_by_default = medium;
                    const classification output { classify(result, options, read_text_file {}) };
                    check_invariants(result, output, rules);

                    // 프로젝트 정의 파일과 설정 폴더 안의 파일은 넓은 조건이 잡아도 후보가 아니다.
                    WSC_CHECK(find_verdict(output, lists) == nullptr);
                    WSC_CHECK(find_verdict(output, settings_file) == nullptr);
                    for (const verdict& value : output.verdicts)
                    {
                        const bool hand_managed {
                            is_ancestor_or_self(result, value.node, main_file)
                            || is_ancestor_or_self(result, value.node, foo)
                            || is_ancestor_or_self(result, value.node, app)
                            || is_ancestor_or_self(result, value.node, settings)
                            || is_ancestor_or_self(result, value.node, vendor)
                            || is_ancestor_or_self(result, src, value.node)
                            || is_ancestor_or_self(result, foo, value.node)
                            || is_ancestor_or_self(result, app, value.node)
                        };
                        if (hand_managed)
                        {
                            WSC_CHECK(!value.default_checked);
                            WSC_CHECK(value.grade != confidence::certain && value.grade != confidence::high);
                        }
                    }
                    // 손으로 관리하는 것이 없는 폴더·파일은 조건대로 체크한다.
                    const verdict* const data_verdict { find_verdict(output, item.kind == user_match_kind::file_name || item.pattern == u8"*\\*" ? big : data) };
                    WSC_CHECK(data_verdict != nullptr && data_verdict->default_checked);

                    std::vector<std::size_t> checked {};
                    for (std::size_t position { 0 }; position < output.verdicts.size(); ++position)
                    {
                        if (output.verdicts[position].default_checked)
                            checked.push_back(position);
                    }
                    const delete_plan plan { make_delete_plan(result, output, checked) };
                    for (const node_index kept : { lists, main_file, foo, app, settings, vendor })
                        WSC_CHECK(!plan_touches(result, plan, kept));
                }
            }

            // 근거에 깊은 곳의 파일을 적는다.
            user_rule_set rules {};
            rules.rules.push_back(make_rule(u8"US-1", user_match_kind::folder_name, u8"*"));
            const classification output { classify(result, with_rules(rules), read_text_file {}) };
            const verdict* const libs_verdict { find_verdict(output, libs) };
            WSC_CHECK(libs_verdict != nullptr && has_evidence(*libs_verdict, u8"수동 파일 의심(하위): "));
            WSC_CHECK(libs_verdict != nullptr && has_evidence(*libs_verdict, u8"foo\\CMakeLists.txt"));
            WSC_CHECK(libs_verdict != nullptr && has_evidence(*libs_verdict, u8"foo\\foo.cpp"));
            const verdict* const vendor_verdict { find_verdict(output, vendor) };
            WSC_CHECK(vendor_verdict != nullptr && has_evidence(*vendor_verdict, u8"수동 파일 의심(하위): core"));
            const verdict* const settings_verdict { find_verdict(output, settings) };
            WSC_CHECK(settings_verdict != nullptr && has_evidence(*settings_verdict, u8"사람이 관리하는 설정 폴더(.vscode)"));
        }

        WSC_TEST("user rules: 조건이 흡수한 빌드 트리의 소스 루트가 후보 밖이어도 PR-07로 지킨다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);
            const node_index build { tree.directory(0, u8"build") };
            const node_index gen_tree { tree.directory(build, u8"gen", cmake_tree_flags) };
            tree.file(gen_tree, u8"CMakeCache.txt", 50);
            tree.file(gen_tree, u8"gen.exe", 3000);
            // tools 바로 아래에는 파일이 없어 최상위 수동 파일 검사로는 걸리지 않는다.
            const node_index tools { tree.directory(0, u8"tools") };
            const node_index gen_source { tree.directory(tools, u8"gen", node_flag::has_cmake_lists | node_flag::has_handwritten_file) };
            tree.file(gen_source, u8"CMakeLists.txt", 100);
            const node_index gen_code { tree.file(gen_source, u8"gen.cpp", 400) };
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\build\\gen\\CMakeCache.txt", make_cache("C:/ws/proj/tools/gen", "C:/ws/proj/build/gen"));
            user_rule_set rules {};
            rules.rules.push_back(make_rule(u8"US-1", user_match_kind::folder_name, u8"build"));
            rules.rules.push_back(make_rule(u8"US-2", user_match_kind::folder_name, u8"tools"));
            const classification output { classify(result, with_rules(rules), files.reader()) };
            check_invariants(result, output, rules);

            const verdict* const build_verdict { find_verdict(output, build) };
            WSC_CHECK(build_verdict != nullptr && build_verdict->rule_id == u8"US-1" && build_verdict->default_checked);
            const verdict* const source_verdict { find_verdict(output, gen_source) };
            WSC_CHECK(source_verdict != nullptr && source_verdict->rule_id == u8"PR-07");
            const verdict* const tools_verdict { find_verdict(output, tools) };
            WSC_CHECK(tools_verdict != nullptr);
            if (tools_verdict != nullptr)
            {
                WSC_CHECK(tools_verdict->unit == delete_unit_kind::none);
                WSC_CHECK(!tools_verdict->default_checked);
                WSC_CHECK(has_evidence(*tools_verdict, u8"소스 루트 포함(gen)"));
            }
            // 손으로 모두 체크해도 소스는 계획에 들지 않는다.
            const delete_plan plan { plan_everything(result, output) };
            WSC_CHECK(!plan_touches(result, plan, gen_code));
            WSC_CHECK(plan_touches(result, plan, gen_tree));
        }

        WSC_TEST("user rules: 범위를 둔 예외는 그 작업 영역의 상위·하위 폴더를 열어도 지킨다")
        {
            // 범위 작업 영역 C:\ws\alpha 안에 빌드 트리와 예외 폴더가 있다. alpha에는 .git이 없어 상위를 열면 트리가 처음부터 체크된다.
            const auto build_alpha {
                [](tree_builder& tree, const node_index alpha, node_index& vs2026, node_index& keep)
                {
                    const node_index build { tree.directory(alpha, u8"build") };
                    vs2026 = tree.directory(build, u8"vs2026", cmake_tree_flags);
                    tree.file(vs2026, u8"CMakeCache.txt", 50);
                    tree.file(tree.directory(vs2026, u8"bin"), u8"app.exe", 3000);
                    keep = tree.directory(vs2026, u8"keep");
                    tree.file(keep, u8"important.txt", 500);
                }
            };
            fake_files files {};
            files.add(L"C:\\ws\\alpha\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/alpha", "C:/ws/alpha/build/vs2026"));
            files.add(L"C:\\ws\\beta\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/beta", "C:/ws/beta/build/vs2026"));

            tree_builder parent { L"C:\\ws" };
            const node_index alpha { parent.directory(0, u8"alpha", node_flag::has_cmake_lists) };
            parent.file(alpha, u8"CMakeLists.txt", 100);
            node_index alpha_tree { no_node };
            node_index alpha_keep { no_node };
            build_alpha(parent, alpha, alpha_tree, alpha_keep);
            const node_index beta { parent.directory(0, u8"beta", node_flag::has_cmake_lists) };
            parent.file(beta, u8"CMakeLists.txt", 100);
            node_index beta_tree { no_node };
            node_index beta_keep { no_node };
            build_alpha(parent, beta, beta_tree, beta_keep);
            const scan_result parent_result { parent.build() };

            user_rule_set scoped {};
            user_exclusion keep_rule { make_exclusion(u8"EX-1", user_match_kind::relative_path, u8"build\\vs2026\\keep") };
            keep_rule.workspace = u8"C:\\ws\\alpha";
            scoped.exclusions.push_back(keep_rule);
            for (const open_mode mode : { open_mode::workspace, open_mode::folder_of_workspaces })
            {
                classify_options options { with_rules(scoped) };
                options.mode = mode;
                const classification output { classify(parent_result, options, files.reader()) };
                check_invariants(parent_result, output, scoped);
                const verdict* const keep_verdict { find_verdict(output, alpha_keep) };
                WSC_CHECK(keep_verdict != nullptr && keep_verdict->rule_id == u8"EX-1");
                // 범위 밖 이웃 작업 영역에는 번지지 않는다.
                WSC_CHECK(find_verdict(output, beta_keep) == nullptr);
                const delete_plan plan { plan_everything(parent_result, output) };
                WSC_CHECK(!plan_touches(parent_result, plan, alpha_keep));
                WSC_CHECK(plan_touches(parent_result, plan, beta_keep));
            }

            // 범위가 빈 상대 경로 예외도 상위를 열면 안쪽 작업 영역 루트(바로 아래 CMakeLists.txt) 기준으로 맞춘다.
            user_rule_set global {};
            global.exclusions.push_back(make_exclusion(u8"EX-1", user_match_kind::relative_path, u8"build\\vs2026\\keep"));
            const classification global_output { classify(parent_result, with_rules(global), files.reader()) };
            check_invariants(parent_result, global_output, global);
            WSC_CHECK(find_verdict(global_output, alpha_keep) != nullptr);
            WSC_CHECK(find_verdict(global_output, beta_keep) != nullptr);

            // 절대 경로로 적은 예외는 그 경로만 지킨다.
            user_rule_set absolute {};
            absolute.exclusions.push_back(make_exclusion(u8"EX-1", user_match_kind::relative_path, u8"c:/WS/alpha/build/vs2026/keep/"));
            const classification absolute_output { classify(parent_result, with_rules(absolute), files.reader()) };
            check_invariants(parent_result, absolute_output, absolute);
            WSC_CHECK(find_verdict(absolute_output, alpha_keep) != nullptr);
            WSC_CHECK(find_verdict(absolute_output, beta_keep) == nullptr);

            // 작업 영역의 하위 폴더(build)를 열어도 범위 작업 영역 기준 경로로 맞춘다.
            tree_builder inner { L"C:\\ws\\alpha\\build" };
            const node_index inner_tree { inner.directory(0, u8"vs2026", cmake_tree_flags) };
            inner.file(inner_tree, u8"CMakeCache.txt", 50);
            inner.file(inner.directory(inner_tree, u8"bin"), u8"app.exe", 3000);
            const node_index inner_keep { inner.directory(inner_tree, u8"keep") };
            inner.file(inner_keep, u8"important.txt", 500);
            const scan_result inner_result { inner.build() };
            const classification inner_output { classify(inner_result, with_rules(scoped), files.reader()) };
            check_invariants(inner_result, inner_output, scoped);
            WSC_CHECK(find_verdict(inner_output, inner_keep) != nullptr);
            WSC_CHECK(!plan_touches(inner_result, plan_everything(inner_result, inner_output), inner_keep));

            // 예외 폴더 자신을 열면 안의 모든 것이 보호다.
            tree_builder kept { L"C:\\ws\\alpha\\build\\vs2026\\keep" };
            const node_index kept_file { kept.file(0, u8"important.txt", 500) };
            const scan_result kept_result { kept.build() };
            user_rule_set by_name {};
            user_exclusion name_rule { make_exclusion(u8"EX-1", user_match_kind::folder_name, u8"keep") };
            name_rule.workspace = u8"C:\\ws\\alpha";
            by_name.exclusions.push_back(name_rule);
            by_name.rules.push_back(make_rule(u8"US-1", user_match_kind::file_name, u8"*.txt"));
            for (const user_rule_set& rules : { scoped, by_name })
            {
                user_rule_set with_candidate { rules };
                with_candidate.rules = by_name.rules;
                const classification kept_output { classify(kept_result, with_rules(with_candidate), files.reader()) };
                check_invariants(kept_result, kept_output, with_candidate);
                const verdict* const value { find_verdict(kept_output, kept_file) };
                WSC_CHECK(value != nullptr && value->rule_id == u8"EX-1");
            }
        }

        WSC_TEST("규칙 묶음 비교: 값이 같으면 같고, 순서·메모·켜짐이 달라도 다르다")
        {
            user_rule_set a {};
            a.rules.push_back(make_rule(u8"US-1", user_match_kind::folder_name, u8"gen"));
            a.rules.push_back(make_rule(u8"US-2", user_match_kind::file_name, u8"*.pdb"));
            user_exclusion exclusion {};
            exclusion.id = u8"EX-1";
            exclusion.pattern = u8"keep";
            a.exclusions.push_back(exclusion);
            a.disabled_rules.push_back(u8"OT-09");
            user_rule_set b { a };
            WSC_CHECK(a == b);

            // 같은 곳에 맞는 조건은 위에 있는 것이 이기므로 순서도 값이다.
            std::swap(b.rules[0], b.rules[1]);
            WSC_CHECK(a != b);
            b = a;
            b.exclusions[0].note = u8"손으로 받은 SDK";
            WSC_CHECK(a != b);
            b = a;
            b.rules[1].enabled = false;
            WSC_CHECK(a != b);
            b = a;
            b.disabled_rules.clear();
            WSC_CHECK(a != b);

            // 판정 옵션도 값으로 견준다(다시 판정할지를 정한다).
            classify_options left {};
            left.user_rules = a;
            classify_options right { left };
            WSC_CHECK(left == right);
            right.mode = open_mode::folder_of_workspaces;
            WSC_CHECK(left != right);
            right = left;
            right.check_medium_by_default = true;
            WSC_CHECK(left != right);
        }
    }
}