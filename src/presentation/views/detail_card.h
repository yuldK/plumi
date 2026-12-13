#pragma once

// 오른쪽 패널 위의 상세 카드다(docs/design.md, spec 4.3): 고른 노드의 이름·배지·경로(복사·탐색기에서 보기)·
// 할당 크기·파일·폴더·근거 목록·빠른 지정 단추(산출물로 지정…·예외로 지정…). 높이는 내용에 달려 있어 담는 쪽이 `height`를 그대로 쓴다.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>

namespace wsc {
    struct detail_card_view
    {
        std::unique_ptr<luil::ui_element> element {};
        // 논리 픽셀이다.
        float height { 0.0f };
    };

    // panel_width는 카드가 놓일 오른쪽 패널의 폭이다(논리 픽셀). 근거 상자가 이 폭에 맞춰 줄을 나눈다. 0이면 나누지 않는다.
    [[nodiscard]] detail_card_view build_detail_card(const app_state& state, float panel_width = 0.0f);
}
