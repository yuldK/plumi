#include "domain/treemap_layout.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <queue>
#include <unordered_map>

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

        [[nodiscard]] bool has_sized_child(const scan_result& result, const scan_node& node, const treemap_measure measure)
        {
            for (std::uint32_t position { 0 }; position < node.child_count; ++position)
            {
                if (treemap_bytes(result.nodes[result.child(node, position)], measure) > 0)
                    return true;
            }
            return false;
        }

        [[nodiscard]] bool too_small(const box& rect, const double min_tile)
        {
            return rect.width < min_tile
                || rect.height < min_tile;
        }

        // 한 폴더의 자식 배치다. kids는 크기가 있는 자식 전부이고, 앞의 keep개가 칸, 나머지는 cells[keep]의 "+N"이다.
        struct child_layout
        {
            std::vector<node_index> kids {};
            std::size_t keep { 0 };
            std::vector<box> cells {};
            std::uint64_t other_bytes { 0 };
        };

        // 폴더 하나의 자식을 area에 배치한다. cap은 칸으로 둘 자식 수의 상한이고, 넘는 자식은 "+N"으로 묶는다.
        [[nodiscard]] child_layout arrange_children(
            const scan_result& result
            , const treemap_options& options
            , const node_index parent
            , const box& area
            , const std::size_t cap
        )
        {
            child_layout layout {};
            if (area.width <= 0.0
                || area.height <= 0.0)
                return layout;

            // 자식 구간은 scan_model이 할당 크기 내림차순·이름순으로 정렬해 둔다. 그 순서를 그대로 써야
            // 같은 스캔이면 같은 배치가 나오고, 아래 "앞에서부터 k개" 묶기도 작은 것부터 접힌다.
            // 논리 크기면 그 크기로 다시 늘어놓는다. 안정 정렬이라 같은 크기 안은 스캔의 차례(할당 크기·이름순)를 지킨다.
            const treemap_measure measure { options.measure };
            const auto bytes_of = [&result, measure](const node_index node)
            {
                return treemap_bytes(result.nodes[node], measure);
            };
            const scan_node& parent_node { result.nodes[parent] };
            std::vector<node_index>& kids { layout.kids };
            kids.reserve(parent_node.child_count);
            double total_bytes { 0 };
            for (std::uint32_t position { 0 }; position < parent_node.child_count; ++position)
            {
                const node_index child { result.child(parent_node, position) };
                const std::uint64_t bytes { bytes_of(child) };
                if (bytes == 0)
                    continue;

                kids.push_back(child);
                total_bytes += static_cast<double>(bytes);
            }
            if (kids.empty())
                return layout;
            if (measure != treemap_measure::allocated)
            {
                std::stable_sort(kids.begin(), kids.end(), [&bytes_of](const node_index left, const node_index right)
                {
                    return bytes_of(left) > bytes_of(right);
                });
            }

            const double scale { area.width * area.height / total_bytes };
            const double half_gap { std::max(static_cast<double>(options.gap), 0.0) / 2.0 };
            const double min_tile { std::max(static_cast<double>(options.min_tile), 0.0) };

            // 칸은 배치 칸에서 사방 gap/2를 줄인 것이므로, 배치 칸 면적이 (min_tile + gap)²보다 작으면 결코 통과하지 못한다.
            // 이 조건으로 먼저 잘라 두어야 파일 10만 개짜리 폴더에서도 아래 반복이 짧다.
            const double cell_side_floor { min_tile + half_gap * 2.0 };
            const double area_floor { cell_side_floor * cell_side_floor };
            std::size_t keep { 0 };
            while (keep < kids.size()
                && static_cast<double>(bytes_of(kids[keep])) * scale >= area_floor)
                ++keep;

            if (kids.size() > cap)
                keep = std::min(keep, cap);

            // "+N"은 언제나 맨 끝에 두고 같은 행 배치에 참여시켜 면적을 차지하게 한다.
            // 묶은 뒤 다시 배치하면 앞 칸의 모양도 바뀌므로, 모든 실제 칸이 min_tile을 넘을 때까지 되풀이한다.
            // keep은 줄기만 하므로 반드시 끝난다.
            std::vector<double> areas {};
            while (true)
            {
                areas.clear();
                layout.other_bytes = 0;
                for (std::size_t index { 0 }; index < kids.size(); ++index)
                {
                    const std::uint64_t bytes { bytes_of(kids[index]) };
                    if (index < keep)
                        areas.push_back(static_cast<double>(bytes) * scale);
                    else
                        layout.other_bytes += bytes;
                }
                if (keep < kids.size())
                    areas.push_back(static_cast<double>(layout.other_bytes) * scale);

                squarify(areas, area, layout.cells);

                std::size_t first_small { keep };
                for (std::size_t index { 0 }; index < keep; ++index)
                {
                    if (too_small(inset(layout.cells[index], half_gap), min_tile))
                    {
                        first_small = index;
                        break;
                    }
                }
                if (first_small == keep)
                    break;

                keep = first_small;
            }
            layout.keep = keep;
            return layout;
        }

        // 칸 예산을 나누고 칸을 내는 일을 맡는다.
        //
        // 칸 예산은 넓은 칸부터 받는다(배치 칸 넓이가 큰 것부터 꺼내는 우선순위 큐). 자식 칸은 언제나 부모 칸보다 좁으므로
        // 꺼내는 차례가 곧 넓이 내림차순이고, 예산이 끝나 남은 것은 모두 받은 것보다 작은 칸이다 — "가장 작은 칸부터 덜어낸다".
        // 한 부모 안에서는 넓이가 바이트에 비례하므로 받은 자식이 언제나 크기순 앞부분이라, 덜어낸 꼬리를 "+N"으로 묶을 수 있다.
        class planner
        {
        public:
            planner(const scan_result& result, const treemap_options& options)
                : result_ { result }
                , options_ { options }
                , half_gap_ { std::max(static_cast<double>(options.gap), 0.0) / 2.0 }
                , min_tile_ { std::max(static_cast<double>(options.min_tile), 0.0) }
                , header_ { std::max(static_cast<double>(options.header_height), 0.0) }
            {
            }

            // 칸 예산(budget, "+N" 칸 포함)을 나눈다. 폴더마다 몇 개의 자식을 칸으로 둘지 정한다.
            void plan(const node_index zoom_root, const box& bounds, const std::size_t budget)
            {
                groups_.clear();
                zoom_root_ = zoom_root;
                std::priority_queue<candidate, std::vector<candidate>, candidate_order> queue {};
                std::uint64_t order { 0 };
                const auto open = [&](const node_index parent, const box& area, const std::uint16_t depth)
                {
                    const child_layout layout { arrange_children(result_, options_, parent, area, std::numeric_limits<std::size_t>::max()) };
                    groups_[parent] = group_state { .total = layout.kids.size(), .taken = 0 };
                    for (std::size_t index { 0 }; index < layout.keep; ++index)
                    {
                        const box& cell { layout.cells[index] };
                        queue.push(candidate {
                            .area = cell.width * cell.height
                            , .order = order++
                            , .node = layout.kids[index]
                            , .parent = parent
                            , .rect = inset(cell, half_gap_)
                            , .depth = depth
                        });
                    }
                };

                open(zoom_root, bounds, 0);
                std::vector<candidate> taken {};
                while (queue.empty() == false
                    && taken.size() < budget)
                {
                    const candidate next { queue.top() };
                    queue.pop();
                    ++groups_[next.parent].taken;
                    taken.push_back(next);
                    if (const std::optional<box> content { open_content(next.node, next.rect, next.depth) }; content.has_value())
                        open(next.node, *content, static_cast<std::uint16_t>(next.depth + 1));
                }

                // 덜어낸 자식이 있는 폴더마다 "+N" 칸이 하나 는다. 그 칸까지 예산 안에 들도록 가장 작은 칸부터 더 덜어낸다.
                // 받은 차례가 넓이 내림차순이라 맨 끝은 언제나 자식을 받지 않은 칸이다 — 폴더를 덜어내도 그 안이 남지 않는다.
                std::size_t others { 0 };
                for (const auto& [node, state] : groups_)
                {
                    if (has_other(node, state))
                        ++others;
                }
                while (taken.empty() == false
                    && taken.size() + others > budget)
                {
                    const candidate last { taken.back() };
                    taken.pop_back();
                    group_state& state { groups_[last.parent] };
                    const bool before { has_other(last.parent, state) };
                    --state.taken;
                    const bool after { has_other(last.parent, state) };
                    if (before != after)
                        others = after ? others + 1 : others - 1;
                }
            }

            // 전위 순서로 칸을 낸다. 부모가 자식보다 앞에 있어 그리기 순서를 따로 정렬하지 않아도 된다.
            void emit(const node_index parent, const box& area, const std::uint16_t depth, std::vector<treemap_tile>& tiles) const
            {
                const auto found { groups_.find(parent) };
                const std::size_t cap { found != groups_.end() ? found->second.taken : 0 };
                const child_layout layout { arrange_children(result_, options_, parent, area, cap) };
                for (std::size_t index { 0 }; index < layout.keep; ++index)
                {
                    const node_index child { layout.kids[index] };
                    const box rect { inset(layout.cells[index], half_gap_) };
                    // 예산을 받은 폴더만 펼친다. 다시 배치해 모양이 조금 바뀌었으면 문턱을 다시 본다.
                    std::optional<box> content {};
                    if (const auto state { groups_.find(child) }; state != groups_.end() && state->second.taken > 0)
                        content = open_content(child, rect, depth);

                    treemap_tile tile {};
                    tile.node = child;
                    tile.rect = to_rect(rect);
                    tile.content = content.has_value() ? to_rect(*content) : tile.rect;
                    tile.depth = depth;
                    tile.is_group = content.has_value();
                    tiles.push_back(tile);
                    if (content.has_value())
                        emit(child, *content, static_cast<std::uint16_t>(depth + 1), tiles);
                }

                if (layout.keep < layout.kids.size())
                {
                    const box rect { inset(layout.cells[layout.keep], half_gap_) };
                    // "+N" 자체가 min_tile보다 작으면 그리지 않는다. 그 자리는 몇 px의 빈칸으로 남는다.
                    if (!too_small(rect, min_tile_))
                    {
                        treemap_tile tile {};
                        tile.node = parent;
                        tile.rect = to_rect(rect);
                        tile.content = tile.rect;
                        tile.depth = depth;
                        tile.is_other = true;
                        tile.other_count = static_cast<std::uint32_t>(layout.kids.size() - layout.keep);
                        tile.other_bytes = layout.other_bytes;
                        tiles.push_back(tile);
                    }
                }
            }

        private:
            struct candidate
            {
                // 배치 칸(gap을 빼기 전)의 넓이다. 한 부모 안에서 바이트에 비례해야 받은 자식이 크기순 앞부분이 된다.
                double area { 0 };
                // 넓이가 같으면 먼저 들어온 것(부모, 같은 부모면 큰 자식)이 먼저다. 같은 입력에서 같은 배치가 나오게 한다.
                std::uint64_t order { 0 };
                node_index node { no_node };
                node_index parent { no_node };
                box rect {};
                std::uint16_t depth { 0 };
            };

            struct candidate_order
            {
                [[nodiscard]] bool operator()(const candidate& left, const candidate& right) const noexcept
                {
                    if (left.area != right.area)
                        return left.area < right.area;
                    return left.order > right.order;
                }
            };

            struct group_state
            {
                // 크기가 있는 자식 수와 그중 칸 예산을 받은 수다.
                std::size_t total { 0 };
                std::size_t taken { 0 };
            };

            // 이 폴더 아래에 "+N" 칸이 서는가. 예산을 하나도 못 받은 폴더는 펼치지 않으므로 서지 않는다 —
            // 확대 루트만은 언제나 펼쳐져 있어 자식이 모두 덜어져도 "+N" 하나로 자리를 채운다.
            [[nodiscard]] bool has_other(const node_index node, const group_state& state) const noexcept
            {
                if (state.taken == 0)
                    return node == zoom_root_ && state.total > 0;
                return state.taken < state.total;
            }

            // 이 폴더 안을 그릴 수 있으면 내용 칸(헤더 띠와 여백을 뺀 자리)을 돌려준다.
            [[nodiscard]] std::optional<box> open_content(const node_index node, const box& rect, const std::uint16_t depth) const
            {
                const scan_node& item { result_.nodes[node] };
                if (item.is_directory() == false
                    || depth + 1 >= std::numeric_limits<std::uint16_t>::max())
                    return std::nullopt;

                const double content_inset { half_gap_ * 2.0 };
                const box content {
                    rect.x + content_inset
                    , rect.y + header_
                    , rect.width - content_inset * 2.0
                    , rect.height - header_ - content_inset
                };

                if (content.width <= 0.0
                    || content.height <= 0.0
                    || content.width < static_cast<double>(options_.group_min_width)
                    || content.height < static_cast<double>(options_.group_min_height)
                    || content.width * content.height < static_cast<double>(options_.group_min_area))
                    return std::nullopt;

                // 비싼 검사는 크기 문턱을 넘은 칸에만 한다.
                if (has_sized_child(result_, item, options_.measure) == false
                    || (options_.keep_closed != nullptr && options_.keep_closed(node)))
                    return std::nullopt;
                return content;
            }

            const scan_result& result_;
            const treemap_options& options_;
            double half_gap_ { 0 };
            double min_tile_ { 0 };
            double header_ { 0 };
            node_index zoom_root_ { no_node };
            std::unordered_map<node_index, group_state> groups_ {};
        };
    }

    std::uint64_t treemap_bytes(const scan_node& node, const treemap_measure measure) noexcept
    {
        return measure == treemap_measure::logical ? node.logical_bytes : node.allocated_bytes;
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
            || options.max_tiles == 0)
            return tiles;

        // 예산을 나눌 때의 배치와 칸을 낼 때의 배치는 "+N" 칸이 끼는 만큼 모양이 조금 다르다. 그 차이로 "+N"이 더 서서
        // 상한을 넘으면 넘친 만큼 예산을 줄여 다시 나눈다. 예산이 1이면 확대 루트 아래 칸 하나와 "+N" 하나라 반드시 끝난다.
        planner layout { result, options };
        std::size_t budget { options.max_tiles };
        while (true)
        {
            tiles.clear();
            layout.plan(zoom_root, to_box(bounds), budget);
            layout.emit(zoom_root, to_box(bounds), 0, tiles);
            if (tiles.size() <= options.max_tiles
                || budget <= 1)
                break;

            budget -= std::min(budget - 1, tiles.size() - options.max_tiles);
        }
        return tiles;
    }
}
