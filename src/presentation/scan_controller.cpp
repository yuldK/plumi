#include "presentation/scan_controller.h"
#include "domain/text_catalog.h"

#include "domain/classifier.h"
#include "infrastructure/win32/marker_file_reader.h"
#include "presentation/intents.h"

#include "luil/app/platform_services.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <stop_token>
#include <utility>

namespace wsc {
    namespace {
        // 스캐너의 기본값과 같은 식이다. 진행 카드의 "스레드 N개"에 보인다.
        [[nodiscard]] unsigned default_thread_count() noexcept
        {
            const unsigned hardware { std::thread::hardware_concurrency() };
            return std::clamp(hardware == 0 ? 2U : hardware, 2U, 8U);
        }

        [[nodiscard]] std::u8string exception_text(const std::exception& error)
        {
            const char* const what { error.what() };
            std::u8string text { tr(u8"scan_error.failed") };
            for (const char* cursor { what }; cursor != nullptr && *cursor != '\0'; ++cursor)
                text.push_back(static_cast<char8_t>(*cursor));
            return text;
        }
    }

    scan_controller::scan_controller(post_function post, scan_function scan, judge_gate gate)
        : post_ { std::move(post) }
        , scan_ { std::move(scan) }
        , gate_ { std::move(gate) }
        , progress_ { std::make_shared<scan_progress>() }
    {
        if (scan_ == nullptr)
            scan_ = [](const scan_options& options, scan_progress& progress, const std::stop_token stop) { return scan_workspace(options, progress, stop); };
    }

    scan_controller::~scan_controller()
    {
        stop();
    }

    std::uint64_t scan_controller::start(std::wstring root_path, const classify_options options)
    {
        stop();
        ++generation_;
        thread_count_ = default_thread_count();
        progress_ = std::make_shared<scan_progress>();

        const std::uint64_t generation { generation_ };
        const unsigned threads { thread_count_ };
        worker_ = std::jthread { [post = post_, walk = scan_, progress = progress_, generation, threads, options, root = std::move(root_path)](const std::stop_token stop)
            {
                scan_finished_intent finished {};
                finished.generation = generation;
                try
                {
                    // 사용자를 기다리게 하지 않는 일이다. 실패해도 스캔은 그대로 한다.
                    static_cast<void>(luil::set_background_priority(true));
                    scan_options scan {};
                    scan.root_path = root;
                    scan.thread_count = threads;
                    // 폴더 열기의 사이드바가 스캔 중에 찾은 작업 영역을 찾은 차례대로 보인다(design.md "여러 작업 영역 메인").
                    scan.find_workspaces = options.mode == open_mode::folder_of_workspaces;
                    scan.restricted_root = options.cleanup.has_value();
                    if (options.cleanup && is_browser_cache(options.cleanup->kind))
                        scan.only_root_child = std::filesystem::path { options.cleanup->path }.filename().wstring();
                    auto result { std::make_shared<scan_result>(walk(scan, *progress, stop)) };
                    if (result->cancelled || stop.stop_requested())
                    {
                        finished.cancelled = true;
                    }
                    else
                    {
                        // 폴더 열기로 연 곳 자신이 작업 영역이면 작업 영역 하나로 판정한다. driver는 classes->mode로 알고
                        // 열기 방식·최근 기록·알림을 한 곳(finish_scan)에서 맞춘다.
                        classify_options effective { options };
                        effective.mode = effective_open_mode(*result, options.mode);
                        auto classes { std::make_shared<classification>(classify(*result, effective, make_marker_file_reader(), stop)) };
                        finished.cancelled = stop.stop_requested();
                        finished.result = std::move(result);
                        finished.classes = std::move(classes);
                        finished.options = std::move(effective);
                    }
                }
                catch (const std::exception& error)
                {
                    finished.error = exception_text(error);
                }
                catch (...)
                {
                    finished.error = tr(u8"scan_error.unknown");
                }
                if (post != nullptr)
                    post(luil::app_message { std::move(finished) });
            }
        };
        return generation;
    }

    std::uint64_t scan_controller::reclassify(std::shared_ptr<const scan_result> result, const classify_options options)
    {
        stop();
        ++generation_;
        const std::uint64_t generation { generation_ };
        worker_ = std::jthread { [post = post_, gate = gate_, generation, options, result = std::move(result)](const std::stop_token stop)
            {
                scan_finished_intent finished {};
                finished.generation = generation;
                try
                {
                    if (gate != nullptr)
                        gate(stop);
                    if (result == nullptr)
                    {
                        finished.error = tr(u8"scan_error.no_results");
                    }
                    else
                    {
                        classify_options effective { options };
                        effective.mode = effective_open_mode(*result, options.mode);
                        auto classes { std::make_shared<classification>(classify(*result, effective, make_marker_file_reader(), stop)) };
                        finished.cancelled = stop.stop_requested();
                        finished.result = result;
                        finished.classes = std::move(classes);
                        finished.options = std::move(effective);
                    }
                }
                catch (const std::exception& error)
                {
                    finished.error = exception_text(error);
                }
                catch (...)
                {
                    finished.error = tr(u8"scan_error.classify");
                }
                if (post != nullptr)
                    post(luil::app_message { std::move(finished) });
            }
        };
        return generation;
    }

    void scan_controller::cancel() noexcept
    {
        worker_.request_stop();
    }

    void scan_controller::stop()
    {
        if (worker_.joinable() == false)
            return;
        worker_.request_stop();
        worker_.join();
    }

    scan_progress_snapshot scan_controller::snapshot() const
    {
        return progress_ != nullptr ? progress_->snapshot() : scan_progress_snapshot {};
    }

    std::vector<found_workspace> scan_controller::found_workspaces_since(const std::size_t first) const
    {
        return progress_ != nullptr ? progress_->workspaces_since(first) : std::vector<found_workspace> {};
    }

    unsigned scan_controller::thread_count() const noexcept
    {
        return thread_count_;
    }
}
