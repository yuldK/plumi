#include "presentation/ui/treemap_element.h"
#include "domain/text_catalog.h"

#include "presentation/app_style.h"
#include "presentation/category_colors.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/views/view_parts.h"
#include "presentation/workspace_groups.h"

#include "luil/generated/codicons.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/text_block.h"
#include "luil/ui/ui_tree.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRect.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkTypeface.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace wsc {
    namespace {
        // 칸의 체크 상태(`treemap_view::checked`)를 말하는 꼬리다. 자기 체크면 "체크됨", 품은 후보의 체크면 "후보 체크됨"이다.
        [[nodiscard]] std::u8string checked_suffix(const std::uint8_t checked, const std::u8string_view separator)
        {
            if (checked == treemap_checked)
                return std::u8string { separator } + tr(u8"tile.checked");
            if (checked == treemap_container_checked)
                return std::u8string { separator } + tr(u8"tile.selected");
            return {};
        }

        // 칸 그림의 치수다(논리 픽셀, docs/design.md 트리맵).
        constexpr float tile_corner { 2.0f };
        constexpr float label_font_size { 11.0f };
        constexpr float label_padding_x { 5.0f };
        constexpr float label_padding_y { 2.0f };
        constexpr float label_line_height { 15.0f };
        constexpr float label_gap { 4.0f };
        // 이보다 좁거나 낮은 칸은 글을 그리지 않는다(툴팁만, design.md 크기 지도 "라벨"). 폭 48은 굵은 11px 이름이 서너 글자는
        // 남는 폭이다 — 한두 글자만 남은 "b…" 같은 라벨은 이름이 아니라 잡음이다.
        constexpr float label_minimum_width { 48.0f };
        constexpr float label_minimum_height { 15.0f };
        // "+N" 칸의 글은 이 폭 이상일 때만 쓴다.
        constexpr float other_label_minimum_width { 24.0f };
        constexpr float detail_minimum_width { 96.0f };
        constexpr float glyph_size { 11.0f };
        constexpr float glyph_box { 14.0f };
        // 작업 영역 칸 머리의 종류 글리프(12)와 이름 사이다.
        constexpr float workspace_glyph_size { 12.0f };
        constexpr float workspace_glyph_gap { 3.0f };
        // 체크 표시는 칸 오른쪽 위의 check 글리프 14다(MainV2 `.t .ck`). 칸 폭이 이름 + 30 이상일 때만 둔다 — 이름을 밀어내며
        // 서면 이름이 먼저 사라진다.
        constexpr float check_glyph_size { 14.0f };
        constexpr float check_room { 30.0f };
        constexpr float check_inset { 3.0f };
        // 범례 강조 밖 칸의 채움·테 알파 배율이다.
        constexpr float highlight_dim { 0.35f };
        constexpr float selection_ring { 2.0f };
        constexpr float hover_ring { 2.0f };
        // 검토(M·A)의 135° 사선 무늬다. 띠 폭과 간격이 각각 4다.
        constexpr float stripe_period { 8.0f };
        constexpr float stripe_width { 4.0f };
        // 보호의 점선 테다.
        constexpr float dash_length { 3.0f };
        constexpr float dash_gap { 3.0f };
        // 여러 줄 툴팁의 치수다(MainV2: 폭 264, 안쪽 여백 6·8, 11px, 줄 높이 16). 폭은 luil 툴팁의 안쪽 여백(8)을 뺀 내용 폭이다.
        constexpr float tooltip_width { 264.0f - 16.0f };
        constexpr float tooltip_line_height { 16.0f };
        constexpr std::chrono::milliseconds dwell_delay { 350 };
        // 보조 기술에 칸을 공개하는 최소 크기다. 이름 글을 그리는 문턱(label_minimum_*)과 같게 두어, 눈에 이름이 보이는 칸과
        // 화면 읽기가 읽는 칸이 같게 한다.
        constexpr float access_minimum_width { label_minimum_width };
        constexpr float access_minimum_height { label_minimum_height };

        [[nodiscard]] SkRect to_sk(const luil::rect_f& box) noexcept
        {
            return SkRect::MakeXYWH(box.x, box.y, box.width, box.height);
        }

        [[nodiscard]] bool contains(const luil::rect_f& box, const float x, const float y) noexcept
        {
            return x >= box.x && y >= box.y && x < box.x + box.width && y < box.y + box.height;
        }

        // 여러 줄 툴팁의 보조 줄 하나다. path가 비지 않으면 줄은 head + path + tail이다.
        struct tooltip_line
        {
            std::u8string head {};
            std::u8string path {};
            std::u8string tail {};
        };

        // 여러 줄 툴팁의 내용이다. 첫 줄은 굵은 이름 + 크기, 다음 줄들은 보조 글자다.
        //  - 첫 줄은 " · 크기" 몫을 먼저 남기고 이름의 가운데를 줄인다. 이름이 폭을 다 쓰면 크기가 그려지지 않았고, 끝을 줄이면
        //    pnpm 폴더처럼 버전이 끝에 오는 이름이 서로 갈리지 않았다.
        //  - 보조 줄은 넘치면 가운데를 줄인다. 끝을 줄이면 근거 줄("EX-1 예외 폴더 · 상대 경로 = <경로>")과 상위 판정 줄
        //    끝의 폴더 이름이 사라졌다. 툴팁의 폭(tooltip_width)과 줄 수는 그대로다.
        //  - 줄일 부분이 정해진 줄은 그 부분만 가운데를 줄여 앞뒤 글("상위 "·"의 판정을 따릅니다", " — 기본으로 고르지 않습니다")을
        //    남긴다(draw_path_line).
        class tooltip_lines final : public luil::ui_element
        {
        public:
            tooltip_lines(std::u8string name, std::u8string size, std::vector<tooltip_line> lines)
                : ui_element({ kind_mark, u8"tile-tooltip" })
                , name_ { std::move(name) }
                , size_ { std::move(size) }
                , lines_ { std::move(lines) }
            {
            }

            [[nodiscard]] float height() const noexcept
            {
                return tooltip_line_height * static_cast<float>(lines_.size() + 1);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const luil::rect_f box { bounds() };
                const float scale { context.scale };
                const float line { tooltip_line_height * scale };
                const luil::text_block_style bold { .font = { .size = label_font_size, .weight = luil::font_weight::bold } };
                const luil::text_block_style regular { .font = { .size = label_font_size } };
                const luil::text_block_style bold_middle { .font = bold.font, .elide = luil::text_elide::middle };
                const SkFont bold_font { luil::make_text_font(context, bold.font) };
                const SkFont regular_font { luil::make_text_font(context, regular.font) };
                const std::u8string size_text { u8" · " + size_ };
                const float size_width { std::min(box.width, luil::measure_text(size_text, regular_font)) };
                const float name_width { std::min(box.width - size_width, luil::measure_text(name_, bold_font)) };
                const SkPaint paint { luil::solid_paint(context.palette.primary_foreground) };
                // 크기는 줄인 이름의 바로 뒤에 잇는다. 줄인 이름은 name_width보다 조금 좁을 수 있다(draw_path_line과 같다).
                float right { box.x };
                if (name_width > 0.0f)
                {
                    const luil::rect_f drawn { luil::draw_text_block(context, name_, { box.x, box.y, name_width, line }, bold_middle, paint) };
                    right = drawn.x + drawn.width;
                }
                const float rest { box.x + box.width - right };
                if (rest > 0.0f)
                    luil::draw_text_block(context, size_text, { right, box.y, rest, line }, regular, paint);
                float y { box.y + line };
                for (const tooltip_line& text : lines_)
                {
                    draw_path_line(context, text.head, text.path, text.tail, { box.x, y, box.width, line }, regular.font, context.palette.secondary_foreground);
                    y += line;
                }
            }

        private:
            std::u8string name_ {};
            std::u8string size_ {};
            std::vector<tooltip_line> lines_ {};
        };

        // 보조 줄 글(text)을 줄일 부분(span: tooltip_class_span·tooltip_note_span)과 앞뒤 글로 나누고 끝에 suffix를 잇는다.
        // 그 부분이 없거나 글에서 찾지 못하면 한 덩이다.
        [[nodiscard]] tooltip_line span_line(const std::u8string& text, const std::u8string& span, const std::u8string_view suffix)
        {
            const std::size_t at { span.empty() ? std::u8string::npos : text.find(span) };
            if (at == std::u8string::npos)
                return { .head = text + std::u8string { suffix } };
            return {
                .head = text.substr(0, at)
                , .path = span
                , .tail = text.substr(at + span.size()) + std::u8string { suffix }
            };
        }

        // 칸 색의 알파에 배율을 곱한다(범례 강조 밖 칸).
        [[nodiscard]] luil::ui_color fade(const luil::ui_color color, const float factor) noexcept
        {
            const float alpha { static_cast<float>(color >> 24U) / 255.0f };
            return luil::with_alpha(color, alpha * factor);
        }

        // 툴팁 3줄: "이름 · 크기" / "분류(등급) · 비용 · 체크됨" / "규칙 ID 근거 첫 줄"(design.md 크기 지도 "툴팁 3줄").
        // 체크는 배치 캐시의 키가 아니라서 둘째 줄 끝은 frame에서 붙인다.
        [[nodiscard]] luil::tooltip_config make_tile_tooltip(const treemap_cell& cell, const std::u8string& suffix, const std::uint8_t checked)
        {
            std::vector<tooltip_line> lines {};
            if (cell.tooltip_class.empty() == false)
                lines.push_back(span_line(cell.tooltip_class, cell.tooltip_class_span, checked_suffix(checked, u8" · ")));
            if (cell.tooltip_note.empty() == false)
                lines.push_back(span_line(cell.tooltip_note, cell.tooltip_note_span, suffix));
            auto content { std::make_unique<tooltip_lines>(cell.name, cell.size_text, std::move(lines)) };
            set_side_button_commands(*content);
            const float height { content->height() };
            luil::tooltip_config config {};
            config.content = std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(std::move(content), { 0.0f, 0.0f, tooltip_width, height }, 1.0f));
            return config;
        }

        // 칸의 체크를 뒤집는 메시지다. "+N" 칸의 키는 묶인 칸들의 부모라서 뒤집지 않는다(부모의 체크가 바뀐다).
        // 체크할 수 없는 칸(보호·판정 없음·작업 영역)은 driver가 거른다. 산출물 안쪽 칸은 품은 후보의 체크를 뒤집는다
        // (`cleaner_driver::toggle_target_check` — 수동 파일 의심 후보는 새로 체크하지 않는다).
        [[nodiscard]] std::vector<luil::input_action> check_actions(const treemap_model& model, const std::size_t index)
        {
            const treemap_cell& cell { model.cells[index] };
            if (cell.tile.is_other || cell.role != treemap_role::node)
                return {};
            return { luil::make_app_action(tile_check_intent { cell.key }) };
        }

        // 칸 하나의 정체다. 그리지 않는다 — 그리기는 컨테이너가 한 번에 한다.
        // hover·툴팁·누름·우클릭·머무름과 보조 기술의 list_item을 맡는다.
        //
        // 칸이 1,500개까지 서고 frame마다 다시 지으므로 칸 하나의 짓기 비용이 곧 frame 비용이다. 그래서 글을 들고 있지 않고
        // 공유 모델과 색인만 든다. 액션도 키 글을 복사해 두지 않고 (모델, 색인)만 잡아 std::function의 작은 버퍼에 들게 한다 —
        // 메시지의 키는 누른 순간에만 복사한다. 모델을 공유 포인터로 잡는 것은 액션이 다른 thread에서, 다음 tree로 바뀐 뒤에
        // 불릴 수 있어서다(luil app_message.h).
        class tile_element final : public luil::ui_element
        {
        public:
            tile_element(
                const std::shared_ptr<const treemap_model>& model
                , const std::size_t index
                , const bool selected
                , const bool rich_tooltip
                , const std::u8string& tooltip_suffix
                , const std::uint8_t checked
                , const luil::ui_element_id& container
            )
                : ui_element({ kind_tile, model->cells[index].owner })
                , model_ { model }
                , index_ { index }
                , selected_ { selected }
                , checked_ { checked }
            {
                const treemap_cell& cell { model->cells[index] };
                // 이름 글이 그려지는 칸만 보조 기술에 공개한다. 그보다 작은 칸은 눈에도 이름이 없는 무늬라, 수백 개를 목록에
                // 늘어놓으면 화면 읽기가 읽을 수 없는 목록이 되고 frame마다의 접근 색인 비용만 는다. 그 칸들은 부모 폴더 칸이나
                // "+N" 칸이 대신 서고, 그 폴더로 확대하면 크게 그려져 공개된다. 고른 칸은 크기와 상관없이 공개한다.
                // "+N" 칸은 글을 그리는 문턱(폭 24)부터 공개한다. 글이 보이는 칸은 보조 기술에도 선다.
                const float minimum_width { cell.tile.is_other ? other_label_minimum_width : access_minimum_width };
                exposed_ = selected
                    || (cell.tile.rect.width >= minimum_width && cell.tile.rect.height >= access_minimum_height)
                ;
                set_tooltip(cell.tooltip);
                if (rich_tooltip)
                    set_tooltip_content(make_tile_tooltip(cell, tooltip_suffix, checked));
                set_cursor(luil::ui_cursor::hand);
                // 칸은 Tab의 자리가 아니다. 크기 지도 전체가 한 자리이고 그 안은 화살표가 고른 칸을 옮긴다. 눌러도 초점은
                // 크기 지도로 가야 Enter(확대)·화살표가 크기 지도의 키 처리기로 간다 — 칸이 초점을 가지면 Enter가 칸의
                // 누름(고르기)으로 먼저 실행된다(luil 실행 키 규칙).
                set_tab_stop(false);
                set_pointer_focus_target(container);
                // Ctrl+누르기는 선택을 바꾸지 않고 그 칸의 체크만 뒤집는다. 두 번째 Ctrl+누르기가 빠르게 오면 luil은 수식 키를 보지 않고
                // 두 번 누르기로 보내므로(ui_interaction.cpp) 두 번 누르기도 Ctrl이면 확대가 아니라 체크 뒤집기다.
                set_action(luil::ui_trigger::left_click, [model, index](const luil::ui_action_context& context) -> std::vector<luil::input_action>
                    {
                        if (context.control)
                            return check_actions(*model, index);
                        return { luil::make_app_action(select_node_intent { model->cells[index].key }) };
                    }
                );
                set_action(luil::ui_trigger::double_click, [model, index](const luil::ui_action_context& context) -> std::vector<luil::input_action>
                    {
                        if (context.control)
                            return check_actions(*model, index);
                        return { luil::make_app_action(zoom_into_intent { model->cells[index].key }) };
                    }
                );
                // 가운데 누르기도 체크만 뒤집는다(선택·초점은 그대로다 — luil 가운데 누르기의 규칙).
                set_action(luil::ui_trigger::middle_click, [model, index](const luil::ui_action_context&) -> std::vector<luil::input_action>
                    {
                        return check_actions(*model, index);
                    }
                );
                set_action(luil::ui_trigger::right_click, [model, index](const luil::ui_action_context& context) -> std::vector<luil::input_action>
                    {
                        return { luil::make_app_action(open_node_menu_intent { model->cells[index].key, context.x, context.y }) };
                    }
                );
                set_hover_dwell(luil::hover_dwell_target {
                    .delay = dwell_delay
                    , .on_dwell = [model, index](const luil::ui_action_context&) -> std::vector<luil::input_action>
                        {
                            return { luil::make_app_action(tile_tooltip_intent { model->cells[index].owner, true }) };
                        }
                    , .on_end = [model, index](const luil::ui_action_context&) -> std::vector<luil::input_action>
                        {
                            return { luil::make_app_action(tile_tooltip_intent { model->cells[index].owner, false }) };
                        }
                });
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context&, const luil::interaction_snapshot&) const override
            {
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                if (exposed_ == false)
                    return {};
                const treemap_cell& cell { model_->cells[index_] };
                // 체크한 칸은 이름 끝에 "체크됨"을 붙인다("vs2026 4.2 GB, 확실(C), 체크됨"). 칸은 체크 상자가 아니라 목록 항목이라
                // 토글 상태로는 알릴 수 없다 — 이름이 그 상태를 말한다.
                //  - 산출물 안쪽 칸은 자기 체크가 없고 품은 후보의 체크를 말한다(", 후보 체크됨"). 확대해 후보 칸이 루트가 되면 그 칸이
                //    그려지지 않아, 안쪽 칸에서 Space로 무엇이 뒤집혔는지 들을 곳이 여기뿐이다.
                luil::access_info info { .role = luil::access_role::list_item, .name = cell.access_name + std::u8string { checked_suffix(checked_, u8", ") }, .selected = selected_ };
                // 들어갈 수 있는 폴더는 접힌 항목으로 알린다. 펼치기(UIA Expand)가 그 폴더로 확대한다 — 목록 항목은
                // 고르기(SelectionItem)를 가져 Invoke가 서지 않으므로, 두 번 누르기와 같은 일을 하는 길이 이것이다.
                if (cell.zoomable)
                    info.expanded = false;
                return info;
            }

            [[nodiscard]] std::optional<std::vector<luil::input_action>> access_actions(const luil::access_request& request) const override
            {
                const treemap_cell& cell { model_->cells[index_] };
                if (request.command == luil::access_command::expand && cell.zoomable)
                    return std::vector<luil::input_action> { luil::make_app_action(zoom_into_intent { cell.key }) };
                if (request.command == luil::access_command::collapse)
                    return std::vector<luil::input_action> {};
                return ui_element::access_actions(request);
            }

        private:
            std::shared_ptr<const treemap_model> model_ {};
            std::size_t index_ { 0 };
            bool selected_ { false };
            std::uint8_t checked_ { treemap_unchecked };
            bool exposed_ { false };
        };

        // 화살표가 옮겨 갈 칸이다. 칸은 깊이 우선 전위 순서라 부모는 앞쪽의 한 단계 얕은 칸, 형제는 같은 깊이의 칸이다.
        // "+N" 칸은 건너뛴다 — 그 칸을 고르면 부모 폴더가 골라져 화살표가 엉뚱한 자리로 튄다.
        [[nodiscard]] std::optional<std::size_t> step_target(const treemap_model& model, const std::size_t from, const luil::key_code key)
        {
            const std::vector<treemap_cell>& cells { model.cells };
            const std::uint16_t depth { cells[from].tile.depth };
            switch (key)
            {
            case luil::key_code::arrow_up:
                for (std::size_t index { from }; index > 0; --index)
                {
                    if (cells[index - 1].tile.depth + 1 == depth)
                        return index - 1;
                }
                return std::nullopt;
            case luil::key_code::arrow_down:
                for (std::size_t index { from + 1 }; index < cells.size() && cells[index].tile.depth > depth; ++index)
                {
                    if (cells[index].tile.depth == depth + 1 && cells[index].tile.is_other == false)
                        return index;
                }
                return std::nullopt;
            case luil::key_code::arrow_left:
                for (std::size_t index { from }; index > 0 && cells[index - 1].tile.depth >= depth; --index)
                {
                    if (cells[index - 1].tile.depth == depth && cells[index - 1].tile.is_other == false)
                        return index - 1;
                }
                return std::nullopt;
            case luil::key_code::arrow_right:
                for (std::size_t index { from + 1 }; index < cells.size() && cells[index].tile.depth >= depth; ++index)
                {
                    if (cells[index].tile.depth == depth && cells[index].tile.is_other == false)
                        return index;
                }
                return std::nullopt;
            default:
                return std::nullopt;
            }
        }

        // 사방에 점선을 긋는다(보호 칸). 모서리가 2라 둥근 길을 따르지 않고 곧은 변만 긋는다.
        void draw_dashed_rect(SkCanvas& canvas, const SkRect& box, const SkPaint& paint, const float scale)
        {
            const float dash { dash_length * scale };
            const float step { (dash_length + dash_gap) * scale };
            for (float x { box.left() }; x < box.right(); x += step)
            {
                const float end { std::min(x + dash, box.right()) };
                canvas.drawLine(x, box.top(), end, box.top(), paint);
                canvas.drawLine(x, box.bottom(), end, box.bottom(), paint);
            }
            for (float y { box.top() }; y < box.bottom(); y += step)
            {
                const float end { std::min(y + dash, box.bottom()) };
                canvas.drawLine(box.left(), y, box.left(), end, paint);
                canvas.drawLine(box.right(), y, box.right(), end, paint);
            }
        }

        // 135° 사선 띠를 칸 안에 긋는다(검토).
        void draw_stripes(SkCanvas& canvas, const SkRect& box, const luil::ui_color color, const float scale)
        {
            SkPaint paint { luil::solid_paint(color) };
            paint.setStyle(SkPaint::kStroke_Style);
            // 띠는 대각선 방향으로 놓이므로 가로 간격에서 잰 폭을 √2로 나눠 수직 폭이 stripe_width가 되게 한다.
            paint.setStrokeWidth(stripe_width * scale / 1.41421356f);
            paint.setAntiAlias(true);
            const float period { stripe_period * scale };
            canvas.save();
            canvas.clipRect(box);
            for (float start { box.left() - box.height() }; start < box.right(); start += period)
                canvas.drawLine(start, box.bottom(), start + box.height(), box.top(), paint);
            canvas.restore();
        }

        // 칸 글이다. 넓으면 "이름 크기", 좁으면 이름만, 아주 좁으면 없음(툴팁만). 이름은 굵게, 크기는 보조 글자다.
        // 돌려준 값은 글이 쓴 폭이다.
        void draw_name_and_size(
            luil::draw_context& context
            , const luil::rect_f& box
            , const std::u8string& name
            , const std::u8string& size
            , const std::u8string& suffix
            , const SkFont& bold_font
            , const SkFont& regular_font
            , const luil::ui_color name_color
        )
        {
            const float scale { context.scale };
            const luil::text_block_style bold { .font = { .size = label_font_size, .weight = luil::font_weight::bold } };
            const luil::text_block_style regular { .font = { .size = label_font_size } };
            const float name_width { luil::measure_text(name, bold_font) };
            const float gap { label_gap * scale };
            if (name_width >= box.width)
            {
                luil::draw_text_block(context, name, box, bold, luil::solid_paint(name_color));
                return;
            }
            luil::draw_text_block(context, name, { box.x, box.y, name_width, box.height }, bold, luil::solid_paint(name_color));
            const float size_width { luil::measure_text(size, regular_font) };
            float x { box.x + name_width + gap };
            const float right { box.x + box.width };
            if (x + size_width > right)
                return;
            luil::draw_text_block(context, size, { x, box.y, size_width + scale, box.height }, regular, luil::solid_paint(context.palette.secondary_foreground));
            x += size_width;
            if (suffix.empty() || x >= right)
                return;
            // 설명은 다 들어갈 때만 붙인다. 넘치면 "· C…"처럼 읽히지 않는 조각만 남으므로 "이름 크기"로 단계를 낮춘다(design.md 라벨).
            const std::u8string tail { u8" · " + suffix };
            if (x + luil::measure_text(tail, regular_font) > right)
                return;
            luil::draw_text_block(context, tail, { x, box.y, right - x, box.height }, regular, luil::solid_paint(context.palette.secondary_foreground));
        }

        [[nodiscard]] luil::ui_color hover_color(const luil::draw_context& context)
        {
            // 시안: 다크는 흰 테, 라이트는 본문 글자색 테다.
            if (context.theme == luil::color_theme::dark)
                return luil::make_ui_color(0xff, 0xff, 0xff);
            return context.palette.primary_foreground;
        }
    }

    treemap_element::treemap_element(treemap_view view)
        : ui_element({ kind_treemap, u8"treemap" })
        , model_ { std::move(view.model) }
        , checked_ { std::move(view.checked) }
        , outside_emphasis_ { view.outside_emphasis }
        , highlight_ { view.highlight }
    {
        set_hit_opaque(true);
        // 불투명 요소는 아래의 drop 대상까지 가린다(ui_element.h drop_hit_test). 그래서 크기 지도도 폴더 끌어 놓기를 직접 받는다.
        set_drop_target(make_folder_drop_target());
        set_access_name(tr(u8"tile.map"));
        // 크기 지도 전체가 Tab의 한 자리다. 칸이 수천 개라 Tab이 칸마다 서면 빠져나갈 수 없다. 안은 화살표로 돈다.
        set_tab_stop(true);
        if (model_ == nullptr)
            return;

        checked_.resize(model_->cells.size(), 0);
        // 고른 노드가 칸이면 그 칸, 아니면 그것을 품은 가장 깊은 칸을 표시한다(더 깊어 그려지지 않은 노드).
        std::size_t best_length { 0 };
        for (std::size_t index = 0; index < model_->cells.size(); ++index)
        {
            const treemap_cell& cell { model_->cells[index] };
            if (cell.tile.is_other)
                continue;
            if (cell.key == view.selected)
            {
                selected_ = static_cast<std::ptrdiff_t>(index);
                selected_exact_ = true;
                break;
            }
            if (view.selected.size() > cell.key.size()
                && view.selected.starts_with(cell.key)
                && view.selected[cell.key.size()] == u8'\\'
                && cell.key.size() >= best_length)
            {
                best_length = cell.key.size();
                selected_ = static_cast<std::ptrdiff_t>(index);
            }
        }

        tiles_.reserve(model_->cells.size());
        for (std::size_t index = 0; index < model_->cells.size(); ++index)
        {
            const bool selected { selected_exact_ && selected_ == static_cast<std::ptrdiff_t>(index) };
            auto tile { std::make_unique<tile_element>(model_, index, selected, model_->cells[index].owner == view.tooltip_owner, view.tooltip_suffix, checked_[index], id()) };
            tiles_.push_back(tile.get());
            add_child(std::move(tile));
        }

        selected_key_ = view.selected;
        // Enter는 고른 칸으로 확대하고(두 번 누르기와 같다), 화살표는 고른 칸을 옮긴다(위 = 부모, 아래 = 첫 자식,
        // 좌우 = 형제). Backspace는 받지 않고 위로 흘려 작업 영역의 "상위 폴더로"가 받게 한다.
        set_key_handler([model = model_, selected = selected_, selected_key = std::move(view.selected)](const luil::key_pressed_event& event)
            -> std::optional<std::vector<luil::input_action>>
            {
                if (event.control || event.alt || event.shift || model->cells.empty())
                    return std::nullopt;
                if (event.key == luil::key_code::enter)
                {
                    // 고른 노드가 지금 크기 지도 밖이면(다른 가지) Enter가 엉뚱한 곳으로 뛰지 않게 받지 않는다.
                    if (selected < 0)
                        return std::nullopt;
                    return std::vector<luil::input_action> { luil::make_app_action(zoom_into_intent { selected_key }) };
                }
                if (event.key != luil::key_code::arrow_up
                    && event.key != luil::key_code::arrow_down
                    && event.key != luil::key_code::arrow_left
                    && event.key != luil::key_code::arrow_right)
                    return std::nullopt;
                // 고른 것이 없으면 첫 칸부터 고른다. 화살표는 크기 지도 안에서 끝나야 하므로 갈 곳이 없어도 삼킨다.
                std::optional<std::size_t> target {};
                if (selected < 0)
                    target = 0;
                else
                    target = step_target(*model, static_cast<std::size_t>(selected), event.key);
                if (target.has_value() == false)
                    return std::vector<luil::input_action> {};
                return std::vector<luil::input_action> { luil::make_app_action(select_node_intent { model->cells[*target].key }) };
            }
        );
    }

    void treemap_element::arrange(const luil::arrange_context& context)
    {
        set_bounds(context.slot);
        rects_.clear();
        if (model_ == nullptr)
            return;
        const float scale { context.scale };
        rects_.reserve(model_->cells.size());
        for (std::size_t index = 0; index < model_->cells.size(); ++index)
        {
            const layout_rect& rect { model_->cells[index].tile.rect };
            const luil::rect_f box { context.slot.x + rect.x * scale, context.slot.y + rect.y * scale, rect.width * scale, rect.height * scale };
            rects_.push_back(box);
            children()[index]->arrange(context.for_child(box));
        }
        // 키보드의 우클릭 메뉴(Shift+F10)다. luil은 초점의 조상에서 우클릭 동작을 찾는데, 초점은 크기 지도 전체에 있고 동작은
        // 칸에만 있어 닿지 않았다. 고른 노드의 메뉴를 그 칸 가운데에 연다(칸을 우클릭한 것과 같다). 고른 것이 없으면 열지 않는다.
        //  - 칸 자리는 배치에서야 알므로 여기서 단다. 포인터 우클릭은 언제나 칸이 먼저 받는다(hit_test).
        if (selected_ >= 0 && static_cast<std::size_t>(selected_) < rects_.size())
        {
            const luil::rect_f box { rects_[static_cast<std::size_t>(selected_)] };
            set_action(luil::ui_trigger::right_click, [key = selected_key_, x = box.x + box.width / 2.0f, y = box.y + box.height / 2.0f](const luil::ui_action_context&) -> std::vector<luil::input_action>
                {
                    return { luil::make_app_action(open_node_menu_intent { key, x, y }) };
                }
            );
        }
    }

    const luil::ui_element* treemap_element::hit_test(const float x, const float y) const
    {
        if (visible() == false || contains(bounds(), x, y) == false)
            return nullptr;
        // 칸은 깊이 우선 전위 순서라 뒤에 있는 칸이 더 깊다. 거꾸로 훑어 처음 맞는 칸이 포인터 아래 가장 깊은 칸이다.
        for (std::size_t index = rects_.size(); index > 0; --index)
        {
            if (contains(rects_[index - 1], x, y))
                return tiles_[index - 1];
        }
        return this;
    }

    void treemap_element::draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const
    {
        if (model_ == nullptr || rects_.empty())
            return;
        const float scale { context.scale };
        const float corner { tile_corner * scale };
        const SkFont bold_font { luil::make_text_font(context, { .size = label_font_size, .weight = luil::font_weight::bold }) };
        const SkFont regular_font { luil::make_text_font(context, { .size = label_font_size }) };
        const bool icons { context.codicon_typeface != nullptr };
        const SkFont glyph_font { icons ? SkFont { sk_ref_sp(context.codicon_typeface), glyph_size * scale } : SkFont {} };
        const SkFont check_font { icons ? SkFont { sk_ref_sp(context.codicon_typeface), check_glyph_size * scale } : SkFont {} };
        const luil::text_block_style regular { .font = { .size = label_font_size } };
        const luil::text_block_style centered { .font = { .size = label_font_size }, .align = luil::text_align::center };

        context.canvas.save();
        context.canvas.clipRect(to_sk(bounds()));
        for (std::size_t index = 0; index < rects_.size(); ++index)
        {
            const treemap_cell& cell { model_->cells[index] };
            const luil::rect_f& box { rects_[index] };
            if (box.width < 1.0f || box.height < 1.0f)
                continue;
            const SkRect rect { to_sk(box) };
            // 폴더 열기의 작업 영역 칸은 채우지 않고 1px 옅은 테(quiet_border, 입력 칸 테두리의 옛 색)만, 작업 영역 밖 칸은 점선 테만 긋는다(design.md 여러 작업 영역 메인).
            const bool workspace_tile { cell.role == treemap_role::workspace };
            const bool outside_tile { cell.role == treemap_role::outside };
            const bool framed { workspace_tile || outside_tile };
            // 범례 강조 밖 칸은 채움·테의 알파만 35%로 낮춘다. 칸을 통째로 흐리게 하지 않는다 — 라벨은 보조 색 그대로 읽힌다.
            const bool dimmed { highlight_ != 0 && framed == false && highlight_shows(highlight_, cell.kind) == false };
            category_paint colors { category_colors(cell.kind, context.theme, context.palette, cell.inner) };
            if (dimmed)
            {
                colors.fill = fade(colors.fill, highlight_dim);
                colors.border = fade(colors.border, highlight_dim);
                colors.stripe = fade(colors.stripe, highlight_dim);
            }
            const luil::ui_color name_color { dimmed ? context.palette.secondary_foreground : context.palette.primary_foreground };

            // 채움. 검토는 옅은 바탕 위에 진한 사선 띠다.
            if (framed == false && colors.stripe != 0)
            {
                context.canvas.drawRRect(SkRRect::MakeRectXY(rect, corner, corner), luil::solid_paint(colors.stripe));
                draw_stripes(context.canvas, rect, colors.fill, scale);
            }
            else if (framed == false && colors.fill != 0)
            {
                context.canvas.drawRRect(SkRRect::MakeRectXY(rect, corner, corner), luil::solid_paint(colors.fill));
            }

            // 테. 1px을 안쪽 반 픽셀에 그어 이웃 칸과 겹치지 않게 한다.
            SkPaint border { luil::solid_paint(framed ? quiet_border(context.palette, context.theme) : colors.border) };
            border.setStyle(SkPaint::kStroke_Style);
            border.setStrokeWidth(scale);
            const SkRect edge { rect.makeInset(scale / 2.0f, scale / 2.0f) };
            if (outside_tile || (framed == false && colors.dashed_border))
                draw_dashed_rect(context.canvas, edge, border, scale);
            else
                context.canvas.drawRRect(SkRRect::MakeRectXY(edge, corner, corner), border);

            const bool labelled { box.width >= label_minimum_width * scale && box.height >= label_minimum_height * scale };
            if (outside_tile)
            {
                // 안을 그리지 않고 자물쇠도 두지 않는다. 이름과 크기는 보조 글자색이다.
                if (labelled)
                {
                    const luil::rect_f first { box.x + label_padding_x * scale, box.y + label_padding_y * scale, std::max(0.0f, box.width - label_padding_x * 2.0f * scale), std::min(label_line_height * scale, box.height) };
                    luil::draw_text_block(context, cell.name + u8" " + cell.size_text, first, regular, luil::solid_paint(context.palette.secondary_foreground));
                }
                continue;
            }

            if (cell.tile.is_other)
            {
                // "+N"은 칸 폭이 24 이상일 때만 쓴다.
                if (box.width >= other_label_minimum_width * scale && box.height >= label_minimum_height * scale)
                    luil::draw_text_block(context, cell.name, box, centered, luil::solid_paint(context.palette.secondary_foreground));
                continue;
            }

            const bool protected_tile { cell.kind == display_class::protected_ && cell.inner == false };
            // 체크 글리프는 칸 자신의 체크에만 둔다. 품은 후보가 체크된 안쪽 칸은 툴팁·접근 이름이 말한다.
            const bool checked { index < checked_.size() && checked_[index] == treemap_checked };
            // 체크 표시는 칸 폭이 이름 + 30 이상일 때만 둔다. 그보다 좁으면 툴팁 둘째 줄의 "체크됨"과 표가 말한다.
            const float name_width { checked ? luil::measure_text(cell.name, bold_font) : 0.0f };
            const bool check_mark { checked && icons
                && box.width >= name_width + check_room * scale
                && box.height >= (check_glyph_size + check_inset) * scale
            };
            float text_left { box.x + label_padding_x * scale };
            float text_right { box.x + box.width - label_padding_x * scale };
            if (check_mark)
                text_right -= glyph_box * scale;

            if (cell.tile.is_group)
            {
                // 폴더 칸의 헤더 띠(18): 이름 굵게 + 크기 + 설명. 보호면 자물쇠를 앞에 둔다.
                const float band { std::max(0.0f, (cell.tile.content.y - cell.tile.rect.y) * scale) };
                const luil::rect_f header { text_left, box.y + label_padding_y * scale * 0.5f, std::max(0.0f, text_right - text_left), band - label_padding_y * scale * 0.5f };
                if (labelled && header.width > 0.0f && header.height > 0.0f)
                {
                    luil::rect_f text_box { header };
                    if (workspace_tile && icons)
                    {
                        // 작업 영역 칸의 머리 띠는 종류 글리프 12가 앞에 선다.
                        const SkFont kind_font { sk_ref_sp(context.codicon_typeface), workspace_glyph_size * scale };
                        luil::draw_centered_glyph(context.canvas, workspace_kind_glyph(cell.workspace), { text_box.x, text_box.y, glyph_box * scale, text_box.height }, kind_font
                            , luil::solid_paint(context.palette.secondary_foreground)
                        );
                        text_box.x += (glyph_box + workspace_glyph_gap) * scale;
                        text_box.width = std::max(0.0f, text_box.width - (glyph_box + workspace_glyph_gap) * scale);
                    }
                    else if (protected_tile && icons)
                    {
                        luil::draw_centered_glyph(context.canvas, luil::codicons::icon_lock, { text_box.x, text_box.y, glyph_box * scale, text_box.height }, glyph_font
                            , luil::solid_paint(context.palette.secondary_foreground)
                        );
                        text_box.x += glyph_box * scale;
                        text_box.width = std::max(0.0f, text_box.width - glyph_box * scale);
                    }
                    draw_name_and_size(context, text_box, cell.name, cell.size_text, cell.detail, bold_font, regular_font, name_color);
                }
            }
            else if (labelled)
            {
                // 라벨: 이름(넘치면 말줄임) → 넓으면 "이름 크기" → 더 넓으면 "이름 크기 · 설명"(design.md 크기 지도 "라벨").
                const float line { label_line_height * scale };
                luil::rect_f first { text_left, box.y + label_padding_y * scale, std::max(0.0f, text_right - text_left), std::min(line, box.height) };
                if (protected_tile && icons && first.width > glyph_box * scale * 2.0f)
                {
                    luil::draw_centered_glyph(context.canvas, luil::codicons::icon_lock, { first.x, first.y, glyph_box * scale, first.height }, glyph_font
                        , luil::solid_paint(context.palette.secondary_foreground)
                    );
                    first.x += glyph_box * scale;
                    first.width -= glyph_box * scale;
                }
                // 칸이 높으면 크기 뒤에 설명을 잇지 않고 둘째 줄로 내린다(시안의 "skia-prep 629 MB / 의존성 캐시 · …").
                // 좁은 칸의 둘째 줄은 "스…"처럼 읽히지 않는 조각만 남긴다. 설명이 읽힐 만한 폭에서만 내린다.
                const bool second_line { box.height >= (label_padding_y * 2.0f + label_line_height * 2.0f) * scale
                    && box.width >= detail_minimum_width * scale
                    && cell.detail.empty() == false
                };
                draw_name_and_size(context, first, cell.name, cell.size_text, second_line ? std::u8string {} : cell.detail, bold_font, regular_font, name_color);
                if (second_line)
                {
                    const luil::rect_f next { box.x + label_padding_x * scale, first.y + line, std::max(0.0f, box.x + box.width - label_padding_x * scale - (box.x + label_padding_x * scale)), line };
                    luil::draw_text_block(context, cell.detail, next, regular, luil::solid_paint(dimmed ? context.palette.secondary_foreground : context.palette.primary_foreground));
                }
            }

            if (check_mark)
            {
                const luil::rect_f mark { box.x + box.width - glyph_box * scale - check_inset * scale, box.y + check_inset * scale * 0.5f, glyph_box * scale, glyph_box * scale };
                luil::draw_centered_glyph(context.canvas, luil::codicons::icon_check, mark, check_font, luil::solid_paint(name_color));
            }
        }

        // "작업 영역 밖 N곳"을 눌렀다: 작업 영역 칸을 창 바탕색으로 덮어 흐리게 하고 밖 칸만 또렷하게 둔다.
        if (outside_emphasis_)
        {
            const SkPaint veil { luil::solid_paint(luil::with_alpha(context.palette.window_background, 0.7f)) };
            for (std::size_t index = 0; index < rects_.size(); ++index)
            {
                if (model_->cells[index].role == treemap_role::workspace)
                    context.canvas.drawRect(to_sk(rects_[index]), veil);
            }
        }

        // hover: 안쪽 2px 테. 칸 자식 id로 어느 칸인지 안다.
        if (interaction.hovered.kind == kind_tile)
        {
            if (const auto found { model_->by_owner.find(interaction.hovered.owner) }; found != model_->by_owner.end() && found->second < rects_.size())
            {
                const float width { hover_ring * scale };
                SkPaint ring { luil::solid_paint(hover_color(context)) };
                ring.setStyle(SkPaint::kStroke_Style);
                ring.setStrokeWidth(width);
                const SkRect inner { to_sk(rects_[found->second]).makeInset(width / 2.0f, width / 2.0f) };
                context.canvas.drawRRect(SkRRect::MakeRectXY(inner, corner, corner), ring);
            }
        }
        context.canvas.restore();

        // 고른 칸: 바깥 2px accent 테. 칸 사이 틈(2)으로 나가므로 영역 자르기 밖에서 긋는다.
        // 고른 노드가 칸으로 그려지지 않았으면 그것을 품은 칸에 1px 테만 둔다.
        if (selected_ >= 0 && static_cast<std::size_t>(selected_) < rects_.size())
        {
            const float width { (selected_exact_ ? selection_ring : 1.0f) * scale };
            SkPaint ring { luil::solid_paint(context.palette.accent) };
            ring.setStyle(SkPaint::kStroke_Style);
            ring.setStrokeWidth(width);
            ring.setAntiAlias(true);
            const SkRect outer { to_sk(rects_[static_cast<std::size_t>(selected_)]).makeOutset(width / 2.0f, width / 2.0f) };
            context.canvas.drawRRect(SkRRect::MakeRectXY(outer, corner + width / 2.0f, corner + width / 2.0f), ring);
        }
    }

    std::optional<luil::rect_f> treemap_element::focus_ring_bounds() const
    {
        // 고른 칸이 그려져 있으면 그 칸에 두른다. luil 테는 몸에서 1px 띄워 2px로 그으므로 고른 칸의 바깥 2px 테를 감싼다.
        if (selected_ >= 0 && static_cast<std::size_t>(selected_) < rects_.size())
            return rects_[static_cast<std::size_t>(selected_)];
        return std::nullopt;
    }

    luil::access_info treemap_element::accessibility() const
    {
        return { .role = luil::access_role::list, .name = tr(u8"tile.map") };
    }
}
