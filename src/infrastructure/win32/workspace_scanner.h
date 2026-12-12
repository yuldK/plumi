#pragma once

// 작업 영역 폴더를 병렬로 훑어 `scan_result`를 만든다(spec 7.3).
//
// `FindFirstFileExW(FindExInfoBasic, FIND_FIRST_EX_LARGE_FETCH)`로 디렉터리 하나씩 열거하고, 디렉터리 작업 큐를
// 스레드 풀이 나눠 처리한다. 재분석 지점은 따라가지 않고 노드로만 남기며, 클라우드 플레이스홀더는 내용을 읽지 않는다.
// 마커 파일 이름은 열거 중에 부모 노드의 플래그로 세워 분류기가 파일 시스템을 다시 훑지 않게 한다.

#include "domain/scan_model.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <stop_token>
#include <string>

namespace wsc {
    struct scan_progress_snapshot
    {
        std::uint64_t files { 0 };
        std::uint64_t directories { 0 };
        // 지금까지 센 할당 크기 합이다.
        std::uint64_t bytes { 0 };
        std::wstring current_path {};
    };

    // 스캔 풀이 쓰고 logic 스레드가 100ms마다 읽는 진행률이다. 항목마다 메시지를 보내지 않으려고 원자 카운터로 두고,
    // 원자적으로 바꿀 수 없는 현재 경로만 mutex로 지킨다.
    class scan_progress
    {
    public:
        void add_file(std::uint64_t allocated);
        void add_directory();
        void set_current_path(const std::wstring& path);
        [[nodiscard]] scan_progress_snapshot snapshot() const;

    private:
        std::atomic<std::uint64_t> files_ { 0 };
        std::atomic<std::uint64_t> directories_ { 0 };
        std::atomic<std::uint64_t> bytes_ { 0 };
        mutable std::mutex path_mutex_ {};
        std::wstring current_path_ {};
    };

    struct scan_options
    {
        // 절대·상대 경로, `\\?\` 접두 유무, `/` 구분자 모두 받는다. 결과의 `root_path`는 정규화한 절대 경로다.
        std::wstring root_path {};
        // 0이면 clamp(hardware_concurrency, 2, 8)다.
        unsigned thread_count { 0 };
    };

    // 취소되면 `cancelled == true`이고 노드는 루트 하나만 남긴다. 루트를 열지 못하면 루트에 `access_denied`를 세운다.
    // 어떤 경우에도 노드 0(루트)은 있다.
    [[nodiscard]] scan_result scan_workspace(const scan_options& options, scan_progress& progress, std::stop_token stop);
}
