set(wsc_resource_directory "${CMAKE_CURRENT_SOURCE_DIR}/platform/win32/resources")
# manifest의 assemblyIdentity 버전이 VERSIONINFO처럼 project()의 버전을 따르게 템플릿에서 빌드 폴더로 만든다.
set(wsc_manifest_template "${wsc_resource_directory}/workspace_cleaner.manifest.in")
set(wsc_manifest_file "${WSC_GENERATED_DIRECTORY}/workspace_cleaner.manifest")
set(wsc_resource_ids_file "${wsc_resource_directory}/resource_ids.h")
set(wsc_resource_template "${wsc_resource_directory}/workspace_cleaner.rc.in")

file(TO_CMAKE_PATH "${wsc_manifest_file}" WSC_MANIFEST_PATH)
file(TO_CMAKE_PATH "${wsc_resource_ids_file}" WSC_RESOURCE_IDS_PATH)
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
        OBJECT_DEPENDS "${wsc_manifest_file};${wsc_resource_ids_file}")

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
    domain/classifier.cpp
    domain/classifier.h
    domain/cmake_cache.cpp
    domain/cmake_cache.h)

wsc_add_source_filter(wsc_lib_files "domain/delete"
    domain/delete_plan.cpp
    domain/delete_plan.h)

wsc_add_source_filter(wsc_lib_files "domain/view"
    domain/size_format.cpp
    domain/size_format.h
    domain/treemap_layout.cpp
    domain/treemap_layout.h)

# infrastructure: 파일 시스템 열거와 휴지통이다. Win32만 쓰고 luil은 모른다.
wsc_add_source_filter(wsc_lib_files "infrastructure/win32"
    infrastructure/win32/recycle_bin.cpp
    infrastructure/win32/recycle_bin.h
    infrastructure/win32/workspace_scanner.cpp
    infrastructure/win32/workspace_scanner.h)

wsc_add_source_filter(wsc_lib_files "presentation/app"
    presentation/cleaner_app.cpp
    presentation/cleaner_app.h)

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
        ole32
        shell32)

set(wsc_app_files)
wsc_add_source_filter(wsc_app_files "app"
    platform/win32/main.cpp)
wsc_add_source_filter(wsc_app_files "resource"
    "${WSC_GENERATED_LUIL_RESOURCE}"
    "${WSC_GENERATED_RESOURCE}")
add_executable(workspace_cleaner WIN32 ${wsc_app_files})
set_target_properties(workspace_cleaner PROPERTIES OUTPUT_NAME "workspace-cleaner")
target_link_libraries(workspace_cleaner PRIVATE wsc_lib)
wsc_disable_automatic_windows_manifest(workspace_cleaner)
install(TARGETS workspace_cleaner RUNTIME DESTINATION .)
