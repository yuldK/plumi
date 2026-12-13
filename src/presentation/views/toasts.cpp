#include "presentation/views/toasts.h"

#include "presentation/intents.h"

#include <string>
#include <utility>
#include <vector>

namespace wsc {
    std::unique_ptr<luil::ui_element> build_toast_stack(const app_state& state)
    {
        std::vector<luil::toast_config> toasts {};
        // luil 쌓음은 아래 모서리면 첫 장을 맨 아래에 둔다. 새 알림이 요약 막대 바로 위에 서도록 최근 것부터 넣는다.
        for (auto toast { state.toasts.rbegin() }; toast != state.toasts.rend(); ++toast)
        {
            luil::toast_config config {};
            config.id = u8"toast-" + std::u8string { reinterpret_cast<const char8_t*>(std::to_string(toast->id).c_str()) };
            config.text = toast->text;
            config.severity = toast->severity;
            if (toast->action != toast_action::none && toast->action_label.empty() == false)
            {
                config.action_label = toast->action_label;
                config.action = luil::make_message_action(toast_action_intent { toast->id });
            }
            config.shown_at = toast->shown_at;
            config.duration = toast->duration;
            toasts.push_back(std::move(config));
        }

        // luil 쌓음에는 가운데 모서리가 없다(toast_element.h `toast_corner`). driver가 slot을 폭 420으로 가운데에 잡고,
        // 여백 0으로 한 모서리에 붙여 가운데 쌓음이 되게 한다.
        luil::toast_stack_config config {};
        config.owner = u8"toasts";
        config.corner = luil::toast_corner::bottom_left;
        config.maximum_count = toast_stack_limit;
        config.spacing = 8.0f;
        config.margin = 0.0f;
        config.width = toast_stack_width;
        auto stack { std::make_unique<luil::toast_stack_element>(std::move(config), std::move(toasts)) };
        // 알림이 없는 빈 자리는 아래 트리맵·표를 가리지 않는다.
        stack->set_hit_opaque(false);
        return stack;
    }
}
