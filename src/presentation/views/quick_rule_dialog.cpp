#include "presentation/views/quick_rule_dialog.h"

#include "domain/size_format.h"
#include "domain/user_rules.h"
#include "domain/text_catalog.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/quick_rule.h"
#include "presentation/views/view_parts.h"

#include "luil/app/menu_popup.h"
#include "luil/generated/codicons.h"
#include "luil/ui/check_element.h"
#include "luil/ui/choice_group_element.h"
#include "luil/ui/commands.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/dropdown_element.h"
#include "luil/ui/message_box.h"
#include "luil/ui/modal_host_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/text_area_element.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace wsc {
    namespace {
        // 치수는 시안(docs/design/generator/quick_rule.py)을 따른다. 논리 픽셀이다.
        constexpr float dialog_width { 468.0f };
        constexpr float screen_margin { 16.0f };
        constexpr float body_padding_x { 20.0f };
        constexpr float body_padding_top { 14.0f };
        constexpr float body_padding_bottom { 16.0f };
        constexpr float body_gap { 10.0f };
        constexpr float target_height { 52.0f };
        constexpr float target_padding_x { 10.0f };
        constexpr float target_padding_y { 8.0f };
        constexpr float group_label_height { 16.0f };
        constexpr float option_height { 24.0f };
        constexpr float option_indent { 22.0f };
        constexpr float chip_height { 18.0f };
        constexpr float chip_padding_x { 6.0f };
        constexpr float chip_max_width { 200.0f };
        constexpr float custom_gap { 2.0f };
        constexpr float kind_width { 112.0f };
        constexpr float field_label_width { 64.0f };
        constexpr float field_gap { 8.0f };
        constexpr float field_height { 28.0f };
        constexpr float hint_gap { 3.0f };
        constexpr float hint_height { 16.0f };
        constexpr float note_height { 50.0f };
        constexpr float preview_height { 32.0f };
        constexpr float notice_padding { 8.0f };
        constexpr float notice_title_height { 18.0f };
        constexpr float notice_body_height { 32.0f };
        constexpr float footer_height { 52.0f };
        constexpr float footer_padding_x { 16.0f };

        // 쌓은 높이를 함께 센다. modal_host는 내용 높이를 받아야 한다.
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

        struct sized_element
        {
            std::unique_ptr<luil::ui_element> element {};
            float height { 0.0f };
        };

        [[nodiscard]] theme_color secondary_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; };
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> hint_label(std::u8string owner, std::u8string text, const bool warning = false)
        {
            if (warning)
            {
                return std::make_unique<colored_text>(luil::ui_element_id { kind_label, std::move(owner) }, std::move(text), 11.0f, luil::text_align::start
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
                );
            }
            return make_label(std::move(owner), std::move(text), 11.0f, luil::label_color_role::dim);
        }

        // 둥근 모서리 상자다. 바탕은 창 바탕(대상 상자·미리 보기 줄)이나 주의 옅은 색(안내 상자)이다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> boxed(std::u8string owner, std::unique_ptr<luil::ui_element> content, const bool border, const bool warning)
        {
            luil::panel_config config {};
            if (warning)
                config.background = [](const luil::ui_color_palette& palette) { return luil::with_alpha(palette.warning_accent, 0.12f); };
            else
                config.background = [](const luil::ui_color_palette& palette) { return palette.window_background; };
            if (border)
                config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            config.corner_radius = 4.0f;
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, std::move(owner) }, std::move(config)) };
            panel->set_content(std::move(content));
            return panel;
        }

        // 라벨 열(64) + 칸이다. hint가 있으면 칸 아래 3에 한 줄을 둔다.
        [[nodiscard]] sized_element field_row(const std::u8string& owner, std::u8string label, std::unique_ptr<luil::ui_element> control, const float control_height, std::unique_ptr<luil::ui_element> hint)
        {
            auto column { make_column(owner + u8"-field", 0.0f) };
            auto row { make_row(owner + u8"-row", field_gap) };
            if (label.empty())
                row->add_gap(field_label_width);
            else
                row->add(make_label(owner + u8"-label", std::move(label), 12.0f, luil::label_color_role::dim), { .length = field_label_width, .cross_length = field_height });
            row->add_flexible(std::move(control));
            const float row_height { std::max(control_height, field_height) };
            column->add(std::move(row), row_height);
            float height { row_height };
            if (hint != nullptr)
            {
                column->add_gap(hint_gap);
                auto hint_row { make_row(owner + u8"-hint-row", 0.0f) };
                hint_row->add_gap(field_label_width + field_gap);
                hint_row->add_flexible(std::move(hint));
                column->add(std::move(hint_row), hint_height);
                height += hint_gap + hint_height;
            }
            return { std::move(column), height };
        }

        void add_field(column_builder& body, sized_element field)
        {
            body.add(std::move(field.element), field.height);
        }

        [[nodiscard]] std::u8string pattern_placeholder(const user_match_kind kind)
        {
            switch (kind)
            {
            case user_match_kind::folder_name:
                return tr(u8"quick.form.example_folder");
            case user_match_kind::file_name:
                return tr(u8"quick.form.example_file");
            case user_match_kind::relative_path:
                return tr(u8"quick.form.example_path");
            case user_match_kind::contains_file:
                return tr(u8"quick.form.example_contains");
            }
            return {};
        }

        // 대상 상자다: 폴더 아이콘, 작업 영역 기준 경로(고정폭)와 사실 한 줄, 예외 쪽이면 지금 판정 배지.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_target(const quick_rule_state& quick)
        {
            auto row { make_row(u8"quick-target-row", 8.0f, luil::edge_insets::symmetric(target_padding_x, target_padding_y)) };
            row->add(std::make_unique<glyph_mark>(u8"quick-target-glyph", quick.directory ? luil::codicons::icon_folder : luil::codicons::icon_file, 16.0f, secondary_color())
                , { .length = 16.0f, .cross_length = 16.0f }
            );
            auto text { make_column(u8"quick-target-text", 0.0f) };
            // 길면 가운데를 줄여 대상 폴더 이름(끝)을 남긴다. 툴팁은 절대 경로, 보조 기술 이름은 상대 경로 전체다.
            auto path {
                std::make_unique<mono_text>(u8"quick-target-path", quick.relative, 12.0f
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.primary_foreground; }
                    , luil::text_elide::middle
                )
            };
            path->set_tooltip(quick.absolute);
            text->add(std::move(path), 18.0f);
            text->add(make_label(u8"quick-target-facts", quick.facts, 11.0f, luil::label_color_role::dim), 16.0f);
            row->add_flexible(std::move(text));
            if (quick.kind == quick_rule_kind::exclusion && quick.verdict_rule.empty() == false)
            {
                // 예외는 지금 판정을 배지로 보인다. 무엇을 지우지 않게 되는지가 이 대화상자의 요점이다.
                auto badges { make_row(u8"quick-target-badges", 4.0f) };
                if (quick.target_state == quick_rule_target_state::protected_)
                    badges->add_fit(make_neutral_badge(u8"quick-target-class", tr(u8"quick.form.protection")));
                else
                {
                    badges->add_fit(make_neutral_badge(u8"quick-target-class", quick.verdict_class + u8" " + std::u8string { confidence_letter(quick.verdict_grade) }));
                    badges->add_fit(make_cost_badge(u8"quick-target-cost", quick.verdict_cost));
                }
                auto badge_column { make_column(u8"quick-target-badge-column", 0.0f) };
                badge_column->add_flexible_gap();
                badge_column->add(std::move(badges), pill_badge::height());
                badge_column->add_flexible_gap();
                row->add_fit(std::move(badge_column));
            }
            return boxed(u8"quick-target", std::move(row), true, false);
        }

        // 선택지 한 줄이다: 라디오 + 글, 패턴 칩, 오른쪽 개수.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_option(const std::u8string& owner, std::u8string label, const bool selected, const quick_rule_choice choice, const std::u8string& pattern, std::u8string count, const bool enabled = true)
        {
            auto row { make_row(owner + u8"-row", 8.0f) };
            luil::check_config config {};
            config.owner = owner;
            config.style = luil::check_style::radio;
            config.label = std::move(label);
            config.checked = selected;
            config.toggle = luil::make_message_action(quick_rule_choice_intent { choice });
            auto check { std::make_unique<luil::check_element>(std::move(config)) };
            // luil은 누름이 있으면 지을 때 손 모양을 건다. 끌 때는 커서도 함께 되돌린다.
            check->set_enabled(enabled);
            check->set_cursor(button_cursor(enabled));
            row->add_fit(std::move(check));
            if (pattern.empty() == false)
            {
                // 칩 폭은 담을 때 정한다(panel은 원하는 크기를 답하지 않는다). 긴 상대 경로는 가운데를 줄이고 툴팁이 전체 패턴이다.
                const float chip_width { std::min(mono_text_width(pattern, 11.0f), chip_max_width) + chip_padding_x * 2.0f };
                auto chip_row { make_row(owner + u8"-chip-row", 0.0f, luil::edge_insets::symmetric(chip_padding_x, 0.0f)) };
                auto chip_text { std::make_unique<mono_text>(owner + u8"-pattern", pattern, 11.0f, secondary_color(), luil::text_elide::middle) };
                chip_text->set_tooltip(pattern);
                chip_row->add_flexible(std::move(chip_text));
                luil::panel_config chip {};
                chip.background = [](const luil::ui_color_palette& palette) { return palette.input_background; };
                chip.corner_radius = 3.0f;
                auto chip_panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, owner + u8"-chip" }, std::move(chip)) };
                chip_panel->set_content(std::move(chip_row));
                auto chip_column { make_column(owner + u8"-chip-column", 0.0f) };
                chip_column->add_flexible_gap();
                chip_column->add(std::move(chip_panel), chip_height);
                chip_column->add_flexible_gap();
                row->add(std::move(chip_column), { .length = chip_width });
            }
            row->add_flexible_gap();
            if (count.empty() == false)
                row->add_fit(make_label(owner + u8"-count", std::move(count), 11.0f, luil::label_color_role::dim));
            return row;
        }

        // 수는 미리 보기 작업 스레드가 센다. 다 셀 때까지 "세는 중…"이다.
        [[nodiscard]] std::u8string option_count(const std::u8string_view kind, const std::size_t count, const bool ready)
        {
            return std::u8string { kind } + u8" · " + (ready ? tr(u8"quick.form.option_count", { { u8"count", format_count(count) } }) : std::u8string { tr(u8"quick.form.counting_short") });
        }

        void add_options(column_builder& body, const quick_rule_state& quick)
        {
            const bool artifact { quick.kind == quick_rule_kind::artifact };
            body.add(make_label(u8"quick-choice-label", artifact ? tr(u8"quick.form.what_match") : tr(u8"quick.form.what_keep"), 11.0f, luil::label_color_role::dim), group_label_height);
            body.gap(body_gap - 4.0f);
            // 작업 영역 밖 대상이면 산출물의 "이 폴더만"은 어디에도 맞지 않는다. 끄고 까닭을 개수 자리에 적는다.
            const bool outside { quick_rule_outside(quick) };
            body.add(make_option(u8"quick-this", tr(u8"quick.form.this_folder"), quick.choice == quick_rule_choice::this_folder, quick_rule_choice::this_folder, quick.relative
                    , outside ? std::u8string { tr(u8"quick.form.only_workspace") } : option_count(tr(u8"quick.form.relative_path"), quick.this_count, quick.counts_ready)
                    , outside == false
                ), option_height
            );
            const user_match_kind same_kind { artifact && quick.directory == false ? user_match_kind::file_name : user_match_kind::folder_name };
            body.add(make_option(u8"quick-same", tr(u8"quick.form.same_name"), quick.choice == quick_rule_choice::same_name, quick_rule_choice::same_name, quick.leaf
                    , option_count(user_match_kind_name(same_kind), quick.same_count, quick.counts_ready)
                ), option_height
            );
            if (artifact == false)
                return;
            const bool custom { quick.choice == quick_rule_choice::custom };
            body.add(make_option(u8"quick-custom", tr(u8"quick.form.custom"), custom, quick_rule_choice::custom, {}, {}), option_height);
            body.gap(custom_gap);

            // 직접 입력 줄: 맞출 것 드롭다운(112) + 패턴 칸. 직접 입력을 고르지 않았으면 꺼진 채 보인다(시안).
            auto line { make_row(u8"quick-custom-line", 6.0f) };
            line->add_gap(option_indent - 6.0f);
            luil::dropdown_config kind {};
            kind.owner = u8"quick-kind";
            kind.text = std::u8string { user_match_kind_name(quick.custom_kind) };
            kind.open = quick.kind_open;
            kind.set_open = [](const bool open) { return luil::make_app_action(quick_rule_kind_open_intent { open }); };
            auto dropdown { std::make_unique<luil::dropdown_element>(std::move(kind)) };
            // 보조 기술 이름은 라벨이다. 값이 늘 있어 placeholder를 두지 않는다 — 두면 luil이 그 글을 도움말로 한 번 더 읽는다.
            dropdown->set_access_name(tr(u8"quick.form.match"));
            dropdown->set_enabled(custom);
            dropdown->set_cursor(button_cursor(custom));
            line->add(std::move(dropdown), { .length = kind_width, .cross_length = luil::dropdown_height });

            const std::u8string error { custom ? quick_rule_error(quick) : std::u8string {} };
            luil::text_input_config config {};
            config.placeholder = pattern_placeholder(quick.custom_kind);
            config.invalid = error.empty() == false;
            config.error = error;
            const std::optional<luil::text_composition_event> mine {
                quick.composition.has_value() && quick.composition->target == target_quick_pattern ? quick.composition : std::nullopt
            };
            auto pattern {
                std::make_unique<luil::text_input_element>(luil::ui_element_id { kind_quick_pattern, std::u8string { quick_pattern_owner } }
                    , luil::make_text_input_view(quick.pattern, mine, target_quick_pattern), std::move(config)
                )
            };
            pattern->set_access_name(tr(u8"quick.form.pattern"));
            pattern->set_enabled(custom);
            line->add_flexible(std::move(pattern));
            body.add(std::move(line), field_height + (error.empty() ? 0.0f : luil::text_input_error_height));
            // 거의 모든 곳에 맞는 패턴이면 칸 아래에 주의 한 줄을 둔다(규칙·예외 관리와 같은 문턱). 저장은 막지 않는다.
            if (const std::u8string broad { quick_rule_broad_warning(quick) }; broad.empty() == false)
            {
                body.gap(hint_gap);
                auto hint_row { make_row(u8"quick-pattern-hint-row", 0.0f) };
                // 패턴 칸의 왼쪽 끝에 맞춘다(들여쓰기 + 드롭다운 + 줄 간격 6).
                hint_row->add_gap(option_indent + kind_width + 6.0f);
                hint_row->add_flexible(hint_label(u8"quick-pattern-hint", broad, true));
                body.add(std::move(hint_row), hint_height);
            }
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_toggles(std::u8string owner, std::u8string name, std::vector<luil::choice_item> items, std::u8string selected, std::function<luil::input_action(const std::u8string&)> select, const bool fill)
        {
            luil::choice_group_config config {};
            config.owner = owner;
            config.style = luil::choice_style::toggle;
            if (fill)
                config.width = luil::choice_width::fill;
            config.items = std::move(items);
            config.selected = std::move(selected);
            config.select = std::move(select);
            config.name = std::move(name);
            auto element { std::make_unique<luil::choice_group_element>(std::move(config)) };
            if (fill)
                return element;
            auto row { make_row(owner + u8"-box", 0.0f) };
            row->add_fit(std::move(element));
            row->add_flexible_gap();
            return row;
        }

        [[nodiscard]] sized_element scope_field(const quick_rule_state& quick)
        {
            auto scope {
                make_toggles(u8"quick-scope", tr(u8"quick.form.scope")
                    , { { .value = u8"all", .label = tr(u8"quick.form.all_workspaces") }, { .value = u8"this", .label = tr(u8"quick.form.this_workspace") } }
                    , quick.this_workspace ? u8"this" : u8"all"
                    , [](const std::u8string& value) { return luil::make_app_action(quick_rule_scope_intent { value == u8"this" }); }
                    , true
                )
            };
            if (quick_rule_outside(quick))
            {
                // 연 폴더 자신은 작업 영역이 아니다. "이 작업 영역"으로 묶을 곳이 없다.
                disable_choice_group(*scope);
                return field_row(u8"quick-scope", tr(u8"quick.form.scope"), std::move(scope), luil::choice_toggle_height
                    , hint_label(u8"quick-scope-hint", tr(u8"quick.form.all_only"))
                );
            }
            if (quick.scope_locked)
            {
                // 작업 영역 루트 자신·작업 영역을 품은 폴더다. 경로가 연 폴더 기준이라 범위를 연 폴더에 묶어 둔다(exclusion_scope_locked).
                disable_choice_group(*scope);
                return field_row(u8"quick-scope", tr(u8"quick.form.scope"), std::move(scope), luil::choice_toggle_height
                    , make_path_hint(u8"quick-scope-hint", tr(u8"quick.form.opened_root"), quick.workspace)
                );
            }
            // 경로는 길면 가운데를 줄여 작업 영역 이름을 남긴다(make_path_hint).
            return field_row(u8"quick-scope", tr(u8"quick.form.scope"), std::move(scope), luil::choice_toggle_height, make_path_hint(u8"quick-scope-hint", tr(u8"quick.form.workspace_root"), quick.workspace));
        }

        void add_artifact_fields(column_builder& body, const app_state& state, const quick_rule_state& quick)
        {
            luil::text_input_config name {};
            // 비우면 표·근거에 패턴이 보인다(user_artifact_rule::name).
            name.placeholder = tr(u8"quick.form.default_name");
            const std::optional<luil::text_composition_event> mine {
                quick.composition.has_value() && quick.composition->target == target_quick_name ? quick.composition : std::nullopt
            };
            auto name_field {
                std::make_unique<luil::text_input_element>(luil::ui_element_id { kind_quick_name, std::u8string { quick_name_owner } }
                    , luil::make_text_input_view(quick.name, mine, target_quick_name), std::move(name)
                )
            };
            name_field->set_access_name(tr(u8"quick.form.condition_name"));
            add_field(body, field_row(u8"quick-name", tr(u8"quick.form.name"), std::move(name_field), field_height, nullptr));

            body.gap(body_gap);
            auto grade {
                make_toggles(u8"quick-grade", tr(u8"quick.form.grade")
                    , { { .value = u8"C", .label = tr(u8"quick.form.certain") }, { .value = u8"H", .label = tr(u8"quick.form.candidate") }, { .value = u8"M", .label = tr(u8"quick.form.review") } }
                    , quick.grade == confidence::certain ? u8"C" : (quick.grade == confidence::medium ? u8"M" : u8"H")
                    , [](const std::u8string& value)
                    {
                        const confidence next { value == u8"C" ? confidence::certain : (value == u8"M" ? confidence::medium : confidence::high) };
                        return luil::make_app_action(quick_rule_grade_intent { next });
                    }
                    , false
                )
            };
            add_field(body, field_row(u8"quick-grade", tr(u8"quick.form.grade"), std::move(grade), luil::choice_toggle_height, nullptr));

            body.gap(body_gap);
            auto cost {
                make_toggles(u8"quick-cost", tr(u8"quick.form.regeneration_cost")
                    , { { .value = u8"R0", .label = tr(u8"quick.form.instant") }, { .value = u8"R1", .label = tr(u8"quick.form.rebuild") }, { .value = u8"R2", .label = tr(u8"quick.form.download") } }
                    , quick.cost == regen_cost::r0_instant ? u8"R0" : (quick.cost == regen_cost::r2_redownload ? u8"R2" : u8"R1")
                    , [](const std::u8string& value)
                    {
                        const regen_cost next { value == u8"R0" ? regen_cost::r0_instant : (value == u8"R2" ? regen_cost::r2_redownload : regen_cost::r1_rebuild) };
                        return luil::make_app_action(quick_rule_cost_intent { next });
                    }
                    , false
                )
            };
            // 다시 받기(R2)는 설정 ▸ 판정이 꺼져 있으면 처음부터 체크되지 않는다. 고르는 순간 주의 힌트를 보인다(design.md).
            const bool redownload { quick.cost == regen_cost::r2_redownload };
            add_field(body, field_row(u8"quick-cost", tr(u8"quick.form.cost"), std::move(cost), luil::choice_toggle_height
                , redownload
                    ? hint_label(u8"quick-cost-hint", state.settings.check_redownload_by_default
                        ? tr(u8"quick.form.takes_time")
                        : tr(u8"quick.form.enable_download"), true)
                    : nullptr
            ));

            body.gap(body_gap);
            add_field(body, scope_field(quick));

            body.gap(body_gap - 4.0f);
            luil::check_config checked {};
            checked.owner = u8"quick-default-checked";
            checked.label = tr(u8"quick.form.checked");
            checked.checked = quick.default_checked;
            checked.toggle = luil::make_message_action(quick_rule_default_checked_intent { quick.default_checked == false });
            add_field(body, field_row(u8"quick-default", u8"", std::make_unique<luil::check_element>(std::move(checked)), luil::check_row_height, nullptr));
        }

        // 안내 상자의 굵은 줄이다. "<후보>는 이 폴더를 남기고 나눠 지웁니다"처럼 경로로 시작하면 경로만 가운데를 줄인다.
        //  - 한 줄 글 하나로 그리면 끝이 잘려 후보 폴더 이름과 뒤 문장이 함께 사라졌다. 경로를 줄여 이름(끝)과 문장을 남긴다.
        //  - 문장 쪽은 줄지 않는다. 대화상자 폭은 468로 고정이고(창의 최소 폭 960) 경로를 notice_path_minimum까지 줄이면
        //    시스템 글자 크기 약 180%까지는 문장이 들어간다(줄 폭 384, 12px 문장 약 184 × 글자 크기 + 48). 그보다 크면 문장 끝이
        //    줄 오른쪽 밖으로 넘친다(Windows 글자 크기는 225%까지다). 문장도 줄게 두면 모자란 폭을 경로와 나눠 가져 문장 끝이 잘린다.
        //  - 보조 기술에는 한 문장으로 읽히고(access_leaf), 툴팁이 전체 글이다. 높이는 그대로 한 줄이다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_notice_title(const quick_rule_notice& notice)
        {
            constexpr float notice_path_minimum { 48.0f };
            const bool split { notice.title_path.empty() == false && notice.title.starts_with(notice.title_path) };
            if (split == false)
                return make_label(u8"quick-notice-title", notice.title, 12.0f, luil::label_color_role::primary, luil::font_weight::semibold);

            auto row { make_row(u8"quick-notice-title-row", 0.0f) };
            row->add(make_path_label(u8"quick-notice-title-path", notice.title_path, 12.0f, luil::label_color_role::primary, luil::font_weight::semibold)
                , { .minimum = notice_path_minimum, .fit = true, .shrink = true }
            );
            row->add_fit(make_label(u8"quick-notice-title-tail", notice.title.substr(notice.title_path.size()), 12.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            row->add_flexible_gap();
            auto title { std::make_unique<access_leaf>(luil::ui_element_id { kind_label, u8"quick-notice-title" }, luil::access_role::static_text, notice.title, std::move(row)) };
            title->set_tooltip(notice.title);
            return title;
        }

        void add_exclusion_fields(column_builder& body, const quick_rule_state& quick)
        {
            add_field(body, scope_field(quick));

            body.gap(body_gap);
            luil::text_area_config note {};
            note.placeholder = tr(u8"quick.form.note_example");
            const std::optional<luil::text_composition_event> mine {
                quick.composition.has_value() && quick.composition->target == target_quick_note ? quick.composition : std::nullopt
            };
            auto area {
                std::make_unique<luil::text_area_element>(luil::ui_element_id { kind_quick_note, std::u8string { quick_note_owner } }
                    , luil::make_text_input_view(quick.note, mine, target_quick_note), std::move(note)
                )
            };
            area->set_access_name(tr(u8"quick.form.note"));
            add_field(body, field_row(u8"quick-note", tr(u8"quick.form.note"), std::move(area), note_height, nullptr));

            if (const std::optional<quick_rule_notice> notice { quick_rule_notice_of(quick) }; notice.has_value())
            {
                body.gap(body_gap);
                auto row { make_row(u8"quick-notice-row", 8.0f, luil::edge_insets::symmetric(10.0f, notice_padding)) };
                auto glyph_column { make_column(u8"quick-notice-glyph-column", 0.0f) };
                glyph_column->add_gap(1.0f);
                glyph_column->add(std::make_unique<glyph_mark>(u8"quick-notice-glyph", luil::codicons::icon_warning, 16.0f
                        , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
                    ), 16.0f
                );
                glyph_column->add_flexible_gap();
                row->add(std::move(glyph_column), { .length = 16.0f });
                auto text { make_column(u8"quick-notice-text", 0.0f) };
                text->add(make_notice_title(*notice), notice_title_height);
                luil::label_config body_config {};
                body_config.text = notice->body;
                body_config.font_size = 11.0f;
                body_config.color = luil::label_color_role::dim;
                body_config.wrap = true;
                text->add(std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"quick-notice-body" }, std::move(body_config)), notice_body_height);
                row->add_flexible(std::move(text));
                body.add(boxed(u8"quick-notice", std::move(row), true, true), notice_padding * 2.0f + notice_title_height + notice_body_height);
            }
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_preview(const quick_rule_state& quick)
        {
            const quick_rule_preview_line line { quick_rule_preview_text(quick) };
            auto row { make_row(u8"quick-preview-row", 8.0f, luil::edge_insets::symmetric(10.0f, 0.0f)) };
            const bool exclusion { quick.kind == quick_rule_kind::exclusion };
            const bool warning { line.warning };
            row->add(std::make_unique<glyph_mark>(u8"quick-preview-glyph", exclusion ? luil::codicons::icon_lock : luil::codicons::icon_eye, 14.0f
                    , [warning](const luil::ui_color_palette& palette, luil::color_theme) { return warning ? palette.warning_accent : palette.secondary_foreground; }
                ), { .length = 14.0f, .cross_length = 16.0f }
            );
            if (warning)
            {
                // 주의 줄에는 덧글이 없다. 남는 폭을 모두 준다(굵은 글의 원하는 폭을 보통 굵기로 재어 끝이 잘리지 않게).
                row->add_flexible(std::make_unique<colored_text>(luil::ui_element_id { kind_label, u8"quick-preview-headline" }, line.headline, 12.0f, luil::text_align::start
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }, luil::font_weight::semibold
                ));
            }
            else
            {
                row->add_fit(make_label(u8"quick-preview-headline", line.headline, 12.0f, line.pending ? luil::label_color_role::dim : luil::label_color_role::primary
                    , line.pending ? luil::font_weight::regular : luil::font_weight::semibold
                ));
            }
            if (line.detail.empty() == false)
                row->add_flexible(make_label(u8"quick-preview-detail", line.detail, 11.0f, luil::label_color_role::dim));
            else if (warning == false)
                row->add_flexible_gap();
            auto panel { boxed(u8"quick-preview", std::move(row), false, false) };
            panel->set_tooltip(tr(u8"quick.form.current_count"));
            return panel;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_footer(const quick_rule_state& quick)
        {
            auto row { make_row(u8"quick-footer", 8.0f, luil::edge_insets::symmetric(footer_padding_x, 12.0f)) };
            const bool artifact { quick.kind == quick_rule_kind::artifact };
            auto details { make_text_button(u8"quick-details", tr(u8"quick.form.details"), luil::text_button_visual::link, 0, luil::make_message_action(quick_rule_close_intent { quick_rule_close::details })) };
            details->set_cursor(luil::ui_cursor::hand);
            details->set_tooltip(artifact ? tr(u8"quick.form.details_condition") : tr(u8"quick.form.details_exclusion"));
            row->add_fit(std::move(details));
            if (quick.save_error.empty() == false)
            {
                // 실패 글에는 설정 파일 경로가 붙어 길다. 꼬리 높이는 그대로 두고 툴팁이 전체 글을 보인다(보조 기술 이름도 전체 글).
                auto status {
                    std::make_unique<colored_text>(luil::ui_element_id { kind_label, u8"quick-footer-status" }, quick.save_error, 11.0f, luil::text_align::start
                        , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.error_accent; }
                    )
                };
                status->set_tooltip(quick.save_error);
                row->add_flexible(std::move(status));
            }
            else
            {
                row->add_flexible_gap();
            }
            auto cancel { make_text_button(u8"quick-cancel", tr(u8"quick.form.cancel"), luil::text_button_visual::normal, 0, luil::make_message_action(quick_rule_close_intent { quick_rule_close::cancel })) };
            cancel->set_tooltip(u8"Esc");
            row->add_fit(std::move(cancel));
            const std::u8string error { quick_rule_error(quick) };
            auto save {
                make_text_button(u8"quick-save", artifact ? tr(u8"quick.form.create_condition") : tr(u8"quick.form.set_exclusion"), luil::text_button_visual::accent, 0
                    , luil::make_message_action(quick_rule_close_intent { quick_rule_close::save }), error.empty(), true
                )
            };
            if (error.empty() == false)
                save->set_tooltip(tr(u8"quick.form.error_tip", { { u8"error", error } }));
            else if (artifact)
                save->set_tooltip(tr(u8"quick.form.condition_tip", { { u8"id", quick.item_id } }));
            else
                save->set_tooltip(tr(u8"quick.form.exclusion_tip", { { u8"id", quick.item_id } }));
            row->add_fit(std::move(save));

            luil::panel_config config {};
            config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            config.border_sides = { .top = true, .right = false, .bottom = false, .left = false };
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"quick-footer-panel" }, std::move(config)) };
            panel->set_content(std::move(row));
            return panel;
        }
    }

    std::unique_ptr<luil::ui_element> build_quick_rule_dialog(const app_state& state, const float width, const float height)
    {
        const quick_rule_state& quick { *state.quick };
        const bool artifact { quick.kind == quick_rule_kind::artifact };

        column_builder body { make_column(u8"quick-body", 0.0f, luil::edge_insets::symmetric(body_padding_x, 0.0f)) };
        body.gap(body_padding_top);
        body.add(make_target(quick), target_height);
        body.gap(body_gap);
        add_options(body, quick);
        body.gap(body_gap);
        if (artifact)
            add_artifact_fields(body, state, quick);
        else
            add_exclusion_fields(body, quick);
        body.gap(body_gap);
        body.add(make_preview(quick), preview_height);
        body.gap(body_padding_bottom);
        const float body_height { body.height() };

        luil::modal_host_config config {};
        config.owner = std::u8string { quick_rule_dialog_owner };
        config.name = artifact ? tr(u8"quick.form.mark_artifact") : tr(u8"quick.form.set_exclusion");
        // 바깥 누름은 닫지 않는다. 적던 메모를 실수로 잃는다. Esc·취소·닫기 단추만 닫는다.
        config.dismiss = luil::make_message_action(quick_rule_close_intent { quick_rule_close::cancel });
        // 산출물은 이름 칸에서 연다. luil은 초점 컨트롤의 실행을 기본 단추보다 앞세워(enter-default-design.md),
        // 라디오에 초점이 서면 Enter가 그 라디오를 다시 고를 뿐 "조건 만들기"에 닿지 않는다(Ctrl+M → Enter가 끊긴다).
        // 한 줄 칸은 Enter를 흘리므로 바로 만들 수 있고, 선택지는 Shift+Tab으로 간다.
        if (artifact)
            config.focus_entry = { kind_quick_name, std::u8string { quick_name_owner } };
        else
            config.focus_entry = { kind_quick_note, std::u8string { quick_note_owner } };
        // 닫으면 표로 돌아간다. 우클릭·메뉴·상세 카드 어디서 열었든 고른 행이 있는 곳이다.
        config.focus_return = dialog_focus_return(state, { luil::ui_element_kind::virtual_list, u8"artifacts" });
        luil::panel_config surface {};
        surface.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
        surface.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        surface.corner_radius = 8.0f;
        surface.shadow = 0.4f;
        config.surface = std::move(surface);

        luil::dialog_caption_config caption {};
        caption.owner = u8"quick-caption";
        caption.title = artifact ? tr(u8"quick.form.mark_artifact") : tr(u8"quick.form.set_exclusion");
        caption.title_font_size = 13.0f;
        set_caption_glyph(caption, artifact ? luil::codicons::icon_add : luil::codicons::icon_shield);
        caption.close = luil::make_message_action(quick_rule_close_intent { quick_rule_close::cancel });
        caption.close_tooltip = tr(u8"quick.form.close");
        const float caption_height { luil::dialog_caption_element::height_for(caption) };

        config.content_width = std::min(dialog_width, std::max(0.0f, width - screen_margin * 2.0f));
        config.content_height = std::min(caption_height + body_height + footer_height, std::max(0.0f, height - screen_margin * 2.0f));
        config.edge_margin = screen_margin;

        auto outer { make_column(u8"quick-outer", 0.0f) };
        outer->add(std::make_unique<luil::dialog_caption_element>(std::move(caption)), caption_height);
        outer->add_flexible(body.take());
        outer->add(make_footer(quick), footer_height);

        // 대화상자 안의 키다. 칸·목록이 쓰지 않고 흘린 키가 여기로 온다.
        //  - Enter는 기본 단추다. 메모 칸은 Enter를 줄 바꿈으로 먼저 쓰므로 거기서는 Ctrl+Enter만 여기 온다.
        //  - 그 밖에 창 명령 표와 맞는 키는 삼킨다. 대화상자가 떠 있는 동안 창 단축키가 밖으로 새지 않는다. Esc는 흘려 닫기로 받는다.
        outer->set_key_handler([](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
        {
            if (event.key == luil::key_code::escape)
                return std::nullopt;
            if (event.alt == false && event.shift == false && event.key == luil::key_code::enter)
                return std::vector<luil::input_action> { luil::make_app_action(quick_rule_close_intent { quick_rule_close::save }) };
            if (luil::match_command(command_table(), event, luil::command_scope::window).has_value())
                return std::vector<luil::input_action> {};
            return std::nullopt;
        });

        auto host { std::make_unique<luil::modal_host_element>(std::move(config)) };
        host->set_content(std::move(outer));
        return host;
    }

    std::unique_ptr<luil::ui_element> build_quick_close_confirm(const app_state& state)
    {
        if (state.modal != modal_kind::quick_rule || state.quick.has_value() == false || state.quick->confirm_close == false)
            return nullptr;
        const quick_rule_state& quick { *state.quick };
        const bool artifact { quick.kind == quick_rule_kind::artifact };
        const bool can_save { quick_rule_error(quick).empty() };
        luil::message_box_config config {};
        config.owner = u8"quick-confirm";
        config.severity = luil::ui_severity::warning;
        config.title = artifact ? tr(u8"quick.form.create_before_close") : tr(u8"quick.form.exclude_before_close");
        config.body = can_save
            ? std::u8string { artifact ? tr(u8"quick.form.lose_condition") : tr(u8"quick.form.lose_exclusion") }
            : tr(u8"quick.form.creation_error", { { u8"error", quick_rule_error(quick) } });
        if (can_save)
            config.buttons.push_back({ .key = u8"save", .text = artifact ? tr(u8"quick.form.create") : tr(u8"quick.form.add"), .role = luil::message_box_role::accept });
        config.buttons.push_back({ .key = u8"discard", .text = tr(u8"quick.form.discard"), .role = luil::message_box_role::normal });
        config.buttons.push_back({ .key = u8"keep", .text = tr(u8"quick.form.cancel"), .role = luil::message_box_role::reject });
        config.result = [](const std::u8string_view key)
        {
            const quick_rule_close close { key == u8"save" ? quick_rule_close::save : (key == u8"discard" ? quick_rule_close::discard : quick_rule_close::keep) };
            return luil::make_app_action(quick_rule_close_intent { close });
        };
        config.outside_dismisses = false;
        config.focus_return = { kind_button, u8"quick-cancel" };
        return luil::make_message_box(std::move(config));
    }

    std::vector<luil::ui_popup> build_quick_rule_popups(const app_state& state, const luil::ui_tree& tree, const float scale, const luil::rect_f client)
    {
        std::vector<luil::ui_popup> popups {};
        if (state.modal != modal_kind::quick_rule || state.quick.has_value() == false || state.quick->kind_open == false)
            return popups;
        const quick_rule_state& quick { *state.quick };
        const luil::ui_element* const field { tree.find({ luil::ui_element_kind::dropdown, u8"quick-kind" }) };
        if (field == nullptr)
            return popups;
        luil::menu_config menu {};
        menu.owner = u8"quick-kind-menu";
        constexpr std::array<user_match_kind, 4> kinds {
            user_match_kind::folder_name
            , user_match_kind::file_name
            , user_match_kind::relative_path
            , user_match_kind::contains_file
        };
        for (const user_match_kind kind : kinds)
        {
            luil::menu_item_config item {};
            item.key = format_count(static_cast<std::uint64_t>(kind));
            item.label = std::u8string { user_match_kind_name(kind) };
            item.kind = luil::menu_item_kind::radio;
            item.checked = kind == quick.custom_kind;
            menu.items.push_back(std::move(item));
        }
        menu.select = [](const std::u8string& key)
        {
            const auto value { static_cast<user_match_kind>(std::stoi(std::string { key.begin(), key.end() })) };
            return luil::make_app_action(quick_rule_kind_intent { value });
        };
        menu.default_key = format_count(static_cast<std::uint64_t>(quick.custom_kind));
        luil::menu_popup_config popup {};
        popup.id = u8"quick-kind-popup";
        popup.scale = scale;
        popup.width = kind_width;
        popup.dismiss = [](luil::popup_dismiss_reason) { return luil::make_app_action(quick_rule_kind_open_intent { false }); };
        popup.below = luil::field_popup_anchor { .field = field->bounds(), .limit = client };
        popups.push_back(luil::make_menu_popup(std::move(menu), std::move(popup)));
        return popups;
    }
}
