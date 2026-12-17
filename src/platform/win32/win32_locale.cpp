#include "platform/win32/win32_locale.h"

#include "infrastructure/json_text_catalog.h"
#include "platform/win32/resources/resource_ids.h"

#include <windows.h>

#include <optional>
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
    }
}
