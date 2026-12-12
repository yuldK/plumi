#include "infrastructure/win32/marker_file_reader.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <system_error>

namespace wsc {
    namespace {
        // CMakeCache.txt는 커도 수백 KB다. 이보다 큰 것은 마커가 아니라 잘못 걸린 파일로 보고 읽지 않는다.
        constexpr std::uintmax_t maximum_marker_bytes { 16ULL * 1024ULL * 1024ULL };

        [[nodiscard]] std::optional<std::string> read_whole_file(const std::wstring& absolute_path)
        {
            try
            {
                // 깊은 빌드 트리의 마커는 MAX_PATH를 넘기도 한다. manifest의 longPathAware와 함께 `\\?\` 없이도 열린다.
                const std::filesystem::path path { absolute_path };
                std::error_code error {};
                const std::uintmax_t size { std::filesystem::file_size(path, error) };
                if (error || size > maximum_marker_bytes)
                    return std::nullopt;

                std::ifstream stream { path, std::ios::binary };
                if (stream.is_open() == false)
                    return std::nullopt;
                std::string content(static_cast<std::size_t>(size), '\0');
                if (size > 0)
                    stream.read(content.data(), static_cast<std::streamsize>(size));
                if (stream.bad())
                    return std::nullopt;
                content.resize(static_cast<std::size_t>(stream.gcount() > 0 ? stream.gcount() : 0));
                return content;
            }
            catch (...)
            {
                return std::nullopt;
            }
        }
    }

    read_text_file make_marker_file_reader()
    {
        return [](const std::wstring& absolute_path) { return read_whole_file(absolute_path); };
    }
}
