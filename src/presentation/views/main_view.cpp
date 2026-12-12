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
#include "luil/ui/info_bar_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/split_handle_element.h"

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
        // 경로 막대에서 루트를 가리키는 키다. 빈 키는 자리표가 될 수 없어 따로 둔다.
        constexpr std::u8string_view root_segment_key { u8"/" };

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_divider(std::u8string owner)
        {
            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.divider; };
            return std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, std::move(owner) }, std::move(config));
        }

        [[nodiscard]] std::vector<luil::breadcrumb_segment> breadcrumb_segments(const app_state& state)
        {
            std::vector<luil::breadcrumb_segment> segments {};
            segments.push_back({ .key = std::u8string { root_segment_key }, .label = state.workspace_name, .has_children = false });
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
                row->add_fit(std::make_unique<legend_item>(u8"legend-" + std::u8string { display_class_name(kind) }, kind, std::move(text)));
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

            luil::breadcrumb_config crumbs {};
            crumbs.owner = u8"path-bar";
            crumbs.segments = breadcrumb_segments(state);
            crumbs.name = u8"작업 영역 경로";
            crumbs.navigate = [](const std::u8string& key)
            {
                return luil::make_app_action(navigate_intent { key == root_segment_key ? std::u8string {} : key });
            };
            row->add_fit(std::make_unique<luil::breadcrumb_element>(std::move(crumbs)));

            std::u8string hint { main ? std::u8string { u8"하위 폴더를 두 번 눌러 들어갑니다" } : state.workspace_path };
            row->add(make_label(u8"navigation-hint", std::move(hint), 12.0f, luil::label_color_role::dim), { .weight = 1.0f, .minimum = 0.0f });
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
                detail_card_view card { build_detail_card(state) };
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

            luil::split_handle_config split {};
            split.axis = luil::split_axis::horizontal;
            split.grows = luil::split_grows::toward_start;
            split.resize = [](const float delta) { return luil::make_app_action(panel_resize_intent { delta }); };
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
        const float panel_width { clamp_panel_width(state.panel_width, width) };
        float notices_height { 0.0f };
        const luil::measure_context measure { .scale = scale };
        for (const workspace_notice& notice : workspace_notices(state))
            notices_height += luil::info_bar_element::measure(make_notice_config(notice), measure, width).height;
        const float content_height { height - navigation_height - notices_height - summary_bar_height };
        return {
            std::max(0.0f, width - panel_width - split_width - treemap_margin * 2.0f)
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
        const float panel_width { clamp_panel_width(state.panel_width, width) };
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
        // Backspace = 상위 폴더로(spec 3.1). 초점이 트리맵 칸이든 표든 작업 영역 안이면 받는다.
        const bool can_navigate { state.stage == app_stage::main && state.modal == modal_kind::none && state.zoom.empty() == false };
        column->set_key_handler([can_navigate](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
            {
                if (event.key != luil::key_code::backspace || event.control || event.alt || event.shift || can_navigate == false)
                    return std::nullopt;
                return std::vector<luil::input_action> { luil::make_app_action(navigate_up_intent {}) };
            }
        );
        return column;
    }
}
