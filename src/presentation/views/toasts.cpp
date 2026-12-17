#include "presentation/views/toasts.h"
#include "domain/text_catalog.h"

#include "presentation/intents.h"

#include "domain/size_format.h"

#include <algorithm>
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

        // 쌓음이 세울 장 높이다(물리 픽셀). 쌓음(`toast_stack_element::arrange`)이 재는 값과 같아야 고른 자리에 그대로 선다 —
        // driver는 쌓음을 배율만 든 문맥(`stack->arrange({ slot, scale })`)으로 세우므로 같은 문맥과 쌓음에 넘길 논리 폭으로 잰다.
        [[nodiscard]] float toast_height_of(const luil::toast_config& toast, const float width, const float scale)
        {
            return luil::toast_element::height_for(toast, luil::measure_context { .scale = scale }, width) * scale;
        }

        // 앞쪽 count장(가장 최근 것부터)을 쌓은 높이다(물리 픽셀). heights는 장마다 잰 높이다.
        [[nodiscard]] float stack_height_of(const std::span<const float> heights, const std::size_t count, const float scale) noexcept
        {
            float total { 0.0f };
            for (std::size_t index { 0 }; index < count && index < heights.size(); ++index)
                total += heights[index] + (index > 0 ? toast_spacing * scale : 0.0f);
            return total;
        }

        // 높이 band(물리 픽셀)에 드는 앞쪽 장 수다. 가장 최근 장이 들지 않으면 0이다 — 그 뒤의 옛 장만 세우지 않는다.
        [[nodiscard]] std::size_t fitting_count(const float band, const std::span<const float> heights, const float scale) noexcept
        {
            std::size_t fit { 0 };
            while (fit < heights.size() && stack_height_of(heights, fit + 1, scale) <= band)
                ++fit;
            return fit;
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
        , const std::span<const luil::toast_config> toasts
    )
    {
        const float stack_width { std::min(toast_stack_width * scale, window.width) };
        const float center_x { window.x + (window.width - stack_width) / 2.0f };

        toast_placement placement {};
        placement.width = stack_width / scale;
        // 장마다 높이가 다르다(긴 글은 줄을 바꿔 세 줄까지). 쌓음에 넘길 폭(placement.width)으로 최근 것부터 잰다.
        std::vector<float> heights {};
        for (std::size_t index { 0 }; index < toasts.size() && index < toast_stack_limit; ++index)
            heights.push_back(toast_height_of(toasts[index], placement.width, scale));

        // 평소 자리다: 요약 막대 위 12, 가운데. 본문(메뉴 막대 아래)에 드는 장만 쌓아 쌓음이 메뉴 막대를 덮지 않게 한다 — 세 장이
        // 모두 세 줄이면 247이다. 최소 창(960×600)에서는 늘 들지만 창 크기는 driver가 넘기는 값이라 여기서 막는다.
        placement.count = fitting_count(default_bottom - content_top, heights, scale);
        const float used { stack_height_of(heights, placement.count, scale) };
        placement.slot = { center_x, default_bottom - used, stack_width, used };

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
        if (body.has_value() == false || placement.count == 0)
            return placement;

        // 1. 지금 서는 장들의 자리가 대화상자와 겹치지 않으면 평소 자리 그대로다.
        if (overlaps(placement.slot, *body) == false)
            return placement;

        const float gap { toast_edge_gap * scale };
        // 2. 대화상자 아래 띠다(창 아래 가장자리 8 안쪽까지).
        {
            const float band_top { body->y + body->height + gap };
            const float band_bottom { window.y + window.height - gap };
            if (const std::size_t fit { fitting_count(band_bottom - band_top, heights, scale) }; fit > 0)
            {
                const float height { stack_height_of(heights, fit, scale) };
                placement.slot = { center_x, band_bottom - height, stack_width, height };
                placement.count = fit;
                return placement;
            }
        }
        // 3. 대화상자 위 띠다(caption 아래 8부터). 최근 것이 맨 위다.
        {
            const float band_top { modal_top + gap };
            const float band_bottom { body->y - gap };
            if (const std::size_t fit { fitting_count(band_bottom - band_top, heights, scale) }; fit > 0)
            {
                placement.slot = { center_x, band_top, stack_width, stack_height_of(heights, fit, scale) };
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
        // 틈의 논리 폭마다 잰 최근 장의 높이다(물리 픽셀). 아래에서 위로 훑으며 같은 폭을 거듭 묻는다 — 재기는 글 줄 나누기다.
        std::vector<std::pair<float, float>> measured { { placement.width, heights.front() } };
        const auto height_at = [&measured, &toasts, scale](const float width)
        {
            for (const auto& [known, height] : measured)
            {
                if (known == width)
                    return height;
            }
            const float height { toast_height_of(toasts.front(), width, scale) };
            measured.emplace_back(width, height);
            return height;
        };
        const float inset { dialog_inset * scale };
        const float pad { obstacle_gap * scale };
        const float left { body->x + inset };
        const float right { body->x + body->width - inset };
        const float top { body->y + gap };
        const float minimum { std::min(minimum_inside_width * scale, stack_width) };
        const float step { std::max(1.0f, 2.0f * scale) };
        for (float bottom { body->y + body->height - gap }; bottom - heights.front() >= top; bottom -= step)
        {
            // 틈이 쌓음 폭보다 좁으면 글이 줄을 더 바꿔 장이 높아진다. 높아진 만큼 위로 늘려 장애물을 다시 본다 — 장애물이 늘면 틈은
            // 좁아지기만 하고 높이는 늘기만 하며 줄은 세 줄까지라, 세 번 안에 본 높이와 잰 높이가 같아진다.
            float need { heights.front() };
            for (std::size_t round { 0 }; round < toast_max_lines; ++round)
            {
                const float y { bottom - need };
                if (y < top)
                    break;
                std::vector<std::pair<float, float>> blocked {};
                for (const luil::rect_f& obstacle : obstacles)
                {
                    // 위아래로도 틈을 둔다. 알림이 글에 닿아 붙어 보이지 않게 한다.
                    if (obstacle.y < bottom + pad / 2.0f && y - pad / 2.0f < obstacle.y + obstacle.height)
                        blocked.emplace_back(obstacle.x - pad, obstacle.x + obstacle.width + pad);
                }
                const auto [from, to] { widest_gap(left, right, std::move(blocked)) };
                if (to - from < minimum)
                    break;
                const float width { std::min(stack_width, to - from) };
                const float height { height_at(width / scale) };
                if (height <= need)
                {
                    placement.slot = { from + (to - from - width) / 2.0f, y, width, need };
                    placement.width = width / scale;
                    placement.count = 1;
                    return placement;
                }
                need = height;
            }
        }

        // 5. 가리지 않고 설 자리가 없다. 대화상자가 닫히면 다시 선다.
        placement.count = 0;
        return placement;
    }

    std::u8string held_back_toast_text(const std::size_t count, const bool manual_only)
    {
        if (manual_only)
            return tr(u8"toast.manual_only", { { u8"count", format_count(count) } });
        return tr(u8"toast.suspected", { { u8"count", format_count(count) } });
    }

    bool toast_action_blocked(const app_state& state, const toast_action action) noexcept
    {
        // 표가 있어야 쓸 수 있는 동작이다. 재스캔 중 누르면 알림과 되돌리기 사본만 사라진다.
        if ((action == toast_action::reveal_held_back || action == toast_action::undo_checks) && state.stage != app_stage::main)
            return true;
        if (action == toast_action::reveal_held_back && state.delete_result.has_value())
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

    std::vector<luil::toast_config> make_toast_configs(const app_state& state)
    {
        std::vector<luil::toast_config> toasts {};
        // luil 쌓음은 아래 모서리면 첫 장을 맨 아래에 둔다. 새 알림이 요약 막대 바로 위에 서도록 최근 것부터 넣는다.
        for (auto toast { state.toasts.rbegin() }; toast != state.toasts.rend(); ++toast)
        {
            luil::toast_config config {};
            config.id = u8"toast-" + std::u8string { reinterpret_cast<const char8_t*>(std::to_string(toast->id).c_str()) };
            config.text = toast->text;
            config.severity = toast->severity;
            // 경로·까닭이 붙은 글은 한 줄(글 자리 376)을 넘는다. 끝을 줄이면 폴더 이름이 사라지므로 줄을 바꾼다.
            config.max_lines = toast_max_lines;
            if (toast->action != toast_action::none && toast->action_label.empty() == false && toast_action_blocked(state, toast->action) == false)
            {
                config.action_label = toast->action_label;
                config.action = luil::make_message_action(toast_action_intent { toast->id });
            }
            config.shown_at = toast->shown_at;
            config.duration = toast->duration;
            toasts.push_back(std::move(config));
        }
        return toasts;
    }

    std::unique_ptr<luil::ui_element> build_toast_stack(std::vector<luil::toast_config> toasts, const toast_placement& placement)
    {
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

    std::unique_ptr<luil::ui_element> build_toast_stack(const app_state& state, const toast_placement& placement)
    {
        return build_toast_stack(make_toast_configs(state), placement);
    }
}
