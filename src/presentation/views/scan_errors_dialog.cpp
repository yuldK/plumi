#include "presentation/views/scan_errors_dialog.h"

#include "domain/size_format.h"
#include "domain/text_catalog.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/commands.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/modal_host_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/virtual_list_element.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

namespace wsc {
    namespace {
        // 대화상자의 치수다(논리 픽셀, design.md "대화상자 공통"). 목록만 담는 작은 대화상자다.
        constexpr float dialog_width { 600.0f };
        constexpr float screen_margin { 16.0f };
        constexpr float intro_height { 40.0f };
        constexpr float padding_x { 16.0f };
        constexpr float footer_height { 44.0f };
        constexpr float row_padding_x { 12.0f };
        constexpr float row_button_size { 26.0f };
        // 목록은 이 줄 수만큼 보이고 넘치면 흐른다.
        constexpr std::size_t visible_rows { 8 };

        // Win32 오류 번호다. windows.h를 들이지 않으려고 숫자로 둔다.
        constexpr std::uint32_t error_file_not_found { 2 };
        constexpr std::uint32_t error_path_not_found { 3 };
        constexpr std::uint32_t error_access_denied { 5 };
        constexpr std::uint32_t error_not_ready { 21 };
        constexpr std::uint32_t error_sharing_violation { 32 };
        constexpr std::uint32_t error_lock_violation { 33 };
        constexpr std::uint32_t error_bad_netpath { 53 };
        constexpr std::uint32_t error_unexpected_network { 59 };
        constexpr std::uint32_t error_netname_deleted { 64 };
        constexpr std::uint32_t error_invalid_name { 123 };
        constexpr std::uint32_t error_filename_too_long { 206 };
        constexpr std::uint32_t error_directory { 267 };
        constexpr std::uint32_t error_cant_access_file { 1920 };
        constexpr std::uint32_t error_cant_resolve_filename { 1921 };

        [[nodiscard]] theme_color secondary_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; };
        }

        [[nodiscard]] theme_color primary_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.primary_foreground; };
        }

        [[nodiscard]] theme_color warning_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; };
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> bordered(std::u8string owner, std::unique_ptr<luil::ui_element> content, const luil::panel_border_sides sides)
        {
            luil::panel_config config {};
            config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            config.border_sides = sides;
            config.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, std::move(owner) }, std::move(config)) };
            panel->set_content(std::move(content));
            return panel;
        }

        [[nodiscard]] std::u8string code_suffix(const std::uint32_t code)
        {
            return code == 0 ? std::u8string {} : tr(u8"scan_errors.code", { { u8"code", format_count(code) } });
        }

        // 목록 한 줄이다: 경고 글리프 · 경로(고정폭, 가운데 줄임) / 까닭(11px 흐리게) · 경로 복사 단추.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_error_row(const scan_error_row& row)
        {
            auto line { make_row(u8"scan-errors-row:" + row.path, 8.0f, luil::edge_insets::symmetric(row_padding_x, 0.0f)) };
            line->add(std::make_unique<glyph_mark>(u8"scan-errors-glyph:" + row.path, luil::codicons::icon_warning, 14.0f, warning_color()), { .length = 16.0f, .cross_length = 16.0f });
            auto text { make_column(u8"scan-errors-text:" + row.path, 0.0f) };
            text->add_flexible_gap();
            text->add(std::make_unique<mono_text>(u8"scan-errors-path:" + row.path, row.path, 11.0f, primary_color(), luil::text_elide::middle), 17.0f);
            // 까닭 줄은 make_label이 제 글을 툴팁으로 단다. 툴팁이 누름을 넘기지 않으면 luil이 줄을 hit로 보아(ui_element::interactive)
            // 글 열 폭 전체에서 누름이 행에 닿지 않고 행을 고르지 못했다.
            auto reason { make_label(u8"scan-errors-reason:" + row.path, row.reason, 11.0f, luil::label_color_role::dim) };
            reason->set_tooltip_passthrough(true);
            text->add(std::move(reason), 16.0f);
            text->add_flexible_gap();
            line->add_flexible(std::move(text));
            line->add(make_icon_button(u8"scan-errors-copy:" + row.path, luil::codicons::icon_copy, tr(u8"menu.copy_path"), tr(u8"menu.copy_path")
                    , luil::make_message_action(scan_errors_copy_intent { row.path, false })
                ), { .length = row_button_size, .cross_length = row_button_size }
            );
            return line;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_footer(const std::size_t count, std::unique_ptr<luil::ui_element> rescan)
        {
            auto row { make_row(u8"scan-errors-footer", 8.0f, luil::edge_insets::symmetric(padding_x, 0.0f)) };
            auto copy_all { make_text_button(u8"scan-errors-copy-all", tr(u8"scan_errors.copy_all"), luil::text_button_visual::normal, luil::codicons::icon_copy
                , luil::make_message_action(scan_errors_copy_intent { {}, true }), count > 0
            )
            };
            copy_all->set_tooltip(count == 1
                ? tr(u8"scan_errors.copy_hint_one", { { u8"count", format_count(count) } })
                : tr(u8"scan_errors.copy_hint", { { u8"count", format_count(count) } })
            );
            row->add_fit(std::move(copy_all));
            row->add_flexible_gap();
            if (rescan != nullptr)
                row->add_fit(std::move(rescan));
            // 보통 단추다 — 확정할 것이 없다. 초점이 서 있으면 Enter도 닫는다.
            auto close { make_text_button(u8"scan-errors-close", tr(u8"help.close"), luil::text_button_visual::normal, 0, luil::make_message_action(close_scan_errors_intent {})) };
            close->set_tooltip(tr(u8"help.close_hint"));
            row->add_fit(std::move(close));
            return bordered(u8"scan-errors-footer-panel", std::move(row), { .top = true, .right = false, .bottom = false, .left = false });
        }
    }

    std::unique_ptr<luil::ui_element> make_elevated_rescan_button(const app_state& state, std::u8string owner)
    {
        const command_status status { evaluate_command(state, command_ids::restart_elevated) };
        auto button {
            make_text_button(owner, tr(u8"scan_errors.rescan_elevated"), luil::text_button_visual::normal, luil::codicons::icon_shield
                , luil::make_message_action(run_command_intent { .id = std::u8string { command_ids::restart_elevated }, .origin = { kind_button, owner } })
                , status.enabled
            )
        };
        button->set_tooltip(status.enabled ? tr(u8"scan_errors.rescan_elevated_hint") : status.reason);
        return button;
    }

    std::u8string scan_failure_reason(const scan_failure_kind kind, const std::uint32_t code)
    {
        switch (kind)
        {
        case scan_failure_kind::too_many_items:
            return tr(u8"scan_errors.limit");
        case scan_failure_kind::unexpected:
            return tr(u8"scan_errors.read_error");
        case scan_failure_kind::enumeration_cut:
            if (code == error_access_denied)
                return tr(u8"scan_errors.access_incomplete");
            return tr(u8"scan_errors.incomplete") + code_suffix(code);
        case scan_failure_kind::root_missing:
            if (code == error_directory)
                return tr(u8"scan_errors.not_directory");
            if (code == error_file_not_found || code == error_path_not_found)
                return tr(u8"welcome.missing");
            break;
        case scan_failure_kind::open_failed:
            break;
        }
        switch (code)
        {
        case error_access_denied:
            return tr(u8"scan_errors.denied");
        case error_file_not_found:
        case error_path_not_found:
            return tr(u8"scan_errors.disappeared");
        case error_sharing_violation:
        case error_lock_violation:
            return tr(u8"scan_errors.busy");
        case error_not_ready:
            return tr(u8"scan_errors.not_ready");
        case error_bad_netpath:
        case error_unexpected_network:
        case error_netname_deleted:
            return tr(u8"scan_errors.network");
        case error_invalid_name:
        case error_filename_too_long:
            return tr(u8"scan_errors.invalid_path");
        case error_cant_access_file:
        case error_cant_resolve_filename:
            return tr(u8"scan_errors.link");
        default:
            return tr(u8"scan_errors.open_failed") + code_suffix(code);
        }
    }

    std::vector<scan_error_row> make_scan_error_rows(const scan_result& result)
    {
        std::vector<scan_error_row> rows {};
        rows.reserve(result.failures.size());
        for (const scan_failure& failure : result.failures)
        {
            if (failure.node >= result.nodes.size())
                continue;
            rows.push_back({ .path = to_utf8(node_absolute_path(result, failure.node)), .reason = scan_failure_reason(failure.kind, failure.code) });
        }
        std::ranges::sort(rows, [](const scan_error_row& left, const scan_error_row& right) { return left.path < right.path; });
        return rows;
    }

    std::unique_ptr<luil::ui_element> build_scan_errors_dialog(const app_state& state, const float width, const float height)
    {
        const scan_errors_view empty {};
        const scan_errors_view& view { state.scan_errors.has_value() ? *state.scan_errors : empty };
        const std::size_t count { view.rows.size() };

        luil::modal_host_config config {};
        config.owner = std::u8string { scan_errors_dialog_owner };
        config.name = tr(u8"scan_errors.title");
        // 읽는 화면이라 잃을 것이 없다. 바깥 누름·Esc·닫기 단추가 모두 같은 닫기다.
        config.outside = luil::make_message_action(close_scan_errors_intent {});
        config.dismiss = luil::make_message_action(close_scan_errors_intent {});
        config.focus_entry = { luil::ui_element_kind::virtual_list, std::u8string { scan_errors_list_owner } };
        // 닫으면 초점이 주의 막대의 [목록 보기]로 돌아간다(그 막대가 아직 있으면).
        config.focus_return = dialog_focus_return(state, { luil::ui_element_kind::info_bar_action, u8"notice-access-denied" });
        luil::panel_config surface {};
        surface.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
        surface.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        surface.corner_radius = 8.0f;
        surface.shadow = 0.4f;
        config.surface = std::move(surface);

        luil::dialog_caption_config caption {};
        caption.owner = u8"scan-errors-caption";
        caption.title = tr(u8"scan_errors.title_count", { { u8"count", format_count(count) } });
        caption.title_font_size = 13.0f;
        caption.close = luil::make_message_action(close_scan_errors_intent {});
        // 머리 닫기 단추는 툴팁이 곧 접근 이름이다(luil dialog_caption). 이름은 동작만 말하고, Esc는 꼬리 "닫기"의 툴팁이 알린다.
        caption.close_tooltip = tr(u8"help.close");
        const float caption_height { luil::dialog_caption_element::height_for(caption) };

        // 높이는 줄 수를 따르되(많아야 8줄) 창 안에 든다.
        const float list_rows { static_cast<float>(std::clamp<std::size_t>(count, 1, visible_rows)) };
        const float wanted { caption_height + intro_height + list_rows * scan_error_row_height + 8.0f + footer_height };
        config.content_width = std::min(dialog_width, std::max(0.0f, width - screen_margin * 2.0f));
        config.content_height = std::min(wanted, std::max(0.0f, height - screen_margin * 2.0f));
        config.edge_margin = screen_margin;
        const float list_height { std::max(scan_error_row_height, config.content_height - caption_height - intro_height - 8.0f - footer_height) };

        auto outer { make_column(u8"scan-errors-outer", 0.0f) };
        outer->add(std::make_unique<luil::dialog_caption_element>(std::move(caption)), caption_height);

        std::unique_ptr<luil::ui_element> rescan {};
        if (state.is_elevated == false && std::ranges::any_of(state.notices, &workspace_notice::access_denied))
            rescan = make_elevated_rescan_button(state, u8"scan-errors-rescan-elevated");
        const auto& explanation { rescan != nullptr
            ? tr(u8"scan_errors.elevated_hint")
            : tr(u8"scan_errors.hint")
        };
        auto intro { make_row(u8"scan-errors-intro", 6.0f, luil::edge_insets::symmetric(padding_x, 0.0f)) };
        intro->add(std::make_unique<glyph_mark>(u8"scan-errors-intro-glyph", luil::codicons::icon_info, 14.0f, secondary_color()), { .length = 14.0f, .cross_length = 16.0f });
        intro->add_flexible(make_label(u8"scan-errors-intro-text", explanation, 11.0f, luil::label_color_role::dim));
        outer->add(std::move(intro), intro_height);

        auto rows { std::make_shared<const std::vector<scan_error_row>>(view.rows) };
        luil::virtual_list_config list {};
        list.owner = std::u8string { scan_errors_list_owner };
        for (const scan_error_row& row : view.rows)
            list.items.push_back({ .key = row.path, .label = row.path + u8", " + row.reason, .height = scan_error_row_height });
        list.row_height = scan_error_row_height;
        list.cursor = view.cursor;
        list.selected = view.cursor;
        list.scroll_offset = view.scroll;
        list.overscan = 2;
        list.build_row = [rows](const luil::virtual_list_item&, const std::size_t index, bool) -> std::unique_ptr<luil::ui_element>
        {
            if (index >= rows->size())
                return nullptr;
            return make_error_row((*rows)[index]);
        };
        list.select = [](const std::u8string& key) { return luil::make_app_action(scan_errors_pick_intent { key }); };
        list.move = [](const std::u8string& key) { return luil::make_app_action(scan_errors_pick_intent { key }); };
        // Enter는 그 줄의 경로를 복사한다.
        list.activate = [](const std::u8string& key) { return luil::make_app_action(scan_errors_copy_intent { key, false }); };
        list.scroll = [](const float delta) { return luil::make_app_action(scan_errors_scroll_intent { delta, false }); };
        list.scroll_to = [](const float offset) { return luil::make_app_action(scan_errors_scroll_intent { offset, true }); };
        auto element { std::make_unique<luil::virtual_list_element>(std::move(list)) };
        element->set_access_name(tr(u8"scan_errors.title"));
        auto list_column { make_column(u8"scan-errors-list-column", 0.0f, luil::edge_insets { .left = 4.0f, .top = 0.0f, .right = 4.0f, .bottom = 8.0f }) };
        list_column->add(std::move(element), list_height);
        outer->add(std::move(list_column), list_height + 8.0f);
        outer->add(make_footer(count, std::move(rescan)), footer_height);

        // 대화상자 안의 키다. Ctrl+C는 커서 줄의 경로를 복사한다. 그 밖에 창 명령 표와 맞는 키는 삼킨다.
        // Esc는 흘려 modal_host가 닫기(dismiss)로 받는다.
        const std::u8string cursor { view.cursor };
        outer->set_key_handler([cursor](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
        {
            if (event.key == luil::key_code::escape)
                return std::nullopt;
            if (event.key == luil::key_code::key_c && event.control && event.alt == false && event.shift == false && cursor.empty() == false)
                return std::vector<luil::input_action> { luil::make_app_action(scan_errors_copy_intent { cursor, false }) };
            if (luil::match_command(command_table(), event, luil::command_scope::window).has_value())
                return std::vector<luil::input_action> {};
            return std::nullopt;
        });

        auto host { std::make_unique<luil::modal_host_element>(std::move(config)) };
        host->set_content(std::move(outer));
        return host;
    }
}
