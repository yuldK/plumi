#include "presentation/views/rules_dialog.h"

#include "domain/classifier.h"
#include "domain/size_format.h"
#include "domain/text_catalog.h"
#include "presentation/category_colors.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/views/view_parts.h"
#include "presentation/workspace_groups.h"

#include "luil/app/menu_popup.h"
#include "luil/generated/codicons.h"
#include "luil/ui/check_element.h"
#include "luil/ui/choice_group_element.h"
#include "luil/ui/commands.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/dropdown_element.h"
#include "luil/ui/message_box.h"
#include "luil/ui/modal_host_element.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/scroll_area_element.h"
#include "luil/ui/spinner_element.h"
#include "luil/ui/split_button_element.h"
#include "luil/ui/tab_bar_element.h"
#include "luil/ui/table_element.h"
#include "luil/ui/text_area_element.h"
#include "luil/ui/text_block.h"
#include "luil/ui/virtual_list_element.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRect.h"
#include "include/core/SkRefCnt.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <utility>

namespace wsc {
    namespace {
        // 대화상자의 치수다(논리 픽셀, design.md "규칙·예외 관리"·"대화상자 공통", 시안 rules.py).
        constexpr float dialog_width { 1080.0f };
        constexpr float dialog_height { 652.0f };
        constexpr float screen_margin { 16.0f };
        constexpr float tabs_height { 40.0f };
        constexpr float tab_width { 176.0f };
        // 대화상자가 이보다 좁으면(창 최소 960에서 928) 탭을 이 폭으로 줄인다.
        constexpr float narrow_dialog_width { 1000.0f };
        constexpr float narrow_tab_width { 150.0f };
        constexpr float footer_height { 52.0f };
        constexpr float footer_padding_x { 16.0f };
        constexpr float list_width { 260.0f };
        constexpr float list_toolbar_height { 44.0f };
        constexpr float list_row_height { 48.0f };
        constexpr float list_status_height { 32.0f };
        constexpr float list_margin { 4.0f };
        constexpr float tool_button_size { 26.0f };
        constexpr float preview_width { 320.0f };
        constexpr float preview_padding_x { 16.0f };
        constexpr float preview_padding_y { 14.0f };
        constexpr float preview_row_height { 24.0f };
        constexpr float preview_group_height { 24.0f };
        // 좁은 열의 묶음 머리(두 줄)에서 둘째 줄과 아래 구분선 사이에 두는 틈이다. 줄 높이는 preview_narrow_line()이다.
        constexpr float preview_narrow_bottom_gap { 4.0f };
        constexpr float preview_size_width { 50.0f };
        constexpr float preview_tag_width { 60.0f };
        // 미리 보기 줄에서 이름(경로)이 늘 차지하는 최소 폭이다. 좁은 열에서 상태 글보다 앞선다.
        constexpr float preview_path_minimum { 64.0f };
        constexpr float preview_tag_minimum { 36.0f };
        constexpr float form_padding_x { 20.0f };
        constexpr float form_padding_y { 14.0f };
        constexpr float form_gap { 8.0f };
        constexpr float form_header_height { 24.0f };
        // 시안은 84다. luil 선택 묶음(fill)은 칸마다 좌우 14를 비워(choice_segment_padding, 시안은 4) "안에 든 파일"이 줄었다.
        // 가장 긴 라벨("적용 범위")이 드는 64로 줄여 묶음에 자리를 준다.
        constexpr float field_label_width { 64.0f };
        // 폼 열이 이보다 좁으면 미리 보기 열, 그다음 목록 열을 줄인다(아래로는 줄이지 않는다). 폼의 "맞출 것" 네 칸에
        // "안에 든 파일"이 줄지 않고 드는 폭이다 — 시안 폭(1080)에서도 미리 보기가 320보다 조금 좁아진다.
        constexpr float form_min_width { 540.0f };
        constexpr float list_min_width { 200.0f };
        constexpr float preview_min_width { 190.0f };
        // 목록 열이 이보다 좁으면 도구 막대의 "조건 추가"를 아이콘만 둔다. 글자 단추와 아이콘 넷이 드는 폭이다.
        constexpr float list_text_add_width { 240.0f };
        constexpr float field_gap { 8.0f };
        constexpr float field_height { 28.0f };
        constexpr float hint_gap { 3.0f };
        constexpr float hint_height { 16.0f };
        constexpr float note_height { 50.0f };
        constexpr float category_width { 200.0f };
        constexpr float builtin_toolbar_height { 38.0f };
        constexpr float builtin_row_height { 24.0f };
        constexpr float search_width { 220.0f };
        constexpr float search_height { 26.0f };

        [[nodiscard]] SkRect to_sk(const luil::rect_f& box) noexcept
        {
            return SkRect::MakeXYWH(box.x, box.y, box.width, box.height);
        }

        // 좁은 열의 묶음 머리 한 줄이다. 11px 라벨이 바라는 높이(글자 크기 100%에서 18)를 그대로 쓴다.
        //  - 라벨은 OS 텍스트 크기를 따라 커지므로 상수로 박으면 125%부터 둘째 줄이 제목과 겹치고 200%부터 아래 구분선을 넘었다.
        //    그래서 지을 때마다 라벨의 줄 높이(label_element::height_for)로 잰다.
        [[nodiscard]] float preview_narrow_line() noexcept
        {
            luil::label_config line {};
            line.font_size = 11.0f;
            return luil::label_element::height_for(line);
        }

        // 좁은 열의 묶음 머리 높이다(두 줄 + 아래 틈). 머리를 짓는 쪽과 본문 높이를 쌓는 쪽이 같은 값을 쓴다.
        [[nodiscard]] float preview_narrow_group_height() noexcept
        {
            return preview_narrow_line() * 2.0f + preview_narrow_bottom_gap;
        }

        [[nodiscard]] theme_color secondary_color()
        {
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; };
        }

        // 글과 그 뒤로 가는 1px 가름줄이다("잡힌 항목의 판정 ────").
        class sub_header final : public luil::ui_element
        {
        public:
            sub_header(std::u8string owner, std::u8string text)
                : ui_element({ kind_label, std::move(owner) })
                , text_ { std::move(text) }
            {
                set_hit_opaque(false);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const luil::rect_f box { bounds() };
                const luil::rect_f text { luil::draw_text_block(context, text_, box, { .font = { .size = 11.0f } }, luil::solid_paint(context.palette.secondary_foreground)) };
                const float left { text.x + text.width + 8.0f * context.scale };
                if (left < box.x + box.width)
                    context.canvas.drawRect(SkRect::MakeXYWH(left, box.y + box.height / 2.0f, box.x + box.width - left, context.scale), luil::solid_paint(context.palette.divider));
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::static_text, .name = text_ };
            }

        private:
            std::u8string text_ {};
        };

        // 미리 보기의 비율 막대다(6px, 앞 칸 = 새로 후보가 되는 크기).
        class ratio_bar final : public luil::ui_element
        {
        public:
            ratio_bar(std::u8string owner, const double fraction)
                : ui_element({ kind_mark, std::move(owner) })
                , fraction_ { static_cast<float>(std::clamp(fraction, 0.0, 1.0)) }
            {
                set_hit_opaque(false);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const luil::rect_f box { bounds() };
                const float radius { box.height / 2.0f };
                context.canvas.drawRRect(SkRRect::MakeRectXY(to_sk(box), radius, radius), luil::solid_paint(context.palette.input_background));
                if (fraction_ <= 0.0f)
                    return;
                const SkRect fill { SkRect::MakeXYWH(box.x, box.y, std::max(box.height, box.width * fraction_), box.height) };
                context.canvas.drawRRect(SkRRect::MakeRectXY(fill, radius, radius), luil::solid_paint(category_accent(display_class::candidate, context.theme, context.palette)));
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::image, .name = tr(u8"rules.share", { { u8"share", format_percent(static_cast<std::uint64_t>(fraction_ * 1000.0f), 1000) } }) };
            }

        private:
            float fraction_ { 0.0f };
        };

        // 조건·예외 목록 줄의 내용이다(스위치 오른쪽 두 줄). 누름은 그 아래의 목록 행이 받는다.
        //  - 패턴은 경로라 넘치면 가운데를 줄여 끝 폴더 이름을 남긴다. 첫 줄이 패턴이면(예외, 이름 없는 조건) pattern_title이고,
        //    둘째 줄 끝의 패턴(조건 "종류 · 패턴")은 detail_pattern이다. 전체 글은 행 툴팁(virtual_list_item::tooltip)이 보인다.
        struct list_row_model
        {
            std::u8string key {};
            std::u8string title {};
            bool mono_title { false };
            bool pattern_title { false };
            std::u8string id {};
            std::u8string detail {};
            std::u8string detail_pattern {};
            std::u8string count {};
            bool warn { false };
            bool enabled { true };
            bool dirty { false };
        };

        class list_row_view final : public luil::ui_element
        {
        public:
            explicit list_row_view(list_row_model model)
                : ui_element({ kind_cell, u8"rules-row-view:" + model.key })
                , model_ { std::move(model) }
            {
                set_hit_opaque(false);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const float scale { context.scale };
                const luil::rect_f box { bounds() };
                const luil::ui_color_palette& palette { context.palette };
                const float line { 18.0f * scale };
                const float top { box.y + (box.height - line * 2.0f) / 2.0f };
                const luil::rect_f first { box.x, top, box.width, line };
                const luil::rect_f second { box.x, top + line, box.width, line };

                // 첫 줄: 이름(예외는 고정폭 패턴) · 점 · 오른쪽 끝 ID.
                const luil::text_block_style id_style { .font = { .size = 11.0f, .face = luil::text_layout_face::code }, .align = luil::text_align::end };
                const luil::rect_f id_box { luil::draw_text_block(context, model_.id, first, id_style, luil::solid_paint(palette.secondary_foreground)) };
                const float title_right { id_box.x - 8.0f * scale };
                const luil::text_font title_font {
                    .size = 12.0f
                    , .face = model_.mono_title ? luil::text_layout_face::code : luil::text_layout_face::ui
                    , .weight = model_.enabled && model_.mono_title == false ? luil::font_weight::semibold : luil::font_weight::regular
                };
                const float dot { model_.dirty ? 12.0f * scale : 0.0f };
                const luil::rect_f title_box {
                    luil::draw_text_block(context, model_.title, { first.x, first.y, std::max(0.0f, title_right - first.x - dot), line }
                        , { .font = title_font, .elide = model_.pattern_title ? luil::text_elide::middle : luil::text_elide::end }
                        , luil::solid_paint(model_.enabled ? palette.primary_foreground : palette.secondary_foreground)
                    )
                };
                if (model_.dirty)
                {
                    const float size { 6.0f * scale };
                    const SkRect mark { SkRect::MakeXYWH(title_box.x + title_box.width + 6.0f * scale, first.y + (line - size) / 2.0f, size, size) };
                    context.canvas.drawRRect(SkRRect::MakeRectXY(mark, size / 2.0f, size / 2.0f), luil::solid_paint(palette.accent));
                }

                // 둘째 줄: "종류 · 패턴"(예외는 "종류 · 메모") · 오른쪽 끝 "N곳 · 크기"/"꺼짐"/"맞는 곳 없음".
                const luil::text_block_style small { .font = { .size = 11.0f }, .align = luil::text_align::end };
                const luil::rect_f count_box { luil::draw_text_block(context, model_.count, second, small, luil::solid_paint(model_.warn ? palette.warning_accent : palette.secondary_foreground)) };
                const float detail_right { count_box.width > 0.0f ? count_box.x - 8.0f * scale : second.x + second.width };
                const luil::rect_f detail_box { second.x, second.y, std::max(0.0f, detail_right - second.x), line };
                if (model_.detail_pattern.empty() == false && model_.detail.ends_with(model_.detail_pattern))
                {
                    const std::u8string_view head { std::u8string_view { model_.detail }.substr(0, model_.detail.size() - model_.detail_pattern.size()) };
                    draw_path_line(context, head, model_.detail_pattern, {}, detail_box, { .size = 11.0f }, palette.secondary_foreground);
                }
                else
                {
                    luil::draw_text_block(context, model_.detail, detail_box, { .font = { .size = 11.0f } }, luil::solid_paint(palette.secondary_foreground));
                }
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                // 행(목록 항목)의 이름이 모두 말한다.
                return {};
            }

        private:
            list_row_model model_ {};
        };

        // 미리 보기 줄이다: 글리프 · 고정폭 경로(가운데 줄임) · 크기 · 오른쪽 글. 저장한 것만 누를 수 있다.
        class preview_row_view final : public luil::ui_element
        {
        public:
            preview_row_view(rules_preview_row row, const bool clickable)
                : ui_element({ kind_cell, u8"rules-preview:" + row.key })
                , row_ { std::move(row) }
            {
                set_tooltip(row_.tooltip);
                if (clickable)
                {
                    set_cursor(luil::ui_cursor::hand);
                    set_action(luil::ui_trigger::left_click, luil::make_message_action(rules_reveal_intent { row_.key }));
                }
                else
                {
                    set_hit_opaque(true);
                }
                clickable_ = clickable;
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                const float scale { context.scale };
                const luil::rect_f box { bounds() };
                const luil::ui_color_palette& palette { context.palette };
                if (clickable_ && interaction.hovered == id())
                    context.canvas.drawRRect(SkRRect::MakeRectXY(to_sk(box), 3.0f * scale, 3.0f * scale), luil::solid_paint(palette.button_hover_background));

                const bool dim { row_.mark == rules_preview_mark::other_rule || row_.mark == rules_preview_mark::released };
                if (context.codicon_typeface != nullptr)
                {
                    const SkFont font { sk_ref_sp(context.codicon_typeface), 14.0f * scale };
                    luil::draw_centered_glyph(context.canvas, glyph(), { box.x, box.y, 16.0f * scale, box.height }, font, luil::solid_paint(glyph_color(context)));
                }
                // 상태 글 자리는 60이다. "수동 파일 의심"처럼 더 긴 글은 그만큼 왼쪽으로 늘리고 경로가 줄어든다.
                // 다만 이름이 사라지면(창 최소의 좁은 열) 어느 곳인지 알 수 없다. 이름 몫을 먼저 남기고 상태 글을 줄인다(툴팁·접근 이름은 전체다).
                const float path_reserve { (22.0f + preview_path_minimum + 6.0f + preview_size_width + 6.0f) * scale };
                const float tag_room { std::clamp(box.width - path_reserve, preview_tag_minimum * scale, preview_tag_width * 1.8f * scale) };
                const bool tight { tag_room < preview_tag_width * scale };
                const luil::rect_f tag_box {
                    luil::draw_text_block(context, row_.tag, { box.x + box.width - tag_room, box.y, tag_room, box.height }
                        , { .font = { .size = 11.0f }, .align = luil::text_align::end }
                        , luil::solid_paint(row_.mark == rules_preview_mark::suspect ? palette.warning_accent : palette.secondary_foreground)
                    )
                };
                // 넉넉하면 상태 글 칸(60)을 줄마다 같게 두어 크기 열이 한 줄로 선다. 좁으면 글이 차지한 만큼만 쓴다.
                const float tag_left { tight ? tag_box.x - 6.0f * scale : std::min(box.x + box.width - preview_tag_width * scale, tag_box.x - 6.0f * scale) };
                const float size_left { tag_left - preview_size_width * scale };
                luil::draw_text_block(context, format_bytes(row_.bytes), { size_left, box.y, preview_size_width * scale, box.height }
                    , { .font = { .size = 12.0f }, .align = luil::text_align::end }
                    , luil::solid_paint(dim ? palette.secondary_foreground : palette.primary_foreground)
                );
                const float path_left { box.x + 22.0f * scale };
                luil::draw_text_block(context, row_.path, { path_left, box.y, std::max(0.0f, size_left - path_left - 6.0f * scale), box.height }
                    , { .font = { .size = 11.0f, .face = luil::text_layout_face::code }, .elide = luil::text_elide::middle }
                    , luil::solid_paint(dim ? palette.secondary_foreground : palette.primary_foreground)
                );
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return {
                    .role = clickable_ ? luil::access_role::button : luil::access_role::list_item
                    , .name = row_.path + u8", " + format_bytes(row_.bytes) + u8", " + row_.tag
                };
            }

        private:
            [[nodiscard]] char32_t glyph() const noexcept
            {
                switch (row_.mark)
                {
                case rules_preview_mark::checked:
                    return luil::codicons::icon_check;
                case rules_preview_mark::unchecked:
                    return luil::codicons::icon_circle_outline;
                case rules_preview_mark::suspect:
                    return luil::codicons::icon_warning;
                case rules_preview_mark::other_rule:
                    return luil::codicons::icon_law;
                case rules_preview_mark::protect:
                    return luil::codicons::icon_lock;
                case rules_preview_mark::split:
                    return luil::codicons::icon_package;
                case rules_preview_mark::released:
                    return luil::codicons::icon_circle_slash;
                }
                return luil::codicons::icon_circle_outline;
            }

            [[nodiscard]] luil::ui_color glyph_color(const luil::draw_context& context) const
            {
                switch (row_.mark)
                {
                case rules_preview_mark::checked:
                    return context.palette.accent;
                case rules_preview_mark::suspect:
                    return context.palette.warning_accent;
                case rules_preview_mark::split:
                    return category_accent(display_class::certain, context.theme, context.palette);
                default:
                    return context.palette.secondary_foreground;
                }
            }

            rules_preview_row row_ {};
            bool clickable_ { false };
        };

        // 쌓은 높이를 함께 센다. modal_host·scroll_area는 내용 높이를 받아야 한다.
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

        [[nodiscard]] std::unique_ptr<luil::ui_element> bordered(std::u8string owner, std::unique_ptr<luil::ui_element> content, const luil::panel_border_sides sides, const bool window_background = false)
        {
            luil::panel_config config {};
            config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            config.border_sides = sides;
            if (window_background)
                config.background = [](const luil::ui_color_palette& palette) { return palette.window_background; };
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, std::move(owner) }, std::move(config)) };
            panel->set_content(std::move(content));
            return panel;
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

        [[nodiscard]] std::unique_ptr<luil::ui_element> icon_button(std::u8string owner, const char32_t glyph, std::u8string name, std::u8string tooltip, luil::ui_action action, const bool enabled)
        {
            return make_icon_button(std::move(owner), glyph, std::move(name), std::move(tooltip), std::move(action), enabled);
        }

        // 라벨 열(field_label_width) + 칸이다. hint가 있으면 칸 아래 3에 한 줄을 둔다.
        struct sized_element
        {
            std::unique_ptr<luil::ui_element> element {};
            float height { 0.0f };
        };

        // 폼 줄을 그 높이와 함께 담는다. 높이를 인자 평가 순서에 맡기지 않으려고 한 값으로 받는다.
        void add_field(column_builder& form, sized_element field)
        {
            form.add(std::move(field.element), field.height);
        }

        void add_field(luil::stack_element& form, sized_element field)
        {
            form.add(std::move(field.element), field.height);
        }

        // 이름 칸(폴더 이름·파일 이름·안에 든 파일)에 경로 구분자를 쓴 오류다. 힌트 자리에 "상대 경로로 바꾸기" 링크를 둔다(design.md 패턴 검사).
        [[nodiscard]] bool needs_relative_link(const user_match_kind kind, const std::u8string& pattern)
        {
            return kind != user_match_kind::relative_path && pattern.find_first_of(u8"\\/") != std::u8string::npos;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> relative_link()
        {
            auto row { make_row(u8"rules-pattern-hint-row", 0.0f) };
            auto link { make_text_button(u8"rules-to-relative", tr(u8"rules.to_path"), luil::text_button_visual::link, 0, luil::make_message_action(rules_set_kind_intent { user_match_kind::relative_path })) };
            link->set_cursor(luil::ui_cursor::hand);
            link->set_tooltip(tr(u8"rules.to_path_hint"));
            row->add_fit(std::move(link));
            row->add_flexible_gap();
            return row;
        }

        [[nodiscard]] sized_element field_row(const std::u8string& owner, std::u8string label, std::unique_ptr<luil::ui_element> control, const float control_height, std::unique_ptr<luil::ui_element> hint)
        {
            auto column { make_column(owner + u8"-field", 0.0f) };
            auto row { make_row(owner + u8"-row", field_gap) };
            // 라벨이 없는 줄(처음부터 체크)은 빈 글 대신 자리만 비운다. 빈 Text가 보조 기술에 서지 않게 한다.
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

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_switch(std::u8string owner, std::u8string name, const bool on, luil::ui_action toggle, std::u8string tooltip = {})
        {
            luil::check_config config {};
            config.owner = std::move(owner);
            config.style = luil::check_style::toggle_switch;
            config.checked = on;
            config.toggle = std::move(toggle);
            config.tooltip = std::move(tooltip);
            auto element { std::make_unique<luil::check_element>(std::move(config)) };
            element->set_access_name(std::move(name));
            return element;
        }

        [[nodiscard]] std::u8string kind_value(const user_match_kind kind)
        {
            switch (kind)
            {
            case user_match_kind::folder_name:
                return u8"folder";
            case user_match_kind::file_name:
                return u8"file";
            case user_match_kind::relative_path:
                return u8"path";
            case user_match_kind::contains_file:
                return u8"contains";
            }
            return u8"folder";
        }

        [[nodiscard]] user_match_kind kind_from(const std::u8string& value)
        {
            if (value == u8"file")
                return user_match_kind::file_name;
            if (value == u8"path")
                return user_match_kind::relative_path;
            if (value == u8"contains")
                return user_match_kind::contains_file;
            return user_match_kind::folder_name;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> kind_choice(const user_match_kind kind)
        {
            luil::choice_group_config config {};
            config.owner = u8"rules-kind";
            config.style = luil::choice_style::toggle;
            config.width = luil::choice_width::fill;
            config.items = {
                { .value = u8"folder", .label = tr(u8"rules.folder_name") }
                , { .value = u8"file", .label = tr(u8"rules.file_name") }
                , { .value = u8"path", .label = tr(u8"quick.form.relative_path") }
                , { .value = u8"contains", .label = tr(u8"rules.contains") }
            };
            config.selected = kind_value(kind);
            config.select = [](const std::u8string& value) { return luil::make_app_action(rules_set_kind_intent { kind_from(value) }); };
            config.name = tr(u8"quick.form.match");
            return std::make_unique<luil::choice_group_element>(std::move(config));
        }

        [[nodiscard]] std::u8string kind_hint(const user_match_kind kind, const bool exclusion)
        {
            if (exclusion)
            {
                switch (kind)
                {
                case user_match_kind::folder_name:
                    return tr(u8"rules.protect_folder");
                case user_match_kind::file_name:
                    return tr(u8"rules.protect_file");
                case user_match_kind::relative_path:
                    return tr(u8"rules.protect_path");
                case user_match_kind::contains_file:
                    return tr(u8"rules.protect_child");
                }
                return {};
            }
            switch (kind)
            {
            case user_match_kind::folder_name:
                return tr(u8"rules.match_folder");
            case user_match_kind::file_name:
                return tr(u8"rules.match_file");
            case user_match_kind::relative_path:
                return tr(u8"rules.match_path");
            case user_match_kind::contains_file:
                return tr(u8"rules.match_child");
            }
            return {};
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

        [[nodiscard]] std::u8string pattern_hint(const user_match_kind kind)
        {
            std::u8string text { tr(u8"rules.wildcard_hint") };
            if (kind == user_match_kind::relative_path)
                text += tr(u8"rules.globstar");
            return text;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> scope_choice(const bool this_workspace, const bool available)
        {
            luil::choice_group_config config {};
            config.owner = u8"rules-scope";
            config.style = luil::choice_style::toggle;
            config.width = luil::choice_width::fill;
            config.items = {
                { .value = u8"all", .label = tr(u8"quick.form.all_workspaces") }
                , { .value = u8"this", .label = tr(u8"quick.form.this_workspace") }
            };
            config.selected = this_workspace ? u8"this" : u8"all";
            config.select = [](const std::u8string& value) { return luil::make_app_action(rules_set_scope_intent { value == u8"this" }); };
            config.name = tr(u8"quick.form.scope");
            auto element { std::make_unique<luil::choice_group_element>(std::move(config)) };
            // 연 작업 영역이 없고 이미 묶인 범위도 없으면 "이 작업 영역"이 가리킬 곳이 없다.
            if (available == false && this_workspace == false)
                disable_choice_group(*element);
            return element;
        }

        // 대소문자와 끝 구분자를 가리지 않고 같은 폴더인지 본다.
        [[nodiscard]] bool same_folder(const std::u8string& left, const std::u8string& right)
        {
            return same_path(to_wide(left), to_wide(right));
        }

        // 적용 범위 줄이다. 다른 작업 영역으로 묶인 항목은 선택 묶음 대신 "범위: <경로>"와 "모든 작업 영역으로 바꾸기"를 보인다.
        // 그렇지 않으면 "모든 작업 영역 / 이 작업 영역"이고 힌트가 이 작업 영역의 경로다.
        // 경로는 길면 가운데를 줄여 드라이브와 끝 폴더 이름(작업 영역 이름)을 남긴다(make_path_label·make_path_hint).
        // item은 그 항목의 미리 보기다(없으면 세는 중이거나 연 곳이 없다). opened는 작업 영역이나 폴더를 열었는가다.
        // locked면 범위가 연 폴더 자신인 예외다(exclusion_scope_locked). 바꾸기 링크를 두지 않는다.
        [[nodiscard]] sized_element scope_row(const std::u8string& bound, const std::u8string& scope, const rules_item_preview* const item, const bool opened, const bool locked = false)
        {
            if (locked)
            {
                auto path { make_path_label(u8"rules-scope-bound", tr(u8"rules.bound", { { u8"path", bound } }), 12.0f, luil::label_color_role::primary) };
                path->set_tooltip(bound);
                return field_row(u8"rules-scope", tr(u8"quick.form.scope"), std::move(path), field_height
                    , hint_label(u8"rules-scope-hint", tr(u8"rules.bound_scope"))
                );
            }
            if (bound.empty() == false && (scope.empty() || same_folder(bound, scope) == false))
            {
                // 경로는 길 수 있다. 남는 자리만 경로가 가져 바꾸기 링크가 늘 보이고, 가운데를 줄여 끝 폴더 이름이 남는다.
                auto row { make_row(u8"rules-scope-other", 8.0f) };
                auto path { make_path_label(u8"rules-scope-bound", tr(u8"rules.bound", { { u8"path", bound } }), 12.0f, luil::label_color_role::primary) };
                path->set_tooltip(bound);
                row->add_flexible(std::move(path));
                auto link { make_text_button(u8"rules-scope-all", tr(u8"rules.expand_scope"), luil::text_button_visual::link, 0, luil::make_message_action(rules_set_scope_intent { false })) };
                link->set_cursor(luil::ui_cursor::hand);
                row->add_fit(std::move(link));
                // 쓰이는지는 미리 보기(분류기와 같은 범위 규칙)가 안다. 폴더 열기 안의 작업 영역이나 연 곳을 품은 범위의 예외는
                // 지금 연 곳에서도 쓰인다 — "쓰이지 않습니다"라고 하면 틀린다.
                std::u8string_view hint {};
                if (item != nullptr)
                    hint = item->out_of_scope ? tr(u8"rules.not_used") : tr(u8"rules.scope_only");
                else
                    hint = opened ? tr(u8"rules.other_scope") : tr(u8"rules.other_scope_hint");
                return field_row(u8"rules-scope", tr(u8"quick.form.scope"), std::move(row), field_height
                    , hint_label(u8"rules-scope-hint", std::u8string { hint })
                );
            }
            const bool this_workspace { bound.empty() == false };
            const std::u8string shown { this_workspace ? bound : scope };
            std::unique_ptr<luil::ui_element> hint {};
            if (shown.empty() == false)
                hint = make_path_hint(u8"rules-scope-hint", tr(u8"quick.form.workspace_root"), shown);
            else if (opened)
                hint = hint_label(u8"rules-scope-hint", tr(u8"rules.select_scope"));
            else
                hint = hint_label(u8"rules-scope-hint", tr(u8"rules.open_first"));
            return field_row(u8"rules-scope", tr(u8"quick.form.scope"), scope_choice(this_workspace, scope.empty() == false), luil::choice_toggle_height, std::move(hint));
        }

        [[nodiscard]] std::u8string count_text(const rules_item_preview& item)
        {
            if (item.count == 0)
                return {};
            return tr(u8"rules.match_size", { { u8"count", format_count(item.count) }, { u8"size", format_bytes(item.bytes) } });
        }

        // 목록 줄 오른쪽 끝 글이다. 미리 보기가 아직 없으면(작업 영역 없음·세는 중) 비운다.
        [[nodiscard]] std::pair<std::u8string, bool> list_count(const rules_editor_state& editor, const std::u8string& id, const bool enabled, const bool has_result)
        {
            if (enabled == false)
                return { tr(u8"rules.off"), false };
            if (has_result == false || editor.preview == nullptr)
                return { {}, false };
            const auto found { editor.preview->items.find(id) };
            if (found == editor.preview->items.end())
                return { {}, false };
            if (found->second.count == 0)
                return { tr(u8"rules.no_matches"), true };
            return { count_text(found->second), false };
        }

        [[nodiscard]] const rules_item_preview* item_preview(const rules_editor_state& editor, const std::u8string& id)
        {
            if (editor.preview == nullptr)
                return nullptr;
            const auto found { editor.preview->items.find(id) };
            return found == editor.preview->items.end() ? nullptr : &found->second;
        }

        [[nodiscard]] rules_tab next_tab(const rules_tab tab, const bool back)
        {
            const int index { static_cast<int>(tab) };
            return static_cast<rules_tab>((index + (back ? 2 : 1)) % 3);
        }

        // ── 탭 줄 ──────────────────────────────────────────────

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_priority_strip(const rules_tab tab, const bool narrow)
        {
            const int me { tab == rules_tab::conditions ? 3 : (tab == rules_tab::exclusions ? 0 : 2) };
            auto row { make_row(u8"rules-priority", 4.0f) };
            row->add_flexible_gap();
            auto pieces { make_row(u8"rules-priority-pieces", 4.0f) };
            // 좁은 창에서는 머리 "우선순위"를 뺀다. 뜻은 조각 줄의 접근 이름과 끝 ⓘ의 툴팁이 그대로 말한다.
            if (narrow == false)
                pieces->add_fit(make_label(u8"rules-priority-label", tr(u8"rules.priority"), 11.0f, luil::label_color_role::dim));
            // 조각은 도움말 판정 방식 탭과 같은 도우미다(view_parts). 지금 탭이 맡는 조각만 옅은 accent로 칠한다.
            add_priority_pieces(*pieces, u8"rules-priority", priority_parts(), me);
            // 조각 줄은 한 문장으로 읽힌다(도움말 판정 방식 탭의 우선순위 줄과 같은 이름). ⓘ는 그 까닭(툴팁 글)을 읽는다.
            row->add_fit(std::make_unique<access_leaf>(luil::ui_element_id { kind_layout, u8"rules-priority-order" }, luil::access_role::static_text, std::u8string { priority_name() }, std::move(pieces)));
            auto info { std::make_unique<glyph_mark>(u8"rules-priority-info", luil::codicons::icon_info, 14.0f, secondary_color(), std::u8string { priority_tip() }) };
            info->set_tooltip(std::u8string { priority_tip() });
            info->set_hit_opaque(true);
            row->add(std::move(info), { .length = 18.0f, .cross_length = 18.0f });
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_tabs(const rules_editor_state& editor, const float width)
        {
            // 창이 좁으면(대화상자 < 1000) 탭을 줄이고 우선순위 띠의 머리를 뺀다. 그대로면 띠 끝 ⓘ가 대화상자 밖으로 밀린다.
            const bool narrow { width < narrow_dialog_width };
            const float tabs_width { narrow ? narrow_tab_width : tab_width };
            const user_rule_set& draft { editor.draft };
            // 설정의 요약 칸과 같은 셈이다(summarize_rules).
            const rules_summary summary { summarize_rules(draft) };
            const std::size_t rules_off { summary.conditions_off };
            const std::size_t exclusions_off { summary.exclusions_off };
            const std::size_t builtin_off { summary.builtin_off };
            const auto off_text = [](const std::size_t off)
            {
                return off == 0 ? std::u8string {} : tr(u8"rules.off_suffix", { { u8"count", format_count(off) } });
            };

            luil::tab_bar_config config {};
            config.owner = u8"rules-tabs";
            config.tab_width = tabs_width;
            config.middle_click_close = false;
            luil::tab_item conditions { .key = u8"conditions", .label = tr(u8"rules.conditions"), .icon = luil::codicons::icon_checklist };
            conditions.badge = luil::tab_badge { .text = format_count(draft.rules.size()), .tone = luil::badge_tone::neutral, .description = tr(u8"rules.condition_count", { { u8"count", format_count(draft.rules.size()) } }) + off_text(rules_off) };
            luil::tab_item exclusions { .key = u8"exclusions", .label = tr(u8"rules.exclusions"), .icon = luil::codicons::icon_shield };
            exclusions.badge = luil::tab_badge { .text = format_count(draft.exclusions.size()), .tone = luil::badge_tone::neutral, .description = tr(u8"rules.exclusion_count", { { u8"count", format_count(draft.exclusions.size()) } }) + off_text(exclusions_off) };
            luil::tab_item builtin { .key = u8"builtin", .label = tr(u8"rules.builtin"), .icon = luil::codicons::icon_package };
            if (builtin_off > 0)
            {
                builtin.badge = luil::tab_badge {
                    .text = tr(u8"rules.disabled_count", { { u8"count", format_count(builtin_off) } })
                    , .tone = luil::badge_tone::warning
                    , .description = tr(u8"rules.disabled_info", { { u8"count", format_count(builtin_off) }, { u8"optional", format_count(summary.builtin_switchable) } })
                };
            }
            config.items = { std::move(conditions), std::move(exclusions), std::move(builtin) };
            config.selected = editor.tab == rules_tab::conditions ? u8"conditions" : (editor.tab == rules_tab::exclusions ? u8"exclusions" : u8"builtin");
            config.select = [](const std::u8string& key)
            {
                const rules_tab tab { key == u8"exclusions" ? rules_tab::exclusions : (key == u8"builtin" ? rules_tab::builtin : rules_tab::conditions) };
                return luil::make_app_action(rules_tab_intent { tab });
            };
            auto bar { std::make_unique<luil::tab_bar_element>(std::move(config)) };
            bar->set_access_name(tr(u8"rules.types"));

            auto row { make_row(u8"rules-tabs-row", 8.0f, luil::edge_insets { 8.0f, 0.0f, 12.0f, 0.0f }) };
            row->add(std::move(bar), { .length = tabs_width * 3.0f + 12.0f, .cross_length = tabs_height });
            row->add_flexible(make_priority_strip(editor.tab, narrow));
            return bordered(u8"rules-tabs-panel", std::move(row), { .top = false, .right = false, .bottom = true, .left = false });
        }

        // ── 목록 열 ──────────────────────────────────────────────

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_item_list(const app_state& state, const rules_editor_state& editor, const bool exclusions)
        {
            const user_rule_set& saved { state.settings.user_rules };
            const bool has_result { state.result != nullptr && state.stage == app_stage::main };
            auto models { std::make_shared<std::vector<list_row_model>>() };
            std::vector<luil::virtual_list_item> items {};
            // 행 툴팁은 두 줄의 전체 글이다("<이름> — <종류 · 패턴>"). 이름 없는 조건은 첫 줄이 패턴이라 둘째 줄만 말한다.
            const auto push = [&](list_row_model model, std::u8string name, std::u8string tooltip)
            {
                std::u8string label { std::move(name) + u8", " + model.id + u8", " + model.detail };
                if (model.count.empty() == false)
                    label += u8", " + model.count;
                if (model.dirty)
                    label += tr(u8"rules.dirty");
                items.push_back({ .key = model.key, .label = std::move(label), .tooltip = std::move(tooltip) });
                models->push_back(std::move(model));
            };
            if (exclusions)
            {
                for (const user_exclusion& item : editor.draft.exclusions)
                {
                    auto [count, warn] { list_count(editor, item.id, item.enabled, has_result) };
                    const std::u8string title { item.pattern.empty() ? item.id : item.pattern };
                    const std::u8string detail { std::u8string { user_match_kind_name(item.kind) } + (item.note.empty() ? std::u8string {} : u8" · " + item.note) };
                    push({
                        .key = item.id
                        , .title = title
                        , .mono_title = true
                        , .pattern_title = item.pattern.empty() == false
                        , .id = item.id
                        , .detail = detail
                        , .count = std::move(count)
                        , .warn = warn
                        , .enabled = item.enabled
                        , .dirty = rule_item_dirty(saved, editor.draft, item.id)
                    }, title, title + u8" — " + detail);
                }
            }
            else
            {
                for (const user_artifact_rule& item : editor.draft.rules)
                {
                    auto [count, warn] { list_count(editor, item.id, item.enabled, has_result) };
                    const std::u8string title { rule_display_name(item) };
                    // 패턴이 비면(막 추가함) "폴더 이름 ·"로 끝나지 않게 구분점도 함께 뺀다.
                    const std::u8string detail { std::u8string { user_match_kind_name(item.kind) } + (item.pattern.empty() ? std::u8string {} : u8" · " + item.pattern) };
                    const bool named { item.name.empty() == false };
                    push({
                        .key = item.id
                        , .title = title
                        , .pattern_title = named == false && item.pattern.empty() == false
                        , .id = item.id
                        , .detail = detail
                        , .detail_pattern = item.pattern
                        , .count = std::move(count)
                        , .warn = warn
                        , .enabled = item.enabled
                        , .dirty = rule_item_dirty(saved, editor.draft, item.id)
                    }, title, named ? title + u8" — " + detail : detail);
                }
            }

            const std::u8string owner { exclusions ? rules_exclusion_list_owner : rules_list_owner };
            const std::u8string selected { exclusions ? editor.selected_exclusion : editor.selected_rule };
            const rules_tab tab { exclusions ? rules_tab::exclusions : rules_tab::conditions };
            luil::virtual_list_config config {};
            config.owner = owner;
            config.items = std::move(items);
            config.selected = selected;
            config.cursor = selected;
            config.row_height = list_row_height;
            config.scroll_offset = editor.list_scroll;
            config.overscan = 2;
            config.build_row = [models, owner, tab](const luil::virtual_list_item&, const std::size_t index, bool) -> std::unique_ptr<luil::ui_element>
            {
                if (index >= models->size())
                    return nullptr;
                const list_row_model& model { (*models)[index] };
                auto row { make_row(u8"rules-row:" + model.key, 10.0f, luil::edge_insets::symmetric(8.0f, 0.0f)) };
                auto toggle {
                    make_switch(u8"rules-enabled:" + model.key, tr(u8"rules.enabled_title", { { u8"name", model.title } }), model.enabled
                        , luil::make_message_action(rules_set_enabled_intent { tab, model.key, model.enabled == false })
                        , tab == rules_tab::conditions ? tr(u8"rules.disabled_rule") : tr(u8"rules.disabled_exclusion")
                    )
                };
                // 눌러도 초점은 목록에 남긴다 — 스위치가 초점을 가져가면 그 뒤의 ↑↓·Alt+↑가 목록의 것이 아니다.
                toggle->set_tab_stop(false);
                toggle->set_pointer_focus_target({ luil::ui_element_kind::virtual_list, owner });
                row->add(std::move(toggle), { .length = luil::check_switch_width, .cross_length = luil::check_switch_height });
                row->add_flexible(std::make_unique<list_row_view>(model));
                return row;
            };
            config.select = [tab](const std::u8string& key) { return luil::make_app_action(rules_select_intent { tab, key }); };
            config.move = [tab](const std::u8string& key) { return luil::make_app_action(rules_select_intent { tab, key }); };
            config.scroll = [](const float delta) { return luil::make_app_action(rules_scroll_intent { rules_scroll_target::list, delta }); };
            config.scroll_to = [](const float offset) { return luil::make_app_action(rules_scroll_intent { rules_scroll_target::list, offset, true }); };
            auto list { std::make_unique<luil::virtual_list_element>(std::move(config)) };
            list->set_access_name(exclusions ? tr(u8"rules.exclusions") : tr(u8"rules.conditions"));
            // 목록의 키다(design.md 목록 키). 수식 키 없는 ↑↓는 목록이 커서를 옮긴다.
            //  - Alt+↑↓는 고른 조건의 순서를 바꾼다(창의 "위로"(Alt+↑)로 흐르지 않는다).
            //  - Delete 지우기, Ctrl+N 더하기, Ctrl+D 복제, Space 켜고 끄기.
            list->set_key_handler([tab, selected](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
            {
                const bool plain { event.control == false && event.alt == false && event.shift == false };
                if (event.alt && event.control == false && (event.key == luil::key_code::arrow_up || event.key == luil::key_code::arrow_down))
                {
                    if (tab != rules_tab::conditions)
                        return std::vector<luil::input_action> {};
                    return std::vector<luil::input_action> { luil::make_app_action(rules_move_intent { event.key == luil::key_code::arrow_up ? -1 : 1 }) };
                }
                if (plain && event.key == luil::key_code::delete_forward)
                    return std::vector<luil::input_action> { luil::make_app_action(rules_delete_intent {}) };
                if (plain && event.key == luil::key_code::space && selected.empty() == false)
                    return std::vector<luil::input_action> { luil::make_app_action(rules_toggle_selected_intent { tab }) };
                if (event.control && event.alt == false && event.shift == false && event.key == luil::key_code::key_d)
                    return std::vector<luil::input_action> { luil::make_app_action(rules_duplicate_intent {}) };
                if (plain && event.key == luil::key_code::f2 && selected.empty() == false)
                    return std::vector<luil::input_action> { luil::make_app_action(rules_focus_name_intent {}) };
                return std::nullopt;
            });
            return list;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_list_column(const app_state& state, const rules_editor_state& editor, const bool exclusions, const float width)
        {
            auto column { make_column(exclusions ? u8"rules-exclusion-column" : u8"rules-list-column", 0.0f) };

            auto toolbar { make_row(u8"rules-list-toolbar", 4.0f, luil::edge_insets { 12.0f, 0.0f, 8.0f, 0.0f }) };
            const bool any { exclusions ? editor.draft.exclusions.empty() == false : editor.draft.rules.empty() == false };
            if (exclusions)
            {
                luil::split_button_config add {};
                add.owner = u8"rules-add-exclusion";
                add.look.text = tr(u8"rules.add_exclusion");
                add.look.glyph = luil::codicons::icon_add;
                // 폴더 고르기는 작업 영역이 열려 있어야 하고, 폴더 열기면 스캔이 작업 영역을 찾은 뒤라야 한다(메뉴의 예외 폴더
                // 추가와 같은 조건 — add_exclusion_available). 못 쓰면 본체가 "패턴 직접 입력"이다.
                const bool can_pick { add_exclusion_available(state) };
                add.invoke = can_pick
                    ? luil::make_message_action(rules_pick_folder_intent { true })
                    : luil::make_message_action(rules_add_intent { rules_tab::exclusions });
                add.open = editor.add_menu_open;
                add.set_open = [](const bool open) { return luil::make_app_action(rules_add_menu_intent { open }); };
                add.tooltip = can_pick
                    ? tr(u8"rules.pick_folder")
                    : (state.workspace_path.empty() ? tr(u8"rules.add_pattern") : tr(u8"rules.scan_pattern"));
                add.arrow_name = tr(u8"rules.exclusion_method");
                add.arrow_tooltip = tr(u8"rules.exclusion_menu");
                toolbar->add_fit(std::make_unique<luil::split_button_element>(std::move(add)));
            }
            else if (width < list_text_add_width)
            {
                // 좁은 창: 글자를 빼도 접근 이름은 그대로 "조건 추가"다.
                toolbar->add(icon_button(u8"rules-add", luil::codicons::icon_add, tr(u8"rules.add_condition"), tr(u8"rules.add_condition_hint")
                    , luil::make_message_action(rules_add_intent { rules_tab::conditions }), true
                ), { .length = tool_button_size, .cross_length = tool_button_size });
            }
            else
            {
                auto add { make_text_button(u8"rules-add", tr(u8"rules.add_condition"), luil::text_button_visual::normal, luil::codicons::icon_add, luil::make_message_action(rules_add_intent { rules_tab::conditions })) };
                add->set_tooltip(tr(u8"rules.add_condition_hint"));
                toolbar->add_fit(std::move(add));
            }
            toolbar->add_flexible_gap();
            const luil::stack_item tool { .length = tool_button_size, .cross_length = tool_button_size };
            if (exclusions == false)
            {
                const auto at { std::ranges::find_if(editor.draft.rules, [&editor](const user_artifact_rule& rule) { return rule.id == editor.selected_rule; }) };
                const bool first { at == editor.draft.rules.begin() };
                const bool last { at == editor.draft.rules.end() || at + 1 == editor.draft.rules.end() };
                toolbar->add(icon_button(u8"rules-up", luil::codicons::icon_arrow_up, tr(u8"rules.move_up")
                    , tr(u8"rules.move_up_hint")
                    , luil::make_message_action(rules_move_intent { -1 }), any && first == false
                ), tool);
                toolbar->add(icon_button(u8"rules-down", luil::codicons::icon_arrow_down, tr(u8"rules.move_down"), tr(u8"rules.move_down_hint")
                    , luil::make_message_action(rules_move_intent { 1 }), any && last == false
                ), tool);
            }
            const std::u8string noun { exclusions ? tr(u8"rules.exclusion") : tr(u8"rules.condition") };
            toolbar->add(icon_button(u8"rules-duplicate", luil::codicons::icon_copy, tr(u8"rules.duplicate", { { u8"kind", noun } }), tr(u8"rules.duplicate_hint", { { u8"kind", noun } })
                , luil::make_message_action(rules_duplicate_intent {}), any
            ), tool);
            toolbar->add(icon_button(u8"rules-delete", luil::codicons::icon_trash, tr(u8"rules.delete", { { u8"kind", noun } }), tr(u8"rules.delete_hint", { { u8"kind", noun } })
                , luil::make_message_action(rules_delete_intent {}), any
            ), tool);
            column->add(std::move(toolbar), list_toolbar_height);

            auto list_frame { make_column(u8"rules-list-frame", 0.0f, luil::edge_insets::symmetric(list_margin, 0.0f)) };
            list_frame->add_flexible(make_item_list(state, editor, exclusions));
            column->add_flexible(std::move(list_frame));

            // 아래 상태 줄: "조건 4개 · 켜짐 3개 · 위에 있는 조건이 먼저".
            std::size_t total { 0 };
            std::size_t on { 0 };
            if (exclusions)
            {
                total = editor.draft.exclusions.size();
                on = static_cast<std::size_t>(std::ranges::count_if(editor.draft.exclusions, [](const user_exclusion& item) { return item.enabled; }));
            }
            else
            {
                total = editor.draft.rules.size();
                on = static_cast<std::size_t>(std::ranges::count_if(editor.draft.rules, [](const user_artifact_rule& item) { return item.enabled; }));
            }
            std::u8string status { exclusions
                ? tr(u8"rules.exclusion_status", { { u8"total", format_count(total) }, { u8"on", format_count(on) } })
                : tr(u8"rules.condition_status", { { u8"total", format_count(total) }, { u8"on", format_count(on) } })
            };
            // 좁은 목록(창 최소)에서는 꼬리가 "위에 있는 조…"로 잘려 뜻이 사라진다. 그때는 꼬리를 빼고 툴팁이 말한다.
            if (exclusions == false && width >= list_width)
                status += tr(u8"rules.first_wins");
            auto status_row { make_row(u8"rules-list-status-row", 0.0f, luil::edge_insets::symmetric(14.0f, 0.0f)) };
            auto status_label { make_label(u8"rules-list-status", std::move(status), 11.0f, luil::label_color_role::dim) };
            status_label->set_tooltip(exclusions
                ? tr(u8"rules.priority_exclusion")
                : tr(u8"rules.priority_condition")
            );
            // 방금 지운 것이 있으면 6초 동안 상태 줄이 그것을 말하고 되돌리기를 건다.
            const bool deleted { editor.deleted.has_value() && editor.deleted->tab == (exclusions ? rules_tab::exclusions : rules_tab::conditions) };
            if (deleted)
            {
                const std::u8string id { editor.deleted->rule.has_value() ? editor.deleted->rule->id : editor.deleted->exclusion->id };
                status_row->add_fit(make_label(u8"rules-list-deleted", tr(u8"rules.deleted", { { u8"id", id } }), 11.0f, luil::label_color_role::dim));
                status_row->add_gap(8.0f);
                auto undo { make_text_button(u8"rules-undo-delete", tr(u8"rules.undo"), luil::text_button_visual::link, 0, luil::make_message_action(rules_undo_delete_intent {})) };
                undo->set_cursor(luil::ui_cursor::hand);
                undo->set_tooltip(tr(u8"rules.restore", { { u8"id", id } }));
                status_row->add_fit(std::move(undo));
                status_row->add_flexible_gap();
            }
            else
            {
                status_row->add_flexible(std::move(status_label));
            }
            column->add(bordered(u8"rules-list-status-panel", std::move(status_row), { .top = true, .right = false, .bottom = false, .left = false }), list_status_height);
            return bordered(u8"rules-list-panel", std::move(column), { .top = false, .right = true, .bottom = false, .left = false });
        }

        // ── 편집 폼 ──────────────────────────────────────────────

        // pattern이면 제목이 패턴이다(예외, 이름 없는 조건). mono면 고정폭으로 그린다(예외).
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_form_header(
            std::u8string title
            , const bool mono
            , const bool pattern
            , const std::u8string& id
            , const bool enabled
            , const rules_tab tab
        )
        {
            // 제목(이름 또는 패턴)은 남은 폭까지만 쓰고 줄임표로 줄인다. 붙여 넣은 긴 절대 경로도 ID·"켜짐"·스위치를 밀어내지 않는다(title_row).
            //  - 경로·패턴은 앞(작업 영역)과 끝(폴더 이름)이 다 뜻이 있어 가운데를 줄인다. 툴팁이 전체 제목이다.
            auto row { std::make_unique<title_row>(u8"rules-form-header", 8.0f, 120.0f) };
            const bool same_as_id { title == id };
            if (mono)
            {
                auto text {
                    std::make_unique<mono_text>(u8"rules-form-title", title, 13.0f
                        , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.primary_foreground; }
                        , luil::text_elide::middle
                    )
                };
                text->set_tooltip(std::move(title));
                row->set_name(std::move(text));
            }
            else if (pattern)
            {
                row->set_name(make_path_label(u8"rules-form-title", std::move(title), 13.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            }
            else
            {
                auto label { make_label(u8"rules-form-title", title, 13.0f, luil::label_color_role::primary, luil::font_weight::semibold) };
                label->set_tooltip(std::move(title));
                row->set_name(std::move(label));
            }
            // 이름이 비어 제목이 곧 ID면 배지를 두지 않는다("US-4 · US-4"로 겹쳐 읽힌다).
            if (same_as_id == false)
            {
                auto badge {
                    std::make_unique<pill_badge>(u8"rules-form-id", id
                        , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.input_background; }
                        , secondary_color()
                    )
                };
                badge->set_tooltip(tab == rules_tab::conditions
                    ? tr(u8"rules.condition_id")
                    : tr(u8"rules.exclusion_id")
                );
                row->add_badge(std::move(badge));
            }
            auto toggle { make_row(u8"rules-form-enabled-row", 8.0f) };
            toggle->add_fit(make_label(u8"rules-form-enabled-label", tr(u8"rules.on"), 12.0f, luil::label_color_role::dim));
            toggle->add(make_switch(u8"rules-item-enabled", tab == rules_tab::conditions ? tr(u8"rules.condition_enabled") : tr(u8"rules.exclusion_enabled"), enabled
                    , luil::make_message_action(rules_set_enabled_intent { tab, id, enabled == false })
                    , tab == rules_tab::conditions ? tr(u8"rules.disabled_rule") : tr(u8"rules.disabled_exclusion")
                ), { .length = luil::check_switch_width, .cross_length = luil::check_switch_height }
            );
            row->set_trailing(std::move(toggle), 16.0f);
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_text_field(luil::ui_element_kind kind, std::u8string owner, const luil::text::text_edit_state& edit, const std::optional<luil::text_composition_event>& composition
            , luil::text_input_target target, std::u8string placeholder, std::u8string name, std::u8string error)
        {
            luil::text_input_config config {};
            config.placeholder = std::move(placeholder);
            config.invalid = error.empty() == false;
            config.error = std::move(error);
            const std::optional<luil::text_composition_event> mine { composition.has_value() && composition->target == target ? composition : std::nullopt };
            auto field { std::make_unique<luil::text_input_element>(luil::ui_element_id { kind, std::move(owner) }, luil::make_text_input_view(edit, mine, target), std::move(config)) };
            field->set_access_name(std::move(name));
            // 패턴 칸을 떠나면 그때까지 친 패턴을 검사한다(design.md 패턴 검사).
            if (target == target_rules_pattern)
                field->set_focus_leave_action(luil::make_message_action(rules_pattern_left_intent {}));
            return field;
        }


        // 칸 아래에 보일 패턴 오류다. 빈 패턴은 저장을 누른 뒤부터 보인다 — 새 항목을 만들자마자 오류로 맞지 않는다.
        // 다른 오류는 치는 대로 보이고 고치는 대로 사라진다.
        [[nodiscard]] std::u8string shown_pattern_error(const rules_editor_state& editor, const user_match_kind kind, const std::u8string& pattern, const bool exclusion)
        {
            if (pattern.empty() && editor.reveal_errors == false)
                return {};
            // 치는 동안 새로 생긴 오류는 칸을 떠나거나 저장을 누를 때 보인다. 빈 패턴은 위에서 저장을 누른 뒤로 따로 가른다.
            if (pattern.empty() == false && editor.pattern_checked == false)
                return {};
            return pattern_error(kind, pattern, exclusion);
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_empty_form(const bool exclusions)
        {
            auto column { make_column(u8"rules-form-empty", 6.0f, luil::edge_insets::symmetric(form_padding_x, 0.0f)) };
            column->add_flexible_gap();
            column->add(make_label(u8"rules-form-empty-title", exclusions ? tr(u8"rules.no_exclusions") : tr(u8"rules.no_conditions"), 13.0f, luil::label_color_role::primary, luil::font_weight::semibold), 20.0f);
            luil::label_config text {};
            text.text = exclusions
                ? tr(u8"rules.empty_exclusions")
                : tr(u8"rules.empty_conditions");
            text.font_size = 12.0f;
            text.wrap = true;
            text.max_lines = 2;
            text.color = luil::label_color_role::dim;
            column->add(std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"rules-form-empty-text" }, std::move(text)), 36.0f);
            auto row { make_row(u8"rules-form-empty-row", 0.0f) };
            row->add_fit(make_text_button(u8"rules-form-empty-add", exclusions ? tr(u8"rules.add_exclusion") : tr(u8"rules.add_condition"), luil::text_button_visual::accent, luil::codicons::icon_add
                , luil::make_message_action(rules_add_intent { exclusions ? rules_tab::exclusions : rules_tab::conditions })
            ));
            row->add_flexible_gap();
            column->add(std::move(row), field_height);
            column->add_flexible_gap();
            return column;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_rule_form(const app_state& state, const rules_editor_state& editor, const user_artifact_rule& rule, const std::u8string& scope)
        {
            column_builder form { make_column(u8"rules-form", 0.0f, luil::edge_insets::symmetric(form_padding_x, form_padding_y)) };
            form.add(make_form_header(rule_display_name(rule), false, rule.name.empty() && rule.pattern.empty() == false, rule.id, rule.enabled, rules_tab::conditions), form_header_height);

            form.gap(form_gap);
            add_field(form, field_row(u8"rules-name", tr(u8"quick.form.name")
                , make_text_field(kind_rules_name, u8"rules-name", editor.name, editor.composition, target_rules_name, tr(u8"quick.form.default_name"), tr(u8"quick.form.name"), {})
                , field_height, nullptr
            ));

            form.gap(form_gap);
            add_field(form, field_row(u8"rules-kind", tr(u8"quick.form.match"), kind_choice(rule.kind), luil::choice_toggle_height, hint_label(u8"rules-kind-hint", kind_hint(rule.kind, false))));

            // 패턴 칸: 오류는 칸이 아래 한 줄로 그린다(text_input_config::error). 오류가 없으면 주의·힌트 한 줄이다.
            form.gap(form_gap);
            const std::u8string error { shown_pattern_error(editor, rule.kind, rule.pattern, false) };
            std::unique_ptr<luil::ui_element> hint {};
            // "상대 경로로 바꾸기"는 오류가 아니라 제안이라 칸을 떠나기 전에도 보인다(오류 글은 떠날 때 보인다).
            if (needs_relative_link(rule.kind, rule.pattern))
            {
                hint = relative_link();
            }
            else if (error.empty())
            {
                const std::u8string duplicate { duplicate_rule_of(editor.draft, rule.id) };
                const rules_item_preview* const preview { item_preview(editor, rule.id) };
                // 넓다는 경고는 지금 글로 센 미리 보기로만 낸다. `*`를 `build`로 고친 뒤 다시 세기 전까지 옛 수로 경고하지 않는다.
                const bool fresh { editor.preview_revision == editor.draft_revision };
                const std::u8string broad { preview != nullptr && fresh ? broad_pattern_warning(rule.kind, rule.pattern, *preview) : std::u8string {} };
                if (duplicate.empty() == false)
                    hint = hint_label(u8"rules-pattern-hint", tr(u8"rules.duplicate_rule", { { u8"id", duplicate } }), true);
                else if (broad.empty() == false)
                    hint = hint_label(u8"rules-pattern-hint", broad, true);
                else
                    hint = hint_label(u8"rules-pattern-hint", pattern_hint(rule.kind));
            }
            auto pattern { make_text_field(kind_rules_pattern, std::u8string { rules_pattern_owner }, editor.pattern, editor.composition, target_rules_pattern, pattern_placeholder(rule.kind), tr(u8"quick.form.pattern"), error) };
            const float pattern_height { field_height + (error.empty() ? 0.0f : luil::text_input_error_height) };
            add_field(form, field_row(u8"rules-pattern", tr(u8"quick.form.pattern"), std::move(pattern), pattern_height, std::move(hint)));

            form.gap(form_gap);
            add_field(form, scope_row(rule.workspace, scope, item_preview(editor, rule.id), state.workspace_path.empty() == false));

            form.gap(form_gap);
            form.add(std::make_unique<sub_header>(u8"rules-verdict-header", tr(u8"rules.classification")), hint_height);

            form.gap(form_gap);
            luil::dropdown_config category {};
            category.owner = u8"rules-category";
            category.text = std::u8string { category_name(rule.category) };
            category.open = editor.category_open;
            category.set_open = [](const bool open) { return luil::make_app_action(rules_category_open_intent { open }); };
            auto category_row { make_row(u8"rules-category-box", 0.0f) };
            auto dropdown { std::make_unique<luil::dropdown_element>(std::move(category)) };
            // 보조 기술 이름은 라벨이다. 값이 늘 있어 placeholder를 두지 않는다 — 두면 luil이 그 글을 도움말로 한 번 더 읽는다.
            dropdown->set_access_name(tr(u8"rules.category"));
            category_row->add(std::move(dropdown), { .length = category_width, .cross_length = luil::dropdown_height });
            category_row->add_flexible_gap();
            add_field(form, field_row(u8"rules-category", tr(u8"rules.category"), std::move(category_row), field_height, nullptr));

            form.gap(form_gap);
            luil::choice_group_config grade {};
            grade.owner = u8"rules-grade";
            grade.style = luil::choice_style::toggle;
            grade.items = {
                { .value = u8"C", .label = tr(u8"quick.form.certain") }
                , { .value = u8"H", .label = tr(u8"quick.form.candidate") }
                , { .value = u8"M", .label = tr(u8"quick.form.review") }
            };
            grade.selected = rule.grade == confidence::certain ? u8"C" : (rule.grade == confidence::medium ? u8"M" : u8"H");
            grade.select = [](const std::u8string& value)
            {
                const confidence next { value == u8"C" ? confidence::certain : (value == u8"M" ? confidence::medium : confidence::high) };
                return luil::make_app_action(rules_set_grade_intent { next });
            };
            grade.name = tr(u8"quick.form.grade");
            auto grade_row { make_row(u8"rules-grade-box", 0.0f) };
            grade_row->add_fit(std::make_unique<luil::choice_group_element>(std::move(grade)));
            grade_row->add_flexible_gap();
            add_field(form, field_row(u8"rules-grade", tr(u8"quick.form.grade"), std::move(grade_row), luil::choice_toggle_height, nullptr));

            form.gap(form_gap);
            luil::choice_group_config cost {};
            cost.owner = u8"rules-cost";
            cost.style = luil::choice_style::toggle;
            cost.items = {
                { .value = u8"R0", .label = tr(u8"quick.form.instant") }
                , { .value = u8"R1", .label = tr(u8"quick.form.rebuild") }
                , { .value = u8"R2", .label = tr(u8"quick.form.download") }
            };
            cost.selected = rule.cost == regen_cost::r0_instant ? u8"R0" : (rule.cost == regen_cost::r2_redownload ? u8"R2" : u8"R1");
            cost.select = [](const std::u8string& value)
            {
                const regen_cost next { value == u8"R0" ? regen_cost::r0_instant : (value == u8"R2" ? regen_cost::r2_redownload : regen_cost::r1_rebuild) };
                return luil::make_app_action(rules_set_cost_intent { next });
            };
            cost.name = tr(u8"quick.form.regeneration_cost");
            auto cost_row { make_row(u8"rules-cost-box", 0.0f) };
            cost_row->add_fit(std::make_unique<luil::choice_group_element>(std::move(cost)));
            cost_row->add_flexible_gap();
            add_field(form, field_row(u8"rules-cost", tr(u8"quick.form.cost"), std::move(cost_row), luil::choice_toggle_height, nullptr));

            form.gap(form_gap);
            luil::check_config checked {};
            checked.owner = u8"rules-default-checked";
            checked.label = tr(u8"quick.form.checked");
            checked.checked = rule.default_checked;
            checked.toggle = luil::make_message_action(rules_set_default_checked_intent { rule.default_checked == false });
            // 비용을 R2로 고르면 힌트가 주의 색으로 바뀐다 — 설정 ▸ 판정이 켜져 있지 않으면 처음부터 체크되지 않는다.
            const bool redownload { rule.cost == regen_cost::r2_redownload && state.settings.check_redownload_by_default == false };
            add_field(form, field_row(u8"rules-default", u8"", std::make_unique<luil::check_element>(std::move(checked)), luil::check_row_height
                , redownload
                    ? hint_label(u8"rules-default-hint", tr(u8"quick.form.enable_download"), true)
                    : hint_label(u8"rules-default-hint", tr(u8"rules.default_policy"))
            ));
            // 창이 낮으면(최소 960×600에서 대화상자 532) 폼이 본문보다 길다. 줄여 자르지 않고 흘린다(design.md "줄어든 본문은 흘린다").
            // 넉넉하면 막대가 서지 않아 지금과 같다.
            luil::scroll_area_config scroll {};
            scroll.owner = u8"rules-form-scroll";
            scroll.content_height = form.height() + form_padding_y * 2.0f;
            scroll.scroll_offset = editor.form_scroll;
            scroll.scroll = [](const float delta) { return luil::make_app_action(rules_scroll_intent { rules_scroll_target::form, delta }); };
            scroll.scroll_to = [](const float offset) { return luil::make_app_action(rules_scroll_intent { rules_scroll_target::form, offset, true }); };
            auto area { std::make_unique<luil::scroll_area_element>(std::move(scroll)) };
            area->set_content(form.take());
            area->set_access_name(tr(u8"rules.condition_edit"));
            return area;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_exclusion_form(const app_state& state, const rules_editor_state& editor, const user_exclusion& exclusion, const std::u8string& scope)
        {
            auto form { make_column(u8"rules-form", 0.0f, luil::edge_insets::symmetric(form_padding_x, form_padding_y)) };
            form->add(make_form_header(exclusion.pattern.empty() ? exclusion.id : exclusion.pattern, true, exclusion.pattern.empty() == false, exclusion.id, exclusion.enabled, rules_tab::exclusions), form_header_height);

            form->add_gap(form_gap);
            add_field(*form, field_row(u8"rules-kind", tr(u8"quick.form.match"), kind_choice(exclusion.kind), luil::choice_toggle_height, hint_label(u8"rules-kind-hint", kind_hint(exclusion.kind, true))));

            form->add_gap(form_gap);
            std::u8string error { shown_pattern_error(editor, exclusion.kind, exclusion.pattern, true) };
            if (error.empty() && editor.folder_error_id == exclusion.id)
                error = editor.folder_error;
            auto pattern_box { make_row(u8"rules-pattern-box", 6.0f) };
            const float pattern_height { field_height + (error.empty() ? 0.0f : luil::text_input_error_height) };
            pattern_box->add_flexible(make_text_field(kind_rules_pattern, std::u8string { rules_pattern_owner }, editor.pattern, editor.composition, target_rules_pattern, pattern_placeholder(exclusion.kind), tr(u8"quick.form.pattern"), error));
            auto pick {
                make_text_button(u8"rules-pick-folder", tr(u8"rules.choose_folder"), luil::text_button_visual::normal, luil::codicons::icon_folder_opened
                    , luil::make_message_action(rules_pick_folder_intent { false }), add_exclusion_available(state)
                )
            };
            if (state.workspace_path.empty())
                pick->set_tooltip(tr(u8"rules.open_to_choose"));
            else if (add_exclusion_available(state) == false)
                pick->set_tooltip(tr(u8"rules.wait_to_choose"));
            else
                pick->set_tooltip(tr(u8"rules.relative_folder"));
            auto pick_column { make_column(u8"rules-pick-column", 0.0f) };
            pick_column->add(std::move(pick), field_height);
            pick_column->add_flexible_gap();
            pattern_box->add_fit(std::move(pick_column));
            std::unique_ptr<luil::ui_element> pattern_hint_element {};
            if (needs_relative_link(exclusion.kind, exclusion.pattern))
                pattern_hint_element = relative_link();
            else if (error.empty())
                pattern_hint_element = hint_label(u8"rules-pattern-hint", pattern_hint(exclusion.kind));
            add_field(*form, field_row(u8"rules-pattern", tr(u8"quick.form.pattern"), std::move(pattern_box), pattern_height, std::move(pattern_hint_element)));

            form->add_gap(form_gap);
            add_field(*form, scope_row(exclusion.workspace, scope, item_preview(editor, exclusion.id), state.workspace_path.empty() == false
                , exclusion_scope_locked(state, exclusion)
            ));

            form->add_gap(form_gap);
            luil::text_area_config note {};
            note.placeholder = tr(u8"quick.form.note_example");
            const std::optional<luil::text_composition_event> mine { editor.composition.has_value() && editor.composition->target == target_rules_note ? editor.composition : std::nullopt };
            auto area { std::make_unique<luil::text_area_element>(luil::ui_element_id { kind_rules_note, u8"rules-note" }, luil::make_text_input_view(editor.note, mine, target_rules_note), std::move(note)) };
            area->set_access_name(tr(u8"quick.form.note"));
            add_field(*form, field_row(u8"rules-note", tr(u8"quick.form.note"), std::move(area), note_height
                , hint_label(u8"rules-note-hint", tr(u8"rules.reason_hint"))
            ));

            form->add_flexible_gap();
            // 안내 상자: 보호(P)와 나눠 지우기.
            auto box { make_row(u8"rules-protect-note", 8.0f, luil::edge_insets::symmetric(10.0f, 8.0f)) };
            auto glyph_column { make_column(u8"rules-protect-glyph-column", 0.0f) };
            glyph_column->add(std::make_unique<glyph_mark>(u8"rules-protect-glyph", luil::codicons::icon_shield, 16.0f
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.accent; }
            ), 18.0f);
            glyph_column->add_flexible_gap();
            box->add(std::move(glyph_column), 18.0f);
            auto lines { make_column(u8"rules-protect-lines", 0.0f) };
            lines->add(make_label(u8"rules-protect-line-1", tr(u8"rules.protection"), 11.0f, luil::label_color_role::dim), hint_height);
            lines->add(make_label(u8"rules-protect-line-2", tr(u8"rules.partial_cleanup"), 11.0f, luil::label_color_role::dim), hint_height);
            box->add_flexible(std::move(lines));
            luil::panel_config frame {};
            frame.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            frame.background = [](const luil::ui_color_palette& palette) { return palette.window_background; };
            frame.corner_radius = 4.0f;
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"rules-protect-panel" }, std::move(frame)) };
            panel->set_content(std::move(box));
            form->add(std::move(panel), hint_height * 2.0f + 16.0f);
            return form;
        }

        // ── 미리 보기 열 ──────────────────────────────────────────────

        [[nodiscard]] std::u8string summary_text(const rules_item_preview& item)
        {
            if (item.count == 0)
                return tr(u8"quick.empty");
            if (item.files == 0)
                return tr(u8"quick.matching_folders", { { u8"count", format_count(item.count) }, { u8"size", format_bytes(item.bytes) } });
            if (item.directories == 0)
                return tr(u8"quick.matching_files", { { u8"count", format_count(item.count) }, { u8"size", format_bytes(item.bytes) } });
            return tr(u8"rules.matching", { { u8"count", format_count(item.count) }, { u8"size", format_bytes(item.bytes) } });
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_group_header(const std::u8string& owner, const rules_preview_group_view& group, const bool narrow)
        {
            const std::u8string count { group.count_items
                ? tr(u8"rules.item_size", { { u8"count", format_count(group.count) }, { u8"size", format_bytes(group.bytes) } })
                : tr(u8"rules.match_size", { { u8"count", format_count(group.count) }, { u8"size", format_bytes(group.bytes) } })
            };
            // 좁은 열(창 최소)에서는 제목 옆 수치가 "121 M"처럼 잘린다. 수치를 둘째 줄로 내린다.
            //  - 오른쪽 글("처음 체크")도 둘째 줄의 수치 오른쪽에 둔다. 제목 줄에 두면 긴 제목("짐작 판정을 대신합니다")과 함께
            //    열 폭을 넘어 글이 잘렸다.
            //  - 줄 높이는 11px 라벨이 바라는 높이(preview_narrow_line)다. 낮으면 둘째 줄이 제목과 겹치고 아래 구분선에 붙는다.
            //  - 큰 글자 크기에서는 한 줄에 다 들지 않는다. 제목과 수치는 끝을 줄이고(잘린 글은 툴팁), "처음 체크"는 줄지 않는다.
            //    줄지 않으면 오른쪽 글이 열 끝을 넘어 잘렸다.
            if (narrow)
            {
                const float line_height { preview_narrow_line() };
                const luil::stack_item shrinking { .fit = true, .shrink = true };
                auto lines { make_column(owner, 0.0f) };
                auto top { make_row(owner + u8"-top", 6.0f) };
                top->add(make_label(owner + u8"-title", group.title, 11.0f, luil::label_color_role::primary, luil::font_weight::semibold), shrinking);
                top->add_flexible_gap();
                lines->add(std::move(top), line_height);
                auto bottom { make_row(owner + u8"-bottom", 6.0f) };
                bottom->add(make_label(owner + u8"-count", std::move(count), 11.0f, luil::label_color_role::dim), shrinking);
                bottom->add_flexible_gap();
                if (group.trailing.empty() == false)
                    bottom->add_fit(make_label(owner + u8"-trailing", group.trailing, 11.0f, luil::label_color_role::dim));
                lines->add(std::move(bottom), line_height);
                return bordered(owner + u8"-panel", std::move(lines), { .top = false, .right = false, .bottom = true, .left = false }, true);
            }
            auto row { make_row(owner, 6.0f) };
            row->add_fit(make_label(owner + u8"-title", group.title, 11.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            row->add_fit(make_label(owner + u8"-count", std::move(count), 11.0f, luil::label_color_role::dim));
            row->add_flexible_gap();
            if (group.trailing.empty() == false)
                row->add_fit(make_label(owner + u8"-trailing", group.trailing, 11.0f, luil::label_color_role::dim));
            // 미리 보기 열은 window_background다. 패널 바탕을 비우면 surface_background가 되어 띠처럼 보이므로 열과 같은 바탕을 준다.
            return bordered(owner + u8"-panel", std::move(row), { .top = false, .right = false, .bottom = true, .left = false }, true);
        }

        // 미리 보기 본문(묶음과 줄)이다. 쌓은 높이를 함께 돌려준다.
        [[nodiscard]] std::pair<std::unique_ptr<luil::ui_element>, float> make_preview_groups(const rules_item_preview& item, const bool clickable, const bool narrow)
        {
            column_builder body { make_column(u8"rules-preview-groups", 0.0f) };
            for (std::size_t index { 0 }; index < item.groups.size(); ++index)
            {
                const rules_preview_group_view& group { item.groups[index] };
                const std::u8string owner { u8"rules-preview-group-" + format_count(index) };
                body.gap(index == 0 ? 8.0f : 12.0f);
                body.add(make_group_header(owner, group, narrow), narrow ? preview_narrow_group_height() : preview_group_height);
                for (const rules_preview_row& row : group.rows)
                    body.add(std::make_unique<preview_row_view>(row, clickable), preview_row_height);
                if (group.count > group.rows.size())
                    body.add(make_label(owner + u8"-more", tr(u8"rules.more", { { u8"count", format_count(group.count - group.rows.size()) } }), 11.0f, luil::label_color_role::dim), preview_row_height);
            }
            if (item.note.empty() == false)
            {
                body.gap(8.0f);
                luil::label_config note {};
                note.text = item.note;
                note.font_size = 11.0f;
                // 좁은 열에서는 두 줄에 다 들지 않는다("…다른 작업 영역…"에서 끊겨 뜻이 사라진다). 흘리는 칸 안이라 줄을 넉넉히 둔다.
                const int lines { narrow ? 4 : 2 };
                note.wrap = true;
                note.max_lines = lines;
                note.color = luil::label_color_role::dim;
                body.add(std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"rules-preview-note" }, std::move(note)), hint_height * static_cast<float>(lines));
            }
            const float height { body.height() };
            return { body.take(), height };
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_preview_column(const app_state& state, const rules_editor_state& editor, const std::u8string& id, const std::u8string& workspace_scope, const float width)
        {
            // 창 최소에서 열이 줄면(preview_min_width 쪽) 글을 더 여러 줄로 감싼다.
            const bool narrow { width < preview_width - 40.0f };
            const bool exclusions { editor.tab == rules_tab::exclusions };
            const bool dirty { count_rule_changes(state.settings.user_rules, editor.draft) != 0 };
            const bool item_dirty { rule_item_dirty(state.settings.user_rules, editor.draft, id) };
            const bool computing { state.result != nullptr && state.stage == app_stage::main && editor.preview_revision != editor.draft_revision };
            auto column { make_column(u8"rules-preview", 0.0f, luil::edge_insets::symmetric(preview_padding_x, preview_padding_y)) };

            auto header { make_row(u8"rules-preview-header", 6.0f) };
            header->add_fit(make_label(u8"rules-preview-title", tr(u8"rules.preview"), 12.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            // 좁은 열에서는 작업 영역 배지를 빼고 "저장 전"을 남긴다 — 둘이 함께 서면 "저장 전"이 열 밖으로 밀린다. 작업 영역은 창 제목에 있다.
            if (state.workspace_name.empty() == false && narrow == false)
            {
                header->add_fit(std::make_unique<pill_badge>(u8"rules-preview-workspace", state.workspace_name
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.input_background; }
                    , secondary_color()
                ));
            }
            header->add_flexible_gap();
            if (computing)
            {
                header->add(std::make_unique<luil::spinner_element>(luil::ui_element_id { kind_mark, u8"rules-preview-spinner" }, luil::spinner_config { .name = tr(u8"rules.counting"), .size = 12.0f })
                    , { .length = 14.0f, .cross_length = 14.0f }
                );
            }
            if (item_dirty || dirty)
            {
                auto badge {
                    std::make_unique<pill_badge>(u8"rules-preview-draft", tr(u8"rules.draft")
                        , [](const luil::ui_color_palette& palette, luil::color_theme) { return luil::with_alpha(palette.accent, 0.18f); }
                        , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.accent; }
                    )
                };
                badge->set_tooltip(tr(u8"rules.draft_hint"));
                header->add_fit(std::move(badge));
            }
            else
            {
                header->add_fit(make_label(u8"rules-preview-saved", tr(u8"rules.saved"), 11.0f, luil::label_color_role::dim));
            }
            column->add(std::move(header), 24.0f);

            const rules_item_preview* const item { item_preview(editor, id) };
            std::u8string message {};
            std::u8string scope {};
            if (state.result == nullptr && state.stage != app_stage::scanning)
            {
                message = tr(u8"rules.open_to_preview");
            }
            else if (state.stage == app_stage::scanning)
            {
                message = tr(u8"rules.wait_for_scan");
            }
            else if (item == nullptr)
            {
                message = tr(u8"quick.form.counting_short");
            }
            else if (item->out_of_scope)
            {
                message = tr(u8"rules.out_of_scope");
                scope = workspace_scope;
            }

            if (message.empty() == false)
            {
                column->add_gap(6.0f);
                luil::label_config text {};
                text.text = std::move(message);
                text.font_size = 12.0f;
                text.wrap = true;
                text.max_lines = scope.empty() ? 3 : 2;
                text.color = luil::label_color_role::dim;
                auto label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"rules-preview-message" }, std::move(text)) };
                if (scope.empty())
                {
                    column->add(std::move(label), 54.0f);
                }
                else
                {
                    // 범위는 경로다. 문장 뒤에 이어 감싸면 끝 폴더 이름이 셋째 줄 밖으로 밀려 잘렸다. 문장 아래 제 줄에 두고 가운데를
                    // 줄인다(make_path_hint).
                    //  - 묶음은 맞춤 높이다(문장 줄 수 × 줄 높이 + 범위 줄). 높이를 고정하면 좁은 열이나 큰 글자 크기에서 문장이 두 줄이 될 때
                    //    문장 상자만 줄고, 라벨은 줄을 상자로 자르지 않아 둘째 줄이 범위 줄 위에 그려진다. 남는 자리는 아래 flexible gap이 받는다.
                    auto block { make_column(u8"rules-preview-message-block", 0.0f) };
                    block->add_fit(std::move(label));
                    block->add(make_path_hint(u8"rules-preview-scope", tr(u8"rules.scope_prefix"), scope, 12.0f), 18.0f);
                    column->add_fit(std::move(block));
                }
                column->add_flexible_gap();
            }
            else
            {
                column->add_gap(6.0f);
                auto summary { make_label(u8"rules-preview-summary", summary_text(*item), 15.0f, luil::label_color_role::primary, luil::font_weight::semibold) };
                column->add(std::move(summary), 22.0f);
                if (exclusions == false && item->fraction >= 0.0)
                {
                    column->add_gap(8.0f);
                    column->add(std::make_unique<ratio_bar>(u8"rules-preview-ratio", item->fraction), 6.0f);
                }
                // 저장한 것만 누를 수 있다. 사본의 줄은 아직 판정이 아니다.
                auto [groups, content_height] { make_preview_groups(*item, dirty == false, narrow) };
                luil::scroll_area_config scroll {};
                scroll.owner = u8"rules-preview-scroll";
                scroll.content_height = content_height;
                scroll.scroll_offset = editor.preview_scroll;
                scroll.scroll = [](const float delta) { return luil::make_app_action(rules_scroll_intent { rules_scroll_target::preview, delta }); };
                scroll.scroll_to = [](const float offset) { return luil::make_app_action(rules_scroll_intent { rules_scroll_target::preview, offset, true }); };
                auto area { std::make_unique<luil::scroll_area_element>(std::move(scroll)) };
                area->set_content(std::move(groups));
                area->set_access_name(tr(u8"rules.groups"));
                column->add_flexible(std::move(area));
            }

            column->add_gap(8.0f);
            auto foot { make_row(u8"rules-preview-foot", 6.0f) };
            foot->add(std::make_unique<glyph_mark>(u8"rules-preview-foot-glyph", luil::codicons::icon_info, 14.0f, secondary_color()), { .length = 14.0f, .cross_length = 16.0f });
            luil::label_config foot_text {};
            foot_text.text = dirty ? tr(u8"rules.draft_footer") : tr(u8"rules.saved_footer");
            foot_text.font_size = 11.0f;
            const int foot_lines { narrow ? 3 : 2 };
            foot_text.wrap = true;
            foot_text.max_lines = foot_lines;
            foot_text.color = luil::label_color_role::dim;
            foot->add_flexible(std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"rules-preview-foot-text" }, std::move(foot_text)));
            column->add(std::move(foot), hint_height * static_cast<float>(foot_lines));
            return bordered(u8"rules-preview-panel", std::move(column), { .top = false, .right = false, .bottom = false, .left = true }, true);
        }

        struct item_columns
        {
            float list { list_width };
            float preview { preview_width };
        };

        // 대화상자 폭(논리 픽셀)에 맞춘 목록·미리 보기 열 폭이다. 폼 열이 form_min_width보다 좁아지면 미리 보기 열부터 줄인다 —
        // 폼의 선택 묶음은 줄면 글이 잘려 읽을 수 없고, 미리 보기의 경로는 가운데를 줄여도 읽힌다.
        [[nodiscard]] item_columns columns_for(const float width)
        {
            item_columns columns {};
            float lack { form_min_width - (width - columns.list - columns.preview) };
            if (lack > 0.0f)
            {
                const float cut { std::min(lack, columns.preview - preview_min_width) };
                columns.preview -= cut;
                lack -= cut;
            }
            if (lack > 0.0f)
                columns.list -= std::min(lack, columns.list - list_min_width);
            return columns;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_item_tab(const app_state& state, const rules_editor_state& editor, const std::u8string& scope, const float width)
        {
            const bool exclusions { editor.tab == rules_tab::exclusions };
            const item_columns columns { columns_for(width) };
            auto row { make_row(exclusions ? u8"rules-exclusions-tab" : u8"rules-conditions-tab", 0.0f) };
            row->add(make_list_column(state, editor, exclusions, columns.list), columns.list);
            if (exclusions)
            {
                const user_exclusion* const item { find_user_exclusion(editor.draft, editor.selected_exclusion) };
                if (item == nullptr)
                {
                    row->add_flexible(make_empty_form(true));
                    return row;
                }
                row->add_flexible(make_exclusion_form(state, editor, *item, scope));
                row->add(make_preview_column(state, editor, item->id, item->workspace, columns.preview), columns.preview);
                return row;
            }
            const user_artifact_rule* const item { find_user_rule(editor.draft, editor.selected_rule) };
            if (item == nullptr)
            {
                row->add_flexible(make_empty_form(false));
                return row;
            }
            row->add_flexible(make_rule_form(state, editor, *item, scope));
            row->add(make_preview_column(state, editor, item->id, item->workspace, columns.preview), columns.preview);
            return row;
        }

        // ── 기본 규칙 탭 ──────────────────────────────────────────────

        [[nodiscard]] bool builtin_on(const rules_editor_state& editor, const std::u8string& id)
        {
            return can_disable_builtin_rule(id) == false
                || std::ranges::find(editor.draft.disabled_rules, id) == editor.draft.disabled_rules.end();
        }

        struct builtin_matches
        {
            std::u8string text {};
            bool any { false };
        };

        [[nodiscard]] builtin_matches builtin_caught(const app_state& state, const rules_editor_state& editor, const std::u8string& id)
        {
            if (builtin_on(editor, id) == false)
                return { tr(u8"rules.off") };
            if (state.result == nullptr || state.stage != app_stage::main || editor.preview == nullptr)
                return { u8"—" };
            const auto found { editor.preview->builtin.find(id) };
            if (found == editor.preview->builtin.end() || found->second.count == 0)
                return { tr(u8"detail.none") };
            return { tr(u8"rules.match_size", { { u8"count", format_count(found->second.count) }, { u8"size", format_bytes(found->second.bytes) } }), true };
        }

        [[nodiscard]] std::u8string fold(std::u8string_view text)
        {
            std::u8string folded { text };
            for (char8_t& c : folded)
            {
                if (c >= u8'A' && c <= u8'Z')
                    c = static_cast<char8_t>(c - u8'A' + u8'a');
            }
            return folded;
        }

        // 기본 규칙 표의 정렬이다. 같은 값이면 카탈로그(ID) 순서를 지킨다.
        void sort_builtin_rows(std::vector<luil::virtual_list_item>& rows, const app_state& state, const rules_editor_state& editor)
        {
            const std::u8string& column { editor.builtin_sort };
            if (column.empty())
                return;
            const std::vector<std::u8string>& ids { builtin_rule_ids() };
            const auto catalog_index = [&ids](const std::u8string& id)
            {
                return static_cast<std::size_t>(std::ranges::find(ids, id) - ids.begin());
            };
            // "지금 잡은 것"은 잡은 크기로 센다. 끈 규칙과 연 곳이 없을 때는 0이다.
            const auto caught_bytes = [&state, &editor](const std::u8string& id) -> std::uint64_t
            {
                if (builtin_on(editor, id) == false || state.result == nullptr || editor.preview == nullptr)
                    return 0;
                const auto found { editor.preview->builtin.find(id) };
                return found == editor.preview->builtin.end() ? 0 : found->second.bytes;
            };
            const auto key_less = [&](const luil::virtual_list_item& left, const luil::virtual_list_item& right)
            {
                const artifact_rule* const a { find_rule(left.key) };
                const artifact_rule* const b { find_rule(right.key) };
                if (a == nullptr || b == nullptr)
                    return false;
                if (column == u8"id")
                    return catalog_index(left.key) < catalog_index(right.key);
                if (column == u8"name")
                    return a->name < b->name;
                if (column == u8"category")
                    return category_name(a->category) < category_name(b->category);
                if (column == u8"grade")
                    return static_cast<int>(a->base_confidence) < static_cast<int>(b->base_confidence);
                if (column == u8"caught")
                    return caught_bytes(left.key) < caught_bytes(right.key);
                return false;
            };
            std::ranges::stable_sort(rows, [&](const luil::virtual_list_item& left, const luil::virtual_list_item& right)
            {
                return editor.builtin_descending ? key_less(right, left) : key_less(left, right);
            });
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_builtin_tab(const app_state& state, const rules_editor_state& editor, const float width)
        {
            auto column { make_column(u8"rules-builtin-tab", 0.0f) };
            const std::vector<std::u8string>& ids { builtin_rule_ids() };
            std::size_t on_count { 0 };
            for (const std::u8string& id : ids)
            {
                if (builtin_on(editor, id))
                    ++on_count;
            }

            auto toolbar { make_row(u8"rules-builtin-toolbar", 8.0f, luil::edge_insets::symmetric(12.0f, 0.0f)) };
            luil::text_input_config search {};
            search.placeholder = tr(u8"rules.search");
            search.leading_glyph = luil::codicons::icon_search;
            const std::optional<luil::text_composition_event> mine { editor.composition.has_value() && editor.composition->target == target_rules_search ? editor.composition : std::nullopt };
            auto field { std::make_unique<luil::text_input_element>(luil::ui_element_id { kind_rules_search, u8"rules-search" }, luil::make_text_input_view(editor.search, mine, target_rules_search), std::move(search)) };
            field->set_access_name(tr(u8"rules.search_builtins"));
            // 한 줄 칸은 Windows에서 Enter를 쓰지 않고 흘린다. 흘리면 대화상자의 Enter(저장)가 받아, 찾으려고 친 Enter가 사본 전체를
            // 저장하고 닫는다. 칸이 삼킨다. Ctrl+Enter(저장)는 그대로 흘린다.
            field->set_key_handler([](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
            {
                if (event.key == luil::key_code::enter && event.control == false)
                    return std::vector<luil::input_action> {};
                return std::nullopt;
            });
            toolbar->add(std::move(field), { .length = search_width, .cross_length = search_height });
            luil::choice_group_config filter {};
            filter.owner = u8"rules-builtin-filter";
            filter.style = luil::choice_style::toggle;
            filter.items = {
                { .value = u8"all", .label = tr(u8"rules.filter_all", { { u8"count", format_count(ids.size()) } }) }
                , { .value = u8"on", .label = tr(u8"rules.filter_on", { { u8"count", format_count(on_count) } }) }
                , { .value = u8"off", .label = tr(u8"rules.filter_off", { { u8"count", format_count(ids.size() - on_count) } }) }
            };
            filter.selected = editor.builtin_filter;
            filter.select = [](const std::u8string& value) { return luil::make_app_action(rules_builtin_filter_intent { value }); };
            filter.name = tr(u8"rules.filter");
            toolbar->add_fit(std::make_unique<luil::choice_group_element>(std::move(filter)));
            // 안내 글은 남는 폭만 받는다. 좁은 창에서는 줄여 보이고(툴팁이 전체 글), "모두 켜기"가 대화상자 밖으로 밀리지 않는다.
            toolbar->add_flexible(make_label(u8"rules-builtin-hint", tr(u8"rules.disabled_hint"), 11.0f, luil::label_color_role::dim));
            auto enable_all {
                make_text_button(u8"rules-enable-all", tr(u8"rules.enable_all"), luil::text_button_visual::normal, luil::codicons::icon_discard
                    , luil::make_message_action(rules_enable_all_builtin_intent {}), editor.draft.disabled_rules.empty() == false
                )
            };
            enable_all->set_tooltip(tr(u8"rules.enable_all_hint"));
            toolbar->add_fit(std::move(enable_all));
            column->add(std::move(toolbar), builtin_toolbar_height);

            // 거르기: 찾기 글(ID·이름, 대소문자 무시)과 켜짐 칩.
            const std::u8string query { fold(editor.search.text) };
            auto rows { std::make_shared<std::vector<luil::virtual_list_item>>() };
            for (const std::u8string& id : ids)
            {
                const artifact_rule* const rule { find_rule(id) };
                if (rule == nullptr)
                    continue;
                const bool on { builtin_on(editor, id) };
                if ((editor.builtin_filter == u8"on" && on == false) || (editor.builtin_filter == u8"off" && on))
                    continue;
                if (query.empty() == false
                    && fold(id).find(query) == std::u8string::npos
                    && fold(rule->name).find(query) == std::u8string::npos
                    && fold(rule->summary).find(query) == std::u8string::npos)
                    continue;
                rows->push_back({ .key = id, .label = id + u8" " + std::u8string { rule->name } });
            }
            sort_builtin_rows(*rows, state, editor);

            // 거르기로 남은 규칙이 없으면 빈 머리글 대신 왜 비었는지를 보인다.
            if (rows->empty())
            {
                auto empty { make_column(u8"rules-builtin-empty", 4.0f, luil::edge_insets::symmetric(16.0f, 24.0f)) };
                luil::label_config head {};
                head.text = tr(u8"rules.no_builtin");
                head.font_size = 12.0f;
                head.weight = luil::font_weight::semibold;
                head.color = luil::label_color_role::primary;
                head.align = luil::text_align::center;
                empty->add(std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"rules-builtin-empty-title" }, std::move(head)), 18.0f);
                luil::label_config body {};
                body.text = query.empty() ? std::u8string { tr(u8"rules.no_builtin_filter") } : tr(u8"rules.no_result", { { u8"query", editor.search.text } });
                body.font_size = 11.0f;
                body.color = luil::label_color_role::dim;
                body.align = luil::text_align::center;
                empty->add(std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"rules-builtin-empty-text" }, std::move(body)), hint_height);
                empty->add_flexible_gap();
                column->add_flexible(bordered(u8"rules-builtin-table-panel", std::move(empty), { .top = true, .right = false, .bottom = false, .left = false }));
                return column;
            }

            luil::table_config table {};
            table.owner = std::u8string { rules_builtin_table_owner };
            // 머리글을 눌러 ID·이름·분류·등급·지금 잡은 것으로 정렬한다. 처음은 카탈로그(ID) 순서다.
            const auto sort_of = [&editor](const std::u8string_view key)
            {
                if (editor.builtin_sort != key)
                    return luil::sort_direction::none;
                return editor.builtin_descending ? luil::sort_direction::descending : luil::sort_direction::ascending;
            };
            // 설명 열은 남는 폭이다. table_column에는 늘어나는 폭이 없어 대화상자 폭에서 앞 열들과 흘림 막대를 뺀다.
            constexpr float fixed_columns { 58.0f + 64.0f + 204.0f + 104.0f + 50.0f + 62.0f + 122.0f };
            const float summary_width { std::max(160.0f, width - fixed_columns - 16.0f) };
            table.columns = {
                { .key = u8"on", .header = tr(u8"rules.on"), .width = 58.0f, .min_width = 58.0f, .resizable = false, .sortable = false }
                , { .key = u8"id", .header = u8"ID", .width = 64.0f, .min_width = 64.0f, .sort = sort_of(u8"id"), .resizable = false }
                , { .key = u8"name", .header = tr(u8"quick.form.name"), .width = 204.0f, .min_width = 120.0f, .sort = sort_of(u8"name"), .resizable = false }
                , { .key = u8"category", .header = tr(u8"rules.category"), .width = 104.0f, .min_width = 80.0f, .sort = sort_of(u8"category"), .resizable = false }
                , { .key = u8"grade", .header = tr(u8"quick.form.grade"), .width = 50.0f, .min_width = 50.0f, .sort = sort_of(u8"grade"), .resizable = false }
                , { .key = u8"cost", .header = tr(u8"quick.form.cost"), .width = 62.0f, .min_width = 62.0f, .resizable = false, .sortable = false }
                , { .key = u8"caught", .header = tr(u8"rules.matches"), .width = 122.0f, .min_width = 100.0f, .sort = sort_of(u8"caught"), .resizable = false }
                , { .key = u8"summary", .header = tr(u8"rules.description"), .width = summary_width, .min_width = 120.0f, .resizable = false, .sortable = false }
            };
            table.sort_request = [](const std::u8string& column) { return luil::make_app_action(rules_builtin_sort_intent { column }); };
            luil::virtual_list_config& body { table.rows };
            body.shared_items = rows;
            body.row_height = builtin_row_height;
            body.selected = editor.selected_builtin;
            body.cursor = editor.selected_builtin;
            body.scroll_offset = editor.builtin_scroll;
            body.select = [](const std::u8string& key) { return luil::make_app_action(rules_select_intent { rules_tab::builtin, key }); };
            body.move = [](const std::u8string& key) { return luil::make_app_action(rules_select_intent { rules_tab::builtin, key }); };
            body.scroll = [](const float delta) { return luil::make_app_action(rules_scroll_intent { rules_scroll_target::builtin, delta }); };
            body.scroll_to = [](const float offset) { return luil::make_app_action(rules_scroll_intent { rules_scroll_target::builtin, offset, true }); };

            // 칸의 글과 켜짐은 frame마다 정해진다. 행 짓기가 여러 번 불려도 복사하지 않게 공유한다.
            struct builtin_row_model
            {
                bool on { true };
                bool locked { false };
                builtin_matches caught {};
            };
            auto models { std::make_shared<std::map<std::u8string, builtin_row_model>>() };
            for (const luil::virtual_list_item& item : *rows)
                (*models)[item.key] = { .on = builtin_on(editor, item.key), .locked = can_disable_builtin_rule(item.key) == false, .caught = builtin_caught(state, editor, item.key) };

            table.cell_text = [models](const luil::virtual_list_item& item, std::size_t, const luil::table_column& column) -> std::u8string
            {
                const artifact_rule* const rule { find_rule(item.key) };
                if (rule == nullptr)
                    return {};
                if (column.key == u8"category")
                    return std::u8string { category_name(rule->category) };
                if (column.key == u8"caught")
                {
                    const auto found { models->find(item.key) };
                    return found != models->end() ? found->second.caught.text : std::u8string {};
                }
                if (column.key == u8"summary")
                    return std::u8string { rule->summary };
                return {};
            };
            const std::u8string table_owner { rules_builtin_table_owner };
            // 칸에 단 툴팁(자물쇠·이름·"짐작" 배지·설명)은 모두 누름을 넘긴다. 툴팁만 달면 luil이 그 칸을 hit로 보아
            // (ui_element::interactive) 그 위의 누름이 행에 닿지 않고 행을 고르지 못했다(산출물 표의 이름 칸·자물쇠와 같은 까닭).
            table.build_cell = [models, table_owner](const luil::virtual_list_item& item, std::size_t, const luil::table_column& column, bool) -> std::unique_ptr<luil::ui_element>
            {
                const artifact_rule* const rule { find_rule(item.key) };
                const auto found { models->find(item.key) };
                if (rule == nullptr || found == models->end())
                    return nullptr;
                const builtin_row_model& model { found->second };
                const std::u8string id { column.key + u8":" + item.key };
                if (column.key == u8"on")
                {
                    auto cell { make_row(u8"rules-builtin-on:" + item.key, 0.0f) };
                    cell->add_flexible_gap();
                    if (model.locked)
                    {
                        auto lock { std::make_unique<glyph_mark>(u8"rules-builtin-lock:" + item.key, luil::codicons::icon_lock, 13.0f, secondary_color(), tr(u8"rules.locked", { { u8"id", item.key } })) };
                        lock->set_tooltip(tr(u8"rules.protected_lock"));
                        lock->set_tooltip_passthrough(true);
                        cell->add(std::move(lock), { .length = 16.0f, .cross_length = 16.0f });
                    }
                    else
                    {
                        auto toggle {
                            make_switch(u8"rules-builtin-enabled:" + item.key, tr(u8"rules.builtin_enabled", { { u8"id", item.key }, { u8"name", rule->name } }), model.on
                                , luil::make_message_action(rules_set_enabled_intent { rules_tab::builtin, item.key, model.on == false })
                            )
                        };
                        toggle->set_tab_stop(false);
                        toggle->set_pointer_focus_target({ luil::ui_element_kind::virtual_list, table_owner });
                        cell->add(std::move(toggle), { .length = luil::check_switch_width, .cross_length = luil::check_switch_height });
                    }
                    cell->add_flexible_gap();
                    return cell;
                }
                if (column.key == u8"id")
                    return std::make_unique<mono_text>(u8"rules-builtin-id:" + item.key, item.key, 11.0f, secondary_color());
                if (column.key == u8"name")
                {
                    auto cell { make_row(u8"rules-builtin-name:" + item.key, 6.0f, luil::edge_insets::symmetric(6.0f, 0.0f)) };
                    // colored_text는 칸 안쪽 여백을 스스로 두어 add_fit으로 재면 글이 잘린다. 줄 여백은 cell이 두고 글은 label이다.
                    auto name { make_label(id, std::u8string { rule->name }, 12.0f, model.on ? luil::label_color_role::primary : luil::label_color_role::dim) };
                    name->set_tooltip_passthrough(true);
                    cell->add_fit(std::move(name));
                    if (builtin_rule_is_guess(item.key))
                    {
                        auto badge {
                            std::make_unique<pill_badge>(u8"rules-builtin-guess:" + item.key, tr(u8"rules.guess")
                                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.input_background; }
                                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.primary_foreground; }
                            )
                        };
                        badge->set_tooltip(tr(u8"rules.estimated"));
                        badge->set_tooltip_passthrough(true);
                        cell->add_fit(std::move(badge));
                    }
                    cell->add_flexible_gap();
                    return cell;
                }
                if (column.key == u8"grade")
                {
                    const confidence grade { rule->base_confidence };
                    const bool on { model.on };
                    return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, std::u8string { confidence_letter(grade) }, 12.0f, luil::text_align::center
                        , [grade, on](const luil::ui_color_palette& palette, const luil::color_theme theme) { return on ? grade_color(grade, theme, palette) : palette.secondary_foreground; }
                    );
                }
                if (column.key == u8"cost")
                {
                    const bool guard { rule->base_confidence == confidence::protected_ && rule->cost == regen_cost::r3_irreplaceable };
                    const regen_cost cost { rule->cost };
                    const bool on { model.on };
                    // 보호 규칙은 지울 일이 없어 비용을 말하지 않는다(시안 "—").
                    return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, guard ? std::u8string { u8"—" } : std::u8string { regen_cost_label(cost) }, 12.0f, luil::text_align::center
                        , [cost, on, guard](const luil::ui_color_palette& palette, luil::color_theme) { return on && guard == false ? cost_color(cost, palette) : palette.secondary_foreground; }
                    );
                }
                if (column.key == u8"category")
                    return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, std::u8string { category_name(rule->category) }, 11.0f, luil::text_align::start, secondary_color());
                if (column.key == u8"caught")
                {
                    // 잡은 곳이 있으면 본문 색, "없음"·"꺼짐"·"—"은 보조 색이다.
                    const bool caught { model.caught.any };
                    return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, model.caught.text, 12.0f, luil::text_align::start
                        , [caught](const luil::ui_color_palette& palette, luil::color_theme) { return caught ? palette.primary_foreground : palette.secondary_foreground; }
                    );
                }
                if (column.key == u8"summary")
                {
                    // 칸은 한 줄로 줄인다. 툴팁이 전체 글이다.
                    auto cell { std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, std::u8string { rule->summary }, 11.0f, luil::text_align::start, secondary_color()) };
                    cell->set_tooltip(std::u8string { rule->summary });
                    cell->set_tooltip_passthrough(true);
                    return cell;
                }
                return nullptr;
            };
            auto element { std::make_unique<luil::table_element>(std::move(table)) };
            element->set_access_name(tr(u8"rules.builtin"));
            // 스위치가 있는 행은 고르고 Space를 눌러도 켜고 끈다. 보호(P) 규칙은 driver가 거른다.
            const bool has_selection { editor.selected_builtin.empty() == false };
            element->set_key_handler([has_selection](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
            {
                if (event.key != luil::key_code::space || event.control || event.alt || event.shift || has_selection == false)
                    return std::nullopt;
                return std::vector<luil::input_action> { luil::make_app_action(rules_toggle_selected_intent { rules_tab::builtin }) };
            });
            column->add_flexible(bordered(u8"rules-builtin-table-panel", std::move(element), { .top = true, .right = false, .bottom = false, .left = false }));
            return column;
        }

        // ── 꼬리 ──────────────────────────────────────────────

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_footer(const app_state& state, const rules_editor_state& editor)
        {
            const std::size_t changes { count_rule_changes(state.settings.user_rules, editor.draft) };
            // 칸에 아직 보이지 않는 고른 항목의 오류는 꼬리·저장 꺼짐에서도 뺀다(칸과 같은 때 선다). 저장을 누르면 모두 드러난다.
            const std::u8string unshown { rules_unshown_error_id(editor) };
            const std::size_t errors { count_pattern_errors(editor.draft, nullptr, unshown) };
            auto row { make_row(u8"rules-footer", 8.0f, luil::edge_insets::symmetric(footer_padding_x, 12.0f)) };
            const bool failed { editor.save_error.empty() == false };
            row->add(std::make_unique<glyph_mark>(u8"rules-footer-glyph", failed ? luil::codicons::icon_error : luil::codicons::icon_info, 14.0f
                    , [failed](const luil::ui_color_palette& palette, luil::color_theme) { return failed ? palette.error_accent : palette.secondary_foreground; }
                ), { .length = 14.0f, .cross_length = 16.0f }
            );
            if (failed)
            {
                // 실패 글에는 설정 파일 경로가 붙어 길다. 꼬리 높이는 그대로 두고 툴팁이 전체 글을 보인다(make_label). 다른 꼬리 글과
                // 같은 글 요소라 시작 자리도 같다.
                row->add_flexible(make_label(u8"rules-footer-status", editor.save_error, 11.0f, luil::label_color_role::error));
            }
            else if (errors > 0)
            {
                // "고칠 곳이 N개 있습니다 — <이름>의 패턴". 누르면 그 항목으로 가고 빈 패턴 오류도 보인다(저장을 누른 것과 같다).
                auto link {
                    make_text_button(u8"rules-footer-status", rules_footer_text(state.settings.user_rules, editor.draft, editor.tab, unshown), luil::text_button_visual::link, 0
                        , luil::make_message_action(rules_close_intent { rules_close::save })
                    )
                };
                link->set_cursor(luil::ui_cursor::hand);
                link->set_tooltip(tr(u8"rules.jump_to_error"));
                row->add_fit(std::move(link));
                row->add_flexible_gap();
            }
            else
            {
                row->add_flexible(make_label(u8"rules-footer-status", rules_footer_text(state.settings.user_rules, editor.draft, editor.tab, unshown), 11.0f, luil::label_color_role::dim));
            }
            auto cancel { make_text_button(u8"rules-cancel", tr(u8"quick.form.cancel"), luil::text_button_visual::normal, 0, luil::make_message_action(rules_close_intent { rules_close::cancel })) };
            cancel->set_tooltip(tr(u8"rules.cancel_hint"));
            row->add_fit(std::move(cancel));
            const bool can_save { changes > 0 && errors == 0 };
            auto save { make_text_button(u8"rules-save", tr(u8"rules.save"), luil::text_button_visual::accent, 0, luil::make_message_action(rules_close_intent { rules_close::save }), can_save, true) };
            if (changes == 0)
                save->set_tooltip(tr(u8"rules.unchanged"));
            else if (errors > 0)
                save->set_tooltip(tr(u8"rules.fix_pattern"));
            else
                save->set_tooltip(tr(u8"rules.save_hint"));
            row->add_fit(std::move(save));
            return bordered(u8"rules-footer-panel", std::move(row), { .top = true, .right = false, .bottom = false, .left = false });
        }

        [[nodiscard]] std::u8string scope_hint_path(const app_state& state)
        {
            // driver의 scope_workspace와 같은 함수다. 힌트가 가리키는 곳과 저장되는 범위가 어긋나지 않는다.
            return scope_workspace_path(state);
        }
    }

    std::unique_ptr<luil::ui_element> build_rules_dialog(const app_state& state, const float width, const float height)
    {
        const rules_editor_state& editor { *state.rules };

        luil::modal_host_config config {};
        config.owner = std::u8string { rules_dialog_owner };
        config.name = tr(u8"rules.title");
        // 바깥 누름은 닫지 않는다 — 고친 사본을 실수로 잃는다. Esc·취소·닫기 단추만 닫는다(바꾼 것이 있으면 묻는다).
        config.dismiss = luil::make_message_action(rules_close_intent { rules_close::cancel });
        if (editor.tab == rules_tab::builtin)
            config.focus_entry = { luil::ui_element_kind::virtual_list, std::u8string { rules_builtin_table_owner } };
        else
            config.focus_entry = { luil::ui_element_kind::virtual_list, std::u8string { editor.tab == rules_tab::exclusions ? rules_exclusion_list_owner : rules_list_owner } };
        config.focus_return = dialog_focus_return(state, { kind_button, u8"tool-rules" });
        luil::panel_config surface {};
        surface.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
        surface.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        surface.corner_radius = 8.0f;
        surface.shadow = 0.4f;
        config.surface = std::move(surface);
        config.content_width = std::min(dialog_width, std::max(0.0f, width - screen_margin * 2.0f));
        config.content_height = std::min(dialog_height, std::max(0.0f, height - screen_margin * 2.0f));
        config.edge_margin = screen_margin;

        auto outer { make_column(u8"rules-outer", 0.0f) };
        luil::dialog_caption_config caption {};
        caption.owner = u8"rules-caption";
        caption.title = tr(u8"rules.title");
        caption.title_font_size = 13.0f;
        set_caption_glyph(caption, luil::codicons::icon_law);
        caption.close = luil::make_message_action(rules_close_intent { rules_close::cancel });
        caption.close_tooltip = tr(u8"quick.form.close");
        const float caption_height { luil::dialog_caption_element::height_for(caption) };
        outer->add(std::make_unique<luil::dialog_caption_element>(std::move(caption)), caption_height);
        // 저장이 막힌 실행이다(설정 파일을 읽지 못했거나 깨졌는데 옮기지 못함). 저장해도 이 실행에만 남는다고 머리 아래에 둔다.
        if (settings_save_blocked(state.settings_issue))
            outer->add(make_warning_line(u8"rules-unsaved", std::u8string { settings_unsaved_rules_text() }, { 16.0f, 4.0f, 16.0f, 4.0f }), warning_line_height);
        outer->add(make_tabs(editor, config.content_width), tabs_height + 1.0f);

        const std::u8string scope { scope_hint_path(state) };
        if (editor.tab == rules_tab::builtin)
            outer->add_flexible(make_builtin_tab(state, editor, config.content_width));
        else
            outer->add_flexible(make_item_tab(state, editor, scope, config.content_width));
        outer->add(make_footer(state, editor), footer_height);

        // 대화상자 안의 키다. 칸·목록이 쓰지 않고 흘린 키가 여기로 온다.
        //  - Ctrl+Enter 저장, Ctrl+Tab·Ctrl+Shift+Tab 탭 옮기기, Ctrl+N 더하기.
        //  - 그 밖에 창 명령 표와 맞는 키(F5, Ctrl+A, Alt+↑, Delete …)는 여기서 삼킨다. 대화상자가 떠 있는 동안 창 단축키가
        //    밖으로 새지 않는다. Esc는 흘려 modal_host가 닫기(dismiss)로 받는다.
        const rules_tab tab { editor.tab };
        outer->set_key_handler([tab](const luil::key_pressed_event& event) -> std::optional<std::vector<luil::input_action>>
        {
            if (event.key == luil::key_code::escape)
                return std::nullopt;
            // Enter는 기본 단추(저장)다. 메모 칸은 Enter를 줄 바꿈으로 먼저 쓰므로 거기서는 Ctrl+Enter만 여기 온다.
            if (event.alt == false && event.shift == false && event.key == luil::key_code::enter)
                return std::vector<luil::input_action> { luil::make_app_action(rules_close_intent { rules_close::save }) };
            if (event.control && event.alt == false && event.key == luil::key_code::tab)
                return std::vector<luil::input_action> { luil::make_app_action(rules_tab_intent { next_tab(tab, event.shift) }) };
            if (event.control && event.alt == false && event.shift == false && event.key == luil::key_code::key_n && tab != rules_tab::builtin)
                return std::vector<luil::input_action> { luil::make_app_action(rules_add_intent { tab }) };
            if (luil::match_command(command_table(), event, luil::command_scope::window).has_value())
                return std::vector<luil::input_action> {};
            return std::nullopt;
        });

        auto host { std::make_unique<luil::modal_host_element>(std::move(config)) };
        host->set_content(std::move(outer));
        return host;
    }

    std::unique_ptr<luil::ui_element> build_rules_close_confirm(const app_state& state)
    {
        if (state.modal != modal_kind::rules || state.rules.has_value() == false || state.rules->confirm_close == false)
            return nullptr;
        const bool can_save { count_pattern_errors(state.rules->draft, nullptr) == 0 };
        luil::message_box_config config {};
        config.owner = u8"rules-confirm";
        config.severity = luil::ui_severity::warning;
        config.title = tr(u8"rules.save_prompt");
        config.body = can_save
            ? tr(u8"rules.save_count", { { u8"count", format_count(count_rule_changes(state.settings.user_rules, state.rules->draft)) } })
            : std::u8string { tr(u8"rules.errors_prompt") };
        if (can_save)
            config.buttons.push_back({ .key = u8"save", .text = tr(u8"rules.save"), .role = luil::message_box_role::accept });
        config.buttons.push_back({ .key = u8"discard", .text = tr(u8"rules.dont_save"), .role = luil::message_box_role::normal });
        config.buttons.push_back({ .key = u8"keep", .text = tr(u8"quick.form.cancel"), .role = luil::message_box_role::reject });
        config.result = [](const std::u8string_view key)
        {
            const rules_close close { key == u8"save" ? rules_close::save : (key == u8"discard" ? rules_close::discard : rules_close::keep) };
            return luil::make_app_action(rules_close_intent { close });
        };
        config.outside_dismisses = false;
        config.focus_return = { kind_button, u8"rules-cancel" };
        return luil::make_message_box(std::move(config));
    }

    std::vector<luil::ui_popup> build_rules_popups(const app_state& state, const luil::ui_tree& tree, const float scale, const luil::rect_f client)
    {
        std::vector<luil::ui_popup> popups {};
        if (state.modal != modal_kind::rules || state.rules.has_value() == false)
            return popups;
        const rules_editor_state& editor { *state.rules };
        if (editor.category_open && editor.tab == rules_tab::conditions)
        {
            const luil::ui_element* const field { tree.find({ luil::ui_element_kind::dropdown, u8"rules-category" }) };
            const user_artifact_rule* const rule { find_user_rule(editor.draft, editor.selected_rule) };
            if (field != nullptr && rule != nullptr)
            {
                luil::menu_config menu {};
                menu.owner = u8"rules-category-menu";
                // design.md 조건 폼의 분류 목록과 그 순서다.
                constexpr std::array categories {
                    artifact_category::intermediate
                    , artifact_category::final_output
                    , artifact_category::build_tree
                    , artifact_category::install_output
                    , artifact_category::ide_cache
                    , artifact_category::dependency_cache
                    , artifact_category::cache
                    , artifact_category::temporary
                    , artifact_category::generated_source
                    , artifact_category::test_output
                    , artifact_category::package
                };
                for (const artifact_category category : categories)
                {
                    luil::menu_item_config item {};
                    item.key = format_count(static_cast<std::uint64_t>(category));
                    item.label = std::u8string { category_name(category) };
                    item.kind = luil::menu_item_kind::radio;
                    item.checked = category == rule->category;
                    menu.items.push_back(std::move(item));
                }
                menu.select = [](const std::u8string& key)
                {
                    const auto value { static_cast<artifact_category>(std::stoi(std::string { key.begin(), key.end() })) };
                    return luil::make_app_action(rules_set_category_intent { value });
                };
                menu.default_key = format_count(static_cast<std::uint64_t>(rule->category));
                luil::menu_popup_config popup {};
                popup.id = u8"rules-category-popup";
                popup.scale = scale;
                popup.width = category_width;
                popup.dismiss = [](luil::popup_dismiss_reason) { return luil::make_app_action(rules_category_open_intent { false }); };
                popup.below = luil::field_popup_anchor { .field = field->bounds(), .limit = client };
                popups.push_back(luil::make_menu_popup(std::move(menu), std::move(popup)));
            }
        }
        if (editor.add_menu_open && editor.tab == rules_tab::exclusions)
        {
            const luil::ui_element* const field { tree.find({ luil::ui_element_kind::split_button, u8"rules-add-exclusion" }) };
            if (field != nullptr)
            {
                luil::menu_config menu {};
                menu.owner = u8"rules-add-menu";
                luil::menu_item_config pick {};
                pick.key = u8"pick";
                pick.label = tr(u8"rules.choose_folder");
                pick.icon = luil::codicons::icon_folder_opened;
                pick.enabled = add_exclusion_available(state);
                luil::menu_item_config pattern {};
                pattern.key = u8"pattern";
                pattern.label = tr(u8"rules.enter_pattern");
                pattern.icon = luil::codicons::icon_edit;
                menu.items = { std::move(pick), std::move(pattern) };
                menu.select = [](const std::u8string& key) { return luil::make_app_action(rules_add_menu_select_intent { key }); };
                luil::menu_popup_config popup {};
                popup.id = u8"rules-add-popup";
                popup.scale = scale;
                popup.dismiss = [](luil::popup_dismiss_reason) { return luil::make_app_action(rules_add_menu_intent { false }); };
                popup.below = luil::field_popup_anchor { .field = field->bounds(), .limit = client };
                popups.push_back(luil::make_menu_popup(std::move(menu), std::move(popup)));
            }
        }
        return popups;
    }
}
