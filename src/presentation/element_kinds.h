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
}
