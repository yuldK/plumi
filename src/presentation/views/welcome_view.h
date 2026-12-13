#pragma once

// S0 시작 화면이다(docs/design.md "시작 화면", WelcomeV2 시안).
//  - 머리(앱 이름), 주 동작 둘(작업 영역 열기·폴더 열기)과 끌어 놓기 칸, 최근 작업 영역 목록, 아래 안내 줄이다.
//  - 최근 목록은 고정 묶음과 최근 묶음으로 나뉜다. 행을 누르거나 Enter로 열고, Delete로 목록에서 뺀다.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <chrono>
#include <cstdint>
#include <ctime>
#include <memory>
#include <string>

namespace wsc {
    // 최근 목록 묶음 머리의 키다. 경로는 드라이브 문자나 `\\`로 시작하므로 겹치지 않는다.
    inline constexpr std::u8string_view recent_group_pinned_key { u8"group:pinned" };
    inline constexpr std::u8string_view recent_group_recent_key { u8"group:recent" };
    // 최근 목록(가상 목록)의 owner다. 행의 자리표는 `luil::virtual_list_row_id(recent_list_owner, 경로)`다.
    inline constexpr std::u8string_view recent_list_owner { u8"welcome-recents" };

    // "연 날짜" 칸의 글이다. 둘 다 현지 시각이다.
    //  - 같은 날이면 "오늘 14:32", 하루 전이면 "어제 21:05", 같은 해면 "12월 9일", 아니면 "2025년 12월 9일"이다.
    //  - 날짜만 견준다(시각은 보지 않는다). 그래서 어제 23:59도 "어제"다.
    [[nodiscard]] std::u8string recent_date_text(const std::tm& when, const std::tm& today);
    // 저장한 초(UNIX 시각)와 지금으로 위를 부른다. 0 이하면 "—"다(연 때를 모른다).
    [[nodiscard]] std::u8string recent_date_text(std::int64_t seconds, std::chrono::system_clock::time_point now);

    // width·height는 본문 자리(논리 픽셀)다. 최근 목록이 남는 높이만큼만 서고, 넘치면 목록 안에서 흐른다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_welcome_view(const app_state& state, float width, float height, std::chrono::system_clock::time_point now);
}
