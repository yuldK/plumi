#pragma once

#include "domain/text_catalog.h"

namespace wsc {
    [[nodiscard]] ui_language system_ui_language() noexcept;
    [[nodiscard]] std::string_view locale_resource(ui_language language) noexcept;
    void install_ui_language(ui_language language);
}
