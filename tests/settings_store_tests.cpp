#include "test_support.h"

#include "application/saved_settings.h"
#include "infrastructure/win32/settings_store.h"

#include <cstddef>
#include <string>

namespace wsc {
    namespace {
        WSC_TEST("settings: path override wins")
        {
            WSC_CHECK(resolve_settings_path(L"C:\\temp\\x.json") == L"C:\\temp\\x.json");
            const std::wstring fallback { resolve_settings_path(L"") };
            WSC_CHECK(!fallback.empty());
        }

        WSC_TEST("settings: recent list merges, pins and trims")
        {
            saved_settings settings {};
            touch_recent(settings, { .path = u8"S:\\a", .last_opened = 10 });
            touch_recent(settings, { .path = u8"S:\\b", .last_opened = 20 });
            touch_recent(settings, { .path = u8"s:/A\\", .last_opened = 30 });
            WSC_CHECK_EQ(std::size_t { 2 }, settings.recents.size());
            WSC_CHECK(settings.recents.front().path == u8"s:/A\\");

            set_recent_pinned(settings, u8"S:\\b", true);
            WSC_CHECK(settings.recents.front().path == u8"S:\\b");

            for (int index { 0 }; index < 20; ++index)
            {
                const std::string digits { std::to_string(index) };
                touch_recent(settings, { .path = u8"S:\\x" + std::u8string { digits.begin(), digits.end() }, .last_opened = 100 + index }, 3);
            }
            // 고정한 b는 남고, 고정하지 않은 것은 최근 3개만 남는다.
            WSC_CHECK_EQ(std::size_t { 4 }, settings.recents.size());
            WSC_CHECK(settings.recents.front().pinned);

            forget_recent(settings, u8"S:\\B");
            WSC_CHECK_EQ(std::size_t { 3 }, settings.recents.size());
        }
    }
}
