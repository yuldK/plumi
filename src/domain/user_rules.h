#pragma once

// 사용자가 더하는 산출물 조건과 예외 폴더다. 표준 라이브러리만 쓴다.
//
// 우선순위는 한 방향으로만 흐른다. 앞의 것이 뒤의 것을 이긴다. 화면에서는 "예외 폴더 › 보호 규칙 › 기본 규칙 › 산출물 조건"이다.
//  1. 예외 폴더(EX-…): 맞는 노드와 그 아래 전부를 보호(P)로 둔다. 어떤 후보도 그 노드를 품고 통째로 지우지 못하고,
//     품은 후보는 기존 경계(.git, 재분석 지점)와 같은 방식으로 나눠 지운다. 여러 예외가 맞으면 목록에서 앞선 켜진 예외를 근거로 쓴다.
//  2. 보호 규칙(PR-*, 그리고 CM-04처럼 카탈로그 등급이 P인 기본 규칙): 산출물 조건은 .git 경계, 재분석 지점, 소스 루트,
//     중첩 저장소, 인소스 빌드, 수동 파일 보호를 넘지 못한다. 이 규칙들은 끌 수 없다.
//  3. 확인한 기본 판정(CMake 마커로 확인한 빌드 트리 CM-01~03, 이름 규칙 VS-*·OT-*·CM-11·12): 같은 노드에 이 판정이 있으면
//     그것을 쓴다. 사용자가 끈 규칙은 없는 것으로 본다.
//  4. 산출물 조건(US-…): 남은 노드에 후보 판정을 낸다. 마커 없이 위치·이름으로 짐작만 한 기본 판정(CM-07 설치 위치 M,
//     CM-06 검토 A)보다는 앞선다 — 사람이 그 폴더를 안다고 말한 것이기 때문이다. 판정의 rule_id는 조건의 id이고 근거에
//     조건 이름과 패턴을 남긴다. 여러 조건이 맞으면 목록에서 앞선 켜진 조건 하나를 쓴다.
//  5. 짐작 판정(CM-07, CM-06): 조건이 맞지 않은 노드에만 낸다.
//
// 저장 위치는 앱 설정(%LOCALAPPDATA%)이다. 연 작업 영역 안에는 아무것도 쓰지 않는다(docs/spec.md 8.2).

#include "domain/artifact_model.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    // 조건이 무엇을 보고 맞추는지다. 패턴은 대소문자를 가리지 않고 `*`(구분자를 넘지 않는 0글자 이상),
    // `?`(구분자가 아닌 1글자), `**`(경로 조각 0개 이상, relative_path에서만)를 쓴다. `/`와 `\`는 같다.
    enum class user_match_kind : std::uint8_t
    {
        folder_name,    // 폴더 자기 이름이 맞는다. 예: "out", "cmake-build-*"
        file_name,      // 파일 자기 이름이 맞는다. 예: "*.pdb", "*.ilk"
        relative_path,  // 루트 기준 상대 경로가 통째로 맞는다(폴더·파일 모두). 예: "tools\*\bin", "**\generated"
        contains_file,  // 폴더 바로 아래에 이름이 맞는 파일이나 폴더가 있다. 예: "*.tlog", ".build-marker"
    };

    struct user_artifact_rule
    {
        // "US-1", "US-2" … 만들 때 한 번 정하고 고치지 않는다. 판정의 rule_id가 되고 표·근거에 보인다.
        std::u8string id {};
        // 사람이 붙인 이름이다. 비면 패턴을 보인다.
        std::u8string name {};
        bool enabled { true };
        user_match_kind kind { user_match_kind::folder_name };
        std::u8string pattern {};
        // 판정이 가질 분류·등급·비용이다. 등급은 certain·high·medium만, 비용은 r0~r2만 받는다(그 밖은 medium·r1로 읽는다).
        artifact_category category { artifact_category::intermediate };
        confidence grade { confidence::high };
        regen_cost cost { regen_cost::r1_rebuild };
        // 처음부터 체크해 둔다. 다른 저장소 소속이나 R2는 내장 규칙과 같은 설정을 따른다.
        bool default_checked { false };
        // 비면 모든 작업 영역에 쓴다. 아니면 이 절대 경로(작업 영역 루트)에서만 쓴다.
        std::u8string workspace {};

        // 값이 모두 같으면 같은 조건이다. 설정이 바뀌었는지(다시 판정할지)를 이 비교로 정한다.
        [[nodiscard]] bool operator==(const user_artifact_rule&) const = default;
    };

    struct user_exclusion
    {
        // "EX-1", "EX-2" … 보호 판정의 rule_id가 된다.
        std::u8string id {};
        bool enabled { true };
        user_match_kind kind { user_match_kind::relative_path };
        std::u8string pattern {};
        // 비면 모든 작업 영역에 쓴다. 아니면 이 절대 경로(작업 영역 루트)에서만 쓴다. 보호만 늘리는 쪽이라 그 작업 영역을
        // 품은 상위 폴더를 열거나 그 안의 하위 폴더를 열어도 이 경로 기준으로 맞춘다(조건의 workspace는 넓히지 않는다).
        // relative_path 패턴이 절대 경로면 그 경로 하나만 맞춘다.
        std::u8string workspace {};
        // 사람이 남기는 메모다("손으로 받은 SDK" 같은 것).
        std::u8string note {};
        // 작업 영역 루트나 작업 영역을 품은 폴더를 가리켜 만든 예외의 기준 폴더(절대 경로)다. 비어 있지 않으면 범위(workspace)를
        // 이 폴더에 묶고 어떤 열기 방식으로 열어도 풀 수 없다 — 패턴이 이 폴더 기준이라 "모든 작업 영역"이 되면 그 작업 영역을
        // 따로 열 때 보호가 풀린다. 비었으면(옛 예외) 화면이 연 곳으로 추론한다(exclusion_scope_locked).
        std::u8string locked_base {};

        // 메모도 비교에 든다. 판정 근거에 보이기 때문이다.
        [[nodiscard]] bool operator==(const user_exclusion&) const = default;
    };

    struct user_rule_set
    {
        std::vector<user_artifact_rule> rules {};
        std::vector<user_exclusion> exclusions {};
        // 끈 기본 규칙 ID다(OT-09 같은 것). 등급이 P인 규칙은 끌 수 없어 들어 있어도 무시한다.
        std::vector<std::u8string> disabled_rules {};

        [[nodiscard]] bool empty() const noexcept
        {
            return rules.empty()
                && exclusions.empty()
                && disabled_rules.empty();
        }

        // 순서도 비교에 든다. 같은 곳에 맞는 조건 가운데 위에 있는 것이 이기므로 순서만 바뀌어도 판정이 달라질 수 있다.
        [[nodiscard]] bool operator==(const user_rule_set&) const = default;
    };

    // 패턴이 글과 맞는지 본다. 위 user_match_kind의 문법이다. path_mode가 거짓이면 `**`도 `*`처럼 읽는다.
    [[nodiscard]] bool match_wildcard(std::u8string_view pattern, std::u8string_view text, bool path_mode) noexcept;

    // 기본 규칙을 끌 수 있는지 본다. 카탈로그 등급이 P인 규칙(PR-*, CM-04)과 카탈로그에 없는 ID는 끌 수 없다.
    [[nodiscard]] bool can_disable_builtin_rule(std::u8string_view rule_id) noexcept;

    // 이 기본 판정이 난 노드에서도 산출물 조건이 이기는지 본다. 위 우선순위 4번의 짐작 판정(CM-06, CM-07)만 참이다.
    // 화면은 이 값으로 "산출물로 지정…"을 켜고 끈다 — 분류기와 같은 기준을 써야 눌러도 아무 일이 없는 명령이 생기지 않는다.
    [[nodiscard]] bool user_rule_overrides_builtin(std::u8string_view rule_id) noexcept;

    [[nodiscard]] const user_artifact_rule* find_user_rule(const user_rule_set& rules, std::u8string_view id) noexcept;
    [[nodiscard]] const user_exclusion* find_user_exclusion(const user_rule_set& rules, std::u8string_view id) noexcept;

    // 새 조건·예외 ID를 정한다. 지금 있는 것 중 가장 큰 번호 + 1이다("US-3" 다음은 "US-4").
    [[nodiscard]] std::u8string next_user_rule_id(const user_rule_set& rules);
    [[nodiscard]] std::u8string next_user_exclusion_id(const user_rule_set& rules);

    // 사람이 읽는 이름이다("폴더 이름", "파일 이름", "상대 경로", "안에 든 파일").
    [[nodiscard]] std::u8string_view user_match_kind_name(user_match_kind value) noexcept;
}
