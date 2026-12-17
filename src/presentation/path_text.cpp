#include "presentation/path_text.h"

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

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
            // 속성을 읽을 권한조차 없으면 스캐너가 루트에 실제 오류를 기록하게 한다.
            // 여기서 없는 폴더로 단정하면 관리자 권한으로 다시 스캔할 길이 사라진다.
            if (std::filesystem::is_directory(absolute, error) == false && error != std::errc::permission_denied)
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

    std::u8string elide_middle(const std::u8string_view text, const std::size_t limit)
    {
        // 코드 포인트의 시작 자리를 모은다(UTF-8 이어지는 바이트 10xxxxxx는 건너뛴다).
        std::vector<std::size_t> starts {};
        for (std::size_t index { 0 }; index < text.size(); ++index)
        {
            if ((static_cast<unsigned char>(text[index]) & 0xC0u) != 0x80u)
                starts.push_back(index);
        }
        if (limit < 2 || starts.size() <= limit)
            return std::u8string { text };
        const std::size_t kept { limit - 1 };
        const std::size_t head { (kept + 1) / 2 };
        const std::size_t tail { kept - head };
        std::u8string result { text.substr(0, starts[head]) };
        result += u8"…";
        result += text.substr(starts[starts.size() - tail]);
        return result;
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
