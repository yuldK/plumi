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
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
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

        [[nodiscard]] std::string make_cache(const std::string_view home, const std::string_view cache_directory)
        {
            std::string text {};
            text += "# This is the CMakeCache file.\r\n";
            text += "// Install path prefix\r\n";
            text += "CMAKE_INSTALL_PREFIX:PATH=C:/ws/proj/bin\r\n\r\n";
            text += "CMAKE_CACHEFILE_DIR:INTERNAL=";
            text += cache_directory;
            text += "\r\n";
            text += "CMAKE_GENERATOR:INTERNAL=Visual Studio 18 2026\r\n";
            text += "CMAKE_HOME_DIRECTORY:INTERNAL=";
            text += home;
            text += "\r\n";
            return text;
        }

        constexpr std::uint32_t cmake_tree_flags { node_flag::has_cmake_cache | node_flag::has_cmake_files };

        [[nodiscard]] const verdict* find_verdict(const classification& output, const node_index node)
        {
            for (const verdict& value : output.verdicts)
            {
                if (value.node == node)
                    return &value;
            }
            return nullptr;
        }

        [[nodiscard]] bool has_evidence(const verdict& value, const std::u8string_view part)
        {
            return std::any_of(value.evidence.begin(), value.evidence.end(), [&](const std::u8string& line)
            {
                return line.find(part) != std::u8string::npos;
            });
        }

        [[nodiscard]] bool contains(const std::vector<node_index>& list, const node_index value)
        {
            return std::find(list.begin(), list.end(), value) != list.end();
        }

        [[nodiscard]] bool is_ancestor_or_self(const scan_result& result, const node_index ancestor, node_index index)
        {
            for (; index != no_node; index = result.nodes[index].parent)
            {
                if (index == ancestor)
                    return true;
            }
            return false;
        }

        // 모든 판정에 공통인 불변식이다: 표 순서, 노드 → 판정 색인, 카탈로그 문자열.
        void check_invariants(const scan_result& result, const classification& output)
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
                const artifact_rule* const rule { find_rule(value.rule_id) };
                WSC_CHECK(rule != nullptr);
                if (rule != nullptr)
                    WSC_CHECK(rule->id.data() == value.rule_id.data());
                WSC_CHECK(!value.evidence.empty());
                if (value.grade == confidence::protected_)
                    WSC_CHECK(!value.default_checked);
            }
        }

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
                WSC_CHECK(has_evidence(*worktree_verdict, u8"git worktree"));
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
            WSC_CHECK(output.node_classes[nested_repo] == display_class::protected_);
            // 루트 아래 판정은 빌드 트리와 경계 둘뿐이다.
            WSC_CHECK_EQ(std::size_t { 2 }, output.verdicts.size());

            const classification redownload { classify(result, classify_options { false, true }, files.reader()) };
            const verdict* const checked { find_verdict(redownload, tree_root) };
            WSC_CHECK(checked != nullptr && checked->default_checked);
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
        }

        WSC_TEST("카탈로그와 이름 함수")
        {
            constexpr std::u8string_view used_ids[] {
                u8"CM-01", u8"CM-02", u8"CM-03", u8"CM-04", u8"CM-06", u8"CM-11", u8"CM-12"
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
    }
}
