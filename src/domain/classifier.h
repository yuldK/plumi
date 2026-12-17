#pragma once

// 스캔 결과에 산출물 규칙(docs/research.md 3.4, docs/spec.md 5.1.1)을 적용해 판정을 만든다.
//
// 순수 함수다. 파일 시스템은 `scan_result`의 노드와 플래그로만 보고, 내용을 읽어야 하는 마커
// (`CMakeCache.txt`, 작업 영역 밖 `CMakeLists.txt`)는 `read_text_file` 포트로만 읽는다. 그래서 손으로 지은
// 가짜 트리와 가짜 읽기 함수로 전부 테스트할 수 있다.

#include "domain/artifact_model.h"
#include "domain/cleanup_location.h"
#include "domain/scan_model.h"
#include "domain/user_rules.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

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
        // 어떤 판정도 처음부터 체크하지 않는다(default_checked가 모두 거짓). 후보·등급·근거는 그대로다. 설정 파일을 읽지 못하거나
        // 깨져 사용자 규칙·예외 없이 시작한 실행에서 켠다 — 예외로 지키던 폴더가 후보로 보여도 저절로 체크되지 않는다.
        bool suppress_default_checks { false };
        // 빠른 정리는 지정한 위치의 전용 규칙만 적용한다. 사용자 예외는 일반 판정처럼 유지한다.
        std::optional<cleanup_location> cleanup {};

        // 같은 스캔에 같은 값이면 같은 판정이 나온다. 다시 판정할지를 이 비교로 정한다.
        [[nodiscard]] bool operator==(const classify_options&) const = default;
    };

    // 판정을 만든다. read_file이 비어 있으면 모든 마커를 읽지 못한 것으로 본다.
    //  - 작업 스레드에서 불러도 된다: 전역·정적 가변 상태가 없고(정적인 것은 constexpr 표와 규칙 카탈로그뿐이다),
    //    result·options를 읽기만 하며 상태는 호출마다 새로 만드는 판정기 안에만 있다. 같은 const scan_result를 여러
    //    스레드가 함께 넘겨도 된다. read_file은 부른 스레드에서 돈다 — 넘기는 쪽이 그 스레드에서 써도 되는 함수를 준다.
    //  - 아래 미리 보기·열기 방식 함수도 같은 조건이다.
    //  - cancel은 미리 보기처럼 버려질 수 있는 계산의 멈춤 신호다. 멈추라고 하면 폴더 몇천 개 안에서 걸음을 끊고 덜 된 판정을
    //    돌려준다 — 스캔 뒤의 판정과 미리 보기 모두 멈춘 결과는 쓰지 않고 버린다.
    [[nodiscard]] classification classify(const scan_result& result, const classify_options& options, const read_text_file& read_file, std::stop_token cancel = {});

    // 연 폴더 바로 아래의 프로젝트·솔루션 파일과 .git 표지를 본다.
    [[nodiscard]] bool is_workspace_root(const scan_result& result, node_index index);

    // 열기 직전에는 이 이름을 직접 조회해 큰 폴더의 파일을 모두 열거하지 않는다.
    inline constexpr std::array<std::u8string_view, 7> project_manifest_names {
        u8"package.json", u8"pyproject.toml", u8"Cargo.toml", u8"pom.xml", u8"build.gradle", u8"build.gradle.kts", u8"go.mod"
    };

    // 위 이름과 .NET 프로젝트 파일이다. CMake와 솔루션은 별도 표지다.
    [[nodiscard]] bool is_project_manifest_name(std::u8string_view name) noexcept;
    [[nodiscard]] bool is_solution_file_name(std::u8string_view name) noexcept;

    // 여러 작업 영역을 찾을 때만 적용한다. 빌드 결과로 복사된 프로젝트 파일을 별도 작업 영역으로 세지 않는다.
    enum class workspace_search
    {
        all,
        without_manifests,
        none,
    };

    [[nodiscard]] workspace_search workspace_search_in(workspace_search parent, std::u8string_view directory) noexcept;

    // 스캔 중 목록과 최종 판정이 같은 표지와 우선순위를 쓴다. 디스크 열거 순서와 크기순은 다를 수 있다.
    struct workspace_files
    {
        bool visual_studio { false };
        bool project { false };

        void observe(const scan_node& file, workspace_search search) noexcept;
        [[nodiscard]] std::optional<workspace_kind> kind(bool has_git, bool has_cmake_lists) const noexcept;
    };

    // 실제로 쓸 열기 방식이다. 폴더 열기(folder_of_workspaces)로 연 폴더 자신이 작업 영역 루트면 작업 영역 하나로 연다
    // (그 안의 중첩 저장소가 경계가 되어 "다른 저장소 소속"이 바르게 선다). 그 밖에는 요청한 방식 그대로다.
    // 스캔과 판정 사이에서 부르고, 화면은 classification.mode로 바뀐 것을 안다.
    [[nodiscard]] open_mode effective_open_mode(const scan_result& result, open_mode requested);

    // 사용자 조건 하나가 맞는 노드다(노드 번호 오름차순). 판정과 같은 맞춤 코드·같은 범위를 탄다:
    //  - 범위(workspace)가 지금 판정 범위에 맞지 않으면 맞지 않는다. 꺼진 조건은 아무것도 맞지 않는다.
    //  - 작업 영역 루트(anchor) 자신은 맞지 않는다. 폴더 열기면 찾은 작업 영역마다 그 루트가 anchor다.
    //  - 판정은 맞은 곳에서 멈추지만 여기서는 안쪽 맞춤도 돌려준다. .git·재분석 지점 안은 보지 않는다.
    //  - 프로젝트 정의·설정 파일처럼 판정이 맞춰 보기 전에 거르는 곳도 맞는 곳으로 돌려준다(묶음은 not_judged).
    //  - cancel은 classify와 같다(멈추면 덜 모은 목록이다).
    [[nodiscard]] std::vector<node_index> user_rule_matches(const scan_result& result, const user_artifact_rule& rule, open_mode mode, std::stop_token cancel = {});

    // 사용자 예외 하나가 맞는 노드다. 판정의 matching_exclusion(범위를 넓힌 맞춤·연 폴더 기준·절대 경로)을 그대로 탄다.
    // 폴더 열기면 작업 영역 밖(연 폴더 기준)도 본다. 같은 예외가 이미 덮은 자손은 중복해 세지 않는다.
    [[nodiscard]] std::vector<node_index> user_exclusion_matches(const scan_result& result, const user_exclusion& exclusion, open_mode mode, std::stop_token cancel = {});

    // 산출물 조건 미리 보기의 묶음이다(design.md "v0.2 화면 명세 ▸ 산출물 조건 탭").
    enum class rule_preview_group : std::uint8_t
    {
        // 이 조건이 그 노드의 판정이 되고, 기본 규칙의 짐작을 이긴 것이 아니다. "새로 후보가 됩니다".
        new_candidate,
        // 이 조건이 짐작 판정(CM-06·CM-07)을 이겼다. "짐작 판정을 대신합니다". rule_id가 대신한 판정이다.
        replaces_guess,
        // 다른 판정이 이 노드나 그 조상을 먼저 잡았다. "다른 규칙이 먼저입니다". rule_id가 먼저 잡은 판정이고,
        // inside면 그 판정의 후보 안이다("CM-01 안"), 아니면 같은 노드다("VS-08", "US-1 먼저", "예외 EX-1", "보호 PR-02").
        other_rule_first,
        // 같은 조건이 잡은 후보의 안쪽이다. 바깥 행에 이미 들어 있어 따로 세지 않는다(크기를 두 번 더하지 않는다).
        inside_own_candidate,
        // 맞았지만 판정이 없다. 판정이 맞춰 보기 전에 거른 곳(프로젝트 정의·설정 파일, 설정 폴더 안 파일)과
        // 경계(PR-02) 안처럼 자기만 칠하는 판정의 아래다. 지울 대상이 되지 않는다.
        not_judged,
    };

    struct rule_preview_entry
    {
        node_index node { no_node };
        rule_preview_group group { rule_preview_group::not_judged };
        // replaces_guess면 대신한 짐작 판정(CM-06·CM-07), other_rule_first면 먼저 잡은 판정의 ID다.
        std::u8string rule_id {};
        // other_rule_first에서 다른 후보의 안쪽인지다.
        bool inside { false };
        // new_candidate·replaces_guess·inside_own_candidate면 그 판정의 처음 체크다.
        bool default_checked { false };
        // 노드를 덮는 판정의 인덱스다(not_judged면 no_verdict).
        static constexpr std::size_t no_verdict { static_cast<std::size_t>(-1) };
        std::size_t verdict_index { no_verdict };
    };

    // 사본(draft) 규칙으로 만든 판정과 그 조건의 맞는 노드(user_rule_matches)를 견줘 묶는다. 순수 함수다.
    // matched와 같은 순서로 돌려준다.
    [[nodiscard]] std::vector<rule_preview_entry> group_rule_preview(
        const classification& draft
        , std::u8string_view rule_id
        , const std::vector<node_index>& matched
    );
}
