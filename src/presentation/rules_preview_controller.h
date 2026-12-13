#pragma once

// 규칙·예외 관리와 빠른 지정의 미리 보기를 작업 스레드 하나에서 센다.
//
// scan_controller를 쓰지 않는다 — 그쪽의 다시 판정은 앞 작업을 멈추고 join하므로, 칠 때마다 부르면 logic thread가
// 앞 계산이 끝나기를 기다린다. 여기는 스레드 하나가 살아 있고 "가장 최근 요청" 한 칸만 둔다: 새 요청이 오면 아직 시작하지
// 않은 요청을 갈아 끼우고, 돌고 있는 계산에는 멈춤 신호를 보내고 바로 돌아온다(join하지 않는다). 멈춘 계산은 결과를
// 보내지 않는다. 끝난 결과는 `rules_preview_finished_intent`로 relay를 거쳐 온다. 그래도 늦게 온 결과는 driver가
// 번호(generation)로 버린다.

#include "presentation/rules_editor.h"

#include "luil/ui/app_message.h"

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

namespace wsc {
    struct rules_preview_request
    {
        std::uint64_t generation { 0 };
        rules_preview_input input {};
    };

    class rules_preview_controller
    {
    public:
        using post_function = std::function<void(luil::app_message)>;
        // 테스트가 마커 읽기를 바꿔 끼운다. 비면 실제 파일을 읽는다(make_marker_file_reader).
        using reader_factory = std::function<read_text_file()>;

        explicit rules_preview_controller(post_function post, reader_factory reader = {});
        rules_preview_controller(const rules_preview_controller&) = delete;
        rules_preview_controller(rules_preview_controller&&) = delete;
        rules_preview_controller& operator=(const rules_preview_controller&) = delete;
        rules_preview_controller& operator=(rules_preview_controller&&) = delete;
        ~rules_preview_controller();

        // 셀 것을 맡긴다. 아직 시작하지 않은 앞 요청은 버린다. 스레드는 처음 요청할 때 띄운다.
        void request(rules_preview_request request);
        // 기다리는 요청을 버리고 돌고 있는 계산을 멈춘다(대화상자를 닫았다). 멈춘 계산은 결과를 보내지 않는다.
        void cancel();
        // 멈추고 스레드가 끝나기를 기다린다(종료 순서의 `stop_workers`).
        void stop();

    private:
        void run(std::stop_token stop);

        post_function post_ {};
        reader_factory reader_ {};
        std::mutex mutex_ {};
        std::condition_variable_any wake_ {};
        std::optional<rules_preview_request> pending_ {};
        // 돌고 있는 계산의 멈춤 신호다. 새 요청·cancel이 멈추라고 한다.
        std::stop_source running_ { std::nostopstate };
        // 맨 끝에 둔다 — 소멸할 때 먼저 멈추고 join한 뒤 위의 멤버가 사라진다.
        std::jthread worker_ {};
    };
}
