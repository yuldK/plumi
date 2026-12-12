#pragma once

// 화면 상태다. logic thread의 driver만 들고 바꾼다. 뷰 빌더는 const 참조로 읽기만 한다.
//
// 스캔 결과·판정은 `shared_ptr<const ...>`로 들고 읽기만 한다. 체크·선택·확대처럼 사용자가 바꾸는 것은
// 노드 인덱스가 아니라 루트 기준 상대 경로 키로 든다 — 다시 스캔해도 같은 노드를 가리킨다.

#include "domain/artifact_model.h"
#include "domain/delete_plan.h"
#include "domain/scan_model.h"

#include "luil/app/file_dialog.h"
#include "luil/theme/appearance.h"
#include "luil/ui/severity.h"
#include "luil/ui/virtual_list_element.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace wsc {
    enum class app_stage
    {
        welcome,
        scanning,
        main,
    };

    // 스캔 중 카드에 보일 진행 스냅숏이다. tick(100ms)마다 작업 스레드의 원자 카운터에서 옮긴다.
    struct scan_view_progress
    {
        std::uint64_t files { 0 };
        std::uint64_t directories { 0 };
        std::uint64_t bytes { 0 };
        std::u8string current_path {};
        std::uint64_t elapsed_seconds { 0 };
        unsigned threads { 0 };
    };

    // 산출물 표의 행 하나다. 스캔이 끝날 때 한 번 짓고 frame마다 다시 계산하지 않는다.
    struct artifact_row
    {
        // 판정 노드의 상대 경로다. 표 행 키·체크 키·선택 키가 모두 이것이다.
        std::u8string key {};
        // 표에 보일 이름이다(상대 경로, 보호 행은 이유를 덧붙인다).
        std::u8string label {};
        std::size_t verdict_index { 0 };
        node_index node { no_node };
        std::uint64_t bytes { 0 };
        confidence grade { confidence::needs_ai };
        regen_cost cost { regen_cost::r1_rebuild };
        display_class kind { display_class::other };
        // 보호(P)·삭제 단위 없음은 체크할 수 없다.
        bool checkable { false };
    };

    // 요약 막대와 범례의 수치다. 스캔이 끝나거나 체크가 바뀔 때만 다시 센다.
    struct workspace_totals
    {
        std::uint64_t total_bytes { 0 };
        std::uint64_t total_files { 0 };
        // 확실·후보·검토·의존성의 합이다(보호·기타 제외).
        std::uint64_t artifact_bytes { 0 };
        // 체크한 판정으로 만든 삭제 계획의 합계와 항목 수다. 확인 대화상자와 같은 값이다.
        std::uint64_t selected_bytes { 0 };
        std::size_t selected_count { 0 };
        // 화면 분류(display_class)별 합계다. 노드마다 자기 몫(자식을 뺀 할당 크기)을 그 노드의 분류에 더해 겹치지 않게 센다.
        std::array<std::uint64_t, 6> class_bytes {};
        // 표 머리 줄의 "6개 · 1.7 GB"다(체크할 수 있는 후보만).
        std::size_t candidate_count { 0 };
        std::uint64_t candidate_bytes { 0 };
    };

    // 탐색 막대 아래의 정보 막대다. key로 닫는다.
    struct workspace_notice
    {
        std::u8string key {};
        luil::ui_severity severity { luil::ui_severity::info };
        std::u8string title {};
        std::u8string message {};
    };

    // 작업 영역 위에 뜨는 모달이다. 하나만 뜬다. 떠 있는 동안 caption 단추와 작업 영역 조작은 막힌다.
    enum class modal_kind
    {
        none,
        // S3 삭제 확인
        confirm_delete,
        // S4 삭제 중
        deleting,
        // S7 설정
        settings,
    };

    // 사용자가 고르는 설정이다. v0.1은 메모리에만 둔다.
    struct app_settings
    {
        // M(검토) 후보를 처음부터 고른다.
        bool check_medium { false };
        // R2(다시 받기) 후보를 처음부터 고른다.
        bool check_redownload { false };
        luil::theme_preference theme { luil::theme_preference::system };

        [[nodiscard]] bool operator==(const app_settings&) const = default;
    };

    // 확인 대화상자의 표 한 줄이다(삭제 계획의 항목).
    struct confirm_row
    {
        std::u8string path {};
        std::uint64_t bytes { 0 };
        confidence grade { confidence::needs_ai };
        regen_cost cost { regen_cost::r1_rebuild };
    };

    // S3 확인 대화상자의 내용이다. 대화상자를 열 때 계획을 한 번 짓고, "휴지통으로 이동"은 바로 이 계획을 실행한다 —
    // 확인하는 사이에 체크가 바뀌어도 사용자가 본 목록과 지우는 목록이 어긋나지 않는다.
    struct delete_confirm_view
    {
        std::shared_ptr<const delete_plan> plan {};
        std::vector<confirm_row> rows {};
        // 경고 절이다(R2, 다른 저장소 소속, 휴지통 용량, Visual Studio 잠금).
        std::vector<std::u8string> warnings {};
        // 끝나면 다시 스캔한다.
        bool rescan_after { true };
    };

    // S4 진행이다. tick(100ms)마다 삭제 스레드의 원자 카운터에서 옮긴다.
    struct delete_running_view
    {
        std::uint32_t completed { 0 };
        std::uint32_t total { 0 };
        std::uint64_t total_bytes { 0 };
        bool cancel_requested { false };
    };

    // S5 결과 카드의 한 줄이다.
    struct result_row
    {
        std::u8string path {};
        std::uint64_t bytes { 0 };
        delete_outcome outcome { delete_outcome::failed };
        std::u8string message {};
    };

    struct delete_result_view
    {
        std::vector<result_row> rows {};
        std::size_t moved_count { 0 };
        std::size_t permanent_count { 0 };
        std::size_t failed_count { 0 };
        std::size_t skipped_count { 0 };
        std::uint64_t moved_bytes { 0 };
        std::u8string workspace_path {};
        // 결과가 온 뒤 다시 스캔했는가. 아니면 "닫기"가 다시 스캔한다.
        bool rescanned { false };
    };

    // 트리맵 칸·표 행의 우클릭 메뉴다. 좌표는 논리 픽셀이다.
    struct node_menu_state
    {
        std::u8string key {};
        float x { 0.0f };
        float y { 0.0f };
    };

    struct app_state
    {
        app_stage stage { app_stage::welcome };
        // 연 작업 영역의 절대 경로와 마지막 이름이다.
        std::u8string workspace_path {};
        std::u8string workspace_name {};

        std::shared_ptr<const scan_result> result {};
        std::shared_ptr<const classification> classes {};
        // 표 모델이다. frame마다 복사하지 않도록 공유 vector로 넘긴다.
        std::shared_ptr<const std::vector<artifact_row>> rows {};
        std::shared_ptr<const std::vector<luil::virtual_list_item>> row_items {};

        // 체크한 판정의 키(상대 경로)다.
        std::set<std::u8string> checked {};
        // 고른 노드의 키다. 비어 있으면 루트다.
        std::u8string selected {};
        // 확대 노드의 키다. 비어 있으면 루트다.
        std::u8string zoom {};

        float panel_width { 420.0f };
        float table_scroll { 0.0f };

        scan_view_progress progress {};
        workspace_totals totals {};
        std::vector<workspace_notice> notices {};

        // 띄울 폴더 선택 대화상자다. 결과가 오면 비운다.
        std::optional<luil::file_dialog_request> file_dialog {};
        luil::theme_preference theme { luil::theme_preference::system };

        // 작업 영역이 고정 드라이브 위에 있다. 아니면 휴지통 단추를 끈다(spec 3.2).
        bool fixed_drive { true };

        modal_kind modal { modal_kind::none };
        app_settings settings {};
        // 설정 대화상자에서 고치는 중인 값이다. "저장"에서만 settings로 옮긴다.
        app_settings settings_draft {};
        std::optional<delete_confirm_view> confirm {};
        delete_running_view deleting {};
        // 마지막 정리 결과다. 닫기 전까지 오른쪽 패널에 결과 카드와 정보 막대로 남는다.
        std::optional<delete_result_view> delete_result {};
        float result_scroll { 0.0f };

        // 머무름이 찬 트리맵 칸의 owner다. 그 칸만 여러 줄 툴팁을 단다(칸마다 툴팁 tree를 짓지 않는다).
        std::u8string tooltip_tile {};
        std::optional<node_menu_state> menu {};
    };
}
