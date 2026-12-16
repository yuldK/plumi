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
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    // 항목을 옮기기 직전에 저장된 보호 설정을 대조한다. 실패하면 사유를 쓰고 남은 작업을 막는다.
    using delete_protection_check = std::function<bool(std::u8string&)>;

    struct delete_item
    {
        // 절대 경로다(`\\?\` 접두 없이). 셸에 그대로 넘긴다.
        std::wstring path {};
        node_index node { no_node };
        std::uint64_t allocated_bytes { 0 };
        std::u8string rule_id {};
        // 삭제 직전 재검증에 쓰는 마커 파일의 절대 경로다(빌드 트리면 CMakeCache.txt). 없으면 빈 값이다.
        std::wstring expected_marker {};
        // 분할 단위 밖의 마커도 스캔 때의 크기·수정 시각과 대조한다.
        node_index marker_node { no_node };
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
    // 보호(P) 판정 노드 자신과 그 노드를 품은 단위와 예외(EX-*)·.git(PR-01)·링크(PR-05) 판정 노드 아래의 단위도 걸러 낸다. 분류기가 이미
    // 피해서 나누므로 정상이면 걸리지 않는다 — 판정과 계획 사이의 계약이 어긋나도 보호가 휴지통으로 가지 않게 하는 마지막 막이다.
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

    // 재검증에서 건너뛴 까닭이다(outcome == skipped_revalidation일 때만 none이 아니다). 화면은 글(message)이 아니라 이 값으로
    // 가른다. 로그(delete_log)에는 delete_skip_reason_key의 ASCII 이름으로 남는다. 값을 더할 때는 끝에 붙이고 이름을 새로 준다.
    enum class delete_skip_reason : std::uint8_t
    {
        none,
        // 대상이 없다(이미 지웠거나 옮겼다).
        missing,
        // 대상이나 경로 중간이 재분석 지점(정션·심볼릭 링크)이다. 실제 경로가 계획과 다른 것도 여기다.
        reparse_point,
        // 실제 경로가 작업 영역 밖이다.
        outside_workspace,
        // 계획에 적은 마커(CMakeCache.txt)가 없다.
        marker_missing,
        // 대상 아래에 .git이 생겼다(다른 저장소가 되었다).
        git_appeared,
        // 폴더↔파일로 종류가 바뀌었다.
        kind_changed,
        // 스캔 뒤 새로 생긴 항목이 있다. detail이 대상 아래의 상대 경로다.
        new_child,
        // 그 밖(경로 형식, 작업 영역 루트·드라이브 상태, 속성·경로를 읽지 못함, 사용자 프로필 등).
        other,
        // 스캔 뒤 파일의 크기나 최종 수정 시각이 바뀌었다.
        file_changed,
        // 경로는 같지만 스캔한 작업 영역과 다른 폴더다.
        workspace_changed,
        // 저장된 규칙·예외 등이 달라졌거나 일치하는지 확인할 수 없다.
        protection_unverified,
    };

    // 로그에 쓰는 ASCII 이름이다("missing", "new_child" …). none은 빈 값이다.
    [[nodiscard]] std::string_view delete_skip_reason_key(delete_skip_reason value) noexcept;

    // 로그의 이름을 되읽는다. 빈 값은 none, 모르는 이름은 other다 — 새 판의 로그를 옛 판이 읽어도 건너뛴 것은 건너뛴 것이다.
    [[nodiscard]] delete_skip_reason parse_delete_skip_reason(std::string_view key) noexcept;

    // 다시 스캔하면 풀릴 수 있는 까닭인지다(없어짐·재분석 지점·마커 없음·.git 생김·종류 바뀜·새 항목·파일 변경·작업 영역 변경). 참이면 결과 화면이
    // "다시 스캔" 단추를 보인다. 작업 영역 밖·그 밖은 다시 스캔해도 같은 결과라 거짓이다.
    [[nodiscard]] bool rescan_resolves(delete_skip_reason value) noexcept;

    struct delete_report_item
    {
        delete_item item {};
        delete_outcome outcome { delete_outcome::failed };
        std::int32_t hresult { 0 };
        std::uint32_t win32_error { 0 };
        // 사람이 읽는 사유다. 한국어 합니다체. 화면 분기에는 쓰지 않는다(skip_reason을 쓴다).
        std::u8string message {};
        delete_skip_reason skip_reason { delete_skip_reason::none };
        // skip_reason의 덧붙임 값이다. new_child·file_changed면 해당 파일의 상대 경로, 그 밖에는 비거나 관련 경로다.
        std::wstring skip_detail {};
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
