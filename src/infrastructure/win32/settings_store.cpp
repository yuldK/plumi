#include "infrastructure/win32/settings_store.h"

#include "domain/text_catalog.h"

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <knownfolders.h>

#include "luil/app/platform_services.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // ordered_json은 키를 넣은 순서대로 쓴다. 구조체 순서 그대로 남아 사람이 손으로 열어 보기 쉽다.
        using json = nlohmann::ordered_json;

        constexpr int settings_format_version { 1 };

        // 설정 파일이 이보다 크면 사람이 쓴 설정이 아니다. 통째로 읽어 메모리를 쓰지 않고 깨진 파일로 본다.
        constexpr std::uint64_t settings_size_limit { 16ull * 1024ull * 1024ull };

        // 깨진 설정을 옮길 이름의 끝 번호다(.bad, .bad.1 … .bad.99). 모두 차 있으면 옮기지 않는다.
        constexpr int bad_backup_limit { 99 };

        [[nodiscard]] std::wstring backup_path(const std::wstring& path, const int index)
        {
            return path + L".bad" + (index == 0 ? std::wstring {} : L"." + std::to_wstring(index));
        }

        // 설정이 없어도 다른 창이 깨진 파일을 옮기고 표시를 쓰기 전에 멈췄을 수 있다.
        // 이 앱은 앞에서부터 빈 이름을 채운다. 첫 실행에는 .bad 하나만 확인하면 된다.
        [[nodiscard]] int next_backup_index(const std::wstring& path)
        {
            for (int index { 0 }; index <= bad_backup_limit; ++index)
            {
                if (GetFileAttributesW(backup_path(path, index).c_str()) != INVALID_FILE_ATTRIBUTES)
                    continue;
                const DWORD code { GetLastError() };
                return code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND ? index : -1;
            }
            return bad_backup_limit + 1;
        }

        [[nodiscard]] std::wstring folded(std::wstring text)
        {
            for (wchar_t& letter : text)
            {
                if (letter >= L'A' && letter <= L'Z')
                    letter = static_cast<wchar_t>(letter - L'A' + L'a');
            }
            return text;
        }

        // 접근 오류를 설정이 없다는 뜻으로 해석하면 다른 경로에서 보호 규칙 없이 시작할 수 있다.
        [[nodiscard]] bool has_settings_or_backup(const std::filesystem::path& path)
        {
            std::error_code error {};
            return std::filesystem::exists(path, error)
                || error
                || orphan_bad_file(path.native()).has_value()
            ;
        }

        // 같은 세션에서 같은 설정을 쓰는 창끼리 비교와 교체 사이에 끼어들지 못하게 한다.
        // 다른 창이 작업 중이면 UI 스레드를 오래 붙잡지 않고 기존의 재시도 동작으로 보낸다.
        class settings_lock
        {
        public:
            explicit settings_lock(const std::wstring& path)
            {
                std::wstring key { std::filesystem::path { path }.lexically_normal().native() };
                CharUpperBuffW(key.data(), static_cast<DWORD>(key.size()));
                // 같은 설정 파일을 쓰는 이전 판과 동기화하려면 기존 뮤텍스 이름을 유지해야 한다.
                const std::wstring name { L"Local\\WorkspaceCleaner.Settings." + std::to_wstring(std::hash<std::wstring> {}(key)) };
                mutex_ = CreateMutexW(nullptr, FALSE, name.c_str());
                if (mutex_ != nullptr)
                {
                    const DWORD status { WaitForSingleObject(mutex_, 100) };
                    acquired_ = status == WAIT_OBJECT_0 || status == WAIT_ABANDONED;
                }
            }

            settings_lock(const settings_lock&) = delete;
            settings_lock& operator=(const settings_lock&) = delete;

            ~settings_lock()
            {
                if (acquired_)
                    ReleaseMutex(mutex_);
                if (mutex_ != nullptr)
                    CloseHandle(mutex_);
            }

            [[nodiscard]] bool acquired() const noexcept
            {
                return acquired_;
            }

        private:
            HANDLE mutex_ { nullptr };
            bool acquired_ { false };
        };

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

        constexpr enum_name<language_preference> language_names[] {
            { language_preference::system, "system" }
            , { language_preference::korean, "ko" }
            , { language_preference::english, "en" }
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
            , { artifact_category::cache, "cache" }
            , { artifact_category::temporary, "temporary" }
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
            if (text.empty() || text.find(L'\0') != std::wstring_view::npos)
                return {};

            const int text_length { static_cast<int>(text.size()) };
            const int size { WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), text_length, nullptr, 0, nullptr, nullptr) };
            if (size <= 0)
                return {};

            std::u8string result(static_cast<std::size_t>(size), u8'\0');
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), text_length, reinterpret_cast<char*>(result.data()), size, nullptr, nullptr);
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
            return tr(u8"infra.error_code", { { u8"message", text }, { u8"code", code } });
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
            if (settings.accent_id.empty() == false)
                output["accent_id"] = plain(settings.accent_id);
            put_enum(output, "language", language_names, settings.language);
            put_enum(output, "basis", basis_names, settings.basis);
            output["check_medium_by_default"] = settings.check_medium_by_default;
            output["check_redownload_by_default"] = settings.check_redownload_by_default;
            output["hide_protected_rows"] = settings.hide_protected_rows;
            output["candidate_tree"] = settings.candidate_tree;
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

        // 옛 판에 없던 키는 기본값으로 읽을 수 있다. 키가 있는데 값이 잘못된 경우만 false다.
        bool read_bool(const json& object, const char* const key, bool& target)
        {
            const json* const value { member(object, key) };
            if (value == nullptr)
                return true;
            if (!value->is_boolean())
                return false;
            target = value->get<bool>();
            return true;
        }

        bool read_string(const json& object, const char* const key, std::u8string& target)
        {
            const json* const value { member(object, key) };
            if (value == nullptr)
                return true;
            if (!value->is_string() || value->get_ref<const std::string&>().find('\0') != std::string::npos)
                return false;
            target = utf8(value->get_ref<const std::string&>());
            return true;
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
        bool read_enum(const json& object, const char* const key, const enum_name<value_type> (&names)[count], value_type& target)
        {
            const json* const value { member(object, key) };
            if (value == nullptr)
                return true;
            if (!value->is_string())
                return false;

            const std::string& text { value->get_ref<const std::string&>() };
            for (const enum_name<value_type>& item : names)
            {
                if (item.name == text)
                {
                    target = item.value;
                    return true;
                }
            }
            return false;
        }

        // 불완전한 목록도 읽을 수 있는 예외는 그대로 지킨다. 빠진 항목이 하나라도 있으면 원본을 보관하고 경고한다.
        template<typename read_item>
        [[nodiscard]] bool read_list(const json& object, const char* const key, read_item read)
        {
            const json* const value { member(object, key) };
            if (value == nullptr)
                return true;
            if (!value->is_array())
                return false;

            bool complete { true };
            for (const json& item : *value)
            {
                if (!read(item))
                    complete = false;
            }
            return complete;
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

        template<typename rule_type>
        [[nodiscard]] bool read_match(const json& object, rule_type& target)
        {
            // 첫 저장 형식부터 켜고 끔·종류를 항상 썼다. 빠진 키에 기본값을 주면 꺼 둔 조건이 다시 켜지거나
            // 파일 이름을 보던 조건이 같은 이름의 폴더까지 지울 수 있다.
            return read_string(object, "id", target.id)
                && target.id.find_first_not_of(u8" \t\r\n") != std::u8string::npos
                && member(object, "enabled") != nullptr
                && read_bool(object, "enabled", target.enabled)
                && member(object, "kind") != nullptr
                && read_enum(object, "kind", match_kind_names, target.kind)
                && read_string(object, "pattern", target.pattern)
                && target.pattern.find_first_not_of(u8" \t\r\n") != std::u8string::npos
                && (target.kind == user_match_kind::relative_path || target.pattern.find_first_of(u8"\\/") == std::u8string::npos)
                ;
        }

        [[nodiscard]] bool read_workspace(const json& object, const char* const key, std::u8string& path)
        {
            return read_string(object, key, path) && (path.empty() || std::filesystem::path { path }.is_absolute());
        }

        [[nodiscard]] bool read_user_rules(const json& object, user_rule_set& target)
        {
            const json* const value { member(object, "user_rules") };
            if (value == nullptr)
                return true;
            if (!value->is_object())
                return false;

            // ID는 편집 화면에서 조건과 예외를 가리킨다. 둘이 겹치면 보호하는 예외를 먼저 살린다.
            std::set<std::u8string> ids {};
            const bool exclusions = read_list(*value, "exclusions", [&](const json& item)
            {
                user_exclusion exclusion {};
                if (!read_match(item, exclusion))
                    return false;

                // 기준 폴더가 절대 경로면 손으로 바꾼 범위를 덮어 보호를 지킨다. 아니면 유효한 범위만 살린다.
                const bool valid_lock { read_workspace(item, "locked_base", exclusion.locked_base) };
                if (!valid_lock)
                    exclusion.locked_base.clear();
                if (!exclusion.locked_base.empty())
                    exclusion.workspace = exclusion.locked_base;
                else if (member(item, "workspace") == nullptr || !read_workspace(item, "workspace", exclusion.workspace))
                    return false;
                if (!ids.insert(exclusion.id).second)
                    return false;
                const bool valid_note { read_string(item, "note", exclusion.note) };
                target.exclusions.push_back(std::move(exclusion));
                return valid_lock && valid_note;
            });

            const bool rules = read_list(*value, "rules", [&](const json& item)
            {
                user_artifact_rule rule {};
                if (!read_match(item, rule)
                    || member(item, "workspace") == nullptr
                    || !read_workspace(item, "workspace", rule.workspace)
                    || !read_enum(item, "category", category_names, rule.category)
                    || !read_enum(item, "grade", confidence_names, rule.grade)
                    || !read_enum(item, "cost", regen_cost_names, rule.cost)
                    || !read_bool(item, "default_checked", rule.default_checked)
                    || !ids.insert(rule.id).second)
                    return false;
                const bool valid_name { read_string(item, "name", rule.name) };
                target.rules.push_back(std::move(rule));
                return valid_name;
            });

            const bool disabled = read_list(*value, "disabled_rules", [&](const json& item)
            {
                if (!item.is_string())
                    return false;
                const std::string& id { item.get_ref<const std::string&>() };
                if (id.find_first_not_of(" \t\r\n") == std::string::npos || id.find('\0') != std::string::npos)
                    return false;
                target.disabled_rules.push_back(utf8(id));
                return true;
            });
            return exclusions && rules && disabled;
        }

        [[nodiscard]] saved_settings from_json(const json& object)
        {
            saved_settings settings {};
            read_enum(object, "theme", theme_names, settings.theme);
            read_string(object, "accent_id", settings.accent_id);
            read_enum(object, "language", language_names, settings.language);
            read_enum(object, "basis", basis_names, settings.basis);
            read_bool(object, "check_medium_by_default", settings.check_medium_by_default);
            read_bool(object, "check_redownload_by_default", settings.check_redownload_by_default);
            read_bool(object, "hide_protected_rows", settings.hide_protected_rows);
            read_bool(object, "candidate_tree", settings.candidate_tree);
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
                    , FILE_SHARE_READ | FILE_SHARE_DELETE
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
                error = with_code(tr(u8"infra.settings.open"), code);
                return read_status::failed;
            }

            read_status status { read_status::ok };
            LARGE_INTEGER size {};
            if (GetFileSizeEx(file, &size) == FALSE)
            {
                const DWORD code { GetLastError() };
                error = with_code(tr(u8"infra.settings.size"), code);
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
                        const DWORD code { GetLastError() };
                        error = with_code(tr(u8"infra.settings.read"), code);
                        status = read_status::failed;
                        break;
                    }
                    if (read == 0)
                    {
                        error = tr(u8"infra.settings.incomplete");
                        status = read_status::failed;
                        break;
                    }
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

    // 설정 파일 없이 그 옆에 남은 .bad다(첫 저장이 실패했거나 사용자가 설정 파일만 지웠다). 없으면 nullopt다.
    //  - `<파일>.bad` 하나만 있으면 그 경로다.
    //  - `<파일>.bad.N`이 있으면 어느 것이 사용자 예외가 든 원본인지 모르므로 빈 경로(이름 모름)다. .bad 없이 .bad.N만 있어도
    //    닫힌 쪽으로 같게 본다.
    //  - 폴더 목록을 끝까지 읽지 못하면 닫힌 쪽으로 이름 모름이다. 폴더가 없으면(처음 실행) 남은 것도 없으니 nullopt다.
    std::optional<std::wstring> orphan_bad_file(const std::wstring& settings_path)
    {
        const std::filesystem::path file { settings_path };
        // 부모가 빈 상대 경로는 지금 작업 폴더다. 빈 경로로 목록을 열면 오류로 끝나 남은 .bad를 놓친다.
        const std::filesystem::path folder { file.has_parent_path() ? file.parent_path() : std::filesystem::path { L"." } };
        const std::wstring stem { folded(file.filename().native() + L".bad") };
        bool single { false };
        bool numbered { false };
        std::error_code error {};
        for (std::filesystem::directory_iterator entry { folder, error }, end {}; error == std::error_code {} && entry != end; entry.increment(error))
        {
            const std::wstring name { folded(entry->path().filename().native()) };
            if (name == stem)
            {
                single = true;
                continue;
            }
            if (name.size() <= stem.size() + 1 || name.starts_with(stem + L".") == false)
                continue;
            if (std::all_of(name.begin() + static_cast<std::ptrdiff_t>(stem.size() + 1), name.end(), [](const wchar_t letter) { return letter >= L'0' && letter <= L'9'; }))
                numbered = true;
        }
        if (error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory)
            return std::nullopt;
        if (numbered || error)
            return std::wstring {};
        if (single)
            return (folder / (file.filename().native() + L".bad")).native();
        return std::nullopt;
    }

    std::wstring default_settings_path(const std::wstring_view app_data)
    {
        if (app_data.empty())
            return {};
        const std::filesystem::path base { app_data };
        const std::filesystem::path current { base / L"plumi" / L"settings.json" };
        if (has_settings_or_backup(current))
            return current.native();

        // 이전 판과 설정·복구 경고·로그를 공유한다. 복사본을 만들면 두 창의 예외 목록이 달라질 수 있다.
        constexpr std::wstring_view previous_folder { L"workspace" L"-cleaner" };
        const std::filesystem::path previous { base / previous_folder / L"settings.json" };
        return has_settings_or_backup(previous) ? previous.native() : current.native();
    }

    std::wstring resolve_settings_path(const std::wstring_view override_path)
    {
        if (!override_path.empty())
            return absolute_settings_path(override_path);

        if (std::wstring from_environment { environment_value(L"WSC_SETTINGS_PATH") }; !from_environment.empty())
            return absolute_settings_path(from_environment);

        return default_settings_path(local_app_data());
    }

    language_preference read_language_preference(const std::wstring& path)
    {
        language_preference preference { language_preference::system };
        std::string contents {};
        std::u8string ignored {};
        if (path.empty() || read_file(path, contents, ignored) != read_status::ok)
            return preference;
        const auto root { json::parse(contents, nullptr, false) };
        if (root.is_object())
            read_enum(root, "language", language_names, preference);
        return preference;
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
        if (error != nullptr)
            error->clear();

        // JSON 파서는 NUL에서 입력이 끝난 것으로 본다. 그 뒤에 남은 예외 목록을 조용히 버리지 않는다.
        if (json_text.find('\0') != std::string_view::npos)
        {
            set_error(error, tr(u8"infra.settings.invalid_nul"));
            return std::nullopt;
        }

        // 파서는 중복 키의 마지막 값을 택한다. 경고만 남기면 예컨대 workspace가 두 번 적힌 조건이
        // 경고를 닫은 뒤 모든 작업 영역에서 켜질 수 있다. 중복된 값은 읽을 수 없는 값으로 돌려놓는다.
        std::vector<std::map<std::string, bool>> keys {};
        bool duplicate_key { false };
        const auto check_keys = [&](int, const json::parse_event_t event, json& value)
        {
            if (event == json::parse_event_t::object_start)
                keys.emplace_back();
            else if (event == json::parse_event_t::object_end)
            {
                for (const auto& [name, duplicate] : keys.back())
                {
                    if (duplicate)
                        value[name] = nullptr;
                }
                keys.pop_back();
            }
            else if (event == json::parse_event_t::key)
            {
                const auto [key, first] { keys.back().try_emplace(value.get_ref<const std::string&>(), false) };
                if (!first)
                {
                    key->second = true;
                    duplicate_key = true;
                }
            }
            return true;
        };
        json document {};
        try
        {
            document = json::parse(json_text.begin(), json_text.end(), check_keys);
        }
        catch (const json::exception& exception)
        {
            set_error(error, tr(u8"infra.settings.invalid_json", { { u8"error", exception.what() } }));
            return std::nullopt;
        }

        if (!document.is_object())
        {
            set_error(error, tr(u8"infra.settings.not_object"));
            return std::nullopt;
        }

        // version이 없거나 더 새로워도 아는 키는 읽는다. 키를 더하기만 하는 동안은 앞뒤 판이 서로의 파일을 읽을 수 있다.
        saved_settings settings { from_json(document) };
        if (!read_user_rules(document, settings.user_rules) || duplicate_key)
        {
            if (!settings.unreviewed_bad_file)
                settings.unreviewed_bad_file = std::u8string {};
            set_error(error, duplicate_key ? tr(u8"infra.settings.duplicate") : tr(u8"infra.settings.incomplete_rules"));
        }
        return settings;
    }

    settings_load_result load_settings(const std::wstring& path)
    {
        settings_load_result result {};
        if (to_utf8(path).empty())
        {
            result.ok = false;
            result.error = path.empty() ? tr(u8"infra.settings.missing_path") : tr(u8"infra.settings.path_encoding");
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
        std::optional<saved_settings> recovered {};
        if (status == read_status::too_large)
            parse_error = tr(u8"infra.settings.oversized");
        else
            recovered = settings_from_json(contents, &parse_error);
        if (recovered && parse_error.empty())
        {
            result.settings = std::move(*recovered);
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
        if (recovered)
        {
            // 읽기만 가능한 상태에서 실행할 때마다 같은 원본을 복사하면 .bad.99까지 차고 잠금을 풀어도 복구하지 못한다.
            // 복사하기 전에 교체 권한을 확인한다. 이 뒤에 잠기더라도 원자적 교체가 실패해 원본은 남는다.
            const HANDLE target {
                CreateFileW(path.c_str(), DELETE | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_DELETE
                    , nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr
                )
            };
            if (target == INVALID_HANDLE_VALUE)
            {
                const DWORD code { GetLastError() };
                result.error += with_code(tr(u8"infra.settings.replace"), code);
                return result;
            }
            BY_HANDLE_FILE_INFORMATION info {};
            const bool writable { GetFileInformationByHandle(target, &info) != FALSE && (info.dwFileAttributes & FILE_ATTRIBUTE_READONLY) == 0 };
            CloseHandle(target);
            if (!writable)
            {
                result.error += tr(u8"infra.settings.replace");
                return result;
            }
        }
        DWORD move_error { ERROR_FILE_EXISTS };
        for (int index { 0 }; index <= bad_backup_limit; ++index)
        {
            const std::wstring backup { backup_path(path, index) };
            if (recovered)
            {
                // 일부만 깨졌으면 읽은 예외를 잃지 않게 원본을 먼저 복사하고 경고 표시를 넣은 설정으로 바꾼다.
                // 둘 중 하나라도 실패하면 원래 자리에 원본이 남아 그 실행의 저장을 막는다.
                if (CopyFileW(path.c_str(), backup.c_str(), TRUE) != FALSE)
                {
                    // 앞선 경고를 닫기 전에 복구가 또 필요했다. 어느 한 파일만 골라 보이면 다른 원본을 놓친다.
                    if (recovered->unreviewed_bad_file && !recovered->unreviewed_bad_file->empty())
                        recovered->unreviewed_bad_file = std::u8string {};
                    else
                        recovered->unreviewed_bad_file = to_utf8(std::filesystem::path { backup }.filename().native());
                    if (!save_settings(path, *recovered, &result.error))
                        return result;
                    result.settings = std::move(*recovered);
                    result.moved_to = backup;
                    result.ok = true;
                    result.error.clear();
                    return result;
                }
            }
            else if (MoveFileExW(path.c_str(), backup.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE)
            {
                result.moved_to = backup;
                return result;
            }
            move_error = GetLastError();
            if (move_error != ERROR_ALREADY_EXISTS && move_error != ERROR_FILE_EXISTS)
                break;
        }
        result.error += with_code(tr(u8"infra.settings.backup"), move_error);
        return result;
    }

    bool save_settings(const std::wstring& path, const saved_settings& settings, std::u8string* const error)
    {
        if (error != nullptr)
            error->clear();
        // 읽기는 넓은 문자 경로지만 원자적 쓰기는 UTF-8 경로다. 잘못된 글자를 U+FFFD로 바꾸면 다른 파일을 덮는다.
        const std::u8string destination { to_utf8(path) };
        if (destination.empty())
        {
            set_error(error, path.empty() ? tr(u8"infra.settings.missing_path") : tr(u8"infra.settings.path_encoding"));
            return false;
        }

        // replace_file_atomically는 폴더를 만들지 않는다(처음 실행에는 %LOCALAPPDATA%\plumi가 없다).
        const std::filesystem::path target { path };
        if (target.has_parent_path())
        {
            std::error_code folder_error {};
            std::filesystem::create_directories(target.parent_path(), folder_error);
            if (folder_error)
            {
                set_error(error, tr(u8"infra.settings.mkdir", { { u8"path", to_utf8(target.parent_path().native()) } }));
                return false;
            }
        }

        std::string text {};
        try
        {
            // 다음 실행에서 곧바로 복구가 필요해지거나 다른 패턴으로 바뀔 설정은 원본 위에 쓰지 않는다.
            const json document = to_json(settings);
            // workspace를 파일 경로로 바꾸기 전에 UTF-8을 검증한다. 잘못된 바이트는 경로 생성자에서도 예외를 던진다.
            text = document.dump(4);
            user_rule_set validated {};
            if (!read_user_rules(document, validated) || validated.rules != settings.user_rules.rules)
            {
                set_error(error, tr(u8"infra.settings.invalid_rule"));
                return false;
            }
            text.push_back('\n');
        }
        catch (const json::exception& exception)
        {
            set_error(error, tr(u8"infra.settings.json", { { u8"error", exception.what() } }));
            return false;
        }

        // 다음 실행이 크기 제한으로 읽지 못할 파일로 기존 예외 목록을 덮지 않는다.
        if (text.size() > settings_size_limit)
        {
            set_error(error, tr(u8"infra.settings.save_limit"));
            return false;
        }

        const std::span<const std::uint8_t> bytes { reinterpret_cast<const std::uint8_t*>(text.data()), text.size() };
        const luil::platform_result written { luil::replace_file_atomically(destination, bytes) };
        if (!written.ok())
        {
            set_error(error, tr(u8"infra.settings.write", { { u8"error", written.error } }));
            return false;
        }
        return true;
    }

    void settings_session::remember(const saved_settings& settings, const bool exists)
    {
        rules_ = settings.user_rules;
        // 읽을 때는 잠긴 기준 폴더가 저장된 workspace보다 앞선다. 바로 앞에서 쓴 파일과도 같은 기준으로 견준다.
        for (user_exclusion& exclusion : rules_.exclusions)
        {
            if (exclusion.locked_base.empty() == false)
                exclusion.workspace = exclusion.locked_base;
        }
        warning_ = settings.unreviewed_bad_file;
        check_medium_ = settings.check_medium_by_default;
        check_redownload_ = settings.check_redownload_by_default;
        exists_ = exists;
    }

    settings_load_result settings_session::load(const std::wstring& path)
    {
        // 읽기 도중 깨진 파일을 따로 보관하고 복구본을 쓸 수도 있다.
        const settings_lock lock { path };
        if (lock.acquired() == false)
            return { .found = true, .ok = false, .error = tr(u8"infra.settings.busy") };
        settings_load_result result { load_settings(path) };
        if (result.ok || result.moved_to.empty() == false)
        {
            remember(result.settings, result.ok && result.found);
            next_backup_ = exists_ ? -1 : next_backup_index(path);
        }
        return result;
    }

    bool settings_session::protection_current(const std::wstring& path, std::u8string* const error) const
    {
        return check_protection(path, error, nullptr);
    }

    std::function<bool(std::u8string&)> settings_session::make_protection_check(std::wstring path) const
    {
        return [snapshot = *this, path = std::move(path), verified = std::string {}](std::u8string& error) mutable
        {
            return snapshot.check_protection(path, &error, &verified);
        };
    }

    bool settings_session::check_protection(const std::wstring& path, std::u8string* const error, std::string* const verified) const
    {
        const settings_lock lock { path };
        if (lock.acquired() == false)
        {
            set_error(error, tr(u8"infra.settings.busy"));
            return false;
        }
        return matches_file(path, error, verified);
    }

    bool settings_session::matches_file(const std::wstring& path, std::u8string* const error, std::string* const verified) const
    {
        if (error != nullptr)
            error->clear();
        // 비교 때문에 복구·이름 변경이 일어나면 안 된다. 원본을 읽기만 한다.
        std::string contents {};
        std::u8string reason {};
        const read_status status { read_file(path, contents, reason) };
        if (status == read_status::not_found && exists_ == false && next_backup_ >= 0 && next_backup_index(path) == next_backup_)
            return true;
        if (status == read_status::failed)
        {
            set_error(error, std::move(reason));
            return false;
        }
        if (status == read_status::ok)
        {
            // 시각·크기가 같은 교체도 감지하려고 매번 읽는다. 성공한 바이트만 기억하고 빈 파일은 항상 손상으로 본다.
            if (verified != nullptr && !contents.empty() && contents == *verified)
                return true;
            const auto current { settings_from_json(contents, &reason) };
            if (current && reason.empty()
                && current->user_rules == rules_
                && current->unreviewed_bad_file == warning_
                && current->check_medium_by_default == check_medium_
                && current->check_redownload_by_default == check_redownload_)
            {
                if (verified != nullptr)
                    *verified = std::move(contents);
                return true;
            }
        }
        set_error(error, tr(u8"infra.settings.changed"));
        return false;
    }

    bool settings_session::save(const std::wstring& path, const saved_settings& settings, std::u8string* const error)
    {
        const settings_lock lock { path };
        if (lock.acquired() == false)
        {
            set_error(error, tr(u8"infra.settings.busy"));
            return false;
        }
        if (matches_file(path, error) == false || save_settings(path, settings, error) == false)
            return false;
        remember(settings, true);
        return true;
    }
}
