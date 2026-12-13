#pragma once

// 빠른 지정 대화상자다(시안 QuickRule, design.md "빠른 지정"). "산출물로 지정"과 "예외로 지정" 두 얼굴이 있다.
//
// 대상 상자, 선택지(이 폴더만 · 같은 이름 모두 · 직접 입력), 조건이면 이름·등급·비용·적용 범위·처음 체크, 예외면 적용 범위·메모·안내 상자,
// 미리 보기 줄, 꼬리(자세히 편집… · 취소 · 기본 단추)다. 화면은 `app_state::quick`만 읽고 조작은 quick_rule_* intent로 넘긴다.

#include "presentation/app_state.h"

#include "luil/app/app_host.h"
#include "luil/ui/ui_element.h"
#include "luil/ui/ui_tree.h"

#include <memory>
#include <string_view>
#include <vector>

namespace wsc {
    // 자동화와 초점 요청이 쓰는 owner다.
    inline constexpr std::u8string_view quick_rule_dialog_owner { u8"quick-rule" };
    inline constexpr std::u8string_view quick_name_owner { u8"quick-name" };
    inline constexpr std::u8string_view quick_pattern_owner { u8"quick-pattern" };
    inline constexpr std::u8string_view quick_note_owner { u8"quick-note" };

    // width·height는 모달이 덮을 자리의 크기(논리 픽셀)다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_quick_rule_dialog(const app_state& state, float width, float height);

    // 창을 닫으려 할 때 쓴 글이 있으면 띄우는 "쓴 내용을 저장할까요?"다. 묻지 않을 때는 nullptr다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_quick_close_confirm(const app_state& state);

    // 직접 입력의 "맞출 것" 드롭다운 popup이다. 자리를 잡은 tree에서 칸의 자리를 읽는다(물리 픽셀).
    [[nodiscard]] std::vector<luil::ui_popup> build_quick_rule_popups(const app_state& state, const luil::ui_tree& tree, float scale, luil::rect_f client);
}
