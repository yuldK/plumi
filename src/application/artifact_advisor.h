#pragma once

// AI 보조 판정의 포트다(spec 7.5). v0.1은 인터페이스와 아무 일도 하지 않는 `null_advisor`만 둔다.
//
// AI는 제안만 하고 결정하지 않는다(spec 8.4). 그래서 이 포트는 판정을 바꾸는 함수가 아니라
// 요약 묶음을 받아 의견을 돌려주는 함수 하나뿐이다. 적용(거부권, 등급 제한, 기본 해제)은 부르는 쪽 규칙이다.
// 파일 내용·절대 경로·사용자명은 요약에 담지 않는다 — 요약 형식 자체가 그것을 담을 칸을 두지 않는다.

#include "domain/artifact_model.h"

#include <cstdint>
#include <functional>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wsc {
    struct ai_candidate_summary
    {
        // 요청 안에서만 쓰는 불투명 id다. 응답의 id가 요청에 없으면 버린다.
        std::u8string id {};
        // 루트 기준 상대 경로다. 절대 경로·사용자명은 넣지 않는다.
        std::u8string relative_path {};
        std::uint64_t bytes { 0 };
        std::uint32_t file_count { 0 };
        std::uint32_t dir_count { 0 };
        std::uint32_t age_days { 0 };
        // 최대 40개다. 잘렸으면 truncated가 참이다.
        std::vector<std::u8string> child_names {};
        bool truncated { false };
        // 확장자와 그 바이트 수, 상위 10개다.
        std::vector<std::pair<std::u8string, std::uint64_t>> extension_histogram {};
        // 마커 파일 이름만 넣는다. 내용은 넣지 않는다.
        std::vector<std::u8string> present_markers {};
        std::u8string_view rule_id {};
        confidence rule_grade { confidence::needs_ai };
    };

    struct ai_item_verdict
    {
        enum class kind : std::uint8_t
        {
            artifact,
            source,
            dependency,
            unknown,
        };

        std::u8string id {};
        kind verdict { kind::unknown };
        // 0~1이다. 받는 쪽이 범위를 다시 본다.
        float confidence_level { 0.0f };
        std::u8string reason {};
        // 입력에 있던 이름만 허용한다.
        std::vector<std::u8string> evidence {};
    };

    struct ai_request_estimate
    {
        std::uint32_t items { 0 };
        std::uint32_t input_tokens { 0 };
        double usd_upper_bound { 0.0 };
    };

    // C++20이라 std::expected(C++23)를 쓰지 않는다.
    struct ai_result
    {
        bool ok { false };
        // ok일 때의 의견이다.
        std::vector<ai_item_verdict> items {};
        // 실패일 때의 사유다("AI 판정 실패" 표시에 쓴다).
        std::u8string error {};
    };

    class artifact_advisor
    {
    public:
        artifact_advisor() = default;
        artifact_advisor(const artifact_advisor&) = delete;
        artifact_advisor(artifact_advisor&&) = delete;
        artifact_advisor& operator=(const artifact_advisor&) = delete;
        artifact_advisor& operator=(artifact_advisor&&) = delete;
        virtual ~artifact_advisor() = default;

        // 설정 화면에 보이는 이름이다("사용 안 함", "Anthropic API", "Claude Code CLI").
        [[nodiscard]] virtual std::u8string_view name() const = 0;
        // 키가 있는지, CLI가 깔렸는지 같은 쓸 수 있음이다.
        [[nodiscard]] virtual bool available() const = 0;
        [[nodiscard]] virtual ai_request_estimate estimate(std::span<const ai_candidate_summary> batch) const = 0;
        // 작업 스레드에서 부른다. 결과는 done 한 번으로 온다(성공이면 items, 실패면 error). stop으로 취소한다.
        virtual void request(std::vector<ai_candidate_summary> batch, std::stop_token stop, std::function<void(ai_result)> done) = 0;
    };
}
