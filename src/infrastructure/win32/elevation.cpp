#include "infrastructure/win32/elevation.h"

#include <windows.h>
#include <shellapi.h>

#include <cstddef>
#include <limits>

namespace wsc {
    namespace {
        [[nodiscard]] DWORD last_error()
        {
            const DWORD code { GetLastError() };
            return code == ERROR_SUCCESS ? ERROR_GEN_FAILURE : code;
        }

        [[nodiscard]] DWORD read_elevation(TOKEN_ELEVATION& elevation)
        {
            DWORD written {};
            if (GetTokenInformation(GetCurrentProcessToken(), TokenElevation, &elevation, sizeof(elevation), &written) == FALSE)
                return last_error();
            return ERROR_SUCCESS;
        }
    }

    bool process_is_elevated()
    {
        TOKEN_ELEVATION elevation {};
        return read_elevation(elevation) == ERROR_SUCCESS && elevation.TokenIsElevated != 0;
    }

    std::wstring elevation_parameters(const std::vector<std::u8string>& arguments)
    {
        std::u8string line {};
        for (const auto& argument : arguments)
        {
            if (line.empty() == false)
                line.push_back(u8' ');
            line.push_back(u8'"');
            std::size_t slashes { 0 };
            for (const char8_t ch : argument)
            {
                if (ch == u8'\\')
                {
                    ++slashes;
                    continue;
                }
                // CommandLineToArgvW는 따옴표 앞에서만 역슬래시 두 개를 하나로 읽는다.
                line.append(ch == u8'"' ? slashes * 2 + 1 : slashes, u8'\\');
                line.push_back(ch);
                slashes = 0;
            }
            line.append(slashes * 2, u8'\\');
            line.push_back(u8'"');
        }

        if (line.empty() || line.find(u8'\0') != std::u8string::npos || line.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
            return {};
        const int bytes { static_cast<int>(line.size()) };
        std::wstring wide(line.size(), L'\0');
        const int length { MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, reinterpret_cast<const char*>(line.data()), bytes, wide.data(), bytes) };
        wide.resize(static_cast<std::size_t>(length));
        return wide;
    }

    std::uint32_t launch_elevated(void* owner, const std::wstring& parameters)
    {
        TOKEN_ELEVATION elevation {};
        if (const DWORD error { read_elevation(elevation) }; error != ERROR_SUCCESS)
            return error;
        if (elevation.TokenIsElevated != 0)
            return ERROR_ALREADY_INITIALIZED;
        if (parameters.find(L'\0') != std::wstring::npos)
            return ERROR_INVALID_PARAMETER;

        // 작업 영역이나 PATH에서 동명 실행 파일을 찾지 않도록 자신의 전체 경로와 그 폴더만 쓴다.
        std::wstring executable(MAX_PATH, L'\0');
        for (;;)
        {
            const DWORD written { GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size())) };
            if (written == 0)
                return last_error();
            if (written < executable.size())
            {
                executable.resize(written);
                break;
            }
            executable.resize(executable.size() * 2);
        }
        const std::size_t separator { executable.find_last_of(L"\\/") };
        if (separator == std::wstring::npos)
            return ERROR_BAD_PATHNAME;
        const std::wstring directory { executable.substr(0, separator + 1) };

        // luil과 같은 작업 영역 좌표다. 최대화 중에도 복원할 때의 위치와 크기를 넘긴다.
        const HWND window { static_cast<HWND>(owner) };
        std::wstring arguments { parameters };
        WINDOWPLACEMENT placement {};
        placement.length = sizeof(placement);
        if (GetWindowPlacement(window, &placement) != FALSE)
        {
            const RECT& box { placement.rcNormalPosition };
            if (arguments.empty() == false)
                arguments.push_back(L' ');
            arguments += L"--restore-window=" + std::to_wstring(box.left) + L"," + std::to_wstring(box.top)
                + L":" + std::to_wstring(box.right - box.left) + L"," + std::to_wstring(box.bottom - box.top)
                + (IsZoomed(window) != FALSE ? L":1" : L":0")
            ;
        }

        SHELLEXECUTEINFOW request {};
        request.cbSize = sizeof(request);
        // 성공하면 지금 창이 닫히므로 셸이 실행을 마칠 때까지 기다린다. 오류는 앱에서 알리고 UAC 확인은 Windows에 맡긴다.
        request.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI | SEE_MASK_NOCLOSEPROCESS;
        request.hwnd = window;
        request.lpVerb = L"runas";
        request.lpFile = executable.c_str();
        request.lpParameters = arguments.c_str();
        request.lpDirectory = directory.c_str();
        request.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&request) == FALSE)
            return last_error();
        if (request.hProcess == nullptr)
            return ERROR_PROCESS_ABORTED;
        CloseHandle(request.hProcess);
        return ERROR_SUCCESS;
    }
}
