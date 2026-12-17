#include "presentation/views/artifact_table.h"
#include "domain/text_catalog.h"

#include "domain/size_format.h"
#include "presentation/category_colors.h"
#include "presentation/commands.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/views/view_parts.h"
#include "presentation/workspace_groups.h"
#include "presentation/workspace_view_model.h"

#include "luil/generated/codicons.h"
#include "luil/ui/check_element.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/layer_element.h"
#include "luil/ui/menu_element.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/scroll_area_element.h"
#include "luil/ui/table_element.h"
#include "luil/ui/text_block.h"
#include "luil/ui/virtual_list_element.h"

#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 열 폭이다(논리 픽셀, docs/design.md 표). 이름 열은 패널 폭에서 나머지를 뺀다. 체크 열은 폭 고정·맨 앞 고정이다.
        constexpr float check_column_width { 30.0f };
        // 시안은 등급 34지만 머리글 "등급"이 칸 여백(좌우 8) 안에 들지 않아 38로 둔다. 규칙 열은 규칙 ID(CM-01, US-12, EX-3)
        // 한 개가 11px로 들어가는 폭이다. 최소 폭은 머리글 글자가 칸 여백 안에 드는 폭이다.
        [[nodiscard]] const std::array<optional_table_column, 4>& optional_columns()
        {
            const float grade_width { active_ui_language() == ui_language::english ? 52.0f : 38.0f };
            static const std::array<optional_table_column, 4> columns {
                optional_table_column { u8"size", tr(u8"table.size"), 96.0f, 64.0f }
                , optional_table_column { u8"grade", tr(u8"table.grade"), grade_width, grade_width }
                , optional_table_column { u8"cost", tr(u8"table.cost"), 38.0f, 38.0f }
                , optional_table_column { u8"rule", tr(u8"table.rule"), 50.0f, 40.0f }
            };
            return columns;
        }
        // 이름 칸 꼬리(조건 이름·보호 이유)가 둘 다 넘칠 때 가질 수 있는 몫의 상한이다. 이름이 먼저 읽혀야 한다.
        constexpr float name_tail_share { 0.4f };
        constexpr std::u8string_view name_tail_separator { u8" — " };
        // 머리 체크 상자 자리의 접근 이름이다.
        constexpr std::u8string_view header_check_owner { u8"artifact-head-check" };
        constexpr float tool_button_size { 26.0f };
        // 고른 행 왼쪽의 accent 표식이다(시안 "왼쪽 3px accent 표식"). 체크 칸이 왼쪽 끝을 내준다.
        constexpr float selection_mark_width { 3.0f };
        constexpr float check_mark_gap { 5.0f };
        // 세로 막대가 서면 본문이 그만큼 좁아진다. 비용 열이 잘리지 않게 미리 비운다. luil 표가 막대에 내주는 폭과 같아야 한다 —
        // 모자라면 행이 많아 세로 막대가 설 때마다 몇 px 넘친 열 때문에 쓸모없는 가로 막대까지 선다.
        constexpr float scrollbar_reserve { luil::scroll_area_bar_width };
        constexpr float minimum_name_width { 120.0f };
        // 선택 열 폭의 위 한계다. 손으로 고친 설정·깨진 값(1e9 같은)이나 끌기가 표를 가로로 끝없이 늘이지 않게 한다.
        constexpr float maximum_column_width { 600.0f };
        constexpr float row_height { 24.0f };
        constexpr float search_field_height { 24.0f };
        constexpr float minimum_search_width { 120.0f };
        constexpr float chip_height { 22.0f };
        // 작업 영역 칩 이름의 글자 수 상한이다. 12px 글꼴에서 칩이 110px 안팎에 멈춰, 최소 패널 폭에서도 찾기 칸·거르기·자물쇠
        // 단추가 패널 안에 든다.
        constexpr std::size_t workspace_chip_limit { 12 };
        // 표 머리 줄의 늘 차지하는 폭(좌우 여백 28 + 사이 간격 6×5 + 단추 26×3)과 제목 어림 폭(글 + 간격 8)이다.
        // 개수 배지는 글에 따라 "12"에서 "1,234 / 5,678"까지 늘어 따로 센다(head_badge_width).
        constexpr float head_fixed_width { 28.0f + 5.0f * 6.0f + tool_button_size * 3.0f };
        constexpr float head_title_width { 86.0f };
        // 개수 배지의 최소 폭 어림과 글 밖 좌우 안쪽 여백이다.
        constexpr float head_badge_minimum_width { 40.0f };
        constexpr float head_badge_padding { 14.0f };
        // 칩이 섰을 때 찾기 칸의 최소 폭과 칩 단추의 좌우 안쪽 여백(글 밖) 어림이다.
        constexpr float minimum_chip_search_width { 72.0f };
        constexpr float chip_padding { 16.0f };

        // 12px 글꼴에서 글의 폭 어림이다. 머리 막대를 짓는 자리에는 글꼴이 없어 재지 못한다. 넉넉히 잡아 넘치지 않게 한다.
        [[nodiscard]] float estimated_text_width(const std::u8string_view text) noexcept
        {
            float width { 0.0f };
            for (const char8_t value : text)
            {
                const auto byte { static_cast<unsigned char>(value) };
                if (byte < 0x80u)
                    width += 7.0f;
                else if ((byte & 0xC0u) == 0xC0u)
                    width += 12.0f;
            }
            return width;
        }

        // 빈 표 안내의 줄 높이다(제목 한 줄, 본문 두 줄, 단추 한 줄).
        constexpr float empty_title_height { 18.0f };
        constexpr float empty_body_height { 32.0f };
        constexpr float empty_action_height { 28.0f };

        constexpr std::u8string_view table_owner { u8"artifacts" };

        // 그 자리(owner·종류)의 요소를 찾는다. 배치가 끝난 tree를 고치는 겉 요소가 쓴다(자식은 고칠 수 있는 포인터다).
        [[nodiscard]] luil::ui_element* find_element(luil::ui_element& element, const luil::ui_element_id& id)
        {
            if (element.id() == id)
                return &element;
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
            {
                if (luil::ui_element* const found { find_element(*child, id) }; found != nullptr)
                    return found;
            }
            return nullptr;
        }

        [[nodiscard]] const luil::ui_element* find_element(const luil::ui_element& element, const luil::ui_element_id& id)
        {
            if (element.id() == id)
                return &element;
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
            {
                if (const luil::ui_element* const found { find_element(*child, id) }; found != nullptr)
                    return found;
            }
            return nullptr;
        }

        // 표 본문의 키보드·보조 기술 우클릭 메뉴(Shift+F10·메뉴 키·ShowContextMenu)가 행과 자리를 고르는 데 드는 값이다.
        //  - 목록 창의 자리는 배치에서야 알므로 겉(table_menu_key_host)이 배치 뒤에 채운다. 행 메뉴 factory와 목록 자신의 우클릭이
        //    함께 읽는다. tree는 배치가 끝난 뒤 바뀌지 않으므로 읽는 쪽은 채워진 값만 본다.
        struct table_menu_key_source
        {
            std::shared_ptr<const std::vector<luil::virtual_list_item>> items {};
            // 커서 행 키다. 비면 키를 누를 때 맨 위에 온전히 보이는 행을 찾는다.
            std::u8string cursor {};
            float scroll { 0.0f };
            // 목록 창의 자리(물리 픽셀)와 배율이다. 배치 전에는 arranged가 거짓이다.
            luil::rect_f view {};
            float scale { 1.0f };
            bool arranged { false };
        };

        // 목록 창의 높이(논리 픽셀)다.
        [[nodiscard]] float table_viewport(const table_menu_key_source& source) noexcept
        {
            return source.view.height / (source.scale > 0.0f ? source.scale : 1.0f);
        }

        // 지금 흘림을 창이 갈 수 있는 끝 안으로 자른 값이다. driver는 행 수만큼의 높이로만 자르므로(scroll_table_to) 끝을 넘을 수 있다.
        [[nodiscard]] float table_top_offset(const table_menu_key_source& source) noexcept
        {
            const float limit { std::max(0.0f, static_cast<float>(source.items->size()) * row_height - table_viewport(source)) };
            return std::clamp(source.scroll, 0.0f, limit);
        }

        // 표 행 하나(index)의 메뉴다. 메뉴는 그 행 가운데에 선다.
        //  - 그 행이 목록 창 안에 온전히 없으면 보이게 흘릴 자리를 함께 싣는다. x·y는 흘린 뒤의 그 행 자리다.
        //  - 메뉴는 x·y가 아니라 그 행에 붙는다(on_row). 메뉴를 열며 그 행을 고르면 상세 카드가 바뀌어 표가 움직이기 때문이다.
        //  - 이 흘림은 연 frame의 목록 창 높이로 잰 것이다. 고른 뒤 창이 줄면 driver가 첫 배치에서 다시 잰다
        //    (`table_row_reveal_scroll`).
        [[nodiscard]] open_node_menu_intent table_row_menu(const table_menu_key_source& source, const std::size_t index)
        {
            const float scale { source.scale > 0.0f ? source.scale : 1.0f };
            const float viewport { table_viewport(source) };
            float top_offset { table_top_offset(source) };
            const float row_top { static_cast<float>(index) * row_height };
            std::optional<float> reveal {};
            if (row_top < top_offset || row_top + row_height > top_offset + viewport)
            {
                top_offset = row_top < top_offset ? row_top : std::max(0.0f, row_top + row_height - viewport);
                reveal = top_offset;
            }
            const std::u8string& key { (*source.items)[index].key };
            const std::optional<std::u8string> workspace { group_of_row_key(key) };
            return open_node_menu_intent {
                .key = workspace.has_value() ? *workspace : candidate_row_path(key)
                , .x = source.view.x + source.view.width / 2.0f
                , .y = source.view.y + (row_top - top_offset + row_height / 2.0f) * scale
                , .row = key
                , .table_scroll = reveal
                , .on_row = true
            };
        }

        // 키로 여는 표 행 메뉴다. 대상은 커서 행이고, 없으면(행이 아닌 곳을 골랐거나 찾기로 가려졌다) 맨 위에 온전히 보이는 행이다.
        //  - 어느 행인지는 키를 누를 때 찾는다 — frame마다 행 수만큼 훑지 않는다.
        [[nodiscard]] std::optional<open_node_menu_intent> table_key_menu(const table_menu_key_source& source)
        {
            if (source.arranged == false || source.items == nullptr || source.items->empty())
                return std::nullopt;
            const std::vector<luil::virtual_list_item>& items { *source.items };
            const std::size_t count { items.size() };
            std::size_t index { count };
            if (source.cursor.empty() == false)
            {
                const auto found { std::ranges::find_if(items, [&source](const luil::virtual_list_item& item) { return item.key == source.cursor; }) };
                if (found != items.end())
                    index = static_cast<std::size_t>(found - items.begin());
            }
            if (index >= count)
                index = std::min(count - 1, static_cast<std::size_t>(std::ceil(table_top_offset(source) / row_height - 0.01f)));
            return table_row_menu(source, index);
        }

        // 보조 기술이 그 행에 부른 메뉴(ShowContextMenu)다. 그 행의 메뉴를 그 행 위에 열고, 가려졌으면 흘려 들인다.
        //  - 행이 준 좌표(상자 가운데)는 믿지 않는다. 창 밖에 지어진 커서 행이면 창 밖이고, 지어지지 않은 행을 따로 지어
        //    물으면(access_item_probe) 배치 전의 (0,0)이다. (0,0)을 표지로 가르지 않고 늘 행과 흘림으로 자리를 낸다.
        [[nodiscard]] std::optional<open_node_menu_intent> table_item_menu(const table_menu_key_source& source, const std::u8string_view key)
        {
            if (source.arranged == false || source.items == nullptr)
                return std::nullopt;
            const std::vector<luil::virtual_list_item>& items { *source.items };
            const auto found { std::ranges::find_if(items, [key](const luil::virtual_list_item& item) { return item.key == key; }) };
            if (found == items.end())
                return std::nullopt;
            return table_row_menu(source, static_cast<std::size_t>(found - items.begin()));
        }

        // 표 본문의 키보드 우클릭 메뉴가 읽는 목록 창 자리를 채우고, 목록 자신에도 같은 메뉴를 다는 겉이다.
        //  - luil은 Shift+F10·메뉴 키에 목록의 커서 행 메뉴를 부른다(문맥의 origin이 keyboard_context_menu). 행 메뉴 factory는
        //    그 길에서 luil이 고른 행 대신 table_key_menu를 쓴다 — luil은 커서가 없으면 첫 행을 고르고, 가려진 행이면 흘리지
        //    않고 목록 창 가운데를 준다(virtual_list_element.h keyboard_context_menu_target).
        //  - 목록 자신의 우클릭은 보조 기술의 ShowContextMenu가 목록 자리에 오는 길이다. 목록의 hit_test는 목록 자신을 답하지
        //    않으므로(virtual_list_element) 포인터 우클릭은 전처럼 행이 받고, 행 아래 빈 자리 우클릭은 아무 일도 없다.
        class table_menu_key_host final : public luil::ui_element
        {
        public:
            table_menu_key_host(std::unique_ptr<luil::ui_element> content, std::shared_ptr<table_menu_key_source> source)
                : ui_element({ kind_layout, u8"artifact-table-host" })
                , source_ { std::move(source) }
            {
                add_child(std::move(content));
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
                luil::ui_element& content { *children().front() };
                content.arrange(context.for_child(context.slot));
                luil::ui_element* const list { find_element(content, { luil::ui_element_kind::virtual_list, std::u8string { table_owner } }) };
                if (list == nullptr || source_->items == nullptr || source_->items->empty())
                    return;
                source_->view = list->bounds();
                source_->scale = context.scale > 0.0f ? context.scale : 1.0f;
                source_->arranged = true;
                list->set_action(luil::ui_trigger::right_click
                    , [source = std::shared_ptr<const table_menu_key_source> { source_ }](const luil::ui_action_context&) -> std::vector<luil::input_action>
                    {
                        std::optional<open_node_menu_intent> menu { table_key_menu(*source) };
                        if (menu.has_value() == false)
                            return {};
                        return { luil::make_app_action(std::move(*menu)) };
                    }
                );
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                draw_children(context, interaction);
            }

        private:
            std::shared_ptr<table_menu_key_source> source_ {};
        };

        // 묶음 행 하나의 값이다(build_artifact_table이 보이는 행에서 센다).
        struct group_cell
        {
            std::u8string workspace {};
            std::u8string name {};
            std::size_t count { 0 };
            std::uint64_t bytes { 0 };
            bool checkable { false };
            luil::check_state state { luil::check_state::unchecked };
        };

        [[nodiscard]] const optional_table_column* find_optional(const std::u8string_view key) noexcept
        {
            for (const optional_table_column& column : optional_columns())
            {
                if (column.key == key)
                    return &column;
            }
            return nullptr;
        }

        [[nodiscard]] saved_table_column& entry_of(std::vector<saved_table_column>& columns, const std::u8string_view key)
        {
            for (saved_table_column& column : columns)
            {
                if (column.key == key)
                    return column;
            }
            columns.push_back({ .key = std::u8string { key } });
            return columns.back();
        }

        // 보이는 선택 열의 키다(표 순서).
        [[nodiscard]] std::vector<std::u8string_view> visible_optional(const std::vector<saved_table_column>& columns)
        {
            std::vector<std::u8string_view> keys {};
            for (const optional_table_column& column : optional_columns())
            {
                if (table_column_hidden(columns, column.key) == false)
                    keys.push_back(column.key);
            }
            return keys;
        }

        [[nodiscard]] float name_width_floor(const app_state& state) noexcept
        {
            if (state.settings.candidate_tree == false)
                return minimum_name_width;
            return minimum_name_width + luil::list_expander_width + static_cast<float>(state.candidate_depth) * luil::list_indent_step;
        }

        [[nodiscard]] std::vector<luil::table_column> make_columns(const app_state& state, const float width)
        {
            const std::vector<saved_table_column>& saved { state.settings.table_columns };
            const std::vector<std::u8string_view> shown { visible_optional(saved) };
            float fixed { check_column_width + scrollbar_reserve };
            for (const std::u8string_view key : shown)
                fixed += table_column_width(saved, key);
            // 열을 넓혀 패널보다 넓어지면 이름 열은 최소 폭에 서고 표가 가로로 흐른다(체크 열은 고정).
            const float name_width { std::max(name_width_floor(state), width - fixed) };
            // 정렬은 앱이 한다(`build_visible_items`). 표는 머리글의 방향 표시만 그린다.
            const auto sort_of = [&state](const std::u8string_view key)
            {
                if (state.settings.sort_column != key)
                    return luil::sort_direction::none;
                return state.settings.sort_descending ? luil::sort_direction::descending : luil::sort_direction::ascending;
            };
            std::vector<luil::table_column> columns {};
            columns.push_back({ .key = u8"check", .header = u8"", .width = check_column_width, .min_width = check_column_width, .resizable = false, .sortable = false });
            // 이름 칸은 앱이 짓고(name_cell) 가운데를 줄인다. 표가 그리는 글(cell_text)은 보조 기술의 칸 이름이다.
            columns.push_back({ .key = u8"name", .header = tr(u8"table.name"), .width = name_width, .min_width = name_width_floor(state), .elide = luil::text_elide::middle, .sort = sort_of(u8"name"), .resizable = shown.empty() == false });
            for (std::size_t index = 0; index < shown.size(); ++index)
            {
                const optional_table_column& spec { *find_optional(shown[index]) };
                luil::table_column column {};
                column.key = std::u8string { spec.key };
                column.header = std::u8string { spec.header };
                column.width = table_column_width(saved, spec.key);
                column.min_width = spec.min_width;
                column.align = spec.key == u8"size" ? luil::column_align::end : luil::column_align::start;
                column.sort = sort_of(spec.key);
                // 마지막 열의 오른쪽 경계는 주고받을 이웃이 없다.
                column.resizable = index + 1 < shown.size();
                columns.push_back(std::move(column));
            }
            return columns;
        }

        // 이름 칸이다. 이름(경로)은 가운데를 줄이고, 뒤에 붙는 꼬리(산출물 조건 이름·보호 이유)는 보조 글자색으로 그린다.
        //  - 경로는 앞(어느 폴더 아래)과 끝(무슨 폴더)이 다 중요해 가운데를 줄인다(design.md 표).
        //  - 둘 다 넘치면 꼬리는 name_tail_share까지만 갖고 끝을 줄인다.
        //  - 툴팁은 줄이지 않은 이름이다(시안 MainV2·WorkspacesV2의 이름 칸, 꼬리는 넣지 않는다). 누름을 넘기는 툴팁이라 칸은
        //    hit가 되지 않는다 — 누르기·두 번 누르기·우클릭이 행에 닿고 hover 바탕도 행에 선다. 툴팁만 달면 luil이 칸을 hit로
        //    삼아(ui_element::interactive) 행 누름을 가로챈다.
        class name_cell final : public luil::ui_element
        {
        public:
            name_cell(luil::ui_element_id id, std::u8string name, std::u8string tail, const bool protected_row)
                : ui_element(std::move(id))
                , name_ { std::move(name) }
                , tail_ { std::move(tail) }
                , protected_ { protected_row }
            {
                set_tooltip(name_);
                set_tooltip_passthrough(true);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot&) const override
            {
                const luil::rect_f box { bounds() };
                const float padding { luil::table_cell_padding * context.scale };
                const float width { std::max(0.0f, box.width - padding * 2.0f) };
                const luil::text_font font { .size = 12.0f };
                const SkFont measure { luil::make_text_font(context, font) };
                const std::u8string tail { tail_.empty() ? std::u8string {} : std::u8string { name_tail_separator } + tail_ };
                const float name_full { luil::measure_text(name_, measure) };
                const float tail_full { tail.empty() ? 0.0f : luil::measure_text(tail, measure) };
                float name_width { name_full };
                if (name_full + tail_full > width)
                    name_width = std::min(name_full, width - std::min(tail_full, width * name_tail_share));
                name_width = std::max(0.0f, name_width);
                const luil::ui_color name_color { protected_ ? context.palette.secondary_foreground : context.palette.primary_foreground };
                luil::draw_text_block(context, name_, { box.x + padding, box.y, name_width, box.height }, { .font = font, .elide = luil::text_elide::middle }, luil::solid_paint(name_color));
                if (tail.empty() || width - name_width <= 0.0f)
                    return;
                luil::draw_text_block(context, tail, { box.x + padding + name_width, box.y, width - name_width, box.height }, { .font = font, .elide = luil::text_elide::end }
                    , luil::solid_paint(context.palette.secondary_foreground)
                );
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::static_text, .name = tail_.empty() ? name_ : name_ + std::u8string { name_tail_separator } + tail_ };
            }

        private:
            std::u8string name_ {};
            std::u8string tail_ {};
            bool protected_ { false };
        };

        // 칸을 짓는 동안 키로 행을 찾는다. 색인이 그 rows의 것이면 색인으로, 아니면(시험의 손수 지은 상태) 선형으로 찾는다.
        struct row_lookup
        {
            std::shared_ptr<const std::vector<artifact_row>> rows {};
            std::shared_ptr<const artifact_row_index> index {};

            [[nodiscard]] const artifact_row* find(const std::u8string_view key) const
            {
                if (rows == nullptr)
                    return nullptr;
                if (index != nullptr && index->rows == rows)
                    return index->find(key);
                return find_row(*rows, key);
            }
        };

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_check_mark(const artifact_row& row, const bool checked)
        {
            if (row.checkable == false)
            {
                auto lock {
                    std::make_unique<glyph_mark>(u8"artifact-lock:" + row.key, luil::codicons::icon_lock, 13.0f
                        , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
                        , row.needs_rescan ? tr(u8"table.rescan") : tr(u8"table.protected")
                    )
                };
                // 자물쇠의 툴팁은 누름을 넘긴다. 아니면 자물쇠 자리의 누르기·두 번 누르기·우클릭이 보호 행에 닿지 않는다(이름 칸과 같은 까닭).
                lock->set_tooltip_passthrough(true);
                return lock;
            }
            luil::check_config config {};
            config.owner = u8"artifact-check:" + row.key;
            config.checked = checked;
            config.tooltip = row.label;
            if (row.manual_only && !checked)
                config.tooltip += u8"\n" + tr(u8"detail.manual_only");
            config.toggle = luil::make_message_action(toggle_check_intent { row.key });
            auto check { std::make_unique<luil::check_element>(std::move(config)) };
            // 이름은 "<상대 경로> 체크"다(design.md 보조 기술 이름). 툴팁(행 이름)이 이름이 되면 체크 상자가 행과 같은 이름으로 읽힌다.
            check->set_access_name(tr(u8"table.check", { { u8"name", row.key } }));
            // 눌러도 초점은 표 본문에 남긴다 — 체크가 초점을 가져가면 그 뒤의 ↓가 표의 것이 아니다.
            check->set_tab_stop(false);
            check->set_pointer_focus_target({ luil::ui_element_kind::virtual_list, std::u8string { table_owner } });
            return check;
        }

        // [표식 3 | 여백 | 체크]다. 표식은 고른 행에만 칠하고, 안 고른 행도 자리는 비워 체크가 흔들리지 않는다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_check_cell(const artifact_row& row, const bool checked, const bool selected)
        {
            auto cell { make_row(u8"artifact-check-cell:" + row.key, 0.0f) };
            cell->set_hit_opaque(false);
            if (selected)
            {
                luil::panel_config mark {};
                mark.background = [](const luil::ui_color_palette& palette) { return palette.accent; };
                cell->add(std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"artifact-selected-mark" }, std::move(mark))
                    , { .length = selection_mark_width, .cross_length = row_height }
                );
            }
            else
            {
                cell->add_gap(selection_mark_width);
            }
            cell->add_gap(check_mark_gap);
            // 체크는 행 높이를 꽉 받아야 상자가 행 가운데에 선다.
            cell->add(make_check_mark(row, checked), { .weight = 1.0f, .cross_length = row_height });
            return cell;
        }
    }

    namespace {
        // 묶음 행의 칸이다. 체크 칸은 세 상태 체크 상자(그 작업 영역의 보이는 후보), 이름 칸은 이름 굵게 + "N개", 크기 칸은 후보 합계다.
        [[nodiscard]] std::unique_ptr<luil::ui_element> make_group_cell(const group_cell& group, const std::u8string& key, const luil::table_column& column, const bool selected)
        {
            const std::u8string id { column.key + u8":" + key };
            if (column.key == u8"check")
            {
                auto cell { make_row(u8"artifact-check-cell:" + key, 0.0f) };
                cell->set_hit_opaque(false);
                if (selected)
                {
                    luil::panel_config mark {};
                    mark.background = [](const luil::ui_color_palette& palette) { return palette.accent; };
                    cell->add(std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"artifact-selected-mark" }, std::move(mark))
                        , { .length = selection_mark_width, .cross_length = row_height }
                    );
                }
                else
                {
                    cell->add_gap(selection_mark_width);
                }
                cell->add_gap(check_mark_gap);
                if (group.checkable && group.workspace.empty() == false)
                {
                    // 세 상태 체크 상자다. 누르면 apply_group_check를 거친다(의심 행은 새로 체크하지 않는다).
                    luil::check_config config {};
                    config.owner = u8"artifact-group-check:" + group.workspace;
                    config.checked = group.state == luil::check_state::checked;
                    config.mixed = group.state == luil::check_state::mixed;
                    config.tooltip = group.state == luil::check_state::checked
                        ? tr(u8"table.clear_group", { { u8"name", group.name } })
                        : tr(u8"table.select_group", { { u8"name", group.name } })
                    ;
                    config.toggle = luil::make_message_action(group_check_intent { group.workspace });
                    auto check { std::make_unique<luil::check_element>(std::move(config)) };
                    check->set_access_name(tr(u8"table.group_all", { { u8"name", group.name } }));
                    check->set_tab_stop(false);
                    check->set_pointer_focus_target({ luil::ui_element_kind::virtual_list, std::u8string { table_owner } });
                    cell->add(std::move(check), { .weight = 1.0f, .cross_length = row_height });
                }
                return cell;
            }
            if (column.key == u8"name")
            {
                // luil 표는 앱 칸을 칸 왼쪽 + 들여쓰기·삼각형 자리에 두고 칸 안쪽 여백은 주지 않는다(삼각형만 여백 뒤에 선다).
                // 글이 삼각형에 겹치지 않게 같은 여백을 앞에 둔다(table_element.cpp의 part_kind::cell 배치).
                //  - luil 7695e7d에 지은 칸에도 여백을 주는 `table_config::inset_built_cells`(기본 거짓)가 생겼다. 앱은 아직 쓰지
                //    않는다 — 시안·결정이 먼저다.
                auto cell { make_row(u8"artifact-group-name:" + key, 6.0f, luil::edge_insets { .left = luil::table_cell_padding, .top = 0.0f, .right = 0.0f, .bottom = 0.0f }) };
                cell->set_hit_opaque(false);
                // 이름이 열보다 길면 가운데를 줄인다. 맞춤 라벨은 스스로 줄이지 않아 긴 작업 영역 이름이 크기 열 위로 넘쳐
                // 겹쳐 그려진다. 칸 폭은 열 폭에서 앞 여백·삼각형·개수 글을 뺀 어림이다(글꼴이 없어 재지 못함, 넉넉히 잡음).
                const std::u8string count_text { tr(u8"table.group_count", { { u8"count", format_count(group.count) } }) };
                const float room { column.width - luil::table_cell_padding * 2.0f - luil::list_expander_width - 6.0f - estimated_text_width(count_text) };
                std::u8string title { group.name };
                if (estimated_text_width(title) > room)
                {
                    std::size_t limit { title.size() };
                    while (limit > 3 && estimated_text_width(elide_middle(group.name, limit)) > room)
                        --limit;
                    title = elide_middle(group.name, limit);
                }
                auto title_label { make_label(u8"artifact-group-title:" + key, title, 12.0f, luil::label_color_role::primary, luil::font_weight::semibold) };
                // 툴팁은 줄이지 않은 이름이다(줄였으면 전체를 보인다). 두 라벨 모두 툴팁이 누름을 넘긴다 — make_label은 라벨마다 제 글을
                // 툴팁으로 달아, 그대로 두면 이름·개수 글이 hit가 되어(ui_element::interactive) 묶음 행의 고르기·두 번 누르기(확대)·
                // 우클릭을 가로챈다.
                title_label->set_tooltip(group.name);
                title_label->set_tooltip_passthrough(true);
                cell->add_fit(std::move(title_label));
                auto count_label { make_label(u8"artifact-group-count:" + key, count_text, 11.0f, luil::label_color_role::dim) };
                count_label->set_tooltip_passthrough(true);
                cell->add_fit(std::move(count_label));
                cell->add_flexible_gap();
                return cell;
            }
            if (column.key == u8"size")
            {
                return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, group.checkable ? format_bytes(group.bytes) : std::u8string { u8"—" }, 12.0f, luil::text_align::end
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.primary_foreground; }
                );
            }
            return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, std::u8string {}, 12.0f, luil::text_align::start
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            );
        }
    }

    std::span<const optional_table_column> optional_table_columns() noexcept
    {
        return optional_columns();
    }

    float table_column_width(const std::vector<saved_table_column>& columns, const std::u8string_view key)
    {
        const optional_table_column* const spec { find_optional(key) };
        if (spec == nullptr)
            return 0.0f;
        for (const saved_table_column& column : columns)
        {
            if (column.key == key && column.width > 0.0f)
                return std::clamp(column.width, spec->min_width, maximum_column_width);
        }
        return spec->width;
    }

    bool table_column_hidden(const std::vector<saved_table_column>& columns, const std::u8string_view key)
    {
        return std::ranges::any_of(columns, [key](const saved_table_column& column) { return column.key == key && column.hidden; });
    }

    void resize_table_column(std::vector<saved_table_column>& columns, const std::u8string_view key, const float delta)
    {
        const std::vector<std::u8string_view> shown { visible_optional(columns) };
        if (shown.empty() || delta == 0.0f)
            return;
        if (key == u8"name")
        {
            // 이름 열은 나머지 폭이다. 이름이 넓어진 만큼 오른쪽 첫 열이 좁아지고, 좁아지면 그 열이 넓어진다.
            const optional_table_column& next { *find_optional(shown.front()) };
            const float next_width { table_column_width(columns, next.key) };
            // 이름을 좁히면(음수) 오른쪽 첫 열이 넓어진다. 위 한계가 없으면 그 열이 끝없이 넓어진다.
            const float applied { std::clamp(delta, std::min(0.0f, next_width - maximum_column_width), std::max(0.0f, next_width - next.min_width)) };
            entry_of(columns, next.key).width = next_width - applied;
            return;
        }
        const auto found { std::ranges::find(shown, key) };
        if (found == shown.end() || std::next(found) == shown.end())
            return;
        const optional_table_column& own { *find_optional(*found) };
        const optional_table_column& next { *find_optional(*std::next(found)) };
        const float own_width { table_column_width(columns, own.key) };
        const float next_width { table_column_width(columns, next.key) };
        float applied { delta };
        // 한쪽이 넓어진 만큼 이웃이 좁아진다. 넓어지는 쪽은 위 한계(maximum_column_width), 좁아지는 쪽은 최소 폭에서 멈춘다.
        if (applied > 0.0f)
            applied = std::max(0.0f, std::min({ applied, next_width - next.min_width, maximum_column_width - own_width }));
        else
            applied = std::min(0.0f, std::max({ applied, own.min_width - own_width, next_width - maximum_column_width }));
        if (applied == 0.0f)
            return;
        entry_of(columns, own.key).width = own_width + applied;
        entry_of(columns, next.key).width = next_width - applied;
    }

    void toggle_table_column(std::vector<saved_table_column>& columns, const std::u8string_view key)
    {
        if (find_optional(key) == nullptr)
            return;
        saved_table_column& entry { entry_of(columns, key) };
        entry.hidden = entry.hidden == false;
    }

    float artifact_table_minimum_height(const app_state& state, const float width)
    {
        // 가로 막대의 높이는 luil 표의 막대 판정(table_element.cpp의 horizontal_full)과 같은 값이다. 열 폭의 합이 패널 폭에서
        // 세로 막대 자리를 뺀 폭을 넘으면 선다 — 앱의 열은 그 자리(scrollbar_reserve)를 비워 두므로 table_scroll_limit와 같은 판정이다.
        const float horizontal_bar { table_scroll_limit(state, width) > 0.0f ? luil::scroll_area_bar_width : 0.0f };
        return luil::table_header_height + row_height * static_cast<float>(minimum_visible_rows) + horizontal_bar;
    }

    float table_scroll_limit(const app_state& state, const float width)
    {
        // 이름 열이 최소 폭에 섰을 때의 내용 폭이 패널을 넘는 몫이다(make_columns와 같은 셈).
        float content { check_column_width + scrollbar_reserve + name_width_floor(state) };
        for (const std::u8string_view key : visible_optional(state.settings.table_columns))
            content += table_column_width(state.settings.table_columns, key);
        return std::max(0.0f, content - width);
    }

    void reset_table_column_widths(std::vector<saved_table_column>& columns)
    {
        for (saved_table_column& column : columns)
            column.width = 0.0f;
        // 폭도 숨김도 없는 항목은 남길 까닭이 없다.
        std::erase_if(columns, [](const saved_table_column& column) { return column.hidden == false; });
    }

    std::unique_ptr<luil::ui_element> build_artifact_empty(const app_state& state)
    {
        const bool filtering { state.search.text.empty() == false || state.highlight != 0 || current_workspace(state).empty() == false };
        auto column { make_column(u8"artifact-empty", 4.0f, luil::edge_insets::symmetric(16.0f, 14.0f)) };
        column->add_flexible_gap();

        auto glyph_row { make_row(u8"artifact-empty-glyph-row", 0.0f) };
        glyph_row->add_flexible_gap();
        glyph_row->add(std::make_unique<glyph_mark>(u8"artifact-empty-glyph", filtering ? luil::codicons::icon_search_stop : luil::codicons::icon_pass, 20.0f
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            ), 20.0f
        );
        glyph_row->add_flexible_gap();
        column->add(std::move(glyph_row), 22.0f);

        luil::label_config head {};
        head.text = filtering ? tr(u8"table.no_match") : tr(u8"table.empty");
        head.font_size = 12.0f;
        head.weight = luil::font_weight::semibold;
        head.color = luil::label_color_role::primary;
        head.align = luil::text_align::center;
        auto title { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"artifact-empty-title" }, std::move(head)) };
        title->set_hit_opaque(false);
        column->add(std::move(title), empty_title_height);

        std::u8string text {};
        if (filtering == false && state.active_cleanup)
            text = is_browser_cache(state.active_cleanup->kind) ? tr(u8"cleanup_location.no_cache") : tr(u8"cleanup_location.no_temp");
        else if (filtering == false)
            text = tr(u8"table.empty_hint");
        else if (state.search.text.empty())
            text = tr(u8"table.no_category");
        else
            text = tr(u8"table.no_search", { { u8"query", state.search.text } });
        luil::label_config body {};
        body.text = text;
        body.font_size = 11.0f;
        body.color = luil::label_color_role::dim;
        body.align = luil::text_align::center;
        body.wrap = true;
        body.max_lines = 2;
        auto body_label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"artifact-empty-text" }, std::move(body)) };
        body_label->set_tooltip(std::move(text));
        body_label->set_hit_opaque(false);
        column->add(std::move(body_label), empty_body_height);

        auto action_row { make_row(u8"artifact-empty-action-row", 0.0f) };
        action_row->add_flexible_gap();
        if (filtering)
        {
            auto link { make_text_button(u8"artifact-empty-clear", tr(u8"table.reset_filters"), luil::text_button_visual::link, 0, luil::make_message_action(clear_filters_intent {})) };
            link->set_cursor(luil::ui_cursor::hand);
            link->set_tooltip(tr(u8"table.clear_filters"));
            action_row->add_fit(std::move(link));
        }
        else
        {
            // 새 조건은 규칙·예외 관리의 "조건 추가"와 같은 기본값이다(처음부터 체크).
            user_artifact_rule rule {};
            rule.default_checked = true;
            auto add { make_text_button(u8"artifact-empty-add", tr(u8"table.add_rule"), luil::text_button_visual::normal, luil::codicons::icon_add
                    , luil::make_message_action(open_rules_with_draft_intent { .rule = std::move(rule) })
                )
            };
            add->set_tooltip(tr(u8"table.add_hint"));
            action_row->add_fit(std::move(add));
        }
        action_row->add_flexible_gap();
        column->add_gap(4.0f);
        column->add(std::move(action_row), empty_action_height);
        column->add_flexible_gap();
        return column;
    }

    std::u8string artifact_count_text(const app_state& state)
    {
        const std::u8string total { format_count(state.totals.candidate_count) };
        const bool filtering { state.search.text.empty() == false || state.highlight != 0 || current_workspace(state).empty() == false };
        if (filtering == false || state.rows == nullptr || state.row_items == nullptr)
            return total;
        // 보이는 후보 수는 row_items를 지을 때 센 값이다(refresh_visible_rows). frame마다 세지 않는다.
        return format_count(state.visible_candidates) + u8" / " + total;
    }

    std::unique_ptr<luil::ui_element> build_artifact_head(const app_state& state, const float panel_width)
    {
        const bool ready { state.stage == app_stage::main && state.rows != nullptr };
        auto row { make_row(u8"artifact-head", 6.0f, luil::edge_insets::symmetric(14.0f, 0.0f)) };
        // 사이드바·확대로 작업 영역 하나를 보고 있으면 제목 뒤에 그 이름 칩이 선다. 줄은 좌우 여백·배지·단추 셋·사이 간격이 늘
        // 차지하고, 남는 폭을 제목·칩·찾기 칸이 나눈다. 앞 판 luil 글자 단추는 스스로 줄이지 않았으므로 칩 이름을 남는 폭에
        // 맞춰 앱이 가운데를 줄인다(luil 7695e7d에 `text_button_config::elide`가 생겼다. 앱은 아직 쓰지 않는다 — 시안·결정이
        // 먼저다). 그래도 모자라면(최소 패널 폭) 제목을 내린다 — 칩과 배지가 무엇을 보는지 말한다.
        const workspace_summary* const current { ready ? find_workspace(state, current_workspace(state)) : nullptr };
        std::size_t chip_limit { workspace_chip_limit };
        const float badge_width { std::max(head_badge_minimum_width, estimated_text_width(artifact_count_text(state)) + head_badge_padding) };
        const float search_room { panel_width - head_fixed_width - badge_width - head_title_width };
        bool show_title { ready == false || panel_width <= 0.0f || search_room >= minimum_chip_search_width };
        if (current != nullptr && panel_width > 0.0f)
        {
            // 배지 몫은 지금 글로 어림한다. 거르는 중의 "1,234 / 5,678"을 40으로 잡으면 칩이 그만큼 넓어 거르기·자물쇠 단추가
            // 최소 패널 폭에서 밖으로 밀린다.
            const float room_with_title { search_room - minimum_chip_search_width };
            const auto fit_chars = [&current](const float room) -> std::size_t
            {
                // 글자 폭은 어림이다(12px 글꼴: 라틴 7, 그 밖 12). 줄인 이름이 room 안에 드는 가장 긴 글자 수를 찾는다.
                for (std::size_t limit { workspace_chip_limit }; limit >= 3; --limit)
                {
                    if (estimated_text_width(elide_middle(current->name, limit) + u8" ×") + chip_padding <= room)
                        return limit;
                }
                return 0;
            };
            chip_limit = fit_chars(room_with_title);
            if (chip_limit == 0)
            {
                show_title = false;
                chip_limit = std::max<std::size_t>(fit_chars(room_with_title + head_title_width), 3);
            }
        }
        if (show_title)
            row->add_fit(make_label(u8"artifact-head-title", tr(u8"table.title"), 13.0f, luil::label_color_role::primary, luil::font_weight::semibold));
        // 개수 배지다. 검색·분류 강조로 거르는 중이면 "보이는 후보 / 전체 후보"다(design.md 표 머리 막대).
        auto count { make_neutral_badge(u8"artifact-head-count", ready ? artifact_count_text(state) : std::u8string { u8"—" }) };
        if (ready && workspace_groups_active(state) && state.overview != nullptr)
        {
            std::size_t places { 0 };
            for (const workspace_summary& summary : state.overview->workspaces)
            {
                if (summary.candidate_count > 0)
                    ++places;
            }
            count->set_tooltip(tr(u8"table.workspaces", { { u8"count", format_count(state.totals.candidate_count) }, { u8"places", format_count(places) } }));
        }
        else if (ready)
        {
            count->set_tooltip(tr(u8"table.total", { { u8"count", format_count(state.totals.candidate_count) }, { u8"size", format_bytes(state.totals.candidate_bytes) } }));
        }
        auto count_column { make_column(u8"artifact-head-count-column", 0.0f) };
        count_column->add_flexible_gap();
        count_column->add(std::move(count), pill_badge::height());
        count_column->add_flexible_gap();
        row->add_fit(std::move(count_column));
        // 사이드바에서 작업 영역 하나를 골랐으면 제목 뒤에 그 이름 칩을 둔다. 누르면 "전체"로 돌아간다.
        if (current != nullptr)
        {
            // 이름이 길면 가운데를 줄인다(위 chip_limit). 줄이지 않으면 긴 이름이 찾기 칸을 최소 폭에 묶은 뒤 거르기·자물쇠
            // 단추를 패널 밖으로 민다.
            auto chip { make_text_button(u8"artifact-head-workspace", elide_middle(current->name, chip_limit) + u8" ×", luil::text_button_visual::normal, 0
                , luil::make_message_action(select_workspace_intent {})
            )
            };
            // 줄인 이름의 전체는 툴팁이 말한다. 앞 판 luil 글자 단추는 접근 이름보다 적힌 글을 먼저 읽어 set_access_name으로 전체
            // 이름을 줄 수 없었다. luil 7695e7d는 set_access_name을 적힌 글보다 먼저 읽는다(dialog_elements.cpp
            // text_button_element::accessibility). 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다.
            chip->set_tooltip(current->name + tr(u8"table.clear_workspace"));
            auto chip_column { make_column(u8"artifact-head-workspace-column", 0.0f) };
            chip_column->add_flexible_gap();
            chip_column->add(std::move(chip), chip_height);
            chip_column->add_flexible_gap();
            row->add_fit(std::move(chip_column));
        }
        if (ready == false)
        {
            row->add_flexible_gap();
            return row;
        }
        // 찾기 칸이다. 이름·경로 부분 일치로 표의 행을 좁힌다(숨은 행의 체크는 그대로 남는다).
        luil::text_input_config search {};
        search.placeholder = tr(u8"table.search");
        search.leading_glyph = luil::codicons::icon_search;
        luil::text_input_view search_view { luil::make_text_input_view(state.search, state.search_composition, target_search) };
        // 지울 글이 있을 때만 지우기 단추를 세운다(시안 MainV2: 빈 칸에는 없다, 도움말 찾기 칸과 같다).
        if (search_view.displayed_text().empty() == false)
        {
            search.clear = luil::make_message_action(text_edit_intent { luil::text_edit_request { .target = target_search, .command = luil::text::text_edit_command::clear } });
            search.clear_tooltip = tr(u8"table.clear_search");
        }
        auto field { std::make_unique<luil::text_input_element>(luil::ui_element_id { kind_search_input, std::u8string { search_input_owner } }, std::move(search_view), std::move(search)) };
        field->set_access_name(tr(u8"table.find"));
        // 칩이 서면 찾기 칸은 조금 더 좁아질 수 있다(칩이 이름을 말하므로 자리를 나눠 준다).
        row->add(std::move(field), { .weight = 1.0f, .cross_length = search_field_height, .minimum = current != nullptr || search_room < minimum_search_width ? minimum_chip_search_width : minimum_search_width });

        const bool tree { state.settings.candidate_tree };
        auto view { std::make_unique<tool_button>(u8"artifact-tree", luil::codicons::icon_list_tree
            , tr(u8"table.tree"), tree ? tr(u8"table.list") : tr(u8"table.tree"), luil::make_message_action(run_command_intent { std::u8string { command_ids::candidate_tree } })
            , true, std::optional<bool> { tree }
        )
        };
        row->add(std::move(view), { .length = tool_button_size, .cross_length = tool_button_size });

        // 분류 거르기 단추다. 분류 강조로 거르는 중이면 채운 글리프를 accent로 그린다(design.md 표 머리 막대).
        const bool filtering { state.highlight != 0 };
        auto filter { std::make_unique<tool_button>(std::u8string { filter_button_owner }, filtering ? luil::codicons::icon_filter_filled : luil::codicons::icon_filter
            , tr(u8"table.filter"), filtering ? tr(u8"table.filtered") : tr(u8"table.filter"), luil::make_message_action(filter_menu_intent { state.filter_menu_open == false })
            , true, std::nullopt, filtering
        )
        };
        row->add(std::move(filter), { .length = tool_button_size, .cross_length = tool_button_size });
        // 보호 행 숨기기는 켜고 끄는 단추다(보기 ▸ 보호 행 숨기기 Ctrl+H와 같은 명령).
        const command_status hide { evaluate_command(state, command_ids::hide_protected) };
        auto lock { std::make_unique<tool_button>(std::u8string { hide_protected_button_owner }, luil::codicons::icon_lock
            , tr(u8"table.hide"), command_tooltip_text(state, command_ids::hide_protected), luil::make_message_action(run_command_intent { std::u8string { command_ids::hide_protected } })
            , hide.enabled, std::optional<bool> { hide.checked }
        )
        };
        row->add(std::move(lock), { .length = tool_button_size, .cross_length = tool_button_size });
        return row;
    }

    std::unique_ptr<luil::ui_element> build_artifact_table(const app_state& state, const float width)
    {
        // 보일 행이 없으면 빈 머리글 대신 왜 비었는지와 다음 할 일을 보인다(design.md 결과 없음, 시안 StatesV2).
        if (state.rows != nullptr && state.row_items != nullptr && state.row_items->empty())
            return build_artifact_empty(state);

        luil::table_config table {};
        table.owner = std::u8string { table_owner };
        table.columns = make_columns(state, width);
        table.sort_request = [](const std::u8string& column) { return luil::make_app_action(table_sort_intent { column }); };
        // 열 경계 끌기와 머리글 우클릭(열 보이기)이다. 끄는 동안 화면만 따라가고 끝날 때 저장한다.
        table.resize_column = [](const std::u8string& column, const float delta) { return luil::make_app_action(column_resize_intent { column, delta }); };
        table.resize_column_end = [](const std::u8string&) { return luil::make_app_action(column_resize_finished_intent {}); };
        table.column_menu = [](const std::u8string&, const luil::ui_action_context& context) { return luil::make_app_action(column_menu_intent { true, context.x, context.y }); };
        // 열을 넓혀 패널보다 넓어지면 가로로 흐른다. 체크 열(머리 체크 상자 자리)은 제자리에 선다.
        table.frozen_columns = 1;
        table.scroll_x = state.table_scroll_x;
        table.scroll_horizontal = [](const float delta) { return luil::make_app_action(table_scroll_x_intent { delta }); };
        table.scroll_horizontal_to = [](const float offset) { return luil::make_app_action(table_scroll_x_to_intent { offset }); };

        // 칸 짓기는 tree를 짓는 동안 여러 번 불린다. 모델은 공유 포인터로만 잡고 frame마다 복사하지 않는다.
        //  - 키 → 행은 색인(state.row_index)으로 찾는다. 행이 수만 개면 칸마다 선형으로 찾는 값이 frame을 멈춘다.
        const row_lookup lookup { state.rows, state.row_index };
        const std::shared_ptr<const std::vector<artifact_row>>& rows { state.rows };
        const std::shared_ptr<const std::set<std::u8string>> checked {
            state.checked_view != nullptr && state.checked_view->size() == state.checked.size()
                ? state.checked_view
                : std::make_shared<const std::set<std::u8string>>(state.checked)
        };
        // 크기 막대의 기준이다. driver가 보이는 행을 지을 때 센 값이고, 없으면(손수 세운 상태) 여기서 센다.
        std::uint64_t largest { state.largest_row_bytes };
        if (largest == 0 && rows != nullptr)
        {
            for (const artifact_row& row : *rows)
                largest = std::max(largest, row.bytes);
        }
        // 산출물 조건(US-*)으로 잡힌 행은 이름 뒤에 조건 이름을 붙인다("build\out — Ninja 출력"). 조건은 손으로 만든 몇 개다.
        const auto rule_names { std::make_shared<std::unordered_map<std::u8string, std::u8string>>() };
        for (const user_artifact_rule& rule : state.settings.user_rules.rules)
        {
            if (rule.name.empty() == false)
                (*rule_names)[rule.id] = rule.name;
        }

        // 폴더 열기의 "전체"는 작업 영역별 묶음 트리다(build_visible_items). 묶음 행은 이름 열에 삼각형을 두고 체크 열에 세 상태 체크 상자를 둔다.
        const bool grouped { workspace_groups_active(state) && current_workspace(state).empty() && state.overview != nullptr };
        const auto groups { std::make_shared<std::unordered_map<std::u8string, group_cell>>() };
        if (grouped && state.row_items != nullptr)
        {
            // 작업 영역 키 → 묶음 칸이다. 행마다 묶음 행 키 문자열을 새로 짓지 않고 작업 영역 키로 바로 찾는다.
            std::unordered_map<std::u8string_view, group_cell*> by_workspace {};
            for (const luil::virtual_list_item& item : *state.row_items)
            {
                const std::optional<std::u8string> workspace { group_of_row_key(item.key) };
                if (workspace.has_value())
                {
                    group_cell& cell { (*groups)[item.key] };
                    cell.workspace = *workspace;
                    cell.name = item.label;
                }
            }
            for (auto& [key, cell] : *groups)
                by_workspace.emplace(cell.workspace, &cell);
            // 묶음의 개수·합계·세 상태는 접혀 있어도 그 작업 영역의 보이는 행 전부다. 행을 한 번만 훑어 모든 묶음을 센다 —
            // 묶음마다 행 전체를 다시 훑으면(group_check_state) 묶음 수 × 행 수가 되어 hover 한 번에도 frame이 멈춘다.
            //  - 세 상태는 group_check_state와 같은 규칙이다(의심 행은 "모두"를 셀 때 뺀다).
            const std::u8string query { search_query(state) };
            std::unordered_map<const group_cell*, std::pair<bool, bool>> marks {};
            if (rows != nullptr)
            {
                for (const artifact_row& row : *rows)
                {
                    const auto found { by_workspace.find(row.workspace) };
                    if (found == by_workspace.end() || row_visible_in(state, row, {}, query) == false)
                        continue;
                    group_cell& cell { *found->second };
                    ++cell.count;
                    if (row.checkable == false)
                        continue;
                    cell.bytes += row.bytes;
                    cell.checkable = true;
                    const bool is_checked { checked->contains(row.key) };
                    auto& [any_checked, any_open] { marks[&cell] };
                    any_checked = any_checked || is_checked;
                    if (row.requires_individual_check() == false && is_checked == false)
                        any_open = true;
                }
            }
            for (auto& [key, cell] : *groups)
            {
                const auto found { marks.find(&cell) };
                if (found == marks.end() || found->second.first == false)
                    cell.state = luil::check_state::unchecked;
                else
                    cell.state = found->second.second ? luil::check_state::mixed : luil::check_state::checked;
            }
        }

        luil::virtual_list_config& body { table.rows };
        body.shared_items = state.row_items;
        body.row_height = row_height;
        // 여러 행 선택이다. 고른 키·커서는 앱 상태(table_selection)이고 누름·키는 luil selection_model 규칙으로 driver가 푼다.
        //  - 하나만 골랐으면 selected로도 싣는다(보조 기술의 단일 선택 읽기). 여럿이면 selection이 그 몫이다.
        body.multiple_selection = true;
        body.selection = state.table_selection.keys;
        if (state.table_selection.keys.size() == 1)
            body.selected = state.table_selection.keys.front();
        body.cursor = state.table_selection.cursor.empty() ? body.selected : state.table_selection.cursor;
        body.scroll_offset = state.table_scroll;
        body.pick = [](const std::u8string& key, const luil::ui_action_context& context)
        {
            return luil::make_app_action(table_pick_intent { key, context.control, context.shift });
        };
        body.select = [](const std::u8string& key) { return luil::make_app_action(table_pick_intent { key }); };
        body.move_with = [](const std::u8string& key, const luil::virtual_list_move_context& context)
        {
            return luil::make_app_action(table_move_intent { key, context.extend, context.keep_selection });
        };
        body.toggle_at_cursor = [](const std::u8string& key) { return luil::make_app_action(table_toggle_select_intent { key }); };
        body.select_all = [] { return luil::make_app_action(run_command_intent { std::u8string { command_ids::select_all }, true }); };
        // activate(Space·Enter)를 두지 않는다. 두면 표가 두 키를 삼켜 하나의 메시지로 만든다 — 명령 표의 Space(체크)와
        // Enter(확대)가 갈리지 않는다(luil virtual_list_config::activate).
        //  - luil 7695e7d에 두 키를 문맥의 origin으로 가르는 `virtual_list_config::activate_with`가 생겼다. 앱은 아직 쓰지 않는다 —
        //    시안·결정이 먼저다.
        body.double_click = [](const std::u8string& key) { return luil::make_app_action(table_double_click_intent { key }); };
        // 키보드 우클릭 메뉴가 읽는 값이다. 커서 행은 하나만 골랐으면 그 행이고, 고른 것이 없으면 키를 누를 때 첫 보이는 행을 찾는다.
        auto menu_key { std::make_shared<table_menu_key_source>() };
        menu_key->items = state.row_items;
        menu_key->cursor = state.table_selection.cursor;
        if (menu_key->cursor.empty() && state.table_selection.keys.size() == 1)
            menu_key->cursor = state.table_selection.keys.front();
        menu_key->scroll = state.table_scroll;
        body.context_menu = [menu_key](const std::u8string& key, const luil::ui_action_context& context)
        {
            // 키(Shift+F10·메뉴 키)로 열었으면 앱의 커서 행 규칙을 따른다(table_key_menu). 보조 기술은 그 행이되 자리는 행과 흘림으로
            // 낸다(table_item_menu). 포인터는 그 행 그 자리다.
            std::optional<open_node_menu_intent> menu {};
            if (context.origin == luil::action_origin::keyboard_context_menu)
                menu = table_key_menu(*menu_key);
            else if (context.origin == luil::action_origin::assistive_technology)
                menu = table_item_menu(*menu_key, key);
            if (menu.has_value())
                return luil::make_app_action(std::move(*menu));
            const std::optional<std::u8string> workspace { group_of_row_key(key) };
            return luil::make_app_action(open_node_menu_intent { workspace.has_value() ? *workspace : candidate_row_path(key), context.x, context.y, key });
        };
        const bool tree { state.settings.candidate_tree };
        if (grouped || tree)
        {
            table.tree_column = u8"name";
            body.set_expanded = [](const std::u8string& key, const bool expanded)
            {
                if (const auto workspace { group_of_row_key(key) }; workspace.has_value())
                    return luil::make_app_action(group_expand_intent { *workspace, expanded });
                return luil::make_app_action(folder_expand_intent { candidate_row_path(key), expanded });
            };
        }
        body.scroll = [](const float delta) { return luil::make_app_action(table_scroll_intent { delta }); };
        body.scroll_to = [](const float offset) { return luil::make_app_action(table_scroll_to_intent { offset }); };

        // 폴더 열기에서는 후보 행 이름을 그 작업 영역 루트 기준으로 보인다(묶음 안이든 작업 영역 하나를 골랐든). 어느 작업 영역인지는
        // 묶음 행·칩이 말한다.
        const bool relative_names { workspace_groups_active(state) };
        // 행 이름과 꼬리(보호 이유·조건 이름)를 가른다. 보호 행의 label은 "경로 — 규칙 이름"이다(build_artifact_rows).
        const auto name_parts = [relative_names, rule_names, tree](const artifact_row& row) -> std::pair<std::u8string, std::u8string>
        {
            const std::u8string& shown { relative_names && row.workspace.empty() == false ? row.workspace_label : row.label };
            std::u8string tail {};
            std::size_t cut { shown.size() };
            if (row.label.size() > row.key.size() + name_tail_separator.size() && row.label.starts_with(row.key))
            {
                const std::size_t extra { row.label.size() - row.key.size() };
                tail = row.label.substr(row.key.size() + name_tail_separator.size());
                cut = shown.size() >= extra ? shown.size() - extra : shown.size();
            }
            else if (const auto found { rule_names->find(row.rule_id) }; found != rule_names->end())
            {
                tail = found->second;
            }
            const std::size_t start { tree ? shown.rfind(u8'\\', cut) + 1 : 0 };
            return { shown.substr(start, cut - start), std::move(tail) };
        };
        table.cell_text = [lookup, name_parts](const luil::virtual_list_item& item, std::size_t, const luil::table_column& column) -> std::u8string
        {
            if (column.key != u8"name" && column.key != u8"rule")
                return {};
            const artifact_row* const row { lookup.find(item.key) };
            if (column.key == u8"rule")
                return row != nullptr ? row->rule_id : std::u8string {};
            if (row == nullptr)
                return item.label;
            auto [name, tail] { name_parts(*row) };
            return tail.empty() ? name : name + std::u8string { name_tail_separator } + tail;
        };
        table.build_cell = [lookup, checked, largest, groups, name_parts, tree](const luil::virtual_list_item& item, std::size_t, const luil::table_column& column, const bool selected) -> std::unique_ptr<luil::ui_element>
        {
            if (lookup.rows == nullptr)
                return nullptr;
            if (const auto found { groups->find(item.key) }; found != groups->end())
                return make_group_cell(found->second, item.key, column, selected);
            if (is_folder_row(item.key))
            {
                if (column.key != u8"name")
                    return nullptr;
                auto cell { make_row(u8"artifact-folder:" + item.key, 5.0f, luil::edge_insets { .left = luil::table_cell_padding }) };
                cell->set_hit_opaque(false);
                const char32_t icon { item.expansion == luil::list_expansion::expanded ? luil::codicons::icon_folder_opened : luil::codicons::icon_folder };
                cell->add(std::make_unique<glyph_mark>(u8"folder-icon:" + item.key, icon, 14.0f
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
                ), { .length = 15.0f });
                auto label { make_label(u8"folder-name:" + item.key, item.label, 12.0f, luil::label_color_role::primary, luil::font_weight::semibold) };
                label->set_tooltip(candidate_row_path(item.key));
                label->set_tooltip_passthrough(true);
                cell->add(std::move(label), { .weight = 1.0f });
                return cell;
            }
            const artifact_row* const row { lookup.find(item.key) };
            if (row == nullptr)
                return nullptr;
            const std::u8string id { column.key + u8":" + row->key };
            if (column.key == u8"check")
                return make_check_cell(*row, checked->contains(row->key), selected);
            if (column.key == u8"name")
            {
                auto [name, tail] { name_parts(*row) };
                auto cell { std::make_unique<name_cell>(luil::ui_element_id { kind_cell, id }, std::move(name), std::move(tail), row->checkable == false) };
                if (tree)
                    cell->set_tooltip(row->key);
                return cell;
            }
            if (column.key == u8"size")
            {
                const float fraction { largest > 0 ? static_cast<float>(static_cast<double>(row->bytes) / static_cast<double>(largest)) : 0.0f };
                return std::make_unique<size_cell>(luil::ui_element_id { kind_cell, id }, format_bytes(row->bytes), fraction, row->kind, row->checkable == false);
            }
            if (column.key == u8"grade")
            {
                const confidence grade { row->grade };
                return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, std::u8string { confidence_letter(grade) }, 12.0f, luil::text_align::start
                    , [grade](const luil::ui_color_palette& palette, const luil::color_theme theme) { return grade_color(grade, theme, palette); }
                );
            }
            if (column.key == u8"cost")
            {
                const regen_cost cost { row->cost };
                const bool dimmed { row->checkable == false };
                // 보호 행은 지울 일이 없어 비용을 말하지 않는다(시안).
                std::u8string text { dimmed ? std::u8string {} : std::u8string { regen_cost_label(cost) } };
                return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, std::move(text), 12.0f, luil::text_align::start
                    , [cost, dimmed](const luil::ui_color_palette& palette, luil::color_theme) { return dimmed ? palette.secondary_foreground : cost_color(cost, palette); }
                );
            }
            if (column.key == u8"rule")
            {
                // 툴팁을 달지 않는다(시안의 규칙 칸에 없다). 행을 고르면 상세 카드의 근거 상자가 규칙을 보인다.
                //  - 달게 되면 이름 칸처럼 누름을 넘기는 툴팁(`set_tooltip_passthrough`)이어야 한다. 그냥 달면 luil이 칸을 hit로
                //    삼아(ui_element::interactive) 조건·예외 행의 규칙 열에서 고르기·두 번 누르기·우클릭이 죽는다.
                return std::make_unique<colored_text>(luil::ui_element_id { kind_cell, id }, row->rule_id, 11.0f, luil::text_align::start
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
                );
            }
            return nullptr;
        };

        auto element { std::make_unique<luil::table_element>(std::move(table)) };
        // 머리글과 막대가 표의 이름을 물려받는다.
        element->set_access_name(tr(u8"table.title"));
        auto layer { std::make_unique<luil::layer_element>(luil::ui_element_id { kind_layout, u8"artifact-table-layer" }) };
        layer->add(std::move(element));
        // 체크 열 머리글 자리에 세 상태 체크 상자를 겹친다. 보이는 후보 가운데 체크할 수 있는 행이 기준이다(의심 행은 새로 체크하지 않는다).
        //  - 체크 열은 폭 고정·맨 앞 고정이라 이 자리는 가로로 흘러도 그대로다.
        if (state.visible_candidates > 0)
        {
            const luil::check_state head { state.table_check };
            luil::check_config config {};
            config.owner = std::u8string { header_check_owner };
            config.checked = head == luil::check_state::checked;
            config.mixed = head == luil::check_state::mixed;
            config.tooltip = head == luil::check_state::checked
                ? std::u8string { tr(u8"table.clear") }
                : std::u8string { tr(u8"table.select") }
            ;
            // 접은 묶음의 행도 이 상자가 다룬다(묶음 머리가 그 합계와 세 상태를 보인다). 보이지 않는 행이 함께 바뀐다는 것을 미리 말한다.
            if (tree && state.collapsed_folders.empty() == false)
                config.tooltip += tr(u8"table.collapsed_folders");
            else if (grouped && state.collapsed_groups.empty() == false)
                config.tooltip += tr(u8"table.collapsed");
            config.toggle = luil::make_message_action(table_header_check_intent {});
            auto check { std::make_unique<luil::check_element>(std::move(config)) };
            check->set_tab_stop(false);
            check->set_pointer_focus_target({ luil::ui_element_kind::virtual_list, std::u8string { table_owner } });
            check->set_access_name(tr(u8"table.select_all"));
            layer->add(std::move(check), {
                .horizontal = luil::layout_alignment::start
                , .vertical = luil::layout_alignment::start
                , .width = check_column_width - selection_mark_width - check_mark_gap
                , .height = luil::check_row_height
                , .margin = { .left = selection_mark_width + check_mark_gap, .top = (luil::table_header_height - luil::check_row_height) / 2.0f }
            }
            );
        }
        return std::make_unique<table_menu_key_host>(std::move(layer), std::move(menu_key));
    }

    std::optional<float> table_row_reveal_scroll(const app_state& state, const luil::ui_element& body, const float scale, const std::u8string_view row)
    {
        if (state.row_items == nullptr || row.empty())
            return std::nullopt;
        const luil::ui_element* const list { find_element(body, { luil::ui_element_kind::virtual_list, std::u8string { table_owner } }) };
        if (list == nullptr)
            return std::nullopt;
        const std::vector<luil::virtual_list_item>& items { *state.row_items };
        const auto found { std::ranges::find_if(items, [row](const luil::virtual_list_item& item) { return item.key == row; }) };
        const float viewport { list->bounds().height / (scale > 0.0f ? scale : 1.0f) };
        if (found == items.end() || viewport <= 0.0f)
            return std::nullopt;
        // 표가 실제로 선 흘림이다. driver는 행 수만큼의 높이로만 자르므로 창이 갈 수 있는 끝을 넘을 수 있다(table_top_offset과 같다).
        const float limit { std::max(0.0f, static_cast<float>(items.size()) * row_height - viewport) };
        const float top { std::clamp(state.table_scroll, 0.0f, limit) };
        const float begin { static_cast<float>(found - items.begin()) * row_height };
        const float next { luil::virtual_list_reveal_offset(begin, row_height, top, viewport, luil::virtual_list_reveal::nearest) };
        if (std::abs(next - top) < 0.5f)
            return std::nullopt;
        return next;
    }

    std::optional<luil::ui_popup> build_filter_menu(const app_state& state, const luil::ui_tree& tree, const float scale)
    {
        if (state.filter_menu_open == false || state.stage != app_stage::main || state.rows == nullptr)
            return std::nullopt;
        const luil::ui_element* const button { tree.find(luil::ui_element_id { kind_button, std::u8string { filter_button_owner } }) };
        if (button == nullptr)
            return std::nullopt;
        luil::menu_config menu {};
        menu.owner = u8"artifact-filter-menu";
        menu.items = filter_menu_items(state);
        menu.select = [](const std::u8string& selected) { return luil::make_app_action(run_command_intent { selected }); };
        menu.after_select = luil::make_message_action(filter_menu_intent { false });

        luil::menu_popup_config popup {};
        popup.id = u8"artifact-filter-menu";
        popup.scale = scale;
        // 단추가 패널 오른쪽 끝에 서므로 메뉴의 오른쪽을 단추 오른쪽에 맞춰 창 안쪽으로 연다.
        //  - 왼쪽에 맞추면 메뉴가 창 밖으로 걸친다. 자리는 메뉴 폭을 잰 뒤 luil이 창 client 안에서 정한다.
        const luil::rect_f client { tree.root() != nullptr ? tree.root()->bounds() : luil::rect_f {} };
        popup.below = luil::field_popup_anchor { .field = button->bounds(), .limit = client, .alignment = luil::field_popup_alignment::end };
        popup.dismiss = [](luil::popup_dismiss_reason) { return luil::make_app_action(filter_menu_intent { false }); };
        return luil::make_menu_popup(std::move(menu), std::move(popup));
    }

    std::optional<luil::ui_popup> build_column_menu(const app_state& state, const float scale)
    {
        if (state.column_menu.has_value() == false || state.stage != app_stage::main || state.rows == nullptr)
            return std::nullopt;
        const std::vector<saved_table_column>& saved { state.settings.table_columns };
        luil::menu_config menu {};
        menu.owner = u8"artifact-column-menu";
        for (const optional_table_column& column : optional_columns())
        {
            luil::menu_item_config item {};
            item.key = std::u8string { column.key };
            item.label = std::u8string { column.header };
            item.kind = luil::menu_item_kind::check;
            item.checked = table_column_hidden(saved, column.key) == false;
            menu.items.push_back(std::move(item));
        }
        luil::menu_item_config reset {};
        reset.key = u8"reset-widths";
        reset.label = tr(u8"table.reset_width");
        reset.separator_above = true;
        reset.enabled = std::ranges::any_of(saved, [](const saved_table_column& column) { return column.width > 0.0f; });
        menu.items.push_back(std::move(reset));
        menu.select = [](const std::u8string& key)
        {
            if (key == u8"reset-widths")
                return luil::make_app_action(reset_column_widths_intent {});
            return luil::make_app_action(toggle_column_intent { key });
        };
        menu.after_select = luil::make_message_action(column_menu_intent { false });

        luil::menu_popup_config popup {};
        popup.id = u8"artifact-column-menu";
        popup.x = state.column_menu->x / scale;
        popup.y = state.column_menu->y / scale;
        popup.scale = scale;
        popup.dismiss = [](luil::popup_dismiss_reason) { return luil::make_app_action(column_menu_intent { false }); };
        return luil::make_menu_popup(std::move(menu), std::move(popup));
    }
}
