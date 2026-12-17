#include "test_support.h"

#include "domain/text_catalog.h"
#include "infrastructure/json_text_catalog.h"
#include "platform/win32/win32_locale.h"

#include "luil/theme/ui_theme.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace wsc {
    WSC_TEST("locale: embedded translations have the same keys and named arguments")
    {
        const auto ko { parse_text_catalog_json(locale_resource(ui_language::korean), ui_language::korean) };
        const auto en { parse_text_catalog_json(locale_resource(ui_language::english), ui_language::english) };
        WSC_CHECK(ko.problems.empty());
        WSC_CHECK(en.problems.empty());
        WSC_CHECK(!ko.catalog.entries.empty());
        WSC_CHECK_EQ(ko.catalog.entries.size(), en.catalog.entries.size());
        for (const auto& [key, pattern] : ko.catalog.entries)
        {
            const auto* translation { en.catalog.find(key) };
            const auto names { text_placeholders(pattern) };
            if (translation == nullptr || translation->empty() || pattern.empty() || !names || names != text_placeholders(*translation))
                test::report_failure(__FILE__, __LINE__, std::string(key.begin(), key.end()));
        }
    }

    WSC_TEST("locale: source keys and embedded catalog entries match")
    {
        const auto ko { parse_text_catalog_json(locale_resource(ui_language::korean), ui_language::korean) };
        std::set<std::u8string, std::less<>> keys {};
        for (const auto& file : std::filesystem::recursive_directory_iterator { WSC_SOURCE_DIR })
        {
            if (file.path().extension() != ".cpp" && file.path().extension() != ".h")
                continue;
            std::ifstream stream { file.path(), std::ios::binary };
            WSC_CHECK(stream.good());
            const std::string source { std::istreambuf_iterator<char> { stream }, std::istreambuf_iterator<char> {} };
            for (const std::string_view prefix : { "tr(u8\"", "tr_narrow(u8\"" })
            {
                std::size_t offset { 0 };
                while ((offset = source.find(prefix, offset)) != std::string::npos)
                {
                    offset += prefix.size();
                    const auto end { source.find('"', offset) };
                    if (end == std::string::npos)
                    {
                        test::report_failure(__FILE__, __LINE__, "unterminated translation key");
                        break;
                    }
                    const std::u8string key { source.begin() + offset, source.begin() + end };
                    keys.insert(key);
                    if (!ko.catalog.find(key))
                        test::report_failure(__FILE__, __LINE__, "missing key: " + source.substr(offset, end - offset));
                }
            }
        }
        for (const auto& [key, pattern] : ko.catalog.entries)
            if (!keys.contains(key))
                test::report_failure(__FILE__, __LINE__, "unused key: " + std::string(key.begin(), key.end()));
    }

    WSC_TEST("locale: language preference overrides the system and formats Korean particles")
    {
        WSC_CHECK(resolve_ui_language(language_preference::system, ui_language::english) == ui_language::english);
        WSC_CHECK(resolve_ui_language(language_preference::korean, ui_language::english) == ui_language::korean);
        WSC_CHECK(resolve_ui_language(language_preference::english, ui_language::korean) == ui_language::english);
        WSC_CHECK(!parse_language_preference(u8"unknown"));
        const std::array args { text_argument { u8"folder", u8"폴더" }, text_argument { u8"file", u8"파일" } };
        WSC_CHECK_EQ(u8"파일을 폴더로", format_text(u8"{file|을/를} {folder|으로/로}", args));
        WSC_CHECK_EQ(u8"폴더를 파일로", format_text(u8"{folder|을/를} {file|으로/로}", args));
        WSC_CHECK(tr(u8"app.description").find(u8"C++") == std::u8string::npos);
        WSC_CHECK_EQ(active_ui_language() == ui_language::english ? u8"Language" : u8"언어", tr(u8"settings.language"));
        WSC_CHECK_EQ(active_ui_language() == ui_language::english ? u8"Blue" : u8"블루", luil::accent_label(luil::accent_for(u8"blue")));
    }
}
