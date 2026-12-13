#include "test_support.h"

#include "domain/classifier.h"

namespace wsc {
    namespace {
        // folder_of_workspaces 열기(S8)의 작업 영역 찾기와 작업 영역별 판정을 여기서 검사한다.
        WSC_TEST("workspaces: default open mode is a single workspace")
        {
            const classify_options options {};
            WSC_CHECK(options.mode == open_mode::workspace);
            WSC_CHECK(options.user_rules.empty());
        }
    }
}
