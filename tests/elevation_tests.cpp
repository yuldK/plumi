#include "test_support.h"

#include "infrastructure/win32/elevation.h"

#include <windows.h>
#include <shellapi.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace wsc {
    WSC_TEST("elevation: restart arguments round-trip through Plumi's Windows command line parser")
    {
        const std::vector<std::u8string> arguments {
            u8R"(C:\작업 영역\)"
            , u8"--folder"
            , u8R"(--settings=C:\내 설정\Plumi.json)"
            , u8R"(\\server\공유 폴더\\)"
            , u8R"(a\"b\\"c)"
            , u8R"(" --folder ")"
            , u8"탭\t🪶"
            , u8""
            , u8R"(C:\)"
        };
        const std::wstring command { L"\"C:\\Program Files\\Plumi.exe\" " + elevation_parameters(arguments) };
        int count {};
        wchar_t** const parsed { CommandLineToArgvW(command.c_str(), &count) };
        WSC_CHECK(parsed != nullptr);
        if (parsed == nullptr)
            return;
        WSC_CHECK(static_cast<std::size_t>(count) == arguments.size() + 1);
        if (static_cast<std::size_t>(count) == arguments.size() + 1)
        {
            for (std::size_t index { 0 }; index < arguments.size(); ++index)
                WSC_CHECK(std::filesystem::path { parsed[index + 1] }.u8string() == arguments[index]);
        }
        LocalFree(parsed);
    }

    WSC_TEST("elevation: invalid or truncated arguments never yield a partial command")
    {
        WSC_CHECK(elevation_parameters({}).empty());
        WSC_CHECK(elevation_parameters({ u8"" }) == L"\"\"");
        WSC_CHECK(elevation_parameters({ u8"--folder", std::u8string(u8"a\0b", 3) }).empty());
        WSC_CHECK(elevation_parameters({ u8"--folder", std::u8string(1, static_cast<char8_t>(0xff)) }).empty());
    }
}
