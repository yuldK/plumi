#pragma once

// 앱의 명령 표다. 메뉴 막대·단축키·명령 찾기(팔레트)·우클릭 메뉴·도구 단추·상세 카드 단추가 모두 이 표의 같은 명령 ID를 쓴다.
//
// 표는 둘로 나뉜다.
//  - 모양(정적): ID·라벨·접근 키·단축키·글리프. 단축키는 input thread의 정책이 `match_command`로 맞추는데, 그 thread는
//    앱 상태를 보지 못한다. 그래서 정책은 정적 표만 보고 `run_command_intent`를 내고,
//  - 상태(동적): 켜짐·체크·바뀌는 라벨·꺼진 이유는 `evaluate_command`가 지금 상태로 정한다. driver는 실행하기 직전에
//    같은 함수로 다시 본다. 메뉴에서 흐린 명령은 단축키로도 실행되지 않는다.
//
// 라벨·접근 키·단축키·구분선은 docs/design.md "v0.2 UX 목록 ▸ 메뉴"와 docs/design/Menus.dc.html(생성기 menus.py)의 값이다.

#include "presentation/app_state.h"

#include "luil/ui/commands.h"
#include "luil/ui/menu_bar_element.h"
#include "luil/ui/menu_element.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    namespace command_ids {
        inline constexpr std::u8string_view open { u8"file.open" };
        inline constexpr std::u8string_view cleanup_locations { u8"file.cleanup-locations" };
        inline constexpr std::u8string_view open_folder { u8"file.open-folder" };
        inline constexpr std::u8string_view recent { u8"file.recent" };
        // 최근 항목은 이 앞붙이 뒤에 목록 번호(0부터)를 붙인다.
        inline constexpr std::u8string_view recent_prefix { u8"file.recent." };
        inline constexpr std::u8string_view recent_clear { u8"file.recent-clear" };
        inline constexpr std::u8string_view rescan { u8"file.rescan" };
        inline constexpr std::u8string_view stop_scan { u8"file.stop-scan" };
        inline constexpr std::u8string_view recycle { u8"file.recycle" };
        inline constexpr std::u8string_view reveal_root { u8"file.reveal-root" };
        inline constexpr std::u8string_view close_workspace { u8"file.close" };
        inline constexpr std::u8string_view settings { u8"file.settings" };
        inline constexpr std::u8string_view restart_elevated { u8"file.restart-elevated" };
        inline constexpr std::u8string_view exit { u8"file.exit" };

        inline constexpr std::u8string_view check_selected { u8"edit.check-selected" };
        inline constexpr std::u8string_view select_all { u8"edit.select-all" };
        inline constexpr std::u8string_view check_all { u8"edit.check-all" };
        inline constexpr std::u8string_view uncheck_all { u8"edit.uncheck-all" };
        inline constexpr std::u8string_view invert_checks { u8"edit.invert" };
        inline constexpr std::u8string_view check_class { u8"edit.check-class" };
        // 분류별 체크 항목은 이 앞붙이 뒤에 분류 이름(certain·candidate·review·dependency)을 붙인다.
        inline constexpr std::u8string_view check_class_prefix { u8"edit.check-class." };
        inline constexpr std::u8string_view reset_checks { u8"edit.reset-checks" };
        inline constexpr std::u8string_view copy_path { u8"edit.copy-path" };
        inline constexpr std::u8string_view reveal { u8"edit.reveal" };
        inline constexpr std::u8string_view find { u8"edit.find" };
        // 표에서 여러 행을 골랐을 때 우클릭 메뉴의 "N개 항목 체크" · "N개 항목 체크 해제"다(메뉴 막대·팔레트에는 없다).
        inline constexpr std::u8string_view check_selection { u8"edit.check-selection" };
        inline constexpr std::u8string_view uncheck_selection { u8"edit.uncheck-selection" };

        inline constexpr std::u8string_view zoom { u8"view.zoom" };
        inline constexpr std::u8string_view back { u8"view.back" };
        inline constexpr std::u8string_view forward { u8"view.forward" };
        inline constexpr std::u8string_view up { u8"view.up" };
        inline constexpr std::u8string_view home { u8"view.home" };
        inline constexpr std::u8string_view highlight { u8"view.highlight" };
        // 분류 강조 항목은 이 앞붙이 뒤에 "all"이나 분류 이름을 붙인다.
        inline constexpr std::u8string_view highlight_prefix { u8"view.highlight." };
        inline constexpr std::u8string_view highlight_all { u8"view.highlight.all" };
        inline constexpr std::u8string_view candidate_tree { u8"view.candidate-tree" };
        inline constexpr std::u8string_view hide_protected { u8"view.hide-protected" };
        inline constexpr std::u8string_view basis { u8"view.basis" };
        inline constexpr std::u8string_view basis_allocated { u8"view.basis.allocated" };
        inline constexpr std::u8string_view basis_logical { u8"view.basis.logical" };
        inline constexpr std::u8string_view theme { u8"view.theme" };
        inline constexpr std::u8string_view theme_system { u8"view.theme.system" };
        inline constexpr std::u8string_view theme_light { u8"view.theme.light" };
        inline constexpr std::u8string_view theme_dark { u8"view.theme.dark" };
        inline constexpr std::u8string_view panel { u8"view.panel" };
        inline constexpr std::u8string_view sidebar { u8"view.sidebar" };

        inline constexpr std::u8string_view add_rule { u8"rules.add-rule" };
        inline constexpr std::u8string_view add_exclusion { u8"rules.add-exclusion" };
        inline constexpr std::u8string_view mark_artifact { u8"rules.mark-artifact" };
        inline constexpr std::u8string_view mark_same_name { u8"rules.mark-same-name" };
        inline constexpr std::u8string_view mark_exclusion { u8"rules.mark-exclusion" };
        inline constexpr std::u8string_view manage_rules { u8"rules.manage" };
        inline constexpr std::u8string_view builtin { u8"rules.builtin" };
        // 기본 규칙 묶음 항목은 이 앞붙이 뒤에 묶음 키(`builtin_rule_group::key`)를 붙인다.
        inline constexpr std::u8string_view builtin_prefix { u8"rules.builtin." };
        inline constexpr std::u8string_view builtin_manage { u8"rules.builtin-manage" };
        inline constexpr std::u8string_view builtin_note { u8"rules.builtin-note" };

        inline constexpr std::u8string_view shortcuts { u8"help.shortcuts" };
        inline constexpr std::u8string_view palette { u8"help.palette" };
        inline constexpr std::u8string_view judgment { u8"help.judgment" };
        inline constexpr std::u8string_view open_logs { u8"help.logs" };
        inline constexpr std::u8string_view about { u8"help.about" };

        // 우클릭 메뉴에만 있는 꺼진 자리다.
        inline constexpr std::u8string_view ask_ai { u8"node.ask-ai" };
    }

    // 메뉴 막대의 메뉴 키다.
    inline constexpr std::u8string_view menu_file { u8"file" };
    inline constexpr std::u8string_view menu_edit { u8"edit" };
    inline constexpr std::u8string_view menu_view { u8"view" };
    inline constexpr std::u8string_view menu_rules { u8"rules" };
    inline constexpr std::u8string_view menu_help { u8"help" };

    // 규칙 ▸ 기본 규칙의 묶음 하나다. 묶음의 규칙을 disabled_rules에 함께 넣고 뺀다.
    struct builtin_rule_group
    {
        std::u8string_view key {};
        std::u8string_view label {};
        char32_t access_key { 0 };
        // 메뉴 오른쪽에 보이는 규칙 ID 글이다("CM-01~03").
        std::u8string_view rule_text {};
        std::span<const std::u8string_view> rules {};
    };

    [[nodiscard]] std::span<const builtin_rule_group> builtin_rule_groups() noexcept;
    [[nodiscard]] const builtin_rule_group* find_builtin_rule_group(std::u8string_view key) noexcept;

    // 묶음이 켜졌는가. 묶음의 규칙이 하나라도 꺼졌으면 거짓이다(섞여 있으면 꺼짐으로 보이고 누르면 모두 켠다).
    [[nodiscard]] bool builtin_group_enabled(const user_rule_set& rules, const builtin_rule_group& group);

    // 묶음을 켜고 끈다. 켜져 있으면 묶음의 규칙을 모두 끄고(끌 수 있는 것만, `can_disable_builtin_rule`), 아니면 모두 켠다.
    // 돌려주는 값은 바꾼 뒤 묶음이 켜졌는가다.
    bool toggle_builtin_group(user_rule_set& rules, const builtin_rule_group& group);

    // 빠른 지정 명령("산출물로 지정…", "같은 이름 모두 산출물로…", "예외로 지정…")을 지금 선택에 쓸 수 있는지다.
    // 메뉴 막대·우클릭 메뉴·상세 카드 단추가 이 한 함수의 답을 쓴다. 기준은 domain의 판정 우선순위(user_rules.h 머리 주석)다.
    struct quick_rule_availability
    {
        bool outside_workspaces { false };
        bool mark_artifact { false };
        std::u8string mark_artifact_reason {};
        bool mark_same_name { false };
        std::u8string mark_same_name_reason {};
        bool mark_exclusion { false };
        std::u8string mark_exclusion_reason {};
        // 선택이 예외 폴더(EX-*)로 보호한 항목이면 그 예외 ID다. 상세 카드가 "예외 편집…"을 보일 자리다.
        std::u8string exclusion_id {};
    };

    [[nodiscard]] quick_rule_availability assess_quick_rules(const app_state& state);

    // 규칙·예외 관리의 "이 작업 영역"이 가리킬 루트(절대 경로)다. 비면 묶을 곳이 없어 "이 작업 영역"이 꺼진다.
    //  - 작업 영역 하나로 열었으면 그 루트다. 연 곳이 없으면 비었다.
    //  - 폴더 열기면 고른 노드를 품은 찾은 작업 영역이다. 루트("전체")나 작업 영역 밖을 고르고 있으면 비었다 — 연 폴더 자신은
    //    작업 영역이 아니다(design.md 적용 범위). 첫 작업 영역으로 떨어뜨리면 표에서 본 경로(연 폴더 기준)로 쓴 상대 경로
    //    예외가 그 작업 영역 기준으로 읽혀 어디에도 맞지 않고, 지키려던 폴더가 후보와 함께 휴지통으로 간다.
    [[nodiscard]] std::u8string scope_workspace_path(const app_state& state);

    // 편집 ▸ 예외 폴더 추가…로 폴더를 고를 수 있는가다(모달은 따로 본다). 명령 표와 driver가 같은 답을 쓴다 — 켜진 명령이
    // 눌러도 조용히 아무 일도 하지 않으면 안 된다. 작업 영역 하나로 열었으면 스캔 중에도 된다.
    [[nodiscard]] bool add_exclusion_available(const app_state& state);

    // 아직 없는 기능의 자리가 꺼진 이유다(설정 ▸ 정보와 도움말 ▸ 정보의 "제3자 고지 열기").
    [[nodiscard]] const std::u8string& dialog_not_ready_reason();

    struct command_status
    {
        bool enabled { false };
        bool checked { false };
        // 상태에 따라 바뀌는 라벨이다("선택한 항목 체크" ↔ "선택한 항목 체크 해제"). 비면 표의 라벨이다.
        std::u8string label {};
        // 꺼진 이유다(단추 툴팁). 켜졌으면 빈다.
        std::u8string reason {};
        // 메뉴 오른쪽 글이다(단축키 대신 보이는 "2개 · 6.8 GB", 규칙 ID, 부모 폴더).
        std::u8string detail {};
        // 우클릭 메뉴의 짧은 이름도 동작으로 고른다. 언어마다 동사가 오는 자리가 다르다.
        bool unchecks { false };
    };

    // 정적 명령 표다. 단축키 판정(정책의 `match_command`)과 충돌 검사(`find_conflicts`)가 쓴다. 켜짐·체크는 기본값이다.
    [[nodiscard]] std::span<const luil::app_command> command_table();

    // 명령 표에서 라벨을 찾는다(동적 항목 포함). 없으면 빈 글이다.
    [[nodiscard]] std::u8string command_label(const app_state& state, std::u8string_view id);

    [[nodiscard]] command_status evaluate_command(const app_state& state, std::u8string_view id);

    // 지금 상태를 입힌 명령이다(팔레트·툴팁). 라벨·켜짐·체크가 evaluate_command를 따른다.
    [[nodiscard]] luil::app_command command_for(const app_state& state, std::u8string_view id);

    // 메뉴 막대의 항목 다섯이다.
    [[nodiscard]] std::vector<luil::menu_bar_item_config> menu_bar_items(const app_state& state);

    // 메뉴 하나의 항목이다(하위 메뉴는 children에 든다).
    [[nodiscard]] std::vector<luil::menu_item_config> menu_items(const app_state& state, std::u8string_view menu);

    // 명령 찾기의 목록이다. 하위 메뉴의 항목은 "분류 강조 ▸ 확실"처럼 부모 라벨을 붙인다. 꺼진 명령도 흐리게 보인다.
    [[nodiscard]] std::vector<luil::app_command> palette_commands(const app_state& state);

    // 크기 지도 칸·표 행의 우클릭 메뉴다(접근 키 없음, 단축키는 오른쪽 글로만).
    //  - 표에서 여러 행을 골랐으면 "N개 항목 체크" · "N개 항목 체크 해제" │ "경로 N개 복사"만이다(design.md 우클릭 메뉴).
    [[nodiscard]] std::vector<luil::menu_item_config> node_menu_items(const app_state& state);

    // 표 머리 막대의 분류 거르기 단추 메뉴다: 분류 강조 하위 메뉴와 같은 항목 + 구분선 + 보호 행 숨기기(접근 키 없음).
    [[nodiscard]] std::vector<luil::menu_item_config> filter_menu_items(const app_state& state);

    // 표에서 여러 행(산출물 행 둘 이상)을 골랐는가(app_state::selection_summary).
    [[nodiscard]] bool multi_selected(const app_state& state) noexcept;

    // 분류별 체크·분류 강조 명령이 가리키는 분류다. 그 명령이 아니면 nullopt다.
    [[nodiscard]] std::optional<display_class> command_class(std::u8string_view id) noexcept;

    // 단축키 글(메뉴·툴팁)이다. 단축키가 없으면 빈 글이다.
    [[nodiscard]] std::u8string command_shortcut_text(std::u8string_view id);

    // 둘째 단축키의 글이다(위로 = "Backspace"). 둘째 단축키가 없으면 빈 글이다. 도움말 단축키 탭이 첫 글과 "또는"으로 잇는다.
    [[nodiscard]] std::u8string command_extra_shortcut_text(std::u8string_view id);

    // 도구 단추·상세 카드 단추의 툴팁이다. 켜졌으면 "라벨 (단축키)", 꺼졌으면 이유다.
    [[nodiscard]] std::u8string command_tooltip_text(const app_state& state, std::u8string_view id);

    // 명령이 메뉴 막대 밖(우클릭 메뉴, 상세 카드 단추)에 설 때의 짧은 글이다. 메뉴 막대의 긴 글("선택한 폴더를 …")은 고른 것이
    // 무엇인지 말해야 하지만, 고른 것 바로 옆에 뜨는 자리는 짧게 쓴다(시안 Menus·MainV2). 짧은 글이 없는 명령은 메뉴 막대 글이다.
    enum class command_surface : std::uint8_t
    {
        node_menu,
        detail_card,
    };

    [[nodiscard]] std::u8string command_surface_label(const app_state& state, std::u8string_view id, command_surface surface);

    // 상세 카드 단추의 툴팁이다. 켜졌으면 하는 일 + 단축키("이 폴더와 그 아래를 지우지 않게 보호합니다 (Ctrl+E)"), 꺼졌으면 이유다.
    // 산출물로 지정이 짐작 판정(CM-06·CM-07) 위에서 켜졌으면 조건이 짐작보다 앞선다는 것을 덧붙인다.
    [[nodiscard]] std::u8string command_card_tooltip(const app_state& state, std::u8string_view id);
}
