#include "domain/scan_model.h"

namespace wsc {
    namespace {
        constexpr char8_t path_separator { u8'\\' };

        // domain은 Win32를 쓰지 않으므로 대소문자 접기는 ASCII만 한다. 빌드 산출물 이름은 거의 ASCII이고,
        // 한글에는 대소문자가 없다. 그 밖의 문자(라틴 확장 등)의 대소문자 차이는 다른 이름으로 본다.
        [[nodiscard]] char8_t fold_ascii(const char8_t value) noexcept
        {
            if (value >= u8'A' && value <= u8'Z')
                return static_cast<char8_t>(value - u8'A' + u8'a');
            return value;
        }

        [[nodiscard]] bool equals_ignore_case(const std::u8string_view left, const std::u8string_view right) noexcept
        {
            if (left.size() != right.size())
                return false;
            for (std::size_t index { 0 }; index < left.size(); ++index)
            {
                if (fold_ascii(left[index]) != fold_ascii(right[index]))
                    return false;
            }
            return true;
        }

        [[nodiscard]] node_index find_child(const scan_result& result, const node_index parent, const std::u8string_view name) noexcept
        {
            const scan_node& node { result.nodes[parent] };
            for (std::uint32_t position { 0 }; position < node.child_count; ++position)
            {
                const std::size_t slot { static_cast<std::size_t>(node.first_child) + position };
                if (slot >= result.child_indices.size())
                    return no_node;

                const node_index child { result.child_indices[slot] };
                if (child < result.nodes.size()
                    && equals_ignore_case(result.nodes[child].name, name))
                    return child;
            }
            return no_node;
        }

        void append_code_point(std::wstring& output, const char32_t code_point)
        {
            // Windows의 wchar_t는 UTF-16 단위라 BMP 밖의 문자는 대리 쌍으로 나눠야 경로가 맞는다.
            if constexpr (sizeof(wchar_t) == 2)
            {
                if (code_point >= 0x10000)
                {
                    const char32_t offset { code_point - 0x10000 };
                    output.push_back(static_cast<wchar_t>(0xD800 + (offset >> 10)));
                    output.push_back(static_cast<wchar_t>(0xDC00 + (offset & 0x3FF)));
                    return;
                }
            }
            output.push_back(static_cast<wchar_t>(code_point));
        }

        // 이름은 스캐너가 UTF-16에서 바꾼 것이라 보통 올바른 UTF-8이다. 그래도 깨진 바이트가 오면 경로를 버리지 않고
        // U+FFFD로 바꿔 둔다 — 그런 노드의 절대 경로는 실제 파일과 맞지 않으므로 삭제 직전 재검증에서 걸러진다.
        void append_utf8_as_wide(std::wstring& output, const std::u8string_view text)
        {
            constexpr char32_t replacement { 0xFFFD };
            std::size_t index { 0 };
            while (index < text.size())
            {
                const auto lead { static_cast<unsigned char>(text[index]) };
                std::size_t length { 0 };
                char32_t code_point { 0 };
                char32_t minimum { 0 };
                if (lead < 0x80)
                {
                    length = 1;
                    code_point = lead;
                }
                else if ((lead & 0xE0) == 0xC0)
                {
                    length = 2;
                    code_point = lead & 0x1F;
                    minimum = 0x80;
                }
                else if ((lead & 0xF0) == 0xE0)
                {
                    length = 3;
                    code_point = lead & 0x0F;
                    minimum = 0x800;
                }
                else if ((lead & 0xF8) == 0xF0)
                {
                    length = 4;
                    code_point = lead & 0x07;
                    minimum = 0x10000;
                }
                else
                {
                    append_code_point(output, replacement);
                    ++index;
                    continue;
                }

                bool valid { index + length <= text.size() };
                for (std::size_t offset { 1 }; valid && offset < length; ++offset)
                {
                    const auto next { static_cast<unsigned char>(text[index + offset]) };
                    if ((next & 0xC0) != 0x80)
                        valid = false;
                    else
                        code_point = (code_point << 6) | (next & 0x3F);
                }
                // 너무 길게 쓴 부호화와 대리 영역, 범위 밖 값은 올바른 UTF-8이 아니다.
                if (!valid
                    || code_point < minimum
                    || code_point > 0x10FFFF
                    || (code_point >= 0xD800 && code_point <= 0xDFFF))
                {
                    append_code_point(output, replacement);
                    ++index;
                    continue;
                }

                append_code_point(output, code_point);
                index += length;
            }
        }
    }

    std::u8string node_relative_path(const scan_result& result, const node_index index)
    {
        if (index == 0 || index >= result.nodes.size())
            return {};

        // 부모를 따라 올라가며 모은 뒤 거꾸로 잇는다. 깨진 부모 인덱스가 있어도 끝나도록 노드 수만큼만 오른다.
        std::vector<node_index> chain {};
        std::size_t length { 0 };
        node_index current { index };
        while (current != 0
            && current < result.nodes.size()
            && chain.size() < result.nodes.size())
        {
            chain.push_back(current);
            length += result.nodes[current].name.size() + 1;
            current = result.nodes[current].parent;
        }

        std::u8string path {};
        path.reserve(length);
        for (auto position { chain.rbegin() }; position != chain.rend(); ++position)
        {
            if (!path.empty())
                path.push_back(path_separator);
            path += result.nodes[*position].name;
        }
        return path;
    }

    node_index find_node_by_relative_path(const scan_result& result, const std::u8string_view relative_path)
    {
        if (result.nodes.empty())
            return no_node;

        // `/`도 구분자로 받아 들인다. 빈 마디(앞뒤·중복 구분자)는 건너뛴다.
        node_index current { 0 };
        std::size_t position { 0 };
        while (position <= relative_path.size())
        {
            const std::size_t separator { relative_path.find_first_of(u8"\\/", position) };
            const std::size_t end { separator == std::u8string_view::npos ? relative_path.size() : separator };
            const std::u8string_view segment { relative_path.substr(position, end - position) };
            position = end + 1;
            if (segment.empty())
                continue;

            current = find_child(result, current, segment);
            if (current == no_node)
                return no_node;
        }
        return current;
    }

    std::wstring node_absolute_path(const scan_result& result, const node_index index)
    {
        if (index >= result.nodes.size())
            return {};

        std::wstring path { result.root_path };
        const std::u8string relative { node_relative_path(result, index) };
        if (relative.empty())
            return path;

        // 드라이브 루트(`C:\`)는 이미 구분자로 끝난다.
        if (!path.empty()
            && path.back() != L'\\')
            path.push_back(L'\\');
        append_utf8_as_wide(path, relative);
        return path;
    }
}
