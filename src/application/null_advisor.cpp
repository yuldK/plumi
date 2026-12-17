#include "application/null_advisor.h"

#include "domain/text_catalog.h"

#include <utility>

namespace wsc {
    std::u8string_view null_advisor::name() const
    {
        return tr(u8"domain.ai.disabled");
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
        done(ai_result { .ok = false, .items = {}, .error = tr(u8"domain.ai.not_enabled") });
    }
}
