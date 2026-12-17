#pragma once

// 스캔 결과의 값 타입이다. 표준 라이브러리만 쓴다 — Win32 형도 luil 형도 두지 않는다.
//
// 노드는 벡터 하나에 평탄하게 담고 부모·자식은 인덱스로 가리킨다. 수십만 개 노드를 포인터 트리로 들면
// 할당과 캐시 적중이 나빠지고, 인덱스는 스레드 사이로 넘겨도 수명 문제가 없다.
// 스캔이 끝나면 `std::shared_ptr<const scan_result>`로 logic 스레드에 넘기고 이후에는 읽기만 한다.

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    using node_index = std::uint32_t;

    inline constexpr node_index no_node { std::numeric_limits<node_index>::max() };

    // 노드의 성질이다. 열거 중에 한 번 세워 두어 분류기가 파일 시스템을 다시 훑지 않게 한다.
    namespace node_flag {
        inline constexpr std::uint32_t directory { 1U << 0U };
        // 정션·심볼릭 링크·마운트 지점 같은 재분석 지점이다. 따라가지 않고 크기에도 넣지 않는다.
        inline constexpr std::uint32_t reparse_point { 1U << 1U };
        // 클라우드 전용 플레이스홀더다(RECALL_ON_DATA_ACCESS·RECALL_ON_OPEN·OFFLINE). 내용을 읽지 않고 할당 0으로 센다.
        inline constexpr std::uint32_t cloud_placeholder { 1U << 2U };
        // 열지 못한 폴더다. 그 아래 합계는 빠져 있다.
        inline constexpr std::uint32_t access_denied { 1U << 3U };
        // 바로 아래에 `.git`(폴더 또는 worktree·서브모듈의 파일)이 있다. 다른 저장소의 경계다.
        inline constexpr std::uint32_t has_git_marker { 1U << 4U };
        // 바로 아래에 `CMakeCache.txt` 파일이 있다.
        inline constexpr std::uint32_t has_cmake_cache { 1U << 5U };
        // 바로 아래에 `CMakeFiles` 폴더가 있다.
        inline constexpr std::uint32_t has_cmake_files { 1U << 6U };
        // 바로 아래 또는 한 단계 아래에 `*.tlog` 폴더나 `*.lastbuildstate` 파일이 있다(MSBuild 중간 산출물 표식).
        inline constexpr std::uint32_t has_msbuild_marker { 1U << 7U };
        // 바로 아래에 `CMakeLists.txt`가 있다.
        inline constexpr std::uint32_t has_cmake_lists { 1U << 8U };
        // 바로 아래에 Visual Studio 사용자 설정 파일(`tasks.vs.json`, `launch.vs.json`, `*.suo`)이 있다.
        inline constexpr std::uint32_t has_vs_user_settings { 1U << 9U };
        // 바로 아래에 손으로 쓴 것으로 보이는 파일(.cpp .h .hpp .c .md .ps1 .py .sln .slnx .vcxproj)이 있다.
        inline constexpr std::uint32_t has_handwritten_file { 1U << 10U };
        // 이 노드 아래 어딘가에 재분석 지점이 있다(롤업). 통째로 휴지통에 보내지 않는 근거다.
        inline constexpr std::uint32_t contains_reparse_point { 1U << 11U };
        // 이 노드 아래 어딘가에 `.git`이 있다(롤업, 자기 자신 제외).
        inline constexpr std::uint32_t contains_git_marker { 1U << 12U };
    }

    struct scan_node
    {
        node_index parent { no_node };
        // 이름만 든다. 전체 경로는 부모를 따라 조립한다(`node_relative_path`).
        std::u8string name {};
        // 폴더는 하위 합계, 파일은 자기 크기다.
        std::uint64_t logical_bytes { 0 };
        // 클러스터 단위로 올린 할당 크기다. 화면은 이 값을 쓴다.
        std::uint64_t allocated_bytes { 0 };
        // 하위 합계다(자기 자신은 세지 않는다).
        std::uint32_t file_count { 0 };
        std::uint32_t directory_count { 0 };
        // 하위 최신 수정 시각(FILETIME 100ns 단위 정수)이다.
        std::int64_t newest_write_time { 0 };
        std::uint32_t attributes { 0 };
        std::uint32_t flags { 0 };
        // 자식 구간이다. `child_indices[first_child .. first_child + child_count)`이고 할당 크기 내림차순, 같으면 이름순이다.
        std::uint32_t first_child { 0 };
        std::uint32_t child_count { 0 };

        [[nodiscard]] bool is_directory() const noexcept
        {
            return (flags & node_flag::directory) != 0;
        }

        [[nodiscard]] bool has(const std::uint32_t flag) const noexcept
        {
            return (flags & flag) != 0;
        }
    };

    // 열지 못한 폴더의 까닭이다.
    enum class scan_failure_kind : std::uint8_t
    {
        // 폴더를 열지 못했다(FindFirstFileExW). code가 Win32 오류다(권한, 사라짐, 잠김 등).
        open_failed,
        // 열거 도중 끊겼다(FindNextFileW). 못 본 항목이 남는다.
        enumeration_cut,
        // 항목이 너무 많아 이 폴더 아래를 버렸다(노드 번호 32비트).
        too_many_items,
        // 그 밖의 예외(메모리 부족 등)다.
        unexpected,
        // 연 폴더 자체가 없거나 폴더가 아니다.
        root_missing,
    };

    struct scan_failure
    {
        node_index node { 0 };
        scan_failure_kind kind { scan_failure_kind::open_failed };
        // Win32 오류 번호다. 모르면 0이다.
        std::uint32_t code { 0 };
    };

    // 경로가 그대로여도 상위 정션 등의 대상이 바뀌면 다른 폴더다. ReFS에서도 잘리지 않게 128비트 ID를 둔다.
    struct directory_identity
    {
        std::uint64_t volume {};
        std::array<std::uint8_t, 16> file {};

        [[nodiscard]] bool operator==(const directory_identity&) const = default;
    };

    struct scan_result
    {
        // 루트의 절대 경로다(`\\?\` 접두 없이, 역슬래시 구분). 노드 0이 루트다.
        std::wstring root_path {};
        std::vector<scan_node> nodes {};
        // 자식 인덱스를 이어 붙인 배열이다. 노드마다 따로 벡터를 두지 않아 할당이 한 번이다.
        std::vector<node_index> child_indices {};
        std::uint64_t cluster_size { 4096 };
        std::uint32_t error_count { 0 };
        // 열지 못한 폴더와 그 까닭이다(노드 하나에 하나, 처음 까닭). error_count는 이 목록의 길이와 같다.
        std::vector<scan_failure> failures {};
        // 취소로 끝났으면 true다. 이때 결과는 쓰지 않는다.
        bool cancelled { false };
        // 루트의 실제 대상이다. 파일 시스템이 ID를 주지 않으면 스캔은 하되 휴지통으로 옮기지 않는다.
        std::optional<directory_identity> root_identity {};
        // 스캔을 시작한 시각이다(FILETIME 100ns 단위, 모르면 0). 다시 판정해도 임시 파일의 나이 기준은 같다.
        std::int64_t scanned_at { 0 };

        [[nodiscard]] const scan_node& root() const noexcept
        {
            return nodes.front();
        }

        [[nodiscard]] node_index child(const scan_node& node, const std::uint32_t position) const noexcept
        {
            return child_indices[node.first_child + position];
        }
    };

    // 루트 기준 상대 경로다(구분자 `\`, 루트 자신은 빈 문자열). 재스캔 뒤에도 같은 노드를 가리키는 열쇠로 쓴다.
    [[nodiscard]] std::u8string node_relative_path(const scan_result& result, node_index index);

    // 루트 기준 상대 경로로 노드를 찾는다. 대소문자를 가리지 않는다. 없으면 `no_node`다.
    [[nodiscard]] node_index find_node_by_relative_path(const scan_result& result, std::u8string_view relative_path);

    // 노드의 절대 경로다(`\\?\` 접두 없이).
    [[nodiscard]] std::wstring node_absolute_path(const scan_result& result, node_index index);
}
