#include "presentation/ui/app_icon.h"

#include "presentation/element_kinds.h"

#include "luil/theme/ui_theme.h"
#include "luil/ui/image_decode.h"
#include "luil/ui/label_element.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

// luil의 embed_binary.cmake가 만드는 바이트 배열이다.
extern const std::uint8_t plumi_svg[];
extern const std::size_t plumi_svg_size;
extern const std::uint8_t plumi_title_svg[];
extern const std::size_t plumi_title_svg_size;
extern const std::uint8_t plumi_title_dark_svg[];
extern const std::size_t plumi_title_dark_svg_size;

namespace wsc {
    namespace {
        [[nodiscard]] luil::ui_image read_svg(const std::span<const std::uint8_t> bytes)
        {
            luil::image_decode_error error {};
            return luil::decode_svg_bytes(bytes, error);
        }

        struct title_images
        {
            luil::ui_image light { read_svg({ plumi_title_svg, plumi_title_svg_size }) };
            luil::ui_image dark { read_svg({ plumi_title_dark_svg, plumi_title_dark_svg_size }) };

            [[nodiscard]] bool valid() const noexcept
            {
                return light.valid() && dark.valid();
            }
        };

        [[nodiscard]] const title_images& titles()
        {
            static const title_images images {};
            return images;
        }

        // 시스템 테마를 따를 때는 트리를 지은 뒤에도 바탕색이 바뀐다. 그리는 시점에 고른다.
        class app_title_element final : public luil::ui_element
        {
        public:
            app_title_element(std::u8string owner, const title_surface surface)
                : ui_element { luil::ui_element_id { kind_mark, std::move(owner) } }
                , surface_ { surface }
            {
                set_hit_opaque(false);
            }

            void arrange(const luil::arrange_context& context) override
            {
                set_bounds(context.slot);
                light_.arrange(context);
                dark_.arrange(context);
            }

            void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override
            {
                luil::ui_color background { context.palette.window_background };
                if (surface_ == title_surface::caption)
                    background = context.palette.caption.background;
                else if (surface_ == title_surface::dialog)
                    background = context.palette.surface_background;
                const auto& title { luil::is_dark_background(background) ? dark_ : light_ };
                title.draw(context, interaction);
            }

            [[nodiscard]] luil::access_info accessibility() const override
            {
                return { .role = luil::access_role::image, .name = app_name };
            }

        private:
            title_surface surface_;
            luil::image_element light_ { {}, luil::image_config { .image = titles().light } };
            luil::image_element dark_ { {}, luil::image_config { .image = titles().dark } };
        };
    }

    const luil::ui_image& app_icon()
    {
        static const luil::ui_image image { read_svg({ plumi_svg, plumi_svg_size }) };
        return image;
    }

    std::unique_ptr<luil::ui_element> make_app_icon(std::u8string owner)
    {
        return std::make_unique<luil::image_element>(luil::ui_element_id { kind_mark, std::move(owner) }
            , luil::image_config { .image = app_icon() }
        );
    }

    float app_title_width(const float height)
    {
        const auto& images { titles() };
        if (images.valid() == false)
            return 60.0f;
        return height * static_cast<float>(images.light.width()) / static_cast<float>(images.light.height());
    }

    std::unique_ptr<luil::ui_element> make_app_title(std::u8string owner, const title_surface surface)
    {
        if (titles().valid())
            return std::make_unique<app_title_element>(std::move(owner), surface);
        // 한쪽 그림이 손상돼도 어느 테마에서나 앱 이름은 남긴다.
        return std::make_unique<luil::label_element>(luil::ui_element_id { kind_label, std::move(owner) }
            , luil::label_config { .text = app_name, .font_size = 14.0f, .weight = luil::font_weight::semibold, .color = luil::label_color_role::primary }
        );
    }
}
