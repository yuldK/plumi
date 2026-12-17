# domain·infrastructure 단위 test와 트리맵 모델·요소의 presentation test다. 외부 프레임워크 없이 tests/test_support.h로 돈다.
# recycle_bin_smoke.cpp는 실제 휴지통을 쓰므로 등록하지 않는다 — fixture에서 손으로만 돌린다.
set(wsc_test_files)
wsc_add_source_filter(wsc_test_files "tests"
    access_tests.cpp
    classifier_test_tree.h
    classifier_tests.cpp
    cleanup_locations_dialog_tests.cpp
    cleanup_locations_tests.cpp
    cleanup_rules_tests.cpp
    delete_log_tests.cpp
    delete_plan_tests.cpp
    elevation_tests.cpp
    help_dialog_tests.cpp
    locale_catalog_tests.cpp
    location_classifier_tests.cpp
    navigation_tests.cpp
    path_elision_tests.cpp
    presentation_tests.cpp
    quick_rule_tests.cpp
    rules_dialog_tests.cpp
    scanner_tests.cpp
    settings_appearance_tests.cpp
    settings_dialog_tests.cpp
    settings_store_tests.cpp
    snapshot_tests.cpp
    states_tests.cpp
    table_selection_tests.cpp
    test_main.cpp
    test_support.h
    treemap_tests.cpp
    user_rules_tests.cpp
    workspace_discovery_tests.cpp
    workspaces_view_tests.cpp)

add_executable(wsc_tests ${wsc_test_files} "${WSC_LOCALE_RESOURCE}")
target_compile_definitions(wsc_tests PRIVATE WSC_SOURCE_DIR="${PROJECT_SOURCE_DIR}/src")
target_include_directories(wsc_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# 화면 밖 그리기 test(snapshot_tests.cpp, path_elision_tests.cpp)가 luil의 비공개 draw_frame·글꼴 등록을 읽는다. 아이콘 글꼴은 rc 자원 대신 파일로 싣는다.
target_include_directories(wsc_tests PRIVATE "${LUIL_SOURCE_DIRECTORY}")
target_compile_definitions(wsc_tests PRIVATE WSC_CODICON_FONT="${LUIL_ASSET_DIRECTORY}/codicon.ttf")
# 잠긴 폴더 fixture가 SetFileSecurityW를 쓴다.
target_link_libraries(wsc_tests PRIVATE wsc_lib advapi32)
add_test(NAME wsc_tests COMMAND wsc_tests)
add_test(NAME wsc_english COMMAND wsc_tests --english)
