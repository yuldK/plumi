#include "presentation/rules_preview_controller.h"

#include "infrastructure/win32/marker_file_reader.h"
#include "presentation/intents.h"

#include "luil/app/platform_services.h"

#include <exception>
#include <memory>
#include <utility>

namespace wsc {
    rules_preview_controller::rules_preview_controller(post_function post, reader_factory reader)
        : post_ { std::move(post) }
        , reader_ { std::move(reader) }
    {
    }

    rules_preview_controller::~rules_preview_controller()
    {
        stop();
    }

    void rules_preview_controller::request(rules_preview_request request)
    {
        {
            const std::lock_guard lock { mutex_ };
            pending_ = std::move(request);
            // 앞 계산은 더 볼 사람이 없다. 노드 몇천 개 안에서 멈춘다.
            if (running_.stop_possible())
                static_cast<void>(running_.request_stop());
        }
        if (worker_.joinable() == false)
            worker_ = std::jthread { [this](const std::stop_token stop) { run(stop); } };
        wake_.notify_one();
    }

    void rules_preview_controller::cancel()
    {
        const std::lock_guard lock { mutex_ };
        pending_.reset();
        if (running_.stop_possible())
            static_cast<void>(running_.request_stop());
    }

    void rules_preview_controller::stop()
    {
        if (worker_.joinable() == false)
            return;
        worker_.request_stop();
        wake_.notify_all();
        worker_.join();
    }

    void rules_preview_controller::run(const std::stop_token stop)
    {
        // 사용자를 기다리게 하지 않는 일이다. 실패해도 계산은 그대로 한다.
        static_cast<void>(luil::set_background_priority(true));
        const read_text_file reader { reader_ != nullptr ? reader_() : make_marker_file_reader() };
        while (stop.stop_requested() == false)
        {
            rules_preview_request request {};
            std::stop_source cancel {};
            {
                std::unique_lock lock { mutex_ };
                if (wake_.wait(lock, stop, [this]() { return pending_.has_value(); }) == false)
                    return;
                request = std::move(*pending_);
                pending_.reset();
                running_ = cancel;
            }
            rules_preview_finished_intent finished {};
            finished.generation = request.generation;
            try
            {
                finished.preview = std::make_shared<const rules_preview_result>(compute_rules_preview(request.input, reader, cancel.get_token()));
            }
            catch (const std::exception&)
            {
                finished.failed = true;
            }
            catch (...)
            {
                finished.failed = true;
            }
            if (stop.stop_requested())
                return;
            {
                const std::lock_guard lock { mutex_ };
                running_ = std::stop_source { std::nostopstate };
            }
            // 새 요청·닫기로 멈춘 계산이다. 덜 센 값이라 보내지 않는다(새 요청의 결과가 온다).
            if (cancel.stop_requested())
                continue;
            if (post_ != nullptr)
                post_(luil::app_message { std::move(finished) });
        }
    }
}
