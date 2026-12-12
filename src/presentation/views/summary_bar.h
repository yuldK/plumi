#pragma once

// 요약 막대다(높이 40): 전체·산출물·선택 크기와 개수, 선택 비율 막대, "휴지통으로 이동…" 위험 단추.
// 스캔 중에는 수치 자리에 "—"를 둔다.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>

namespace wsc {
    inline constexpr float summary_bar_height { 40.0f };

    [[nodiscard]] std::unique_ptr<luil::ui_element> build_summary_bar(const app_state& state);
}
