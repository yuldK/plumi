#pragma once

// AI 보조를 쓰지 않을 때의 advisor다. v0.1의 유일한 구현이다.
//
// 아무것도 보내지 않고 언제나 "쓸 수 없음"으로 답한다. 부르는 쪽이 advisor가 없을 때를 따로 가르지 않게 하려고 둔다.

#include "application/artifact_advisor.h"

namespace wsc {
    class null_advisor final : public artifact_advisor
    {
    public:
        [[nodiscard]] std::u8string_view name() const override;
        [[nodiscard]] bool available() const override;
        [[nodiscard]] ai_request_estimate estimate(std::span<const ai_candidate_summary> batch) const override;
        // done을 곧바로 실패로 부른다. 네트워크도 프로세스도 쓰지 않는다.
        void request(std::vector<ai_candidate_summary> batch, std::stop_token stop, std::function<void(ai_result)> done) override;
    };
}
