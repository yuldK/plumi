#include "infrastructure/win32/settings_store.h"

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <knownfolders.h>

#include <string>
#include <string_view>

namespace wsc {
    namespace {
        std::wstring environment_value(const wchar_t* const name)
        {
            const DWORD length { GetEnvironmentVariableW(name, nullptr, 0) };
            if (length == 0)
                return {};

            std::wstring value(length, L'\0');
            const DWORD written { GetEnvironmentVariableW(name, value.data(), length) };
            if (written == 0
                || written >= length)
                return {};
            value.resize(written);
            return value;
        }

        std::wstring local_app_data()
        {
            PWSTR folder { nullptr };
            std::wstring value {};
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &folder)))
                value = folder;
            CoTaskMemFree(folder);
            return value;
        }
    }

    std::wstring resolve_settings_path(const std::wstring_view override_path)
    {
        if (!override_path.empty())
            return std::wstring { override_path };

        if (std::wstring from_environment { environment_value(L"WSC_SETTINGS_PATH") }; !from_environment.empty())
            return from_environment;

        std::wstring base { local_app_data() };
        if (base.empty())
            return {};
        if (base.back() != L'\\')
            base.push_back(L'\\');
        return base + L"workspace-cleaner\\settings.json";
    }
}
