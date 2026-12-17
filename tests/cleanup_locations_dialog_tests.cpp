#include "test_support.h"
#include "classifier_test_tree.h"

#include "domain/cleanup_location.h"
#include "domain/text_catalog.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/views/cleanup_locations_dialog.h"
#include "presentation/views/welcome_view.h"

#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"
#include "luil/ui/virtual_list_element.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace wsc {
    namespace {
        template <typename intent>
        [[nodiscard]] std::optional<intent> intent_of(const std::vector<luil::input_action>& actions)
        {
            for (const luil::input_action& action : actions)
            {
                const luil::app_message* const message { std::get_if<luil::app_message>(&action) };
                if (message != nullptr)
                {
                    if (const intent* const value { message->get<intent>() }; value != nullptr)
                        return *value;
                }
            }
            return std::nullopt;
        }

        [[nodiscard]] std::vector<luil::input_action> click(const std::shared_ptr<const luil::ui_tree>& tree, const luil::ui_element_id& id)
        {
            const luil::ui_element* const target { tree->find(id) };
            WSC_CHECK(target != nullptr);
            if (target == nullptr)
                return {};
            const luil::rect_f box { target->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(tree);
            const std::chrono::steady_clock::time_point start {};
            std::vector<luil::input_action> sent { controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }) };
            for (luil::input_action& action : controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }))
                sent.push_back(std::move(action));
            return sent;
        }

        [[nodiscard]] std::shared_ptr<const luil::ui_tree> dialog_tree(const app_state& state, const float scale)
        {
            return std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(build_cleanup_locations_dialog(state, 960.0f, 600.0f), { 0.0f, 0.0f, 960.0f * scale, 600.0f * scale }, scale));
        }
    }

    WSC_TEST("quick cleanup: welcome, File menu and command palette use the same command")
    {
        app_state state {};
        const auto items { menu_items(state, menu_file) };
        const auto item { std::ranges::find(items, command_ids::cleanup_locations, &luil::menu_item_config::key) };
        WSC_CHECK(item != items.end() && item->enabled && item->label == tr(u8"locations.command"));
        const auto palette { palette_commands(state) };
        WSC_CHECK(std::ranges::find(palette, command_ids::cleanup_locations, &luil::app_command::id) != palette.end());
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            const auto root { std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(build_welcome_view(state, 960.0f, 528.0f, {}), { 0.0f, 0.0f, 960.0f * scale, 528.0f * scale }, scale)) };
            const luil::ui_element_id button { kind_button, u8"welcome-cleanup-locations" };
            const auto command { intent_of<run_command_intent>(click(root, button)) };
            WSC_CHECK(command.has_value() && command->id == command_ids::cleanup_locations && command->origin == button);
            WSC_CHECK(root->find({ kind_mark, u8"welcome-drop-zone" }) != nullptr);
            WSC_CHECK(root->find({ kind_button, u8"welcome-open" }) != nullptr);
            WSC_CHECK(root->find({ kind_button, u8"welcome-open-folder" }) != nullptr);
        }
        state.modal = modal_kind::cleanup_locations;
        WSC_CHECK(evaluate_command(state, command_ids::cleanup_locations).enabled == false);
    }

    WSC_TEST("quick cleanup: a click or Enter starts one scan, while arrows and End only move and scroll")
    {
        app_state state {};
        state.modal = modal_kind::cleanup_locations;
        state.cleanup_locations.push_back({ cleanup_location_kind::user_temp, LR"(C:\test\Temp)" });
        for (int i { 0 }; i < 12; ++i)
        {
            const std::wstring profile { L"Profile " + std::to_wstring(i) };
            state.cleanup_locations.push_back({ cleanup_location_kind::chrome, LR"(C:\test\Chrome\)" + profile + LR"(\Cache\Cache_Data)", to_utf8(profile) });
        }
        const cleanup_location& chrome { state.cleanup_locations[1] };
        const std::u8string path { to_utf8(chrome.path) };
        const luil::ui_element_id list { luil::ui_element_kind::virtual_list, std::u8string { cleanup_locations_list_owner } };
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            state.cleanup_locations_cursor.clear();
            const auto tree { dialog_tree(state, scale) };
            const luil::ui_element* const row { tree->find(luil::virtual_list_row_id(cleanup_locations_list_owner, path)) };
            WSC_CHECK(row != nullptr && row->accessibility().name.find(chrome.profile) != std::u8string::npos);
            WSC_CHECK(row != nullptr && row->accessibility().name.find(path) != std::u8string::npos);
            for (const auto& id : { luil::ui_element_id { kind_label, u8"location-name:" + path }, luil::ui_element_id { kind_label, u8"location-path:" + path }, luil::ui_element_id { kind_mark, u8"location-search:" + path } })
            {
                const auto open { intent_of<open_cleanup_location_intent>(click(tree, id)) };
                WSC_CHECK(open.has_value() && open->location == chrome);
            }
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(tree);
            static_cast<void>(controller.process(luil::access_focus_event { list, {}, {} }));
            const auto key = [&controller](const luil::key_code code)
            {
                luil::key_pressed_event event {};
                event.key = code;
                return controller.process(event);
            };
            const auto down { key(luil::key_code::arrow_down) };
            const auto moved { intent_of<cleanup_locations_move_intent>(down) };
            WSC_CHECK(moved.has_value() && moved->path == path);
            WSC_CHECK(intent_of<open_cleanup_location_intent>(down).has_value() == false);
            state.cleanup_locations_cursor = path;
            controller.set_tree(dialog_tree(state, scale));
            const auto enter { intent_of<open_cleanup_location_intent>(key(luil::key_code::enter)) };
            WSC_CHECK(enter.has_value() && enter->location == chrome);
            const auto last { key(luil::key_code::end) };
            const auto moved_to_end { intent_of<cleanup_locations_move_intent>(last) };
            WSC_CHECK(moved_to_end.has_value() && moved_to_end->path == to_utf8(state.cleanup_locations.back().path));
            WSC_CHECK(intent_of<cleanup_locations_scroll_intent>(last).has_value());
            WSC_CHECK(intent_of<open_cleanup_location_intent>(last).has_value() == false);
            WSC_CHECK(intent_of<close_cleanup_locations_intent>(key(luil::key_code::escape)).has_value());
        }
    }

    WSC_TEST("quick cleanup: an empty list explains why scanning is unavailable and can be closed")
    {
        app_state state {};
        state.modal = modal_kind::cleanup_locations;
        const auto tree { dialog_tree(state, 1.0f) };
        const auto* const text { tree->find({ kind_label, u8"cleanup-locations-description" }) };
        WSC_CHECK(text != nullptr && text->accessibility().name == tr(u8"locations.empty"));
        WSC_CHECK(intent_of<close_cleanup_locations_intent>(click(tree, { kind_button, u8"cleanup-locations-close" })).has_value());
    }

    WSC_TEST("quick cleanup: folders can still be excluded but custom cleanup targets cannot be added")
    {
        app_state state {};
        state.stage = app_stage::main;
        state.workspace_path = u8"C:\\test\\Temp";
        classifier_test::tree_builder tree { to_wide(state.workspace_path) };
        tree.directory(0, u8"keep");
        state.selected = u8"keep";
        state.result = std::make_shared<scan_result>(tree.build());
        state.classes = std::make_shared<classification>();
        state.rows = std::make_shared<std::vector<artifact_row>>();
        const quick_rule_availability regular { assess_quick_rules(state) };
        WSC_CHECK(regular.mark_artifact && regular.mark_same_name && regular.mark_exclusion);
        state.active_cleanup = cleanup_location { cleanup_location_kind::user_temp, to_wide(state.workspace_path) };
        const quick_rule_availability quick { assess_quick_rules(state) };
        WSC_CHECK(quick.mark_artifact == false && quick.mark_same_name == false && quick.mark_exclusion);
        WSC_CHECK(quick.mark_artifact_reason == tr(u8"locations.restricted") && quick.mark_same_name_reason == quick.mark_artifact_reason);
    }
}
