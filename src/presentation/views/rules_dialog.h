#pragma once

// S10 규칙·예외 관리 모달이다(시안 Rules·RulesLight·RulesExclusions·RulesBuiltin, design.md "규칙·예외 관리").
//
// 탭 셋(정리 조건 · 예외 폴더 · 기본 규칙)과 꼬리(상태 글, 취소, 저장)다. 조건·예외 탭은 목록 │ 편집 폼 │ 미리 보기 3열이고,
// 기본 규칙 탭은 도메인 카탈로그를 표로 보여 준다. 화면은 `app_state::rules`(사본)만 읽고 조작은 rules_* intent로 driver에 넘긴다.

#include "presentation/app_state.h"

#include "luil/app/app_host.h"
#include "luil/ui/ui_element.h"
#include "luil/ui/ui_tree.h"

#include <memory>
#include <string_view>
#include <vector>

namespace wsc {
    // 자동화와 초점 요청이 쓰는 owner다.
    inline constexpr std::u8string_view rules_dialog_owner { u8"rules" };
    inline constexpr std::u8string_view rules_pattern_owner { u8"rules-pattern" };
    inline constexpr std::u8string_view rules_list_owner { u8"rules-list" };
    inline constexpr std::u8string_view rules_exclusion_list_owner { u8"rules-exclusion-list" };
    inline constexpr std::u8string_view rules_builtin_table_owner { u8"rules-builtin" };

    // width·height는 모달이 덮을 자리의 크기(논리 픽셀)다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_rules_dialog(const app_state& state, float width, float height);

    // 바꾼 것이 있는데 닫으려 할 때 묻는 상자다("바꾼 내용을 저장할까요?"). 물을 때가 아니면 nullptr이다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_rules_close_confirm(const app_state& state);

    // 분류 드롭다운과 "예외 추가" 메뉴의 popup이다. 자리를 잡은 tree에서 칸의 자리를 읽는다(물리 픽셀).
    [[nodiscard]] std::vector<luil::ui_popup> build_rules_popups(const app_state& state, const luil::ui_tree& tree, float scale, luil::rect_f client);
}
