#pragma once

// 산출물 판정의 값 타입이다. 표준 라이브러리만 쓴다.
//
// 규칙 ID(CM-01, VS-01, PR-02 …)와 등급·비용의 뜻은 docs/research.md 3장과 docs/spec.md 6장이 기준이다.

#include "domain/scan_model.h"

#include <cstdint>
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
        // 최종 결정 규칙의 ID다(정적 카탈로그의 문자열을 가리킨다).
        std::u8string_view rule_id {};
        artifact_category category { artifact_category::unknown };
        confidence grade { confidence::needs_ai };
        regen_cost cost { regen_cost::r1_rebuild };
        // 하위에 다시 받아야 하는 폴더(_deps, vcpkg_installed)가 있다.
        bool contains_redownload { false };
        // 사람이 읽는 근거다. 예: "CMakeCache.txt + CMakeFiles/", "CMAKE_HOME_DIRECTORY = S:/Lusain/cyella".
        std::vector<std::u8string> evidence {};
        delete_unit_kind unit { delete_unit_kind::whole };
        std::vector<node_index> split_units {};
        // 통째 삭제를 막은 노드다(.git 경계, 재분석 지점, 수동 파일).
        std::vector<node_index> blockers {};
        // 처음에 체크해 둘지다. C·H → true, 단 R2와 다른 저장소 소속은 false.
        bool default_checked { false };
        // CMake 빌드 트리면 그 안의 CMakeCache.txt 상대 경로다. 삭제 직전 재검증에 쓴다.
        std::u8string expected_marker {};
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
        bool root_is_cmake_project { false };
        // 인소스 빌드(루트에 CMakeCache.txt)를 감지했다.
        bool in_source_build { false };
    };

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
