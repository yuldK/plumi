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

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace wsc {
    class scan_controller
    {
    public:
        using post_function = std::function<void(luil::app_message)>;
        // 폴더를 훑는 함수다(작업 스레드에서 돈다). 비면 `scan_workspace`다. 테스트가 스캔 도중을 붙잡아 두려고 바꿔 끼운다.
        using scan_function = std::function<scan_result(const scan_options& options, scan_progress& progress, std::stop_token stop)>;
        // 다시 판정(reclassify)의 작업 스레드가 판정하기 전에 부른다. 비면 부르지 않는다. 테스트가 다시 판정을 붙잡아 두려고
        // 바꿔 끼운다(판정이 오기 전의 화면·명령을 본다). stop이 청해지면 곧 돌아와야 한다.
        using judge_gate = std::function<void(std::stop_token stop)>;

        explicit scan_controller(post_function post, scan_function scan = {}, judge_gate gate = {});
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
        // 지금 스캔이 first번째부터 찾은 작업 영역이다(폴더 열기의 "찾는 중" 행).
        [[nodiscard]] std::vector<found_workspace> found_workspaces_since(std::size_t first) const;
        [[nodiscard]] unsigned thread_count() const noexcept;

    private:
        post_function post_ {};
        scan_function scan_ {};
        judge_gate gate_ {};
        std::uint64_t generation_ { 0 };
        unsigned thread_count_ { 0 };
        // 작업 스레드와 나눠 든다. 스캔마다 새로 만들어 앞선 스레드가 늦게 쓰더라도 새 스캔의 수치를 흐리지 않는다.
        std::shared_ptr<scan_progress> progress_ {};
        // 맨 끝에 둔다 — 소멸할 때 먼저 멈추고 join한 뒤 위의 멤버가 사라진다.
        std::jthread worker_ {};
    };
}
