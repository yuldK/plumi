#include "presentation/views/main_view.h"
#include "domain/text_catalog.h"

#include "domain/size_format.h"
#include "presentation/commands.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/views/artifact_table.h"
#include "presentation/ui/treemap_element.h"
#include "presentation/views/detail_card.h"
#include "presentation/views/result_card.h"
#include "presentation/views/scan_errors_dialog.h"
#include "presentation/views/scanning_view.h"
#include "presentation/views/summary_bar.h"
#include "presentation/views/view_parts.h"
#include "presentation/views/workspace_sidebar.h"
#include "presentation/workspace_groups.h"

#include "luil/generated/codicons.h"
#include "luil/ui/breadcrumb_element.h"
#include "luil/ui/button_element.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/info_bar_element.h"
#include "luil/ui/message_box.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/split_handle_element.h"
#include "luil/ui/text_block.h"

#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkTypeface.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 틀의 치수다(논리 픽셀, docs/design.md "틀의 치수").
        constexpr float navigation_height { 33.0f };
        constexpr float split_width { 6.0f };
        constexpr float treemap_margin { 8.0f };
        constexpr float rescan_button_gap { 12.0f };
        // 범례 칩 사이다(MainV2 `.lg` 사이 4).
        constexpr float legend_spacing { 4.0f };
        // 경로 막대 줄의 치수다. 높이·꺾쇠 칸·글리프는 luil 경로 막대의 것(24·16·12)과 같게 두어 루트와 나머지 막대가
        // 한 막대처럼 읽히게 한다. 안내 글은 120 아래로 남으면 읽히지 않아 감춘다.
        constexpr float path_bar_height { 24.0f };
        constexpr float path_separator_width { 16.0f };
        constexpr float path_separator_glyph { 12.0f };
        constexpr float path_hint_gap { 8.0f };
        constexpr float path_hint_minimum { 120.0f };
        // 확대 요약에 자리를 내주고도 확대한 경로 막대에 남길 폭이다("…" + 끝 조각 하나).
        constexpr float path_rest_minimum { 160.0f };
        constexpr float path_font_size { 12.0f };
        constexpr float path_item_padding { 6.0f };
        constexpr float path_item_corner { 3.0f };
        constexpr float path_glyph_size { 14.0f };
        constexpr float path_glyph_gap { 4.0f };
        // 탐색 막대 단추(뒤로·앞으로·위로)는 26×26이고 사이 2, 마지막 단추 뒤 4다. 확대 요약은 경로 막대 뒤 6이다.
        constexpr float navigation_button { 26.0f };
        constexpr float navigation_spacing { 2.0f };
        constexpr float navigation_after_buttons { 4.0f };
        constexpr float path_summary_gap { 6.0f };
        // 경로 막대(와 꼬리 글)와 범례 칩 사이의 최소 간격이다(MainV2의 남는 폭, 최소 8).
        constexpr float path_legend_gap { 8.0f };
        // 경로 막대 메뉴 항목 이름의 글자 수 한도다. 넘으면 가운데를 줄인다.
        constexpr std::size_t path_menu_label_limit { 60 };
        // 경로 막대 메뉴와 그 앵커(꺾쇠·"…") 사이다(luil field_popup_anchor의 기본값과 같다).
        constexpr float path_menu_gap { 2.0f };

        // 트리맵 배치 캐시를 계산할 때도 같은 폭으로 줄바꿈을 잰다. luil 정보 막대는 동작 단추가 하나여서
        // [목록 보기]를 그대로 두고 실제로 권한이 부족할 때만 그 옆에 다시 스캔 단추를 붙인다.
        [[nodiscard]] float layout_notices(const app_state& state, const float width, const float scale, luil::stack_element* const column)
        {
            const luil::measure_context measure { .scale = scale };
            float total { 0.0f };
            for (const workspace_notice& notice : workspace_notices(state))
            {
                float bar_width { width };
                std::unique_ptr<luil::ui_element> rescan {};
                if (notice.access_denied && state.is_elevated == false)
                {
                    rescan = make_elevated_rescan_button(state, u8"notice-rescan-elevated");
                    const auto size { rescan->preferred_size(measure, width) };
                    if (size.has_value() && width - size->width - 2.0f * rescan_button_gap >= luil::info_bar_side_action_minimum_text)
                        bar_width -= size->width + 2.0f * rescan_button_gap;
                    else
                        rescan.reset();
                }
                const float height { luil::info_bar_element::measure(make_notice_config(notice), measure, bar_width).height };
                total += height;
                if (column == nullptr)
                    continue;
                if (rescan == nullptr)
                    column->add(make_notice_bar(notice), height);
                else
                {
                    auto row { make_row(u8"notice-rescan-row", rescan_button_gap, { .right = rescan_button_gap }) };
                    row->add_flexible(make_notice_bar(notice));
                    row->add_fit(std::move(rescan));
                    column->add(std::move(row), height);
                }
            }
            return total;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_divider(std::u8string owner)
        {
            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.divider; };
            return std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, std::move(owner) }, std::move(config));
        }

        // 확대 자리 키의 마지막 이름이다(빈 키면 연 폴더 이름). 뒤로·앞으로·위로 툴팁이 갈 곳을 말한다.
        [[nodiscard]] std::u8string place_name(const app_state& state, const std::u8string_view key)
        {
            if (key.empty())
                return state.workspace_name;
            const std::size_t slash { key.rfind(u8'\\') };
            return std::u8string { slash == std::u8string_view::npos ? key : key.substr(slash + 1) };
        }

        // 키의 부모 키다(맨 위 조각이면 빈 키 = 루트).
        [[nodiscard]] std::u8string_view parent_of(const std::u8string_view key)
        {
            const std::size_t slash { key.rfind(u8'\\') };
            return slash == std::u8string_view::npos ? std::u8string_view {} : key.substr(0, slash);
        }

        // 확대한 경로의 조각들이다(루트 다음부터). 루트 조각은 따로 선다(`path_bar_element`).
        // 앞 조각은 모두 다음 조각(폴더)을 품으므로 꺾쇠가 선다. 마지막 조각(지금 자리)은 들어갈 폴더가 있을 때만 선다.
        [[nodiscard]] std::vector<luil::breadcrumb_segment> zoom_segments(const app_state& state)
        {
            std::vector<luil::breadcrumb_segment> segments {};
            if (state.stage != app_stage::main)
                return segments;
            std::size_t start { 0 };
            while (start < state.zoom.size())
            {
                std::size_t end { state.zoom.find(u8'\\', start) };
                if (end == std::u8string::npos)
                    end = state.zoom.size();
                segments.push_back({ .key = state.zoom.substr(0, end), .label = state.zoom.substr(start, end - start), .has_children = true });
                start = end + 1;
            }
            if (segments.empty() == false)
                segments.back().has_children = state.zoom_info.has_folders;
            return segments;
        }

        [[nodiscard]] luil::input_action segment_menu_action(const std::u8string& key, const luil::ui_action_context& context)
        {
            return luil::make_app_action(path_menu_intent { path_menu_state { .kind = path_menu_kind::segment, .key = key, .x = context.x, .y = context.y } });
        }

        // 경로 막대의 루트 조각이다. luil 경로 막대의 조각과 같은 글·여백·hover로 그린다.
        // 따로 세우는 까닭: 루트만 담은 luil 막대는 그 조각이 "지금 자리"(마지막 조각)라 누를 수 없다(breadcrumb_element.h
        // `navigate`). 확대해 들어간 동안에는 루트가 눌러 돌아갈 자리여야 한다.
        class root_crumb_element final : public luil::ui_element
        {
        public:
            root_crumb_element(std::u8string label, const bool current, const bool menu, const char32_t glyph = 0)
                : ui_element({ kind_button, std::u8string { path_root_owner } })
                , label_ { std::move(label) }
                , current_ { current }
                , glyph_ { glyph }
            {
                set_tooltip(current_ ? label_ : tr(u8"view.go", { { u8"label", label_ } }));
                // 조각 우클릭은 경로 복사 · 탐색기에서 보기다(지금 자리도 연다).
                if (menu)
                {
                    set_action(luil::ui_trigger::right_click, [](const luil::ui_action_context& context) -> std::vector<luil::input_action>
                        {
                            return { segment_menu_action({}, context) };
                        }
                    );
                }
                // 지금 자리도 Tab으로 서서 이름을 읽는다(luil 막대의 지금 자리와 같다).
                set_tab_stop(true);
                if (current_)
                    return;
                set_cursor(luil::ui_cursor::hand);
                set_action(luil::ui_trigger::left_click, luil::make_message_action(navigate_intent {}));
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            [[nodiscard]] std::optional<luil::size_f> preferred_size(const luil::measure_context& context, float) const override
            {
                const float glyph { glyph_ != 0 ? path_glyph_size + path_glyph_gap : 0.0f };
                // 지금 자리는 굵게 그리므로 굵은 글로 잰다. 보통 굵기로 재면 짧은 이름("ws")도 말줄임된다.
                const luil::font_style face { .weight = current_ ? luil::font_weight::semibold : luil::font_weight::regular };
                return luil::size_f { std::ceil(context.text_width(label_, path_font_size, face)) + 1.0f + path_item_padding * 2.0f + glyph, path_bar_height };
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                const luil::rect_f box { bounds() };
                const float scale { context.scale };
                if (current_ == false)
                    luil::draw_hover_fill(context, box, id(), interaction, enabled(), path_item_corner);
                const float padding { path_item_padding * scale };
                float left { box.x + padding };
                // 폴더 열기의 루트 조각은 folder_library 글리프가 앞에 선다(여러 작업 영역을 담은 폴더).
                if (glyph_ != 0 && context.codicon_typeface != nullptr && box.width >= padding * 2.0f + path_glyph_size * scale)
                {
                    const SkFont font { sk_ref_sp(context.codicon_typeface), path_glyph_size * scale };
                    luil::draw_centered_glyph(context.canvas, glyph_, { left, box.y, path_glyph_size * scale, box.height }, font
                        , luil::solid_paint(current_ ? context.palette.primary_foreground : context.palette.secondary_foreground)
                    );
                }
                if (glyph_ != 0)
                    left += (path_glyph_size + path_glyph_gap) * scale;
                const luil::rect_f text { left, box.y, std::max(0.0f, box.x + box.width - padding - left), box.height };
                // 지금 자리는 본문 색 굵게, 지나온 조각은 보조 색이다(MainV2 `.seg.cur`).
                luil::draw_text_block(context, label_, text
                    , { .font = { .size = path_font_size, .weight = current_ ? luil::font_weight::semibold : luil::font_weight::regular }, .elide = luil::text_elide::end }
                    , luil::solid_paint(current_ ? context.palette.primary_foreground : context.palette.secondary_foreground)
                );
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::link, .name = current_ ? label_ + tr(u8"view.current") : label_ };
            }

        private:
            std::u8string label_ {};
            bool current_ { false };
            char32_t glyph_ { 0 };
        };

        // 루트 조각 뒤의 꺾쇠 단추다. luil 막대 안의 꺾쇠(글리프 12, 칸 16)와 같은 모양이고, 누르면 루트의 하위 폴더 메뉴를 연다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_root_chevron(const std::u8string& root_name)
        {
            luil::button_config config {};
            config.glyph = luil::codicons::icon_chevron_right;
            config.icon_size = path_separator_glyph;
            config.corner_radius = path_item_corner;
            auto chevron { std::make_unique<luil::button_element>(luil::ui_element_id { kind_button, std::u8string { path_root_chevron_owner } }, std::move(config)) };
            chevron->set_tooltip(root_name + tr(u8"view.children"));
            chevron->set_access_name(root_name + tr(u8"view.children"));
            chevron->set_tab_stop(true);
            chevron->set_cursor(luil::ui_cursor::hand);
            chevron->set_action(luil::ui_trigger::left_click, luil::make_message_action(path_menu_intent { path_menu_state { .kind = path_menu_kind::children } }));
            return chevron;
        }

        // 경로 막대 줄이다: [루트] › [확대한 경로] [확대 요약·안내 글].
        //
        // luil 경로 막대는 폭이 모자라면 **앞부터** 접는다(breadcrumb_element.h) — 루트가 먼저 사라진다. 깊이 들어간
        // 사용자에게는 어느 작업 영역인지(루트)와 지금 자리(끝)가 함께 보여야 하므로 루트를 조각 하나로 따로 세우고, 나머지
        // 막대가 루트 바로 뒤(가운데)부터 "…"로 접게 해 "루트 › … › 끝"이 되게 한다. 깊이에 끝이 없어도(30단계, 260자 넘는 경로)
        // 루트·"…"·끝 몇 조각만 남는다.
        // 또 막대를 맞춤(`add_fit`)으로 담으면 원하는 폭이 그대로 slot이 되어 접히지 않고 넘친다. 그래서 이 줄이 남은 폭에서
        // 막대의 원하는 폭과 남은 폭 중 작은 쪽을 주고, 그러고도 남는 폭에만 꼬리 글을 둔다.
        //  - 확대 요약("14.9 GB · 전체의 80%")은 다 들어갈 때만 둔다. 반 토막 난 수치는 틀린 수치로 읽힌다.
        //  - 안내 글은 120 이상 남으면 끝을 줄여 둔다.
        //  - 막대의 지금 자리 조각(current)이 다 접고도 들지 않아 끝이 줄면 그 조각에 전체 이름을 툴팁으로 단다. luil 막대의 조각은
        //    툴팁이 없어 줄어든 이름을 볼 길이 없었다. 다 들면 달지 않는다(같은 글이 겹쳐 뜬다).
        class path_bar_element final : public luil::ui_element
        {
        public:
            path_bar_element(
                std::unique_ptr<luil::ui_element> root
                , std::unique_ptr<luil::ui_element> chevron
                , std::unique_ptr<luil::ui_element> rest
                , std::optional<luil::breadcrumb_segment> current
                , std::unique_ptr<luil::ui_element> tail
                , const bool tail_elides
                , const float tail_gap
            )
                : ui_element({ kind_layout, u8"path-bar-row" })
                , current_ { std::move(current) }
                , tail_elides_ { tail_elides }
                , tail_gap_ { tail_gap }
            {
                root_ = root.get();
                add_child(std::move(root));
                if (chevron != nullptr)
                {
                    chevron_ = chevron.get();
                    add_child(std::move(chevron));
                }
                if (rest != nullptr)
                {
                    rest_ = rest.get();
                    add_child(std::move(rest));
                }
                tail_ = tail.get();
                add_child(std::move(tail));
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
                const luil::rect_f box { context.slot };
                const float scale { context.scale > 0.0f ? context.scale : 1.0f };
                const luil::measure_context measure { context.measure() };
                const float right { box.x + box.width };
                float x { box.x };
                const auto place = [&](luil::ui_element& child, const float wanted)
                {
                    const float width { std::max(0.0f, std::min(wanted, right - x)) };
                    child.arrange(context.for_child({ x, box.y, width, box.height }));
                    x += width;
                };
                const auto wanted_width = [&](const luil::ui_element& child)
                {
                    const std::optional<luil::size_f> size { child.preferred_size(measure, std::max(0.0f, right - x) / scale) };
                    return size.has_value() ? size->width * scale : 0.0f;
                };

                // 긴 루트 이름도 꺾쇠의 클릭 영역과 접힌 경로의 끝을 밀어내지 않게 한다.
                const float separator { chevron_ != nullptr ? path_separator_width * scale : 0.0f };
                const float available { std::max(0.0f, box.width - separator) };
                const float rest_width { rest_ != nullptr ? wanted_width(*rest_) : 0.0f };
                const float reserve_rest { std::min({ rest_width, path_rest_minimum * scale, available / 2.0f }) };
                place(*root_, std::min(wanted_width(*root_), available - reserve_rest));
                if (chevron_ != nullptr)
                {
                    chevron_->set_visible(box.width >= separator);
                    place(*chevron_, chevron_->visible() ? separator : 0.0f);
                }
                const float wanted { wanted_width(*tail_) };
                if (rest_ != nullptr)
                {
                    // 확대 요약은 막대보다 먼저 자리를 잡는다. 막대가 남은 폭을 다 받으면 접힌 뒤에도 빈자리만 남고 요약이 사라진다.
                    // 막대가 접혀도 "…"과 끝 조각이 설 폭(path_rest_minimum)은 남긴다.
                    float reserve { tail_elides_ ? 0.0f : tail_gap_ * scale + wanted };
                    if (right - x - reserve < path_rest_minimum * scale)
                        reserve = 0.0f;
                    place(*rest_, std::min(rest_width, std::max(0.0f, right - x - reserve)));
                    // 접힌 막대는 받은 폭의 앞쪽만 쓴다. 꼬리 글은 실제로 선 마지막 조각 바로 뒤에 둔다(MainV2: 경로 뒤 6).
                    float used { rest_->bounds().x };
                    for (const auto& child : rest_->children())
                    {
                        if (child->visible() == false)
                            continue;
                        // 경로 끝에서 칸이 잘려도 아이콘은 원래 크기로 그려진다. 온전히 들어가는 단추만 남긴다.
                        const auto kind { child->id().kind };
                        if (kind == luil::ui_element_kind::breadcrumb_chevron || kind == luil::ui_element_kind::breadcrumb_overflow)
                        {
                            if (child->bounds().width < path_separator_glyph * scale)
                            {
                                child->set_visible(false);
                                continue;
                            }
                            child->set_cursor(luil::ui_cursor::hand);
                        }
                        if (child->bounds().width > 0.0f)
                            used = std::max(used, child->bounds().x + child->bounds().width);
                    }
                    x = std::min(x, used);
                    mark_current_elided(measure, scale);
                }
                x += tail_gap_ * scale;
                const float room { right - x };
                const bool shown { tail_elides_ ? room >= std::min(wanted, path_hint_minimum * scale) : room >= wanted };
                tail_->set_visible(shown);
                place(*tail_, shown ? std::min(wanted, room) : 0.0f);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                // luil 경로 조각은 이미 배율을 곱한 반경을 draw_hover_fill에 넘긴다.
                // 배율이 다르면 루트와 같은 반경으로 바탕만 먼저 그리고, 조각에는 글과 초점 표시를 맡긴다.
                constexpr auto item { luil::ui_element_kind::breadcrumb_item };
                if (rest_ == nullptr || context.scale == 1.0f || (interaction.hovered.kind != item && interaction.pressed.kind != item))
                {
                    draw_children(context, interaction);
                    return;
                }

                auto content { interaction };
                for (const auto& child : rest_->children())
                {
                    if (child->visible() == false || child->id().kind != item || child->action(luil::ui_trigger::left_click) == nullptr)
                        continue;
                    if (child->id() != interaction.hovered && child->id() != interaction.pressed)
                        continue;
                    luil::draw_hover_fill(context, child->bounds(), child->id(), interaction, child->enabled(), path_item_corner);
                    if (child->id() == interaction.hovered)
                        content.hovered = {};
                    if (child->id() == interaction.pressed)
                        content.pressed = {};
                }
                draw_children(context, content);
            }

            // 루트 조각과 나머지 막대를 한 랜드마크로 묶는다. 루트만 있을 때(확대하지 않았을 때)도 경로 막대가 보조 기술에 선다.
            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::navigation, .name = tr(u8"view.path") };
            }

        private:
            [[nodiscard]] static luil::ui_element* find_child(luil::ui_element& element, const luil::ui_element_id& id)
            {
                for (const std::unique_ptr<luil::ui_element>& child : element.children())
                {
                    if (child->id() == id)
                        return child.get();
                    if (luil::ui_element* const found { find_child(*child, id) }; found != nullptr)
                        return found;
                }
                return nullptr;
            }

            // 지금 자리 조각이 받은 폭이 그 조각의 원하는 폭(luil이 재는 글 + 안쪽 여백)보다 좁으면 전체 이름을 툴팁으로 단다.
            void mark_current_elided(const luil::measure_context& measure, const float scale)
            {
                if (current_.has_value() == false || rest_ == nullptr)
                    return;
                luil::ui_element* const item { find_child(*rest_, luil::breadcrumb_segment_id(path_bar_owner, current_->key)) };
                if (item == nullptr)
                    return;
                luil::breadcrumb_config alone {};
                alone.segments = { *current_ };
                const float natural { luil::breadcrumb_element::width_for(alone, measure, std::numeric_limits<float>::infinity()) };
                const bool elided { item->bounds().width / scale + 0.5f < natural };
                item->set_tooltip(elided ? current_->label : std::u8string {});
            }

            luil::ui_element* root_ { nullptr };
            luil::ui_element* chevron_ { nullptr };
            luil::ui_element* rest_ { nullptr };
            luil::ui_element* tail_ { nullptr };
            // 막대의 지금 자리 조각이다(꺾쇠 없이 그 조각 하나만의 폭을 잰다). 루트에 있으면 비어 있다.
            std::optional<luil::breadcrumb_segment> current_ {};
            bool tail_elides_ { false };
            float tail_gap_ { 0.0f };
        };

        // 폴더 열기 맨 위 단계의 머리 요약이다. 11px 보조 글자이고 숫자만 본문 색 굵게다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_head_summary(const app_state& state)
        {
            auto row { make_row(u8"navigation-head-summary", 0.0f) };
            row->set_hit_opaque(false);
            const auto add = [&row](std::u8string owner, std::u8string text, const bool strong)
            {
                row->add_fit(make_label(std::move(owner), std::move(text), 11.0f
                    , strong ? luil::label_color_role::primary : luil::label_color_role::dim
                    , strong ? luil::font_weight::semibold : luil::font_weight::regular
                ));
            };
            add(u8"head-workspaces-label", tr(u8"view.workspaces"), false);
            add(u8"head-workspaces", tr(u8"view.workspace_count", { { u8"count", format_count(state.overview->workspaces.size()) } }), true);
            add(u8"head-total-label", tr(u8"view.total"), false);
            add(u8"head-total", format_bytes(state.totals.total_bytes), true);
            add(u8"head-artifacts-label", tr(u8"view.artifacts"), false);
            add(u8"head-artifacts", format_bytes(state.totals.artifact_bytes), true);
            return row;
        }

        // 확대 요약이다: "지금 폴더 크기 · 전체의 N%"(11px 보조 글자).
        [[nodiscard]] std::u8string zoom_summary_text(const app_state& state)
        {
            return tr(u8"view.share", { { u8"size", format_bytes(state.zoom_info.bytes) }, { u8"percent", percent_text(state.zoom_info.bytes, state.zoom_info.total_bytes) } });
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_path_bar(const app_state& state)
        {
            const bool main { state.stage == app_stage::main };
            std::vector<luil::breadcrumb_segment> rest { zoom_segments(state) };
            const bool at_root { rest.empty() };

            std::unique_ptr<luil::ui_element> rest_bar {};
            std::optional<luil::breadcrumb_segment> current {};
            if (at_root == false)
            {
                current = rest.back();
                current->has_children = false;
                luil::breadcrumb_config crumbs {};
                crumbs.owner = std::u8string { path_bar_owner };
                crumbs.segments = std::move(rest);
                crumbs.name = tr(u8"view.zoom_path");
                crumbs.current_label = tr(u8"view.current_location");
                crumbs.children_label = tr(u8"view.subfolders");
                crumbs.collapsed_label = tr(u8"view.collapsed");
                crumbs.navigate = [](const std::u8string& key)
                {
                    return luil::make_app_action(navigate_intent { key });
                };
                // 꺾쇠는 그 폴더의 하위 폴더 메뉴, "…"은 접힌 앞 조각 메뉴(위에서부터), 우클릭은 경로 복사 · 탐색기에서 보기다.
                crumbs.open_children = [](const std::u8string& key, const luil::ui_action_context&)
                {
                    return luil::make_app_action(path_menu_intent { path_menu_state { .kind = path_menu_kind::children, .key = key } });
                };
                crumbs.open_collapsed = [](const std::vector<std::u8string>& keys, const luil::ui_action_context&)
                {
                    return luil::make_app_action(path_menu_intent { path_menu_state { .kind = path_menu_kind::collapsed, .keys = keys } });
                };
                crumbs.context_menu = [](const std::u8string& key, const luil::ui_action_context& context)
                {
                    return segment_menu_action(key, context);
                };
                rest_bar = std::make_unique<luil::breadcrumb_element>(std::move(crumbs));
            }

            const bool folder { state.mode == open_mode::folder_of_workspaces };
            // 꼬리 글: 폴더 열기의 맨 위 단계는 머리 요약("작업 영역 12개 · 전체 48.2 GB · 산출물 29.9 GB"), 확대해 들어가면 확대 요약,
            // 작업 영역 하나의 맨 위 단계는 들어가는 법을 말하는 안내 글이다. 스캔 중에는 연 경로를 보인다.
            std::unique_ptr<luil::ui_element> tail {};
            bool elides { false };
            float gap { path_summary_gap };
            if (folder && main && at_root && state.overview != nullptr)
            {
                tail = make_head_summary(state);
            }
            else if (main && at_root == false && state.zoom_info.total_bytes > 0)
            {
                auto summary { make_label(u8"navigation-zoom-summary", zoom_summary_text(state), 11.0f, luil::label_color_role::dim) };
                // 툴팁이 서야 하므로 포인터를 받는다(보통 라벨은 받지 않고 흘린다).
                summary->set_hit_opaque(true);
                summary->set_tooltip(tr(u8"view.share_hint"));
                tail = std::move(summary);
            }
            else
            {
                tail = make_label(u8"navigation-hint", main ? std::u8string { tr(u8"view.drill") } : state.workspace_path, 12.0f, luil::label_color_role::dim);
                elides = true;
                gap = path_hint_gap;
            }
            // 루트 뒤 꺾쇠는 루트 아래에 폴더가 있을 때만이다. 확대해 들어가 있으면 늘 있다(지나온 폴더).
            std::unique_ptr<luil::ui_element> chevron {};
            if (main && (at_root == false || state.zoom_info.has_folders))
                chevron = make_root_chevron(state.workspace_name);
            return std::make_unique<path_bar_element>(
                std::make_unique<root_crumb_element>(state.workspace_name, at_root, main, folder ? luil::codicons::icon_folder_library : 0)
                , std::move(chevron)
                , std::move(rest_bar)
                , std::move(current)
                , std::move(tail)
                , elides
                , gap
            );
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_legend(const app_state& state)
        {
            const bool ready { state.stage == app_stage::main && state.result != nullptr };
            constexpr std::array<display_class, 6> order {
                display_class::certain, display_class::candidate, display_class::review
                , display_class::dependency, display_class::protected_, display_class::other
            };
            auto row { make_row(u8"legend", legend_spacing) };
            for (std::size_t index = 0; index < order.size(); ++index)
            {
                const display_class kind { order[index] };
                std::u8string size {};
                if (kind != display_class::other)
                    size = ready ? format_bytes(state.totals.class_bytes[static_cast<std::size_t>(kind)]) : std::u8string { u8"—" };
                // 칩을 누르면 그 분류만 강조하고(다시 누르면 푼다), Ctrl+누르기는 강조 묶음에 더하고 뺀다.
                // 보기 ▸ 분류 강조와 같은 값(`app_state::highlight`) 하나를 쓴다. 강조 밖 칩은 보통 모양 그대로다(design.md 범례 칩).
                legend_state chip {};
                if (ready && state.modal == modal_kind::none)
                {
                    chip.action = [kind](const luil::ui_action_context& context) -> std::vector<luil::input_action>
                    {
                        return { luil::make_app_action(legend_click_intent { kind, context.control }) };
                    };
                }
                chip.highlighted = state.highlight != 0 && highlight_shows(state.highlight, kind);
                chip.shortcut = u8"Ctrl+" + format_count(index + 1);
                // 스캔 중에는 칩이 자리만 지킨다. 꺼진 단추로 서서 왜 꺼졌는지 툴팁이 말한다(StatesV2).
                if (state.stage == app_stage::scanning)
                    chip.disabled_reason = tr(u8"view.size_pending");
                row->add_fit(std::make_unique<legend_item>(u8"legend-" + std::u8string { display_class_name(kind) }, kind, std::u8string { display_class_name(kind) }, std::move(size), std::move(chip)));
            }
            // 칩 여섯을 보조 기술의 묶음 하나("분류 강조")로 세운다. stack은 이름을 주어도 접혀 칩이 창 바로 아래에 선다.
            return make_region(u8"legend-region", luil::access_role::group, tr(u8"view.highlight"), std::move(row));
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_navigation(const app_state& state)
        {
            const bool main { state.stage == app_stage::main };
            // 탐색 막대(32): 뒤로·앞으로·위로 단추 26×26(사이 2, 뒤 4) + 경로 막대 + 확대 요약 + 남는 폭 + 범례 칩 여섯(MainV2).
            auto row { make_row(u8"navigation", navigation_spacing, luil::edge_insets { .left = 8.0f, .top = 0.0f, .right = 8.0f, .bottom = 1.0f }) };
            const command_status back { evaluate_command(state, command_ids::back) };
            const command_status forward { evaluate_command(state, command_ids::forward) };
            const command_status up { evaluate_command(state, command_ids::up) };
            // 툴팁은 갈 곳 이름과 단축키다. 꺼졌으면 까닭을 쓴다(design.md 보조 기술 이름).
            const auto tip = [](const std::u8string_view name, const std::u8string& place, const std::u8string_view keys, const command_status& status)
            {
                if (status.enabled == false)
                    return std::u8string { name } + u8" (" + std::u8string { keys } + u8") — " + status.reason;
                return std::u8string { name } + u8" — " + place + u8" (" + std::u8string { keys } + u8")";
            };
            const std::u8string back_place { state.zoom_back.empty() ? std::u8string {} : place_name(state, state.zoom_back.back()) };
            const std::u8string forward_place { state.zoom_forward.empty() ? std::u8string {} : place_name(state, state.zoom_forward.back()) };
            const std::u8string up_place { place_name(state, parent_of(state.zoom)) };
            const luil::stack_item button { .length = navigation_button, .cross_length = navigation_button };
            row->add(std::make_unique<tool_button>(u8"navigate-back", luil::codicons::icon_arrow_left, tr(u8"view.back"), tip(tr(u8"view.back"), back_place, u8"Alt+←", back)
                    , luil::make_message_action(run_command_intent { std::u8string { command_ids::back } }), main && back.enabled, std::nullopt
                ), button
            );
            row->add(std::make_unique<tool_button>(u8"navigate-forward", luil::codicons::icon_arrow_right, tr(u8"view.forward"), tip(tr(u8"view.forward"), forward_place, u8"Alt+→", forward)
                    , luil::make_message_action(run_command_intent { std::u8string { command_ids::forward } }), main && forward.enabled, std::nullopt
                ), button
            );
            row->add(std::make_unique<tool_button>(u8"navigate-up", luil::codicons::icon_arrow_up, tr(u8"view.up"), tip(tr(u8"view.up"), up_place, u8"Alt+↑, Backspace", up)
                    , luil::make_message_action(navigate_up_intent {}), main && up.enabled, std::nullopt
                ), button
            );
            row->add_gap(navigation_after_buttons - navigation_spacing * 2.0f);

            // 경로 막대는 남은 폭을 받아 그 안에서 접는다. 맞춤으로 담으면 깊은 경로가 범례를 밀어내고 넘친다.
            row->add(make_path_bar(state), { .weight = 1.0f, .cross_length = path_bar_height, .minimum = 0.0f });
            row->add_gap(path_legend_gap - navigation_spacing * 2.0f);
            row->add_fit(make_legend(state));

            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.window_background; };
            config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            config.border_sides = { .top = false, .right = false, .bottom = true, .left = false };
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"navigation-panel" }, std::move(config)) };
            panel->set_content(std::move(row));
            return panel;
        }

        // 트리맵 자리다. 바깥 여백 8 안에 크기 지도 요소 하나가 선다. 칸이 없으면(빈 폴더) 안내 글만 둔다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_treemap_area(const app_state& state, std::shared_ptr<const treemap_model> model)
        {
            luil::stack_config config {};
            config.direction = luil::stack_direction::column;
            config.padding = luil::edge_insets::all(treemap_margin);
            config.cross_alignment = luil::stack_alignment::stretch;
            auto slot { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"treemap-slot" }, config) };
            if (model == nullptr || model->cells.empty())
            {
                config.main_alignment = luil::stack_main_alignment::center;
                config.cross_alignment = luil::stack_alignment::center;
                auto empty { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"treemap-empty-slot" }, config) };
                empty->add_fit(make_label(u8"treemap-empty", tr(u8"view.empty"), 12.0f, luil::label_color_role::dim));
                return empty;
            }

            treemap_view view {};
            view.selected = state.selected;
            view.tooltip_owner = state.tooltip_tile;
            view.outside_emphasis = state.outside_emphasis;
            // 범례 강조는 배치 캐시의 키가 아니다. 칸 모델은 그대로 두고 frame에서 넘긴다(강조 밖 칸의 채움·테 알파만 35%).
            view.highlight = state.highlight;
            // 작업 영역 칸 툴팁의 셋째 줄 끝 "· 체크 크기"다. 체크는 배치 캐시의 키가 아니라 여기서 붙인다.
            if (const workspace_summary* const hovered { find_workspace(state, state.tooltip_tile) }; hovered != nullptr)
                view.tooltip_suffix = tr(u8"view.selected", { { u8"size", hovered->checked_count > 0 ? format_bytes(hovered->checked_bytes) : tr(u8"view.none") } });
            view.checked.resize(model->cells.size(), 0);
            for (std::size_t index = 0; index < model->cells.size(); ++index)
            {
                const treemap_cell& cell { model->cells[index] };
                if (cell.tile.is_other)
                    continue;
                if (state.checked.contains(cell.key))
                    view.checked[index] = treemap_checked;
                else if (cell.container.empty() == false && state.checked.contains(cell.container))
                    view.checked[index] = treemap_container_checked;
            }
            view.model = std::move(model);
            slot->add_flexible(std::make_unique<treemap_element>(std::move(view)));
            return slot;
        }

        // content_height는 패널이 받는 높이다(논리 픽셀, 0이면 모른다). 상세 카드는 표가 행 minimum_visible_rows개를 보일 자리를
        // 남기고 그 안에서 근거 상자를 줄인다 — 960×600에서 후보를 고른 주 화면도 표가 6행 넘게 보인다(design.md 상세 카드).
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_right_panel(const app_state& state, const float panel_width, const float content_height)
        {
            auto column { make_column(u8"side-column", 0.0f) };
            if (state.delete_result.has_value())
            {
                column->add_flexible(build_result_card(state));
            }
            else if (state.stage == app_stage::main && state.result != nullptr)
            {
                // 표 자리를 빼면 남는 것이 없는 아주 낮은 창에서도 상한은 0(없음)이 아니라 1이다 — 카드는 가장 작은 꼴로 선다.
                const float card_limit { content_height > 0.0f ? std::max(1.0f, content_height - 1.0f - table_head_height - artifact_table_minimum_height(state, panel_width)) : 0.0f };
                detail_card_view card { build_detail_card(state, panel_width, card_limit) };
                column->add(std::move(card.element), card.height);
                column->add(make_divider(u8"side-divider"), 1.0f);
                column->add(build_artifact_head(state, panel_width), table_head_height);
                column->add_flexible(build_artifact_table(state, panel_width));
            }
            else
            {
                column->add(build_artifact_head(state), table_head_height);
                column->add(make_divider(u8"side-divider"), 1.0f);
                column->add_flexible(build_scanning_panel_body());
            }

            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"side-panel" }, std::move(config)) };
            panel->set_content(std::move(column));
            return panel;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_content(const app_state& state, const float width, const float panel_width, const float content_height, std::shared_ptr<const treemap_model> treemap)
        {
            // make_row는 교차축 가운데 정렬이다. 판들이 높이를 꽉 채워 받도록 stretch로 따로 짓는다.
            luil::stack_config config {};
            config.direction = luil::stack_direction::row;
            config.cross_alignment = luil::stack_alignment::stretch;
            auto content { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"content" }, config) };
            // 폴더 열기의 작업 영역 목록이다. 접으면 폭 0이라 담지 않는다(보기 ▸ 작업 영역 목록, Ctrl+Shift+B).
            const float side { sidebar_width(state) };
            if (side > 0.0f)
                content->add(build_workspace_sidebar(state), side);
            // 폴더 열기를 스캔하는 동안 사이드바(찾는 중 행)까지 서면 좁은 창에서 진행 카드가 설 폭이 모자란다. 그때 패널이 빈 안내
            // ("스캔이 끝나면 …")뿐이면 그 자리를 카드에 내준다. 설정(panel_visible)은 그대로라 스캔이 끝나면 패널이 다시 선다.
            // 휴지통으로 옮긴 뒤의 다시 스캔이면 패널에 결과 카드가 있어 내주지 않는다 — 그때는 진행 카드가 남은 폭에 맞춰 준다.
            const bool yield_panel {
                state.stage == app_stage::scanning
                && side > 0.0f
                && state.delete_result.has_value() == false
                && width - side - panel_width - split_width < scanning_area_minimum_width
            };
            const bool panel { right_panel_visible(state) && yield_panel == false };
            if (state.stage == app_stage::main)
                content->add_flexible(make_treemap_area(state, std::move(treemap)));
            else
                content->add_flexible(build_scanning_area(state, width - side - (panel ? panel_width + split_width : 0.0f)));
            // 보기 ▸ 오른쪽 패널(Ctrl+B)로 접으면 트리맵이 창 폭을 다 쓴다.
            if (panel == false)
                return content;

            luil::split_handle_config split {};
            split.axis = luil::split_axis::horizontal;
            split.grows = luil::split_grows::toward_start;
            split.resize = [](const float delta) { return luil::make_app_action(panel_resize_intent { delta }); };
            // 폭은 끌기가 끝날 때만 저장한다. 끄는 동안 frame마다 설정 파일을 쓰지 않는다.
            split.finish = [] { return luil::make_app_action(panel_resize_finished_intent {}); };
            split.resting_divider = true;
            auto handle { std::make_unique<luil::split_handle_element>(luil::ui_element_id { kind_layout, u8"panel-split" }, std::move(split)) };
            handle->set_access_name(tr(u8"view.panel_width"));
            handle->set_tooltip(tr(u8"view.panel_hint"));
            content->add(std::move(handle), split_width);
            content->add(make_right_panel(state, panel_width, content_height), panel_width);
            return content;
        }
    }

    luil::info_bar_config make_notice_config(const workspace_notice& notice)
    {
        luil::info_bar_config config {};
        config.owner = u8"notice-" + notice.key;
        config.severity = notice.severity;
        config.title = notice.title;
        config.message = notice.message;
        config.max_lines = 2;
        // 설정 경고 막대의 X는 바로 닫지 않고 확인 창을 연다(dismiss_notice는 설정 막대를 받지 않는다).
        if (notice.closable && notice.close_confirms)
            config.close = luil::make_message_action(request_settings_warning_close_intent {});
        else if (notice.closable)
            config.close = luil::make_message_action(dismiss_notice_intent { notice.key });
        if (notice.action != notice_action::none && notice.action_label.empty() == false)
        {
            config.action_label = notice.action_label;
            config.action = luil::make_message_action(notice_action_intent { notice.key });
            config.action_tooltip = notice.action_tooltip;
        }
        config.close_tooltip = notice.close_tooltip.empty() ? std::u8string { tr(u8"view.close") } : notice.close_tooltip;
        return config;
    }

    std::unique_ptr<luil::ui_element> make_notice_bar(const workspace_notice& notice)
    {
        auto bar { std::make_unique<luil::info_bar_element>(make_notice_config(notice)) };
        if (notice.action_blocked.empty() && notice.close_blocked.empty())
            return bar;
        // 지은 막대의 단추 자식을 찾아 끄고 까닭을 툴팁으로 단다(꺼져도 툴팁은 선다. 무엇을 하는지 말하는 동작 툴팁보다 앞선다).
        // 닫기 단추는 툴팁만 바꾼다 — 접근 이름은 info_bar가 close_tooltip으로 따로 단 그대로 남는다.
        //  - 끈 단추는 커서를 화살표로 둔다 — luil은 손 모양을 단추를 지을 때 정하고 끌 때 바꾸지 않는데, 툴팁·커서·액션이 있으면
        //    꺼져도 포인터를 받는다. `info_bar_config::action_enabled`로 꺼도 그대로라 커서를 되돌리려면 단추를 찾아야 하고, 닫기
        //    단추를 끄는 칸은 없다(luil 7695e7d). 그래서 끄는 일은 두 단추 모두 여기서 한다.
        for (const std::unique_ptr<luil::ui_element>& child : bar->children())
        {
            if (child->id().kind == luil::ui_element_kind::info_bar_action && notice.action_blocked.empty() == false)
            {
                child->set_enabled(false);
                child->set_tooltip(notice.action_blocked);
                child->set_cursor(luil::ui_cursor::arrow);
            }
            else if (child->id().kind == luil::ui_element_kind::info_bar_close && notice.close_blocked.empty() == false)
            {
                child->set_enabled(false);
                child->set_tooltip(notice.close_blocked);
                child->set_cursor(luil::ui_cursor::arrow);
            }
        }
        return bar;
    }

    std::unique_ptr<luil::ui_element> build_settings_reload_confirm(const app_state& state)
    {
        if (state.modal != modal_kind::settings_reload)
            return nullptr;
        luil::message_box_config config {};
        config.owner = u8"settings-reload-confirm";
        config.severity = luil::ui_severity::warning;
        config.title = tr(u8"view.reload_prompt");
        config.body = settings_reload_body(state.settings_reload_changes);
        // 이번 실행의 규칙을 버리는 쪽이다. 첫 초점과 Enter가 [취소]에 가게 destructive로 둔다(삭제 확인 창의 기본 단추와 같다).
        // 넣는 차례는 거절, 긍정 순이다(luil message_box, 시안 SettingsTrouble).
        config.buttons.push_back({ .key = u8"keep", .text = tr(u8"view.cancel"), .role = luil::message_box_role::reject });
        config.buttons.push_back({ .key = u8"reload", .text = tr(u8"view.reload"), .role = luil::message_box_role::destructive });
        config.result = [](const std::u8string_view key)
        {
            return luil::make_app_action(settings_reload_answer_intent { key == u8"reload" });
        };
        // 이번 실행의 규칙을 버릴지 묻는 창이라 답을 단추로만 받는다(바깥 누름은 흡수만 한다).
        config.outside_dismisses = false;
        config.focus_return = { luil::ui_element_kind::info_bar_action, u8"notice-" + std::u8string { settings_notice_key } };
        return luil::make_message_box(std::move(config));
    }

    std::u8string settings_reload_body(const std::size_t changes)
    {
        // 처음 체크가 어떻게 되었는지는 결과 알림(성공 또는 "처음 체크는 아직 꺼 둡니다")이 말한다 — 다시 읽은 파일에 깨진 설정을
        // 옮긴 표시가 있으면 처음 체크는 그대로 꺼져 있다.
        return tr(u8"view.reload_warning", { { u8"count", format_count(changes) } });
    }

    std::unique_ptr<luil::ui_element> build_settings_warning_close_confirm(const app_state& state)
    {
        if (state.modal != modal_kind::settings_warning_close)
            return nullptr;
        luil::message_box_config config {};
        config.owner = std::u8string { settings_close_confirm_owner };
        config.severity = luil::ui_severity::warning;
        config.title = tr(u8"view.restore_prompt");
        config.body = settings_warning_close_body(state.settings_bad_name);
        // 닫으면 .bad에만 남은 예외가 지키던 폴더가 처음 체크될 수 있다. 첫 초점·Enter·Esc·바깥 누름이 모두 [취소]에 가게
        // [경고 닫기]는 destructive로 두고, 거절, 긍정 순으로 넣는다.
        config.buttons.push_back({ .key = std::u8string { settings_close_cancel_key }, .text = tr(u8"view.cancel"), .role = luil::message_box_role::reject });
        config.buttons.push_back({ .key = std::u8string { settings_close_accept_key }, .text = tr(u8"view.dismiss"), .role = luil::message_box_role::destructive });
        config.result = [](const std::u8string_view key)
        {
            return luil::make_app_action(settings_warning_close_answer_intent { key == settings_close_accept_key });
        };
        // 바깥 누름은 [취소]다. 아무것도 바꾸지 않는 쪽이라 안전하다.
        config.outside_dismisses = true;
        config.focus_return = { luil::ui_element_kind::info_bar_close, u8"notice-" + std::u8string { settings_notice_key } };
        return luil::make_message_box(std::move(config));
    }

    std::u8string settings_warning_close_body(const std::u8string_view bad_name)
    {
        const std::u8string name { bad_name.empty() ? std::u8string { settings_unknown_bad_text() } : std::u8string { bad_name } };
        return tr(u8"view.restore_warning", { { u8"file", name } });
    }

    std::optional<workspace_notice> settings_trouble_notice(const app_state& state)
    {
        if (state.settings_issue == settings_trouble::none)
            return std::nullopt;
        workspace_notice notice {};
        notice.key = std::u8string { settings_notice_key };
        notice.severity = luil::ui_severity::warning;
        notice.closable = false;
        // 제목 없이 한 문장이다. 막대가 늘 서 있으므로 960×600에서도 한 줄(높이 40)에 들어 표가 6행 넘게 남는다. 줄일 수 있는 제목
        // 대신 줄이 바뀌는 본문에 두어, 창이 더 좁거나 옮긴 파일 이름이 길어도 뜻을 잃지 않는다(막대가 높아질 뿐이다).
        if (state.settings_issue == settings_trouble::unreadable)
        {
            notice.message = tr(u8"view.unreadable_settings");
            notice.action_label = tr(u8"view.reload");
            notice.action = notice_action::reload_settings;
            notice.action_blocked = state.settings_reload_block;
            return notice;
        }
        notice.action_label = tr(u8"view.settings_folder");
        notice.action = notice_action::open_settings_folder;
        if (state.settings_issue == settings_trouble::damaged_kept)
        {
            notice.message = tr(u8"view.damaged");
            return notice;
        }
        // 깨져서 옮겼다(그 실행 또는 앞 실행). 사용자가 X → [경고 닫기]로 닫기 전까지 다음 실행도 이 막대를 이어 간다.
        //  - X는 확인 창을 연다. 스캔·판정·휴지통 이동 중에는 꺼지고 툴팁이 까닭을 말한다(접근 이름은 그대로).
        notice.closable = true;
        notice.close_confirms = true;
        notice.close_tooltip = std::u8string { settings_warning_close_tooltip_text() };
        notice.close_blocked = state.settings_close_block;
        if (state.settings_issue == settings_trouble::damaged_moved)
        {
            notice.message = tr(u8"view.damaged_moved", { { u8"file", state.settings_bad_name } });
            return notice;
        }
        // unreviewed다. 단정하지 않는다 — 이 실행들은 저장을 막지 않아 다시 넣은 예외가 설정 파일에도 있을 수 있다.
        const std::u8string name { state.settings_bad_name.empty() ? std::u8string { settings_unknown_bad_text() } : state.settings_bad_name };
        notice.message = tr(u8"view.missing_rules", { { u8"file", name } });
        // 이름을 모르면 [설정 폴더 열기]는 파일을 고르지 못하고 폴더만 연다. 그렇게 말해 둔다.
        if (state.settings_bad_name.empty())
            notice.action_tooltip = std::u8string { settings_folder_tooltip_text() };
        return notice;
    }

    std::vector<workspace_notice> workspace_notices(const app_state& state)
    {
        std::vector<workspace_notice> notices {};
        if (std::optional<workspace_notice> settings { settings_trouble_notice(state) }; settings.has_value())
            notices.push_back(std::move(*settings));
        if (state.delete_result.has_value())
            notices.push_back(make_result_notice(*state.delete_result));
        notices.insert(notices.end(), state.notices.begin(), state.notices.end());
        return notices;
    }

    std::u8string path_collapsed_more_key(const std::size_t hidden)
    {
        return std::u8string { path_menu_more_key } + u8":" + std::u8string { reinterpret_cast<const char8_t*>(std::to_string(hidden).c_str()) };
    }

    std::size_t path_collapsed_more_count(const std::u8string_view key)
    {
        const std::u8string prefix { std::u8string { path_menu_more_key } + u8":" };
        if (key.starts_with(prefix) == false || key.size() == prefix.size())
            return 0;
        std::size_t count { 0 };
        for (const char8_t letter : key.substr(prefix.size()))
        {
            if (letter < u8'0' || letter > u8'9' || count > 1'000'000)
                return 0;
            count = count * 10 + static_cast<std::size_t>(letter - u8'0');
        }
        return count;
    }

    std::vector<luil::menu_item_config> path_children_items(const app_state& state, const std::u8string_view key, const std::size_t limit)
    {
        std::vector<luil::menu_item_config> items {};
        const node_index node { state.result == nullptr ? no_node : (key.empty() ? node_index { 0 } : find_node_by_relative_path(*state.result, key)) };
        if (node == no_node || node >= state.result->nodes.size())
            return items;
        const scan_result& result { *state.result };
        const treemap_measure measure { state.settings.basis == size_basis::logical ? treemap_measure::logical : treemap_measure::allocated };
        const scan_node& parent { result.nodes[node] };
        // 들어갈 수 있는 하위 폴더다(재분석 지점은 따라가지 않는다). 크기 큰 순, 같으면 스캔의 차례(이름순)다.
        std::vector<node_index> folders {};
        for (std::uint32_t position = 0; position < parent.child_count; ++position)
        {
            const node_index child { result.child(parent, position) };
            const scan_node& item { result.nodes[child] };
            if (item.is_directory() && item.has(node_flag::reparse_point) == false)
                folders.push_back(child);
        }
        std::ranges::stable_sort(folders, [&result, measure](const node_index left, const node_index right)
            {
                return treemap_bytes(result.nodes[left], measure) > treemap_bytes(result.nodes[right], measure);
            }
        );
        if (folders.empty())
        {
            items.push_back({ .key = std::u8string { path_menu_more_key }, .label = tr(u8"view.no_folders"), .enabled = false });
            return items;
        }
        const std::u8string prefix { key.empty() ? std::u8string {} : std::u8string { key } + u8"\\" };
        const std::size_t shown { std::min(folders.size(), std::max<std::size_t>(1, limit)) };
        for (std::size_t index = 0; index < shown; ++index)
        {
            const scan_node& item { result.nodes[folders[index]] };
            luil::menu_item_config entry {};
            entry.key = prefix + item.name;
            // 아주 긴 폴더 이름(255자)은 메뉴를 창보다 넓게 만든다. 가운데를 줄인다 — 고르면 경로 막대에 온전한 이름이 선다.
            entry.label = elide_middle(item.name, path_menu_label_limit);
            entry.icon = luil::codicons::icon_folder;
            // 오른쪽 글은 크기다. 단축키가 아니라 보조 기술에는 도움말로 읽힌다.
            entry.shortcut_text = format_bytes(treemap_bytes(item, measure));
            entry.trailing_kind = luil::menu_trailing_kind::detail;
            items.push_back(std::move(entry));
        }
        if (folders.size() > shown)
        {
            luil::menu_item_config more {};
            more.key = std::u8string { path_menu_more_key };
            more.label = tr(u8"view.more", { { u8"n", format_count(folders.size() - shown) } });
            more.separator_above = true;
            items.push_back(std::move(more));
        }
        return items;
    }

    std::optional<luil::ui_popup> build_path_menu(const app_state& state, const luil::ui_tree& tree, const float scale)
    {
        if (state.path_menu.has_value() == false || state.stage != app_stage::main || state.result == nullptr)
            return std::nullopt;
        const path_menu_state& open { *state.path_menu };
        luil::menu_config menu {};
        menu.owner = u8"path-menu";
        luil::menu_popup_config popup {};
        popup.id = u8"path-menu";
        popup.scale = scale;
        const luil::ui_element* anchor { nullptr };
        const luil::rect_f client { tree.root() != nullptr ? tree.root()->bounds() : luil::rect_f {} };
        // 앵커 아래에 메뉴 줄이 몇 개 드는가다. 높이 상한을 주지 않은 메뉴 popup이 넘치면 host가 작업 영역 안으로 밀어 올려
        // 앵커와 제목 줄을 덮는다(field_popup.cpp place_field_popup). 그래서 항목 수를 자리에 맞춰 줄인다.
        //  - luil 7695e7d에 메뉴의 높이 상한과 흘림(`menu_config::maximum_height`·`scroll_offset`, `menu_popup_config::fit_to_limit`)이
        //    생겼다. 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다.
        const auto rows_below = [&client, scale](const luil::ui_element& field) -> std::size_t
        {
            const float factor { scale > 0.0f ? scale : 1.0f };
            const float room { (client.y + client.height - (field.bounds().y + field.bounds().height)) / factor - path_menu_gap };
            const float rows { (room - luil::menu_padding * 2.0f - luil::menu_separator_height) / luil::menu_row_height() };
            return rows >= 1.0f ? static_cast<std::size_t>(rows) : 1;
        };
        switch (open.kind)
        {
        case path_menu_kind::children:
        {
            anchor = tree.find(open.key.empty()
                ? luil::ui_element_id { kind_button, std::u8string { path_root_chevron_owner } }
                : luil::breadcrumb_chevron_id(path_bar_owner, open.key)
            );
            // "N개 더…" 줄 자리를 남긴다.
            const std::size_t rows { anchor != nullptr ? rows_below(*anchor) : path_children_limit + 1 };
            menu.items = path_children_items(state, open.key, std::min(path_children_limit, rows > 1 ? rows - 1 : 1));
            break;
        }
        case path_menu_kind::collapsed:
        {
            anchor = tree.find(luil::breadcrumb_collapsed_id(path_bar_owner));
            // 접힌 앞 조각을 위에서부터 늘어놓는다. 고르면 그 폴더로 간다.
            // 자리에 다 들지 않으면 지금 자리에 가까운(깊은) 조각을 남기고, 루트 쪽 나머지는 맨 위 한 줄 "위 단계 N개…"로 묶는다.
            // 그 줄을 고르면 묶은 조각들로 메뉴를 다시 연다(같은 규칙으로 또 묶는다).
            const std::size_t rows { anchor != nullptr ? rows_below(*anchor) : open.keys.size() };
            const std::size_t keep { open.keys.size() <= rows ? open.keys.size() : std::max<std::size_t>(1, rows - 1) };
            const std::size_t hidden { open.keys.size() - keep };
            if (hidden > 0)
            {
                luil::menu_item_config more {};
                more.key = path_collapsed_more_key(hidden);
                more.label = tr(u8"view.ancestors", { { u8"n", format_count(hidden) } });
                more.icon = luil::codicons::icon_ellipsis;
                menu.items.push_back(std::move(more));
            }
            for (std::size_t index = hidden; index < open.keys.size(); ++index)
            {
                const std::u8string& key { open.keys[index] };
                luil::menu_item_config entry {};
                entry.key = key;
                entry.label = elide_middle(place_name(state, key), path_menu_label_limit);
                entry.icon = luil::codicons::icon_folder;
                entry.separator_above = hidden > 0 && index == hidden;
                menu.items.push_back(std::move(entry));
            }
            break;
        }
        case path_menu_kind::segment:
            menu.items.push_back({ .key = std::u8string { path_menu_copy_key }, .label = tr(u8"view.copy_path"), .icon = luil::codicons::icon_copy });
            menu.items.push_back({ .key = std::u8string { path_menu_reveal_key }, .label = tr(u8"view.show_in_explorer"), .icon = luil::codicons::icon_link_external });
            popup.x = open.x / scale;
            popup.y = open.y / scale;
            break;
        }
        // 꺾쇠·"…"은 그 단추 아래에 연다. 단추가 이번 tree에 없으면(폭이 바뀌어 접혔다) 메뉴도 띄우지 않는다.
        if (open.kind != path_menu_kind::segment)
        {
            if (anchor == nullptr)
                return std::nullopt;
            popup.below = luil::field_popup_anchor { .field = anchor->bounds(), .limit = client, .gap = path_menu_gap };
        }
        menu.select = [kind = open.kind, key = open.key](const std::u8string& item)
        {
            return luil::make_app_action(path_menu_select_intent { kind, key, item });
        };
        // 고르면 driver가 메뉴를 닫는다(select_path_menu). "…" 메뉴의 "위 단계 N개…"는 고른 뒤 메뉴를 다시 열므로 닫는 메시지를
        // 뒤에 붙이지 않는다 — 붙이면 다시 연 메뉴를 곧바로 닫는다.
        if (open.kind != path_menu_kind::collapsed)
            menu.after_select = luil::make_message_action(close_path_menu_intent {});
        popup.dismiss = [](luil::popup_dismiss_reason) { return luil::make_app_action(close_path_menu_intent {}); };
        return luil::make_menu_popup(std::move(menu), std::move(popup));
    }

    float clamp_panel_width(const float panel_width, const float window_width) noexcept
    {
        const float room { std::max(minimum_panel_width, window_width - minimum_treemap_width - split_width) };
        return std::clamp(panel_width, minimum_panel_width, std::min(maximum_panel_width, room));
    }

    luil::size_f treemap_area_size(const app_state& state, const float width, const float height, const float scale)
    {
        // 사이드바가 서면 그 폭만큼 좁다. build_workspace_view가 같은 값으로 담아 배치 캐시가 칸 자리와 어긋나지 않는다.
        const float sidebar { sidebar_width(state) };
        const float side_width { (right_panel_visible(state) ? clamp_panel_width(state.settings.panel_width, width - sidebar) + split_width : 0.0f) + sidebar };
        const float notices_height { layout_notices(state, width, scale, nullptr) };
        const float content_height { height - navigation_height - notices_height - summary_bar_height };
        return {
            std::max(0.0f, width - side_width - treemap_margin * 2.0f)
            , std::max(0.0f, content_height - treemap_margin * 2.0f)
        };
    }

    std::unique_ptr<luil::ui_element> build_workspace_view(
        const app_state& state
        , const float width
        , const float height
        , const float scale
        , std::shared_ptr<const treemap_model> treemap
    )
    {
        const float panel_width { clamp_panel_width(state.settings.panel_width, width - sidebar_width(state)) };
        auto column { make_column(u8"workspace", 0.0f) };
        column->add(make_navigation(state), navigation_height);
        const float notices_height { layout_notices(state, width, scale, column.get()) };
        // 오른쪽 패널이 받을 높이다. 트리맵 자리(`treemap_area_size`)와 같은 식이다.
        const float content_height { height > 0.0f ? std::max(0.0f, height - navigation_height - notices_height - summary_bar_height) : 0.0f };
        column->add_flexible(make_content(state, width, panel_width, content_height, std::move(treemap)));
        column->add(build_summary_bar(state, width, scale), summary_bar_height);
        // 작업 영역을 연 뒤에도 폴더를 끌어 놓으면 그곳을 연다(시작 화면과 같은 판별).
        column->set_drop_target(make_folder_drop_target());
        set_side_button_commands(*column);
        // Backspace(위로)는 명령 표의 "위로"가 둘째 단축키로 받는다(presentation/commands.h). 여기서 따로 잡지 않는다.
        return column;
    }
}
