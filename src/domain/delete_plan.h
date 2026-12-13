#pragma once

// 삭제 계획과 삭제 결과의 값 타입이다. 표준 라이브러리만 쓴다.
//
// 계획(무엇을 지울지)과 실행(휴지통으로 보내기)을 나눈다. 계획은 순수 함수라 가짜 스캔 결과로 검사할 수 있고,
// 확인 대화상자가 실행 전에 같은 목록을 그대로 보일 수 있다. HRESULT·DWORD는 정수로 담는다.

#include "domain/artifact_model.h"
#include "domain/scan_model.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    struct delete_item
    {
        // 절대 경로다(`\\?\` 접두 없이). 셸에 그대로 넘긴다.
        std::wstring path {};
        node_index node { no_node };
        std::uint64_t allocated_bytes { 0 };
        std::u8string rule_id {};
        // 삭제 직전 재검증에 쓰는 마커 파일의 절대 경로다(빌드 트리면 CMakeCache.txt). 없으면 빈 값이다.
        std::wstring expected_marker {};
    };

    struct delete_plan
    {
        std::vector<delete_item> items {};
        std::uint64_t total_bytes { 0 };
        // 항목을 하나라도 낸 판정 가운데 다시 받아야 하는 것(R2 또는 하위에 R2 포함)의 수다. 확인 대화상자의 경고에 쓴다.
        std::uint32_t redownload_count { 0 };
        // 항목을 하나라도 낸 판정 가운데 다른 저장소 소속 빌드 트리의 수다.
        std::uint32_t foreign_repository_count { 0 };
    };

    // 체크된 verdict 인덱스 목록으로 계획을 만든다.
    // unit == split이면 split_units 각각을, none이면 아무것도 넣지 않는다. 보호(P) 판정은 넣지 않는다.
    // 절대 대상이 아닌 경로(드라이브 루트, 작업 영역 루트와 그 조상, 작업 영역 밖, .git과 그 안, 사용자 프로필 루트)와
    // 폴더 열기에서 찾은 작업 영역 루트(classes.workspaces)와 그 조상,
    // 재분석 지점·바로 아래 .git이 있는 노드는 걸러 낸다. 겹치는 항목은 바깥 것만 남긴다.
    // verdict.expected_marker는 루트 기준 상대 경로로 읽는다. 풀어 낸 마커가 판정 노드 아래가 아니면 그 판정은 넣지 않는다.
    [[nodiscard]] delete_plan make_delete_plan(
        const scan_result& result
        , const classification& classes
        , const std::vector<std::size_t>& checked_verdicts
    );

    enum class delete_outcome : std::uint8_t
    {
        recycled,
        // 휴지통 대신 영구 삭제되었다(휴지통 용량 초과 등). 되돌릴 수 없으므로 결과 화면에 따로 보인다.
        permanent_fallback,
        failed,
        skipped_revalidation,
        cancelled,
    };

    struct delete_report_item
    {
        delete_item item {};
        delete_outcome outcome { delete_outcome::failed };
        std::int32_t hresult { 0 };
        std::uint32_t win32_error { 0 };
        // 사람이 읽는 사유다. 한국어 합니다체.
        std::u8string message {};
    };

    // 삭제 스레드가 쓰고 logic 스레드가 tick에서 읽는다. 잠금 없이 읽도록 원자 값만 둔다.
    class delete_progress
    {
    public:
        void set_total(std::uint32_t total);
        void complete_one();
        [[nodiscard]] std::uint32_t completed() const;
        [[nodiscard]] std::uint32_t total() const;

    private:
        std::atomic<std::uint32_t> completed_ { 0 };
        std::atomic<std::uint32_t> total_ { 0 };
    };

    // 결과 화면과 로그에 쓰는 짧은 이름이다.
    [[nodiscard]] std::u8string_view delete_outcome_name(delete_outcome value) noexcept;
}
