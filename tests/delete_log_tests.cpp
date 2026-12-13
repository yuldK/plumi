#include "test_support.h"

#include "infrastructure/win32/delete_log.h"

#include <windows.h>

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace wsc {
    namespace {
        using json = nlohmann::json;

        // GetTempPathW 아래의 고유 폴더다. 이름에 한글을 넣어 wide 경로도 함께 거친다.
        class log_folder
        {
        public:
            log_folder()
            {
                static int counter { 0 };
                wchar_t base[MAX_PATH + 1] {};
                const DWORD length { GetTempPathW(MAX_PATH + 1, base) };
                path_ = std::filesystem::path { std::wstring { base, length } }
                    / (L"wsc-기록-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
            }

            log_folder(const log_folder&) = delete;
            log_folder& operator=(const log_folder&) = delete;

            ~log_folder()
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

        [[nodiscard]] std::vector<std::string> read_lines(const std::filesystem::path& path)
        {
            std::ifstream stream { path, std::ios::binary };
            const std::string text { std::istreambuf_iterator<char> { stream }, std::istreambuf_iterator<char> {} };
            std::vector<std::string> lines {};
            std::size_t start { 0 };
            while (start < text.size())
            {
                const std::size_t end { text.find('\n', start) };
                if (end == std::string::npos)
                {
                    lines.push_back(text.substr(start));
                    break;
                }
                lines.push_back(text.substr(start, end - start));
                start = end + 1;
            }
            return lines;
        }

        [[nodiscard]] std::string plain(const std::u8string_view text)
        {
            return std::string { text.begin(), text.end() };
        }

        // 2026-12-13 05:12:30.123 UTC
        [[nodiscard]] std::chrono::system_clock::time_point fixed_time()
        {
            using namespace std::chrono;
            return sys_days { year { 2026 } / December / 13 } + hours { 5 } + minutes { 12 } + seconds { 30 } + milliseconds { 123 };
        }

        [[nodiscard]] std::vector<delete_report_item> sample_report()
        {
            std::vector<delete_report_item> report {};
            const delete_outcome outcomes[] {
                delete_outcome::recycled
                , delete_outcome::recycled
                , delete_outcome::permanent_fallback
                , delete_outcome::failed
                , delete_outcome::skipped_revalidation
                , delete_outcome::cancelled
            };
            std::uint64_t bytes { 100 };
            for (const delete_outcome outcome : outcomes)
            {
                delete_report_item entry {};
                entry.item.path = L"S:\\작업\\build-" + std::to_wstring(bytes);
                entry.item.allocated_bytes = bytes;
                entry.item.rule_id = outcome == delete_outcome::failed ? u8"US-2" : u8"CM-01";
                entry.outcome = outcome;
                if (outcome == delete_outcome::failed)
                {
                    entry.hresult = static_cast<std::int32_t>(0x80070020);
                    entry.win32_error = 32;
                    entry.message = u8"다른 프로세스가 파일을 쓰고 있습니다.";
                }
                report.push_back(std::move(entry));
                bytes *= 2;
            }
            return report;
        }

        WSC_TEST("delete log: folder follows the settings path")
        {
            WSC_CHECK(delete_log_directory(L"C:\\x\\settings.json") == L"C:\\x\\logs");
            WSC_CHECK(delete_log_directory(L"C:/x/y/settings.json") == L"C:/x/y/logs");
            WSC_CHECK(delete_log_directory(L"settings.json") == L"logs");
            WSC_CHECK(delete_log_directory(L"").empty());

            WSC_CHECK(delete_log_file_path(L"C:\\x\\logs", fixed_time()) == L"C:\\x\\logs\\delete-20261213.jsonl");
            WSC_CHECK(delete_log_file_path(L"C:\\x\\logs\\", fixed_time()) == L"C:\\x\\logs\\delete-20261213.jsonl");
        }

        WSC_TEST("delete log: result names are fixed ascii")
        {
            WSC_CHECK(delete_log_result_name(delete_outcome::recycled) == u8"moved");
            WSC_CHECK(delete_log_result_name(delete_outcome::permanent_fallback) == u8"permanent");
            WSC_CHECK(delete_log_result_name(delete_outcome::failed) == u8"failed");
            WSC_CHECK(delete_log_result_name(delete_outcome::skipped_revalidation) == u8"skipped");
            WSC_CHECK(delete_log_result_name(delete_outcome::cancelled) == u8"cancelled");
        }

        WSC_TEST("delete log: one line carries items and totals")
        {
            const delete_log_entry entry {
                make_delete_log_entry(L"S:\\작업", open_mode::folder_of_workspaces, sample_report(), fixed_time())
            };
            WSC_CHECK_EQ(std::size_t { 6 }, entry.items.size());

            const std::string line { delete_log_line(entry) };
            WSC_CHECK(line.find('\n') == std::string::npos);

            const json document = json::parse(line, nullptr, false);
            WSC_CHECK(document.is_object());
            if (!document.is_object())
                return;

            WSC_CHECK(document.value("version", 0) == 1);
            WSC_CHECK(document.value("time", std::string {}) == "2026-12-13T05:12:30.123Z");
            WSC_CHECK(document.value("workspace", std::string {}) == plain(u8"S:\\작업"));
            WSC_CHECK(document.value("mode", std::string {}) == "folder_of_workspaces");

            const json& items { document.at("items") };
            WSC_CHECK(items.is_array());
            WSC_CHECK_EQ(std::size_t { 6 }, items.size());
            if (items.size() == 6)
            {
                WSC_CHECK(items[0].value("path", std::string {}) == plain(u8"S:\\작업\\build-100"));
                WSC_CHECK(items[0].value("bytes", std::uint64_t { 0 }) == 100);
                WSC_CHECK(items[0].value("rule_id", std::string {}) == "CM-01");
                WSC_CHECK(items[0].value("result", std::string {}) == "moved");
                WSC_CHECK(items[2].value("result", std::string {}) == "permanent");
                WSC_CHECK(items[3].value("result", std::string {}) == "failed");
                WSC_CHECK(items[3].value("rule_id", std::string {}) == "US-2");
                WSC_CHECK(items[3].value("win32_error", 0u) == 32u);
                WSC_CHECK(items[3].value("hresult", 0) == static_cast<std::int32_t>(0x80070020));
                WSC_CHECK(items[3].value("message", std::string {}) == plain(u8"다른 프로세스가 파일을 쓰고 있습니다."));
                WSC_CHECK(items[4].value("result", std::string {}) == "skipped");
                WSC_CHECK(items[5].value("result", std::string {}) == "cancelled");
            }

            const json& totals { document.at("totals") };
            WSC_CHECK(totals.value("items", 0) == 6);
            WSC_CHECK(totals.value("bytes", std::uint64_t { 0 }) == 100 + 200 + 400 + 800 + 1600 + 3200);
            WSC_CHECK(totals.value("moved", 0) == 2);
            WSC_CHECK(totals.value("moved_bytes", std::uint64_t { 0 }) == 300);
            WSC_CHECK(totals.value("permanent", 0) == 1);
            WSC_CHECK(totals.value("permanent_bytes", std::uint64_t { 0 }) == 400);
            WSC_CHECK(totals.value("failed", 0) == 1);
            WSC_CHECK(totals.value("skipped", 0) == 1);
            WSC_CHECK(totals.value("cancelled", 0) == 1);
        }

        WSC_TEST("delete log: append adds one line per run")
        {
            const log_folder folder {};
            const std::filesystem::path directory { folder.path() / L"logs" };

            delete_log_entry first { make_delete_log_entry(L"S:\\작업", open_mode::workspace, sample_report(), fixed_time()) };
            std::u8string error {};
            std::wstring written {};
            WSC_CHECK(append_delete_log(directory.native(), first, &error, &written));
            WSC_CHECK(error.empty());
            WSC_CHECK(written == (directory / L"delete-20261213.jsonl").native());

            delete_log_entry second { first };
            second.items.resize(1);
            second.workspace = u8"D:\\두 번째";
            WSC_CHECK(append_delete_log(directory.native(), second, &error));

            const std::vector<std::string> lines { read_lines(written) };
            WSC_CHECK_EQ(std::size_t { 2 }, lines.size());
            if (lines.size() == 2)
            {
                const json one = json::parse(lines[0], nullptr, false);
                const json two = json::parse(lines[1], nullptr, false);
                WSC_CHECK(one.is_object());
                WSC_CHECK(two.is_object());
                if (one.is_object()
                    && two.is_object())
                {
                    WSC_CHECK(one.value("mode", std::string {}) == "workspace");
                    WSC_CHECK_EQ(std::size_t { 6 }, one.at("items").size());
                    WSC_CHECK(two.value("workspace", std::string {}) == plain(u8"D:\\두 번째"));
                    WSC_CHECK_EQ(std::size_t { 1 }, two.at("items").size());
                    WSC_CHECK(two.at("totals").value("items", 0) == 1);
                }
            }
        }

        WSC_TEST("delete log: an empty time is stamped with now")
        {
            const log_folder folder {};
            const std::filesystem::path directory { folder.path() / L"logs" };

            const auto before { std::chrono::system_clock::now() };
            std::wstring written {};
            WSC_CHECK(append_delete_log(directory.native(), delete_log_entry {}, nullptr, &written));
            const auto after { std::chrono::system_clock::now() };
            // 자정을 넘는 순간에 돌면 둘 중 하나의 날짜와 맞는다.
            WSC_CHECK(written == delete_log_file_path(directory.native(), before)
                || written == delete_log_file_path(directory.native(), after));

            const std::vector<std::string> lines { read_lines(written) };
            WSC_CHECK_EQ(std::size_t { 1 }, lines.size());
            if (!lines.empty())
                WSC_CHECK(lines.front().find("\"1970-") == std::string::npos);

            std::u8string error {};
            WSC_CHECK(!append_delete_log(L"", delete_log_entry {}, &error));
            WSC_CHECK(!error.empty());
        }

        WSC_TEST("delete log: event names are fixed ascii and a line without event is a result")
        {
            WSC_CHECK(delete_log_event_name(delete_log_event::plan) == u8"plan");
            WSC_CHECK(delete_log_event_name(delete_log_event::result) == u8"result");
            WSC_CHECK(delete_log_entry {}.event == delete_log_event::result);
            const json document = json::parse(delete_log_line(make_delete_log_entry(L"S:\\작업", open_mode::workspace, sample_report(), fixed_time())), nullptr, false);
            WSC_CHECK(document.is_object() && document.value("event", std::string {}) == "result");
        }

        WSC_TEST("delete log: a run writes a plan line before moving and a result line after")
        {
            const log_folder folder {};
            const std::filesystem::path directory { folder.path() / L"logs" };

            // 옮기기 전에 남기는 계획 줄이다. 결과(result)·오류 칸 없이 경로·크기·규칙만 있다.
            std::vector<delete_item> planned {};
            for (const delete_report_item& entry : sample_report())
                planned.push_back(entry.item);
            const delete_log_entry plan { make_delete_plan_log_entry(L"S:\\작업", open_mode::workspace, planned, fixed_time()) };
            WSC_CHECK(plan.event == delete_log_event::plan);
            std::u8string error {};
            std::wstring written {};
            WSC_CHECK(append_delete_log(directory.native(), plan, &error, &written));
            WSC_CHECK(error.empty());

            // 옮긴 뒤의 결과 줄이다. 같은 날 같은 파일에 이어 붙는다.
            WSC_CHECK(append_delete_log(directory.native(), make_delete_log_entry(L"S:\\작업", open_mode::workspace, sample_report(), fixed_time()), &error));

            const std::vector<std::string> lines { read_lines(written) };
            WSC_CHECK_EQ(std::size_t { 2 }, lines.size());
            if (lines.size() != 2)
                return;
            const json first = json::parse(lines[0], nullptr, false);
            const json second = json::parse(lines[1], nullptr, false);
            WSC_CHECK(first.is_object());
            WSC_CHECK(second.is_object());
            if (first.is_object() == false
                || second.is_object() == false)
                return;

            WSC_CHECK(first.value("event", std::string {}) == "plan");
            WSC_CHECK(first.value("version", 0) == 1);
            WSC_CHECK(first.value("time", std::string {}) == "2026-12-13T05:12:30.123Z");
            const json& items { first.at("items") };
            WSC_CHECK_EQ(std::size_t { 6 }, items.size());
            if (items.size() == 6)
            {
                WSC_CHECK(items[0].value("path", std::string {}) == plain(u8"S:\\작업\\build-100"));
                WSC_CHECK(items[0].value("bytes", std::uint64_t { 0 }) == 100);
                WSC_CHECK(items[0].value("rule_id", std::string {}) == "CM-01");
                WSC_CHECK(items[0].contains("result") == false);
                WSC_CHECK(items[3].contains("message") == false);
            }
            const json& totals { first.at("totals") };
            WSC_CHECK(totals.value("items", 0) == 6);
            WSC_CHECK(totals.value("bytes", std::uint64_t { 0 }) == 100 + 200 + 400 + 800 + 1600 + 3200);
            WSC_CHECK(totals.contains("moved") == false);

            WSC_CHECK(second.value("event", std::string {}) == "result");
            WSC_CHECK(second.at("totals").value("moved", 0) == 2);
        }

        WSC_TEST("delete log: skipped items carry a reason name and old lines without it still read")
        {
            delete_report_item skipped {};
            skipped.item.path = L"C:\\ws\\proj\\build\\other";
            skipped.item.allocated_bytes = 300;
            skipped.item.rule_id = u8"CM-06";
            skipped.outcome = delete_outcome::skipped_revalidation;
            skipped.message = u8"스캔 뒤 새로 생긴 항목(new.txt)이 있습니다.";
            skipped.skip_reason = delete_skip_reason::new_child;
            skipped.skip_detail = L"new.txt";
            delete_report_item moved {};
            moved.item.path = L"C:\\ws\\proj\\.vs";
            moved.item.allocated_bytes = 900;
            moved.item.rule_id = u8"VS-03";
            moved.outcome = delete_outcome::recycled;
            const delete_log_entry entry { make_delete_log_entry(L"C:\\ws\\proj", open_mode::workspace, { skipped, moved }) };
            WSC_CHECK(entry.items.size() == 2 && entry.items[0].reason == delete_skip_reason::new_child && entry.items[0].detail == u8"new.txt");

            const std::string line { delete_log_line(entry) };
            const json parsed { json::parse(line) };
            WSC_CHECK(parsed.at("version").get<int>() == 1);
            WSC_CHECK(parsed.at("items").at(0).value("reason", std::string { "?" }) == "new_child");
            WSC_CHECK(parsed.at("items").at(0).value("detail", std::string {}) == "new.txt");
            WSC_CHECK(parsed.at("items").at(1).value("reason", std::string { "?" }).empty());
            WSC_CHECK(parsed.at("items").at(1).contains("detail") == false);

            // 쓴 줄을 그대로 되읽는다.
            const std::optional<delete_log_entry> round { parse_delete_log_line(line) };
            WSC_CHECK(round.has_value());
            if (round.has_value())
            {
                WSC_CHECK(round->event == delete_log_event::result);
                WSC_CHECK(round->workspace == u8"C:\\ws\\proj");
                // 줄은 밀리초까지 쓴다.
                WSC_CHECK(round->time == std::chrono::floor<std::chrono::milliseconds>(entry.time));
                WSC_CHECK(round->items.size() == 2);
                if (round->items.size() == 2)
                {
                    WSC_CHECK(round->items[0].outcome == delete_outcome::skipped_revalidation);
                    WSC_CHECK(round->items[0].reason == delete_skip_reason::new_child);
                    WSC_CHECK(round->items[0].detail == u8"new.txt");
                    WSC_CHECK(round->items[0].message == skipped.message);
                    WSC_CHECK(round->items[1].outcome == delete_outcome::recycled);
                    WSC_CHECK(round->items[1].reason == delete_skip_reason::none);
                }
            }

            // 까닭 키를 더하기 전의 줄(event도 없다)이다. 건너뛴 항목은 까닭을 모르는 other, 나머지는 none이다.
            const std::string old_line {
                R"({"version":1,"time":"2026-12-01T03:04:05.006Z","workspace":"C:\\ws\\old","mode":"folder_of_workspaces",)"
                R"("items":[{"path":"C:\\ws\\old\\a","bytes":10,"rule_id":"US-1","result":"skipped","hresult":0,"win32_error":0,"message":"m"},)"
                R"({"path":"C:\\ws\\old\\b","bytes":20,"rule_id":"VS-03","result":"moved","hresult":0,"win32_error":0,"message":""}],)"
                R"("totals":{"items":2,"bytes":30}})"
            };
            const std::optional<delete_log_entry> old { parse_delete_log_line(old_line) };
            WSC_CHECK(old.has_value());
            if (old.has_value())
            {
                WSC_CHECK(old->event == delete_log_event::result);
                WSC_CHECK(old->mode == open_mode::folder_of_workspaces);
                WSC_CHECK(old->items.size() == 2);
                if (old->items.size() == 2)
                {
                    WSC_CHECK(old->items[0].outcome == delete_outcome::skipped_revalidation);
                    WSC_CHECK(old->items[0].reason == delete_skip_reason::other);
                    WSC_CHECK(old->items[1].reason == delete_skip_reason::none);
                    WSC_CHECK(old->items[1].bytes == 20);
                }
            }
            WSC_CHECK(parse_delete_log_line("not json").has_value() == false);
            WSC_CHECK(parse_delete_log_line(R"({"version":1})").has_value() == false);
        }
    }
}