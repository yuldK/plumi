#pragma once

// 화면 아래 가운데의 알림(토스트) 쌓음이다(docs/design.md "토스트"). 폭 420, 요약 막대 위 12에 선다.
// 목록과 만료는 driver의 것이다. 여기는 상태의 알림을 luil 토스트로 옮기기만 한다.

#include "presentation/app_state.h"

#include "luil/ui/toast_element.h"
#include "luil/ui/ui_element.h"

#include <memory>

namespace wsc {
    inline constexpr float toast_stack_width { 420.0f };
    // 요약 막대 위 틈이다.
    inline constexpr float toast_bottom_gap { 12.0f };
    inline constexpr std::size_t toast_stack_limit { 3 };

    // 세 장이 쌓일 때의 높이다(논리 픽셀). driver가 이 높이로 자리를 잡는다.
    [[nodiscard]] constexpr float toast_stack_height() noexcept
    {
        return luil::toast_height * static_cast<float>(toast_stack_limit) + 8.0f * static_cast<float>(toast_stack_limit - 1);
    }

    [[nodiscard]] std::unique_ptr<luil::ui_element> build_toast_stack(const app_state& state);
}
