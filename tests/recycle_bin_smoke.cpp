// 실제 휴지통을 쓰는 단독 실행 스모크다. 단위 테스트 묶음에 넣지 않고 손으로 한 번씩 돌린다.
//
//   set WSC_SMOKE_DIR=<임시 폴더 아래의 빈 작업 폴더>     (필수, %TEMP% 아래만 허용)
//   set WSC_FIXTURE_SCRIPT=<tests\fixtures\make_fixture.ps1>  (선택, 없으면 이 파일 옆에서 찾는다)
//   set WSC_SMOKE_DRY=1                                       (선택, 휴지통으로 보내는 단계를 건너뛴다)
//
// fixture는 매번 새 폴더(fixture-<숫자>)에 만들고, 지우는 대상은 그 안의 build\vs2026과 x64\Debug뿐이다.
// 파괴적이지 않은 경우(재검증 실패, 취소)를 먼저 돌려 재검증이 틀렸을 때 실제로 지워지는 일이 없게 한다.

#include "test_support.h"

#include "infrastructure/win32/recycle_bin.h"
#include "infrastructure/win32/workspace_scanner.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        struct smoke_state
        {
            bool ready { false };
            bool dry { false };
            std::wstring base {};
            std::wstring root {};
            std::wstring outside {};
            scan_result scan {};
        };

        [[nodiscard]] std::wstring read_environment(const wchar_t* name)
        {
            wchar_t* value { nullptr };
            std::size_t length { 0 };
            std::wstring output {};
            if (_wdupenv_s(&value, &length, name) == 0
                && value != nullptr)
                output = value;
            std::free(value);
            return output;
        }

        [[nodiscard]] std::wstring full_path(const std::wstring& path)
        {
            std::wstring buffer(32768, L'\0');
            const DWORD length { GetFullPathNameW(path.c_str(), static_cast<DWORD>(buffer.size()), buffer.data(), nullptr) };
            if (length == 0
                || length >= buffer.size())
                return {};
            buffer.resize(length);
            while (buffer.size() > 3
                && buffer.back() == L'\\')
                buffer.pop_back();
            return buffer;
        }

        [[nodiscard]] bool starts_with_ignore_case(const std::wstring& text, const std::wstring& prefix)
        {
            if (prefix.empty()
                || text.size() < prefix.size())
                return false;
            return CompareStringOrdinal(text.data(), static_cast<int>(prefix.size()), prefix.data(), static_cast<int>(prefix.size()), TRUE) == CSTR_EQUAL;
        }

        [[nodiscard]] bool exists(const std::wstring& path)
        {
            return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
        }

        [[nodiscard]] std::wstring fixture_script()
        {
            std::wstring script { read_environment(L"WSC_FIXTURE_SCRIPT") };
            if (!script.empty())
                return script;

            // MSVC의 __FILE__은 컴파일러에 준 경로라 CMake·단독 컴파일 모두 절대 경로다.
            const std::string source { __FILE__ };
            const std::wstring wide_source { source.begin(), source.end() };
            const std::size_t slash { wide_source.find_last_of(L"\\/") };
            return wide_source.substr(0, slash + 1) + L"fixtures\\make_fixture.ps1";
        }

        [[nodiscard]] bool run_fixture_script(const std::wstring& script, const std::wstring& root)
        {
            for (const wchar_t* shell : { L"pwsh.exe", L"powershell.exe" })
            {
                std::wstring command {
                    std::wstring { shell }
                    + L" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" + script + L"\" -root \"" + root + L"\""
                };
                STARTUPINFOW startup {};
                startup.cb = sizeof(startup);
                PROCESS_INFORMATION process {};
                if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process))
                    continue;

                const DWORD waited { WaitForSingleObject(process.hProcess, 120000) };
                DWORD exit_code { 1 };
                GetExitCodeProcess(process.hProcess, &exit_code);
                CloseHandle(process.hThread);
                CloseHandle(process.hProcess);
                return waited == WAIT_OBJECT_0
                    && exit_code == 0;
            }
            return false;
        }

        [[nodiscard]] smoke_state prepare()
        {
            smoke_state state {};
            state.dry = read_environment(L"WSC_SMOKE_DRY") == L"1";

            const std::wstring base { full_path(read_environment(L"WSC_SMOKE_DIR")) };
            std::wstring temp(MAX_PATH + 1, L'\0');
            temp.resize(GetTempPathW(static_cast<DWORD>(temp.size()), temp.data()));
            const std::wstring temp_root { full_path(temp) };
            if (base.empty()
                || !starts_with_ignore_case(base, temp_root + L"\\"))
            {
                std::fprintf(stderr, "  WSC_SMOKE_DIR must be set to a directory under %%TEMP%%.\n");
                return state;
            }
            CreateDirectoryW(base.c_str(), nullptr);

            const std::wstring stamp { std::to_wstring(GetTickCount64()) };
            state.base = base;
            state.root = base + L"\\fixture-" + stamp;
            state.outside = base + L"\\outside-" + stamp;
            if (!run_fixture_script(fixture_script(), state.root)
                || !exists(state.root + L"\\build\\vs2026\\CMakeCache.txt"))
            {
                std::fprintf(stderr, "  make_fixture.ps1 failed.\n");
                return state;
            }

            // 작업 영역 밖 대상이다. 재검증이 틀려도 지워지는 것은 이 빈 형제 폴더뿐이다.
            if (!CreateDirectoryW(state.outside.c_str(), nullptr))
                return state;
            scan_progress progress {};
            state.scan = scan_workspace({ .root_path = state.root }, progress, {});
            if (!state.scan.root_identity || state.scan.error_count != 0)
                return state;
            state.ready = true;
            return state;
        }

        [[nodiscard]] smoke_state& state()
        {
            static smoke_state value { prepare() };
            return value;
        }

        [[nodiscard]] delete_item make_item(const std::wstring& path, const std::wstring& marker = {})
        {
            const scan_result& scan { state().scan };
            const auto node_of = [&](const std::wstring& absolute)
            {
                const std::filesystem::path relative { std::filesystem::path { absolute }.lexically_relative(scan.root_path) };
                return find_node_by_relative_path(scan, relative.u8string());
            };
            delete_item item {};
            item.path = path;
            item.node = node_of(path);
            if (!marker.empty())
                item.marker_node = node_of(marker);
            item.rule_id = u8"SMOKE";
            item.expected_marker = marker;
            return item;
        }

        void print_reports(const std::vector<delete_report_item>& reports)
        {
            for (const delete_report_item& report : reports)
            {
                const std::u8string_view name { delete_outcome_name(report.outcome) };
                std::fprintf(stdout, "    %ls -> %.*s 0x%08lX %lu %.*s\n"
                    , report.item.path.c_str()
                    , static_cast<int>(name.size()), reinterpret_cast<const char*>(name.data())
                    , static_cast<unsigned long>(report.hresult)
                    , static_cast<unsigned long>(report.win32_error)
                    , static_cast<int>(report.message.size()), reinterpret_cast<const char*>(report.message.data())
                );
            }
        }
    }
}

WSC_TEST("recycle smoke: fixture를 만든다")
{
    const wsc::smoke_state& state { wsc::state() };
    WSC_CHECK(state.ready);
    if (state.ready)
        std::fprintf(stdout, "    fixture: %ls\n", state.root.c_str());
}

WSC_TEST("recycle smoke: 재검증 실패는 건너뛰고 아무것도 지우지 않는다")
{
    const wsc::smoke_state& state { wsc::state() };
    if (!state.ready)
        return;

    const std::wstring& root { state.root };
    const std::vector<wsc::delete_item> items {
        wsc::make_item(root + L"\\x64\\Debug", root + L"\\x64\\Debug\\missing.marker")
        , wsc::make_item(state.outside)
        , wsc::make_item(root + L"\\build\\link")
        // 정션을 거쳐 가는 경로다. 실제 경로(src\main.cpp)가 계획한 상대 경로와 달라 막혀야 한다.
        , wsc::make_item(root + L"\\build\\link\\main.cpp")
        , wsc::make_item(root + L"\\third_party\\sub")
        , wsc::make_item(root + L"\\.git")
        , wsc::make_item(root + L"\\no_such_folder")
        , wsc::make_item(root + L"\\build\\..\\src")
        , wsc::make_item(root)
    };

    // 재검증 자체가 퇴행하더라도 실패를 기대한 항목은 절대 셸로 보내지 않는다.
    std::vector<wsc::delete_report_item> reports {};
    for (const wsc::delete_item& item : items)
    {
        wsc::delete_report_item report {};
        report.item = item;
        WSC_CHECK(!wsc::revalidate_delete_item(report, state.scan, {}));
        reports.push_back(std::move(report));
    }
    wsc::print_reports(reports);

    WSC_CHECK_EQ(items.size(), reports.size());
    for (const wsc::delete_report_item& report : reports)
        WSC_CHECK(report.outcome == wsc::delete_outcome::skipped_revalidation);

    WSC_CHECK(wsc::exists(root + L"\\x64\\Debug\\main.obj"));
    WSC_CHECK(wsc::exists(state.outside));
    WSC_CHECK(wsc::exists(root + L"\\build\\link"));
    WSC_CHECK(wsc::exists(root + L"\\src\\main.cpp"));
    WSC_CHECK(wsc::exists(root + L"\\third_party\\sub\\.git"));
    WSC_CHECK(wsc::exists(root + L"\\.git\\HEAD"));
}

WSC_TEST("recycle smoke: stop 요청이면 남은 항목은 cancelled다")
{
    const wsc::smoke_state& state { wsc::state() };
    if (!state.ready)
        return;

    std::stop_source source {};
    source.request_stop();
    const std::vector<wsc::delete_item> items { wsc::make_item(state.root + L"\\build\\vs2026") };
    wsc::delete_progress progress {};
    const std::vector<wsc::delete_report_item> reports { wsc::recycle_items(items, state.scan, progress, source.get_token()) };

    WSC_CHECK_EQ(std::size_t { 1 }, reports.size());
    if (!reports.empty())
        WSC_CHECK(reports[0].outcome == wsc::delete_outcome::cancelled);
    WSC_CHECK_EQ(std::uint32_t { 0 }, progress.completed());
    WSC_CHECK(wsc::exists(state.root + L"\\build\\vs2026\\CMakeCache.txt"));
}

WSC_TEST("recycle smoke: build\\vs2026과 x64\\Debug를 휴지통으로 보낸다")
{
    const wsc::smoke_state& state { wsc::state() };
    if (!state.ready)
        return;
    if (state.dry)
    {
        std::fprintf(stdout, "    WSC_SMOKE_DRY=1: skipped\n");
        return;
    }

    const std::wstring& root { state.root };
    const std::vector<wsc::delete_item> items {
        wsc::make_item(root + L"\\build\\vs2026", root + L"\\build\\vs2026\\CMakeCache.txt")
        , wsc::make_item(root + L"\\x64\\Debug")
    };

    wsc::delete_progress progress {};
    const std::vector<wsc::delete_report_item> reports { wsc::recycle_items(items, state.scan, progress, std::stop_token {}) };
    wsc::print_reports(reports);

    WSC_CHECK_EQ(std::size_t { 2 }, reports.size());
    for (const wsc::delete_report_item& report : reports)
    {
        WSC_CHECK(report.outcome == wsc::delete_outcome::recycled
            || report.outcome == wsc::delete_outcome::permanent_fallback);
        WSC_CHECK(!wsc::exists(report.item.path));
    }
    WSC_CHECK_EQ(std::uint32_t { 2 }, progress.completed());

    // 지운 것 옆의 소스·정션·경계는 그대로여야 한다.
    WSC_CHECK(wsc::exists(root + L"\\CMakeLists.txt"));
    WSC_CHECK(wsc::exists(root + L"\\src\\main.cpp"));
    WSC_CHECK(wsc::exists(root + L"\\build\\link"));
    WSC_CHECK(wsc::exists(root + L"\\.vs"));
    WSC_CHECK(wsc::exists(root + L"\\third_party\\sub\\build\\CMakeCache.txt"));
}
