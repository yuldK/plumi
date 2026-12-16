#pragma once

// 삭제 계획의 항목을 셸 휴지통으로 보낸다. Win32 형은 cpp 안에만 두고 헤더는 domain 값 타입만 쓴다.

#include "domain/delete_plan.h"
#include "domain/user_rules.h"

#include <stop_token>
#include <string>
#include <vector>

namespace wsc {
    // 항목 하나를 스캔 결과와 대조한다. 통과하면 true, 아니면 report에 건너뛴 까닭 또는 취소 상태를 쓴다.
    // 셸에 작업을 등록하지 않으므로, 테스트에서도 파일을 옮기지 않고 실제 재검증을 돌릴 수 있다.
    [[nodiscard]] bool revalidate_delete_item(delete_report_item& report, const scan_result& scan, std::stop_token stop, const user_rule_set& rules = {});

    // 호출 스레드에서 돈다. 안에서 CoInitializeEx(COINIT_APARTMENTTHREADED)와 CoUninitialize를 짝지어 부르므로
    // 이미 MTA로 초기화된 스레드(스캔 워커 등)에서 부르면 모든 항목이 failed로 끝난다. 전용 스레드에서 부른다.
    //
    // 항목마다 직전에 경로와 마커를 확인하고 모든 하위 항목의 이름·종류와 파일 크기·수정 시각을 대조한다.
    // 확인을 통과한 단위만 IFileOperation으로 보낸다.
    // 한 항목이 실패해도 다음으로 간다. stop이 요청되면 남은 항목은 cancelled다.
    // 결과는 items와 같은 길이·같은 순서다.
    [[nodiscard]] std::vector<delete_report_item> recycle_items(
        const std::vector<delete_item>& items
        , const scan_result& scan
        , delete_progress& progress
        , std::stop_token stop
        , const user_rule_set& rules = {}
    );
}
