#pragma once

// CMakeCache.txt의 줄(`KEY:TYPE=VALUE`)을 문자열 쌍으로 푼다. 표준 라이브러리만 쓴다.
//
// 파일을 읽는 일은 하지 않는다. 읽기는 호출자(분류기의 `read_text_file` 포트)가 맡아 이 파서를
// 가짜 내용으로 테스트할 수 있게 한다.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    struct cmake_cache_entry
    {
        std::string key {};
        std::string type {};
        std::string value {};
    };

    struct cmake_cache
    {
        // 파일에 나온 순서 그대로다.
        std::vector<cmake_cache_entry> entries {};

        // 키는 대소문자를 가린다(CMake 변수 이름이 그렇다). 없으면 nullopt다.
        [[nodiscard]] std::optional<std::string_view> find(std::string_view key) const;
    };

    // `KEY:TYPE=VALUE` 줄을 푼다. `//`·`#` 주석, 빈 줄, CRLF/LF, 맨 앞 UTF-8 BOM을 처리한다.
    // 따옴표로 감싼 키(`"A:B":STRING=…`)와 형 없는 줄(`KEY=VALUE`)도 받는다. 형식이 맞지 않는 줄은 건너뛴다.
    [[nodiscard]] cmake_cache parse_cmake_cache(std::string_view text);
}
