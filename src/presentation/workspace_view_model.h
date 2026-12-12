#pragma once

// 스캔 결과·판정에서 화면이 읽을 값(표 행, 합계)을 짓는다. 스캔이 끝나거나 체크가 바뀔 때만 부른다 —
// make_frame은 진행 중 100ms마다 불리므로 거기서 노드를 훑지 않는다.

#include "domain/artifact_model.h"
#include "domain/scan_model.h"
#include "presentation/app_state.h"

#include "luil/ui/virtual_list_element.h"

#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    // 산출물 표의 행이다. 판정 순서(할당 크기 내림차순)를 따르고, 작업 영역 루트 자신의 판정은 넣지 않는다.
    [[nodiscard]] std::vector<artifact_row> build_artifact_rows(const scan_result& result, const classification& classes);

    // 표 모델이다. 행 키·글자 탐색 이름만 담는다(칸 글은 표가 행 키로 찾아 그린다).
    [[nodiscard]] std::vector<luil::virtual_list_item> build_row_items(const std::vector<artifact_row>& rows);

    // 처음 체크할 행의 키다(판정의 default_checked, 체크할 수 있는 행만).
    [[nodiscard]] std::set<std::u8string> default_checked_keys(const std::vector<artifact_row>& rows, const classification& classes);

    [[nodiscard]] workspace_totals compute_totals(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
    );

    // 키로 행을 찾는다. 없으면 nullptr다.
    [[nodiscard]] const artifact_row* find_row(const std::vector<artifact_row>& rows, std::u8string_view key);
}
