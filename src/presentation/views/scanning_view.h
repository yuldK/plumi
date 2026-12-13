#pragma once

// S1 스캔 중 화면의 두 조각이다(Scanning 시안). 틀(탐색 막대·요약 막대)은 메인 화면과 같이 쓴다.
//  - 트리맵 자리: 진행 카드(spinner, 파일·폴더·크기, 현재 경로, 경과 시간·스레드, 취소)와 그 아래 안내.
//  - 오른쪽 패널: 머리 줄 아래 빈 상태 문구.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <cstdint>
#include <memory>
#include <string>

namespace wsc {
    // 경과 시간 글이다("12초", "1분 5초"). 진행 카드와 메뉴 막대 줄의 "스캔하는 중… 12초"가 같이 쓴다.
    [[nodiscard]] std::u8string scan_elapsed_text(std::uint64_t seconds);

    [[nodiscard]] std::unique_ptr<luil::ui_element> build_scanning_area(const app_state& state);
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_scanning_panel_body();
}
