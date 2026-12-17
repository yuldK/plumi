#include "platform/win32/win32_locale.h"

#include "infrastructure/json_text_catalog.h"
#include "platform/win32/resources/resource_ids.h"

#include "luil/text/string_table.h"

#include <windows.h>

#include <array>
#include <optional>
#include <string>
#include <utility>

namespace wsc {
    ui_language system_ui_language() noexcept
    {
        return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_KOREAN ? ui_language::korean : ui_language::english;
    }

    std::string_view locale_resource(const ui_language language) noexcept
    {
        const int id { language == ui_language::english ? IDR_LOCALE_EN : IDR_LOCALE_KO };
        const HMODULE module { GetModuleHandleW(nullptr) };
        const HRSRC resource { FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA) };
        if (resource == nullptr)
            return {};
        const HGLOBAL data { LoadResource(module, resource) };
        const auto* const bytes { data == nullptr ? nullptr : static_cast<const char*>(LockResource(data)) };
        if (bytes == nullptr)
            return {};
        return { bytes, SizeofResource(module, resource) };
    }

    void install_ui_language(const ui_language language)
    {
        text_catalog base { parse_text_catalog_json(locale_resource(ui_language::korean), ui_language::korean).catalog };
        std::optional<text_catalog> active {};
        if (language == ui_language::english)
            active = parse_text_catalog_json(locale_resource(language), language).catalog;
        install_text_catalogs(std::move(base), std::move(active));

        // 키 컬러 이름과 기본 컨트롤 문구도 앱에서 고른 언어로 읽는다.
        const std::array languages { std::u8string { language == ui_language::english ? u8"en" : u8"ko" } };
        luil::set_text_languages(languages);
    }
}
