#pragma once

// 폴더 열기(여러 작업 영역)의 왼쪽 사이드바다(docs/design.md "여러 작업 영역 메인").
// 머리 36(제목 · 개수 배지 · 정렬 · 접기) → 찾기 칸 → 목록("전체" + 작업 영역 행 42) → 아래 줄 "작업 영역 밖 N곳".

#include "presentation/app_state.h"

#include "luil/app/menu_popup.h"
#include "luil/ui/ui_element.h"
#include "luil/ui/ui_tree.h"

#include <memory>
#include <optional>
#include <string_view>

namespace wsc {
    // 사이드바 폭의 범위다(논리 픽셀).
    inline constexpr float minimum_sidebar_width { 200.0f };
    inline constexpr float maximum_sidebar_width { 360.0f };
    inline constexpr float default_sidebar_width { 248.0f };

    // 목록의 "전체" 행 키와 구분선 키다. `*`는 파일 이름에 쓸 수 없어 작업 영역 키와 겹치지 않는다.
    inline constexpr std::u8string_view sidebar_all_key { u8"*" };
    inline constexpr std::u8string_view sidebar_separator_key { u8"*sep" };
    // 찾기 칸·목록·정렬 단추의 owner다(F6 초점, 정렬 메뉴 자리).
    inline constexpr std::u8string_view sidebar_search_owner { u8"sidebar-search" };
    inline constexpr std::u8string_view sidebar_list_owner { u8"workspace-list" };
    inline constexpr std::u8string_view sidebar_sort_owner { u8"sidebar-sort" };
    inline constexpr std::u8string_view sidebar_owner { u8"workspace-sidebar" };

    // 사이드바가 화면에 서는가(폴더 열기 화면이고 보기 ▸ 작업 영역 목록이 켜졌다).
    [[nodiscard]] bool sidebar_shown(const app_state& state) noexcept;
    // 지금 사이드바가 차지하는 폭이다(논리 픽셀). 서지 않으면 0이다.
    [[nodiscard]] float sidebar_width(const app_state& state) noexcept;
    [[nodiscard]] float clamp_sidebar_width(float width) noexcept;

    [[nodiscard]] std::unique_ptr<luil::ui_element> build_workspace_sidebar(const app_state& state);

    // 정렬 메뉴다(라디오). 정렬 단추 아래에 뜬다.
    [[nodiscard]] std::optional<luil::ui_popup> build_sidebar_sort_menu(const app_state& state, const luil::ui_tree& tree, float scale);

    // 사이드바 행의 보조 기술 이름이다("luil, CMake 작업 영역, 전체 18.6 GB, 산출물 15.0 GB 81%, 체크 7.0 GB").
    [[nodiscard]] std::u8string workspace_access_name(const workspace_summary& summary);
}
