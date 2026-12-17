#include "domain/classifier.h"

#include "domain/cmake_cache.h"
#include "domain/text_catalog.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <iterator>
#include <numeric>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        constexpr std::wstring_view long_path_prefix { L"\\\\?\\" };
        // 근거 목록이 표·상세 카드를 덮지 않게 흡수한 하위 후보는 이만큼만 이름을 적고 나머지는 개수로 줄인다.
        constexpr std::size_t absorbed_evidence_limit { 8 };
        constexpr std::size_t handwritten_name_limit { 5 };

        [[nodiscard]] bool is_separator(const wchar_t value) noexcept
        {
            return value == L'\\'
                || value == L'/'
                ;
        }

        // 비교용으로 `\\?\` 접두와 끝 구분자를 걷어 낸다. 복사하지 않으려고 view만 줄인다.
        [[nodiscard]] std::wstring_view comparable_view(std::wstring_view path) noexcept
        {
            if (path.starts_with(long_path_prefix))
                path.remove_prefix(long_path_prefix.size());
            while (!path.empty()
                && is_separator(path.back()))
                path.remove_suffix(1);
            return path;
        }

        // NTFS 이름 비교는 볼륨의 대문자 표로 한다. towupper는 "C" 로캘에서 ASCII만 접으므로(실측) 쓰지 않고,
        // 경로에 흔한 구간(ASCII, 라틴-1, 라틴 확장 A, 그리스·키릴 기본, 전각 라틴)만 직접 접는다.
        // 한글처럼 대소문자가 없는 글자는 그대로다. 표 밖의 대소문자 쌍은 다르게 보는데, 그 쪽이 안전하다
        // (같은 경로를 다르다고 보면 판정이 약해질 뿐, 다른 경로를 같다고 보지는 않는다).
        [[nodiscard]] wchar_t fold_path_character(const wchar_t value) noexcept
        {
            if (value == L'/')
                return L'\\';
            if (value >= L'a'
                && value <= L'z')
                return static_cast<wchar_t>(value - 0x20);
            if (value < 0xE0)
                return value;
            if (value <= 0xFE)
                return value == 0xF7 ? value : static_cast<wchar_t>(value - 0x20);
            if (value == 0xFF)
                return static_cast<wchar_t>(0x178);
            if (value >= 0x100
                && value <= 0x17F)
            {
                // 라틴 확장 A는 대부분 짝수 = 대문자, 홀수 = 소문자다. 0x139~0x148, 0x179~0x17E만 홀짝이 반대다.
                const bool odd_upper { (value >= 0x139 && value <= 0x148) || (value >= 0x179 && value <= 0x17E) };
                if (value == 0x130
                    || value == 0x131
                    || value == 0x138
                    || value == 0x149
                    || value == 0x178
                    || value == 0x17F)
                    return value;
                const bool is_lower { odd_upper ? (value % 2 == 0) : (value % 2 == 1) };
                return is_lower ? static_cast<wchar_t>(value - 1) : value;
            }
            if (value >= 0x3B1
                && value <= 0x3C9
                && value != 0x3C2)
                return static_cast<wchar_t>(value - 0x20);
            if (value >= 0x430
                && value <= 0x44F)
                return static_cast<wchar_t>(value - 0x20);
            if (value >= 0x450
                && value <= 0x45F)
                return static_cast<wchar_t>(value - 0x50);
            if (value >= 0xFF41
                && value <= 0xFF5A)
                return static_cast<wchar_t>(value - 0x20);
            return value;
        }

        [[nodiscard]] bool equal_folded(const std::wstring_view a, const std::wstring_view b) noexcept
        {
            if (a.size() != b.size())
                return false;
            for (std::size_t position { 0 }; position < a.size(); ++position)
            {
                if (fold_path_character(a[position]) != fold_path_character(b[position]))
                    return false;
            }
            return true;
        }

        // .git 안을 따로 열면 노드 이름만으로는 경계를 볼 수 없다. 연 경로의 각 조각도 검사한다.
        [[nodiscard]] bool inside_git_metadata(std::wstring_view path) noexcept
        {
            while (!path.empty())
            {
                const std::size_t end { path.find_first_of(L"\\/") };
                if (equal_folded(path.substr(0, end), L".git"))
                    return true;
                if (end == std::wstring_view::npos)
                    break;
                path.remove_prefix(end + 1);
            }
            return false;
        }

        [[nodiscard]] char8_t fold_ascii(const char8_t value) noexcept
        {
            if (value >= u8'A'
                && value <= u8'Z')
                return static_cast<char8_t>(value + (u8'a' - u8'A'));
            return value;
        }

        // 규칙 이름(.vs, Debug, _deps …)은 모두 ASCII라 이름 비교는 ASCII만 접으면 된다.
        [[nodiscard]] bool equals_ascii_nocase(const std::u8string_view a, const std::u8string_view b) noexcept
        {
            if (a.size() != b.size())
                return false;
            for (std::size_t position { 0 }; position < a.size(); ++position)
            {
                if (fold_ascii(a[position]) != fold_ascii(b[position]))
                    return false;
            }
            return true;
        }

        [[nodiscard]] bool ends_with_ascii_nocase(const std::u8string_view text, const std::u8string_view suffix) noexcept
        {
            return text.size() >= suffix.size()
                && equals_ascii_nocase(text.substr(text.size() - suffix.size()), suffix)
                ;
        }

        constexpr std::u8string_view dotnet_extensions[] { u8".csproj", u8".fsproj", u8".vbproj" };

        [[nodiscard]] bool named_manifest(const std::u8string_view name) noexcept
        {
            return std::ranges::any_of(project_manifest_names, [name](const std::u8string_view marker) { return equals_ascii_nocase(name, marker); });
        }

        [[nodiscard]] std::optional<workspace_kind> directory_kind(const scan_result& result, const node_index index, const workspace_search search)
        {
            const scan_node& parent { result.nodes[index] };
            if (search == workspace_search::none || parent.is_directory() == false)
                return std::nullopt;
            workspace_files files {};
            if (parent.has(node_flag::has_cmake_lists))
                return workspace_kind::cmake;
            for (std::uint32_t position { 0 }; position < parent.child_count; ++position)
            {
                const scan_node& value { result.nodes[result.child(parent, position)] };
                if (value.is_directory() == false)
                    files.observe(value, search);
                if (files.visual_studio)
                    break;
            }
            return files.kind(parent.has(node_flag::has_git_marker), false);
        }

        [[nodiscard]] bool starts_with_ascii_nocase(const std::u8string_view text, const std::u8string_view prefix) noexcept
        {
            return text.size() >= prefix.size()
                && equals_ascii_nocase(text.substr(0, prefix.size()), prefix)
                ;
        }

        // domain은 Win32를 쓰지 않으므로 UTF-8 → UTF-16을 손으로 푼다. 잘못된 바이트는 U+FFFD로 바꾼다.
        [[nodiscard]] std::wstring utf8_to_wide(const std::string_view text)
        {
            constexpr char32_t replacement { 0xFFFD };
            std::wstring wide {};
            wide.reserve(text.size());
            std::size_t position { 0 };
            while (position < text.size())
            {
                const auto lead { static_cast<unsigned char>(text[position]) };
                std::size_t length { 1 };
                char32_t code { replacement };
                if (lead < 0x80)
                    code = lead;
                else if ((lead & 0xE0U) == 0xC0U)
                {
                    length = 2;
                    code = lead & 0x1FU;
                }
                else if ((lead & 0xF0U) == 0xE0U)
                {
                    length = 3;
                    code = lead & 0x0FU;
                }
                else if ((lead & 0xF8U) == 0xF0U)
                {
                    length = 4;
                    code = lead & 0x07U;
                }

                bool valid { lead < 0x80 || length > 1 };
                if (position + length > text.size())
                    valid = false;
                for (std::size_t offset { 1 }; valid && offset < length; ++offset)
                {
                    const auto next { static_cast<unsigned char>(text[position + offset]) };
                    if ((next & 0xC0U) != 0x80U)
                        valid = false;
                    else
                        code = (code << 6U) | (next & 0x3FU);
                }
                if (!valid)
                {
                    wide.push_back(static_cast<wchar_t>(replacement));
                    ++position;
                    continue;
                }

                position += length;
                if (code > 0x10FFFF
                    || (code >= 0xD800 && code <= 0xDFFF))
                    code = replacement;
                if (code >= 0x10000)
                {
                    const char32_t offset { code - 0x10000 };
                    wide.push_back(static_cast<wchar_t>(0xD800 + (offset >> 10U)));
                    wide.push_back(static_cast<wchar_t>(0xDC00 + (offset & 0x3FFU)));
                }
                else
                    wide.push_back(static_cast<wchar_t>(code));
            }
            return wide;
        }

        // UTF-16 → UTF-8이다. 짝이 맞지 않는 대리 문자는 U+FFFD로 바꾼다.
        [[nodiscard]] std::u8string wide_to_utf8(const std::wstring_view text)
        {
            std::u8string output {};
            output.reserve(text.size());
            for (std::size_t position { 0 }; position < text.size(); ++position)
            {
                char32_t code { static_cast<char32_t>(text[position]) };
                if (code >= 0xD800
                    && code <= 0xDBFF
                    && position + 1 < text.size()
                    && text[position + 1] >= 0xDC00
                    && text[position + 1] <= 0xDFFF)
                {
                    code = 0x10000 + ((code - 0xD800) << 10U) + (static_cast<char32_t>(text[position + 1]) - 0xDC00);
                    ++position;
                }
                else if (code >= 0xD800
                    && code <= 0xDFFF)
                    code = 0xFFFD;

                if (code < 0x80)
                    output.push_back(static_cast<char8_t>(code));
                else if (code < 0x800)
                {
                    output.push_back(static_cast<char8_t>(0xC0 | (code >> 6U)));
                    output.push_back(static_cast<char8_t>(0x80 | (code & 0x3FU)));
                }
                else if (code < 0x10000)
                {
                    output.push_back(static_cast<char8_t>(0xE0 | (code >> 12U)));
                    output.push_back(static_cast<char8_t>(0x80 | ((code >> 6U) & 0x3FU)));
                    output.push_back(static_cast<char8_t>(0x80 | (code & 0x3FU)));
                }
                else
                {
                    output.push_back(static_cast<char8_t>(0xF0 | (code >> 18U)));
                    output.push_back(static_cast<char8_t>(0x80 | ((code >> 12U) & 0x3FU)));
                    output.push_back(static_cast<char8_t>(0x80 | ((code >> 6U) & 0x3FU)));
                    output.push_back(static_cast<char8_t>(0x80 | (code & 0x3FU)));
                }
            }
            return output;
        }

        [[nodiscard]] bool looks_absolute(const std::u8string_view pattern) noexcept
        {
            return (pattern.size() >= 2 && pattern[1] == u8':')
                || pattern.starts_with(u8"\\\\")
                || pattern.starts_with(u8"//")
                ;
        }

        [[nodiscard]] bool has_extension(const std::u8string_view name, const std::span<const std::u8string_view> extensions) noexcept
        {
            return std::any_of(extensions.begin(), extensions.end(), [&](const std::u8string_view extension)
            {
                return ends_with_ascii_nocase(name, extension);
            });
        }

        // 프로젝트 정의 파일(PR-08)과 사용자 설정 파일(PR-06)은 넓은 파일 조건에도 후보가 되지 않는다.
        // 설치 위치 하위(lib/cmake 등)의 패키지 스크립트는 흔한 설치물이므로 수동 파일 검사에서만 뺀다.
        [[nodiscard]] bool is_project_or_settings_file(const std::u8string_view name, const bool check_build_scripts = true) noexcept
        {
            constexpr std::u8string_view exact[] {
                u8"CMakeLists.txt", u8"CMakePresets.json", u8"CMakeUserPresets.json", u8"vcpkg.json"
                , u8"vcpkg-configuration.json", u8"tasks.vs.json", u8"launch.vs.json", u8".env"
                , u8"package-lock.json", u8"pnpm-lock.yaml", u8"yarn.lock", u8"bun.lock", u8"bun.lockb", u8"tsconfig.json"
                , u8"Cargo.lock", u8"requirements.txt", u8"poetry.lock", u8"uv.lock", u8"go.sum", u8"gradle.properties"
                , u8"settings.gradle", u8"settings.gradle.kts", u8"setup.py", u8"setup.cfg"
            };
            constexpr std::u8string_view extensions[] {
                u8".sln", u8".slnx", u8".vcxproj", u8".vcxproj.filters", u8".user", u8".suo", u8".rsuser", u8".local.json"
            };
            constexpr std::u8string_view scripts[] {
                u8".cmake", u8".props", u8".targets"
            };
            return std::any_of(std::begin(exact), std::end(exact), [&](const std::u8string_view item)
                {
                    return equals_ascii_nocase(name, item);
                })
                || is_project_manifest_name(name)
                || has_extension(name, extensions)
                || (check_build_scripts && has_extension(name, scripts))
                || starts_with_ascii_nocase(name, u8"conanfile.")
                || starts_with_ascii_nocase(name, u8"CMakeLists.txt.user")
                ;
        }

        // 사람이 관리하는 설정 폴더다. 산출물 조건이 이 폴더를 통째로 잡으면 수동 파일 의심을 건다.
        [[nodiscard]] bool is_settings_folder_name(const std::u8string_view name) noexcept
        {
            return equals_ascii_nocase(name, u8".vscode")
                || equals_ascii_nocase(name, u8".idea")
                || equals_ascii_nocase(name, u8".claude")
                ;
        }

        [[nodiscard]] std::string_view as_chars(const std::u8string_view text) noexcept
        {
            return { reinterpret_cast<const char*>(text.data()), text.size() };
        }

        [[nodiscard]] std::u8string as_u8(const std::string_view text)
        {
            return { reinterpret_cast<const char8_t*>(text.data()), text.size() };
        }

        [[nodiscard]] confidence stronger(const confidence a, const confidence b) noexcept
        {
            return std::max(a, b);
        }

        // 수동 파일 의심의 한 단계 강등이다. C는 CMake 마커로 확인한 것이라 유지하고, A 아래로는 내리지 않는다
        // (P는 "지우면 안 된다"는 확인이지 "의심스럽다"가 아니다).
        [[nodiscard]] confidence demote_once(const confidence value) noexcept
        {
            switch (value)
            {
            case confidence::high:
                return confidence::medium;
            case confidence::medium:
                return confidence::needs_ai;
            default:
                return value;
            }
        }

        [[nodiscard]] const artifact_rule& rule_of(const std::u8string_view id) noexcept
        {
            // 이 파일이 쓰는 ID는 모두 카탈로그에 있다(테스트가 확인한다).
            return *find_rule(id);
        }

        [[nodiscard]] verdict make_verdict(const node_index node, const artifact_rule& rule)
        {
            verdict value {};
            value.node = node;
            value.rule_id = rule.id;
            value.category = rule.category;
            value.grade = rule.base_confidence;
            value.cost = rule.cost;
            return value;
        }

        // 판정 하나와 칠하기 방식이다. 인소스 빌드(CM-04)의 P는 그 폴더 자신만 막을 뿐 안의 소스까지
        // 보호 색으로 덮으면 트리맵이 온통 회색이 되므로 자기 칸만 칠한다.
        struct verdict_draft
        {
            verdict value {};
            bool paint_self_only { false };
        };

        struct pending_visit
        {
            node_index node { no_node };
            // 가장 가까운 바깥 저장소 경계다(PR-02). 그 안의 후보는 다른 저장소 소속이다.
            node_index boundary { no_node };
            // 부모가 CM-06 컨테이너(build, out …)다.
            bool in_container { false };
        };

        // 사용자 조건의 등급·비용은 설정 파일에서 오므로 계약 밖의 값이 올 수 있다. A·P·R3는 사용자가 줄 수 있는
        // 판정이 아니다 — A는 "규칙이 판단하지 못함", P는 보호, R3는 지우면 안 된다는 뜻이라 후보와 맞지 않는다.
        [[nodiscard]] confidence user_grade(const confidence value) noexcept
        {
            switch (value)
            {
            case confidence::certain:
            case confidence::high:
            case confidence::medium:
                return value;
            default:
                return confidence::medium;
            }
        }

        [[nodiscard]] regen_cost user_cost(const regen_cost value) noexcept
        {
            switch (value)
            {
            case regen_cost::r0_instant:
            case regen_cost::r1_rebuild:
            case regen_cost::r2_redownload:
                return value;
            default:
                return regen_cost::r1_rebuild;
            }
        }

        // 지금 판정 중인 범위에서 살아 있는 사용자 조건·예외와, 그 패턴의 상대 경로가 기준으로 삼는 노드다.
        struct active_exclusion
        {
            const user_exclusion* item { nullptr };
            node_index anchor { no_node };
            // 범위 작업 영역이 지금 판정 범위 안의 하위 폴더다(상위 폴더를 한 작업 영역으로 연 경우). 그 아래 노드에만 맞춘다.
            bool below_anchor_only { false };
            // 지금 판정 범위가 범위 작업 영역의 하위 폴더다. 상대 경로 앞에 붙일 "범위 작업 영역 → 판정 루트" 경로다.
            std::u8string prefix {};
            // 절대 경로는 와일드카드 없이 비교한다. 노드마다 UTF-16으로 풀지 않도록 한 번만 바꾼다.
            std::wstring absolute_pattern {};
            // 판정 루트나 그 조상이 이미 이 예외에 맞는다. 범위 안 모든 노드가 보호다.
            bool covers_scope { false };
        };

        struct active_rule
        {
            const user_artifact_rule* item { nullptr };
            node_index anchor { no_node };
        };

        // CMAKE_INSTALL_PREFIX가 가리키는 설치 위치 후보다(CM-07). 여러 트리가 같은 곳에 설치하면 첫 트리만 근거에 적는다.
        struct install_target
        {
            node_index tree { no_node };
            std::u8string prefix {};
            std::size_t tree_count { 0 };
        };

        struct source_reference
        {
            node_index source { no_node };
            node_index tree { no_node };
            bool local_dependency { false };
        };

        enum class tree_outcome : std::uint8_t
        {
            // 후보를 냈다. 안쪽은 후보가 흡수했다.
            candidate,
            // 인소스(CM-04)로 막았다. 안쪽 판정은 계속한다.
            in_source,
            // 맞은 규칙을 사용자가 껐다. 규칙이 없는 것처럼 다른 규칙을 이어서 본다.
            disabled,
        };

        class classifier_run
        {
        public:
            classifier_run(const scan_result& result, const classify_options& options, const read_text_file& read_file, std::stop_token cancel = {})
                : result_ { result }
                , options_ { options }
                , read_file_ { read_file }
                , cancel_ { std::move(cancel) }
            {
            }

            [[nodiscard]] classification run()
            {
                classification output {};
                output.mode = options_.mode;
                const std::size_t node_count { result_.nodes.size() };
                if (node_count == 0 || cancel_.stop_requested())
                    return output;
                output.node_classes.assign(node_count, display_class::other);
                output.node_verdicts.assign(node_count, -1);
                if (options_.cleanup)
                {
                    // 빠른 정리의 범위와 기준은 이 스캔에서 고정한다. 일반 규칙과 사용자 조건에는 넘기지 않는다.
                    classify_cleanup(*options_.cleanup);
                    if (cancel_.stop_requested())
                        return {};
                    finish(output);
                    return output;
                }
                if (inside_git_metadata(result_.root_path))
                {
                    add_git_metadata_verdict(0);
                    finish(output);
                    return output;
                }

                collect_cache_markers();
                if (cancel_.stop_requested())
                    return {};

                if (options_.mode == open_mode::workspace)
                {
                    output.root_is_cmake_project = result_.root().has(node_flag::has_cmake_lists);
                    output.in_source_build = classify_workspace(0);
                }
                else
                {
                    // 연 폴더 자신은 작업 영역이 아니다. 작업 영역 밖은 예외·.git·링크 같은 보호만 세우고 후보는 내지 않는다.
                    std::unordered_set<node_index> skipped {};
                    walk_outside_workspaces(output.workspaces, skipped);
                    for (const discovered_workspace& workspace : output.workspaces)
                    {
                        if (cancel_.stop_requested())
                            return {};
                        if (workspace.kind == workspace_kind::cmake)
                            output.root_is_cmake_project = true;
                        // 예외가 작업 영역 루트를 통째로 덮었으면 안쪽은 이미 보호다. 판정하면 보호 안에 후보가 생긴다.
                        if (skipped.contains(workspace.node))
                            continue;
                        if (classify_workspace(workspace.node))
                            output.in_source_build = true;
                    }
                    std::stable_sort(output.workspaces.begin(), output.workspaces.end()
                        , [&](const discovered_workspace& a, const discovered_workspace& b)
                        {
                            const std::uint64_t size_a { node_at(a.node).allocated_bytes };
                            const std::uint64_t size_b { node_at(b.node).allocated_bytes };
                            if (size_a != size_b)
                                return size_a > size_b;
                            return a.node < b.node;
                        }
                    );
                }

                // 후보를 만드는 중 멈추면 덜 채운 판정이 있다. 소스 보호나 정렬에서는 완성된 판정만 쓴다.
                if (cancel_.stop_requested())
                    return {};
                protect_source_roots(output.workspaces);
                if (cancel_.stop_requested())
                    return {};
                finish(output);
                return output;
            }

            // 미리 보기: options에 든 사용자 조건(또는 예외) 하나가 맞는 노드를 모은다. 판정과 같은 범위(작업 영역별 anchor,
            // 폴더 열기의 작업 영역 찾기)와 같은 맞춤 함수(matching_user_rule·matching_exclusion)를 탄다. 판정은 맞은 곳에서
            // 멈추지만 여기서는 안쪽도 본다 — 같은 조건의 후보 안쪽 맞춤은 group_rule_preview가 따로 가른다.
            [[nodiscard]] std::vector<node_index> collect_matches(const bool exclusion)
            {
                std::vector<node_index> found {};
                if (cancel_.stop_requested()
                    || result_.nodes.empty()
                    || inside_git_metadata(result_.root_path))
                    return found;

                if (options_.mode == open_mode::workspace)
                {
                    begin_scope(0);
                    collect_scope_matches(0, {}, exclusion, found);
                }
                else
                {
                    // 판정과 같은 길로 작업 영역을 찾는다. 이 걸음이 세우는 보호 판정(drafts_)은 쓰지 않고 버린다.
                    std::vector<discovered_workspace> workspaces {};
                    std::unordered_set<node_index> skipped {};
                    walk_outside_workspaces(workspaces, skipped);
                    if (exclusion)
                    {
                        // 예외는 작업 영역 밖(연 폴더 기준)에도 걸린다. 작업 영역 루트까지는 여기서 보고 그 안은 아래에서 본다.
                        std::unordered_set<node_index> roots {};
                        for (const discovered_workspace& workspace : workspaces)
                            roots.insert(workspace.node);
                        begin_scope(0);
                        collect_scope_matches(0, roots, true, found);
                    }
                    for (const discovered_workspace& workspace : workspaces)
                    {
                        if (cancel_.stop_requested())
                            return {};
                        if (exclusion && skipped.contains(workspace.node))
                            continue;
                        begin_scope(workspace.node);
                        collect_scope_matches(workspace.node, {}, exclusion, found);
                    }
                }
                if (cancel_.stop_requested())
                    return {};
                std::sort(found.begin(), found.end());
                found.erase(std::unique(found.begin(), found.end()), found.end());
                return found;
            }

        private:
            // root 아래를 걸으며 맞춰 본다. .git·재분석 지점 안으로는 판정도 내려가지 않으므로 그 자신만 본다.
            void collect_scope_matches(
                const node_index root
                , const std::unordered_set<node_index>& stop_at
                , const bool exclusion
                , std::vector<node_index>& found
            ) const
            {
                std::vector<node_index> pending {};
                const scan_node& top { node_at(root) };
                for (std::uint32_t position { top.child_count }; position > 0; --position)
                    pending.push_back(result_.child(top, position - 1));

                while (!pending.empty() && !cancel_.stop_requested())
                {
                    const node_index index { pending.back() };
                    pending.pop_back();
                    const bool hit {
                        exclusion
                            ? matching_exclusion(index) != nullptr
                            : matching_user_rule(index) != nullptr
                    };
                    if (hit)
                    {
                        found.push_back(index);
                        // 예외는 안쪽까지 한 번에 보호한다. 산출물 조건만 안쪽의 맞춤을 따로 나눈다.
                        if (exclusion)
                            continue;
                    }

                    const scan_node& current { node_at(index) };
                    if (!current.is_directory()
                        || current.has(node_flag::reparse_point)
                        || name_is(index, u8".git")
                        || stop_at.contains(index))
                        continue;
                    for (std::uint32_t position { current.child_count }; position > 0; --position)
                        pending.push_back(result_.child(current, position - 1));
                }
            }

            [[nodiscard]] bool cleanup_blocked(const node_index index) const noexcept
            {
                const scan_node& item { node_at(index) };
                // 스캐너가 루트에는 별도 플래그를 세우지 않으므로 원본 속성도 본다.
                // SYSTEM, REPARSE_POINT, OFFLINE, RECALL_ON_OPEN, RECALL_ON_DATA_ACCESS 순이다.
                constexpr std::uint32_t unsafe_attributes { 0x04U | 0x400U | 0x1000U | 0x40000U | 0x400000U };
                return (item.attributes & unsafe_attributes) != 0
                    || item.has(node_flag::reparse_point | node_flag::cloud_placeholder | node_flag::access_denied)
                    || item.has(node_flag::has_git_marker | node_flag::has_cmake_cache | node_flag::has_cmake_lists | node_flag::has_vs_user_settings)
                    || item.name.starts_with(u8".")
                    ;
            }

            // 원본이나 설정의 임시 사본도 보존한다. settings.json.tmp 같은 파일은 확장자를 한 번 벗겨 확인한다.
            [[nodiscard]] static bool cleanup_sensitive_file(const std::u8string_view name) noexcept
            {
                constexpr std::u8string_view extensions[] {
                    u8".ini", u8".cfg", u8".conf", u8".config", u8".json", u8".xml", u8".yaml", u8".yml", u8".toml", u8".db", u8".sqlite"
                    , u8".txt", u8".doc", u8".docx", u8".pdf", u8".xlsx", u8".pptx"
                };
                return looks_hand_managed_file(name, true)
                    || has_extension(name, extensions)
                    || equals_ascii_nocase(name, u8"Cookies")
                    || equals_ascii_nocase(name, u8"History")
                    || equals_ascii_nocase(name, u8"Bookmarks")
                    || equals_ascii_nocase(name, u8"Login Data")
                    || equals_ascii_nocase(name, u8"Preferences")
                    ;
            }

            [[nodiscard]] bool temp_directory_blocked(const node_index index) const
            {
                if (cleanup_blocked(index) || matching_exclusion(index) != nullptr)
                    return true;
                // 폴더마다 한 번만 살핀다. 같은 임시 폴더에 놓인 개별 문서 때문에 루트 전체를 막지는 않는다.
                const scan_node& folder { node_at(index) };
                for (std::uint32_t position { 0 }; position < folder.child_count; ++position)
                {
                    const scan_node& child { node_at(result_.child(folder, position)) };
                    if (cancel_.stop_requested() || equals_ascii_nocase(child.name, u8".git"))
                        return true;
                    if (child.is_directory())
                        continue;
                    if (is_project_or_settings_file(child.name)
                        || equals_ascii_nocase(child.name, u8"CMakeCache.txt")
                        || (index != 0 && looks_hand_managed_file(child.name, true, false)))
                        return true;
                }
                return false;
            }

            void classify_temp_files()
            {
                constexpr std::int64_t seven_days { 7LL * 24 * 60 * 60 * 10'000'000 };
                if (result_.scanned_at <= seven_days)
                    return;
                const std::int64_t cutoff { result_.scanned_at - seven_days };
                constexpr std::u8string_view extensions[] { u8".tmp", u8".temp", u8".log", u8".dmp" };
                const artifact_rule& rule { rule_of(u8"QT-01") };
                std::vector<node_index> pending { 0 };
                while (!pending.empty() && !cancel_.stop_requested())
                {
                    const node_index index { pending.back() };
                    pending.pop_back();
                    if (temp_directory_blocked(index))
                        continue;
                    const scan_node& folder { node_at(index) };
                    for (std::uint32_t position { 0 }; position < folder.child_count; ++position)
                    {
                        if (cancel_.stop_requested())
                            return;
                        const node_index child { result_.child(folder, position) };
                        const scan_node& item { node_at(child) };
                        if (item.is_directory())
                        {
                            pending.push_back(child);
                            continue;
                        }
                        if (item.newest_write_time <= 0 || item.newest_write_time > cutoff
                            || !has_extension(item.name, extensions)
                            || cleanup_blocked(child)
                            || cleanup_sensitive_file(std::u8string_view { item.name }.substr(0, item.name.rfind(u8'.')))
                            || matching_exclusion(child) != nullptr)
                            continue;
                        verdict value { make_verdict(child, rule) };
                        value.evidence.emplace_back(rule.summary);
                        drafts_.push_back({ std::move(value), false });
                    }
                }
            }

            // 캐시 인덱스와 데이터가 따로 남지 않도록 지정한 폴더 하나만 통째로 판정한다.
            [[nodiscard]] bool whole_cache_allowed(const node_index cache) const
            {
                if (result_.error_count != 0 || !result_.failures.empty()
                    || node_at(cache).has(node_flag::contains_reparse_point | node_flag::contains_git_marker))
                    return false;
                bool has_data { false };
                std::vector<node_index> pending { cache };
                while (!pending.empty())
                {
                    const node_index index { pending.back() };
                    pending.pop_back();
                    if (cancel_.stop_requested() || cleanup_blocked(index) || matching_exclusion(index) != nullptr)
                        return false;
                    const scan_node& folder { node_at(index) };
                    for (std::uint32_t position { 0 }; position < folder.child_count; ++position)
                    {
                        if (cancel_.stop_requested())
                            return false;
                        const node_index child { result_.child(folder, position) };
                        const scan_node& item { node_at(child) };
                        if (item.is_directory())
                        {
                            pending.push_back(child);
                            continue;
                        }
                        if (cleanup_blocked(child) || cleanup_sensitive_file(item.name) || matching_exclusion(child) != nullptr)
                            return false;
                        has_data = has_data || item.logical_bytes > 0 || item.allocated_bytes > 0;
                    }
                }
                return has_data;
            }

            void classify_cleanup(const cleanup_location& location)
            {
                const std::filesystem::path root { result_.root_path };
                if (result_.cancelled || !result_.root().is_directory() || cleanup_blocked(0)
                    || !root.is_absolute() || root == root.root_path() || root != root.lexically_normal()
                    || inside_git_metadata(result_.root_path) || !same_path(result_.root_path, cleanup_scan_root(location)))
                    return;
                begin_scope(0);
                if (location.kind == cleanup_location_kind::user_temp || location.kind == cleanup_location_kind::windows_temp)
                {
                    if (same_path(root.filename().wstring(), L"Temp"))
                        classify_temp_files();
                    return;
                }
                if (!is_browser_cache(location.kind))
                    return;
                const bool firefox { location.kind == cleanup_location_kind::firefox };
                if (!same_path(root.filename().wstring(), firefox ? L"cache2" : L"Cache"))
                    return;
                const node_index cache { find_child(0, firefox ? u8"entries" : u8"Cache_Data") };
                if (cache == no_node || !node_at(cache).is_directory()
                    || absolute_path(cache) != location.path || !whole_cache_allowed(cache))
                    return;
                const artifact_rule& rule { rule_of(u8"QC-01") };
                verdict value { make_verdict(cache, rule) };
                value.evidence.emplace_back(rule.summary);
                drafts_.push_back({ std::move(value), false });
            }

            // 작업 영역 하나를 그것만 연 것처럼 판정한다. 루트는 판정 대상이 아니고(PR-07), 그 안의 .git은 경계가 아니다.
            // 인소스 빌드(루트에 CMakeCache.txt)였으면 true다.
            bool classify_workspace(const node_index root)
            {
                begin_scope(root);
                bool in_source { false };
                if (node_at(root).has(node_flag::has_cmake_cache))
                {
                    in_source = true;
                    note_inner_source_root(root);
                    verdict value { make_verdict(root, rule_of(u8"CM-04")) };
                    value.unit = delete_unit_kind::none;
                    value.evidence.push_back(tr(u8"domain.evidence.root_cache"));
                    value.evidence.push_back(tr(u8"domain.evidence.in_source_cleanup"));
                    value.expected_marker = marker_path(root);
                    drafts_.push_back({ std::move(value), true });
                }
                collect_install_targets();
                if (cancel_.stop_requested())
                    return in_source;
                push_children(root, no_node, false);

                while (!stack_.empty())
                {
                    if (cancel_.stop_requested())
                    {
                        stack_.clear();
                        break;
                    }
                    const pending_visit visit { stack_.back() };
                    stack_.pop_back();
                    visit_node(visit);
                }
                return in_source;
            }

            // 판정 범위(작업 영역 루트)를 바꾸고, 그 범위에서 살아 있는 사용자 조건·예외를 고른다.
            void begin_scope(const node_index root)
            {
                scope_root_ = root;
                scope_path_ = absolute_path(root);
                install_targets_.clear();
                active_exclusions_.clear();
                active_rules_.clear();

                const user_rule_set& rules { options_.user_rules };
                for (const user_exclusion& item : rules.exclusions)
                {
                    if (!item.enabled)
                        continue;
                    active_exclusion entry {};
                    entry.item = &item;
                    if (!scope_anchor(item.workspace, true, entry.anchor)
                        && !nested_exclusion_scope(item, entry))
                        continue;
                    if (item.kind == user_match_kind::relative_path
                        && looks_absolute(item.pattern))
                    {
                        entry.absolute_pattern = utf8_to_wide(as_chars(item.pattern));
                        // 예외 자신이나 그 아래를 따로 열면 그 경로가 방문할 자식 목록에 없다.
                        entry.covers_scope = is_path_under(scope_path_, entry.absolute_pattern);
                    }
                    else if (item.workspace.empty() && item.kind == user_match_kind::folder_name)
                    {
                        // 같은 이름 모두를 예외로 둔 뒤 그 폴더나 자손을 직접 열면 이전 조상은 스캔에 없다.
                        std::wstring_view path { comparable_view(scope_path_) };
                        if (path.size() >= 2 && path[1] == L':')
                            path.remove_prefix(2);
                        std::wstring normalized { path };
                        std::replace(normalized.begin(), normalized.end(), L'/', L'\\');
                        entry.covers_scope = prefix_matches(item, wide_to_utf8(normalized));
                    }
                    else if (item.workspace.empty() && item.kind == user_match_kind::contains_file)
                        entry.covers_scope = prefix_matches(item, {});
                    active_exclusions_.push_back(std::move(entry));
                }
                for (const user_artifact_rule& item : rules.rules)
                {
                    node_index anchor { no_node };
                    if (item.enabled
                        && scope_anchor(item.workspace, false, anchor))
                        active_rules_.push_back({ &item, anchor });
                }
            }

            // 범위가 비면 지금 작업 영역 루트가 기준이다. 범위가 있으면 지금 작업 영역 루트일 때만 쓴다.
            // 예외만은 범위가 연 폴더 자신이어도 쓴다(그때 기준은 연 폴더다). 폴더 열기에서 화면이 "지금 연 폴더"를 범위로
            // 적어 넣을 수 있는데, 그 예외가 조용히 사라지면 보호가 풀린다. 후보 조건은 계약대로 넓히지 않는다.
            [[nodiscard]] bool scope_anchor(const std::u8string_view workspace, const bool allow_opened_folder, node_index& anchor) const
            {
                if (workspace.empty())
                {
                    anchor = scope_root_;
                    return true;
                }
                const std::wstring path { utf8_to_wide(as_chars(workspace)) };
                if (same_path(path, scope_path_))
                {
                    anchor = scope_root_;
                    return true;
                }
                if (allow_opened_folder
                    && same_path(path, result_.root_path))
                {
                    anchor = 0;
                    return true;
                }
                return false;
            }

            // 예외의 범위 작업 영역이 지금 판정 범위와 겹치면 살린다. 사람이 작업 영역을 열고 예외를 건 뒤 그 상위 폴더를 한
            // 작업 영역으로 열거나(범위가 판정 범위 안), 작업 영역의 하위 폴더를 열면(판정 범위가 범위 안) 예외가 조용히
            // 꺼져 예외 폴더가 빌드 트리째 휴지통으로 갔다(실측). 보호만 늘리는 쪽이라 산출물 조건은 넓히지 않는다.
            [[nodiscard]] bool nested_exclusion_scope(const user_exclusion& item, active_exclusion& entry) const
            {
                if (item.workspace.empty())
                    return false;
                const std::wstring path { utf8_to_wide(as_chars(item.workspace)) };
                if (is_path_under(path, scope_path_))
                {
                    const node_index anchor { find_by_absolute_path(path) };
                    if (anchor == no_node
                        || !node_at(anchor).is_directory()
                        || node_at(anchor).has(node_flag::reparse_point))
                        return false;
                    entry.anchor = anchor;
                    entry.below_anchor_only = true;
                    return true;
                }
                if (!is_path_under(scope_path_, path))
                    return false;

                std::wstring_view rest { comparable_view(scope_path_) };
                rest.remove_prefix(std::min(rest.size(), comparable_view(path).size()));
                while (!rest.empty()
                    && is_separator(rest.front()))
                    rest.remove_prefix(1);
                std::wstring normalized { rest };
                std::replace(normalized.begin(), normalized.end(), L'/', L'\\');
                entry.anchor = scope_root_;
                entry.prefix = wide_to_utf8(normalized);
                entry.covers_scope = prefix_matches(item, entry.prefix);
                return true;
            }

            // 판정 루트나 범위 작업 영역 안의 그 조상이 예외에 맞는지 본다(prefix는 범위 작업 영역 → 판정 루트).
            [[nodiscard]] bool prefix_matches(const user_exclusion& item, const std::u8string_view prefix) const
            {
                std::u8string partial {};
                std::size_t start { 0 };
                while (start < prefix.size())
                {
                    std::size_t end { prefix.find(u8'\\', start) };
                    if (end == std::u8string_view::npos)
                        end = prefix.size();
                    const std::u8string_view component { prefix.substr(start, end - start) };
                    if (!partial.empty())
                        partial.push_back(u8'\\');
                    partial.append(component);
                    switch (item.kind)
                    {
                    case user_match_kind::relative_path:
                        if (match_wildcard(item.pattern, partial, true))
                            return true;
                        break;
                    case user_match_kind::folder_name:
                        if (match_wildcard(item.pattern, component, false))
                            return true;
                        break;
                    default:
                        break;
                    }
                    start = end + 1;
                }
                // 판정 루트 바로 아래에 맞는 이름이 있으면 루트 자신이 "안에 든 파일" 예외에 맞는다.
                if (item.kind == user_match_kind::contains_file)
                {
                    bool found { false };
                    for_each_child(scope_root_, [&](const node_index child)
                    {
                        found = found || match_wildcard(item.pattern, name_of(child), false);
                    });
                    return found;
                }
                return false;
            }

            [[nodiscard]] std::u8string marker_path(const node_index tree) const
            {
                const std::u8string relative { relative_path(0, tree) };
                return relative.empty() ? std::u8string { u8"CMakeCache.txt" } : relative + u8"\\CMakeCache.txt";
            }

            // 폴더 열기(S8)에서 작업 영역을 찾으며 그 밖의 노드를 판정한다. 찾은 작업 영역 안으로는 내려가지 않는다
            // (그 안의 중첩 저장소는 그 작업 영역의 경계로 남는다). 작업 영역 밖에는 후보를 내지 않는다.
            void walk_outside_workspaces(std::vector<discovered_workspace>& workspaces, std::unordered_set<node_index>& skipped)
            {
                begin_scope(0);
                std::vector<std::pair<node_index, workspace_search>> pending {};
                const scan_node& root { node_at(0) };
                const workspace_search root_search { workspace_search_in(workspace_search::all, root.name) };
                for (std::uint32_t position { root.child_count }; position > 0; --position)
                    pending.emplace_back(result_.child(root, position - 1), root_search);

                while (!pending.empty() && !cancel_.stop_requested())
                {
                    const auto [index, parent_search] { pending.back() };
                    pending.pop_back();
                    const scan_node& current { node_at(index) };
                    const workspace_search search { current.is_directory() ? workspace_search_in(parent_search, current.name) : workspace_search::none };
                    const auto workspace { current.has(node_flag::reparse_point) ? std::nullopt : directory_kind(result_, index, search) };
                    if (workspace.has_value())
                        workspaces.push_back({ .node = index, .kind = *workspace, .has_git = current.has(node_flag::has_git_marker) });

                    if (const user_exclusion* const item { matching_exclusion(index) }; item != nullptr)
                    {
                        add_exclusion_verdict(index, *item);
                        if (workspace.has_value())
                            skipped.insert(index);
                        continue;
                    }
                    if (name_is(index, u8".git"))
                    {
                        if (current.is_directory())
                            add_git_metadata_verdict(index);
                        continue;
                    }
                    if (current.has(node_flag::reparse_point))
                    {
                        add_link_verdict(index);
                        continue;
                    }
                    // 작업 영역을 찾지 않는 곳에서도 예외와 링크 보호는 계속 검사한다.
                    if (workspace.has_value() || !current.is_directory())
                        continue;
                    for (std::uint32_t position { current.child_count }; position > 0; --position)
                        pending.emplace_back(result_.child(current, position - 1), search);
                }
            }

            // 작업 영역 찾기와 열기 방식 바로잡기(effective_open_mode)가 같은 판단을 쓴다(classifier.h).
            [[nodiscard]] bool is_workspace_root(const node_index index) const
            {
                return wsc::is_workspace_root(result_, index);
            }

            [[nodiscard]] const scan_node& node_at(const node_index index) const noexcept
            {
                return result_.nodes[index];
            }

            [[nodiscard]] std::u8string_view name_of(const node_index index) const noexcept
            {
                return node_at(index).name;
            }

            [[nodiscard]] bool name_is(const node_index index, const std::u8string_view expected) const noexcept
            {
                return equals_ascii_nocase(name_of(index), expected);
            }

            [[nodiscard]] node_index parent_of(const node_index index) const noexcept
            {
                return node_at(index).parent;
            }

            template<typename child_action>
            void for_each_child(const node_index index, child_action&& action) const
            {
                const scan_node& parent { node_at(index) };
                for (std::uint32_t position { 0 }; position < parent.child_count; ++position)
                    action(result_.child(parent, position));
            }

            void push_children(const node_index index, const node_index boundary, const bool in_container)
            {
                // 스택이라 뒤에서부터 넣어 앞(큰) 자식부터 방문한다. 순서가 결과를 바꾸지는 않지만 디버깅이 쉽다.
                const scan_node& parent { node_at(index) };
                for (std::uint32_t position { parent.child_count }; position > 0; --position)
                    stack_.push_back({ result_.child(parent, position - 1), boundary, in_container });
            }

            [[nodiscard]] std::u8string relative_path(const node_index ancestor, const node_index index) const
            {
                std::vector<node_index> chain {};
                for (node_index current { index }; current != ancestor && current != no_node; current = parent_of(current))
                    chain.push_back(current);

                std::u8string path {};
                for (auto iterator { chain.rbegin() }; iterator != chain.rend(); ++iterator)
                {
                    if (!path.empty())
                        path.push_back(u8'\\');
                    path.append(name_of(*iterator));
                }
                return path;
            }

            // scan_model의 node_absolute_path와 같은 값이다. 분류기만 따로 빌드·테스트할 수 있게 여기서 조립한다.
            [[nodiscard]] std::wstring absolute_path(const node_index index) const
            {
                std::wstring path { result_.root_path };
                while (!path.empty()
                    && is_separator(path.back()))
                    path.pop_back();
                const std::u8string relative { relative_path(0, index) };
                if (!relative.empty())
                {
                    path.push_back(L'\\');
                    path.append(utf8_to_wide(as_chars(relative)));
                }
                return path;
            }

            // 작업 영역 루트 아래의 절대 경로로 노드를 찾는다. 루트 밖이거나 없으면 no_node다.
            [[nodiscard]] node_index find_by_absolute_path(const std::wstring_view absolute) const
            {
                if (!is_path_under(absolute, result_.root_path))
                    return no_node;
                std::wstring_view rest { comparable_view(absolute) };
                rest.remove_prefix(std::min(rest.size(), comparable_view(result_.root_path).size()));

                node_index current { 0 };
                while (!rest.empty())
                {
                    while (!rest.empty()
                        && is_separator(rest.front()))
                        rest.remove_prefix(1);
                    if (rest.empty())
                        break;

                    std::size_t end { 0 };
                    while (end < rest.size()
                        && !is_separator(rest[end]))
                        ++end;
                    const std::wstring_view component { rest.substr(0, end) };
                    rest.remove_prefix(end);

                    node_index found { no_node };
                    for_each_child(current, [&](const node_index child)
                    {
                        if (found == no_node
                            && equal_folded(utf8_to_wide(as_chars(name_of(child))), component))
                            found = child;
                    });
                    if (found == no_node)
                        return no_node;
                    current = found;
                }
                return current;
            }

            [[nodiscard]] std::optional<std::string> read_text(const std::wstring& path) const
            {
                // 마커 읽기는 디스크를 기다릴 수 있어 다음 묶음까지 미루지 않고 매번 멈춤을 본다.
                if (!read_file_ || cancel_.stop_requested())
                    return std::nullopt;
                return read_file_(path);
            }

            // 컨테이너 하위를 A로 두기 전에, 더 아래에 빌드 트리가 있는지 알아야 한다(`build\sub\vs2026` 같은 배치).
            // 노드마다 한 번만 세려고 전위 순서를 거꾸로 돌며 자식 → 부모로 올린다.
            void collect_cache_markers()
            {
                subtree_has_cmake_cache_.assign(result_.nodes.size(), 0);
                std::vector<node_index> order {};
                order.reserve(result_.nodes.size());
                std::vector<node_index> pending { 0 };
                while (!pending.empty())
                {
                    if (cancel_.stop_requested())
                        return;
                    const node_index current { pending.back() };
                    pending.pop_back();
                    order.push_back(current);
                    if (current != 0
                        && (name_is(current, u8".git") || node_at(current).has(node_flag::reparse_point)))
                        continue;
                    // 확인된 트리 속이나 예외 안의 캐시는 따로 판정하지 않는다. 그 캐시도 다른 후보를 로컬 소스로 쓸 수 있다.
                    if (node_at(current).has(node_flag::has_cmake_cache) && !is_unseen(current))
                    {
                        if (const auto& cache { cache_for(current) }; cache)
                            note_cache_sources(current, *cache);
                    }
                    for_each_child(current, [&](const node_index child)
                    {
                        pending.push_back(child);
                    });
                }

                for (auto iterator { order.rbegin() }; iterator != order.rend(); ++iterator)
                {
                    if (cancel_.stop_requested())
                        return;
                    const scan_node& current { node_at(*iterator) };
                    if (current.is_directory()
                        && current.has(node_flag::has_cmake_cache))
                        subtree_has_cmake_cache_[*iterator] = 1;
                    if (subtree_has_cmake_cache_[*iterator] != 0
                        && current.parent != no_node
                        && !name_is(*iterator, u8".git"))
                        subtree_has_cmake_cache_[current.parent] = 1;
                }
            }

            [[nodiscard]] static bool is_container_name(const std::u8string_view name) noexcept
            {
                return equals_ascii_nocase(name, u8"build")
                    || equals_ascii_nocase(name, u8"out")
                    || equals_ascii_nocase(name, u8"bld")
                    || equals_ascii_nocase(name, u8"_build")
                    || starts_with_ascii_nocase(name, u8"build-")
                    || starts_with_ascii_nocase(name, u8"cmake-build-")
                    ;
            }

            [[nodiscard]] bool is_container(const node_index index) const noexcept
            {
                const scan_node& current { node_at(index) };
                return current.is_directory()
                    && !current.has(node_flag::has_cmake_cache)
                    && is_container_name(current.name)
                    ;
            }

            // FetchContent 클론의 .git은 폴더다. 이름만 같은 worktree·서브모듈(.git 파일)은 이 예외를 받지 않는다.
            [[nodiscard]] bool is_fetchcontent_clone(const node_index index, const node_index tree) const noexcept
            {
                const node_index parent { parent_of(index) };
                if (parent == no_node
                    || parent_of(parent) != tree
                    || !node_at(index).has(node_flag::has_git_marker)
                    || !name_is(parent, u8"_deps")
                    || !ends_with_ascii_nocase(name_of(index), u8"-src"))
                    return false;
                const node_index git { find_child(index, u8".git") };
                return git != no_node
                    && node_at(git).is_directory()
                    && !node_at(git).has(node_flag::reparse_point | node_flag::cloud_placeholder | node_flag::access_denied)
                    ;
            }

            [[nodiscard]] node_index find_child(const node_index index, const std::u8string_view name) const noexcept
            {
                node_index found { no_node };
                for_each_child(index, [&](const node_index child)
                {
                    if (found == no_node
                        && equals_ascii_nocase(name_of(child), name))
                        found = child;
                });
                return found;
            }

            // luil의 `third_party/skia-prep`처럼 스크립트가 받는 폴더는 같은 이름의 .json 고정 파일을 형제로 둔다.
            // `skia-prep-archives`는 따로 .json이 없고 `skia-prep.json`을 같이 쓴다.
            [[nodiscard]] bool is_prepared_download(const node_index index) const
            {
                const std::u8string_view name { name_of(index) };
                std::u8string base {};
                if (ends_with_ascii_nocase(name, u8"-prep"))
                    base.assign(name);
                else if (ends_with_ascii_nocase(name, u8"-prep-archives"))
                    base.assign(name.substr(0, name.size() - std::u8string_view { u8"-archives" }.size()));
                else
                    return false;

                const node_index parent { parent_of(index) };
                if (parent == no_node)
                    return false;
                const node_index pin { find_child(parent, base + u8".json") };
                return pin != no_node
                    && !node_at(pin).is_directory()
                    ;
            }

            [[nodiscard]] bool is_vs_output_name(const node_index index) const noexcept
            {
                return name_is(index, u8"Debug")
                    || name_is(index, u8"Release")
                    ;
            }

            [[nodiscard]] bool has_platform_parent(const node_index index) const noexcept
            {
                const node_index parent { parent_of(index) };
                return parent != no_node
                    && (name_is(parent, u8"x64") || name_is(parent, u8"Win32") || name_is(parent, u8"ARM64"))
                    ;
            }

            // 새 규칙은 열거된 일반 파일·폴더만 표식으로 쓴다. 링크나 클라우드 파일을 따라가서 확인하지 않는다.
            [[nodiscard]] bool usable_marker(const node_index index, const bool directory) const noexcept
            {
                if (index == no_node)
                    return false;
                const scan_node& item { node_at(index) };
                return item.is_directory() == directory
                    && !item.has(node_flag::reparse_point | node_flag::cloud_placeholder | node_flag::access_denied);
            }

            [[nodiscard]] bool has_marker(const node_index index, const std::u8string_view name, const bool directory = false) const noexcept
            {
                return usable_marker(find_child(index, name), directory);
            }

            [[nodiscard]] bool has_file_ending(const node_index index, const std::span<const std::u8string_view> suffixes) const
            {
                const scan_node& folder { node_at(index) };
                for (std::uint32_t position { 0 }; position < folder.child_count; ++position)
                {
                    const node_index child { result_.child(folder, position) };
                    if (usable_marker(child, false) && has_extension(name_of(child), suffixes))
                        return true;
                }
                return false;
            }

            [[nodiscard]] bool dotnet_project(const node_index parent) const
            {
                return parent != no_node && has_file_ending(parent, dotnet_extensions);
            }

            // bin/Debug/net8.0 같은 기본 배치까지만 확인한다. bin이라는 이름만으로 실행 파일을 지우지 않는다.
            [[nodiscard]] bool dotnet_output(const node_index index) const
            {
                constexpr std::u8string_view outputs[] { u8".dll", u8".deps.json", u8".runtimeconfig.json", u8".AssemblyInfo.cs" };
                if (has_file_ending(index, outputs))
                    return true;
                const scan_node& folder { node_at(index) };
                for (std::uint32_t position { 0 }; position < folder.child_count; ++position)
                {
                    const node_index child { result_.child(folder, position) };
                    if (usable_marker(child, true) && starts_with_ascii_nocase(name_of(child), u8"net") && has_file_ending(child, outputs))
                        return true;
                }
                return false;
            }

            [[nodiscard]] bool gradle_project(const node_index parent) const noexcept
            {
                return has_marker(parent, u8"build.gradle") || has_marker(parent, u8"build.gradle.kts");
            }

            [[nodiscard]] bool node_project(const node_index parent) const noexcept
            {
                return has_marker(parent, u8"package.json") || has_marker(parent, u8"package-lock.json")
                    || has_marker(parent, u8"pnpm-lock.yaml") || has_marker(parent, u8"yarn.lock")
                    || has_marker(parent, u8"bun.lock") || has_marker(parent, u8"bun.lockb");
            }

            [[nodiscard]] bool cache_tag(const node_index index) const
            {
                const node_index tag { find_child(index, u8"CACHEDIR.TAG") };
                if (!usable_marker(tag, false) || node_at(tag).logical_bytes > 64 * 1024 || matching_exclusion(tag) != nullptr)
                    return false;
                // Cache Directory Tagging Specification의 첫 43바이트다. 파일명만 같거나 서명 앞에 공백이 있어도 인정하지 않는다.
                const auto contents { read_text(absolute_path(tag)) };
                return contents && contents->starts_with("Signature: 8a477f597d28d172789f06886806bc55");
            }

            [[nodiscard]] const artifact_rule* match_project_output(const node_index index) const
            {
                const node_index parent { parent_of(index) };
                if (parent == no_node || is_unseen(index) || subtree_has_cmake_cache_[index] != 0)
                    return nullptr;
                if (name_is(index, u8"node_modules") && node_project(parent))
                    return &rule_of(u8"JS-01");

                if ((name_is(index, u8".next") && (has_marker(index, u8"cache", true) || has_marker(index, u8"BUILD_ID") || has_marker(index, u8"static", true)))
                    || (name_is(index, u8".nuxt") && (has_marker(index, u8"tsconfig.json") || has_marker(index, u8"dist", true)))
                    || (name_is(index, u8".svelte-kit") && (has_marker(index, u8"generated", true) || has_marker(index, u8"output", true)))
                    || (name_is(index, u8".parcel-cache") && has_marker(index, u8"data.mdb")))
                {
                    if (has_marker(parent, u8"package.json"))
                        return &rule_of(u8"JS-02");
                }

                if (name_is(index, u8".pytest_cache") || name_is(index, u8".mypy_cache") || name_is(index, u8".ruff_cache"))
                {
                    if (has_marker(parent, u8"pyproject.toml") || has_marker(parent, u8"setup.py") || has_marker(parent, u8"requirements.txt")
                        || (name_is(index, u8".pytest_cache") && has_marker(index, u8"v", true)) || cache_tag(index))
                        return &rule_of(u8"PY-01");
                }

                if (name_is(index, u8"target"))
                {
                    if (has_marker(parent, u8"Cargo.toml"))
                    {
                        if (has_marker(index, u8".rustc_info.json") || cache_tag(index))
                            return &rule_of(u8"RS-01");
                        for (const auto config : { u8"debug", u8"release" })
                        {
                            const node_index profile { find_child(index, config) };
                            if (usable_marker(profile, true) && (has_marker(profile, u8".fingerprint", true) || has_marker(profile, u8"deps", true)))
                                return &rule_of(u8"RS-01");
                        }
                    }
                    if (has_marker(parent, u8"pom.xml")
                        && (has_marker(index, u8"classes", true) || has_marker(index, u8"test-classes", true)
                            || has_marker(index, u8"maven-status", true) || has_marker(index, u8"maven-archiver", true)
                            || has_marker(index, u8"surefire-reports", true)))
                        return &rule_of(u8"JV-01");
                }
                if (name_is(index, u8"build") && gradle_project(parent)
                    && (has_marker(index, u8"classes", true) || has_marker(index, u8"libs", true)
                        || has_marker(index, u8"intermediates", true) || has_marker(index, u8"test-results", true)))
                    return &rule_of(u8"JV-02");

                if ((name_is(index, u8"obj") || name_is(index, u8"bin")) && dotnet_project(parent))
                {
                    if (name_is(index, u8"obj") && (has_marker(index, u8"project.assets.json") || has_marker(index, u8"project.nuget.cache")))
                        return &rule_of(u8"DN-01");
                    for (const auto config : { u8"Debug", u8"Release" })
                    {
                        const node_index profile { find_child(index, config) };
                        if (usable_marker(profile, true) && dotnet_output(profile))
                            return &rule_of(u8"DN-01");
                    }
                }
                return nullptr;
            }

            [[nodiscard]] const artifact_rule* match_file_rule(const node_index index) const
            {
                if (!usable_marker(index, false))
                    return nullptr;
                const std::u8string_view name { name_of(index) };
                if (ends_with_ascii_nocase(name, u8".tsbuildinfo"))
                    return enabled_or_null(&rule_of(u8"JS-03"));
                if (name_is(index, u8"Thumbs.db") || name_is(index, u8"ehthumbs.db"))
                    return enabled_or_null(&rule_of(u8"FS-02"));
                if ((name.size() > 4 && ends_with_ascii_nocase(name, u8".tmp"))
                    || (name.size() > 5 && ends_with_ascii_nocase(name, u8".temp")))
                    return enabled_or_null(&rule_of(u8"FS-01"));
                return nullptr;
            }

            // 이름 규칙 중 빌드 트리 밖에서만 쓰는 것이다. 흡수 근거와 새 후보가 같은 표를 쓰게 한 곳에 둔다.
            // 사용자가 끈 규칙은 맞지 않은 것으로 돌려준다 — 그러면 그 폴더 안을 이어서 판정한다.
            [[nodiscard]] const artifact_rule* match_name_rule(const node_index index) const
            {
                return enabled_or_null(match_builtin_name_rule(index));
            }

            [[nodiscard]] const artifact_rule* match_builtin_name_rule(const node_index index) const
            {
                if (!node_at(index).is_directory())
                    return nullptr;
                if (name_is(index, u8".vs"))
                    return &rule_of(u8"VS-03");
                if (name_is(index, u8"ipch"))
                    return &rule_of(u8"VS-04");
                if (name_is(index, u8"__pycache__"))
                    return &rule_of(u8"OT-09");
                if (is_prepared_download(index))
                    return &rule_of(u8"OT-08");
                if (is_vs_output_name(index))
                {
                    // .NET과 Cargo의 출력 규칙을 꺼도 내부 Debug·Release가 VS 규칙으로 다시 나타나지 않게 한다.
                    const node_index parent { parent_of(index) };
                    const node_index project { parent == no_node ? no_node : parent_of(parent) };
                    if (project != no_node
                        && (((name_is(parent, u8"bin") || name_is(parent, u8"obj")) && dotnet_project(project))
                            || (name_is(parent, u8"target") && has_marker(project, u8"Cargo.toml"))))
                        return nullptr;
                    return has_platform_parent(index) ? &rule_of(u8"VS-07") : &rule_of(u8"VS-08");
                }
                return match_project_output(index);
            }

            // 후보 안에서 다시 만난 후보다. 따로 행을 만들지 않고 바깥 후보의 근거로 흡수한다.
            [[nodiscard]] const artifact_rule* match_absorbed(const node_index index, const bool inside_build_tree) const
            {
                const scan_node& current { node_at(index) };
                if (!current.is_directory())
                    return nullptr;
                if (current.has(node_flag::has_cmake_cache))
                    return &rule_of(u8"CM-01");
                if (name_is(index, u8"_deps"))
                    return &rule_of(u8"CM-11");
                if (name_is(index, u8"vcpkg_installed"))
                    return &rule_of(u8"CM-12");
                // 별도 행을 끈 경우에도 상위 후보를 지우면 의존성을 다시 설치해야 한다.
                if (name_is(index, u8"node_modules") && node_project(parent_of(index)))
                    return &rule_of(u8"JS-01");
                // 빌드 트리 안의 Debug·Release 같은 폴더는 생성기가 늘 만드는 것이라 흡수 근거에서 뺀다.
                if (inside_build_tree)
                    return nullptr;
                return match_name_rule(index);
            }

            [[nodiscard]] bool has_vs_user_settings_below(const node_index index) const
            {
                std::vector<node_index> pending { index };
                while (!pending.empty() && !cancel_.stop_requested())
                {
                    const node_index current { pending.back() };
                    pending.pop_back();
                    const scan_node& value { node_at(current) };
                    if (value.has(node_flag::has_vs_user_settings)
                        || equals_ascii_nocase(value.name, u8"tasks.vs.json")
                        || equals_ascii_nocase(value.name, u8"launch.vs.json")
                        || ends_with_ascii_nocase(value.name, u8".suo"))
                        return true;
                    if (value.has(node_flag::reparse_point))
                        continue;
                    for_each_child(current, [&](const node_index child)
                    {
                        pending.push_back(child);
                    });
                }
                return false;
            }

            // 사용자가 끈 기본 규칙인지 본다. 보호 등급 규칙(PR-*, CM-04)은 끄지 못한다 — 끄면 그 자리를 다른 후보가
            // 차지해 지울 수 있게 되기 때문이다. can_disable_builtin_rule과 같은 기준이고, 설정 파일에 들어 있어도 여기서 다시 막는다.
            [[nodiscard]] bool rule_enabled(const std::u8string_view id) const noexcept
            {
                const artifact_rule* const rule { find_rule(id) };
                if (rule == nullptr
                    || rule->base_confidence == confidence::protected_
                    || id.starts_with(u8"PR-"))
                    return true;
                const std::vector<std::u8string>& disabled { options_.user_rules.disabled_rules };
                return std::find(disabled.begin(), disabled.end(), id) == disabled.end();
            }

            [[nodiscard]] const artifact_rule* enabled_or_null(const artifact_rule* const rule) const noexcept
            {
                return rule != nullptr && rule_enabled(rule->id) ? rule : nullptr;
            }

            // 사용자 조건·예외의 패턴이 노드와 맞는지 본다. 기준 노드(anchor) 자신은 맞추지 않는다 — 작업 영역 루트나 연 폴더를
            // 통째로 후보·예외로 만들 길을 막는다.
            [[nodiscard]] bool user_pattern_matches(
                const user_match_kind kind
                , const std::u8string_view pattern
                , const node_index anchor
                , const node_index index
            ) const
            {
                if (index == anchor
                    || pattern.empty())
                    return false;

                const scan_node& current { node_at(index) };
                switch (kind)
                {
                case user_match_kind::folder_name:
                    return current.is_directory()
                        && match_wildcard(pattern, current.name, false)
                        ;
                case user_match_kind::file_name:
                    return !current.is_directory()
                        && match_wildcard(pattern, current.name, false)
                        ;
                case user_match_kind::relative_path:
                    return match_wildcard(pattern, relative_path(anchor, index), true);
                case user_match_kind::contains_file:
                {
                    if (!current.is_directory())
                        return false;
                    bool found { false };
                    for_each_child(index, [&](const node_index child)
                    {
                        found = found || match_wildcard(pattern, name_of(child), false);
                    });
                    return found;
                }
                }
                return false;
            }

            // 예외의 상대 경로는 작업 영역 루트 기준과 연 폴더 기준 둘 다로 맞춰 본다. 폴더 열기에서 사람이 화면에 보이는
            // 경로("alpha\install")를 그대로 적어도 보호가 걸려야 한다. 넓게 맞아도 보호가 늘 뿐 지울 것이 늘지 않는다.
            [[nodiscard]] const user_exclusion* matching_exclusion(const node_index index) const
            {
                for (const active_exclusion& entry : active_exclusions_)
                {
                    const user_exclusion& item { *entry.item };
                    if (entry.below_anchor_only
                        && !is_strict_ancestor(entry.anchor, index))
                        continue;
                    if (entry.covers_scope)
                        return entry.item;
                    const bool path_kind { item.kind == user_match_kind::relative_path };
                    // 절대 경로로 적은 예외는 상대 경로로 맞으면 안 되므로 경로가 같은지만 본다(와일드카드는 쓰지 않는다).
                    if (!entry.absolute_pattern.empty())
                    {
                        if (same_path(absolute_path(index), entry.absolute_pattern))
                            return entry.item;
                        continue;
                    }
                    if (path_kind
                        && !entry.prefix.empty())
                    {
                        if (match_wildcard(item.pattern, entry.prefix + u8"\\" + relative_path(entry.anchor, index), true))
                            return entry.item;
                        continue;
                    }
                    if (user_pattern_matches(item.kind, item.pattern, entry.anchor, index))
                        return entry.item;
                    if (!path_kind)
                        continue;
                    if (entry.anchor != 0
                        && user_pattern_matches(item.kind, item.pattern, 0, index))
                        return entry.item;
                    if (matches_from_inner_workspace(item, entry.anchor, index))
                        return entry.item;
                }
                return nullptr;
            }

            // 범위가 빈 예외의 상대 경로는 "작업 영역 루트 기준"이다. 작업 영역들의 상위 폴더를 한 작업 영역으로 열면 판정 루트가
            // 달라져 예외가 맞지 않았다. 폴더 열기와 같은 프로젝트·솔루션·저장소 표지를 기준으로도 맞춘다.
            // 표지를 찾느라 형제를 거듭 훑지 않도록 범위 없는 상대 경로 예외를 쓸 때만 결과를 기억한다.
            [[nodiscard]] bool matches_from_inner_workspace(const user_exclusion& item, const node_index anchor, const node_index index) const
            {
                if (!item.workspace.empty())
                    return false;
                if (inner_workspaces_.empty())
                    inner_workspaces_.assign(result_.nodes.size(), -1);
                for (node_index current { parent_of(index) }; current != no_node && current != anchor && current != 0; current = parent_of(current))
                {
                    std::int8_t& workspace { inner_workspaces_[current] };
                    if (workspace < 0)
                        workspace = is_workspace_root(current) ? 1 : 0;
                    if (workspace != 0
                        && user_pattern_matches(item.kind, item.pattern, current, index))
                        return true;
                }
                return false;
            }

            [[nodiscard]] const user_artifact_rule* matching_user_rule(const node_index index) const
            {
                for (const active_rule& entry : active_rules_)
                {
                    if (user_pattern_matches(entry.item->kind, entry.item->pattern, entry.anchor, index))
                        return entry.item;
                }
                return nullptr;
            }

            // 사용자 예외는 그 노드와 그 아래 전부를 보호로 칠한다. 안쪽은 방문하지 않으므로 다른 판정이 덧칠하지 않는다.
            void add_exclusion_verdict(const node_index index, const user_exclusion& item)
            {
                verdict value {};
                value.node = index;
                value.rule_id = item.id;
                value.category = artifact_category::user_settings;
                value.grade = confidence::protected_;
                value.cost = regen_cost::r3_irreplaceable;
                value.unit = delete_unit_kind::none;
                value.evidence.push_back(tr(u8"domain.evidence.exclusion", { { u8"kind", user_match_kind_name(item.kind) }, { u8"pattern", item.pattern } }));
                if (!item.note.empty())
                    value.evidence.push_back(tr(u8"domain.evidence.note", { { u8"note", item.note } }));
                value.evidence.push_back(node_at(index).is_directory()
                    ? tr(u8"domain.evidence.excluded_folder")
                    : tr(u8"domain.evidence.excluded_file")
                );
                drafts_.push_back({ std::move(value), false });
            }

            // PR-01: .git과 그 안은 판정 대상이 아니다. 폴더면 보호 행 하나로 보이게 한다.
            // 서브모듈·worktree의 .git 파일은 경계 행이 이미 대신한다.
            void add_git_metadata_verdict(const node_index index)
            {
                verdict value { make_verdict(index, rule_of(u8"PR-01")) };
                value.unit = delete_unit_kind::none;
                value.evidence.push_back(tr(u8"domain.evidence.git_metadata"));
                drafts_.push_back({ std::move(value), false });
            }

            // PR-05: 재분석 지점은 대상을 지우면 원본(다른 드라이브일 수도 있다)이 사라진다.
            void add_link_verdict(const node_index index)
            {
                verdict value { make_verdict(index, rule_of(u8"PR-05")) };
                value.unit = delete_unit_kind::none;
                value.evidence.push_back(tr(u8"domain.evidence.reparse_point"));
                drafts_.push_back({ std::move(value), false });
            }

            void visit_node(const pending_visit& visit)
            {
                const node_index index { visit.node };
                const scan_node& current { node_at(index) };

                // 사용자 예외가 가장 먼저다. 안쪽은 보지 않는다 — 예외 안에 후보가 생기면 표에서 체크할 수 있게 된다.
                if (const user_exclusion* const item { matching_exclusion(index) }; item != nullptr)
                {
                    add_exclusion_verdict(index, *item);
                    return;
                }

                if (name_is(index, u8".git"))
                {
                    if (current.is_directory())
                        add_git_metadata_verdict(index);
                    return;
                }

                if (current.has(node_flag::reparse_point))
                {
                    add_link_verdict(index);
                    return;
                }

                if (!current.is_directory())
                {
                    // 프로젝트 정의·사용자 설정 파일과 설정 폴더(.vscode 같은 것) 안의 파일은 넓은 조건("*", "**")이 잡아도
                    // 후보로 내지 않는다(spec 8.3-3).
                    if (is_project_or_settings_file(current.name)
                        || name_is(index, u8"CACHEDIR.TAG")
                        || inside_settings_folder(index))
                        return;
                    if (const artifact_rule* const builtin { match_file_rule(index) }; builtin != nullptr)
                        add_name_candidate(index, *builtin, visit.boundary);
                    else if (const user_artifact_rule* const rule { matching_user_rule(index) }; rule != nullptr)
                        add_user_candidate(index, *rule, visit.boundary);
                    return;
                }

                // PR-02: 루트가 아닌 폴더 바로 아래 .git이 있으면 다른 저장소다. P가 그 폴더를 삭제 단위로 못 쓰게
                // 막을 뿐 안쪽 판정은 계속한다(안쪽 후보는 그 저장소 소속으로 낮춘다).
                if (current.has(node_flag::has_git_marker))
                {
                    add_boundary_verdict(index);
                    push_children(index, index, false);
                    return;
                }

                if (current.has(node_flag::has_cmake_cache))
                {
                    switch (classify_cmake_tree(index, visit.boundary))
                    {
                    case tree_outcome::candidate:
                        return;
                    case tree_outcome::in_source:
                        // CM-04(인소스)는 그 폴더만 막고 안쪽은 계속 본다.
                        push_children(index, visit.boundary, false);
                        return;
                    case tree_outcome::disabled:
                        break;
                    }
                }

                // 전용 규칙을 끈 폴더를 일반 캐시로 다시 잡지 않는다. 파일 내용은 직접 후보로 올릴 때만 읽는다.
                const artifact_rule* builtin { match_builtin_name_rule(index) };
                if (builtin == nullptr && !is_unseen(index) && subtree_has_cmake_cache_[index] == 0
                    && !is_settings_folder_name(current.name) && cache_tag(index))
                    builtin = &rule_of(u8"FS-03");
                if (enabled_or_null(builtin) != nullptr)
                {
                    add_name_candidate(index, *builtin, visit.boundary);
                    return;
                }

                // CM-07 설치 위치와 CM-06 검토는 마커 없이 위치·이름으로 짐작한 판정이다. 산출물 조건이 맞으면 조건이
                // 앞선다 — 사람이 그 폴더를 안다고 말한 것이기 때문이다. 확인한 판정(빌드 트리, 이름 규칙)과 보호는 위에서
                // 이미 이겼고, 조건 후보도 add_candidate를 타므로 소스 루트·다른 저장소 소속·수동 파일 의심은 그대로 걸린다.
                const auto install { install_targets_.find(index) };
                // CM-06: 이름만 맞는 build 폴더는 자체 등급이 없고, 그 직속 하위 중 아무 규칙에도 안 맞는 폴더만 A다.
                // 더 아래에 빌드 트리가 있는 하위는 A로 덮지 않고 내려가 그 트리를 따로 판정한다.
                const bool guessed_container {
                    visit.in_container
                    && !is_container(index)
                    && subtree_has_cmake_cache_[index] == 0
                    && rule_enabled(u8"CM-06")
                };
                if (const user_artifact_rule* const rule { matching_user_rule(index) }; rule != nullptr)
                {
                    std::u8string_view yielded {};
                    if (install != install_targets_.end())
                        yielded = u8"CM-07";
                    else if (guessed_container)
                        yielded = u8"CM-06";
                    add_user_candidate(index, *rule, visit.boundary, yielded);
                    return;
                }

                if (install != install_targets_.end())
                {
                    add_install_candidate(index, install->second, visit.boundary);
                    return;
                }

                if (guessed_container)
                {
                    verdict value { make_verdict(index, rule_of(u8"CM-06")) };
                    value.category = artifact_category::unknown;
                    value.evidence.push_back(tr(u8"domain.evidence.no_build_markers", { { u8"name", name_of(parent_of(index)) } }));
                    add_candidate(std::move(value), visit.boundary, false);
                    return;
                }

                const bool gradle_build { name_is(index, u8"build") && current.parent != no_node && gradle_project(current.parent) };
                push_children(index, visit.boundary, is_container(index) && !gradle_build);
            }

            // yielded는 조건에 자리를 내준 짐작 판정(CM-06·CM-07)이다. 근거에 남겨 왜 기본 규칙이 아닌지 보이게 한다.
            void add_user_candidate(
                const node_index index
                , const user_artifact_rule& rule
                , const node_index boundary
                , const std::u8string_view yielded = {}
            )
            {
                verdict value {};
                value.node = index;
                value.rule_id = rule.id;
                value.category = rule.category;
                value.grade = user_grade(rule.grade);
                value.cost = user_cost(rule.cost);
                const std::u8string& label { rule.name.empty() ? rule.pattern : rule.name };
                value.evidence.push_back(tr(u8"domain.evidence.user_rule", { { u8"label", label }, { u8"kind", user_match_kind_name(rule.kind) }, { u8"pattern", rule.pattern } }));
                if (const artifact_rule* const builtin { yielded.empty() ? nullptr : find_rule(yielded) }; builtin != nullptr)
                {
                    value.evidence.push_back(tr(u8"domain.evidence.user_rule_priority", { { u8"id", builtin->id }, { u8"name", builtin->name } }));
                    value.yielded_rule_id = std::u8string { builtin->id };
                }
                add_candidate(std::move(value), boundary, false, &rule);
            }

            void add_install_candidate(const node_index index, const install_target& target, const node_index boundary)
            {
                verdict value { make_verdict(index, rule_of(u8"CM-07")) };
                value.evidence.push_back(u8"CMAKE_INSTALL_PREFIX = " + target.prefix);
                value.evidence.push_back(tr(u8"domain.evidence.install_tree", { { u8"tree", relative_path(0, target.tree) } }));
                if (target.tree_count > 1)
                    value.evidence.push_back(tr(u8"domain.evidence.install_count", { { u8"count", target.tree_count } }));
                value.evidence.push_back(tr(u8"domain.evidence.install_review"));
                add_candidate(std::move(value), boundary, false);
            }

            void add_boundary_verdict(const node_index index)
            {
                verdict value { make_verdict(index, rule_of(u8"PR-02")) };
                value.unit = delete_unit_kind::none;
                const node_index marker { find_child(index, u8".git") };
                value.git_boundary = git_boundary_kind::repository;
                if (marker != no_node
                    && !node_at(marker).is_directory()
                    && !node_at(marker).has(node_flag::reparse_point | node_flag::cloud_placeholder))
                {
                    // worktree·서브모듈의 .git 파일은 `gitdir: …/.git/worktrees/<이름>` 또는 `…/.git/modules/<이름>`이다.
                    const std::optional<std::string> content { read_text(absolute_path(marker)) };
                    const std::string_view text { content ? std::string_view { *content } : std::string_view {} };
                    if (text.find("/worktrees/") != std::string_view::npos
                        || text.find("\\worktrees\\") != std::string_view::npos)
                    {
                        value.git_boundary = git_boundary_kind::worktree;
                        value.evidence.push_back(tr(u8"domain.evidence.git_worktree"));
                    }
                    else if (text.find("/modules/") != std::string_view::npos
                        || text.find("\\modules\\") != std::string_view::npos)
                    {
                        value.git_boundary = git_boundary_kind::submodule;
                        value.evidence.push_back(tr(u8"domain.evidence.git_submodule"));
                    }
                    else
                        value.evidence.push_back(tr(u8"domain.evidence.git_file"));
                }
                else
                    value.evidence.push_back(tr(u8"domain.evidence.nested_git"));
                value.evidence.push_back(tr(u8"domain.evidence.repository_boundary"));
                drafts_.push_back({ std::move(value), false });
            }

            static constexpr std::string_view evidence_keys[] {
                "CMAKE_HOME_DIRECTORY"
                , "CMAKE_CACHEFILE_DIR"
                , "CMAKE_GENERATOR"
                , "CMAKE_INSTALL_PREFIX"
                , "FETCHCONTENT_BASE_DIR"
                , "VCPKG_INSTALLED_DIR"
            };

            // 소스 보호·설치 위치·트리 판정이 같은 캐시를 쓴다. 한 번만 읽고 해석해 필요한 값만 남긴다.
            [[nodiscard]] const std::optional<cmake_cache>& cache_for(const node_index tree)
            {
                const auto [slot, inserted] { caches_.try_emplace(tree) };
                if (!inserted)
                    return slot->second;
                // 스캐너가 내용을 읽지 않은 링크와 클라우드 파일을 분류 단계에서 다시 열지 않는다.
                const node_index marker { find_child(tree, u8"CMakeCache.txt") };
                if (marker != no_node
                    && node_at(marker).has(node_flag::reparse_point | node_flag::cloud_placeholder))
                    return slot->second;
                if (const auto text { read_text(absolute_path(tree) + L"\\CMakeCache.txt") }; text)
                {
                    cmake_cache& cache { slot->second.emplace() };
                    for (cmake_cache_entry& entry : parse_cmake_cache(*text).entries)
                    {
                        if (entry.key.starts_with("FETCHCONTENT_SOURCE_DIR_")
                            || std::ranges::find(evidence_keys, entry.key) != std::end(evidence_keys))
                            cache.entries.push_back(std::move(entry));
                    }
                }
                return slot->second;
            }

            // 후보를 낸다. 맞은 규칙을 사용자가 껐으면 내지 않고 disabled를 돌려준다.
            [[nodiscard]] tree_outcome emit_tree(verdict value, const node_index boundary, const bool foreign_source)
            {
                if (!rule_enabled(value.rule_id))
                    return tree_outcome::disabled;
                add_candidate(std::move(value), boundary, foreign_source);
                return tree_outcome::candidate;
            }

            // CMakeCache.txt가 있는 폴더를 판정한다(CM-01~04). 소스 루트 기록(PR-07)은 규칙을 꺼도 한다 — 보호가
            // 후보 규칙의 켜고 끔에 따라 사라지면 안 된다.
            [[nodiscard]] tree_outcome classify_cmake_tree(const node_index index, const node_index boundary)
            {
                const scan_node& current { node_at(index) };
                verdict value { make_verdict(index, rule_of(u8"CM-01")) };
                value.expected_marker = marker_path(index);
                const bool has_files { current.has(node_flag::has_cmake_files) };
                value.evidence.push_back(has_files ? u8"CMakeCache.txt + CMakeFiles/" : tr(u8"domain.evidence.cache_only"));

                // CMakeFiles/를 먼저 치웠거나 캐시를 옮겨도 소스 보호가 사라지면 안 된다. 캐시 위치보다 먼저 확인한다.
                const std::wstring directory { absolute_path(index) };
                const auto& content { cache_for(index) };
                const cmake_cache empty {};
                const cmake_cache& cache { content ? *content : empty };
                const std::optional<std::string_view> home { cache.find("CMAKE_HOME_DIRECTORY") };
                const std::optional<std::string_view> cache_directory { cache.find("CMAKE_CACHEFILE_DIR") };
                append_cache_evidence(cache, value);
                const std::wstring home_path { utf8_to_wide(home.value_or("")) };
                const node_index source { note_source_root(index, home_path) };
                if (current.has(node_flag::has_cmake_lists)
                    || is_path_under(home_path, directory))
                {
                    value = rebase(std::move(value), rule_of(u8"CM-04"));
                    value.unit = delete_unit_kind::none;
                    value.evidence.push_back(current.has(node_flag::has_cmake_lists)
                        ? tr(u8"domain.evidence.in_source_markers")
                        : tr(u8"domain.evidence.contains_source")
                    );
                    drafts_.push_back({ std::move(value), true });
                    return tree_outcome::in_source;
                }

                if (!has_files || !content)
                {
                    value.grade = confidence::medium;
                    if (!content)
                        value.evidence.push_back(tr(u8"domain.evidence.cache_unreadable"));
                    return emit_tree(std::move(value), boundary, false);
                }

                if (!cache_directory
                    || !same_path(utf8_to_wide(*cache_directory), directory))
                {
                    value = rebase(std::move(value), rule_of(u8"CM-03"));
                    value.evidence.push_back(cache_directory
                        ? tr(u8"domain.evidence.cache_moved")
                        : tr(u8"domain.evidence.cache_directory_missing")
                    );
                    return emit_tree(std::move(value), boundary, false);
                }

                if (!home
                    || home->empty())
                {
                    value = rebase(std::move(value), rule_of(u8"CM-02"));
                    value.evidence.push_back(tr(u8"domain.evidence.home_missing"));
                    return emit_tree(std::move(value), boundary, false);
                }

                // 폴더 열기에서는 각 작업 영역을 그것만 연 것처럼 본다. 이웃 작업 영역의 소스를 가리키면 작업 영역 밖이다.
                if (is_path_under(home_path, scope_path_))
                {
                    if (source == no_node
                        || !node_at(source).is_directory())
                    {
                        value = rebase(std::move(value), rule_of(u8"CM-02"));
                        value.evidence.push_back(tr(u8"domain.evidence.source_missing"));
                    }
                    else if (!node_at(source).has(node_flag::has_cmake_lists))
                    {
                        value = rebase(std::move(value), rule_of(u8"CM-02"));
                        value.evidence.push_back(tr(u8"domain.evidence.cmake_lists_missing"));
                    }
                    else
                    {
                        value.evidence.push_back(tr(u8"domain.evidence.cache_valid"));
                        // 다른 경로를 쓰는 프로젝트에서 이름만 같은 _deps를 재다운로드 가능한 클론으로 오판하지 않는다.
                        const auto base { cache.find("FETCHCONTENT_BASE_DIR") };
                        if (base && !same_path(utf8_to_wide(*base), directory + L"\\_deps"))
                            custom_fetchcontent_bases_.insert(index);
                    }
                    return emit_tree(std::move(value), boundary, false);
                }

                // 소스 루트가 열린 작업 영역 밖이다. 스캔 트리로는 확인할 수 없어 CMakeLists.txt를 직접 읽어 보고,
                // 어느 쪽이든 다른 저장소의 것이므로 H로 낮추고 기본 해제한다(spec 5.1.1).
                if (read_text(home_path + L"\\CMakeLists.txt"))
                {
                    value.grade = stronger(value.grade, confidence::high);
                    value.foreign_repository = true;
                    value.evidence.push_back(tr(u8"domain.evidence.external_source", { { u8"path", *home } }));
                }
                else
                {
                    value = rebase(std::move(value), rule_of(u8"CM-02"));
                    value.evidence.push_back(tr(u8"domain.evidence.external_source_missing", { { u8"path", *home } }));
                }
                return emit_tree(std::move(value), boundary, true);
            }

            // CM-07: 빌드 트리의 CMAKE_INSTALL_PREFIX가 작업 영역 안의 실재 폴더면 설치 위치 후보다. 트리를 방문하기 전에
            // 그 폴더를 먼저 지나갈 수 있어 판정 전에 작업 영역의 캐시를 한 번 훑어 둔다.
            //  - 작업 영역 밖(CM-09)과 소스 루트·그 조상(CM-10)은 후보가 아니다. 이 판은 그런 위치에 판정을 내지 않는다.
            //  - 빌드 트리 안의 설치 위치는 트리 후보가 이미 품고, 빌드 트리를 품은 위치는 트리째 지우게 되므로 뺀다.
            //  - .git이나 CMakeLists.txt를 품은 폴더는 손으로 관리하는 곳일 수 있어 뺀다.
            void collect_install_targets()
            {
                if (!rule_enabled(u8"CM-07"))
                    return;

                struct found_prefix
                {
                    node_index node { no_node };
                    node_index tree { no_node };
                    std::u8string text {};
                };
                std::vector<found_prefix> prefixes {};
                std::vector<std::wstring> homes {};

                std::vector<node_index> pending { scope_root_ };
                while (!pending.empty())
                {
                    if (cancel_.stop_requested())
                        return;
                    const node_index current { pending.back() };
                    pending.pop_back();
                    const scan_node& value { node_at(current) };
                    if (!value.is_directory())
                        continue;
                    if (current != scope_root_
                        && (name_is(current, u8".git") || value.has(node_flag::reparse_point)))
                        continue;
                    if (value.has(node_flag::has_cmake_cache)
                        && value.has(node_flag::has_cmake_files))
                    {
                        const std::optional<std::u8string> prefix_text { read_install_prefix(current, homes) };
                        if (prefix_text)
                        {
                            const node_index prefix { find_by_absolute_path(utf8_to_wide(as_chars(*prefix_text))) };
                            if (prefix != no_node)
                                prefixes.push_back({ prefix, current, *prefix_text });
                        }
                    }
                    for_each_child(current, [&](const node_index child)
                    {
                        pending.push_back(child);
                    });
                }

                for (const found_prefix& found : prefixes)
                {
                    if (cancel_.stop_requested())
                        return;
                    const scan_node& value { node_at(found.node) };
                    if (!value.is_directory()
                        || value.has(node_flag::reparse_point)
                        || value.has(node_flag::has_git_marker)
                        || value.has(node_flag::contains_git_marker)
                        || subtree_has_cmake_cache_[found.node] != 0
                        || subtree_has_cmake_lists(found.node))
                        continue;
                    const std::wstring prefix_path { absolute_path(found.node) };
                    const bool holds_source {
                        std::any_of(homes.begin(), homes.end(), [&](const std::wstring& home)
                        {
                            return is_path_under(home, prefix_path);
                        })
                    };
                    if (holds_source)
                        continue;

                    const auto [entry, inserted] { install_targets_.try_emplace(found.node, install_target { found.tree, found.text, 0 }) };
                    ++entry->second.tree_count;
                }
            }

            // 확인된 빌드 트리(캐시 위치가 실제와 같고 소스 루트가 이 작업 영역 안)의 설치 위치를 읽는다. 소스 루트는 homes에 모은다.
            // 위치가 작업 영역 루트이거나 밖이거나 이 트리와 겹치면 nullopt다.
            [[nodiscard]] std::optional<std::u8string> read_install_prefix(const node_index tree, std::vector<std::wstring>& homes)
            {
                const auto& content { cache_for(tree) };
                if (!content)
                    return std::nullopt;

                const cmake_cache& cache { *content };
                const std::optional<std::string_view> home { cache.find("CMAKE_HOME_DIRECTORY") };
                const std::optional<std::string_view> cache_directory { cache.find("CMAKE_CACHEFILE_DIR") };
                const std::optional<std::string_view> prefix { cache.find("CMAKE_INSTALL_PREFIX") };
                const std::wstring directory { absolute_path(tree) };
                if (!cache_directory
                    || !same_path(utf8_to_wide(*cache_directory), directory)
                    || !home
                    || home->empty())
                    return std::nullopt;

                const std::wstring home_path { utf8_to_wide(*home) };
                if (!is_path_under(home_path, scope_path_))
                    return std::nullopt;
                homes.push_back(home_path);

                if (!prefix
                    || prefix->empty())
                    return std::nullopt;
                const std::wstring prefix_path { utf8_to_wide(*prefix) };
                if (!is_path_under(prefix_path, scope_path_)
                    || same_path(prefix_path, scope_path_)
                    || is_path_under(prefix_path, directory)
                    || is_path_under(directory, prefix_path))
                    return std::nullopt;
                return as_u8(*prefix);
            }

            [[nodiscard]] bool subtree_has_cmake_lists(const node_index index) const
            {
                std::vector<node_index> pending { index };
                while (!pending.empty() && !cancel_.stop_requested())
                {
                    const node_index current { pending.back() };
                    pending.pop_back();
                    const scan_node& value { node_at(current) };
                    if (value.has(node_flag::has_cmake_lists)
                        || equals_ascii_nocase(value.name, u8"CMakeLists.txt"))
                        return true;
                    if (value.has(node_flag::reparse_point))
                        continue;
                    for_each_child(current, [&](const node_index child)
                    {
                        pending.push_back(child);
                    });
                }
                return false;
            }

            [[nodiscard]] static verdict rebase(verdict value, const artifact_rule& rule)
            {
                value.rule_id = rule.id;
                value.category = rule.category;
                value.grade = rule.base_confidence;
                value.cost = rule.cost;
                return value;
            }

            static void append_cache_evidence(const cmake_cache& cache, verdict& value)
            {
                for (const std::string_view key : evidence_keys)
                {
                    const std::optional<std::string_view> found { cache.find(key) };
                    if (!found
                        || found->empty())
                        continue;
                    if (key == "CMAKE_GENERATOR")
                        value.evidence.push_back(tr(u8"domain.evidence.generator", { { u8"name", *found } }));
                    else
                        value.evidence.push_back(as_u8(key) + u8" = " + as_u8(*found));
                }
            }

            void add_name_candidate(const node_index index, const artifact_rule& rule, const node_index boundary)
            {
                verdict value { make_verdict(index, rule) };
                const scan_node& current { node_at(index) };
                if (rule.id == u8"VS-03")
                {
                    if (has_vs_user_settings_below(index))
                    {
                        value.grade = confidence::medium;
                        value.evidence.push_back(tr(u8"domain.evidence.vs_settings"));
                    }
                    else
                        value.evidence.push_back(tr(u8"domain.evidence.vs_no_settings"));
                    value.evidence.push_back(tr(u8"domain.evidence.vs_locks"));
                }
                else if (rule.id == u8"VS-04")
                    value.evidence.push_back(tr(u8"domain.evidence.intellisense"));
                else if (rule.id == u8"OT-09")
                    value.evidence.push_back(tr(u8"domain.evidence.python"));
                else if (rule.id == u8"OT-08")
                {
                    value.evidence.push_back(tr(u8"domain.evidence.package_script"));
                    value.evidence.push_back(tr(u8"domain.evidence.version_pin"));
                }
                else if (rule.id == u8"VS-07"
                    || rule.id == u8"VS-08")
                {
                    if (current.has(node_flag::has_msbuild_marker))
                        value.evidence.push_back(tr(u8"domain.evidence.msbuild_markers"));
                    else
                    {
                        value.grade = confidence::medium;
                        value.evidence.push_back(tr(u8"domain.evidence.msbuild_unconfirmed"));
                    }
                }
                else
                {
                    value.manual_only = rule.id == u8"FS-01" || rule.id == u8"FS-03";
                    value.evidence.emplace_back(rule.summary);
                }
                add_candidate(std::move(value), boundary, false);
            }

            // 후보 하나를 마무리한다. 하위를 훑어 경계·링크(삭제 단위 분할), 흡수할 안쪽 후보, R2를 찾고
            // 수동 파일 강등, 다른 저장소 소속 강등, 기본 체크를 정한다.
            void add_candidate(verdict value, const node_index boundary, const bool foreign_source, const user_artifact_rule* const user = nullptr)
            {
                const node_index index { value.node };
                // 사용자 조건은 분류를 build_tree로 골라도 CMake 마커로 확인한 트리가 아니다. FetchContent 클론의 .git 예외와
                // 느슨한 수동 파일 검사는 마커로 확인한 트리에만 준다.
                const bool is_build_tree { user == nullptr && value.category == artifact_category::build_tree };
                const bool confirmed_tree { is_build_tree && value.grade == confidence::certain };
                const bool allow_clones { confirmed_tree && !custom_fetchcontent_bases_.contains(index) };
                // 바깥 후보가 먼저 칠해지고 안쪽 경계·링크가 그 위를 덧칠하도록 자리를 먼저 잡는다.
                const std::size_t slot { drafts_.size() };
                drafts_.push_back({});

                std::vector<node_index> boundaries {};
                std::vector<node_index> links {};
                // 열지 못했거나(access_denied) 내려가지 않은(클라우드) 폴더다. 안에 .git·정션이 있어도 알 수 없으므로
                // 경계처럼 피해서 나눈다 — 못 본 것은 지우지 않는다.
                std::vector<node_index> unseen {};
                // 사용자 예외 노드다. .git 경계와 같은 방식으로 피해서 나눈다.
                std::vector<node_index> excluded {};
                std::vector<std::u8string> absorbed {};
                std::size_t absorbed_total { 0 };
                // Debug·Release와 이름만 맞는 빌드 폴더에도 사람이 쓴 소스가 들어갈 수 있다.
                // 설치 위치(CM-07)에 흔한 헤더·문서와 생성된 빌드 트리·다운로드 안의 소스는 예외다.
                const bool check_headers {
                    user != nullptr
                    || value.rule_id == u8"VS-07"
                    || value.rule_id == u8"VS-08"
                    || value.rule_id == u8"CM-06"
                    || value.rule_id == u8"JS-02" || value.rule_id == u8"PY-01" || value.rule_id == u8"RS-01"
                    || value.rule_id.starts_with(u8"JV-") || value.rule_id == u8"DN-01" || value.rule_id == u8"FS-03"
                    || (is_build_tree && !confirmed_tree)
                };
                const bool deep_check { check_headers || value.rule_id == u8"CM-07" };
                std::vector<node_index> suspicious {};
                const std::size_t source_mark { source_roots_.size() };

                struct walk_entry
                {
                    node_index node { no_node };
                    bool absorbed_above { false };
                    bool generated { false };
                };
                std::vector<walk_entry> pending {};
                const scan_node& top { node_at(index) };
                for (std::uint32_t position { top.child_count }; position > 0; --position)
                    pending.push_back({ result_.child(top, position - 1), false });

                while (!pending.empty())
                {
                    if (cancel_.stop_requested())
                        return;
                    const walk_entry entry { pending.back() };
                    pending.pop_back();
                    const node_index child { entry.node };
                    const scan_node& current { node_at(child) };

                    // 예외는 파일에도 걸리므로 파일을 건너뛰기 전에 본다. 방문 스택에 넣어 예외 판정 행도 세운다.
                    if (matching_exclusion(child) != nullptr)
                    {
                        excluded.push_back(child);
                        stack_.push_back({ child, boundary, false });
                        continue;
                    }
                    if (current.has(node_flag::reparse_point))
                    {
                        links.push_back(child);
                        stack_.push_back({ child, boundary, false });
                        continue;
                    }
                    // 여기서 만나는 .git은 FetchContent 클론 안의 것뿐이다(다른 .git은 부모가 경계라 거기서 멈춘다).
                    if (name_is(child, u8".git"))
                        continue;
                    if (!current.is_directory())
                    {
                        if (deep_check
                            && !entry.generated
                            && current.parent != index
                            && looks_hand_managed_file(current.name, check_headers))
                            suspicious.push_back(child);
                        continue;
                    }

                    const bool clone { allow_clones && is_fetchcontent_clone(child, index) && !local_dependencies_.contains(child) };
                    if (current.has(node_flag::has_git_marker)
                        && !clone)
                    {
                        boundaries.push_back(child);
                        stack_.push_back({ child, boundary, false });
                        continue;
                    }
                    if (is_unseen(child))
                    {
                        unseen.push_back(child);
                        continue;
                    }

                    // 사용자 조건은 이름·경로만 보고 넓은 폴더를 잡을 수 있다. 안의 빌드 트리를 흡수하기 전에 그 소스 루트를
                    // 기록해 두어야 소스(PR-07)를 품은 채 통째로 지우지 않는다(build\bench\bin 같은 배치). 흡수한 트리는 따로
                    // 판정되지 않으므로 소스 루트가 후보 밖에 있어도 여기서 기록한다(build 조건이 build\gen을 흡수하고 그
                    // 소스 tools\gen을 다른 조건이 잡는 배치, 실측). 확인한 빌드 트리 후보 안의 트리(_deps\*-build)는 그 트리가 맡는다.
                    const bool confirmed_inner {
                        !confirmed_tree
                        && current.has(node_flag::has_cmake_cache)
                        && note_inner_source_root(child)
                    };

                    // 근거 목록에서는 바깥 후보만 세지만, 그 안의 재다운로드 비용과 수동 파일 의심까지 숨기면 안 된다.
                    const artifact_rule* const rule { match_absorbed(child, is_build_tree) };
                    const bool download { rule != nullptr && rule->cost == regen_cost::r2_redownload };
                    if (download)
                        value.contains_redownload = true;
                    if (rule != nullptr && !entry.absorbed_above)
                    {
                        ++absorbed_total;
                        if (absorbed.size() < absorbed_evidence_limit)
                            absorbed.push_back(tr(u8"domain.evidence.included", { { u8"path", relative_path(index, child) }, { u8"id", rule->id } }));
                    }
                    const bool generated {
                        entry.generated
                        || confirmed_inner
                        || (download && (rule->id == u8"OT-08" || rule->id == u8"JS-01"))
                    };

                    // 스캐너가 파일 노드를 남기지 않았을 때를 위해 폴더의 플래그와 설정 폴더 이름도 본다.
                    if (deep_check
                        && !generated
                        && looks_hand_managed_folder(child, check_headers))
                        suspicious.push_back(child);
                    if (clone)
                    {
                        value.contains_fetchcontent_clone = true;
                        absorbed.push_back(tr(u8"domain.evidence.fetchcontent", { { u8"path", relative_path(index, child) } }));
                    }

                    for (std::uint32_t position { current.child_count }; position > 0; --position)
                        pending.push_back({ result_.child(current, position - 1), entry.absorbed_above || rule != nullptr, generated });
                }

                for (std::u8string& line : absorbed)
                    value.evidence.push_back(std::move(line));
                if (absorbed_total > absorbed_evidence_limit)
                    value.evidence.push_back(tr(u8"domain.evidence.more", { { u8"count", absorbed_total - absorbed_evidence_limit } }));
                if (value.contains_redownload)
                    value.evidence.push_back(tr(u8"domain.evidence.redownload"));

                apply_blockers(value, boundaries, links, unseen, excluded);
                // 후보 자신을 다 보지 못했으면 나눌 수도 없다. 안에 무엇이 있는지 모르는 채로 통째 보내지 않는다.
                if (is_unseen(index))
                {
                    value.unit = delete_unit_kind::none;
                    value.split_units.clear();
                    value.evidence.push_back(tr(u8"domain.evidence.unverified_folder"));
                }
                // OT-08은 형제 .json 고정 파일이 마커다. 받아 온 패키지는 원래 헤더·NOTICE.md를 품으므로
                // (실측: luil의 skia-prep, webview2-prep) 수동 파일 검사를 하면 실제 사례가 늘 강등된다.
                // 후보 안에서 찾은 소스 루트는 protect_source_roots가 피해서 나누므로 그 아래 파일은 의심에서 뺀다.
                std::erase_if(suspicious, [&](const node_index node)
                {
                    for (std::size_t position { source_mark }; position < source_roots_.size(); ++position)
                    {
                        const node_index source { source_roots_[position].source };
                        if (source != index
                            && is_strict_ancestor(index, source)
                            && (node == source || is_strict_ancestor(source, node)))
                            return true;
                    }
                    return false;
                });

                bool handwritten { false };
                if (value.rule_id != u8"OT-08")
                    handwritten = apply_handwritten_check(value, is_build_tree);
                if (apply_deep_handwritten_check(value, suspicious, user != nullptr))
                    handwritten = true;
                // 최상위와 하위에서 모두 찾아도 한 번만 내린다.
                if (handwritten)
                    value.grade = user != nullptr ? stronger(value.grade, confidence::medium) : demote_once(value.grade);
                // 다른 저장소 강등보다 먼저 정한다. 그 강등은 수동 파일 때문이 아니므로 표시 여부를 바꾸지 않는다(artifact_model.h).
                value.handwritten_suspect = handwritten
                    && (user != nullptr || value.grade != confidence::certain)
                    ;

                const bool in_other_repository { boundary != no_node };
                if (in_other_repository)
                {
                    value.grade = stronger(value.grade, confidence::high);
                    value.foreign_repository = true;
                    value.evidence.push_back(tr(u8"domain.evidence.foreign_repository", { { u8"name", name_of(boundary) } }));
                }
                value.default_checked = user != nullptr
                    ? decide_user_default_checked(value, *user, in_other_repository, handwritten)
                    : decide_default_checked(value, in_other_repository || foreign_source, handwritten)
                    ;
                drafts_[slot] = { std::move(value), false };
            }

            // 소스 루트는 CMakeLists.txt가 없더라도 보호한다. 후보를 모두 모은 뒤 protect_source_roots가 조상도 나눈다.
            node_index note_source_root(const node_index tree, const std::wstring_view home_path)
            {
                if (!is_path_under(home_path, scope_path_))
                    return no_node;
                const node_index source { find_by_absolute_path(home_path) };
                if (source != no_node
                    && source != 0
                    && source != scope_root_
                    && node_at(source).is_directory())
                    source_roots_.push_back({ source, tree });
                return source;
            }

            // FETCHCONTENT_SOURCE_DIR_<이름>은 다시 받을 수 있는 복제본 대신 쓰도록 지정한 로컬 소스다(CM-11).
            void note_cache_sources(const node_index tree, const cmake_cache& cache)
            {
                for (const cmake_cache_entry& entry : cache.entries)
                {
                    const bool local { entry.key.starts_with("FETCHCONTENT_SOURCE_DIR_") };
                    if (entry.value.empty() || (!local && entry.key != "CMAKE_HOME_DIRECTORY"))
                        continue;
                    const std::filesystem::path path { utf8_to_wide(entry.value) };
                    if (!path.is_absolute())
                        continue;
                    const node_index source { find_by_absolute_path(path.lexically_normal().native()) };
                    if (source == no_node || source == 0 || !node_at(source).is_directory())
                        continue;
                    if (!local)
                        referenced_homes_.push_back({ source, tree });
                    else if (local_dependencies_.insert(source).second)
                        source_roots_.push_back({ source, tree, true });
                }
            }

            // 흡수된 트리도 소스는 지킨다. 마커 둘만 남은 경우까지 생성물로 믿으면 수동 파일 검사가 빠진다.
            bool note_inner_source_root(const node_index tree)
            {
                const auto& content { cache_for(tree) };
                if (!content)
                    return false;
                const cmake_cache& cache { *content };
                const std::optional<std::string_view> home { cache.find("CMAKE_HOME_DIRECTORY") };
                if (!home
                    || home->empty())
                    return false;

                const std::wstring home_path { utf8_to_wide(*home) };
                const node_index source { note_source_root(tree, home_path) };
                const std::wstring directory { utf8_to_wide(cache.find("CMAKE_CACHEFILE_DIR").value_or("")) };
                return source != no_node
                    && node_at(source).has(node_flag::has_cmake_lists)
                    && node_at(tree).has(node_flag::has_cmake_files)
                    && !node_at(tree).has(node_flag::has_cmake_lists)
                    && same_path(directory, absolute_path(tree))
                    && !is_path_under(home_path, directory)
                    ;
            }

            // 사용자 조건의 기본 체크는 조건에 적힌 값이 기준이다. 다른 저장소 소속, R2는 내장 규칙과 같게 막는다.
            // 수동 파일 의심이 걸리면 "검토(M)도 처음부터 체크" 설정과 상관없이 해제다 — 그 설정은 이름만 맞는 후보를 위한
            // 것이지 손으로 쓴 소스가 든 폴더를 위한 것이 아니다("*" 조건 + 설정 켬에서 루트 CMakeLists.txt·src가 체크됐다, 실측).
            [[nodiscard]] bool decide_user_default_checked(
                const verdict& value
                , const user_artifact_rule& rule
                , const bool other_repository
                , const bool handwritten
            ) const noexcept
            {
                if (value.grade == confidence::protected_
                    || value.unit == delete_unit_kind::none
                    || other_repository
                    || !rule.default_checked)
                    return false;
                if ((value.cost == regen_cost::r2_redownload || value.contains_redownload)
                    && !options_.check_redownload_by_default)
                    return false;
                return !handwritten;
            }

            // 스캐너가 안을 다 보지 못한 폴더다. 클라우드 폴더는 열거만으로 원격 목록을 받아 올 수 있어 내려가지 않았다.
            [[nodiscard]] bool is_unseen(const node_index index) const noexcept
            {
                const scan_node& current { node_at(index) };
                return current.is_directory()
                    && (current.has(node_flag::access_denied) || current.has(node_flag::cloud_placeholder))
                    ;
            }

            void apply_blockers(
                verdict& value
                , const std::vector<node_index>& boundaries
                , const std::vector<node_index>& links
                , const std::vector<node_index>& unseen
                , const std::vector<node_index>& excluded
            ) const
            {
                if (boundaries.empty()
                    && links.empty()
                    && unseen.empty()
                    && excluded.empty())
                    return;

                value.blockers = boundaries;
                value.blockers.insert(value.blockers.end(), links.begin(), links.end());
                value.blockers.insert(value.blockers.end(), unseen.begin(), unseen.end());
                value.blockers.insert(value.blockers.end(), excluded.begin(), excluded.end());
                if (!boundaries.empty())
                {
                    std::u8string names {};
                    for (std::size_t position { 0 }; position < boundaries.size() && position < handwritten_name_limit; ++position)
                    {
                        if (!names.empty())
                            names.append(u8", ");
                        names.append(name_of(boundaries[position]));
                    }
                    if (boundaries.size() > handwritten_name_limit)
                        names.append(u8" …");
                    value.evidence.push_back(tr(u8"domain.evidence.nested_repositories", { { u8"count", boundaries.size() }, { u8"names", names } }));
                }
                if (!links.empty())
                    value.evidence.push_back(tr(u8"domain.evidence.nested_links", { { u8"count", links.size() } }));
                if (!unseen.empty())
                    value.evidence.push_back(tr(u8"domain.evidence.unreadable_folders", { { u8"count", unseen.size() } }));
                if (!excluded.empty())
                {
                    std::u8string names {};
                    for (std::size_t position { 0 }; position < excluded.size() && position < handwritten_name_limit; ++position)
                    {
                        if (!names.empty())
                            names.append(u8", ");
                        names.append(relative_path(value.node, excluded[position]));
                    }
                    if (excluded.size() > handwritten_name_limit)
                        names.append(u8" …");
                    value.evidence.push_back(tr(u8"domain.evidence.excluded_folders", { { u8"count", excluded.size() }, { u8"names", names } }));
                }

                compute_split_units(value);
            }

            // blockers를 피해 삭제 단위를 다시 나눈다. 경계·링크의 조상은 쪼개 내려가고, 그 밖의 형제는 통째 단위로 남긴다.
            void compute_split_units(verdict& value) const
            {
                value.split_units.clear();
                std::unordered_set<node_index> blocked { value.blockers.begin(), value.blockers.end() };
                std::unordered_set<node_index> tainted {};
                for (const node_index blocker : value.blockers)
                {
                    for (node_index current { parent_of(blocker) }; current != value.node && current != no_node; current = parent_of(current))
                        tainted.insert(current);
                }

                std::vector<node_index> pending { value.node };
                while (!pending.empty())
                {
                    const node_index current { pending.back() };
                    pending.pop_back();
                    for_each_child(current, [&](const node_index child)
                    {
                        // 경계 자신과 FetchContent 클론의 .git은 삭제 단위로 따로 내놓지 않는다.
                        if (blocked.contains(child)
                            || name_is(child, u8".git"))
                            return;
                        if (tainted.contains(child))
                            pending.push_back(child);
                        else
                            value.split_units.push_back(child);
                    });
                }
                value.unit = value.split_units.empty() ? delete_unit_kind::none : delete_unit_kind::split;
            }

            // 후보 최상위에 손으로 쓴 것 같은 파일이 있으면 사람이 만든 폴더일 수 있다.
            // 빌드 트리에서는 생성기가 .slnx·.vcxproj를 늘 만들므로 그 확장자는 빼고 본다.
            bool apply_handwritten_check(verdict& value, const bool is_build_tree) const
            {
                std::vector<std::u8string_view> names {};
                bool has_files { false };
                const scan_node& top { node_at(value.node) };
                // 파일 후보(사용자 조건의 *.pdb 같은 것)는 자기 이름을 본다.
                if (!top.is_directory()
                    && looks_hand_managed_file(top.name, true, !is_build_tree))
                    names.push_back(top.name);
                for_each_child(value.node, [&](const node_index child)
                {
                    const scan_node& current { node_at(child) };
                    if (current.is_directory())
                        return;
                    has_files = true;
                    if (looks_hand_managed_file(current.name, true, !is_build_tree))
                        names.push_back(current.name);
                });

                // 스캐너가 파일 노드를 남기지 않았을 때는 플래그만 믿는다. 빌드 트리는 플래그가 생성기 파일로도 서므로 제외한다.
                const bool flagged {
                    !is_build_tree
                    && top.is_directory()
                    && !has_files
                    && (top.has(node_flag::has_handwritten_file) || top.has(node_flag::has_cmake_lists))
                };

                if (names.empty()
                    && !flagged)
                    return false;

                std::u8string line { tr(u8"domain.evidence.manual_files") };
                if (!names.empty())
                {
                    line.append(u8": ");
                    for (std::size_t position { 0 }; position < names.size() && position < handwritten_name_limit; ++position)
                    {
                        if (position > 0)
                            line.append(u8", ");
                        line.append(names[position]);
                    }
                    if (names.size() > handwritten_name_limit)
                        line.append(u8" …");
                }
                for (std::size_t position { 0 }; position < names.size() && value.handwritten_names.size() < handwritten_name_limit; ++position)
                    value.handwritten_names.push_back(std::u8string { names[position] });
                value.evidence.push_back(std::move(line));
                return true;
            }

            // 손으로 관리하는 파일로 보이는지다. 산출물 조건은 소스·문서·스크립트까지 넓게 보고, 설치 위치(CM-07)는 설치물에도 늘
            // 있는 헤더·문서를 빼고 구현 소스와 프로젝트·설정 파일만 본다.
            [[nodiscard]] static bool looks_hand_managed_file(
                const std::u8string_view name
                , const bool check_headers
                , const bool check_project = true
            ) noexcept
            {
                constexpr std::u8string_view sources[] {
                    u8".cpp", u8".c", u8".cc", u8".cxx", u8".ixx", u8".cppm"
                    , u8".rs", u8".java", u8".kt", u8".kts", u8".scala", u8".go", u8".cs", u8".fs", u8".vb"
                    , u8".js", u8".mjs", u8".cjs", u8".ts", u8".tsx", u8".jsx", u8".vue", u8".svelte"
                };
                constexpr std::u8string_view loose[] {
                    u8".h", u8".hpp", u8".hh", u8".hxx", u8".inl", u8".ipp", u8".md", u8".ps1", u8".py"
                };
                return (check_project && is_project_or_settings_file(name, check_headers))
                    || has_extension(name, sources)
                    || (check_headers && has_extension(name, loose))
                    ;
            }

            // 폴더의 플래그는 파일 노드가 없을 때만 본다(있으면 파일 쪽에서 이름으로 잡혀 근거가 겹친다).
            [[nodiscard]] bool looks_hand_managed_folder(const node_index index, const bool check_headers) const
            {
                const scan_node& value { node_at(index) };
                if (is_settings_folder_name(value.name))
                    return true;
                bool has_files { false };
                for_each_child(index, [&](const node_index child)
                {
                    has_files = has_files || !node_at(child).is_directory();
                });
                return !has_files
                    && (value.has(node_flag::has_cmake_lists)
                        || value.has(node_flag::has_vs_user_settings)
                        || (check_headers && value.has(node_flag::has_handwritten_file)))
                    ;
            }

            // 사람이 관리하는 설정 폴더(.vscode 같은 것) 아래인지 본다. 판정 범위 루트까지만 올라간다.
            [[nodiscard]] bool inside_settings_folder(const node_index index) const noexcept
            {
                for (node_index current { parent_of(index) }; current != no_node && current != scope_root_; current = parent_of(current))
                {
                    if (is_settings_folder_name(name_of(current)))
                        return true;
                }
                return false;
            }

            // 후보 깊은 곳에서 찾은 손으로 관리하는 파일을 근거에 적는다.
            // 산출물 조건이 설정 폴더(.vscode 같은 것) 자신을 잡았을 때도 여기서 건다.
            bool apply_deep_handwritten_check(verdict& value, const std::vector<node_index>& suspicious, const bool user) const
            {
                const bool settings_folder {
                    user
                    && node_at(value.node).is_directory()
                    && is_settings_folder_name(name_of(value.node))
                };
                if (suspicious.empty()
                    && !settings_folder)
                    return false;

                std::u8string line { tr(u8"domain.evidence.manual_descendants") };
                if (settings_folder)
                    line = tr(u8"domain.evidence.manual_settings", { { u8"name", name_of(value.node) } });
                if (!suspicious.empty())
                {
                    line.append(u8": ");
                    for (std::size_t position { 0 }; position < suspicious.size() && position < handwritten_name_limit; ++position)
                    {
                        if (position > 0)
                            line.append(u8", ");
                        line.append(relative_path(value.node, suspicious[position]));
                    }
                    if (suspicious.size() > handwritten_name_limit)
                        line.append(u8" …");
                }
                if (settings_folder
                    && value.handwritten_names.size() < handwritten_name_limit)
                    value.handwritten_names.push_back(std::u8string { name_of(value.node) });
                for (std::size_t position { 0 }; position < suspicious.size() && value.handwritten_names.size() < handwritten_name_limit; ++position)
                    value.handwritten_names.push_back(relative_path(value.node, suspicious[position]));
                value.evidence.push_back(std::move(line));
                return true;
            }

            // 수동 파일 의심으로 강등된 후보는 설정과 상관없이 해제다. CMake 마커로 확인한 빌드 트리(C)만 근거를 붙인 채 유지한다(spec 5.1.1).
            [[nodiscard]] bool decide_default_checked(const verdict& value, const bool other_repository, const bool handwritten) const noexcept
            {
                if (value.grade == confidence::protected_
                    || value.unit == delete_unit_kind::none
                    || other_repository
                    || value.manual_only
                    || (handwritten && value.grade != confidence::certain))
                    return false;
                if ((value.cost == regen_cost::r2_redownload || value.contains_redownload)
                    && !options_.check_redownload_by_default)
                    return false;
                switch (value.grade)
                {
                case confidence::certain:
                case confidence::high:
                    return true;
                case confidence::medium:
                    return options_.check_medium_by_default;
                default:
                    // A는 규칙이 판단하지 못한 것이라 설정과 무관하게 해제다. spec 5.1.1 CM-06 "A(기본 해제)"와
                    // 6.4 "설정에 따라 M, R2 조정"을 따른다 — 설정은 M과 R2만 움직인다.
                    return false;
                }
            }

            [[nodiscard]] bool is_strict_ancestor(const node_index ancestor, const node_index index) const noexcept
            {
                for (node_index current { parent_of(index) }; current != no_node; current = parent_of(current))
                {
                    if (current == ancestor)
                        return true;
                }
                return false;
            }

            // 후보의 blockers가 이미 index(또는 그 조상)를 피하고 있으면 index는 삭제 단위에 들지 않는다.
            [[nodiscard]] bool already_blocked(const verdict& value, const node_index index) const
            {
                for (node_index current { index }; current != value.node && current != no_node; current = parent_of(current))
                {
                    if (std::find(value.blockers.begin(), value.blockers.end(), current) != value.blockers.end())
                        return true;
                }
                return false;
            }

            // PR-07: 각 빌드 트리의 소스 루트(CMAKE_HOME_DIRECTORY)는 절대 대상이 아니다(spec 8.3-3). 소스 루트는 그 트리를
            // 판정할 때야 알 수 있고 트리보다 먼저 방문했을 수 있으므로, 판정이 다 모인 뒤 한 번에 고친다.
            // 실측: luil의 `build\video-benchmark`는 CMakeLists.txt와 손으로 쓴 소스를 둔 폴더이고 그 안의 `bin`이
            // 빌드 트리다. `bin`이 없어지면 컨테이너 하위 A 후보가 되어 통째로 지울 수 있게 된다.
            void protect_source_roots(const std::vector<discovered_workspace>& workspaces)
            {
                const std::size_t ordinary_count { source_roots_.size() };
                source_roots_.insert(source_roots_.end(), referenced_homes_.begin(), referenced_homes_.end());
                std::unordered_set<node_index> done {};
                for (const discovered_workspace& workspace : workspaces)
                    done.insert(workspace.node);
                for (std::size_t position { 0 }; position < source_roots_.size(); ++position)
                {
                    const auto& [source, tree, local_dependency] { source_roots_[position] };
                    if (done.contains(source))
                        continue;
                    const bool external_reference { position >= ordinary_count };

                    const std::u8string reason {
                        local_dependency
                        ? tr(u8"domain.evidence.local_source", { { u8"tree", relative_path(0, tree) } })
                        : tr(u8"domain.evidence.source_root", { { u8"tree", relative_path(0, tree) } })
                    };
                    bool protected_already { false };
                    bool inside_candidate { false };
                    for (verdict_draft& draft : drafts_)
                    {
                        if (cancel_.stop_requested())
                            return;
                        verdict& value { draft.value };
                        // 별도 판정하지 않은 캐시의 참조도 다른 후보에서 지킨다. 같은 빌드 트리에 흡수된
                        // _deps의 하위 빌드와 소스는 바깥 트리의 기존 판정을 따른다.
                        if (external_reference && (value.node == tree || is_strict_ancestor(value.node, tree)))
                            continue;
                        if (value.node == source)
                        {
                            if (value.grade != confidence::protected_)
                            {
                                // 후보 자신이 소스 루트다. 안쪽은 흡수되어 따로 판정되지 않았으므로 하위까지 보호 색이 맞다.
                                value = rebase(std::move(value), rule_of(u8"PR-07"));
                                value.unit = delete_unit_kind::none;
                                value.split_units.clear();
                                value.default_checked = false;
                                // 보호 판정은 후보가 아니다. 짐작 양보·수동 파일 표시는 후보에만 뜻이 있다.
                                value.handwritten_suspect = false;
                                value.yielded_rule_id.clear();
                                value.evidence.push_back(reason);
                            }
                            protected_already = true;
                            continue;
                        }
                        if (value.grade == confidence::protected_
                            || value.unit == delete_unit_kind::none
                            || !is_strict_ancestor(value.node, source)
                            || already_blocked(value, source))
                            continue;

                        inside_candidate = true;
                        value.blockers.push_back(source);
                        compute_split_units(value);
                        value.evidence.push_back(tr(u8"domain.evidence.protected_source", { { u8"path", relative_path(value.node, source) } }));
                        if (value.unit == delete_unit_kind::none)
                            value.default_checked = false;
                    }
                    if (external_reference && !inside_candidate && !protected_already)
                        continue;
                    done.insert(source);
                    if (protected_already)
                        continue;

                    verdict value { make_verdict(source, rule_of(u8"PR-07")) };
                    value.unit = delete_unit_kind::none;
                    value.evidence.push_back(reason);
                    // 따로 방문된 소스 폴더는 안쪽 판정(그 트리 자신 등)을 덮지 않게 자기 칸만 칠한다. 후보 안에 있던
                    // 소스는 안쪽이 흡수되어 판정이 없으므로 하위까지 보호 색으로 칠한다.
                    drafts_.push_back({ std::move(value), !inside_candidate });
                }
            }

            // 표 순서(할당 크기 내림차순)로 정렬한 뒤, 만든 순서(바깥 → 안쪽)로 칠해 안쪽 판정이 덧칠되게 한다.
            void finish(classification& output)
            {
                std::vector<std::size_t> order(drafts_.size());
                std::iota(order.begin(), order.end(), std::size_t { 0 });
                std::stable_sort(order.begin(), order.end(), [&](const std::size_t a, const std::size_t b)
                {
                    const std::uint64_t size_a { node_at(drafts_[a].value.node).allocated_bytes };
                    const std::uint64_t size_b { node_at(drafts_[b].value.node).allocated_bytes };
                    if (size_a != size_b)
                        return size_a > size_b;
                    return drafts_[a].value.node < drafts_[b].value.node;
                });

                std::vector<std::int32_t> rank(drafts_.size(), -1);
                for (std::size_t position { 0 }; position < order.size(); ++position)
                    rank[order[position]] = static_cast<std::int32_t>(position);

                for (std::size_t draft { 0 }; draft < drafts_.size(); ++draft)
                {
                    const verdict& value { drafts_[draft].value };
                    const display_class painted { display_class_of(value) };
                    std::vector<node_index> pending { value.node };
                    while (!pending.empty())
                    {
                        if (cancel_.stop_requested())
                        {
                            // 칠하는 중인 노드 색인은 아직 옮기지 않은 판정을 가리킨다.
                            output = {};
                            return;
                        }
                        const node_index current { pending.back() };
                        pending.pop_back();
                        output.node_classes[current] = painted;
                        output.node_verdicts[current] = rank[draft];
                        if (drafts_[draft].paint_self_only)
                            break;
                        for_each_child(current, [&](const node_index child)
                        {
                            pending.push_back(child);
                        });
                    }
                }

                output.verdicts.reserve(drafts_.size());
                for (const std::size_t draft : order)
                    output.verdicts.push_back(std::move(drafts_[draft].value));
            }

            const scan_result& result_;
            const classify_options& options_;
            const read_text_file& read_file_;
            std::stop_token cancel_ {};
            std::vector<verdict_draft> drafts_ {};
            std::vector<pending_visit> stack_ {};
            std::vector<std::uint8_t> subtree_has_cmake_cache_ {};
            mutable std::vector<std::int8_t> inner_workspaces_ {};
            std::vector<source_reference> source_roots_ {};
            std::vector<source_reference> referenced_homes_ {};
            std::unordered_set<node_index> local_dependencies_ {};
            std::unordered_set<node_index> custom_fetchcontent_bases_ {};
            // 지금 판정 중인 작업 영역 루트와 그 절대 경로다. workspace 방식이면 노드 0이다.
            node_index scope_root_ { 0 };
            std::wstring scope_path_ {};
            std::vector<active_exclusion> active_exclusions_ {};
            std::vector<active_rule> active_rules_ {};
            // 지금 작업 영역의 설치 위치 후보다(CM-07). 노드 → 그 위치를 가리킨 트리.
            std::unordered_map<node_index, install_target> install_targets_ {};
            std::unordered_map<node_index, std::optional<cmake_cache>> caches_ {};
        };
    }

    bool same_path(const std::wstring_view a, const std::wstring_view b) noexcept
    {
        return equal_folded(comparable_view(a), comparable_view(b));
    }

    bool is_path_under(const std::wstring_view child, const std::wstring_view parent) noexcept
    {
        const std::wstring_view child_view { comparable_view(child) };
        const std::wstring_view parent_view { comparable_view(parent) };
        if (parent_view.empty()
            || parent_view.size() > child_view.size())
            return false;
        if (!equal_folded(child_view.substr(0, parent_view.size()), parent_view))
            return false;
        return child_view.size() == parent_view.size()
            || is_separator(child_view[parent_view.size()])
            ;
    }

    classification classify(const scan_result& result, const classify_options& options, const read_text_file& read_file, std::stop_token cancel)
    {
        classification classes { classifier_run { result, options, read_file, std::move(cancel) }.run() };
        // 처음 체크를 끄는 실행이다. 판정이 쓰는 모든 길(첫 체크·이어 받기·처음 체크로·규칙 미리 보기)이 이 값을 읽으므로 한곳에서 끈다.
        if (options.suppress_default_checks)
        {
            for (verdict& value : classes.verdicts)
                value.default_checked = false;
        }
        return classes;
    }

    bool is_workspace_root(const scan_result& result, const node_index index)
    {
        if (index >= result.nodes.size())
            return false;
        const scan_node& value { result.nodes[index] };
        return value.has(node_flag::has_git_marker)
            || value.has(node_flag::has_cmake_lists)
            || directory_kind(result, index, workspace_search::all).has_value()
            ;
    }

    bool is_project_manifest_name(const std::u8string_view name) noexcept
    {
        return named_manifest(name) || has_extension(name, dotnet_extensions);
    }

    workspace_search workspace_search_in(const workspace_search parent, const std::u8string_view directory) noexcept
    {
        if (parent == workspace_search::none)
            return parent;
        // 의존성 저장소와 가상 환경은 패키지마다 원래 프로젝트 표지까지 들어 있다.
        constexpr std::u8string_view dependencies[] {
            u8".git", u8"node_modules", u8".pnpm-store", u8".yarn", u8".venv", u8"venv", u8"site-packages"
            , u8".tox", u8".nox", u8".gradle", u8".nuget", u8"_deps", u8"vcpkg_installed"
        };
        const auto matches = [directory](const std::u8string_view name) { return equals_ascii_nocase(directory, name); };
        if (std::ranges::any_of(dependencies, matches))
            return workspace_search::none;

        // build 같은 이름은 소스 폴더에도 쓴다. 기존 저장소·솔루션·CMake 탐색은 남긴다.
        constexpr std::u8string_view outputs[] {
            u8"build", u8"out", u8"target", u8"dist", u8"bin", u8"obj", u8".next", u8".nuxt", u8".output", u8".cache"
        };
        if (std::ranges::any_of(outputs, matches))
            return workspace_search::without_manifests;
        return parent;
    }

    void workspace_files::observe(const scan_node& file, const workspace_search search) noexcept
    {
        if (visual_studio || search == workspace_search::none)
            return;
        if (is_solution_file_name(file.name))
            visual_studio = true;
        else if (search == workspace_search::all && !file.has(node_flag::reparse_point | node_flag::cloud_placeholder | node_flag::access_denied))
        {
            if (has_extension(file.name, dotnet_extensions))
                visual_studio = true;
            else if (!project)
                project = named_manifest(file.name);
        }
    }

    std::optional<workspace_kind> workspace_files::kind(const bool has_git, const bool has_cmake_lists) const noexcept
    {
        if (has_cmake_lists)
            return workspace_kind::cmake;
        if (visual_studio)
            return workspace_kind::visual_studio;
        if (project)
            return workspace_kind::project;
        if (has_git)
            return workspace_kind::repository;
        return std::nullopt;
    }

    bool is_solution_file_name(const std::u8string_view name) noexcept
    {
        return ends_with_ascii_nocase(name, u8".sln")
            || ends_with_ascii_nocase(name, u8".slnx")
            ;
    }

    open_mode effective_open_mode(const scan_result& result, const open_mode requested)
    {
        if (requested == open_mode::folder_of_workspaces
            && result.nodes.empty() == false
            && is_workspace_root(result, 0))
            return open_mode::workspace;
        return requested;
    }

    std::vector<node_index> user_rule_matches(const scan_result& result, const user_artifact_rule& rule, const open_mode mode, std::stop_token cancel)
    {
        classify_options options {};
        options.mode = mode;
        options.user_rules.rules.push_back(rule);
        const read_text_file no_reader {};
        return classifier_run { result, options, no_reader, std::move(cancel) }.collect_matches(false);
    }

    std::vector<node_index> user_exclusion_matches(const scan_result& result, const user_exclusion& exclusion, const open_mode mode, std::stop_token cancel)
    {
        classify_options options {};
        options.mode = mode;
        options.user_rules.exclusions.push_back(exclusion);
        const read_text_file no_reader {};
        return classifier_run { result, options, no_reader, std::move(cancel) }.collect_matches(true);
    }

    std::vector<rule_preview_entry> group_rule_preview(
        const classification& draft
        , const std::u8string_view rule_id
        , const std::vector<node_index>& matched
    )
    {
        std::vector<rule_preview_entry> entries {};
        entries.reserve(matched.size());
        for (const node_index node : matched)
        {
            rule_preview_entry entry {};
            entry.node = node;
            const std::int32_t slot { node < draft.node_verdicts.size() ? draft.node_verdicts[node] : -1 };
            if (slot < 0
                || static_cast<std::size_t>(slot) >= draft.verdicts.size())
            {
                entry.group = rule_preview_group::not_judged;
                entries.push_back(std::move(entry));
                continue;
            }

            const verdict& value { draft.verdicts[static_cast<std::size_t>(slot)] };
            entry.verdict_index = static_cast<std::size_t>(slot);
            entry.inside = value.node != node;
            if (value.rule_id == rule_id)
            {
                if (entry.inside)
                    entry.group = rule_preview_group::inside_own_candidate;
                else if (value.yielded_rule_id.empty())
                    entry.group = rule_preview_group::new_candidate;
                else
                {
                    entry.group = rule_preview_group::replaces_guess;
                    entry.rule_id = value.yielded_rule_id;
                }
                entry.default_checked = value.default_checked;
            }
            else
            {
                entry.group = rule_preview_group::other_rule_first;
                entry.rule_id = value.rule_id;
            }
            entries.push_back(std::move(entry));
        }
        return entries;
    }
}
