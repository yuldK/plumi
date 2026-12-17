#pragma once

// 스캔 결과·판정에서 화면이 읽을 값(표 행, 합계)을 짓는다. 스캔이 끝나거나 체크가 바뀔 때만 부른다 —
// make_frame은 진행 중 100ms마다 불리므로 거기서 노드를 훑지 않는다.

#include "domain/artifact_model.h"
#include "domain/delete_plan.h"
#include "domain/scan_model.h"
#include "presentation/app_state.h"

#include "luil/ui/check_element.h"
#include "luil/ui/virtual_list_element.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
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
    [[nodiscard]] std::vector<artifact_row> build_artifact_rows(
        const scan_result& result
        , const classification& classes
        , size_basis basis = size_basis::allocated
        , const std::set<std::u8string>& retired = {}
    );

    // 표 모델이다. 행 키·글자 탐색 이름만 담는다(칸 글은 표가 행 키로 찾아 그린다).
    [[nodiscard]] std::vector<luil::virtual_list_item> build_row_items(const std::vector<artifact_row>& rows);

    // 표 행의 보조 기술 이름이다(virtual_list_item::label — DataItem 이름·목록 Value·글자 탐색이 함께 쓴다).
    //  - "<상대 경로>, <크기>, 등급 C, 비용 R1, 규칙 CM-01"(design.md 보조 기술 이름). 보호 행은 비용 대신 보호 이유다.
    //  - workspace_name을 주면(폴더 열기) 경로는 그 작업 영역 기준이고 끝에 작업 영역 이름을 붙인다.
    //  - 글자 탐색은 앞부분 일치라 경로가 맨 앞에 선다. 체크 상태는 넣지 않는다 — 행의 체크 상자가 토글로 알린다.
    [[nodiscard]] std::u8string row_access_name(const artifact_row& row, std::u8string_view workspace_name = {});

    // 처음 체크할 행의 키다(판정의 default_checked, 체크할 수 있는 행만).
    [[nodiscard]] std::set<std::u8string> default_checked_keys(const std::vector<artifact_row>& rows, const classification& classes);

    // 체크한 행의 삭제 계획이다. 확인 대화상자·요약 막대·작업 영역별 체크 몫이 모두 이 하나로 센다 — 길이 갈리면 확인 목록과
    // 요약 막대의 수치가 어긋난다. 체크할 수 있는 행만 든다(겹친 항목·걸러 낸 경로는 make_delete_plan이 뺀다).
    [[nodiscard]] delete_plan checked_delete_plan(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
    );

    // plan은 checked_delete_plan(result, classes, rows, checked)의 값이다. 체크가 바뀔 때 driver가 한 번 지어 이것과
    // apply_workspace_checks에 함께 넘긴다.
    [[nodiscard]] workspace_totals compute_totals(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const delete_plan& plan
        , size_basis basis = size_basis::allocated
    );
    [[nodiscard]] workspace_totals compute_totals(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , size_basis basis = size_basis::allocated
    );

    // 같은 판정에서 체크만 바뀌면 노드를 다시 훑지 않고 계획에 든 항목만 센다.
    void apply_checked_totals(workspace_totals& totals, const scan_result& result, const delete_plan& plan, size_basis basis);

    // 키로 행을 찾는다. 없으면 nullptr다. 선형 탐색이라 한두 번 찾을 때만 쓴다.
    [[nodiscard]] const artifact_row* find_row(const std::vector<artifact_row>& rows, std::u8string_view key);
    // 색인(app_state::row_index)으로 찾는다. 색인이 지금 rows의 것이 아니면 선형으로 찾는다.
    [[nodiscard]] const artifact_row* find_row(const app_state& state, std::u8string_view key);
    // rows의 키 → 자리 색인을 짓는다. rows가 바뀔 때 한 번 부른다.
    [[nodiscard]] std::shared_ptr<const artifact_row_index> make_row_index(std::shared_ptr<const std::vector<artifact_row>> rows);

    // 노드가 산출물 안쪽이면(후보가 아니고 바깥 후보에 흡수된 폴더·파일) 그것을 품은 후보의 판정이다. 아니면 nullptr다.
    //  - 보호 판정(서브모듈 경계·.git·예외 폴더) 안은 안쪽이 아니다 — 체크할 후보가 없다.
    //  - 판정 노드 자신과 루트(작업 영역 하나로 연 곳 자신의 판정)는 안쪽이 아니다.
    [[nodiscard]] const verdict* enclosing_candidate(const classification& classes, node_index node);
    // 나눠 지우는 후보(split) 안의 노드가 지울 단위(split_units)에도, 그 안에도 들지 않는다 — 후보를 지워도 남는 곳이다.
    //  - 열지 못한 폴더, 중첩 저장소·링크·예외, 그런 것을 품어 통째로 지울 수 없는 조상 폴더다.
    //  - 통째로 지우는 후보(whole) 안은 늘 거짓이다.
    [[nodiscard]] bool candidate_leaves_behind(const scan_result& result, const verdict& candidate, node_index node);
    // 위의 키판이다. 품은 후보의 표 행을 돌려준다(행이 없으면 nullptr). 크기 지도·상세 카드·표 선택·체크가 이 하나로 같은
    // 후보를 가리킨다 — 안쪽 칸을 누르면 표는 이 행을 고르고, Space·Ctrl+누르기는 이 행의 체크를 뒤집는다.
    [[nodiscard]] const artifact_row* enclosing_candidate_row(const app_state& state, std::u8string_view key);
    // 키가 가리키는 체크 대상 행이다. 그 키의 행이 있으면 그것, 없으면 품은 후보의 행이다.
    [[nodiscard]] const artifact_row* check_target_row(const app_state& state, std::u8string_view key);

    // 표 검색 칸의 지금 질의다(IME 조합 중이면 보이는 글).
    [[nodiscard]] std::u8string search_query(const app_state& state);

    // 행이 검색어와 맞는가. 이름·경로 부분 일치이고 ASCII 대소문자를 가리지 않는다. 빈 질의는 모두 맞는다.
    [[nodiscard]] bool row_matches_search(const artifact_row& row, std::u8string_view query);

    // 행이 표에 보이는가(검색 · 분류 강조 · 보호 행 숨기기 · 사이드바에서 고른 작업 영역). 걸러서 숨은 행의 체크는 그대로 남는다.
    [[nodiscard]] bool row_visible(const app_state& state, const artifact_row& row);
    // 위와 같고, 작업 영역과 질의를 밖에서 받는다(행마다 다시 짓지 않는다). 빈 workspace는 거르지 않는다.
    [[nodiscard]] bool row_visible_in(const app_state& state, const artifact_row& row, std::u8string_view workspace, std::u8string_view query);

    // 표에 보일 행을 거르고 정렬한다. 정렬은 settings.sort_column·sort_descending이고, 체크할 수 없는 행은 정렬과 상관없이 아래 묶음이다.
    // 폴더 열기의 "전체"면 작업 영역별 묶음 트리다(`group_visible_items`).
    [[nodiscard]] std::vector<luil::virtual_list_item> build_visible_items(const app_state& state);

    // 중간 폴더에는 파일 이름으로 쓸 수 없는 접두사를 붙여 실제 정리 후보와 구분한다.
    [[nodiscard]] std::u8string folder_row_key(std::u8string_view path);
    [[nodiscard]] bool is_folder_row(std::u8string_view key) noexcept;
    [[nodiscard]] std::u8string candidate_row_path(const std::u8string& key);

    // 정렬한 보이는 행을 작업 영역별 묶음으로 엮는다. 묶음 행(깊이 0, 키 `group_row_key`) 아래에 그 작업 영역의 행(깊이 1)이 선다.
    //  - 행이 하나도 보이지 않는 작업 영역은 묶음을 만들지 않는다.
    //  - 묶음은 처음에 모두 펼친다. 접은 묶음은 `app_state::collapsed_groups`다.
    //  - 작업 영역 밖의 보호 행은 맨 아래 "작업 영역 밖" 묶음이다.
    [[nodiscard]] std::vector<luil::virtual_list_item> group_visible_items(const app_state& state, const std::vector<const artifact_row*>& sorted);

    // 묶음 행의 세 상태다. 그 작업 영역의 보이는 체크 가능 행을 본다. 한 행씩 확인할 항목은 "모두"를 셀 때 빼고,
    // 체크한 행이 하나도 없으면 비었다.
    [[nodiscard]] luil::check_state group_check_state(const app_state& state, std::u8string_view workspace);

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

    // 수동 파일 의심이 선 행의 키다. 체크를 담아 두는 되돌리기·다시 스캔이 그때의 의심을 함께 적는다.
    [[nodiscard]] std::set<std::u8string> suspect_keys(const std::vector<artifact_row>& rows);

    // 담아 둔 체크를 지금 행에 되살린다(다시 스캔, 알림의 "되돌리기").
    //  - 사라졌거나 이제 체크할 수 없는 행은 뺀다.
    //  - 지금 수동 파일 의심이 섰는데 담을 때(suspects)는 없던 행은 체크하지 않는다. 체크했을 때는 없던 경고라
    //    사용자가 보지 못한 채 휴지통으로 가면 안 된다.
    //  - 매번 직접 체크하는 행은 이번 스캔에서 직접 고른 적이 있을 때만 되돌리기로 되살린다. 재스캔이면 individual_checks가 비어 있다.
    //  - 손으로 바꾼 표시(manual)는 아직 있는 행에만 남긴다.
    [[nodiscard]] carried_checks restore_checks(
        const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , const std::set<std::u8string>& manual
        , const std::set<std::u8string>& suspects
        , const std::set<std::u8string>& individual_checks = {}
    );

    // 한 단위라도 옮겼거나 재검증에서 건너뛴 행은 체크를 푼다. 실패·취소만 있는 행은 다시 시도할 수 있게 둔다.
    //  - 항목은 그 노드나 가장 가까운 조상의 체크 행에 속한다.
    [[nodiscard]] std::vector<std::u8string> cleared_check_keys(
        const scan_result& result
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , const std::vector<delete_report_item>& report
    );

    // 묶음 체크 명령이다(편집 ▸ 모두 체크 · 체크 반전 · 분류별 체크).
    enum class bulk_check_kind : std::uint8_t
    {
        check_all,
        invert,
        check_class,
        // 폴더 열기 묶음 표의 묶음 체크 상자다. 그 작업 영역의 보이는 행만 본다(only_workspace).
        check_workspace,
        // 표에서 여러 행을 골랐을 때의 체크 상자·Space·"N개 항목 체크(해제)"·여러 행 카드 체크 상자다. 고른 행 가운데 보이는 행만 본다.
        check_selection,
        // 표 머리 체크 상자다. 보이는 체크 가능 행 모두다(uncheck_class가 참이면 모두 해제 — 숨은 행은 건드리지 않는다).
        check_visible,
    };

    struct bulk_check_result
    {
        std::set<std::u8string> checked {};
        // 묶음이 다룬 행이다. 화면은 이 행들을 손으로 바꾼 행(manual_checks)으로 적는다. 건너뛴 의심 행은 들지 않는다.
        std::vector<std::u8string> touched {};
        // 한 행씩 확인해야 해서 건너뛴 행 수다. 0이 아니면 화면이 알린다.
        std::size_t held_back { 0 };
        // 건너뛴 행의 키다(행 순서). 알림의 [보기]가 이 행들을 표에서 골라 보여 준다.
        std::vector<std::u8string> held_back_keys {};
    };

    // 묶음 체크를 계산한다. 순수 함수다.
    //  - 모두 체크·반전은 지금 표에 보이는 체크 가능 행만(접은 묶음의 행 포함), 분류별 체크는 그 분류의 체크 가능 행 전부를
    //    다룬다. 작업 영역 하나를 보고 있으면 어느 쪽이든 그 작업 영역의 행만이다.
    //  - 한 행씩 확인할 항목은 새로 체크하지 않는다(held_back). 이미 체크된 행은 반전·분류별 해제가 해제한다.
    //    한 행씩 체크(Space·클릭·"선택한 항목 체크")는 막지 않는다.
    //  - 기본 체크로 되돌리기는 여기를 거치지 않는다. 의심 행은 기본 체크가 늘 꺼져 있다(분류기 decide_*_default_checked).
    //  - uncheck_class는 분류별 체크에서 그 분류를 해제할 때 참이다(class_fully_checked가 참일 때 메뉴가 해제로 일한다).
    [[nodiscard]] bulk_check_result apply_bulk_check(
        const app_state& state
        , bulk_check_kind kind
        , std::optional<display_class> only_class = std::nullopt
        , bool uncheck_class = false
        , std::u8string_view only_workspace = {}
    );

    // 분류별 체크 메뉴의 체크 표시다. 그 분류에서 묶음이 체크할 수 있는 행(의심 행 제외)이 모두 체크돼 있고 체크된 행이
    // 하나라도 있으면 참이다. 의심 행을 세면 묶음이 끝내 그 행을 체크하지 않아 늘 거짓이 되고, 메뉴가 해제로 일하지 못한다.
    [[nodiscard]] bool class_fully_checked(const app_state& state, display_class kind);
    // 표에서 묶음 행 하나만 골랐으면 그 작업 영역 키다(Space가 묶음 체크로 일한다). 밖 묶음("|")·여러 행이면 없다.
    [[nodiscard]] std::optional<std::u8string> selected_group(const app_state& state);
    // 분류별 체크가 다루는 행인가다. 메뉴의 개수·크기·체크 표시와 묶음 체크가 같은 판단을 쓴다. workspace는 current_workspace다.
    [[nodiscard]] bool class_check_covers(const artifact_row& row, display_class kind, std::u8string_view workspace);

    // 표에서 고른 산출물 행이다(표 순서, 묶음 행 제외). 행이 수만 개여도 색인으로 찾는다.
    [[nodiscard]] std::vector<const artifact_row*> selected_artifact_rows(const app_state& state);

    // 여러 행 선택의 수치다(app_state::selection_summary). 선택이나 체크가 바뀔 때 driver가 부른다.
    [[nodiscard]] table_selection_summary summarize_selection(const app_state& state);

    // 표 머리 체크 상자의 세 상태다. 보이는 체크 가능 행 가운데 체크한 것이 없으면 없음, 묶음이 체크할 수 있는 행(의심 행 제외)이
    // 모두 체크돼 있으면 모두, 그 밖은 일부다(group_check_state와 같은 규칙).
    [[nodiscard]] luil::check_state visible_check_state(const app_state& state);

    // 표 머리 체크 상자를 누른 결과다. 모두면 보이는 행을 모두 풀고, 아니면 모두 체크한다(의심 행은 새로 체크하지 않는다).
    [[nodiscard]] bulk_check_result apply_header_check(const app_state& state);

    // 고른 여러 행에 같은 값을 준다(check = 참이면 체크). apply_bulk_check(check_selection)를 그대로 부른다.
    [[nodiscard]] bulk_check_result apply_selection_check(const app_state& state, bool check);

    // 묶음 표의 묶음 체크 상자를 누른 결과다. 다 찼으면 모두 풀고, 아니면 그 작업 영역의 보이는 체크 가능 행을 모두 체크한다.
    // apply_bulk_check(check_workspace)를 그대로 부른다: 수동 파일 의심 행은 새로 체크하지 않고(held_back), 다룬 행은 touched에 든다.
    [[nodiscard]] bulk_check_result apply_group_check(const app_state& state, std::u8string_view workspace);
}
