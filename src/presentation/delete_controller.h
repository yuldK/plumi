#pragma once

// 휴지통으로 옮기기(S4)를 작업 스레드(std::jthread) 하나에서 돌린다.
//
// - `recycle_items`는 스레드마다 STA를 스스로 연다. 여기서는 스레드를 세우고 결과를 넘기기만 한다.
// - 진행률은 메시지로 보내지 않는다. `delete_progress`의 원자 카운터를 logic thread가 100ms마다 읽는다.
// - 끝나면 `delete_finished_intent` 하나를 `post`에 넘긴다. 실행마다 generation을 매겨 늦게 온 결과를 걸러 낸다.
// - 삭제 기록(계획 줄·결과 줄)도 이 스레드가 쓴다. 계획 줄이 옮기기 바로 앞에 서야 도중에 죽어도 무엇을 지우려 했는지 남는다.
// - "남은 항목 취소"는 stop을 청할 뿐이다. 진행 중인 항목은 끝까지 가고, 남은 항목은 cancelled로 돌아온다.

#include "domain/delete_plan.h"
#include "domain/user_rules.h"

#include "luil/ui/app_message.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace wsc {
    class delete_controller
    {
    public:
        using post_function = std::function<void(luil::app_message)>;
        // 테스트용으로 항목을 옮기는 함수다. 비면 실제 휴지통으로 옮긴다. 테스트가 파일을 건드리지 않는 가짜를
        // 끼운다 — 계획(삭제 확인·`delete_skip_reason`)과 결과 처리는 그대로 지나고 옮기기만 바뀐다.
        using mover_function = std::function<std::vector<delete_report_item>(const std::vector<delete_item>& items, const std::wstring& workspace_root, delete_progress& progress, std::stop_token stop)>;

        explicit delete_controller(post_function post, mover_function mover = {});
        delete_controller(const delete_controller&) = delete;
        delete_controller(delete_controller&&) = delete;
        delete_controller& operator=(const delete_controller&) = delete;
        delete_controller& operator=(delete_controller&&) = delete;
        ~delete_controller();

        // 계획과 그 계획을 지은 스캔을 함께 넘긴다. 앞선 실행이 있으면 멈추고 기다린다. 새 generation을 돌려준다.
        // log_directory가 있으면 옮기기 직전에 계획 줄, 끝난 뒤 결과 줄을 남긴다(infrastructure/win32/delete_log.h).
        std::uint64_t start(
            std::shared_ptr<const delete_plan> plan
            , std::shared_ptr<const scan_result> scan
            , std::wstring log_directory = {}
            , open_mode mode = open_mode::workspace
            , const user_rule_set& rules = {}
            , delete_protection_check check_protection = {}
        );

        // 남은 항목을 취소한다. 기다리지 않는다.
        void cancel() noexcept;

        // 멈춤을 청하고 끝나기를 기다린다(종료 순서의 `stop_workers`).
        void stop();

        [[nodiscard]] std::uint32_t completed() const;
        [[nodiscard]] std::uint32_t total() const;

    private:
        post_function post_ {};
        mover_function mover_ {};
        std::uint64_t generation_ { 0 };
        std::shared_ptr<delete_progress> progress_ {};
        // 맨 끝에 둔다 — 소멸할 때 먼저 멈추고 join한 뒤 위의 멤버가 사라진다.
        std::jthread worker_ {};
    };
}
