#pragma once

// 화면 글(UTF-8)과 파일 시스템 경로(UTF-16) 사이를 옮긴다. 예외를 던지지 않는다 — 프레임 경로와 메시지 처리에서 부른다.

#include "domain/artifact_model.h"

#include <optional>
#include <string>
#include <string_view>

namespace wsc {
    // 옮기지 못하는 글자가 있으면 빈 문자열이다.
    [[nodiscard]] std::wstring to_wide(std::u8string_view text);
    [[nodiscard]] std::u8string to_utf8(std::wstring_view text);

    // 폴더 경로를 절대 경로로 바꾸고 끝 구분자를 뗀다. 접근이 거부된 경로는 스캐너가 오류를 보고하도록 남긴다.
    [[nodiscard]] std::optional<std::u8string> existing_directory(std::u8string_view path);

    // 경로의 마지막 이름이다(드라이브 루트면 "S:\"처럼 경로 그대로).
    [[nodiscard]] std::u8string leaf_name(std::u8string_view path);

    // 글자(코드 포인트) 수가 limit를 넘으면 가운데를 "…"로 줄인다. 앞을 조금 더 남긴다(경로의 드라이브·첫 폴더가 어디인지 말한다).
    //  - limit가 2보다 작으면 줄이지 않는다.
    [[nodiscard]] std::u8string elide_middle(std::u8string_view text, std::size_t limit);

    // 창에 끌어 놓은 폴더를 어느 방식으로 열지 정한다. 바로 아래(한 단계)에 CMakeLists.txt·*.sln·*.slnx 파일이 있으면
    // 작업 영역이고, 없으면 폴더 열기(여러 작업 영역)다. 읽지 못하는 폴더도 폴더 열기다(대소문자는 가리지 않는다).
    //  - 디스크를 본다. 끌어 놓을 때 한 번만 부른다.
    [[nodiscard]] open_mode open_mode_for_drop(std::u8string_view directory);
}
