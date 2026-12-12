#include "application/null_advisor.h"

#include <utility>

namespace wsc {
    std::u8string_view null_advisor::name() const
    {
        return u8"사용 안 함";
    }

    bool null_advisor::available() const
    {
        return false;
    }

    ai_request_estimate null_advisor::estimate(const std::span<const ai_candidate_summary>) const
    {
        return {};
    }

    void null_advisor::request(std::vector<ai_candidate_summary>, std::stop_token, std::function<void(ai_result)> done)
    {
        if (done == nullptr)
            return;
        done(ai_result { .ok = false, .items = {}, .error = u8"AI 보조를 쓰지 않습니다." });
    }
}
