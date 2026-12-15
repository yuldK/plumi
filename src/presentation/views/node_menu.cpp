#include "presentation/views/node_menu.h"

#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"

#include "luil/ui/virtual_list_element.h"

#include <algorithm>
#include <utility>

namespace wsc {
    namespace {
        // 메뉴가 설 자리다(창의 물리 픽셀). 표 행에 붙은 메뉴는 이 frame에 배치된 그 행이 목록 창에 보이는 부분의 가운데다.
        //  - 키를 누른 frame에서 잰 자리(state.menu의 x·y)는 메뉴를 열며 그 행을 고른 뒤 상세 카드가 바뀌어 표가 움직이면 그 행
        //    밖이다. 그래서 popup을 지을 때마다 다시 잰다.
        //  - 그 행이 tree에 없으면 잰 자리로 연다.
        //  - 그 행이 목록 창 밖이면(driver가 흘림을 다시 재므로 드물다) 목록 창 안에서 그 행에 가장 가까운 끝에 선다. 잰 자리는
        //    고른 뒤 다른 행 위일 수 있다.
        [[nodiscard]] std::pair<float, float> node_menu_point(const node_menu_state& menu, const luil::ui_tree& tree)
        {
            if (menu.anchor_row.empty())
                return { menu.x, menu.y };
            const luil::ui_element* const list { tree.find({ luil::ui_element_kind::virtual_list, u8"artifacts" }) };
            const luil::ui_element* const row { tree.find(luil::virtual_list_row_id(u8"artifacts", menu.anchor_row)) };
            if (list == nullptr || row == nullptr)
                return { menu.x, menu.y };
            const luil::rect_f view { list->bounds() };
            const luil::rect_f box { row->bounds() };
            const float left { std::max(box.x, view.x) };
            const float top { std::max(box.y, view.y) };
            const float right { std::min(box.x + box.width, view.x + view.width) };
            const float bottom { std::min(box.y + box.height, view.y + view.height) };
            if (right <= left || bottom <= top)
            {
                const float x { std::clamp(box.x + box.width / 2.0f, view.x, view.x + view.width) };
                const float y { std::clamp(box.y + box.height / 2.0f, view.y, view.y + view.height) };
                return { x, y };
            }
            return { (left + right) / 2.0f, (top + bottom) / 2.0f };
        }
    }

    std::optional<luil::ui_popup> build_node_menu(const app_state& state, const luil::ui_tree& tree, const float scale)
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

        const auto [x, y] { node_menu_point(*state.menu, tree) };
        luil::menu_popup_config popup {};
        popup.id = u8"node-menu";
        popup.x = x / scale;
        popup.y = y / scale;
        popup.scale = scale;
        popup.dismiss = [](luil::popup_dismiss_reason) { return luil::make_app_action(close_node_menu_intent {}); };
        return luil::make_menu_popup(std::move(menu), std::move(popup));
    }
}
