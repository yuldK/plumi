#pragma once

// 작업 영역 폴더를 병렬로 훑어 `scan_result`를 만든다(spec 7.3).
//
// `FindFirstFileExW(FindExInfoBasic, FIND_FIRST_EX_LARGE_FETCH)`로 디렉터리 하나씩 열거하고, 디렉터리 작업 큐를
// 스레드 풀이 나눠 처리한다. 재분석 지점은 따라가지 않고 노드로만 남기며, 클라우드 플레이스홀더는 내용을 읽지 않는다.
// 마커 파일 이름은 열거 중에 부모 노드의 플래그로 세워 분류기가 파일 시스템을 다시 훑지 않게 한다.

#include "domain/artifact_model.h"
#include "domain/scan_model.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    struct scan_progress_snapshot
    {
        std::uint64_t files { 0 };
        std::uint64_t directories { 0 };
        // 지금까지 센 할당 크기 합이다.
        std::uint64_t bytes { 0 };
        std::wstring current_path {};
        // 연 폴더 자신이 작업 영역 표지를 가졌다(`scan_options::find_workspaces`일 때만 센다). 판정이 작업 영역 하나로 연다.
        bool root_workspace { false };
    };

    // 스캔 풀이 쓰고 logic 스레드가 100ms마다 읽는 진행률이다. 항목마다 메시지를 보내지 않으려고 원자 카운터로 두고,
    // 원자적으로 바꿀 수 없는 현재 경로와 찾은 작업 영역 목록만 mutex로 지킨다.
    class scan_progress
    {
    public:
        void add_file(std::uint64_t allocated);
        void add_directory();
        void set_current_path(const std::wstring& path);
        // 찾은 차례대로 쌓는다. 지우지 않는다 — 스캔마다 진행률을 새로 만든다(scan_controller).
        void add_workspace(found_workspace value);
        void set_root_workspace() noexcept;
        [[nodiscard]] scan_progress_snapshot snapshot() const;
        // first번째부터 지금까지 찾은 것이다. 읽는 쪽은 받은 수 뒤의 꼬리만 가져가 100ms마다 목록 전체를 베끼지 않는다.
        [[nodiscard]] std::vector<found_workspace> workspaces_since(std::size_t first) const;

    private:
        std::atomic<std::uint64_t> files_ { 0 };
        std::atomic<std::uint64_t> directories_ { 0 };
        std::atomic<std::uint64_t> bytes_ { 0 };
        std::atomic<bool> root_workspace_ { false };
        mutable std::mutex path_mutex_ {};
        std::wstring current_path_ {};
        mutable std::mutex workspaces_mutex_ {};
        std::vector<found_workspace> workspaces_ {};
    };

    struct scan_options
    {
        // 절대·상대 경로, `\\?\` 접두 유무, `/` 구분자 모두 받는다. 결과의 `root_path`는 정규화한 절대 경로다.
        std::wstring root_path {};
        // 0이면 clamp(hardware_concurrency, 2, 8)다.
        unsigned thread_count { 0 };
        // 폴더 열기다. 열거하며 세운 표지(.git·CMakeLists.txt·*.sln)로 "조상 가운데 작업 영역이 없는 표지 폴더"를 찾아
        // `scan_progress`에 찾은 차례대로 쌓는다. 판정의 작업 영역 찾기와 같은 표지·같은 종류 함수(workspace_kind_of)를 쓰지만
        // 사용자 예외는 모른다 — 예외 폴더 안의 저장소는 여기 섰다가 판정 뒤에 빠질 수 있다(잠정 목록이다).
        bool find_workspaces { false };
    };

    // 폴더 바로 아래에 작업 영역 표지(.git 폴더·파일, CMakeLists.txt 파일, *.sln·*.slnx 파일)가 있는가다. 스캔이 그 폴더를 열거하며 세우는
    // 표지와 같은 판단이다(marker_flags_of, workspace_kind_of, is_solution_file_name).
    //  - 폴더 열기를 시작하기 전에 driver가 한 번 부른다. 스캐너는 연 폴더를 열거한 뒤 첫 진행 보고(100ms)에야 이것을 알려 주므로, 그 사이
    //    찾는 중 사이드바가 섰다가 사라지지 않게 첫 frame부터 정한다.
    //  - 이름 둘의 특성 묻기와 `*.sln*` 찾기 하나뿐이다. 하위 폴더는 보지 않는다. 읽지 못하면 표지가 없는 것으로 본다(스캔이 바로잡는다).
    [[nodiscard]] bool folder_has_workspace_marker(std::wstring_view root_path);

    // 취소되면 `cancelled == true`이고 노드는 루트 하나만 남긴다. 루트를 열지 못하면 루트에 `access_denied`를 세운다.
    // 어떤 경우에도 노드 0(루트)은 있다.
    [[nodiscard]] scan_result scan_workspace(const scan_options& options, scan_progress& progress, std::stop_token stop);
}
