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

    // 판정 방식 탭의 문장이다. 코드와 맞춰 본 글이다(보고서의 대조표). 테스트가 화면에 같은 글이 서는지 본다.
    inline constexpr std::u8string_view help_grades_note { u8"다른 저장소에 속한 후보와 손으로 쓴 파일이 의심되는 후보는 처음에 체크하지 않습니다. 산출물 조건이 잡은 곳은 조건에 적은 등급과 처음 체크를 따르되, 이 두 경우는 똑같이 체크하지 않고 다시 받기(R2)는 설정을 켜기 전에는 체크하지 않습니다." };
    inline constexpr std::u8string_view help_costs_note { u8"다시 받기(R2) 폴더(*-prep)는 크기 지도에서 의존성 색(파랑)입니다. 빌드 트리 안의 _deps · vcpkg_installed는 그 트리의 색으로 칠하고 근거에 “다시 받아야 하는 의존성”을 적습니다. R2이거나 R2를 품은 항목은 설정을 켜기 전에는 처음에 체크하지 않고, 확인 대화상자가 따로 적습니다." };

    // width·height는 모달이 덮을 자리의 크기(논리 픽셀)다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_help_dialog(const app_state& state, float width, float height);
}
