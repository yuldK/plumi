#include "presentation/treemap_model.h"

#include "domain/size_format.h"

#include <cmath>
#include <utility>

namespace wsc {
    namespace {
        // 크기가 이만큼 바뀌지 않았으면 같은 크기로 본다(논리 픽셀). 배율을 나눈 값의 반올림 오차를 삼킨다.
        constexpr float size_tolerance { 0.5f };

        [[nodiscard]] const verdict* covering_verdict(const classification& classes, const node_index node)
        {
            if (node >= classes.node_verdicts.size())
                return nullptr;
            const std::int32_t index { classes.node_verdicts[node] };
            if (index < 0 || static_cast<std::size_t>(index) >= classes.verdicts.size())
                return nullptr;
            return &classes.verdicts[static_cast<std::size_t>(index)];
        }

        [[nodiscard]] regen_cost shown_cost(const verdict& value)
        {
            return value.contains_redownload && value.cost < regen_cost::r2_redownload ? regen_cost::r2_redownload : value.cost;
        }

        // 등급 글자 앞의 낱말이다("후보(H)"). 화면 분류 이름을 쓰면 R2가 "의존성(H)"이 되어 등급과 비용이 한 낱말에 섞인다.
        [[nodiscard]] std::u8string_view grade_word(const confidence grade) noexcept
        {
            switch (grade)
            {
            case confidence::certain:
                return u8"확실";
            case confidence::high:
                return u8"후보";
            case confidence::medium:
            case confidence::needs_ai:
                return u8"검토";
            case confidence::protected_:
                return u8"보호";
            }
            return u8"검토";
        }

        [[nodiscard]] std::u8string class_line(const verdict& value)
        {
            const regen_cost cost { shown_cost(value) };
            return std::u8string { category_name(value.category) }
                + u8" · " + std::u8string { grade_word(value.grade) } + u8"(" + std::u8string { confidence_letter(value.grade) } + u8")"
                + u8" · " + std::u8string { regen_cost_name(cost) } + u8"(" + std::u8string { regen_cost_label(cost) } + u8")"
            ;
        }

        [[nodiscard]] std::u8string verdict_detail(const verdict& value)
        {
            const artifact_rule* const rule { find_rule(value.rule_id) };
            std::u8string text { rule != nullptr ? std::u8string { rule->name } : std::u8string { value.rule_id } };
            if (value.grade != confidence::protected_ && shown_cost(value) == regen_cost::r2_redownload)
                text += u8" · 다시 받기 필요";
            return text;
        }

        [[nodiscard]] std::u8string verdict_note(const verdict& value)
        {
            if (value.blockers.empty() == false)
                return u8"통째로 지울 수 없음 — 막는 항목 " + format_count(value.blockers.size()) + u8"개";
            std::u8string note {};
            if (value.evidence.empty() == false)
                note = std::u8string { value.rule_id } + u8" " + value.evidence.front();
            else
                note = std::u8string { value.rule_id };
            if (value.grade != confidence::protected_ && value.default_checked == false)
                note += u8" — 기본으로 고르지 않습니다";
            return note;
        }

        void describe_node(treemap_cell& cell, const scan_result& result, const classification& classes, const node_index node)
        {
            const scan_node& item { result.nodes[node] };
            cell.key = node_relative_path(result, node);
            cell.owner = cell.key;
            cell.name = item.name;
            cell.size_text = format_bytes(item.allocated_bytes);
            cell.kind = node < classes.node_classes.size() ? classes.node_classes[node] : display_class::other;
            cell.zoomable = item.is_directory() && item.has(node_flag::reparse_point) == false && item.child_count > 0;

            const verdict* const value { covering_verdict(classes, node) };
            if (value != nullptr && value->node == node)
            {
                cell.detail = verdict_detail(*value);
                cell.tooltip_class = class_line(*value);
                cell.tooltip_note = verdict_note(*value);
            }
            else if (value != nullptr)
            {
                cell.inner = true;
                cell.tooltip_class = class_line(*value);
                cell.tooltip_note = u8"상위 " + node_relative_path(result, value->node) + u8"의 판정을 따릅니다";
            }
            else
            {
                cell.tooltip_class = u8"기타 · 판정 없음";
                if (item.has(node_flag::reparse_point))
                    cell.tooltip_note = u8"재분석 지점 — 따라가지 않고 크기에 넣지 않습니다";
                else if (item.is_directory())
                    cell.tooltip_note = u8"파일 " + format_count(item.file_count) + u8"개 · 폴더 " + format_count(item.directory_count) + u8"개";
                else
                    cell.tooltip_note = u8"파일";
            }
            cell.tooltip = cell.name + u8" · " + cell.size_text;
            cell.access_name = cell.name + u8", " + cell.size_text + u8", " + std::u8string { display_class_name(cell.kind) };
        }

        void describe_other(treemap_cell& cell, const scan_result& result, const node_index parent)
        {
            const std::u8string parent_key { parent < result.nodes.size() ? node_relative_path(result, parent) : std::u8string {} };
            cell.key = parent_key;
            cell.owner = treemap_other_owner(parent_key);
            cell.name = u8"+" + format_count(cell.tile.other_count);
            cell.size_text = format_bytes(cell.tile.other_bytes);
            cell.kind = display_class::other;
            cell.zoomable = parent != 0 && parent < result.nodes.size();
            cell.tooltip = u8"작은 항목 " + format_count(cell.tile.other_count) + u8"개 · " + cell.size_text;
            cell.tooltip_class = u8"칸으로 그리기에 작은 항목을 묶었습니다";
            cell.tooltip_note = cell.zoomable ? u8"두 번 누르면 이 폴더로 확대합니다" : u8"폴더로 확대하면 따로 보입니다";
            cell.access_name = u8"작은 항목 " + format_count(cell.tile.other_count) + u8"개, " + cell.size_text + u8", 기타";
        }

        // design.md의 "최대 3단계"는 확대 루트의 자식 아래로 세 번 더 들어가는 깊이다. Main 시안이 루트에서
        // third_party › luil › third_party › skia-prep 네 줄의 칸을 그린다 — 그래야 가장 큰 후보(의존성 캐시)가 첫 화면에
        // 보인다. 칸 수는 max_tiles(1,500)가 그대로 막는다.
        [[nodiscard]] treemap_options layout_options() noexcept
        {
            treemap_options options {};
            options.max_depth = 4;
            return options;
        }

        // 이 노드의 안을 칸으로 펼치지 않는다(Main 시안).
        //  - git 메타데이터(PR-01)는 통째로 한 칸이다. 안의 objects·modules는 사람이 고를 것이 아니다.
        //  - 산출물(보호가 아닌 판정) 안은 한 단계만 보인다(vs2026 › src). 그보다 깊은 칸은 지울 단위가 아니라 잡음이다.
        //    보호 판정(서브모듈 경계) 안은 그대로 펼친다 — 그 안에 따로 판정된 후보(skia-prep)가 있다.
        [[nodiscard]] bool keeps_closed(const classification& classes, const node_index node)
        {
            const verdict* const value { covering_verdict(classes, node) };
            if (value == nullptr)
                return false;
            if (value->node == node)
                return value->rule_id == u8"PR-01";
            return value->grade != confidence::protected_;
        }

        // 위쪽 어느 조상이 닫혀 있으면 이 칸은 그리지 않는다. 배치의 깊이가 4단계라 거슬러 오르는 길은 짧다.
        [[nodiscard]] bool under_closed(const scan_result& result, const classification& classes, node_index node, const node_index zoom)
        {
            while (node != no_node && node < result.nodes.size() && node != zoom)
            {
                if (keeps_closed(classes, node))
                    return true;
                node = result.nodes[node].parent;
            }
            return false;
        }

        [[nodiscard]] bool same_size(const float left, const float right) noexcept
        {
            return std::fabs(left - right) < size_tolerance;
        }
    }

    std::u8string treemap_other_owner(const std::u8string_view parent_key)
    {
        return std::u8string { parent_key } + u8"|+";
    }

    std::shared_ptr<const treemap_model> build_treemap_model(
        const scan_result& result
        , const classification& classes
        , const std::u8string_view zoom_key
        , const float width
        , const float height
    )
    {
        auto model { std::make_shared<treemap_model>() };
        model->width = width;
        model->height = height;
        if (result.nodes.empty() || width <= 0.0f || height <= 0.0f)
            return model;

        node_index zoom { zoom_key.empty() ? 0 : find_node_by_relative_path(result, zoom_key) };
        if (zoom == no_node)
            zoom = 0;

        const std::vector<treemap_tile> tiles { layout_treemap(result, zoom, layout_rect { 0.0f, 0.0f, width, height }, layout_options()) };
        model->cells.reserve(tiles.size());
        model->by_owner.reserve(tiles.size());
        for (const treemap_tile& tile : tiles)
        {
            if (tile.node >= result.nodes.size())
                continue;
            // "기타" 칸의 node는 부모라 부모부터, 보통 칸은 부모부터 거슬러 올라 닫힌 조상을 찾는다.
            const node_index first_ancestor { tile.is_other ? tile.node : result.nodes[tile.node].parent };
            if (under_closed(result, classes, first_ancestor, zoom))
                continue;

            treemap_cell cell {};
            cell.tile = tile;
            if (tile.is_other == false && tile.is_group && keeps_closed(classes, tile.node))
            {
                cell.tile.is_group = false;
                cell.tile.content = cell.tile.rect;
            }
            if (tile.is_other)
                describe_other(cell, result, tile.node);
            else
                describe_node(cell, result, classes, tile.node);
            // 같은 owner가 둘이면 hover·초점이 엉뚱한 칸에 붙는다. 배치가 같은 노드를 두 번 내는 일은 없지만 지켜 둔다.
            if (model->by_owner.contains(cell.owner))
                continue;
            model->by_owner.emplace(cell.owner, model->cells.size());
            model->cells.push_back(std::move(cell));
        }
        return model;
    }

    std::shared_ptr<const treemap_model> treemap_cache::get(
        const std::shared_ptr<const scan_result>& result
        , const std::shared_ptr<const classification>& classes
        , const std::u8string& zoom_key
        , const float width
        , const float height
    )
    {
        if (result == nullptr || classes == nullptr)
            return std::make_shared<const treemap_model>();
        if (model_ != nullptr
            && result_ == result
            && classes_ == classes
            && zoom_key_ == zoom_key
            && same_size(width_, width)
            && same_size(height_, height))
            return model_;

        model_ = build_treemap_model(*result, *classes, zoom_key, width, height);
        result_ = result;
        classes_ = classes;
        zoom_key_ = zoom_key;
        width_ = width;
        height_ = height;
        return model_;
    }

    void treemap_cache::clear() noexcept
    {
        model_.reset();
        result_.reset();
        classes_.reset();
        zoom_key_.clear();
    }
}
