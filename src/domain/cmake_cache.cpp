#include "domain/cmake_cache.h"

#include <utility>

namespace wsc {
    namespace {
        [[nodiscard]] bool is_blank(const char value) noexcept
        {
            return value == ' '
                || value == '\t'
                || value == '\r'
                || value == '\n'
                ;
        }

        [[nodiscard]] std::string_view trim_left(std::string_view text) noexcept
        {
            while (!text.empty()
                && is_blank(text.front()))
                text.remove_prefix(1);
            return text;
        }

        [[nodiscard]] std::string_view trim_right(std::string_view text) noexcept
        {
            while (!text.empty()
                && is_blank(text.back()))
                text.remove_suffix(1);
            return text;
        }

        // CMake 자신의 해석(`cmState::ParseCacheEntry`)을 따른다. 앞 공백은 버리고, 키는 `:`나 `=` 앞까지,
        // 따옴표 키는 닫는 따옴표까지다. 값의 뒤 공백은 버린다. 값을 작은따옴표로 감싸 앞뒤 공백을 지킨 줄은
        // CMake가 그 따옴표를 벗겨 읽으므로 여기서도 벗긴다.
        [[nodiscard]] bool parse_line(std::string_view line, cmake_cache_entry& entry)
        {
            line = trim_left(line);
            if (line.empty()
                || line.starts_with("//")
                || line.front() == '#')
                return false;

            std::string_view key {};
            std::string_view rest {};
            if (line.front() == '"')
            {
                const std::size_t closing { line.find('"', 1) };
                if (closing == std::string_view::npos)
                    return false;
                key = line.substr(1, closing - 1);
                rest = line.substr(closing + 1);
                if (rest.empty()
                    || (rest.front() != ':' && rest.front() != '='))
                    return false;
            }
            else
            {
                const std::size_t stop { line.find_first_of(":=") };
                if (stop == std::string_view::npos)
                    return false;
                key = line.substr(0, stop);
                rest = line.substr(stop);
            }

            std::string_view type {};
            if (rest.front() == ':')
            {
                const std::size_t equal { rest.find('=') };
                if (equal == std::string_view::npos)
                    return false;
                type = rest.substr(1, equal - 1);
                rest = rest.substr(equal);
            }

            // rest는 이제 `=`로 시작한다.
            std::string_view value { trim_right(rest.substr(1)) };
            if (value.size() >= 2
                && value.front() == '\''
                && value.back() == '\'')
                value = value.substr(1, value.size() - 2);

            entry.key.assign(trim_right(key));
            entry.type.assign(type);
            entry.value.assign(value);
            return !entry.key.empty();
        }
    }

    std::optional<std::string_view> cmake_cache::find(const std::string_view key) const
    {
        for (const cmake_cache_entry& entry : entries)
        {
            if (entry.key == key)
                return std::string_view { entry.value };
        }
        return std::nullopt;
    }

    cmake_cache parse_cmake_cache(std::string_view text)
    {
        constexpr std::string_view utf8_bom { "\xEF\xBB\xBF" };
        if (text.starts_with(utf8_bom))
            text.remove_prefix(utf8_bom.size());

        cmake_cache cache {};
        while (!text.empty())
        {
            const std::size_t end { text.find('\n') };
            const std::string_view line { end == std::string_view::npos ? text : text.substr(0, end) };
            text = end == std::string_view::npos ? std::string_view {} : text.substr(end + 1);

            cmake_cache_entry entry {};
            if (parse_line(line, entry))
                cache.entries.push_back(std::move(entry));
        }
        return cache;
    }
}
