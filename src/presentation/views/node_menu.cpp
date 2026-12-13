#include "presentation/views/node_menu.h"

#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"

#include <utility>

namespace wsc {
    std::optional<luil::ui_popup> build_node_menu(const app_state& state, const float scale)
    {
        if (state.menu.has_value() == false || state.result == nullptr || state.stage != app_stage::main)
            return std::nullopt;
        const std::u8string& key { state.menu->key };
        const node_index node { key.empty() ? 0 : find_node_by_relative_path(*state.result, key) };
        if (node == no_node)
            return std::nullopt;

        // 메뉴를 열 때 그 항목을 골라 두었다(driver). 항목·켜짐·꺼진 이유는 메뉴 막대와 같은 명령 표의 것이다.
        luil::menu_config menu {};
        menu.owner = u8"node-menu";
        menu.items = node_menu_items(state);
        // 고른 명령이 대화상자를 열면 닫을 때 메뉴를 연 영역(표 목록·크기 지도)으로 돌아간다.
        const bool from_table { state.menu->from_table };
        menu.select = [from_table](const std::u8string& selected)
        {
            run_command_intent command { .id = selected };
            if (from_table)
                command.origin = { luil::ui_element_kind::virtual_list, u8"artifacts" };
            else
                command.origin = { kind_treemap, u8"treemap" };
            command.origin_pane = from_table ? u8"pane-table" : u8"pane-treemap";
            return luil::make_app_action(std::move(command));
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
