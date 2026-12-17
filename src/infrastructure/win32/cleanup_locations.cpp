#include "infrastructure/win32/cleanup_locations.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <memory>
#include <string_view>
#include <utility>

namespace wsc {
    namespace {
        struct browser_layout
        {
            cleanup_location_kind kind;
            const wchar_t* profiles;
            const wchar_t* cache;
        };

        constexpr browser_layout browsers[] {
            { cleanup_location_kind::chrome, LR"(\Google\Chrome\User Data)", LR"(\Cache\Cache_Data)" }
            , { cleanup_location_kind::edge, LR"(\Microsoft\Edge\User Data)", LR"(\Cache\Cache_Data)" }
            , { cleanup_location_kind::brave, LR"(\BraveSoftware\Brave-Browser\User Data)", LR"(\Cache\Cache_Data)" }
            , { cleanup_location_kind::firefox, LR"(\Mozilla\Firefox\Profiles)", LR"(\cache2\entries)" }
        };

        [[nodiscard]] cleanup_location_roots system_roots()
        {
            cleanup_location_roots roots {};
            PWSTR local { nullptr };
            const HRESULT result { SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DONT_VERIFY, nullptr, &local) };
            const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner { local, CoTaskMemFree };
            if (SUCCEEDED(result) && owner)
                roots.local_app_data = owner.get();

            // 터미널 서비스가 사용자별로 돌려주는 Windows 경로 대신 시스템 디렉터리의 상위 폴더를 쓴다.
            std::wstring windows(MAX_PATH, L'\0');
            for (;;)
            {
                const UINT length { GetSystemWindowsDirectoryW(windows.data(), static_cast<UINT>(windows.size())) };
                if (length == 0)
                    break;
                if (length < windows.size())
                {
                    windows.resize(length);
                    roots.windows = std::move(windows);
                    break;
                }
                windows.resize(length + 1);
            }
            return roots;
        }

        [[nodiscard]] bool same_path(const std::wstring& left, const std::wstring& right) noexcept
        {
            return left.size() == right.size()
                && CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_EQUAL
            ;
        }

        [[nodiscard]] bool ordinary_folder(const DWORD attributes) noexcept
        {
            constexpr DWORD disallowed {
                FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS
                | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_OFFLINE
            };
            return attributes != INVALID_FILE_ATTRIBUTES && (attributes & (FILE_ATTRIBUTE_DIRECTORY | disallowed)) == FILE_ATTRIBUTE_DIRECTORY;
        }

        // Win32와 셸에서 다른 경로로 해석할 수 있는 이름을 거른다. 끝의 점·공백은 일반 경로에서 사라진다.
        [[nodiscard]] bool valid_name(const std::wstring_view name) noexcept
        {
            return !name.empty()
                && name.back() != L'.' && name.back() != L' '
                && name.find_first_of(L"\\/:*?\"<>|") == std::wstring_view::npos
                && std::ranges::none_of(name, [](const wchar_t value) { return value < L' '; })
            ;
        }

        [[nodiscard]] bool local_folder(const std::wstring& path)
        {
            if (path.size() <= 3 || path[1] != L':' || path[2] != L'\\')
                return false;
            const bool letter { (path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z') };
            if (!letter || GetDriveTypeW(path.substr(0, 3).c_str()) != DRIVE_FIXED)
                return false;

            // 링크 뒤의 경로나 클라우드 폴더의 내용은 조회하지 않도록 위에서부터 한 단계씩 검사한다.
            std::wstring extended { LR"(\\?\)" + path.substr(0, 2) };
            std::size_t start { 3 };
            for (;;)
            {
                const std::size_t end { path.find(L'\\', start) };
                const std::wstring_view name { std::wstring_view { path }.substr(start, end - start) };
                if (!valid_name(name))
                    return false;
                extended.push_back(L'\\');
                extended.append(name);
                if (!ordinary_folder(GetFileAttributesW(extended.c_str())))
                    return false;
                if (end == std::wstring::npos)
                    break;
                start = end + 1;
            }

            // 검사 중 조상이 바뀌거나 짧은 이름으로 다른 곳을 가리키면 같은 핸들의 실제 경로가 달라진다.
            const HANDLE raw {
                CreateFileW(extended.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE
                    , nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_OPEN_NO_RECALL, nullptr)
            };

            if (raw == INVALID_HANDLE_VALUE)
                return false;
            const std::unique_ptr<void, decltype(&CloseHandle)> handle { raw, CloseHandle };
            BY_HANDLE_FILE_INFORMATION info {};
            if (!GetFileInformationByHandle(handle.get(), &info) || !ordinary_folder(info.dwFileAttributes))
                return false;
            std::wstring final_path(extended.size() + 1, L'\0');
            const DWORD size { GetFinalPathNameByHandleW(handle.get(), final_path.data(), static_cast<DWORD>(final_path.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS) };
            if (size != extended.size())
                return false;
            final_path.resize(size);
            return same_path(extended, final_path);
        }

        [[nodiscard]] bool chromium_profile(const std::wstring_view name) noexcept
        {
            if (name == L"Default")
                return true;
            constexpr std::wstring_view prefix { L"Profile " };
            if (!name.starts_with(prefix) || name.size() == prefix.size() || name[prefix.size()] == L'0')
                return false;
            return std::ranges::all_of(name.substr(prefix.size()), [](const wchar_t value) { return value >= L'0' && value <= L'9'; });
        }

        [[nodiscard]] std::u8string profile_label(const std::wstring_view name)
        {
            const int length { static_cast<int>(name.size()) };
            const int bytes { WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name.data(), length, nullptr, 0, nullptr, nullptr) };
            if (bytes <= 0)
                return {};
            std::u8string result(static_cast<std::size_t>(bytes), u8'\0');
            if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name.data(), length, reinterpret_cast<char*>(result.data()), bytes, nullptr, nullptr) != bytes)
                return {};
            return result;
        }

        // 재검증도 시스템 경로와 실제 프로필 이름에서 출발한다. 외부에서 넘어온 경로를 파일 API에 넘기지 않는다.
        [[nodiscard]] std::vector<cleanup_location> collect(const cleanup_location_roots& roots, const cleanup_location* const requested)
        {
            std::vector<cleanup_location> locations {};
            const auto add = [&](cleanup_location item)
            {
                if (requested != nullptr && !same_path(requested->path, item.path))
                    return;
                if (std::ranges::any_of(locations, [&](const cleanup_location& other) { return same_path(other.path, item.path); }))
                    return;
                if (local_folder(item.path))
                    locations.push_back(std::move(item));
            };
            add({ cleanup_location_kind::user_temp, roots.local_app_data + L"\\Temp", {} });
            add({ cleanup_location_kind::windows_temp, roots.windows + L"\\Temp", {} });

            for (const browser_layout& layout : browsers)
            {
                if (requested != nullptr && requested->kind != layout.kind)
                    continue;
                const std::wstring parent { roots.local_app_data + layout.profiles };
                if (!local_folder(parent))
                    continue;

                // 프로필 목록만 열거한다. 설정·방문 기록·쿠키나 개별 캐시 파일은 읽지 않는다.
                WIN32_FIND_DATAW data {};
                const std::wstring pattern { LR"(\\?\)" + parent + L"\\*" };
                const HANDLE raw { FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, 0) };
                if (raw == INVALID_HANDLE_VALUE)
                    continue;
                const std::unique_ptr<void, decltype(&FindClose)> search { raw, FindClose };
                do
                {
                    const std::wstring_view name { data.cFileName };
                    if (!ordinary_folder(data.dwFileAttributes) || !valid_name(name))
                        continue;
                    if (layout.kind != cleanup_location_kind::firefox && !chromium_profile(name))
                        continue;
                    std::u8string label { profile_label(name) };
                    if (!label.empty())
                        add({ layout.kind, parent + L"\\" + data.cFileName + layout.cache, std::move(label) });
                } while (FindNextFileW(search.get(), &data));
            }
            std::ranges::sort(locations, [](const cleanup_location& left, const cleanup_location& right)
            {
                return left.kind == right.kind ? left.profile < right.profile : left.kind < right.kind;
            });
            return locations;
        }
    }

    std::vector<cleanup_location> discover_cleanup_locations()
    {
        return discover_cleanup_locations_in(system_roots());
    }

    bool is_current_cleanup_location(const cleanup_location& location)
    {
        return is_current_cleanup_location_in(location, system_roots());
    }

    std::vector<cleanup_location> discover_cleanup_locations_in(const cleanup_location_roots& roots)
    {
        return collect(roots, nullptr);
    }

    bool is_current_cleanup_location_in(const cleanup_location& location, const cleanup_location_roots& roots)
    {
        const std::vector<cleanup_location> current { collect(roots, &location) };
        return std::ranges::find(current, location) != current.end();
    }
}
