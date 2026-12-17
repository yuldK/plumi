#include "test_support.h"

#include "application/saved_settings.h"
#include "infrastructure/win32/settings_store.h"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

namespace wsc {
    namespace {
        // GetTempPathW 아래의 고유 폴더다. 이름에 한글을 넣어 wide 경로 ↔ UTF-8 변환도 함께 거친다.
        // 테스트는 언제나 이 아래 경로를 넘겨 사용자의 %LOCALAPPDATA%\plumi를 만들지 않는다.
        class temp_folder
        {
        public:
            temp_folder()
            {
                static int counter { 0 };
                wchar_t base[MAX_PATH + 1] {};
                const DWORD length { GetTempPathW(MAX_PATH + 1, base) };
                path_ = std::filesystem::path { std::wstring { base, length } }
                    / (L"wsc-설정-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            temp_folder(const temp_folder&) = delete;
            temp_folder& operator=(const temp_folder&) = delete;

            ~temp_folder()
            {
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
            }

            [[nodiscard]] const std::filesystem::path& path() const noexcept
            {
                return path_;
            }

        private:
            std::filesystem::path path_ {};
        };

        void write_bytes(const std::filesystem::path& path, const std::string& bytes)
        {
            std::ofstream stream { path, std::ios::binary | std::ios::trunc };
            stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        }

        [[nodiscard]] std::string read_bytes(const std::filesystem::path& path)
        {
            std::ifstream stream { path, std::ios::binary };
            return std::string { std::istreambuf_iterator<char> { stream }, std::istreambuf_iterator<char> {} };
        }

        [[nodiscard]] std::string plain(const std::u8string_view text)
        {
            return std::string { text.begin(), text.end() };
        }

        // 모든 필드를 기본값과 다르게 채운다. 기본값과 같은 필드는 읽기가 빠뜨려도 왕복 검사가 지나가기 때문이다.
        [[nodiscard]] saved_settings full_settings()
        {
            saved_settings settings {};
            settings.theme = theme_choice::dark;
            settings.accent_id = u8"indigo";
            settings.language = language_preference::english;
            settings.basis = size_basis::logical;
            settings.check_medium_by_default = true;
            settings.check_redownload_by_default = true;
            settings.hide_protected_rows = true;
            settings.candidate_tree = true;
            settings.rescan_after_delete = false;
            settings.panel_width = 512.5f;
            settings.panel_visible = false;
            settings.sidebar_visible = false;
            settings.sidebar_width = 300.5f;
            settings.sort_column = u8"rule";
            settings.sort_descending = false;
            settings.table_columns = { { .key = u8"size", .width = 120.5f }, { .key = u8"cost", .hidden = true } };
            settings.window = {
                .valid = true
                , .x = -1920
                , .y = -8
                , .width = 1600
                , .height = 900
                , .maximized = true
            };
            settings.last_browse_folder = u8"S:\\작업\\프로젝트";
            settings.recents = {
                {
                    .path = u8"C:\\work\\한글 작업 영역"
                    , .mode = open_mode::folder_of_workspaces
                    , .last_opened = 1'765'000'000
                    , .total_bytes = 0xFFFF'FFFF'FFFF'FFF0ull
                    , .artifact_bytes = 9'007'199'254'740'993ull
                    , .workspace_count = 4'000'000'000u
                    , .pinned = true
                }
                , {
                    .path = u8"D:\\src\\sample"
                    , .mode = open_mode::workspace
                    , .last_opened = -5
                    , .total_bytes = 123
                    , .artifact_bytes = 45
                    , .pinned = false
                }
                , {
                    .path = u8"C:\\빌드"
                    , .mode = open_mode::workspace
                    , .last_opened = 7
                    , .total_bytes = 1
                    , .artifact_bytes = 0
                    , .pinned = false
                }
            };
            settings.user_rules.rules = {
                {
                    .id = u8"US-1"
                    , .name = u8"출력 폴더"
                    , .enabled = false
                    , .kind = user_match_kind::folder_name
                    , .pattern = u8"out"
                    , .category = artifact_category::final_output
                    , .grade = confidence::certain
                    , .cost = regen_cost::r0_instant
                    , .default_checked = true
                    , .workspace = u8"C:\\work\\sample"
                }
                , {
                    .id = u8"US-2"
                    , .name = u8"디버그 기호"
                    , .enabled = true
                    , .kind = user_match_kind::file_name
                    , .pattern = u8"*.pdb"
                    , .category = artifact_category::dependency_cache
                    , .grade = confidence::medium
                    , .cost = regen_cost::r2_redownload
                    , .default_checked = false
                    , .workspace = {}
                }
                , {
                    .id = u8"US-3"
                    , .name = {}
                    , .enabled = true
                    , .kind = user_match_kind::relative_path
                    , .pattern = u8"**\\생성됨"
                    , .category = artifact_category::generated_source
                    , .grade = confidence::protected_
                    , .cost = regen_cost::r3_irreplaceable
                    , .default_checked = true
                    , .workspace = {}
                }
                , {
                    .id = u8"US-4"
                    , .name = u8"tlog가 든 폴더"
                    , .enabled = true
                    , .kind = user_match_kind::contains_file
                    , .pattern = u8"*.tlog"
                    , .category = artifact_category::unknown
                    , .grade = confidence::needs_ai
                    , .cost = regen_cost::r1_rebuild
                    , .default_checked = false
                    , .workspace = u8"D:\\src"
                }
            };
            settings.user_rules.exclusions = {
                {
                    .id = u8"EX-1"
                    , .enabled = false
                    , .kind = user_match_kind::folder_name
                    , .pattern = u8"sdk"
                    , .workspace = u8"C:\\work\\sample"
                    , .note = u8"손으로 받은 SDK"
                }
                , {
                    .id = u8"EX-2"
                    , .enabled = true
                    , .kind = user_match_kind::contains_file
                    , .pattern = u8".keep"
                    , .workspace = {}
                    , .note = {}
                }
            };
            settings.user_rules.disabled_rules = { u8"OT-09", u8"VS-02" };
            settings.unreviewed_bad_file = u8"settings.json.bad.3";
            return settings;
        }

        void check_same(const saved_settings& expected, const saved_settings& actual)
        {
            WSC_CHECK(expected.theme == actual.theme);
            WSC_CHECK(expected.accent_id == actual.accent_id);
            WSC_CHECK(expected.language == actual.language);
            WSC_CHECK(expected.basis == actual.basis);
            WSC_CHECK_EQ(expected.check_medium_by_default, actual.check_medium_by_default);
            WSC_CHECK_EQ(expected.check_redownload_by_default, actual.check_redownload_by_default);
            WSC_CHECK_EQ(expected.hide_protected_rows, actual.hide_protected_rows);
            WSC_CHECK_EQ(expected.candidate_tree, actual.candidate_tree);
            WSC_CHECK_EQ(expected.rescan_after_delete, actual.rescan_after_delete);
            WSC_CHECK_EQ(expected.panel_width, actual.panel_width);
            WSC_CHECK_EQ(expected.panel_visible, actual.panel_visible);
            WSC_CHECK_EQ(expected.sidebar_visible, actual.sidebar_visible);
            WSC_CHECK_EQ(expected.sidebar_width, actual.sidebar_width);
            WSC_CHECK(expected.sort_column == actual.sort_column);
            WSC_CHECK_EQ(expected.sort_descending, actual.sort_descending);
            WSC_CHECK_EQ(expected.table_columns.size(), actual.table_columns.size());
            for (std::size_t index = 0; index < (std::min)(expected.table_columns.size(), actual.table_columns.size()); ++index)
            {
                WSC_CHECK(expected.table_columns[index].key == actual.table_columns[index].key);
                WSC_CHECK_EQ(expected.table_columns[index].width, actual.table_columns[index].width);
                WSC_CHECK_EQ(expected.table_columns[index].hidden, actual.table_columns[index].hidden);
            }
            WSC_CHECK_EQ(expected.window.valid, actual.window.valid);
            WSC_CHECK_EQ(expected.window.x, actual.window.x);
            WSC_CHECK_EQ(expected.window.y, actual.window.y);
            WSC_CHECK_EQ(expected.window.width, actual.window.width);
            WSC_CHECK_EQ(expected.window.height, actual.window.height);
            WSC_CHECK_EQ(expected.window.maximized, actual.window.maximized);
            WSC_CHECK(expected.last_browse_folder == actual.last_browse_folder);

            WSC_CHECK_EQ(expected.recents.size(), actual.recents.size());
            for (std::size_t index { 0 }; index < expected.recents.size() && index < actual.recents.size(); ++index)
            {
                const recent_workspace& left { expected.recents[index] };
                const recent_workspace& right { actual.recents[index] };
                WSC_CHECK(left.path == right.path);
                WSC_CHECK(left.mode == right.mode);
                WSC_CHECK_EQ(left.last_opened, right.last_opened);
                WSC_CHECK_EQ(left.total_bytes, right.total_bytes);
                WSC_CHECK_EQ(left.artifact_bytes, right.artifact_bytes);
                WSC_CHECK_EQ(left.workspace_count, right.workspace_count);
                WSC_CHECK_EQ(left.pinned, right.pinned);
            }

            WSC_CHECK_EQ(expected.user_rules.rules.size(), actual.user_rules.rules.size());
            for (std::size_t index { 0 }; index < expected.user_rules.rules.size() && index < actual.user_rules.rules.size(); ++index)
            {
                const user_artifact_rule& left { expected.user_rules.rules[index] };
                const user_artifact_rule& right { actual.user_rules.rules[index] };
                WSC_CHECK(left.id == right.id);
                WSC_CHECK(left.name == right.name);
                WSC_CHECK_EQ(left.enabled, right.enabled);
                WSC_CHECK(left.kind == right.kind);
                WSC_CHECK(left.pattern == right.pattern);
                WSC_CHECK(left.category == right.category);
                WSC_CHECK(left.grade == right.grade);
                WSC_CHECK(left.cost == right.cost);
                WSC_CHECK_EQ(left.default_checked, right.default_checked);
                WSC_CHECK(left.workspace == right.workspace);
            }

            WSC_CHECK_EQ(expected.user_rules.exclusions.size(), actual.user_rules.exclusions.size());
            for (std::size_t index { 0 }; index < expected.user_rules.exclusions.size() && index < actual.user_rules.exclusions.size(); ++index)
            {
                const user_exclusion& left { expected.user_rules.exclusions[index] };
                const user_exclusion& right { actual.user_rules.exclusions[index] };
                WSC_CHECK(left.id == right.id);
                WSC_CHECK_EQ(left.enabled, right.enabled);
                WSC_CHECK(left.kind == right.kind);
                WSC_CHECK(left.pattern == right.pattern);
                WSC_CHECK(left.workspace == right.workspace);
                WSC_CHECK(left.note == right.note);
                WSC_CHECK(left.locked_base == right.locked_base);
            }

            WSC_CHECK(expected.user_rules.disabled_rules == actual.user_rules.disabled_rules);
            WSC_CHECK(expected.unreviewed_bad_file == actual.unreviewed_bad_file);
        }

        WSC_TEST("settings: path override wins")
        {
            WSC_CHECK(resolve_settings_path(L"C:\\temp\\x.json") == L"C:\\temp\\x.json");
        }

        WSC_TEST("settings: new installations use plumi and upgrades retain existing exclusions and recovery warnings")
        {
            const temp_folder folder {};
            const std::filesystem::path base { folder.path() / L"Local" };
            const std::filesystem::path current { base / L"plumi" / L"settings.json" };
            const std::filesystem::path previous { base / L"workspace" L"-cleaner" / L"settings.json" };
            WSC_CHECK(default_settings_path({}).empty());
            WSC_CHECK(default_settings_path(base.native()) == current.native());
            WSC_CHECK(!std::filesystem::exists(base));

            std::filesystem::create_directories(previous.parent_path());
            std::filesystem::create_directories(current.parent_path());
            write_bytes(previous.native() + L".bad.2", "broken");
            WSC_CHECK(default_settings_path(base.native()) == previous.native());
            const saved_settings original { full_settings() };
            WSC_CHECK(save_settings(previous.native(), original));
            const std::wstring selected { default_settings_path(base.native()) };
            WSC_CHECK(selected == previous.native());
            check_same(original, load_settings(selected).settings);
            WSC_CHECK(!std::filesystem::exists(current));

            write_bytes(current.native() + L".bad", "broken");
            WSC_CHECK(default_settings_path(base.native()) == current.native());
            WSC_CHECK(save_settings(current.native(), {}));
            WSC_CHECK(default_settings_path(base.native()) == current.native());
            check_same(original, load_settings(previous.native()).settings);
        }

        WSC_TEST("settings: recent list merges, pins and trims")
        {
            saved_settings settings {};
            touch_recent(settings, { .path = u8"S:\\a", .last_opened = 10 });
            touch_recent(settings, { .path = u8"S:\\b", .last_opened = 20 });
            touch_recent(settings, { .path = u8"s:/A\\", .last_opened = 30 });
            WSC_CHECK_EQ(std::size_t { 2 }, settings.recents.size());
            WSC_CHECK(settings.recents.front().path == u8"s:/A\\");

            set_recent_pinned(settings, u8"S:\\b", true);
            WSC_CHECK(settings.recents.front().path == u8"S:\\b");

            for (int index { 0 }; index < 20; ++index)
            {
                const std::string digits { std::to_string(index) };
                touch_recent(settings, { .path = u8"S:\\x" + std::u8string { digits.begin(), digits.end() }, .last_opened = 100 + index }, 3);
            }
            // 고정한 b는 남고, 고정하지 않은 것은 최근 3개만 남는다.
            WSC_CHECK_EQ(std::size_t { 4 }, settings.recents.size());
            WSC_CHECK(settings.recents.front().pinned);

            forget_recent(settings, u8"S:\\B");
            WSC_CHECK_EQ(std::size_t { 3 }, settings.recents.size());
        }

        WSC_TEST("settings: json round trip keeps every field")
        {
            const saved_settings original { full_settings() };
            const std::string text { settings_to_json(original) };

            std::u8string error {};
            const std::optional<saved_settings> parsed { settings_from_json(text, &error) };
            WSC_CHECK(parsed.has_value());
            WSC_CHECK(error.empty());
            if (parsed.has_value())
                check_same(original, *parsed);

            // 문자열은 숫자 배열이 아니라 UTF-8 글자 그대로, enum은 사람이 읽는 이름으로 남아야 한다.
            WSC_CHECK(text.find(plain(u8"\"손으로 받은 SDK\"")) != std::string::npos);
            WSC_CHECK(text.find(plain(u8"한글 작업 영역")) != std::string::npos);
            WSC_CHECK(text.find("\"version\": 1") != std::string::npos);
            WSC_CHECK(text.find("\"dark\"") != std::string::npos);
            WSC_CHECK(text.find("\"logical\"") != std::string::npos);
            WSC_CHECK(text.find("\"folder_of_workspaces\"") != std::string::npos);
            WSC_CHECK(text.find("\"contains_file\"") != std::string::npos);
            WSC_CHECK(text.find("\"generated_source\"") != std::string::npos);
            WSC_CHECK(text.find("\"protected\"") != std::string::npos);
            WSC_CHECK(text.find("\"r2_redownload\"") != std::string::npos);
            WSC_CHECK(text.find("\"OT-09\"") != std::string::npos);
            WSC_CHECK(text.find("\"unreviewed_bad_file\": \"settings.json.bad.3\"") != std::string::npos);
        }

        WSC_TEST("fix: 깨진 설정을 옮긴 표시(unreviewed_bad_file)는 왕복하고, 타입이 틀려도 있음(이름 모름)이며, 키가 없으면 없음이다")
        {
            // 키가 없으면 표시가 없고, 쓸 때도 키를 쓰지 않는다(표시 없는 파일은 예전 판과 같다).
            {
                const std::optional<saved_settings> parsed { settings_from_json(R"({"theme": "dark"})") };
                WSC_CHECK(parsed.has_value() && parsed->unreviewed_bad_file.has_value() == false);
                WSC_CHECK(settings_to_json(saved_settings {}).find("unreviewed_bad_file") == std::string::npos);
            }
            // 이름이 왕복한다.
            {
                saved_settings marked {};
                marked.unreviewed_bad_file = u8"설정.json.bad.1";
                const std::optional<saved_settings> parsed { settings_from_json(settings_to_json(marked)) };
                WSC_CHECK(parsed.has_value() && parsed->unreviewed_bad_file == std::optional<std::u8string> { u8"설정.json.bad.1" });
            }
            // 타입이 틀리거나 비었으면 "있음, 이름 모름"(빈 글)이다 — 닫힌 쪽으로 실패한다.
            for (const std::string_view value : { "5", "null", "true", "[\"settings.json.bad\"]", "{}", "\"\"" })
            {
                const std::string text { std::string { R"({"theme": "dark", "unreviewed_bad_file": )" } + std::string { value } + "}" };
                const std::optional<saved_settings> parsed { settings_from_json(text) };
                WSC_CHECK(parsed.has_value());
                if (parsed.has_value() == false)
                    continue;
                WSC_CHECK(parsed->theme == theme_choice::dark);
                WSC_CHECK(parsed->unreviewed_bad_file == std::optional<std::u8string> { std::u8string {} });
                // 이름 모름도 쓸 때 키를 남긴다. 다음 평범한 저장이 표시를 버리면 그다음 실행이 경고 없이 처음 체크를 켠다.
                const std::optional<saved_settings> again { settings_from_json(settings_to_json(*parsed)) };
                WSC_CHECK(again.has_value() && again->unreviewed_bad_file == std::optional<std::u8string> { std::u8string {} });
            }
        }

        WSC_TEST("settings: an enum value without a name is left out")
        {
            // 표에 없는 값을 다른 이름(예: "certain")으로 바꿔 쓰지 않고 키를 빼서 다시 읽을 때 기본값이 되게 한다.
            saved_settings settings {};
            settings.user_rules.rules.push_back({
                .id = u8"US-1"
                , .pattern = u8"out"
                , .grade = static_cast<confidence>(200)
            });
            const std::string text { settings_to_json(settings) };
            WSC_CHECK(text.find("\"grade\"") == std::string::npos);

            const std::optional<saved_settings> parsed { settings_from_json(text) };
            WSC_CHECK(parsed.has_value());
            if (parsed.has_value()
                && !parsed->user_rules.rules.empty())
                WSC_CHECK(parsed->user_rules.rules.front().grade == user_artifact_rule {}.grade);
        }

        WSC_TEST("settings: unknown keys are ignored")
        {
            const std::string text {
                R"({"version": 7, "future": {"nested": [1, 2, 3]}, "theme": "light", "another": null,)"
                R"( "window": {"valid": true, "x": 10, "dpi": 144},)"
                R"( "user_rules": {"rules": [{"id": "US-9", "enabled":true, "kind":"folder_name", "workspace":"", "pattern": "gen", "color": "red"}], "extra": true}})"
            };
            std::u8string error {};
            const std::optional<saved_settings> parsed { settings_from_json(text, &error) };
            WSC_CHECK(parsed.has_value());
            if (!parsed.has_value())
                return;

            WSC_CHECK(parsed->theme == theme_choice::light);
            WSC_CHECK(parsed->accent_id.empty());
            WSC_CHECK(parsed->language == language_preference::system);
            WSC_CHECK(!parsed->unreviewed_bad_file);
            WSC_CHECK(error.empty());
            WSC_CHECK(parsed->window.valid);
            WSC_CHECK_EQ(std::int32_t { 10 }, parsed->window.x);
            WSC_CHECK_EQ(std::size_t { 1 }, parsed->user_rules.rules.size());
            if (!parsed->user_rules.rules.empty())
            {
                WSC_CHECK(parsed->user_rules.rules.front().id == u8"US-9");
                WSC_CHECK(parsed->user_rules.rules.front().pattern == u8"gen");
                WSC_CHECK(parsed->user_rules.rules.front().kind == user_match_kind::folder_name);
            }
        }

        WSC_TEST("settings: a key with the wrong type falls back alone")
        {
            const std::string text {
                R"({"theme": 3, "accent_id": 23, "language": "unknown", "basis": "logical", "check_medium_by_default": "yes", "hide_protected_rows": true,)"
                R"( "rescan_after_delete": null, "panel_width": "wide", "sidebar_width": -3, "sort_column": 7, "panel_visible": false,)"
                R"( "window": {"valid": true, "x": "1", "y": 5, "width": 5000000000, "height": -1.5},)"
                R"( "last_browse_folder": ["S:\\"],)"
                R"( "recents": [1, {"path": "S:\\a", "pinned": "no", "last_opened": -5, "total_bytes": -3, "workspace_count": 5000000000, "mode": "bogus"}, {"mode": "workspace"}],)"
                R"( "table_columns": [3, {"key": "", "hidden": true}, {"key": "grade", "width": "wide", "hidden": true}]})"
            };
            const std::optional<saved_settings> parsed { settings_from_json(text) };
            WSC_CHECK(parsed.has_value());
            if (!parsed.has_value())
                return;

            const saved_settings defaults {};
            WSC_CHECK(parsed->theme == defaults.theme);
            WSC_CHECK(parsed->accent_id == defaults.accent_id);
            WSC_CHECK(parsed->language == defaults.language);
            WSC_CHECK(parsed->basis == size_basis::logical);
            WSC_CHECK_EQ(defaults.check_medium_by_default, parsed->check_medium_by_default);
            WSC_CHECK(parsed->hide_protected_rows);
            WSC_CHECK_EQ(defaults.rescan_after_delete, parsed->rescan_after_delete);
            WSC_CHECK_EQ(defaults.panel_width, parsed->panel_width);
            WSC_CHECK_EQ(defaults.sidebar_width, parsed->sidebar_width);
            WSC_CHECK(parsed->sort_column == defaults.sort_column);
            // 키 없는 열과 객체가 아닌 항목은 버리고, 틀린 폭은 기본(0)으로 둔다.
            WSC_CHECK_EQ(std::size_t { 1 }, parsed->table_columns.size());
            if (parsed->table_columns.size() == 1)
            {
                WSC_CHECK(parsed->table_columns.front().key == u8"grade");
                WSC_CHECK_EQ(0.0f, parsed->table_columns.front().width);
                WSC_CHECK(parsed->table_columns.front().hidden);
            }
            WSC_CHECK(!parsed->panel_visible);
            WSC_CHECK(parsed->window.valid);
            WSC_CHECK_EQ(std::int32_t { 0 }, parsed->window.x);
            WSC_CHECK_EQ(std::int32_t { 5 }, parsed->window.y);
            WSC_CHECK_EQ(std::int32_t { 0 }, parsed->window.width);
            WSC_CHECK_EQ(std::int32_t { 0 }, parsed->window.height);
            WSC_CHECK(parsed->last_browse_folder.empty());

            // 객체가 아닌 원소와 경로가 빈 항목은 빠지고, 남은 항목도 틀린 키만 기본값이다.
            WSC_CHECK_EQ(std::size_t { 1 }, parsed->recents.size());
            if (!parsed->recents.empty())
            {
                const recent_workspace& recent { parsed->recents.front() };
                WSC_CHECK(recent.path == u8"S:\\a");
                WSC_CHECK(!recent.pinned);
                WSC_CHECK_EQ(std::int64_t { -5 }, recent.last_opened);
                WSC_CHECK_EQ(std::uint64_t { 0 }, recent.total_bytes);
                // uint32를 넘는 작업 영역 수는 잘라 쓰지 않고 모르는 값(0)으로 본다.
                WSC_CHECK_EQ(std::uint32_t { 0 }, recent.workspace_count);
                WSC_CHECK(recent.mode == open_mode::workspace);
            }

            WSC_CHECK(!parsed->unreviewed_bad_file);
        }

        WSC_TEST("settings: malformed rule fields do not silently change a match or drop an exclusion")
        {
            for (const std::string_view rules : {
                R"(false)"
                , R"({"exclusions":false})"
                , R"({"exclusions":[{"id":"EX-1","pattern":"keep"}],"exclusions":[]})"
                , R"({"exclusions":[null]})"
                , R"({"exclusions":[{"pattern":"no id"}]})"
                , R"({"exclusions":[{"id":"","pattern":"no id"}]})"
                , R"({"exclusions":[{"id":"EX-1","pattern":"a","kind":"bogus"}]})"
                , R"({"exclusions":[{"id":"EX-1","pattern":"a","enabled":0}]})"
                , R"({"exclusions":[{"id":"EX-1","pattern":"a","workspace":"ws"}]})"
                , R"({"exclusions":[{"id":"EX-1","pattern":"a\u0000b"}]})"
                , R"({"exclusions":[{"id":"EX-1","pattern":"   "}]})"
                , R"({"exclusions":[{"id":"EX-1","pattern":42}]})"
                , R"({"exclusions":[{"id":"EX-1"}]})"
                , R"({"rules":"x"})"
                , R"({"rules":[{"id":"US-1","pattern":"out","workspace":1,"default_checked":true}]})"
                , R"({"rules":[{"id":"US-1","pattern":"out","kind":"bogus"}]})"
                , R"({"rules":[{"id":"US-1","pattern":"out","enabled":"false"}]})"
                , R"({"rules":[{"id":"US-1","pattern":"out","cost":"unknown"}]})"
                , R"({"disabled_rules":[3]})"
            })
            {
                const std::string text { std::string { R"({"user_rules":)" } + std::string { rules } + "}" };
                std::u8string error {};
                const auto parsed { settings_from_json(text, &error) };
                WSC_CHECK(parsed && parsed->user_rules.empty());
                WSC_CHECK(parsed && parsed->unreviewed_bad_file.has_value());
                WSC_CHECK(!error.empty());
            }
        }

        WSC_TEST("settings: partial recovery preserves the original, surviving protections and warning across launches")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            const std::filesystem::path previous { folder.path() / L"settings.json.bad" };
            const std::filesystem::path backup { folder.path() / L"settings.json.bad.1" };
            const std::string text {
                R"({"theme":"dark","user_rules":{"exclusions":[{"pattern":"missing id"},)"
                R"({"id":"EX-1","pattern":"keep","kind":"folder_name","enabled":true,"workspace":""},)"
                R"({"id":"EX-1","pattern":"duplicate","kind":"folder_name","enabled":true,"workspace":""}],)"
                R"("rules":[{"id":"US-1","pattern":"gen","kind":"folder_name","enabled":true,"workspace":""}],"disabled_rules":["OT-01",3]}})"
            };
            write_bytes(previous, "old");
            write_bytes(path, text);
            const settings_load_result first { load_settings(path.native()) };
            WSC_CHECK(first.found && first.ok && first.damaged);
            WSC_CHECK(first.moved_to == backup.native());
            WSC_CHECK(read_bytes(previous) == "old");
            WSC_CHECK(read_bytes(backup) == text);
            WSC_CHECK(first.settings.theme == theme_choice::dark);
            WSC_CHECK(first.settings.unreviewed_bad_file == u8"settings.json.bad.1");
            const user_rule_set& restored { first.settings.user_rules };
            WSC_CHECK(restored.rules.size() == 1 && restored.rules.front().pattern == u8"gen");
            WSC_CHECK(restored.exclusions.size() == 1 && restored.exclusions.front().pattern == u8"keep");
            WSC_CHECK(restored.disabled_rules.size() == 1 && restored.disabled_rules.front() == u8"OT-01");

            const settings_load_result again { load_settings(path.native()) };
            WSC_CHECK(again.found && again.ok && !again.damaged);
            WSC_CHECK(again.moved_to.empty());
            check_same(first.settings, again.settings);
        }

        WSC_TEST("settings: ambiguous or incomplete matches cannot become active during recovery")
        {
            for (const std::string_view rule : {
                R"({"id":"US-1","pattern":"a","enabled":true,"workspace":"","default_checked":true})"
                , R"({"id":"US-1","pattern":"a","kind":"folder_name","workspace":"","default_checked":true})"
                , R"({"id":"US-1","pattern":"a","kind":"folder_name","enabled":true,"default_checked":true})"
                , R"({"id":"US-1","pattern":"a","kind":"folder_name","enabled":true,"workspace":"C:\\ws","workspace":""})"
                , R"({"id":"US-1","pattern":"a","kind":"folder_name","enabled":false,"enabled":true,"workspace":""})"
                , R"({"id":"US-1","pattern":"a","\u0070attern":"*","kind":"folder_name","enabled":true,"workspace":""})"
                , R"({"id":"US-1","pattern":"a","kind":"file_name","kind":"folder_name","enabled":true,"workspace":""})"
                , R"({"id":"US-1","pattern":"a","kind":"folder_name","enabled":true,"workspace":"","default_checked":false,"default_checked":true})"
                , R"({"id":"US-1","pattern":"a","kind":"folder_name","enabled":true,"workspace":"","cost":"bogus"})"
                , R"({"id":"US-1","pattern":"a","kind":"folder_name","enabled":true,"workspace":42})"
            })
            {
                const std::string text {
                    std::string { R"({"user_rules":{"rules":[)" } + std::string { rule }
                    + R"(],"exclusions":[{"id":"EX-1","kind":"folder_name","enabled":true,"pattern":"keep","workspace":""}]}})"
                };
                const auto parsed { settings_from_json(text) };
                WSC_CHECK(parsed && parsed->unreviewed_bad_file.has_value());
                WSC_CHECK(parsed && parsed->user_rules.rules.empty());
                WSC_CHECK(parsed && parsed->user_rules.exclusions.size() == 1);
            }
        }

        WSC_TEST("settings: recovering again keeps the warning and both originals")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            const std::filesystem::path first { folder.path() / L"settings.json.bad" };
            const std::string text { R"({"unreviewed_bad_file":"settings.json.bad","user_rules":{"rules":false}})" };
            write_bytes(first, "pending");
            write_bytes(path, text);
            const settings_load_result recovered { load_settings(path.native()) };
            WSC_CHECK(recovered.ok && recovered.damaged);
            WSC_CHECK(read_bytes(first) == "pending");
            WSC_CHECK(read_bytes(folder.path() / L"settings.json.bad.1") == text);
            WSC_CHECK(recovered.settings.unreviewed_bad_file == u8"");
            WSC_CHECK(load_settings(path.native()).settings.unreviewed_bad_file == u8"");
        }

        WSC_TEST("settings: if the recovered file cannot replace the original, saving stays blocked")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            const std::string text { R"({"user_rules":{"rules":false}})" };
            write_bytes(path, text);
            // 읽기·복사는 되지만 바꿔 끼울 수 없는 상태다.
            const HANDLE locked { CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
            WSC_CHECK(locked != INVALID_HANDLE_VALUE);
            if (locked == INVALID_HANDLE_VALUE)
                return;
            const settings_load_result blocked { load_settings(path.native()) };
            const settings_load_result again { load_settings(path.native()) };
            CloseHandle(locked);
            WSC_CHECK(!blocked.ok && blocked.damaged && blocked.moved_to.empty());
            WSC_CHECK(!again.ok && again.damaged && again.moved_to.empty());
            WSC_CHECK(read_bytes(path) == text);
            WSC_CHECK(!std::filesystem::exists(folder.path() / L"settings.json.bad"));
            WSC_CHECK(!std::filesystem::exists(folder.path() / L"settings.json.bad.1"));
            const settings_load_result retried { load_settings(path.native()) };
            WSC_CHECK(retried.ok && retried.settings.unreviewed_bad_file.has_value());
            WSC_CHECK(read_bytes(folder.path() / L"settings.json.bad") == text);
        }

        WSC_TEST("settings: invalid in-memory rule data never overwrites saved exclusions")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            saved_settings settings { full_settings() };
            WSC_CHECK(save_settings(path.native(), settings));
            const std::string original { read_bytes(path) };
            settings.user_rules.rules.front().pattern.push_back(static_cast<char8_t>(0xff));
            WSC_CHECK(!save_settings(path.native(), settings));
            settings.user_rules.rules.front().pattern.clear();
            WSC_CHECK(!save_settings(path.native(), settings));
            settings.user_rules.rules.front().pattern = u8"out";
            settings.user_rules.rules.front().grade = static_cast<confidence>(200);
            WSC_CHECK(!save_settings(path.native(), settings));
            settings = full_settings();
            settings.user_rules.rules.front().workspace.push_back(static_cast<char8_t>(0xff));
            WSC_CHECK(!save_settings(path.native(), settings));
            WSC_CHECK(read_bytes(path) == original);
        }

        WSC_TEST("settings: a stale window cannot erase a new warning or silently repair a damaged file")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            settings_session first {};
            settings_session other {};
            saved_settings before { first.load(path.native()).settings };
            before.user_rules.exclusions.push_back({ .id = u8"EX-1", .pattern = u8"dir", .workspace = u8"C:\\other", .locked_base = u8"C:\\ws" });
            WSC_CHECK(first.save(path.native(), before));
            WSC_CHECK(first.protection_current(path.native(), nullptr));
            saved_settings next { other.load(path.native()).settings };
            next.unreviewed_bad_file = u8"settings.json.bad";
            WSC_CHECK(other.save(path.native(), next));
            WSC_CHECK(!first.save(path.native(), before));
            WSC_CHECK(load_settings(path.native()).settings.unreviewed_bad_file == next.unreviewed_bad_file);
            write_bytes(path, "{");
            WSC_CHECK(!other.protection_current(path.native(), nullptr));
            WSC_CHECK(!other.save(path.native(), next));
            WSC_CHECK(read_bytes(path) == "{");
            WSC_CHECK(!std::filesystem::exists(folder.path() / L"settings.json.bad"));
        }

        WSC_TEST("settings: a writer in progress is a read failure and never triggers recovery")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            write_bytes(path, "{");
            const HANDLE writer {
                CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE
                    , nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr
                )
            };

            WSC_CHECK(writer != INVALID_HANDLE_VALUE);
            if (writer == INVALID_HANDLE_VALUE)
                return;
            const settings_load_result result { load_settings(path.native()) };
            CloseHandle(writer);
            WSC_CHECK(result.found && !result.ok && !result.damaged);
            WSC_CHECK(result.moved_to.empty());
            WSC_CHECK(read_bytes(path) == "{");
        }

        WSC_TEST("settings: worker checks keep the original protections and allow layout changes")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            saved_settings saved {};
            saved.user_rules.exclusions.push_back({ .id = u8"EX-1", .pattern = u8"keep" });
            WSC_CHECK(save_settings(path.native(), saved));
            settings_session window {};
            WSC_CHECK(window.load(path.native()).ok);
            const auto check { window.make_protection_check(path.native()) };
            std::u8string error { u8"earlier failure" };
            WSC_CHECK(check(error) && error.empty());
            WSC_CHECK(check(error));

            settings_session other {};
            WSC_CHECK(other.load(path.native()).ok);
            saved.window.x = 450;
            saved.sidebar_width = 320.0f;
            WSC_CHECK(other.save(path.native(), saved));
            WSC_CHECK(check(error) && error.empty());
            WSC_CHECK(check(error));

            // 파일 크기와 시각이 같아도 규칙은 달라질 수 있다. 원래 창에서 다시 읽어도 이동 시작 시점과 비교한다.
            const auto time { std::filesystem::last_write_time(path) };
            const auto bytes { std::filesystem::file_size(path) };
            saved.user_rules.exclusions.front().pattern = u8"data";
            WSC_CHECK(other.save(path.native(), saved));
            std::filesystem::last_write_time(path, time);
            WSC_CHECK(std::filesystem::file_size(path) == bytes);
            WSC_CHECK(window.load(path.native()).ok);
            WSC_CHECK(window.protection_current(path.native(), &error));
            bool current { true };
            std::jthread worker { [&] { current = check(error); } };
            worker.join();
            WSC_CHECK(!current && !error.empty());
            WSC_CHECK(!check(error));

            saved.user_rules.exclusions.front().pattern = u8"keep";
            WSC_CHECK(other.save(path.native(), saved));
            WSC_CHECK(check(error) && error.empty());
            saved.unreviewed_bad_file = u8"settings.json.bad";
            WSC_CHECK(other.save(path.native(), saved));
            WSC_CHECK(!check(error) && !error.empty());
        }

        WSC_TEST("settings: worker checks always read the file and never repair damaged settings")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            WSC_CHECK(save_settings(path.native(), {}));
            const auto create_check = [&]
            {
                settings_session window {};
                WSC_CHECK(window.load(path.native()).ok);
                return window.make_protection_check(path.native());
            };
            const auto check { create_check() };
            std::u8string error {};
            // 첫 비교의 캐시도 비어 있다. 빈 파일을 이미 읽은 파일로 보지 않는다.
            for (const std::string_view text : { "", "{", R"({"user_rules":{"rules":false}})" })
            {
                write_bytes(path, std::string { text });
                WSC_CHECK(!check(error) && !error.empty());
                WSC_CHECK(!check(error));
                WSC_CHECK(read_bytes(path) == text);
                WSC_CHECK(!std::filesystem::exists(folder.path() / L"settings.json.bad"));
            }
            WSC_CHECK(save_settings(path.native(), {}));
            WSC_CHECK(check(error) && error.empty());
            std::filesystem::rename(path, folder.path() / L"elsewhere.json");
            WSC_CHECK(!check(error) && !error.empty());
        }

        WSC_TEST("settings: an initially empty session cannot erase a recovery pending in another window")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            settings_session earlier {};
            settings_session recovering {};
            WSC_CHECK(!earlier.load(path.native()).found);
            WSC_CHECK(earlier.protection_current(path.native(), nullptr));
            const auto check { earlier.make_protection_check(path.native()) };
            std::u8string error {};
            WSC_CHECK(check(error) && check(error));
            write_bytes(path, "{");
            const settings_load_result moved { recovering.load(path.native()) };
            WSC_CHECK(!moved.ok && !moved.moved_to.empty());
            // 다른 창이 .bad를 만든 뒤 표시를 쓰기 전에 끝나도 첫 창이 새 파일을 만들어서는 안 된다.
            WSC_CHECK(!check(error) && !error.empty());
            WSC_CHECK(!earlier.protection_current(path.native(), &error));
            WSC_CHECK(!error.empty());
            WSC_CHECK(!earlier.save(path.native(), {}));
            WSC_CHECK(!std::filesystem::exists(path));
            WSC_CHECK(read_bytes(folder.path() / L"settings.json.bad") == "{");

            // .bad를 이미 본 새 창은 확인 뒤 표시를 지울 수 있다. 그 사이 .bad.1이 생기면 다시 막는다.
            WSC_CHECK(!earlier.load(path.native()).found);
            WSC_CHECK(earlier.protection_current(path.native(), &error));
            WSC_CHECK(error.empty());
            write_bytes(path, "[");
            WSC_CHECK(!recovering.load(path.native()).moved_to.empty());
            WSC_CHECK(!earlier.save(path.native(), {}));
            saved_settings marked {};
            marked.unreviewed_bad_file = u8"settings.json.bad.1";
            WSC_CHECK(recovering.save(path.native(), marked));
            WSC_CHECK(load_settings(path.native()).settings.unreviewed_bad_file == marked.unreviewed_bad_file);
        }

        WSC_TEST("settings: a path that cannot round trip through UTF-8 cannot overwrite another file")
        {
            const temp_folder folder {};
            const std::filesystem::path other { folder.path() / L"settings-\uFFFD.json" };
            const std::wstring bad { L"settings-" + std::wstring(1, static_cast<wchar_t>(0xd800)) + L".json" };
            write_bytes(other, "other file");
            std::u8string error {};
            WSC_CHECK(!save_settings((folder.path() / bad).native(), {}, &error));
            WSC_CHECK(!error.empty());
            WSC_CHECK(read_bytes(other) == "other file");
        }

        WSC_TEST("settings: a save over the read limit keeps the prior file")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            saved_settings settings { full_settings() };
            WSC_CHECK(save_settings(path.native(), settings));
            const std::string original { read_bytes(path) };
            settings.user_rules.exclusions.front().note.assign(16 * 1024 * 1024, u8'x');
            std::u8string error {};
            WSC_CHECK(!save_settings(path.native(), settings, &error));
            WSC_CHECK(!error.empty());
            WSC_CHECK(read_bytes(path) == original);
        }

        WSC_TEST("settings: malformed json is reported")
        {
            std::u8string error {};
            WSC_CHECK(!settings_from_json("{ \"theme\": ", &error).has_value());
            WSC_CHECK(!error.empty());

            error.clear();
            WSC_CHECK(!settings_from_json("[]", &error).has_value());
            WSC_CHECK(!error.empty());
            WSC_CHECK(!settings_from_json("", nullptr).has_value());
            WSC_CHECK(!settings_from_json(std::string { "{}" } + '\0' + R"({"user_rules":{}})").has_value());
        }

        WSC_TEST("settings: missing file loads defaults")
        {
            const temp_folder folder {};
            const settings_load_result result { load_settings((folder.path() / L"없는 폴더" / L"settings.json").native()) };
            WSC_CHECK(!result.found);
            WSC_CHECK(result.ok);
            WSC_CHECK(result.error.empty());
            WSC_CHECK(result.settings.theme == theme_choice::system);
            WSC_CHECK(result.settings.recents.empty());
        }

        WSC_TEST("settings: broken file is moved to .bad")
        {
            const temp_folder folder {};
            const std::filesystem::path path { folder.path() / L"settings.json" };
            const std::filesystem::path backup { folder.path() / L"settings.json.bad" };

            write_bytes(path, "{ \"theme\": \"dark\", ");
            const settings_load_result first { load_settings(path.native()) };
            WSC_CHECK(first.found);
            WSC_CHECK(!first.ok);
            WSC_CHECK(!first.error.empty());
            WSC_CHECK(first.settings.theme == theme_choice::system);
            WSC_CHECK(!std::filesystem::exists(path));
            WSC_CHECK(read_bytes(backup) == "{ \"theme\": \"dark\", ");

            // 두 번째로 깨져도 앞선 .bad를 덮지 않는다(s3o 검토 A A5). 앞선 .bad가 사용자 예외가 든 원본일 수 있다 — 깨져서
            // 옮긴 실행은 기본값 파일을 새로 쓰고, 그 파일이 다시 깨지면 기본값뿐인 파일이 원본을 덮었다. 비어 있는 다음 이름을 쓴다.
            // 최상위가 객체가 아닌 것도 통째로 깨진 것이다.
            write_bytes(path, "[1, 2]");
            const settings_load_result second { load_settings(path.native()) };
            WSC_CHECK(second.found);
            WSC_CHECK(!second.ok);
            WSC_CHECK(!std::filesystem::exists(path));
            WSC_CHECK(read_bytes(backup) == "{ \"theme\": \"dark\", ");
            const std::filesystem::path second_backup { folder.path() / L"settings.json.bad.1" };
            WSC_CHECK(read_bytes(second_backup) == "[1, 2]");
            WSC_CHECK(second.moved_to == second_backup.native());

            // 비어 있는 파일(쓰다 끊긴 파일)도 같다.
            write_bytes(path, "");
            const settings_load_result third { load_settings(path.native()) };
            WSC_CHECK(!third.ok);
            WSC_CHECK(read_bytes(backup) == "{ \"theme\": \"dark\", ");
            WSC_CHECK(read_bytes(second_backup) == "[1, 2]");
            WSC_CHECK(std::filesystem::exists(folder.path() / L"settings.json.bad.2"));
            WSC_CHECK(!std::filesystem::exists(path));

            // 비어 있는 이름이 없으면 옮기지 않고 원본을 그 자리에 둔다(그 실행은 저장하지 않는다 — damaged_kept).
            for (int index { 3 }; index <= 99; ++index)
                write_bytes(folder.path() / (L"settings.json.bad." + std::to_wstring(index)), "old");
            write_bytes(path, "{ full");
            const settings_load_result full { load_settings(path.native()) };
            WSC_CHECK(!full.ok && full.damaged);
            WSC_CHECK(full.moved_to.empty());
            WSC_CHECK(read_bytes(path) == "{ full");
            WSC_CHECK(read_bytes(folder.path() / L"settings.json.bad.99") == "old");

            // 일부만 복구할 때도 원본 보관이 먼저다. 보관하지 못하면 새 설정으로 바꾸지 않는다.
            const std::string partial { R"({"user_rules":{"exclusions":[{"pattern":"no id"}]}})" };
            write_bytes(path, partial);
            const settings_load_result blocked { load_settings(path.native()) };
            WSC_CHECK(!blocked.ok && blocked.damaged && blocked.moved_to.empty());
            WSC_CHECK(read_bytes(path) == partial);
            WSC_CHECK(read_bytes(backup) == "{ \"theme\": \"dark\", ");
        }

        WSC_TEST("fix: 설정의 묶인 루트 예외 locked_base가 절대 경로가 아니면 범위를 덮지 않는다")
        {
            const std::string text {
                "{ \"version\": 1, \"user_rules\": { \"exclusions\": ["
                "{ \"id\": \"EX-1\", \"enabled\": true, \"kind\": \"folder_name\", \"pattern\": \".vs\", \"workspace\": \"C:\\\\ws\", \"locked_base\": \"relative\\\\path\" },"
                "{ \"id\": \"EX-2\", \"enabled\": true, \"kind\": \"folder_name\", \"pattern\": \"out\", \"workspace\": \"C:\\\\other\", \"locked_base\": \"C:\\\\ws\" }"
                "] } }"
            };
            const std::optional<saved_settings> parsed { settings_from_json(text) };
            WSC_CHECK(parsed.has_value());
            if (parsed.has_value())
            {
                WSC_CHECK(parsed->user_rules.exclusions.size() == 2);
                if (parsed->user_rules.exclusions.size() == 2)
                {
                    // 상대 경로는 기준 폴더가 될 수 없다. 범위를 그대로 두고 묶임 표시도 버린다.
                    WSC_CHECK(parsed->user_rules.exclusions[0].workspace == u8"C:\\ws");
                    WSC_CHECK(parsed->user_rules.exclusions[0].locked_base.empty());
                    // 절대 경로면 범위를 기준 폴더로 둔다(손으로 고친 범위가 보호를 풀지 못한다).
                    WSC_CHECK(parsed->user_rules.exclusions[1].workspace == u8"C:\\ws");
                    WSC_CHECK(parsed->user_rules.exclusions[1].locked_base == u8"C:\\ws");
                }
            }
        }

        WSC_TEST("settings: save is atomic and reloads")
        {
            const temp_folder folder {};
            // 없는 폴더 두 단계 아래에 저장한다. 처음 실행과 같다.
            const std::filesystem::path directory { folder.path() / L"앱 데이터" / L"plumi" };
            const std::filesystem::path path { directory / L"settings.json" };

            saved_settings settings { full_settings() };
            std::u8string error {};
            WSC_CHECK(save_settings(path.native(), settings, &error));
            WSC_CHECK(error.empty());

            const settings_load_result first { load_settings(path.native()) };
            WSC_CHECK(first.found);
            WSC_CHECK(first.ok);
            check_same(settings, first.settings);

            // 다시 저장하면 바꿔 끼운다. 임시 파일이 남지 않아야 한다.
            settings.theme = theme_choice::light;
            settings.recents.pop_back();
            settings.user_rules.disabled_rules.clear();
            WSC_CHECK(save_settings(path.native(), settings, &error));

            const settings_load_result second { load_settings(path.native()) };
            WSC_CHECK(second.ok);
            check_same(settings, second.settings);

            std::size_t file_count { 0 };
            for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator { directory })
            {
                ++file_count;
                WSC_CHECK(entry.path().filename() == L"settings.json");
            }
            WSC_CHECK_EQ(std::size_t { 1 }, file_count);
        }

        WSC_TEST("settings: save reports an unusable path")
        {
            const temp_folder folder {};
            // 같은 이름의 파일이 있어 폴더를 만들 수 없다.
            write_bytes(folder.path() / L"blocker", "x");
            std::u8string error {};
            WSC_CHECK(!save_settings((folder.path() / L"blocker" / L"settings.json").native(), saved_settings {}, &error));
            WSC_CHECK(!error.empty());

            error.clear();
            WSC_CHECK(!save_settings(L"", saved_settings {}, &error));
            WSC_CHECK(!error.empty());
        }
    }
}
