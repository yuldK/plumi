#include "presentation/views/result_card.h"

#include "domain/size_format.h"
#include "presentation/intents.h"
#include "presentation/views/delete_dialogs.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/panel_element.h"

#include <utility>

namespace wsc {
    namespace {
        // 카드의 치수다(논리 픽셀, Result 시안).
        constexpr float padding_x { 14.0f };
        constexpr float padding_y { 12.0f };
        constexpr float title_height { 20.0f };
        constexpr float subtitle_height { 16.0f };
        constexpr float header_height { 24.0f };
        constexpr float row_height { 48.0f };
        constexpr float glyph_width { 22.0f };
        constexpr float note_height { 22.0f };
        constexpr float footer_height { 44.0f };

        [[nodiscard]] theme_color outcome_color(const delete_outcome outcome)
        {
            switch (outcome)
            {
            case delete_outcome::recycled:
                return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.accent; };
            case delete_outcome::permanent_fallback:
            case delete_outcome::skipped_revalidation:
                return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; };
            case delete_outcome::failed:
                return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.error_accent; };
            case delete_outcome::cancelled:
                break;
            }
            return [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; };
        }

        [[nodiscard]] char32_t outcome_glyph(const delete_outcome outcome)
        {
            switch (outcome)
            {
            case delete_outcome::recycled:
                return luil::codicons::icon_pass;
            case delete_outcome::permanent_fallback:
            case delete_outcome::skipped_revalidation:
                return luil::codicons::icon_warning;
            case delete_outcome::failed:
                return luil::codicons::icon_error;
            case delete_outcome::cancelled:
                break;
            }
            return luil::codicons::icon_circle_slash;
        }

        [[nodiscard]] std::u8string outcome_text(const result_row& row)
        {
            std::u8string text { delete_outcome_name(row.outcome) };
            // 건너뛴 항목은 까닭(종류)을 먼저 짧게 보인다. 글(message)은 그 뒤의 설명이다.
            if (row.outcome == delete_outcome::skipped_revalidation
                && row.skip_reason != delete_skip_reason::none)
                text += u8" · " + skip_reason_text(row.skip_reason, row.skip_detail);
            // 이동·취소는 이름으로 충분하다. 나머지는 왜 그렇게 되었는지를 붙인다.
            if (row.outcome != delete_outcome::recycled && row.outcome != delete_outcome::cancelled && row.message.empty() == false)
                text += u8" — " + row.message;
            return text;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_row_element(const result_row& row, const std::size_t index)
        {
            const std::u8string owner { u8"result-row-" + format_count(index) };
            auto line { make_row(owner, 6.0f) };
            line->set_hit_opaque(false);
            line->add(std::make_unique<glyph_mark>(owner + u8"-glyph", outcome_glyph(row.outcome), 15.0f, outcome_color(row.outcome), std::u8string { delete_outcome_name(row.outcome) })
                , { .length = glyph_width, .cross_length = 20.0f }
            );
            auto text { make_column(owner + u8"-text", 2.0f) };
            text->set_hit_opaque(false);
            // 길면 가운데를 줄여 옮긴 폴더 이름(끝)을 남긴다. 툴팁과 보조 기술 이름은 전체 경로다.
            auto path { make_path_label(owner + u8"-path", row.path, 12.0f, luil::label_color_role::primary, luil::font_weight::semibold) };
            path->set_tooltip_passthrough(true);
            text->add(std::move(path), 18.0f);
            const luil::label_color_role role { row.outcome == delete_outcome::failed ? luil::label_color_role::error : luil::label_color_role::dim };
            auto outcome { make_label(owner + u8"-outcome", outcome_text(row), 11.0f, role) };
            outcome->set_tooltip_passthrough(true);
            text->add(std::move(outcome), 16.0f);
            line->add(std::move(text), { .weight = 1.0f, .cross_length = 36.0f, .minimum = 0.0f });
            line->add_fit(make_label(owner + u8"-size", format_bytes(row.bytes), 12.0f, luil::label_color_role::primary, luil::font_weight::semibold));
            return line;
        }

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_badge(std::u8string owner, std::u8string text, theme_color color)
        {
            // 빈 선택자도 그리는 길에서 예외가 나지 않게 기본색(accent)으로 떨어진다. 글자 색은 pill_badge가 같은 규칙으로 고른다.
            theme_color background { [color](const luil::ui_color_palette& palette, const luil::color_theme theme)
                {
                    return luil::with_alpha(color != nullptr ? color(palette, theme) : palette.accent, 0.2f);
                }
            };
            return std::make_unique<pill_badge>(std::move(owner), std::move(text), std::move(background), std::move(color));
        }
    }

    std::u8string result_row::access_name() const
    {
        return path + u8", " + outcome_text(*this) + u8", " + format_bytes(bytes);
    }

    workspace_notice make_result_notice(const delete_result_view& result)
    {
        const std::size_t total { result.outcomes.rows().size() };
        workspace_notice notice {};
        notice.key = std::u8string { result_notice_key };
        notice.severity = total > 0 && result.moved_count == total ? luil::ui_severity::success : luil::ui_severity::warning;
        // 빈 폴더도 옮길 수 있다. 바이트 수가 아닌 실제 결과로 성공과 취소·실패를 가른다.
        if (result.moved_count > 0)
        {
            notice.title = format_count(result.moved_count) + u8"개(" + format_bytes(result.moved_bytes) + u8")를 휴지통으로 옮겼습니다";
            notice.message = u8"휴지통을 비워야 이동한 항목의 디스크 공간이 확보됩니다.";
        }
        else if (result.permanent_count == 0)
        {
            notice.title = total == 0 ? u8"정리 결과를 확인할 수 없습니다" : u8"휴지통으로 옮긴 항목이 없습니다";
            notice.message = u8"정리 결과와 원래 경로를 확인하세요.";
        }
        if (result.permanent_count > 0)
        {
            if (notice.title.empty() == false)
                notice.title += u8" · ";
            notice.title += u8"영구 삭제 " + format_count(result.permanent_count) + u8"개";
            notice.message = u8"영구 삭제된 항목은 휴지통에서 되살릴 수 없습니다.";
        }
        if (result.failed_count > 0)
            notice.title += u8" · 실패 " + format_count(result.failed_count) + u8"개";
        if (result.skipped_count > 0)
            notice.title += u8" · 취소·건너뜀 " + format_count(result.skipped_count) + u8"개";
        if (result.protection_unverified)
        {
            if (result.permanent_count == 0)
                notice.message.clear();
            else
                notice.message += u8" ";
            notice.message += u8"보호 설정을 확인할 수 없어 중단했습니다. 앱을 다시 열어 규칙과 예외를 확인하세요.";
        }
        return notice;
    }

    std::unique_ptr<luil::ui_element> build_result_card(const app_state& state)
    {
        auto column { make_column(u8"result-column", 0.0f, luil::edge_insets::symmetric(padding_x, padding_y)) };
        if (state.delete_result.has_value() == false)
            return column;
        const delete_result_view& result { *state.delete_result };

        auto title { make_row(u8"result-title-row", 8.0f) };
        title->add_fit(make_label(u8"result-title", u8"정리 결과", 13.0f, luil::label_color_role::primary, luil::font_weight::bold));
        title->add_fit(make_badge(u8"result-badge-moved", u8"이동 " + format_count(result.moved_count) + u8"개"
            , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.accent; }
        ));
        if (result.permanent_count > 0)
        {
            title->add_fit(make_badge(u8"result-badge-permanent", u8"영구 삭제 " + format_count(result.permanent_count) + u8"개"
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.warning_accent; }
            ));
        }
        if (result.failed_count > 0)
        {
            title->add_fit(make_badge(u8"result-badge-failed", u8"실패 " + format_count(result.failed_count) + u8"개"
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.error_accent; }
            ));
        }
        if (result.skipped_count > 0)
        {
            title->add_fit(make_badge(u8"result-badge-skipped", u8"취소·건너뜀 " + format_count(result.skipped_count) + u8"개"
                , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.secondary_foreground; }
            ));
        }
        title->add_flexible_gap();
        column->add(std::move(title), title_height);
        // 작업 영역 경로는 가운데를 줄여 작업 영역 이름(끝)을 남긴다(make_path_hint, 시작 화면·규칙 범위 안내와 같은 모양).
        std::u8string prefix { result.moved_count > 0 && result.moved_count == result.outcomes.rows().size() ? u8"휴지통으로 이동" : u8"작업 영역" };
        if (result.workspace_path.empty() == false)
            prefix += u8" ·";
        column->add(make_path_hint(u8"result-subtitle", std::move(prefix), result.workspace_path), subtitle_height);
        column->add_gap(8.0f);

        auto header { make_row(u8"result-header", 6.0f) };
        header->add_gap(glyph_width);
        header->add_flexible(make_label(u8"result-header-item", u8"항목", 11.0f, luil::label_color_role::dim));
        header->add_fit(make_label(u8"result-header-size", u8"크기", 11.0f, luil::label_color_role::dim));
        luil::panel_config header_panel {};
        header_panel.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        header_panel.border_sides = { .top = false, .right = false, .bottom = true, .left = false };
        auto header_frame { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"result-header-panel" }, std::move(header_panel)) };
        header_frame->set_content(std::move(header));
        column->add(std::move(header_frame), header_height);

        const auto build_row = [rows = result.outcomes.data](const luil::virtual_list_item&, const std::size_t index, bool)
        {
            return make_row_element((*rows)[index], index);
        };
        column->add_flexible(make_review_list(review_section::result, u8"result-scroll", u8"정리한 항목"
            , result.outcomes.position, result.outcomes.items, row_height, build_row
        ));

        std::u8string permanent { result.permanent_count == 0
            ? std::u8string { u8"영구 삭제로 처리된 항목 없음" }
            : u8"영구 삭제로 처리된 항목 " + format_count(result.permanent_count) + u8"개 — 휴지통에서 되살릴 수 없습니다"
        };
        auto note { make_row(u8"result-note", 6.0f) };
        note->add(std::make_unique<glyph_mark>(u8"result-note-glyph", result.permanent_count == 0 ? luil::codicons::icon_info : luil::codicons::icon_warning, 14.0f
                , [warning = result.permanent_count > 0](const luil::ui_color_palette& palette, luil::color_theme) { return warning ? palette.warning_accent : palette.secondary_foreground; }
            ), { .length = 16.0f, .cross_length = 16.0f }
        );
        note->add_flexible(make_label(u8"result-permanent", std::move(permanent), 11.0f, luil::label_color_role::dim));
        column->add(std::move(note), note_height);
        // 단추 둘 옆에서는 이 문장이 잘리므로(패널 너비 420) 제 줄에 둔다.
        if (result.rescan_resolvable_count > 0)
        {
            column->add(make_label(u8"result-rescan-hint", u8"건너뛴 " + format_count(result.rescan_resolvable_count) + u8"개는 다시 스캔하면 다시 고를 수 있습니다.", 11.0f, luil::label_color_role::dim)
                , note_height
            );
        }

        auto footer { make_row(u8"result-footer", 8.0f) };
        std::u8string hint { result.rescanned ? std::u8string { u8"작업 영역을 다시 스캔했습니다." } : std::u8string { u8"닫으면 작업 영역을 다시 스캔합니다." } };
        if (result.rescan_resolvable_count > 0)
            hint = result.rescanned ? std::u8string { u8"다시 스캔했습니다." } : std::u8string { u8"닫으면 다시 스캔합니다." };
        footer->add_flexible(make_label(u8"result-footer-hint", std::move(hint), 11.0f, luil::label_color_role::dim));
        // 다시 스캔하면 풀릴 까닭(새 항목·종류 바뀜·마커·링크 등)으로 건너뛴 것이 있을 때만 선다. 이미 다시 스캔했어도 누를 수 있다 —
        // 까닭을 손으로 고친 뒤(링크를 걷어 내는 등) 다시 보는 단추다.
        if (result.rescan_resolvable_count > 0)
        {
            footer->add_fit(make_text_button(u8"result-rescan", u8"다시 스캔", luil::text_button_visual::normal, luil::codicons::icon_refresh
                , luil::make_message_action(rescan_from_result_intent {})
                , state.stage != app_stage::scanning
            ));
        }
        footer->add_fit(make_text_button(u8"result-close", u8"닫기", luil::text_button_visual::accent, 0
            , luil::make_message_action(close_result_intent {})
            , state.stage != app_stage::scanning
            // 모달이 떠 있으면 Enter의 자리는 모달의 기본 단추다. 뒤에 남은 이 단추가 기본을 겹쳐 쥐지 않게 한다.
            , state.modal == modal_kind::none
        ));
        column->add(std::move(footer), footer_height);
        return column;
    }
}
