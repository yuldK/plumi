#pragma once

// 화면에 보일 크기·개수·비율 문자열이다. 표준 라이브러리만 쓴다.
//
// 로캘을 따르지 않는다. 같은 값이면 어느 PC에서나 같은 글자가 나와야 표·트리맵·로그가 서로 맞고
// 테스트도 고정된 기대값으로 쓸 수 있다.

#include <cstdint>
#include <string>

namespace wsc {
    // 1024 단위 크기 표기다(B, KB, MB, GB, TB, PB, EB).
    //   1024 미만     → 정수 바이트("0 B", "512 B")
    //   10 미만       → 소수 한 자리("1.5 KB", "2.5 GB"). 단 TB 이상은 소수 두 자리("1.23 TB")
    //   10 이상 100 미만 → 소수 한 자리("12.3 MB")
    //   100 이상      → 정수("925 MB")
    // 반올림한 뒤에 형식과 단위를 다시 고른다. 그래서 1023.9 KB는 "1024 KB"가 아니라 "1.0 MB"가 된다.
    [[nodiscard]] std::u8string format_bytes(std::uint64_t bytes);

    // 세 자리마다 쉼표를 넣은 정수다("6,909").
    [[nodiscard]] std::u8string format_count(std::uint64_t value);

    // 정수 백분율이다("70%"). whole이 0이면 "0%"다.
    // 0이 아닌데 0%로 반올림되면 "<1%", 전부가 아닌데 100%로 반올림되면 ">99%"로 적어 "있다/전부다"를 잘못 말하지 않는다.
    [[nodiscard]] std::u8string format_percent(std::uint64_t part, std::uint64_t whole);
}
