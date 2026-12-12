#pragma once

// S5 정리 결과다(Result 시안): 탐색 막대 아래 정보 막대 하나와 오른쪽 패널의 결과 카드.
// 카드는 항목별 결과(이동·영구 삭제·실패·건너뜀·취소)와 실패 사유, 영구 삭제로 바뀐 항목 안내, "닫기"를 보인다.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>

namespace wsc {
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_result_card(const app_state& state);

    // 결과 정보 막대의 내용이다. 닫으면 결과 카드도 함께 닫힌다(key "delete-result").
    [[nodiscard]] workspace_notice make_result_notice(const delete_result_view& result);

    inline constexpr std::u8string_view result_notice_key { u8"delete-result" };
}
