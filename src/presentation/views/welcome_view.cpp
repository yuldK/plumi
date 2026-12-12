#include "presentation/views/welcome_view.h"

#include "presentation/intents.h"
#include "presentation/views/main_view.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/panel_element.h"

#include <utility>

namespace wsc {
    namespace {
        // 카드의 치수다(논리 픽셀, Welcome 시안).
        constexpr float card_width { 480.0f };
        constexpr float card_padding { 28.0f };
        constexpr float icon_tile_size { 40.0f };
        constexpr float open_button_height { 36.0f };
        constexpr float note_row_height { 18.0f };
        constexpr float notes_gap { 14.0f };

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_icon_tile()
        {
            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return luil::with_alpha(palette.accent, 0.22f); };
            config.corner_radius = 6.0f;
            auto tile { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"welcome-icon" }, std::move(config)) };
            tile->set_content(std::make_unique<glyph_mark>(u8"welcome-icon-glyph", luil::codicons::icon_root_folder, 20.0f
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.accent; }
            ));
            return tile;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_card()
        {
            auto column { make_column(u8"welcome-card-column", 0.0f, luil::edge_insets::all(card_padding)) };

            auto icon_row { make_row(u8"welcome-icon-row", 0.0f) };
            icon_row->add(make_icon_tile(), { .length = icon_tile_size, .cross_length = icon_tile_size });
            icon_row->add_flexible_gap();
            column->add(std::move(icon_row), icon_tile_size);
            column->add_gap(14.0f);
            column->add(make_label(u8"welcome-title", u8"Workspace Cleaner", 15.0f, luil::label_color_role::primary, luil::font_weight::semibold), 22.0f);
            column->add_gap(2.0f);
            column->add(make_label(u8"welcome-description", u8"C++ 빌드 산출물을 찾아 정리합니다", 12.0f, luil::label_color_role::dim), 18.0f);
            column->add_gap(16.0f);
            column->add(make_text_button(u8"welcome-open", u8"작업 영역 열기…", luil::text_button_visual::accent, luil::codicons::icon_folder_opened
                    , luil::make_message_action(open_dialog_intent {}), true, true
                ), open_button_height
            );
            column->add_gap(10.0f);
            luil::label_config hint {};
            hint.text = u8"폴더를 창에 끌어 놓아도 됩니다";
            hint.font_size = 11.0f;
            hint.align = luil::text_align::center;
            auto hint_label { std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, u8"welcome-drop-hint" }, std::move(hint)) };
            hint_label->set_hit_opaque(false);
            column->add(std::move(hint_label), 18.0f);

            luil::panel_config config {};
            config.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
            config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
            config.corner_radius = 6.0f;
            auto card { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"welcome-card" }, std::move(config)) };
            card->set_content(std::move(column));
            return card;
        }

        [[nodiscard]] float card_height() noexcept
        {
            return card_padding * 2.0f + icon_tile_size + 14.0f + 22.0f + 2.0f + 18.0f + 16.0f + open_button_height + 10.0f + 18.0f;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_note(std::u8string owner, const char32_t glyph, std::u8string text)
        {
            auto row { make_row(owner + u8"-row", 8.0f) };
            row->add(std::make_unique<glyph_mark>(owner + u8"-glyph", glyph, 13.0f, theme_color {}), { .length = 14.0f, .cross_length = 14.0f });
            row->add_flexible(make_label(owner, std::move(text), 11.5f, luil::label_color_role::dim));
            return row;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_notes()
        {
            auto column { make_column(u8"welcome-notes", 0.0f) };
            column->add(make_note(u8"welcome-note-support", luil::codicons::icon_info, u8"지원: CMake 프로젝트 · Visual Studio 프로젝트는 다음 판에서 지원합니다"), note_row_height);
            column->add_gap(8.0f);
            column->add(make_note(u8"welcome-note-certain", luil::codicons::icon_pass, u8"마커로 확실한 빌드 트리만 기본으로 고릅니다"), note_row_height);
            column->add(make_note(u8"welcome-note-recycle", luil::codicons::icon_trash, u8"고른 항목은 지우지 않고 휴지통으로 보냅니다"), note_row_height);
            column->add(make_note(u8"welcome-note-ai", luil::codicons::icon_sparkle, u8"AI 판정은 선택 사항입니다 — 기본으로 꺼져 있습니다"), note_row_height);
            return column;
        }

        [[nodiscard]] float notes_height() noexcept
        {
            return note_row_height * 4.0f + 8.0f;
        }
    }

    std::unique_ptr<luil::ui_element> build_welcome_view(const app_state& state)
    {
        // 카드와 안내를 한 덩어리로 화면 가운데에 둔다. 덩어리 폭은 카드 폭이다.
        luil::stack_config config {};
        config.direction = luil::stack_direction::column;
        config.main_alignment = luil::stack_main_alignment::center;
        config.cross_alignment = luil::stack_alignment::center;
        auto page { std::make_unique<luil::stack_element>(luil::ui_element_id { kind_layout, u8"welcome" }, config) };
        page->add(make_card(), { .length = card_height(), .cross_length = card_width });
        page->add_gap(notes_gap);
        page->add(make_notes(), { .length = notes_height(), .cross_length = card_width });
        if (state.notices.empty())
            return page;

        // 스캔이 실패해 돌아온 시작 화면이다. 왜 돌아왔는지를 맨 위 정보 막대로 남긴다.
        auto column { make_column(u8"welcome-frame", 0.0f) };
        for (const workspace_notice& notice : state.notices)
            column->add_fit(make_notice_bar(notice));
        column->add_flexible(std::move(page));
        return column;
    }
}
