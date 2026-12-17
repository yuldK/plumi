#pragma once

// 창 caption의 값이다. 창(`window_config.caption`)과 tree의 `caption_element`가 같은 함수로 짓는다 —
// 치수·창 단추가 같아야 비클라이언트 판정과 그림이 맞는다. 제목은 상태를 따라 frame마다 바뀐다.

#include "presentation/app_state.h"

#include "luil/ui/caption_element.h"
#include "luil/ui/root_element.h"

namespace wsc {
    [[nodiscard]] luil::caption_config make_app_caption();

    // 제목 표시줄과 그 위의 그림을 놓고 본문이 시작할 높이(물리 픽셀)를 돌려준다.
    [[nodiscard]] float add_app_caption(luil::root_element& root, const app_state& state, float width, float scale);
}
