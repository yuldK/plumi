#include "presentation/views/settings_dialog.h"
#include "domain/text_catalog.h"

#include "domain/size_format.h"
#include "presentation/commands.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/rules_editor.h"
#include "presentation/ui/app_icon.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/check_element.h"
#include "luil/ui/choice_group_element.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/dropdown_element.h"
#include "luil/ui/info_bar_element.h"
#include "luil/ui/layer_element.h"
#include "luil/ui/list_element.h"
#include "luil/ui/modal_host_element.h"
#include "luil/ui/palette_scope_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/scroll_area_element.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRect.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <string_view>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 대화상자의 치수다(논리 픽셀, SettingsV2 시안·design.md "설정").
        constexpr float dialog_width { 800.0f };
        constexpr float dialog_height { 720.0f };
        // 위아래 여백이다. 다른 대화상자는 16이지만 설정은 1280×800에서 720을 다 써야 모든 절이 한 번에 보인다(design.md 606행).
        //  - 모달 자리는 메뉴 막대 아래라 800 − 36 − 28 = 736이다. 16씩 두면 704라 마지막 절이 흘러간다.
        constexpr float screen_margin { 8.0f };
        constexpr float body_padding_top { 12.0f };
        constexpr float body_padding_x { 20.0f };
        constexpr float body_padding_bottom { 10.0f };
        // 범주 열과 항목 열 사이다.
        constexpr float column_gap { 20.0f };
        constexpr float nav_width { 148.0f };
        // 범주 행이다. 시안은 행 34 + 사이 2다 — luil 목록은 행 사이를 두지 않으므로 행을 36으로 잡아 같은 간격을 낸다.
        constexpr float nav_row_height { 36.0f };
        constexpr float nav_hint_height { 64.0f };
        // 절 머리(13px 굵게, 줄 높이 20 + 아래 2)와 절 사이(7 + 1px 가름줄 + 7)다.
        constexpr float section_title_height { 22.0f };
        constexpr float section_gap { 4.0f };
        constexpr float section_rule_height { 1.0f };
        // 항목 줄이다. 설명이 있으면 36 이상, 없으면 32다. 라벨·설명 줄 높이는 16이다.
        constexpr float row_height { 36.0f };
        constexpr float row_height_small { 32.0f };
        constexpr float app_title_height { 28.0f };
        constexpr float app_icon_size { 26.0f };
        constexpr float line_height { 16.0f };
        constexpr float control_gap { 16.0f };
        constexpr float stats_row_height { 48.0f };
        constexpr float stats_gap { 6.0f };
        constexpr float stat_padding_x { 10.0f };
        constexpr float stat_padding_y { 5.0f };
        constexpr float stat_value_height { 18.0f };
        constexpr float stat_corner { 4.0f };
        constexpr float ai_dropdown_width { 132.0f };
        constexpr float footer_height { 44.0f };
        constexpr float footer_padding_x { 16.0f };
        constexpr float button_gap { 8.0f };
        // 저장 실패 막대(제목 한 줄)와 그 아래 간격이다. 막대는 add_fit으로 높이를 스스로 정하지만, 항목 열이 흘릴 수 있는
        // 최대치는 담기 전에 세어야 해 같은 값을 여기서도 쓴다(info_bar_minimum_height).
        constexpr float error_bar_height { luil::info_bar_minimum_height };
        constexpr float error_bar_gap { 8.0f };
        // 판은 빌드가 project()의 VERSION을 WSC_VERSION으로 넘긴다.
        constexpr std::string_view version_text { WSC_VERSION };

        constexpr std::array<std::u8string_view, settings_category_count> category_keys {
            u8"settings-nav-general", u8"settings-nav-display", u8"settings-nav-judgment", u8"settings-nav-rules", u8"settings-nav-ai", u8"settings-nav-about"
        };

        [[nodiscard]] std::u8string category_key(const settings_category category)
        {
            return std::u8string { category_keys[static_cast<std::size_t>(category)] };
        }

        [[nodiscard]] theme_color secondary_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; };
        }

        // 한 줄 글의 어림 폭이다(논리 픽셀). 설명이 한 줄에 드는지만 가른다 — 넘칠 것 같으면 두 줄 자리를 준다.
        //  - 한글은 1em에 가깝고 라틴 글자는 0.55em 안팎이다(Segoe UI·맑은 고딕). 조금 넉넉하게 잡아 두 줄로 넘어가는 쪽이 낫다.
        [[nodiscard]] float estimated_text_width(const std::u8string_view text, const float size) noexcept
        {
            float width { 0.0f };
            for (std::size_t index = 0; index < text.size();)
            {
                const unsigned char lead { static_cast<unsigned char>(text[index]) };
                if (lead < 0x80)
                {
                    width += size * (lead == u8' ' ? 0.3f : 0.56f);
                    ++index;
                    continue;
                }
                width += size * 0.95f;
                index += lead >= 0xF0 ? 4 : (lead >= 0xE0 ? 3 : 2);
            }
            return width;
        }

        // 쌓은 높이를 함께 센다. 흘리는 창은 내용 높이를, 범주는 절 머리 자리를 받아야 한다.
        class column_builder
        {
        public:
            explicit column_builder(std::unique_ptr<luil::stack_element> column)
                : column_ { std::move(column) }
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

        // 절 사이의 1px 가름줄이다. 위 테두리만 있는 빈 panel로 긋는다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> section_rule(std::u8string owner)
        {
            luil::panel_config config {};
            config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            config.border_sides = { .top = true, .right = false, .bottom = false, .left = false };
            return std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, std::move(owner) }, std::move(config));
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> soft_badge(std::u8string owner, std::u8string text)
        {
            return std::make_unique<pill_badge>(std::move(owner), std::move(text)
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.input_background; }
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            );
        }

        // 꺼진 가지를 옅게 그린다. 꺼진 컨트롤은 누르지 못할 뿐 글자는 평소 밝기라, 글자 역할을 비활성 색으로 돌린다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> dimmed(std::u8string owner, std::unique_ptr<luil::ui_element> content)
        {
            luil::palette_scope_config config {};
            config.palette = [](const luil::ui_color_palette& palette, luil::color_theme)
            {
                luil::ui_color_palette dim { palette };
                dim.primary_foreground = palette.disabled_foreground;
                dim.secondary_foreground = palette.disabled_foreground;
                return dim;
            };
            auto scope { std::make_unique<luil::palette_scope_element>(luil::ui_element_id { kind_layout, std::move(owner) }, std::move(config)) };
            scope->set_content(std::move(content));
            return scope;
        }

        // 규칙·예외 요약 칸이다. 값(13px 굵게) + 설명(11px 보조)을 window_background 판에 담고, 누르면 규칙·예외 관리의 그 탭을 연다.
        //  - 단추처럼 Tab 자리이고 보조 기술에는 단추로 선다. 이름은 화면의 두 줄을 이은 글이다.
        class summary_tile final : public luil::ui_element
        {
        public:
            summary_tile(std::u8string owner, std::u8string value, std::u8string caption, std::u8string tooltip, luil::ui_action action)
                : ui_element({ kind_button, std::move(owner) })
                , value_ { std::move(value) }
                , caption_ { std::move(caption) }
            {
                set_cursor(luil::ui_cursor::hand);
                set_tooltip(std::move(tooltip));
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
                const float corner { stat_corner * scale };
                context.canvas.drawRRect(SkRRect::MakeRectXY(SkRect::MakeXYWH(box.x, box.y, box.width, box.height), corner, corner), luil::solid_paint(context.palette.window_background));
                luil::draw_hover_fill(context, box, id(), interaction, enabled(), stat_corner);
                const float left { box.x + stat_padding_x * scale };
                const float width { std::max(0.0f, box.width - stat_padding_x * 2.0f * scale) };
                const float top { box.y + stat_padding_y * scale };
                luil::draw_text_block(context, value_, { left, top, width, stat_value_height * scale }
                    , { .font = { .size = 13.0f, .weight = luil::font_weight::semibold } }
                    , luil::solid_paint(context.palette.primary_foreground)
                );
                luil::draw_text_block(context, caption_, { left, top + stat_value_height * scale, width, line_height * scale }
                    , { .font = { .size = 11.0f } }
                    , luil::solid_paint(context.palette.secondary_foreground)
                );
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::button, .name = value_ + u8" " + caption_ };
            }

        private:
            std::u8string value_ {};
            std::u8string caption_ {};
        };

        // 절 하나다. 높이를 함께 들고 다닌다(흘리는 창의 내용 높이와 범주의 절 머리 자리).
        struct built_section
        {
            std::unique_ptr<luil::ui_element> element {};
            float height { 0.0f };
        };

        // 절을 짓는 문맥이다. 항목 열 폭은 설명이 한 줄에 드는지 가를 때 쓴다.
        struct section_context
        {
            const app_state* state { nullptr };
            float items_width { 0.0f };
        };

        // 왼쪽 라벨·설명 + 오른쪽 컨트롤 한 줄이다.
        struct row_parts
        {
            std::u8string owner {};
            std::u8string label {};
            std::u8string description {};
            // 설명을 고정폭 글(경로)로 그린다.
            bool mono_description { false };
            // 오른쪽 컨트롤이다. 비면 라벨만 선다. 폭이 0이면 add_fit으로 담는다.
            std::vector<std::unique_ptr<luil::ui_element>> controls {};
            std::vector<float> control_widths {};
            // 설명이 한 줄에 드는지 가를 때 쓰는 오른쪽 몫의 어림 폭이다.
            float controls_estimate { 0.0f };
            bool disabled { false };
        };

        [[nodiscard]] std::pair<std::unique_ptr<luil::ui_element>, float> make_setting_row(const section_context& context, row_parts parts)
        {
            float description_lines { 0.0f };
            if (parts.description.empty() == false)
            {
                const float available { context.items_width - parts.controls_estimate - control_gap };
                description_lines = parts.mono_description || estimated_text_width(parts.description, 11.0f) <= available ? 1.0f : 2.0f;
            }
            const float text_height { line_height * (1.0f + description_lines) };
            const float height { parts.description.empty() ? row_height_small : std::max(row_height, text_height) };

            auto text { make_column(parts.owner + u8"-text", 0.0f) };
            text->add(make_label(parts.owner + u8"-label", parts.label, 12.0f), line_height);
            if (parts.mono_description)
            {
                text->add(std::make_unique<mono_text>(parts.owner + u8"-description", parts.description, 11.0f, secondary_color(), luil::text_elide::middle), line_height);
            }
            else if (parts.description.empty() == false)
            {
                luil::label_config description {};
                description.text = parts.description;
                description.font_size = 11.0f;
                description.color = luil::label_color_role::dim;
                description.wrap = description_lines > 1.0f;
                description.max_lines = static_cast<std::size_t>(description_lines);
                auto label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, parts.owner + u8"-description" }, std::move(description)) };
                label->set_tooltip(parts.description);
                label->set_hit_opaque(false);
                text->add(std::move(label), line_height * description_lines);
            }

            auto row { make_row(parts.owner, control_gap) };
            std::unique_ptr<luil::ui_element> text_part { std::move(text) };
            if (parts.disabled)
                text_part = dimmed(parts.owner + u8"-dim", std::move(text_part));
            row->add(std::move(text_part), { .weight = 1.0f, .cross_length = text_height });
            auto controls { make_row(parts.owner + u8"-controls", button_gap) };
            for (std::size_t index = 0; index < parts.controls.size(); ++index)
            {
                const float width { index < parts.control_widths.size() ? parts.control_widths[index] : 0.0f };
                if (width > 0.0f)
                    controls->add(std::move(parts.controls[index]), { .length = width, .cross_length = luil::text_button_height });
                else
                    controls->add_fit(std::move(parts.controls[index]));
            }
            // 폭을 다 정한 컨트롤(AI 드롭다운)은 그 합으로 담는다. 고정 길이 자식은 add_fit의 물음에 폭을 답하지 않는다.
            const bool fixed { parts.controls.empty() == false && parts.control_widths.size() == parts.controls.size() };
            float fixed_width { 0.0f };
            for (const float width : parts.control_widths)
                fixed_width += width;
            fixed_width += button_gap * static_cast<float>(parts.control_widths.empty() ? 0 : parts.control_widths.size() - 1);
            if (fixed)
                row->add(std::move(controls), fixed_width);
            else if (parts.controls.empty() == false)
                row->add_fit(std::move(controls));
            return { std::move(row), height };
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_switch(std::u8string owner, std::u8string name, const settings_switch which, const bool checked)
        {
            luil::check_config config {};
            config.owner = std::move(owner);
            config.style = luil::check_style::toggle_switch;
            config.checked = checked;
            config.toggle = luil::make_message_action(settings_switch_intent { which, checked == false });
            config.tooltip = name;
            auto element { std::make_unique<luil::check_element>(std::move(config)) };
            // 라벨이 밖(왼쪽 글)에 있어 스위치에는 글이 없다. 보조 기술에는 항목 라벨로 선다(design.md 616행).
            element->set_access_name(std::move(name));
            return element;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_section_title(std::u8string owner, std::u8string text, const bool next_version)
        {
            auto row { make_row(owner + u8"-row", 8.0f) };
            row->add_fit(make_label(owner, std::move(text), 13.0f, next_version ? luil::label_color_role::dim : luil::label_color_role::primary, luil::font_weight::bold));
            if (next_version)
                row->add_fit(soft_badge(owner + u8"-badge", tr(u8"settings.later")));
            row->add_flexible_gap();
            return row;
        }

        // 절 머리 + 줄들이다.
        class section_builder
        {
        public:
            section_builder(std::u8string owner, std::u8string title, const bool next_version = false)
                : column_ { make_column(owner, 0.0f) }
            {
                column_.add(make_section_title(owner + u8"-title", std::move(title), next_version), section_title_height);
            }

            void add(std::pair<std::unique_ptr<luil::ui_element>, float> row)
            {
                column_.add(std::move(row.first), row.second);
            }

            [[nodiscard]] built_section take()
            {
                const float height { column_.height() };
                return { column_.take(), height };
            }

        private:
            column_builder column_;
        };

        [[nodiscard]] built_section make_general(const section_context& context)
        {
            const app_state& state { *context.state };
            const saved_settings& settings { state.settings };
            section_builder section { u8"settings-general", tr(u8"settings.general") };

            luil::choice_group_config language {};
            language.owner = u8"settings-language";
            language.style = luil::choice_style::toggle;
            language.name = tr(u8"settings.language");
            language.items = {
                { .value = u8"system", .label = tr(u8"settings.language_system") }
                , { .value = u8"ko", .label = tr(u8"settings.language_ko") }
                , { .value = u8"en", .label = tr(u8"settings.language_en") }
            };
            language.selected = language_preference_name(settings.language);
            language.select = [](const std::u8string& value)
            {
                return luil::make_app_action(settings_language_intent { parse_language_preference(value).value_or(language_preference::system) });
            };
            row_parts language_row { .owner = u8"settings-language-row", .label = language.name, .description = tr(u8"settings.language_restart") };
            language_row.controls.push_back(std::make_unique<luil::choice_group_element>(std::move(language)));
            language_row.controls_estimate = 254.0f;
            section.add(make_setting_row(context, std::move(language_row)));

            row_parts rescan { .owner = u8"settings-rescan", .label = tr(u8"settings.rescan") };
            rescan.description = tr(u8"settings.rescan_hint");
            rescan.controls.push_back(make_switch(u8"settings-rescan-switch", tr(u8"settings.rescan"), settings_switch::rescan_after_delete, settings.rescan_after_delete));
            rescan.controls_estimate = luil::check_switch_width;
            section.add(make_setting_row(context, std::move(rescan)));

            // 비울 것(고정하지 않은 항목)이 없으면 꺼진다. 툴팁이 꺼진 이유다.
            const std::size_t clearable { static_cast<std::size_t>(std::ranges::count_if(settings.recents, [](const recent_workspace& item) { return item.pinned == false; })) };
            row_parts recents { .owner = u8"settings-recents", .label = tr(u8"settings.recents"), .description = recents_description(settings) };
            auto clear {
                make_text_button(u8"settings-clear-recents", tr(u8"settings.clear"), luil::text_button_visual::normal, luil::codicons::icon_trash
                    , luil::make_message_action(settings_clear_recents_intent {})
                    , clearable > 0
                )
            };
            clear->set_tooltip(clearable > 0
                ? tr(u8"settings.clear_hint", { { u8"count", format_count(clearable) } })
                : std::u8string { tr(u8"settings.no_recents") }
            );
            recents.controls.push_back(std::move(clear));
            recents.controls_estimate = 140.0f;
            section.add(make_setting_row(context, std::move(recents)));

            // 설정 파일이 없으면(테스트처럼 경로 없이 띄운 때) 두 단추를 끈다.
            const bool has_file { state.settings_path.empty() == false };
            row_parts file { .owner = u8"settings-file", .label = tr(u8"settings.file") };
            file.description = has_file ? local_display_path(state.settings_path) : std::u8string { tr(u8"settings.no_save") };
            file.mono_description = has_file;
            auto open {
                make_text_button(u8"settings-open-location", tr(u8"settings.location"), luil::text_button_visual::normal, luil::codicons::icon_folder_opened
                    , luil::make_message_action(settings_open_location_intent {})
                    , has_file
                )
            };
            open->set_tooltip(tr(u8"settings.location_hint"));
            auto copy {
                make_text_button(u8"settings-copy-path", tr(u8"settings.copy"), luil::text_button_visual::normal, luil::codicons::icon_copy
                    , luil::make_message_action(settings_copy_path_intent {})
                    , has_file
                )
            };
            copy->set_tooltip(has_file ? tr(u8"settings.copy_hint", { { u8"path", state.settings_path } }) : std::u8string { tr(u8"settings.no_file") });
            file.controls.push_back(std::move(open));
            file.controls.push_back(std::move(copy));
            file.controls_estimate = 220.0f;
            section.add(make_setting_row(context, std::move(file)));
            return section.take();
        }

        [[nodiscard]] built_section make_display(const section_context& context)
        {
            const saved_settings& settings { context.state->settings };
            section_builder section { u8"settings-display", tr(u8"settings.display") };

            luil::choice_group_config theme {};
            // 고르는 항목의 id가 값이다(choice_group_element.cpp:28). 다른 선택 묶음과 겹치지 않게 앞에 이름을 붙인다.
            theme.owner = u8"settings-theme";
            theme.style = luil::choice_style::toggle;
            theme.items = {
                { .value = u8"settings-theme-system", .label = tr(u8"settings.system") }
                , { .value = u8"settings-theme-light", .label = tr(u8"settings.light") }
                , { .value = u8"settings-theme-dark", .label = tr(u8"settings.dark") }
            };
            // 명령줄 --theme로 띄웠으면 그 값이 화면의 테마다. 고르는 순간 그것이 풀린다(보기 ▸ 테마와 같다).
            const theme_choice shown { effective_theme(*context.state) };
            theme.selected = shown == theme_choice::light ? u8"settings-theme-light" : (shown == theme_choice::dark ? u8"settings-theme-dark" : u8"settings-theme-system");
            theme.select = [](const std::u8string& value)
            {
                const theme_choice choice { value == u8"settings-theme-light" ? theme_choice::light : (value == u8"settings-theme-dark" ? theme_choice::dark : theme_choice::system) };
                return luil::make_app_action(settings_theme_intent { choice });
            };
            theme.name = tr(u8"settings.theme");
            row_parts theme_row { .owner = u8"settings-theme-row", .label = tr(u8"settings.theme") };
            theme_row.controls.push_back(std::make_unique<luil::choice_group_element>(std::move(theme)));
            section.add(make_setting_row(context, std::move(theme_row)));

            luil::choice_group_config basis {};
            basis.owner = u8"settings-basis";
            basis.style = luil::choice_style::toggle;
            basis.items = {
                { .value = u8"settings-basis-allocated", .label = tr(u8"settings.allocated") }
                , { .value = u8"settings-basis-logical", .label = tr(u8"settings.logical") }
            };
            basis.selected = settings.basis == size_basis::logical ? u8"settings-basis-logical" : u8"settings-basis-allocated";
            basis.select = [](const std::u8string& value)
            {
                return luil::make_app_action(settings_basis_intent { value == u8"settings-basis-logical" ? size_basis::logical : size_basis::allocated });
            };
            basis.name = tr(u8"settings.basis");
            row_parts basis_row { .owner = u8"settings-basis-row", .label = tr(u8"settings.basis") };
            basis_row.description = tr(u8"settings.basis_hint");
            basis_row.controls.push_back(std::make_unique<luil::choice_group_element>(std::move(basis)));
            basis_row.controls_estimate = 170.0f;
            section.add(make_setting_row(context, std::move(basis_row)));

            row_parts hide { .owner = u8"settings-hide-protected", .label = tr(u8"settings.protect") };
            hide.description = tr(u8"settings.protect_hint");
            hide.controls.push_back(make_switch(u8"settings-hide-protected-switch", tr(u8"settings.protect"), settings_switch::hide_protected_rows, settings.hide_protected_rows));
            hide.controls_estimate = luil::check_switch_width;
            section.add(make_setting_row(context, std::move(hide)));
            return section.take();
        }

        [[nodiscard]] built_section make_judgment(const section_context& context)
        {
            const saved_settings& settings { context.state->settings };
            section_builder section { u8"settings-judgment", tr(u8"settings.classification") };

            row_parts medium { .owner = u8"settings-medium", .label = tr(u8"settings.medium") };
            medium.description = context.state->is_elevated
                ? tr(u8"settings.admin_hint")
                : tr(u8"settings.medium_hint")
            ;
            medium.controls.push_back(make_switch(u8"settings-medium-switch", tr(u8"settings.medium"), settings_switch::check_medium_by_default, settings.check_medium_by_default));
            medium.controls_estimate = luil::check_switch_width;
            section.add(make_setting_row(context, std::move(medium)));

            row_parts redownload { .owner = u8"settings-redownload", .label = tr(u8"settings.download") };
            redownload.description = context.state->is_elevated
                ? tr(u8"settings.admin_download_hint")
                : tr(u8"settings.download_hint")
            ;
            redownload.controls.push_back(make_switch(u8"settings-redownload-switch", tr(u8"settings.download"), settings_switch::check_redownload_by_default, settings.check_redownload_by_default));
            redownload.controls_estimate = luil::check_switch_width;
            section.add(make_setting_row(context, std::move(redownload)));
            return section.take();
        }

        [[nodiscard]] built_section make_rules(const section_context& context)
        {
            const rules_summary summary { summarize_rules(context.state->settings.user_rules) };
            section_builder section { u8"settings-rules", tr(u8"settings.rules") };

            const auto caption = [](const std::u8string_view name, const std::size_t off)
            {
                std::u8string text { name };
                if (off > 0)
                    text += tr(u8"settings.disabled", { { u8"n", format_count(off) } });
                return text;
            };
            const auto count_tooltip = [](const std::u8string_view name, const std::size_t count, const std::size_t off)
            {
                if (count == 0)
                    return tr(u8"settings.rule_empty", { { u8"name", name } });
                return tr(u8"settings.rule_count", { { u8"name", name }, { u8"total", format_count(count) }, { u8"on", format_count(count - off) } });
            };

            auto tiles { make_row(u8"settings-rules-summary", stats_gap) };
            tiles->set_access_name(tr(u8"settings.summary"));
            tiles->add_flexible(std::make_unique<summary_tile>(u8"settings-summary-conditions"
                , tr(u8"settings.count", { { u8"n", format_count(summary.conditions) } }), caption(tr(u8"settings.conditions"), summary.conditions_off)
                , count_tooltip(tr(u8"settings.conditions"), summary.conditions, summary.conditions_off)
                , luil::make_message_action(open_rules_intent { rules_tab::conditions, {} })
            ));
            tiles->add_flexible(std::make_unique<summary_tile>(u8"settings-summary-exclusions"
                , tr(u8"settings.count", { { u8"n", format_count(summary.exclusions) } }), caption(tr(u8"settings.exclusions"), summary.exclusions_off)
                , count_tooltip(tr(u8"settings.exclusions"), summary.exclusions, summary.exclusions_off)
                , luil::make_message_action(open_rules_intent { rules_tab::exclusions, {} })
            ));
            const std::size_t protected_count { summary.builtin - summary.builtin_switchable };
            tiles->add_flexible(std::make_unique<summary_tile>(u8"settings-summary-builtin"
                , tr(u8"settings.count", { { u8"n", format_count(summary.builtin) } }), caption(tr(u8"settings.builtin"), summary.builtin_off)
                , tr(u8"settings.builtin_hint", { { u8"total", format_count(summary.builtin) }, { u8"enabled", format_count(summary.builtin - summary.builtin_off) }, { u8"optional", format_count(summary.builtin_switchable) }, { u8"fixed", format_count(protected_count) } })
                , luil::make_message_action(open_rules_intent { rules_tab::builtin, {} })
            ));

            auto manage {
                make_text_button(u8"settings-manage-rules", tr(u8"settings.manage"), luil::text_button_visual::normal, luil::codicons::icon_law
                    , luil::make_message_action(settings_manage_rules_intent {})
                )
            };
            manage->set_tooltip(tr(u8"settings.manage_hint", { { u8"key", command_shortcut_text(command_ids::manage_rules) } }));

            auto row { make_row(u8"settings-rules-row", control_gap) };
            row->add(std::move(tiles), { .weight = 1.0f, .cross_length = stats_row_height - 8.0f });
            row->add_fit(std::move(manage));
            section.add({ std::move(row), stats_row_height });
            return section.take();
        }

        [[nodiscard]] built_section make_ai(const section_context& context)
        {
            section_builder section { u8"settings-ai", tr(u8"settings.ai"), true };
            // 다음 판의 자리다. 쓸 수 없는 칸(API 키·모델)은 늘어놓지 않고, 꺼진 드롭다운 하나로 무엇이 올지만 보인다.
            luil::dropdown_config dropdown {};
            dropdown.owner = u8"settings-ai-mode";
            dropdown.text = tr(u8"settings.off");
            auto element { std::make_unique<luil::dropdown_element>(std::move(dropdown)) };
            // 보조 기술 이름은 줄의 라벨이고 도움말은 꺼진 까닭(툴팁)이다. 값이 늘 있어 placeholder를 두지 않는다.
            element->set_access_name(tr(u8"settings.ask_ai"));
            element->set_enabled(false);
            element->set_tooltip(tr(u8"settings.future"));
            row_parts ai { .owner = u8"settings-ai-row", .label = tr(u8"settings.ask_ai") };
            ai.description = tr(u8"settings.ai_hint");
            ai.controls.push_back(dimmed(u8"settings-ai-mode-dim", std::move(element)));
            ai.control_widths.push_back(ai_dropdown_width);
            ai.controls_estimate = ai_dropdown_width;
            ai.disabled = true;
            section.add(make_setting_row(context, std::move(ai)));
            return section.take();
        }

        [[nodiscard]] built_section make_about(const section_context& context)
        {
            section_builder section { u8"settings-about", tr(u8"settings.about") };
            auto row { make_row(u8"settings-about-row", control_gap) };
            auto version { make_row(u8"settings-version", 4.0f) };
            version->add(make_app_icon(u8"settings-icon"), { .length = app_icon_size, .cross_length = app_icon_size });
            version->add(make_app_title(u8"settings-version-name", title_surface::dialog), { .length = app_title_width(app_title_height), .cross_length = app_title_height });
            version->add_fit(make_label(u8"settings-version-number", std::u8string { version_text.begin(), version_text.end() }, 12.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            version->add_fit(make_label(u8"settings-version-stack", u8"· luil · Skia", 12.0f, luil::label_color_role::dim));
            // 판정 방식은 도움말이 말한다. 설정을 닫고 도움말을 판정 방식 탭으로 연다(한 번에 모달 하나).
            //  - 줄을 따로 두지 않고 판 줄에 붙인다. 1280×800에서 모든 절이 한 번에 보이는 높이(design.md "설정")를 지킨다.
            version->add_gap(12.0f);
            auto judgment {
                make_text_button(u8"settings-open-judgment", tr(u8"settings.how"), luil::text_button_visual::link, 0
                    , luil::make_message_action(open_help_intent { help_tab::judgment, {} })
                )
            };
            judgment->set_tooltip(tr(u8"settings.how_hint"));
            version->add_fit(std::move(judgment));
            version->add_flexible_gap();
            row->add_flexible(std::move(version));

            auto controls { make_row(u8"settings-about-controls", button_gap) };
            auto logs {
                make_text_button(u8"settings-open-logs", tr(u8"settings.logs"), luil::text_button_visual::normal, luil::codicons::icon_folder_opened
                    , luil::make_message_action(settings_open_logs_intent {})
                    , context.state->settings_path.empty() == false
                )
            };
            logs->set_tooltip(tr(u8"settings.logs_hint"));
            controls->add_fit(std::move(logs));
            // 함께 배포할 제3자 고지 파일이 아직 없다. 자리만 두고 끈다(꺼진 이유는 툴팁).
            auto notices { make_text_button(u8"settings-third-party", tr(u8"settings.notices"), luil::text_button_visual::normal, luil::codicons::icon_link_external, {}, false) };
            notices->set_tooltip(std::u8string { dialog_not_ready_reason() });
            controls->add_fit(std::move(notices));
            row->add_fit(std::move(controls));
            section.add({ std::move(row), row_height_small });

            return section.take();
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_nav(const app_state& state, const std::array<float, settings_category_count>& tops, const float maximum)
        {
            luil::list_config list {};
            list.owner = u8"settings-nav";
            list.row_height = nav_row_height;
            list.items = {
                { .key = category_key(settings_category::general), .label = tr(u8"settings.general"), .icon = luil::codicons::icon_settings_gear }
                , { .key = category_key(settings_category::display), .label = tr(u8"settings.display"), .icon = luil::codicons::icon_eye }
                , { .key = category_key(settings_category::judgment), .label = tr(u8"settings.classification"), .icon = luil::codicons::icon_checklist }
                , { .key = category_key(settings_category::rules), .label = tr(u8"settings.rules"), .icon = luil::codicons::icon_law }
                , { .key = category_key(settings_category::ai), .label = tr(u8"settings.ai"), .icon = luil::codicons::icon_sparkle }
                , { .key = category_key(settings_category::about), .label = tr(u8"settings.about"), .icon = luil::codicons::icon_info }
            };
            list.selected = category_key(state.settings_view.category);
            list.select = [tops, maximum](const std::u8string& key)
            {
                std::size_t index { 0 };
                for (std::size_t candidate = 0; candidate < category_keys.size(); ++candidate)
                {
                    if (category_keys[candidate] == key)
                        index = candidate;
                }
                return luil::make_app_action(settings_category_intent { static_cast<settings_category>(index), tops[index], maximum });
            };
            auto element { std::make_unique<luil::list_element>(std::move(list)) };
            element->set_access_name(tr(u8"settings.categories"));

            // "AI 보조" 행 끝의 "다음 판" 배지다. luil 목록 행은 글 뒤에 배지를 둘 자리가 없어 같은 자리에 겹쳐 놓는다.
            const std::size_t ai_index { static_cast<std::size_t>(settings_category::ai) };
            auto layer { std::make_unique<luil::layer_element>(luil::ui_element_id { kind_layout, u8"settings-nav-layer" }) };
            layer->add(std::move(element));
            layer->add(soft_badge(u8"settings-nav-ai-badge", tr(u8"settings.badge")), {
                .horizontal = luil::layout_alignment::end
                , .vertical = luil::layout_alignment::start
                , .height = pill_badge::height() - 2.0f
                , .margin = { 0.0f, nav_row_height * static_cast<float>(ai_index) + (nav_row_height - pill_badge::height() + 2.0f) / 2.0f, 8.0f, 0.0f }
            });

            auto column { make_column(u8"settings-nav-column", 0.0f) };
            column->add(std::move(layer), nav_row_height * static_cast<float>(settings_category_count));
            column->add_flexible_gap();
            luil::label_config hint {};
            hint.text = tr(u8"settings.local");
            hint.font_size = 11.0f;
            hint.color = luil::label_color_role::dim;
            hint.wrap = true;
            hint.max_lines = 4;
            column->add(std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"settings-nav-hint" }, std::move(hint)), nav_hint_height);
            return column;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_footer()
        {
            auto row { make_row(u8"settings-footer", 6.0f, luil::edge_insets::symmetric(footer_padding_x, 0.0f)) };
            row->add(std::make_unique<glyph_mark>(u8"settings-footer-glyph", luil::codicons::icon_check, 14.0f
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.accent; }
            ), { .length = 14.0f, .cross_length = 16.0f });
            row->add_fit(make_label(u8"settings-footer-text", tr(u8"settings.save"), 11.0f, luil::label_color_role::dim));
            row->add_flexible_gap();
            // 보통 단추다 — 바꾼 값은 이미 저장됐고 확정할 것이 없다. 초점이 서 있으면 Enter도 닫는다.
            auto close { make_text_button(u8"settings-close", tr(u8"settings.close"), luil::text_button_visual::normal, 0, luil::make_message_action(close_settings_intent {})) };
            close->set_tooltip(tr(u8"settings.close_hint"));
            row->add_fit(std::move(close));

            luil::panel_config panel {};
            panel.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            panel.border_sides = { .top = true, .right = false, .bottom = false, .left = false };
            auto frame { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"settings-footer-panel" }, std::move(panel)) };
            frame->set_content(std::move(row));
            return frame;
        }
    }

    std::u8string settings_display_path(const std::u8string_view path, const std::u8string_view local_app_data)
    {
        // 대소문자·구분자 차이는 같은 폴더로 본다. 바로 뒤가 구분자여야 접두로 친다("Local2" 같은 이웃 폴더를 줄이지 않는다).
        if (local_app_data.empty() || path.size() <= local_app_data.size())
            return std::u8string { path };
        const auto lower = [](const char8_t value)
        {
            if (value == u8'/')
                return u8'\\';
            return value >= u8'A' && value <= u8'Z' ? static_cast<char8_t>(value - u8'A' + u8'a') : value;
        };
        std::u8string_view root { local_app_data };
        while (root.empty() == false && (root.back() == u8'\\' || root.back() == u8'/'))
            root.remove_suffix(1);
        for (std::size_t index = 0; index < root.size(); ++index)
        {
            if (lower(path[index]) != lower(root[index]))
                return std::u8string { path };
        }
        if (path[root.size()] != u8'\\' && path[root.size()] != u8'/')
            return std::u8string { path };
        return u8"%LOCALAPPDATA%" + std::u8string { path.substr(root.size()) };
    }

    std::u8string local_display_path(const std::u8string_view path)
    {
        // 환경 변수는 실행 중에 바뀌지 않는다. frame마다 읽지 않고 한 번만 읽는다.
        static const std::u8string local_app_data {
            []()
            {
                wchar_t* value { nullptr };
                std::size_t length { 0 };
                if (_wdupenv_s(&value, &length, L"LOCALAPPDATA") != 0 || value == nullptr)
                    return std::u8string {};
                std::u8string text { to_utf8(value) };
                std::free(value);
                return text;
            }()
        };
        return settings_display_path(path, local_app_data);
    }

    std::u8string recents_description(const saved_settings& settings)
    {
        const std::size_t total { settings.recents.size() };
        const std::size_t pinned { static_cast<std::size_t>(std::ranges::count_if(settings.recents, [](const recent_workspace& item) { return item.pinned; })) };
        if (total == 0)
            return tr(u8"settings.empty");
        std::u8string text { tr(u8"settings.recent_count", { { u8"n", format_count(total) } }) };
        if (pinned > 0)
            text += tr(u8"settings.pinned", { { u8"n", format_count(pinned) } });
        return text;
    }

    std::unique_ptr<luil::ui_element> build_settings_dialog(const app_state& state, const float width, const float height)
    {
        luil::modal_host_config config {};
        config.owner = u8"settings";
        config.name = tr(u8"settings.title");
        // 바꾼 값은 이미 저장됐다. 바깥 누름·Esc·닫기 단추가 모두 같은 닫기다.
        config.outside = luil::make_message_action(close_settings_intent {});
        config.dismiss = luil::make_message_action(close_settings_intent {});
        // 열릴 때 초점은 고른 범주에 선다(목록에 들어오면 고른 행).
        config.focus_entry = { luil::ui_element_kind::list, u8"settings-nav" };
        config.focus_return = dialog_focus_return(state, { kind_button, u8"tool-settings" });
        luil::panel_config surface {};
        surface.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
        surface.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        surface.corner_radius = 8.0f;
        surface.shadow = 0.4f;
        config.surface = std::move(surface);
        config.content_width = std::min(dialog_width, std::max(0.0f, width - screen_margin * 2.0f));
        config.content_height = std::min(dialog_height, std::max(0.0f, height - screen_margin * 2.0f));
        config.edge_margin = screen_margin;

        auto outer { make_column(u8"settings-outer", 0.0f) };
        luil::dialog_caption_config caption {};
        caption.owner = u8"settings-caption";
        caption.title = tr(u8"settings.title");
        caption.title_font_size = 13.0f;
        set_caption_glyph(caption, luil::codicons::icon_settings_gear);
        caption.close = luil::make_message_action(close_settings_intent {});
        // 머리 닫기 단추는 툴팁이 곧 접근 이름이다(luil dialog_caption). 이름은 동작만 말하고, Esc는 꼬리 "닫기"의 툴팁이 알린다.
        caption.close_tooltip = tr(u8"settings.close");
        const float caption_height { luil::dialog_caption_element::height_for(caption) };
        outer->add(std::make_unique<luil::dialog_caption_element>(std::move(caption)), caption_height);

        // 항목 열이다. 절 머리 자리(tops)는 범주를 누를 때와 손으로 흘릴 때 함께 쓴다.
        const bool has_error { state.settings_save_error.empty() == false };
        // 저장이 막힌 실행이다. 바꾸면 바로 저장하는 대화상자라 바꾼 값이 이 실행에만 남는다고 머리 아래에 둔다.
        const bool unsaved { settings_save_blocked(state.settings_issue) };
        if (unsaved)
            outer->add(make_warning_line(u8"settings-unsaved", std::u8string { settings_unsaved_text() }, { body_padding_x, 4.0f, body_padding_x, 4.0f }), warning_line_height);
        const float body_height {
            config.content_height - caption_height - footer_height - body_padding_top - body_padding_bottom
            - (has_error ? error_bar_height + error_bar_gap : 0.0f)
            - (unsaved ? warning_line_height : 0.0f)
        };
        const float items_width { config.content_width - body_padding_x * 2.0f - nav_width - column_gap - luil::scroll_area_bar_width };
        const section_context context { .state = &state, .items_width = items_width };
        std::array<built_section, settings_category_count> sections {
            make_general(context), make_display(context), make_judgment(context), make_rules(context), make_ai(context), make_about(context)
        };
        column_builder items { make_column(u8"settings-items", 0.0f) };
        std::array<float, settings_category_count> tops {};
        for (std::size_t index = 0; index < sections.size(); ++index)
        {
            if (index > 0)
            {
                items.gap(section_gap);
                items.add(section_rule(u8"settings-rule-" + std::u8string(1, static_cast<char8_t>(u8'0' + index))), section_rule_height);
                items.gap(section_gap);
            }
            tops[index] = items.height();
            items.add(std::move(sections[index].element), sections[index].height);
        }
        const float content_height { items.height() };
        const float maximum { std::max(0.0f, content_height - std::max(0.0f, body_height)) };

        luil::scroll_area_config scroll {};
        scroll.owner = u8"settings-scroll";
        scroll.content_height = content_height;
        // 도움말의 "설정 ▸ 판정 열기"로 열었으면 그 절의 자리로 흘려 그린다. 절 자리는 여기서만 재므로 driver는 표시만 들고,
        // 흘림·범주 누름이 오면 그 자리를 옮겨 받는다(dispatch_settings).
        const float revealed {
            state.settings_view.reveal.has_value()
                ? std::min(tops[static_cast<std::size_t>(*state.settings_view.reveal)], maximum)
                : state.settings_view.scroll
        };
        scroll.scroll_offset = revealed;
        scroll.scroll = [maximum, tops](const float delta) { return luil::make_app_action(settings_scroll_intent { delta, false, maximum, tops }); };
        scroll.scroll_to = [maximum, tops](const float offset) { return luil::make_app_action(settings_scroll_intent { offset, true, maximum, tops }); };
        scroll.edges = { .shadows = true };
        auto area { std::make_unique<luil::scroll_area_element>(std::move(scroll)) };
        area->set_content(items.take());
        area->set_access_name(tr(u8"settings.options"));

        luil::stack_config body_config {};
        body_config.direction = luil::stack_direction::row;
        body_config.spacing = column_gap;
        auto body_row { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"settings-body-row" }, body_config) };
        body_row->add(make_nav(state, tops, maximum), nav_width);
        body_row->add_flexible(std::move(area));

        auto body { make_column(u8"settings-body", 0.0f, luil::edge_insets { body_padding_x, body_padding_top, body_padding_x, body_padding_bottom }) };
        if (has_error)
        {
            // 저장하지 못했다. 바꾼 값은 화면에 그대로 있고 "다시 시도"가 같은 값을 다시 쓴다(design.md "설정 (SettingsV2)" 절).
            //  - 실패 까닭에는 설정 폴더 경로가 붙어 한 줄 제목의 끝이 잘린다. 막대 높이는 그대로 두고 툴팁이 전체 제목을 보인다.
            luil::info_bar_config bar {};
            bar.owner = u8"settings-save-error";
            bar.severity = luil::ui_severity::error;
            bar.title = tr(u8"driver.save_failed", { { u8"error", state.settings_save_error } });
            bar.action_label = tr(u8"settings.retry");
            bar.action = luil::make_message_action(settings_retry_save_intent {});
            const std::u8string full_title { bar.title };
            auto error_bar { std::make_unique<luil::info_bar_element>(std::move(bar)) };
            error_bar->set_tooltip(full_title);
            body->add(std::move(error_bar), error_bar_height);
            body->add_gap(error_bar_gap);
        }
        body->add_flexible(std::move(body_row));
        outer->add_flexible(std::move(body));
        outer->add(make_footer(), footer_height);

        // 대화상자 안의 키다. 창 명령 표와 맞는 키(F5, Ctrl+A …)는 여기서 삼킨다 — 대화상자가 떠 있는 동안 창 단축키가
        // 밖으로 새지 않는다. Esc는 흘려 modal_host가 닫기(dismiss)로 받는다.
        outer->set_key_handler([](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
        {
            if (event.key == luil::key_code::escape)
                return std::nullopt;
            if (luil::match_command(command_table(), event, luil::command_scope::window).has_value())
                return std::vector<luil::input_action> {};
            return std::nullopt;
        });

        auto host { std::make_unique<luil::modal_host_element>(std::move(config)) };
        host->set_content(std::move(outer));
        return host;
    }
}
