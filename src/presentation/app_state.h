#pragma once

// 화면 상태다. logic thread의 driver만 들고 바꾼다. 뷰 빌더는 const 참조로 읽기만 한다.
//
// 스캔 결과·판정은 `shared_ptr<const ...>`로 들고 읽기만 한다. 체크·선택·확대처럼 사용자가 바꾸는 것은
// 노드 인덱스가 아니라 루트 기준 상대 경로 키로 든다 — 다시 스캔해도 같은 노드를 가리킨다.

#include "application/saved_settings.h"
#include "domain/artifact_model.h"
#include "domain/delete_plan.h"
#include "domain/scan_model.h"

#include "luil/app/file_dialog.h"
#include "luil/text/text_edit.h"
#include "luil/theme/appearance.h"
#include "luil/ui/menu_bar_element.h"
#include "luil/ui/severity.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/virtual_list_element.h"

#include <array>
#include <chrono>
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
        // 판정한 규칙 ID다(CM-01, US-1, EX-2, PR-02). 표의 규칙 열과 정렬이 쓴다.
        std::u8string rule_id {};
        // 보호(P)·삭제 단위 없음은 체크할 수 없다.
        bool checkable { false };
        // 수동 파일 의심 표시(verdict::handwritten_suspect)다. 묶음 체크(모두·분류별·반전)가 새로 체크하지 않는다 — 한 행씩만 체크한다.
        bool handwritten_suspect { false };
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
        // S7 설정(v0.1 화면. v0.2 화면은 다음 단계가 붙인다)
        settings,
    };

    // 알림(토스트)의 동작 단추가 하는 일이다. 단추를 누르면 `toast_action_intent`가 알림 id로 오고 driver가 이 값으로 가른다.
    enum class toast_action : std::uint8_t
    {
        none,
        // 기본 규칙 켜고 끄기를 되돌린다(`rules_undo`).
        undo_builtin_rules,
        // 설정을 다시 저장한다.
        retry_save,
        // 최근 목록에서 그 경로를 뺀다(폴더를 찾을 수 없는 최근 항목). 경로는 알림의 `target`이다.
        forget_recent,
    };

    // 화면 아래 가운데에 잠깐 뜨는 알림이다. 목록에서 지우는 것은 driver의 tick이다(luil은 흐리게만 한다).
    struct app_toast
    {
        std::uint64_t id { 0 };
        std::u8string text {};
        luil::ui_severity severity { luil::ui_severity::info };
        // 단추 글은 폭 64(`toast_action_width`)에 들게 한글 네 글자까지다.
        std::u8string action_label {};
        toast_action action { toast_action::none };
        // 동작이 가리키는 것이다(`forget_recent`의 경로). 그 밖의 동작은 비어 있다.
        std::u8string target {};
        std::chrono::steady_clock::time_point shown_at {};
        std::chrono::milliseconds duration { 3000 };
    };

    // 기본 규칙을 켜고 끄기 전의 값이다. 알림의 "되돌리기"가 이것을 되살린다.
    struct rules_undo
    {
        std::uint64_t toast { 0 };
        std::vector<std::u8string> disabled_rules {};
        std::set<std::u8string> checked {};
        std::set<std::u8string> manual_checks {};
    };

    // 확인 대화상자의 표 한 줄이다(삭제 계획의 항목).
    struct confirm_row
    {
        std::u8string path {};
        std::uint64_t bytes { 0 };
        confidence grade { confidence::needs_ai };
        regen_cost cost { regen_cost::r1_rebuild };
    };

    // 확인 대화상자의 수동 파일 의심 묶음 한 줄이다. 판정 하나가 한 줄이다(나눠 지우는 단위가 여럿이어도).
    struct confirm_suspect
    {
        std::u8string path {};
        // 의심한 이름이다(verdict::handwritten_names, 최대 5개).
        std::vector<std::u8string> names {};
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
        // 계획에 든 수동 파일 의심 판정이다. 비어 있지 않으면 대화상자 맨 위에 경고 묶음을 세우고 "목록을 확인했습니다"를 켜야
        // "휴지통으로 이동"이 켜진다.
        std::vector<confirm_suspect> suspects {};
        bool acknowledged { false };

        // 실행해도 되는가. 단추의 켜짐과 driver의 confirm_delete가 함께 본다(UIA Invoke·키로 intent가 바로 와도 막는다).
        [[nodiscard]] bool can_confirm() const noexcept
        {
            return suspects.empty()
                || acknowledged;
        }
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
        // 건너뛴 까닭이다. 화면은 글(message)이 아니라 이 값으로 가른다.
        delete_skip_reason skip_reason { delete_skip_reason::none };
        std::u8string skip_detail {};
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
        // 다시 스캔하면 풀릴 수 있는 까닭(rescan_resolves)으로 건너뛴 항목 수다. 0이 아니면 결과 카드가 "다시 스캔" 단추를 보인다.
        std::size_t rescan_resolvable_count { 0 };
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
        // 연 방식이다. folder_of_workspaces면 workspace_path는 여러 작업 영역을 담은 폴더다(판정·삭제 기록이 이 값을 쓴다).
        open_mode mode { open_mode::workspace };

        // 시작 화면의 최근 목록이다. 키보드 커서가 선 항목의 경로와 목록의 흘러간 양이다.
        std::u8string recent_cursor {};
        float recent_scroll { 0.0f };
        // 폴더를 찾을 수 없는 최근 항목의 경로다(`recent_workspace::path` 그대로). 시작 화면에 들어갈 때 한 번만 디스크를
        // 본다 — frame마다 보지 않는다. 그 사이 폴더가 생기거나 사라져도 다음에 시작 화면에 들어올 때까지 그대로다.
        std::set<std::u8string> missing_recents {};

        std::shared_ptr<const scan_result> result {};
        std::shared_ptr<const classification> classes {};
        // 표 모델이다. frame마다 복사하지 않도록 공유 vector로 넘긴다.
        std::shared_ptr<const std::vector<artifact_row>> rows {};
        // 표에 보이는 행이다(검색·분류 강조·보호 행 숨기기로 거르고 정렬한 것, `build_visible_items`). 거르기·정렬이 바뀔 때만 다시 짓는다.
        std::shared_ptr<const std::vector<luil::virtual_list_item>> row_items {};

        // 체크한 판정의 키(상대 경로)다.
        std::set<std::u8string> checked {};
        // 사용자가 손으로 체크를 바꾼 키다. 다시 판정할 때 판정이 그대로인 이 키의 체크만 지킨다(`carry_checks`).
        std::set<std::u8string> manual_checks {};
        // 고른 노드의 키다. 비어 있으면 루트다.
        std::u8string selected {};
        // 확대 노드의 키다. 비어 있으면 루트다.
        std::u8string zoom {};
        // 확대 기록이다(뒤로·앞으로). 뒤 끝이 가장 최근이다. 실행하는 동안만 기억한다.
        std::vector<std::u8string> zoom_back {};
        std::vector<std::u8string> zoom_forward {};
        // 분류 강조다. 비트 n이 display_class n이다. 0이면 강조하지 않는다. 범례 칩·표 거르기·보기 ▸ 분류 강조가 이 값 하나를 쓴다.
        std::uint8_t highlight { 0 };

        float table_scroll { 0.0f };

        // 표 머리 막대의 검색 칸이다(편집 초안과 IME 조합).
        luil::text::text_edit_state search {};
        std::optional<luil::text_composition_event> search_composition {};
        // 초점 요청의 번호다(찾기 Ctrl+F → 검색 칸, 명령 찾기 → 팔레트 칸). 바뀔 때만 새 요청이다.
        std::uint64_t focus_revision { 0 };
        std::u8string focus_target {};

        scan_view_progress progress {};
        workspace_totals totals {};
        std::vector<workspace_notice> notices {};
        // 마지막으로 스캔을 마친 때와 걸린 시간이다. 메뉴 막대 줄의 "N분 전 스캔"이 쓴다.
        std::optional<std::chrono::system_clock::time_point> last_scan_time {};
        std::chrono::milliseconds last_scan_duration { 0 };

        // 띄울 폴더 선택 대화상자다. 결과가 오면 비운다.
        std::optional<luil::file_dialog_request> file_dialog {};

        // 작업 영역이 고정 드라이브 위에 있다. 아니면 휴지통 단추를 끈다(spec 3.2).
        bool fixed_drive { true };

        modal_kind modal { modal_kind::none };
        // 껐다 켜도 남는 설정이다. 테마·크기 기준·기본 체크·보호 행 숨기기·패널 폭·정렬·사용자 규칙을 모두 이 값 하나가 든다.
        saved_settings settings {};
        // 설정 대화상자(v0.1)에서 고치는 중인 값이다. "저장"에서만 settings로 옮긴다.
        saved_settings settings_draft {};
        // 명령줄 --theme다. 있으면 설정의 테마 대신 쓰고 저장하지 않는다. 메뉴로 테마를 고르면 풀린다.
        std::optional<theme_choice> theme_override {};

        // 메뉴 막대다. 열린 하위 메뉴의 키는 submenu다(빈 값이면 닫혔다).
        luil::menu_bar_state menu_bar {};
        std::u8string menu_bar_submenu {};
        // 명령 찾기(팔레트)다.
        bool palette_open { false };
        luil::text::text_edit_state palette_query {};
        std::optional<luil::text_composition_event> palette_composition {};

        std::vector<app_toast> toasts {};
        std::uint64_t toast_serial { 0 };
        // 기본 규칙 켜고 끄기의 되돌리기다. 알림 하나에 하나다.
        std::vector<rules_undo> rule_undos {};
        std::optional<delete_confirm_view> confirm {};
        delete_running_view deleting {};
        // 마지막 정리 결과다. 닫기 전까지 오른쪽 패널에 결과 카드와 정보 막대로 남는다.
        std::optional<delete_result_view> delete_result {};
        float result_scroll { 0.0f };

        // 머무름이 찬 트리맵 칸의 owner다. 그 칸만 여러 줄 툴팁을 단다(칸마다 툴팁 tree를 짓지 않는다).
        std::u8string tooltip_tile {};
        std::optional<node_menu_state> menu {};
    };

    [[nodiscard]] constexpr luil::theme_preference to_theme_preference(const theme_choice value) noexcept
    {
        switch (value)
        {
        case theme_choice::light:
            return luil::theme_preference::light;
        case theme_choice::dark:
            return luil::theme_preference::dark;
        case theme_choice::system:
            return luil::theme_preference::system;
        }
        return luil::theme_preference::system;
    }

    // 화면이 쓰는 테마다. 명령줄 --theme가 설정보다 앞선다.
    [[nodiscard]] inline theme_choice effective_theme(const app_state& state) noexcept
    {
        return state.theme_override.value_or(state.settings.theme);
    }

    // 분류 강조 비트다.
    [[nodiscard]] constexpr std::uint8_t highlight_bit(const display_class value) noexcept
    {
        return static_cast<std::uint8_t>(1U << static_cast<unsigned>(value));
    }

    // 강조 중이면 그 분류만 참이다. 강조하지 않으면 모두 참이다.
    [[nodiscard]] constexpr bool highlight_shows(const std::uint8_t highlight, const display_class value) noexcept
    {
        return highlight == 0 || (highlight & highlight_bit(value)) != 0;
    }
}
