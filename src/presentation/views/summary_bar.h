#pragma once

// 요약 막대다(높이 40): 전체·산출물·체크 크기와 개수, 산출물 가운데 체크한 비율 막대, 드라이브 남은 공간 게이지,
// "휴지통으로 이동…" 위험 단추. 스캔 중에는 수치 자리에 "—"를 둔다.

#include "presentation/app_state.h"

#include "luil/ui/ui_element.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace wsc {
    inline constexpr float summary_bar_height { 40.0f };
    // 드라이브 사용량이 이 값(반올림한 %) 이상이면 게이지 막대가 경고 색이다(design.md 요약 막대).
    inline constexpr long long drive_warning_percent { 90 };

    // 드라이브 게이지가 보이는 값이다. 그리기·보조 기술·툴팁이 이 하나를 쓴다.
    struct drive_summary
    {
        // "S:"
        std::u8string label {};
        // 남은 공간 "41.2 GB"
        std::u8string free_text {};
        // 쓴 몫(0~1)이다. 막대 길이다.
        float used { 0.0f };
        bool warning { false };
        // "S: 드라이브 사용량 96%"
        std::u8string access_name {};
        std::u8string access_help {};
        // 툴팁: "S: 드라이브 · 전체 931 GB" / "사용 889.8 GB (96%) · 남음 41.2 GB" / 휴지통 한 줄.
        std::u8string tooltip_title {};
        std::vector<std::u8string> tooltip_lines {};
    };

    // 읽은 드라이브 값이 없으면 없음이다(게이지를 세우지 않는다).
    [[nodiscard]] std::optional<drive_summary> make_drive_summary(const app_state& state);

    // width는 막대가 설 논리 폭이다. 모자라면 드라이브 글 "남은 공간" → 체크 비율 막대 → 드라이브 게이지 차례로 접는다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> build_summary_bar(const app_state& state, float width, float scale);
}
