#pragma once

// S7 설정 모달이다(SettingsV2 시안, docs/design.md "v0.2 화면 명세 ▸ 설정").
// **바꾸면 바로 적용하고 저장한다.** 초안·저장 단추가 없고 꼬리에는 "닫기" 하나다(Esc·바깥 누름도 닫기).
//  - 왼쪽은 범주 목록(설정 범주), 오른쪽은 한 줄로 흐르는 절 여섯(일반·표시·판정·규칙·예외·AI 보조·정보)이다.
//  - 범주를 누르면 그 절을 맨 위로 흘리고, 손으로 흘리면 맨 위에 걸친 절의 범주가 켜진다(`settings_view_state`).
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
