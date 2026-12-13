#pragma once

// 사용자가 더하는 산출물 조건과 예외 폴더다. 표준 라이브러리만 쓴다.
//
// 우선순위는 한 방향으로만 흐른다. 앞의 것이 뒤의 것을 이긴다.
//  1. 사용자 예외: 맞는 노드와 그 아래 전부를 보호(P)로 둔다. 어떤 후보도 그 노드를 품고 통째로 지우지 못하고,
//     품은 후보는 기존 경계(.git, 재분석 지점)와 같은 방식으로 나눠 지운다.
//  2. 내장 보호(PR-*): 사용자 조건은 .git 경계, 재분석 지점, 소스 루트, 중첩 저장소, 수동 파일 보호를 넘지 못한다.
//     PR-* 규칙은 끌 수 없다.
//  3. 내장 후보 규칙(CM-*, VS-*, OT-*): 같은 노드에 내장 판정이 있으면 내장 판정을 쓴다. 사용자가 끈 규칙은 없는 것으로 본다.
//  4. 사용자 조건: 남은 노드에 후보 판정을 낸다. 판정의 rule_id는 조건의 id(US-…)이고 근거에 조건 이름과 패턴을 남긴다.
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
    };

    struct user_exclusion
    {
        // "EX-1", "EX-2" … 보호 판정의 rule_id가 된다.
        std::u8string id {};
        bool enabled { true };
        user_match_kind kind { user_match_kind::relative_path };
        std::u8string pattern {};
        // 비면 모든 작업 영역에 쓴다. 아니면 이 절대 경로(작업 영역 루트)에서만 쓴다.
        std::u8string workspace {};
        // 사람이 남기는 메모다("손으로 받은 SDK" 같은 것).
        std::u8string note {};
    };

    struct user_rule_set
    {
        std::vector<user_artifact_rule> rules {};
        std::vector<user_exclusion> exclusions {};
        // 끈 내장 규칙 ID다(OT-09 같은 것). PR-*는 끌 수 없어 들어 있어도 무시한다.
        std::vector<std::u8string> disabled_rules {};

        [[nodiscard]] bool empty() const noexcept
        {
            return rules.empty()
                && exclusions.empty()
                && disabled_rules.empty();
        }
    };

    // 패턴이 글과 맞는지 본다. 위 user_match_kind의 문법이다. path_mode가 거짓이면 `**`도 `*`처럼 읽는다.
    [[nodiscard]] bool match_wildcard(std::u8string_view pattern, std::u8string_view text, bool path_mode) noexcept;

    // 내장 규칙을 끌 수 있는지 본다. PR-*와 카탈로그에 없는 ID는 끌 수 없다.
    [[nodiscard]] bool can_disable_builtin_rule(std::u8string_view rule_id) noexcept;

    [[nodiscard]] const user_artifact_rule* find_user_rule(const user_rule_set& rules, std::u8string_view id) noexcept;
    [[nodiscard]] const user_exclusion* find_user_exclusion(const user_rule_set& rules, std::u8string_view id) noexcept;

    // 새 조건·예외 ID를 정한다. 지금 있는 것 중 가장 큰 번호 + 1이다("US-3" 다음은 "US-4").
    [[nodiscard]] std::u8string next_user_rule_id(const user_rule_set& rules);
    [[nodiscard]] std::u8string next_user_exclusion_id(const user_rule_set& rules);

    // 사람이 읽는 이름이다("폴더 이름", "파일 이름", "상대 경로", "안에 든 파일").
    [[nodiscard]] std::u8string_view user_match_kind_name(user_match_kind value) noexcept;
}
