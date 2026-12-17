#include "presentation/views/app_caption.h"

#include "domain/text_catalog.h"
#include "presentation/ui/app_icon.h"
#include "presentation/views/view_parts.h"

#include "luil/generated/codicons.h"

#include <cmath>
#include <memory>
#include <utility>

namespace wsc {
    namespace {
        constexpr int shield_size { 16 };
        constexpr int shield_gap { 4 };

        [[nodiscard]] std::unique_ptr<luil::ui_element> make_caption_icon(const luil::caption_config& caption, const float height, const float scale)
        {
            if (height <= 0.0f || app_icon().valid() == false)
                return nullptr;
            const float width { static_cast<float>(caption.metrics.application_icon_slot_width) * scale };
            const float size { static_cast<float>(caption.metrics.application_icon_size) * scale };
            auto icon { make_app_icon(u8"caption-icon") };
            icon->arrange({ { (width - size) * 0.5f, (height - size) * 0.5f, size, size }, scale });
            return icon;
        }
    }

    luil::caption_config make_app_caption()
    {
        // v0.2의 caption은 앱 아이콘·제목·창 단추만 든다. 열기·다시 스캔·설정은 아래 메뉴 막대 줄로 옮겼다
        // (views/menu_bar_row.h) — 같은 명령이 두 곳에 서면 한쪽만 꺼지는 어긋남이 생긴다.
        luil::caption_config caption {};
        caption.title = app_name;
        // luil의 캡션은 글리프만 그린다. 그림은 같은 시스템 메뉴 칸에 따로 얹는다.
        if (app_icon().valid())
        {
            caption.metrics.application_icon_size = 28;
            caption.metrics.title_left_padding = caption.metrics.application_icon_slot_width + caption.metrics.title_icon_gap;
        }
        else
            caption.application_icon = luil::codicons::icon_root_folder;
        caption.minimize_tooltip = tr(u8"caption.minimize");
        caption.maximize_tooltip = tr(u8"caption.maximize");
        caption.close_tooltip = tr(u8"help.close");
        return caption;
    }

    float add_app_caption(luil::root_element& root, const app_state& state, const float width, const float scale)
    {
        auto config { make_app_caption() };
        const float height { luil::caption_element::height_for(config) * scale };
        auto icon { make_caption_icon(config, height, scale) };
        std::unique_ptr<luil::ui_element> title {};
        std::unique_ptr<luil::ui_element> shield {};
        if (icon != nullptr)
        {
            // 창 제목은 Windows에 그대로 남긴다. 화면에서는 그림 너비만큼 띄우고
            // 작업 영역 이름의 말줄임과 창 단추 배치는 luil에 맡긴다.
            const auto& metrics { config.metrics };
            const float gap { static_cast<float>(metrics.title_icon_gap) };
            const float left { (icon->bounds().x + icon->bounds().width) / scale + gap };
            const float title_height { static_cast<float>(metrics.height) * 0.8f };
            const float title_width { app_title_width(title_height) };
            title = make_app_title(u8"caption-title", title_surface::caption);
            title->arrange({ { left * scale, (height - title_height * scale) * 0.5f, title_width * scale, title_height * scale }, scale });
            config.metrics.title_left_padding = static_cast<int>(std::ceil(left + title_width + gap));
            config.title.clear();
        }
        if (state.is_elevated)
        {
            // 방패는 창 끌기를 가로채지 않는 장식이다. 관리자 표시는 제목에 넣어 보조 기술도 읽고
            // 작업 영역 이름이 길어도 이름의 뒤쪽부터 줄어들도록 한다.
            if (title != nullptr)
            {
                shield = std::make_unique<glyph_mark>(u8"caption-shield", luil::codicons::icon_shield, static_cast<float>(shield_size)
                    , [](const luil::ui_color_palette& palette, luil::color_theme) { return palette.caption.foreground; }
                );
                const float left { static_cast<float>(config.metrics.title_left_padding) * scale };
                shield->arrange({ { left, 0.0f, static_cast<float>(shield_size) * scale, height }, scale });
                config.metrics.title_left_padding += shield_size + shield_gap;
                config.title = tr(u8"caption.administrator");
            }
            else
            {
                config.application_icon = luil::codicons::icon_shield;
                config.title += tr(u8"app.admin_suffix");
            }
        }
        if (state.workspace_name.empty() == false)
        {
            if (config.title.empty() == false)
                config.title += u8" ";
            config.title += u8"— " + state.workspace_name;
        }

        auto caption { std::make_unique<luil::caption_element>(std::move(config)) };
        caption->arrange({ { 0.0f, 0.0f, width, height }, scale });
        root.add(std::move(caption));
        root.add(std::move(icon));
        root.add(std::move(title));
        root.add(std::move(shield));
        return height;
    }
}
