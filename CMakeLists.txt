cmake_minimum_required(VERSION 4.2.0 FATAL_ERROR)

cmake_policy(SET CMP0091 NEW)

# Skia 패키지가 정적 CRT로 빌드되어 있어 앱과 luil도 같은 CRT를 쓴다. project() 앞에 정해야 luil이 그대로 따른다.
set(WSC_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_MSVC_RUNTIME_LIBRARY "${WSC_MSVC_RUNTIME_LIBRARY}")

project(Plumi VERSION 0.2.0 LANGUAGES CXX RC)

set(WSC_CXX_STANDARD 20)
set(WSC_MINIMUM_MSVC_VERSION 1940)
set(WSC_MINIMUM_WINDOWS_SDK_VERSION "10.0.22621.0")
set(WSC_TARGET_ARCHITECTURE "x64")
set(WSC_SUPPORTED_GENERATORS
    "Visual Studio 17 2022"
    "Visual Studio 18 2026"
)

set(WSC_CMAKE_DIRECTORY "${PROJECT_SOURCE_DIR}/cmake")
set(WSC_THIRD_PARTY_DIRECTORY "${PROJECT_SOURCE_DIR}/third_party")
set(WSC_SOURCE_DIRECTORY "${PROJECT_SOURCE_DIR}/src")
set(WSC_TEST_DIRECTORY "${PROJECT_SOURCE_DIR}/tests")
set(WSC_GENERATED_DIRECTORY "${PROJECT_BINARY_DIR}/generated")
set(WSC_GENERATED_RESOURCE "${WSC_GENERATED_DIRECTORY}/plumi.rc")
set(WSC_LOCALE_RESOURCE "${WSC_GENERATED_DIRECTORY}/plumi_locales.rc")
# luil이 요구하는 resource(코디콘 폰트·라이선스·고지) 조각이다. ID 101~104는 luil이 쓰고 앱 resource는 105부터다.
set(WSC_GENERATED_LUIL_RESOURCE "${WSC_GENERATED_DIRECTORY}/luil_resources.rc")
set(WSC_THIRD_PARTY_NOTICES "${WSC_GENERATED_DIRECTORY}/third_party_notices.txt")

set(CMAKE_CXX_STANDARD ${WSC_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# C++20 module은 쓰지 않는다. 의존성 스캔을 끄면 빌드가 빨라진다.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

option(WSC_BUILD_TESTS "Build the Plumi test targets." OFF)
option(WSC_ENABLE_MSVC_ANALYZE "Enable MSVC /analyze for project sources." OFF)

include("${WSC_CMAKE_DIRECTORY}/macro.cmake")
include("${WSC_CMAKE_DIRECTORY}/compiler/msvc.cmake")
include("${WSC_CMAKE_DIRECTORY}/platform/windows.cmake")

wsc_validate_windows_platform(
    ARCHITECTURE "${WSC_TARGET_ARCHITECTURE}"
    MINIMUM_SDK_VERSION "${WSC_MINIMUM_WINDOWS_SDK_VERSION}"
    SUPPORTED_GENERATORS ${WSC_SUPPORTED_GENERATORS}
)
wsc_validate_msvc(MINIMUM_VERSION "${WSC_MINIMUM_MSVC_VERSION}")
wsc_configure_msvc_link_directories()

add_library(wsc_project_options INTERFACE)
target_compile_features(wsc_project_options INTERFACE cxx_std_${WSC_CXX_STANDARD})
wsc_apply_windows_options(wsc_project_options)
wsc_apply_msvc_options(
    wsc_project_options
    ENABLE_ANALYZE "${WSC_ENABLE_MSVC_ANALYZE}"
)

# UI 프레임워크 luil이다. Skia 패키지는 third_party/luil/third_party/skia-prep에 미리 준비한다.
#  - 웹 콘텐츠를 쓰지 않으므로 WebView2 SDK 준비를 생략한다.
#  - LUIL_BUILD_TESTS는 끈다. 앱 test가 생겨도 Catch2를 두 벌 add_subdirectory하지 않게 한다.
#  - SYSTEM: luil 공개 헤더를 앱의 경고 수준 밖에 둔다.
set(LUIL_BUILD_TESTS OFF)
set(LUIL_BUILD_EXAMPLES OFF)
set(LUIL_BUILD_TOOLING OFF)
set(LUIL_ENABLE_WEBVIEW OFF)
# 앱 아이콘과 타이틀을 화면 배율에 맞춰 그린다.
set(LUIL_ENABLE_SVG ON)
add_subdirectory(third_party/luil SYSTEM)
# luil의 고지·resource 함수는 호출 scope의 세 변수를 읽는다. 하위 디렉터리 변수는 부모로 올라오지 않아 다시 정한다.
set(LUIL_SOURCE_DIRECTORY "${WSC_THIRD_PARTY_DIRECTORY}/luil/src")
set(LUIL_ASSET_DIRECTORY "${WSC_THIRD_PARTY_DIRECTORY}/luil/assets/codicons")
set(LUIL_NLOHMANN_JSON_ROOT "${WSC_THIRD_PARTY_DIRECTORY}/luil/third_party/nlohmann_json")
luil_generate_third_party_notices("${WSC_THIRD_PARTY_NOTICES}")
file(READ "${PROJECT_SOURCE_DIR}/docs/licenses/cyella.md" WSC_CYELLA_LICENSE)
file(APPEND "${WSC_THIRD_PARTY_NOTICES}" "\n\nCyella text catalog\n${WSC_CYELLA_LICENSE}")
luil_configure_resource_script("${WSC_GENERATED_LUIL_RESOURCE}" "${WSC_THIRD_PARTY_NOTICES}")

if(WSC_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(src)
if(WSC_BUILD_TESTS)
    add_subdirectory(tests)
endif()

wsc_set_ide_folder("Libraries" wsc_lib luil)
if(WSC_BUILD_TESTS)
    wsc_set_ide_folder("Tests" wsc_tests)
endif()
