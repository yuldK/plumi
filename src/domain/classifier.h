#pragma once

// 스캔 결과에 산출물 규칙(docs/research.md 3.4, docs/spec.md 5.1.1)을 적용해 판정을 만든다.
//
// 순수 함수다. 파일 시스템은 `scan_result`의 노드와 플래그로만 보고, 내용을 읽어야 하는 마커
// (`CMakeCache.txt`, 작업 영역 밖 `CMakeLists.txt`)는 `read_text_file` 포트로만 읽는다. 그래서 손으로 지은
// 가짜 트리와 가짜 읽기 함수로 전부 테스트할 수 있다.

#include "domain/artifact_model.h"
#include "domain/scan_model.h"
#include "domain/user_rules.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace wsc {
    // 경로가 같은지 본다. `/`와 `\`를 같게, 대소문자를 무시하고, 끝 구분자와 `\\?\` 접두를 무시한다.
    // 같은 CMakeCache.txt 안에서도 `s:/…`와 `S:/…`가 섞여 나오기 때문이다.
    [[nodiscard]] bool same_path(std::wstring_view a, std::wstring_view b) noexcept;

    // child가 parent 자신이거나 그 아래인지 본다. 비교 규칙은 `same_path`와 같다.
    [[nodiscard]] bool is_path_under(std::wstring_view child, std::wstring_view parent) noexcept;

    // 절대 경로의 텍스트 파일을 통째로 읽는다. 없거나 읽지 못하면 nullopt다.
    using read_text_file = std::function<std::optional<std::string>(const std::wstring& absolute_path)>;

    struct classify_options
    {
        // M(검토) 후보를 처음부터 체크해 둔다. A는 이 값과 무관하게 해제다.
        bool check_medium_by_default { false };
        // R2(다시 받기)가 든 후보를 처음부터 체크해 둔다.
        bool check_redownload_by_default { false };
        // 사용자 조건·예외·끈 내장 규칙이다. 우선순위는 domain/user_rules.h 머리 주석이 기준이다. 비면 내장 규칙만 쓴다.
        user_rule_set user_rules {};
        // 열기 방식이다. folder_of_workspaces면 루트 아래 작업 영역을 찾아 각자를 루트로 판정한다.
        open_mode mode { open_mode::workspace };
    };

    // 판정을 만든다. read_file이 비어 있으면 모든 마커를 읽지 못한 것으로 본다.
    [[nodiscard]] classification classify(const scan_result& result, const classify_options& options, const read_text_file& read_file);
}
