#include "presentation/views/help_dialog.h"

#include "domain/size_format.h"
#include "domain/text_catalog.h"
#include "presentation/category_colors.h"
#include "presentation/commands.h"
#include "presentation/help_content.h"
#include "presentation/intents.h"
#include "presentation/ui/app_icon.h"
#include "presentation/views/settings_dialog.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/commands.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/modal_host_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/scroll_area_element.h"
#include "luil/ui/tab_bar_element.h"
#include "luil/ui/table_element.h"
#include "luil/ui/text_block.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 대화상자의 치수다(논리 픽셀, design.md "도움말"·"대화상자 공통", 시안 help.py).
        constexpr float dialog_width { 1080.0f };
        constexpr float dialog_height { 652.0f };
        constexpr float screen_margin { 16.0f };
        constexpr float tabs_height { 40.0f };
        constexpr float tab_width { 120.0f };
        constexpr float tabs_padding_left { 8.0f };
        constexpr float footer_height { 44.0f };
        constexpr float footer_padding_x { 16.0f };
        // 단축키 탭이다.
        constexpr float toolbar_height { 40.0f };
        constexpr float toolbar_padding_x { 20.0f };
        constexpr float toolbar_gap { 10.0f };
        constexpr float search_width { 300.0f };
        constexpr float search_height { 26.0f };
        constexpr float list_padding_top { 2.0f };
        constexpr float list_padding_x { 20.0f };
        constexpr float list_padding_bottom { 8.0f };
        constexpr float column_gap { 28.0f };
        constexpr float qualifier_gap { 6.0f };
        constexpr float keys_gap { 12.0f };
        // 판정 방식 탭이다.
        constexpr float judgment_padding_top { 14.0f };
        constexpr float judgment_padding_x { 20.0f };
        constexpr float judgment_padding_bottom { 12.0f };
        constexpr float judgment_left_width { 580.0f };
        constexpr float judgment_column_gap { 32.0f };
        // 본문 폭이 이보다 좁으면 두 열을 한 열로 흘린다.
        constexpr float judgment_two_column_width { 900.0f };
        constexpr float judgment_english_two_column_width { 972.0f };
        constexpr float section_head_height { 20.0f };
        constexpr float section_gap { 18.0f };
        constexpr float table_head_height { 24.0f };
        constexpr float table_row_height { 28.0f };
        constexpr float table_gap { 10.0f };
        constexpr float swatch_column { 28.0f };
        constexpr float check_column { 72.0f };
        constexpr float note_gap { 6.0f };
        constexpr float chain_height { 24.0f };
        constexpr float link_height { 20.0f };
        constexpr float safety_glyph { 16.0f };
        constexpr float safety_glyph_gap { 10.0f };
        constexpr float safety_gap { 10.0f };
        constexpr float safety_title_height { 18.0f };
        // 정보 탭이다.
        constexpr float about_width { 680.0f };
        constexpr float about_padding_top { 30.0f };
        constexpr float logo_size { 64.0f };
        constexpr float app_title_height { 48.0f };
        constexpr float hero_height { app_title_height + 2.0f * 20.0f };
        constexpr float logo_gap { 16.0f };
        constexpr float principle_gap { 22.0f };
        constexpr float principle_padding_x { 14.0f };
        constexpr float principle_padding_y { 10.0f };
        constexpr float principle_height { 40.0f };
        constexpr float file_rows_gap { 14.0f };
        constexpr float file_row_height { 52.0f };
        constexpr float button_gap { 8.0f };
        constexpr float line_height { 16.0f };
        // 판은 빌드가 project()의 VERSION을 WSC_VERSION으로 넘긴다(설정 ▸ 정보와 같은 글).
        constexpr std::string_view version_text { WSC_VERSION };

        // 꼬리 안내다(탭마다 한 줄). 첫 줄의 명령 찾기 키는 명령 표에서 짓는다 — 표의 키를 바꾸면 꼬리도 따라 바뀐다.
        [[nodiscard]] std::u8string footer_note(const help_tab tab)
        {
            switch (tab)
            {
            case help_tab::shortcuts:
                return tr(u8"help.shortcut_footer", { { u8"shortcut", command_shortcut_text(command_ids::palette) } });
            case help_tab::judgment:
                return tr(u8"help.classification_footer");
            case help_tab::about:
                return tr(u8"help.about_footer");
            }
            return {};
        }

        [[nodiscard]] theme_color secondary_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; };
        }

        [[nodiscard]] theme_color primary_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.primary_foreground; };
        }

        [[nodiscard]] help_tab next_tab(const help_tab tab, const bool back)
        {
            const int index { static_cast<int>(tab) };
            return static_cast<help_tab>((index + (back ? 2 : 1)) % 3);
        }

        // 자식 하나를 감싸 보조 기술에 역할과 이름을 주는 틀이다(view_parts의 access_frame). 줄(list_item)·묶음(group)·표(list)처럼
        // stack이 이름을 갖지 못하는 자리에 쓴다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> framed(std::u8string owner, const luil::access_role role, std::u8string name, std::unique_ptr<luil::ui_element> content)
        {
            return make_region(std::move(owner), role, std::move(name), std::move(content));
        }

        // 위로 맞춘 줄이다(높이가 다른 자식을 위에서부터 세운다).
        [[nodiscard]] std::unique_ptr<luil::stack_element> make_top_row(std::u8string owner, const float spacing, const luil::edge_insets padding = {})
        {
            luil::stack_config config {};
            config.direction = luil::stack_direction::row;
            config.spacing = spacing;
            config.padding = padding;
            config.cross_alignment = luil::stack_alignment::start;
            return std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, std::move(owner) }, config);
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

        // 줄바꿈 글과 그 높이다. 흘리는 창의 내용 높이를 담기 전에 세어야 해 높이를 함께 돌려준다.
        struct wrapped_text
        {
            std::unique_ptr<luil::ui_element> element {};
            float height { 0.0f };
        };

        [[nodiscard]] wrapped_text make_wrapped(std::u8string owner, std::u8string text, const float size, const float width, const luil::label_color_role role = luil::label_color_role::dim, const luil::font_weight weight = luil::font_weight::regular)
        {
            luil::label_config config {};
            config.text = std::move(text);
            config.font_size = size;
            config.color = role;
            config.weight = weight;
            config.wrap = true;
            const luil::measure_context measure {};
            const float height { std::ceil(luil::label_element::measure_wrap(config, measure, std::max(1.0f, width)).height) + 2.0f };
            auto label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, std::move(owner) }, std::move(config)) };
            label->set_hit_opaque(false);
            return { std::move(label), height };
        }

        // 글자 링크다(한 줄에 따로 선다 — 문장 안 링크는 luil 마크다운 링크가 owner를 받지 못해 쓰지 않는다. 툴팁은 luil 7695e7d에
        // `markdown_config::link_tooltip`이 생겼다. 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다).
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_link(std::u8string owner, std::u8string text, std::u8string tooltip, luil::ui_action action, const bool enabled = true)
        {
            auto link { make_text_button(std::move(owner), std::move(text), luil::text_button_visual::link, 0, std::move(action), enabled) };
            link->set_tooltip(std::move(tooltip));
            return link;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> link_row(std::u8string owner, std::unique_ptr<luil::ui_element> link)
        {
            auto row { make_row(std::move(owner), 0.0f) };
            row->add_fit(std::move(link));
            row->add_flexible_gap();
            return row;
        }

        // 높이를 함께 세며 쌓는다.
        class column_builder
        {
        public:
            explicit column_builder(std::u8string owner)
                : column_ { make_column(std::move(owner), 0.0f) }
            {
            }

            void add(std::unique_ptr<luil::ui_element> element, const float length)
            {
                column_->add(std::move(element), length);
                height_ += length;
            }

            void gap(const float length)
            {
                column_->add_gap(length);
                height_ += length;
            }

            [[nodiscard]] float height() const noexcept
            {
                return height_;
            }

            [[nodiscard]] std::unique_ptr<luil::stack_element> take()
            {
                return std::move(column_);
            }

        private:
            std::unique_ptr<luil::stack_element> column_ {};
            float height_ { 0.0f };
        };

        // ── 탭 줄과 꼬리 ─────────────────────────────────────────

        [[nodiscard]] std::u8string tab_key(const help_tab tab)
        {
            switch (tab)
            {
            case help_tab::judgment:
                return u8"judgment";
            case help_tab::about:
                return u8"about";
            case help_tab::shortcuts:
                break;
            }
            return u8"shortcuts";
        }

        // 툴팁은 그 탭을 여는 명령의 이름과 단축키다(명령 표의 글이라 키를 바꾸면 함께 바뀐다). 탭의 접근 이름은 label 그대로다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_tabs(const app_state& state, const help_tab tab)
        {
            luil::tab_bar_config config {};
            config.owner = u8"help-tabs";
            config.tab_width = tab_width;
            config.middle_click_close = false;
            config.items = {
                luil::tab_item { .key = u8"shortcuts", .label = tr(u8"menu.shortcuts"), .icon = luil::codicons::icon_keyboard, .tooltip = command_tooltip_text(state, command_ids::shortcuts) }
                , luil::tab_item { .key = u8"judgment", .label = tr(u8"menu.judgment"), .icon = luil::codicons::icon_checklist, .tooltip = command_tooltip_text(state, command_ids::judgment) }
                , luil::tab_item { .key = u8"about", .label = tr(u8"help.about"), .icon = luil::codicons::icon_info, .tooltip = command_tooltip_text(state, command_ids::about) }
            };
            config.selected = tab_key(tab);
            config.select = [](const std::u8string& key)
            {
                const help_tab chosen { key == u8"judgment" ? help_tab::judgment : (key == u8"about" ? help_tab::about : help_tab::shortcuts) };
                return luil::make_app_action(help_tab_intent { chosen });
            };
            auto bar { std::make_unique<luil::tab_bar_element>(std::move(config)) };
            bar->set_access_name(tr(u8"help.topics"));
            auto row { make_row(u8"help-tabs-row", 0.0f, luil::edge_insets { tabs_padding_left, 0.0f, 0.0f, 0.0f }) };
            row->add(std::move(bar), { .length = tab_width * 3.0f, .cross_length = tabs_height });
            row->add_flexible_gap();
            return bordered(u8"help-tabs-panel", std::move(row), { .top = false, .right = false, .bottom = true, .left = false });
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_footer(const help_tab tab)
        {
            auto row { make_row(u8"help-footer", 6.0f, luil::edge_insets::symmetric(footer_padding_x, 0.0f)) };
            row->add(std::make_unique<glyph_mark>(u8"help-footer-glyph", luil::codicons::icon_info, 14.0f, secondary_color()), { .length = 14.0f, .cross_length = 16.0f });
            row->add_flexible(make_label(u8"help-footer-note", footer_note(tab), 11.0f, luil::label_color_role::dim));
            // 보통 단추다 — 확정할 것이 없다. 초점이 서 있으면 Enter도 닫는다.
            auto close { make_text_button(u8"help-close", tr(u8"help.close"), luil::text_button_visual::normal, 0, luil::make_message_action(close_help_intent {})) };
            close->set_tooltip(tr(u8"help.close_hint"));
            row->add_fit(std::move(close));
            return bordered(u8"help-footer-panel", std::move(row), { .top = true, .right = false, .bottom = false, .left = false });
        }

        // ── 단축키 탭 ────────────────────────────────────────────

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_key_row(const help_key_row& row)
        {
            auto line { make_row(u8"help-keys-line:" + row.id, keys_gap) };
            auto text { make_row(u8"help-keys-text:" + row.id, qualifier_gap) };
            text->add_fit(make_label(u8"help-keys-description:" + row.id, row.description, 12.0f));
            if (row.qualifier.empty() == false)
                text->add_fit(make_label(u8"help-keys-qualifier:" + row.id, row.qualifier, 11.0f, luil::label_color_role::dim));
            text->add_flexible_gap();
            line->add_flexible(std::move(text));
            line->add_fit(std::make_unique<key_combo>(u8"help-keys-caps:" + row.id, row.chords));

            auto column { make_column(u8"help-keys-cell:" + row.id, 0.0f) };
            column->add(std::move(line), help_row_height);
            if (row.sub.empty() == false)
                column->add(make_label(u8"help-keys-sub:" + row.id, row.sub, 11.0f, luil::label_color_role::dim), help_sub_height);
            return framed(u8"help-keys-row:" + row.id, luil::access_role::list_item, help_row_access_name(row), std::move(column));
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_key_group(const help_key_group& group)
        {
            auto column { make_column(u8"help-keys-group-column:" + group.key, 0.0f) };
            auto head { make_row(u8"help-keys-group-head:" + group.key, 0.0f) };
            head->add_flexible(make_label(u8"help-keys-group-title:" + group.key, group.title, 12.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            column->add(bordered(u8"help-keys-group-rule:" + group.key, std::move(head), { .top = false, .right = false, .bottom = true, .left = false }), help_group_head_height);
            for (const help_key_row& row : group.rows)
                column->add(make_key_row(row), help_row_height + (row.sub.empty() ? 0.0f : help_sub_height));
            return framed(u8"help-keys-group:" + group.key, luil::access_role::group, group.title, std::move(column));
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_keys_empty(const std::u8string& query)
        {
            auto column { make_column(u8"help-keys-empty-column", 3.0f) };
            column->add_flexible_gap();
            auto glyph_row { make_row(u8"help-keys-empty-glyph-row", 0.0f) };
            glyph_row->add_flexible_gap();
            glyph_row->add(std::make_unique<glyph_mark>(u8"help-keys-empty-glyph", luil::codicons::icon_search_stop, 20.0f, secondary_color()), { .length = 20.0f, .cross_length = 20.0f });
            glyph_row->add_flexible_gap();
            column->add(std::move(glyph_row), 24.0f);

            const auto centered = [](std::u8string owner, std::unique_ptr<luil::ui_element> element)
            {
                auto row { make_row(std::move(owner), 0.0f) };
                row->add_flexible_gap();
                row->add_fit(std::move(element));
                row->add_flexible_gap();
                return row;
            };
            column->add(centered(u8"help-keys-empty-title-row", make_label(u8"help-keys-empty-title", tr(u8"help.no_shortcuts"), 12.0f, luil::label_color_role::primary, luil::font_weight::semibold)), 18.0f);
            column->add(centered(u8"help-keys-empty-text-row", make_label(u8"help-keys-empty-text", tr(u8"help.no_shortcuts_for_query", { { u8"query", query } }), 11.0f, luil::label_color_role::dim)), line_height);
            auto links { make_row(u8"help-keys-empty-links", 6.0f) };
            links->add_flexible_gap();
            links->add_fit(make_link(u8"help-keys-clear", tr(u8"help.clear_query"), tr(u8"help.clear_query_hint"), luil::make_message_action(help_clear_search_intent {})));
            links->add_fit(make_label(u8"help-keys-empty-dot", u8"·", 11.0f, luil::label_color_role::dim));
            links->add_fit(make_link(u8"help-keys-palette", tr(u8"help.find_command"), tr(u8"help.find_command_hint"), luil::make_message_action(help_link_intent { help_link::palette })));
            links->add_flexible_gap();
            column->add(std::move(links), 24.0f);
            column->add_flexible_gap();
            return framed(u8"help-keys-empty", luil::access_role::group, tr(u8"help.no_shortcuts"), std::move(column));
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_shortcuts_tab(const app_state& state, const help_view_state& help, const float width, const float height)
        {
            const std::vector<help_key_group>& all { help_key_groups() };
            // 칸에 보이는 글(IME 조합 중인 음절 포함)로 거른다. 확정 글만 보면 한글 검색이 한 음절 늦다(표 찾기와 같은 규칙).
            const std::u8string query { luil::make_text_input_view(help.search, help.composition, target_help_search).displayed_text() };
            const std::vector<help_key_group> groups { filter_help_groups(all, query) };
            const std::size_t total { help_row_count(all) };
            const std::size_t shown { help_row_count(groups) };
            const bool searching { fold_help_text(query).empty() == false };
            static_cast<void>(state);

            auto column { make_column(u8"help-keys", 0.0f) };

            // 도구 줄: 찾기 칸 + 개수 + 오른쪽 끝 안내.
            auto toolbar { make_row(u8"help-keys-toolbar", toolbar_gap, luil::edge_insets::symmetric(toolbar_padding_x, 0.0f)) };
            luil::text_input_config search {};
            search.placeholder = tr(u8"help.search");
            search.leading_glyph = luil::codicons::icon_search;
            // 지울 글이 있을 때만 지우기 단추를 세운다(시안: 빈 칸에는 없다). 빈 칸에서 Tab이 쓸모없는 단추에 서지 않는다.
            if (query.empty() == false)
            {
                search.clear = luil::make_message_action(text_edit_intent { luil::text_edit_request { .target = target_help_search, .command = luil::text::text_edit_command::clear } });
                search.clear_tooltip = tr(u8"help.clear_search");
            }
            auto field {
                std::make_unique<luil::text_input_element>(luil::ui_element_id { kind_help_search, std::u8string { help_search_owner } }
                    , luil::make_text_input_view(help.search, help.composition, target_help_search), std::move(search)
                )
            };
            field->set_access_name(tr(u8"help.search"));
            // 기본 단추가 없다. 한 줄 칸은 Enter를 흘리므로 칸이 삼킨다 — 흘리면 창 명령(Enter = 확대)과 맞아 대화상자가 삼키긴
            // 하지만, 칸 안의 Enter가 아무 일도 하지 않는다는 것을 여기서 분명히 한다.
            field->set_key_handler([](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
            {
                if (event.key == luil::key_code::enter && event.control == false && event.alt == false)
                    return std::vector<luil::input_action> {};
                return std::nullopt;
            });
            toolbar->add(std::move(field), { .length = search_width, .cross_length = search_height });
            auto count {
                make_label(u8"help-keys-count"
                    , searching
                        ? tr(u8"help.shortcut_matches", { { u8"total", format_count(total) }, { u8"shown", format_count(shown) } })
                        : tr(u8"help.shortcut_count", { { u8"total", format_count(total) } })
                    , 11.0f, luil::label_color_role::dim
                )
            };
            // 개수는 바뀌면 읽힌다(시안의 role status). luil에는 상태 역할이 없어 live region으로 알린다.
            count->set_live_region(luil::access_live::polite);
            toolbar->add_fit(std::move(count));
            toolbar->add_flexible_gap();
            toolbar->add_fit(make_label(u8"help-keys-hint", tr(u8"help.search_hint"), 11.0f, luil::label_color_role::dim));
            column->add(std::move(toolbar), toolbar_height);

            const float list_height { std::max(0.0f, height - toolbar_height) };
            if (groups.empty())
            {
                column->add(make_keys_empty(query), list_height);
                return column;
            }

            // 열 나누기: 목록 폭으로 열 수를 정하고, 묶음 높이로 가장 높은 열이 가장 낮아지게 나눈다.
            const float list_width { std::max(0.0f, width - list_padding_x * 2.0f - luil::scroll_area_bar_width) };
            const std::size_t columns { help_column_count(list_width) };
            const std::vector<std::vector<std::size_t>> split { split_help_columns(groups, columns) };
            float tallest { 0.0f };
            luil::stack_config row_config {};
            row_config.direction = luil::stack_direction::row;
            row_config.spacing = column_gap;
            row_config.padding = luil::edge_insets { list_padding_x, list_padding_top, list_padding_x, list_padding_bottom };
            row_config.cross_alignment = luil::stack_alignment::start;
            auto columns_row { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"help-keys-columns" }, row_config) };
            for (std::size_t index = 0; index < split.size(); ++index)
            {
                auto stack { make_column(u8"help-keys-column-" + format_count(index), help_group_gap) };
                const float column_height { help_column_height(groups, split[index]) };
                tallest = std::max(tallest, column_height);
                for (const std::size_t group : split[index])
                    stack->add(make_key_group(groups[group]), help_group_height(groups[group]));
                columns_row->add(std::move(stack), { .weight = 1.0f, .cross_length = column_height });
            }
            // 묶음 수가 열보다 적으면(찾는 중) 남은 열 자리를 비워 둔다. 열 폭이 찾기 전과 같아 줄이 옆으로 늘어지지 않는다.
            for (std::size_t index = split.size(); index < columns; ++index)
                columns_row->add_flexible_gap();
            const float content_height { list_padding_top + tallest + list_padding_bottom };
            const float maximum { std::max(0.0f, content_height - list_height) };

            luil::scroll_area_config scroll {};
            scroll.owner = u8"help-keys-scroll";
            scroll.content_height = content_height;
            scroll.scroll_offset = std::min(help.keys_scroll, maximum);
            scroll.scroll = [maximum](const float delta) { return luil::make_app_action(help_scroll_intent { help_tab::shortcuts, delta, false, maximum }); };
            scroll.scroll_to = [maximum](const float offset) { return luil::make_app_action(help_scroll_intent { help_tab::shortcuts, offset, true, maximum }); };
            scroll.edges = { .shadows = true };
            auto area { std::make_unique<luil::scroll_area_element>(std::move(scroll)) };
            area->set_content(framed(u8"help-keys-list", luil::access_role::list, tr(u8"menu.shortcuts"), std::move(columns_row)));
            column->add(std::move(area), list_height);
            return column;
        }

        // ── 판정 방식 탭 ─────────────────────────────────────────

        // 등급·비용 표의 줄 하나다.
        struct judge_row
        {
            std::u8string owner {};
            // 견본이다. 비면 견본 자리를 비운다.
            std::optional<display_class> swatch {};
            bool lock { false };
            std::u8string name {};
            std::u8string letter {};
            theme_color letter_color {};
            std::u8string meaning {};
            std::u8string example {};
            std::u8string check {};
            // 처음 체크가 설정으로 바뀌는 줄이다(톱니).
            bool configurable { false };
        };

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_section_head(std::u8string owner, std::u8string title, std::u8string subtitle)
        {
            auto row { make_row(owner, 8.0f) };
            row->add_fit(make_label(owner + u8"-title", std::move(title), 13.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            row->add_flexible(make_label(owner + u8"-subtitle", std::move(subtitle), 11.0f, luil::label_color_role::dim));
            return row;
        }

        // 영문의 긴 비용 이름 옆에도 R2·R3를 줄이지 않고 둔다.
        [[nodiscard]] float name_column_width() noexcept
        {
            return active_ui_language() == ui_language::english ? 122.0f : 86.0f;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_table_row(const judge_row& row)
        {
            auto line { make_row(row.owner + u8"-line", table_gap) };
            if (row.swatch.has_value())
                line->add(std::make_unique<category_swatch>(row.owner + u8"-swatch", *row.swatch, row.lock), { .length = swatch_column, .cross_length = 16.0f });
            else
                line->add_gap(swatch_column);

            // 글자 칸(colored_text)은 표 칸이라 양옆에 칸 여백 8을 두고 그린다. add_fit은 글 폭만 물어 여백에 글이 먹히므로
            // 여백까지 센 폭으로 담는다(rules_dialog의 같은 주의). 왼쪽 여백이 "확실"과 "C" 사이의 띄움이다.
            auto name { make_row(row.owner + u8"-name", 0.0f) };
            name->add_fit(make_label(row.owner + u8"-name-text", row.name, 12.0f));
            if (row.letter.empty() == false)
            {
                const luil::measure_context measure {};
                const float letter_width { measure.text_width(row.letter, 12.0f, luil::font_style { luil::font_weight::bold, luil::font_slant::upright }) + luil::table_cell_padding * 2.0f };
                name->add(std::make_unique<colored_text>(luil::ui_element_id { kind_label, row.owner + u8"-letter" }, row.letter, 12.0f, luil::text_align::start, row.letter_color, luil::font_weight::bold), std::ceil(letter_width));
            }
            name->add_flexible_gap();
            line->add(std::move(name), name_column_width());

            auto meaning { make_row(row.owner + u8"-meaning", 0.0f) };
            meaning->add_fit(make_label(row.owner + u8"-meaning-text", row.meaning, 12.0f));
            if (row.example.empty() == false)
                meaning->add_flexible(make_label(row.owner + u8"-example", u8" — " + row.example, 12.0f, luil::label_color_role::dim));
            else
                meaning->add_flexible_gap();
            line->add_flexible(std::move(meaning));

            auto check { make_row(row.owner + u8"-check", 4.0f) };
            check->add_fit(make_label(row.owner + u8"-check-text", row.check, 12.0f));
            if (row.configurable)
            {
                auto gear { std::make_unique<glyph_mark>(row.owner + u8"-gear", luil::codicons::icon_settings_gear, 12.0f, secondary_color(), tr(u8"help.settings_hint")) };
                gear->set_hit_opaque(true);
                check->add(std::move(gear), { .length = 14.0f, .cross_length = 14.0f });
            }
            check->add_flexible_gap();
            line->add(std::move(check), check_column);

            std::u8string access { row.name };
            if (row.letter.empty() == false)
                access += u8" " + row.letter;
            access += u8", " + row.meaning;
            if (row.example.empty() == false)
                access += u8" — " + row.example;
            access = tr(u8"help.check_access", { { u8"description", access }, { u8"check", row.check } });
            return framed(row.owner, luil::access_role::list_item, std::move(access), std::move(line));
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_table(std::u8string owner, std::u8string name, std::u8string head, const std::vector<judge_row>& rows, float& height)
        {
            column_builder table { owner + u8"-column" };
            auto header { make_row(owner + u8"-head", table_gap) };
            header->add_gap(swatch_column);
            header->add(make_label(owner + u8"-head-name", std::move(head), 11.0f, luil::label_color_role::dim), name_column_width());
            header->add_flexible(make_label(owner + u8"-head-meaning", tr(u8"help.meaning"), 11.0f, luil::label_color_role::dim));
            header->add(make_label(owner + u8"-head-check", tr(u8"help.default_check"), 11.0f, luil::label_color_role::dim), check_column);
            table.add(bordered(owner + u8"-head-rule", std::move(header), { .top = false, .right = false, .bottom = true, .left = false }), table_head_height);
            for (const judge_row& row : rows)
                table.add(make_table_row(row), table_row_height);
            height = table.height();
            return framed(std::move(owner), luil::access_role::list, std::move(name), table.take());
        }

        [[nodiscard]] theme_color grade_letter(const confidence grade)
        {
            return [grade](const luil::ui_color_palette& palette, const luil::color_theme theme) { return grade_color(grade, theme, palette); };
        }

        [[nodiscard]] theme_color cost_letter(const regen_cost cost)
        {
            return [cost](const luil::ui_color_palette& palette, luil::color_theme) { return cost_color(cost, palette); };
        }

        // 등급 · 비용 두 절이다(넓으면 왼쪽 열).
        void add_grades_and_costs(column_builder& column, const app_state& state, const float width)
        {
            const saved_settings& settings { state.settings };
            const std::u8string medium_check { settings.check_medium_by_default ? tr(u8"help.checked") : tr(u8"help.unchecked") };
            const std::u8string redownload_check { settings.check_redownload_by_default ? tr(u8"help.checked") : tr(u8"help.unchecked") };

            column.add(make_section_head(u8"help-judgment-grades-head", tr(u8"help.grades"), tr(u8"help.grades_subtitle")), section_head_height);
            const std::vector<judge_row> grades {
                { .owner = u8"help-judgment-grade-c", .swatch = display_class::certain, .name = tr(u8"help.certain"), .letter = u8"C", .letter_color = grade_letter(confidence::certain), .meaning = tr(u8"help.certain_description"), .check = tr(u8"help.checked") }
                , { .owner = u8"help-judgment-grade-h", .swatch = display_class::candidate, .name = tr(u8"help.candidate"), .letter = u8"H", .letter_color = grade_letter(confidence::high), .meaning = tr(u8"help.candidate_description"), .example = tr(u8"help.candidate_example"), .check = tr(u8"help.checked") }
                , { .owner = u8"help-judgment-grade-m", .swatch = display_class::review, .name = tr(u8"help.review"), .letter = u8"M", .letter_color = grade_letter(confidence::medium), .meaning = tr(u8"help.review_description"), .example = tr(u8"help.review_example"), .check = medium_check, .configurable = true }
                , { .owner = u8"help-judgment-grade-a", .swatch = display_class::review, .name = tr(u8"help.review"), .letter = u8"A", .letter_color = grade_letter(confidence::needs_ai), .meaning = tr(u8"help.name_match"), .example = tr(u8"help.name_example"), .check = tr(u8"help.unchecked") }
                , { .owner = u8"help-judgment-grade-p", .swatch = display_class::protected_, .lock = true, .name = tr(u8"help.protected"), .letter = u8"P", .letter_color = grade_letter(confidence::protected_), .meaning = tr(u8"help.protected_description"), .example = tr(u8"help.protected_example"), .check = tr(u8"help.unavailable") }
                , { .owner = u8"help-judgment-grade-none", .swatch = display_class::other, .name = tr(u8"help.unclassified"), .meaning = tr(u8"help.unclassified_description"), .example = tr(u8"help.unclassified_example"), .check = u8"—" }
            };
            float table_height { 0.0f };
            auto grades_table { make_table(u8"help-judgment-grades", tr(u8"help.grades"), tr(u8"help.grades"), grades, table_height) };
            column.add(std::move(grades_table), table_height);
            column.gap(note_gap);
            wrapped_text grades_note { make_wrapped(u8"help-judgment-grades-note", tr(u8"help.grades_note"), 11.0f, width) };
            column.add(std::move(grades_note.element), grades_note.height);
            column.add(link_row(u8"help-open-settings-judgment-row"
                    , make_link(u8"help-open-settings-judgment", tr(u8"help.open_classification_settings"), tr(u8"help.open_classification_settings_hint"), luil::make_message_action(help_link_intent { help_link::settings_judgment }))
                ), link_height
            );

            column.gap(section_gap);
            column.add(make_section_head(u8"help-judgment-costs-head", tr(u8"help.costs"), tr(u8"help.costs_subtitle")), section_head_height);
            const std::vector<judge_row> costs {
                { .owner = u8"help-judgment-cost-r0", .name = tr(u8"help.instant"), .letter = u8"R0", .letter_color = cost_letter(regen_cost::r0_instant), .meaning = tr(u8"help.instant_description"), .example = u8".vs, __pycache__", .check = tr(u8"help.by_grade") }
                , { .owner = u8"help-judgment-cost-r1", .name = tr(u8"help.rebuild"), .letter = u8"R1", .letter_color = cost_letter(regen_cost::r1_rebuild), .meaning = tr(u8"help.rebuild_description"), .check = tr(u8"help.by_grade") }
                , { .owner = u8"help-judgment-cost-r2", .swatch = display_class::dependency, .name = tr(u8"help.download"), .letter = u8"R2", .letter_color = cost_letter(regen_cost::r2_redownload), .meaning = tr(u8"help.download_description"), .example = tr(u8"help.download_example"), .check = redownload_check, .configurable = true }
                , { .owner = u8"help-judgment-cost-r3", .name = tr(u8"help.unknown"), .letter = u8"R3", .letter_color = cost_letter(regen_cost::r3_irreplaceable), .meaning = tr(u8"help.unknown_description"), .example = tr(u8"help.unknown_example"), .check = tr(u8"help.by_grade") }
            };
            auto costs_table { make_table(u8"help-judgment-costs", tr(u8"help.costs"), tr(u8"help.costs"), costs, table_height) };
            column.add(std::move(costs_table), table_height);
            column.gap(note_gap);
            wrapped_text costs_note { make_wrapped(u8"help-judgment-costs-note", tr(u8"help.costs_note"), 11.0f, width) };
            column.add(std::move(costs_note.element), costs_note.height);
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_safety_item(std::u8string owner, const char32_t glyph, theme_color color, std::u8string title, std::u8string text, const float width, float& height)
        {
            const float text_width { std::max(1.0f, width - safety_glyph - safety_glyph_gap) };
            column_builder body { owner + u8"-body" };
            body.add(make_label(owner + u8"-title", title, 12.0f, luil::label_color_role::primary, luil::font_weight::semibold), safety_title_height);
            wrapped_text description { make_wrapped(owner + u8"-text", text, 12.0f, text_width) };
            body.add(std::move(description.element), description.height);
            height = body.height();
            auto row { make_top_row(owner + u8"-row", safety_glyph_gap) };
            row->add(std::make_unique<glyph_mark>(owner + u8"-glyph", glyph, safety_glyph, std::move(color)), { .length = safety_glyph, .cross_length = safety_title_height });
            row->add(body.take(), { .weight = 1.0f, .cross_length = height });
            return framed(std::move(owner), luil::access_role::group, std::move(title), std::move(row));
        }

        // 우선순위 · 지우기 전에 두 절이다(넓으면 오른쪽 열).
        void add_priority_and_safety(column_builder& column, const float width, const bool has_settings_file)
        {
            column_builder priority { u8"help-judgment-priority-column" };
            priority.add(make_section_head(u8"help-judgment-priority-head", tr(u8"help.priority"), tr(u8"help.priority_subtitle")), section_head_height);
            priority.gap(note_gap);
            auto chain { make_row(u8"help-judgment-priority-chain", 4.0f) };
            add_priority_pieces(*chain, u8"help-judgment-priority", priority_parts(), -1);
            chain->add_flexible_gap();
            auto yield { make_row(u8"help-judgment-priority-yield", 4.0f) };
            yield->add_fit(make_label(u8"help-judgment-priority-but", tr(u8"help.exception"), 11.0f, luil::label_color_role::dim));
            const std::array<std::u8string_view, 2> yield_parts { tr(u8"help.artifact_rule"), tr(u8"help.estimates") };
            add_priority_pieces(*yield, u8"help-judgment-priority-yield", yield_parts, -1);
            yield->add_flexible_gap();
            // 두 줄(차례와 "다만")을 한 문장으로 읽힌다. 이름은 규칙·예외 관리 우선순위 줄(ⓘ)과 같은 글이다 — 조각 글은 따로 읽지 않는다.
            auto lines { make_column(u8"help-judgment-priority-lines", 0.0f) };
            lines->add(std::move(chain), chain_height);
            lines->add(std::move(yield), chain_height);
            priority.add(std::make_unique<access_leaf>(luil::ui_element_id { kind_layout, u8"help-judgment-priority-order" }, luil::access_role::static_text, std::u8string { priority_name() }, std::move(lines))
                , chain_height * 2.0f
            );
            priority.gap(note_gap);
            wrapped_text tip { make_wrapped(u8"help-judgment-priority-tip", std::u8string { priority_tip() }, 12.0f, width) };
            priority.add(std::move(tip.element), tip.height);
            priority.gap(note_gap);
            wrapped_text order { make_wrapped(u8"help-judgment-priority-first", tr(u8"help.first_rule"), 12.0f, width) };
            priority.add(std::move(order.element), order.height);
            priority.add(link_row(u8"help-open-builtin-row"
                    , make_link(u8"help-open-builtin", tr(u8"help.builtin_rules"), tr(u8"help.builtin_rules_hint"), luil::make_message_action(help_link_intent { help_link::builtin_rules }))
                ), link_height
            );
            const float priority_height { priority.height() };
            column.add(framed(u8"help-judgment-priority", luil::access_role::group, tr(u8"help.priority"), priority.take()), priority_height);

            column.gap(section_gap);
            column_builder safety { u8"help-judgment-safety-column" };
            safety.add(make_section_head(u8"help-judgment-safety-head", tr(u8"help.safety"), tr(u8"help.safety_subtitle")), section_head_height);
            safety.gap(note_gap);
            float item_height { 0.0f };
            auto suspect {
                make_safety_item(u8"help-judgment-safety-suspect", luil::codicons::icon_warning
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
                    , tr(u8"help.suspect_title")
                    , tr(u8"help.suspect_body")
                    , width, item_height
                )
            };
            safety.add(std::move(suspect), item_height);
            safety.gap(safety_gap);
            auto verify {
                make_safety_item(u8"help-judgment-safety-verify", luil::codicons::icon_verified, secondary_color()
                    , tr(u8"help.recheck_title")
                    , tr(u8"help.recheck_body")
                    , width, item_height
                )
            };
            safety.add(std::move(verify), item_height);
            safety.gap(safety_gap);
            auto recycle {
                make_safety_item(u8"help-judgment-safety-recycle", luil::codicons::icon_trash, secondary_color()
                    , tr(u8"help.recycle_title")
                    , tr(u8"help.recycle_body")
                    , width, item_height
                )
            };
            safety.add(std::move(recycle), item_height);
            safety.add(link_row(u8"help-open-logs-row"
                    // 설정 파일 없이 돌면 로그를 남기지 않는다. 정보 탭의 같은 단추처럼 끄고 까닭을 툴팁에 둔다.
                    , make_link(u8"help-open-logs", tr(u8"menu.open_logs"), has_settings_file ? tr(u8"help.logs_hint") : tr(u8"help.no_logs"), luil::make_message_action(settings_open_logs_intent {}), has_settings_file)
                ), link_height
            );
            const float safety_height { safety.height() };
            column.add(framed(u8"help-judgment-safety", luil::access_role::group, tr(u8"help.safety"), safety.take()), safety_height);
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_judgment_tab(const app_state& state, const help_view_state& help, const float width, const float height)
        {
            const float inner_width { std::max(0.0f, width - judgment_padding_x * 2.0f - luil::scroll_area_bar_width) };
            // 영문 우선순위 배지 네 개와 화살표가 한 줄에 놓이도록 오른쪽 열을 360px 이상 둔다.
            const bool two_columns { inner_width >= (active_ui_language() == ui_language::english ? judgment_english_two_column_width : judgment_two_column_width) };
            float content_height { 0.0f };
            std::unique_ptr<luil::ui_element> content {};
            if (two_columns)
            {
                const float right_width { inner_width - judgment_left_width - judgment_column_gap };
                column_builder left { u8"help-judgment-left" };
                add_grades_and_costs(left, state, judgment_left_width);
                column_builder right { u8"help-judgment-right" };
                add_priority_and_safety(right, right_width, state.settings_path.empty() == false);
                const float tallest { std::max(left.height(), right.height()) };
                luil::stack_config config {};
                config.direction = luil::stack_direction::row;
                config.spacing = judgment_column_gap;
                config.cross_alignment = luil::stack_alignment::start;
                auto row { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"help-judgment-columns" }, config) };
                const float left_height { left.height() };
                const float right_height { right.height() };
                row->add(left.take(), { .length = judgment_left_width, .cross_length = left_height });
                row->add(right.take(), { .weight = 1.0f, .cross_length = right_height });
                content_height = tallest;
                content = std::move(row);
            }
            else
            {
                column_builder single { u8"help-judgment-single" };
                add_grades_and_costs(single, state, inner_width);
                single.gap(section_gap);
                add_priority_and_safety(single, inner_width, state.settings_path.empty() == false);
                content_height = single.height();
                content = single.take();
            }

            auto padded { make_column(u8"help-judgment-padded", 0.0f, luil::edge_insets { judgment_padding_x, judgment_padding_top, judgment_padding_x, judgment_padding_bottom }) };
            padded->add(std::move(content), content_height);
            const float total { judgment_padding_top + content_height + judgment_padding_bottom };
            const float maximum { std::max(0.0f, total - height) };

            luil::scroll_area_config scroll {};
            scroll.owner = u8"help-judgment";
            scroll.content_height = total;
            scroll.scroll_offset = std::min(help.judgment_scroll, maximum);
            scroll.scroll = [maximum](const float delta) { return luil::make_app_action(help_scroll_intent { help_tab::judgment, delta, false, maximum }); };
            scroll.scroll_to = [maximum](const float offset) { return luil::make_app_action(help_scroll_intent { help_tab::judgment, offset, true, maximum }); };
            scroll.edges = { .shadows = true };
            auto area { std::make_unique<luil::scroll_area_element>(std::move(scroll)) };
            area->set_content(std::move(padded));
            area->set_access_name(tr(u8"menu.judgment"));
            return area;
        }

        // ── 정보 탭 ──────────────────────────────────────────────

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_file_row(std::u8string owner, std::u8string label, std::u8string description, const bool mono, std::vector<std::unique_ptr<luil::ui_element>> buttons)
        {
            auto text { make_column(owner + u8"-text", 0.0f) };
            text->add_flexible_gap();
            text->add(make_label(owner + u8"-label", std::move(label), 12.0f), line_height);
            if (mono)
                text->add(std::make_unique<mono_text>(owner + u8"-description", std::move(description), 11.0f, secondary_color(), luil::text_elide::middle), line_height);
            else
                text->add(make_label(owner + u8"-description", std::move(description), 11.0f, luil::label_color_role::dim), line_height);
            text->add_flexible_gap();
            // 단추 묶음 id는 줄 이름에서 짓는다. 단추 수로 지으면 로그 줄과 고지 줄이 같은 id가 되어 tree.find·보조 기술이 둘을 가르지 못한다.
            auto controls { make_row(owner + u8"-controls", button_gap) };
            auto row { make_row(std::move(owner), 16.0f) };
            row->add_flexible(std::move(text));
            for (std::unique_ptr<luil::ui_element>& button : buttons)
                controls->add_fit(std::move(button));
            row->add_fit(std::move(controls));
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_about_tab(const app_state& state, const float width)
        {
            const float column_width { std::min(about_width, std::max(0.0f, width - 40.0f)) };
            auto column { make_column(u8"help-about-column", 0.0f) };

            // 앱 아이콘 옆에 이름과 판, 설명을 둔다.
            auto names { make_column(u8"help-about-names", 0.0f) };
            names->add(make_app_title(u8"help-about-name", title_surface::dialog), { .length = app_title_height, .cross_length = app_title_width(app_title_height) });
            const std::u8string version { version_text.begin(), version_text.end() };
            auto version_row { make_row(u8"help-about-version-row", 4.0f) };
            version_row->add_fit(make_label(u8"help-about-version-prefix", tr(u8"help.version"), 12.0f));
            version_row->add_fit(make_label(u8"help-about-version-number", version, 12.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            version_row->add_fit(make_label(u8"help-about-version-stack", u8"· luil · Skia", 12.0f, luil::label_color_role::dim));
            version_row->add_flexible_gap();
            // 판 줄은 조각 셋을 한 문장으로 읽힌다(조각 글을 따로 내지 않는다).
            names->add(std::make_unique<access_leaf>(luil::ui_element_id { kind_layout, u8"help-about-version" }, luil::access_role::static_text, tr(u8"help.version_access", { { u8"version", version } }), std::move(version_row)), 20.0f);
            names->add(make_label(u8"help-about-description", tr(u8"app.description"), 12.0f, luil::label_color_role::dim), 20.0f);
            auto hero { make_top_row(u8"help-about-hero", logo_gap) };
            hero->add(make_app_icon(u8"help-about-logo"), { .length = logo_size, .cross_length = logo_size });
            hero->add(std::move(names), { .weight = 1.0f, .cross_length = hero_height });
            column->add(std::move(hero), hero_height);
            column->add_gap(principle_gap);

            // 안전 원칙 상자다. 시작 화면 아래 줄과 같은 글이다.
            auto principle { make_row(u8"help-about-principle-row", 10.0f, luil::edge_insets::symmetric(principle_padding_x, principle_padding_y)) };
            principle->add(std::make_unique<glyph_mark>(u8"help-about-principle-glyph", luil::codicons::icon_pass, 16.0f
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.accent; }
                ), { .length = 16.0f, .cross_length = 16.0f }
            );
            principle->add_flexible(make_label(u8"help-about-principle", tr(u8"help.principle"), 12.0f));
            principle->add_fit(make_link(u8"help-about-judgment", tr(u8"help.view_classification"), tr(u8"help.view_classification_hint"), luil::make_message_action(help_tab_intent { help_tab::judgment })));
            luil::panel_config box {};
            box.background = [](const luil::ui_color_palette& palette) { return palette.window_background; };
            box.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            box.corner_radius = 6.0f;
            auto principle_box { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"help-about-principle-box" }, std::move(box)) };
            principle_box->set_content(std::move(principle));
            column->add(std::move(principle_box), principle_height);
            column->add_gap(file_rows_gap);

            // 파일과 고지: 설정 ▸ 일반·정보와 같은 단추·툴팁이다.
            const bool has_file { state.settings_path.empty() == false };
            std::vector<std::unique_ptr<luil::ui_element>> file_buttons {};
            auto open { make_text_button(u8"help-about-settings-open", tr(u8"help.open_location"), luil::text_button_visual::normal, luil::codicons::icon_folder_opened, luil::make_message_action(settings_open_location_intent {}), has_file) };
            open->set_tooltip(tr(u8"help.open_location_hint"));
            file_buttons.push_back(std::move(open));
            auto copy { make_text_button(u8"help-about-settings-copy", tr(u8"menu.copy_path"), luil::text_button_visual::normal, luil::codicons::icon_copy, luil::make_message_action(settings_copy_path_intent {}), has_file) };
            copy->set_tooltip(has_file ? tr(u8"help.copy_settings_hint", { { u8"path", state.settings_path } }) : tr(u8"help.missing_settings"));
            file_buttons.push_back(std::move(copy));
            // 저장이 막힌 실행(설정 파일을 읽지 못함·깨졌는데 옮기지 못함)이면 규칙 창·설정 창 머리 줄처럼 그 사실을 줄 이름에 붙인다.
            const std::u8string file_label { settings_save_blocked(state.settings_issue) ? tr(u8"help.read_only_settings") : tr(u8"help.settings_file") };
            column->add(make_file_row(u8"help-about-file", file_label
                    , has_file ? local_display_path(state.settings_path) : tr(u8"help.no_settings")
                    , has_file, std::move(file_buttons)
                ), file_row_height
            );
            column->add(bordered(u8"help-about-rule-1", make_row(u8"help-about-rule-1-row", 0.0f), { .top = true, .right = false, .bottom = false, .left = false }), 1.0f);

            std::u8string log_path {};
            if (has_file)
            {
                const std::size_t separator { state.settings_path.find_last_of(u8"\\/") };
                log_path = separator == std::u8string::npos ? std::u8string { u8"logs" } : state.settings_path.substr(0, separator + 1) + u8"logs";
            }
            std::vector<std::unique_ptr<luil::ui_element>> log_buttons {};
            auto logs { make_text_button(u8"help-about-logs", tr(u8"menu.open_logs"), luil::text_button_visual::normal, luil::codicons::icon_folder_opened, luil::make_message_action(settings_open_logs_intent {}), has_file) };
            logs->set_tooltip(has_file ? tr(u8"help.logs_hint") : tr(u8"help.no_logs"));
            log_buttons.push_back(std::move(logs));
            column->add(make_file_row(u8"help-about-log", tr(u8"help.logs"), has_file ? local_display_path(log_path) : tr(u8"help.no_logs"), has_file, std::move(log_buttons)), file_row_height);
            column->add(bordered(u8"help-about-rule-2", make_row(u8"help-about-rule-2-row", 0.0f), { .top = true, .right = false, .bottom = false, .left = false }), 1.0f);

            std::vector<std::unique_ptr<luil::ui_element>> notice_buttons {};
            auto notices { make_text_button(u8"help-about-notices", tr(u8"help.open_notices"), luil::text_button_visual::normal, luil::codicons::icon_link_external, {}, false) };
            notices->set_tooltip(dialog_not_ready_reason());
            notice_buttons.push_back(std::move(notices));
            column->add(make_file_row(u8"help-about-notice", tr(u8"help.notices"), tr(u8"help.missing_notices"), false, std::move(notice_buttons)), file_row_height);

            auto row { make_top_row(u8"help-about", 0.0f, luil::edge_insets { 0.0f, about_padding_top, 0.0f, 0.0f }) };
            row->add_flexible_gap();
            row->add(std::move(column), { .length = column_width, .cross_length = hero_height + principle_gap + principle_height + file_rows_gap + file_row_height * 3.0f + 2.0f });
            row->add_flexible_gap();
            return row;
        }
    }

    std::unique_ptr<luil::ui_element> build_help_dialog(const app_state& state, const float width, const float height)
    {
        const help_view_state empty {};
        const help_view_state& help { state.help.has_value() ? *state.help : empty };

        luil::modal_host_config config {};
        config.owner = std::u8string { help_dialog_owner };
        config.name = tr(u8"menu.help");
        // 읽는 화면이라 잃을 것이 없다. 바깥 누름·Esc·닫기 단추가 모두 같은 닫기다.
        config.outside = luil::make_message_action(close_help_intent {});
        config.dismiss = luil::make_message_action(close_help_intent {});
        // 열릴 때 초점: 단축키 탭은 찾기 칸, 판정 방식·정보 탭은 고른 탭이다(design.md).
        if (help.tab == help_tab::shortcuts)
            config.focus_entry = { kind_help_search, std::u8string { help_search_owner } };
        else
            config.focus_entry = { luil::ui_element_kind::tab, tab_key(help.tab) };
        // 연 자리(링크·단추)다. 다른 대화상자에서 왔으면(설정 ▸ 판정 방식 보기) 그 대화상자를 연 자리를 잇는다 — driver의 차례가 먼저다.
        config.focus_return = dialog_focus_return(state, help.return_to);
        luil::panel_config surface {};
        surface.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
        surface.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        surface.corner_radius = 8.0f;
        surface.shadow = 0.4f;
        config.surface = std::move(surface);
        config.content_width = std::min(dialog_width, std::max(0.0f, width - screen_margin * 2.0f));
        config.content_height = std::min(dialog_height, std::max(0.0f, height - screen_margin * 2.0f));
        config.edge_margin = screen_margin;

        auto outer { make_column(u8"help-outer", 0.0f) };
        luil::dialog_caption_config caption {};
        caption.owner = u8"help-caption";
        caption.title = tr(u8"menu.help");
        caption.title_font_size = 13.0f;
        set_caption_glyph(caption, luil::codicons::icon_question);
        caption.close = luil::make_message_action(close_help_intent {});
        // 머리 닫기 단추는 툴팁이 곧 접근 이름이다(luil dialog_caption). 이름은 동작만 말하고, Esc는 꼬리 "닫기"의 툴팁이 알린다.
        caption.close_tooltip = tr(u8"help.close");
        const float caption_height { luil::dialog_caption_element::height_for(caption) };
        outer->add(std::make_unique<luil::dialog_caption_element>(std::move(caption)), caption_height);
        outer->add(make_tabs(state, help.tab), tabs_height + 1.0f);

        const float body_height { std::max(0.0f, config.content_height - caption_height - tabs_height - 1.0f - footer_height) };
        switch (help.tab)
        {
        case help_tab::shortcuts:
            outer->add(make_shortcuts_tab(state, help, config.content_width, body_height), body_height);
            break;
        case help_tab::judgment:
            outer->add(make_judgment_tab(state, help, config.content_width, body_height), body_height);
            break;
        case help_tab::about:
            outer->add(make_about_tab(state, config.content_width), body_height);
            break;
        }
        outer->add(make_footer(help.tab), footer_height);

        // 대화상자 안의 키다. 칸·목록이 쓰지 않고 흘린 키가 여기로 온다.
        //  - F1·Ctrl+F는 단축키 탭의 찾기 칸으로 간다(Ctrl+F는 글을 모두 고른다). 메뉴의 도움말 명령은 모달이 떠 있으면 꺼지므로
        //    명령으로 흘리지 않고 여기서 받는다.
        //  - Ctrl+Tab·Ctrl+Shift+Tab은 다음·앞 탭이다(끝에서 돈다).
        //  - 그 밖에 창 명령 표와 맞는 키(F5, Enter, Ctrl+A …)는 삼킨다. Esc는 흘려 modal_host가 닫기(dismiss)로 받는다 —
        //    찾기 칸에 글이 있어도 닫는다.
        const help_tab tab { help.tab };
        outer->set_key_handler([tab](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
        {
            if (event.key == luil::key_code::escape)
                return std::nullopt;
            if (event.key == luil::key_code::f1 && event.control == false && event.alt == false && event.shift == false)
                return std::vector<luil::input_action> { luil::make_app_action(help_tab_intent { help_tab::shortcuts, true, false }) };
            if (event.key == luil::key_code::key_f && event.control && event.alt == false && event.shift == false)
                return std::vector<luil::input_action> { luil::make_app_action(help_tab_intent { help_tab::shortcuts, true, true }) };
            if (event.control && event.alt == false && event.key == luil::key_code::tab)
                return std::vector<luil::input_action> { luil::make_app_action(help_tab_intent { next_tab(tab, event.shift) }) };
            if (luil::match_command(command_table(), event, luil::command_scope::window).has_value())
                return std::vector<luil::input_action> {};
            return std::nullopt;
        });

        auto host { std::make_unique<luil::modal_host_element>(std::move(config)) };
        host->set_content(std::move(outer));
        return host;
    }
}
