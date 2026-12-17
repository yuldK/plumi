#pragma once

// 화면 아래 가운데의 알림(토스트) 쌓음이다(docs/design.md "토스트"). 폭 420, 요약 막대 위 12에 선다.
// 긴 글은 줄을 바꿔 세 줄까지 쓰고, 장 높이는 줄 수만큼이다(한 줄이면 40).
// 목록과 만료는 driver의 것이다. 여기는 상태의 알림을 luil 토스트로 옮기고 쌓을 자리를 고르기만 한다.

#include "presentation/app_state.h"

#include "luil/ui/toast_element.h"
#include "luil/ui/ui_element.h"

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace wsc {
    inline constexpr float toast_stack_width { 420.0f };
    // 요약 막대 위 틈이다.
    inline constexpr float toast_bottom_gap { 12.0f };
    inline constexpr std::size_t toast_stack_limit { 3 };
    // 알림 글의 줄 수 상한이다. 경로·까닭이 붙은 글이 한 줄을 넘으면 줄을 바꿔 끝(폴더 이름)까지 보이고,
    // 세 줄에도 넘치면 마지막 줄의 끝을 줄인다. 장 높이는 위아래 10 + 줄 19 × 줄 수다(luil `toast_element::height_for`).
    inline constexpr std::size_t toast_max_lines { 3 };

    // 지금 떠 있는 대화상자 때문에 그 알림의 동작(되돌리기 등)을 받지 않는가. driver가 누름을 거르고, 화면은 단추를 숨긴다 —
    // 눌러도 아무 일이 없는 단추를 세우지 않는다(luil toast_config에는 단추를 끈 모양이 없다). 대화상자를 닫으면 다시 선다.
    [[nodiscard]] bool toast_action_blocked(const app_state& state, toast_action action) noexcept;

    // 상태의 알림을 luil 설정으로 옮긴다. 가장 최근 것이 첫 장이다(아래 모서리 쌓음의 맨 아래). 글은 세 줄까지 바꾼다.
    //  - 대화상자 때문에 받지 않는 동작은 단추를 달지 않는다(`toast_action_blocked`). 단추가 있으면 글 자리가 좁아 줄 수가 달라진다.
    [[nodiscard]] std::vector<luil::toast_config> make_toast_configs(const app_state& state);

    // 쌓음을 세울 자리다. slot은 물리 픽셀, width는 알림 한 장의 논리 폭이다. count는 보일 장 수(최근 것부터)다.
    struct toast_placement
    {
        luil::rect_f slot {};
        luil::toast_corner corner { luil::toast_corner::bottom_left };
        std::size_t count { toast_stack_limit };
        float width { toast_stack_width };
    };

    // 알림 쌓음의 자리를 정한다(물리 픽셀). 대화상자가 떠 있으면 그 안의 컨트롤을 가리지 않는 자리를 고른다.
    // 장 높이는 장마다 잰다(`luil::toast_element::height_for`, 쌓음에 넘길 폭과 배율로). 장 수는 늘 최근 것부터의 앞쪽 묶음이다 —
    // 가장 최근 장이 들지 않는 자리에 옛 장만 세우지 않는다.
    //  1. 대화상자가 없거나, 평소 자리(요약 막대 위 12, 가운데)가 대화상자와 겹치지 않으면 평소 자리다. 본문(메뉴 막대 아래)에
    //     드는 장만 쌓는다.
    //  2. 대화상자 아래 띠(창 아래 8까지)에 한 장이라도 들면 거기다. 들어가는 만큼만 쌓는다.
    //  3. 대화상자 위 띠(caption 아래 8부터)에 들면 거기다. 최근 것이 위다.
    //  4. 둘 다 모자라면(큰 대화상자, 작은 창) 대화상자 안에서 컨트롤·글이 없는 가로 띠를 아래에서부터 찾아 최근 한 장만
    //     세운다(설정의 아래 줄이면 안내 글과 [닫기] 사이). 폭은 그 틈에 맞추되 280보다 좁아지지 않는다. 좁아진 폭에서 줄이
    //     늘면 늘어난 높이로 장애물을 다시 본다.
    //  5. 그런 틈도 없으면 세우지 않는다(count 0). 대화상자를 닫으면 남은 알림이 다시 선다.
    // dialogs는 arrange를 마친 대화상자(`modal_host_element`)다. 마지막 자식이 대화상자 몸이다. toasts는 `make_toast_configs`의 것이다.
    [[nodiscard]] toast_placement place_toasts(
        std::span<const luil::ui_element* const> dialogs
        , const luil::rect_f& window
        , float content_top
        , float modal_top
        , float default_bottom
        , float scale
        , std::span<const luil::toast_config> toasts
    );

    // 자리를 고를 때 잰 설정(`make_toast_configs`) 그대로 쌓음을 짓는다. 같은 설정이어야 쌓음이 잰 높이대로 선다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_toast_stack(std::vector<luil::toast_config> toasts, const toast_placement& placement);
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_toast_stack(const app_state& state, const toast_placement& placement = {});

    // 묶음 체크가 건너뛴 행의 알림 글이다. 단추 [보기]와 함께 한 줄에 든다.
    [[nodiscard]] std::u8string held_back_toast_text(std::size_t count, bool manual_only = false);
}
