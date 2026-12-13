#include "application/saved_settings.h"

#include <algorithm>
#include <string>
#include <string_view>

namespace wsc {
    namespace {
        // 경로를 비교용으로 접는다. 대소문자(ASCII)와 `/`·`\`를 같게 보고 끝 구분자를 버린다.
        // 같은 폴더를 "S:\Lusain\cyella"와 "s:/lusain/cyella\"로 두 번 올리지 않으려는 것이다.
        std::u8string comparable(const std::u8string_view path)
        {
            std::u8string output { path };
            for (char8_t& value : output)
            {
                if (value >= u8'A'
                    && value <= u8'Z')
                    value = static_cast<char8_t>(value - u8'A' + u8'a');
                else if (value == u8'/')
                    value = u8'\\';
            }
            while (output.size() > 3
                && output.back() == u8'\\')
                output.pop_back();
            return output;
        }

        void reorder(saved_settings& settings, const std::size_t limit)
        {
            std::ranges::stable_sort(settings.recents, [](const recent_workspace& left, const recent_workspace& right)
            {
                if (left.pinned != right.pinned)
                    return left.pinned;
                return left.last_opened > right.last_opened;
            });

            std::size_t unpinned { 0 };
            std::erase_if(settings.recents, [&](const recent_workspace& item)
            {
                if (item.pinned)
                    return false;
                return ++unpinned > limit;
            });
        }

        auto find_recent(saved_settings& settings, const std::u8string_view path)
        {
            const std::u8string key { comparable(path) };
            return std::ranges::find_if(settings.recents, [&](const recent_workspace& item)
            {
                return comparable(item.path) == key;
            });
        }
    }

    void touch_recent(saved_settings& settings, const recent_workspace& entry, const std::size_t limit)
    {
        if (entry.path.empty())
            return;

        if (const auto found { find_recent(settings, entry.path) }; found != settings.recents.end())
        {
            const bool pinned { found->pinned };
            *found = entry;
            found->pinned = pinned || entry.pinned;
        }
        else
            settings.recents.push_back(entry);
        reorder(settings, limit);
    }

    void forget_recent(saved_settings& settings, const std::u8string_view path)
    {
        if (const auto found { find_recent(settings, path) }; found != settings.recents.end())
            settings.recents.erase(found);
    }

    void set_recent_pinned(saved_settings& settings, const std::u8string_view path, const bool pinned)
    {
        const auto found { find_recent(settings, path) };
        if (found == settings.recents.end())
            return;

        found->pinned = pinned;
        reorder(settings, recent_limit);
    }

    const recent_workspace* find_recent(const saved_settings& settings, const std::u8string_view path)
    {
        const std::u8string key { comparable(path) };
        for (const recent_workspace& item : settings.recents)
        {
            if (comparable(item.path) == key)
                return &item;
        }
        return nullptr;
    }
}
