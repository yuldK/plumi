#include "presentation/views/settings_dialog.h"

#include "application/null_advisor.h"
#include "presentation/intents.h"
#include "presentation/views/view_parts.h"

#include "luil/ui/check_element.h"
#include "luil/ui/choice_group_element.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/modal_host_element.h"
#include "luil/ui/palette_scope_element.h"
#include "luil/ui/panel_element.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace wsc {
    namespace {
        // 대화상자의 치수다(논리 픽셀, Settings 시안).
        constexpr float dialog_width { 480.0f };
        constexpr float dialog_padding_x { 20.0f };
        constexpr float dialog_padding_y { 14.0f };
        constexpr float screen_margin { 16.0f };
        constexpr float section_title_height { 22.0f };
        constexpr float section_gap { 12.0f };
        // 절 사이 가름줄이다(Settings 시안). 위아래에 section_gap을 둔다.
        constexpr float section_rule_height { 1.0f };
        // 라벨 + 값 줄(테마, 크기 기준)의 라벨 칸 폭이다.
        constexpr float field_label_width { 96.0f };
        constexpr float field_row_height { 28.0f };
        constexpr float hint_height { 16.0f };
        constexpr float footer_height { 52.0f };
        constexpr float row_gap { 2.0f };
        constexpr float disabled_choice_width { 200.0f };
        // 판은 빌드가 project()의 VERSION을 WSC_VERSION으로 넘긴다.
        constexpr std::string_view version_text { WSC_VERSION };

        constexpr std::u8string_view theme_system { u8"system" };
        constexpr std::u8string_view theme_light { u8"light" };
        constexpr std::u8string_view theme_dark { u8"dark" };

        [[nodiscard]] std::u8string theme_value(const theme_choice theme)
        {
            switch (theme)
            {
            case theme_choice::light:
                return std::u8string { theme_light };
            case theme_choice::dark:
                return std::u8string { theme_dark };
            case theme_choice::system:
                break;
            }
            return std::u8string { theme_system };
        }

        [[nodiscard]] theme_choice theme_from(const std::u8string& value)
        {
            if (value == theme_light)
                return theme_choice::light;
            if (value == theme_dark)
                return theme_choice::dark;
            return theme_choice::system;
        }

        // 쌓은 높이를 함께 센다. modal_host는 내용 높이를 받아야 판을 세운다.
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

        [[nodiscard]] std::unique_ptr<luil::ui_element> section_title(std::u8string owner, std::u8string text)
        {
            return make_label(std::move(owner), std::move(text), 12.0f, luil::label_color_role::primary, luil::font_weight::bold);
        }

        // 절 사이의 1px 가름줄이다. 위 테두리만 있는 빈 panel로 긋는다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> section_rule(std::u8string owner)
        {
            luil::panel_config config {};
            config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            config.border_sides = { .top = true, .right = false, .bottom = false, .left = false };
            return std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, std::move(owner) }, std::move(config));
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> next_version_badge(std::u8string owner)
        {
            return std::make_unique<pill_badge>(std::move(owner), u8"다음 판에서"
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.soft_button_background; }
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            );
        }

        // 꺼진 가지를 옅게 그린다. 꺼진 라디오는 누르지 못할 뿐 글자는 평소 밝기라, 글자 역할을 비활성 색으로 돌린다.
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

        // 다음 판에서 쓸 AI 보조 선택지다. 누를 수 없는 라디오 행 + "다음 판에서" 배지다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> disabled_choice(std::u8string owner, std::u8string label)
        {
            auto row { make_row(owner + u8"-row", 8.0f) };
            luil::choice_group_config config {};
            config.owner = owner;
            config.style = luil::choice_style::radio;
            config.items = { { .value = owner, .label = std::move(label) } };
            config.name = u8"AI 보조";
            auto choice { std::make_unique<luil::choice_group_element>(std::move(config)) };
            choice->set_enabled(false);
            // 라디오 묶음은 제 폭을 답하지 않는다(add_fit이 0이 된다). 글 길이에 넉넉한 고정 폭을 준다.
            row->add(dimmed(owner + u8"-dim", std::move(choice)), { .length = disabled_choice_width, .cross_length = luil::choice_radio_row_height });
            row->add_fit(next_version_badge(owner + u8"-badge"));
            row->add_flexible_gap();
            return row;
        }
    }

    std::unique_ptr<luil::ui_element> build_settings_dialog(const app_state& state, const float width, const float height)
    {
        const saved_settings& draft { state.settings_draft };

        luil::modal_host_config config {};
        config.owner = u8"settings";
        config.name = u8"설정";
        config.outside = luil::make_message_action(close_settings_intent { false });
        config.dismiss = luil::make_message_action(close_settings_intent { false });
        config.focus_entry = { luil::ui_element_kind::check, u8"settings-medium" };
        config.focus_return = { kind_button, u8"tool-settings" };
        luil::panel_config surface {};
        surface.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
        surface.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        surface.corner_radius = 8.0f;
        surface.shadow = 0.4f;
        config.surface = std::move(surface);
        config.content_width = std::min(dialog_width, std::max(0.0f, width - screen_margin * 2.0f));
        config.edge_margin = screen_margin;

        auto outer { make_column(u8"settings-outer", 0.0f) };
        luil::dialog_caption_config caption {};
        caption.owner = u8"settings-caption";
        caption.title = u8"설정";
        caption.close = luil::make_message_action(close_settings_intent { false });
        caption.close_tooltip = u8"닫기";
        const float caption_height { luil::dialog_caption_element::height_for(caption) };
        outer->add(std::make_unique<luil::dialog_caption_element>(std::move(caption)), caption_height);

        column_builder body { make_column(u8"settings-body", 0.0f, luil::edge_insets::symmetric(dialog_padding_x, dialog_padding_y)) };

        // 표시
        body.add(section_title(u8"settings-display-title", u8"표시"), section_title_height);
        luil::choice_group_config theme {};
        theme.owner = u8"settings-theme";
        theme.style = luil::choice_style::toggle;
        theme.items = {
            { .value = std::u8string { theme_system }, .label = u8"시스템" }
            , { .value = std::u8string { theme_light }, .label = u8"밝게" }
            , { .value = std::u8string { theme_dark }, .label = u8"어둡게" }
        };
        theme.selected = theme_value(draft.theme);
        theme.select = [](const std::u8string& value) { return luil::make_app_action(settings_theme_intent { theme_from(value) }); };
        theme.name = u8"테마";
        const float theme_height { luil::choice_group_element::height_for(theme) };
        auto theme_row { make_row(u8"settings-theme-row", 0.0f) };
        theme_row->add(make_label(u8"settings-theme-label", u8"테마", 12.0f), field_label_width);
        theme_row->add_fit(std::make_unique<luil::choice_group_element>(std::move(theme)));
        theme_row->add_flexible_gap();
        body.add(std::move(theme_row), std::max(theme_height, field_row_height));
        // 크기 기준은 보기 ▸ 크기 기준에서 바꾼다. v0.2 설정 화면이 서기 전까지 이 대화상자는 지금 값과 자리만 보인다.
        auto size_row { make_row(u8"settings-size-row", 8.0f) };
        size_row->add(make_label(u8"settings-size-label", u8"크기 기준", 12.0f, luil::label_color_role::dim), field_label_width - 8.0f);
        size_row->add_fit(make_label(u8"settings-size-value", draft.basis == size_basis::logical ? u8"논리 크기" : u8"할당 크기", 12.0f, luil::label_color_role::dim));
        size_row->add_fit(make_label(u8"settings-size-hint", u8"보기 ▸ 크기 기준에서 바꿉니다", 11.0f, luil::label_color_role::dim));
        size_row->add_flexible_gap();
        body.add(std::move(size_row), field_row_height);
        body.gap(section_gap);
        body.add(section_rule(u8"settings-rule-display"), section_rule_height);
        body.gap(section_gap);

        // 판정
        body.add(section_title(u8"settings-judgment-title", u8"판정"), section_title_height);
        luil::check_config medium {};
        medium.owner = u8"settings-medium";
        medium.label = u8"중간(M) 항목도 기본으로 고르기";
        medium.checked = draft.check_medium_by_default;
        medium.toggle = luil::make_message_action(settings_toggle_medium_intent {});
        body.add(std::make_unique<luil::check_element>(std::move(medium)), luil::check_row_height);
        body.gap(row_gap);
        luil::check_config redownload {};
        redownload.owner = u8"settings-redownload";
        redownload.label = u8"다시 받아야 하는(R2) 항목도 기본으로 고르기";
        redownload.checked = draft.check_redownload_by_default;
        redownload.toggle = luil::make_message_action(settings_toggle_redownload_intent {});
        body.add(std::make_unique<luil::check_element>(std::move(redownload)), luil::check_row_height);
        body.add(make_label(u8"settings-judgment-hint", u8"바꾸면 지금 결과를 다시 판정합니다. 손으로 바꾼 체크는 그대로 둡니다.", 11.0f, luil::label_color_role::dim), hint_height);
        body.gap(section_gap);
        body.add(section_rule(u8"settings-rule-judgment"), section_rule_height);
        body.gap(section_gap);

        // AI 보조: 자리만 둔다(spec 7.5). "사용 안 함"만 고를 수 있다.
        const null_advisor advisor {};
        body.add(section_title(u8"settings-ai-title", u8"AI 보조"), section_title_height);
        luil::choice_group_config ai {};
        ai.owner = u8"settings-ai";
        ai.style = luil::choice_style::radio;
        ai.items = { { .value = u8"none", .label = std::u8string { advisor.name() } } };
        // 고를 것이 하나뿐이라 누름이 바꿀 것이 없다. select를 비워 둔다.
        ai.selected = u8"none";
        ai.name = u8"AI 보조";
        const float ai_height { luil::choice_group_element::height_for(ai) };
        body.add(std::make_unique<luil::choice_group_element>(std::move(ai)), ai_height);
        body.add(disabled_choice(u8"settings-ai-claude", u8"Anthropic API 키"), luil::choice_radio_row_height);
        body.add(disabled_choice(u8"settings-ai-cli", u8"Claude Code CLI"), luil::choice_radio_row_height);
        luil::label_config ai_hint {};
        ai_hint.text = u8"AI에는 폴더 이름·크기·마커 파일 이름만 보냅니다. AI 판정은 제안일 뿐 자동으로 고르거나 지우지 않습니다.";
        ai_hint.font_size = 11.0f;
        ai_hint.color = luil::label_color_role::dim;
        ai_hint.wrap = true;
        ai_hint.max_lines = 2;
        body.add(std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"settings-ai-hint" }, std::move(ai_hint)), hint_height * 2.0f);
        body.gap(section_gap);
        body.add(section_rule(u8"settings-rule-ai"), section_rule_height);
        body.gap(section_gap);

        // 정보
        body.add(section_title(u8"settings-about-title", u8"정보"), section_title_height);
        body.add(make_label(u8"settings-version", u8"판 " + std::u8string { version_text.begin(), version_text.end() }, 12.0f), 18.0f);
        body.add(make_label(u8"settings-about-hint", u8"설정은 설정 파일에 저장합니다.", 11.0f, luil::label_color_role::dim), hint_height);

        const float body_height { body.height() + dialog_padding_y * 2.0f };
        outer->add(body.take(), body_height);

        auto footer { make_row(u8"settings-footer", 8.0f, luil::edge_insets::symmetric(dialog_padding_x, 10.0f)) };
        footer->add_flexible_gap();
        footer->add_fit(make_text_button(u8"settings-cancel", u8"취소", luil::text_button_visual::normal, 0, luil::make_message_action(close_settings_intent { false })));
        footer->add_fit(make_text_button(u8"settings-save", u8"저장", luil::text_button_visual::accent, 0
            , luil::make_message_action(close_settings_intent { true })
            , true
            , true
        ));
        luil::panel_config footer_panel {};
        footer_panel.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        footer_panel.border_sides = { .top = true, .right = false, .bottom = false, .left = false };
        auto footer_frame { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"settings-footer-panel" }, std::move(footer_panel)) };
        footer_frame->set_content(std::move(footer));
        outer->add(std::move(footer_frame), footer_height);

        config.content_height = std::min(caption_height + body_height + footer_height, std::max(0.0f, height - screen_margin * 2.0f));
        auto host { std::make_unique<luil::modal_host_element>(std::move(config)) };
        host->set_content(std::move(outer));
        return host;
    }
}
