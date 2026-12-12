#include "domain/size_format.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <string_view>

namespace wsc {
    namespace {
        // printf 계열은 로캘의 소수점·자릿수 구분을 따를 수 있어 to_chars로만 숫자를 만든다.
        void append_ascii(std::u8string& output, const std::string_view text)
        {
            for (const char character : text)
                output.push_back(static_cast<char8_t>(character));
        }

        void append_integer(std::u8string& output, const std::uint64_t value)
        {
            std::array<char, 32> buffer {};
            const auto [end, error] { std::to_chars(buffer.data(), buffer.data() + buffer.size(), value) };
            append_ascii(output, std::string_view { buffer.data(), static_cast<std::size_t>(end - buffer.data()) });
        }

        void append_fixed(std::u8string& output, const double value, const int decimals)
        {
            std::array<char, 64> buffer {};
            const auto [end, error] {
                std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, std::chars_format::fixed, decimals)
            };
            append_ascii(output, std::string_view { buffer.data(), static_cast<std::size_t>(end - buffer.data()) });
        }

        constexpr std::array<std::string_view, 7> unit_names { "B", "KB", "MB", "GB", "TB", "PB", "EB" };
        constexpr std::size_t terabyte_unit { 4 };

        // 유효 숫자를 2~3자리로 맞춘다. TB 이상은 소수 한 자리면 100 GB 단위로 뭉개져 두 자리를 둔다.
        [[nodiscard]] int decimals_for(const double value, const std::size_t unit)
        {
            if (value < 10.0)
                return unit >= terabyte_unit ? 2 : 1;
            if (value < 100.0)
                return 1;
            return 0;
        }

        [[nodiscard]] double round_to(const double value, const int decimals)
        {
            const double factor { std::pow(10.0, decimals) };
            return std::round(value * factor) / factor;
        }
    }

    std::u8string format_bytes(const std::uint64_t bytes)
    {
        std::u8string output {};
        if (bytes < 1024)
        {
            append_integer(output, bytes);
            output += u8" B";
            return output;
        }

        std::size_t unit { 1 };
        double value { static_cast<double>(bytes) / 1024.0 };
        while (value >= 1024.0
            && unit + 1 < unit_names.size())
        {
            value /= 1024.0;
            ++unit;
        }

        int decimals { decimals_for(value, unit) };
        double rounded { round_to(value, decimals) };
        // 반올림으로 1024에 닿으면 다음 단위로 넘긴다("1024 KB"가 아니라 "1.0 MB").
        if (rounded >= 1024.0
            && unit + 1 < unit_names.size())
        {
            value /= 1024.0;
            ++unit;
            decimals = decimals_for(value, unit);
            rounded = round_to(value, decimals);
        }

        // 반올림으로 10이나 100 경계를 넘으면 넘은 쪽 형식을 쓴다("9.96"이 "10.0"이 아니라 규칙대로 나오게).
        const int settled { decimals_for(rounded, unit) };
        if (settled != decimals)
        {
            decimals = settled;
            rounded = round_to(value, decimals);
        }

        append_fixed(output, rounded, decimals);
        output += u8" ";
        append_ascii(output, unit_names[unit]);
        return output;
    }

    std::u8string format_count(const std::uint64_t value)
    {
        std::u8string digits {};
        append_integer(digits, value);

        std::u8string output {};
        output.reserve(digits.size() + digits.size() / 3);
        for (std::size_t index { 0 }; index < digits.size(); ++index)
        {
            if (index > 0
                && (digits.size() - index) % 3 == 0)
                output.push_back(u8',');

            output.push_back(digits[index]);
        }
        return output;
    }

    std::u8string format_percent(const std::uint64_t part, const std::uint64_t whole)
    {
        std::u8string output {};
        if (whole == 0)
        {
            output = u8"0%";
            return output;
        }

        // part * 100은 uint64를 넘칠 수 있어 비율을 double로 구한다. 정수 백분율에는 정밀도가 충분하다.
        // part가 whole보다 훨씬 크면 llround가 넘치므로 위를 막는다.
        const double ratio { std::min(static_cast<double>(part) / static_cast<double>(whole) * 100.0, 1.0e18) };
        const auto rounded { static_cast<std::uint64_t>(std::llround(ratio)) };
        if (part > 0
            && rounded == 0)
        {
            output = u8"<1%";
            return output;
        }
        if (part < whole
            && rounded >= 100)
        {
            output = u8">99%";
            return output;
        }

        append_integer(output, rounded);
        output += u8"%";
        return output;
    }
}
