#pragma once

// S7 설정 모달이다(Settings 시안). 판정(검토 M·다시 받기 R2를 처음부터 고르기), 모양(테마), AI 보조(자리만), 정보(판).
// 고치는 값은 초안(`app_state::settings_draft`)에 들고 "저장"에서만 적용한다. "취소"·Esc·바깥 누름은 초안을 버린다.
// v0.1은 메모리에만 둔다.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>

namespace wsc {
    // width·height는 모달이 덮을 자리의 크기(논리 픽셀)다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_settings_dialog(const app_state& state, float width, float height);
}
