#include "presentation/drive_space_controller.h"

#include "presentation/intents.h"
#include "presentation/path_text.h"

#include "luil/app/platform_services.h"

#include <exception>
#include <utility>

namespace wsc {
    drive_space_controller::drive_space_controller(post_function post, reader_function reader)
        : post_ { std::move(post) }
        , reader_ { std::move(reader) }
    {
    }

    drive_space_controller::~drive_space_controller()
    {
        stop();
    }

    void drive_space_controller::request(drive_space_request request)
    {
        {
            const std::lock_guard lock { mutex_ };
            pending_ = std::move(request);
        }
        if (worker_.joinable() == false)
            worker_ = std::jthread { [this](const std::stop_token stop) { run(stop); } };
        wake_.notify_one();
    }

    void drive_space_controller::stop()
    {
        if (worker_.joinable() == false)
            return;
        worker_.request_stop();
        wake_.notify_all();
        worker_.join();
    }

    void drive_space_controller::run(const std::stop_token stop)
    {
        // 사용자를 기다리게 하지 않는 일이다. 실패해도 읽기는 그대로 한다.
        static_cast<void>(luil::set_background_priority(true));
        while (stop.stop_requested() == false)
        {
            drive_space_request request {};
            {
                std::unique_lock lock { mutex_ };
                if (wake_.wait(lock, stop, [this]() { return pending_.has_value(); }) == false)
                    return;
                request = std::move(*pending_);
                pending_.reset();
            }
            drive_space_finished_intent finished {};
            finished.generation = request.generation;
            try
            {
                const std::optional<drive_space> space { reader_ != nullptr ? reader_(request.path) : read_drive_space(request.path) };
                if (space.has_value())
                    finished.space = drive_usage { .label = to_utf8(space->label), .total_bytes = space->total_bytes, .free_bytes = space->free_bytes };
            }
            catch (const std::exception&)
            {
                finished.space.reset();
            }
            catch (...)
            {
                finished.space.reset();
            }
            if (stop.stop_requested())
                return;
            if (post_ != nullptr)
                post_(luil::app_message { std::move(finished) });
        }
    }
}
