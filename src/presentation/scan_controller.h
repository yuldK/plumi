#pragma once

// 배경 스캔과 분류를 한 작업 스레드(std::jthread)에서 돌린다.
//
// - 진행률은 메시지로 보내지 않는다. 스캔 풀이 원자 카운터(`scan_progress`)만 갱신하고, logic thread가 100ms마다
//   `snapshot`으로 읽는다(driver의 next_tick/tick).
// - 끝나면 결과를 `scan_finished_intent` 하나로 `post`에 넘긴다(보통 `result_relay::post`).
// - 스캔마다 generation을 매긴다. 취소·재시작으로 버려진 스캔의 결과는 driver가 번호로 걸러 낸다.
// - 메서드는 logic thread와 종료 순서의 UI thread에서만 부른다. `cancel`만 스레드 안전하다.

#include "domain/classifier.h"
#include "infrastructure/win32/workspace_scanner.h"

#include "luil/ui/app_message.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>

namespace wsc {
    class scan_controller
    {
    public:
        using post_function = std::function<void(luil::app_message)>;

        explicit scan_controller(post_function post);
        scan_controller(const scan_controller&) = delete;
        scan_controller(scan_controller&&) = delete;
        scan_controller& operator=(const scan_controller&) = delete;
        scan_controller& operator=(scan_controller&&) = delete;
        ~scan_controller();

        // 앞선 스캔이 있으면 멈추고 기다린 뒤 새 스캔을 시작한다. 새 generation을 돌려준다.
        std::uint64_t start(std::wstring root_path, classify_options options);

        // 스캔 없이 있는 결과를 새 판정 옵션으로 다시 분류한다(설정 S7). 마커 파일을 다시 읽으므로 작업 스레드에서 한다.
        // 결과는 스캔과 같은 `scan_finished_intent`로 온다.
        std::uint64_t reclassify(std::shared_ptr<const scan_result> result, classify_options options);

        // 지금 스캔에 멈춤을 청한다. 기다리지 않는다 — 스캐너가 항목마다 멈춤을 본다.
        void cancel() noexcept;

        // 멈춤을 청하고 작업 스레드가 끝나기를 기다린다(종료 순서의 `stop_workers`).
        void stop();

        [[nodiscard]] scan_progress_snapshot snapshot() const;
        [[nodiscard]] unsigned thread_count() const noexcept;

    private:
        post_function post_ {};
        std::uint64_t generation_ { 0 };
        unsigned thread_count_ { 0 };
        // 작업 스레드와 나눠 든다. 스캔마다 새로 만들어 앞선 스레드가 늦게 쓰더라도 새 스캔의 수치를 흐리지 않는다.
        std::shared_ptr<scan_progress> progress_ {};
        // 맨 끝에 둔다 — 소멸할 때 먼저 멈추고 join한 뒤 위의 멤버가 사라진다.
        std::jthread worker_ {};
    };
}
