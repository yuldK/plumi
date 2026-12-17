#include "presentation/treemap_model.h"
#include "domain/text_catalog.h"

#include "domain/size_format.h"
#include "presentation/workspace_groups.h"
#include "presentation/workspace_view_model.h"

#include <algorithm>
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
                return tr(u8"map.certain");
            case confidence::high:
                return tr(u8"map.candidate");
            case confidence::medium:
            case confidence::needs_ai:
                return tr(u8"map.review");
            case confidence::protected_:
                return tr(u8"map.protected");
            }
            return tr(u8"map.review");
        }

        // 툴팁 둘째 줄이다: "후보(H) · 재빌드(R1)"(MainV2 툴팁). 종류는 첫 줄의 칸 이름과 셋째 줄의 근거가 말한다.
        // 체크 여부(" · 체크됨")는 배치 캐시 밖의 상태라 그리는 쪽이 붙인다.
        [[nodiscard]] std::u8string class_line(const verdict& value)
        {
            const regen_cost cost { shown_cost(value) };
            return std::u8string { grade_word(value.grade) } + u8"(" + std::u8string { confidence_letter(value.grade) } + u8")"
                + u8" · " + std::u8string { regen_cost_name(cost) } + u8"(" + std::u8string { regen_cost_label(cost) } + u8")"
            ;
        }

        // 경계 판정(PR-02)의 라벨 설명이다. 규칙 이름("중첩 저장소 경계") 대신 무엇의 경계인지 말한다(MainV2 "· worktree 경계").
        [[nodiscard]] std::u8string boundary_detail(const verdict& value)
        {
            if (value.git_boundary == git_boundary_kind::worktree)
                return tr(u8"map.worktree");
            if (value.git_boundary == git_boundary_kind::submodule)
                return tr(u8"map.submodule");
            return tr(u8"map.repository");
        }

        [[nodiscard]] std::u8string verdict_detail(const verdict& value)
        {
            if (value.rule_id == u8"PR-02")
                return boundary_detail(value);
            const artifact_rule* const rule { find_rule(value.rule_id) };
            std::u8string text { rule != nullptr ? std::u8string { rule->name } : std::u8string { value.rule_id } };
            if (value.grade != confidence::protected_ && shown_cost(value) == regen_cost::r2_redownload)
                text += tr(u8"map.download");
            return text;
        }

        // 판정 칸 셋째 줄의 앞부분 "규칙 ID 근거 첫 줄"이다. 막는 항목이 있으면 그 안내만 쓰므로 비어 있다.
        [[nodiscard]] std::u8string verdict_evidence(const verdict& value)
        {
            if (value.blockers.empty() == false)
                return {};
            if (value.evidence.empty() == false)
                return std::u8string { value.rule_id } + u8" " + value.evidence.front();
            return std::u8string { value.rule_id };
        }

        [[nodiscard]] std::u8string verdict_note(const verdict& value)
        {
            if (value.blockers.empty() == false)
                return tr(u8"map.blocked", { { u8"count", format_count(value.blockers.size()) } });
            std::u8string note { verdict_evidence(value) };
            if (value.grade != confidence::protected_ && value.default_checked == false)
                note += tr(u8"map.unselected");
            return note;
        }

        void describe_node(treemap_cell& cell, const scan_result& result, const classification& classes, const node_index node, const treemap_measure measure)
        {
            const scan_node& item { result.nodes[node] };
            cell.key = node_relative_path(result, node);
            cell.owner = cell.key;
            cell.name = item.name;
            cell.size_text = format_bytes(treemap_bytes(item, measure));
            cell.kind = node < classes.node_classes.size() ? classes.node_classes[node] : display_class::other;
            cell.zoomable = item.is_directory() && item.has(node_flag::reparse_point) == false && item.child_count > 0;

            const verdict* const value { covering_verdict(classes, node) };
            if (value != nullptr && value->node == node)
            {
                cell.detail = verdict_detail(*value);
                cell.tooltip_class = class_line(*value);
                cell.tooltip_note = verdict_note(*value);
                cell.tooltip_note_span = verdict_evidence(*value);
            }
            else if (const verdict* const candidate { enclosing_candidate(classes, node) }; candidate != nullptr)
            {
                // 산출물 안쪽이다. 후보가 아니고 바깥 후보에 흡수된 근거라 "어느 후보에 들었는지"를 말한다.
                const std::u8string_view owner_name { result.nodes[candidate->node].name };
                cell.inner = true;
                cell.container = node_relative_path(result, candidate->node);
                // 나눠 지우는 후보가 피해 가는 곳(열지 못한 폴더, 저장소·링크를 품은 조상)은 후보를 지워도 남는다. "포함"이라 하지 않는다.
                const bool left { candidate_leaves_behind(result, *candidate, node) };
                cell.tooltip_class = left
                    ? tr(u8"map.kept", { { u8"name", owner_name }, { u8"grade", grade_word(candidate->grade) }, { u8"code", confidence_letter(candidate->grade) } })
                    : tr(u8"map.included", { { u8"name", owner_name }, { u8"grade", grade_word(candidate->grade) }, { u8"code", confidence_letter(candidate->grade) } })
                ;
                cell.tooltip_class_span = std::u8string { owner_name };
                if (item.is_directory())
                    cell.tooltip_note = tr(u8"map.contents", { { u8"files", format_count(item.file_count) }, { u8"folders", format_count(item.directory_count) } });
                else
                    cell.tooltip_note = tr(u8"map.file");
                cell.tooltip = cell.name + u8" · " + cell.size_text;
                cell.access_name = left
                    ? tr(u8"map.kept_label", { { u8"name", cell.name }, { u8"size", cell.size_text }, { u8"owner", owner_name } })
                    : tr(u8"map.included_label", { { u8"name", cell.name }, { u8"size", cell.size_text }, { u8"owner", owner_name } })
                ;
                return;
            }
            else if (value != nullptr)
            {
                cell.inner = true;
                cell.tooltip_class = class_line(*value);
                cell.tooltip_note_span = node_relative_path(result, value->node);
                cell.tooltip_note = tr(u8"map.inherits", { { u8"path", cell.tooltip_note_span } });
            }
            else
            {
                cell.tooltip_class = tr(u8"map.other");
                if (item.has(node_flag::reparse_point))
                    cell.tooltip_note = tr(u8"map.reparse");
                else if (item.is_directory())
                    cell.tooltip_note = tr(u8"map.contents", { { u8"files", format_count(item.file_count) }, { u8"folders", format_count(item.directory_count) } });
                else
                    cell.tooltip_note = tr(u8"map.file");
            }
            cell.tooltip = cell.name + u8" · " + cell.size_text;
            // 보조 기술 이름은 "이름 크기, 등급(글자)"다("vs2026 4.2 GB, 확실(C)", "wt-nodes 3.9 GB, 보호" — design.md 보조 기술 이름).
            // 판정 없는 칸·상위 판정을 따르는 칸은 화면 분류 이름이다. 체크 여부는 배치 캐시 밖이라 칸 요소가 붙인다.
            std::u8string state {};
            if (value != nullptr && value->node == node && value->grade == confidence::protected_)
                state = tr(u8"map.protected");
            else if (value != nullptr && value->node == node)
                state = std::u8string { grade_word(value->grade) } + u8"(" + std::u8string { confidence_letter(value->grade) } + u8")";
            else
                state = std::u8string { display_class_name(cell.kind) };
            cell.access_name = cell.name + u8" " + cell.size_text + u8", " + state;
        }

        void describe_other(treemap_cell& cell, const scan_result& result, const node_index parent, const node_index zoom)
        {
            const std::u8string parent_key { parent < result.nodes.size() ? node_relative_path(result, parent) : std::u8string {} };
            cell.key = parent_key;
            cell.owner = treemap_other_owner(parent_key);
            cell.name = u8"+" + format_count(cell.tile.other_count);
            cell.size_text = format_bytes(cell.tile.other_bytes);
            cell.kind = display_class::other;
            // 확대 루트 바로 아래의 "+N"은 들어갈 곳이 지금 자리다.
            cell.zoomable = parent != zoom && parent < result.nodes.size();
            cell.tooltip = tr(u8"map.small", { { u8"count", format_count(cell.tile.other_count) }, { u8"size", cell.size_text } });
            cell.tooltip_class = tr(u8"map.small_hint");
            cell.tooltip_note = cell.zoomable ? tr(u8"map.zoom") : tr(u8"map.zoom_hint");
            cell.access_name = tr(u8"map.small_label", { { u8"count", format_count(cell.tile.other_count) }, { u8"size", cell.size_text } });
        }

        // 이 노드의 안을 칸으로 펼치지 않는다. 개관의 잡음을 줄이는 규칙일 뿐이라 확대 루트에 따라 달라진다.
        //  - git 메타데이터(PR-01)는 통째로 한 칸이다. 안의 objects·modules는 사람이 고를 것이 아니다.
        //  - 산출물 후보 안은 닫지 않는다(MainV2: vs2026 › src › luil.dir › Debug). 단계 수가 아니라 칸 크기가 멈춘다 —
        //    다른 폴더와 같은 문턱(내용 칸 28×20·1,600px², 4 아래는 부모의 "+N", 화면에 1,500칸)이다.
        //    보호 판정(서브모듈 경계) 안도 펼친다 — 그 안에 따로 판정된 후보(skia-prep)가 있다.
        //  - 검토 후보(M·A)는 닫는다(MainV2의 video-benchmark는 빗금 한 칸). 사람이 열어 보고 정할 폴더라 안을 펼치면
        //    확실·후보 칸과 같은 무게로 읽힌다. 상세 카드·확대로 안을 본다.
        //  - 그 판정의 노드로, 또는 그 안으로 확대해 들어왔으면 닫지 않는다. 사용자가 일부러 들어온 곳의 안을 보려는 것이다.
        //    더 안쪽에 따로 선 판정은 그 노드가 확대 루트 아래에 있으므로 여전히 닫는다.
        //  - 이름이 .git인 폴더는 판정과 무관하게 닫는다. 후보 안 FetchContent 클론의 .git은 자기 판정(PR-01)이 서지 않고 바깥
        //    후보를 가리켜 위 규칙에 걸리지 않는다 — 그래도 안의 objects·pack은 사람이 고를 것이 아니다. 그 안으로 확대하면 연다.
        //  - 폴더 열기의 작업 영역 밖은 가장 바깥 칸 하나로 닫는다. 판정하지 않는 곳이라 안이 잡음이다. 그 안으로 확대하면 연다.
        // ".git"을 대소문자 없이 견준다(NTFS는 대소문자를 가리지 않는다).
        [[nodiscard]] bool is_git_folder_name(const std::u8string_view name) noexcept
        {
            constexpr std::u8string_view git { u8".git" };
            if (name.size() != git.size())
                return false;
            for (std::size_t index { 0 }; index < git.size(); ++index)
            {
                const char8_t unit { name[index] >= u8'A' && name[index] <= u8'Z' ? static_cast<char8_t>(name[index] - u8'A' + u8'a') : name[index] };
                if (unit != git[index])
                    return false;
            }
            return true;
        }

        class closed_rule
        {
        public:
            closed_rule(const scan_result& result, const classification& classes, node_index zoom, std::shared_ptr<const std::vector<std::int32_t>> slots)
                : result_ { result }
                , classes_ { classes }
                , slots_ { std::move(slots) }
            {
                // 확대 루트와 그 조상이다. 판정 노드가 이 안에 있으면 확대 루트가 그 판정 안에 있다는 뜻이다.
                while (zoom != no_node && zoom < result.nodes.size())
                {
                    zoom_path_.push_back(zoom);
                    zoom = result.nodes[zoom].parent;
                }
            }

            [[nodiscard]] bool operator()(const node_index node) const
            {
                if (slots_ != nullptr
                    && node < slots_->size()
                    && (*slots_)[node] == workspace_slot_outside
                    && std::ranges::find(zoom_path_, node) == zoom_path_.end()
                    && zoom_inside_outside() == false)
                    return true;
                if (node < result_.nodes.size()
                    && result_.nodes[node].is_directory()
                    && is_git_folder_name(result_.nodes[node].name)
                    && std::ranges::find(zoom_path_, node) == zoom_path_.end())
                    return true;
                const verdict* const value { covering_verdict(classes_, node) };
                if (value == nullptr
                    || value->node != node
                    || std::ranges::find(zoom_path_, value->node) != zoom_path_.end())
                    return false;
                return value->rule_id == u8"PR-01"
                    || value->grade == confidence::medium
                    || value->grade == confidence::needs_ai
                ;
            }

        private:
            // 확대 루트가 작업 영역 밖 안이다. 사용자가 일부러 들어온 곳이라 그 안을 닫지 않는다.
            [[nodiscard]] bool zoom_inside_outside() const
            {
                return zoom_path_.empty() == false
                    && zoom_path_.front() < slots_->size()
                    && (*slots_)[zoom_path_.front()] == workspace_slot_outside
                ;
            }

            const scan_result& result_;
            const classification& classes_;
            std::shared_ptr<const std::vector<std::int32_t>> slots_ {};
            std::vector<node_index> zoom_path_ {};
        };

        [[nodiscard]] treemap_workspace_index::figures count_workspaces(const scan_result& result, const classification& classes, const std::vector<std::int32_t>& slots, const treemap_measure measure)
        {
            treemap_workspace_index::figures figures {};
            figures.artifact_bytes.assign(classes.workspaces.size(), 0);
            figures.candidates.assign(classes.workspaces.size(), 0);
            if (classes.node_classes.size() != result.nodes.size())
                return figures;
            for (std::size_t index = 0; index < result.nodes.size(); ++index)
            {
                const std::int32_t slot { slots[index] };
                if (slot < 0)
                    continue;
                const display_class kind { classes.node_classes[index] };
                if (kind == display_class::protected_ || kind == display_class::other)
                    continue;
                const scan_node& node { result.nodes[index] };
                std::uint64_t own { treemap_bytes(node, measure) };
                for (std::uint32_t position = 0; position < node.child_count; ++position)
                {
                    const std::uint64_t child { treemap_bytes(result.nodes[result.child(node, position)], measure) };
                    own = own > child ? own - child : 0;
                }
                figures.artifact_bytes[static_cast<std::size_t>(slot)] += own;
            }
            for (const verdict& value : classes.verdicts)
            {
                if (value.node >= slots.size() || slots[value.node] < 0)
                    continue;
                if (value.grade != confidence::protected_ && value.unit != delete_unit_kind::none)
                    ++figures.candidates[static_cast<std::size_t>(slots[value.node])];
            }
            return figures;
        }

        void describe_workspace(treemap_cell& cell, const discovered_workspace& workspace, const std::uint64_t total, const std::uint64_t artifacts, const std::size_t candidates)
        {
            cell.role = treemap_role::workspace;
            cell.workspace = workspace.kind;
            const std::u8string share { percent_text(artifacts, total) };
            cell.detail = std::u8string { workspace_kind_short(workspace.kind) } + (artifacts > 0 ? tr(u8"map.artifacts") + share : std::u8string { tr(u8"map.no_artifacts") });
            cell.tooltip_class = std::u8string { workspace_kind_long(workspace.kind) } + tr(u8"map.count", { { u8"count", format_count(candidates) } });
            cell.tooltip_note = artifacts > 0 ? tr(u8"map.artifact_size") + format_bytes(artifacts) + u8" (" + share + u8")" : std::u8string { tr(u8"map.none") };
            cell.access_name = cell.name + u8" " + cell.size_text + u8", " + std::u8string { workspace_kind_long(workspace.kind) }
                + (artifacts > 0 ? tr(u8"map.artifact_share") + share : std::u8string { tr(u8"map.empty") })
            ;
        }

        void describe_outside(treemap_cell& cell)
        {
            cell.role = treemap_role::outside;
            cell.kind = display_class::other;
            cell.detail.clear();
            cell.inner = false;
            cell.tooltip_class = tr(u8"map.outside");
            cell.access_name = cell.name + u8" " + cell.size_text + tr(u8"map.outside_label");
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

    std::shared_ptr<const treemap_workspace_index> index_workspaces(const scan_result& result, const classification& classes, const treemap_measure measure)
    {
        // 작업 영역 수가 아니라 열기 방식으로 가른다. 폴더 열기에서 작업 영역을 하나도 찾지 못했어도 루트 아래는 모두
        // 작업 영역 밖이다 — 사이드바 아래 줄이 "작업 영역 밖 N곳"이라 말하는 칸을 지도도 점선 밖 칸으로 그린다.
        if (classes.mode != open_mode::folder_of_workspaces || result.nodes.empty())
            return nullptr;
        auto index { std::make_shared<treemap_workspace_index>() };
        index->slots = std::make_shared<const std::vector<std::int32_t>>(map_workspace_slots(result, classes));
        index->counts = count_workspaces(result, classes, *index->slots, measure);
        return index;
    }

    std::shared_ptr<const treemap_model> build_treemap_model(
        const scan_result& result
        , const classification& classes
        , const std::u8string_view zoom_key
        , const float width
        , const float height
        , const treemap_measure measure
    )
    {
        return build_treemap_model(result, classes, zoom_key, width, height, measure, index_workspaces(result, classes, measure).get());
    }

    std::shared_ptr<const treemap_model> build_treemap_model(
        const scan_result& result
        , const classification& classes
        , const std::u8string_view zoom_key
        , const float width
        , const float height
        , const treemap_measure measure
        , const treemap_workspace_index* const workspaces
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

        // 폴더 열기면 노드마다 든 작업 영역(앞서 센 것)을 닫기 규칙과 칸 설명이 함께 쓴다.
        std::shared_ptr<const std::vector<std::int32_t>> slots {};
        const treemap_workspace_index::figures empty_figures {};
        const treemap_workspace_index::figures& figures { workspaces != nullptr ? workspaces->counts : empty_figures };
        if (classes.mode == open_mode::folder_of_workspaces && workspaces != nullptr && workspaces->slots != nullptr && workspaces->slots->size() == result.nodes.size())
            slots = workspaces->slots;

        // 단계 수로 멈추지 않는다. 칸 크기와 칸 수 상한(treemap_layout.h의 문턱)이 깊이를 정한다.
        treemap_options options {};
        options.keep_closed = closed_rule { result, classes, zoom, slots };
        options.measure = measure;
        const std::vector<treemap_tile> tiles { layout_treemap(result, zoom, layout_rect { 0.0f, 0.0f, width, height }, options) };
        model->cells.reserve(tiles.size());
        model->by_owner.reserve(tiles.size());
        for (const treemap_tile& tile : tiles)
        {
            if (tile.node >= result.nodes.size())
                continue;

            treemap_cell cell {};
            cell.tile = tile;
            if (tile.is_other)
            {
                describe_other(cell, result, tile.node, zoom);
            }
            else
            {
                describe_node(cell, result, classes, tile.node, measure);
                if (slots != nullptr && tile.node < slots->size())
                {
                    const std::int32_t slot { (*slots)[tile.node] };
                    if (slot >= 0 && classes.workspaces[static_cast<std::size_t>(slot)].node == tile.node)
                    {
                        const auto position { static_cast<std::size_t>(slot) };
                        describe_workspace(cell, classes.workspaces[position], treemap_bytes(result.nodes[tile.node], measure), figures.artifact_bytes[position], figures.candidates[position]);
                    }
                    else if (slot == workspace_slot_outside && tile.node != zoom)
                    {
                        // 가장 바깥의 밖 칸만 점선이다. 밖으로 확대해 들어왔으면 그 안은 보통 칸이다.
                        const node_index parent { result.nodes[tile.node].parent };
                        if (parent != no_node && parent < slots->size() && (*slots)[parent] != workspace_slot_outside)
                            describe_outside(cell);
                    }
                }
            }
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
        , const treemap_measure measure
    )
    {
        if (result == nullptr || classes == nullptr)
            return std::make_shared<const treemap_model>();
        if (model_ != nullptr
            && result_ == result
            && classes_ == classes
            && zoom_key_ == zoom_key
            && same_size(width_, width)
            && same_size(height_, height)
            && measure_ == measure)
            return model_;

        // 작업 영역 칸 계산(노드 전체를 한 번 훑는다)은 판·판정·크기 기준이 같으면 다시 쓴다. 확대·휠마다 30만 노드를
        // 다시 훑으면 Debug에서 한 단계에 0.3초가 넘게 걸린다.
        if (workspaces_ == nullptr || result_ != result || classes_ != classes || measure_ != measure)
            workspaces_ = index_workspaces(*result, *classes, measure);
        model_ = build_treemap_model(*result, *classes, zoom_key, width, height, measure, workspaces_.get());
        result_ = result;
        classes_ = classes;
        zoom_key_ = zoom_key;
        width_ = width;
        height_ = height;
        measure_ = measure;
        return model_;
    }

    void treemap_cache::clear() noexcept
    {
        model_.reset();
        workspaces_.reset();
        result_.reset();
        classes_.reset();
        zoom_key_.clear();
    }
}
