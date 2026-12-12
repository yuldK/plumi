#pragma once

// 트리맵 칸 배치다. 표준 라이브러리만 쓰는 순수 함수다 — Win32도 luil도 모른다.
//
// squarified(Bruls·Huizing·van Wijk 2000, docs/research.md 7.1)로 확대 노드의 자식들을 사각형에 나누고,
// 큰 폴더 칸은 헤더 띠 아래에 다시 자식을 배치해 최대 max_depth 단계까지 중첩한다.
// 좌표는 논리 px(float)이다. 같은 입력이면 같은 출력이 나와 재스캔·다시 그리기에서 칸이 튀지 않는다.

#include "domain/scan_model.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace wsc {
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
        // 확대 루트의 자식이 0이다.
        std::uint8_t depth { 0 };
        // 자식을 그렸다(헤더 띠가 있다).
        bool is_group { false };
        // 작은 칸을 묶은 "기타 N개"다.
        bool is_other { false };
        std::uint32_t other_count { 0 };
        std::uint64_t other_bytes { 0 };
    };

    struct treemap_options
    {
        // 그리는 단계 수다. 1이면 확대 루트의 자식만 그린다.
        int max_depth { 3 };
        // 너비나 높이가 이보다 작아질 칸은 만들지 않고 "기타"로 묶는다(gap을 뺀 최종 rect 기준).
        float min_tile { 4.0f };
        float header_height { 18.0f };
        float gap { 2.0f };
        // 칸의 너비와 높이가 모두 이 이상이어야 그 폴더 안을 그린다.
        float min_group_size { 48.0f };
        // 칸 수 상한이다. 넘으면 깊은 단계부터 중첩을 줄인다.
        std::size_t max_tiles { 1500 };
    };

    // zoom_root의 자식들을 bounds에 배치한다(depth 0). 크기는 할당 크기(allocated_bytes)이고 0인 자식은 건너뛴다.
    // 결과는 그리기 순서다 — 깊이 우선 전위 순서라 부모가 자식보다 앞에 있고, 한 부모의 자식은 크기 내림차순으로 나오며
    // 그 부모의 "기타" 칸이 있으면 형제 중 맨 끝이다.
    // 확대 루트가 없거나, 자식 크기 합이 0이거나, bounds가 비었거나, max_depth < 1이거나, max_tiles가 0이면 빈 벡터다.
    [[nodiscard]] std::vector<treemap_tile> layout_treemap(
        const scan_result& result
        , node_index zoom_root
        , layout_rect bounds
        , const treemap_options& options
    );
}
