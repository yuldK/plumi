#include "infrastructure/win32/delete_log.h"

#include "domain/text_catalog.h"

#include <windows.h>

#include <nlohmann/json.hpp>

#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace wsc {
    namespace {
        using json = nlohmann::ordered_json;

        constexpr int log_format_version { 1 };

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

        [[nodiscard]] std::u8string ascii(const std::string_view text)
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

        [[nodiscard]] std::string_view open_mode_key(const open_mode value) noexcept
        {
            switch (value)
            {
            case open_mode::workspace:
                return "workspace";
            case open_mode::folder_of_workspaces:
                return "folder_of_workspaces";
            }
            return "workspace";
        }

        [[nodiscard]] std::string iso_8601(const std::chrono::system_clock::time_point time)
        {
            const auto milliseconds { std::chrono::floor<std::chrono::milliseconds>(time) };
            const auto days { std::chrono::floor<std::chrono::days>(milliseconds) };
            const std::chrono::year_month_day date { days };
            const std::chrono::hh_mm_ss clock { milliseconds - days };

            char buffer[40] {};
            std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02uT%02d:%02d:%02d.%03dZ"
                , static_cast<int>(date.year())
                , static_cast<unsigned>(date.month())
                , static_cast<unsigned>(date.day())
                , static_cast<int>(clock.hours().count())
                , static_cast<int>(clock.minutes().count())
                , static_cast<int>(clock.seconds().count())
                , static_cast<int>(clock.subseconds().count())
            );
            return buffer;
        }

        // FILE_APPEND_DATA로 연 핸들은 쓸 때마다 끝에 붙는다. 다른 프로세스(두 번째 창)가 같은 파일에
        // 붙여도 줄이 섞이지 않게 한 줄을 WriteFile 한 번으로 쓴다.
        class append_handle
        {
        public:
            explicit append_handle(const std::wstring& path)
                : handle_ {
                    CreateFileW(path.c_str()
                        , FILE_APPEND_DATA | SYNCHRONIZE
                        , FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE
                        , nullptr
                        , OPEN_ALWAYS
                        , FILE_ATTRIBUTE_NORMAL
                        , nullptr
                    )
                }
            {
            }

            append_handle(const append_handle&) = delete;
            append_handle& operator=(const append_handle&) = delete;

            ~append_handle()
            {
                if (valid())
                    CloseHandle(handle_);
            }

            [[nodiscard]] HANDLE get() const noexcept
            {
                return handle_;
            }

            [[nodiscard]] bool valid() const noexcept
            {
                return handle_ != INVALID_HANDLE_VALUE;
            }

        private:
            HANDLE handle_ { INVALID_HANDLE_VALUE };
        };
    }

    std::u8string_view delete_log_event_name(const delete_log_event value) noexcept
    {
        switch (value)
        {
        case delete_log_event::plan:
            return u8"plan";
        case delete_log_event::result:
            return u8"result";
        }
        return u8"result";
    }

    std::u8string_view delete_log_result_name(const delete_outcome value) noexcept
    {
        switch (value)
        {
        case delete_outcome::recycled:
            return u8"moved";
        case delete_outcome::permanent_fallback:
            return u8"permanent";
        case delete_outcome::failed:
            return u8"failed";
        case delete_outcome::skipped_revalidation:
            return u8"skipped";
        case delete_outcome::cancelled:
            return u8"cancelled";
        }
        return u8"failed";
    }

    delete_log_entry make_delete_log_entry(
        const std::wstring_view workspace_root
        , const open_mode mode
        , const std::vector<delete_report_item>& report
        , const std::chrono::system_clock::time_point time
    )
    {
        delete_log_entry entry {
            .time = time
            , .workspace = to_utf8(workspace_root)
            , .mode = mode
        };
        entry.items.reserve(report.size());
        for (const delete_report_item& source : report)
        {
            entry.items.push_back({
                .path = to_utf8(source.item.path)
                , .bytes = source.item.allocated_bytes
                , .rule_id = source.item.rule_id
                , .outcome = source.outcome
                , .hresult = source.hresult
                , .win32_error = source.win32_error
                , .message = source.message
                , .reason = source.skip_reason
                , .detail = to_utf8(source.skip_detail)
            });
        }
        return entry;
    }

    delete_log_entry make_delete_plan_log_entry(
        const std::wstring_view workspace_root
        , const open_mode mode
        , const std::vector<delete_item>& items
        , const std::chrono::system_clock::time_point time
    )
    {
        delete_log_entry entry {
            .event = delete_log_event::plan
            , .time = time
            , .workspace = to_utf8(workspace_root)
            , .mode = mode
        };
        entry.items.reserve(items.size());
        for (const delete_item& source : items)
        {
            entry.items.push_back({
                .path = to_utf8(source.path)
                , .bytes = source.allocated_bytes
                , .rule_id = source.rule_id
            });
        }
        return entry;
    }

    std::wstring delete_log_directory(const std::wstring& settings_path)
    {
        if (settings_path.empty())
            return {};

        const std::size_t separator { settings_path.find_last_of(L"\\/") };
        if (separator == std::wstring::npos)
            return L"logs";
        return settings_path.substr(0, separator + 1) + L"logs";
    }

    std::wstring delete_log_file_path(const std::wstring& directory, const std::chrono::system_clock::time_point time)
    {
        const std::chrono::year_month_day date { std::chrono::floor<std::chrono::days>(time) };
        wchar_t name[32] {};
        std::swprintf(name, std::size(name), L"delete-%04d%02u%02u.jsonl"
            , static_cast<int>(date.year())
            , static_cast<unsigned>(date.month())
            , static_cast<unsigned>(date.day())
        );

        std::wstring path { directory };
        if (!path.empty()
            && path.back() != L'\\'
            && path.back() != L'/')
            path.push_back(L'\\');
        return path + name;
    }

    std::string delete_log_line(const delete_log_entry& entry)
    {
        const bool plan { entry.event == delete_log_event::plan };
        std::uint64_t total_bytes { 0 };
        std::uint64_t moved_bytes { 0 };
        std::uint64_t permanent_bytes { 0 };
        std::uint32_t counts[5] {};

        json items = json::array();
        for (const delete_log_item& item : entry.items)
        {
            total_bytes += item.bytes;
            if (plan)
            {
                // 계획 줄에는 아직 결과가 없다. 결과 칸을 기본값으로 채우면 "failed"처럼 읽혀 거짓이 된다.
                json row = json::object();
                row["path"] = plain(item.path);
                row["bytes"] = item.bytes;
                row["rule_id"] = plain(item.rule_id);
                items.push_back(std::move(row));
                continue;
            }
            const auto index { static_cast<std::size_t>(item.outcome) };
            if (index < std::size(counts))
                ++counts[index];
            if (item.outcome == delete_outcome::recycled)
                moved_bytes += item.bytes;
            else if (item.outcome == delete_outcome::permanent_fallback)
                permanent_bytes += item.bytes;

            json row = json::object();
            row["path"] = plain(item.path);
            row["bytes"] = item.bytes;
            row["rule_id"] = plain(item.rule_id);
            row["result"] = plain(delete_log_result_name(item.outcome));
            row["hresult"] = item.hresult;
            row["win32_error"] = item.win32_error;
            row["message"] = plain(item.message);
            row["reason"] = std::string { delete_skip_reason_key(item.reason) };
            if (item.detail.empty() == false)
                row["detail"] = plain(item.detail);
            items.push_back(std::move(row));
        }

        json totals = json::object();
        totals["items"] = entry.items.size();
        totals["bytes"] = total_bytes;
        if (plan == false)
        {
            totals["moved"] = counts[static_cast<std::size_t>(delete_outcome::recycled)];
            totals["moved_bytes"] = moved_bytes;
            totals["permanent"] = counts[static_cast<std::size_t>(delete_outcome::permanent_fallback)];
            totals["permanent_bytes"] = permanent_bytes;
            totals["failed"] = counts[static_cast<std::size_t>(delete_outcome::failed)];
            totals["skipped"] = counts[static_cast<std::size_t>(delete_outcome::skipped_revalidation)];
            totals["cancelled"] = counts[static_cast<std::size_t>(delete_outcome::cancelled)];
        }

        json line = json::object();
        line["version"] = log_format_version;
        line["event"] = plain(delete_log_event_name(entry.event));
        line["time"] = iso_8601(entry.time);
        line["workspace"] = plain(entry.workspace);
        line["mode"] = open_mode_key(entry.mode);
        line["items"] = std::move(items);
        line["totals"] = std::move(totals);
        // 들여쓰기 없이 한 줄로 쓴다. 깨진 UTF-8(파일 시스템의 짝 없는 서로게이트 등)은 던지지 않고 U+FFFD로 바꾼다.
        return line.dump(-1, ' ', false, json::error_handler_t::replace);
    }

    std::optional<delete_log_entry> parse_delete_log_line(const std::string_view line)
    {
        const json value { json::parse(line, nullptr, false) };
        if (value.is_discarded()
            || value.is_object() == false)
            return std::nullopt;
        const auto text_of = [](const json& object, const char* const key) -> std::string
        {
            const auto found { object.find(key) };
            return found != object.end() && found->is_string() ? found->get<std::string>() : std::string {};
        };
        const auto number_of = [](const json& object, const char* const key) -> std::int64_t
        {
            const auto found { object.find(key) };
            return found != object.end() && found->is_number_integer() ? found->get<std::int64_t>() : 0;
        };

        const auto items { value.find("items") };
        if (items == value.end()
            || items->is_array() == false)
            return std::nullopt;

        delete_log_entry entry {};
        entry.event = text_of(value, "event") == "plan" ? delete_log_event::plan : delete_log_event::result;
        entry.workspace = ascii(text_of(value, "workspace"));
        entry.mode = text_of(value, "mode") == "folder_of_workspaces" ? open_mode::folder_of_workspaces : open_mode::workspace;
        {
            int year { 0 };
            unsigned month { 0 };
            unsigned day { 0 };
            int hour { 0 };
            int minute { 0 };
            int second { 0 };
            int millisecond { 0 };
            const std::string time { text_of(value, "time") };
            if (sscanf_s(time.c_str(), "%d-%u-%uT%d:%d:%d.%dZ", &year, &month, &day, &hour, &minute, &second, &millisecond) == 7)
            {
                const std::chrono::year_month_day date { std::chrono::year { year }, std::chrono::month { month }, std::chrono::day { day } };
                if (date.ok())
                {
                    entry.time = std::chrono::sys_days { date }
                        + std::chrono::hours { hour }
                        + std::chrono::minutes { minute }
                        + std::chrono::seconds { second }
                        + std::chrono::milliseconds { millisecond }
                        ;
                }
            }
        }

        for (const json& row : *items)
        {
            if (row.is_object() == false)
                continue;
            delete_log_item item {};
            item.path = ascii(text_of(row, "path"));
            item.bytes = static_cast<std::uint64_t>(number_of(row, "bytes"));
            item.rule_id = ascii(text_of(row, "rule_id"));
            if (entry.event == delete_log_event::result)
            {
                const std::string result { text_of(row, "result") };
                constexpr delete_outcome outcomes[] {
                    delete_outcome::recycled
                    , delete_outcome::permanent_fallback
                    , delete_outcome::failed
                    , delete_outcome::skipped_revalidation
                    , delete_outcome::cancelled
                };
                item.outcome = delete_outcome::failed;
                for (const delete_outcome outcome : outcomes)
                {
                    if (plain(delete_log_result_name(outcome)) == result)
                        item.outcome = outcome;
                }
                item.hresult = static_cast<std::int32_t>(number_of(row, "hresult"));
                item.win32_error = static_cast<std::uint32_t>(number_of(row, "win32_error"));
                item.message = ascii(text_of(row, "message"));
                item.detail = ascii(text_of(row, "detail"));
                // 옛 줄에는 까닭이 없다. 건너뛴 항목이면 까닭을 모른다는 뜻의 other로 둔다.
                if (row.contains("reason"))
                    item.reason = parse_delete_skip_reason(text_of(row, "reason"));
                else if (item.outcome == delete_outcome::skipped_revalidation)
                    item.reason = delete_skip_reason::other;
            }
            entry.items.push_back(std::move(item));
        }
        return entry;
    }

    bool append_delete_log(
        const std::wstring& directory
        , const delete_log_entry& entry
        , std::u8string* const error
        , std::wstring* const file_path
    )
    {
        if (directory.empty())
        {
            set_error(error, tr(u8"infra.log.missing_path"));
            return false;
        }

        delete_log_entry stamped { entry };
        if (stamped.time == std::chrono::system_clock::time_point {})
            stamped.time = std::chrono::system_clock::now();

        const std::wstring path { delete_log_file_path(directory, stamped.time) };
        if (file_path != nullptr)
            *file_path = path;

        std::error_code folder_error {};
        std::filesystem::create_directories(std::filesystem::path { directory }, folder_error);
        if (folder_error)
        {
            set_error(error, tr(u8"infra.log.mkdir", { { u8"path", to_utf8(directory) } }));
            return false;
        }

        std::string line {};
        try
        {
            line = delete_log_line(stamped);
        }
        catch (const nlohmann::json::exception& exception)
        {
            set_error(error, tr(u8"infra.log.entry", { { u8"error", exception.what() } }));
            return false;
        }
        line.push_back('\n');

        const append_handle file { path };
        if (!file.valid())
        {
            const DWORD code { GetLastError() };
            set_error(error, with_code(tr(u8"infra.log.open", { { u8"path", to_utf8(path) } }), code));
            return false;
        }

        DWORD written { 0 };
        if (WriteFile(file.get(), line.data(), static_cast<DWORD>(line.size()), &written, nullptr) == FALSE
            || written != line.size())
        {
            const DWORD code { GetLastError() };
            set_error(error, with_code(tr(u8"infra.log.write", { { u8"path", to_utf8(path) } }), code));
            return false;
        }
        if (FlushFileBuffers(file.get()) == FALSE)
        {
            const DWORD code { GetLastError() };
            set_error(error, with_code(tr(u8"infra.log.flush", { { u8"path", to_utf8(path) } }), code));
            return false;
        }
        return true;
    }
}
