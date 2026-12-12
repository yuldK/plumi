#pragma once

// 분류기의 `read_text_file` 포트를 실제 파일 시스템으로 채운다(CMakeCache.txt, 작업 영역 밖 CMakeLists.txt).

#include "domain/classifier.h"

namespace wsc {
    // 절대 경로의 파일을 통째로 읽는 함수다. 없거나, 열 수 없거나, 마커 파일로 보기에 너무 크면(16 MiB 초과) nullopt다.
    // 예외를 던지지 않는다 — 작업 스레드의 분류가 파일 하나 때문에 멈추지 않게 한다.
    [[nodiscard]] read_text_file make_marker_file_reader();
}
