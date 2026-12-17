#include "test_support.h"

#include "domain/artifact_model.h"
#include "domain/classifier.h"
#include "domain/scan_model.h"
#include "domain/user_rules.h"
#include "infrastructure/win32/workspace_scanner.h"

#include <windows.h>
#include <sddl.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

// 스캐너 test는 실행 파일 옆 `fixture` 폴더에 작은 트리를 새로 만들어 훑는다. 지우는 동작은 그 폴더 안에서만,
// 우리가 만든 표식 파일이 있을 때만 한다. 실측 스모크는 환경 변수 WSC_SCAN_SMOKE_PATH가 있을 때만 돈다.

namespace wsc {
    namespace {
        constexpr std::wstring_view sentinel_name { L"wsc_scanner_fixture.txt" };

        struct fixture_file
        {
            std::wstring_view path {};
            std::uint64_t size { 0 };
        };

        // 스캔에 잡혀야 하는 파일 전부다. 정션 대상(target)의 파일은 한 번만 세어야 하고, 잠근 폴더의 파일은
        // 세지 않으므로 이 목록에 없다.
        constexpr fixture_file visible_files[] {
            { sentinel_name, 16 }
            , { L"a.txt", 5000 }
            , { L"small.cpp", 10 }
            , { L"CMakeLists.txt", 20 }
            , { L"empty.txt", 0 }
            , { L"cluster_plus.bin", 4097 }
            , { L".git\\HEAD", 30 }
            , { L"build\\CMakeCache.txt", 100 }
            , { L"build\\CMakeFiles\\x.bin", 9000 }
            , { L"build\\big.bin", 20000 }
            , { L"x64\\Debug\\proj.tlog\\proj.lastbuildstate", 50 }
            , { L"sub\\tasks.vs.json", 10 }
            , { L"sub\\nested\\.git", 40 }
            , { L"sub\\nested\\main.h", 10 }
            , { L"target\\t.bin", 7001 }
            , { L"ties\\B.bin", 100 }
            , { L"ties\\a.bin", 100 }
            , { L"deep\\a\\b\\x.lastbuildstate", 5 }
        };

        constexpr std::wstring_view fixture_directories[] {
            L".git", L"build", L"build\\CMakeFiles", L"x64", L"x64\\Debug", L"x64\\Debug\\proj.tlog"
            , L"sub", L"sub\\nested", L"target", L"ties", L"locked", L"deep", L"deep\\a", L"deep\\a\\b"
        };

        // 정션까지 친 폴더 수다(fixture_directories + link).
        constexpr std::uint32_t expected_directory_count { 15 };

        [[nodiscard]] std::wstring executable_directory()
        {
            std::wstring path(MAX_PATH, L'\0');
            for (;;)
            {
                const DWORD written { GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())) };
                if (written < path.size())
                {
                    path.resize(written);
                    break;
                }
                path.resize(path.size() * 2);
            }
            return path.substr(0, path.rfind(L'\\'));
        }

        [[nodiscard]] std::wstring fixture_root()
        {
            return executable_directory() + L"\\fixture";
        }

        [[nodiscard]] bool path_exists(const std::wstring& path)
        {
            return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
        }

        bool apply_dacl(const std::wstring& path, const wchar_t* sddl)
        {
            PSECURITY_DESCRIPTOR descriptor { nullptr };
            if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &descriptor, nullptr))
                return false;

            const bool applied { SetFileSecurityW(path.c_str(), DACL_SECURITY_INFORMATION, descriptor) != FALSE };
            LocalFree(descriptor);
            return applied;
        }

        // 모든 사람의 접근을 막는다. 소유자는 DACL과 무관하게 WRITE_DAC를 가지므로 나중에 되돌릴 수 있다.
        bool lock_directory(const std::wstring& path)
        {
            return apply_dacl(path, L"D:P(D;OICI;FA;;;WD)");
        }

        bool unlock_directory(const std::wstring& path)
        {
            return apply_dacl(path, L"D:P(A;OICI;FA;;;WD)");
        }

        // 재분석 지점은 따라 들어가지 않고 링크 자신만 지운다. 정션 대상이 지워지는 사고를 막는다.
        void remove_tree(const std::wstring& path)
        {
            WIN32_FIND_DATAW data {};
            const std::wstring pattern { path + L"\\*" };
            const HANDLE find { FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, 0) };
            if (find != INVALID_HANDLE_VALUE)
            {
                do
                {
                    const std::wstring_view name { data.cFileName };
                    if (name == L"." || name == L"..")
                        continue;

                    const std::wstring child { path + L"\\" + std::wstring { name } };
                    const DWORD attributes { data.dwFileAttributes };
                    if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
                    {
                        if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
                            RemoveDirectoryW(child.c_str());
                        else
                            DeleteFileW(child.c_str());
                        continue;
                    }

                    SetFileAttributesW(child.c_str(), FILE_ATTRIBUTE_NORMAL);
                    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
                    {
                        remove_tree(child);
                        RemoveDirectoryW(child.c_str());
                    }
                    else
                    {
                        DeleteFileW(child.c_str());
                    }
                } while (FindNextFileW(find, &data));
                FindClose(find);
            }
        }

        [[nodiscard]] bool remove_fixture(const std::wstring& root)
        {
            if (!path_exists(root))
                return true;
            // 우리가 만든 fixture가 아니면 손대지 않는다.
            if (!path_exists(root + L"\\" + std::wstring { sentinel_name }))
                return false;

            const std::wstring locked { root + L"\\locked" };
            if (path_exists(locked))
                unlock_directory(locked);
            remove_tree(root);
            return RemoveDirectoryW(root.c_str()) != FALSE;
        }

        bool write_file(const std::wstring& path, const std::uint64_t size)
        {
            const HANDLE file { CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr) };
            if (file == INVALID_HANDLE_VALUE)
                return false;

            const std::string content(static_cast<std::size_t>(size), 'x');
            DWORD written { 0 };
            const bool succeeded {
                size == 0
                || WriteFile(file, content.data(), static_cast<DWORD>(content.size()), &written, nullptr) != FALSE
            };
            CloseHandle(file);
            return succeeded && written == size;
        }

        // 한 번 만들어 모든 test가 같이 쓴다. 실패하면 빈 문자열이다.
        [[nodiscard]] const std::wstring& fixture()
        {
            static const std::wstring root {
                []() -> std::wstring
                {
                    const std::wstring path { fixture_root() };
                    if (!remove_fixture(path))
                        return {};
                    if (!CreateDirectoryW(path.c_str(), nullptr))
                        return {};
                    for (const std::wstring_view directory : fixture_directories)
                    {
                        if (!CreateDirectoryW((path + L"\\" + std::wstring { directory }).c_str(), nullptr))
                            return {};
                    }
                    for (const fixture_file& file : visible_files)
                    {
                        if (!write_file(path + L"\\" + std::wstring { file.path }, file.size))
                            return {};
                    }
                    if (!write_file(path + L"\\locked\\hidden.bin", 3000))
                        return {};

                    const std::wstring command { L"mklink /J \"" + path + L"\\link\" \"" + path + L"\\target\" >nul" };
                    _wsystem(command.c_str());
                    const DWORD link_attributes { GetFileAttributesW((path + L"\\link").c_str()) };
                    if (link_attributes == INVALID_FILE_ATTRIBUTES
                        || (link_attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
                        return {};
                    return path;
                }()
            };
            return root;
        }

        // 잠근 폴더는 스캔하는 동안만 잠가 둔다. 잠근 채로 끝나면 작업 폴더를 정리할 때 걸린다.
        [[nodiscard]] scan_result scan_fixture(const unsigned thread_count, scan_progress& progress)
        {
            const std::wstring locked { fixture() + L"\\locked" };
            WSC_CHECK(lock_directory(locked));
            std::stop_source source {};
            scan_result result { scan_workspace({ fixture(), thread_count }, progress, source.get_token()) };
            WSC_CHECK(unlock_directory(locked));
            return result;
        }

        [[nodiscard]] scan_result scan_fixture(const unsigned thread_count)
        {
            scan_progress progress {};
            return scan_fixture(thread_count, progress);
        }

        [[nodiscard]] std::uint64_t round_up(const std::uint64_t value, const std::uint64_t unit)
        {
            return (value + unit - 1) / unit * unit;
        }

        [[nodiscard]] const scan_node& node_at(const scan_result& result, const std::u8string_view relative_path)
        {
            static const scan_node missing {};
            const node_index index { find_node_by_relative_path(result, relative_path) };
            WSC_CHECK(index != no_node);
            return index == no_node ? missing : result.nodes[index];
        }

        [[nodiscard]] bool ordered(const scan_result& result, const node_index left, const node_index right)
        {
            const scan_node& left_node { result.nodes[left] };
            const scan_node& right_node { result.nodes[right] };
            return left_node.allocated_bytes >= right_node.allocated_bytes;
        }

        // 손으로 만든 결과다. ws ─ build ─ CMakeCache.txt, ws ─ src ─ 한글.cpp
        [[nodiscard]] scan_result make_manual_result(std::wstring root_path)
        {
            scan_result result {};
            result.root_path = std::move(root_path);
            result.nodes.resize(5);
            result.nodes[0].name = u8"ws";
            result.nodes[1] = { .parent = 0, .name = u8"build" };
            result.nodes[2] = { .parent = 1, .name = u8"CMakeCache.txt" };
            result.nodes[3] = { .parent = 0, .name = u8"src" };
            result.nodes[4] = { .parent = 3, .name = u8"한글.cpp" };
            result.child_indices = { 0, 3, 1, 2, 4 };
            result.nodes[0].first_child = 1;
            result.nodes[0].child_count = 2;
            result.nodes[1].first_child = 3;
            result.nodes[1].child_count = 1;
            result.nodes[3].first_child = 4;
            result.nodes[3].child_count = 1;
            return result;
        }
    }
}

WSC_TEST("scan_model: 상대 경로를 부모를 따라 조립한다")
{
    const wsc::scan_result result { wsc::make_manual_result(L"C:\\ws") };
    WSC_CHECK(wsc::node_relative_path(result, 0).empty());
    WSC_CHECK(wsc::node_relative_path(result, 2) == u8"build\\CMakeCache.txt");
    WSC_CHECK(wsc::node_relative_path(result, 4) == u8"src\\한글.cpp");
    WSC_CHECK(wsc::node_relative_path(result, 99).empty());
}

WSC_TEST("scan_model: 상대 경로로 찾을 때 대소문자와 구분자를 가리지 않는다")
{
    const wsc::scan_result result { wsc::make_manual_result(L"C:\\ws") };
    WSC_CHECK_EQ(wsc::node_index { 0 }, wsc::find_node_by_relative_path(result, u8""));
    WSC_CHECK_EQ(wsc::node_index { 2 }, wsc::find_node_by_relative_path(result, u8"build\\CMakeCache.txt"));
    WSC_CHECK_EQ(wsc::node_index { 2 }, wsc::find_node_by_relative_path(result, u8"BUILD/cmakecache.TXT"));
    WSC_CHECK_EQ(wsc::node_index { 4 }, wsc::find_node_by_relative_path(result, u8"\\src\\한글.cpp\\"));
    WSC_CHECK_EQ(wsc::no_node, wsc::find_node_by_relative_path(result, u8"src\\missing.cpp"));
    WSC_CHECK_EQ(wsc::no_node, wsc::find_node_by_relative_path(result, u8"build\\CMakeCache.txt\\more"));
    WSC_CHECK_EQ(wsc::no_node, wsc::find_node_by_relative_path(wsc::scan_result {}, u8""));
}

WSC_TEST("scan_model: 절대 경로는 루트 경로에 UTF-16으로 붙인다")
{
    const wsc::scan_result result { wsc::make_manual_result(L"C:\\ws") };
    WSC_CHECK(wsc::node_absolute_path(result, 0) == L"C:\\ws");
    WSC_CHECK(wsc::node_absolute_path(result, 4) == L"C:\\ws\\src\\한글.cpp");
    WSC_CHECK(wsc::node_absolute_path(result, 99).empty());

    // 드라이브 루트는 구분자를 두 번 넣지 않는다. BMP 밖 문자는 대리 쌍이 된다.
    wsc::scan_result drive { wsc::make_manual_result(L"D:\\") };
    drive.nodes[4].name = u8"\U0001F600.txt";
    WSC_CHECK(wsc::node_absolute_path(drive, 1) == L"D:\\build");
    WSC_CHECK(wsc::node_absolute_path(drive, 4) == L"D:\\src\\\U0001F600.txt");
}

WSC_TEST("scanner: fixture의 합계·개수·마커 플래그")
{
    const std::wstring& root_path { wsc::fixture() };
    WSC_CHECK(!root_path.empty());
    if (root_path.empty())
        return;

    wsc::scan_progress progress {};
    const wsc::scan_result result { wsc::scan_fixture(4, progress) };
    WSC_CHECK(!result.cancelled);
    WSC_CHECK(result.root_path == root_path);
    WSC_CHECK(result.cluster_size >= 512);

    std::uint64_t logical { 0 };
    std::uint64_t allocated { 0 };
    for (const wsc::fixture_file& file : wsc::visible_files)
    {
        logical += file.size;
        allocated += wsc::round_up(file.size, result.cluster_size);
    }

    const wsc::scan_node& root { result.root() };
    WSC_CHECK(root.name == u8"fixture");
    WSC_CHECK(root.is_directory());
    WSC_CHECK_EQ(logical, root.logical_bytes);
    WSC_CHECK_EQ(allocated, root.allocated_bytes);
    WSC_CHECK_EQ(static_cast<std::uint32_t>(std::size(wsc::visible_files)), root.file_count);
    WSC_CHECK_EQ(wsc::expected_directory_count, root.directory_count);
    WSC_CHECK_EQ(std::uint32_t { 1 }, result.error_count);
    WSC_CHECK_EQ(result.nodes.size(), result.child_indices.size());

    // 진행률은 노드 합계와 같아야 한다(루트 자신은 세지 않는다).
    const wsc::scan_progress_snapshot snapshot { progress.snapshot() };
    WSC_CHECK_EQ(std::uint64_t { root.file_count }, snapshot.files);
    WSC_CHECK_EQ(std::uint64_t { root.directory_count }, snapshot.directories);
    WSC_CHECK_EQ(root.allocated_bytes, snapshot.bytes);
    WSC_CHECK(!snapshot.current_path.empty());

    using namespace wsc::node_flag;
    WSC_CHECK(root.has(has_git_marker));
    WSC_CHECK(root.has(has_cmake_lists));
    WSC_CHECK(root.has(has_handwritten_file));
    WSC_CHECK(root.has(contains_git_marker));
    WSC_CHECK(root.has(contains_reparse_point));
    WSC_CHECK(!root.has(has_cmake_cache));
    WSC_CHECK(!root.has(has_msbuild_marker));

    const wsc::scan_node& build { wsc::node_at(result, u8"build") };
    WSC_CHECK(build.has(has_cmake_cache));
    WSC_CHECK(build.has(has_cmake_files));
    WSC_CHECK(!build.has(contains_reparse_point));
    WSC_CHECK(!build.has(contains_git_marker));
    WSC_CHECK_EQ(wsc::round_up(100, result.cluster_size) + wsc::round_up(9000, result.cluster_size) + wsc::round_up(20000, result.cluster_size), build.allocated_bytes);
    WSC_CHECK_EQ(std::uint32_t { 3 }, build.file_count);
    WSC_CHECK_EQ(std::uint32_t { 1 }, build.directory_count);

    // MSBuild 표식은 표식 항목의 부모와 조부모까지만이다. `proj.tlog` 폴더 자신이 표식이므로 Debug와 x64에,
    // 그 안의 `.lastbuildstate`는 proj.tlog와 Debug에 선다. 세 단계 위인 루트에는 서지 않는다(위의 검사).
    WSC_CHECK(wsc::node_at(result, u8"x64\\Debug\\proj.tlog").has(has_msbuild_marker));
    WSC_CHECK(wsc::node_at(result, u8"x64\\Debug").has(has_msbuild_marker));
    WSC_CHECK(wsc::node_at(result, u8"x64").has(has_msbuild_marker));
    WSC_CHECK(!wsc::node_at(result, u8"build").has(has_msbuild_marker));
    WSC_CHECK(wsc::node_at(result, u8"deep\\a\\b").has(has_msbuild_marker));
    WSC_CHECK(wsc::node_at(result, u8"deep\\a").has(has_msbuild_marker));
    WSC_CHECK(!wsc::node_at(result, u8"deep").has(has_msbuild_marker));

    const wsc::scan_node& sub { wsc::node_at(result, u8"sub") };
    WSC_CHECK(sub.has(has_vs_user_settings));
    WSC_CHECK(sub.has(contains_git_marker));
    WSC_CHECK(!sub.has(has_git_marker));
    const wsc::scan_node& nested { wsc::node_at(result, u8"sub\\nested") };
    WSC_CHECK(nested.has(has_git_marker));
    WSC_CHECK(nested.has(has_handwritten_file));
    WSC_CHECK(!nested.has(contains_git_marker));
    WSC_CHECK(!wsc::node_at(result, u8"sub\\nested\\.git").is_directory());

    const wsc::scan_node& locked { wsc::node_at(result, u8"locked") };
    WSC_CHECK(locked.has(access_denied));
    WSC_CHECK_EQ(std::uint32_t { 0 }, locked.child_count);
    WSC_CHECK_EQ(std::uint64_t { 0 }, locked.allocated_bytes);

    WSC_CHECK_EQ(std::uint64_t { 0 }, wsc::node_at(result, u8"empty.txt").allocated_bytes);
    WSC_CHECK_EQ(wsc::round_up(4097, result.cluster_size), wsc::node_at(result, u8"cluster_plus.bin").allocated_bytes);

    // 부모·자식 인덱스와 상대 경로가 서로 맞는다.
    for (wsc::node_index index { 1 }; index < result.nodes.size(); ++index)
    {
        WSC_CHECK(result.nodes[index].parent < index);
        WSC_CHECK_EQ(index, wsc::find_node_by_relative_path(result, wsc::node_relative_path(result, index)));
    }
    WSC_CHECK(wsc::node_absolute_path(result, wsc::find_node_by_relative_path(result, u8"build\\CMakeFiles")) == root_path + L"\\build\\CMakeFiles");
}

WSC_TEST("scanner: 정션은 노드로만 남고 따라가지 않는다")
{
    if (wsc::fixture().empty())
        return;

    const wsc::scan_result result { wsc::scan_fixture(2) };
    const wsc::scan_node& link { wsc::node_at(result, u8"link") };
    WSC_CHECK(link.has(wsc::node_flag::reparse_point));
    WSC_CHECK(link.is_directory());
    WSC_CHECK_EQ(std::uint32_t { 0 }, link.child_count);
    WSC_CHECK_EQ(std::uint64_t { 0 }, link.logical_bytes);
    WSC_CHECK_EQ(std::uint64_t { 0 }, link.allocated_bytes);
    WSC_CHECK_EQ(wsc::no_node, wsc::find_node_by_relative_path(result, u8"link\\t.bin"));

    // 대상 쪽 파일(7001바이트, 고유한 크기)은 한 번만 센다.
    std::uint32_t seen { 0 };
    for (const wsc::scan_node& node : result.nodes)
    {
        if (node.logical_bytes == 7001 && !node.is_directory())
            ++seen;
    }
    WSC_CHECK_EQ(std::uint32_t { 1 }, seen);
    WSC_CHECK(!wsc::node_at(result, u8"target").has(wsc::node_flag::contains_reparse_point));
}

WSC_TEST("scanner: 자식은 할당 크기 내림차순, 같으면 대소문자 무시 이름순")
{
    if (wsc::fixture().empty())
        return;

    const wsc::scan_result result { wsc::scan_fixture(3) };
    for (const wsc::scan_node& node : result.nodes)
    {
        for (std::uint32_t position { 1 }; position < node.child_count; ++position)
            WSC_CHECK(wsc::ordered(result, result.child(node, position - 1), result.child(node, position)));
    }

    const wsc::scan_node& root { result.root() };
    WSC_CHECK(result.nodes[result.child(root, 0)].name == u8"build");

    // 바이트 순이면 B가 먼저지만 대소문자를 무시하면 a가 먼저다.
    const wsc::scan_node& ties { wsc::node_at(result, u8"ties") };
    WSC_CHECK_EQ(std::uint32_t { 2 }, ties.child_count);
    WSC_CHECK(result.nodes[result.child(ties, 0)].name == u8"a.bin");
    WSC_CHECK(result.nodes[result.child(ties, 1)].name == u8"B.bin");
}

WSC_TEST("scanner: 스레드 수가 달라도 결과가 같다")
{
    if (wsc::fixture().empty())
        return;

    const wsc::scan_result single { wsc::scan_fixture(1) };
    const wsc::scan_result many { wsc::scan_fixture(8) };
    WSC_CHECK_EQ(single.nodes.size(), many.nodes.size());
    WSC_CHECK_EQ(single.error_count, many.error_count);
    for (wsc::node_index index { 0 }; index < single.nodes.size(); ++index)
    {
        const wsc::scan_node& left { single.nodes[index] };
        const wsc::node_index other { wsc::find_node_by_relative_path(many, wsc::node_relative_path(single, index)) };
        WSC_CHECK(other != wsc::no_node);
        if (other == wsc::no_node)
            continue;

        const wsc::scan_node& right { many.nodes[other] };
        WSC_CHECK_EQ(left.flags, right.flags);
        WSC_CHECK_EQ(left.allocated_bytes, right.allocated_bytes);
        WSC_CHECK_EQ(left.logical_bytes, right.logical_bytes);
        WSC_CHECK_EQ(left.file_count, right.file_count);
        WSC_CHECK_EQ(left.directory_count, right.directory_count);
        WSC_CHECK_EQ(left.newest_write_time, right.newest_write_time);
        WSC_CHECK_EQ(left.child_count, right.child_count);
    }
}

WSC_TEST("scanner: 미리 취소하면 루트만 남기고 바로 돌아온다")
{
    if (wsc::fixture().empty())
        return;

    std::stop_source source {};
    source.request_stop();
    wsc::scan_progress progress {};
    const wsc::scan_result result { wsc::scan_workspace({ wsc::fixture(), 4 }, progress, source.get_token()) };
    WSC_CHECK(result.cancelled);
    WSC_CHECK_EQ(std::size_t { 1 }, result.nodes.size());
    WSC_CHECK_EQ(std::uint32_t { 0 }, result.root().child_count);
}

// 스캔 도중에 취소가 와도 워커가 잠들어 멈추지 않고 돌아와야 한다. 시점은 경쟁이라 여러 번 돌린다.
WSC_TEST("scanner: 도중 취소에도 멈추지 않고 돌아온다")
{
    if (wsc::fixture().empty())
        return;

    for (int round { 0 }; round < 20; ++round)
    {
        std::stop_source source {};
        wsc::scan_progress progress {};
        std::jthread canceller { [&source] { source.request_stop(); } };
        const wsc::scan_result result { wsc::scan_workspace({ wsc::fixture(), 8 }, progress, source.get_token()) };
        WSC_CHECK(!result.nodes.empty());
        if (result.cancelled)
            WSC_CHECK_EQ(std::size_t { 1 }, result.nodes.size());
    }
}

WSC_TEST("scanner: 없는 루트는 접근 거부 루트 하나로 끝난다")
{
    wsc::scan_progress progress {};
    std::stop_source source {};
    const wsc::scan_result result { wsc::scan_workspace({ wsc::fixture_root() + L"\\no_such_directory", 2 }, progress, source.get_token()) };
    WSC_CHECK(!result.cancelled);
    WSC_CHECK_EQ(std::size_t { 1 }, result.nodes.size());
    WSC_CHECK(result.root().has(wsc::node_flag::access_denied));
    WSC_CHECK_EQ(std::uint32_t { 1 }, result.error_count);
    WSC_CHECK(result.root().name == u8"no_such_directory");
}

WSC_TEST("scanner: 루트 경로를 정규화한다(접두·끝 구분자·슬래시)")
{
    const std::wstring& root_path { wsc::fixture() };
    if (root_path.empty())
        return;

    std::wstring slashed { L"\\\\?\\" + root_path + L"\\" };
    for (wchar_t& character : slashed)
    {
        if (character == L'\\' && &character > slashed.data() + 3)
            character = L'/';
    }
    std::stop_source source {};
    wsc::scan_progress progress {};
    const wsc::scan_result result { wsc::scan_workspace({ slashed, 2 }, progress, source.get_token()) };
    WSC_CHECK(result.root_path == root_path);
}

namespace wsc {
    namespace {
        // 폴더 열기의 "찾는 중" 목록을 보는 작은 트리다. 정션은 만들지 않는다(지울 때 따라 들어갈 일이 없다).
        //  - alpha: CMakeLists.txt. 안의 third_party\nested(.git)와 sub(*.sln)는 작업 영역 안이라 목록에 없다
        //  - beta: beta.slnx(Visual Studio) · gamma: .git 파일(worktree, 저장소)
        //  - group: 표지 없음. 그 아래 delta(CMakeLists.txt + .git → CMake)와 epsilon(.git 폴더 → 저장소)
        //  - kept\zeta: CMakeLists.txt. 판정에서 "kept" 예외로 덮으면 판정의 작업 영역에서 빠진다
        //  - loose: 표지 없음
        class find_scratch
        {
        public:
            explicit find_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            find_scratch(const find_scratch&) = delete;
            find_scratch& operator=(const find_scratch&) = delete;

            ~find_scratch()
            {
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
            }

            void put(const std::filesystem::path& relative, const std::string_view text) const
            {
                std::error_code error {};
                std::filesystem::create_directories((path_ / relative).parent_path(), error);
                std::ofstream stream { path_ / relative, std::ios::binary };
                stream << text;
            }

            [[nodiscard]] const std::filesystem::path& path() const noexcept
            {
                return path_;
            }

        private:
            std::filesystem::path path_ {};
        };

        void make_find_tree(const find_scratch& folder)
        {
            folder.put(L"notes.txt", "메모");
            folder.put(L"alpha\\CMakeLists.txt", "project(alpha)");
            folder.put(L"alpha\\third_party\\nested\\.git\\HEAD", "ref: refs/heads/main");
            folder.put(L"alpha\\sub\\tool.sln", "sln");
            folder.put(L"beta\\beta.slnx", "<Solution />");
            folder.put(L"gamma\\.git", "gitdir: elsewhere");
            folder.put(L"group\\delta\\CMakeLists.txt", "project(delta)");
            folder.put(L"group\\delta\\.git\\HEAD", "ref: refs/heads/main");
            folder.put(L"group\\epsilon\\.git\\HEAD", "ref: refs/heads/main");
            folder.put(L"kept\\zeta\\CMakeLists.txt", "project(zeta)");
            folder.put(L"loose\\z.bin", "zz");
        }

        // 키 → 종류다. 찾은 차례는 병렬 워커에 달려 견주지 않는다.
        [[nodiscard]] std::map<std::u8string, workspace_kind> kinds_of(const std::vector<found_workspace>& found)
        {
            std::map<std::u8string, workspace_kind> kinds {};
            for (const found_workspace& item : found)
                kinds.emplace(item.key, item.kind);
            return kinds;
        }

        [[nodiscard]] std::map<std::u8string, workspace_kind> kinds_of(const scan_result& result, const classification& classes)
        {
            std::map<std::u8string, workspace_kind> kinds {};
            for (const discovered_workspace& item : classes.workspaces)
                kinds.emplace(node_relative_path(result, item.node), item.kind);
            return kinds;
        }
    }
}

WSC_TEST("scanner: 폴더 열기는 조상에 작업 영역이 없는 표지 폴더를 찾아 쌓고, 판정의 작업 영역과 같다")
{
    const wsc::find_scratch folder { L"wsc-scan-find" };
    wsc::make_find_tree(folder);
    for (const unsigned threads : { 1U, 8U })
    {
        wsc::scan_progress progress {};
        std::stop_source source {};
        wsc::scan_options options { folder.path().native(), threads };
        options.find_workspaces = true;
        const wsc::scan_result result { wsc::scan_workspace(options, progress, source.get_token()) };
        const std::vector<wsc::found_workspace> found { progress.workspaces_since(0) };
        // 한 곳은 한 번만 선다. 이름은 키의 끝 조각이다.
        WSC_CHECK_EQ(std::size_t { 6 }, found.size());
        for (const wsc::found_workspace& item : found)
            WSC_CHECK(item.key.ends_with(item.name));
        const std::map<std::u8string, wsc::workspace_kind> expected {
            { u8"alpha", wsc::workspace_kind::cmake }
            , { u8"beta", wsc::workspace_kind::visual_studio }
            , { u8"gamma", wsc::workspace_kind::repository }
            , { u8"group\\delta", wsc::workspace_kind::cmake }
            , { u8"group\\epsilon", wsc::workspace_kind::repository }
            , { u8"kept\\zeta", wsc::workspace_kind::cmake }
        };
        WSC_CHECK(wsc::kinds_of(found) == expected);
        WSC_CHECK(progress.snapshot().root_workspace == false);
        // 꼬리만 가져가는 길: 받은 수 뒤는 비고, 앞을 건너뛰면 나머지만 온다.
        WSC_CHECK(progress.workspaces_since(found.size()).empty());
        WSC_CHECK_EQ(found.size() - 2, progress.workspaces_since(2).size());

        // 예외가 없으면 판정의 작업 영역과 키·종류가 같다(같은 표지·같은 종류 함수).
        wsc::classify_options judge {};
        judge.mode = wsc::open_mode::folder_of_workspaces;
        const wsc::classification plain { wsc::classify(result, judge, {}) };
        WSC_CHECK(wsc::kinds_of(result, plain) == expected);

        // 예외 폴더 안의 작업 영역은 판정이 내려가지 않아 빠진다. 스캐너는 예외를 모르므로 찾는 중 목록에는 남는다 —
        // 잠정 목록 = 판정의 작업 영역 ∪ 예외 폴더 아래의 것이다.
        wsc::user_exclusion keep {};
        keep.id = u8"EX-1";
        keep.kind = wsc::user_match_kind::folder_name;
        keep.pattern = u8"kept";
        judge.user_rules.exclusions.push_back(keep);
        const wsc::classification ruled { wsc::classify(result, judge, {}) };
        std::map<std::u8string, wsc::workspace_kind> judged { wsc::kinds_of(result, ruled) };
        WSC_CHECK(judged.contains(u8"kept\\zeta") == false);
        judged.emplace(u8"kept\\zeta", wsc::workspace_kind::cmake);
        WSC_CHECK(judged == expected);
    }
}

WSC_TEST("scanner: 개발 프로젝트 표지를 찾아 분류하되 의존성과 빌드 결과의 매니페스트는 세지 않는다")
{
    const wsc::find_scratch folder { L"wsc-scan-manifests" };
    struct marker
    {
        const char8_t* directory;
        const char8_t* file;
        wsc::workspace_kind kind;
    };
    constexpr marker cases[] {
        { u8"web", u8"PACKAGE.JSON", wsc::workspace_kind::project }
        , { u8"python", u8"pyproject.toml", wsc::workspace_kind::project }
        , { u8"rust", u8"Cargo.toml", wsc::workspace_kind::project }
        , { u8"maven", u8"pom.xml", wsc::workspace_kind::project }
        , { u8"gradle", u8"build.gradle", wsc::workspace_kind::project }
        , { u8"kotlin", u8"build.gradle.kts", wsc::workspace_kind::project }
        , { u8"go", u8"go.mod", wsc::workspace_kind::project }
        , { u8"dotnet\\cs", u8"Web.CSPROJ", wsc::workspace_kind::visual_studio }
        , { u8"dotnet\\fs", u8"App.fsproj", wsc::workspace_kind::visual_studio }
        , { u8"dotnet\\vb", u8"App.vbproj", wsc::workspace_kind::visual_studio }
        , { u8"build\\repo", u8".git", wsc::workspace_kind::repository }
        , { u8"target\\native", u8"CMakeLists.txt", wsc::workspace_kind::cmake }
        , { u8"dist\\ide", u8"App.slnx", wsc::workspace_kind::visual_studio }
    };
    std::map<std::u8string, wsc::workspace_kind> expected {};
    for (const marker& item : cases)
    {
        const std::filesystem::path directory { item.directory };
        folder.put(directory / item.file, "{}");
        WSC_CHECK(wsc::folder_has_workspace_marker((folder.path() / directory).native()));
        expected.emplace(item.directory, item.kind);
    }
    folder.put(L"web\\.git\\HEAD", "ref: refs/heads/main");
    folder.put(L"web\\nested\\Cargo.toml", "[package]");
    folder.put(L"dotnet\\cs\\package.json", "{}");
    folder.put(L"loose\\node_modules\\pkg\\package.json", "{}");
    folder.put(L"loose\\.venv\\Lib\\site-packages\\lib\\pyproject.toml", "[project]");
    folder.put(L"loose\\target\\vendor\\Cargo.toml", "[package]");
    folder.put(L"dist\\package.json", "{}");
    folder.put(L"build\\child\\pom.xml", "<project />");
    folder.put(L"out\\app\\App.csproj", "<Project />");
    folder.put(L"plain\\package.json\\child.txt", "folder");
    folder.put(L"plain\\App.csproj.user", "settings");
    folder.put(L"plain\\App.vcxproj", "<Project />");
    folder.put(L"plain\\old.gradle", "backup");
    WSC_CHECK(wsc::folder_has_workspace_marker((folder.path() / L"plain").native()) == false);

    for (const unsigned threads : { 1U, 8U })
    {
        wsc::scan_progress progress {};
        std::stop_source source {};
        wsc::scan_options options { folder.path().native(), threads };
        options.find_workspaces = true;
        const wsc::scan_result result { wsc::scan_workspace(options, progress, source.get_token()) };
        WSC_CHECK(wsc::kinds_of(progress.workspaces_since(0)) == expected);
        wsc::classify_options judge {};
        judge.mode = wsc::open_mode::folder_of_workspaces;
        WSC_CHECK(wsc::kinds_of(result, wsc::classify(result, judge, {})) == expected);
        WSC_CHECK(wsc::node_at(result, u8"loose\\node_modules\\pkg\\package.json").logical_bytes == 2);
    }
}

WSC_TEST("scanner: 연 폴더 자신이 작업 영역이면 찾는 중 목록을 쌓지 않고 표시만 하며, 끄면 아무것도 쌓지 않는다")
{
    const wsc::find_scratch folder { L"wsc-scan-find-root" };
    folder.put(L"CMakeLists.txt", "project(root)");
    folder.put(L"child\\.git\\HEAD", "ref: refs/heads/main");
    folder.put(L"lib\\CMakeLists.txt", "add_library(lib)");
    {
        wsc::scan_progress progress {};
        std::stop_source source {};
        wsc::scan_options options { folder.path().native(), 4 };
        options.find_workspaces = true;
        const wsc::scan_result result { wsc::scan_workspace(options, progress, source.get_token()) };
        WSC_CHECK(progress.snapshot().root_workspace);
        WSC_CHECK(progress.workspaces_since(0).empty());
        // 판정도 작업 영역 하나로 연다(effective_open_mode). 둘이 같은 표지를 본다.
        WSC_CHECK(wsc::effective_open_mode(result, wsc::open_mode::folder_of_workspaces) == wsc::open_mode::workspace);
    }
    {
        const wsc::find_scratch other { L"wsc-scan-find-off" };
        wsc::make_find_tree(other);
        wsc::scan_progress progress {};
        std::stop_source source {};
        const wsc::scan_result result { wsc::scan_workspace({ other.path().native(), 4 }, progress, source.get_token()) };
        WSC_CHECK(result.nodes.size() > 10);
        WSC_CHECK(progress.workspaces_since(0).empty());
        WSC_CHECK(progress.snapshot().root_workspace == false);

        // 찾기를 켠 스캔의 결과(노드·크기·표지)는 끈 것과 같다. 찾기는 진행률 쪽에만 쌓고 판정의 입력을 바꾸지 않는다.
        wsc::scan_progress found_progress {};
        wsc::scan_options options { other.path().native(), 4 };
        options.find_workspaces = true;
        const wsc::scan_result found { wsc::scan_workspace(options, found_progress, source.get_token()) };
        WSC_CHECK(found_progress.workspaces_since(0).empty() == false);
        WSC_CHECK_EQ(result.nodes.size(), found.nodes.size());
        WSC_CHECK_EQ(result.error_count, found.error_count);
        for (wsc::node_index index { 0 }; index < result.nodes.size(); ++index)
        {
            const wsc::scan_node& left { result.nodes[index] };
            const wsc::node_index same { wsc::find_node_by_relative_path(found, wsc::node_relative_path(result, index)) };
            WSC_CHECK(same != wsc::no_node);
            if (same == wsc::no_node)
                continue;

            const wsc::scan_node& right { found.nodes[same] };
            WSC_CHECK_EQ(left.flags, right.flags);
            WSC_CHECK_EQ(left.allocated_bytes, right.allocated_bytes);
            WSC_CHECK_EQ(left.logical_bytes, right.logical_bytes);
            WSC_CHECK_EQ(left.file_count, right.file_count);
            WSC_CHECK_EQ(left.directory_count, right.directory_count);
            WSC_CHECK_EQ(left.child_count, right.child_count);
        }
    }
}

// 실측 스모크다. 결과를 출력만 하고 판정하지 않는다. 대상은 읽기만 한다.
WSC_TEST("scanner: 실측 스모크(WSC_SCAN_SMOKE_PATH)")
{
    std::wstring path(32768, L'\0');
    const DWORD length { GetEnvironmentVariableW(L"WSC_SCAN_SMOKE_PATH", path.data(), static_cast<DWORD>(path.size())) };
    if (length == 0 || length >= path.size())
    {
        std::fprintf(stdout, "  (WSC_SCAN_SMOKE_PATH 없음 — 건너뜀)\n");
        return;
    }
    path.resize(length);

    wsc::scan_progress progress {};
    std::stop_source source {};
    const auto started { std::chrono::steady_clock::now() };
    const wsc::scan_result result { wsc::scan_workspace({ path, 0 }, progress, source.get_token()) };
    const auto elapsed { std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started) };
    WSC_CHECK(!result.cancelled);

    const wsc::scan_node& root { result.root() };
    std::uint64_t allocated { root.allocated_bytes };
    std::uint64_t logical { root.logical_bytes };
    std::uint64_t files { root.file_count };
    std::uint64_t directories { root.directory_count };
    const wsc::node_index git { wsc::find_node_by_relative_path(result, u8".git") };
    std::uint64_t git_allocated { 0 };
    if (git != wsc::no_node)
    {
        const wsc::scan_node& git_node { result.nodes[git] };
        git_allocated = git_node.allocated_bytes;
        allocated -= git_node.allocated_bytes;
        logical -= git_node.logical_bytes;
        files -= git_node.file_count + (git_node.is_directory() ? 0 : 1);
        directories -= git_node.directory_count + (git_node.is_directory() ? 1 : 0);
    }

    constexpr double gib { 1024.0 * 1024.0 * 1024.0 };
    std::fprintf(stdout, "  경로 %ls, 클러스터 %llu, 노드 %zu, 오류 %u, %lld ms\n"
        , result.root_path.c_str(), static_cast<unsigned long long>(result.cluster_size), result.nodes.size()
        , result.error_count, static_cast<long long>(elapsed.count())
    );
    std::fprintf(stdout, "  전체: 할당 %.3f GiB, 논리 %.3f GiB, 파일 %u, 폴더 %u\n"
        , static_cast<double>(root.allocated_bytes) / gib, static_cast<double>(root.logical_bytes) / gib
        , root.file_count, root.directory_count
    );
    std::fprintf(stdout, "  .git 제외: 할당 %.3f GiB (%llu), 논리 %.3f GiB, 파일 %llu, 폴더 %llu (.git 할당 %.3f GiB)\n"
        , static_cast<double>(allocated) / gib, static_cast<unsigned long long>(allocated)
        , static_cast<double>(logical) / gib
        , static_cast<unsigned long long>(files), static_cast<unsigned long long>(directories)
        , static_cast<double>(git_allocated) / gib
    );

    std::uint32_t reparse_count { 0 };
    std::uint32_t cloud_count { 0 };
    std::uint32_t denied_count { 0 };
    for (const wsc::scan_node& node : result.nodes)
    {
        reparse_count += node.has(wsc::node_flag::reparse_point) ? 1 : 0;
        cloud_count += node.has(wsc::node_flag::cloud_placeholder) ? 1 : 0;
        denied_count += node.has(wsc::node_flag::access_denied) ? 1 : 0;
    }
    std::fprintf(stdout, "  재분석 지점 %u, 클라우드 %u, 접근 거부 %u\n", reparse_count, cloud_count, denied_count);

    // 큰 자식 몇 개를 보여 확인을 돕는다.
    for (std::uint32_t position { 0 }; position < root.child_count && position < 6; ++position)
    {
        const wsc::node_index child { result.child(root, position) };
        const std::wstring child_path { wsc::node_absolute_path(result, child) };
        std::fprintf(stdout, "    %8.3f GiB  %ls\n", static_cast<double>(result.nodes[child].allocated_bytes) / gib, child_path.c_str());
    }

    // 폴더 열기의 찾는 중 목록(find_workspaces)을 끄고 켠 스캔 시간을 번갈아 잰다. 캐시는 위의 스캔이 데웠다.
    for (const bool find : { false, true, false, true, false, true })
    {
        wsc::scan_progress timed {};
        wsc::scan_options options { path, 0 };
        options.find_workspaces = find;
        const auto start { std::chrono::steady_clock::now() };
        const wsc::scan_result again { wsc::scan_workspace(options, timed, source.get_token()) };
        const auto spent { std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start) };
        std::fprintf(stdout, "  찾는 중 목록 %s: 노드 %zu, %lld ms, 찾은 작업 영역 %zu\n"
            , find ? "켬" : "끔", again.nodes.size(), static_cast<long long>(spent.count()), timed.workspaces_since(0).size()
        );
    }
}
