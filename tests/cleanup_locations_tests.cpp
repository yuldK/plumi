#include "test_support.h"

#include "infrastructure/win32/cleanup_locations.h"

#include <windows.h>
#include <winioctl.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace wsc {
    namespace {
        class location_scratch
        {
        public:
            location_scratch()
            {
                static unsigned counter {};
                const std::wstring name { L"plumi-locations-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++counter) };
                root_ = std::filesystem::canonical(std::filesystem::temp_directory_path()) / name;
                // 같은 이름의 폴더가 이미 있다면 사용하거나 지우지 않는다.
                created_ = std::filesystem::create_directory(root_);
                WSC_CHECK(created_);
            }

            location_scratch(const location_scratch&) = delete;
            location_scratch& operator=(const location_scratch&) = delete;

            ~location_scratch()
            {
                if (created_)
                {
                    std::error_code error {};
                    std::filesystem::remove_all(root_, error);
                }
            }

            [[nodiscard]] bool created() const noexcept
            {
                return created_;
            }

            [[nodiscard]] cleanup_location_roots roots() const
            {
                return { (root_ / L"Local").native(), (root_ / L"Windows").native() };
            }

        private:
            std::filesystem::path root_ {};
            bool created_ { false };
        };

        // 개발자 모드와 셸 명령 없이 테스트 폴더 안의 빈 폴더 하나만 정션으로 바꾼다.
        [[nodiscard]] bool make_junction(const std::wstring& path, const std::wstring& target)
        {
            struct junction
            {
                DWORD tag { IO_REPARSE_TAG_MOUNT_POINT };
                WORD bytes {};
                WORD reserved {};
                WORD substitute_offset {};
                WORD substitute_size {};
                WORD print_offset {};
                WORD print_size {};
                std::array<wchar_t, 1024> names {};
            };
            junction data {};
            const std::wstring substitute { LR"(\??\)" + target };
            if (substitute.size() + 2 > data.names.size())
                return false;
            std::ranges::copy(substitute, data.names.begin());
            data.substitute_size = static_cast<WORD>(substitute.size() * sizeof(wchar_t));
            data.print_offset = static_cast<WORD>(data.substitute_size + sizeof(wchar_t));
            data.bytes = static_cast<WORD>(4 * sizeof(WORD) + data.print_offset + sizeof(wchar_t));

            const HANDLE handle {
                CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr)
            };

            if (handle == INVALID_HANDLE_VALUE)
                return false;
            DWORD written {};
            const DWORD bytes { static_cast<DWORD>(sizeof(DWORD) + 2 * sizeof(WORD) + data.bytes) };
            const bool success { DeviceIoControl(handle, FSCTL_SET_REPARSE_POINT, &data, bytes, nullptr, 0, &written, nullptr) != FALSE };
            CloseHandle(handle);
            return success;
        }
    }

    WSC_TEST("cleanup locations: 임시 폴더와 지원하는 브라우저 프로필의 실제 캐시 폴더만 찾는다")
    {
        const location_scratch scratch {};
        if (!scratch.created())
            return;
        const cleanup_location_roots roots { scratch.roots() };
        const std::wstring& local { roots.local_app_data };
        const std::wstring chrome { local + LR"(\Google\Chrome\User Data\)" };
        const std::vector<cleanup_location> expected {
            { cleanup_location_kind::user_temp, local + L"\\Temp", {} }
            , { cleanup_location_kind::windows_temp, roots.windows + L"\\Temp", {} }
            , { cleanup_location_kind::chrome, chrome + LR"(Default\Cache\Cache_Data)", u8"Default" }
            , { cleanup_location_kind::chrome, chrome + LR"(Profile 12\Cache\Cache_Data)", u8"Profile 12" }
            , { cleanup_location_kind::edge, local + LR"(\Microsoft\Edge\User Data\Profile 1\Cache\Cache_Data)", u8"Profile 1" }
            , { cleanup_location_kind::brave, local + LR"(\BraveSoftware\Brave-Browser\User Data\Default\Cache\Cache_Data)", u8"Default" }
            , { cleanup_location_kind::firefox, local + LR"(\Mozilla\Firefox\Profiles\abc.개인용\cache2\entries)", u8"abc.개인용" }
        };
        WSC_CHECK(discover_cleanup_locations_in(roots).empty());
        for (const cleanup_location& location : expected)
            std::filesystem::create_directories(location.path);
        for (const auto* const other : { L"Guest Profile", L"System Profile", L"Profile 01", L"Profile X", L"Profile 1 copy", L"Default.old" })
            std::filesystem::create_directories(chrome + other + LR"(\Cache\Cache_Data)");
        std::filesystem::create_directories(chrome + LR"(Profile 2\Cache\Cache_Data.old)");
        std::filesystem::create_directories(chrome + LR"(Profile 3\Code Cache\Cache_Data)");
        std::filesystem::create_directories(local + LR"(\Mozilla\Firefox\Profiles\other\cache2\doomed)");
        std::filesystem::create_directories(local + LR"(\Mozilla\Firefox\Profiles\group\child\cache2\entries)");
        std::ofstream { std::filesystem::path { chrome + LR"(Profile 2\Cache\Cache_Data)" } } << "file";

        const std::vector<cleanup_location> found { discover_cleanup_locations_in(roots) };
        WSC_CHECK(found == expected);
        for (const cleanup_location& location : found)
            WSC_CHECK(is_current_cleanup_location_in(location, roots));
    }

    WSC_TEST("cleanup locations: 경로·종류·프로필을 엄격히 대조하고 선택 후 사라진 폴더는 거절한다")
    {
        const location_scratch scratch {};
        if (!scratch.created())
            return;
        const cleanup_location_roots roots { scratch.roots() };
        const std::wstring profile { roots.local_app_data + LR"(\Google\Chrome\User Data\Default)" };
        const std::wstring cache { profile + L"\\Cache" };
        const cleanup_location good { cleanup_location_kind::chrome, cache + L"\\Cache_Data", u8"Default" };
        std::filesystem::create_directories(good.path);
        std::filesystem::create_directories(good.path + L".backup");
        std::filesystem::create_directories(profile + L"\\Network");
        WSC_CHECK(is_current_cleanup_location_in(good, roots));

        const std::wstring other { good.path + L'\0' + L"suffix" };
        const std::wstring paths[] {
            roots.local_app_data, profile, cache, profile + L"\\Network", good.path + L".backup", good.path + L"\\", good.path + L"."
            , good.path + L" ", good.path + L":data", cache + LR"(\..\Cache\Cache_Data)", good.path + L"\\file", LR"(\\?\)" + good.path, other
        };

        for (const std::wstring& path : paths)
            WSC_CHECK(!is_current_cleanup_location_in({ good.kind, path, good.profile }, roots));
        WSC_CHECK(!is_current_cleanup_location_in({ cleanup_location_kind::edge, good.path, good.profile }, roots));
        WSC_CHECK(!is_current_cleanup_location_in({ good.kind, good.path, u8"Profile 1" }, roots));
        WSC_CHECK(std::filesystem::remove(good.path));
        WSC_CHECK(!is_current_cleanup_location_in(good, roots));
    }

    WSC_TEST("cleanup locations: 중복 기준과 잘못된 루트를 배제하고 임시 폴더를 재검증한다")
    {
        const location_scratch scratch {};
        if (!scratch.created())
            return;
        cleanup_location_roots roots { scratch.roots() };
        roots.windows = roots.local_app_data;
        const cleanup_location user { cleanup_location_kind::user_temp, roots.local_app_data + L"\\Temp", {} };
        std::filesystem::create_directories(user.path);
        const std::vector<cleanup_location> found { discover_cleanup_locations_in(roots) };
        WSC_CHECK(found.size() == 1 && found.front() == user);
        WSC_CHECK(is_current_cleanup_location_in(user, roots));
        WSC_CHECK(!is_current_cleanup_location_in({ cleanup_location_kind::windows_temp, user.path, {} }, roots));
        WSC_CHECK(!is_current_cleanup_location_in({ user.kind, user.path, u8"Default" }, roots));
        WSC_CHECK(discover_cleanup_locations_in({ L"relative", L"\\\\invalid\\share" }).empty());
        WSC_CHECK(discover_cleanup_locations_in({ roots.local_app_data + L"\\..\\Local", roots.windows + L"." }).empty());
        WSC_CHECK(discover_cleanup_locations_in({}).empty());
    }

    WSC_TEST("cleanup locations: 캐시 상위 폴더나 임시 폴더가 정션으로 바뀌면 탐색과 재검증 모두 거절한다")
    {
        const location_scratch scratch {};
        if (!scratch.created())
            return;
        const cleanup_location_roots roots { scratch.roots() };
        const std::wstring parent { roots.local_app_data + LR"(\Microsoft\Edge\User Data\Default\Cache)" };
        const cleanup_location edge { cleanup_location_kind::edge, parent + L"\\Cache_Data", u8"Default" };
        const cleanup_location temp { cleanup_location_kind::windows_temp, roots.windows + L"\\Temp", {} };
        std::filesystem::create_directories(edge.path);
        std::filesystem::create_directories(temp.path);
        WSC_CHECK(is_current_cleanup_location_in(edge, roots));
        WSC_CHECK(is_current_cleanup_location_in(temp, roots));

        const std::wstring target { roots.local_app_data + L"\\elsewhere" };
        std::filesystem::rename(parent, target);
        std::filesystem::create_directory(parent);
        WSC_CHECK(make_junction(parent, target));
        WSC_CHECK(make_junction(temp.path, target));
        WSC_CHECK(!is_current_cleanup_location_in(edge, roots));
        WSC_CHECK(!is_current_cleanup_location_in(temp, roots));
        WSC_CHECK(discover_cleanup_locations_in(roots).empty());
        WSC_CHECK(RemoveDirectoryW(parent.c_str()) != FALSE);
        WSC_CHECK(RemoveDirectoryW(temp.path.c_str()) != FALSE);
        WSC_CHECK(std::filesystem::is_directory(target + L"\\Cache_Data"));
    }
}
