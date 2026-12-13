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
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    enum class delete_item_kind : std::uint8_t
    {
        unknown,
        file,
        directory,
    };

    struct delete_item
    {
        // 절대 경로다(`\\?\` 접두 없이). 셸에 그대로 넘긴다.
        std::wstring path {};
        node_index node { no_node };
        std::uint64_t allocated_bytes { 0 };
        std::u8string rule_id {};
        // 삭제 직전 재검증에 쓰는 마커 파일의 절대 경로다(빌드 트리면 CMakeCache.txt). 없으면 빈 값이다.
        std::wstring expected_marker {};
        // 스캔 때의 종류다. 삭제 직전에 폴더↔파일로 바뀌었으면 건너뛴다. unknown(손으로 만든 항목)이면 보지 않는다.
        delete_item_kind expected_kind { delete_item_kind::unknown };
        // 패턴·짐작으로만 잡은 폴더(needs_child_check — 산출물 조건 US-*, 짐작 판정 CM-06·CM-07)는 스캔 때 바로 아래 이름을 들고 간다.
        // 삭제 직전에 이 목록에 없던 이름이 보이면 스캔 뒤 다른 내용으로 바뀐 것으로 보고 건너뛴다(find_unexpected_child).
        // 사라진 이름은 괜찮다. 이름 규칙(VS-03·VS-07 같은 것)은 들고 가지 않는다 — 도구가 늘 새 파일을 쓰는 자리다.
        bool verify_children { false };
        std::vector<std::wstring> expected_children {};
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
    // 보호(P) 판정 노드를 품은 단위와 예외(EX-*)·.git(PR-01)·링크(PR-05) 판정 노드 아래의 단위도 걸러 낸다. 분류기가 이미
    // 피해서 나누므로 정상이면 걸리지 않는다 — 판정과 계획 사이의 계약이 어긋나도 보호가 휴지통으로 가지 않게 하는 마지막 막이다.
    // verdict.expected_marker는 루트 기준 상대 경로로 읽는다. 풀어 낸 마커가 판정 노드 아래가 아니면 그 판정은 넣지 않는다.
    [[nodiscard]] delete_plan make_delete_plan(
        const scan_result& result
        , const classification& classes
        , const std::vector<std::size_t>& checked_verdicts
    );

    // 삭제 직전 바로 아래 이름 대조(verify_children)를 할 판정인지다. 마커가 없는 폴더 단위에만 쓴다.
    // 산출물 조건(US-*)과 user_rule_overrides_builtin이 참인 짐작 판정(CM-06·CM-07)만 참이다.
    [[nodiscard]] bool needs_child_check(std::u8string_view rule_id) noexcept;

    // 삭제 직전에 읽은 바로 아래 이름 가운데 스캔 때 없던 첫 이름을 돌려준다. 대소문자를 가리지 않는다.
    // item.verify_children가 거짓이면 늘 nullopt다.
    [[nodiscard]] std::optional<std::wstring> find_unexpected_child(const delete_item& item, const std::vector<std::wstring>& current_children);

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
        // 바로 아래에 .git이 생겼다(다른 저장소가 되었다).
        git_appeared,
        // 폴더↔파일로 종류가 바뀌었다.
        kind_changed,
        // 스캔 뒤 새로 생긴 바로 아래 이름이 있다(verify_children). detail이 그 이름이다.
        new_child,
        // 그 밖(경로 형식, 작업 영역 루트·드라이브 상태, 속성·경로를 읽지 못함, 사용자 프로필 등).
        other,
    };

    // 로그에 쓰는 ASCII 이름이다("missing", "new_child" …). none은 빈 값이다.
    [[nodiscard]] std::string_view delete_skip_reason_key(delete_skip_reason value) noexcept;

    // 로그의 이름을 되읽는다. 빈 값은 none, 모르는 이름은 other다 — 새 판의 로그를 옛 판이 읽어도 건너뛴 것은 건너뛴 것이다.
    [[nodiscard]] delete_skip_reason parse_delete_skip_reason(std::string_view key) noexcept;

    // 다시 스캔하면 풀릴 수 있는 까닭인지다(없어짐·재분석 지점·마커 없음·.git 생김·종류 바뀜·새 항목). 참이면 결과 화면이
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
        // skip_reason의 덧붙임 값이다. new_child면 새로 생긴 이름, 그 밖에는 비거나 관련 경로다.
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
