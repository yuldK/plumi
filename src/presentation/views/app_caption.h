#pragma once

// 창 caption의 값이다. 창(`window_config.caption`)과 tree의 `caption_element`가 같은 함수로 짓는다 —
// 치수·창 단추가 같아야 비클라이언트 판정과 그림이 맞는다. 제목은 상태를 따라 frame마다 바뀐다.

#include "presentation/app_state.h"

#include "luil/ui/caption_element.h"

#include <memory>

namespace wsc {
    // state가 nullptr이면 시작 전(작업 영역 없음)의 값이다.
    [[nodiscard]] luil::caption_config make_app_caption(const app_state* state);
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_caption_icon(const luil::caption_config& caption, float scale);
}
