#pragma once

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>
#include <string_view>

namespace wsc {
    inline constexpr std::u8string_view cleanup_locations_dialog_owner { u8"cleanup-locations" };
    inline constexpr std::u8string_view cleanup_locations_list_owner { u8"cleanup-locations-list" };
    inline constexpr float cleanup_location_row_height { 54.0f };

    // 실제로 찾은 임시 폴더와 브라우저 프로필별 캐시 중 한 곳을 골라 스캔한다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_cleanup_locations_dialog(const app_state& state, float width, float height);
}
