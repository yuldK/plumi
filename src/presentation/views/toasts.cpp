#include "presentation/views/toasts.h"

#include "presentation/intents.h"

#include "domain/size_format.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 알림 사이 틈과 대화상자·창 가장자리에서 띄우는 틈이다(논리 픽셀).
        constexpr float toast_spacing { 8.0f };
        constexpr float toast_edge_gap { 8.0f };
        // 대화상자 안에 세울 때 좌우 안쪽 여백과 장애물 옆 틈이다.
        constexpr float dialog_inset { 16.0f };
        constexpr float obstacle_gap { 8.0f };
        // 대화상자 안에 세울 때 이보다 좁으면 글이 너무 잘린다.
        constexpr float minimum_inside_width { 280.0f };

        [[nodiscard]] float stack_height_of(const std::size_t count, const float scale) noexcept
        {
            if (count == 0)
                return 0.0f;
            return (luil::toast_height * static_cast<float>(count) + toast_spacing * static_cast<float>(count - 1)) * scale;
        }

        // 높이 band(물리 픽셀)에 들어가는 장 수다(많아야 limit).
        [[nodiscard]] std::size_t fitting_count(const float band, const float scale, const std::size_t limit) noexcept
        {
            if (band <= 0.0f || limit == 0)
                return 0;
            const float stride { (luil::toast_height + toast_spacing) * scale };
            const auto fit { static_cast<std::size_t>(std::floor((band + toast_spacing * scale) / stride)) };
            return std::min(fit, limit);
        }

        [[nodiscard]] bool overlaps(const luil::rect_f& left, const luil::rect_f& right) noexcept
        {
            return left.x < right.x + right.width
                && right.x < left.x + left.width
                && left.y < right.y + right.height
                && right.y < left.y + left.height
            ;
        }

        [[nodiscard]] std::optional<luil::rect_f> intersect(const luil::rect_f& left, const luil::rect_f& right) noexcept
        {
            const float x0 { std::max(left.x, right.x) };
            const float y0 { std::max(left.y, right.y) };
            const float x1 { std::min(left.x + left.width, right.x + right.width) };
            const float y1 { std::min(left.y + left.height, right.y + right.height) };
            if (x1 <= x0 || y1 <= y0)
                return std::nullopt;
            return luil::rect_f { x0, y0, x1 - x0, y1 - y0 };
        }

        // 대화상자 안에서 알림이 가리면 안 되는 것이다: 누르거나 초점이 가는 것(툴팁만 있는 글리프 포함)과 이름 있는 글.
        // 스크롤로 잘린 자식은 보이는 부분만 센다(clip_children).
        void collect_obstacles(const luil::ui_element& element, const luil::rect_f& clip, std::vector<luil::rect_f>& output)
        {
            if (element.visible() == false || element.arranged() == false)
                return;
            const std::optional<luil::rect_f> shown { intersect(element.bounds(), clip) };
            const bool leaf { element.children().empty() };
            if (shown.has_value())
            {
                const bool control { element.tab_stop() || element.interactive() };
                const bool text { leaf && control == false && element.accessibility().name.empty() == false };
                if (control || text)
                {
                    output.push_back(*shown);
                    // 컨트롤 안쪽은 더 볼 것이 없다(목록·입력 칸은 통째로 가린다).
                    if (control)
                        return;
                }
            }
            const luil::rect_f child_clip { element.clip_children() ? (shown.has_value() ? *shown : luil::rect_f {}) : clip };
            if (element.clip_children() && shown.has_value() == false)
                return;
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
                collect_obstacles(*child, child_clip, output);
        }

        // 가로 구간 [left, right)에서 장애물을 뺀 가장 넓은 틈이다.
        [[nodiscard]] std::pair<float, float> widest_gap(const float left, const float right, std::vector<std::pair<float, float>> blocked)
        {
            std::ranges::sort(blocked);
            std::pair<float, float> best { left, left };
            float cursor { left };
            for (const auto& [from, to] : blocked)
            {
                if (from > cursor && from - cursor > best.second - best.first)
                    best = { cursor, std::min(from, right) };
                cursor = std::max(cursor, to);
                if (cursor >= right)
                    break;
            }
            if (right > cursor && right - cursor > best.second - best.first)
                best = { cursor, right };
            return best;
        }
    }

    toast_placement place_toasts(
        const std::span<const luil::ui_element* const> dialogs
        , const luil::rect_f& window
        , const float content_top
        , const float modal_top
        , const float default_bottom
        , const float scale
        , const std::size_t count
    )
    {
        const std::size_t shown { std::min(count, toast_stack_limit) };
        const float stack_width { std::min(toast_stack_width * scale, window.width) };
        const float center_x { window.x + (window.width - stack_width) / 2.0f };

        toast_placement placement {};
        placement.width = stack_width / scale;
        // 평소 자리다: 요약 막대 위 12, 가운데. 세 장 높이를 잡고 빈 자리는 누름을 흘린다.
        const float full { stack_height_of(toast_stack_limit, scale) };
        placement.slot = { center_x, std::max(content_top, default_bottom - full), stack_width, std::min(full, std::max(0.0f, default_bottom - content_top)) };

        // 대화상자 몸들의 합친 자리다.
        std::optional<luil::rect_f> body {};
        for (const luil::ui_element* dialog : dialogs)
        {
            if (dialog == nullptr || dialog->children().empty())
                continue;
            const luil::rect_f bounds { dialog->children().back()->bounds() };
            if (body.has_value() == false)
            {
                body = bounds;
                continue;
            }
            const float x0 { std::min(body->x, bounds.x) };
            const float y0 { std::min(body->y, bounds.y) };
            const float x1 { std::max(body->x + body->width, bounds.x + bounds.width) };
            const float y1 { std::max(body->y + body->height, bounds.y + bounds.height) };
            body = luil::rect_f { x0, y0, x1 - x0, y1 - y0 };
        }
        if (body.has_value() == false || shown == 0)
            return placement;

        // 1. 지금 떠 있는 장이 서는 자리가 대화상자와 겹치지 않으면 평소 자리 그대로다.
        const float used { stack_height_of(shown, scale) };
        const luil::rect_f usual { center_x, default_bottom - used, stack_width, used };
        if (overlaps(usual, *body) == false)
            return placement;

        const float gap { toast_edge_gap * scale };
        // 2. 대화상자 아래 띠다(창 아래 가장자리 8 안쪽까지).
        {
            const float band_top { body->y + body->height + gap };
            const float band_bottom { window.y + window.height - gap };
            if (const std::size_t fit { fitting_count(band_bottom - band_top, scale, shown) }; fit > 0)
            {
                const float height { stack_height_of(fit, scale) };
                placement.slot = { center_x, band_bottom - height, stack_width, height };
                placement.count = fit;
                return placement;
            }
        }
        // 3. 대화상자 위 띠다(caption 아래 8부터). 최근 것이 맨 위다.
        {
            const float band_top { modal_top + gap };
            const float band_bottom { body->y - gap };
            if (const std::size_t fit { fitting_count(band_bottom - band_top, scale, shown) }; fit > 0)
            {
                placement.slot = { center_x, band_top, stack_width, stack_height_of(fit, scale) };
                placement.corner = luil::toast_corner::top_left;
                placement.count = fit;
                return placement;
            }
        }

        // 4. 대화상자 안이다. 컨트롤·글이 없는 가로 띠를 아래에서부터 찾는다. 최근 한 장만이다.
        std::vector<luil::rect_f> obstacles {};
        for (const luil::ui_element* dialog : dialogs)
        {
            if (dialog != nullptr && dialog->children().empty() == false)
            {
                const luil::ui_element& surface { *dialog->children().back() };
                for (const std::unique_ptr<luil::ui_element>& child : surface.children())
                    collect_obstacles(*child, surface.bounds(), obstacles);
            }
        }
        const float one { stack_height_of(1, scale) };
        const float inset { dialog_inset * scale };
        const float pad { obstacle_gap * scale };
        const float left { body->x + inset };
        const float right { body->x + body->width - inset };
        const float minimum { std::min(minimum_inside_width * scale, stack_width) };
        const float step { std::max(1.0f, 2.0f * scale) };
        for (float y { body->y + body->height - gap - one }; y >= body->y + gap; y -= step)
        {
            std::vector<std::pair<float, float>> blocked {};
            for (const luil::rect_f& obstacle : obstacles)
            {
                // 위아래로도 틈을 둔다. 알림이 글에 닿아 붙어 보이지 않게 한다.
                if (obstacle.y < y + one + pad / 2.0f && y - pad / 2.0f < obstacle.y + obstacle.height)
                    blocked.emplace_back(obstacle.x - pad, obstacle.x + obstacle.width + pad);
            }
            const auto [from, to] { widest_gap(left, right, std::move(blocked)) };
            if (to - from < minimum)
                continue;
            const float width { std::min(stack_width, to - from) };
            placement.slot = { from + (to - from - width) / 2.0f, y, width, one };
            placement.width = width / scale;
            placement.count = 1;
            return placement;
        }

        // 5. 가리지 않고 설 자리가 없다. 대화상자가 닫히면 다시 선다.
        placement.count = 0;
        return placement;
    }

    std::u8string held_back_toast_text(const std::size_t count)
    {
        return u8"수동 파일 의심 항목 " + format_count(count) + u8"개는 체크하지 않았습니다";
    }
    bool toast_action_blocked(const app_state& state, const toast_action action) noexcept
    {
        // 건너뛴 의심 행 [보기]는 표가 있어야 고른다. 다시 스캔 중에는 단추를 숨겼다가 스캔이 끝나면 다시 세운다 — 누르면 알림만
        // 사라지고 아무것도 고르지 않아 다시 볼 길이 없었다.
        if (action == toast_action::reveal_held_back && state.stage != app_stage::main)
            return true;
        if (state.modal == modal_kind::none)
            return false;
        // 규칙·예외 관리가 떠 있는 동안에는 되돌리지 않는다. 사본이 견주는 저장값이 발밑에서 바뀐다.
        if (action == toast_action::undo_builtin_rules || action == toast_action::undo_rules_save || action == toast_action::undo_checks)
            return true;
        // 건너뛴 의심 행 [보기]는 대화상자 아래의 표 선택·스크롤·거르기를 바꾼다. 보이지 않는 곳을 바꾸지 않는다.
        if (action == toast_action::reveal_held_back)
            return true;
        // 시작 화면의 최근 목록은 대화상자 아래에서 고치지 않는다(forget_recent_entry).
        if (action == toast_action::forget_recent)
            return true;
        // 설정의 되돌리기는 설정 대화상자 위에서도 누른다 — 설정에는 사본이 없고, 대화상자가 바뀐 값을 그대로 다시 그린다.
        if (action == toast_action::undo_recents_clear || action == toast_action::undo_judgment)
            return state.modal != modal_kind::settings;
        return false;
    }

    std::unique_ptr<luil::ui_element> build_toast_stack(const app_state& state, const toast_placement& placement)
    {
        std::vector<luil::toast_config> toasts {};
        // luil 쌓음은 아래 모서리면 첫 장을 맨 아래에 둔다. 새 알림이 요약 막대 바로 위에 서도록 최근 것부터 넣는다.
        for (auto toast { state.toasts.rbegin() }; toast != state.toasts.rend(); ++toast)
        {
            luil::toast_config config {};
            config.id = u8"toast-" + std::u8string { reinterpret_cast<const char8_t*>(std::to_string(toast->id).c_str()) };
            config.text = toast->text;
            config.severity = toast->severity;
            if (toast->action != toast_action::none && toast->action_label.empty() == false && toast_action_blocked(state, toast->action) == false)
            {
                config.action_label = toast->action_label;
                config.action = luil::make_message_action(toast_action_intent { toast->id });
            }
            config.shown_at = toast->shown_at;
            config.duration = toast->duration;
            toasts.push_back(std::move(config));
        }

        // driver가 slot을 그 폭으로 가운데에 잡고, 여백 0으로 한 모서리에 붙여 가운데 쌓음이 되게 한다. 자리·장 수·폭은
        // `place_toasts`가 정한다. 앞 판 luil 쌓음에는 가운데 자리가 없었다 — luil 7695e7d에 `toast_corner::top_center`·
        // `bottom_center`가 생겼다. 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다.
        luil::toast_stack_config config {};
        config.owner = u8"toasts";
        config.corner = placement.corner;
        config.maximum_count = std::min(placement.count, toast_stack_limit);
        config.spacing = toast_spacing;
        config.margin = 0.0f;
        config.width = placement.width;
        auto stack { std::make_unique<luil::toast_stack_element>(std::move(config), std::move(toasts)) };
        // 알림이 없는 빈 자리는 아래 트리맵·표를 가리지 않는다.
        stack->set_hit_opaque(false);
        return stack;
    }
}
