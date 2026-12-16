#include "presentation/ui/app_icon.h"

#include "presentation/element_kinds.h"

#include "luil/ui/image_decode.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

// luil의 embed_binary.cmake가 만드는 바이트 배열이다.
extern const std::uint8_t wsc_app_icon_svg[];
extern const std::size_t wsc_app_icon_svg_size;

namespace wsc {
    const luil::ui_image& app_icon()
    {
        // 창을 만들 때 한 번 읽고 이후 프레임에서는 같은 벡터 그림을 공유한다.
        static const luil::ui_image image { []
            {
                luil::image_decode_error error {};
                return luil::decode_svg_bytes(std::span { wsc_app_icon_svg, wsc_app_icon_svg_size }, error);
            }()
        };
        return image;
    }

    std::unique_ptr<luil::ui_element> make_app_icon(std::u8string owner)
    {
        return std::make_unique<luil::image_element>(luil::ui_element_id { kind_mark, std::move(owner) }
            , luil::image_config { .image = app_icon() }
        );
    }
}
