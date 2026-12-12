#pragma once

// 오른쪽 패널 위의 상세 카드다(docs/design.md, spec 4.3): 고른 노드의 이름·배지·경로(복사·탐색기에서 보기)·
// 할당 크기·파일·폴더·근거 목록. 높이는 내용에 달려 있어 담는 쪽이 `height`를 그대로 쓴다.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <cstdint>
#include <memory>

namespace wsc {
    // 탐색기에서 보기 명령이다(app_ui_command). UI thread의 delegate가 받아 셸을 부른다.
    inline constexpr std::uint32_t reveal_command { 1 };

    struct detail_card_view
    {
        std::unique_ptr<luil::ui_element> element {};
        // 논리 픽셀이다.
        float height { 0.0f };
    };

    [[nodiscard]] detail_card_view build_detail_card(const app_state& state);
}
