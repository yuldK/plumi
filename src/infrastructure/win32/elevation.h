#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace wsc {
    // 관리자 그룹 소속이 아니라 지금 실행 중인 프로세스의 토큰을 본다. 확인하지 못하면 false다.
    [[nodiscard]] bool process_is_elevated();

    // 실행 파일 이름을 뺀 인자들이다. 인자가 없거나 UTF-8 변환에 실패하거나 NUL이 섞이면 빈 문자열이다.
    [[nodiscard]] std::wstring elevation_parameters(const std::vector<std::u8string>& arguments);

    // COM STA가 열린 창 스레드에서 호출한다. 새 프로세스를 띄웠으면 0, 취소하면 ERROR_CANCELLED, 그 밖에는 Win32 오류 번호다.
    [[nodiscard]] std::uint32_t launch_elevated(void* owner, const std::wstring& parameters);
}
