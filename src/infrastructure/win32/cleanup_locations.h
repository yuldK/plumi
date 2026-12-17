#pragma once

#include "domain/cleanup_location.h"

#include <string>
#include <vector>

namespace wsc {
    // 환경 변수나 설정에 저장한 경로를 쓰지 않는다. 실제 위치는 선택과 정리 직전에도 새로 확인한다.
    [[nodiscard]] std::vector<cleanup_location> discover_cleanup_locations();
    [[nodiscard]] bool is_current_cleanup_location(const cleanup_location& location);

    // 테스트에서 실제 브라우저와 임시 폴더에 접근하지 않도록 기준 폴더를 따로 받는다.
    struct cleanup_location_roots
    {
        std::wstring local_app_data {};
        std::wstring windows {};
    };

    [[nodiscard]] std::vector<cleanup_location> discover_cleanup_locations_in(const cleanup_location_roots& roots);
    [[nodiscard]] bool is_current_cleanup_location_in(const cleanup_location& location, const cleanup_location_roots& roots);
}
