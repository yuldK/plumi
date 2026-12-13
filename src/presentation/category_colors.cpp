#include "presentation/category_colors.h"

#include <cstdint>

namespace wsc {
    namespace {
        // 시안은 알파를 16진수 두 자리로 적었다. 그 값을 그대로 옮겨 시안과 같은 색이 나오게 한다.
        [[nodiscard]] constexpr float alpha_of(const std::uint8_t value) noexcept
        {
            return static_cast<float>(value) / 255.0f;
        }

        // 의존성은 팔레트에 역할이 없다. luil 키 컬러 카탈로그의 blue를 테마별로 고정한다 —
        // 사용자가 키 컬러를 바꿔도 분류 색이 흔들리지 않아야 한다.
        constexpr luil::ui_color dependency_dark { luil::make_ui_color(0x3f, 0x7e, 0xbb) };
        constexpr luil::ui_color dependency_dark_border { luil::make_ui_color(0x6f, 0xa3, 0xd6) };
        constexpr luil::ui_color dependency_light { luil::make_ui_color(0x00, 0x62, 0xab) };
        // 다크의 확실 배지 글자·등급 글자다(error_accent보다 밝아 어두운 바탕에서 읽힌다).
        constexpr luil::ui_color certain_text_dark { luil::make_ui_color(0xf1, 0xa7, 0xad) };

        [[nodiscard]] category_paint high_contrast_colors(const display_class value, const luil::ui_color_palette& palette)
        {
            // 고대비는 시스템 색 몇 개뿐이다. 색으로 가르지 못하므로 채움은 비우고 테·무늬(형태 단서)가 말한다.
            switch (value)
            {
            case display_class::certain:
            case display_class::candidate:
            case display_class::dependency:
                return { .fill = 0, .border = palette.accent };
            case display_class::review:
                return { .fill = 0, .border = palette.accent, .stripe = palette.secondary_foreground };
            case display_class::protected_:
                return { .fill = 0, .border = palette.secondary_foreground, .dashed_border = true };
            case display_class::other:
                break;
            }
            return { .fill = 0, .border = palette.divider };
        }
    }

    category_paint category_colors(const display_class value, const luil::color_theme theme, const luil::ui_color_palette& palette, const bool inner)
    {
        if (theme == luil::color_theme::high_contrast)
            return high_contrast_colors(value, palette);

        const bool dark { theme == luil::color_theme::dark };
        switch (value)
        {
        case display_class::certain:
            if (inner)
            {
                return dark
                    ? category_paint { .fill = luil::with_alpha(palette.error_accent, alpha_of(0x3d)), .border = luil::with_alpha(palette.error_accent, alpha_of(0x80)) }
                    : category_paint { .fill = luil::with_alpha(palette.error_accent, alpha_of(0x12)), .border = luil::with_alpha(palette.error_accent, alpha_of(0x8c)) };
            }
            return dark
                ? category_paint { .fill = luil::with_alpha(palette.error_accent, alpha_of(0x61)), .border = luil::with_alpha(palette.error_accent, alpha_of(0xe6)) }
                : category_paint { .fill = luil::with_alpha(palette.error_accent, alpha_of(0x24)), .border = palette.error_accent };
        case display_class::candidate:
            if (inner)
            {
                return dark
                    ? category_paint { .fill = luil::with_alpha(palette.warning_accent, alpha_of(0x38)), .border = luil::with_alpha(palette.warning_accent, alpha_of(0x8c)) }
                    : category_paint { .fill = luil::with_alpha(palette.warning_accent, alpha_of(0x12)), .border = luil::with_alpha(palette.warning_accent, alpha_of(0x8c)) };
            }
            return { .fill = luil::with_alpha(palette.warning_accent, alpha_of(dark ? 0x59 : 0x24)), .border = palette.warning_accent };
        case display_class::review:
            return dark
                ? category_paint { .fill = luil::with_alpha(palette.warning_accent, alpha_of(0x2e)), .border = luil::with_alpha(palette.warning_accent, alpha_of(0x99)), .stripe = luil::with_alpha(palette.warning_accent, alpha_of(0x14)) }
                : category_paint { .fill = luil::with_alpha(palette.warning_accent, alpha_of(0x2e)), .border = luil::with_alpha(palette.warning_accent, alpha_of(0xb3)), .stripe = luil::with_alpha(palette.warning_accent, alpha_of(0x10)) };
        case display_class::dependency:
            if (inner)
            {
                return dark
                    ? category_paint { .fill = luil::with_alpha(dependency_dark, alpha_of(0x4d)), .border = luil::with_alpha(dependency_dark_border, alpha_of(0x99)) }
                    : category_paint { .fill = luil::with_alpha(dependency_light, alpha_of(0x12)), .border = luil::with_alpha(dependency_light, alpha_of(0x8c)) };
            }
            return dark
                ? category_paint { .fill = luil::with_alpha(dependency_dark, alpha_of(0x80)), .border = dependency_dark_border }
                : category_paint { .fill = luil::with_alpha(dependency_light, alpha_of(0x24)), .border = dependency_light };
        case display_class::protected_:
            return {
                .fill = luil::with_alpha(palette.primary_foreground, alpha_of(dark ? 0x0a : 0x08))
                , .border = luil::with_alpha(palette.primary_foreground, alpha_of(dark ? 0x4d : 0x80))
                , .dashed_border = true
            };
        case display_class::other:
            break;
        }
        return {
            .fill = luil::with_alpha(palette.primary_foreground, alpha_of(dark ? 0x1a : 0x0f))
            , .border = luil::with_alpha(palette.primary_foreground, alpha_of(dark ? 0x1f : 0x29))
        };
    }

    luil::ui_color category_accent(const display_class value, const luil::color_theme theme, const luil::ui_color_palette& palette)
    {
        if (theme == luil::color_theme::high_contrast)
            return value == display_class::other ? palette.divider : palette.primary_foreground;

        const bool dark { theme == luil::color_theme::dark };
        switch (value)
        {
        case display_class::certain:
            return dark ? luil::with_alpha(palette.error_accent, alpha_of(0xe6)) : palette.error_accent;
        case display_class::candidate:
        case display_class::review:
            return palette.warning_accent;
        case display_class::dependency:
            return dark ? dependency_dark_border : dependency_light;
        case display_class::protected_:
            return luil::with_alpha(palette.primary_foreground, alpha_of(dark ? 0x4d : 0x80));
        case display_class::other:
            break;
        }
        return luil::with_alpha(palette.primary_foreground, alpha_of(0x40));
    }

    luil::ui_color grade_color(const confidence value, const luil::color_theme theme, const luil::ui_color_palette& palette)
    {
        // 보호(P)는 꺼진 것이 아니라 지키는 것이다. 꺼진 글자색(disabled)이 아니라 보조 글자색으로 읽히게 둔다(design.md 표).
        if (theme == luil::color_theme::high_contrast)
            return value == confidence::protected_ ? palette.secondary_foreground : palette.primary_foreground;

        switch (value)
        {
        case confidence::certain:
            return theme == luil::color_theme::dark ? certain_text_dark : palette.error_accent;
        case confidence::high:
            return palette.warning_accent;
        case confidence::medium:
        case confidence::needs_ai:
            return palette.secondary_foreground;
        case confidence::protected_:
            return palette.secondary_foreground;
        }
        return palette.secondary_foreground;
    }

    luil::ui_color cost_color(const regen_cost value, const luil::ui_color_palette& palette)
    {
        return value == regen_cost::r2_redownload ? palette.warning_accent : palette.secondary_foreground;
    }

    luil::ui_color certain_badge_background(const luil::color_theme theme, const luil::ui_color_palette& palette)
    {
        if (theme == luil::color_theme::high_contrast)
            return palette.input_background;
        return luil::with_alpha(palette.error_accent, alpha_of(theme == luil::color_theme::dark ? 0x33 : 0x1f));
    }

    luil::ui_color certain_badge_foreground(const luil::color_theme theme, const luil::ui_color_palette& palette)
    {
        if (theme == luil::color_theme::high_contrast)
            return palette.primary_foreground;
        return theme == luil::color_theme::dark ? certain_text_dark : palette.error_accent;
    }
}
