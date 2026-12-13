#include "presentation/views/menu_bar_row.h"

#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/views/view_parts.h"

#include "luil/app/menu_popup.h"
#include "luil/generated/codicons.h"
#include "luil/ui/command_palette.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/menu_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/ui_tree.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkTypeface.h"

#include <utility>

namespace wsc {
    namespace {
        // 도구 단추의 치수다(논리 픽셀, Menus 보드 "26×26"). 글리프는 14다.
        constexpr float tool_button_size { 26.0f };
        constexpr float tool_glyph_size { 14.0f };
        constexpr float tool_corner { 3.0f };
        constexpr float row_padding_right { 8.0f };
        constexpr float row_padding_left { 4.0f };
        constexpr float bar_slot_height { 24.0f };
        constexpr float bar_inset_y { 2.0f };
        // 하위 메뉴가 부모 popup에 겹치는 폭이다. 붙은 항목에서 하위 메뉴로 옮겨 가는 길이 끊기지 않는다.
        constexpr float submenu_overlap { 4.0f };
        constexpr float tool_spacing { 2.0f };
        constexpr float scan_age_gap { 10.0f };
        constexpr float palette_width { 460.0f };
        constexpr float palette_top_gap { 8.0f };
        constexpr std::u8string_view submenu_popup_id { u8"menu-bar-sub" };

        // 메뉴 막대 줄 오른쪽의 아이콘 도구 단추다.
        //
        // luil `button_element`를 쓰지 않는 까닭: 켜고 끄는 단추("오른쪽 패널")는 켜졌는지를 보조 기술에 알려야 한다
        // (UIA Toggle). `button_element`는 `active`를 바탕색으로만 그리고 접근 정보에 `checked`를 싣지 않는다
        // (luil/ui/button_element.h `button_config::active`). 그래서 같은 모양으로 그리고 `checked`를 싣는 단추를 둔다.
        class tool_button final : public luil::ui_element
        {
        public:
            tool_button(std::u8string owner, const char32_t glyph, std::u8string name, std::u8string tooltip, luil::ui_action action, const bool enabled, const std::optional<bool> pressed)
                : ui_element({ kind_button, std::move(owner) })
                , glyph_ { glyph }
                , name_ { std::move(name) }
                , pressed_ { pressed }
            {
                set_tooltip(std::move(tooltip));
                set_cursor(luil::ui_cursor::hand);
                set_enabled(enabled);
                if (action != nullptr)
                    set_action(luil::ui_trigger::left_click, std::move(action));
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                const luil::rect_f box { bounds() };
                const float scale { context.scale };
                if (pressed_.value_or(false))
                {
                    const SkRect rect { SkRect::MakeXYWH(box.x, box.y, box.width, box.height) };
                    context.canvas.drawRRect(SkRRect::MakeRectXY(rect, tool_corner * scale, tool_corner * scale), luil::solid_paint(context.palette.active_toggle_background));
                }
                luil::draw_hover_fill(context, box, id(), interaction, enabled(), tool_corner * scale);
                if (context.codicon_typeface == nullptr)
                    return;
                const SkFont font { sk_ref_sp(context.codicon_typeface), tool_glyph_size * scale };
                const luil::ui_color color { enabled() ? (pressed_.value_or(false) ? context.palette.accent : context.palette.secondary_foreground) : context.palette.disabled_foreground };
                luil::draw_centered_glyph(context.canvas, glyph_, box, font, luil::solid_paint(color));
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::button, .name = name_, .checked = pressed_ };
            }

        private:
            char32_t glyph_ { 0 };
            std::u8string name_ {};
            std::optional<bool> pressed_ {};
        };

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_tool(const app_state& state, const std::u8string_view id, std::u8string owner, const char32_t glyph, const bool toggle)
        {
            const command_status status { evaluate_command(state, id) };
            return std::make_unique<tool_button>(std::move(owner), glyph, command_label(state, id), command_tooltip_text(state, id)
                , luil::make_message_action(run_command_intent { std::u8string { id } })
                , status.enabled
                , toggle ? std::optional<bool> { status.checked } : std::nullopt
            );
        }

        [[nodiscard]] luil::menu_bar_config make_bar_config(const app_state& state)
        {
            luil::menu_bar_config config {};
            config.owner = u8"menu-bar";
            config.items = menu_bar_items(state);
            config.state = state.menu_bar;
            config.set_state = [](const luil::menu_bar_state& next) { return luil::make_app_action(menu_bar_state_intent { next }); };
            config.enabled = state.modal == modal_kind::none;
            config.access_name = u8"메뉴 막대";
            return config;
        }

        [[nodiscard]] luil::input_action run(const std::u8string& key)
        {
            return luil::make_app_action(run_command_intent { key });
        }
    }

    menu_bar_row build_menu_bar_row(const app_state& state, std::u8string scan_age)
    {
        namespace ids = command_ids;
        auto bar { std::make_unique<luil::menu_bar_element>(make_bar_config(state)) };
        const luil::menu_bar_element* const bar_pointer { bar.get() };

        auto row { make_row(u8"menu-bar-row", tool_spacing, luil::edge_insets { .left = row_padding_left, .top = 0.0f, .right = row_padding_right, .bottom = 0.0f }) };
        // 막대를 줄(28)보다 낮은 칸(24)에 위아래 2씩 띄워 놓는다. 항목 강조가 줄 끝까지 닿지 않고 도구 단추(26)와 비슷한 높이로 선다(시안 Menus).
        auto bar_slot { make_column(u8"menu-bar-slot", 0.0f) };
        bar_slot->add_gap(bar_inset_y);
        bar_slot->add(std::move(bar), bar_slot_height);
        bar_slot->add_flexible_gap();
        row->add_fit(std::move(bar_slot));
        row->add_flexible_gap();
        if (scan_age.empty() == false)
        {
            row->add_fit(make_label(u8"menu-bar-scan-age", std::move(scan_age), 11.0f, luil::label_color_role::dim));
            row->add_gap(scan_age_gap);
        }
        const bool scanning { state.stage == app_stage::scanning };
        // 스캔 중에는 같은 자리가 "스캔 중지"가 된다. 단추가 사라졌다 나타나지 않게 한 자리를 바꿔 쓴다.
        row->add(make_tool(state, scanning ? ids::stop_scan : ids::rescan, u8"tool-rescan", scanning ? luil::codicons::icon_debug_stop : luil::codicons::icon_refresh, false)
            , { .length = tool_button_size, .cross_length = tool_button_size }
        );
        row->add(make_tool(state, ids::manage_rules, u8"tool-rules", luil::codicons::icon_law, false), { .length = tool_button_size, .cross_length = tool_button_size });
        row->add(make_tool(state, ids::panel, u8"tool-panel", luil::codicons::icon_layout_sidebar_right, true), { .length = tool_button_size, .cross_length = tool_button_size });
        row->add(make_tool(state, ids::settings, u8"tool-settings", luil::codicons::icon_settings_gear, false), { .length = tool_button_size, .cross_length = tool_button_size });

        // 바탕을 caption 색으로 이어 caption과 한 덩어리로 보인다. 아래 구분선은 두지 않는다 — 탐색 막대의 위 경계가 대신한다(시안 MainV2).
        luil::panel_config panel {};
        panel.background = [](const luil::ui_color_palette& palette) { return palette.caption.background; };
        auto frame { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"menu-bar-panel" }, std::move(panel)) };
        frame->set_content(std::move(row));
        return { std::move(frame), bar_pointer };
    }

    std::u8string scan_age_text(const app_state& state, const std::chrono::system_clock::time_point now)
    {
        if (state.stage != app_stage::main || state.last_scan_time.has_value() == false)
            return {};
        const auto minutes { std::chrono::duration_cast<std::chrono::minutes>(now - *state.last_scan_time).count() };
        if (minutes < 1)
            return u8"방금 스캔";
        if (minutes < 60)
            return std::u8string { reinterpret_cast<const char8_t*>(std::to_string(minutes).c_str()) } + u8"분 전 스캔";
        const auto hours { minutes / 60 };
        return std::u8string { reinterpret_cast<const char8_t*>(std::to_string(hours).c_str()) } + u8"시간 전 스캔";
    }

    std::vector<luil::ui_popup> build_menu_bar_popups(const app_state& state, const luil::menu_bar_element& bar, const float scale, const luil::rect_f limit)
    {
        std::vector<luil::ui_popup> popups {};
        if (state.menu_bar.open == false || state.menu_bar.current.empty() || state.modal != modal_kind::none)
            return popups;
        std::vector<luil::menu_item_config> items { menu_items(state, state.menu_bar.current) };
        if (items.empty())
            return popups;

        luil::menu_config menu {};
        menu.items = items;
        menu.select = run;
        // 하위 메뉴의 열림 경로는 앱 상태다. 오른쪽·Enter·hover·접근 키가 열고 왼쪽·Esc가 한 단계만 닫는다.
        menu.open_submenu = [](const std::u8string& key) { return luil::make_app_action(menu_bar_submenu_intent { key }); };
        menu.close_submenu = luil::make_message_action(menu_bar_submenu_intent {});
        menu.opened_key = state.menu_bar_submenu;
        luil::menu_popup_config config {};
        config.id = std::u8string { menu_bar_popup_id };
        config.scale = scale;
        luil::ui_popup top { luil::make_menu_bar_popup(bar, std::move(menu), std::move(config), limit) };

        if (state.menu_bar_submenu.empty() == false)
        {
            // 하위 메뉴는 부모 popup 기준 자리에 선다. 붙는 항목의 위 끝까지의 높이를 앞 항목들로 센다(luil demo shell_menu와 같다).
            float submenu_y { luil::menu_padding };
            for (const luil::menu_item_config& item : items)
            {
                if (item.separator_above)
                    submenu_y += luil::menu_separator_height;
                if (item.key == state.menu_bar_submenu && item.children.empty() == false)
                {
                    luil::menu_config child {};
                    child.owner = std::u8string { submenu_popup_id };
                    child.items = item.children;
                    child.select = run;
                    // 고르면 하위 메뉴와 막대가 함께 닫힌다.
                    child.after_select = luil::make_message_action(menu_bar_state_intent {});
                    child.close_submenu = luil::make_message_action(menu_bar_submenu_intent {});
                    child.depth = 1;
                    child.parent_surface = std::u8string { menu_bar_popup_id };
                    child.anchor_key = item.key;
                    luil::menu_popup_config child_popup {};
                    child_popup.id = std::u8string { submenu_popup_id };
                    child_popup.anchor = std::u8string { menu_bar_popup_id };
                    child_popup.x = top.width - submenu_overlap;
                    child_popup.y = submenu_y - luil::menu_padding;
                    child_popup.scale = scale;
                    // Esc는 하위 메뉴만 닫는다. 그 밖의 닫힘은 막대도 쉬게 한다.
                    child_popup.dismiss = [](const luil::popup_dismiss_reason reason)
                    {
                        return reason == luil::popup_dismiss_reason::escape_key ? luil::make_app_action(menu_bar_submenu_intent {}) : luil::make_app_action(menu_bar_state_intent {});
                    };
                    popups.push_back(std::move(top));
                    popups.push_back(luil::make_menu_popup(std::move(child), std::move(child_popup)));
                    return popups;
                }
                submenu_y += luil::menu_row_height();
            }
        }
        popups.push_back(std::move(top));
        return popups;
    }

    std::optional<luil::ui_popup> build_command_palette(const app_state& state, const float window_width, const float top, const float scale)
    {
        if (state.palette_open == false || state.modal != modal_kind::none)
            return std::nullopt;

        luil::command_palette_config config {};
        config.owner = std::u8string { palette_popup_id };
        config.commands = palette_commands(state);
        config.query = luil::make_text_input_view(state.palette_query, state.palette_composition, target_palette);
        config.placeholder = u8"명령 찾기";
        config.empty_label = u8"일치하는 명령이 없습니다";
        config.run = run;
        config.close = luil::make_message_action(palette_close_intent {});

        luil::ui_popup popup {};
        popup.id = std::u8string { palette_popup_id };
        popup.width = std::min(palette_width, window_width);
        popup.height = luil::command_palette_height(config);
        popup.x = (window_width - popup.width) / 2.0f;
        popup.y = top + palette_top_gap;
        popup.tree = std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(luil::make_command_palette(std::move(config)), { 0.0f, 0.0f, popup.width * scale, popup.height * scale }, scale));
        popup.dismiss = [](const luil::popup_dismiss_reason reason)
        {
            // 치던 질의가 창을 옮기거나 잠깐 다른 창을 본 것으로 사라지지 않게 한다.
            if (reason == luil::popup_dismiss_reason::surface_moved || reason == luil::popup_dismiss_reason::activation_changed)
                return luil::input_action {};
            return luil::make_app_action(palette_close_intent {});
        };
        return popup;
    }
}
