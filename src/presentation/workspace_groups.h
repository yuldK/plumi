#pragma once

// 폴더 열기(여러 작업 영역) 화면이 읽는 작업 영역 묶음이다(docs/design.md "여러 작업 영역 메인").
//
// 사이드바 행, 크기 지도의 작업 영역 칸, 상세 카드, 묶음 표, 요약 막대, 규칙의 "이 작업 영역"이 모두 여기의 함수 하나로
// 같은 작업 영역을 가리킨다. 그래야 사이드바가 고른 것과 규칙이 묶는 것이 어긋나지 않는다.

#include "domain/artifact_model.h"
#include "domain/text_catalog.h"
#include "domain/delete_plan.h"
#include "domain/scan_model.h"
#include "presentation/app_state.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    // 노드마다 든 작업 영역의 자리다(classification::workspaces 색인). 아래 두 값은 작업 영역이 아닌 곳이다.
    //  - container: 작업 영역을 품은 곳(연 폴더 루트, 작업 영역을 담은 묶음 폴더). 판정하지 않고 크기 지도에서 열린 칸이다.
    //  - outside: 작업 영역을 품지도 않고 어느 작업 영역 안에도 들지 않은 곳. 크기 지도에서 점선 칸으로 닫는다.
    inline constexpr std::int32_t workspace_slot_container { -2 };
    inline constexpr std::int32_t workspace_slot_outside { -1 };

    [[nodiscard]] std::vector<std::int32_t> map_workspace_slots(const scan_result& result, const classification& classes);

    // 지금 화면이 폴더 열기의 작업 영역 묶음을 보이는가(폴더 열기이고 판정이 끝났다).
    [[nodiscard]] bool workspace_groups_active(const app_state& state) noexcept;

    // 작업 영역 묶음 표의 묶음 행 키다. `|`는 파일 이름에 쓸 수 없어 노드 키와 겹치지 않는다.
    // 작업 영역 밖의 보호 행 묶음은 빈 작업 영역 키("|")다.
    [[nodiscard]] std::u8string group_row_key(std::u8string_view workspace);
    [[nodiscard]] std::optional<std::u8string> group_of_row_key(std::u8string_view key);

    // 사이드바·표·카드의 종류 글리프와 글이다.
    [[nodiscard]] char32_t workspace_kind_glyph(workspace_kind kind) noexcept;
    // "CMake" · "VS" · "저장소".
    [[nodiscard]] std::u8string_view workspace_kind_short(workspace_kind kind) noexcept;
    // "CMake 작업 영역" · "Visual Studio 작업 영역" · "저장소".
    [[nodiscard]] std::u8string_view workspace_kind_long(workspace_kind kind) noexcept;

    // 작업 영역별 수치를 센다. 체크한 크기는 삭제 계획 하나를 지어 항목마다 든 작업 영역에 나눈다(요약 막대와 같은 값).
    [[nodiscard]] std::shared_ptr<const workspace_overview> build_workspace_overview(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , size_basis basis = size_basis::allocated
    );

    // 위를 둘로 나눈 것이다. 체크 하나를 바꿀 때마다 노드 전체(슬롯 표·산출물 크기)를 다시 훑지 않게, 판(결과·판정·행·크기
    // 기준)이 바뀔 때만 바탕을 짓고 체크가 바뀌면 체크 몫만 다시 센다.
    //  - build_workspace_base: 체크와 상관없는 값(이름·크기·산출물·후보 수·밖). slots는 map_workspace_slots의 값이다.
    //  - apply_workspace_checks: 체크한 크기·개수와 체크가 있는 작업 영역 수. 바탕의 사본에 쓴다.
    [[nodiscard]] std::shared_ptr<const workspace_overview> build_workspace_base(
        const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , size_basis basis
        , const std::vector<std::int32_t>& slots
    );
    void apply_workspace_checks(
        workspace_overview& overview
        , const std::vector<std::int32_t>& slots
        , const scan_result& result
        , const classification& classes
        , const std::vector<artifact_row>& rows
        , const std::set<std::u8string>& checked
        , size_basis basis
    );
    // plan은 체크한 행의 삭제 계획(checked_delete_plan)이다. 요약 막대(compute_totals)와 같은 계획을 나눠 쓴다.
    void apply_workspace_checks(
        workspace_overview& overview
        , const std::vector<std::int32_t>& slots
        , const scan_result& result
        , const classification& classes
        , const delete_plan& plan
        , size_basis basis
    );

    // 행마다 든 작업 영역과 그 작업 영역 기준 이름을 채운다(build_artifact_rows 다음에 부른다).
    void assign_row_workspaces(std::vector<artifact_row>& rows, const scan_result& result, const classification& classes);

    // 키가 가리키는 작업 영역 요약이다(작업 영역 루트의 키). 없으면 nullptr다.
    [[nodiscard]] const workspace_summary* find_workspace(const app_state& state, std::u8string_view key);
    // 노드 키를 품은 작업 영역이다(루트 자신 포함). 작업 영역 밖이거나 묶음이 아니면 nullptr다.
    [[nodiscard]] const workspace_summary* containing_workspace(const app_state& state, std::u8string_view node_key);
    // 작업 영역 밖의 노드인가(묶음 화면에서 작업 영역에도 들지 않고 작업 영역을 품지도 않은 곳).
    [[nodiscard]] bool is_outside_workspaces(const app_state& state, std::u8string_view node_key);
    // 고른 폴더(절대 경로)로 만들 상대 경로 예외다. 예외를 두는 세 길(편집 ▸ 예외 폴더 추가…, 규칙·예외 관리의 폴더 고르기,
    // 선택한 폴더를 예외로 지정…)이 이 판단 하나를 쓴다.
    //  - 작업 영역 안: 그 작업 영역 루트 기준 상대 경로, 범위 = 그 작업 영역.
    //  - 작업 영역 루트 자신과 작업 영역을 품은 폴더: 연 폴더 기준 상대 경로, 범위 = 연 폴더. 판정은 이 예외가 덮은 작업
    //    영역을 통째로 건너뛴다(classifier walk_outside_workspaces) — 작업 영역 하나를 통째로 지키는 쓸모 있는 보호다.
    //  - 어느 작업 영역에도 들지 않고 작업 영역을 품지도 않은 밖 폴더: 판정하지 않는 곳이라 지킬 것이 없다. ok = false다.
    //  - 연 곳 밖: ok = false다.
    [[nodiscard]] relative_pick exclusion_pick(const app_state& state, std::u8string_view chosen);
    // 범위가 연 폴더 자신이거나 연 곳의 바깥 폴더인 예외인가(폴더 열기에서 작업 영역 루트 자신·작업 영역을 품은 폴더를 고른 것 —
    // exclusion_pick). 그 패턴은 연 폴더 기준 경로라 범위를 비우면(모든 작업 영역) "각 작업 영역 루트 기준"으로 뜻이 바뀌어,
    // 그 작업 영역을 따로 열 때 보호가 풀린다(판정은 루트 자신을 맞추지 않는다). 빠른 지정·규칙 창·driver가 이 예외의 범위를
    // 바꾸지 못하게 막는다.
    [[nodiscard]] bool exclusion_scope_locked(const app_state& state, std::u8string_view workspace);
    // 그 예외의 범위가 묶였는가. 저장한 표시(locked_base)가 있으면 어떤 열기 방식으로 열었든 묶이고, 없으면(옛 예외) 위 추론이다.
    [[nodiscard]] bool exclusion_scope_locked(const app_state& state, const user_exclusion& exclusion);
    // 저장할 규칙의 예외에 묶임 표시를 붙인다. 이번 저장에서 새로 생겼거나 대상(종류·패턴·범위)이 바뀐 예외 가운데 지금 연 곳에서
    // 범위가 묶인 것(위 추론)만 기준 폴더를 적는다 — 만든 그 자리의 추론만 믿는다. 그대로인 옛 예외는 표시 없이 두어 지금의
    // 추론을 계속 쓴다(작업 영역 W에 묶인 평범한 예외가 W의 하위 폴더를 연 실행의 저장으로 영영 묶이지 않는다).
    // 이미 붙은 표시는 지우지 않는다. 붙였으면 참이다.
    bool mark_locked_exclusions(const app_state& state, const user_rule_set& before, user_rule_set& rules);
    // 밖 폴더를 예외로 두려 할 때의 거절 글이다.
    [[nodiscard]] inline std::u8string_view exclusion_outside_text()
    {
        return tr(u8"workspace.outside");
    }
    // 폴더 열기에서 스캔이 작업 영역을 찾기 전이라 안·밖을 아직 모를 때의 글이다.
    [[nodiscard]] inline std::u8string_view exclusion_wait_scan_text()
    {
        return tr(u8"workspace.busy");
    }

    // 지금 보고 있는 작업 영역의 키다. 확대가 작업 영역 안이면 그것, 아니면 사이드바에서 고른 것이다. 비면 "전체"다.
    [[nodiscard]] std::u8string current_workspace(const app_state& state);

    // 규칙의 "이 작업 영역"이 될 작업 영역의 키다(design.md 468·693행). 대상(고른 노드)이 속한 작업 영역이 앞서고,
    // 고른 것이 없으면 확대·사이드바가 고른 작업 영역이다. 대상이 작업 영역 밖이거나 "전체"면 없다 — 묶지 않는다(2차 A2).
    [[nodiscard]] std::optional<std::u8string> scope_workspace_key(const app_state& state);

    // 작업 영역 루트의 절대 경로다.
    [[nodiscard]] std::u8string workspace_absolute_path(const app_state& state, std::u8string_view key);

    // 사이드바 찾기 칸의 지금 질의다(IME 조합 중이면 보이는 글).
    [[nodiscard]] std::u8string sidebar_query(const app_state& state);

    // 사이드바에 보일 작업 영역이다. 찾기 글로 거르고 정렬한다. 크기 지도는 거르지 않는다.
    [[nodiscard]] std::vector<const workspace_summary*> sidebar_workspaces(const app_state& state);

    // 사이드바가 스캔 중의 "찾는 중" 목록을 보이는가(폴더 열기를 스캔하는 중이다). 끝나면 판정의 목록(sidebar_workspaces)이다.
    [[nodiscard]] bool sidebar_finding(const app_state& state) noexcept;

    // 스캔 중 사이드바에 보일 찾은 작업 영역이다. 찾은 차례 그대로이고 찾기 글로만 거른다(정렬은 크기가 생긴 뒤에 한다).
    [[nodiscard]] std::vector<const found_workspace*> sidebar_found_workspaces(const app_state& state);

    // 산출물 몫(0~1)이다. 전체가 0이면 0이다.
    [[nodiscard]] float workspace_artifact_share(const workspace_summary& summary) noexcept;
    // "81%"꼴이다. 0이 아닌 몫이 반올림으로 0%가 되면 "1% 미만"이다. 전체가 0이면 "0%"다.
    [[nodiscard]] std::u8string percent_text(std::uint64_t part, std::uint64_t whole);
}
