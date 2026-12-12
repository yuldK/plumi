#include "infrastructure/win32/drive_kind.h"

#include <windows.h>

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
}
