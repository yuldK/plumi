#pragma once

// 빠른 지정 대화상자(시안 QuickRule, design.md "빠른 지정")의 상태와 순수 계산이다. 화면(views/quick_rule_dialog)과 driver가 함께 쓴다.
//
// 대화상자는 고른 노드 하나에서 산출물 조건 하나나 예외 폴더 하나를 만든다. 고칠 것은 이 상태 하나에만 들고, "조건 만들기"·
// "예외로 지정"에서만 설정의 user_rules에 더한다. 미리 보기는 규칙·예외 관리와 같은 계산(compute_rules_preview)을
// "저장된 규칙 + 이 항목 하나"로 작업 스레드에서 돌린 결과다.

#include "domain/artifact_model.h"
#include "domain/user_rules.h"
#include "presentation/rules_editor.h"

#include "luil/text/text_edit.h"
#include "luil/ui/ui_interaction.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace wsc {
    struct app_state;

    enum class quick_rule_kind : std::uint8_t
    {
        // 산출물로 지정 → 산출물 조건(US-n)
        artifact,
        // 예외로 지정 → 예외 폴더(EX-n)
        exclusion,
    };

    // "무엇을 맞출까요"·"무엇을 남길까요"의 선택지다.
    enum class quick_rule_choice : std::uint8_t
    {
        // 이 폴더만 = 상대 경로 + 대상의 작업 영역 기준 경로
        this_folder,
        // 같은 이름 모두 = 폴더 이름(파일이면 파일 이름) + 대상 이름
        same_name,
        // 직접 입력 = 맞출 것 + 패턴(산출물 쪽에만 있다)
        custom,
    };

    // 대상의 지금 판정이다. 예외 대화상자의 배지와 안내 상자가 고른다.
    enum class quick_rule_target_state : std::uint8_t
    {
        // 판정 없음(기타)
        none,
        // 그 노드 자신이 후보(C·H·M·A)다
        candidate,
        // 다른 후보의 안쪽이다(나눠 지우게 된다)
        inside_candidate,
        // 보호(P)다
        protected_,
    };

    struct quick_rule_state
    {
        quick_rule_kind kind { quick_rule_kind::artifact };

        // ── 대상 ──
        // 스캔 루트 기준 상대 경로다(선택 키). 저장할 때 이 노드가 남아 있는지 다시 본다.
        std::u8string target {};
        std::u8string absolute {};
        // 대상을 품은 작업 영역 루트(절대 경로)다. "이 작업 영역" 범위가 이 값이다.
        std::u8string workspace {};
        // 작업 영역 루트 기준 상대 경로다("이 폴더만"의 패턴).
        std::u8string relative {};
        // 대상 이름이다("같은 이름 모두"의 패턴).
        std::u8string leaf {};
        bool directory { true };
        // 대상 상자 아래 줄이다("310 MB · 파일 212개 · 지금 판정 없음(기타)").
        std::u8string facts {};
        quick_rule_target_state target_state { quick_rule_target_state::none };
        // 지금 판정의 규칙 ID·등급·비용이다(판정이 없으면 빈 ID).
        std::u8string verdict_rule {};
        confidence verdict_grade { confidence::needs_ai };
        regen_cost verdict_cost { regen_cost::r1_rebuild };
        // 지금 판정의 화면 분류 이름이다("검토", "후보").
        std::u8string verdict_class {};
        // 대상을 품은 후보의 상대 경로다(inside_candidate일 때).
        std::u8string covering {};
        // 대상이 지금 체크돼 있다(예외 안내 상자의 "체크도 풀립니다").
        bool checked { false };
        // 대상이 찾은 작업 영역 안이 아니다(폴더 열기의 작업 영역 루트나 밖). 산출물 조건은 연 폴더를 범위로 받지 않아
        // "이 폴더만"과 "이 작업 영역"이 어디에도 맞지 않는다 — 산출물 쪽에서는 둘을 끄고 "같은 이름 모두 · 모든 작업 영역"만 둔다.
        bool outside_workspaces { false };

        // ── 선택 ──
        quick_rule_choice choice { quick_rule_choice::this_folder };
        // 선택지 줄 오른쪽의 "N곳"이다. 열면 미리 보기 작업 스레드가 한 번 센다. 다 셀 때까지 counts_ready가 거짓이다.
        std::size_t this_count { 0 };
        std::size_t same_count { 0 };
        bool counts_ready { false };
        // 직접 입력의 맞출 것과 패턴이다.
        user_match_kind custom_kind { user_match_kind::folder_name };
        luil::text::text_edit_state pattern {};
        // 산출물 쪽 이름, 예외 쪽 메모다.
        luil::text::text_edit_state name {};
        luil::text::text_edit_state note {};
        std::optional<luil::text_composition_event> composition {};
        confidence grade { confidence::high };
        regen_cost cost { regen_cost::r1_rebuild };
        bool default_checked { true };
        bool this_workspace { true };
        // 사용자가 적용 범위를 한 번 바꿨다. 그 뒤로는 선택지를 바꿔도 범위를 따라 바꾸지 않는다.
        bool scope_touched { false };
        // 예외 대상이 폴더 열기의 작업 영역 루트 자신이거나 작업 영역을 품은 폴더다(exclusion_scope_locked). 경로가 연 폴더 기준이라
        // 범위를 연 폴더에 묶어 둔다 — "모든 작업 영역"으로 저장하면 그 작업 영역을 따로 열 때 보호가 풀린다.
        bool scope_locked { false };
        // 직접 입력의 "맞출 것" 드롭다운이 열렸다.
        bool kind_open { false };
        // 설정 파일에 쓰지 못했다. 대화상자는 그대로 두고 꼬리에 알린다.
        std::u8string save_error {};
        // 쓴 글이 있는데 창을 닫으려 했다. "쓴 내용을 저장할까요?"를 띄운다.
        bool confirm_close { false };

        // 만들 항목의 ID다(열 때 정한다. 저장할 때 다시 정한다).
        std::u8string item_id {};

        // 바뀔 때마다 오른다. 미리 보기가 어느 판의 것인지 견준다.
        std::uint64_t revision { 1 };
        std::shared_ptr<const rules_preview_result> preview {};
        std::uint64_t preview_revision { 0 };
    };

    // 열 때 고를 선택지다. 산출물 쪽은 "이 폴더만"(Ctrl+M)·"같은 이름 모두"(같은 이름 모두 산출물로…), 예외 쪽은 "이 폴더만"이다.
    // 대상을 지금 선택에서 읽는다. 작업 영역 안의 폴더·파일이 아니면(루트, 밖) nullopt이고 error에 이유를 넣는다.
    [[nodiscard]] std::optional<quick_rule_state> make_quick_rule(const app_state& state, quick_rule_kind kind, quick_rule_choice choice, std::u8string* error);
    // 선택지의 "N곳"을 셀 대상이다. mode는 저장된 판정의 열기 방식이다.
    [[nodiscard]] quick_count_request quick_rule_count_request(const quick_rule_state& quick, open_mode mode);

    // 선택지를 바꾼다. 직접 입력을 고르면 직전 선택지의 종류·패턴으로 칸을 채운다. 범위를 손대지 않았으면 선택지의 기본으로 맞춘다
    // ("이 폴더만" = 이 작업 영역, "같은 이름 모두" = 모든 작업 영역).
    void set_quick_choice(quick_rule_state& quick, quick_rule_choice choice);

    // 사람이 쓴 글이 있다(이름·메모, 직접 입력한 패턴). 창을 닫으려 하면 묻는다 — 말없이 버리면 쓴 것을 잃는다.
    [[nodiscard]] bool quick_rule_has_typed(const quick_rule_state& quick) noexcept;
    // 대화상자가 떠 있는 사이 다시 스캔으로 대상이 사라졌을 때의 글이다. 쓴 글은 "자세히 편집…"으로 옮길 수 있다.
    inline constexpr std::u8string_view quick_target_gone_text { u8"대상 폴더가 사라졌습니다 — 쓴 내용은 \"자세히 편집…\"으로 옮길 수 있습니다" };
    // 스캔·판정하는 중에 저장을 눌렀을 때의 글이다. 대상은 아직 있을 수 있다 — 끝나면 대상을 다시 보고 이 글을 걷는다.
    inline constexpr std::u8string_view quick_wait_scan_text { u8"스캔을 마친 뒤 저장할 수 있습니다 — 쓴 내용은 그대로 둡니다" };

    // 산출물 쪽인데 대상이 작업 영역 안이 아니다(`quick_rule_state::outside_workspaces`). "이 폴더만"과 "이 작업 영역"을 끈다.
    [[nodiscard]] bool quick_rule_outside(const quick_rule_state& quick) noexcept;

    // 지금 선택의 맞출 것과 패턴이다.
    [[nodiscard]] user_match_kind quick_rule_match_kind(const quick_rule_state& quick) noexcept;
    [[nodiscard]] std::u8string quick_rule_pattern(const quick_rule_state& quick);

    // 패턴 오류다(조건 탭과 같은 검사). 비면 만들 수 있다.
    [[nodiscard]] std::u8string quick_rule_error(const quick_rule_state& quick);

    // 만들 항목이다. id는 quick.item_id다.
    [[nodiscard]] user_artifact_rule quick_rule_condition(const quick_rule_state& quick);
    [[nodiscard]] user_exclusion quick_rule_exclusion(const quick_rule_state& quick);

    // 저장된 규칙에 이 항목 하나를 더한 규칙이다(미리 보기·저장이 같은 값을 쓴다).
    [[nodiscard]] user_rule_set quick_rule_applied(const user_rule_set& saved, const quick_rule_state& quick);

    // 미리 보기 줄이다(design.md 빠른 지정). 굵은 요약 + 보조 덧글이고, 맞는 곳이 없으면 warning이다.
    struct quick_rule_preview_line
    {
        std::u8string headline {};
        std::u8string detail {};
        bool warning { false };
        // 아직 세는 중이다.
        bool pending { false };
    };

    [[nodiscard]] quick_rule_preview_line quick_rule_preview_text(const quick_rule_state& quick);
    // 직접 입력 패턴이 거의 모든 곳에 맞으면 그 주의 글이다(규칙·예외 관리 패턴 칸과 같은 문턱·글, broad_pattern_warning).
    // 지금 글로 센 미리 보기가 올 때까지는 빈 글이다 — "N곳"은 작업 스레드가 센다.
    [[nodiscard]] std::u8string quick_rule_broad_warning(const quick_rule_state& quick);

    // 예외 대화상자의 안내 상자다. 판정 없는 대상이면 nullopt다.
    struct quick_rule_notice
    {
        std::u8string title {};
        std::u8string body {};
        // 제목이 이 경로로 시작한다(대상을 품은 후보). 대화상자는 이 앞부분을 가운데 줄임으로 그려 후보 폴더 이름(끝)을 남긴다.
        std::u8string title_path {};
    };

    [[nodiscard]] std::optional<quick_rule_notice> quick_rule_notice_of(const quick_rule_state& quick);

    // 저장 뒤 알림 글이다. 조건은 "조건 US-2를 만들었습니다", 예외는 "예외로 지정했습니다 — <패턴>"이다.
    [[nodiscard]] std::u8string quick_rule_saved_text(const quick_rule_state& quick);

    // 주제 조사("은"/"는")다. 끝 글자의 받침으로 고른다(object_particle과 같은 기준).
    [[nodiscard]] std::u8string_view topic_particle(std::u8string_view word) noexcept;
}
