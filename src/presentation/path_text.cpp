#include "presentation/path_text.h"

#include <filesystem>
#include <string>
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

    open_mode open_mode_for_drop(const std::u8string_view directory)
    {
        // 파일 이름은 ASCII만 견주므로 대소문자도 ASCII만 접는다.
        const auto folded = [](std::wstring text)
        {
            for (wchar_t& value : text)
            {
                if (value >= L'A'
                    && value <= L'Z')
                    value = static_cast<wchar_t>(value - L'A' + L'a');
            }
            return text;
        };
        try
        {
            std::error_code error {};
            std::filesystem::directory_iterator entry { std::filesystem::path { directory }, error };
            for (; !error && entry != std::filesystem::directory_iterator {}; entry.increment(error))
            {
                std::error_code type_error {};
                if (entry->is_directory(type_error))
                    continue;
                const std::filesystem::path& path { entry->path() };
                const std::wstring extension { folded(path.extension().wstring()) };
                if (folded(path.filename().wstring()) == L"cmakelists.txt"
                    || extension == L".sln"
                    || extension == L".slnx")
                    return open_mode::workspace;
            }
        }
        catch (...)
        {
        }
        return open_mode::folder_of_workspaces;
    }
}
