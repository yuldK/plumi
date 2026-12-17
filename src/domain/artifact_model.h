#pragma once

// 산출물 판정의 값 타입이다. 표준 라이브러리만 쓴다.
//
// 규칙 ID(CM-01, VS-01, PR-02 …)와 등급·비용의 뜻은 docs/research.md 3장과 docs/spec.md 6장이 기준이다.

#include "domain/scan_model.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    // 신뢰도 등급이다. 순서가 곧 강도다 — 값이 작을수록 확실하다. 보호 강등은 큰 쪽(max)을 고른다.
    enum class confidence : std::uint8_t
    {
        certain,      // C: CMake 마커로 확인한 빌드 트리
        high,         // H: 마커가 있는 VS 출력·.vs·고아 빌드 트리
        medium,       // M: 이름만 맞거나 복사된 빌드 트리
        needs_ai,     // A: 규칙으로 판단할 수 없다
        protected_,   // P: 지우면 안 된다
    };

    // 다시 만드는 비용이다.
    enum class regen_cost : std::uint8_t
    {
        r0_instant,        // 저절로 다시 생긴다(__pycache__)
        r1_rebuild,        // 다시 빌드하면 된다
        r2_redownload,     // 네트워크에서 다시 받아야 한다(_deps, vcpkg_installed, *-prep)
        r3_irreplaceable,  // 다시 만들 수 없다
    };

    enum class artifact_category : std::uint8_t
    {
        build_tree,
        intermediate,
        final_output,
        install_output,
        ide_cache,
        dependency_cache,
        generated_source,
        test_output,
        package,
        user_settings,
        source,
        container,
        boundary,
        link,
        unknown,
        cache,
        temporary,
    };

    // 화면의 분류(색)다. 트리맵·범례·표가 같은 표를 쓴다.
    enum class display_class : std::uint8_t
    {
        certain,     // 확실: C
        candidate,   // 후보: H
        review,      // 검토: M·A
        dependency,  // 의존성: R2를 가진 C·H
        protected_,  // 보호: P(경계·링크 포함)
        other,       // 기타: 판정 없음(소스 등)
    };

    enum class delete_unit_kind : std::uint8_t
    {
        whole,  // 노드 통째로
        split,  // 경계·링크를 피해 나눈 하위 단위들(`split_units`)
        none,   // 지울 수 없다
    };

    // PR-02가 찾은 저장소 경계다. .git 파일에서 종류를 알 수 없으면 일반 저장소로 본다.
    enum class git_boundary_kind : std::uint8_t
    {
        none,
        repository,
        worktree,
        submodule,
    };

    // 규칙의 메타데이터다. 판정 함수와 떼어 두어 나중에 JSON 규칙 파일로 넓힐 수 있게 한다.
    struct artifact_rule
    {
        std::u8string_view id {};
        std::u8string_view name {};
        artifact_category category { artifact_category::unknown };
        confidence base_confidence { confidence::needs_ai };
        regen_cost cost { regen_cost::r1_rebuild };
        std::u8string_view summary {};
    };

    struct verdict
    {
        node_index node { no_node };
        // 최종 결정 규칙의 ID다. 내장 규칙(CM-01 …)이거나 사용자 조건·예외(US-…, EX-…)다.
        //  - 사용자 조건은 설정이 바뀌면 사라질 수 있어 카탈로그를 가리키지 않고 값을 들고 있다.
        std::u8string rule_id {};
        artifact_category category { artifact_category::unknown };
        confidence grade { confidence::needs_ai };
        regen_cost cost { regen_cost::r1_rebuild };
        // 하위에 다시 받아야 하는 폴더(_deps, vcpkg_installed)가 있다.
        bool contains_redownload { false };
        // 확인된 빌드 트리의 FetchContent 복제본이다. 로컬 변경 여부는 확인할 수 없다.
        bool contains_fetchcontent_clone { false };
        // 사람이 읽는 근거다. 예: "CMakeCache.txt + CMakeFiles/", "CMAKE_HOME_DIRECTORY = S:/Lusain/cyella".
        std::vector<std::u8string> evidence {};
        delete_unit_kind unit { delete_unit_kind::whole };
        std::vector<node_index> split_units {};
        // 통째 삭제를 막은 노드다(.git 경계, 재분석 지점, 수동 파일).
        std::vector<node_index> blockers {};
        // 처음에 체크해 둘지다. C·H → true, 단 R2와 다른 저장소 소속은 false.
        bool default_checked { false };
        // 임시 파일과 도구를 특정할 수 없는 캐시는 사용자 확인 없이 자동·일괄 체크하지 않는다.
        bool manual_only { false };
        // CMake 빌드 트리면 그 안의 CMakeCache.txt 상대 경로다. 삭제 직전 재검증에 쓴다.
        std::u8string expected_marker {};
        // 수동 파일 의심 때문에 등급이 내려갔거나 기본 체크에서 빠진 후보다. 화면의 묶음 체크(모두·분류별·반전)는 이 행을
        // 새로 체크하지 않고, 삭제 확인 상자는 경고 묶음과 "목록을 확인했습니다"를 요구한다. 근거 글을 읽지 않으려고 따로 둔다.
        //  - 서는 선: 수동 파일 의심이 걸렸고 (산출물 조건 후보이거나, 다른 저장소 강등 전 등급이 C가 아니다).
        //  - CMake 마커로 확인한 빌드 트리(C, CM-01·CM-05)는 의심이 걸려도 등급·기본 체크를 지키고 이름만 보이므로 세우지 않는다.
        //    그 트리가 다른 저장소 소속으로 H가 되어도 마찬가지다 — 내린 이유가 수동 파일이 아니다.
        //  - 보호로 바뀐 판정(PR-07)에서는 지운다.
        bool handwritten_suspect { false };
        // 수동 파일 의심으로 찾은 이름이다(후보 기준 상대 경로, 최대 5개). handwritten_suspect와 상관없이 의심이 걸리면 채운다.
        std::vector<std::u8string> handwritten_names {};
        // 사용자 산출물 조건에 자리를 내준 짐작 판정의 ID다(CM-06·CM-07, 아니면 빈 값). rule_id는 US-…다.
        std::u8string yielded_rule_id {};
        // 저장소가 다르다는 경고와 개수는 근거 문구의 번역에 좌우되지 않아야 한다.
        bool foreign_repository { false };
        git_boundary_kind git_boundary { git_boundary_kind::none };
    };

    // 폴더를 어떻게 열었는지다.
    enum class open_mode : std::uint8_t
    {
        // 연 폴더 하나가 작업 영역이다(v0.1의 방식).
        workspace,
        // 연 폴더 아래의 작업 영역들을 찾아 각자를 루트로 판정한다(S8, "특정 폴더 선택").
        //  - 연 폴더 자신은 작업 영역이 아니다. 찾은 작업 영역 안의 중첩 저장소는 그 작업 영역의 경계로 남는다.
        folder_of_workspaces,
    };

    // 찾은 작업 영역의 종류다. 여럿이 맞으면 위에 있는 것을 고른다.
    enum class workspace_kind : std::uint8_t
    {
        cmake,          // 바로 아래에 CMakeLists.txt가 있다
        visual_studio,  // 솔루션 또는 .NET 프로젝트 파일이 있다
        project,        // 다른 개발 환경의 프로젝트 파일이 있다
        repository,     // 바로 아래에 .git(폴더 또는 파일)만 있다
    };

    struct discovered_workspace
    {
        node_index node { no_node };
        workspace_kind kind { workspace_kind::repository };
        bool has_git { false };
    };

    // 스캔이 끝나기 전에 스캐너가 찾은 작업 영역 하나다(폴더 열기의 사이드바 "찾는 중" 행). 판정이 아니다 —
    // 스캐너는 사용자 예외를 모르므로 판정 뒤 빠질 수 있다(infrastructure/win32/workspace_scanner.h `find_workspaces`).
    struct found_workspace
    {
        // 연 폴더 기준 상대 경로다(`node_relative_path`와 같은 모양). 끝난 뒤 사이드바 행의 키와 같다.
        std::u8string key {};
        std::u8string name {};
        workspace_kind kind { workspace_kind::repository };

        [[nodiscard]] bool operator==(const found_workspace&) const = default;
    };

    struct classification
    {
        // 후보와 보호 판정 전부다. 표의 행이 된다. 할당 크기 내림차순이다.
        std::vector<verdict> verdicts {};
        // 노드마다의 화면 분류다(nodes와 같은 길이). 판정 노드의 자손은 그 판정의 분류를 물려받는다.
        std::vector<display_class> node_classes {};
        // 노드마다 자기를 덮는 verdict의 인덱스다(없으면 -1). 트리맵 hover·클릭에서 판정을 찾는 데 쓴다.
        std::vector<std::int32_t> node_verdicts {};
        // 작업 영역 루트에 CMakeLists.txt가 있었는지다. 없으면 정보 막대로 알린다.
        //  - folder_of_workspaces에서는 찾은 작업 영역 중 하나라도 CMake면 참이다.
        bool root_is_cmake_project { false };
        // 인소스 빌드(루트에 CMakeCache.txt)를 감지했다.
        bool in_source_build { false };
        // 판정할 때의 열기 방식이다.
        open_mode mode { open_mode::workspace };
        // folder_of_workspaces에서 찾은 작업 영역이다. 할당 크기 내림차순이다. workspace 방식에서는 비어 있다.
        std::vector<discovered_workspace> workspaces {};
    };

    [[nodiscard]] std::span<const artifact_rule> builtin_rules() noexcept;
    // 정적 카탈로그에서 규칙을 찾는다. 없으면 nullptr이다.
    [[nodiscard]] const artifact_rule* find_rule(std::u8string_view id) noexcept;

    // 화면 분류를 정한다: P → 보호, R2 → 의존성, C → 확실, H → 후보, M·A → 검토.
    [[nodiscard]] display_class display_class_of(const verdict& value) noexcept;

    [[nodiscard]] std::u8string_view confidence_letter(confidence value) noexcept;
    [[nodiscard]] std::u8string_view confidence_name(confidence value) noexcept;
    [[nodiscard]] std::u8string_view regen_cost_label(regen_cost value) noexcept;
    [[nodiscard]] std::u8string_view regen_cost_name(regen_cost value) noexcept;
    [[nodiscard]] std::u8string_view category_name(artifact_category value) noexcept;
    [[nodiscard]] std::u8string_view display_class_name(display_class value) noexcept;
}
