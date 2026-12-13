#pragma once

// 스캔 결과·판정에서 화면이 읽을 값(표 행, 합계)을 짓는다. 스캔이 끝나거나 체크가 바뀔 때만 부른다 —
// make_frame은 진행 중 100ms마다 불리므로 거기서 노드를 훑지 않는다.

#include "domain/artifact_model.h"
#include "domain/scan_model.h"
#include "presentation/app_state.h"

#include "luil/ui/virtual_list_element.h"

#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    // 크기 기준(보기 ▸ 크기 기준)에 맞는 노드 크기다.
    [[nodiscard]] constexpr std::uint64_t node_bytes(const scan_node& node, const size_basis basis) noexcept
    {
        return basis == size_basis::logical ? node.logical_bytes : node.allocated_bytes;
    }

    // 산출물 표의 행이다. 판정 순서(할당 크기 내림차순)를 따르고, 작업 영역 루트 자신의 판정은 넣지 않는다.
    [[nodiscard]] std::vector<artifact_row> build_artifact_rows(const scan_result& result, const classification& classes, size_basis basis = size_basis::allocated);

    // 표 모델이다. 행 키·글자 탐색 이름만 담는다(칸 글은 표가 행 키로 찾아 그린다).
    [[nodiscard]] std::vector<luil::virtual_list_item> build_row_items(const std::vector<artifact_row>& rows);

    // 처음 체크할 행의 키다(판정의 default_checked, 체크할 수 있는 행만).
    [[nodiscard]] std::set<std::u8string> default_checked_keys(const std::vector<artifact_row>& rows, const classification& classes);

    [[nodiscard]] workspace_totals compute_totals(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , size_basis basis = size_basis::allocated
    );

    // 키로 행을 찾는다. 없으면 nullptr다.
    [[nodiscard]] const artifact_row* find_row(const std::vector<artifact_row>& rows, std::u8string_view key);

    // 표 검색 칸의 지금 질의다(IME 조합 중이면 보이는 글).
    [[nodiscard]] std::u8string search_query(const app_state& state);

    // 행이 검색어와 맞는가. 이름·경로 부분 일치이고 ASCII 대소문자를 가리지 않는다. 빈 질의는 모두 맞는다.
    [[nodiscard]] bool row_matches_search(const artifact_row& row, std::u8string_view query);

    // 행이 표에 보이는가(검색 · 분류 강조 · 보호 행 숨기기). 걸러서 숨은 행의 체크는 그대로 남는다.
    [[nodiscard]] bool row_visible(const app_state& state, const artifact_row& row);

    // 표에 보일 행을 거르고 정렬한다. 정렬은 settings.sort_column·sort_descending이고, 체크할 수 없는 행은 정렬과 상관없이 아래 묶음이다.
    [[nodiscard]] std::vector<luil::virtual_list_item> build_visible_items(const app_state& state);

    // 다시 판정한 뒤의 체크다(판정만 다시 하기, docs/design.md "기본 규칙 켜고 끄기").
    //  - 판정(rule_id · 삭제 단위 · 나눠 지울 단위)이 그대로이고 사용자가 손으로 바꾼 행(manual)은 지금 체크를 지킨다.
    //  - 판정이 바뀌었거나 새로 생긴 행, 그리고 손대지 않은 행은 새 판정의 기본 체크를 따른다. 기본 체크 설정(검토 M·다시 받기 R2)을
    //    바꾼 경우가 이것이다 — 손대지 않은 행은 새 기본값으로 바뀐다.
    //  - 판정이 바뀐 행은 손으로 바꾼 표시도 지운다. 체크할 수 없게 된 행과 사라진 행은 체크와 표시가 함께 빠진다.
    struct carried_checks
    {
        std::set<std::u8string> checked {};
        std::set<std::u8string> manual {};
    };

    [[nodiscard]] carried_checks carry_checks(
        const std::vector<artifact_row>& before_rows
        , const classification& before
        , const std::set<std::u8string>& checked
        , const std::set<std::u8string>& manual
        , const std::vector<artifact_row>& after_rows
        , const classification& after
    );
}
