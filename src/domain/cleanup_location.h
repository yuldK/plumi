#pragma once

#include <cstdint>
#include <string>

namespace wsc {
    enum class cleanup_location_kind : std::uint8_t
    {
        user_temp,
        windows_temp,
        chrome,
        edge,
        brave,
        firefox,
    };

    // 자동으로 찾은 위치 하나다. 브라우저는 프로필 루트 대신 실제 HTTP 캐시 데이터 폴더만 가리킨다.
    struct cleanup_location
    {
        cleanup_location_kind kind { cleanup_location_kind::user_temp };
        std::wstring path {};
        std::u8string profile {};

        [[nodiscard]] bool operator==(const cleanup_location&) const = default;
    };

    [[nodiscard]] bool is_browser_cache(cleanup_location_kind kind) noexcept;
    [[nodiscard]] std::u8string cleanup_location_label(const cleanup_location& location);
    // 루트는 정리하지 않는다. 브라우저는 캐시 데이터 폴더를 한 단위로 옮기기 위해 한 단계 위에서 스캔한다.
    [[nodiscard]] std::wstring cleanup_scan_root(const cleanup_location& location);
}
