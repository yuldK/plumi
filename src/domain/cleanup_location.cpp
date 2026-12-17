#include "domain/cleanup_location.h"

#include "domain/text_catalog.h"

#include <filesystem>
#include <string_view>

namespace wsc {
    bool is_browser_cache(const cleanup_location_kind kind) noexcept
    {
        return kind == cleanup_location_kind::chrome || kind == cleanup_location_kind::edge
            || kind == cleanup_location_kind::brave || kind == cleanup_location_kind::firefox;
    }

    std::u8string cleanup_location_label(const cleanup_location& location)
    {
        std::u8string_view browser {};
        switch (location.kind)
        {
        case cleanup_location_kind::user_temp:
            return tr(u8"cleanup_location.user_temp");
        case cleanup_location_kind::windows_temp:
            return tr(u8"cleanup_location.windows_temp");
        case cleanup_location_kind::chrome:
            browser = u8"Chrome";
            break;
        case cleanup_location_kind::edge:
            browser = u8"Microsoft Edge";
            break;
        case cleanup_location_kind::brave:
            browser = u8"Brave";
            break;
        case cleanup_location_kind::firefox:
            browser = u8"Firefox";
            break;
        }
        return tr(u8"cleanup_location.browser", { { u8"browser", browser }, { u8"profile", location.profile } });
    }

    std::wstring cleanup_scan_root(const cleanup_location& location)
    {
        if (is_browser_cache(location.kind))
            return std::filesystem::path { location.path }.parent_path().wstring();
        return location.path;
    }
}
