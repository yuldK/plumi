#pragma once

// 삭제 계획의 항목을 셸 휴지통으로 보낸다. Win32 형은 cpp 안에만 두고 헤더는 domain 값 타입만 쓴다.

#include "domain/delete_plan.h"
#include "domain/user_rules.h"

#include <functional>
#include <stop_token>
#include <string>
#include <vector>

namespace wsc {
    // 항목 콜백, FinishOperations, 실행 결과와 중단 플래그를 모은다. 일반 오류가 중단 신호를 가리지 않게 한다.
    // 중단되지 않았으면 0, 중단됐으면 그 HRESULT다. 사용자 취소를 가장 먼저 표시한다.
    [[nodiscard]] std::int32_t shell_stop_reason(std::int32_t previous, std::int32_t result, bool aborted = false) noexcept;

    // 항목 하나를 스캔 결과와 대조한다. 통과하면 true, 아니면 report에 건너뛴 까닭 또는 취소 상태를 쓴다.
    // 셸에 작업을 등록하지 않으므로, 테스트에서도 파일을 옮기지 않고 실제 재검증을 돌릴 수 있다.
    [[nodiscard]] bool revalidate_delete_item(delete_report_item& report, const scan_result& scan, std::stop_token stop, const user_rule_set& rules = {});

    // 한 항목을 옮길 때만 주어진 함수를 부른다. 재검증·취소·마커 보존·진행률은 실제 셸 없이도 검증한다.
    // 옮기는 함수는 report에 해당 항목의 결과와 오류 코드를 채운다.
    [[nodiscard]] std::vector<delete_report_item> process_delete_items(
        const std::vector<delete_item>& items
        , const scan_result& scan
        , delete_progress& progress
        , std::stop_token stop
        , const user_rule_set& rules
        , const std::function<void(delete_report_item&)>& move_one
        , const delete_protection_check& check_protection = {}
    );

    // 호출 스레드에서 돈다. 안에서 CoInitializeEx(COINIT_APARTMENTTHREADED)와 CoUninitialize를 짝지어 부르므로
    // 이미 MTA로 초기화된 스레드(스캔 워커 등)에서는 셸 작업을 할 수 없다. 전용 스레드에서 부른다.
    //
    // 항목마다 직전에 경로와 마커를 확인하고 모든 하위 항목의 이름·종류와 파일 크기·수정 시각을 대조한다.
    // 확인을 통과한 단위만 IFileOperation으로 보낸다.
    // 한 항목이 실패해도 다음으로 간다. 분할 단위가 남으면 마커를 보존한다. stop이나 셸 중단 시 남은 항목은 cancelled다.
    // 결과는 items와 같은 길이·같은 순서다.
    [[nodiscard]] std::vector<delete_report_item> recycle_items(
        const std::vector<delete_item>& items
        , const scan_result& scan
        , delete_progress& progress
        , std::stop_token stop
        , const user_rule_set& rules = {}
        , const delete_protection_check& check_protection = {}
    );
}
