#include "test_support.h"

#include "domain/size_format.h"
#include "domain/treemap_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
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
            treemap_options options {};
            options.max_depth = 1;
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

    treemap_options no_depth { flat_options() };
    no_depth.max_depth = 0;
    WSC_CHECK(layout_treemap(result, 0, bounds, no_depth).empty());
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
            WSC_CHECK(tile.rect.width >= options.min_group_size && tile.rect.height >= options.min_group_size);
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
    WSC_CHECK_EQ(2, max_seen);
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

WSC_TEST("treemap: max_depth is respected")
{
    tree_builder builder {};
    const scan_result& result { nested_tree(builder) };
    const layout_rect bounds { 0.0f, 0.0f, 1600.0f, 1000.0f };

    for (int depth { 1 }; depth <= 4; ++depth)
    {
        treemap_options options {};
        options.max_depth = depth;
        const std::vector<treemap_tile> tiles { layout_treemap(result, 0, bounds, options) };
        int max_seen { 0 };
        for (const treemap_tile& tile : tiles)
        {
            max_seen = std::max(max_seen, static_cast<int>(tile.depth));
            WSC_CHECK(static_cast<int>(tile.depth) < depth);
            if (static_cast<int>(tile.depth) + 1 == depth)
                WSC_CHECK(!tile.is_group);
        }
        // 이 나무는 폴더가 세 단계, 파일까지 네 단계라 요청한 깊이를 끝까지 쓴다.
        WSC_CHECK_EQ(depth - 1, max_seen);
        check_structure(result, 0, bounds, tiles);
    }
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

WSC_TEST("treemap: max_tiles drops deep levels first")
{
    tree_builder builder {};
    const scan_result& result { nested_tree(builder) };
    const layout_rect bounds { 0.0f, 0.0f, 1600.0f, 1000.0f };

    treemap_options options {};
    options.max_depth = 4;
    const std::vector<treemap_tile> full { layout_treemap(result, 0, bounds, options) };
    WSC_CHECK(full.size() > 60);

    // 깊이 3까지는 4 + 1 + 12 + 36 = 53칸이라 60에 맞추려면 맨 아래 단계(파일)만 빠진다.
    options.max_tiles = 60;
    const std::vector<treemap_tile> limited { layout_treemap(result, 0, bounds, options) };
    WSC_CHECK(limited.size() <= options.max_tiles);
    int max_seen { 0 };
    for (const treemap_tile& tile : limited)
        max_seen = std::max(max_seen, static_cast<int>(tile.depth));
    WSC_CHECK_EQ(2, max_seen);
    check_structure(result, 0, bounds, limited);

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
