#include "domain/treemap_layout.h"

#include <algorithm>
#include <limits>

namespace wsc {
    namespace {
        // 배치 계산은 double로 한다. float로 행을 쌓으면 수천 칸에서 오차가 모여 칸이 bounds 밖으로 밀리거나 겹친다.
        struct box
        {
            double x { 0 };
            double y { 0 };
            double width { 0 };
            double height { 0 };
        };

        struct layout_context
        {
            const scan_result& result;
            const treemap_options& options;
            // 이번 시도에서 그릴 단계 수다. 칸 수가 넘치면 하나씩 줄여 다시 배치한다.
            int depth_limit { 1 };
            std::vector<treemap_tile>& tiles;
        };

        [[nodiscard]] box to_box(const layout_rect& rect)
        {
            return { rect.x, rect.y, rect.width, rect.height };
        }

        [[nodiscard]] layout_rect to_rect(const box& value)
        {
            return {
                static_cast<float>(value.x)
                , static_cast<float>(value.y)
                , static_cast<float>(std::max(value.width, 0.0))
                , static_cast<float>(std::max(value.height, 0.0))
            };
        }

        // 사방을 같은 양만큼 줄인다. 음수 크기는 0으로 막아 아주 작은 칸이 뒤집힌 사각형이 되지 않게 한다.
        [[nodiscard]] box inset(const box& value, const double amount)
        {
            return {
                value.x + amount
                , value.y + amount
                , std::max(value.width - amount * 2.0, 0.0)
                , std::max(value.height - amount * 2.0, 0.0)
            };
        }

        // 논문의 worst(): 행의 가장 나쁜 가로세로비다. 비율은 원소에 대해 단조라 최대·최소 원소만 보면 된다.
        // "기타"가 앞 원소보다 클 수 있어 첫·끝 원소가 아니라 실제 최대·최소를 받는다.
        [[nodiscard]] double worst_ratio(const double sum, const double largest, const double smallest, const double side)
        {
            const double side_squared { side * side };
            const double sum_squared { sum * sum };
            return std::max(side_squared * largest / sum_squared, sum_squared / (side_squared * smallest));
        }

        // 행 하나를 남은 영역의 짧은 변 쪽 띠로 놓고 남은 영역을 돌려준다.
        // last면 띠 두께를 남은 영역 전부로 맞춘다 — 면적 합은 같아도 반올림 오차로 끝에 실 같은 틈이 남지 않게 한다.
        box place_row(
            const std::vector<double>& areas
            , const std::size_t begin
            , const std::size_t end
            , const double sum
            , const box& rect
            , const bool last
            , std::vector<box>& cells
        )
        {
            if (rect.width >= rect.height)
            {
                // 짧은 변이 높이라 왼쪽에 세로 띠를 세우고 위에서 아래로 쌓는다.
                double strip { rect.height > 0.0 ? sum / rect.height : 0.0 };
                if (last
                    || strip > rect.width)
                    strip = rect.width;

                double cursor { rect.y };
                for (std::size_t index { begin }; index < end; ++index)
                {
                    double length { strip > 0.0 ? areas[index] / strip : 0.0 };
                    if (index + 1 == end)
                        length = rect.y + rect.height - cursor;

                    cells[index] = { rect.x, cursor, strip, std::max(length, 0.0) };
                    cursor += length;
                }
                return { rect.x + strip, rect.y, std::max(rect.width - strip, 0.0), rect.height };
            }

            // 짧은 변이 너비라 위쪽에 가로 띠를 놓고 왼쪽에서 오른쪽으로 쌓는다.
            double strip { rect.width > 0.0 ? sum / rect.width : 0.0 };
            if (last
                || strip > rect.height)
                strip = rect.height;

            double cursor { rect.x };
            for (std::size_t index { begin }; index < end; ++index)
            {
                double length { strip > 0.0 ? areas[index] / strip : 0.0 };
                if (index + 1 == end)
                    length = rect.x + rect.width - cursor;

                cells[index] = { cursor, rect.y, std::max(length, 0.0), strip };
                cursor += length;
            }
            return { rect.x, rect.y + strip, rect.width, std::max(rect.height - strip, 0.0) };
        }

        // squarified 배치다(docs/research.md 7.1). areas의 합이 rect 면적과 같다고 보고 같은 순서로 칸을 채운다.
        void squarify(const std::vector<double>& areas, box rect, std::vector<box>& cells)
        {
            cells.assign(areas.size(), box {});
            std::size_t row_begin { 0 };
            std::size_t index { 0 };
            double row_sum { 0 };
            double row_largest { 0 };
            double row_smallest { 0 };
            while (index < areas.size())
            {
                const double area { areas[index] };
                const double side { std::min(rect.width, rect.height) };
                bool append { row_begin == index || side <= 0.0 };
                if (!append)
                {
                    const double current { worst_ratio(row_sum, row_largest, row_smallest, side) };
                    const double extended {
                        worst_ratio(row_sum + area, std::max(row_largest, area), std::min(row_smallest, area), side)
                    };
                    // 논문 3.1절 예제로 복원한 방향이다. 같거나 나아지면 더하고 나빠지면 행을 확정한다.
                    append = extended <= current;
                }

                if (append)
                {
                    row_largest = row_begin == index ? area : std::max(row_largest, area);
                    row_smallest = row_begin == index ? area : std::min(row_smallest, area);
                    row_sum += area;
                    ++index;
                    continue;
                }

                rect = place_row(areas, row_begin, index, row_sum, rect, false, cells);
                row_begin = index;
                row_sum = 0;
            }

            if (row_begin < areas.size())
                place_row(areas, row_begin, areas.size(), row_sum, rect, true, cells);
        }

        [[nodiscard]] bool has_sized_child(const scan_result& result, const scan_node& node)
        {
            for (std::uint32_t position { 0 }; position < node.child_count; ++position)
            {
                if (result.nodes[result.child(node, position)].allocated_bytes > 0)
                    return true;
            }
            return false;
        }

        [[nodiscard]] bool too_small(const box& rect, const double min_tile)
        {
            return rect.width < min_tile
                || rect.height < min_tile;
        }

        void layout_children(layout_context& context, const node_index parent, const box& area, const std::uint8_t depth)
        {
            const scan_result& result { context.result };
            const treemap_options& options { context.options };
            const scan_node& parent_node { result.nodes[parent] };
            if (area.width <= 0.0
                || area.height <= 0.0)
                return;

            // 자식 구간은 scan_model이 할당 크기 내림차순·이름순으로 정렬해 둔다. 그 순서를 그대로 써야
            // 같은 스캔이면 같은 배치가 나오고, 아래 "앞에서부터 k개" 묶기도 작은 것부터 접힌다.
            std::vector<node_index> kids {};
            kids.reserve(parent_node.child_count);
            double total_bytes { 0 };
            for (std::uint32_t position { 0 }; position < parent_node.child_count; ++position)
            {
                const node_index child { result.child(parent_node, position) };
                const std::uint64_t bytes { result.nodes[child].allocated_bytes };
                if (bytes == 0)
                    continue;

                kids.push_back(child);
                total_bytes += static_cast<double>(bytes);
            }
            if (kids.empty())
                return;

            const double scale { area.width * area.height / total_bytes };
            const double half_gap { std::max(static_cast<double>(options.gap), 0.0) / 2.0 };
            const double min_tile { std::max(static_cast<double>(options.min_tile), 0.0) };

            // 칸은 배치 칸에서 사방 gap/2를 줄인 것이므로, 배치 칸 면적이 (min_tile + gap)²보다 작으면 결코 통과하지 못한다.
            // 이 조건으로 먼저 잘라 두어야 파일 10만 개짜리 폴더에서도 아래 반복이 짧다.
            const double cell_side_floor { min_tile + half_gap * 2.0 };
            const double area_floor { cell_side_floor * cell_side_floor };
            std::size_t keep { 0 };
            while (keep < kids.size()
                && static_cast<double>(result.nodes[kids[keep]].allocated_bytes) * scale >= area_floor)
                ++keep;

            // 칸 수 상한은 맨 위 단계에만 직접 건다. 더 깊은 단계는 layout_treemap이 단계 수를 줄여 맞춘다.
            if (depth == 0
                && kids.size() > options.max_tiles)
                keep = std::min(keep, options.max_tiles - 1);

            // "기타"는 언제나 맨 끝에 두고 같은 행 배치에 참여시켜 면적을 차지하게 한다.
            // 묶은 뒤 다시 배치하면 앞 칸의 모양도 바뀌므로, 모든 실제 칸이 min_tile을 넘을 때까지 되풀이한다.
            // keep은 줄기만 하므로 반드시 끝난다.
            std::vector<double> areas {};
            std::vector<box> cells {};
            std::uint64_t other_bytes { 0 };
            while (true)
            {
                areas.clear();
                other_bytes = 0;
                for (std::size_t index { 0 }; index < kids.size(); ++index)
                {
                    const std::uint64_t bytes { result.nodes[kids[index]].allocated_bytes };
                    if (index < keep)
                        areas.push_back(static_cast<double>(bytes) * scale);
                    else
                        other_bytes += bytes;
                }
                if (keep < kids.size())
                    areas.push_back(static_cast<double>(other_bytes) * scale);

                squarify(areas, area, cells);

                std::size_t first_small { keep };
                for (std::size_t index { 0 }; index < keep; ++index)
                {
                    if (too_small(inset(cells[index], half_gap), min_tile))
                    {
                        first_small = index;
                        break;
                    }
                }
                if (first_small == keep)
                    break;

                keep = first_small;
            }

            const double header { std::max(static_cast<double>(options.header_height), 0.0) };
            const double group_floor { static_cast<double>(options.min_group_size) };
            const double content_inset { half_gap * 2.0 };
            for (std::size_t index { 0 }; index < keep; ++index)
            {
                const node_index child { kids[index] };
                const scan_node& child_node { result.nodes[child] };
                const box rect { inset(cells[index], half_gap) };
                const box content {
                    rect.x + content_inset
                    , rect.y + header
                    , rect.width - content_inset * 2.0
                    , rect.height - header - content_inset
                };

                const bool group {
                    depth + 1 < context.depth_limit
                    && child_node.is_directory()
                    && rect.width >= group_floor
                    && rect.height >= group_floor
                    && content.width > 0.0
                    && content.height > 0.0
                    && has_sized_child(result, child_node)
                };

                treemap_tile tile {};
                tile.node = child;
                tile.rect = to_rect(rect);
                tile.content = group ? to_rect(content) : tile.rect;
                tile.depth = depth;
                tile.is_group = group;
                context.tiles.push_back(tile);

                // 전위 순서로 곧바로 내려가 그리기 순서(부모가 앞)를 따로 정렬하지 않아도 되게 한다.
                if (group)
                    layout_children(context, child, content, static_cast<std::uint8_t>(depth + 1));
            }

            if (keep < kids.size())
            {
                const box rect { inset(cells[keep], half_gap) };
                // "기타" 자체가 min_tile보다 작으면 그리지 않는다. 그 자리는 몇 px의 빈칸으로 남는다.
                if (!too_small(rect, min_tile))
                {
                    treemap_tile tile {};
                    tile.node = parent;
                    tile.rect = to_rect(rect);
                    tile.content = tile.rect;
                    tile.depth = depth;
                    tile.is_other = true;
                    tile.other_count = static_cast<std::uint32_t>(kids.size() - keep);
                    tile.other_bytes = other_bytes;
                    context.tiles.push_back(tile);
                }
            }
        }
    }

    std::vector<treemap_tile> layout_treemap(
        const scan_result& result
        , const node_index zoom_root
        , const layout_rect bounds
        , const treemap_options& options
    )
    {
        std::vector<treemap_tile> tiles {};
        if (zoom_root >= result.nodes.size()
            || !(bounds.width > 0.0f)
            || !(bounds.height > 0.0f)
            || options.max_depth < 1
            || options.max_tiles == 0)
            return tiles;

        // depth는 uint8_t라 256단계를 넘지 못한다. 실제로는 3 안팎이다.
        int depth_limit { std::min(options.max_depth, static_cast<int>(std::numeric_limits<std::uint8_t>::max()) + 1) };
        while (true)
        {
            tiles.clear();
            layout_context context { result, options, depth_limit, tiles };
            layout_children(context, zoom_root, to_box(bounds), 0);

            // 칸 수가 넘치면 가장 깊은 단계부터 그리지 않는다. 한 단계만 남으면 layout_children이 상한 안으로 접는다.
            if (tiles.size() <= options.max_tiles
                || depth_limit <= 1)
                break;

            --depth_limit;
        }
        return tiles;
    }
}
