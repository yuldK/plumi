#pragma once

// 설정은 값을 바꾸면 바로 적용하고 저장한다. Esc·바깥 누름·닫기 단추로 닫는다.
//  - 왼쪽에서 범주를 선택하면 오른쪽에 해당 설정 페이지만 표시한다. 각 페이지의 스크롤 위치는 닫을 때까지 유지한다.
//  - 값은 `app_state::settings`를 그대로 그린다. 조작은 `settings_*_intent`로만 driver에 닿는다.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>
#include <string>
#include <string_view>

namespace wsc {
    // width·height는 모달이 덮을 자리의 크기(논리 픽셀)다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_settings_dialog(const app_state& state, float width, float height);

    // 설정 파일 줄에 보일 경로다. %LOCALAPPDATA% 아래면 그 부분을 환경 변수 이름으로 줄인다(시안의 글).
    [[nodiscard]] std::u8string settings_display_path(std::u8string_view path, std::u8string_view local_app_data);

    // 이 PC의 %LOCALAPPDATA%로 줄인 경로다(설정 ▸ 일반과 도움말 ▸ 정보의 설정 파일·로그 폴더 줄).
    [[nodiscard]] std::u8string local_display_path(std::u8string_view path);

    // 최근 목록 줄의 설명이다("7곳을 기억하고 있습니다. 고정한 2곳은 비워도 남습니다.").
    [[nodiscard]] std::u8string recents_description(const saved_settings& settings);
}
