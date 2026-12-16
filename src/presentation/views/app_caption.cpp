#include "presentation/views/app_caption.h"

#include "presentation/ui/app_icon.h"

#include "luil/generated/codicons.h"

namespace wsc {
    luil::caption_config make_app_caption(const app_state* const state)
    {
        // v0.2의 caption은 앱 아이콘·제목·창 단추만 든다. 열기·다시 스캔·설정은 아래 메뉴 막대 줄로 옮겼다
        // (views/menu_bar_row.h) — 같은 명령이 두 곳에 서면 한쪽만 꺼지는 어긋남이 생긴다.
        luil::caption_config caption {};
        caption.title = u8"Workspace Cleaner";
        if (state != nullptr && state->workspace_name.empty() == false)
            caption.title += u8" — " + state->workspace_name;
        // luil의 캡션은 글리프만 그린다. 그림은 같은 시스템 메뉴 칸에 따로 얹는다.
        if (app_icon().valid())
        {
            caption.metrics.application_icon_size = 28;
            caption.metrics.title_left_padding = caption.metrics.application_icon_slot_width + caption.metrics.title_icon_gap;
        }
        else
            caption.application_icon = luil::codicons::icon_root_folder;
        caption.minimize_tooltip = u8"최소화";
        caption.maximize_tooltip = u8"최대화 또는 이전 크기";
        caption.close_tooltip = u8"닫기";
        return caption;
    }

    std::unique_ptr<luil::ui_element> make_caption_icon(const luil::caption_config& caption, const float scale)
    {
        const float height { luil::caption_element::height_for(caption) * scale };
        if (height <= 0.0f || app_icon().valid() == false)
            return nullptr;
        const float width { static_cast<float>(caption.metrics.application_icon_slot_width) * scale };
        const float size { static_cast<float>(caption.metrics.application_icon_size) * scale };
        auto icon { make_app_icon(u8"caption-icon") };
        icon->arrange({ { (width - size) * 0.5f, (height - size) * 0.5f, size, size }, scale });
        return icon;
    }
}
