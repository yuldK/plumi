#pragma once

// 휴지통 이동 결과를 JSONL 파일에 남긴다. 로컬 전용이고 밖(외부 서버·AI)으로 보내지 않는다.
//
// 위치: 설정 파일과 같은 폴더의 `logs\delete-YYYYMMDD.jsonl`이다. 설정 경로를 받아 폴더를 정하므로
// `--settings=`·WSC_SETTINGS_PATH로 설정을 옮기면 로그도 따라간다(테스트·자동 검증이 사용자 폴더를 건드리지 않는다).
// 파일 이름의 날짜는 UTC다. 줄 안의 시각과 같은 기준이어야 하루치 파일에 그 날짜 줄만 모인다.
//
// 삭제 실행 한 번이 두 줄이다(spec 7장 10). 휴지통으로 옮기기 **직전**에 계획 줄(`"event":"plan"`)을, 끝난 뒤
// 결과 줄(`"event":"result"`)을 쓴다. 앱이 도중에 죽어도 무엇을 지우려 했는지가 계획 줄로 남는다. 줄은 `\n`까지
// WriteFile 한 번으로 덧붙이고 바로 디스크로 내린다(중간에 앱이 죽어도 앞 줄은 온전하다). 줄 형식(키 순서 그대로):
//
//   {"version":1,
//    "event":"plan" | "result",
//    "time":"2026-12-13T05:12:30.123Z",           // UTC ISO 8601, 밀리초까지
//    "workspace":"S:\\Lusain\\cyella",             // 연 폴더(절대 경로, UTF-8)
//    "mode":"workspace" | "folder_of_workspaces",
//    계획 줄:
//    "items":[{"path":"…", "bytes":123, "rule_id":"CM-01"}],
//    "totals":{"items":N, "bytes":B}}
//    결과 줄:
//    "items":[{"path":"…", "bytes":123, "rule_id":"CM-01",
//              "result":"moved" | "permanent" | "failed" | "skipped" | "cancelled",
//              "hresult":0, "win32_error":0, "message":"…",
//              "reason":"" | "missing" | "new_child" | …,   // 건너뛴 까닭(delete_skip_reason_key), 아니면 빈 값
//              "detail":"…"}],                       // 까닭의 덧붙임(new_child면 새 이름). 비면 쓰지 않는다
//    "totals":{"items":N, "bytes":B,
//              "moved":n, "moved_bytes":b, "permanent":n, "permanent_bytes":b,
//              "failed":n, "skipped":n, "cancelled":n}}
//
// "event"가 없는 줄(이 키를 더하기 전의 기록)은 결과 줄이다. 읽는 쪽은 없으면 "result"로 본다.
// "reason"이 없는 줄(이 키를 더하기 전의 기록)도 읽는다. 건너뛴 항목이면 까닭을 "그 밖"(other)으로, 아니면 none으로 본다.
// 읽기는 parse_delete_log_line 하나가 맡는다. 판(version)은 1 그대로다 — 키를 더했을 뿐 있던 키의 뜻은 같다.
//
// result는 delete_outcome과 일대일이다(recycled → moved, permanent_fallback → permanent,
// skipped_revalidation → skipped). 화면 이름(delete_outcome_name)은 바뀔 수 있어 로그에는 고정 ASCII 이름을 쓴다.
// 취소는 재검증 실패와 원인이 달라 skipped에 섞지 않는다.

#include "domain/artifact_model.h"
#include "domain/delete_plan.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    struct delete_log_item
    {
        // 절대 경로다(UTF-8, `\\?\` 접두 없이).
        std::u8string path {};
        // 계획 때의 할당 크기다.
        std::uint64_t bytes { 0 };
        std::u8string rule_id {};
        delete_outcome outcome { delete_outcome::failed };
        std::int32_t hresult { 0 };
        std::uint32_t win32_error { 0 };
        std::u8string message {};
        // 건너뛴 까닭과 덧붙임이다(결과 줄만).
        delete_skip_reason reason { delete_skip_reason::none };
        std::u8string detail {};
    };

    // 줄의 종류다. 계획 줄은 항목의 경로·크기·규칙만 쓰고 결과 칸을 쓰지 않는다.
    enum class delete_log_event : std::uint8_t
    {
        plan,
        result,
    };

    struct delete_log_entry
    {
        delete_log_event event { delete_log_event::result };
        // 계획 줄은 옮기기 직전, 결과 줄은 실행을 마친 때다. 기본값(epoch)이면 append_delete_log가 지금 시각으로 채운다.
        std::chrono::system_clock::time_point time {};
        // 연 폴더다. folder_of_workspaces면 찾은 작업 영역이 아니라 연 폴더 자신이다.
        std::u8string workspace {};
        open_mode mode { open_mode::workspace };
        std::vector<delete_log_item> items {};
    };

    // 줄 종류의 이름이다("plan", "result").
    [[nodiscard]] std::u8string_view delete_log_event_name(delete_log_event value) noexcept;

    // 로그의 result 이름이다("moved", "permanent", "failed", "skipped", "cancelled").
    [[nodiscard]] std::u8string_view delete_log_result_name(delete_outcome value) noexcept;

    // recycle_items의 결과를 로그 한 줄로 옮긴다. 화면 쪽이 매핑을 다시 짜지 않게 둔다.
    [[nodiscard]] delete_log_entry make_delete_log_entry(
        std::wstring_view workspace_root
        , open_mode mode
        , const std::vector<delete_report_item>& report
        , std::chrono::system_clock::time_point time = std::chrono::system_clock::now()
    );

    // 옮기기 직전의 계획을 계획 줄로 옮긴다. 항목의 결과 칸은 쓰이지 않는다.
    [[nodiscard]] delete_log_entry make_delete_plan_log_entry(
        std::wstring_view workspace_root
        , open_mode mode
        , const std::vector<delete_item>& items
        , std::chrono::system_clock::time_point time = std::chrono::system_clock::now()
    );

    // 로그 폴더다. settings_path의 폴더 아래 `logs`다. settings_path가 비면 빈 값이다.
    [[nodiscard]] std::wstring delete_log_directory(const std::wstring& settings_path);

    // time의 날짜(UTC)에 해당하는 로그 파일 경로다. "로그 열기"가 이 파일이나 directory를 연다.
    [[nodiscard]] std::wstring delete_log_file_path(const std::wstring& directory, std::chrono::system_clock::time_point time);

    // 한 줄의 JSON이다(끝 `\n` 없이). entry.time을 그대로 쓴다.
    [[nodiscard]] std::string delete_log_line(const delete_log_entry& entry);

    // 한 줄을 되읽는다. JSON이 아니거나 items가 배열이 아니면 nullopt다. 모르는 키는 무시하고, 없는 키는 기본값이다
    // (event → result, reason → 위 규칙). result 이름을 모르면 failed다. time은 읽지 못하면 epoch다.
    [[nodiscard]] std::optional<delete_log_entry> parse_delete_log_line(std::string_view line);

    // 폴더가 없으면 만들고 그날 파일 끝에 한 줄을 붙인다. 실패하면 false이고 error에 이유(합니다체)를 적는다.
    // file_path가 있으면 쓴(쓰려던) 파일 경로를 돌려준다.
    [[nodiscard]] bool append_delete_log(
        const std::wstring& directory
        , const delete_log_entry& entry
        , std::u8string* error = nullptr
        , std::wstring* file_path = nullptr
    );
}
