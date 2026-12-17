#pragma once

// 열지 못한 폴더 대화상자다(주의 막대 "일부 폴더를 열지 못했습니다"의 [목록 보기], design.md S6).
// 경로(가운데 줄임)와 까닭 한 줄씩이고, 접근이 거부된 곳이 있으면 아래에 관리자 권한으로 다시 스캔하는 단추도 선다.

#include "domain/scan_model.h"
#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    inline constexpr std::u8string_view scan_errors_dialog_owner { u8"scan-errors" };
    inline constexpr std::u8string_view scan_errors_list_owner { u8"scan-errors-list" };
    inline constexpr float scan_error_row_height { 40.0f };

    // 까닭의 사람 말이다(Win32 오류 번호를 받는다). 모르는 번호는 "열지 못했습니다 (오류 N)"이다.
    [[nodiscard]] std::u8string scan_failure_reason(scan_failure_kind kind, std::uint32_t code);

    // 결과의 실패 목록을 줄로 옮긴다. 경로순이다.
    [[nodiscard]] std::vector<scan_error_row> make_scan_error_rows(const scan_result& result);

    // 권한 오류 알림과 그 목록의 단추다. 파일 메뉴와 같은 재시작 명령을 보낸다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_elevated_rescan_button(const app_state& state, std::u8string owner);

    [[nodiscard]] std::unique_ptr<luil::ui_element> build_scan_errors_dialog(const app_state& state, float width, float height);
}
