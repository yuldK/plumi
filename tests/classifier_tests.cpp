#include "classifier_test_tree.h"
#include "test_support.h"

#include "domain/artifact_model.h"
#include "domain/classifier.h"
#include "domain/cmake_cache.h"
#include "domain/scan_model.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <stop_token>
#include <string>
#include <thread>
#include <string_view>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        using namespace classifier_test;

        WSC_TEST("cmake_cache: 주석·빈 줄·CRLF·BOM·따옴표 키를 푼다")
        {
            const std::string text {
                "\xEF\xBB\xBF# comment\r\n"
                "// help text\r\n"
                "\r\n"
                "   \t\r\n"
                "CMAKE_HOME_DIRECTORY:INTERNAL=S:/Lusain/cyella\r\n"
                "\"WEIRD:KEY\":STRING=a=b\n"
                "NO_TYPE=plain value  \r\n"
                "QUOTED:STRING=' spaced '\r\n"
                "EMPTY:STRING=\r\n"
                "garbage line without separators\r\n"
                "  LEADING:BOOL=ON"
            };
            const cmake_cache cache { parse_cmake_cache(text) };
            WSC_CHECK_EQ(std::size_t { 6 }, cache.entries.size());
            WSC_CHECK(cache.find("CMAKE_HOME_DIRECTORY") == std::optional<std::string_view> { "S:/Lusain/cyella" });
            WSC_CHECK_EQ(std::string { "INTERNAL" }, cache.entries[0].type);
            WSC_CHECK(cache.find("WEIRD:KEY") == std::optional<std::string_view> { "a=b" });
            WSC_CHECK(cache.find("NO_TYPE") == std::optional<std::string_view> { "plain value" });
            WSC_CHECK(cache.find("QUOTED") == std::optional<std::string_view> { " spaced " });
            WSC_CHECK(cache.find("EMPTY") == std::optional<std::string_view> { "" });
            WSC_CHECK(cache.find("LEADING") == std::optional<std::string_view> { "ON" });
            WSC_CHECK(!cache.find("cmake_home_directory").has_value());
            WSC_CHECK(parse_cmake_cache("").entries.empty());
        }

        WSC_TEST("cmake_cache: 실제 cyella CMakeCache.txt의 네 키")
        {
            // 읽기만 한다. 없는 PC에서는 검사를 건너뛴다.
            std::ifstream stream { "S:\\Lusain\\cyella\\build\\vs2026\\CMakeCache.txt", std::ios::binary };
            if (!stream)
            {
                std::fprintf(stdout, "  (cyella CMakeCache.txt 없음 — 건너뜀)\n");
                return;
            }
            const std::string text { std::istreambuf_iterator<char> { stream }, std::istreambuf_iterator<char> {} };
            const cmake_cache cache { parse_cmake_cache(text) };
            WSC_CHECK(cache.entries.size() > 100);

            const std::optional<std::string_view> home { cache.find("CMAKE_HOME_DIRECTORY") };
            const std::optional<std::string_view> directory { cache.find("CMAKE_CACHEFILE_DIR") };
            const std::optional<std::string_view> generator { cache.find("CMAKE_GENERATOR") };
            const std::optional<std::string_view> prefix { cache.find("CMAKE_INSTALL_PREFIX") };
            WSC_CHECK(home.has_value());
            WSC_CHECK(directory.has_value());
            WSC_CHECK(generator.has_value());
            WSC_CHECK(prefix.has_value());
            if (home && directory && generator && prefix)
            {
                const std::wstring home_path { home->begin(), home->end() };
                const std::wstring directory_path { directory->begin(), directory->end() };
                const std::wstring prefix_path { prefix->begin(), prefix->end() };
                WSC_CHECK(same_path(home_path, L"S:\\Lusain\\cyella"));
                // 캐시에는 소문자 드라이브(s:/…)로 적혀 있다.
                WSC_CHECK(same_path(directory_path, L"S:\\Lusain\\cyella\\build\\vs2026"));
                WSC_CHECK(generator->starts_with("Visual Studio"));
                WSC_CHECK(same_path(prefix_path, L"S:\\Lusain\\cyella\\bin"));
            }
        }

        WSC_TEST("same_path·is_path_under: 구분자·대소문자·끝 구분자·드라이브")
        {
            WSC_CHECK(same_path(L"s:/Lusain/cyella/build/vs2026", L"S:\\Lusain\\cyella\\build\\vs2026"));
            WSC_CHECK(same_path(L"C:\\Work\\", L"c:/work"));
            WSC_CHECK(same_path(L"\\\\?\\C:\\work", L"C:\\work"));
            WSC_CHECK(same_path(L"C:\\", L"c:"));
            WSC_CHECK(!same_path(L"C:\\work", L"C:\\work2"));
            WSC_CHECK(!same_path(L"C:\\work", L"D:\\work"));
            WSC_CHECK(same_path(L"C:\\Ä", L"c:\\ä"));
            WSC_CHECK(same_path(L"C:\\\u0141\u0100\u0416", L"c:\\\u0142\u0101\u0436"));
            WSC_CHECK(same_path(L"C:\\작업", L"c:/작업/"));
            WSC_CHECK(!same_path(L"C:\\\u0130", L"C:\\i"));

            WSC_CHECK(is_path_under(L"C:\\work\\build", L"c:/WORK"));
            WSC_CHECK(is_path_under(L"C:\\work", L"C:\\work\\"));
            WSC_CHECK(is_path_under(L"C:\\work\\a\\b", L"C:\\"));
            WSC_CHECK(!is_path_under(L"C:\\work2", L"C:\\work"));
            WSC_CHECK(!is_path_under(L"C:\\work", L"C:\\work\\build"));
            WSC_CHECK(!is_path_under(L"C:\\work", L""));
        }

        WSC_TEST("CM-01: 마커와 소스 루트가 맞으면 확실, CM-06 하위 마커 없는 폴더는 A")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);
            const node_index source { tree.directory(0, u8"src") };
            tree.file(source, u8"main.cpp", 300);
            const node_index build { tree.directory(0, u8"build") };
            const node_index tree_root { tree.directory(build, u8"vs2026", cmake_tree_flags | node_flag::has_handwritten_file) };
            tree.file(tree_root, u8"CMakeCache.txt", 50);
            tree.file(tree_root, u8"proj.slnx", 50);
            const node_index cmake_files { tree.directory(tree_root, u8"CMakeFiles") };
            tree.file(cmake_files, u8"big.obj", 90000);
            const node_index trial { tree.directory(build, u8"trial", node_flag::has_handwritten_file) };
            tree.file(trial, u8"flow1.ps1", 10);
            tree.file(trial, u8"shot.png", 20);
            const node_index nested_container { tree.directory(build, u8"out") };
            const node_index nested_child { tree.directory(nested_container, u8"thing") };
            tree.file(nested_child, u8"x.bin", 10);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/proj", "c:/ws/proj/build/vs2026"));
            const classification output { classify(result, classify_options { true, false }, files.reader()) };
            check_invariants(result, output);

            WSC_CHECK(output.root_is_cmake_project);
            WSC_CHECK(!output.in_source_build);
            const verdict* const tree_verdict { find_verdict(output, tree_root) };
            WSC_CHECK(tree_verdict != nullptr);
            if (tree_verdict != nullptr)
            {
                WSC_CHECK(tree_verdict->rule_id == u8"CM-01");
                WSC_CHECK(tree_verdict->grade == confidence::certain);
                WSC_CHECK(tree_verdict->cost == regen_cost::r1_rebuild);
                WSC_CHECK(tree_verdict->category == artifact_category::build_tree);
                WSC_CHECK(tree_verdict->unit == delete_unit_kind::whole);
                WSC_CHECK(tree_verdict->default_checked);
                WSC_CHECK(tree_verdict->expected_marker == u8"build\\vs2026\\CMakeCache.txt");
                WSC_CHECK(has_evidence(*tree_verdict, u8"CMakeCache.txt + CMakeFiles/"));
                WSC_CHECK(has_evidence(*tree_verdict, u8"CMAKE_HOME_DIRECTORY = C:/ws/proj"));
                WSC_CHECK(has_evidence(*tree_verdict, u8"CMAKE_CACHEFILE_DIR = c:/ws/proj/build/vs2026"));
                WSC_CHECK(has_evidence(*tree_verdict, u8"생성기 Visual Studio 18 2026"));
                WSC_CHECK(has_evidence(*tree_verdict, u8"CMAKE_INSTALL_PREFIX = C:/ws/proj/bin"));
                // 생성기가 만든 .slnx는 수동 파일로 치지 않는다.
                WSC_CHECK(!has_evidence(*tree_verdict, u8"수동 파일 의심"));
            }
            WSC_CHECK(output.node_classes[cmake_files] == display_class::certain);
            WSC_CHECK(output.node_classes[0] == display_class::other);
            WSC_CHECK(output.node_classes[source] == display_class::other);

            // build 자체는 컨테이너라 판정이 없다.
            WSC_CHECK(find_verdict(output, build) == nullptr);
            WSC_CHECK(output.node_classes[build] == display_class::other);

            const verdict* const trial_verdict { find_verdict(output, trial) };
            WSC_CHECK(trial_verdict != nullptr);
            if (trial_verdict != nullptr)
            {
                WSC_CHECK(trial_verdict->rule_id == u8"CM-06");
                WSC_CHECK(trial_verdict->grade == confidence::needs_ai);
                // M 기본 체크를 켜도 A는 해제다.
                WSC_CHECK(!trial_verdict->default_checked);
                WSC_CHECK(has_evidence(*trial_verdict, u8"수동 파일 의심: flow1.ps1"));
                WSC_CHECK(output.node_classes[trial] == display_class::review);
            }

            // build\out은 다시 컨테이너이므로 A가 아니고, 그 하위 thing이 A다.
            WSC_CHECK(find_verdict(output, nested_container) == nullptr);
            const verdict* const nested_verdict { find_verdict(output, nested_child) };
            WSC_CHECK(nested_verdict != nullptr && nested_verdict->grade == confidence::needs_ai);
        }

        WSC_TEST("CM-02: 소스 루트가 작업 영역 안에 없으면 고아 H")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index source { tree.directory(0, u8"src") };
            tree.file(source, u8"a.cpp");
            const node_index gone { tree.directory(0, u8"old-build", cmake_tree_flags) };
            tree.file(gone, u8"x.obj", 1000);
            const node_index no_lists { tree.directory(0, u8"src-build", cmake_tree_flags) };
            tree.file(no_lists, u8"y.obj", 2000);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\old-build\\CMakeCache.txt", make_cache("C:/ws/proj/gone", "C:/ws/proj/old-build"));
            files.add(L"C:\\ws\\proj\\src-build\\CMakeCache.txt", make_cache("C:/ws/proj/src", "C:/ws/proj/src-build"));
            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);

            for (const node_index index : { gone, no_lists })
            {
                const verdict* const value { find_verdict(output, index) };
                WSC_CHECK(value != nullptr);
                if (value == nullptr)
                    continue;
                WSC_CHECK(value->rule_id == u8"CM-02");
                WSC_CHECK(value->grade == confidence::high);
                WSC_CHECK(value->default_checked);
                WSC_CHECK(has_evidence(*value, u8"고아"));
            }
        }

        WSC_TEST("CM-03: CMAKE_CACHEFILE_DIR이 실제 위치와 다르면 M, 설정으로 기본 체크")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index copied { tree.directory(0, u8"build-copy", cmake_tree_flags) };
            tree.file(copied, u8"x.obj", 1000);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\build-copy\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/elsewhere/build"));

            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);
            const verdict* const value { find_verdict(output, copied) };
            WSC_CHECK(value != nullptr);
            if (value != nullptr)
            {
                WSC_CHECK(value->rule_id == u8"CM-03");
                WSC_CHECK(value->grade == confidence::medium);
                WSC_CHECK(!value->default_checked);
                WSC_CHECK(output.node_classes[copied] == display_class::review);
            }

            const classification checked { classify(result, classify_options { true, false }, files.reader()) };
            const verdict* const checked_value { find_verdict(checked, copied) };
            WSC_CHECK(checked_value != nullptr && checked_value->default_checked);

            // 캐시를 못 읽으면 위치를 확인할 수 없으므로 C가 될 수 없다.
            const classification unreadable { classify(result, {}, read_text_file {}) };
            const verdict* const unreadable_value { find_verdict(unreadable, copied) };
            WSC_CHECK(unreadable_value != nullptr && unreadable_value->grade == confidence::medium);
        }

        WSC_TEST("CM-04: 루트의 CMakeCache는 인소스 빌드, 루트는 P이고 자기 칸만 칠한다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists | cmake_tree_flags);
            const node_index source { tree.directory(0, u8"src") };
            tree.file(source, u8"a.cpp");
            // 하위 프로젝트를 제자리에서 구성한 경우도 폴더를 막는다.
            const node_index nested { tree.directory(0, u8"third", cmake_tree_flags | node_flag::has_cmake_lists) };
            const node_index nested_debug { tree.directory(nested, u8"__pycache__") };
            tree.file(nested_debug, u8"m.pyc", 10);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj"));
            files.add(L"C:\\ws\\proj\\third\\CMakeCache.txt", make_cache("C:/ws/proj/third", "C:/ws/proj/third"));
            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);

            WSC_CHECK(output.in_source_build);
            const verdict* const root_verdict { find_verdict(output, 0) };
            WSC_CHECK(root_verdict != nullptr);
            if (root_verdict != nullptr)
            {
                WSC_CHECK(root_verdict->rule_id == u8"CM-04");
                WSC_CHECK(root_verdict->grade == confidence::protected_);
                WSC_CHECK(root_verdict->unit == delete_unit_kind::none);
            }
            WSC_CHECK(output.node_classes[0] == display_class::protected_);
            WSC_CHECK(output.node_classes[source] == display_class::other);

            const verdict* const nested_verdict { find_verdict(output, nested) };
            WSC_CHECK(nested_verdict != nullptr && nested_verdict->rule_id == u8"CM-04" && !nested_verdict->default_checked);
            // P는 안쪽 판정을 막지 않는다.
            const verdict* const inner { find_verdict(output, nested_debug) };
            WSC_CHECK(inner != nullptr && inner->rule_id == u8"OT-09");
        }

        WSC_TEST("CM-04·PR-07: 불완전하거나 이동한 캐시도 인소스와 다른 후보 안의 소스를 지킨다")
        {
            tree_builder tree { L"C:\\ws" };
            tree.set_flags(0, node_flag::has_cmake_cache);
            const node_index root_source { tree.directory(0, u8"ipch") };
            const node_index missing_files { tree.directory(0, u8"partial", node_flag::has_cmake_cache) };
            const node_index moved { tree.directory(0, u8"moved", cmake_tree_flags) };
            const node_index moved_source { tree.directory(moved, u8"Debug", node_flag::has_msbuild_marker) };
            const node_index unreadable { tree.directory(0, u8"unreadable", cmake_tree_flags | node_flag::has_cmake_lists) };
            tree.file(unreadable, u8"CMakeLists.txt");
            const node_index sibling { tree.directory(0, u8"Release", node_flag::has_msbuild_marker) };
            tree.directory(0, u8"stale", cmake_tree_flags);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\CMakeCache.txt", make_cache("C:/ws/ipch", "C:/ws"));
            files.add(L"C:\\ws\\partial\\CMakeCache.txt", make_cache("C:/ws/partial", "C:/ws/partial"));
            files.add(L"C:\\ws\\moved\\CMakeCache.txt", make_cache("C:/ws/moved/Debug", "D:/old"));
            files.add(L"C:\\ws\\stale\\CMakeCache.txt", make_cache("C:/ws/Release", "D:/old"));
            classify_options options {};
            options.check_medium_by_default = true;
            options.user_rules.disabled_rules.push_back(u8"CM-07");
            const classification output { classify(result, options, files.reader()) };
            check_invariants(result, output, options.user_rules);
            for (const node_index index : { missing_files, moved, unreadable })
            {
                const verdict* const value { find_verdict(output, index) };
                WSC_CHECK(value != nullptr && value->rule_id == u8"CM-04");
            }
            for (const node_index index : { root_source, moved_source, sibling })
            {
                const verdict* const value { find_verdict(output, index) };
                WSC_CHECK(value != nullptr && value->rule_id == u8"PR-07");
            }
        }

        WSC_TEST("마커가 링크나 클라우드 파일이면 설치 위치·트리·다른 저장소 판정에서 내용을 읽지 않는다")
        {
            tree_builder tree { L"C:\\ws" };
            const node_index build { tree.directory(0, u8"build", cmake_tree_flags) };
            const node_index marker { tree.file(build, u8"CMakeCache.txt") };
            const node_index repo { tree.directory(0, u8"sub") };
            const node_index git { tree.file(repo, u8".git") };
            for (const std::uint32_t flag : { node_flag::reparse_point, node_flag::cloud_placeholder })
            {
                scan_result result { tree.build() };
                result.nodes[marker].flags |= flag;
                result.nodes[git].flags |= flag;
                std::size_t reads { 0 };
                const classification output {
                    classify(result, {}, [&](const std::wstring&) -> std::optional<std::string>
                    {
                        ++reads;
                        return std::nullopt;
                    })
                };
                check_invariants(result, output);
                WSC_CHECK_EQ(std::size_t { 0 }, reads);
                const verdict* const value { find_verdict(output, build) };
                WSC_CHECK(value != nullptr && !value->default_checked && value->grade != confidence::certain);
            }
        }

        WSC_TEST("CM-01: 소스 루트가 작업 영역 밖이면 H·기본 해제")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            const node_index outside { tree.directory(0, u8"foreign-build", cmake_tree_flags) };
            tree.file(outside, u8"x.obj", 1000);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\foreign-build\\CMakeCache.txt", make_cache("D:/other", "C:/ws/proj/foreign-build"));
            files.add(L"D:\\other\\CMakeLists.txt", "project(x)");
            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);
            const verdict* const value { find_verdict(output, outside) };
            WSC_CHECK(value != nullptr);
            if (value != nullptr)
            {
                WSC_CHECK(value->rule_id == u8"CM-01");
                WSC_CHECK(value->grade == confidence::high);
                WSC_CHECK(!value->default_checked);
                WSC_CHECK(has_evidence(*value, u8"다른 저장소 소속(D:/other)"));
            }
            WSC_CHECK(!output.root_is_cmake_project);
        }

        WSC_TEST("VS-03: .vs는 사용자 설정이 없으면 H, 있으면 M, 잠금 경고")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            const node_index plain { tree.directory(0, u8".vs") };
            const node_index plain_inner { tree.directory(plain, u8"v17") };
            const node_index ipch { tree.directory(plain_inner, u8"ipch") };
            tree.file(ipch, u8"a.ipch", 5000);
            const node_index sub { tree.directory(0, u8"sub") };
            const node_index configured { tree.directory(sub, u8".VS") };
            const node_index configured_inner { tree.directory(configured, u8"proj", node_flag::has_vs_user_settings) };
            tree.file(configured_inner, u8"x.db", 100);
            const scan_result result { tree.build() };

            const classification output { classify(result, {}, read_text_file {}) };
            check_invariants(result, output);

            const verdict* const plain_verdict { find_verdict(output, plain) };
            WSC_CHECK(plain_verdict != nullptr);
            if (plain_verdict != nullptr)
            {
                WSC_CHECK(plain_verdict->rule_id == u8"VS-03");
                WSC_CHECK(plain_verdict->grade == confidence::high);
                WSC_CHECK(plain_verdict->cost == regen_cost::r0_instant);
                WSC_CHECK(plain_verdict->category == artifact_category::ide_cache);
                WSC_CHECK(plain_verdict->default_checked);
                WSC_CHECK(has_evidence(*plain_verdict, u8"Visual Studio가 열려 있으면 잠겨 실패할 수 있습니다"));
                // 안쪽 ipch는 따로 행이 되지 않고 근거로 흡수된다.
                WSC_CHECK(has_evidence(*plain_verdict, u8"포함: v17\\ipch (VS-04)"));
            }
            WSC_CHECK(find_verdict(output, ipch) == nullptr);
            WSC_CHECK(output.node_classes[ipch] == display_class::candidate);

            const verdict* const configured_verdict { find_verdict(output, configured) };
            WSC_CHECK(configured_verdict != nullptr);
            if (configured_verdict != nullptr)
            {
                WSC_CHECK(configured_verdict->grade == confidence::medium);
                WSC_CHECK(!configured_verdict->default_checked);
                WSC_CHECK(has_evidence(*configured_verdict, u8"Visual Studio가 열려 있으면 잠겨 실패할 수 있습니다"));
            }
        }

        WSC_TEST("VS-07/08·VS-04·OT-09: 출력 폴더는 MSBuild 마커로 H/M")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            const node_index x64 { tree.directory(0, u8"x64") };
            const node_index debug { tree.directory(x64, u8"Debug", node_flag::has_msbuild_marker) };
            tree.file(debug, u8"app.exe", 3000);
            const node_index release { tree.directory(x64, u8"Release") };
            tree.file(release, u8"app.exe", 2000);
            const node_index project { tree.directory(0, u8"app") };
            const node_index bare { tree.directory(project, u8"release", node_flag::has_msbuild_marker) };
            tree.file(bare, u8"a.obj", 1000);
            const node_index ipch { tree.directory(0, u8"ipch") };
            tree.file(ipch, u8"x.ipch", 500);
            const node_index pycache { tree.directory(0, u8"__pycache__") };
            tree.file(pycache, u8"m.pyc", 10);
            const scan_result result { tree.build() };

            const classification output { classify(result, {}, read_text_file {}) };
            check_invariants(result, output);

            const verdict* const debug_verdict { find_verdict(output, debug) };
            WSC_CHECK(debug_verdict != nullptr && debug_verdict->rule_id == u8"VS-07" && debug_verdict->grade == confidence::high && debug_verdict->default_checked);
            const verdict* const release_verdict { find_verdict(output, release) };
            WSC_CHECK(release_verdict != nullptr && release_verdict->rule_id == u8"VS-07" && release_verdict->grade == confidence::medium && !release_verdict->default_checked);
            const verdict* const bare_verdict { find_verdict(output, bare) };
            WSC_CHECK(bare_verdict != nullptr && bare_verdict->rule_id == u8"VS-08" && bare_verdict->grade == confidence::high);
            WSC_CHECK(find_verdict(output, x64) == nullptr);
            const verdict* const ipch_verdict { find_verdict(output, ipch) };
            WSC_CHECK(ipch_verdict != nullptr && ipch_verdict->rule_id == u8"VS-04" && ipch_verdict->grade == confidence::high);
            const verdict* const pycache_verdict { find_verdict(output, pycache) };
            WSC_CHECK(pycache_verdict != nullptr && pycache_verdict->rule_id == u8"OT-09" && pycache_verdict->cost == regen_cost::r0_instant);
        }

        WSC_TEST("OT-08: 형제 .json이 있는 *-prep·*-prep-archives는 H·R2·기본 해제")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            const node_index third { tree.directory(0, u8"third_party") };
            const node_index prep { tree.directory(third, u8"skia-prep") };
            tree.file(prep, u8"skia.lib", 9000);
            // 실제 skia-prep에도 NOTICE.md, webview2-prep에는 .h가 있다. 패키지라 강등하지 않아야 한다.
            tree.file(prep, u8"NOTICE.md", 10);
            tree.file(prep, u8"WebView2.h", 10);
            const node_index archives { tree.directory(third, u8"skia-prep-archives") };
            tree.file(archives, u8"skia.zip", 7000);
            tree.file(third, u8"skia-prep.json", 10);
            tree.file(third, u8"game-activity-prep.json", 10);
            const node_index no_pin { tree.directory(third, u8"webview2-prep") };
            tree.file(no_pin, u8"x.dll", 10);
            const scan_result result { tree.build() };

            const classification output { classify(result, {}, read_text_file {}) };
            check_invariants(result, output);
            for (const node_index index : { prep, archives })
            {
                const verdict* const value { find_verdict(output, index) };
                WSC_CHECK(value != nullptr);
                if (value == nullptr)
                    continue;
                WSC_CHECK(value->rule_id == u8"OT-08");
                WSC_CHECK(value->grade == confidence::high);
                WSC_CHECK(value->cost == regen_cost::r2_redownload);
                WSC_CHECK(value->category == artifact_category::dependency_cache);
                WSC_CHECK(!value->default_checked);
                WSC_CHECK(has_evidence(*value, u8"패키지 스크립트로 다시 받습니다"));
                WSC_CHECK(output.node_classes[index] == display_class::dependency);
            }
            WSC_CHECK(find_verdict(output, no_pin) == nullptr);
            WSC_CHECK_EQ(std::size_t { 2 }, output.verdicts.size());

            const classification checked { classify(result, classify_options { false, true }, read_text_file {}) };
            const verdict* const checked_prep { find_verdict(checked, prep) };
            WSC_CHECK(checked_prep != nullptr && checked_prep->default_checked);
        }

        WSC_TEST("PR-02: 서브모듈 경계는 P, 그 안의 skia-prep·빌드 트리는 H·기본 해제")
        {
            tree_builder tree { L"C:\\ws\\cyella" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index root_git { tree.directory(0, u8".git") };
            const node_index objects { tree.directory(root_git, u8"objects") };
            tree.file(objects, u8"pack", 70000);
            const node_index third { tree.directory(0, u8"third_party") };
            const node_index luil { tree.directory(third, u8"luil", node_flag::has_cmake_lists) };
            tree.file(luil, u8".git", 50);
            const node_index luil_source { tree.directory(luil, u8"src") };
            tree.file(luil_source, u8"a.cpp", 100);
            const node_index luil_third { tree.directory(luil, u8"third_party") };
            const node_index prep { tree.directory(luil_third, u8"skia-prep") };
            tree.file(prep, u8"skia.lib", 60000);
            tree.file(luil_third, u8"skia-prep.json", 10);
            const node_index luil_build { tree.directory(luil, u8"build") };
            const node_index luil_tree { tree.directory(luil_build, u8"vs2026", cmake_tree_flags) };
            tree.file(luil_tree, u8"x.obj", 20000);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\cyella\\third_party\\luil\\.git", "gitdir: ../../.git/modules/third_party/luil\n");
            files.add(L"C:\\ws\\cyella\\third_party\\luil\\build\\vs2026\\CMakeCache.txt"
                , make_cache("C:/ws/cyella/third_party/luil", "C:/ws/cyella/third_party/luil/build/vs2026")
            );
            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);

            const verdict* const git_verdict { find_verdict(output, root_git) };
            WSC_CHECK(git_verdict != nullptr && git_verdict->rule_id == u8"PR-01" && git_verdict->grade == confidence::protected_);
            WSC_CHECK(output.node_classes[objects] == display_class::protected_);

            const verdict* const boundary { find_verdict(output, luil) };
            WSC_CHECK(boundary != nullptr);
            if (boundary != nullptr)
            {
                WSC_CHECK(boundary->rule_id == u8"PR-02");
                WSC_CHECK(boundary->git_boundary == git_boundary_kind::submodule);
                WSC_CHECK(boundary->category == artifact_category::boundary);
                WSC_CHECK(boundary->grade == confidence::protected_);
                WSC_CHECK(boundary->unit == delete_unit_kind::none);
                WSC_CHECK(has_evidence(*boundary, u8"git 서브모듈"));
            }
            WSC_CHECK(output.node_classes[luil_source] == display_class::protected_);

            const verdict* const prep_verdict { find_verdict(output, prep) };
            WSC_CHECK(prep_verdict != nullptr);
            if (prep_verdict != nullptr)
            {
                WSC_CHECK(prep_verdict->grade == confidence::high);
                WSC_CHECK(!prep_verdict->default_checked);
                WSC_CHECK(has_evidence(*prep_verdict, u8"다른 저장소 소속(luil)"));
            }
            const classification redownload { classify(result, classify_options { true, true }, files.reader()) };
            const verdict* const prep_checked { find_verdict(redownload, prep) };
            // 다른 저장소 소속은 설정과 무관하게 해제다.
            WSC_CHECK(prep_checked != nullptr && !prep_checked->default_checked);

            const verdict* const tree_verdict { find_verdict(output, luil_tree) };
            WSC_CHECK(tree_verdict != nullptr);
            if (tree_verdict != nullptr)
            {
                WSC_CHECK(tree_verdict->rule_id == u8"CM-01");
                WSC_CHECK(tree_verdict->grade == confidence::high);
                WSC_CHECK(!tree_verdict->default_checked);
                WSC_CHECK(output.node_classes[luil_tree] == display_class::candidate);
            }
        }

        WSC_TEST("PR-02: worktree 경계 안의 빌드 트리는 H, 형제 빌드 트리는 C, 실험 폴더는 A")
        {
            tree_builder tree { L"C:\\ws\\luil" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.directory(0, u8".git");
            const node_index build { tree.directory(0, u8"build") };
            const node_index video { tree.directory(build, u8"video-vs", cmake_tree_flags) };
            tree.file(video, u8"x.obj", 40000);
            const node_index worktree { tree.directory(build, u8"wt-mac", node_flag::has_cmake_lists) };
            tree.file(worktree, u8".git", 60);
            const node_index worktree_build { tree.directory(worktree, u8"build") };
            const node_index worktree_tree { tree.directory(worktree_build, u8"vs2026-tests", cmake_tree_flags) };
            tree.file(worktree_tree, u8"y.obj", 30000);
            const node_index benchmark { tree.directory(build, u8"video-benchmark", node_flag::has_handwritten_file | node_flag::has_cmake_lists) };
            tree.file(benchmark, u8"bench.cpp", 100);
            tree.file(benchmark, u8"CMakeLists.txt", 100);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\luil\\build\\wt-mac\\.git", "gitdir: C:/ws/luil/.git/worktrees/wt-mac\n");
            files.add(L"C:\\ws\\luil\\build\\video-vs\\CMakeCache.txt", make_cache("C:/ws/luil", "C:/ws/luil/build/video-vs"));
            files.add(L"C:\\ws\\luil\\build\\wt-mac\\build\\vs2026-tests\\CMakeCache.txt"
                , make_cache("C:/ws/luil/build/wt-mac", "C:/ws/luil/build/wt-mac/build/vs2026-tests")
            );
            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);

            const verdict* const video_verdict { find_verdict(output, video) };
            WSC_CHECK(video_verdict != nullptr && video_verdict->grade == confidence::certain && video_verdict->default_checked);
            const verdict* const worktree_verdict { find_verdict(output, worktree) };
            WSC_CHECK(worktree_verdict != nullptr && worktree_verdict->rule_id == u8"PR-02");
            if (worktree_verdict != nullptr)
            {
                WSC_CHECK(worktree_verdict->git_boundary == git_boundary_kind::worktree);
                WSC_CHECK(has_evidence(*worktree_verdict, u8"git worktree"));
            }
            const verdict* const inner { find_verdict(output, worktree_tree) };
            WSC_CHECK(inner != nullptr);
            if (inner != nullptr)
            {
                WSC_CHECK(inner->grade == confidence::high);
                WSC_CHECK(!inner->default_checked);
                WSC_CHECK(has_evidence(*inner, u8"다른 저장소 소속(wt-mac)"));
            }
            const verdict* const benchmark_verdict { find_verdict(output, benchmark) };
            WSC_CHECK(benchmark_verdict != nullptr && benchmark_verdict->grade == confidence::needs_ai && !benchmark_verdict->default_checked);
        }

        WSC_TEST("PR-05: 정션은 P 링크, 링크가 든 후보는 링크를 피해 나눈다")
        {
            tree_builder tree { L"C:\\ws\\app" };
            const node_index app { tree.directory(0, u8"app") };
            const node_index media { tree.link(app, u8"media") };
            tree.file(app, u8"main.cpp", 100);
            const node_index debug { tree.directory(0, u8"Debug", node_flag::has_msbuild_marker) };
            tree.file(debug, u8"a.exe", 3000);
            const node_index debug_sub { tree.directory(debug, u8"obj") };
            tree.file(debug_sub, u8"a.obj", 2000);
            const node_index debug_link { tree.link(debug_sub, u8"assets") };
            const node_index only_link_holder { tree.directory(0, u8"__pycache__") };
            const node_index lonely_link { tree.link(only_link_holder, u8"cache") };
            const scan_result result { tree.build() };

            const classification output { classify(result, {}, read_text_file {}) };
            check_invariants(result, output);

            const verdict* const media_verdict { find_verdict(output, media) };
            WSC_CHECK(media_verdict != nullptr);
            if (media_verdict != nullptr)
            {
                WSC_CHECK(media_verdict->rule_id == u8"PR-05");
                WSC_CHECK(media_verdict->category == artifact_category::link);
                WSC_CHECK(media_verdict->grade == confidence::protected_);
            }
            WSC_CHECK(output.node_classes[media] == display_class::protected_);
            WSC_CHECK(find_verdict(output, app) == nullptr);

            const verdict* const debug_verdict { find_verdict(output, debug) };
            WSC_CHECK(debug_verdict != nullptr);
            if (debug_verdict != nullptr)
            {
                WSC_CHECK(debug_verdict->unit == delete_unit_kind::split);
                WSC_CHECK(contains(debug_verdict->blockers, debug_link));
                WSC_CHECK(!contains(debug_verdict->split_units, debug_sub));
                WSC_CHECK(!contains(debug_verdict->split_units, debug_link));
                WSC_CHECK_EQ(std::size_t { 2 }, debug_verdict->split_units.size());
                WSC_CHECK(has_evidence(*debug_verdict, u8"링크 포함"));
                WSC_CHECK(debug_verdict->default_checked);
            }
            WSC_CHECK(output.node_classes[debug_link] == display_class::protected_);
            WSC_CHECK(find_verdict(output, debug_link) != nullptr);

            const verdict* const holder { find_verdict(output, only_link_holder) };
            WSC_CHECK(holder != nullptr);
            if (holder != nullptr)
            {
                WSC_CHECK(holder->unit == delete_unit_kind::none);
                WSC_CHECK(!holder->default_checked);
                WSC_CHECK(contains(holder->blockers, lonely_link));
            }
        }

        WSC_TEST("중첩 흡수: 빌드 트리 안의 _deps·하위 빌드·경계를 한 행으로 묶고 경계만 피한다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index build { tree.directory(0, u8"build") };
            const node_index tree_root { tree.directory(build, u8"vs2026", cmake_tree_flags) };
            tree.file(tree_root, u8"proj.lib", 50000);
            const node_index deps { tree.directory(tree_root, u8"_deps") };
            const node_index fmt_source { tree.directory(deps, u8"fmt-src") };
            const node_index fmt_git { tree.directory(fmt_source, u8".git") };
            tree.file(fmt_git, u8"HEAD", 10);
            tree.file(fmt_source, u8"format.cc", 900);
            const node_index fmt_subbuild { tree.directory(deps, u8"fmt-subbuild", cmake_tree_flags) };
            tree.file(fmt_subbuild, u8"CMakeCache.txt", 100);
            const node_index tools { tree.directory(tree_root, u8"tools") };
            const node_index tools_out { tree.directory(tools, u8"out") };
            tree.file(tools_out, u8"t.exe", 700);
            const node_index nested_repo { tree.directory(tools, u8"wt") };
            tree.file(nested_repo, u8".git", 10);
            tree.file(nested_repo, u8"keep.cpp", 300);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/build/vs2026"));
            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);

            const verdict* const value { find_verdict(output, tree_root) };
            WSC_CHECK(value != nullptr);
            if (value != nullptr)
            {
                WSC_CHECK(value->grade == confidence::certain);
                WSC_CHECK(value->contains_redownload);
                // R2를 품은 트리는 기본 해제다.
                WSC_CHECK(!value->default_checked);
                WSC_CHECK(has_evidence(*value, u8"포함: _deps (CM-11)"));
                WSC_CHECK(has_evidence(*value, u8"FetchContent 클론(.git 포함): _deps\\fmt-src"));
                WSC_CHECK(value->unit == delete_unit_kind::split);
                WSC_CHECK_EQ(std::size_t { 1 }, value->blockers.size());
                WSC_CHECK(contains(value->blockers, nested_repo));
                WSC_CHECK(contains(value->split_units, deps));
                WSC_CHECK(contains(value->split_units, tools_out));
                WSC_CHECK(!contains(value->split_units, tools));
                WSC_CHECK(!contains(value->split_units, nested_repo));
                WSC_CHECK(has_evidence(*value, u8"하위에 git 저장소 1개(wt)"));
                WSC_CHECK(display_class_of(*value) == display_class::certain);
            }
            WSC_CHECK(find_verdict(output, fmt_subbuild) == nullptr);
            WSC_CHECK(find_verdict(output, fmt_source) == nullptr);
            WSC_CHECK(find_verdict(output, fmt_git) == nullptr);
            WSC_CHECK(output.node_classes[fmt_subbuild] == display_class::certain);

            const verdict* const repo { find_verdict(output, nested_repo) };
            WSC_CHECK(repo != nullptr && repo->rule_id == u8"PR-02");
            WSC_CHECK(repo != nullptr && repo->git_boundary == git_boundary_kind::repository);
            WSC_CHECK(output.node_classes[nested_repo] == display_class::protected_);
            // 루트 아래 판정은 빌드 트리와 경계 둘뿐이다.
            WSC_CHECK_EQ(std::size_t { 2 }, output.verdicts.size());

            const classification redownload { classify(result, classify_options { false, true }, files.reader()) };
            const verdict* const checked { find_verdict(redownload, tree_root) };
            WSC_CHECK(checked != nullptr && checked->default_checked);
        }

        WSC_TEST("PR-02: _deps 아래 -src라도 .git이 파일이거나 빌드 트리가 불확실하면 저장소 경계로 남긴다")
        {
            tree_builder tree { L"C:\\ws" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index build { tree.directory(0, u8"out", cmake_tree_flags) };
            tree.file(build, u8"app.obj");
            const node_index deps { tree.directory(build, u8"_deps") };
            const node_index worktree { tree.directory(deps, u8"lib-src") };
            tree.file(worktree, u8".git");
            tree.file(worktree, u8"local.cpp");
            const node_index clone { tree.directory(deps, u8"other-src") };
            tree.directory(clone, u8".git");
            const scan_result result { tree.build() };
            fake_files files {};
            files.add(L"C:\\ws\\out\\CMakeCache.txt", make_cache("C:/ws", "C:/ws/out"));
            files.add(L"C:\\ws\\out\\_deps\\lib-src\\.git", "gitdir: C:/ws/.git/worktrees/lib\n");
            for (const bool verified : { false, true })
            {
                const classification output { classify(result, {}, verified ? files.reader() : read_text_file {}) };
                check_invariants(result, output);
                const verdict* const value { find_verdict(output, build) };
                WSC_CHECK(value != nullptr && value->unit == delete_unit_kind::split);
                WSC_CHECK(value != nullptr && contains(value->blockers, worktree));
                WSC_CHECK(value != nullptr && contains(value->split_units, clone) == verified);
                const verdict* const boundary { find_verdict(output, worktree) };
                WSC_CHECK(boundary != nullptr && boundary->rule_id == u8"PR-02");
            }
        }

        WSC_TEST("CM-11: 직접 지정한 로컬 소스와 빌드 트리 아래 이름만 닮은 저장소는 다운로드 대상에서 뺀다")
        {
            tree_builder tree { L"C:\\ws" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index build { tree.directory(0, u8"out", cmake_tree_flags) };
            tree.file(build, u8"app.obj");
            const node_index deps { tree.directory(build, u8"_deps") };
            const node_index local { tree.directory(deps, u8"lib-src") };
            tree.directory(local, u8".git");
            tree.file(local, u8"local.cpp");
            const node_index clone { tree.directory(deps, u8"other-src") };
            tree.directory(clone, u8".git");
            const node_index nested { tree.directory(tree.directory(build, u8"manual"), u8"_deps") };
            const node_index repo { tree.directory(nested, u8"repo-src") };
            tree.directory(repo, u8".git");
            const node_index sibling { tree.directory(0, u8"Debug", node_flag::has_msbuild_marker) };
            const node_index plain { tree.directory(0, u8"local") };
            const scan_result result { tree.build() };

            for (const bool custom_base : { false, true })
            {
                fake_files files {};
                files.add(L"C:\\ws\\out\\CMakeCache.txt", make_cache("C:/ws", "C:/ws/out")
                    + "FETCHCONTENT_SOURCE_DIR_LIB:PATH=C:/ws/out/_deps/lib-src\n"
                    + "FETCHCONTENT_SOURCE_DIR_TOOL:PATH=C:/ws/Debug\n"
                    + "FETCHCONTENT_SOURCE_DIR_PLAIN:PATH=C:/ws/local\n"
                    + (custom_base ? "FETCHCONTENT_BASE_DIR:PATH=C:/ws/downloads\n" : "FETCHCONTENT_BASE_DIR:PATH=C:/ws/out/_deps\n")
                );
                classify_options options {};
                options.check_redownload_by_default = true;
                options.user_rules.disabled_rules.push_back(u8"CM-07");
                const classification output { classify(result, options, files.reader()) };
                check_invariants(result, output);
                const verdict* const value { find_verdict(output, build) };
                WSC_CHECK(value != nullptr && value->unit == delete_unit_kind::split);
                WSC_CHECK(value != nullptr && contains(value->blockers, local) && contains(value->blockers, repo));
                WSC_CHECK(value != nullptr && contains(value->split_units, clone) != custom_base);
                WSC_CHECK(value != nullptr && value->contains_fetchcontent_clone != custom_base);
                WSC_CHECK(output.node_classes[local] == display_class::protected_);
                WSC_CHECK(output.node_classes[sibling] == display_class::protected_);
                WSC_CHECK(output.node_classes[plain] == display_class::protected_);
            }
        }

        WSC_TEST("CM-11: 예외나 확인된 빌드 트리 안쪽 캐시가 가리킨 로컬 소스도 지킨다")
        {
            tree_builder tree { L"C:\\ws" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index out { tree.directory(0, u8"out", cmake_tree_flags) };
            tree.directory(out, u8"inner", cmake_tree_flags);
            const node_index local { tree.directory(0, u8"Debug", node_flag::has_msbuild_marker) };
            const scan_result result { tree.build() };
            fake_files files {};
            files.add(L"C:\\ws\\out\\CMakeCache.txt", make_cache("C:/ws", "C:/ws/out"));
            files.add(L"C:\\ws\\out\\inner\\CMakeCache.txt", make_cache("C:/ws", "C:/ws/out/inner")
                + "FETCHCONTENT_SOURCE_DIR_LOCAL:PATH=C:/ws/Debug\n"
            );
            classify_options options {};
            for (const bool excluded : { false, true })
            {
                if (excluded)
                    options.user_rules.exclusions.push_back({ .id = u8"EX-1", .pattern = u8"out" });
                const classification output { classify(result, options, files.reader()) };
                check_invariants(result, output, options.user_rules);
                WSC_CHECK(output.node_classes[local] == display_class::protected_);
            }
        }

        WSC_TEST("수동 파일 의심: 캐시가 깨졌거나 위치가 다른 트리와 이름만 _deps인 폴더는 생성물로 믿지 않는다")
        {
            tree_builder tree { L"C:\\ws" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index outer { tree.directory(0, u8"artifacts") };
            const node_index stale { tree.directory(outer, u8"old", cmake_tree_flags) };
            tree.file(stale, u8"local.cpp");
            tree.file(tree.directory(outer, u8"_deps"), u8"manual.cc");
            const node_index broken { tree.directory(0, u8"broken", cmake_tree_flags) };
            tree.file(tree.directory(broken, u8"src"), u8"tool.cxx");
            const scan_result result { tree.build() };
            fake_files files {};
            files.add(L"C:\\ws\\artifacts\\old\\CMakeCache.txt", make_cache("C:/ws", "C:/old"));
            classify_options options {};
            options.check_medium_by_default = true;
            options.check_redownload_by_default = true;
            options.user_rules.rules.push_back({ .id = u8"US-1", .pattern = u8"artifacts", .default_checked = true });
            const classification output { classify(result, options, files.reader()) };
            check_invariants(result, output, options.user_rules);
            const verdict* const folder { find_verdict(output, outer) };
            WSC_CHECK(folder != nullptr && folder->handwritten_suspect && !folder->default_checked);
            WSC_CHECK(folder != nullptr && has_evidence(*folder, u8"old\\local.cpp") && has_evidence(*folder, u8"_deps\\manual.cc"));
            const verdict* const incomplete { find_verdict(output, broken) };
            WSC_CHECK(incomplete != nullptr && incomplete->handwritten_suspect && !incomplete->default_checked);
        }

        WSC_TEST("중첩 흡수: 정리 조건이 빌드 트리를 품어도 R2는 확인하고 생성한 소스는 의심하지 않는다")
        {
            tree_builder tree { L"C:\\ws" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index outer { tree.directory(0, u8"build") };
            const node_index inner { tree.directory(outer, u8"vs", cmake_tree_flags) };
            tree.file(tree.directory(inner, u8"CMakeFiles"), u8"CompilerId.cpp");
            tree.file(tree.directory(inner, u8"_deps"), u8"code.cc");
            const scan_result result { tree.build() };
            fake_files files {};
            files.add(L"C:\\ws\\build\\vs\\CMakeCache.txt", make_cache("C:/ws", "C:/ws/build/vs"));
            classify_options options {};
            options.user_rules.rules.push_back({ .id = u8"US-1", .pattern = u8"build", .default_checked = true });
            for (const bool redownload : { false, true })
            {
                options.check_redownload_by_default = redownload;
                const classification output { classify(result, options, files.reader()) };
                check_invariants(result, output, options.user_rules);
                const verdict* const value { find_verdict(output, outer) };
                WSC_CHECK(value != nullptr && value->contains_redownload && !value->handwritten_suspect);
                WSC_CHECK(value != nullptr && value->default_checked == redownload);
            }
        }

        WSC_TEST("수동 파일 의심: 직접 체크되는 C++ 파일과 Debug·Release 아래 소스에 같은 기준을 쓴다")
        {
            tree_builder tree { L"C:\\ws" };
            std::vector<node_index> sources {};
            for (const auto name : { u8"main.CC", u8"main.cxx", u8"api.ixx", u8"api.cppm", u8"defs.hxx", u8"defs.hh", u8"code.inl", u8"code.ipp" })
                sources.push_back(tree.file(0, name));
            const node_index debug { tree.directory(0, u8"Debug", node_flag::has_msbuild_marker) };
            tree.file(tree.directory(debug, u8"sub"), u8"lib.cc");
            const node_index release { tree.directory(0, u8"Release", node_flag::has_msbuild_marker) };
            tree.file(release, u8"top.cxx");
            tree.file(tree.directory(release, u8"sub"), u8"lib.hh");
            const node_index outer { tree.directory(0, u8"artifacts") };
            tree.file(tree.directory(outer, u8"Debug"), u8"nested.cc");
            const scan_result result { tree.build() };
            classify_options options {};
            options.check_medium_by_default = true;
            options.user_rules.rules.push_back({ .id = u8"US-1", .kind = user_match_kind::file_name, .pattern = u8"*", .default_checked = true });
            options.user_rules.rules.push_back({ .id = u8"US-2", .pattern = u8"artifacts", .default_checked = true });
            const classification output { classify(result, options, {}) };
            check_invariants(result, output, options.user_rules);
            sources.insert(sources.end(), { debug, release, outer });
            for (const node_index index : sources)
            {
                const verdict* const value { find_verdict(output, index) };
                WSC_CHECK(value != nullptr && value->handwritten_suspect && !value->default_checked);
                WSC_CHECK(value != nullptr && value->grade == confidence::medium);
            }
        }

        WSC_TEST("PR-06·PR-08: 파일 조건은 빌드 정의와 사용자 설정 파일을 잡지 않고 폴더 조건은 수동 파일을 알린다")
        {
            tree_builder tree { L"C:\\ws" };
            const node_index tools { tree.directory(0, u8"tools") };
            const node_index project { tree.directory(tools, u8"project") };
            constexpr std::u8string_view names[] {
                u8"toolchain.CMAKE", u8"Directory.Build.props", u8"build.targets", u8"app.rsuser", u8"launch.LOCAL.json"
            };

            for (const auto name : names)
                tree.file(project, name);
            const node_index object { tree.file(project, u8"app.obj") };
            const scan_result result { tree.build() };
            classify_options options {};
            options.user_rules.rules.push_back({ .id = u8"US-1", .kind = user_match_kind::file_name, .pattern = u8"*", .default_checked = true });
            const classification direct { classify(result, options, {}) };
            check_invariants(result, direct, options.user_rules);
            WSC_CHECK_EQ(std::size_t { 1 }, direct.verdicts.size());
            WSC_CHECK(find_verdict(direct, object) != nullptr && find_verdict(direct, object)->default_checked);

            options.user_rules.rules.push_back({ .id = u8"US-2", .pattern = u8"tools", .default_checked = true });
            const classification nested { classify(result, options, {}) };
            check_invariants(result, nested, options.user_rules);
            const verdict* const value { find_verdict(nested, tools) };
            WSC_CHECK(value != nullptr && value->handwritten_suspect && !value->default_checked);
            WSC_CHECK(value != nullptr && value->handwritten_names.size() == std::size(names));
        }

        WSC_TEST("수동 파일 의심: H는 한 단계 강등, 빌드 트리 C는 근거만")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index debug { tree.directory(0, u8"Debug", node_flag::has_msbuild_marker | node_flag::has_handwritten_file) };
            tree.file(debug, u8"main.cpp", 100);
            tree.file(debug, u8"app.exe", 3000);
            const node_index tree_root { tree.directory(0, u8"cmake-out", cmake_tree_flags | node_flag::has_handwritten_file) };
            tree.file(tree_root, u8"config.h", 10);
            tree.file(tree_root, u8"app.slnx", 10);
            tree.file(tree_root, u8"x.obj", 5000);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\cmake-out\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/cmake-out"));
            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);

            const verdict* const debug_verdict { find_verdict(output, debug) };
            WSC_CHECK(debug_verdict != nullptr);
            if (debug_verdict != nullptr)
            {
                WSC_CHECK(debug_verdict->grade == confidence::medium);
                WSC_CHECK(!debug_verdict->default_checked);
                WSC_CHECK(has_evidence(*debug_verdict, u8"수동 파일 의심: main.cpp"));
            }
            const verdict* const tree_verdict { find_verdict(output, tree_root) };
            WSC_CHECK(tree_verdict != nullptr);
            if (tree_verdict != nullptr)
            {
                WSC_CHECK(tree_verdict->grade == confidence::certain);
                WSC_CHECK(tree_verdict->default_checked);
                WSC_CHECK(has_evidence(*tree_verdict, u8"수동 파일 의심: config.h"));
                WSC_CHECK(!has_evidence(*tree_verdict, u8"app.slnx"));
            }

            // "검토(M)도 처음부터 체크"는 이름만 맞는 후보를 위한 것이다. 수동 파일 의심으로 내려간 M은 켜도 해제이고,
            // 마커로 확인한 빌드 트리(C)는 그대로 체크다.
            classify_options medium {};
            medium.check_medium_by_default = true;
            const classification generous { classify(result, medium, files.reader()) };
            const verdict* const generous_debug { find_verdict(generous, debug) };
            WSC_CHECK(generous_debug != nullptr && generous_debug->grade == confidence::medium && !generous_debug->default_checked);
            const verdict* const generous_tree { find_verdict(generous, tree_root) };
            WSC_CHECK(generous_tree != nullptr && generous_tree->default_checked);
        }

        WSC_TEST("설치 위치(CM-07)가 한 단계 아래에만 소스를 둔 폴더를 가리키면 검토도 아니다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);
            const node_index build { tree.directory(0, u8"build") };
            const node_index vs2026 { tree.directory(build, u8"vs2026", cmake_tree_flags) };
            tree.file(vs2026, u8"CMakeCache.txt", 50);
            // CMAKE_INSTALL_PREFIX를 소스 폴더로 잘못 둔 경우다. src 바로 아래에는 파일이 없다.
            const node_index src { tree.directory(0, u8"src") };
            const node_index core { tree.directory(src, u8"core", node_flag::has_handwritten_file) };
            tree.file(core, u8"a.cpp", 400);
            tree.file(core, u8"a.h", 100);
            // 설치물의 헤더·cmake 파일은 의심하지 않는다.
            const node_index install { tree.directory(0, u8"install") };
            const node_index include { tree.directory(install, u8"include", node_flag::has_handwritten_file) };
            tree.file(include, u8"lib.h", 100);
            tree.file(tree.directory(tree.directory(install, u8"lib"), u8"cmake"), u8"libConfig.cmake", 100);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/build/vs2026", "C:/ws/proj/src"));
            classify_options medium {};
            medium.check_medium_by_default = true;
            const classification output { classify(result, medium, files.reader()) };
            check_invariants(result, output);
            const verdict* const src_verdict { find_verdict(output, src) };
            WSC_CHECK(src_verdict != nullptr);
            if (src_verdict != nullptr)
            {
                WSC_CHECK(src_verdict->rule_id == u8"CM-07");
                WSC_CHECK(src_verdict->grade == confidence::needs_ai);
                WSC_CHECK(!src_verdict->default_checked);
                WSC_CHECK(has_evidence(*src_verdict, u8"수동 파일 의심(하위): core\\a.cpp"));
            }

            files = {};
            files.add(L"C:\\ws\\proj\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/build/vs2026", "C:/ws/proj/install"));
            const classification installed { classify(result, medium, files.reader()) };
            const verdict* const install_verdict { find_verdict(installed, install) };
            WSC_CHECK(install_verdict != nullptr && install_verdict->grade == confidence::medium && install_verdict->default_checked);
            WSC_CHECK(install_verdict != nullptr && !has_evidence(*install_verdict, u8"수동 파일 의심"));
        }

        WSC_TEST("카탈로그와 이름 함수")
        {
            constexpr std::u8string_view used_ids[] {
                u8"CM-01", u8"CM-02", u8"CM-03", u8"CM-04", u8"CM-06", u8"CM-07", u8"CM-11", u8"CM-12"
                , u8"VS-03", u8"VS-04", u8"VS-07", u8"VS-08", u8"OT-08", u8"OT-09", u8"PR-01", u8"PR-02", u8"PR-05"
            };
            for (const std::u8string_view id : used_ids)
            {
                const artifact_rule* const rule { find_rule(id) };
                WSC_CHECK(rule != nullptr && rule->id == id && !rule->name.empty() && !rule->summary.empty());
            }
            WSC_CHECK(find_rule(u8"XX-99") == nullptr);
            WSC_CHECK(find_rule(u8"PR-02")->base_confidence == confidence::protected_);
            WSC_CHECK(find_rule(u8"OT-08")->cost == regen_cost::r2_redownload);

            WSC_CHECK(confidence_letter(confidence::certain) == u8"C");
            WSC_CHECK(confidence_letter(confidence::high) == u8"H");
            WSC_CHECK(confidence_letter(confidence::medium) == u8"M");
            WSC_CHECK(confidence_letter(confidence::needs_ai) == u8"A");
            WSC_CHECK(confidence_letter(confidence::protected_) == u8"P");
            WSC_CHECK(confidence_name(confidence::certain) == u8"확실");
            WSC_CHECK(regen_cost_label(regen_cost::r0_instant) == u8"R0");
            WSC_CHECK(regen_cost_label(regen_cost::r3_irreplaceable) == u8"R3");
            WSC_CHECK(regen_cost_name(regen_cost::r0_instant) == u8"즉시");
            WSC_CHECK(regen_cost_name(regen_cost::r1_rebuild) == u8"재빌드");
            WSC_CHECK(regen_cost_name(regen_cost::r2_redownload) == u8"다시 받기");
            WSC_CHECK(regen_cost_name(regen_cost::r3_irreplaceable) == u8"재생성 불가");
            WSC_CHECK(category_name(artifact_category::dependency_cache) == u8"의존성 캐시");
            WSC_CHECK(display_class_name(display_class::certain) == u8"확실");
            WSC_CHECK(display_class_name(display_class::candidate) == u8"후보");
            WSC_CHECK(display_class_name(display_class::review) == u8"검토");
            WSC_CHECK(display_class_name(display_class::dependency) == u8"의존성");
            WSC_CHECK(display_class_name(display_class::protected_) == u8"보호");
            WSC_CHECK(display_class_name(display_class::other) == u8"기타");

            verdict value {};
            value.grade = confidence::high;
            value.cost = regen_cost::r2_redownload;
            WSC_CHECK(display_class_of(value) == display_class::dependency);
            value.grade = confidence::medium;
            WSC_CHECK(display_class_of(value) == display_class::review);
            value.grade = confidence::protected_;
            WSC_CHECK(display_class_of(value) == display_class::protected_);
            value.cost = regen_cost::r1_rebuild;
            value.grade = confidence::needs_ai;
            WSC_CHECK(display_class_of(value) == display_class::review);
        }

        WSC_TEST("빈 결과와 루트 뒤 구분자")
        {
            const classification empty { classify(scan_result {}, {}, read_text_file {}) };
            WSC_CHECK(empty.verdicts.empty());
            WSC_CHECK(empty.node_classes.empty());

            tree_builder tree { L"C:\\ws\\proj\\" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index tree_root { tree.directory(0, u8"out", cmake_tree_flags) };
            tree.file(tree_root, u8"x.obj", 100);
            const scan_result result { tree.build() };
            fake_files files {};
            files.add(L"C:\\ws\\proj\\out\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/out"));
            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);
            const verdict* const value { find_verdict(output, tree_root) };
            WSC_CHECK(value != nullptr && value->grade == confidence::certain);
        }

        WSC_TEST("PR-07: 빌드 트리의 소스 루트는 보호, 후보가 소스면 보호로 바꾸고 품은 후보는 피해서 나눈다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);

            // luil의 build\video-benchmark 모양: 컨테이너 아래 소스 폴더, 그 안의 빌드 트리.
            const node_index build { tree.directory(0, u8"build") };
            const node_index bench { tree.directory(build, u8"bench", node_flag::has_cmake_lists | node_flag::has_handwritten_file) };
            tree.file(bench, u8"CMakeLists.txt", 100);
            tree.file(bench, u8"bench.cpp", 300);
            const node_index bin { tree.directory(bench, u8"bin", cmake_tree_flags) };
            tree.file(bin, u8"CMakeCache.txt", 50);
            tree.directory(bin, u8"CMakeFiles");
            tree.file(bin, u8"bench.exe", 9000);

            // 이름 규칙 후보(x64\Debug) 안에 다른 트리의 소스가 있다.
            const node_index x64 { tree.directory(0, u8"x64") };
            const node_index debug { tree.directory(x64, u8"Debug", node_flag::has_msbuild_marker) };
            const node_index generated { tree.directory(debug, u8"gen", node_flag::has_cmake_lists) };
            tree.file(generated, u8"CMakeLists.txt", 100);
            const node_index objects { tree.directory(debug, u8"obj") };
            tree.file(objects, u8"a.obj", 5000);
            const node_index gen_tree { tree.directory(0, u8"gen-build", cmake_tree_flags) };
            tree.file(gen_tree, u8"CMakeCache.txt", 50);
            tree.file(gen_tree, u8"x.obj", 700);

            // 후보 자신이 소스 루트다.
            const node_index release { tree.directory(x64, u8"Release", node_flag::has_msbuild_marker | node_flag::has_cmake_lists) };
            tree.file(release, u8"app.exe", 800);
            const node_index release_tree { tree.directory(0, u8"rel-build", cmake_tree_flags) };
            tree.file(release_tree, u8"CMakeCache.txt", 50);
            tree.file(release_tree, u8"y.obj", 600);

            const scan_result result { tree.build() };
            fake_files files {};
            files.add(L"C:\\ws\\proj\\build\\bench\\bin\\CMakeCache.txt", make_cache("C:/ws/proj/build/bench", "C:/ws/proj/build/bench/bin"));
            files.add(L"C:\\ws\\proj\\gen-build\\CMakeCache.txt", make_cache("C:/ws/proj/x64/Debug/gen", "C:/ws/proj/gen-build"));
            files.add(L"C:\\ws\\proj\\rel-build\\CMakeCache.txt", make_cache("C:/ws/proj/x64/Release", "C:/ws/proj/rel-build"));
            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);

            const verdict* const bench_verdict { find_verdict(output, bench) };
            WSC_CHECK(bench_verdict != nullptr);
            if (bench_verdict != nullptr)
            {
                WSC_CHECK(bench_verdict->rule_id == u8"PR-07");
                WSC_CHECK(bench_verdict->grade == confidence::protected_);
                WSC_CHECK(bench_verdict->unit == delete_unit_kind::none);
                WSC_CHECK(has_evidence(*bench_verdict, u8"build\\bench\\bin"));
            }
            WSC_CHECK(output.node_classes[bench] == display_class::protected_);
            const verdict* const bin_verdict { find_verdict(output, bin) };
            WSC_CHECK(bin_verdict != nullptr && bin_verdict->grade == confidence::certain);
            WSC_CHECK(output.node_classes[bin] == display_class::certain);

            const verdict* const debug_verdict { find_verdict(output, debug) };
            WSC_CHECK(debug_verdict != nullptr);
            if (debug_verdict != nullptr)
            {
                WSC_CHECK(debug_verdict->unit == delete_unit_kind::split);
                WSC_CHECK(contains(debug_verdict->blockers, generated));
                WSC_CHECK(!contains(debug_verdict->split_units, generated));
                WSC_CHECK(contains(debug_verdict->split_units, objects));
                WSC_CHECK(has_evidence(*debug_verdict, u8"소스 루트 포함(gen)"));
            }
            const verdict* const generated_verdict { find_verdict(output, generated) };
            WSC_CHECK(generated_verdict != nullptr && generated_verdict->rule_id == u8"PR-07");
            WSC_CHECK(output.node_classes[generated] == display_class::protected_);

            const verdict* const release_verdict { find_verdict(output, release) };
            WSC_CHECK(release_verdict != nullptr);
            if (release_verdict != nullptr)
            {
                WSC_CHECK(release_verdict->rule_id == u8"PR-07");
                WSC_CHECK(release_verdict->unit == delete_unit_kind::none);
                WSC_CHECK(!release_verdict->default_checked);
            }
            // 같은 노드에 판정이 둘 생기지 않는다.
            WSC_CHECK_EQ(std::size_t { 1 }, static_cast<std::size_t>(std::count_if(output.verdicts.begin(), output.verdicts.end()
                , [&](const verdict& value)
                {
                    return value.node == release;
                }
            )));
        }

        WSC_TEST("열지 못한·클라우드 폴더는 후보 안에서 피해서 나누고, 후보 자신이면 지울 수 없다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            const node_index x64 { tree.directory(0, u8"x64") };
            const node_index debug { tree.directory(x64, u8"Debug", node_flag::has_msbuild_marker) };
            const node_index objects { tree.directory(debug, u8"obj") };
            tree.file(objects, u8"a.obj", 5000);
            const node_index locked { tree.directory(debug, u8"locked", node_flag::access_denied) };
            const node_index cloud { tree.directory(debug, u8"cloud", node_flag::cloud_placeholder) };
            const node_index output_file { tree.file(debug, u8"app.exe", 800) };

            const node_index win32 { tree.directory(0, u8"Win32") };
            const node_index denied_debug { tree.directory(win32, u8"Debug", node_flag::has_msbuild_marker | node_flag::access_denied) };
            tree.file(denied_debug, u8"app.exe", 300);

            const scan_result result { tree.build() };
            const classification output { classify(result, {}, read_text_file {}) };
            check_invariants(result, output);

            const verdict* const debug_verdict { find_verdict(output, debug) };
            WSC_CHECK(debug_verdict != nullptr);
            if (debug_verdict != nullptr)
            {
                WSC_CHECK(debug_verdict->unit == delete_unit_kind::split);
                WSC_CHECK(contains(debug_verdict->split_units, objects));
                WSC_CHECK(contains(debug_verdict->split_units, output_file));
                WSC_CHECK(!contains(debug_verdict->split_units, locked));
                WSC_CHECK(!contains(debug_verdict->split_units, cloud));
                WSC_CHECK(has_evidence(*debug_verdict, u8"클라우드 전용인 하위 폴더 2개"));
            }

            const verdict* const denied_verdict { find_verdict(output, denied_debug) };
            WSC_CHECK(denied_verdict != nullptr);
            if (denied_verdict != nullptr)
            {
                WSC_CHECK(denied_verdict->unit == delete_unit_kind::none);
                WSC_CHECK(!denied_verdict->default_checked);
            }
        }

        WSC_TEST("CM-07: 작업 영역 안의 설치 위치는 검토·기본 해제, 루트·소스·트리와 겹치거나 .git·CMakeLists.txt를 품으면 후보가 아니다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);
            const node_index build { tree.directory(0, u8"build") };
            const auto make_tree {
                [&](const std::u8string_view name)
                {
                    const node_index index { tree.directory(build, name, cmake_tree_flags) };
                    tree.file(index, u8"CMakeCache.txt", 50);
                    tree.file(index, u8"x.obj", 1000);
                    return index;
                }
            };
            const node_index vs2026 { make_tree(u8"vs2026") };
            make_tree(u8"rel");
            make_tree(u8"dbg");
            make_tree(u8"rootp");
            make_tree(u8"gitp");
            make_tree(u8"listp");
            const node_index inner { make_tree(u8"inner") };
            make_tree(u8"outside");
            make_tree(u8"apps-build");

            const node_index install { tree.directory(0, u8"install") };
            tree.file(tree.directory(install, u8"bin"), u8"app.exe", 9000);
            const node_index stage { tree.directory(build, u8"stage") };
            tree.file(stage, u8"app.exe", 800);
            const node_index inner_stage { tree.directory(inner, u8"stage") };
            tree.file(inner_stage, u8"app.exe", 800);
            const node_index vendor { tree.directory(0, u8"vendor") };
            const node_index vendor_lib { tree.directory(vendor, u8"lib") };
            tree.file(vendor_lib, u8".git", 40);
            const node_index sdk { tree.directory(0, u8"sdk") };
            const node_index sdk_part { tree.directory(sdk, u8"part", node_flag::has_cmake_lists) };
            tree.file(sdk_part, u8"CMakeLists.txt", 100);
            const node_index apps { tree.directory(0, u8"apps") };
            const node_index core { tree.directory(apps, u8"core", node_flag::has_cmake_lists) };
            tree.file(core, u8"CMakeLists.txt", 100);
            const scan_result result { tree.build() };

            fake_files files {};
            const auto add_cache {
                [&](const std::string_view name, const std::string_view home, const std::string_view prefix)
                {
                    const std::string directory { "C:/ws/proj/build/" + std::string { name } };
                    std::wstring path { L"C:\\ws\\proj\\build\\" };
                    path.append(name.begin(), name.end());
                    files.add(path + L"\\CMakeCache.txt", make_cache(home, directory, prefix));
                }
            };
            add_cache("vs2026", "C:/ws/proj", "C:/ws/proj/install");
            add_cache("rel", "C:/ws/proj", "c:\\WS\\proj\\install\\");
            add_cache("dbg", "C:/ws/proj", "C:/ws/proj/build/stage");
            add_cache("rootp", "C:/ws/proj", "C:/ws/proj");
            add_cache("gitp", "C:/ws/proj", "C:/ws/proj/vendor");
            add_cache("listp", "C:/ws/proj", "C:/ws/proj/sdk");
            add_cache("inner", "C:/ws/proj", "C:/ws/proj/build/inner/stage");
            add_cache("outside", "C:/ws/proj", "C:/Program Files/proj");
            add_cache("apps-build", "C:/ws/proj/apps/core", "C:/ws/proj/apps");
            const classification output { classify(result, {}, files.reader()) };
            check_invariants(result, output);

            const verdict* const value { find_verdict(output, install) };
            WSC_CHECK(value != nullptr);
            if (value != nullptr)
            {
                WSC_CHECK(value->rule_id == u8"CM-07");
                WSC_CHECK(value->category == artifact_category::install_output);
                WSC_CHECK(value->grade == confidence::medium);
                WSC_CHECK(value->cost == regen_cost::r1_rebuild);
                WSC_CHECK(value->unit == delete_unit_kind::whole);
                WSC_CHECK(!value->default_checked);
                WSC_CHECK(value->evidence.front().starts_with(u8"CMAKE_INSTALL_PREFIX = "));
                WSC_CHECK(has_evidence(*value, u8"빌드 트리(build\\"));
                WSC_CHECK(has_evidence(*value, u8"설치하는 빌드 트리가 2개"));
                WSC_CHECK(display_class_of(*value) == display_class::review);
            }
            // 컨테이너(build) 바로 아래라도 설치 위치로 알면 A(CM-06)가 아니라 CM-07이다.
            const verdict* const stage_verdict { find_verdict(output, stage) };
            WSC_CHECK(stage_verdict != nullptr && stage_verdict->rule_id == u8"CM-07");
            WSC_CHECK(find_verdict(output, inner_stage) == nullptr);
            WSC_CHECK(find_verdict(output, 0) == nullptr);
            WSC_CHECK(find_verdict(output, vendor) == nullptr);
            WSC_CHECK(find_verdict(output, vendor_lib) != nullptr && find_verdict(output, vendor_lib)->rule_id == u8"PR-02");
            WSC_CHECK(find_verdict(output, sdk) == nullptr);
            WSC_CHECK(find_verdict(output, apps) == nullptr);
            WSC_CHECK(find_verdict(output, core) != nullptr && find_verdict(output, core)->rule_id == u8"PR-07");
            const verdict* const tree_verdict { find_verdict(output, vs2026) };
            WSC_CHECK(tree_verdict != nullptr && tree_verdict->rule_id == u8"CM-01" && tree_verdict->default_checked);

            classify_options medium {};
            medium.check_medium_by_default = true;
            const classification checked { classify(result, medium, files.reader()) };
            WSC_CHECK(find_verdict(checked, install) != nullptr && find_verdict(checked, install)->default_checked);

            classify_options disabled {};
            disabled.user_rules.disabled_rules.push_back(u8"CM-07");
            const classification without { classify(result, disabled, files.reader()) };
            check_invariants(result, without, disabled.user_rules);
            WSC_CHECK(find_verdict(without, install) == nullptr);
            // 끄면 컨테이너 하위 규칙(CM-06)이 그 자리를 이어 받는다.
            WSC_CHECK(find_verdict(without, stage) != nullptr && find_verdict(without, stage)->rule_id == u8"CM-06");
        }
        WSC_TEST("수동 파일 표시: 강등·기본 해제된 후보에만 서고, 마커로 확인한 C는 다른 저장소여도 서지 않는다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index debug { tree.directory(0, u8"Debug", node_flag::has_msbuild_marker | node_flag::has_handwritten_file) };
            tree.file(debug, u8"main.cpp", 100);
            tree.file(debug, u8"app.exe", 3000);
            const node_index tree_root { tree.directory(0, u8"cmake-out", cmake_tree_flags | node_flag::has_handwritten_file) };
            tree.file(tree_root, u8"config.h", 10);
            tree.file(tree_root, u8"x.obj", 5000);
            // 다른 저장소(lib) 안의 빌드 트리가 최상위에 .cpp를 품었다. C → 다른 저장소 소속 H지만 수동 파일 때문이 아니다.
            const node_index lib { tree.directory(0, u8"lib", node_flag::has_git_marker | node_flag::has_cmake_lists) };
            const node_index lib_out { tree.directory(lib, u8"out", cmake_tree_flags | node_flag::has_handwritten_file) };
            tree.file(lib_out, u8"probe.cpp", 10);
            tree.file(lib_out, u8"x.obj", 4000);
            // 정리 조건 후보 깊은 곳의 문서다. 조건 후보는 의심이 걸리면 늘 표시한다.
            const node_index gen { tree.directory(0, u8"gen") };
            tree.file(gen, u8"out.bin", 2000);
            tree.file(tree.directory(gen, u8"sub"), u8"notes.md", 10);
            // 의심이 없는 후보다.
            const node_index vs { tree.directory(0, u8".vs") };
            tree.file(vs, u8"Browse.VC.db", 900);
            const scan_result result { tree.build() };

            fake_files files {};
            files.add(L"C:\\ws\\proj\\cmake-out\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/cmake-out"));
            files.add(L"C:\\ws\\proj\\lib\\out\\CMakeCache.txt", make_cache("C:/ws/proj/lib", "C:/ws/proj/lib/out"));
            classify_options options {};
            user_artifact_rule rule {};
            rule.id = u8"US-1";
            rule.kind = user_match_kind::folder_name;
            rule.pattern = u8"gen";
            rule.grade = confidence::high;
            rule.default_checked = true;
            options.user_rules.rules.push_back(rule);
            const classification output { classify(result, options, files.reader()) };
            check_invariants(result, output, options.user_rules);

            const verdict* const debug_verdict { find_verdict(output, debug) };
            WSC_CHECK(debug_verdict != nullptr && debug_verdict->handwritten_suspect && !debug_verdict->default_checked);
            WSC_CHECK(debug_verdict != nullptr && debug_verdict->handwritten_names == std::vector<std::u8string> { u8"main.cpp" });

            const verdict* const tree_verdict { find_verdict(output, tree_root) };
            WSC_CHECK(tree_verdict != nullptr && tree_verdict->grade == confidence::certain && tree_verdict->default_checked);
            WSC_CHECK(tree_verdict != nullptr && !tree_verdict->handwritten_suspect);
            // 표시는 없어도 이름은 남는다(근거와 같은 값).
            WSC_CHECK(tree_verdict != nullptr && tree_verdict->handwritten_names == std::vector<std::u8string> { u8"config.h" });

            const verdict* const foreign_verdict { find_verdict(output, lib_out) };
            WSC_CHECK(foreign_verdict != nullptr && foreign_verdict->rule_id == u8"CM-01");
            WSC_CHECK(foreign_verdict != nullptr && foreign_verdict->grade == confidence::high && !foreign_verdict->default_checked);
            WSC_CHECK(foreign_verdict != nullptr && has_evidence(*foreign_verdict, u8"다른 저장소 소속"));
            WSC_CHECK(foreign_verdict != nullptr && !foreign_verdict->handwritten_suspect);

            const verdict* const gen_verdict { find_verdict(output, gen) };
            WSC_CHECK(gen_verdict != nullptr && gen_verdict->rule_id == u8"US-1");
            WSC_CHECK(gen_verdict != nullptr && gen_verdict->handwritten_suspect && !gen_verdict->default_checked);
            WSC_CHECK(gen_verdict != nullptr && gen_verdict->handwritten_names == std::vector<std::u8string> { u8"sub\\notes.md" });

            const verdict* const vs_verdict { find_verdict(output, vs) };
            WSC_CHECK(vs_verdict != nullptr && !vs_verdict->handwritten_suspect && vs_verdict->handwritten_names.empty());

            // "검토(M)도 처음부터 체크"를 켜고 조건 등급을 M으로 내려도 표시된 후보는 처음에 체크되지 않는다.
            options.check_medium_by_default = true;
            options.user_rules.rules.front().grade = confidence::medium;
            const classification medium { classify(result, options, files.reader()) };
            check_invariants(result, medium, options.user_rules);
            const verdict* const medium_gen { find_verdict(medium, gen) };
            WSC_CHECK(medium_gen != nullptr && medium_gen->grade == confidence::medium && medium_gen->handwritten_suspect && !medium_gen->default_checked);
            const verdict* const medium_debug { find_verdict(medium, debug) };
            WSC_CHECK(medium_debug != nullptr && medium_debug->handwritten_suspect && !medium_debug->default_checked);            // 표시가 선 후보는 기본 체크가 늘 꺼져 있다. 화면의 "기본 체크로 되돌리기"가 이것에 기댄다.
            for (const verdict& value : output.verdicts)
                WSC_CHECK(!(value.handwritten_suspect && value.default_checked));
        }

        WSC_TEST("짐작 양보: 정리 조건이 이긴 CM-06·CM-07을 yielded_rule_id로 남긴다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);
            const node_index build { tree.directory(0, u8"build") };
            const node_index vs2026 { tree.directory(build, u8"vs2026", cmake_tree_flags) };
            tree.file(vs2026, u8"CMakeCache.txt", 50);
            const node_index other { tree.directory(build, u8"other") };
            tree.file(other, u8"data.bin", 300);
            const node_index install { tree.directory(0, u8"install") };
            tree.file(install, u8"app.exe", 700);
            const node_index plain { tree.directory(0, u8"plain") };
            tree.file(plain, u8"data.bin", 300);
            const scan_result result { tree.build() };
            fake_files files {};
            files.add(L"C:\\ws\\proj\\build\\vs2026\\CMakeCache.txt", make_cache("C:/ws/proj", "C:/ws/proj/build/vs2026", "C:/ws/proj/install"));

            classify_options options {};
            for (const std::u8string_view pattern : { std::u8string_view { u8"other" }, std::u8string_view { u8"install" }, std::u8string_view { u8"plain" } })
            {
                user_artifact_rule rule {};
                rule.id = u8"US-" + std::u8string { pattern };
                rule.kind = user_match_kind::folder_name;
                rule.pattern = std::u8string { pattern };
                options.user_rules.rules.push_back(std::move(rule));
            }
            const classification output { classify(result, options, files.reader()) };
            WSC_CHECK(find_verdict(output, other) != nullptr && find_verdict(output, other)->yielded_rule_id == u8"CM-06");
            WSC_CHECK(find_verdict(output, install) != nullptr && find_verdict(output, install)->yielded_rule_id == u8"CM-07");
            WSC_CHECK(find_verdict(output, plain) != nullptr && find_verdict(output, plain)->yielded_rule_id.empty());
            WSC_CHECK(find_verdict(output, vs2026) != nullptr && find_verdict(output, vs2026)->yielded_rule_id.empty());
        }

        WSC_TEST("열기 방식 바로잡기: 폴더 열기로 연 곳 자신이 작업 영역이면 작업 영역 하나로 판정한다")
        {
            // f4a fixture와 같은 모양이다: 루트 .git, third_party\luil(.git 파일) 아래 build\x 빌드 트리.
            tree_builder tree { L"C:\\ws\\f4a" };
            tree.set_flags(0, node_flag::has_git_marker | node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);
            tree.file(tree.directory(0, u8".git"), u8"HEAD", 10);
            const node_index third_party { tree.directory(0, u8"third_party") };
            const node_index luil { tree.directory(third_party, u8"luil", node_flag::has_git_marker | node_flag::has_cmake_lists) };
            tree.file(luil, u8".git", 30);
            tree.file(luil, u8"CMakeLists.txt", 100);
            const node_index luil_build { tree.directory(luil, u8"build") };
            const node_index x { tree.directory(luil_build, u8"x", cmake_tree_flags) };
            tree.file(x, u8"CMakeCache.txt", 50);
            tree.file(tree.directory(x, u8"bin"), u8"app.exe", 4000);
            const scan_result result { tree.build() };
            fake_files files {};
            files.add(L"C:\\ws\\f4a\\third_party\\luil\\build\\x\\CMakeCache.txt", make_cache("C:/ws/f4a/third_party/luil", "C:/ws/f4a/third_party/luil/build/x"));

            WSC_CHECK(is_workspace_root(result, 0));
            WSC_CHECK(is_workspace_root(result, luil));
            WSC_CHECK(!is_workspace_root(result, third_party));
            WSC_CHECK(!is_workspace_root(result, no_node));
            WSC_CHECK(effective_open_mode(result, open_mode::folder_of_workspaces) == open_mode::workspace);
            WSC_CHECK(effective_open_mode(result, open_mode::workspace) == open_mode::workspace);

            // 바로잡은 방식이면 luil이 경계라 build\x는 다른 저장소 소속 H이고 기본 해제다.
            classify_options effective {};
            effective.mode = effective_open_mode(result, open_mode::folder_of_workspaces);
            const classification fixed { classify(result, effective, files.reader()) };
            WSC_CHECK(fixed.mode == open_mode::workspace);
            const verdict* const fixed_x { find_verdict(fixed, x) };
            WSC_CHECK(fixed_x != nullptr && fixed_x->grade == confidence::high && !fixed_x->default_checked);
            WSC_CHECK(fixed_x != nullptr && has_evidence(*fixed_x, u8"다른 저장소 소속(luil)"));

            // 바로잡지 않으면(옛 동작) luil이 따로 찾은 작업 영역이 되어 build\x가 C로 체크된다.
            classify_options raw {};
            raw.mode = open_mode::folder_of_workspaces;
            const classification before { classify(result, raw, files.reader()) };
            const verdict* const raw_x { find_verdict(before, x) };
            WSC_CHECK(raw_x != nullptr && raw_x->grade == confidence::certain && raw_x->default_checked);

            // 작업 영역 표식이 없는 폴더는 요청대로 폴더 열기다. .sln만 있어도 작업 영역이다.
            tree_builder many { L"C:\\ws\\many" };
            many.set_flags(many.directory(0, u8"a"), node_flag::has_cmake_lists);
            const scan_result many_result { many.build() };
            WSC_CHECK(effective_open_mode(many_result, open_mode::folder_of_workspaces) == open_mode::folder_of_workspaces);
            tree_builder solution { L"C:\\ws\\sln" };
            solution.file(0, u8"app.slnx", 10);
            const scan_result solution_result { solution.build() };
            WSC_CHECK(effective_open_mode(solution_result, open_mode::folder_of_workspaces) == open_mode::workspace);
        }

        WSC_TEST("미리 보기: 조건·예외가 맞는 노드와 묶음(새 후보·짐작 대신·다른 규칙이 먼저·안쪽·판정 없음)")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            tree.file(0, u8"CMakeLists.txt", 100);
            const node_index out { tree.directory(0, u8"dist") };
            tree.file(out, u8"a.bin", 500);
            const node_index nested { tree.directory(out, u8"dist") };
            tree.file(nested, u8"b.bin", 100);
            const node_index build { tree.directory(0, u8"build") };
            const node_index build_out { tree.directory(build, u8"dist") };
            tree.file(build_out, u8"c.bin", 300);
            const node_index vs { tree.directory(0, u8".vs") };
            const node_index vs_out { tree.directory(vs, u8"dist") };
            tree.file(vs_out, u8"d.bin", 200);
            const node_index tools { tree.directory(0, u8"tools") };
            const node_index tools_out { tree.directory(tools, u8"dist") };
            tree.file(tools_out, u8"e.bin", 200);
            const node_index ex { tree.directory(0, u8"ex") };
            const node_index ex_out { tree.directory(ex, u8"dist") };
            tree.file(ex_out, u8"f.bin", 200);
            const node_index sub { tree.directory(0, u8"sub") };
            const node_index repo_out { tree.directory(sub, u8"dist", node_flag::has_git_marker) };
            tree.file(repo_out, u8"g.bin", 200);
            const scan_result result { tree.build() };

            user_artifact_rule first {};
            first.id = u8"US-1";
            first.kind = user_match_kind::relative_path;
            first.pattern = u8"tools\\dist";
            user_artifact_rule draft {};
            draft.id = u8"US-2";
            draft.kind = user_match_kind::folder_name;
            draft.pattern = u8"dist";
            user_exclusion exclusion {};
            exclusion.id = u8"EX-1";
            exclusion.kind = user_match_kind::relative_path;
            exclusion.pattern = u8"ex\\dist";
            classify_options options {};
            options.user_rules.rules = { first, draft };
            options.user_rules.exclusions = { exclusion };
            const classification output { classify(result, options, read_text_file {}) };
            check_invariants(result, output, options.user_rules);

            const std::vector<node_index> matched { user_rule_matches(result, draft, open_mode::workspace) };
            std::vector<node_index> expected_nodes { out, nested, build_out, vs_out, tools_out, ex_out, repo_out };
            std::sort(expected_nodes.begin(), expected_nodes.end());
            WSC_CHECK(matched == expected_nodes);

            const std::vector<rule_preview_entry> groups { group_rule_preview(output, draft.id, matched) };
            WSC_CHECK_EQ(matched.size(), groups.size());
            const auto group_of = [&](const node_index node) -> const rule_preview_entry*
            {
                for (const rule_preview_entry& entry : groups)
                {
                    if (entry.node == node)
                        return &entry;
                }
                return nullptr;
            };
            const auto is = [&](const node_index node, const rule_preview_group group, const std::u8string_view rule_id, const bool inside)
            {
                const rule_preview_entry* const entry { group_of(node) };
                return entry != nullptr
                    && entry->group == group
                    && entry->rule_id == rule_id
                    && entry->inside == inside
                    ;
            };
            WSC_CHECK(is(out, rule_preview_group::new_candidate, u8"", false));
            WSC_CHECK(is(nested, rule_preview_group::inside_own_candidate, u8"", true));
            WSC_CHECK(is(build_out, rule_preview_group::replaces_guess, u8"CM-06", false));
            WSC_CHECK(is(vs_out, rule_preview_group::other_rule_first, u8"VS-03", true));
            WSC_CHECK(is(tools_out, rule_preview_group::other_rule_first, u8"US-1", false));
            WSC_CHECK(is(ex_out, rule_preview_group::other_rule_first, u8"EX-1", false));
            WSC_CHECK(is(repo_out, rule_preview_group::other_rule_first, u8"PR-02", false));

            // 판정이 맞춰 보기 전에 거르는 프로젝트 정의 파일은 맞지만 판정이 없다.
            user_artifact_rule files_rule {};
            files_rule.id = u8"US-3";
            files_rule.kind = user_match_kind::file_name;
            files_rule.pattern = u8"CMakeLists.txt";
            classify_options with_files { options };
            with_files.user_rules.rules.push_back(files_rule);
            const classification file_output { classify(result, with_files, read_text_file {}) };
            const std::vector<node_index> file_matches { user_rule_matches(result, files_rule, open_mode::workspace) };
            WSC_CHECK_EQ(std::size_t { 1 }, file_matches.size());
            const std::vector<rule_preview_entry> file_groups { group_rule_preview(file_output, files_rule.id, file_matches) };
            WSC_CHECK(file_groups.size() == 1 && file_groups.front().group == rule_preview_group::not_judged);

            // 꺼진 조건과 범위가 다른 조건은 아무것도 맞지 않는다.
            user_artifact_rule disabled { draft };
            disabled.enabled = false;
            WSC_CHECK(user_rule_matches(result, disabled, open_mode::workspace).empty());
            user_artifact_rule scoped { draft };
            scoped.workspace = u8"C:\\ws\\elsewhere";
            WSC_CHECK(user_rule_matches(result, scoped, open_mode::workspace).empty());

            // 예외는 판정의 넓힌 맞춤을 그대로 탄다.
            WSC_CHECK(user_exclusion_matches(result, exclusion, open_mode::workspace) == std::vector<node_index> { ex_out });
        }

        WSC_TEST("미리 보기: 폴더 열기에서는 찾은 작업 영역마다 그 루트를 기준으로 맞춘다")
        {
            tree_builder tree { L"C:\\ws\\many" };
            const node_index a { tree.directory(0, u8"a", node_flag::has_cmake_lists) };
            tree.file(a, u8"CMakeLists.txt", 100);
            const node_index a_out { tree.directory(a, u8"out") };
            tree.file(a_out, u8"x.bin", 100);
            const node_index b { tree.directory(0, u8"b", node_flag::has_git_marker) };
            const node_index b_out { tree.directory(b, u8"out") };
            tree.file(b_out, u8"y.bin", 100);
            // 작업 영역 밖이다. 조건은 맞지 않고 예외는 연 폴더 기준으로 맞는다.
            const node_index loose { tree.directory(0, u8"loose") };
            const node_index loose_out { tree.directory(loose, u8"out") };
            tree.file(loose_out, u8"z.bin", 100);
            const scan_result result { tree.build() };

            user_artifact_rule rule {};
            rule.id = u8"US-1";
            rule.kind = user_match_kind::relative_path;
            rule.pattern = u8"out";
            WSC_CHECK((user_rule_matches(result, rule, open_mode::folder_of_workspaces) == std::vector<node_index> { a_out, b_out }));
            rule.workspace = u8"C:\\ws\\many\\b";
            WSC_CHECK(user_rule_matches(result, rule, open_mode::folder_of_workspaces) == std::vector<node_index> { b_out });

            user_exclusion exclusion {};
            exclusion.id = u8"EX-1";
            exclusion.kind = user_match_kind::folder_name;
            exclusion.pattern = u8"out";
            WSC_CHECK((user_exclusion_matches(result, exclusion, open_mode::folder_of_workspaces) == std::vector<node_index> { a_out, b_out, loose_out }));
        }

        WSC_TEST("취소: 설치 위치를 찾거나 큰 후보 안을 판정하던 중 멈추면 다음 마커를 읽지 않는다")
        {
            tree_builder tree { L"C:\\ws" };
            const node_index outer { tree.directory(0, u8"artifacts") };
            for (const auto name : { u8"one", u8"two", u8"three" })
                tree.file(tree.directory(outer, name, cmake_tree_flags), u8"CMakeCache.txt");
            const scan_result result { tree.build() };
            for (const bool install_enabled : { false, true })
            {
                classify_options options {};
                options.user_rules.rules.push_back({ .id = u8"US-1", .pattern = u8"artifacts", .default_checked = true });
                if (!install_enabled)
                    options.user_rules.disabled_rules.push_back(u8"CM-07");
                std::stop_source cancel {};
                std::size_t reads { 0 };
                const read_text_file reader {
                    [&](const std::wstring&) -> std::optional<std::string>
                    {
                        ++reads;
                        static_cast<void>(cancel.request_stop());
                        return std::nullopt;
                    }
                };
                const classification interrupted { classify(result, options, reader, cancel.get_token()) };
                WSC_CHECK(interrupted.verdicts.empty());
                WSC_CHECK(classify(result, options, reader, cancel.get_token()).verdicts.empty());
                WSC_CHECK(user_rule_matches(result, options.user_rules.rules.front(), options.mode, cancel.get_token()).empty());
                WSC_CHECK_EQ(std::size_t { 1 }, reads);
            }
        }

        WSC_TEST("작업 스레드: 같은 const 스캔 결과를 여러 스레드가 함께 판정해도 결과가 같다")
        {
            tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            for (int group { 0 }; group < 40; ++group)
            {
                const std::u8string name { u8"m" + std::u8string { reinterpret_cast<const char8_t*>(std::to_string(group).c_str()) } };
                const node_index module { tree.directory(0, name) };
                tree.file(tree.directory(module, u8"__pycache__"), u8"a.pyc", 100 + static_cast<std::uint64_t>(group));
                tree.file(tree.directory(module, u8"gen"), u8"main.cpp", 50);
                tree.file(tree.directory(tree.directory(module, u8"x64"), u8"Debug", node_flag::has_msbuild_marker), u8"app.exe", 300);
            }
            const scan_result result { tree.build() };
            classify_options options {};
            user_artifact_rule rule {};
            rule.id = u8"US-1";
            rule.kind = user_match_kind::folder_name;
            rule.pattern = u8"gen";
            options.user_rules.rules.push_back(rule);

            const classification expected { classify(result, options, read_text_file {}) };
            std::vector<classification> outputs(4);
            std::vector<std::thread> workers {};
            for (std::size_t index { 0 }; index < outputs.size(); ++index)
            {
                workers.emplace_back([&result, &options, &outputs, index]()
                {
                    outputs[index] = classify(result, options, read_text_file {});
                });
            }
            for (std::thread& worker : workers)
                worker.join();
            for (const classification& output : outputs)
            {
                WSC_CHECK_EQ(expected.verdicts.size(), output.verdicts.size());
                WSC_CHECK(expected.node_verdicts == output.node_verdicts);
                for (std::size_t index { 0 }; index < expected.verdicts.size() && index < output.verdicts.size(); ++index)
                {
                    WSC_CHECK(expected.verdicts[index].rule_id == output.verdicts[index].rule_id);
                    WSC_CHECK(expected.verdicts[index].handwritten_suspect == output.verdicts[index].handwritten_suspect);
                }
            }
        }
    }
}
