# luil API 지도 — workspace-cleaner 구현 가이드

표기 규칙: **[확인]**은 헤더·예제·빌드로 직접 확인한 것이다(경로를 붙였다). **[추측]**은 확인하지 못한 판단이다. 경로는 따로 적지 않으면 `S:\Lusain\luil` 기준이다.

## 0. 출처와 판(版)

- 읽은 luil은 `S:\Lusain\luil`의 로컬 `main` **e79c480**이다. [확인]
- 이 로컬 main은 `origin/main`(https://github.com/yuldk/luil.git)보다 223 커밋 앞서고 388 커밋 뒤처져 있다(마지막 fetch 기준). 갈라진 상태다. [확인] `git status -sb`
  - GitHub URL로 서브모듈을 걸면 아래 API와 다른 판이 올 수 있다.
  - 새 앱에서는 로컬 경로를 쓴다. 예: `git submodule add S:/Lusain/luil third_party/luil`, 또는 `LUIL_ROOT` 캐시 변수로 `add_subdirectory`.
  - push는 금지다.
- cyella의 서브모듈은 73a9914이고, 로컬 main의 조상이다. [확인]
- 이 문서의 모든 시그니처는 e79c480 헤더 주석을 기준으로 했다.

## 1. CMake 최소 구성 — 스모크 빌드 통과 [확인]

`C:\Users\Lusain\AppData\Local\Temp\claude\s\420961643576\scratchpad\luil_smoke\CMakeLists.txt`에서 확인했다.

- 대상: hello 예제 그대로.
- 생성기와 옵션: VS 18 2026 x64, `LUIL_ENABLE_WEBVIEW=OFF`, `-DLUIL_SKIA_ROOT=S:/Lusain/cyella/third_party/luil/third_party/skia-prep`.
- 결과: configure와 Release 빌드가 성공해 `luil_smoke.exe`가 나왔다.
- cyella의 `cmake/` 매크로는 하나도 쓰지 않았다.

```cmake
cmake_minimum_required(VERSION 4.2.0 FATAL_ERROR)
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # Skia와 같은 정적 CRT, project() 앞
project(workspace_cleaner VERSION 0.1.0 LANGUAGES CXX RC)                  # RC 필수
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

set(LUIL_ROOT "${PROJECT_SOURCE_DIR}/third_party/luil" CACHE PATH "luil source tree")
set(LUIL_BUILD_TESTS OFF)      # ON이면 luil이 자기 Catch2를 add_subdirectory한다 (cyella 주석)
set(LUIL_BUILD_EXAMPLES OFF)
set(LUIL_BUILD_TOOLING OFF)
set(LUIL_ENABLE_WEBVIEW OFF)   # WebView2 SDK 불필요, 고지에서도 빠진다
add_subdirectory("${LUIL_ROOT}" "${CMAKE_BINARY_DIR}/luil" SYSTEM)
# 고지·리소스 함수는 호출 scope의 세 변수를 읽는다. 하위 디렉터리 변수는 부모로 올라오지 않는다.
set(LUIL_SOURCE_DIRECTORY "${LUIL_ROOT}/src")
set(LUIL_ASSET_DIRECTORY "${LUIL_ROOT}/assets/codicons")
set(LUIL_NLOHMANN_JSON_ROOT "${LUIL_ROOT}/third_party/nlohmann_json")
set(app_notices "${CMAKE_BINARY_DIR}/generated/third_party_notices.txt")
set(app_luil_rc "${CMAKE_BINARY_DIR}/generated/luil_resources.rc")
luil_generate_third_party_notices("${app_notices}")
luil_configure_resource_script("${app_luil_rc}" "${app_notices}")

add_executable(workspace_cleaner WIN32 src/main.cpp ... "${app_luil_rc}")
target_compile_definitions(workspace_cleaner PRIVATE NOMINMAX UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_compile_options(workspace_cleaner PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor /MP)
target_link_libraries(workspace_cleaner PRIVATE luil::luil)
```

**CMake 함정**
- luil 자체가 생성기를 검사한다. 통과하는 것은 "Visual Studio 17 2022"·"Visual Studio 18 2026" x64와 Windows SDK 10.0.22621 이상뿐이다(`CMakeLists.txt`의 `luil_validate_windows_platform`). Ninja는 실패한다. [확인]
- Skia 패키지 위치 [확인]
  - 기본 위치는 `${LUIL_ROOT}/third_party/skia-prep`다. 로컬 `S:\Lusain\luil`에는 없다(무시 대상이다).
  - 방법 a: `-DLUIL_SKIA_ROOT=`로 cyella의 `skia-prep`(629MB, Debug와 Release)를 가리킨다. 스모크 빌드가 이 방법을 썼다.
  - 방법 b: 오프라인 설치. 서브모듈 안에서 `scripts\fetch_skia.ps1 -Configuration Debug,Release -ArchiveDirectory S:\Lusain\cyella\third_party\luil\third_party\skia-prep-archives -Offline`을 실행한다.
  - 핀 판번 `skia-157-b94213a11b3a-r1`이 두 저장소에서 같다(`third_party/skia-prep.json`과 cyella `skia-prep/VERSION.json`). 다만 방법 b는 실행해 보지 않았다.
- nlohmann_json은 luil의 서브모듈이고 고지 생성에도 필요하다. 서브모듈로 넣으면 `git -C third_party/luil submodule update --init third_party/nlohmann_json`이 필요하다. `md4c`는 저장소에 들어 있다. [확인]
- Skia는 clang-cl로 빌드된 패키지지만 소비자는 MSVC 그대로 쓴다. clang은 설치할 필요가 없다(`docs/concepts/consumer-contract.md`). [확인]
- 구성은 Debug와 Release만 쓴다. [추측] luil의 `CMAKE_MAP_IMPORTED_CONFIG_*`가 luil scope에만 설정되므로 RelWithDebInfo는 위험할 수 있다.
- cyella의 `cmake/` 매크로에 대한 판단: 스모크 빌드에는 하나도 필요 없었다.
  - `cyella_configure_msvc_link_directories`는 luil이 자기 scope에서 따로 부른다.
  - 앱 규모로 키울 때 가져올 만한 것: `cyella_add_source_filter`, `cyella_set_ide_folder`(macro.cmake), `cyella_disable_automatic_windows_manifest`(platform/windows.cmake, `/MANIFEST:NO`). 마지막 것은 앱 rc에 manifest를 직접 싣을 때만 필요하다.
- 앱 리소스 [확인] cyella `src/platform/win32/resources/*`, `src/CMakeLists.txt`
  - ID 101~104는 luil의 rc 조각이 쓴다. 앱 리소스는 105부터 쓴다.
  - 앱 rc는 `configure_file`로 만든다. 들어갈 것: `1 24 "manifest"`, `IDI_APP ICON`, VERSIONINFO.
  - manifest에는 `PerMonitorV2`와 `longPathAware`를 넣는다. 깊은 빌드 트리를 지우는 앱이라 `longPathAware`가 필요하다.
  - manifest를 실으면 `/MANIFEST:NO`를 함께 쓴다.
  - 창 아이콘은 `window_config::icon_resource = 105`로 지정한다.

## 2. 진입점·창·스레드 골격

관련 헤더: `include/luil/win32/win32_window.h`, `include/luil/app/app_host.h`, `include/luil/app/app_delegate.h`, `include/luil/ui/ui_interaction.h`. [확인]

- 네임스페이스: `logic_driver`, `ui_frame`, `ui_popup`, `ui_window`, `app_host`, `app_delegate`는 `luil::`다. 창 관련만 `luil::win32::`다(`window_config`, `window_delegate`, `window_environment`, `run_application_window`, `enable_per_monitor_dpi_awareness`, `com_sta_scope`, `command_line_arguments`). hello가 쓰는 `luil::win32::logic_driver`/`ui_frame`은 옛 별칭이다(consumer-contract.md). [확인]
- 스레드 셋 [확인] `docs/concepts/threading-model.md`
  - UI 스레드는 `run_application_window`를 부른 스레드다.
  - input 스레드는 `interaction_policy`를 돌린다.
  - logic 스레드는 `logic_driver`를 돌린다. 앱 상태는 여기서만 바꾼다.

```cpp
int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPWSTR, _In_ int)
{
    luil::win32::enable_per_monitor_dpi_awareness();
    const luil::win32::com_sta_scope com {};                 // 파일 대화상자·TSF·OS 드롭·UIA가 요구
    luil::set_ui_typeface_families({ u8"Malgun Gothic", u8"Segoe UI" });  // luil/text/fonts.h, 앱 시작 전
    luil::win32::window_config config {};
    config.class_name = L"WorkspaceCleaner.Window";
    config.caption = make_caption();      // tree의 caption_element와 **같은 값**이어야 버튼 자리가 맞는다
    config.initial_width = 1280; config.initial_height = 800;
    config.accept_file_drop = true;       // 폴더 끌어 놓기 → delegate::on_file_dropped
    config.icon_resource = 105;
    app_driver driver {}; app_policy policy {}; app_delegate delegate { &driver.relay() };
    luil::win32::window_environment environment {};
    environment.driver = &driver; environment.policy = &policy; environment.delegate = &delegate;
    return luil::win32::run_application_window(config, environment);
}
```

### logic_driver의 가상 함수 [확인] app_host.h 566~630

- 순수 가상:
  - `void handle(luil::app_message)`
  - `std::shared_ptr<const luil::ui_frame> make_frame()`
  - `luil::app_message make_close_message()`
  - `bool shutdown_completed() const`
- 선택:
  - `start()`: 시작할 때 한 번.
  - `cancel() noexcept`: UI 스레드에서 불린다.
  - `stop_workers()`: 종료 순서 안에서 UI 스레드가 부른다.
  - `next_tick()`: `std::optional<steady_clock::time_point>`를 돌려준다.
  - `tick(now)`
- 스레드 안전 조건: `cancel`, `make_close_message`, `shutdown_completed`는 UI 스레드에서도 불리므로 스레드 안전해야 한다. 보통 `std::atomic<bool> closed_`를 쓴다.
- 예외는 오류를 전달하는 수단이 아니다. 예외가 나면 logic 스레드가 멈추고 `app_host::faulted()`가 참이 된다. 오류는 메시지나 frame 상태로 나른다.

### 메시지(intent) 패턴 [확인] `ui/app_message.h`, `ui/ui_events.h`, `examples/hello`

- intent는 평범한 struct다.
- 처리할 때는 `if (const auto* m { message.get<scan_intent>() }; m != nullptr) { ... }`로 꺼낸다.
- 요소에 넣는 쪽은 받는 칸의 형에 맞춘다.
  - `ui_action` 칸(`set_action`, `check_config::toggle`, `info_bar_config::action`)에는 `luil::make_message_action(intent)`를 넣는다.
  - `std::function<input_action(...)>` 칸(`virtual_list_config::select`, `table_config::sort_request`, `scroll` 등)에는 람다 안에서 `luil::make_app_action(intent)`를 돌려준다.
  - 좌표가 필요하면 `[](const luil::ui_action_context& c) -> std::vector<luil::input_action> { return { luil::make_app_action(menu_intent { c.x, c.y }) }; }` 꼴로 쓴다. `c.x`/`c.y`는 물리 픽셀 창 좌표다(`examples/widgets/popups_section.cpp:56`).
- `make_frame`은 메시지를 처리할 때마다 tree를 **처음부터 다시 짓는다**.

### tree와 frame 조립 [확인] `examples/hello/hello_app.cpp`, `ui/root_element.h`

- 크기 단위
  - metrics 메시지의 width/height는 물리 픽셀이다.
  - 요소 config의 길이는 논리 픽셀이다.
  - root의 직계 자식은 앱이 `arrange({ rect, scale })`로 직접 배치한다.

```cpp
auto root { std::make_unique<luil::root_element>() };
root->arrange({ { 0, 0, width, height }, scale });
const float cap_h { luil::caption_element::height_for(caption) * scale };
auto cap { std::make_unique<luil::caption_element>(caption) };
cap->arrange({ { 0, 0, width, cap_h }, scale }); root->add(std::move(cap));
auto body { build_body(...) };                       // stack 등
body->arrange({ { 0, cap_h, width, height - cap_h }, scale }); root->add(std::move(body));
// 덮개(message box)·토스트는 맨 뒤에 add해 위에 그린다
auto frame { std::make_shared<luil::ui_frame>() };
frame->tree = std::make_shared<const luil::ui_tree>(std::move(root));
frame->appearance = luil::appearance_settings { .theme = luil::theme_preference::dark }; // system/light/dark
frame->file_dialog = file_dialog_;            // std::optional<file_dialog_request>
frame->taskbar.progress = { luil::taskbar_progress_state::normal, 0.42f }; // app/taskbar.h
frame->popups.push_back(...);
return frame;
```

- 창 크기는 `window_delegate`의 `make_window_metrics_message(w, h, scale)`가 받는다. 폭 등급이 필요하면 `make_metrics_message(const window_metrics&)`를 쓴다. 받은 값을 metrics intent로 돌려준다.
- 데스크톱 앱 바는 `app_bar_element`가 아니다. `app_bar_element`는 모바일용이다. 데스크톱은 `caption_element`를 쓰고, 버튼은 `caption_config::app_buttons`(`caption_app_button{ key, glyph, tooltip, ui_action action, enabled }`)로 넣는다. [확인] `ui/caption_element.h`

### policy가 꼭 있어야 한다 [확인] `ui/ui_interaction.h` 316~324, `examples/widgets/app.cpp`

- `interaction_policy::on_wheel`의 기본값은 `{}`다. **policy가 없으면 목록, 표, 흘리는 창이 휠로 스크롤되지 않는다.** hello처럼 `policy = nullptr`로 두면 안 된다.
- 최소 구현:
  - `on_wheel`: `return luil::route_wheel(tree, event, scroll_delta);`
  - `on_focus_moved`: `return luil::route_reveal(tree, focused);`
  - 메뉴를 쓰면 `menu()`가 `luil::menu_kinds { luil::ui_element_kind::menu, luil::ui_element_kind::menu_item }`를 돌려주고, `close_menu()`가 닫기 intent를 돌려준다.
  - 텍스트 입력은 5절에서 다룬다.

## 3. 배경 스캔과 결과를 logic 스레드로 보내기

**사실** [확인]
- `app_host::post_app_message(app_message)`는 어느 스레드에서 불러도 된다.
- 다만 inbox는 `reject_newest`다. 차면 **조용히 버린다**(app_host.h 713~721).
- host 참조는 `app_delegate::on_started(luil::app_host&)`에서 얻는다(UI 스레드, 이벤트 루프 전).
- `window_delegate::on_native_window_destroying(host)`는 shutdown 앞에 한 번 온다.
- 종료 순서: `cancel()` → 종료 메시지 → `shutdown_completed()` → `stop_workers()` → join. 3초 예산을 넘기면 fail-fast한다(threading-model.md).

**권장 패턴**: cyella `src/platform/win32/operation_result_relay.{h,cpp}`를 줄여 쓴다. [확인]
- 결과 큐: `std::mutex`와 `std::vector<app_message>`.
- `post()`는 큐에 넣고, 깨우는 메시지는 아직 보낸 적이 없을 때만 `host_->post_app_message_ticketed(relay_drain_intent{})`로 하나 보낸다. 0이 돌아오면 실패다.
- `bind(host)`는 `on_started`에서, `unbind()`는 `stop_workers`나 `on_native_window_destroying`에서 부른다.
- driver의 `handle()` 첫 줄에서 `relay_.drain(sink)`로 모두 꺼내 처리한다.

**진행률**: 메시지를 쏟지 말고 합친다.
- 방법 a(권장): 워커는 `std::atomic`이나 mutex로 보호한 진행 스냅숏(파일 수, 바이트, 현재 경로)만 갱신한다.
  - 스캔 중에는 driver의 `next_tick()`이 `now + 100ms`를 돌려준다.
  - `tick(now)`가 스냅숏을 상태로 옮기면 frame이 새로 게시된다(app_host.h 612~628). 스레드나 메시지가 따로 필요 없다.
- 방법 b: `luil::messaging::latest_slot<T>`(`messaging/latest_slot.h`, `publish()`가 최신 값만 남긴다).
- 취소와 우선순위
  - 취소는 `std::stop_source`나 atomic 플래그로 한다. `cancel()`과 `stop_workers()`에서 세우고 join한다.
  - 워커 스레드에서 `luil::set_background_priority(true)`를 부른다(`app/platform_services.h`).
  - 막힌 동기 I/O를 끊어야 하면 `luil::blocking_io_canceller`를 쓴다(워커 스레드에서 생성하고 `cancel()`은 아무 스레드에서나).

## 4. 레이아웃

**stack** [확인] `ui/stack_element.h`
- `stack_element(ui_element_id, stack_config{ direction (column|row), spacing, padding (edge_insets), cross_alignment, main_alignment })`
- 담는 방법
  - `add(child, float length)`: 고정 길이.
  - `add(child, stack_item{ .length, .weight, .cross_length, .minimum, .maximum, .fit })`
  - `add_flexible(child, weight=1)`
  - `add_fit(child)`: 글이 든 자식에 쓴다. `preferred_size`로 길이를 묻는다.
  - `add_gap(len)`, `add_flexible_gap()`
- 교차축 길이는 반드시 `.cross_length =`로 준다.

**panel** [확인] `ui/panel_element.h`
- `panel_element(id, panel_config{ background, corner_radius, border, border_sides, shadow })`, 내용은 `set_content(child)`.
- 색 칸은 `std::function<ui_color(const ui_color_palette&)>` 선택자다. 비면 `surface_background`다.

**split** [확인] `ui/split_handle_element.h`
- 분할 **컨테이너는 없다**. 두 판 사이에 `split_handle_element(id, split_handle_config{ axis (horizontal|vertical), grows (toward_end|toward_start), resize = [](float delta){ return make_app_action(...); }, finish, resting_divider })`를 고정 길이(예: 6)로 끼운다.
- 판 길이는 앱 상태다. delta(논리 px)를 받아 앱이 범위를 다듬는다.

**scroll** [확인] `ui/scroll_area_element.h`
- `scroll_area_element(scroll_area_config{ owner, content_height, scroll_offset, scroll, scroll_to, scroll_to_percent, bar, bar_tab_stop, edges })`, 내용은 `set_content`.
- `content_height`는 담는 쪽이 세어 넘긴다(측정 단계가 없다).
- `scroll`과 `scroll_to`를 둘 다 준다. 범위를 다듬은 값은 `metrics()`로 읽는다.

**그 밖** [확인] `docs/components.md`
- `grid_element`: 폼. `grid_track::fit()`/`fixed()`/flexible.
- `layer_element`: 겹침.
- `wrap_element`, `strip_element`
- `sidebar_element`(`sidebar_config{ side, expanded_width, collapsed_width, collapsed }`)
- `group_element`: 접이식(`group_config{ owner, title, collapsed, toggle }`).
- `dock_element`

## 5. 요소 카탈로그

모두 [확인]이다. 헤더는 `include/luil/ui/` 기준이다.

**버튼과 아이콘**
- 아이콘 버튼은 `button_element(id, button_config{ glyph, icon_size, role (toolbar|caption|caption_close|danger), active, foreground... })`다.
  - 클릭은 `set_action(luil::ui_trigger::left_click, make_message_action(...))`로 단다.
  - 툴팁은 `set_tooltip(u8"...")`이고, 아이콘만 있는 버튼에서는 필수다.
  - 손 커서는 `set_cursor(luil::ui_cursor::hand)`로 직접 켠다.
- 글자 버튼은 `text_button_element(id, text_button_config{ text, visual (normal|accent|link|danger), glyph, default_button, selected })`다(`dialog_elements.h`). 높이 상수는 `text_button_height = 28`이고, 보통 `add_fit`으로 담는다.
- codicon은 `#include "luil/generated/codicons.h"`로 쓴다. 상수 이름은 `luil::codicons::icon_<이름, -를 _로>`다. 존재를 확인한 것: `icon_folder`, `icon_folder_opened`, `icon_trash`, `icon_refresh`, `icon_search`, `icon_play`, `icon_debug_stop`, `icon_settings_gear`, `icon_graph`, `icon_pie_chart`, `icon_layers`, `icon_clear_all`, `icon_warning`, `icon_check`, `icon_sparkle`, `icon_filter`, `icon_root_folder`, `icon_file_binary`, `icon_archive`, `icon_zap`, `icon_copilot`, `icon_discard`, `icon_close`, `icon_chevron_right`, `icon_tools`, `icon_database`. 이름은 `assets/codicons/mapping.json`과 `cmake/generate_codicons.cmake`에서 확인했다.

**체크박스와 토글**
- `check_element(check_config{ owner, style, label, checked, mixed, toggle, tooltip })`다. 생성자에 id를 받지 않는다.
- `style` 값: `checkbox`, `radio`, `toggle_switch`, `toggle_button`, `toggle_chip`. 높이는 `check_element::height_for(cfg)`이고 줄 높이 상수는 `check_row_height = 24`다.
- 폴더 체크처럼 자식 상태를 모을 때는 `aggregate_check(std::span<const check_state>)`를 쓴다.

**선택 묶음과 드롭다운**
- `choice_group_element`(`choice_group_config{ owner, style radio|segmented, items{value,label}, selected, select, name, width }`)
- `dropdown_element`(`dropdown_config{ owner, text, placeholder, open, toggle }`) + popup
- `combo_box_element`

**목록, 트리, 표**
- `list_element`: 계층이 있는 작은 목록.
- `virtual_list_element(virtual_list_config)`: 큰 목록이나 트리.
  - 항목은 `virtual_list_item{ key, label, height, enabled, depth, expansion (list_expansion::none|collapsed|expanded) }`다. 평탄화는 앱이 한다.
  - 트리로 쓰려면 `set_expanded = [](const std::u8string& key, bool e){...}`를 단다.
  - 큰 모델은 `shared_items`(`std::shared_ptr<const std::vector<virtual_list_item>>`)로 넘긴다. 매 frame 복사를 피한다.
- `table_element(table_config)`: 산출물 목록에 가장 잘 맞는다(`table_element.h`). 열은 `table_column{ key, header, width, min_width, align (start|end), elide, sort, resizable, sortable }`이고, 칸은 `cell_text` 또는 `build_cell`로 채운다.
  - **트리 열**: `tree_column = u8"name"`과 `rows.set_expanded`.
  - **삼상 체크 열**: `check_column`, `check_state_of(row, idx) -> check_state`, `toggle_check(key)`.
  - 정렬은 `sort_request`, 열 폭은 `resize_column`과 `resize_column_end`다.
  - 행 쪽(`rows`)에는 `multiple_selection`, `selection`, `cursor`, `pick`, `move_with`, `double_click`, `context_menu(key, ctx)`, `scroll`, `scroll_to`가 있다.
  - 실제 사용 예: `examples/demo/workbench_page.cpp` 1206~1263.

```cpp
luil::table_config t {}; t.owner = u8"artifacts"; t.columns = columns_;
t.rows.shared_items = rows_;                       // 평탄화한 트리 (depth, expansion)
t.rows.multiple_selection = true; t.rows.selection = selection_; t.rows.cursor = cursor_;
t.rows.scroll_offset = scroll_;
t.rows.scroll = [](float d){ return luil::make_app_action(table_scroll_intent{ d }); };
t.rows.set_expanded = [](const std::u8string& k, bool e){ return luil::make_app_action(expand_intent{ k, e }); };
t.tree_column = u8"name"; t.check_column = u8"name";
t.check_state_of = [model](const luil::virtual_list_item& r, std::size_t){ return model->check_of(r.key); };
t.toggle_check = [](const std::u8string& k){ return luil::make_app_action(toggle_check_intent{ k }); };
t.cell_text = [model](const luil::virtual_list_item& r, std::size_t, const luil::table_column& c){ return model->text(r.key, c.key); };
auto table { std::make_unique<luil::table_element>(std::move(t)) }; table->set_access_name(u8"산출물");
```

**진행 표시**
- 진행률: `progress_element(id, progress_config{ value 0..1, thickness 4 })`, 높이 `progress_element::height_for(cfg)`. 값을 모르는 진행은 담지 않는다.
- 불확정 진행: `spinner_element(id, spinner_config{ name, size })`.
- 작업 표시줄 진행률은 `ui_frame::taskbar`로 낸다.

**탭**
- `tab_bar_element(tab_bar_config{ owner, items{key,label,icon,closable,badge}, selected, tab_width, select = [](const std::u8string& k){...}, close, ... })`

**경로 막대**
- `breadcrumb_element(breadcrumb_config{ owner, segments{key,label,has_children}, navigate(key), open_children(key, ctx), name, ... })`, 높이는 `breadcrumb_element::height_for(cfg)`.

**툴팁**
- 요소가 아니다. `ui_element::set_tooltip(u8string)`이나 `set_tooltip_content(tooltip_config{ content tree, ... })`로 단다. 마크다운은 `make_markdown_tooltip`이다.

**정보 막대**
- `info_bar_element(info_bar_config{ owner, severity (ui_severity::info|success|warning|error), title, message, max_lines, action_label, action, close, close_tooltip })`.
- 높이는 `info_bar_element::measure(cfg, measure_context, width).height`로 재거나 `add_fit`으로 담는다.

**토스트**
- `toast_stack_element(toast_stack_config{ owner, corner, maximum_count, width }, std::vector<toast_config{ id, text, severity, action_label, action, shown_at }>)`. 만료 처리는 앱이 `next_tick`/`tick`으로 한다(`examples/widgets/app.cpp`).

**확인 대화상자**
- `luil::make_message_box(message_box_config{ owner, severity, title, body, buttons, check, result = [](std::u8string_view key){ return make_app_action(...); }, focus_return })`
  - 돌려받는 것은 `std::unique_ptr<modal_host_element>`다. 창 전체 rect로 arrange해 root 맨 뒤에 add한다.
  - 버튼 도우미: `message_box_ok`, `message_box_cancel`, `message_box_yes`, `message_box_no`.
  - 삭제 버튼은 `{ .key=u8"delete", .text=u8"삭제", .role=luil::message_box_role::destructive }`로 둔다. Enter 대상이 되지 않는다.
  - 출처: `ui/message_box.h`, `docs/message-box-design.md` 86~98.

**메뉴**
- `make_menu_popup(menu_config{ owner, items (menu_item_config{ key, label, icon, enabled, separator_above, kind, checked, shortcut_text, children }), select }, menu_popup_config{ id, x, y (논리 px), scale, dismiss })`가 `ui_popup`을 돌려준다. 이것을 `frame->popups`에 넣는다(`app/menu_popup.h`, luil-ui 스킬 `references/input-popup-focus.md`).

**폴더 선택** [확인] `app/file_dialog.h`, `examples/demo_main.cpp` 436~472
1. 상태에 `std::optional<luil::file_dialog_request>`를 둔다. 값: `{ .id = ++rev_, .kind = luil::file_dialog_kind::folder, .title = u8"작업 영역 열기" }`.
2. `frame->file_dialog`에 싣는다.
3. delegate의 `make_file_dialog_message(const file_dialog_result& r)`가 `luil::app_message { r }`를 돌려준다.
4. driver가 `r.id`를 대조한 뒤 상태를 비운다.
- 같은 id는 다시 열리지 않는다. `status`는 `chosen`, `cancelled`, `failed`, `unsupported` 중 하나다.

**텍스트 입력** (API 키, 필터, 경로) [확인] `dialog_elements.h`, `ui_interaction.h` 63·67, `examples/widgets`
- 요소: `text_input_element(id, luil::make_text_input_view(state_.draft, state_.composition, target), text_input_config{ placeholder, leading_glyph, clear, secret, reveal, error, ... })`
- 상태: `luil::text::text_edit_state draft`와 `std::optional<luil::text_composition_event> composition`.
- policy가 세 가지를 맡는다.
  - `text_target_of(kind)`가 `text_input_target`를 돌려준다. 이 표에 없으면 초점을 받지 못한다.
  - `make_text_edit_action`은 edit intent를 만든다.
  - `make_text_composition_action`은 composition intent를 만든다.
- driver는 `luil::apply_text_edit(state, request)`를 부른다.
- API 키 칸은 `secret = true`로 둔다. 점진 검색은 `view.displayed_text()`를 기준으로 한다.

**레이블과 배지**
- `label_element(id, label_config{ text, font_size, weight, color (primary|dim|error), elide (text_elide::start: 경로용), wrap, max_lines })`, 높이는 `label_element::height_for(cfg)`.
- `badge_element(id, badge_config{ text, tone neutral|accent|warning|error })`.

**상태 표시줄**
- **전용 요소가 없다.** components.md에 없고, `access_role::status_bar`만 있다.
- 하단 panel에 label을 row stack으로 넣어 만든다. 보조 기술 역할까지 주려면 `accessibility()`를 재정의한 얇은 커스텀 요소로 감싼다. [추측: 구성 방식]

## 6. 커스텀 요소 — 트레맵

**기반** [확인] `ui/ui_element.h`
- 반드시 재정의: `arrange(const arrange_context&)`(보통 `set_bounds(context.slot)`)와 `draw(draw_context&, const interaction_snapshot&) const`.
- 선택 재정의
  - `preferred_size(const measure_context&, float)`
  - `hit_test(x, y)`: 기본은 자식을 역순으로 본 뒤, 자신이 `interactive()`이거나 `hit_opaque`일 때 자신을 돌려준다.
  - `accessibility()`: `access_info{ .role, .name, .value, .help, .selected, .checked, .mixed, .expanded, ... }`를 돌려준다.
  - `access_actions`, `cursor_at`, `next_update`
- protected: `add_child(unique_ptr)`, `draw_children(ctx, interaction)`.
- 자식 배치는 `child->arrange(context.for_child(rect))`로 한다.

**draw에 포인터 좌표가 오지 않는다** [확인]
- `interaction_snapshot`에는 `hovered`/`pressed`/`focused` 같은 **id**만 있다. `hover_point`는 툴팁 전용이고 지연 시간이 지나면 멈춘다.
- 그래서 칸마다 hover·툴팁·클릭을 주려면 **칸 하나를 자식 요소 하나로** 만든다. [추측: 설계 판단] 근거는 확인된 사실이다. hover, 툴팁, 초점, 접근성이 모두 id 단위로 이어진다.
  - 칸 요소의 id는 `{ kind_tile, u8"<경로 키>" }`로 짓는다. 인덱스가 아니라 값으로 지어야 프레임마다 hover가 유지된다.
  - 생성자에서 `set_tooltip(이름·크기)`, `set_cursor(ui_cursor::hand)`, `set_action(left_click, 선택 intent)`, `set_action(double_click, 확대 intent)`, `set_action(right_click, [](const ui_action_context& c){ return {make_app_action(menu_intent{ key, c.x, c.y })}; })`를 단다.
  - draw에서 hover는 `luil::draw_hover_fill(context, bounds(), id(), interaction, enabled(), radius)`로 그리거나 `interaction.hovered == id()`로 직접 판정한다. 직접 판정의 예: `examples/demo/images_page.cpp` drop_zone.
  - 아주 작은 칸(예: 4px 미만)은 요소로 만들지 않고 부모가 묶어서 그린다. [추측]
- 대안: 요소 하나에 `set_action`만 걸고 `ui_action_context.x/.y`(물리 픽셀)로 칸을 찾는 방법도 쓸 수 있다. 다만 hover 강조와 칸별 툴팁은 할 수 없다. [확인: 좌표 전달] `examples/widgets/popups_section.cpp:56`
- 레이아웃 계산(squarified)은 상태가 바뀔 때만 다시 하고 결과를 캐시한다. `make_frame`은 메시지마다 불리기 때문이다. [추측: 성능 판단]

**그리기 도구** [확인] `ui/text_block.h`, `ui/draw_primitives.h`
- 글: `luil::draw_text_block(context, text, box, luil::text_block_style{ .font = { .size = context.metrics.body_font_size }, .align, .vertical, .elide = luil::text_elide::middle, .wrap, .max_lines, .halo_color, .halo_width }, luil::solid_paint(color))`
- 재기: `luil::measure_text_block(measure_ctx, text, style, width)`
- Skia 글꼴: `luil::make_text_font(context, luil::text_font{ .size, .weight })`. `SkFont{.., size*scale}`처럼 직접 짓지 않는다.
- 아이콘: `SkFont { sk_ref_sp(context.codicon_typeface), 16.0f * context.scale }`와 `luil::draw_centered_glyph(canvas, glyph, rect, font, paint)`.
- 그 밖: `draw_surface_shadow`, `draw_row_selection`.
- 치수 상수는 논리 px로 두고 `* context.scale`을 곱한다. `bounds()`는 이미 물리 px다.
- 팔레트만 바꾼 문맥이 필요하면 `luil::derive_draw_context(ctx, palette, scale)`를 쓴다. 문맥 필드를 손으로 옮겨 적지 않는다.
- Skia include(데모와 같은 줄): `"include/core/SkCanvas.h"`, `"include/core/SkFont.h"`, `"include/core/SkPaint.h"`, `"include/core/SkRRect.h"`, `"include/core/SkRect.h"`, `"include/core/SkTypeface.h"`. luil::luil이 Skia include 경로를 PUBLIC으로 넘긴다. 스모크 빌드에서 hello가 통과했다.

**스켈레톤** (API는 모두 확인한 것이다)

```cpp
class treemap_tile final : public luil::ui_element {
public:
    treemap_tile(std::u8string key, std::u8string label, std::uint64_t bytes, bool artifact, bool selected)
        : ui_element({ kind_tile, key }), label_{ std::move(label) }, artifact_{ artifact }, selected_{ selected }
    {   set_tooltip(label_ + u8" · " + format_size(bytes)); set_cursor(luil::ui_cursor::hand);
        set_action(luil::ui_trigger::left_click, luil::make_message_action(tile_select_intent{ key }));
        set_action(luil::ui_trigger::double_click, luil::make_message_action(tile_zoom_intent{ key })); }
    void arrange(const luil::arrange_context& c) override { set_bounds(c.slot); }
    void draw(luil::draw_context& c, const luil::interaction_snapshot& i) const override {
        const auto b { bounds() };
        const luil::ui_color fill { artifact_ ? luil::with_alpha(c.palette.error_accent, 0.55f) : luil::with_alpha(c.palette.accent, 0.35f) };
        c.canvas.drawRect(SkRect::MakeXYWH(b.x, b.y, b.width, b.height), luil::solid_paint(fill));
        luil::draw_hover_fill(c, b, id(), i);
        if (b.width > 40.0f * c.scale && b.height > 16.0f * c.scale)
            luil::draw_text_block(c, label_, b, { .font = { .size = c.metrics.small_font_size }, .elide = luil::text_elide::middle }, luil::solid_paint(c.palette.primary_foreground));
    }
    luil::access_info accessibility() const override { return { .role = luil::access_role::list_item, .name = label_, .selected = selected_ }; }
private: std::u8string label_; bool artifact_; bool selected_;
};
```

컨테이너 요소는 생성자에서 `add_child`로 칸을 담고, `arrange`에서 캐시한 정규화 좌표에 `context.slot`과 scale을 곱해 각 칸에 `for_child`를 준다. `draw`에서는 `draw_children`을 부른다. 컨테이너의 `accessibility()`는 `{ access_role::list, u8"크기 지도" }`로 둔다.

## 7. 테마와 팔레트 [확인] `theme/ui_theme.h`, `theme/appearance.h`, `theme/ui_style.h`

- 테마 고르기
  - `ui_frame::appearance = appearance_settings{ theme (theme_preference::system|light|dark), accent_id }`.
  - 실제 테마(`color_theme::dark|light|high_contrast`)는 UI 스레드가 OS와 함께 정한다.
  - `draw_context::theme`과 `palette`로 읽는다.
- `ui_color`는 `std::uint32_t`다. `luil::make_ui_color(r, g, b, a)`와 `luil::with_alpha(color, a)`로 만든다.
- 팔레트 역할
  - 바탕과 글: `window_background`, `surface_background`, `primary_foreground`, `secondary_foreground`, `disabled_foreground`, `divider`
  - 입력과 테두리: `input_background`, `input_border`, `control_border`, `group_border`
  - 강조: `accent`, `accent_hover`, `accent_soft`, `accent_emphasis_foreground`, `accent_foreground`, `accent_pressed`
  - 오류와 경고: `error_foreground`, `warning_accent`, `error_accent`
  - 버튼: `soft_button_background`, `soft_button_hover_background`, `active_toggle_background`, `button_hover_background`, `button_hover_foreground`, `button_pressed_background`
  - 위험 버튼: `danger_button_background`, `danger_button_hover_background`, `danger_button_pressed_background`
  - 선택: `selection_background`, `selection_foreground`, `row_selection_background`, `drop_target_background`
  - 표면: `tooltip_background`, `tooltip_border`, `content_shadow`, `notice_background`, `raised_background`, `thumb_background`, `backdrop_background`
  - 문서 표시: `document_added_background`, `document_removed_background`, `document_changed_background`, `document_search_background`, `document_search_foreground`
  - 구문 색: `syntax_keyword`, `syntax_string`, `syntax_comment`, `syntax_number`, `syntax_type`, `syntax_function`
- 트레맵의 범주 색: 팔레트에 범주 색 역할이 없다. `accent`, `warning_accent`, `error_accent`, `syntax_*` 같은 역할에서 **선택자로** 고르거나, 앱 고정 색표를 `color_theme`별로 나눠 둔다. [추측: 권장]
- 고대비에서는 OS 색으로 접힌다. 가지 하나의 색을 바꿀 때는 `palette_scope_element`를 쓴다.
- 치수: `context.metrics`의 `body_font_size`, `small_font_size` 등.
- 앱 전체 스타일: `ui_frame::style`(`std::shared_ptr<const ui_style>`)이나 CMake `LUIL_STYLE` JSON.

## 8. 플랫폼 서비스 — 있는 것과 없는 것

있는 것 [확인] `app/platform_services.h`, `docs/platform-services-design.md`
- `reveal_in_file_manager(path)`: 탐색기에서 고른 채로 연다.
- `launch_program(program, args, launch_options{ working_directory, show_window, wait })`: `exit_code`만 돌려준다. **stdout은 잡지 못한다.**
- `open_url`, `replace_file_atomically`(설정 저장), `single_instance`, `file_lock`, `set_background_priority`, `blocking_io_canceller`.
- `secret_store`(`app/secret_store.h`): `store_secret` / `load_secret` / `erase_secret(service, name, ...)`. API 키 저장에 쓴다. Windows 자격 증명 관리자를 쓰는 동기 호출이고, UI 스레드에서는 부르지 않는다.
- `net::http_client`(`net/http_client.h`): `create(config, error)`와 `send(http_request, error)`. 응답은 `http_client_config::deliver` 콜백으로 오고, 거기서 `post_app_message`로 넘긴다. 세부 필드는 헤더만 가리킨다. 전체를 읽지는 않았다.
- `file_watcher`(`app/file_watcher.h`)와 OS 끌어 놓기(`window_config::accept_file_drop`, `window_delegate::on_file_dropped(host, path)`, 요소별 `set_drop_target`).

**없는 것** [확인] luil 전체에서 `recycle|IFileOperation|SHFileOperation|휴지통|FOF_ALLOWUNDO`를 검색해 결과 0건
- 휴지통 삭제: 앱이 Win32 `IFileOperation`(`FOFX_RECYCLEONDELETE`)이나 `SHFileOperationW`(`FOF_ALLOWUNDO`)로 직접 구현해야 한다. 워커 스레드에서 COM을 초기화해야 한다. [추측]
- 영구 삭제: `std::filesystem::remove_all`. 긴 경로는 manifest `longPathAware`와 함께 쓴다. [추측]
- claude CLI의 stdout 캡처: cyella `src/application/process_runner.h`(`process_runner::run(request, process_output_sink*, cancellation_token)`)와 `src/platform/win32/win32_process_runner.cpp`가 참고 구현이다. 인터페이스만 읽었고 구현은 읽지 않았다.

## 9. 놓치기 쉬운 것 요약

1. policy가 없으면 휠 스크롤이 안 된다(`route_wheel`).
2. inbox가 차면 메시지를 조용히 버린다. 진행률은 `next_tick`/`tick`이나 relay로 합친다.
3. `make_frame`은 메시지마다 tree 전체를 다시 짓는다. 큰 목록은 `shared_items`로 넘기고, 트레맵 배치는 캐시한다.
4. 크기 단위
   - root 자식의 rect와 `bounds()`는 물리 px다.
   - config 길이와 stack 길이는 논리 px다.
   - popup의 x, y, width는 논리 px다.
5. id는 화면 안에서 유일해야 하고, 인덱스가 아니라 경로 키로 짓는다.
6. 글이 든 자식은 `add_fit`으로 담는다. 스크롤 창에는 `scroll`과 `scroll_to`를 둘 다 준다.
7. caption 설정은 `window_config.caption`과 tree의 `caption_element`가 같아야 한다.
8. luil-ui 스킬 예제의 `u8(...)`과 `kind_*`는 앱이 만든 도우미이고 luil API가 아니다. kind는 `luil::application_element_kind(n)`으로 정의한다.
9. 지원 생성기는 VS 17/18 x64뿐이고 CRT는 정적(/MT, /MTd)이다. RC 언어가 필요하고, 앱 리소스 ID는 105부터 쓴다.

참고 구현 경로
- `S:\Lusain\luil\examples\hello\*`: 최소 골격.
- `S:\Lusain\luil\examples\widgets\app.h`, `app.cpp`: policy와 텍스트 입력.
- `S:\Lusain\luil\examples\demo_main.cpp`: frame 조립, 파일 대화상자, popup.
- `S:\Lusain\luil\examples\demo\workbench_page.cpp`: 표, 트리, 체크 열.
- `S:\Lusain\cyella\CMakeLists.txt`, `src\CMakeLists.txt`, `src\platform\win32\main.cpp`, `src\platform\win32\operation_result_relay.cpp`, `src\platform\win32\resources\*`
- 스모크 빌드: `C:\Users\Lusain\AppData\Local\Temp\claude\s\420961643576\scratchpad\luil_smoke\CMakeLists.txt`(통과).