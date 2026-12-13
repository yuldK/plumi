#pragma once

// 삭제 계획의 항목을 셸 휴지통으로 보낸다. Win32 형은 cpp 안에만 두고 헤더는 domain 값 타입만 쓴다.

#include "domain/delete_plan.h"

#include <stop_token>
#include <string>
#include <vector>

namespace wsc {
    // 호출 스레드에서 돈다. 안에서 CoInitializeEx(COINIT_APARTMENTTHREADED)와 CoUninitialize를 짝지어 부르므로
    // 이미 MTA로 초기화된 스레드(스캔 워커 등)에서 부르면 모든 항목이 failed로 끝난다. 전용 스레드에서 부른다.
    //
    // 항목마다 직전 재검증(존재, 재분석 지점 아님, GetFinalPathNameByHandleW 실제 경로가 workspace_root 하위,
    // expected_marker 존재, 바로 아래 .git 없음, 스캔 때와 같은 종류(폴더·파일), verify_children면 스캔 때 없던 바로 아래
    // 이름 없음)을 하고 IFileOperation으로 휴지통에 보낸다.
    // 한 항목이 실패해도 다음으로 간다. stop이 요청되면 남은 항목은 cancelled다.
    // 결과는 items와 같은 길이·같은 순서다.
    [[nodiscard]] std::vector<delete_report_item> recycle_items(
        const std::vector<delete_item>& items
        , const std::wstring& workspace_root
        , delete_progress& progress
        , std::stop_token stop
    );
}
