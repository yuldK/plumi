#pragma once

// 트리맵 칸 배치다. 표준 라이브러리만 쓰는 순수 함수다 — Win32도 luil도 모른다.
//
// squarified(Bruls·Huizing·van Wijk 2000, docs/research.md 7.1)로 확대 노드의 자식들을 사각형에 나누고,
// 폴더 칸은 헤더 띠 아래 내용 칸이 충분히 클 때 다시 자식을 배치한다. 단계 수로 멈추지 않고 크기로 멈춘다 —
// 헤더 띠와 여백이 단계마다 내용 칸을 줄이므로 언젠가 문턱 아래로 내려가 끝난다.
// 칸 수 상한에 걸리면 넓은 칸부터 받아들이고 가장 작은 칸부터 덜어 그 부모의 "+N" 칸에 넣는다. 한 단계가 통째로
// 빠지지 않고, 덜어낸 크기는 "+N" 칸이 그대로 차지한다.
// 좌표는 논리 px(float)이다. 같은 입력이면 같은 출력이 나와 재스캔·다시 그리기에서 칸이 튀지 않는다.

#include "domain/scan_model.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace wsc {
    // 칸 크기 문턱이다(논리 px). 배율은 그리는 쪽이 곱하므로 여기서는 100% 화면의 픽셀로 생각한다.
    //  - 칸 하나: 4보다 작으면 테와 바탕이 뭉개져 칸으로 읽히지 않는다. 그런 칸은 "+N"으로 묶는다.
    inline constexpr float treemap_min_tile { 4.0f };
    //  - 폴더 칸의 헤더 띠(이름 + 크기, 11px 글 한 줄)와 칸 사이 여백이다(docs/design.md 트리맵).
    inline constexpr float treemap_header_height { 18.0f };
    inline constexpr float treemap_gap { 2.0f };
    //  - 폴더 안을 그리는 내용 칸의 하한이다. 폭 28·높이 20은 안쪽 칸 하나가 이름 글자(최소 22×14)를 겨우 담는 크기다.
    //    넓이 1,600(40×40)은 300×20처럼 한쪽만 긴 띠가 자식 몇 개를 실처럼 깔아 읽히지 않는 것을 막는다.
    //    이보다 작은 폴더는 한 칸으로 두고 두 번 눌러 들어가게 한다.
    inline constexpr float treemap_group_min_width { 28.0f };
    inline constexpr float treemap_group_min_height { 20.0f };
    inline constexpr float treemap_group_min_area { 1600.0f };
    //  - 칸 수 상한이다. 칸마다 hover·툴팁·보조 기술용 얇은 요소를 짓기 때문에 frame마다의 짓기 비용이 여기에 비례한다.
    //    v0.2 실측(1,332칸, 칸 요소 짓기 + tree 색인·배치)은 frame당 Release 2.3ms, Debug 32ms다.
    inline constexpr std::size_t treemap_max_tiles { 1500 };

    // 칸 넓이로 쓸 크기다. 화면의 크기 기준(할당·논리)과 같은 값을 넘긴다.
    enum class treemap_measure : std::uint8_t
    {
        // 디스크에서 차지하는 크기(allocated_bytes)다. 스캔이 자식 구간을 이 크기순으로 정렬해 둔다.
        allocated,
        // 파일 내용의 크기(logical_bytes)다. 자식 구간 순서가 이 크기순이 아니므로 폴더마다 다시 정렬해 쓴다.
        logical,
    };

    // 노드의 크기를 measure로 읽는다.
    [[nodiscard]] std::uint64_t treemap_bytes(const scan_node& node, treemap_measure measure) noexcept;

    struct layout_rect
    {
        float x { 0 };
        float y { 0 };
        float width { 0 };
        float height { 0 };
    };

    struct treemap_tile
    {
        // is_other면 부모 노드다(묶인 칸들의 부모).
        node_index node { no_node };
        // 칸 바깥 사각형이다. 배치 칸에서 사방 gap/2씩 줄인 것이라 이웃 칸과 gap만큼 떨어진다.
        layout_rect rect {};
        // 그룹이면 헤더 아래 자식 영역, 아니면 rect다. 자식 칸의 rect는 언제나 부모의 content 안에 든다.
        layout_rect content {};
        // 확대 루트의 자식이 0이다. 단계 제한이 없어 uint8_t로는 모자랄 수 있다.
        std::uint16_t depth { 0 };
        // 자식을 그렸다(헤더 띠가 있다).
        bool is_group { false };
        // 작은 칸을 묶은 "+N"이다. 칸으로 그리기에 작은 항목과 칸 수 상한에 걸려 덜어낸 항목이 함께 든다.
        bool is_other { false };
        std::uint32_t other_count { 0 };
        std::uint64_t other_bytes { 0 };
    };

    struct treemap_options
    {
        // 너비나 높이가 이보다 작아질 칸은 만들지 않고 "+N"으로 묶는다(gap을 뺀 최종 rect 기준).
        float min_tile { treemap_min_tile };
        float header_height { treemap_header_height };
        float gap { treemap_gap };
        // 폴더 칸의 내용 칸(헤더 띠와 여백을 뺀 자리)이 이 폭·높이·넓이를 모두 넘어야 그 폴더 안을 그린다.
        float group_min_width { treemap_group_min_width };
        float group_min_height { treemap_group_min_height };
        float group_min_area { treemap_group_min_area };
        // 칸 수 상한이다("+N" 칸 포함). 넘으면 가장 작은 칸부터 부모의 "+N"으로 덜어낸다.
        std::size_t max_tiles { treemap_max_tiles };
        // 참을 돌려준 폴더는 안을 그리지 않고 한 칸으로 둔다(개관의 .git·산출물 안쪽). 비어 있으면 모두 펼친다.
        // 배치가 칸 예산을 쓰기 전에 걸러야 닫을 칸 안에 예산을 버리지 않는다.
        std::function<bool(node_index)> keep_closed {};
        // 칸 넓이로 쓸 크기다. 논리 크기면 한 폴더의 자식을 그 크기 내림차순으로 다시 늘어놓는다(같은 크기 안은 스캔의 차례).
        // 결과(scan_result)를 고쳐 쓴 사본을 만들지 않는다 — 판·캐시의 정체가 스캔 결과 하나로 남는다.
        treemap_measure measure { treemap_measure::allocated };
    };

    // zoom_root의 자식들을 bounds에 배치한다(depth 0). 크기는 options.measure이고 0인 자식은 건너뛴다. other_bytes도 그 크기다.
    // 결과는 그리기 순서다 — 깊이 우선 전위 순서라 부모가 자식보다 앞에 있고, 한 부모의 자식은 크기 내림차순으로 나오며
    // 그 부모의 "+N" 칸이 있으면 형제 중 맨 끝이다.
    // 확대 루트가 없거나, 자식 크기 합이 0이거나, bounds가 비었거나, max_tiles가 0이면 빈 벡터다.
    [[nodiscard]] std::vector<treemap_tile> layout_treemap(
        const scan_result& result
        , node_index zoom_root
        , layout_rect bounds
        , const treemap_options& options
    );
}
