#pragma once

// 작업 스레드 → logic thread 중계 큐다 (cyella `operation_result_relay`를 줄인 것).
//
// luil의 app inbox는 차면 조용히 버리는 reject_newest라 작업 결과를 그대로 실을 수 없다. 그래서 **큐가 정본**이고
// inbox에는 깨우기(`relay_drain_intent`)만 넣는다. 깨우기가 이미 가 있으면 더 보내지 않는다.
//
// `post`는 작업 스레드가, `drain`은 logic thread가, `bind`·`unbind`는 UI thread가 부른다. mutex 하나로 지킨다.

#include "luil/app/app_host.h"
#include "luil/ui/app_message.h"

#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace wsc {
    class result_relay
    {
    public:
        result_relay() = default;
        result_relay(const result_relay&) = delete;
        result_relay(result_relay&&) = delete;
        result_relay& operator=(const result_relay&) = delete;
        result_relay& operator=(result_relay&&) = delete;
        ~result_relay() = default;

        // 어느 스레드든 부른다. 큐에 넣고, host가 묶여 있고 앞선 깨우기가 아직 배출되지 않았으면 깨우기를 하나 보낸다.
        void post(luil::app_message message);

        // delegate의 `on_started`가 부른다. 묶이기 전에 쌓인 결과가 있으면 그때 한 번 깨운다.
        void bind(luil::app_host& host);

        // 종료 순서에서 부른다. 이후 `post`는 큐에만 쌓이고 아무도 깨우지 않는다.
        void unbind() noexcept;

        // logic thread가 앱 상태로 정한 순간(Ctrl+Shift+C)에 클립보드에 글을 넣는다. host가 묶이지 않았으면 거짓이다.
        bool post_clipboard(std::u8string text);

        // logic thread가 창 명령(끝내기 = window_close)을 낸다. host가 묶이지 않았으면 거짓이다.
        bool post_ui_command(luil::ui_command command);
        bool post_app_ui_command(luil::app_ui_command command);

        // logic thread가 `handle`·`tick` 첫 줄에서 부른다. 큐를 통째로 꺼내 lock 밖에서 도착 순서대로 넘긴다.
        void drain(const std::function<void(luil::app_message)>& sink);

    private:
        std::mutex mutex_ {};
        std::vector<luil::app_message> queue_ {};
        luil::app_host* host_ { nullptr };
        bool wake_pending_ { false };
    };
}
