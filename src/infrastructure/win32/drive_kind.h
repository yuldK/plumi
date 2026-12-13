#pragma once

// 작업 영역이 놓인 드라이브의 종류다. Win32 형은 cpp 안에만 둔다.
//
// 휴지통은 고정 드라이브에만 확실히 있다. 이동식·네트워크 드라이브는 셸이 휴지통 없이 영구 삭제할 수 있으므로
// v0.1은 그런 드라이브에서 삭제를 막는다(spec 3.2, 8.3-8).

#include <cstdint>
#include <optional>
#include <string>

namespace wsc {
    // 경로가 고정 드라이브(DRIVE_FIXED) 위에 있는지 본다. 판단할 수 없으면 false다.
    [[nodiscard]] bool is_fixed_drive(const std::wstring& path);

    // 경로가 놓인 드라이브의 크기와 남은 공간이다(바이트). label은 "S:"꼴이다.
    struct drive_space
    {
        std::wstring label {};
        std::uint64_t total_bytes { 0 };
        std::uint64_t free_bytes { 0 };
    };

    // GetDiskFreeSpaceExW로 읽는다. 네트워크 드라이브에서는 오래 걸릴 수 있으므로 작업 스레드에서 부른다.
    //  - 드라이브 문자가 없는 볼륨(UNC 경로, 문자 없이 마운트한 볼륨)과 읽지 못한 경우는 없음이다. 화면은 게이지를 세우지 않는다.
    //  - 남은 공간은 이 사용자가 쓸 수 있는 양(할당량 반영)이다.
    [[nodiscard]] std::optional<drive_space> read_drive_space(const std::wstring& path);
}
