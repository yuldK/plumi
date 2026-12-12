#pragma once

// 작업 영역이 놓인 드라이브의 종류다. Win32 형은 cpp 안에만 둔다.
//
// 휴지통은 고정 드라이브에만 확실히 있다. 이동식·네트워크 드라이브는 셸이 휴지통 없이 영구 삭제할 수 있으므로
// v0.1은 그런 드라이브에서 삭제를 막는다(spec 3.2, 8.3-8).

#include <string>

namespace wsc {
    // 경로가 고정 드라이브(DRIVE_FIXED) 위에 있는지 본다. 판단할 수 없으면 false다.
    [[nodiscard]] bool is_fixed_drive(const std::wstring& path);
}
