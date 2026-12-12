#include "presentation/views/node_menu.h"

#include "presentation/intents.h"
#include "presentation/views/detail_card.h"
#include "presentation/workspace_view_model.h"

#include "luil/generated/codicons.h"

#include <utility>
#include <vector>

namespace wsc {
    namespace {
        constexpr std::u8string_view item_reveal { u8"reveal" };
        constexpr std::u8string_view item_copy { u8"copy" };
        constexpr std::u8string_view item_ai { u8"ai" };

        [[nodiscard]] std::u8string absolute_path(const app_state& state, const std::u8string& key)
        {
            if (key.empty())
                return state.workspace_path;
            std::u8string path { state.workspace_path };
            if (path.empty() == false && path.back() != u8'\\')
                path.push_back(u8'\\');
            return path + key;
        }
    }

    std::optional<luil::ui_popup> build_node_menu(const app_state& state, const float scale)
    {
        if (state.menu.has_value() == false || state.result == nullptr || state.stage != app_stage::main)
            return std::nullopt;
        const std::u8string& key { state.menu->key };
        const node_index node { key.empty() ? 0 : find_node_by_relative_path(*state.result, key) };
        if (node == no_node)
            return std::nullopt;

        const scan_node& item { state.result->nodes[node] };
        const artifact_row* const row { state.rows != nullptr ? find_row(*state.rows, key) : nullptr };
        const bool checkable { row != nullptr && row->checkable };
        const bool checked { checkable && state.checked.contains(key) };
        const bool zoomable { item.is_directory() && item.child_count > 0 && key != state.zoom };

        std::vector<luil::menu_item_config> items {};
        items.push_back({ .key = std::u8string { item_reveal }, .label = u8"탐색기에서 보기", .icon = luil::codicons::icon_link_external });
        items.push_back({ .key = std::u8string { item_copy }, .label = u8"경로 복사", .icon = luil::codicons::icon_copy });
        items.push_back({ .key = std::u8string { menu_item_zoom }, .label = u8"여기로 확대", .icon = luil::codicons::icon_zoom_in, .enabled = zoomable });
        items.push_back({
            .key = std::u8string { menu_item_check }
            , .label = checked ? std::u8string { u8"고른 것에서 빼기" } : std::u8string { u8"지울 항목으로 고르기" }
            , .icon = luil::codicons::icon_check
            , .enabled = checkable && state.modal == modal_kind::none
            , .separator_above = true
        });
        items.push_back({ .key = std::u8string { item_ai }, .label = u8"AI에게 판정 요청 (다음 판에서)", .icon = luil::codicons::icon_sparkle, .enabled = false, .separator_above = true });

        luil::menu_config menu {};
        menu.owner = u8"node-menu";
        menu.items = std::move(items);
        menu.select = [path = absolute_path(state, key)](const std::u8string& selected) -> luil::input_action
        {
            if (selected == item_reveal)
                return luil::app_ui_command { reveal_command, path };
            if (selected == item_copy)
                return luil::clipboard_copy_request { path };
            return luil::make_app_action(node_menu_select_intent { selected });
        };
        menu.after_select = luil::make_message_action(close_node_menu_intent {});

        luil::menu_popup_config popup {};
        popup.id = u8"node-menu";
        popup.x = state.menu->x / scale;
        popup.y = state.menu->y / scale;
        popup.scale = scale;
        popup.dismiss = [](luil::popup_dismiss_reason) { return luil::make_app_action(close_node_menu_intent {}); };
        return luil::make_menu_popup(std::move(menu), std::move(popup));
    }
}
