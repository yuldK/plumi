#pragma once

// 앱이 정의하는 element 종류(kind)다.
//
// 라이브러리는 element를 kind(정수)로만 가르고 값을 해석하지 않는다. 앱 kind는 `application_element_kind`로
// 라이브러리 대역 뒤에 짓는다. 같은 kind가 여럿이면 owner 문자열로 가른다 — 반복 항목은 값(상대 경로 키)으로 짓는다.
// UIA의 AutomationId는 `kind:owner`이고 kind 숫자는 luil이 kind를 더하면 밀리므로, 자동화는 owner만 본다.

#include "luil/ui/ui_element_id.h"

namespace wsc {
    inline constexpr luil::ui_element_kind kind_layout { luil::application_element_kind(0) };
    inline constexpr luil::ui_element_kind kind_label { luil::application_element_kind(1) };
    inline constexpr luil::ui_element_kind kind_button { luil::application_element_kind(2) };
    inline constexpr luil::ui_element_kind kind_panel { luil::application_element_kind(3) };
    // 직접 그리는 작은 표시(범례 칩, 글리프, 막대, 고정폭 상자)다.
    inline constexpr luil::ui_element_kind kind_mark { luil::application_element_kind(4) };
    // 산출물 표의 앱이 지은 칸이다.
    inline constexpr luil::ui_element_kind kind_cell { luil::application_element_kind(5) };
    inline constexpr luil::ui_element_kind kind_notice { luil::application_element_kind(6) };
    // 크기 지도(트리맵) 컨테이너와 그 칸이다. 칸의 owner는 노드의 상대 경로 키다("기타" 칸은 부모 키 + `|+`).
    inline constexpr luil::ui_element_kind kind_treemap { luil::application_element_kind(7) };
    inline constexpr luil::ui_element_kind kind_tile { luil::application_element_kind(8) };
    // 표 머리 막대의 검색 칸이다. 정책의 `text_target_of`가 이 kind를 `target_search`로 옮긴다.
    inline constexpr luil::ui_element_kind kind_search_input { luil::application_element_kind(9) };
    // 규칙·예외 관리의 글 칸이다(이름, 패턴, 메모, 기본 규칙 찾기). 정책이 각자의 대상(target_rules_*)으로 옮긴다.
    inline constexpr luil::ui_element_kind kind_rules_name { luil::application_element_kind(10) };
    inline constexpr luil::ui_element_kind kind_rules_pattern { luil::application_element_kind(11) };
    inline constexpr luil::ui_element_kind kind_rules_note { luil::application_element_kind(12) };
    inline constexpr luil::ui_element_kind kind_rules_search { luil::application_element_kind(13) };
    // 빠른 지정의 글 칸이다(조건 이름, 직접 입력 패턴, 예외 메모). 정책이 target_quick_*로 옮긴다.
    inline constexpr luil::ui_element_kind kind_quick_name { luil::application_element_kind(14) };
    inline constexpr luil::ui_element_kind kind_quick_pattern { luil::application_element_kind(15) };
    inline constexpr luil::ui_element_kind kind_quick_note { luil::application_element_kind(16) };
    // 사이드바의 "작업 영역 찾기" 칸이다. 정책이 target_sidebar_search로 옮긴다.
    inline constexpr luil::ui_element_kind kind_sidebar_search { luil::application_element_kind(17) };
    // 도움말 단축키 탭의 찾기 칸이다. 정책이 target_help_search로 옮긴다.
    inline constexpr luil::ui_element_kind kind_help_search { luil::application_element_kind(18) };
}
