#pragma once

// 작업 영역 틀이다(S1 스캔 중, S2 메인): 탐색 막대 · 정보 막대 · [트리맵 자리 | 분할 손잡이 | 오른쪽 패널] · 요약 막대.
// 단계에 따라 트리맵 자리와 오른쪽 패널의 내용만 바뀐다.

#include "presentation/app_state.h"
#include "presentation/treemap_model.h"

#include "luil/app/menu_popup.h"
#include "luil/ui/info_bar_element.h"
#include "luil/ui/menu_element.h"
#include "luil/ui/ui_element.h"
#include "luil/ui/ui_tree.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace wsc {
    inline constexpr float minimum_panel_width { 320.0f };
    inline constexpr float maximum_panel_width { 640.0f };
    // 분할 손잡이를 두 번 누르면 돌아가는 처음 폭이다(`saved_settings::panel_width`의 기본값과 같다).
    inline constexpr float default_panel_width { 420.0f };
    // 경로 막대 꺾쇠 메뉴에 늘어놓는 하위 폴더 수다. 더 있으면 끝에 "N개 더…"를 둔다.
    inline constexpr std::size_t path_children_limit { 20 };
    // 트리맵 자리가 이보다 좁아지지 않게 패널 폭을 묶는다.
    inline constexpr float minimum_treemap_width { 300.0f };

    // 설정 경고 막대의 key다(사용자 규칙·예외 없이 시작한 실행, app_state::settings_issue). 깨져서 옮긴 막대(damaged_moved·unreviewed)만
    // X가 있고, 그 X는 바로 닫지 않고 확인 창을 연다. 나머지는 닫을 수 없다.
    inline constexpr std::u8string_view settings_notice_key { u8"settings-trouble" };

    // 설정 경고 막대다. 사용자 규칙·예외를 읽은 실행이면 없다. 주 화면과 시작 화면이 같은 막대를 맨 위에 둔다.
    [[nodiscard]] std::optional<workspace_notice> settings_trouble_notice(const app_state& state);

    // 작업 영역 틀에 뜨는 정보 막대들이다. 설정 경고 막대가 맨 위이고, 그다음이 정리 결과(S5) 막대다.
    [[nodiscard]] std::vector<workspace_notice> workspace_notices(const app_state& state);

    // 트리맵이 받을 자리의 크기다(논리 픽셀). width·height는 작업 영역 틀이 받는 크기(caption 아래)다.
    // 배치 캐시의 키이므로 틀을 지을 때와 같은 식으로 센다 — 정보 막대 높이는 `measure`로 재어 고정 길이로 담는다.
    [[nodiscard]] luil::size_f treemap_area_size(const app_state& state, float width, float height, float scale);

    // width·height는 작업 영역 틀의 크기(논리 픽셀, caption 아래)다. treemap은 메인 단계에서 그릴 칸 모델이다.
    //  - height가 0이면 높이를 모르는 것으로 보고 상세 카드 근거 상자에 높이 상한을 두지 않는다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_workspace_view(
        const app_state& state
        , float width
        , float height
        , float scale
        , std::shared_ptr<const treemap_model> treemap
    );

    // 알림 하나의 정보 막대다. 시작 화면도 스캔 실패를 같은 막대로 알린다.
    [[nodiscard]] luil::info_bar_config make_notice_config(const workspace_notice& notice);
    // 설정 [다시 읽기] 전에 이번 실행에서 바꾼 규칙을 버릴지 묻는 상자다(modal_kind::settings_reload). 아니면 nullptr다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_settings_reload_confirm(const app_state& state);
    // 그 상자의 본문이다(T11). changes는 버릴 규칙 수다.
    [[nodiscard]] std::u8string settings_reload_body(std::size_t changes);

    // 설정 경고 막대의 X가 여는 닫기 확인 상자다(modal_kind::settings_warning_close). 아니면 nullptr다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_settings_warning_close_confirm(const app_state& state);
    // 그 상자의 본문이다(T4). bad_name이 비면 이름을 모르는 글(T4′)이다.
    [[nodiscard]] std::u8string settings_warning_close_body(std::u8string_view bad_name);
    // 닫기 확인 상자의 owner와 단추 key다. 첫 초점·Enter·Esc·바깥 누름은 [취소]다.
    inline constexpr std::u8string_view settings_close_confirm_owner { u8"settings-close-confirm" };
    inline constexpr std::u8string_view settings_close_cancel_key { u8"cancel" };
    inline constexpr std::u8string_view settings_close_accept_key { u8"close" };

    // 막대 요소다. action_blocked·close_blocked가 있으면 그 단추를 끄고 까닭을 툴팁으로 달고, action_tooltip이 있으면 동작 단추에
    // 단다(info_bar_config에 그 칸들이 없다).
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_notice_bar(const workspace_notice& notice);

    // 패널 폭을 범위와 창 폭에 맞춰 다듬는다. driver가 끌기를 받을 때와 그릴 때 같은 규칙을 쓴다.
    [[nodiscard]] float clamp_panel_width(float panel_width, float window_width) noexcept;

    // 경로 막대 꺾쇠 메뉴의 항목이다: 그 폴더의 하위 폴더를 크기 큰 순으로 limit개까지(오른쪽 글에 크기),
    // 더 있으면 "N개 더…"(`path_menu_more_key`). 들어갈 폴더가 없으면 꺼진 항목 "하위 폴더가 없습니다" 하나다.
    // limit은 보통 `path_children_limit`이고, 메뉴가 앵커 아래 자리에 들지 않으면 build_path_menu가 줄인다("N개 더…" 줄은 따로다).
    [[nodiscard]] std::vector<luil::menu_item_config> path_children_items(const app_state& state, std::u8string_view key, std::size_t limit = path_children_limit);
    // "…" 메뉴가 다 담지 못한 위 단계를 묶은 항목의 키다: `path_menu_more_key` + ":" + 묶은 수. 고르면 그 위 단계들로 메뉴를 다시 연다.
    [[nodiscard]] std::u8string path_collapsed_more_key(std::size_t hidden);
    // 위 키에서 묶은 수를 읽는다. 그 꼴이 아니면 0이다.
    [[nodiscard]] std::size_t path_collapsed_more_count(std::u8string_view key);
    // 경로 막대의 메뉴 팝업이다(꺾쇠·"…"·조각 우클릭). 열려 있지 않거나 그 자리가 사라졌으면 비어 있다.
    [[nodiscard]] std::optional<luil::ui_popup> build_path_menu(const app_state& state, const luil::ui_tree& tree, float scale);
    // 경로 막대 조각의 owner다. 루트 조각은 `path-root`, 나머지는 luil 막대 `path-bar`의 조각이다.
    inline constexpr std::u8string_view path_bar_owner { u8"path-bar" };
    inline constexpr std::u8string_view path_root_owner { u8"path-root" };
    // 루트 조각 뒤 꺾쇠 단추의 owner다(`kind_button`).
    inline constexpr std::u8string_view path_root_chevron_owner { u8"path-root-chevron" };
}
