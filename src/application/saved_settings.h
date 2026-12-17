#pragma once

// 껐다 켜도 남는 앱 설정이다. 값만 담고 luil·Win32를 모른다.
//
// 저장 형식(JSON)과 위치(%LOCALAPPDATA%\plumi\settings.json)는 infrastructure/win32/settings_store가 정한다.
// 필드를 더하면 settings_store의 읽기·쓰기와 tests/settings_store_tests.cpp의 왕복 검사를 함께 고친다.

#include "domain/artifact_model.h"
#include "domain/text_catalog.h"
#include "domain/user_rules.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace wsc {
    enum class theme_choice : std::uint8_t
    {
        system,
        light,
        dark,
    };

    // 크기를 어느 값으로 보이고 트리맵 면적을 정하는지다.
    enum class size_basis : std::uint8_t
    {
        allocated,  // 디스크에서 차지하는 크기(클러스터 올림). 지우면 실제로 비는 양에 가깝다.
        logical,    // 파일 길이의 합
    };

    struct recent_workspace
    {
        // 절대 경로다. `\\?\` 접두를 붙이지 않는다.
        std::u8string path {};
        open_mode mode { open_mode::workspace };
        // 마지막으로 연 때다(UTC 유닉스 초).
        std::int64_t last_opened { 0 };
        // 마지막 스캔의 전체 크기와 산출물 후보 크기다. 모르면 0이다. 시작 화면 목록에 보인다.
        std::uint64_t total_bytes { 0 };
        std::uint64_t artifact_bytes { 0 };
        // folder_of_workspaces로 연 곳에서 마지막 스캔이 찾은 작업 영역 수다. 모르면 0이고, workspace 방식에서는 쓰지 않는다.
        // 시작 화면의 "작업 영역 N개" 배지와 파일 ▸ 최근 작업 영역의 오른쪽 글이 쓴다.
        std::uint32_t workspace_count { 0 };
        // 고정한 항목은 개수 제한으로 밀려나지 않고 목록 앞에 선다.
        bool pinned { false };
    };

    // 창 자리다. luil이 보고하는 `window_placement` 값 그대로다 — x·y는 GetWindowPlacement의 작업 영역 좌표(물리 픽셀,
    // 작업 표시줄이 왼쪽·위에 있으면 가상 화면 좌표와 그만큼 어긋난다), 크기는 물리 픽셀, maximized면 이 사각형은
    // 최대화를 풀 때 돌아갈 자리다. 받은 그대로 저장했다가 그대로 되돌린다(변환하지 않는다).
    // valid가 거짓이면 처음 크기·자리로 연다. 어느 모니터에도 걸치지 않거나 최소 크기보다 작으면 luil이 통째로 버린다.
    struct saved_window_placement
    {
        bool valid { false };
        std::int32_t x { 0 };
        std::int32_t y { 0 };
        std::int32_t width { 0 };
        std::int32_t height { 0 };
        bool maximized { false };

        [[nodiscard]] bool operator==(const saved_window_placement&) const noexcept = default;
    };

    // 산출물 표 열 하나의 폭과 보이는지다. 열 키("size", "grade", "cost", "rule")는 화면이 정한다. 모르는 키는 화면이 버린다.
    //  - width가 0이면 기본 폭이다(열 폭 처음으로).
    struct saved_table_column
    {
        std::u8string key {};
        float width { 0.0f };
        bool hidden { false };

        [[nodiscard]] bool operator==(const saved_table_column&) const noexcept = default;
    };

    struct saved_settings
    {
        theme_choice theme { theme_choice::system };
        // 비어 있으면 기본 키 컬러다. 현재 빌드가 모르는 식별자도 다시 고르기 전까지 보존한다.
        std::u8string accent_id {};
        language_preference language { language_preference::system };
        size_basis basis { size_basis::allocated };
        // M(검토)·R2(다시 받기) 후보를 처음부터 체크해 둔다(classify_options와 같은 뜻).
        bool check_medium_by_default { false };
        bool check_redownload_by_default { false };
        // 산출물 표에서 보호(P) 행을 숨긴다.
        bool hide_protected_rows { false };
        bool candidate_tree { false };
        // 휴지통으로 옮긴 뒤 다시 스캔한다(확인 대화상자의 체크 기본값).
        bool rescan_after_delete { true };
        // 오른쪽 패널 폭이다(논리 픽셀).
        float panel_width { 420.0f };
        // 오른쪽 패널을 보인다(보기 ▸ 오른쪽 패널).
        bool panel_visible { true };
        // 여러 작업 영역 화면의 왼쪽 작업 영역 목록이다(보기 ▸ 작업 영역 목록). 폭은 논리 픽셀이다.
        bool sidebar_visible { true };
        float sidebar_width { 248.0f };
        // 산출물 표의 정렬이다. 열 키("size", "name", "grade", "cost", "rule" 같은 것)는 화면이 정하고, 모르는 키는
        // 화면이 기본 정렬(크기 내림차순)로 읽는다. 저장 형식이 화면의 열 목록에 묶이지 않게 글로 둔다.
        std::u8string sort_column { u8"size" };
        bool sort_descending { true };
        // 산출물 표의 열 폭과 열 보이기다(머리글 우클릭 ▸ 열 보이기, 경계 끌기). 바꾼 열만 담는다.
        std::vector<saved_table_column> table_columns {};
        saved_window_placement window {};
        // 폴더 대화상자가 처음 여는 자리다. 비면 대화상자 기본값이다.
        std::u8string last_browse_folder {};
        // 최근 연 작업 영역이다. 고정 항목이 앞, 나머지는 최근 순이다.
        std::vector<recent_workspace> recents {};
        user_rule_set user_rules {};
        // 깨진 설정 파일을 .bad로 옮긴 뒤 사용자가 아직 경고를 닫지 않았다는 표시다(JSON 키 "unreviewed_bad_file").
        //  - 값이 있으면 표시가 있다. 그 실행부터 경고를 닫기 전까지 사용자 규칙·예외가 빠져 있을 수 있어 처음 체크를 끈다.
        //  - 값은 옮긴 파일의 이름(경로 없음)이다. 빈 글이면 이름을 모른다(값의 타입이 틀렸거나 비었다) — 닫힌 쪽으로 실패한다.
        //  - 값이 없으면 키를 쓰지 않는다. 표시를 지우는 길은 경고 막대의 [경고 닫기] 하나다.
        std::optional<std::u8string> unreviewed_bad_file {};
    };

    // 고정하지 않은 최근 항목을 몇 개까지 남기는지다.
    inline constexpr std::size_t recent_limit { 12 };

    // 최근 목록에 entry를 올린다. 같은 경로(대소문자·구분자 무시)는 하나로 합치고 고정 여부는 남긴다.
    // 고정 항목을 앞에, 나머지를 last_opened 내림차순으로 두고, 고정하지 않은 항목이 limit를 넘으면 오래된 것부터 뺀다.
    void touch_recent(saved_settings& settings, const recent_workspace& entry, std::size_t limit = recent_limit);

    // 최근 목록에서 path를 뺀다. 없으면 아무것도 하지 않는다.
    void forget_recent(saved_settings& settings, std::u8string_view path);

    // path의 고정 여부를 바꾼다. 순서는 touch_recent와 같은 규칙으로 다시 맞춘다.
    void set_recent_pinned(saved_settings& settings, std::u8string_view path, bool pinned);

    // 최근 목록에서 path를 찾는다. 비교 규칙은 touch_recent와 같다(대소문자·구분자·끝 구분자 무시). 없으면 nullptr이다.
    //  - 돌려준 포인터는 목록을 바꾸는 함수(touch·forget·set_recent_pinned)를 부르면 무효다.
    [[nodiscard]] const recent_workspace* find_recent(const saved_settings& settings, std::u8string_view path);
}
