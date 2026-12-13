#include "presentation/views/app_caption.h"

#include "luil/generated/codicons.h"

namespace wsc {
    luil::caption_config make_app_caption(const app_state* const state)
    {
        // v0.2의 caption은 앱 글리프·제목·창 단추만 든다. 열기·다시 스캔·설정은 아래 메뉴 막대 줄로 옮겼다
        // (views/menu_bar_row.h) — 같은 명령이 두 곳에 서면 한쪽만 꺼지는 어긋남이 생긴다.
        luil::caption_config caption {};
        caption.title = u8"Workspace Cleaner";
        if (state != nullptr && state->workspace_name.empty() == false)
            caption.title += u8" — " + state->workspace_name;
        caption.application_icon = luil::codicons::icon_root_folder;
        caption.minimize_tooltip = u8"최소화";
        caption.maximize_tooltip = u8"최대화 또는 이전 크기";
        caption.close_tooltip = u8"닫기";
        return caption;
    }
}
