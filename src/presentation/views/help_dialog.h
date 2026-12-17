#pragma once

// 도움말 모달이다(시안 HelpShortcuts·HelpShortcutsLight·HelpJudgment·HelpAbout, design.md "도움말").
//
// 탭 셋(단축키 · 판정 방식 · 정보)과 꼬리("닫기" 하나)다. 읽는 화면이라 확정할 것이 없다. 화면은 `app_state::help`만 읽고
// 조작은 help_* intent로 driver에 넘긴다. 단축키 줄은 명령 표에서 짓는다(help_content).

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>
#include <string_view>

namespace wsc {
    // 자동화와 초점 요청이 쓰는 owner다(design.md "접근 이름과 owner").
    inline constexpr std::u8string_view help_dialog_owner { u8"help" };
    inline constexpr std::u8string_view help_search_owner { u8"help-keys-search" };

    // width·height는 모달이 덮을 자리의 크기(논리 픽셀)다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_help_dialog(const app_state& state, float width, float height);
}
