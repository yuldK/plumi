#include "domain/user_rules.h"

#include "domain/text_catalog.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    namespace {
        constexpr std::size_t npos { static_cast<std::size_t>(-1) };

        // UTF-8을 코드 포인트로 푼다. `?`가 바이트가 아니라 한 글자를 맞추게 하려는 것이다. 깨진 바이트는 U+FFFD로 읽는다.
        std::u32string decode(const std::u8string_view text)
        {
            std::u32string output {};
            output.reserve(text.size());
            std::size_t index { 0 };
            while (index < text.size())
            {
                const auto lead { static_cast<unsigned char>(text[index]) };
                std::size_t length { 1 };
                char32_t value { 0 };
                if (lead < 0x80)
                    value = lead;
                else if ((lead & 0xE0) == 0xC0)
                {
                    length = 2;
                    value = lead & 0x1F;
                }
                else if ((lead & 0xF0) == 0xE0)
                {
                    length = 3;
                    value = lead & 0x0F;
                }
                else if ((lead & 0xF8) == 0xF0)
                {
                    length = 4;
                    value = lead & 0x07;
                }
                else
                {
                    output.push_back(U'�');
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
                        value = (value << 6) | (next & 0x3F);
                }
                if (!valid)
                {
                    output.push_back(U'�');
                    ++index;
                    continue;
                }
                output.push_back(value);
                index += length;
            }
            return output;
        }

        // 대소문자를 접고 `\`를 `/`로 모은다. 한글 이름에는 대소문자가 없어 ASCII만 접는다.
        std::u32string fold(const std::u8string_view text)
        {
            std::u32string output { decode(text) };
            for (char32_t& value : output)
            {
                if (value >= U'A'
                    && value <= U'Z')
                    value = value - U'A' + U'a';
                else if (value == U'\\')
                    value = U'/';
            }
            return output;
        }

        // 구분자가 없는 한 조각을 맞춘다. 마지막 `*` 자리로만 되돌아가는 탐욕 방식이라 길이에 비례한다.
        bool match_component(const std::u32string_view pattern, const std::u32string_view text) noexcept
        {
            std::size_t p { 0 };
            std::size_t t { 0 };
            std::size_t star { npos };
            std::size_t resume { 0 };
            while (t < text.size())
            {
                if (p < pattern.size()
                    && pattern[p] == U'*')
                {
                    star = p++;
                    resume = t;
                }
                else if (p < pattern.size()
                    && (pattern[p] == U'?' || pattern[p] == text[t]))
                {
                    ++p;
                    ++t;
                }
                else if (star != npos)
                {
                    p = star + 1;
                    t = ++resume;
                }
                else
                    return false;
            }
            while (p < pattern.size()
                && pattern[p] == U'*')
                ++p;
            return p == pattern.size();
        }

        // `/`로 나눈다. 빈 조각과 `.` 조각은 버린다(앞뒤 구분자, 겹친 구분자, ".\build").
        std::vector<std::u32string_view> split(const std::u32string_view text)
        {
            std::vector<std::u32string_view> parts {};
            std::size_t start { 0 };
            for (std::size_t index { 0 }; index <= text.size(); ++index)
            {
                if (index != text.size()
                    && text[index] != U'/')
                    continue;

                const std::u32string_view part { text.substr(start, index - start) };
                if (!part.empty()
                    && part != U".")
                    parts.push_back(part);
                start = index + 1;
            }
            return parts;
        }

        // 조각 단위로 맞춘다. `**` 조각이 조각 0개 이상을 먹는다. 다른 조각은 늘 한 조각만 맞추므로
        // match_component와 같은 탐욕 방식이 그대로 맞다.
        bool match_parts(const std::vector<std::u32string_view>& pattern, const std::vector<std::u32string_view>& text) noexcept
        {
            std::size_t p { 0 };
            std::size_t t { 0 };
            std::size_t star { npos };
            std::size_t resume { 0 };
            while (t < text.size())
            {
                if (p < pattern.size()
                    && pattern[p] == U"**")
                {
                    star = p++;
                    resume = t;
                }
                else if (p < pattern.size()
                    && match_component(pattern[p], text[t]))
                {
                    ++p;
                    ++t;
                }
                else if (star != npos)
                {
                    p = star + 1;
                    t = ++resume;
                }
                else
                    return false;
            }
            while (p < pattern.size()
                && pattern[p] == U"**")
                ++p;
            return p == pattern.size();
        }

        // "US-12"에서 12를 읽는다. 접두가 다르거나 숫자가 아니면 0이다.
        unsigned parse_number(const std::u8string_view id, const std::u8string_view prefix) noexcept
        {
            if (!id.starts_with(prefix))
                return 0;

            const std::u8string_view digits { id.substr(prefix.size()) };
            unsigned value { 0 };
            const char* const first { reinterpret_cast<const char*>(digits.data()) };
            const char* const last { first + digits.size() };
            const auto [end, error] { std::from_chars(first, last, value) };
            if (error != std::errc {}
                || end != last)
                return 0;
            return value;
        }

        template<typename item_type>
        std::u8string next_id(const std::vector<item_type>& items, const std::u8string_view prefix)
        {
            unsigned largest { 0 };
            for (const item_type& item : items)
                largest = std::max(largest, parse_number(item.id, prefix));
            const std::string digits { std::to_string(largest + 1) };
            return std::u8string { prefix } + std::u8string { digits.begin(), digits.end() };
        }
    }

    bool match_wildcard(const std::u8string_view pattern, const std::u8string_view text, const bool path_mode) noexcept
    {
        try
        {
            const std::u32string folded_pattern { fold(pattern) };
            const std::u32string folded_text { fold(text) };
            if (!path_mode)
                return !folded_pattern.empty()
                    && match_component(folded_pattern, folded_text);

            const std::vector<std::u32string_view> pattern_parts { split(folded_pattern) };
            if (pattern_parts.empty())
                return false;
            return match_parts(pattern_parts, split(folded_text));
        }
        catch (...)
        {
            // 메모리가 모자라 맞춰 보지 못했으면 맞지 않은 것으로 둔다. 판정이 지우는 쪽으로 기울면 안 된다.
            return false;
        }
    }

    bool can_disable_builtin_rule(const std::u8string_view rule_id) noexcept
    {
        for (const artifact_rule& rule : builtin_rules())
        {
            if (rule.id == rule_id)
                return rule.base_confidence != confidence::protected_ && !rule_id.starts_with(u8"PR-");
        }
        return false;
    }

    bool user_rule_overrides_builtin(const std::u8string_view rule_id) noexcept
    {
        return rule_id == u8"CM-06"
            || rule_id == u8"CM-07";
    }

    const user_artifact_rule* find_user_rule(const user_rule_set& rules, const std::u8string_view id) noexcept
    {
        const auto found { std::ranges::find(rules.rules, id, &user_artifact_rule::id) };
        return found != rules.rules.end() ? &*found : nullptr;
    }

    const user_exclusion* find_user_exclusion(const user_rule_set& rules, const std::u8string_view id) noexcept
    {
        const auto found { std::ranges::find(rules.exclusions, id, &user_exclusion::id) };
        return found != rules.exclusions.end() ? &*found : nullptr;
    }

    std::u8string next_user_rule_id(const user_rule_set& rules)
    {
        return next_id(rules.rules, u8"US-");
    }

    std::u8string next_user_exclusion_id(const user_rule_set& rules)
    {
        return next_id(rules.exclusions, u8"EX-");
    }

    std::u8string_view user_match_kind_name(const user_match_kind value) noexcept
    {
        switch (value)
        {
        case user_match_kind::folder_name:
            return tr(u8"domain.match.folder_name");
        case user_match_kind::file_name:
            return tr(u8"domain.match.file_name");
        case user_match_kind::relative_path:
            return tr(u8"domain.match.relative_path");
        case user_match_kind::contains_file:
            return tr(u8"domain.match.contains_file");
        }
        return u8"";
    }
}
