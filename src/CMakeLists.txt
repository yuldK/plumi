set(wsc_resource_directory "${CMAKE_CURRENT_SOURCE_DIR}/platform/win32/resources")
# manifest의 assemblyIdentity 버전이 VERSIONINFO처럼 project()의 버전을 따르게 템플릿에서 빌드 폴더로 만든다.
set(wsc_manifest_template "${wsc_resource_directory}/plumi.manifest.in")
set(wsc_manifest_file "${WSC_GENERATED_DIRECTORY}/plumi.manifest")
set(wsc_resource_ids_file "${wsc_resource_directory}/resource_ids.h")
set(wsc_resource_template "${wsc_resource_directory}/plumi.rc.in")
set(wsc_app_icon "${PROJECT_SOURCE_DIR}/assets/plumi.ico")

file(TO_CMAKE_PATH "${wsc_manifest_file}" WSC_MANIFEST_PATH)
file(TO_CMAKE_PATH "${wsc_resource_ids_file}" WSC_RESOURCE_IDS_PATH)
file(TO_CMAKE_PATH "${wsc_app_icon}" WSC_APP_ICON_PATH)
set(WSC_LOCALE_KO "${PROJECT_SOURCE_DIR}/assets/locales/ko.json")
set(WSC_LOCALE_EN "${PROJECT_SOURCE_DIR}/assets/locales/en.json")
# Visual Studio도 JSON만 바꿨을 때 resource를 다시 컴파일하도록 입력의 해시를 스크립트에 남긴다.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${WSC_LOCALE_KO}" "${WSC_LOCALE_EN}")
file(SHA256 "${WSC_LOCALE_KO}" WSC_KO_HASH)
file(SHA256 "${WSC_LOCALE_EN}" WSC_EN_HASH)
configure_file("${wsc_resource_directory}/locales.rc.in" "${WSC_LOCALE_RESOURCE}" @ONLY)
configure_file(
    "${wsc_manifest_template}"
    "${wsc_manifest_file}"
    @ONLY)
configure_file(
    "${wsc_resource_template}"
    "${WSC_GENERATED_RESOURCE}"
    @ONLY)
set_source_files_properties(
    "${WSC_GENERATED_RESOURCE}"
    PROPERTIES
        GENERATED TRUE
        OBJECT_DEPENDS "${wsc_manifest_file};${wsc_resource_ids_file};${wsc_app_icon}")

# 앱과 화면 테스트가 같은 아이콘과 테마별 타이틀을 쓰도록 라이브러리에 싣는다.
set(wsc_embed_script "${WSC_THIRD_PARTY_DIRECTORY}/luil/cmake/embed_binary.cmake")
set(wsc_svg_sources)
foreach(asset IN ITEMS plumi plumi-title plumi-title-dark)
    string(REPLACE "-" "_" symbol "${asset}_svg")
    set(svg "${PROJECT_SOURCE_DIR}/assets/${asset}.svg")
    set(source "${WSC_GENERATED_DIRECTORY}/${symbol}.cpp")
    add_custom_command(
        OUTPUT "${source}"
        COMMAND "${CMAKE_COMMAND}"
            "-DINPUT_FILE=${svg}"
            "-DOUTPUT_FILE=${source}"
            "-DSYMBOL=${symbol}"
            -P "${wsc_embed_script}"
        DEPENDS "${svg}" "${wsc_embed_script}"
        VERBATIM)
    list(APPEND wsc_svg_sources "${source}")
endforeach()

# 앱 코드 전체가 하나의 static library다. 계층(domain → application → infrastructure → presentation → platform)은
# 디렉터리 구조로 지키고 target 경계로는 나누지 않는다. 필터가 곧 source 목록이다 (wsc_add_source_filter).
set(wsc_lib_files)

# domain: 순수 규칙과 값 타입이다. 표준 라이브러리만 쓴다 — test가 luil 없이 돈다.
wsc_add_source_filter(wsc_lib_files "domain/model"
    domain/artifact_model.cpp
    domain/artifact_model.h
    domain/scan_model.cpp
    domain/scan_model.h)

wsc_add_source_filter(wsc_lib_files "domain/rules"
    domain/cleanup_location.cpp
    domain/cleanup_location.h
    domain/classifier.cpp
    domain/classifier.h
    domain/cmake_cache.cpp
    domain/cmake_cache.h
    domain/user_rules.cpp
    domain/user_rules.h)

wsc_add_source_filter(wsc_lib_files "domain/delete"
    domain/delete_plan.cpp
    domain/delete_plan.h)

wsc_add_source_filter(wsc_lib_files "domain/view"
    domain/korean_josa.cpp
    domain/korean_josa.h
    domain/text_catalog.cpp
    domain/text_catalog.h
    domain/size_format.cpp
    domain/size_format.h
    domain/treemap_layout.cpp
    domain/treemap_layout.h)

# application: 도메인 위의 포트다. AI 보조(artifact_advisor)는 v0.1에서 꺼 둔 구현(null_advisor)만 있다.
wsc_add_source_filter(wsc_lib_files "application"
    application/artifact_advisor.h
    application/null_advisor.cpp
    application/null_advisor.h
    application/saved_settings.cpp
    application/saved_settings.h)

# infrastructure: 파일 시스템 열거, 휴지통, 설정 파일, 삭제 기록이다. 화면은 모르고, 설정 파일은 luil의 원자적 쓰기와 JSON만 빌린다.
wsc_add_source_filter(wsc_lib_files "infrastructure"
    infrastructure/json_text_catalog.cpp
    infrastructure/json_text_catalog.h)
wsc_add_source_filter(wsc_lib_files "platform/win32"
    platform/win32/win32_locale.cpp
    platform/win32/win32_locale.h)
wsc_add_source_filter(wsc_lib_files "infrastructure/win32"
    infrastructure/win32/delete_log.cpp
    infrastructure/win32/delete_log.h
    infrastructure/win32/drive_kind.cpp
    infrastructure/win32/drive_kind.h
    infrastructure/win32/elevation.cpp
    infrastructure/win32/elevation.h
    infrastructure/win32/marker_file_reader.cpp
    infrastructure/win32/marker_file_reader.h
    infrastructure/win32/recycle_bin.cpp
    infrastructure/win32/recycle_bin.h
    infrastructure/win32/settings_store.cpp
    infrastructure/win32/settings_store.h
    infrastructure/win32/cleanup_locations.cpp
    infrastructure/win32/cleanup_locations.h
    infrastructure/win32/workspace_scanner.cpp
    infrastructure/win32/workspace_scanner.h)

# presentation: luil 화면이다. driver가 상태를 들고, 뷰 빌더가 frame마다 tree를 짓는다.
wsc_add_source_filter(wsc_lib_files "presentation/app"
    presentation/app_state.h
    presentation/cleaner_driver.cpp
    presentation/cleaner_driver.h
    presentation/commands.cpp
    presentation/commands.h
    presentation/delete_controller.cpp
    presentation/delete_controller.h
    presentation/drive_space_controller.cpp
    presentation/drive_space_controller.h
    presentation/element_kinds.h
    presentation/help_content.cpp
    presentation/help_content.h
    presentation/intents.h
    presentation/path_text.cpp
    presentation/path_text.h
    presentation/result_relay.cpp
    presentation/result_relay.h
    presentation/quick_rule.cpp
    presentation/quick_rule.h
    presentation/rules_editor.cpp
    presentation/rules_editor.h
    presentation/rules_preview_controller.cpp
    presentation/rules_preview_controller.h
    presentation/scan_controller.cpp
    presentation/scan_controller.h
    presentation/treemap_model.cpp
    presentation/treemap_model.h
    presentation/workspace_groups.cpp
    presentation/workspace_groups.h
    presentation/workspace_view_model.cpp
    presentation/workspace_view_model.h)

wsc_add_source_filter(wsc_lib_files "presentation/views"
    presentation/app_style.cpp
    presentation/app_style.h
    presentation/category_colors.cpp
    presentation/category_colors.h
    presentation/views/app_caption.cpp
    presentation/views/app_caption.h
    presentation/views/artifact_table.cpp
    presentation/views/artifact_table.h
    presentation/views/delete_dialogs.cpp
    presentation/views/delete_dialogs.h
    presentation/views/detail_card.cpp
    presentation/views/detail_card.h
    presentation/views/help_dialog.cpp
    presentation/views/help_dialog.h
    presentation/views/main_view.cpp
    presentation/views/main_view.h
    presentation/views/menu_bar_row.cpp
    presentation/views/menu_bar_row.h
    presentation/views/node_menu.cpp
    presentation/views/node_menu.h
    presentation/views/result_card.cpp
    presentation/views/result_card.h
    presentation/views/quick_rule_dialog.cpp
    presentation/views/quick_rule_dialog.h
    presentation/views/rules_dialog.cpp
    presentation/views/rules_dialog.h
    presentation/views/cleanup_locations_dialog.cpp
    presentation/views/cleanup_locations_dialog.h
    presentation/views/scan_errors_dialog.cpp
    presentation/views/scan_errors_dialog.h
    presentation/views/scanning_view.cpp
    presentation/views/scanning_view.h
    presentation/views/settings_appearance.cpp
    presentation/views/settings_appearance.h
    presentation/views/settings_dialog.cpp
    presentation/views/settings_dialog.h
    presentation/views/summary_bar.cpp
    presentation/views/summary_bar.h
    presentation/views/workspace_sidebar.cpp
    presentation/views/workspace_sidebar.h
    presentation/views/toasts.cpp
    presentation/views/toasts.h
    presentation/views/view_parts.cpp
    presentation/views/view_parts.h
    presentation/views/welcome_view.cpp
    presentation/views/welcome_view.h)

# 앱 그림과 칸 수천 개를 직접 그리는 크기 지도다.
wsc_add_source_filter(wsc_lib_files "presentation/ui"
    ${wsc_svg_sources}
    presentation/ui/app_icon.cpp
    presentation/ui/app_icon.h
    presentation/ui/treemap_element.cpp
    presentation/ui/treemap_element.h)

add_library(wsc_lib STATIC ${wsc_lib_files})
target_include_directories(wsc_lib
    PUBLIC
        "${WSC_SOURCE_DIRECTORY}")
target_compile_definitions(wsc_lib
    PRIVATE
        WSC_VERSION="${PROJECT_VERSION}")
target_link_libraries(wsc_lib
    PUBLIC
        wsc_project_options
        luil::luil
        advapi32
        ole32
        shell32)

set(wsc_app_files)
wsc_add_source_filter(wsc_app_files "app"
    platform/win32/main.cpp)
wsc_add_source_filter(wsc_app_files "resource"
    "${WSC_LOCALE_RESOURCE}"
    "${WSC_GENERATED_LUIL_RESOURCE}"
    "${WSC_GENERATED_RESOURCE}")
add_executable(${PROJECT_NAME} WIN32 ${wsc_app_files})
target_link_libraries(${PROJECT_NAME} PRIVATE wsc_lib)
wsc_disable_automatic_windows_manifest(${PROJECT_NAME})
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION .)
