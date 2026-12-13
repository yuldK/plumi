#pragma once

// 작업 영역이 놓인 드라이브의 남은 공간을 작업 스레드에서 읽는다(요약 막대 오른쪽의 드라이브 게이지).
//
// GetDiskFreeSpaceExW는 네트워크 드라이브에서 오래 걸릴 수 있어 logic thread에서 부르지 않는다. 스레드 하나가 살아 있고
// "가장 최근 요청" 한 칸만 둔다(rules_preview_controller와 같은 꼴). 끝난 결과는 `drive_space_finished_intent`로 relay를
// 거쳐 온다. 늦게 온 결과는 driver가 번호(generation)로 버린다.

#include "infrastructure/win32/drive_kind.h"

#include "luil/ui/app_message.h"

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>

namespace wsc {
    struct drive_space_request
    {
        std::uint64_t generation { 0 };
        std::wstring path {};
    };

    class drive_space_controller
    {
    public:
        using post_function = std::function<void(luil::app_message)>;
        // 테스트가 드라이브 읽기를 바꿔 끼운다. 비면 실제 드라이브를 읽는다(read_drive_space).
        using reader_function = std::function<std::optional<drive_space>(const std::wstring& path)>;

        explicit drive_space_controller(post_function post, reader_function reader = {});
        drive_space_controller(const drive_space_controller&) = delete;
        drive_space_controller(drive_space_controller&&) = delete;
        drive_space_controller& operator=(const drive_space_controller&) = delete;
        drive_space_controller& operator=(drive_space_controller&&) = delete;
        ~drive_space_controller();

        // 읽을 것을 맡긴다. 아직 시작하지 않은 앞 요청은 버린다. 스레드는 처음 요청할 때 띄운다.
        void request(drive_space_request request);
        // 멈추고 스레드가 끝나기를 기다린다(종료 순서의 `stop_workers`).
        void stop();

    private:
        void run(std::stop_token stop);

        post_function post_ {};
        reader_function reader_ {};
        std::mutex mutex_ {};
        std::condition_variable_any wake_ {};
        std::optional<drive_space_request> pending_ {};
        // 맨 끝에 둔다 — 소멸할 때 먼저 멈추고 join한 뒤 위의 멤버가 사라진다.
        std::jthread worker_ {};
    };
}
