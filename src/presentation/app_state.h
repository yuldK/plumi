#pragma once

// 화면 상태다. logic thread의 driver만 들고 바꾼다. 뷰 빌더는 const 참조로 읽기만 한다.
//
// 스캔 결과·판정은 `shared_ptr<const ...>`로 들고 읽기만 한다. 체크·선택·확대처럼 사용자가 바꾸는 것은
// 노드 인덱스가 아니라 루트 기준 상대 경로 키로 든다 — 다시 스캔해도 같은 노드를 가리킨다.

#include "application/saved_settings.h"
#include "domain/text_catalog.h"
#include "domain/artifact_model.h"
#include "domain/cleanup_location.h"
#include "domain/delete_plan.h"
#include "domain/scan_model.h"
#include "domain/user_rules.h"
#include "presentation/quick_rule.h"
#include "presentation/rules_editor.h"

#include "luil/app/file_dialog.h"
#include "luil/text/text_edit.h"
#include "luil/theme/appearance.h"
#include "luil/ui/check_element.h"
#include "luil/ui/menu_bar_element.h"
#include "luil/ui/selection_model.h"
#include "luil/ui/severity.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/virtual_list_element.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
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
        // 폴더 열기 스캔이 지금까지 찾은 작업 영역이다(찾은 차례). 사이드바의 "찾는 중" 행이 된다.
        //  - 판정이 아니다. 판정은 예외 폴더 안으로 내려가지 않으므로 여기 선 행이 끝난 뒤 빠질 수 있다.
        //  - 이 구조체와 함께 비운다: 스캔 시작(begin_scan), 중지, 끝(결과·오류·취소), 닫기.
        std::vector<found_workspace> found {};
        // 연 폴더 자신이 작업 영역 표지를 가졌다. 판정이 작업 영역 하나로 열므로 사이드바를 세우지 않는다.
        bool root_workspace { false };
        // 스캔 중에 사이드바에서 고른 행이다. 빈 글이면 "전체", 값이 없으면 고르지 않았다. 끝나면 그 작업 영역을 고른다
        // (찾은 행이 판정 뒤 빠졌으면 아무것도 하지 않는다). 체크·확대는 건드리지 않는다.
        std::optional<std::u8string> pick {};
        // 찾는 중 목록의 흘린 자리다. 판정의 목록 자리(sidebar_scroll)와 따로 둔다 — 다시 스캔이 끝나면 앞 자리로 돌아간다.
        float sidebar_scroll { 0.0f };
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
        // 매번 직접 확인해야 하는 항목이다. 다시 스캔하면 같은 경로라도 체크를 되살리지 않는다.
        bool manual_only { false };
        // 폴더 열기(여러 작업 영역)에서 이 행이 든 작업 영역 루트의 키다. 작업 영역 밖이거나 작업 영역 하나로 열었으면 비어 있다.
        std::u8string workspace {};
        // 그 작업 영역 루트 기준 경로다(묶음 표의 후보 행 이름). 작업 영역이 없으면 key와 같다.
        std::u8string workspace_label {};
        // 같은 스캔 결과에서 이미 옮겼거나 재검증에 실패한 경로와 겹친다.
        bool needs_rescan { false };

        [[nodiscard]] bool requires_individual_check() const noexcept
        {
            return handwritten_suspect || manual_only;
        }
    };

    // 표 행의 키 → 자리 색인이다. 행이 수만 개여도 칸을 지을 때·체크·선택이 키로 행을 찾는 일이 선형 탐색이 되지 않게
    // 행을 지을 때 한 번 짓는다. 키(string_view)는 rows가 든 문자열을 가리키므로 rows를 함께 쥔다.
    struct artifact_row_index
    {
        std::shared_ptr<const std::vector<artifact_row>> rows {};
        std::unordered_map<std::u8string_view, std::size_t> by_key {};

        [[nodiscard]] const artifact_row* find(const std::u8string_view key) const
        {
            if (rows == nullptr)
                return nullptr;
            const auto found { by_key.find(key) };
            return found == by_key.end() ? nullptr : &(*rows)[found->second];
        }
    };

    // 표에서 여러 행을 골랐을 때 상세 카드·메뉴·명령이 읽는 값이다. 선택이나 체크가 바뀔 때만 센다(frame마다 세지 않는다).
    struct table_selection_summary
    {
        // 고른 산출물 행 수다(묶음 행은 세지 않는다). 2 이상이면 여러 행 선택이다.
        std::size_t rows { 0 };
        // 그 가운데 체크할 수 있는 행, 체크한 행, 묶음 체크가 아직 체크할 수 있는 행(체크 안 됨이고 의심 행이 아님)의 수다.
        std::size_t checkable { 0 };
        std::size_t checked { 0 };
        std::size_t open { 0 };
        // 표 순서의 첫 행 키다("<첫 경로> 외 N개").
        std::u8string first {};
        // 수치 4열이다. 고른 행끼리 품으면(바깥 행과 안쪽 행) 바깥 하나로 센다.
        std::uint64_t allocated_bytes { 0 };
        std::uint64_t checked_bytes { 0 };
        std::uint64_t files { 0 };
        std::uint64_t folders { 0 };
    };

    // 표 머리글 우클릭 메뉴(열 보이기 · 열 폭 처음으로)다. 좌표는 창의 물리 픽셀이다.
    struct column_menu_state
    {
        float x { 0.0f };
        float y { 0.0f };
    };

    // 사이드바 작업 영역 목록의 정렬이다(design.md "여러 작업 영역 메인"). 실행하는 동안만 기억한다.
    enum class sidebar_sort : std::uint8_t
    {
        size,
        name,
        artifacts,
        checked,
        kind,
    };

    // 사이드바 행 하나·작업 영역 칸·상세 카드가 함께 읽는 작업 영역 하나의 수치다. 스캔이 끝나거나 체크가 바뀔 때만 센다.
    struct workspace_summary
    {
        // 연 폴더 기준 상대 경로다(작업 영역 루트 노드의 키).
        std::u8string key {};
        std::u8string name {};
        node_index node { no_node };
        workspace_kind kind { workspace_kind::repository };
        bool has_git { false };
        // 찾은 순서(classification::workspaces의 자리)다.
        std::size_t order { 0 };
        std::uint64_t total_bytes { 0 };
        // 확실·후보·검토·의존성의 합이다(보호·기타 제외). compute_totals와 같은 방식으로 센다.
        std::uint64_t artifact_bytes { 0 };
        std::size_t candidate_count { 0 };
        // 이 작업 영역의 체크한 판정으로 만든 삭제 계획의 합계와 항목 수다.
        std::uint64_t checked_bytes { 0 };
        std::size_t checked_count { 0 };
    };

    struct workspace_overview
    {
        // 크기 내림차순(classification::workspaces 순서)이다.
        std::vector<workspace_summary> workspaces {};
        // 작업 영역 밖의 가장 바깥 노드(작업 영역을 품지 않은 곳)의 키다. 크기 지도가 이 칸들을 점선으로 그리고 닫는다.
        std::vector<std::u8string> outside_keys {};
        // "작업 영역 밖 N곳"의 N(폴더만)과 그 크기(낱 파일 포함)다.
        std::size_t outside_count { 0 };
        std::uint64_t outside_bytes { 0 };
        // workspace_kind 차례다. 마지막 종류인 저장소도 센다.
        std::array<std::size_t, static_cast<std::size_t>(workspace_kind::repository) + 1> kind_counts {};
        // 사이드바 막대 길이의 기준(가장 큰 작업 영역의 크기)이다.
        std::uint64_t largest_bytes { 0 };
        // 체크한 항목이 있는 작업 영역 수다(요약 막대의 "작업 영역 8곳").
        std::size_t checked_workspaces { 0 };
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

    // 정보 막대의 동작 단추가 하는 일이다.
    enum class notice_action : std::uint8_t
    {
        none,
        // 폴더 열기에서 작업 영역을 찾지 못했다. 같은 폴더를 작업 영역 하나로 다시 연다.
        open_as_workspace,
        // 열지 못한 폴더와 그 까닭을 작은 대화상자로 본다(`modal_kind::scan_errors`).
        show_unreadable,
        // 다시 스캔이 실패했다. 같은 폴더를 다시 스캔한다.
        retry_scan,
        // 읽지 못한 설정 파일을 다시 읽는다(settings_trouble::unreadable).
        reload_settings,
        // 깨진 설정 파일(옮긴 .bad 또는 그 자리의 원본)을 탐색기에서 고른다.
        open_settings_folder,
    };

    // 설정 파일이 있었는데 사용자 규칙·예외를 읽지 못하고 시작한 까닭이다. none이 아니면 그 실행은 처음 체크를 모두 끄고
    // (classify_options::suppress_default_checks) 주 화면·시작 화면에 경고 막대를 둔다. 깨져서 옮긴 막대(damaged_moved·unreviewed)만
    // 사용자가 X → 확인 창으로 닫을 수 있고, 닫기 전까지 다음 실행도 unreviewed로 이어 간다.
    enum class settings_trouble : std::uint8_t
    {
        none,
        // 읽지 못했다(잠김·권한·IO 오류). 원본이 그 자리에 있어 저장하지 않는다. [다시 읽기]가 있다.
        unreadable,
        // 깨져서 <파일>.bad로 옮겼다. 새 저장은 새 파일을 쓴다.
        damaged_moved,
        // 깨졌는데 옮기지 못했다. 원본을 두려고 저장하지 않는다.
        damaged_kept,
        // 앞 실행이 깨진 파일을 .bad로 옮겼고 사용자가 아직 경고를 닫지 않았다(saved_settings::unreviewed_bad_file이 있거나,
        // 설정 파일 없이 .bad만 남았다). 파일은 잘 읽었지만 .bad에만 남은 예외가 있을 수 있다. 저장은 막지 않는다.
        unreviewed,
    };

    // 경고 막대의 X(damaged_moved·unreviewed)를 닫는 길의 글이다(시안 SettingsCarry·SettingsCarryClose, T3·T5·T6·T10).
    [[nodiscard]] inline std::u8string_view settings_warning_close_tooltip_text()
    {
        return tr(u8"state.close_warning");
    }
    [[nodiscard]] inline std::u8string_view settings_warning_closed_toast_text()
    {
        return tr(u8"state.warning_closed");
    }
    [[nodiscard]] inline std::u8string_view settings_warning_close_failed_text()
    {
        return tr(u8"state.close_failed");
    }
    [[nodiscard]] inline std::u8string_view settings_close_scanning_text()
    {
        return tr(u8"state.scanning");
    }
    [[nodiscard]] inline std::u8string_view settings_close_judging_text()
    {
        return tr(u8"state.classifying");
    }
    [[nodiscard]] inline std::u8string_view settings_close_deleting_text()
    {
        return tr(u8"state.recycling");
    }
    // [다시 읽기]가 읽은 파일에 표시가 있었다(T7). 처음 체크는 아직 켜지 않으므로 성공이 아니라 정보다.
    [[nodiscard]] inline std::u8string_view settings_reloaded_unreviewed_toast_text()
    {
        return tr(u8"state.rules_reloaded");
    }
    // unreviewed 실행의 삭제 확인 까닭 줄이다(T8). 파일 이름 없이 쓴다 — 이름을 몰라도 글이 하나다.
    [[nodiscard]] inline std::u8string_view settings_unreviewed_delete_text()
    {
        return tr(u8"state.exclusions_missing");
    }
    // 옮긴 파일 이름을 모를 때 그 이름 자리에 쓰는 글(T2′·T4′)과 [설정 폴더 열기]의 툴팁이다.
    [[nodiscard]] inline std::u8string_view settings_unknown_bad_text()
    {
        return tr(u8"state.backup");
    }
    [[nodiscard]] inline std::u8string_view settings_folder_tooltip_text()
    {
        return tr(u8"state.settings_folder");
    }

    // 저장이 막힌 실행에서 규칙을 저장했거나 규칙·예외 관리·설정 대화상자가 떠 있을 때 말하는 글이다.
    [[nodiscard]] inline std::u8string_view settings_unsaved_rules_text()
    {
        return tr(u8"state.unsaved_rules");
    }
    [[nodiscard]] inline std::u8string_view settings_unsaved_text()
    {
        return tr(u8"state.unsaved_settings");
    }
    // 저장이 막힌 실행에서 규칙을 저장한 뒤의 알림 글이다. 알림 글은 한 줄(글 자리 376)에 들게 써서 대화상자 줄보다 짧다.
    [[nodiscard]] inline std::u8string_view settings_unsaved_toast_text()
    {
        return tr(u8"state.unsaved");
    }
    // 화면의 판정(app_state::classes)이 지금 판정 옵션(규칙·예외·기본 체크·열기 방식)의 것인가다. current가 아니면 휴지통으로
    // 이동을 받지 않는다. 판정이 없으면 current다 — 지울 것도 없다.
    enum class judgment_state : std::uint8_t
    {
        current,
        // 스캔·다시 판정이 돌고 있거나, 멈춘 스캔이 끝나는 대로 다시 판정할 참이다. 끝나면 판정이 맞춰진다.
        running,
        // 도는 작업이 없는데 판정이 낡았다(다시 판정이 오류로 끝났다). 다시 스캔해야 풀린다.
        stale,
    };

    // 다시 판정을 기다리는 동안 "휴지통으로 이동"이 꺼진 까닭이다(judgment_state::running).
    [[nodiscard]] inline std::u8string_view judging_delete_text()
    {
        return tr(u8"state.classifying_delete");
    }
    // 판정이 지금 규칙·예외·기본 체크보다 낡았는데 도는 판정이 없어 "휴지통으로 이동"이 꺼진 까닭이다(judgment_state::stale).
    // 기다려도 풀리지 않으므로 출구(다시 스캔)를 함께 말한다. 알림 한 줄(글 자리 376)에 들게 짧게 쓴다.
    [[nodiscard]] inline std::u8string_view stale_judgment_delete_text()
    {
        return tr(u8"state.stale_delete");
    }

    // 휴지통으로 이동이 꺼진 까닭 글이다. 요약 막대 툴팁·명령·request_delete 알림이 같은 글을 쓴다.
    [[nodiscard]] inline std::u8string_view judgment_delete_text(const judgment_state judging) noexcept
    {
        return judging == judgment_state::stale ? stale_judgment_delete_text() : judging_delete_text();
    }

    // 확인 창이 떠 있는 사이 판정이 바뀌어 그 창을 닫은 알림 글이다.
    [[nodiscard]] inline std::u8string_view stale_confirm_text()
    {
        return tr(u8"state.stale_confirm");
    }
    // [다시 읽기]에 성공한 알림 글이다.
    [[nodiscard]] inline std::u8string_view settings_reloaded_toast_text()
    {
        return tr(u8"state.reloaded");
    }

    // 그 까닭이면 이번 실행은 설정 파일을 쓰지 않는다(원본이 그 자리에 있다).
    [[nodiscard]] constexpr bool settings_save_blocked(const settings_trouble trouble) noexcept
    {
        return trouble == settings_trouble::unreadable
            || trouble == settings_trouble::damaged_kept
            ;
    }

    // 탐색 막대 아래의 정보 막대다. key로 닫는다.
    struct workspace_notice
    {
        std::u8string key {};
        luil::ui_severity severity { luil::ui_severity::info };
        std::u8string title {};
        std::u8string message {};
        std::u8string action_label {};
        notice_action action { notice_action::none };
        // 거짓이면 닫기 단추가 없다(읽지 못했거나 옮기지 못한 설정 경고 막대). driver도 닫기를 받지 않는다.
        bool closable { true };
        // 참이면 닫기 단추가 막대를 바로 닫지 않고 설정 경고 닫기 확인 창을 연다(request_settings_warning_close_intent).
        bool close_confirms { false };
        // 닫기 단추의 툴팁이자 접근 이름이다. 비면 "닫기"다.
        std::u8string close_tooltip {};
        // 비어 있지 않으면 닫기 단추를 끄고 이 글을 툴팁으로 단다. 접근 이름은 close_tooltip 그대로다.
        std::u8string close_blocked {};
        // 비어 있지 않으면 동작 단추를 끄고 이 글을 툴팁으로 단다(스캔·판정·삭제 중의 [다시 읽기]).
        std::u8string action_blocked {};
        // 동작 단추의 툴팁이다(꺼지지 않았을 때). 비면 달지 않는다.
        std::u8string action_tooltip {};
        // 열지 못한 폴더 중 실제로 접근 권한이 거부된 곳이 있다.
        bool access_denied { false };
    };

    // 작업 영역 위에 뜨는 모달이다. 하나만 뜬다. 떠 있는 동안 caption 단추와 작업 영역 조작은 막힌다.
    enum class modal_kind
    {
        none,
        cleanup_locations,
        // S3 삭제 확인
        confirm_delete,
        // S4 삭제 중
        deleting,
        // S7 설정(SettingsV2). 바꾸면 바로 적용하고 저장한다. 상태는 `app_state::settings_view`다.
        settings,
        // S10 규칙·예외 관리. 상태는 `app_state::rules`다.
        rules,
        // 빠른 지정(산출물로 지정·예외로 지정). 상태는 `app_state::quick`이다.
        quick_rule,
        // 도움말(단축키·판정 방식·정보). 읽는 화면이라 확정할 것이 없다. 상태는 `app_state::help`다.
        help,
        // 열지 못한 폴더 목록(주의 막대 "일부 폴더를 열지 못했습니다"의 [목록 보기]). 읽는 화면이다. 상태는 `app_state::scan_errors`다.
        scan_errors,
        // 설정 경고 막대의 [다시 읽기] 전에 이번 실행에서 바꾼 규칙을 버릴지 묻는다. 수는 `app_state::settings_reload_changes`다.
        settings_reload,
        // 설정 경고 막대(damaged_moved·unreviewed)의 X다. 경고를 닫고 처음 체크를 켤지 묻는다.
        settings_warning_close,
    };

    // 열지 못한 폴더 한 줄이다. path는 절대 경로다.
    struct scan_error_row
    {
        std::u8string path {};
        std::u8string reason {};
    };

    // 열지 못한 폴더 대화상자의 상태다. 목록은 열 때 결과에서 한 번 뜬다(경로순).
    struct scan_errors_view
    {
        std::vector<scan_error_row> rows {};
        // 목록 커서(경로)와 스크롤이다.
        std::u8string cursor {};
        float scroll { 0.0f };
    };

    // 도움말 대화상자의 탭이다. 여는 길(메뉴 항목·링크)이 탭을 정한다 — 마지막에 본 탭을 기억하지 않는다.
    enum class help_tab : std::uint8_t
    {
        shortcuts,
        judgment,
        about,
    };

    // 도움말 대화상자가 떠 있는 동안의 화면 상태다. 열 때마다 새로 만든다(찾기 글을 기억하지 않는다).
    struct help_view_state
    {
        help_tab tab { help_tab::shortcuts };
        // 단축키 탭의 찾기 글이다.
        luil::text::text_edit_state search {};
        std::optional<luil::text_composition_event> composition {};
        // 단축키 목록과 판정 방식 본문의 흘러간 양이다(논리 픽셀). 탭마다 따로 든다.
        float keys_scroll { 0.0f };
        float judgment_scroll { 0.0f };
        // 닫으면 초점이 돌아갈 자리다. 비면 luil이 되돌리지 않는다(메뉴로 열었으면 앞 초점을 driver가 모른다).
        luil::ui_element_id return_to {};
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
        // 규칙·예외 관리의 "저장"·빠른 지정을 되돌린다(`rules_undo::rules`).
        undo_rules_save,
        // 묶음 체크(모두 체크·체크 반전·분류별 체크)를 되돌린다(`check_undo`).
        undo_checks,
        // 최근 목록 비우기를 되돌린다(`recents_undo`).
        undo_recents_clear,
        // 설정의 기본 체크(검토 M·다시 받기 R2)를 바꾼 것을 되돌린다(`judgment_undo`).
        undo_judgment,
        // 묶음 체크가 건너뛴 수동 파일 의심 행을 표에서 골라 보인다(`held_back_reveal`).
        reveal_held_back,
    };

    // 설정 대화상자의 범주다. 순서가 곧 화면의 절 순서다.
    enum class settings_category : std::uint8_t
    {
        general,
        display,
        judgment,
        rules,
        ai,
        about,
    };

    inline constexpr std::size_t settings_category_count { 6 };

    // 설정 대화상자(S7)가 떠 있는 동안의 화면 상태다. 값 자체는 `app_state::settings`에 바로 쓴다(초안이 없다).
    struct settings_view_state
    {
        // 켠 범주다. 범주를 누르면 그 범주, 손으로 흘리면 맨 위에 걸친 절의 범주다.
        settings_category category { settings_category::general };
        // 항목 열의 흘러간 양이다(논리 픽셀).
        float scroll { 0.0f };
        // 열 때 흘려 보일 범주다(도움말의 "설정 ▸ 판정 열기"). 절 자리는 화면이 재므로, 값이 있는 동안 화면이 그 절의 자리로
        // 흘려 그린다. 흘림·범주 누름이 오면 driver가 그 자리를 `scroll`에 옮기고 지운다.
        std::optional<settings_category> reveal {};
    };

    // 최근 목록 비우기 전의 항목이다. 알림의 "되돌리기"가 그 사이 연 곳을 지우지 않고 뺀 것만 다시 넣는다.
    struct recents_undo
    {
        std::uint64_t toast { 0 };
        std::vector<recent_workspace> removed {};
    };

    // 설정의 기본 체크를 바꾸기 전의 값과 체크다. 알림의 "되돌리기"가 설정을 되돌리고 체크를 되살린다.
    struct judgment_undo
    {
        std::uint64_t toast { 0 };
        bool check_medium_by_default { false };
        bool check_redownload_by_default { false };
        std::set<std::u8string> checked {};
        std::set<std::u8string> manual_checks {};
        // 그때 수동 파일 의심이 서 있던 행이다. 되살릴 때 그 사이 새로 의심이 선 행은 체크하지 않는다(`restore_checks`).
        std::set<std::u8string> suspects {};
        // 체크를 뜬 작업 영역이 아직 열려 있다. 다른 곳을 열거나 닫으면 거짓이 되고, 되돌리기는 설정만 되살린다.
        bool keep_checks { true };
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
        // 규칙·예외 관리의 "저장" 전 규칙 전체다. 있으면 disabled_rules 대신 이것을 되살린다.
        std::optional<user_rule_set> rules {};
        std::set<std::u8string> checked {};
        std::set<std::u8string> manual_checks {};
        // 그때 의심이 서 있던 행과 체크를 뜬 작업 영역이 아직 열려 있는가다(`judgment_undo`와 같다).
        std::set<std::u8string> suspects {};
        bool keep_checks { true };
        // 되돌린 뒤 알림 글이다. 비면 "규칙을 저장 전으로 되돌렸습니다"(규칙 전체)·"기본 규칙을 되돌렸습니다"다.
        std::u8string undone_text {};
    };

    // 묶음 체크 전의 체크다. 알림의 "되돌리기"가 이것을 되살린다(아직 체크할 수 있는 행만). 다른 곳을 열거나 닫으면 거둔다.
    struct check_undo
    {
        std::uint64_t toast { 0 };
        std::set<std::u8string> checked {};
        std::set<std::u8string> manual_checks {};
        std::set<std::u8string> suspects {};
    };

    // 드라이브 한 곳의 크기와 남은 공간이다(바이트). label은 "S:"꼴이다.
    struct drive_usage
    {
        std::u8string label {};
        std::uint64_t total_bytes { 0 };
        std::uint64_t free_bytes { 0 };

        [[nodiscard]] bool operator==(const drive_usage&) const = default;
    };

    // 묶음 체크가 건너뛴 수동 파일 의심 행이다. 알림의 [보기]가 이 행들을 표에서 여럿 골라 첫 행으로 스크롤한다.
    //  - 키는 작업 영역 루트 기준 상대 경로라 다른 곳을 열거나 닫으면 버린다(`detach_check_undos`).
    //  - 다시 판정·다시 스캔으로 행이 모두 사라지면 단추를 거둔다.
    struct held_back_reveal
    {
        std::uint64_t toast { 0 };
        std::vector<std::u8string> keys {};
    };

    enum class review_section
    {
        plan,
        suspects,
        result,
    };

    struct review_position
    {
        std::u8string cursor {};
        float scroll { 0.0f };
    };

    // 계획·의심 항목·결과는 열린 뒤 바뀌지 않는다. 프레임마다 경로를 복사하거나 모든 줄을 그리지 않도록
    // 목록의 탐색 이름과 행 자료를 함께 만들어 두고, 위치만 따로 바꾼다.
    template<typename row_type>
    struct review_list
    {
        std::shared_ptr<const std::vector<row_type>> data {};
        std::shared_ptr<const std::vector<luil::virtual_list_item>> items {};
        review_position position {};

        [[nodiscard]] std::span<const row_type> rows() const noexcept
        {
            return data != nullptr ? std::span<const row_type> { *data } : std::span<const row_type> {};
        }

        void assign(std::vector<row_type> entries)
        {
            std::vector<luil::virtual_list_item> labels {};
            labels.reserve(entries.size());
            for (const row_type& row : entries)
                labels.push_back({ .key = row.path, .label = row.access_name() });
            data = std::make_shared<const std::vector<row_type>>(std::move(entries));
            items = std::make_shared<const std::vector<luil::virtual_list_item>>(std::move(labels));
            position = {};
        }
    };

    // 확인 대화상자의 표 한 줄이다(삭제 계획의 항목).
    struct confirm_row
    {
        std::u8string path {};
        std::uint64_t bytes { 0 };
        confidence grade { confidence::needs_ai };
        regen_cost cost { regen_cost::r1_rebuild };

        [[nodiscard]] std::u8string access_name() const;
    };

    // 확인 대화상자의 수동 파일 의심 묶음 한 줄이다. 판정 하나가 한 줄이다(나눠 지우는 단위가 여럿이어도).
    struct confirm_suspect
    {
        std::u8string path {};
        // 의심한 이름이다(verdict::handwritten_names, 최대 5개).
        std::vector<std::u8string> names {};

        [[nodiscard]] std::u8string access_name() const;
    };

    // S3 확인 대화상자의 내용이다. 대화상자를 열 때 계획을 한 번 짓고, "휴지통으로 이동"은 바로 이 계획을 실행한다 —
    // 확인하는 사이에 체크가 바뀌어도 사용자가 본 목록과 지우는 목록이 어긋나지 않는다.
    struct delete_confirm_view
    {
        std::shared_ptr<const delete_plan> plan {};
        // 계획을 지은 판정이다. 대화상자가 떠 있는 사이 다른 판정이 오면(규칙·예외가 바뀐 다시 판정) 이 계획은 낡았다 —
        // driver가 실행하지 않고 대화상자를 닫는다.
        std::shared_ptr<const classification> judged {};
        review_list<confirm_row> targets {};
        std::uint64_t total_bytes { 0 };
        // 경고 절이다(R2, 다른 저장소 소속, 휴지통 용량, Visual Studio 잠금).
        std::vector<std::u8string> warnings {};
        // 끝나면 다시 스캔한다.
        bool rescan_after { true };
        // 계획에 든 수동 파일 의심 판정이다. 비어 있지 않으면 대화상자 맨 위에 경고 묶음을 세우고 "목록을 확인했습니다"를 켜야
        // "휴지통으로 이동"이 켜진다.
        review_list<confirm_suspect> suspects {};
        // 검색·분류·다른 작업 영역 또는 접힌 묶음 때문에 표에서 빠진 항목도 계획에는 남는다.
        std::size_t hidden_count { 0 };
        bool contains_fetchcontent_clone { false };
        // 사용자 규칙·예외를 읽지 못한 실행이다(app_state::settings_issue). 경고 절 맨 앞에 말하고 "목록을 확인했습니다"를 켜야 실행된다.
        bool settings_missing { false };
        bool elevated { false };
        bool quick_cleanup { false };
        bool acknowledged { false };

        // "목록을 확인했습니다"를 세우는가.
        [[nodiscard]] bool needs_acknowledge() const noexcept
        {
            return suspects.rows().empty() == false
                || hidden_count != 0
                || contains_fetchcontent_clone
                || settings_missing
                || elevated
                || quick_cleanup;
        }

        // 실행해도 되는가. 단추의 켜짐과 driver의 confirm_delete가 함께 본다(UIA Invoke·키로 intent가 바로 와도 막는다).
        [[nodiscard]] bool can_confirm() const noexcept
        {
            return needs_acknowledge() == false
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

        [[nodiscard]] std::u8string access_name() const;
    };

    struct delete_result_view
    {
        review_list<result_row> outcomes {};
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
        bool protection_unverified { false };
        // 정리 직후에는 결과를 보여 주되, 기존 산출물 표를 접어 둔 설정은 바꾸지 않는다.
        bool panel_visible { true };
    };

    // 트리맵 칸·표 행의 우클릭 메뉴다. 좌표는 창의 물리 픽셀이다(popup을 지을 때 배율로 나눈다).
    struct node_menu_state
    {
        std::u8string key {};
        float x { 0.0f };
        float y { 0.0f };
        // 표 행에서 열었다(아니면 크기 지도 칸이다). 메뉴로 연 대화상자를 닫으면 초점이 그 영역으로 돌아간다.
        bool from_table { false };
        // 메뉴가 붙는 표 행 키다(키·보조 기술로 연 표 메뉴, `open_node_menu_intent::on_row`). 비면 x·y에 선다.
        std::u8string anchor_row {};
        // 연 뒤 첫 배치에서 그 행이 목록 창 안에 온전히 서게 흘림을 다시 잰다(driver `make_frame`, 한 번만).
        //  - 메뉴를 열며 그 행을 고르면 상세 카드 높이가 바뀌어 목록 창이 줄거나 는다. 연 frame의 창 높이로 잰 흘림은 그 뒤에
        //    맞지 않는다 — 루트를 고른 채 아래쪽 행에 열면 행이 줄어든 창 아래로 빠졌다.
        bool reveal_pending { false };
    };

    // 경로 막대에서 연 메뉴의 종류다(design.md 우클릭 메뉴 "경로 막대").
    enum class path_menu_kind : std::uint8_t
    {
        // 꺾쇠: 그 폴더의 하위 폴더(크기 큰 순, 20개까지 + "N개 더…").
        children,
        // "…": 폭이 모자라 접힌 앞 조각(위에서부터).
        collapsed,
        // 조각 우클릭: 경로 복사 · 탐색기에서 보기.
        segment,
    };

    struct path_menu_state
    {
        path_menu_kind kind { path_menu_kind::children };
        // 꺾쇠·우클릭이면 그 조각의 키다(루트는 빈 값).
        std::u8string key {};
        // 접힌 조각의 키다(위에서부터).
        std::vector<std::u8string> keys {};
        // 우클릭 메뉴가 열릴 자리다(창의 물리 픽셀). 꺾쇠·"…"는 단추 아래에 열므로 쓰지 않는다.
        float x { 0.0f };
        float y { 0.0f };
    };

    // 지금 확대 자리의 수치다. 경로 막대 뒤의 확대 요약("14.9 GB · 전체의 80%")과 마지막 조각의 꺾쇠가 쓴다.
    // 경로를 찾는 일은 확대·판·크기 기준이 바뀔 때만 driver가 한다 — frame마다 경로를 훑지 않는다.
    struct zoom_figures
    {
        // 지금 폴더와 연 루트의 크기다(화면의 크기 기준).
        std::uint64_t bytes { 0 };
        std::uint64_t total_bytes { 0 };
        // 지금 폴더 아래에 들어갈 폴더가 있다. 있으면 마지막 조각 뒤에 꺾쇠가 선다.
        bool has_folders { false };
    };

    struct app_state
    {
        app_stage stage { app_stage::welcome };
        // 실행 권한은 현재 프로세스 토큰의 값이다. 설정 파일로 저장하거나 복원하지 않는다.
        bool is_elevated { false };
        bool elevation_pending { false };
        // 연 작업 영역의 절대 경로와 마지막 이름이다.
        std::u8string workspace_path {};
        std::u8string workspace_name {};
        // 연 방식이다. folder_of_workspaces면 workspace_path는 여러 작업 영역을 담은 폴더다(판정·삭제 기록이 이 값을 쓴다).
        open_mode mode { open_mode::workspace };

        // 빠른 정리 목록은 대화상자를 열 때에만 읽는다. 선택한 위치는 일반 최근 목록과 분리한다.
        std::vector<cleanup_location> cleanup_locations {};
        std::u8string cleanup_locations_cursor {};
        float cleanup_locations_scroll { 0.0f };
        std::optional<cleanup_location> active_cleanup {};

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
        // rows의 키 → 자리 색인이다(rows와 함께 바뀐다).
        std::shared_ptr<const artifact_row_index> row_index {};
        // row_items 가운데 체크할 수 있는 행의 수다(표 머리 개수 배지의 "보이는 후보"). row_items를 지을 때 같이 센다 —
        // frame마다 행마다 find_row로 찾으면 행 수의 제곱이 된다.
        std::size_t visible_candidates { 0 };

        // 체크한 판정의 키(상대 경로)다.
        std::set<std::u8string> checked {};
        // 표 칸이 읽는 checked의 공유 사본이다. 합계를 갱신하면 비우고 다음 frame에서 새로 뜬다 — 체크가 수만 개여도
        // 바뀌지 않은 frame마다 집합을 통째로 복사하지 않는다. 비었거나 크기가 다르면 표가 checked를 직접 뜬다.
        std::shared_ptr<const std::set<std::u8string>> checked_view {};
        // 행 가운데 가장 큰 크기다(표 크기 칸 막대의 기준). frame마다 모든 행을 돌지 않게 보이는 행을 지을 때 센다.
        std::uint64_t largest_row_bytes { 0 };
        // 작업 영역마다 같은 폴더 이름을 쓸 수 있어 루트 기준 경로로 기억한다.
        std::set<std::u8string, std::less<>> collapsed_folders {};
        int candidate_depth { 0 };
        // 사용자가 손으로 체크를 바꾼 키다. 다시 판정할 때 판정이 그대로인 이 키의 체크만 지킨다(`carry_checks`).
        std::set<std::u8string> manual_checks {};
        // 고른 노드의 키다. 비어 있으면 루트다.
        std::u8string selected {};
        // 확대 노드의 키다. 비어 있으면 루트다.
        std::u8string zoom {};
        // 확대 기록이다(뒤로·앞으로). 뒤 끝이 가장 최근이다. 실행하는 동안만 기억한다.
        std::vector<std::u8string> zoom_back {};
        std::vector<std::u8string> zoom_forward {};
        // 지금 확대 자리의 크기와 하위 폴더 여부다(`zoom_figures`).
        zoom_figures zoom_info {};
        // 경로 막대의 꺾쇠·"…"·조각 우클릭 메뉴다. 확대가 바뀌거나 대화상자가 뜨면 닫는다.
        std::optional<path_menu_state> path_menu {};
        // 분류 강조다. 비트 n이 display_class n이다. 0이면 강조하지 않는다. 범례 칩·표 거르기·보기 ▸ 분류 강조가 이 값 하나를 쓴다.
        std::uint8_t highlight { 0 };

        float table_scroll { 0.0f };
        // 표의 가로 흘림이다(열 폭이 패널보다 넓을 때). 체크 열은 고정이라 흐르지 않는다.
        float table_scroll_x { 0.0f };
        // 표의 여러 행 선택이다(키는 표 행 키 — 묶음 행은 "|"+작업 영역). 기준점·커서·고른 키를 luil 규칙(selection_model)으로 든다.
        //  - selected(상세 카드·크기 지도가 보는 하나)는 여기서 나온다: 하나면 그 행, 여럿이면 커서(고른 것 안이면) 또는 첫 행이다.
        //  - 표 밖(크기 지도·사이드바)에서 고르면 그 하나로 접힌다.
        luil::item_selection table_selection {};
        table_selection_summary selection_summary {};
        // 표 머리 체크 상자의 세 상태다(보이는 행 가운데 체크할 수 있는 행 기준). 체크·거르기가 바뀔 때만 센다.
        luil::check_state table_check { luil::check_state::unchecked };
        // 표 머리 막대의 분류 거르기 메뉴와 머리글 우클릭 메뉴다.
        bool filter_menu_open { false };
        std::optional<column_menu_state> column_menu {};

        // 표 머리 막대의 검색 칸이다(편집 초안과 IME 조합).
        luil::text::text_edit_state search {};
        std::optional<luil::text_composition_event> search_composition {};
        // 초점 요청의 번호다(찾기 Ctrl+F → 검색 칸, 명령 찾기 → 팔레트 칸). 바뀔 때만 새 요청이다.
        std::uint64_t focus_revision { 0 };
        std::u8string focus_target {};
        // 떠 있는 대화상자를 닫으면 초점이 갈 자리의 차례다(design.md 대화상자 공통 "닫으면 초점은 연 자리로").
        //  - 처음은 연 자리(단추·단축키를 친 자리), 다음은 그 자리가 든 영역의 초점 자리, 끝은 대화상자마다 정한 자리다.
        //  - 닫힌 뒤의 tree에서 초점을 받을 수 있는 첫 자리로 간다 — 연 자리가 사라졌거나 꺼졌으면(체크를 지운 뒤의 휴지통 단추)
        //    가장 가까운 자리로 간다. 대화상자에서 다른 대화상자로 옮겨 가면(설정 ▸ 관리…) 처음 연 자리를 그대로 이어 간다.
        std::vector<luil::ui_element_id> dialog_return {};
        // 마지막으로 칸·행을 고른 F6 영역이다("pane-treemap" 등). 메뉴 막대·명령 찾기로 연 대화상자는 연 자리를 모르므로 여기로 돌아간다.
        std::u8string last_pane {};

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
        // 작업 영역이 놓인 드라이브의 크기·남은 공간이다(요약 막대 오른쪽 게이지). 스캔이 끝날 때와 휴지통으로 옮긴 뒤에
        // 작업 스레드가 읽는다. 아직 읽지 않았거나 읽지 못했으면 비어 있고 게이지를 세우지 않는다.
        std::optional<drive_usage> drive {};
        // 열지 못한 폴더 대화상자다. 떠 있을 때만 있다.
        std::optional<scan_errors_view> scan_errors {};
        // 사용자가 닫은 정보 막대의 key다. 다시 판정(설정·규칙 바꾸기)이 막대를 되살리지 않게 하고, 새 스캔 결과가 오거나
        // 다른 곳을 열면 비운다 — 막대의 사실은 스캔이 다시 정한다.
        std::set<std::u8string> dismissed_notices {};

        modal_kind modal { modal_kind::none };
        // 껐다 켜도 남는 설정이다. 테마·크기 기준·기본 체크·보호 행 숨기기·패널 폭·정렬·사용자 규칙을 모두 이 값 하나가 든다.
        saved_settings settings {};
        // 설정 대화상자의 범주·흘림이다. 대화상자를 열 때마다 일반에서 시작한다.
        settings_view_state settings_view {};
        // 설정 파일의 절대 경로다(`cleaner_options::settings_path`). 비면 설정을 읽지도 쓰지도 않는다.
        // 설정 대화상자의 "설정 파일" 줄과 "위치 열기"·"경로 복사"가 쓴다.
        std::u8string settings_path {};
        // 마지막으로 설정을 저장하지 못한 이유다. 저장에 성공하면 비운다. 설정 대화상자가 본문 위 오류 막대로 보인다.
        std::u8string settings_save_error {};
        // 사용자 규칙·예외 없이 시작한 까닭이다(경고 막대·처음 체크 끄기·확인 창 경고·저장 막힘 줄).
        settings_trouble settings_issue {};
        // 깨진 파일을 옮긴 이름이다(`settings.json.bad`). damaged_moved면 늘 있고, unreviewed면 그 파일이 설정 폴더에 있을 때만
        // 있다 — 비면 이름을 모르는 글(settings_unknown_bad_text)로 말한다.
        std::u8string settings_bad_name {};
        // 비어 있지 않으면 [다시 읽기]를 끄고 까닭을 툴팁으로 단다. driver가 frame마다 맞춘다(스캔·판정·삭제 중).
        std::u8string settings_reload_block {};
        // 비어 있지 않으면 설정 경고 막대의 X를 끄고 까닭을 툴팁으로 단다. settings_reload_block과 같은 때 같은 자리에서 맞춘다.
        std::u8string settings_close_block {};
        // 지금 판정이 지금 판정 옵션의 것인가다. current가 아니면 지금 체크는 옛 판정의 것이라 "휴지통으로 이동"을 끈다 — 새
        // 규칙·예외가 지킬 폴더가 옛 판정으로 확인 목록에 들지 않게 한다. running은 판정이 오고 있고(규칙 저장·다시 읽기·기본 체크
        // 바꾸기·스캔 뒤), stale은 도는 판정 없이 낡았다(판정이 오류로 끝났다). driver가 메시지와 frame마다 맞춘다.
        judgment_state judging { judgment_state::current };
        // [다시 읽기]가 버릴 이번 실행의 규칙 변경 수다(modal_kind::settings_reload).
        std::size_t settings_reload_changes { 0 };
        // 규칙·예외 관리가 떠 있는 동안의 상태(사본·고른 항목·미리 보기)다. 닫으면 비운다.
        std::optional<rules_editor_state> rules {};
        // 빠른 지정이 떠 있는 동안의 상태다. 닫으면 비운다.
        std::optional<quick_rule_state> quick {};
        // 도움말이 떠 있는 동안의 상태다. 닫으면 비운다.
        std::optional<help_view_state> help {};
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
        // 묶음 체크의 되돌리기다. 알림 하나에 하나다.
        std::vector<check_undo> check_undos {};
        std::vector<held_back_reveal> held_back_reveals {};
        // 최근 목록 비우기와 설정 기본 체크의 되돌리기다. 알림 하나에 하나다.
        std::vector<recents_undo> recents_undos {};
        std::vector<judgment_undo> judgment_undos {};
        std::optional<delete_confirm_view> confirm {};
        delete_running_view deleting {};
        // 마지막 정리 결과다. 닫기 전까지 오른쪽 패널에 결과 카드와 정보 막대로 남는다.
        std::optional<delete_result_view> delete_result {};
        // 상세 카드 근거 상자를 흘린 자리다(논리 픽셀). evidence_scroll_key가 지금 선택과 같을 때만 쓴다 — 다른 칸·행을 고르면
        // 새 카드는 맨 위부터 보인다. 선택이 바뀌는 길마다 0으로 되돌리지 않아도 된다.
        float evidence_scroll { 0.0f };
        std::u8string evidence_scroll_key {};

        // 머무름이 찬 트리맵 칸의 owner다. 그 칸만 여러 줄 툴팁을 단다(칸마다 툴팁 tree를 짓지 않는다).
        std::u8string tooltip_tile {};
        std::optional<node_menu_state> menu {};

        // 폴더 열기(여러 작업 영역)의 사이드바와 묶음 표다(design.md "여러 작업 영역 메인").
        //  - overview는 스캔이 끝나거나 체크가 바뀔 때 다시 센다.
        //  - workspace_filter는 사이드바에서 고른 작업 영역의 키다. 비면 "전체"다. 확대가 작업 영역 안이면 그 작업 영역이
        //    앞선다(`current_workspace`).
        //  - 정렬·찾기 글은 실행하는 동안 기억하고, 나머지는 다른 곳을 열면 비운다.
        std::shared_ptr<const workspace_overview> overview {};
        std::u8string workspace_filter {};
        sidebar_sort sidebar_order { sidebar_sort::size };
        luil::text::text_edit_state sidebar_search {};
        std::optional<luil::text_composition_event> sidebar_search_composition {};
        // "작업 영역 밖 N곳"을 눌러 크기 지도에서 그 칸들만 또렷하게 보인다.
        bool outside_emphasis { false };
        float sidebar_scroll { 0.0f };
        // 접은 묶음(작업 영역 키)이다. 처음에는 모두 펼친다.
        std::set<std::u8string> collapsed_groups {};
        // 사이드바 정렬 메뉴가 열려 있다.
        bool sidebar_sort_open { false };
    };

    [[nodiscard]] inline bool right_panel_visible(const app_state& state) noexcept
    {
        return state.delete_result.has_value() ? state.delete_result->panel_visible : state.settings.panel_visible;
    }

    // 삭제 직전까지 같은 폴더인지 확인할 수 있는 볼륨만 받는다. 메뉴·요약 막대·직접 들어온 요청 모두 같은 기준이다.
    [[nodiscard]] inline std::u8string_view recycle_location_error(const app_state& state) noexcept
    {
        if (state.fixed_drive == false)
            return tr(u8"state.fixed_drive");
        if (state.result != nullptr && state.result->root_identity.has_value() == false)
            return tr(u8"state.identity");
        return {};
    }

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

    // 대화상자를 닫을 때 luil이 먼저 세울 자리다(`modal_host_config::focus_return`). 연 자리를 알면 그 자리, 모르면 대화상자의 자리다.
    //  - 그 자리가 사라졌으면 driver가 닫힌 뒤의 tree에서 `dialog_return`의 다음 자리를 다시 고른다.
    [[nodiscard]] inline luil::ui_element_id dialog_focus_return(const app_state& state, luil::ui_element_id fallback)
    {
        return state.dialog_return.empty() ? fallback : state.dialog_return.front();
    }
}
