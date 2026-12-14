#include "infrastructure/win32/settings_store.h"

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <knownfolders.h>

#include "luil/app/platform_services.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace wsc {
    namespace {
        // ordered_json은 키를 넣은 순서대로 쓴다. 구조체 순서 그대로 남아 사람이 손으로 열어 보기 쉽다.
        using json = nlohmann::ordered_json;

        constexpr int settings_format_version { 1 };

        // 설정 파일이 이보다 크면 사람이 쓴 설정이 아니다. 통째로 읽어 메모리를 쓰지 않고 깨진 파일로 본다.
        constexpr std::uint64_t settings_size_limit { 16ull * 1024ull * 1024ull };

        // 깨진 설정을 옮길 이름의 끝 번호다(.bad, .bad.1 … .bad.99). 모두 차 있으면 옮기지 않는다.
        constexpr int bad_backup_limit { 99 };

        template <typename value_type>
        struct enum_name
        {
            value_type value {};
            std::string_view name {};
        };

        constexpr enum_name<theme_choice> theme_names[] {
            { theme_choice::system, "system" }
            , { theme_choice::light, "light" }
            , { theme_choice::dark, "dark" }
        };

        constexpr enum_name<size_basis> basis_names[] {
            { size_basis::allocated, "allocated" }
            , { size_basis::logical, "logical" }
        };

        constexpr enum_name<open_mode> open_mode_names[] {
            { open_mode::workspace, "workspace" }
            , { open_mode::folder_of_workspaces, "folder_of_workspaces" }
        };

        constexpr enum_name<user_match_kind> match_kind_names[] {
            { user_match_kind::folder_name, "folder_name" }
            , { user_match_kind::file_name, "file_name" }
            , { user_match_kind::relative_path, "relative_path" }
            , { user_match_kind::contains_file, "contains_file" }
        };

        // 저장은 값을 좁히지 않고 그대로 왕복한다. 사용자 조건이 받을 수 있는 등급·비용으로 좁히는 것은 분류기 몫이다.
        constexpr enum_name<confidence> confidence_names[] {
            { confidence::certain, "certain" }
            , { confidence::high, "high" }
            , { confidence::medium, "medium" }
            , { confidence::needs_ai, "needs_ai" }
            , { confidence::protected_, "protected" }
        };

        constexpr enum_name<regen_cost> regen_cost_names[] {
            { regen_cost::r0_instant, "r0_instant" }
            , { regen_cost::r1_rebuild, "r1_rebuild" }
            , { regen_cost::r2_redownload, "r2_redownload" }
            , { regen_cost::r3_irreplaceable, "r3_irreplaceable" }
        };

        constexpr enum_name<artifact_category> category_names[] {
            { artifact_category::build_tree, "build_tree" }
            , { artifact_category::intermediate, "intermediate" }
            , { artifact_category::final_output, "final_output" }
            , { artifact_category::install_output, "install_output" }
            , { artifact_category::ide_cache, "ide_cache" }
            , { artifact_category::dependency_cache, "dependency_cache" }
            , { artifact_category::generated_source, "generated_source" }
            , { artifact_category::test_output, "test_output" }
            , { artifact_category::package, "package" }
            , { artifact_category::user_settings, "user_settings" }
            , { artifact_category::source, "source" }
            , { artifact_category::container, "container" }
            , { artifact_category::boundary, "boundary" }
            , { artifact_category::link, "link" }
            , { artifact_category::unknown, "unknown" }
        };

        // 표에 없는 값(새 enum 값을 더하고 표를 잊은 경우)은 키를 쓰지 않는다. 다른 이름으로 바꿔 쓰면
        // 모르는 등급이 "certain"으로 저장되는 식으로 뜻이 뒤집힐 수 있고, 키가 없으면 다시 읽을 때 기본값이 된다.
        template <typename value_type, std::size_t count>
        void put_enum(json& output, const char* const key, const enum_name<value_type> (&names)[count], const value_type value)
        {
            for (const enum_name<value_type>& item : names)
            {
                if (item.value == value)
                {
                    output[key] = std::string { item.name };
                    return;
                }
            }
        }

        std::wstring environment_value(const wchar_t* const name)
        {
            const DWORD length { GetEnvironmentVariableW(name, nullptr, 0) };
            if (length == 0)
                return {};

            std::wstring value(length, L'\0');
            const DWORD written { GetEnvironmentVariableW(name, value.data(), length) };
            if (written == 0
                || written >= length)
                return {};
            value.resize(written);
            return value;
        }

        std::wstring local_app_data()
        {
            PWSTR folder { nullptr };
            std::wstring value {};
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &folder)))
                value = folder;
            CoTaskMemFree(folder);
            return value;
        }

        [[nodiscard]] std::u8string to_utf8(const std::wstring_view text)
        {
            if (text.empty())
                return {};

            const int text_length { static_cast<int>(text.size()) };
            const int size { WideCharToMultiByte(CP_UTF8, 0, text.data(), text_length, nullptr, 0, nullptr, nullptr) };
            if (size <= 0)
                return {};

            std::u8string result(static_cast<std::size_t>(size), u8'\0');
            WideCharToMultiByte(CP_UTF8, 0, text.data(), text_length, reinterpret_cast<char*>(result.data()), size, nullptr, nullptr);
            return result;
        }

        // nlohmann은 std::u8string을 숫자 배열로 직렬화한다. 바이트를 그대로 std::string으로 옮겨 글자로 남긴다.
        [[nodiscard]] std::string plain(const std::u8string_view text)
        {
            return std::string { text.begin(), text.end() };
        }

        [[nodiscard]] std::u8string utf8(const std::string_view text)
        {
            return std::u8string { text.begin(), text.end() };
        }

        [[nodiscard]] std::u8string with_code(const std::u8string_view text, const DWORD code)
        {
            char buffer[32] {};
            std::snprintf(buffer, sizeof(buffer), " (오류 %lu)", static_cast<unsigned long>(code));
            return std::u8string { text } + utf8(buffer);
        }

        void set_error(std::u8string* const error, std::u8string text)
        {
            if (error != nullptr)
                *error = std::move(text);
        }

        // ---- 쓰기 ----

        [[nodiscard]] json strings_to_json(const std::vector<std::u8string>& values)
        {
            json output = json::array();
            for (const std::u8string& value : values)
                output.push_back(plain(value));
            return output;
        }

        [[nodiscard]] json recent_to_json(const recent_workspace& recent)
        {
            json output = json::object();
            output["path"] = plain(recent.path);
            put_enum(output, "mode", open_mode_names, recent.mode);
            output["last_opened"] = recent.last_opened;
            output["total_bytes"] = recent.total_bytes;
            output["artifact_bytes"] = recent.artifact_bytes;
            output["workspace_count"] = recent.workspace_count;
            output["pinned"] = recent.pinned;
            return output;
        }

        [[nodiscard]] json rule_to_json(const user_artifact_rule& rule)
        {
            json output = json::object();
            output["id"] = plain(rule.id);
            output["name"] = plain(rule.name);
            output["enabled"] = rule.enabled;
            put_enum(output, "kind", match_kind_names, rule.kind);
            output["pattern"] = plain(rule.pattern);
            put_enum(output, "category", category_names, rule.category);
            put_enum(output, "grade", confidence_names, rule.grade);
            put_enum(output, "cost", regen_cost_names, rule.cost);
            output["default_checked"] = rule.default_checked;
            output["workspace"] = plain(rule.workspace);
            return output;
        }

        [[nodiscard]] json exclusion_to_json(const user_exclusion& exclusion)
        {
            json output = json::object();
            output["id"] = plain(exclusion.id);
            output["enabled"] = exclusion.enabled;
            put_enum(output, "kind", match_kind_names, exclusion.kind);
            output["pattern"] = plain(exclusion.pattern);
            output["workspace"] = plain(exclusion.workspace);
            output["note"] = plain(exclusion.note);
            // 묶인 루트 예외만 적는다. 없는 키는 옛 판과 같은 뜻(묶이지 않음)이다.
            if (exclusion.locked_base.empty() == false)
                output["locked_base"] = plain(exclusion.locked_base);
            return output;
        }

        [[nodiscard]] json to_json(const saved_settings& settings)
        {
            json window = json::object();
            window["valid"] = settings.window.valid;
            window["x"] = settings.window.x;
            window["y"] = settings.window.y;
            window["width"] = settings.window.width;
            window["height"] = settings.window.height;
            window["maximized"] = settings.window.maximized;

            json recents = json::array();
            for (const recent_workspace& recent : settings.recents)
                recents.push_back(recent_to_json(recent));

            json rules = json::array();
            for (const user_artifact_rule& rule : settings.user_rules.rules)
                rules.push_back(rule_to_json(rule));

            json exclusions = json::array();
            for (const user_exclusion& exclusion : settings.user_rules.exclusions)
                exclusions.push_back(exclusion_to_json(exclusion));

            json user_rules = json::object();
            user_rules["rules"] = std::move(rules);
            user_rules["exclusions"] = std::move(exclusions);
            user_rules["disabled_rules"] = strings_to_json(settings.user_rules.disabled_rules);

            json output = json::object();
            output["version"] = settings_format_version;
            put_enum(output, "theme", theme_names, settings.theme);
            put_enum(output, "basis", basis_names, settings.basis);
            output["check_medium_by_default"] = settings.check_medium_by_default;
            output["check_redownload_by_default"] = settings.check_redownload_by_default;
            output["hide_protected_rows"] = settings.hide_protected_rows;
            output["rescan_after_delete"] = settings.rescan_after_delete;
            output["panel_width"] = settings.panel_width;
            output["panel_visible"] = settings.panel_visible;
            output["sidebar_visible"] = settings.sidebar_visible;
            output["sidebar_width"] = settings.sidebar_width;
            output["sort_column"] = plain(settings.sort_column);
            output["sort_descending"] = settings.sort_descending;
            json columns = json::array();
            for (const saved_table_column& column : settings.table_columns)
            {
                json item = json::object();
                item["key"] = plain(column.key);
                item["width"] = column.width;
                item["hidden"] = column.hidden;
                columns.push_back(std::move(item));
            }
            output["table_columns"] = std::move(columns);
            output["window"] = std::move(window);
            output["last_browse_folder"] = plain(settings.last_browse_folder);
            output["recents"] = std::move(recents);
            output["user_rules"] = std::move(user_rules);
            // 표시가 있을 때만 쓴다. 이름을 모르는 표시(빈 글)도 키를 남겨야 다음 실행이 경고를 이어 간다.
            if (settings.unreviewed_bad_file.has_value())
                output["unreviewed_bad_file"] = plain(*settings.unreviewed_bad_file);
            return output;
        }

        // ---- 읽기 ----
        // 읽기는 키 하나씩 따로 본다. 없거나 타입·값이 틀린 키는 대상 필드를 건드리지 않아 기본값이 남는다.
        // get<T>()는 타입이 틀리면 던지므로 is_*로 먼저 확인한 값만 꺼낸다.

        [[nodiscard]] const json* member(const json& object, const char* const key)
        {
            if (!object.is_object())
                return nullptr;

            const auto found { object.find(key) };
            return found == object.end() ? nullptr : &*found;
        }

        void read_bool(const json& object, const char* const key, bool& target)
        {
            if (const json* const value { member(object, key) }; value != nullptr && value->is_boolean())
                target = value->get<bool>();
        }

        void read_string(const json& object, const char* const key, std::u8string& target)
        {
            if (const json* const value { member(object, key) }; value != nullptr && value->is_string())
                target = utf8(value->get_ref<const std::string&>());
        }

        // 0 이하·무한대 폭은 화면을 그릴 수 없다. 폭의 위아래 한도는 창 크기를 아는 화면 쪽이 맞춘다.
        void read_width(const json& object, const char* const key, float& target)
        {
            const json* const width { member(object, key) };
            if (width == nullptr
                || !width->is_number())
                return;

            const double value { width->get<double>() };
            if (std::isfinite(value)
                && value > 0.0
                && value <= static_cast<double>(std::numeric_limits<float>::max()))
                target = static_cast<float>(value);
        }

        template <typename integer_type>
        void read_integer(const json& object, const char* const key, integer_type& target)
        {
            const json* const value { member(object, key) };
            if (value == nullptr
                || !value->is_number_integer())
                return;

            // 범위를 넘는 값(음수 크기, int32를 넘는 창 좌표)은 잘라 쓰지 않고 틀린 값으로 본다.
            if (value->is_number_unsigned())
            {
                const std::uint64_t number { value->get<std::uint64_t>() };
                if (number <= static_cast<std::uint64_t>(std::numeric_limits<integer_type>::max()))
                    target = static_cast<integer_type>(number);
                return;
            }

            const std::int64_t number { value->get<std::int64_t>() };
            if constexpr (std::is_unsigned_v<integer_type>)
            {
                if (number >= 0)
                    target = static_cast<integer_type>(number);
            }
            else
            {
                if (number >= static_cast<std::int64_t>(std::numeric_limits<integer_type>::min())
                    && number <= static_cast<std::int64_t>(std::numeric_limits<integer_type>::max()))
                    target = static_cast<integer_type>(number);
            }
        }

        template <typename value_type, std::size_t count>
        void read_enum(const json& object, const char* const key, const enum_name<value_type> (&names)[count], value_type& target)
        {
            const json* const value { member(object, key) };
            if (value == nullptr
                || !value->is_string())
                return;

            const std::string& text { value->get_ref<const std::string&>() };
            for (const enum_name<value_type>& item : names)
            {
                if (item.name == text)
                {
                    target = item.value;
                    return;
                }
            }
        }

        // 배열이 아니면 빈 목록이다. 문자열이 아닌 원소는 그 원소만 건너뛴다.
        [[nodiscard]] std::vector<std::u8string> read_strings(const json& object, const char* const key)
        {
            std::vector<std::u8string> output {};
            const json* const value { member(object, key) };
            if (value == nullptr
                || !value->is_array())
                return output;

            for (const json& item : *value)
            {
                if (item.is_string())
                    output.push_back(utf8(item.get_ref<const std::string&>()));
            }
            return output;
        }

        [[nodiscard]] recent_workspace recent_from_json(const json& object)
        {
            recent_workspace recent {};
            read_string(object, "path", recent.path);
            read_enum(object, "mode", open_mode_names, recent.mode);
            read_integer(object, "last_opened", recent.last_opened);
            read_integer(object, "total_bytes", recent.total_bytes);
            read_integer(object, "artifact_bytes", recent.artifact_bytes);
            read_integer(object, "workspace_count", recent.workspace_count);
            read_bool(object, "pinned", recent.pinned);
            return recent;
        }

        [[nodiscard]] user_artifact_rule rule_from_json(const json& object)
        {
            user_artifact_rule rule {};
            read_string(object, "id", rule.id);
            read_string(object, "name", rule.name);
            read_bool(object, "enabled", rule.enabled);
            read_enum(object, "kind", match_kind_names, rule.kind);
            read_string(object, "pattern", rule.pattern);
            read_enum(object, "category", category_names, rule.category);
            read_enum(object, "grade", confidence_names, rule.grade);
            read_enum(object, "cost", regen_cost_names, rule.cost);
            read_bool(object, "default_checked", rule.default_checked);
            read_string(object, "workspace", rule.workspace);
            return rule;
        }

        [[nodiscard]] user_exclusion exclusion_from_json(const json& object)
        {
            user_exclusion exclusion {};
            read_string(object, "id", exclusion.id);
            read_bool(object, "enabled", exclusion.enabled);
            read_enum(object, "kind", match_kind_names, exclusion.kind);
            read_string(object, "pattern", exclusion.pattern);
            read_string(object, "workspace", exclusion.workspace);
            read_string(object, "note", exclusion.note);
            read_string(object, "locked_base", exclusion.locked_base);
            // 묶인 루트 예외는 범위가 기준 폴더다. 손으로 고친 파일이 범위를 비우거나 바꿔도 보호가 풀리지 않게 기준 폴더로 둔다.
            //  - 기준 폴더는 절대 경로다. 아니면(손으로 고친 쓰레기 값) 묶임 표시를 버리고 범위를 그대로 둔다 — 덮으면 범위가 어디에도
            //    맞지 않는 경로가 되어 그 예외가 아무것도 지키지 못한다(s3o 검토 A A4).
            if (exclusion.locked_base.empty() == false && std::filesystem::path { exclusion.locked_base }.is_absolute() == false)
                exclusion.locked_base.clear();
            if (exclusion.locked_base.empty() == false)
                exclusion.workspace = exclusion.locked_base;
            return exclusion;
        }

        void read_user_rules(const json& object, user_rule_set& target)
        {
            const json* const value { member(object, "user_rules") };
            if (value == nullptr
                || !value->is_object())
                return;

            // ID가 빈 조건·예외는 판정의 rule_id가 비고 화면에서 고를 수도 없어 건너뛴다.
            if (const json* const rules { member(*value, "rules") }; rules != nullptr && rules->is_array())
            {
                for (const json& item : *rules)
                {
                    if (!item.is_object())
                        continue;

                    user_artifact_rule rule { rule_from_json(item) };
                    if (!rule.id.empty())
                        target.rules.push_back(std::move(rule));
                }
            }

            if (const json* const exclusions { member(*value, "exclusions") }; exclusions != nullptr && exclusions->is_array())
            {
                for (const json& item : *exclusions)
                {
                    if (!item.is_object())
                        continue;

                    user_exclusion exclusion { exclusion_from_json(item) };
                    if (!exclusion.id.empty())
                        target.exclusions.push_back(std::move(exclusion));
                }
            }

            target.disabled_rules = read_strings(*value, "disabled_rules");
        }

        [[nodiscard]] saved_settings from_json(const json& object)
        {
            saved_settings settings {};
            read_enum(object, "theme", theme_names, settings.theme);
            read_enum(object, "basis", basis_names, settings.basis);
            read_bool(object, "check_medium_by_default", settings.check_medium_by_default);
            read_bool(object, "check_redownload_by_default", settings.check_redownload_by_default);
            read_bool(object, "hide_protected_rows", settings.hide_protected_rows);
            read_bool(object, "rescan_after_delete", settings.rescan_after_delete);

            read_width(object, "panel_width", settings.panel_width);
            read_bool(object, "panel_visible", settings.panel_visible);
            read_bool(object, "sidebar_visible", settings.sidebar_visible);
            read_width(object, "sidebar_width", settings.sidebar_width);
            read_string(object, "sort_column", settings.sort_column);
            read_bool(object, "sort_descending", settings.sort_descending);
            // 키가 빈 열은 가리킬 곳이 없어 건너뛴다. 폭은 패널 폭과 같은 규칙(read_width)으로 읽는다.
            if (const json* const columns { member(object, "table_columns") }; columns != nullptr && columns->is_array())
            {
                for (const json& item : *columns)
                {
                    if (!item.is_object())
                        continue;

                    saved_table_column column {};
                    read_string(item, "key", column.key);
                    read_width(item, "width", column.width);
                    read_bool(item, "hidden", column.hidden);
                    if (!column.key.empty())
                        settings.table_columns.push_back(std::move(column));
                }
            }

            if (const json* const window { member(object, "window") }; window != nullptr && window->is_object())
            {
                read_bool(*window, "valid", settings.window.valid);
                read_integer(*window, "x", settings.window.x);
                read_integer(*window, "y", settings.window.y);
                read_integer(*window, "width", settings.window.width);
                read_integer(*window, "height", settings.window.height);
                read_bool(*window, "maximized", settings.window.maximized);
            }

            read_string(object, "last_browse_folder", settings.last_browse_folder);

            // 경로가 빈 최근 항목은 열 곳이 없어 건너뛴다. 순서는 저장한 그대로 둔다(저장 전에 touch_recent가 맞춘다).
            if (const json* const recents { member(object, "recents") }; recents != nullptr && recents->is_array())
            {
                for (const json& item : *recents)
                {
                    if (!item.is_object())
                        continue;

                    recent_workspace recent { recent_from_json(item) };
                    if (!recent.path.empty())
                        settings.recents.push_back(std::move(recent));
                }
            }

            read_user_rules(object, settings.user_rules);

            // 깨진 설정을 옮긴 표시다. 다른 키와 달리 값이 틀려도 기본값(표시 없음)으로 떨어뜨리지 않는다 — 그러면 경고 없이 처음
            // 체크가 켜진다. 키가 있으면 표시가 있고, 문자열이 아니면 이름만 모른다(빈 글). 이름이 쓸 만한지는 화면 쪽이 본다.
            if (const json* const mark { member(object, "unreviewed_bad_file") }; mark != nullptr)
                settings.unreviewed_bad_file = mark->is_string() ? utf8(mark->get_ref<const std::string&>()) : std::u8string {};
            return settings;
        }

        enum class read_status : std::uint8_t
        {
            ok,
            not_found,
            failed,
            // 사람이 쓴 설정일 수 없는 크기다. 내용이 깨진 것과 같게 다룬다.
            too_large,
        };

        [[nodiscard]] read_status read_file(const std::wstring& path, std::string& contents, std::u8string& error)
        {
            const HANDLE file {
                CreateFileW(path.c_str()
                    , GENERIC_READ
                    , FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE
                    , nullptr
                    , OPEN_EXISTING
                    , FILE_ATTRIBUTE_NORMAL
                    , nullptr
                )
            };
            if (file == INVALID_HANDLE_VALUE)
            {
                const DWORD code { GetLastError() };
                if (code == ERROR_FILE_NOT_FOUND
                    || code == ERROR_PATH_NOT_FOUND)
                    return read_status::not_found;
                error = with_code(u8"설정 파일을 열지 못했습니다.", code);
                return read_status::failed;
            }

            read_status status { read_status::ok };
            LARGE_INTEGER size {};
            if (GetFileSizeEx(file, &size) == FALSE)
            {
                error = with_code(u8"설정 파일의 크기를 읽지 못했습니다.", GetLastError());
                status = read_status::failed;
            }
            else if (static_cast<std::uint64_t>(size.QuadPart) > settings_size_limit)
                status = read_status::too_large;
            else
            {
                contents.resize(static_cast<std::size_t>(size.QuadPart));
                std::size_t total { 0 };
                while (total < contents.size())
                {
                    DWORD read { 0 };
                    const DWORD chunk { static_cast<DWORD>(contents.size() - total) };
                    if (ReadFile(file, contents.data() + total, chunk, &read, nullptr) == FALSE)
                    {
                        error = with_code(u8"설정 파일을 읽지 못했습니다.", GetLastError());
                        status = read_status::failed;
                        break;
                    }
                    if (read == 0)
                        break;
                    total += read;
                }
                contents.resize(total);
            }
            CloseHandle(file);
            return status;
        }
    }

    std::wstring absolute_settings_path(const std::wstring_view path)
    {
        if (path.empty())
            return {};
        std::error_code error {};
        const std::filesystem::path absolute { std::filesystem::absolute(std::filesystem::path { path }, error) };
        if (error || absolute.empty())
            return std::wstring { path };
        return absolute.native();
    }

    std::wstring resolve_settings_path(const std::wstring_view override_path)
    {
        if (!override_path.empty())
            return absolute_settings_path(override_path);

        if (std::wstring from_environment { environment_value(L"WSC_SETTINGS_PATH") }; !from_environment.empty())
            return absolute_settings_path(from_environment);

        std::wstring base { local_app_data() };
        if (base.empty())
            return {};
        if (base.back() != L'\\')
            base.push_back(L'\\');
        return base + L"workspace-cleaner\\settings.json";
    }

    std::string settings_to_json(const saved_settings& settings)
    {
        // 깨진 UTF-8(짝 없는 서로게이트를 옮긴 경로 등)은 던지지 않고 U+FFFD로 바꾼다. 설정 한 칸 때문에 저장 전체를 잃지 않게 한다.
        std::string text { to_json(settings).dump(4, ' ', false, json::error_handler_t::replace) };
        text.push_back('\n');
        return text;
    }

    std::optional<saved_settings> settings_from_json(const std::string_view json_text, std::u8string* const error)
    {
        json document {};
        try
        {
            document = json::parse(json_text.begin(), json_text.end());
        }
        catch (const json::exception& exception)
        {
            set_error(error, u8"설정 파일이 올바른 JSON이 아닙니다: " + utf8(exception.what()));
            return std::nullopt;
        }

        if (!document.is_object())
        {
            set_error(error, u8"설정 파일의 최상위가 객체가 아닙니다.");
            return std::nullopt;
        }

        // version이 없거나 더 새로워도 아는 키는 읽는다. 키를 더하기만 하는 동안은 앞뒤 판이 서로의 파일을 읽을 수 있다.
        return from_json(document);
    }

    settings_load_result load_settings(const std::wstring& path)
    {
        settings_load_result result {};
        if (path.empty())
        {
            result.ok = false;
            result.error = u8"설정 파일 경로가 정해지지 않았습니다.";
            return result;
        }

        std::string contents {};
        std::u8string read_error {};
        const read_status status { read_file(path, contents, read_error) };
        if (status == read_status::not_found)
            return result;

        result.found = true;
        if (status == read_status::failed)
        {
            // 잠김·권한 같은 읽기 실패는 내용이 깨진 것이 아니므로 .bad로 옮기지 않는다.
            result.ok = false;
            result.error = std::move(read_error);
            return result;
        }

        std::u8string parse_error {};
        if (status == read_status::too_large)
            parse_error = u8"설정 파일이 너무 큽니다.";
        else if (std::optional<saved_settings> parsed { settings_from_json(contents, &parse_error) }; parsed.has_value())
        {
            result.settings = std::move(*parsed);
            return result;
        }

        // 다음 저장이 깨진 파일을 덮어쓰기 전에 옆으로 옮겨 사용자가 손으로 되살릴 수 있게 한다.
        //  - 앞서 옮긴 .bad를 덮지 않는다. 그것이 사용자 예외가 든 원본일 수 있다 — 깨져 옮긴 실행은 기본값 파일을 새로 쓰고, 그
        //    파일이 다시 깨지면 기본값뿐인 파일이 원본을 덮었다(s3o 검토 A A5). .bad가 있으면 .bad.1 … .bad.99에서 빈 이름을 쓴다.
        //  - 바꿔 쓰지 않는 옮기기(MOVEFILE_REPLACE_EXISTING 없음)라 그 사이 생긴 같은 이름도 덮지 않는다.
        //  - 빈 이름이 없거나 옮기지 못하면 원본을 그 자리에 둔다. 그 실행은 저장하지 않는다(damaged_kept).
        result.ok = false;
        result.damaged = true;
        result.error = std::move(parse_error);
        DWORD move_error { ERROR_FILE_EXISTS };
        for (int index { 0 }; index <= bad_backup_limit; ++index)
        {
            const std::wstring backup { path + L".bad" + (index == 0 ? std::wstring {} : L"." + std::to_wstring(index)) };
            if (MoveFileExW(path.c_str(), backup.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE)
            {
                result.moved_to = backup;
                return result;
            }
            move_error = GetLastError();
            if (move_error != ERROR_ALREADY_EXISTS && move_error != ERROR_FILE_EXISTS)
                break;
        }
        result.error += with_code(u8" 깨진 파일을 .bad로 옮기지 못했습니다.", move_error);
        return result;
    }

    bool save_settings(const std::wstring& path, const saved_settings& settings, std::u8string* const error)
    {
        if (path.empty())
        {
            set_error(error, u8"설정 파일 경로가 정해지지 않았습니다.");
            return false;
        }

        // replace_file_atomically는 폴더를 만들지 않는다(처음 실행에는 %LOCALAPPDATA%\workspace-cleaner가 없다).
        const std::filesystem::path target { path };
        if (target.has_parent_path())
        {
            std::error_code folder_error {};
            std::filesystem::create_directories(target.parent_path(), folder_error);
            if (folder_error)
            {
                set_error(error, u8"설정 폴더를 만들지 못했습니다: " + to_utf8(target.parent_path().native()));
                return false;
            }
        }

        std::string text {};
        try
        {
            text = settings_to_json(settings);
        }
        catch (const json::exception& exception)
        {
            set_error(error, u8"설정을 JSON으로 바꾸지 못했습니다: " + utf8(exception.what()));
            return false;
        }

        const std::span<const std::uint8_t> bytes { reinterpret_cast<const std::uint8_t*>(text.data()), text.size() };
        const luil::platform_result written { luil::replace_file_atomically(to_utf8(path), bytes) };
        if (!written.ok())
        {
            set_error(error, u8"설정 파일을 쓰지 못했습니다: " + written.error);
            return false;
        }
        return true;
    }
}
