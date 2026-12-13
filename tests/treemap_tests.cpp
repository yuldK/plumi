#include "test_support.h"

#include "domain/size_format.h"
#include "domain/treemap_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace wsc {
    namespace {
        // 스캐너 없이 scan_result를 손으로 세운다. 폴더 크기는 하위 합계로, 자식 구간은 scan_model의 약속대로
        // 할당 크기 내림차순·이름순으로 채운다.
        struct tree_builder
        {
            scan_result result {};

            tree_builder()
            {
                scan_node root {};
                root.name = u8"root";
                root.flags = node_flag::directory;
                result.nodes.push_back(root);
            }

            node_index add_directory(const node_index parent, const std::u8string& name)
            {
                scan_node node {};
                node.parent = parent;
                node.name = name;
                node.flags = node_flag::directory;
                result.nodes.push_back(node);
                return static_cast<node_index>(result.nodes.size() - 1);
            }

            node_index add_file(const node_index parent, const std::u8string& name, const std::uint64_t bytes)
            {
                scan_node node {};
                node.parent = parent;
                node.name = name;
                node.logical_bytes = bytes;
                node.allocated_bytes = bytes;
                result.nodes.push_back(node);
                return static_cast<node_index>(result.nodes.size() - 1);
            }

            const scan_result& finish()
            {
                // 자식은 언제나 부모보다 뒤에 더해지므로 뒤에서부터 올리면 한 번에 합계가 된다.
                for (std::size_t index { result.nodes.size() }; index-- > 1;)
                {
                    const scan_node& node { result.nodes[index] };
                    result.nodes[node.parent].allocated_bytes += node.allocated_bytes;
                    result.nodes[node.parent].logical_bytes += node.logical_bytes;
                }

                std::vector<std::vector<node_index>> children(result.nodes.size());
                for (std::size_t index { 1 }; index < result.nodes.size(); ++index)
                    children[result.nodes[index].parent].push_back(static_cast<node_index>(index));

                result.child_indices.clear();
                for (std::size_t index { 0 }; index < result.nodes.size(); ++index)
                {
                    std::vector<node_index>& list { children[index] };
                    std::sort(list.begin(), list.end(), [this](const node_index left, const node_index right)
                        {
                            const scan_node& a { result.nodes[left] };
                            const scan_node& b { result.nodes[right] };
                            if (a.allocated_bytes != b.allocated_bytes)
                                return a.allocated_bytes > b.allocated_bytes;
                            return a.name < b.name;
                        }
                    );
                    result.nodes[index].first_child = static_cast<std::uint32_t>(result.child_indices.size());
                    result.nodes[index].child_count = static_cast<std::uint32_t>(list.size());
                    result.child_indices.insert(result.child_indices.end(), list.begin(), list.end());
                }
                return result;
            }
        };

        constexpr double tolerance { 1.0e-2 };

        [[nodiscard]] double area_of(const layout_rect& rect)
        {
            return static_cast<double>(rect.width) * static_cast<double>(rect.height);
        }

        [[nodiscard]] double intersection_area(const layout_rect& a, const layout_rect& b)
        {
            const double left { std::max<double>(a.x, b.x) };
            const double top { std::max<double>(a.y, b.y) };
            const double right { std::min<double>(a.x + a.width, b.x + b.width) };
            const double bottom { std::min<double>(a.y + a.height, b.y + b.height) };
            if (right <= left
                || bottom <= top)
                return 0.0;
            return (right - left) * (bottom - top);
        }

        [[nodiscard]] bool contains(const layout_rect& outer, const layout_rect& inner)
        {
            return inner.x >= outer.x - tolerance
                && inner.y >= outer.y - tolerance
                && inner.x + inner.width <= outer.x + outer.width + tolerance
                && inner.y + inner.height <= outer.y + outer.height + tolerance;
        }

        [[nodiscard]] double aspect_of(const layout_rect& rect)
        {
            const double longer { std::max(rect.width, rect.height) };
            const double shorter { std::min(rect.width, rect.height) };
            return longer / shorter;
        }

        [[nodiscard]] node_index parent_of(const scan_result& result, const treemap_tile& tile)
        {
            return tile.is_other ? tile.node : result.nodes[tile.node].parent;
        }

        [[nodiscard]] bool near(const float actual, const double expected)
        {
            return std::abs(static_cast<double>(actual) - expected) < tolerance;
        }

        // 결과 전체에 걸리는 불변식이다. 부모가 앞에 있고, 자식은 부모 content 안에 들고, 형제끼리 겹치지 않는다.
        void check_structure(const scan_result& result, const node_index zoom_root, const layout_rect& bounds, const std::vector<treemap_tile>& tiles)
        {
            std::vector<std::size_t> tile_of_node(result.nodes.size(), tiles.size());
            for (std::size_t index { 0 }; index < tiles.size(); ++index)
            {
                const treemap_tile& tile { tiles[index] };
                WSC_CHECK(contains(bounds, tile.rect));
                WSC_CHECK(contains(tile.rect, tile.content));

                const node_index parent { parent_of(result, tile) };
                if (parent == zoom_root)
                {
                    WSC_CHECK_EQ(0, static_cast<int>(tile.depth));
                }
                else
                {
                    const std::size_t parent_tile { tile_of_node[parent] };
                    WSC_CHECK(parent_tile < index);
                    if (parent_tile < index)
                    {
                        WSC_CHECK(tiles[parent_tile].is_group);
                        WSC_CHECK_EQ(tiles[parent_tile].depth + 1, static_cast<int>(tile.depth));
                        WSC_CHECK(contains(tiles[parent_tile].content, tile.rect));
                    }
                }
                if (!tile.is_other)
                    tile_of_node[tile.node] = index;
            }

            for (std::size_t first { 0 }; first < tiles.size(); ++first)
            {
                for (std::size_t second { first + 1 }; second < tiles.size(); ++second)
                {
                    if (tiles[first].depth != tiles[second].depth
                        || parent_of(result, tiles[first]) != parent_of(result, tiles[second]))
                        continue;

                    WSC_CHECK(intersection_area(tiles[first].rect, tiles[second].rect) < tolerance);
                }
            }
        }

        [[nodiscard]] bool same_rect(const layout_rect& a, const layout_rect& b)
        {
            return a.x == b.x
                && a.y == b.y
                && a.width == b.width
                && a.height == b.height;
        }

        [[nodiscard]] treemap_options flat_options()
        {
            // 폴더 안을 그리지 않는 한 단계 배치다. 내용 칸 문턱을 무한으로 두어 어떤 폴더도 펼치지 않는다.
            treemap_options options {};
            options.group_min_area = std::numeric_limits<float>::infinity();
            options.gap = 0.0f;
            options.min_tile = 0.0f;
            return options;
        }

        // 폴더 세 단계에 파일이 고르게 섞인 나무다. 중첩·깊이 제한·칸 수 상한 시험이 함께 쓴다.
        const scan_result& nested_tree(tree_builder& builder)
        {
            for (int top { 0 }; top < 4; ++top)
            {
                const node_index first { builder.add_directory(0, u8"top" + std::u8string(static_cast<std::size_t>(top + 1), u8'a')) };
                for (int middle { 0 }; middle < 3; ++middle)
                {
                    const node_index second { builder.add_directory(first, u8"mid" + std::u8string(static_cast<std::size_t>(middle + 1), u8'b')) };
                    for (int leaf { 0 }; leaf < 3; ++leaf)
                    {
                        const node_index third { builder.add_directory(second, u8"deep" + std::u8string(static_cast<std::size_t>(leaf + 1), u8'c')) };
                        for (int file { 0 }; file < 4; ++file)
                        {
                            const auto bytes { static_cast<std::uint64_t>((top + 2) * 100000 + middle * 20000 + leaf * 5000 + file * 1000) };
                            builder.add_file(third, u8"f" + std::u8string(static_cast<std::size_t>(file + 1), u8'd'), bytes);
                        }
                    }
                }
            }
            builder.add_file(0, u8"loose.bin", 900000);
            return builder.finish();
        }
    }
}

using namespace wsc;

WSC_TEST("treemap: paper example rows and aspect beat slice-and-dice")
{
    // Bruls·Huizing·van Wijk 3.1절의 6×4, 면적 6,6,4,3,2,2,1 예제를 100배로 키웠다.
    tree_builder builder {};
    const std::vector<std::uint64_t> sizes { 6, 6, 4, 3, 2, 2, 1 };
    for (std::size_t index { 0 }; index < sizes.size(); ++index)
        builder.add_file(0, std::u8string { u8"f" } + static_cast<char8_t>(u8'a' + index), sizes[index] * 1000);

    const scan_result& result { builder.finish() };
    const layout_rect bounds { 0.0f, 0.0f, 600.0f, 400.0f };
    const std::vector<treemap_tile> tiles { layout_treemap(result, 0, bounds, flat_options()) };
    WSC_CHECK_EQ(sizes.size(), tiles.size());
    if (tiles.size() != sizes.size())
        return;

    // 논문 추적대로 8/3 → 3/2로 나아져 두 칸이 왼쪽 띠(폭 3)에 쌓이고, 4를 더하면 4/1로 나빠져 행이 확정된다.
    WSC_CHECK(near(tiles[0].rect.x, 0.0) && near(tiles[0].rect.y, 0.0));
    WSC_CHECK(near(tiles[0].rect.width, 300.0) && near(tiles[0].rect.height, 200.0));
    WSC_CHECK(near(tiles[1].rect.x, 0.0) && near(tiles[1].rect.y, 200.0));
    WSC_CHECK(near(tiles[1].rect.width, 300.0) && near(tiles[1].rect.height, 200.0));

    // 같은 순서를 긴 변 방향으로 자르는 slice-and-dice와 최악 가로세로비를 견준다.
    double squarified_worst { 0 };
    for (const treemap_tile& tile : tiles)
        squarified_worst = std::max(squarified_worst, aspect_of(tile.rect));

    double slice_worst { 0 };
    for (const std::uint64_t size : sizes)
    {
        const layout_rect strip { 0.0f, 0.0f, static_cast<float>(600.0 * static_cast<double>(size) / 24.0), 400.0f };
        slice_worst = std::max(slice_worst, aspect_of(strip));
    }
    WSC_CHECK(slice_worst > 15.0);
    WSC_CHECK(squarified_worst < 3.0);
    WSC_CHECK(squarified_worst < slice_worst);
    check_structure(result, 0, bounds, tiles);
}

WSC_TEST("treemap: area is preserved without gap and tiles stay in bounds")
{
    tree_builder builder {};
    for (std::uint64_t index { 1 }; index <= 40; ++index)
        builder.add_file(0, u8"file" + std::u8string(index, u8'x'), index * index * 997 + 13);

    const scan_result& result { builder.finish() };
    const layout_rect bounds { 10.0f, 20.0f, 800.0f, 600.0f };
    const std::vector<treemap_tile> tiles { layout_treemap(result, 0, bounds, flat_options()) };
    WSC_CHECK_EQ(std::size_t { 40 }, tiles.size());

    double total { 0 };
    for (const treemap_tile& tile : tiles)
    {
        WSC_CHECK(!tile.is_group);
        WSC_CHECK(!tile.is_other);
        total += area_of(tile.rect);

        // 칸 면적이 크기에 비례해야 한다.
        const double expected {
            area_of(bounds) * static_cast<double>(result.nodes[tile.node].allocated_bytes)
                / static_cast<double>(result.root().allocated_bytes)
        };
        WSC_CHECK(std::abs(area_of(tile.rect) - expected) <= expected * 0.01);
    }
    WSC_CHECK(std::abs(total - area_of(bounds)) <= area_of(bounds) * 0.01);
    check_structure(result, 0, bounds, tiles);
}

WSC_TEST("treemap: zero-size children are skipped and bad input gives nothing")
{
    tree_builder builder {};
    builder.add_file(0, u8"empty", 0);
    const node_index big { builder.add_file(0, u8"big", 5000) };
    const node_index folder { builder.add_directory(0, u8"folder") };
    builder.add_file(folder, u8"inner", 3000);
    const scan_result& result { builder.finish() };
    const layout_rect bounds { 0.0f, 0.0f, 300.0f, 200.0f };

    const std::vector<treemap_tile> tiles { layout_treemap(result, 0, bounds, flat_options()) };
    WSC_CHECK_EQ(std::size_t { 2 }, tiles.size());
    if (tiles.size() == 2)
    {
        WSC_CHECK_EQ(big, tiles[0].node);
        WSC_CHECK_EQ(folder, tiles[1].node);
    }

    WSC_CHECK(layout_treemap(result, big, bounds, flat_options()).empty());
    WSC_CHECK(layout_treemap(result, 999, bounds, flat_options()).empty());
    WSC_CHECK(layout_treemap(result, 0, layout_rect { 0.0f, 0.0f, 0.0f, 100.0f }, flat_options()).empty());

    treemap_options no_tiles { flat_options() };
    no_tiles.max_tiles = 0;
    WSC_CHECK(layout_treemap(result, 0, bounds, no_tiles).empty());
}

WSC_TEST("treemap: nested groups keep children inside parent content")
{
    tree_builder builder {};
    const scan_result& result { nested_tree(builder) };
    const layout_rect bounds { 0.0f, 0.0f, 1600.0f, 1000.0f };
    const treemap_options options {};
    const std::vector<treemap_tile> tiles { layout_treemap(result, 0, bounds, options) };

    int groups { 0 };
    int max_seen { 0 };
    for (const treemap_tile& tile : tiles)
    {
        max_seen = std::max(max_seen, static_cast<int>(tile.depth));
        if (tile.is_group)
        {
            ++groups;
            WSC_CHECK(result.nodes[tile.node].is_directory());
            WSC_CHECK(tile.content.width >= options.group_min_width && tile.content.height >= options.group_min_height);
            WSC_CHECK(static_cast<double>(tile.content.width) * tile.content.height >= options.group_min_area - tolerance);
            WSC_CHECK(near(tile.content.y, static_cast<double>(tile.rect.y) + options.header_height));
        }
        else
        {
            WSC_CHECK(same_rect(tile.rect, tile.content));
        }
        if (!tile.is_other)
            WSC_CHECK(tile.rect.width >= options.min_tile && tile.rect.height >= options.min_tile);
    }
    WSC_CHECK(groups > 4);
    // 폴더 세 단계 아래의 파일(depth 3)까지 칸이 넉넉해 끝까지 내려간다. 단계 수 제한이 없다.
    WSC_CHECK_EQ(3, max_seen);
    check_structure(result, 0, bounds, tiles);

    // 같은 입력이면 같은 출력이다.
    const std::vector<treemap_tile> again { layout_treemap(result, 0, bounds, options) };
    WSC_CHECK_EQ(tiles.size(), again.size());
    for (std::size_t index { 0 }; index < std::min(tiles.size(), again.size()); ++index)
    {
        WSC_CHECK_EQ(tiles[index].node, again[index].node);
        WSC_CHECK(same_rect(tiles[index].rect, again[index].rect));
        WSC_CHECK(same_rect(tiles[index].content, again[index].content));
        WSC_CHECK_EQ(tiles[index].is_group, again[index].is_group);
    }

    // 확대하면 그 폴더의 자식이 depth 0이 된다.
    const node_index zoomed { result.child(result.root(), 0) };
    const std::vector<treemap_tile> inner { layout_treemap(result, zoomed, bounds, options) };
    WSC_CHECK(!inner.empty());
    for (const treemap_tile& tile : inner)
    {
        if (tile.depth == 0)
            WSC_CHECK_EQ(zoomed, parent_of(result, tile));
    }
    check_structure(result, zoomed, bounds, inner);
}

WSC_TEST("treemap: depth has no fixed limit and stops by size")
{
    // 폴더 하나만 든 폴더를 40단계 쌓는다. 단계마다 헤더 띠(18)와 여백이 내용 칸을 줄이므로 크기가 깊이를 정한다.
    tree_builder builder {};
    node_index parent { 0 };
    for (int level { 0 }; level < 40; ++level)
    {
        builder.add_file(parent, u8"side.bin", 1000);
        parent = builder.add_directory(parent, u8"level" + std::u8string(static_cast<std::size_t>(level / 26 + 1), static_cast<char8_t>(u8'a' + level % 26)));
    }
    builder.add_file(parent, u8"bottom.bin", 1000000);
    const scan_result& result { builder.finish() };

    const treemap_options options {};
    const layout_rect tall { 0.0f, 0.0f, 300.0f, 500.0f };
    const std::vector<treemap_tile> tiles { layout_treemap(result, 0, tall, options) };
    int max_seen { 0 };
    for (const treemap_tile& tile : tiles)
    {
        max_seen = std::max(max_seen, static_cast<int>(tile.depth));
        // 폴더 칸은 내용 칸이 문턱을 넘을 때만 펼친다. 넘는데도 펼치지 않은 폴더는 없다(예산이 넉넉하다).
        if (!tile.is_other
            && result.nodes[tile.node].is_directory())
        {
            const layout_rect content {
                tile.rect.x + options.gap
                , tile.rect.y + options.header_height
                , tile.rect.width - options.gap * 2.0f
                , tile.rect.height - options.header_height - options.gap
            };
            const bool fits {
                content.width >= options.group_min_width
                && content.height >= options.group_min_height
                && static_cast<double>(content.width) * content.height >= options.group_min_area
            };
            WSC_CHECK_EQ(fits, tile.is_group);
        }
    }
    // 예전 상한(4단계)을 훌쩍 넘되 40단계 끝까지는 못 간다 — 500px 높이를 단계마다 헤더 18과 여백 2씩 깎아 먹는다.
    WSC_CHECK(max_seen > 8);
    WSC_CHECK(max_seen < 40);
    check_structure(result, 0, tall, tiles);

    // 같은 나무도 작은 영역에서는 얕게 멈춘다.
    const layout_rect small { 0.0f, 0.0f, 120.0f, 120.0f };
    const std::vector<treemap_tile> shallow { layout_treemap(result, 0, small, options) };
    int shallow_seen { 0 };
    for (const treemap_tile& tile : shallow)
        shallow_seen = std::max(shallow_seen, static_cast<int>(tile.depth));
    WSC_CHECK(shallow_seen < max_seen);
    check_structure(result, 0, small, shallow);

    // 확대하면 그 아래에서 다시 깊이 0부터 센다. 깊은 폴더로 들어가도 칸이 나온다.
    node_index deep { 0 };
    for (int level { 0 }; level < 30; ++level)
    {
        const scan_node& node { result.nodes[deep] };
        for (std::uint32_t position { 0 }; position < node.child_count; ++position)
        {
            const node_index child { result.child(node, position) };
            if (result.nodes[child].is_directory())
            {
                deep = child;
                break;
            }
        }
    }
    const std::vector<treemap_tile> zoomed { layout_treemap(result, deep, tall, options) };
    WSC_CHECK(zoomed.size() >= 2);
    check_structure(result, deep, tall, zoomed);
}

WSC_TEST("treemap: small tiles fold into one other tile")
{
    tree_builder builder {};
    builder.add_file(0, u8"big1", 4000000);
    builder.add_file(0, u8"big2", 3000000);
    builder.add_file(0, u8"big3", 2000000);
    for (int index { 0 }; index < 500; ++index)
        builder.add_file(0, u8"tiny" + std::u8string(static_cast<std::size_t>(index / 26 + 1), static_cast<char8_t>(u8'a' + index % 26)), 1000);

    const scan_result& result { builder.finish() };
    const layout_rect bounds { 0.0f, 0.0f, 400.0f, 300.0f };
    treemap_options options { flat_options() };
    options.min_tile = 4.0f;
    const std::vector<treemap_tile> tiles { layout_treemap(result, 0, bounds, options) };

    int others { 0 };
    std::uint64_t shown_bytes { 0 };
    std::uint32_t folded { 0 };
    double total_area { 0 };
    for (const treemap_tile& tile : tiles)
    {
        total_area += area_of(tile.rect);
        if (tile.is_other)
        {
            ++others;
            folded += tile.other_count;
            shown_bytes += tile.other_bytes;
            WSC_CHECK_EQ(node_index { 0 }, tile.node);
            continue;
        }
        shown_bytes += result.nodes[tile.node].allocated_bytes;
        WSC_CHECK(tile.rect.width >= options.min_tile && tile.rect.height >= options.min_tile);
    }
    WSC_CHECK_EQ(1, others);
    WSC_CHECK(folded > 0);
    WSC_CHECK_EQ(std::size_t { 503 }, tiles.size() - 1 + folded);
    WSC_CHECK_EQ(result.root().allocated_bytes, shown_bytes);
    // "기타"도 행 배치에 참여해 면적을 차지하므로 전체 면적이 그대로다.
    WSC_CHECK(std::abs(total_area - area_of(bounds)) <= area_of(bounds) * 0.01);
    WSC_CHECK(tiles.back().is_other);
    check_structure(result, 0, bounds, tiles);
}

WSC_TEST("treemap: max_tiles drops the smallest tiles first and keeps every level")
{
    tree_builder builder {};
    const scan_result& result { nested_tree(builder) };
    const layout_rect bounds { 0.0f, 0.0f, 1600.0f, 1000.0f };

    const treemap_options options {};
    const std::vector<treemap_tile> full { layout_treemap(result, 0, bounds, options) };
    WSC_CHECK(full.size() > 120);

    for (const std::size_t cap : { std::size_t { 120 }, std::size_t { 60 }, std::size_t { 20 } })
    {
        treemap_options limited_options {};
        limited_options.max_tiles = cap;
        const std::vector<treemap_tile> limited { layout_treemap(result, 0, bounds, limited_options) };
        WSC_CHECK(limited.size() <= cap);
        WSC_CHECK(limited.size() + 4 >= cap);
        check_structure(result, 0, bounds, limited);

        // 받은 칸(덜어내지 않은 실제 칸)은 덜어낸 칸보다 모두 넓다. 전체 배치에서 칸으로 섰지만 여기서 빠진 노드가
        // 덜어낸 것이다. 넓이는 "+N"이 끼어 조금 바뀌므로 전체 배치의 넓이로 견준다.
        std::set<node_index> shown {};
        for (const treemap_tile& tile : limited)
        {
            if (!tile.is_other)
                shown.insert(tile.node);
        }
        double smallest_shown { std::numeric_limits<double>::max() };
        double largest_dropped { 0 };
        for (const treemap_tile& tile : full)
        {
            if (tile.is_other)
                continue;
            if (shown.contains(tile.node))
                smallest_shown = std::min(smallest_shown, area_of(tile.rect));
            else
                largest_dropped = std::max(largest_dropped, area_of(tile.rect));
        }
        // 덜어낸 칸의 크기는 "+N"이 지고 간다. 다시 배치한 모양 차이를 넉넉히 받아 준다.
        WSC_CHECK(largest_dropped <= smallest_shown * 1.5);

        // 폴더마다 칸 + "+N"의 바이트 합이 그 폴더 크기와 같다. 덜어낸 칸의 크기를 잃지 않는다.
        std::vector<std::uint64_t> covered(result.nodes.size(), 0);
        for (const treemap_tile& tile : limited)
        {
            if (tile.is_other)
                covered[tile.node] += tile.other_bytes;
            else
                covered[result.nodes[tile.node].parent] += result.nodes[tile.node].allocated_bytes;
        }
        for (const treemap_tile& tile : limited)
        {
            if (tile.is_group)
                WSC_CHECK_EQ(result.nodes[tile.node].allocated_bytes, covered[tile.node]);
        }
        WSC_CHECK_EQ(result.root().allocated_bytes, covered[0]);
    }

    // 60칸 예산이면 깊은 단계가 통째로 사라지지 않는다. 큰 폴더는 파일(depth 3)까지 내려가고, 작은 폴더는 덜 펼친다.
    treemap_options sixty {};
    sixty.max_tiles = 60;
    const std::vector<treemap_tile> limited { layout_treemap(result, 0, bounds, sixty) };
    int max_seen { 0 };
    for (const treemap_tile& tile : limited)
        max_seen = std::max(max_seen, static_cast<int>(tile.depth));
    WSC_CHECK_EQ(3, max_seen);

    // 맨 위 단계만으로도 넘치면 맨 위 단계를 상한 안으로 접는다.
    tree_builder flat {};
    for (int index { 0 }; index < 100; ++index)
        flat.add_file(0, u8"same" + std::u8string(static_cast<std::size_t>(index / 26 + 1), static_cast<char8_t>(u8'a' + index % 26)), 5000);

    const scan_result& flat_result { flat.finish() };
    treemap_options capped {};
    capped.max_tiles = 10;
    const std::vector<treemap_tile> folded { layout_treemap(flat_result, 0, bounds, capped) };
    WSC_CHECK_EQ(std::size_t { 10 }, folded.size());
    if (!folded.empty())
    {
        WSC_CHECK(folded.back().is_other);
        WSC_CHECK_EQ(std::uint32_t { 91 }, folded.back().other_count);
        WSC_CHECK_EQ(std::uint64_t { 91 * 5000 }, folded.back().other_bytes);
    }
    check_structure(flat_result, 0, bounds, folded);
}

WSC_TEST("treemap: closed folders are not opened and cost no budget")
{
    tree_builder builder {};
    const scan_result& result { nested_tree(builder) };
    const layout_rect bounds { 0.0f, 0.0f, 1600.0f, 1000.0f };
    // 가장 큰 맨 위 폴더를 닫는다. 그 안의 칸은 하나도 나오지 않고 그 칸은 그룹이 아니다.
    const node_index biggest { result.child(result.root(), 0) };
    treemap_options options {};
    options.max_tiles = 60;
    options.keep_closed = [biggest](const node_index node)
    {
        return node == biggest;
    };
    const std::vector<treemap_tile> tiles { layout_treemap(result, 0, bounds, options) };
    bool seen { false };
    for (const treemap_tile& tile : tiles)
    {
        if (tile.node == biggest && !tile.is_other)
        {
            seen = true;
            WSC_CHECK(!tile.is_group);
        }
        if (!tile.is_other)
            WSC_CHECK(result.nodes[tile.node].parent != biggest);
    }
    WSC_CHECK(seen);
    // 닫은 폴더에 쓰지 않은 예산이 다른 폴더로 간다.
    WSC_CHECK(tiles.size() + 4 >= options.max_tiles);
    check_structure(result, 0, bounds, tiles);

    // 닫은 폴더로 확대하면 확대 루트는 언제나 펼친다.
    const std::vector<treemap_tile> inside { layout_treemap(result, biggest, bounds, options) };
    WSC_CHECK(!inside.empty());
    check_structure(result, biggest, bounds, inside);
}

WSC_TEST("treemap: the logical measure lays out like a copy re-sorted by logical size")
{
    using namespace wsc;
    tree_builder tree {};
    std::uint64_t seed { 7 };
    const auto next = [&seed]()
    {
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        return seed >> 33;
    };
    for (int group { 0 }; group < 12; ++group)
    {
        const node_index folder { tree.add_directory(0, u8"g" + std::u8string(static_cast<std::size_t>(group % 5 + 1), u8'x')) };
        for (int file { 0 }; file < 30; ++file)
        {
            const node_index leaf { tree.add_file(folder, u8"f" + std::u8string(static_cast<std::size_t>(file % 7 + 1), u8'y'), 1000 + next() % 90000) };
            // 압축·희소 파일처럼 논리 크기가 할당 크기와 순서가 다르다.
            tree.result.nodes[leaf].logical_bytes = 500 + next() % 120000;
        }
    }
    const scan_result& result { tree.finish() };

    // 옛 우회(cleaner_driver의 make_logical_view)를 기준으로 남겨 둔다: 크기 칸을 논리 크기로 갈아 끼우고 자식 구간을
    // 그 크기로 안정 정렬한 사본이다.
    scan_result copy { result };
    for (scan_node& node : copy.nodes)
        node.allocated_bytes = node.logical_bytes;
    for (const scan_node& node : copy.nodes)
    {
        if (node.child_count < 2)
            continue;
        const auto first { copy.child_indices.begin() + node.first_child };
        std::stable_sort(first, first + node.child_count, [&copy](const node_index left, const node_index right)
        {
            return copy.nodes[left].allocated_bytes > copy.nodes[right].allocated_bytes;
        });
    }

    const layout_rect bounds { 0.0f, 0.0f, 900.0f, 600.0f };
    treemap_options reference_options {};
    reference_options.max_tiles = 200;
    const std::vector<treemap_tile> expected { layout_treemap(copy, 0, bounds, reference_options) };
    treemap_options logical { reference_options };
    logical.measure = treemap_measure::logical;
    const std::vector<treemap_tile> actual { layout_treemap(result, 0, bounds, logical) };
    WSC_CHECK(expected.empty() == false);
    WSC_CHECK_EQ(expected.size(), actual.size());
    for (std::size_t index { 0 }; index < expected.size() && index < actual.size(); ++index)
    {
        WSC_CHECK_EQ(expected[index].node, actual[index].node);
        WSC_CHECK(expected[index].rect.x == actual[index].rect.x && expected[index].rect.y == actual[index].rect.y);
        WSC_CHECK(expected[index].rect.width == actual[index].rect.width && expected[index].rect.height == actual[index].rect.height);
        WSC_CHECK(expected[index].is_group == actual[index].is_group);
        WSC_CHECK(expected[index].is_other == actual[index].is_other);
        WSC_CHECK_EQ(expected[index].other_bytes, actual[index].other_bytes);
        WSC_CHECK_EQ(expected[index].depth, actual[index].depth);
    }
    // 할당 크기 배치와는 다르다(정말로 다른 기준을 탔다).
    const std::vector<treemap_tile> allocated { layout_treemap(result, 0, bounds, reference_options) };
    bool differs { allocated.size() != actual.size() };
    for (std::size_t index { 0 }; differs == false && index < actual.size(); ++index)
        differs = allocated[index].node != actual[index].node || allocated[index].rect.width != actual[index].rect.width;
    WSC_CHECK(differs);
    WSC_CHECK_EQ(result.nodes[1].logical_bytes, treemap_bytes(result.nodes[1], treemap_measure::logical));
    WSC_CHECK_EQ(result.nodes[1].allocated_bytes, treemap_bytes(result.nodes[1], treemap_measure::allocated));
}
WSC_TEST("format: bytes")
{
    WSC_CHECK(format_bytes(0) == u8"0 B");
    WSC_CHECK(format_bytes(512) == u8"512 B");
    WSC_CHECK(format_bytes(1023) == u8"1023 B");
    WSC_CHECK(format_bytes(1024) == u8"1.0 KB");
    WSC_CHECK(format_bytes(1536) == u8"1.5 KB");
    WSC_CHECK(format_bytes(12595) == u8"12.3 KB");
    WSC_CHECK(format_bytes(std::uint64_t { 925 } * 1024 * 1024) == u8"925 MB");
    WSC_CHECK(format_bytes(std::uint64_t { 5 } * 1024 * 1024 * 1024 / 2) == u8"2.5 GB");
    WSC_CHECK(format_bytes(static_cast<std::uint64_t>(1.23 * 1024.0 * 1024.0 * 1024.0 * 1024.0)) == u8"1.23 TB");
    // 반올림으로 경계를 넘으면 넘은 쪽 형식과 단위를 쓴다.
    WSC_CHECK(format_bytes(1048474) == u8"1.0 MB");
    WSC_CHECK(format_bytes(static_cast<std::uint64_t>(9.96 * 1024.0 * 1024.0)) == u8"10.0 MB");
    WSC_CHECK(format_bytes(static_cast<std::uint64_t>(99.96 * 1024.0 * 1024.0)) == u8"100 MB");
    WSC_CHECK(format_bytes(UINT64_MAX) == u8"16.0 EB");
}

WSC_TEST("format: count and percent")
{
    WSC_CHECK(format_count(0) == u8"0");
    WSC_CHECK(format_count(999) == u8"999");
    WSC_CHECK(format_count(1000) == u8"1,000");
    WSC_CHECK(format_count(6909) == u8"6,909");
    WSC_CHECK(format_count(1234567) == u8"1,234,567");
    WSC_CHECK(format_count(UINT64_MAX) == u8"18,446,744,073,709,551,615");

    WSC_CHECK(format_percent(7, 10) == u8"70%");
    WSC_CHECK(format_percent(1, 3) == u8"33%");
    WSC_CHECK(format_percent(10, 10) == u8"100%");
    WSC_CHECK(format_percent(0, 10) == u8"0%");
    WSC_CHECK(format_percent(0, 0) == u8"0%");
    WSC_CHECK(format_percent(1, 1000) == u8"<1%");
    WSC_CHECK(format_percent(999, 1000) == u8">99%");
    WSC_CHECK(format_percent(UINT64_MAX, UINT64_MAX) == u8"100%");
}
