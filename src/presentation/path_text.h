#pragma once

// 화면 글(UTF-8)과 파일 시스템 경로(UTF-16) 사이를 옮긴다. 예외를 던지지 않는다 — 프레임 경로와 메시지 처리에서 부른다.

#include <optional>
#include <string>
#include <string_view>

namespace wsc {
    // 옮기지 못하는 글자가 있으면 빈 문자열이다.
    [[nodiscard]] std::wstring to_wide(std::u8string_view text);
    [[nodiscard]] std::u8string to_utf8(std::wstring_view text);

    // 폴더 경로를 절대 경로로 바꾸고 끝 구분자를 뗀다. 폴더가 아니거나 없으면 nullopt다.
    [[nodiscard]] std::optional<std::u8string> existing_directory(std::u8string_view path);

    // 경로의 마지막 이름이다(드라이브 루트면 "S:\"처럼 경로 그대로).
    [[nodiscard]] std::u8string leaf_name(std::u8string_view path);
}
