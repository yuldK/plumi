#include "presentation/views/main_view.h"

#include "domain/size_format.h"
#include "presentation/intents.h"
#include "presentation/views/artifact_table.h"
#include "presentation/ui/treemap_element.h"
#include "presentation/views/detail_card.h"
#include "presentation/views/result_card.h"
#include "presentation/views/scanning_view.h"
#include "presentation/views/summary_bar.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/breadcrumb_element.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/info_bar_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/split_handle_element.h"
#include "luil/ui/text_block.h"

#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkTypeface.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 틀의 치수다(논리 픽셀, docs/design.md "틀의 치수").
        constexpr float navigation_height { 33.0f };
        constexpr float split_width { 6.0f };
        constexpr float treemap_margin { 8.0f };
        constexpr float legend_spacing { 14.0f };
        // 경로 막대 줄의 치수다. 높이·꺾쇠 칸·글리프는 luil 경로 막대의 것(24·16·12)과 같게 두어 루트와 나머지 막대가
        // 한 막대처럼 읽히게 한다. 안내 글은 120 아래로 남으면 읽히지 않아 감춘다.
        constexpr float path_bar_height { 24.0f };
        constexpr float path_separator_width { 16.0f };
        constexpr float path_separator_glyph { 12.0f };
        constexpr float path_hint_gap { 8.0f };
        constexpr float path_hint_minimum { 120.0f };
        constexpr float path_font_size { 12.0f };
        constexpr float path_item_padding { 6.0f };
        constexpr float path_item_corner { 3.0f };

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_divider(std::u8string owner)
        {
            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.divider; };
            return std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, std::move(owner) }, std::move(config));
        }

        // 확대한 경로의 조각들이다(루트 다음부터). 루트 조각은 따로 선다(`path_bar_element`).
        [[nodiscard]] std::vector<luil::breadcrumb_segment> zoom_segments(const app_state& state)
        {
            std::vector<luil::breadcrumb_segment> segments {};
            if (state.stage != app_stage::main)
                return segments;
            std::size_t start { 0 };
            while (start < state.zoom.size())
            {
                std::size_t end { state.zoom.find(u8'\\', start) };
                if (end == std::u8string::npos)
                    end = state.zoom.size();
                segments.push_back({ .key = state.zoom.substr(0, end), .label = state.zoom.substr(start, end - start), .has_children = false });
                start = end + 1;
            }
            return segments;
        }

        // 경로 막대의 루트 조각이다. luil 경로 막대의 조각과 같은 글·여백·hover로 그린다.
        // 따로 세우는 까닭: 루트만 담은 luil 막대는 그 조각이 "지금 자리"(마지막 조각)라 누를 수 없다(breadcrumb_element.h
        // `navigate`). 확대해 들어간 동안에는 루트가 눌러 돌아갈 자리여야 한다.
        class root_crumb_element final : public luil::ui_element
        {
        public:
            root_crumb_element(std::u8string label, const bool current)
                : ui_element({ kind_button, u8"path-root" })
                , label_ { std::move(label) }
                , current_ { current }
            {
                set_tooltip(label_);
                if (current_)
                {
                    // 지금 자리도 Tab으로 서서 이름을 읽는다(luil 막대의 지금 자리와 같다).
                    set_tab_stop(true);
                    return;
                }
                set_cursor(luil::ui_cursor::hand);
                set_action(luil::ui_trigger::left_click, luil::make_message_action(navigate_intent {}));
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            [[nodiscard]] std::optional<luil::size_f> preferred_size(const luil::measure_context& context, float) const override
            {
                return luil::size_f { context.text_width(label_, path_font_size) + path_item_padding * 2.0f, path_bar_height };
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                const luil::rect_f box { bounds() };
                const float scale { context.scale };
                if (current_ == false)
                    luil::draw_hover_fill(context, box, id(), interaction, enabled(), path_item_corner * scale);
                const float padding { path_item_padding * scale };
                const luil::rect_f text { box.x + padding, box.y, std::max(0.0f, box.width - padding * 2.0f), box.height };
                luil::draw_text_block(context, label_, text, { .font = { .size = path_font_size }, .elide = luil::text_elide::end }
                    , luil::solid_paint(current_ ? context.palette.primary_foreground : context.palette.secondary_foreground)
                );
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::link, .name = label_ };
            }

        private:
            std::u8string label_ {};
            bool current_ { false };
        };

        // 경로 막대 줄이다: [루트] › [확대한 경로] [안내 글].
        //
        // luil 경로 막대는 폭이 모자라면 **앞부터** 접는다(breadcrumb_element.h) — 루트가 먼저 사라진다. 깊이 들어간
        // 사용자에게는 어느 작업 영역인지(루트)와 지금 자리(끝)가 함께 보여야 하므로 루트를 조각 하나로 따로 세우고, 나머지
        // 막대가 루트 바로 뒤(가운데)부터 "…"로 접게 해 "루트 › … › 끝"이 되게 한다.
        // 또 막대를 맞춤(`add_fit`)으로 담으면 원하는 폭이 그대로 slot이 되어 접히지 않고 넘친다. 그래서 이 줄이 남은 폭에서
        // 막대의 원하는 폭과 남은 폭 중 작은 쪽을 주고, 그러고도 남는 폭에만 안내 글을 둔다.
        class path_bar_element final : public luil::ui_element
        {
        public:
            path_bar_element(std::unique_ptr<luil::ui_element> root, std::unique_ptr<luil::ui_element> rest, std::unique_ptr<luil::ui_element> hint)
                : ui_element({ kind_layout, u8"path-bar-row" })
            {
                root_ = root.get();
                add_child(std::move(root));
                if (rest != nullptr)
                {
                    rest_ = rest.get();
                    add_child(std::move(rest));
                }
                hint_ = hint.get();
                add_child(std::move(hint));
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
                const luil::rect_f box { context.slot };
                const float scale { context.scale > 0.0f ? context.scale : 1.0f };
                const luil::measure_context measure { context.measure() };
                const float right { box.x + box.width };
                float x { box.x };
                const auto place = [&](luil::ui_element& child, const float wanted)
                {
                    const float width { std::max(0.0f, std::min(wanted, right - x)) };
                    child.arrange(context.for_child({ x, box.y, width, box.height }));
                    x += width;
                };
                const auto wanted_width = [&](const luil::ui_element& child)
                {
                    const std::optional<luil::size_f> size { child.preferred_size(measure, std::max(0.0f, right - x) / scale) };
                    return size.has_value() ? size->width * scale : 0.0f;
                };

                place(*root_, wanted_width(*root_));
                separator_ = {};
                if (rest_ != nullptr)
                {
                    separator_ = { x, box.y, std::min(path_separator_width * scale, std::max(0.0f, right - x)), box.height };
                    x += separator_.width;
                    place(*rest_, wanted_width(*rest_));
                }
                x += path_hint_gap * scale;
                // 안내 글은 읽힐 만큼 남을 때만 둔다. 반 토막 난 안내는 경로를 가리기만 한다.
                const bool room { right - x >= path_hint_minimum * scale };
                hint_->set_visible(room);
                place(*hint_, room ? right - x : 0.0f);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                // 루트와 나머지 막대 사이의 꺾쇠다. 막대 안의 꺾쇠와 같은 글리프·크기·색으로 그어 한 막대처럼 읽히게 한다.
                if (context.codicon_typeface != nullptr && separator_.width > 0.0f)
                {
                    const SkFont font { sk_ref_sp(context.codicon_typeface), path_separator_glyph * context.scale };
                    luil::draw_centered_glyph(context.canvas, luil::codicons::icon_chevron_right, separator_, font, luil::solid_paint(context.palette.secondary_foreground));
                }
                draw_children(context, interaction);
            }

            // 루트 조각과 나머지 막대를 한 랜드마크로 묶는다. 루트만 있을 때(확대하지 않았을 때)도 경로 막대가 보조 기술에 선다.
            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::navigation, .name = u8"작업 영역 경로" };
            }

        private:
            luil::ui_element* root_ { nullptr };
            luil::ui_element* rest_ { nullptr };
            luil::ui_element* hint_ { nullptr };
            luil::rect_f separator_ {};
        };

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_path_bar(const app_state& state)
        {
            const bool main { state.stage == app_stage::main };
            std::vector<luil::breadcrumb_segment> rest { zoom_segments(state) };

            std::unique_ptr<luil::ui_element> rest_bar {};
            if (rest.empty() == false)
            {
                luil::breadcrumb_config crumbs {};
                crumbs.owner = u8"path-bar";
                crumbs.segments = std::move(rest);
                crumbs.name = u8"확대한 경로";
                crumbs.navigate = [](const std::u8string& key)
                {
                    return luil::make_app_action(navigate_intent { key });
                };
                // 접은 "…"은 가려진 조각 중 가장 깊은 곳(보이는 첫 조각의 부모)으로 간다. 앞 경로를 메뉴로 여는 것보다
                // 한 번에 한 단계씩 되짚는 쪽이 "상위 폴더로"와 같은 감각이다.
                crumbs.open_collapsed = [](const std::vector<std::u8string>& keys, const luil::ui_action_context&)
                {
                    return luil::make_app_action(navigate_intent { keys.empty() ? std::u8string {} : keys.back() });
                };
                crumbs.collapsed_label = u8"가려진 상위 폴더로";
                rest_bar = std::make_unique<luil::breadcrumb_element>(std::move(crumbs));
            }

            std::u8string hint { main ? std::u8string { u8"하위 폴더를 두 번 누르거나 Enter로 들어갑니다" } : state.workspace_path };
            const bool at_root { rest_bar == nullptr };
            return std::make_unique<path_bar_element>(std::make_unique<root_crumb_element>(state.workspace_name, at_root), std::move(rest_bar)
                , make_label(u8"navigation-hint", std::move(hint), 12.0f, luil::label_color_role::dim)
            );
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_legend(const app_state& state)
        {
            const bool ready { state.stage == app_stage::main && state.result != nullptr };
            constexpr std::array<display_class, 6> order {
                display_class::certain, display_class::candidate, display_class::review
                , display_class::dependency, display_class::protected_, display_class::other
            };
            auto row { make_row(u8"legend", legend_spacing) };
            for (const display_class kind : order)
            {
                std::u8string text { display_class_name(kind) };
                if (kind != display_class::other)
                    text += u8" " + (ready ? format_bytes(state.totals.class_bytes[static_cast<std::size_t>(kind)]) : std::u8string { u8"—" });
                // 칩을 누르면 그 분류만 강조하고(다시 누르면 푼다), Ctrl+누르기는 강조 묶음에 더하고 뺀다.
                // 보기 ▸ 분류 강조와 같은 값(`app_state::highlight`) 하나를 쓴다. 칩 모양은 강조 여부만 바꾼다.
                legend_state chip {};
                if (ready && state.modal == modal_kind::none)
                {
                    chip.action = [kind](const luil::ui_action_context& context) -> std::vector<luil::input_action>
                    {
                        return { luil::make_app_action(legend_click_intent { kind, context.control }) };
                    };
                }
                chip.highlighted = state.highlight != 0 && highlight_shows(state.highlight, kind);
                chip.dimmed = state.highlight != 0 && highlight_shows(state.highlight, kind) == false;
                row->add_fit(std::make_unique<legend_item>(u8"legend-" + std::u8string { display_class_name(kind) }, kind, std::move(text), std::move(chip)));
            }
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_navigation(const app_state& state)
        {
            const bool main { state.stage == app_stage::main };
            auto row { make_row(u8"navigation", 6.0f, luil::edge_insets { .left = 8.0f, .top = 0.0f, .right = 12.0f, .bottom = 1.0f }) };
            row->add(make_icon_button(u8"navigate-up", luil::codicons::icon_arrow_up, u8"상위 폴더로"
                    , luil::make_message_action(navigate_up_intent {}), main && state.zoom.empty() == false
                ), { .length = 24.0f, .cross_length = 24.0f }
            );

            // 경로 막대는 남은 폭을 받아 그 안에서 접는다. 맞춤으로 담으면 깊은 경로가 범례를 밀어내고 넘친다.
            row->add(make_path_bar(state), { .weight = 1.0f, .cross_length = path_bar_height, .minimum = 0.0f });
            row->add_fit(make_legend(state));

            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.window_background; };
            config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            config.border_sides = { .top = false, .right = false, .bottom = true, .left = false };
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"navigation-panel" }, std::move(config)) };
            panel->set_content(std::move(row));
            return panel;
        }

        // 트리맵 자리다. 바깥 여백 8 안에 크기 지도 요소 하나가 선다. 칸이 없으면(빈 폴더) 안내 글만 둔다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_treemap_area(const app_state& state, std::shared_ptr<const treemap_model> model)
        {
            luil::stack_config config {};
            config.direction = luil::stack_direction::column;
            config.padding = luil::edge_insets::all(treemap_margin);
            config.cross_alignment = luil::stack_alignment::stretch;
            auto slot { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"treemap-slot" }, config) };
            if (model == nullptr || model->cells.empty())
            {
                config.main_alignment = luil::stack_main_alignment::center;
                config.cross_alignment = luil::stack_alignment::center;
                auto empty { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"treemap-empty-slot" }, config) };
                empty->add_fit(make_label(u8"treemap-empty", u8"크기가 있는 항목이 없습니다", 12.0f, luil::label_color_role::dim));
                return empty;
            }

            treemap_view view {};
            view.selected = state.selected;
            view.tooltip_owner = state.tooltip_tile;
            view.checked.resize(model->cells.size(), 0);
            for (std::size_t index = 0; index < model->cells.size(); ++index)
            {
                const treemap_cell& cell { model->cells[index] };
                if (cell.tile.is_other == false && state.checked.contains(cell.key))
                    view.checked[index] = 1;
            }
            view.model = std::move(model);
            slot->add_flexible(std::make_unique<treemap_element>(std::move(view)));
            return slot;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_right_panel(const app_state& state, const float panel_width)
        {
            auto column { make_column(u8"side-column", 0.0f) };
            if (state.delete_result.has_value())
            {
                column->add_flexible(build_result_card(state));
            }
            else if (state.stage == app_stage::main && state.result != nullptr)
            {
                detail_card_view card { build_detail_card(state, panel_width) };
                column->add(std::move(card.element), card.height);
                column->add(make_divider(u8"side-divider"), 1.0f);
                column->add(build_artifact_head(state), table_head_height);
                column->add_flexible(build_artifact_table(state, panel_width));
            }
            else
            {
                column->add(build_artifact_head(state), table_head_height);
                column->add(make_divider(u8"side-divider"), 1.0f);
                column->add_flexible(build_scanning_panel_body());
            }

            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"side-panel" }, std::move(config)) };
            panel->set_content(std::move(column));
            return panel;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_content(const app_state& state, const float panel_width, std::shared_ptr<const treemap_model> treemap)
        {
            // make_row는 교차축 가운데 정렬이다. 판들이 높이를 꽉 채워 받도록 stretch로 따로 짓는다.
            luil::stack_config config {};
            config.direction = luil::stack_direction::row;
            config.cross_alignment = luil::stack_alignment::stretch;
            auto content { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"content" }, config) };
            if (state.stage == app_stage::main)
                content->add_flexible(make_treemap_area(state, std::move(treemap)));
            else
                content->add_flexible(build_scanning_area(state));
            // 보기 ▸ 오른쪽 패널(Ctrl+B)로 접으면 트리맵이 창 폭을 다 쓴다.
            if (state.settings.panel_visible == false)
                return content;

            luil::split_handle_config split {};
            split.axis = luil::split_axis::horizontal;
            split.grows = luil::split_grows::toward_start;
            split.resize = [](const float delta) { return luil::make_app_action(panel_resize_intent { delta }); };
            // 폭은 끌기가 끝날 때만 저장한다. 끄는 동안 frame마다 설정 파일을 쓰지 않는다.
            split.finish = [] { return luil::make_app_action(panel_resize_finished_intent {}); };
            split.resting_divider = true;
            auto handle { std::make_unique<luil::split_handle_element>(luil::ui_element_id { kind_layout, u8"panel-split" }, std::move(split)) };
            handle->set_access_name(u8"오른쪽 패널 폭");
            content->add(std::move(handle), split_width);
            content->add(make_right_panel(state, panel_width), panel_width);
            return content;
        }
    }

    luil::info_bar_config make_notice_config(const workspace_notice& notice)
    {
        luil::info_bar_config config {};
        config.owner = u8"notice-" + notice.key;
        config.severity = notice.severity;
        config.title = notice.title;
        config.message = notice.message;
        config.max_lines = 2;
        config.close = luil::make_message_action(dismiss_notice_intent { notice.key });
        config.close_tooltip = u8"닫기";
        return config;
    }

    std::unique_ptr<luil::ui_element> make_notice_bar(const workspace_notice& notice)
    {
        return std::make_unique<luil::info_bar_element>(make_notice_config(notice));
    }

    std::vector<workspace_notice> workspace_notices(const app_state& state)
    {
        std::vector<workspace_notice> notices {};
        if (state.delete_result.has_value())
            notices.push_back(make_result_notice(*state.delete_result));
        notices.insert(notices.end(), state.notices.begin(), state.notices.end());
        return notices;
    }

    float clamp_panel_width(const float panel_width, const float window_width) noexcept
    {
        const float room { std::max(minimum_panel_width, window_width - minimum_treemap_width - split_width) };
        return std::clamp(panel_width, minimum_panel_width, std::min(maximum_panel_width, room));
    }

    luil::size_f treemap_area_size(const app_state& state, const float width, const float height, const float scale)
    {
        const float side_width { state.settings.panel_visible ? clamp_panel_width(state.settings.panel_width, width) + split_width : 0.0f };
        float notices_height { 0.0f };
        const luil::measure_context measure { .scale = scale };
        for (const workspace_notice& notice : workspace_notices(state))
            notices_height += luil::info_bar_element::measure(make_notice_config(notice), measure, width).height;
        const float content_height { height - navigation_height - notices_height - summary_bar_height };
        return {
            std::max(0.0f, width - side_width - treemap_margin * 2.0f)
            , std::max(0.0f, content_height - treemap_margin * 2.0f)
        };
    }

    std::unique_ptr<luil::ui_element> build_workspace_view(
        const app_state& state
        , const float width
        , const float scale
        , std::shared_ptr<const treemap_model> treemap
    )
    {
        const float panel_width { clamp_panel_width(state.settings.panel_width, width) };
        auto column { make_column(u8"workspace", 0.0f) };
        column->add(make_navigation(state), navigation_height);
        // 트리맵 배치 캐시가 같은 높이를 보도록 잰 높이를 그대로 고정 길이로 담는다(`treemap_area_size`).
        const luil::measure_context measure { .scale = scale };
        for (const workspace_notice& notice : workspace_notices(state))
        {
            luil::info_bar_config config { make_notice_config(notice) };
            const float notice_height { luil::info_bar_element::measure(config, measure, width).height };
            column->add(std::make_unique<luil::info_bar_element>(std::move(config)), notice_height);
        }
        column->add_flexible(make_content(state, panel_width, std::move(treemap)));
        column->add(build_summary_bar(state), summary_bar_height);
        // 작업 영역을 연 뒤에도 폴더를 끌어 놓으면 그곳을 연다(시작 화면과 같은 판별).
        column->set_drop_target(make_folder_drop_target());
        // Backspace(위로)는 명령 표의 "위로"가 둘째 단축키로 받는다(presentation/commands.h). 여기서 따로 잡지 않는다.
        return column;
    }
}
