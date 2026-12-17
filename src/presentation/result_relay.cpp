#include "presentation/result_relay.h"

#include "presentation/intents.h"

#include <utility>

namespace wsc {
    namespace {
        [[nodiscard]] luil::app_message make_wake_message()
        {
            return luil::app_message { relay_drain_intent {} };
        }
    }

    void result_relay::post(luil::app_message message)
    {
        const std::lock_guard<std::mutex> lock { mutex_ };
        queue_.push_back(std::move(message));
        // 배출 전에는 깨우기 하나면 된다. 보낸 깨우기가 inbox에 들어가지 못했으면(포화) 다음 post가 다시 보낸다.
        if (host_ != nullptr && wake_pending_ == false)
            wake_pending_ = host_->post_app_message_ticketed(make_wake_message()) != 0;
    }

    void result_relay::bind(luil::app_host& host)
    {
        const std::lock_guard<std::mutex> lock { mutex_ };
        host_ = &host;
        wake_pending_ = false;
        if (queue_.empty() == false)
            wake_pending_ = host_->post_app_message_ticketed(make_wake_message()) != 0;
    }

    void result_relay::unbind() noexcept
    {
        const std::lock_guard<std::mutex> lock { mutex_ };
        host_ = nullptr;
        wake_pending_ = false;
    }

    bool result_relay::post_clipboard(std::u8string text)
    {
        const std::lock_guard<std::mutex> lock { mutex_ };
        if (host_ == nullptr)
            return false;
        host_->post_clipboard_request(luil::clipboard_copy_request { std::move(text) });
        return true;
    }

    bool result_relay::post_ui_command(const luil::ui_command command)
    {
        const std::lock_guard<std::mutex> lock { mutex_ };
        if (host_ == nullptr)
            return false;
        host_->post_ui_command(command);
        return true;
    }

    bool result_relay::post_app_ui_command(luil::app_ui_command command)
    {
        const std::lock_guard<std::mutex> lock { mutex_ };
        if (host_ == nullptr)
            return false;
        host_->post_app_ui_command(std::move(command));
        return true;
    }

    void result_relay::drain(const std::function<void(luil::app_message)>& sink)
    {
        std::vector<luil::app_message> drained {};
        {
            const std::lock_guard<std::mutex> lock { mutex_ };
            // 이 순간부터 들어오는 결과는 새 깨우기가 있어야 한다.
            wake_pending_ = false;
            if (queue_.empty())
                return;
            drained.swap(queue_);
        }

        if (sink == nullptr)
            return;
        for (luil::app_message& message : drained)
            sink(std::move(message));
    }
}
