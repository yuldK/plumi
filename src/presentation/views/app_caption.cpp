#include "presentation/views/app_caption.h"

#include "presentation/intents.h"

#include "luil/generated/codicons.h"

namespace wsc {
    luil::caption_config make_app_caption(const app_state* const state)
    {
        luil::caption_config caption {};
        caption.title = u8"Workspace Cleaner";
        if (state != nullptr && state->workspace_name.empty() == false)
            caption.title += u8" — " + state->workspace_name;
        caption.application_icon = luil::codicons::icon_root_folder;
        caption.minimize_tooltip = u8"최소화";
        caption.maximize_tooltip = u8"최대화 또는 이전 크기";
        caption.close_tooltip = u8"닫기";

        // 단추는 늘 셋 다 세우고 활성만 바꾼다. 액션이 없는 단추는 만들어지지 않아 자리가 흔들린다.
        const bool scanning { state != nullptr && state->stage == app_stage::scanning };
        const bool has_workspace { state != nullptr && state->workspace_path.empty() == false };
        // 모달이 떠 있으면 caption 단추도 막는다. scrim은 작업 영역만 덮고 caption은 끌기·닫기를 위해 남겨 두기 때문이다.
        const bool modal { state != nullptr && state->modal != modal_kind::none };
        caption.app_buttons.push_back({
            .key = u8"caption-open"
            , .glyph = luil::codicons::icon_folder_opened
            , .tooltip = u8"작업 영역 열기…"
            , .action = luil::make_message_action(open_dialog_intent {})
            , .enabled = modal == false
        });
        caption.app_buttons.push_back({
            .key = u8"caption-rescan"
            , .glyph = luil::codicons::icon_refresh
            , .tooltip = u8"다시 스캔"
            , .action = luil::make_message_action(rescan_intent {})
            , .enabled = has_workspace && scanning == false && modal == false
        });
        caption.app_buttons.push_back({
            .key = u8"caption-settings"
            , .glyph = luil::codicons::icon_settings_gear
            , .tooltip = u8"설정"
            , .action = luil::make_message_action(settings_intent {})
            , .enabled = modal == false
        });
        return caption;
    }
}
