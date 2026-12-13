#include "infrastructure/win32/drive_kind.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <vector>

namespace wsc {
    bool is_fixed_drive(const std::wstring& path)
    {
        if (path.empty())
            return false;
        // GetDriveTypeW는 루트 경로만 받는다. 마운트 폴더까지 맞게 보려고 볼륨 경로를 먼저 구한다.
        std::vector<wchar_t> volume(path.size() + MAX_PATH + 1, L'\0');
        if (GetVolumePathNameW(path.c_str(), volume.data(), static_cast<DWORD>(volume.size())) == FALSE)
            return false;
        return GetDriveTypeW(volume.data()) == DRIVE_FIXED;
    }

    std::optional<drive_space> read_drive_space(const std::wstring& path)
    {
        if (path.empty())
            return std::nullopt;
        std::vector<wchar_t> volume(path.size() + MAX_PATH + 1, L'\0');
        if (GetVolumePathNameW(path.c_str(), volume.data(), static_cast<DWORD>(volume.size())) == FALSE)
            return std::nullopt;
        const std::wstring root { volume.data() };
        // "S:\"꼴 루트만 받는다. 문자 없는 볼륨은 사람이 읽을 이름이 없다.
        const bool lettered {
            root.size() == 3
            && ((root[0] >= L'A' && root[0] <= L'Z') || (root[0] >= L'a' && root[0] <= L'z'))
            && root[1] == L':'
            && root[2] == L'\\'
        };
        if (lettered == false)
            return std::nullopt;
        ULARGE_INTEGER available {};
        ULARGE_INTEGER total {};
        if (GetDiskFreeSpaceExW(root.c_str(), &available, &total, nullptr) == FALSE || total.QuadPart == 0)
            return std::nullopt;
        drive_space space {};
        space.label = std::wstring { static_cast<wchar_t>(towupper(root[0])), L':' };
        space.total_bytes = total.QuadPart;
        space.free_bytes = (std::min)(available.QuadPart, total.QuadPart);
        return space;
    }
}
