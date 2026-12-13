#include "presentation/views/summary_bar.h"

#include "domain/size_format.h"
#include "presentation/intents.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/progress_element.h"

#include <utility>

namespace wsc {
    namespace {
        constexpr float ratio_bar_width { 160.0f };
        constexpr float ratio_bar_thickness { 6.0f };
        constexpr float group_gap { 22.0f };
        constexpr float summary_font_size { 12.0f };

        // 상태 줄은 보조 기술에 status_bar로 선다. 안의 글은 그대로 읽힌다.
        class status_bar_panel final : public luil::ui_element
        {
        public:
            explicit status_bar_panel(std::unique_ptr<luil::ui_element> content)
                : ui_element({ kind_layout, u8"summary-bar" })
            {
                content_ = content.get();
                add_child(std::move(content));
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
                content_->arrange(context.for_child(context.slot));
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                draw_children(context, interaction);
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::status_bar, .name = u8"요약" };
            }

        private:
            luil::ui_element* content_ { nullptr };
        };

        void add_text(luil::stack_element& row, std::u8string owner, std::u8string text, const bool strong)
        {
            row.add_fit(make_label(std::move(owner), std::move(text), summary_font_size
                , strong ? luil::label_color_role::primary : luil::label_color_role::dim
                , strong ? luil::font_weight::semibold : luil::font_weight::regular
            ));
        }
    }

    std::unique_ptr<luil::ui_element> build_summary_bar(const app_state& state)
    {
        const bool ready { state.stage == app_stage::main && state.result != nullptr };
        const workspace_totals& totals { state.totals };
        const std::u8string none { u8"—" };

        // 폴더 열기면 작업 영역 수와 체크가 든 작업 영역 수를 함께 말한다(design.md "여러 작업 영역 메인" 요약 막대).
        const workspace_overview* const overview { ready && state.mode == open_mode::folder_of_workspaces ? state.overview.get() : nullptr };
        auto row { make_row(u8"summary-row", 5.0f, luil::edge_insets::symmetric(14.0f, 0.0f)) };
        add_text(*row, u8"summary-total-label", u8"전체", false);
        add_text(*row, u8"summary-total", ready ? format_bytes(totals.total_bytes) : none, ready);
        if (overview != nullptr)
            add_text(*row, u8"summary-workspaces", u8"· 작업 영역 " + format_count(overview->workspaces.size()) + u8"개", false);
        add_text(*row, u8"summary-files", ready ? u8"· 파일 " + format_count(totals.total_files) + u8"개" : u8"· 파일 —", false);
        row->add_gap(group_gap);
        add_text(*row, u8"summary-artifact-label", u8"산출물", false);
        add_text(*row, u8"summary-artifact", ready ? format_bytes(totals.artifact_bytes) : none, ready);
        if (ready)
            add_text(*row, u8"summary-artifact-ratio", u8"(" + format_percent(totals.artifact_bytes, totals.total_bytes) + u8")", false);
        row->add_gap(group_gap);
        add_text(*row, u8"summary-selected-label", u8"체크", false);
        add_text(*row, u8"summary-selected", ready ? format_bytes(totals.selected_bytes) : none, ready);
        if (ready)
            add_text(*row, u8"summary-selected-count", u8"· " + format_count(totals.selected_count) + u8"개", false);
        if (overview != nullptr)
            add_text(*row, u8"summary-selected-workspaces", u8"· 작업 영역 " + format_count(overview->checked_workspaces) + u8"곳", false);
        row->add_gap(8.0f);
        const float ratio { ready && totals.total_bytes > 0 ? static_cast<float>(static_cast<double>(totals.selected_bytes) / static_cast<double>(totals.total_bytes)) : 0.0f };
        auto bar { std::make_unique<luil::progress_element>(luil::ui_element_id { kind_mark, u8"summary-selected-bar" }, luil::progress_config { .value = ratio, .thickness = ratio_bar_thickness }) };
        bar->set_access_name(u8"체크 비율");
        row->add(std::move(bar), { .length = ratio_bar_width, .cross_length = ratio_bar_thickness });
        row->add_flexible_gap();

        // 이동식·네트워크 드라이브에는 휴지통이 없어 "휴지통으로 이동"이 곧 영구 삭제가 된다(spec 3.2). 단추를 끈다.
        const bool can_delete { ready && totals.selected_count > 0 && state.fixed_drive && state.modal == modal_kind::none };
        auto trash { make_text_button(u8"summary-trash", u8"휴지통으로 이동…", luil::text_button_visual::danger, luil::codicons::icon_trash
            , luil::make_message_action(request_delete_intent {})
            , can_delete
        )
        };
        if (ready && state.fixed_drive == false)
            trash->set_tooltip(u8"고정 드라이브가 아니라 휴지통으로 옮길 수 없습니다");
        else if (ready && totals.selected_count > 0)
            trash->set_tooltip(u8"체크한 " + format_count(totals.selected_count) + u8"개 항목(" + format_bytes(totals.selected_bytes) + u8")을 휴지통으로 옮깁니다 (Ctrl+Shift+Delete)");
        else
            trash->set_tooltip(u8"표에서 지울 항목을 체크하면 켜집니다");
        row->add_fit(std::move(trash));

        luil::panel_config config {};
        // 바탕은 caption 색이다(design.md 요약 막대). 창 위아래 띠가 같은 색이라 작업 영역이 그 사이에 놓인다.
        config.background = [](const luil::ui_color_palette& palette) { return palette.caption.background; };
        config.border = [](const luil::ui_color_palette& palette) { return palette.divider; };
        config.border_sides = { .top = true, .right = false, .bottom = false, .left = false };
        auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"summary-panel" }, std::move(config)) };
        panel->set_content(std::move(row));
        return std::make_unique<status_bar_panel>(std::move(panel));
    }
}
