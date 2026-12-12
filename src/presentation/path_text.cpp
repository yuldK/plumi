#include "presentation/path_text.h"

#include <filesystem>
#include <system_error>

namespace wsc {
    std::wstring to_wide(const std::u8string_view text)
    {
        try
        {
            return std::filesystem::path { text }.wstring();
        }
        catch (...)
        {
            return {};
        }
    }

    std::u8string to_utf8(const std::wstring_view text)
    {
        try
        {
            return std::filesystem::path { text }.u8string();
        }
        catch (...)
        {
            return {};
        }
    }

    std::optional<std::u8string> existing_directory(const std::u8string_view path)
    {
        try
        {
            if (path.empty())
                return std::nullopt;
            std::error_code error {};
            std::filesystem::path absolute { std::filesystem::absolute(std::filesystem::path { path }, error) };
            if (error)
                return std::nullopt;
            absolute = absolute.lexically_normal();
            if (std::filesystem::is_directory(absolute, error) == false || error)
                return std::nullopt;

            std::u8string text { absolute.u8string() };
            // "S:\" 같은 루트는 구분자를 남긴다. 그 밖의 끝 구분자는 떼어 이름과 제목이 비지 않게 한다.
            while (text.size() > 3 && (text.back() == u8'\\' || text.back() == u8'/'))
                text.pop_back();
            return text;
        }
        catch (...)
        {
            return std::nullopt;
        }
    }

    std::u8string leaf_name(const std::u8string_view path)
    {
        std::u8string_view trimmed { path };
        while (trimmed.size() > 3 && (trimmed.back() == u8'\\' || trimmed.back() == u8'/'))
            trimmed.remove_suffix(1);
        const std::size_t separator { trimmed.find_last_of(u8"\\/") };
        if (separator == std::u8string_view::npos || separator + 1 >= trimmed.size())
            return std::u8string { trimmed };
        return std::u8string { trimmed.substr(separator + 1) };
    }
}
