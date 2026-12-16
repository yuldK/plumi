# luil 요청 문서

이 파일은 두 부분으로 나뉜다. 1부는 luil 관리자에게 그대로 복사해 붙여 넣는 글이고, 2부는 보내지 않는 내부 메모다.

- **복사할 범위**는 `LUIL-REQUEST-BEGIN` 주석 줄과 `LUIL-REQUEST-END` 주석 줄 사이다. 두 주석 줄은 복사하지 않는다. 1부에는 이 저장소의 이름·경로·화면 이야기를 넣지 않았고, 처음부터 범용 UI 라이브러리가 갖추면 좋은 기능으로 썼다.
- 1부는 luil `7695e7d`(2026-12-15) 기준의 **남은 요청**이다. 다 들어온 요청의 글은 뺐고, 일부만 들어온 요청은 남은 몫만 새로 썼다. 번호는 앞 판 번호를 그대로 쓰고 새 요청은 27부터다. 앞 판 1부(요청 1~26 전문, 기준 luil `e79c480`)는 `git show c797aa9:docs/luil-requests.md`로 본다. 이 판 1부는 아직 보내지 않았다.
- 2부는 `LUIL-REQUEST-END` 아래의 "2부"다. 앱 쪽 우회, 앱 파일:줄, 검증 결과, 확인하지 못한 것이 있다. 요청마다 luil `7695e7d`에 들어왔는지 가른 표와 판 올림 뒤 앱에서 한 일은 2.7이다. 보내지 않는다.
- 이 작업에서 luil 코드는 고치지 않았다(읽기만 했다). 서브모듈 판 올림(앱 커밋 `9849230`)은 고정 커밋만 `e79c480`에서 `7695e7d`로 바꿨다. 보내는 일은 사용자가 보낼 곳을 고른 뒤에 따로 한다.

---

# 1부 — 보낼 요청 글

(아래 두 주석 줄 사이만 복사한다. 이 제목 줄과 주석 줄은 복사하지 않는다.)

<!-- LUIL-REQUEST-BEGIN -->

# luil 범용 기능 요청 모음 — 남은 요청

luil(Skia·Win32 C++20 UI 라이브러리)로 메뉴 막대, 표, 목록, 칸이 많은 시각화, 설정·확인 대화상자를 가진 일반적인 데스크톱 도구 앱을 만들 때 부딪히는 빈자리를 범용 기능으로 정리한 글의 다음 판이다. 앞 판(기준 `e79c480`, 요청 1~26)의 요청은 대부분 `7695e7d`까지 들어왔다. 이 판에는 아직 없거나 일부만 들어온 요청의 남은 몫과 새로 찾은 세 가지만 남겼다. 요청은 서로 독립이라 하나씩 따로 받아도 된다.

**읽는 법.**
- 기준은 luil 커밋 `7695e7d8f0d2382a7dfadcda8a60ff56d44fdfc9`(2026-12-15)이고, 파일:줄은 모두 luil 저장소 기준 경로다.
- 판단은 헤더·구현·문서를 읽은 것이다. 실행으로 확인한 것은 그 자리에 적었다(2.5의 재현 시험, 6.5의 측정, 6.6의 화면 측정, 6.7의 자동 시험, 8.1 4번의 화면 확인, 29의 자동 시험). "공개 이름이 없다"고 적은 것 가운데 `info_bar_config::close_enabled`, `win32::window_config`·`window_environment`의 입력 정책 칸, 공개 `set_configured_fonts`는 공개 헤더만 include한 번역 단위를 컴파일해 없음을 확인했고, `interaction_controller::move_focus_region`이 private이라는 것도 같은 방법으로 확인했다.
- 번호는 앞 판 번호를 그대로 쓴다. 다 들어온 요청은 이 판에서 뺐으므로 번호가 건너뛴다. 새 요청은 27부터다.
- 새 칸의 기본값은 모두 지금 동작과 같게 잡았다. 기존 test와 raster가 그대로 통과해야 한다는 것이 모든 요청의 공통 기준이다. 새 칸 없이 동작을 더하거나 바꾸는 요청(2.3·2.5)은 바뀌는 범위를 그 절에 따로 적었다.
- 제안 API의 이름·기본값은 luil의 기존 규약(`*_config` 구조체, 0·빈 값이 기존 동작)을 따라 쓴 초안이다. 색 선택자는 luil의 여러 칸이 쓰는 `std::function<ui_color(const ui_color_palette&)>`가 기준이지만, 설정을 literal로 두려고 함수 포인터를 쓰는 칸(배지·진행 막대 구간)은 그 결정을 따랐다. luil의 설계가 다르면 그쪽을 따른다.
- 앞 판 요청에 luil이 까닭을 적고 다르게 답한 곳(설계 문서·헤더 주석)은 그 까닭을 인용하고, 그 위에서 남는 쓰임만 적었다.
- "중요도"는 높음·보통·낮음이다. 높음은 호출하는 쪽이 라이브러리 밖에서 메꾸기 어려운 것이다.

## 목차

| 번호 | 요청 | 중요도 | 앞 판에서 들어온 것 |
| --- | --- | --- | --- |
| 2.3 | 키보드의 브라우저 뒤로·앞으로 키 | 낮음 | 마우스 X1·X2(`back_click`·`forward_click`) |
| 2.4 | 요소 안 칸의 접근 항목, 칸 단위 머무름, 칸의 툴팁 내용 | 보통 | 칸 단위 hover·문자열 툴팁(`set_regions`) |
| 2.5 | 메뉴 항목을 포인터로 누르면 키보드 초점이 거둬진다 | 보통 | 문맥의 `focused`, 메뉴의 `after_select` |
| 4.9 | 표 체크 열: 상자 없는 행의 표식, 상자의 이름·툴팁 | 낮음 | `check_state::none`, `table_check_space` |
| 6.5 | UIA 쓰기 호출 한 번이 약 2초 (원인 미확정) | 보통 | — |
| 6.6 | 안쪽 테의 두께와 자리를 물리 픽셀에 맞추기 | 보통 | `draw_inset_border` |
| 6.7 | 꺼진 요소가 손 모양 커서를 남긴다 | 높음 | — |
| 8.1·8.3 | 경로 막대: 지금 자리 조각의 굵기와 자리, 조각 툴팁, 하위 꺾쇠 자리, 글리프 크기 | 낮음(8.1의 4번은 보통) | `pinned_leading`, `breadcrumb_segment::glyph` |
| 9.2 | 정보 막대의 닫기 단추를 꺼진 상태로 세우기 | 낮음 | `close_access_name` |
| 12.4 | 범주 색: 채운 바탕과 테마를 아는 선택자 | 낮음 | `badge_config::tone_color`, `progress_segment::color` |
| 18 | Win32 창 앱이 `interaction_config`의 선택 칸을 정할 길 | 높음 | `double_click_with_modifiers`, `region_cycle_keys`, `focus_on_removal` |
| 20.4 | 탭 막대가 배치 전에 차지할 폭 | 낮음 | `tab_width_mode::fit_content`, `tab_badge_placement` |
| 23 | 창 없는 그리기의 코드 글꼴 가족 | 보통 | `render_frame`, `scoped_registry_font_fallback` |
| 25 | 키 힌트: 수식 키 없는 키와 범위 키 | 낮음 | `ui_element::key_hints` |
| 27 | 경로 줄임: 마지막 이름을 통째로 남기기 | 보통 | (새 요청) |
| 28 | 문자열 툴팁의 줄 바꿈과 최대 폭 | 보통 | (새 요청) |
| 29 | 읽기만 하는 커스텀 툴팁이 누름과 휠을 뒤 화면에 넘기기 | 보통 | (새 요청) |

---

## 요청 2. 입력의 뜻 (남은 몫)

### 2.3 키보드의 브라우저 뒤로·앞으로 키

**중요도: 낮음.**

**필요한 것.** 키보드(멀티미디어 키보드, 노트북의 Fn 조합)의 "브라우저 뒤로·앞으로" 키가 마우스 X1·X2처럼 요소의 뒤로·앞으로 액션(`back_click`·`forward_click`)에 닿는다.

**흔한 쓰임.** 마우스 X1·X2로 "상위로·다시 앞으로"를 하는 화면(계층을 확대해 들어가는 보기, 문서 기록)은 같은 뜻의 키보드 키에도 같은 동작을 기대받는다. 파일 탐색기와 브라우저가 둘을 같게 다룬다.

**지금 luil에서 안 되는 점.**
- 마우스 쪽은 들어왔다(`pointer_button::back`·`forward`, `ui_trigger::back_click`·`forward_click`, Win32 `WM_XBUTTON*` 처리는 `src/win32/window_surface.cpp:704-721`). 문서도 키보드 쪽을 "아직 옮기지 않는다"고 적는다(`docs/concepts/interaction.md:13`).
- 가상 키 `VK_BROWSER_BACK`(0xA6)·`VK_BROWSER_FORWARD`(0xA7)는 키 옮김표(`src/host/key_mapping.cpp`)에 이름이 없어, 이름 없는 키처럼 플랫폼 대역 값(`platform_key_code`)으로 `key_pressed_event`에 실려 앱 정책에 간다(`src/win32/surface_input.cpp:238-244`, `include/luil/ui/ui_events.h:348-351`). 그래서 호출하는 쪽이 단축키로 받을 수는 있다.
- 그러나 그 값은 Win32 가상 키 값이라(`include/luil/ui/ui_events.h:456-462`) 플랫폼을 넘어 쓸 이름이 없고, 마우스 X1·X2처럼 `back_click`·`forward_click`으로 가지 않는다. 뒤로·앞으로를 요소 액션으로 단 화면이 같은 동작을 키에도 주려면, 정책에서 그 값을 받아 초점에서 액션을 가진 요소를 찾는 일을 따로 짜야 한다. `src/win32`에는 `WM_APPCOMMAND` 처리기도 없다.

**제안 API(선택).** 키보드에서 온 브라우저 뒤로·앞으로(그 가상 키, 또는 `WM_APPCOMMAND`의 `APPCOMMAND_BROWSER_BACKWARD`·`FORWARD`)를 앱 정책이 받지 않았으면(`interaction_policy::on_key`가 빈 목록을 돌려주면, `src/ui/ui_interaction.cpp:3927-3928`) 초점 요소에서 조상으로 올라가며 `back_click`·`forward_click` 액션을 찾는 규칙으로 보낸다. 포인터 자리가 없으므로 초점 요소가 출발점이다. 모달이 떠 있으면 마우스와 같이 가장 안쪽 모달까지만 찾는다.
- 정책이 먼저 받으므로 그 키를 대역 값으로 이미 받는 앱의 동작은 그대로다. 바뀌는 것은 지금 아무도 받지 않는 누름뿐이고, 그 누름이 액션에 닿게 하는 것이 이 요청이다.
- 대역 값에 이름 키(`key_code`)를 따로 붙이는 길은 제안하지 않는다. 볼륨 키를 대역에 둔 까닭과 같다 — 이름으로 바꾸면 그 키를 이미 받는 앱이 보는 값이 달라진다(`include/luil/ui/ui_events.h:355-356`).

**받아들일 기준.** 정책이 받지 않은 브라우저 뒤로 키가 초점에서 가장 가까운 조상의 `back_click` 액션을 한 번 실행한다(앞으로 키는 `forward_click`). 정책이 그 키를 받으면 지금처럼 정책의 것이다. 찾는 액션이 없으면 지금과 같다. 같은 누름이 가상 키와 `WM_APPCOMMAND`로 두 번 실행되지 않는다. 마우스 X1·X2의 동작과 기존 test는 그대로다.

### 2.4 요소 안 칸의 접근 항목, 칸 단위 머무름, 칸의 툴팁 내용

**중요도: 보통.**

**필요한 것.** `set_regions`로 칸을 답하는 요소가 "칸마다 자식 요소를 짓는 방식"을 대신하려면 세 가지가 더 필요하다.
1. 보조 기술이 칸을 항목으로 읽고 고른다.
2. 머무름(`hover_dwell_target`)이 칸이 바뀔 때 새로 잰다.
3. 칸의 툴팁이 여러 줄·서식 있는 내용일 수 있다.

**흔한 쓰임.** 히트맵, 달력 격자, 타임라인, 간트 차트처럼 칸 수천 개를 그리는 요소. 칸에 잠시 머물면 그 칸의 미리 보기를 띄우고, 칸 툴팁에는 이름·값·분류를 여러 줄로 보인다. 화면 읽기 사용자는 칸을 항목으로 읽고 고른다.

**지금 luil에서 안 되는 점.**
- 설계 문서가 보조 기술의 칸 항목을 범위 밖으로 두었다(`docs/region-hover-design.md:21-24`). 칸은 요소 하나로 읽힌다(`include/luil/ui/ui_element.h:1395`). 칸이 항목으로 읽혀야 하는 요소는 지금도 칸마다 자식 요소를 지어야 한다.
- 머무름의 임자는 포인터 아래에서 조상으로 처음 만나는 머무름 역할의 요소이고, 시계는 그 요소나 표면이 바뀔 때만 새로 선다(`src/ui/ui_interaction.cpp:2420-2442`). 같은 요소 안에서 칸을 옮겨도 시계가 이어지므로 "칸에 머문 뒤 그 칸의 미리 보기"를 낼 수 없다.
- 칸의 툴팁은 문자열 하나다(`ui_region::tooltip`, `include/luil/ui/ui_element.h:1048`). 칸의 글이 서면 요소의 커스텀 상자(`set_tooltip_content`)는 쓰이지 않는다(`src/ui/ui_tree.cpp:865`). 문자열 툴팁은 한 줄이다(요청 28).

**luil 문서의 까닭에 대하여.** 문서는 칸 항목에 provider가 요소 없는 가상 fragment를 지어야 하고, 플랫폼 provider 셋(Windows·macOS·Android)을 함께 바꿔야 해서 따로 다룬다고 적는다(`region-hover-design.md:23`). 그 전까지는 요소의 접근 이름·값으로 요약하거나 키보드 커서 칸을 `live_region`으로 알리라고 한다. 이 길로는 화면 읽기 사용자가 칸을 훑어 고를 수 없다. 한 번에 어렵다면 Windows(UIA)부터 들이고, 다른 플랫폼은 그동안 지금처럼 요소 하나로 읽혀도 받아들일 만하다. 아래 초안은 그 fragment가 물을 모델이다. 머무름과 툴팁 내용은 플랫폼과 상관없다.

**제안 API(선택).**

```cpp
// 칸 하나의 접근 항목이다.
struct region_access_item
{
    std::u8string key {};       // `ui_region::key`와 같은 키
    std::u8string name {};
    access_role role { access_role::list_item };
    bool selected { false };
    std::optional<bool> checked {};
    rect_f bounds {};           // 표면 좌표, 물리 픽셀
};

class ui_element
{
public:
    // 칸을 접근 항목으로 낸다. 0(기본)이면 지금처럼 요소 하나로 읽힌다.
    //  - 칸 수천 개를 한 번에 짓지 않도록 수와 순번으로 묻는다 (`access_item_model`과 같은 생각).
    [[nodiscard]] virtual std::size_t access_region_count() const;
    [[nodiscard]] virtual std::optional<region_access_item> access_region(std::size_t index) const;
    // 보조 기술의 고르기·실행·켬끔을 그 칸의 액션으로 옮긴다.
    [[nodiscard]] virtual std::optional<std::vector<input_action>> perform_region(std::u8string_view key, access_command command) const;
    // 키보드 커서가 선 칸이다 (보조 기술의 초점). 없으면 요소 자신이다.
    [[nodiscard]] virtual std::optional<std::u8string> focused_region() const;
    // 칸의 툴팁 내용이다. 있으면 칸의 글보다 앞선다. 상자가 뜰 때만 묻는다.
    [[nodiscard]] virtual std::optional<tooltip_config> region_tooltip_content(std::u8string_view key) const;
};

struct hover_dwell_target
{
    // ... 기존 필드
    // 참이면 칸(`ui_region::key`)이 바뀔 때도 머무름을 새로 잰다. 거짓(기본)이면 지금처럼 요소 단위다.
    bool per_region { false };
};
```

**받아들일 기준.**
- 칸 1,000개짜리 요소에서 UIA가 칸을 자식 항목으로 열거하고 이름·자리·선택·체크 상태를 읽는다. 칸 항목의 Select·Invoke가 그 칸을 누른 것과 같은 메시지를 낸다. 칸마다 자식 요소를 지은 같은 격자와 결과를 견주는 test가 있다(`tests/region_hover_tests.cpp`의 방식).
- `per_region` 머무름에서 칸을 옮기면 앞 칸의 끝(`on_end`)이 오고 새 칸에서 지연을 다시 잰다. 같은 칸 안의 이동은 시계를 잇는다.
- 칸의 툴팁 내용이 있으면 문자열 대신 그것이 뜨고, 자리·지연 규칙은 문자열과 같다.
- 칸 항목을 내지 않는 요소와 기본값에서 기존 동작·test가 그대로다.

### 2.5 명령을 시킨 자리: 메뉴 항목을 포인터로 누르면 키보드 초점이 거둬진다

**중요도: 보통.**

**필요한 것.** 메뉴 popup(`make_menu_popup`, 그것을 쓰는 `make_menu_bar_popup`·`make_submenu_popup`)의 항목을 포인터로 눌러도, 메뉴 막대 항목을 누를 때처럼 키보드 초점이 그대로 있다. 그래야 끝 항목의 액션과 `after_select`가 받는 문맥의 `focused`가 명령을 시킨 자리다.

**흔한 쓰임.** 목록에 초점을 둔 채 메뉴 막대의 "삭제"를 포인터로 고르면 그 목록을 대상으로 삼는다. 메뉴로 연 대화상자를 닫으면 초점이 메뉴를 열기 전 자리로 돌아간다. 메뉴를 고른 뒤에도 Tab·화살표가 그 자리에서 이어진다.

**지금 luil에서 안 되는 점.**
- 헤더와 문서는 메뉴 막대·메뉴가 누르는 동안 초점을 옮기지 않으므로 문맥의 `focused`가 명령을 시킨 자리라고 적는다(`include/luil/ui/ui_element.h:148-149`, `docs/concepts/interaction.md:30`).
- 메뉴 막대의 항목과 막대 자신, 콤보 상자의 popup은 누름의 초점 보존(`set_preserve_pointer_focus(true)`)을 건다(`src/ui/menu_bar_element.cpp:46`·`:208`, `src/ui/combo_box_element.cpp:15-19`·`:184`). 메뉴 항목은 Tab 자리에서만 빠지고(`src/ui/menu_element.cpp:41`) 초점 보존이 없으며, `make_menu_popup`도 popup 뿌리에 걸지 않는다(`src/host/menu_popup.cpp:14-58`).
- 그래서 누름의 초점 처리가 초점을 받을 수 없는 항목을 "다른 곳을 누른" 것으로 보고 초점을 거둔다(`src/ui/ui_interaction.cpp:1529-1565`). 끝 항목의 액션과 `after_select`(`src/ui/menu_element.cpp:51-59`)가 받는 문맥의 `focused`는 빈 id다.
- 재현: 초점을 받는 단추 하나를 둔 주 tree의 단추에 초점을 주고(`access_focus_event`), `make_menu_popup`으로 지은 popup을 `set_surface_trees`로 올린 뒤 그 끝 항목을 popup 표면에서 누르고 뗐다(`pointer_pressed_event`·`pointer_released_event`의 `surface`). 누르기 전 초점은 단추였고, `after_select`가 받은 `focused`는 빈 id였다.
- 호출하는 쪽이 메울 길은 있으나 번거롭다. 누름의 초점 처리는 누른 요소뿐 아니라 tree 뿌리의 보존도 본다(`src/ui/ui_interaction.cpp:1531`). 그래서 메뉴 popup 도우미가 낸 popup의 뿌리 `menu_element`를 그 `config()`로 다시 지어(공개 생성자와 `config()`, `include/luil/ui/menu_element.h:148-149`) `set_preserve_pointer_focus(true)`(`include/luil/ui/ui_element.h:1374`)를 걸고 `make_arranged_tree`(`include/luil/ui/ui_tree.h:342-343`)로 popup의 tree를 바꾸면 된다. 다만 도우미가 지은 tree(`src/host/menu_popup.cpp:55-56`)를 버리고 다시 짓고, popup 뿌리가 `menu_element`라는 구현에 기대야 한다. 이 길은 코드로 읽었고 실행으로 보지 않았다.
- 키(↑↓·Enter·접근 키)로 고르는 길은 실행으로 보지 않았고 코드로 읽었다. 메뉴의 키 처리는 ↑↓와 접근 키로 강조(`menu_highlight`)만 옮기고(`src/ui/ui_interaction.cpp:4116-4158`·`:4176-4211`), Enter와 하나뿐인 접근 키는 그 항목의 액션을 바로 부른다(`:4159-4166`·`:4219-4220`, `run_trigger`는 `:4272-4278`). 그 문맥의 `focused`는 그때의 초점(`:4324-4330`)이고 이 길에 초점을 바꾸는 곳은 찾지 못했다. 그래서 포인터로 고를 때만 명령을 시킨 자리를 잃는 것으로 본다.

**제안(선택).** 메뉴 항목(또는 `make_menu_popup`이 짓는 popup 뿌리)에 `set_preserve_pointer_focus(true)`를 건다. 콤보 상자 popup과 같은 방식이고 새 칸은 없다.
- 바뀌는 범위: 메뉴 항목을 포인터로 눌렀을 때 거둬지던 초점이 남는다. 메뉴 바깥 누름, 키로 고르기, 메뉴가 닫히는 차례는 그대로다. 헤더 주석과 문서가 이미 적은 동작에 구현을 맞추는 것이다.
- 지금 동작(누르면 초점을 거둔다)에 기대는 호출자가 있을 수 있다면, 기본을 지금대로 두고 `menu_config`에 켜는 칸을 두는 길도 받아들일 만하다. 그때는 헤더 주석을 그 칸에 맞춰 고친다.

**받아들일 기준.** 위 재현에서 끝 항목의 액션과 `after_select`가 받는 `focused`가 popup을 열기 전 초점(단추)이고, popup이 닫힌 뒤에도 초점이 단추에 있다. 메뉴 막대 popup과 하위 메뉴 popup도 같다. 키로 고르는 동작과 기존 test는 그대로다.

---

## 요청 4. 표 (남은 몫)

### 4.9 체크 열: 상자 없는 행의 표식, 상자의 이름과 툴팁

**중요도: 낮음.**

**필요한 것.**
1. 상자가 없는 행(`check_state::none`)의 칸 자리에 "왜 고를 수 없는가"를 보이는 글리프와 툴팁을 세운다.
2. 상자의 접근 이름과 툴팁을 행 이름과 따로 준다.

**흔한 쓰임.** 시스템 파일처럼 고를 수 없는 행에 자물쇠를 두는 파일 목록·작업 목록. 화면 읽기에서 행과 그 행의 체크 상자가 같은 이름으로 읽히면 둘을 가를 수 없다(행 "보고서.docx"와 상자 "보고서.docx 선택").

**지금 luil에서 안 되는 점.**
- `check_state::none`인 행은 칸 자리만 비운다(`src/ui/table_element.cpp:282-283`). 표식을 두려면 열을 `build_cell`로 직접 지어 체크 상자와 그 동작(눌러도 초점이 본문에 남기, Tab 자리 아님)을 다시 만들어야 한다.
- 상자의 툴팁이 행 이름(`item.label`)이고(`table_element.cpp:289-290`의 주석 "라벨이 칸 밖(행)에 있으므로 보조 기술의 이름은 행 이름이다"), 접근 이름도 그 글에서 온다. 체크 상자는 `set_access_name`이 있으면 그것을 앞세우지만(`src/ui/check_element.cpp:343-345`), 표가 짓는 상자에는 호출하는 쪽이 그것을 달 길이 없다. 표 설정에도 이름이나 툴팁을 정할 칸이 없다(`table_config::check_state_of`는 상태만 답한다, `include/luil/ui/table_element.h:198`).

**제안 API(선택).**

```cpp
// 체크 칸 한 행의 모양이다 (`table_config::check_cell_of`).
struct table_check_cell
{
    check_state state { check_state::unchecked };
    // 상자의 접근 이름과 툴팁이다. 비면 지금처럼 행 이름이다.
    std::u8string access_name {};
    std::u8string tooltip {};
    // `none`일 때 칸 자리에 그리는 글리프(codicon 코드포인트)와 그 툴팁이다. 0이면 지금처럼 비운다.
    char32_t none_glyph { 0 };
    std::u8string none_tooltip {};
};

struct table_config
{
    // ... 기존 필드
    // 있으면 `check_state_of` 대신 쓴다.
    std::function<table_check_cell(const virtual_list_item& row, std::size_t index)> check_cell_of {};
};
```

**받아들일 기준.** 기본값에서 raster와 접근 tree가 그대로다. `access_name`을 주면 상자가 그 이름으로 읽히고 행 이름은 바뀌지 않는다. `none_glyph`를 주면 그 행의 칸에 글리프가 보조 글자색으로 서고, 포인터를 두면 `none_tooltip`이 뜨며, 누름·Space는 지금처럼 아무 일도 하지 않는다.

---

## 요청 6. 결함 후보 (남은 몫)

### 6.5 UIA 쓰기 호출 한 번이 약 2초 걸린다 (원인 미확정)

**중요도: 보통.**

**필요한 것.** UIA 클라이언트의 Invoke·Toggle 한 번이 읽기와 같은 자릿수(수십 ms)로 돌아온다.

**흔한 쓰임.** UIA로 화면을 조작하는 자동 시험. 지금 값이면 시험 시간이 쓰기 호출 수 × 2초가 되고, 몇 초 뒤 사라지는 알림의 단추를 누르는 시험처럼 시간 안에 끝나야 하는 시험은 UIA로 할 수 없다. 쓰기 직후 몇백 ms 안의 상태(대화상자를 닫은 직후 키보드 초점의 자리)도 잴 수 없다.

**지금 보이는 것.** 앞 판(`e79c480`)에서 호출하는 쪽이 잰 값이다(Windows 11, PowerShell의 UI Automation 클라이언트, 별도 데스크톱에서 띄운 창). 읽기는 빠르다 — 빈 왕복 38 ms, 요소 찾기 42 ms, 속성 읽기 22 ms. `TogglePattern.Toggle()` 한 번은 2017·2011·2008 ms였고, 대화상자 닫기 단추를 Invoke한 뒤에도 약 2초가 지나서야 초점 변화가 읽혔다.

`7695e7d`에서 같은 방법으로 다시 쟀다(배율 1, 별도 데스크톱, 같은 클라이언트, 단위 ms). 읽기는 여전히 빠르다 — 빈 왕복 31.6~63.6(10번), 원시 `FindFirst`(AutomationId 조건) 1.0~2.7, 이름 속성 읽기 0.14~0.18. 쓰기는 패턴 메서드를 직접 부르고 요소 찾기(34~41)와 `GetCurrentPattern`(0.1~0.2)은 따로 쟀다.
- `TogglePattern.Toggle()` 2006~2016(8번, 켜기와 끄기를 번갈아)
- `InvokePattern.Invoke()` 2000~2014(6번)
- `ExpandCollapsePattern.Expand()` 2000~2010, `Collapse()` 2007~2016(4번씩)
- `SelectionItemPattern.Select()` 2002~2016(8번). 이미 고른 항목의 `Select()`도 2014였다. 다른 목록의 항목은 2018~2021이었다.
- `IUIAutomationElement3::ShowContextMenu()` 2007

앞 판(읽기 22~42, Toggle 2008~2017)과 같은 수준이다. 호출이 돌아온 뒤 곧바로 상태를 되읽으면 3~30 ms 안에 이미 바뀌어 있었다. 되읽기는 호출이 돌아온 뒤에야 시작했으므로, 막힌 약 2초 안에 상태가 먼저 바뀌었는지는 이 측정으로 알 수 없다.

**7695e7d에서 읽은 것.**
- `uia_element_provider::perform`(`src/win32/uia_provider.cpp:1122-1166`)은 Invoke·Toggle·Select를 `accessibility_clicked`로(`:1156-1157`), 나머지를 `accessibility_dispatch`로(`:1158-1159`) 넘기고 돌아온다. Invoke는 그 뒤 Invoked 이벤트를 낸다(`:1162-1163`, `announce_invoked`는 `:764-767`).
- `accessibility_clicked`는 input thread에 `access_click_event`를 게시한다(`src/win32/window_surface.cpp:276-287`, `post_raw_input`). 정책 훅(`interaction_policy::on_click`) 뒤에 액션을 낸다. `accessibility_dispatch`는 창에 `PostMessageW`만 한다(`:255-263`).
- 이 길에서 기다리는 곳은 찾지 못했다. 이 범위의 커밋 가운데 쓰기 지연을 다룬 것도 찾지 못했다.

**가능한 원인.** 확정하지 못했다.
- (a) 게시한 `access_click_event`가 input thread·정책 훅·UI thread를 거쳐 실행되는 동안, UIA가 같은 창에 보내는 다음 질의(속성 변경 확인, 이벤트 구독 확인)가 그 처리를 기다리는 길.
- (b) 상태 변화 이벤트(Invoked, 켬끔 속성 변경)의 발행이나 구독자 확인.
- (c) 클라이언트 쪽 대기.

앞 판의 세 번과 `7695e7d`의 모든 쓰기 값이 2000~2021 ms로 2초 바로 위에 모였다는 것도 실마리일 수 있다(UIA 클라이언트 쪽 시간 제한 값과 겹치는지는 확인하지 않았다). 상태를 바꾸지 않는 호출(이미 고른 항목의 `Select()`)도 같은 시간이 걸렸으므로, 상태 변화 이벤트의 발행(b)만으로는 설명되지 않을 수 있다.

**제안 API(선택).** 없다. 원인을 찾는 일이다.

**받아들일 기준.** luil 예제 창에서 Invoke·Toggle 한 번의 시간을 읽기와 같은 자릿수로 재 보고, 그렇다면 이 항목은 닫는다(클라이언트 쪽 원인). 느리다면 원인을 고치고 호출 시간을 상한으로 잠그는 test를 둔다. 시간 상한을 두는 시험은 이미 있다(`tests/uia_provider_tests.cpp:2122-2123`).

### 6.6 안쪽 테의 두께와 자리를 물리 픽셀에 맞추기

**중요도: 보통.**

**필요한 것.** 입력 칸·드롭다운·그룹·알림·툴팁의 1 논리 px 테가 모든 배율에서 온전히 칠해진 물리 픽셀 줄로 그려진다.

**흔한 쓰임.** 입력 칸 테의 비텍스트 대비 3:1(WCAG 1.4.11)을 맞추는 앱은 테 색을 그 값에 맞춘다. 그려진 픽셀이 부분만 칠해지면 색은 맞아도 화면의 대비가 모자란다. 125%·150% 배율 화면이 흔하다.

**지금 luil에서 안 되는 점.**
- 앞 판 요청의 도우미가 들어왔다(`draw_inset_border`, `include/luil/ui/draw_primitives.h:193-198`). 획의 중심을 반 획 안으로 들여 획 전체가 상자 안에 든다.
- 그러나 두께는 받은 값 그대로이고 상자 가장자리도 물리 픽셀에 맞추지 않는다(`src/ui/draw_primitives.cpp:208-219`). 테를 그리는 곳은 두께로 `scale`을 넘긴다(`src/ui/calendar_element.cpp:513`, `color_picker_element.cpp:755`, `dropdown_element.cpp:69`, `group_element.cpp:119`, `text_area_element.cpp:932`, `toast_element.cpp:171`, `ui_tree.cpp:898`; 한 줄 입력은 `dialog_elements.cpp:828`에서 1 또는 2 × `scale`).
- 계산하면(실제 화면에서 잰 값은 다음 항목이다), 상자가 물리 픽셀 경계에 놓여도 배율 1.25에서는 첫 줄이 다 칠해지고 둘째 줄이 25%, 1.5에서는 50% 칠해진다. 배치는 논리 좌표에 배율을 곱한 값이고 반올림하는 곳을 찾지 못했다. 그래서 1.25·1.5에서는 상자 가장자리가 픽셀 경계 밖에 놓이는 일이 흔할 것으로 읽힌다. 그때는 온전히 칠해진 줄이 하나도 없을 수 있다.
- `7695e7d`에서 실제 화면을 쟀다(Windows 11, 내장 라이트 팔레트, 가로 줄에 비율 길이로 놓인 한 줄 입력 칸 하나, 배율 재정의 1·1.5·2, 창을 캡처해 픽셀을 읽음). 테 색이 온전히 든 픽셀은 `#868686`(칸 바탕 `#ededed` 위의 `input_border`)이고 바깥은 흰 바탕이다. 배율 1에서 세 변은 온전한 한 줄이었고, 왼쪽 변은 상자가 픽셀 경계에서 조금 비켜 두 줄(`#f6f6f6`·`#8d8d8d`)로 나뉘었다. 배율 1.5에서 세 변은 온전한 한 줄과 반쯤 칠해진 줄(`#bababa`)이었고, 왼쪽 변은 온전히 칠해진 줄이 없었다(`#b4b4b4`·`#919191`). 그 변의 가장 짙은 픽셀은 바깥 흰 바탕과 3.15:1, 칸 바탕과 2.69:1이다(온전한 줄은 3.64:1과 3.11:1). 배율 2에서 세 변은 온전한 두 줄이었고, 왼쪽 변은 온전한 한 줄(`#868686`)과 거의 다 칠해진 줄(`#959595`)에 바깥 줄이 조금 칠해졌다(`#ececec`). 위 계산과 같은 모양이고, 비켜 놓인 상자는 실제 배치에서 생긴다. 상자가 반 픽셀에 놓이면 배율 1에서도 두 줄이 반씩 칠해져 바깥 쪽 대비가 약 2:1로 떨어진다(이 값은 계산이다).
- 시험(`tests/inset_border_tests.cpp:44-80`)은 물리 픽셀 (8, 8)에 놓인 상자를 다크 팔레트로 그려 바깥 픽셀과 첫 안쪽 픽셀만 본다. 둘째 줄의 부분 칠과 경계 밖 상자는 잡지 못한다.

**제안 API(선택).** 공개 API는 그대로 둔다. `draw_inset_border`가 두께를 정수 물리 픽셀(예: `std::max(1.0f, std::round(width))`)로 하고, 상자의 곧은 변을 물리 픽셀 경계로 안쪽에 맞춘 뒤 긋는다. 둥근 모서리는 지금처럼 안티앨리어싱한다.

**받아들일 기준.** 배율 1·1.25·1.5·1.75·2에서, 물리 픽셀 경계에 놓인 상자와 놓이지 않은 상자(예: 논리 x = 13) 모두에서, 테의 곧은 변이 정수 줄의 테 색 그대로인 픽셀이고 그 안쪽 줄은 칸 바탕이다. 라이트·다크 팔레트를 둘 다 본다(raster test). 테가 상자 밖으로 나가지 않는다는 지금 기준은 그대로다.

### 6.7 꺼진 요소가 손 모양 커서를 남긴다

**중요도: 높음.** luil이 짓는 컨트롤의 커서는 호출하는 쪽이 지은 tree를 뒤져야 고칠 수 있고, popup 안의 메뉴 항목은 그마저 할 수 없다.

**필요한 것.** 꺼진 요소 위에서는 요소가 꺼진 동안의 모양을 따로 정하지 않았으면 화살표(또는 `inherit`)다. 켜진 요소, 끌기 중 잡은 쪽이 정하는 모양, 켜진 글 입력 칸의 글자 모양은 그대로다.

**흔한 쓰임.** 까닭 툴팁을 단 꺼진 단추("작업이 끝나면 쓸 수 있습니다"), 꺼진 메뉴 항목, 통째로 끈 선택 묶음. 손 모양이면 누를 수 있는 것처럼 보인다.

**지금 luil에서 안 되는 점.** 누를 수 있는 자리를 짓는 요소는 지을 때 `set_cursor(ui_cursor::hand)`를 건다. 그 뒤 `set_enabled(false)`나 조상의 `set_parent_enabled(false)`로 꺼도 모양은 그대로다.
- `set_enabled`는 `enabled_`만 바꾼다(`src/ui/ui_element.cpp:336-339`).
- `ui_element::cursor_at`은 `cursor_`가 정해져 있으면 `enabled()`를 보지 않고 그 값을 돌려준다(`src/ui/ui_element.cpp:870-892`).
- `interactive()`는 툴팁·커서·액션 가운데 하나만 있어도 참이라(`src/ui/ui_element.cpp:307-322`) 꺼진 요소도 hit가 된다. `ui_tree::cursor_at`은 hit 요소의 모양을 그대로 돌려주고(`src/ui/ui_tree.cpp:263-264`), 창은 그 값을 쓴다(`src/win32/window_surface.cpp:122-141`).

**luil이 스스로 꺼진 채 손 모양을 거는 자리.**
- 선택 묶음 칸: `set_enabled(item_.enabled)` 뒤에 고르는 액션이 있으면 손 모양(`src/ui/choice_group_element.cpp:35`·`:39`, `:111`·`:115`). 묶음을 끄면 배치가 칸에 `set_parent_enabled`를 주지만(`:236-239`) 모양은 그대로다.
- 메뉴 항목(`src/ui/menu_element.cpp:45`·`:50`). popup 안이라 호출하는 쪽이 손댈 수 없다. 명령 팔레트도 메뉴 요소로 항목을 지으므로 같다(`src/ui/command_palette.cpp:61-63`).
- 분할 단추의 화살표·본체(`src/ui/split_button_element.cpp:148`·`:154`, `:183`·`:185`), 목록 행(`src/ui/list_element.cpp:100`·`:162`).
- 정보 막대 동작 단추: 손 모양(`src/ui/info_bar_element.cpp:195`)을 건 뒤 `action_enabled`로 끈다(`:200`). 닫기 단추(`:211`)는 끌 칸이 없다(9.2).
- 그 밖에 지을 때 손 모양을 거는 곳: 누름이 있는 체크 상자·라디오(`src/ui/check_element.cpp:164`), 여닫는 드롭다운(`src/ui/dropdown_element.cpp:34`), 메시지 상자 단추(`src/ui/message_box_element.cpp:251`), 알림 동작 단추(`src/ui/toast_element.cpp:78`). 호출하는 쪽이 이것들을 끄면 같은 일이 난다.
- 꺼진 상태를 커서에 반영하는 곳은 찾지 못했다. 가까운 것은 지을 때부터 손 모양을 걸지 않는 경우다(달력의 고를 수 없는 날은 화살표, `src/ui/calendar_element.cpp:318`).

**자동 시험으로 확인한 것.** 호출하는 쪽의 자동 시험에서, luil이 지을 때 건 커서를 그대로 둔 채 컨트롤을 끄고 그 위의 `ui_tree::cursor_at`을 물었다. 손 모양이 돌아와 "꺼진 동안 화살표"를 기대한 단언 13개가 실패했다. 꺼진 선택 묶음 칸에서 6개, 꺼진 드롭다운에서 1개, 꺼진 라디오에서 2개, 지은 뒤 찾아서 끈 정보 막대 동작 단추에서 1개(`action_enabled = false`로 끈 단추도 같은 상태다, 위 목록), 지은 뒤 찾아서 끈 정보 막대 닫기 단추에서 3개다. 같은 시험의 켜진 컨트롤 손 모양 단언은 모두 지났다.

**제안 API(선택).** `ui_element::cursor_at`의 기본 구현이나 `ui_tree::cursor_at`의 hit 뒤 한 곳에서 `enabled()`(조상의 꺼짐 포함)를 본다. 그러면 지을 때 손 모양을 거는 곳을 하나씩 고치지 않아도 된다. 꺼진 동안의 모양을 따로 정하는 길(예: `set_disabled_cursor`)을 둔다면 그 값이 앞선다.

**받아들일 기준.**
- 지을 때 손 모양을 건 단추를 `set_enabled(false)`로 끄고 툴팁을 달면, 그 가운데의 `ui_tree::cursor_at`이 화살표(또는 `inherit`)다. 툴팁 hover와 접근 도움말은 지금처럼 선다.
- 위 목록의 luil 컨트롤이 꺼진 동안 모두 같다. 묶음째 끈 선택 묶음의 칸(`set_parent_enabled`)도 같다.
- 켜진 요소, 끌기 중의 잡은 쪽, 켜진 글 입력 칸은 기존 test 그대로다.

---

## 요청 8. 경로 막대 (남은 몫)

### 8.1 지금 자리 조각: 굵기, 자리 지키기, 조각 툴팁, 하위 꺾쇠 자리

**중요도: 낮음. 4번은 보통이다(포인터로 하위 항목을 열 길이 사라진다).**

**필요한 것.**
1. 지금 자리(마지막 조각)의 글 굵기를 고른다(보통 semibold).
2. 막대가 아주 좁아 고정 조각과 지금 자리가 다 들지 않으면, 고정 조각의 글을 먼저 줄이고 지금 자리를 지킨다.
3. 글이 줄어든 조각과 라벨 없이 글리프만 있는 조각에 전체 이름 툴팁이 선다.
4. 지금 자리 조각 뒤의 하위 항목 꺾쇠는 지금 자리 글이 줄어도 제 폭을 지키고 막대 안에 선다. 폭을 받지 못한 자식은 제 상자 밖에 그리지 않는다.

**흔한 쓰임.** 파일 관리자·설정 화면의 경로 막대. 지금 자리를 굵게 해 지나온 조각과 가르는 디자인이 흔하다. 좁은 창이나 옆 칸에 놓인 경로 막대에서 가장 중요한 것은 지금 자리다.

**지금 luil에서 안 되는 점.**
- 조각 글은 `ui_typeface` 한 굵기로 그리고 지금 자리는 색만 다르다(`src/ui/breadcrumb_element.cpp:75-77`). `breadcrumb_config`(`include/luil/ui/breadcrumb_element.h:26`)에 굵기 칸이 없다.
- 배치는 앞에서부터 조각마다 남은 폭 안의 몫을 준다(`src/ui/breadcrumb_element.cpp:267-268`의 `place`). 그래서 고정 조각(`pinned_leading`, `breadcrumb_element.h:55`)과 "…" 단추가 폭을 다 쓰면 지금 자리가 0 폭이 된다(읽은 것). 헤더 주석도 "고정 조각과 지금 자리마저 들지 않으면 지금처럼 끝 쪽 글을 줄인다"(`breadcrumb_element.h:54`)라서, 가장 중요한 지금 자리가 먼저 사라진다.
- 조각을 지을 때 툴팁을 달지 않는다(`src/ui/breadcrumb_element.cpp:186-200`). 줄어든 이름을 볼 길이 없다.
- 같은 `place`는 지금 자리 조각에 원하는 폭을 먼저 주고(`src/ui/breadcrumb_element.cpp:293`), 그 뒤 하위 꺾쇠(`segment.has_children`, `:202-213`)에 남은 폭을 준다(`:297`). 지금 자리 글이 막대 끝까지 차면 꺾쇠는 폭 0을 받는다. 단추는 폭 0 상자의 가운데에 글리프를 그대로 그려(`src/ui/button_element.cpp:119`, `src/ui/draw_primitives.cpp:693-701`) 꺾쇠가 막대 오른쪽 끝 밖에 보이고, 상자가 비어 포인터로는 누를 수 없다(`rect_f::contains`, `src/ui/ui_element.cpp:39-42`). 키보드(꺾쇠는 Tab 자리다)와 보조 기술의 Invoke로만 닿는다. 실행으로 확인했다: 좁은 막대에 긴 지금 자리 이름과 하위 꺾쇠를 둔 창에서 꺾쇠의 접근 사각형이 비고, 글리프는 막대 오른쪽 끝 바로 밖에 그려졌다. 넓은 창에서는 같은 꺾쇠가 제 폭으로 선다.

**제안 API(선택).**

```cpp
struct breadcrumb_config
{
    // ... 기존 필드
    // 지금 자리 조각의 글 굵기다. 비면 지금처럼 다른 조각과 같다.
    std::optional<font_weight> current_weight {};
    // 참이면 글이 줄어든 조각과 라벨 없는 조각에 이름(`access_name`, 비면 `label`) 툴팁을 단다.
    bool tooltip_when_elided { false };
};
```

2번은 칸 없이 배치 규칙으로 바란다. 지금 자리에 최소 폭(글리프와 글 몇 자)을 먼저 주고 남은 폭을 고정 조각에 나눈다.

4번도 칸 없이 배치 규칙으로 바란다. 지금 자리 조각에 하위 꺾쇠가 있으면 꺾쇠 폭(`separator_width`)을 먼저 떼어 두고 남은 폭을 지금 자리 글에 준다. 폭 0으로 배치된 단추는 그리지 않거나 글리프를 제 상자로 자른다.

**받아들일 기준.** 기본값에서 raster·배치 test가 그대로다. `current_weight`를 주면 지금 자리만 굵고, 폭 계산(`width_for`·`collapsed_count`)도 굵은 글로 잰다. 고정 조각 둘과 지금 자리가 다 들지 않는 폭에서 지금 자리가 보이는 폭을 갖고 고정 조각의 글이 먼저 줄어든다. 줄어든 조각에 포인터를 두면 전체 이름이 툴팁으로 뜬다. 지금 자리 글이 줄 만큼 좁은 막대에서 하위 꺾쇠가 제 폭으로 막대 안에 서고 포인터로 눌리며, 글은 그 앞에서 줄어든다. 어떤 폭에서도 막대의 자식이 막대 상자 밖에 그리지 않는다.

### 8.3 조각 글리프 크기

**중요도: 낮음.**

**필요한 것.** 조각 앞 글리프의 크기를 막대의 글 크기와 디자인에 맞춰 고른다.

**흔한 쓰임.** 글 크기를 키운 경로 막대, 14 px 아이콘을 쓰는 디자인 체계.

**지금 luil에서 안 되는 점.** 글리프는 12 논리 px, 글리프 칸은 16으로 상수다(`src/ui/breadcrumb_element.cpp:30`, `:32`). 글 크기(`breadcrumb_config::font_size`, `breadcrumb_element.h:43`)를 바꾸어도 글리프는 그대로다.

**제안 API(선택).** `breadcrumb_config::glyph_size`(0이면 12). 글리프 칸 폭은 그 값에서 낸다(지금처럼 글리프 + 4).

**받아들일 기준.** 기본값에서 그대로다. 값을 주면 글리프와 칸 폭, `width_for`가 함께 바뀌고 글리프가 세로 가운데에 선다.

---

## 요청 9. 정보 막대 (남은 몫)

### 9.2 닫기 단추를 꺼진 상태로 세우기

**중요도: 낮음.**

**필요한 것.** 정보 막대의 닫기 단추를 같은 자리에 꺼진 채 세우고, 지금 왜 닫을 수 없는지를 툴팁으로 말한다.

**흔한 쓰임.** 오래 걸리는 작업이 도는 동안 닫을 수 없는 알림("작업이 끝나면 닫을 수 있습니다"), 권한이 없어 닫기가 꺼진 공지. 단추를 없애면 막대의 글 폭이 달라지고 사용자는 왜 닫을 수 없는지 모른다.

**지금 luil에서 안 되는 점.** 이름과 툴팁을 가르는 `close_access_name`(`include/luil/ui/info_bar_element.h:53`)과 동작 단추를 끄는 `action_enabled`(`:64`)는 들어왔다. 닫기 단추에는 켜고 끄는 칸이 없다. `close`가 있으면 단추를 짓고, `set_enabled`를 부르지 않고 손 모양을 건다(`src/ui/info_bar_element.cpp:205-215`). 호출하는 쪽은 지은 막대에서 닫기 단추를 찾아 끄고 커서를 되돌려야 한다.

**제안 API(선택).** `info_bar_config::close_enabled`(기본 참). 거짓이면 같은 자리에 꺼진 채 선다. 까닭은 `close_tooltip`에 주고 이름은 `close_access_name`으로 지킨다.

**받아들일 기준.** 기본값에서 기존 test와 raster가 그대로다. 꺼져도 막대 높이·글 폭·단추 자리가 같다. 누름·Enter·Space가 `close`를 내지 않고 Tab이 건너뛰며 접근 정보가 비활성이다. 툴팁은 떠서 까닭을 말한다. 포인터 모양은 6.7을 따른다.

---

## 요청 12. 범주 색 (남은 몫)

### 12.4 배지의 채운 범주 바탕과 테마를 아는 색 선택자

**중요도: 낮음.**

**필요한 것.**
1. 범주 배지(태그·분류 이름표)를 범주 색의 옅은 바탕에 같은 계열의 글자로 그린다.
2. 범주 색 선택자가 테마(라이트·다크·고대비)를 안다. 같은 범주가 라이트와 다크에서 다른 값을 쓴다.
3. 범주가 데이터에서 올 때(사용자가 정한 태그 색) 범주마다 함수를 미리 만들지 않고 색을 고른다.

**흔한 쓰임.** 파일 종류·상태·우선순위 같은 범주 이름표. 채운 옅은 바탕과 진한 글자는 흔한 배지 모양이다. 라이트에서 쓰는 진한 범주색은 다크 바탕에서 대비가 모자라 테마마다 값을 따로 둔다.

**지금 luil에서 안 되는 점.**
- 범주 색 `badge_config::tone_color`(`include/luil/ui/badge_element.h:28-32`)는 `neutral` 배지의 테와 글자만 칠하고, 바탕은 중립(`raised_background`)이다(`src/ui/badge_paint.cpp:117-126`).
- 선택자는 팔레트만 받는다. `ui_color_palette`(`include/luil/theme/ui_theme.h:222`)에는 테마를 가르는 칸이 없어 팔레트 값을 견주어 테마를 짐작해야 한다. 그리기 문맥에는 테마가 있다(`draw_context::theme`, `include/luil/ui/ui_element.h:948-950`).
- 선택자는 캡처 없는 함수 포인터다. 같은 형이 진행 막대 구간 색(`progress_segment::color`, `include/luil/ui/progress_element.h:20`)에도 있다.

**luil 헤더의 까닭에 대하여.** 헤더는 "`std::function`이 아니어야 설정이 literal로 남아 `height_for`가 상수식이다"라고 적는다(`badge_element.h:31`). 그래서 literal을 지키는 꼴로 제안한다.

**제안 API(선택).**

```cpp
struct badge_config
{
    // ... 기존 필드
    // 범주 색 선택자가 테마와 범주 번호를 함께 받는다. 캡처 없는 함수라 설정이 literal로 남는다.
    //  - 있으면 `tone_color`보다 앞선다.
    ui_color (*category_color)(const ui_color_palette& palette, color_theme theme, std::uint32_t category) { nullptr };
    std::uint32_t category { 0 };
    // 참이면 범주 색을 옅게 깐 바탕에 범주 색 글자다. 고대비에서는 지금처럼 중립 바탕에 테다.
    bool category_fill { false };
};
```

`progress_segment`에도 같은 꼴의 선택자(테마와 번호를 받는다)를 둔다. 옅은 바탕의 알파는 luil이 정하거나 칸으로 둔다.

**받아들일 기준.** 기본값에서 raster가 그대로이고 `height_for`가 상수식으로 남는다. `category_fill`이면 라이트·다크에서 바탕이 범주 색의 옅은 칠, 글자가 범주 색이고, 고대비에서는 테와 시스템 글자색이다. 선택자가 받은 테마가 그리기 문맥의 테마와 같다.

---

## 요청 18. Win32 창 앱이 `interaction_config`의 선택 칸을 정할 길 (17.1·18·26.1의 남은 몫)

**중요도: 높음.** 칸은 들어왔지만 Win32 창으로 도는 앱은 켤 수 없다.

**필요한 것.** `run_application_window`로 도는 앱이 `interaction_config`의 선택 칸을 켠다. 두 번 누르기에서 수식 키 누름을 빼기(`double_click_with_modifiers`, 앞 판 17.1), F6 영역 순환(`region_cycle_keys`, 앞 판 18), 초점을 쥔 요소가 사라질 때 가까운 자리로 옮기기(`focus_on_removal`, 앞 판 26.1)다.

**흔한 쓰임.** Ctrl+누르기가 "고르기에 더하기"이고 두 번 누르기가 "열기"인 목록, 탐색·목록·상세 영역을 F6으로 도는 창, 알림 막대의 단추를 눌러 막대가 걷힌 뒤에도 키보드 초점이 남아야 하는 화면. 모두 Win32 데스크톱 앱에서 흔하다.

**지금 luil에서 안 되는 점.**
- 세 칸은 `interaction_config`에 들어왔다(`include/luil/ui/ui_interaction.h:478`, `:482`, `:484`). 이 구조체는 `app_host::config::interaction`(`include/luil/app/app_host.h:822`)으로 host에 들어간다.
- Win32 창은 host를 지을 때 `interaction`의 `double_click_time`·`touch`·`measure_text`만 채운다(`src/win32/win32_window.cpp:832-840`). 앱이 주는 `win32::window_config`(`include/luil/win32/win32_window.h:312`)·`window_environment`(`:520`)에는 이 칸이 없다. 실행 중에 바꾸는 setter도 터치 몸짓(`app_host::set_touch_gesture_config`, `include/luil/app/app_host.h:893`)뿐이고, `window_delegate`·`interaction_policy`에도 이 값을 정하는 훅이 없다.
- 설계 문서의 예(`docs/focus-region-design.md:9-17`)는 `interaction_config`를 직접 짓는 경우(시험, 자체 host)뿐이다. F6 순환을 호출하는 쪽이 직접 하려 해도 도는 함수(`interaction_controller::move_focus_region`, `ui_interaction.h:975`)는 private이다. 공개된 `ui_tree::next_focus_region`(`include/luil/ui/ui_tree.h:180`)으로 다음 자리를 묻고 초점을 따로 청할 수는 있다.

**제안 API(선택).** 선례가 있다. `window_config::touch`(`win32_window.h:381`)가 그대로 `host_config.interaction.touch`로 간다(`win32_window.cpp:833`). 같은 길로 정책 칸을 넘긴다.

```cpp
struct window_config
{
    // ... 기존 필드
    // host 입력 정책의 선택이다 (`interaction_config`의 같은 이름 칸). 기본값은 지금과 같다.
    bool double_click_with_modifiers { true };
    bool region_cycle_keys { false };
    focus_removal focus_on_removal { focus_removal::clear };
};
```

또는 `std::optional<interaction_config> interaction`을 받고 플랫폼이 채우는 칸(`double_click_time`, `measure_text`, `touch`)만 창이 덮는다. 실행 중에 바꿀 일이 있다면 `set_touch_gesture_config`와 같은 꼴의 setter를 둔다.

**받아들일 기준.** Win32 창 앱이 `window_config`로 세 칸을 켜면 host의 `interaction_controller`가 그 값을 쓴다. 빠른 Ctrl+누르기 둘이 `double_click`이 되지 않고, F6이 `set_focus_region`으로 표시한 영역을 돌며, 초점을 쥔 단추가 걷히면 가까운 자리로 옮긴다. 기본값에서 지금과 같다. Android·macOS·iOS host에도 같은 길이 있으면 좋다.

---

## 요청 20. 탭 막대 (남은 몫)

### 20.4 탭 막대가 배치 전에 차지할 폭

**중요도: 낮음.**

**필요한 것.** 내용 맞춤(`fit_content`) 탭 막대가 배치 전에 자기 폭(탭 폭의 합, 넘치면 넘침 규칙을 따른 폭)을 답한다.

**흔한 쓰임.** 대화상자 머리의 탭 줄을 내용 폭으로 세우고 남는 자리에 찾기 칸·단추를 두는 일, 좁은 창에서 탭이 다 드는지 보고 배치를 바꾸는 일. 맞춤 항목(`stack_element::add_fit`)에 담으려면 배치 전 폭이 있어야 한다.

**지금 luil에서 안 되는 점.** 폭 방식(`tab_width_mode`, `include/luil/ui/tab_bar_element.h:90`)과 배지 자리(`tab_badge_placement`, `:102`)는 들어왔다(`tab_bar_config`의 `:242`, `:244`, `:246`). 탭마다의 내용 폭은 안에서만 잰다(`src/ui/tab_bar_element.cpp:428`의 `natural_width`). 공개된 것은 배치 뒤의 `tab_width()`(`tab_bar_element.h:287`, `fit_content`에서는 가장 넓은 탭의 폭)뿐이고 `preferred_size`도 답하지 않는다. 다른 요소는 같은 일을 하는 정적 함수를 둔다(`breadcrumb_element::width_for`, `toast_element::action_width_for`).

**제안 API(선택).**

```cpp
class tab_bar_element
{
public:
    // 배치 전에 이 설정의 막대가 차지할 폭이다 (논리 픽셀). 다 들면 탭 폭의 합(넘침 단추 없음)이고,
    // `available_width`를 넘으면 줄임·넘침 규칙을 따른 폭이다.
    [[nodiscard]] static float width_for(const tab_bar_config& config, const measure_context& context, float available_width);
};
```

`preferred_size`가 같은 값을 답하면 맞춤 항목에도 담긴다.

**받아들일 기준.** 같은 폭에서 `width_for`가 배치 뒤 탭 bounds의 합(과 넘침 단추)과 같다. 배율 1·1.5·2, `fixed`·`fit_content`, 배지 자리 둘에서 본다. 기본값에서 기존 test가 그대로다.

---

## 요청 23. 창 없는 그리기의 코드 글꼴 가족 (남은 몫)

**중요도: 보통.**

**필요한 것.** 창 없는 프로세스(미리 보기 생성기, 화면 그림 시험)가 공개 API만으로 창과 같은 UI·코드 글꼴 가족을 정하고, 배치와 `render_frame`이 그 가족으로 잰다·그린다.

**흔한 쓰임.** 문서·도움말의 화면 그림을 빌드에서 뽑는 일, 화면 회귀를 그림으로 견주는 시험. 코드 글꼴을 쓰는 칸(경로·명령·코드 조각)이 있는 화면은 코드 가족이 창과 다르면 글 폭과 줄임 자리가 바뀐다.

**지금 luil에서 안 되는 점.**
- `render_frame`(`include/luil/app/frame_render.h:48`)이 들어왔다. 헤더가 "frame의 `fonts`(글꼴 설정)는 적용하지 않는다. 지금 설정된 가족(`set_configured_fonts`의 결과)으로 그린다"고 적는다(`:47`).
- 그런데 `set_configured_fonts`는 비공개 헤더에 있다(`src/host/font_registry.h:59`). 부르는 곳은 플랫폼 창 코드뿐이다(`src/win32/win32_window.cpp:2384` 등). 공개된 것은 UI 가족 목록(`set_ui_typeface_families`, `include/luil/text/fonts.h:32`), 대체 가족(`:42`), 가족 등록(`:51`)이고, 코드 가족을 정하는 공개 함수는 없다.
- 코드 가족이 비면 코드 글꼴은 플랫폼 UI 글꼴로 물러선다(`src/host/font_registry.cpp:525-534`). 그래서 창 없는 프로세스의 코드 글은 고정폭이 아니거나, 호출하는 쪽이 비공개 헤더를 include해야 한다.

**제안 API(선택).** 글 폭은 배치가 재므로 그리기에만 적용하면 어긋난다. 그래서 `scoped_registry_font_fallback`과 같은 꼴로, 배치 전에 세우는 범위를 제안한다.

```cpp
// 창과 같은 글꼴 설정(UI·코드 가족)을 이 수명 동안 세운다. 사라지면 앞의 설정으로 되돌린다.
//  - 배치 전에 세운다 (`scoped_registry_font_fallback`과 같은 규칙). 창이 있는 프로세스에서는 쓰지 않는다.
class scoped_font_settings
{
public:
    explicit scoped_font_settings(const font_settings& fonts);
    ~scoped_font_settings();
};
```

`set_ui_typeface_families`의 짝인 `set_code_typeface_families`도 된다.

**받아들일 기준.** 창 없는 프로세스가 공개 헤더만으로 코드 가족(예: 설치된 고정폭 가족이나 `register_font_family`로 등록한 가족)을 세우고, 그 범위에서 배치한 tree를 `render_frame`으로 그리면 코드 글이 그 가족으로 그려지고 잰 폭과 같다. 범위가 끝나면 앞의 가족으로 돌아간다. 기존 창의 글꼴 적용과 test는 그대로다.

---

## 요청 25. 키 힌트: 수식 키 없는 키와 범위 키 (남은 몫)

**중요도: 낮음.**

**필요한 것.** `key_hints()`가 선택으로 수식 키 없는 키와 범위 키(↑↓·Home·End·Page, Shift+↑↓, Ctrl+↑↓, 글자 찾기, 트리의 ←→)도 답한다.

**흔한 쓰임.** 단축키 도움말이 목록·표 구역에서 쓰는 키를 보일 때, 그 줄이 실제 컨트롤 설정(다중 선택, 트리 키, 글자 찾기)과 맞는지 시험으로 잠그는 일.

**지금 luil에서 안 되는 점.** `ui_element::key_hints()`(`include/luil/ui/ui_element.h:1415`, `key_hint`는 `:747`)가 들어왔다. 설계 문서는 "화살표·Home·End·Enter·Space처럼 컨트롤이면 늘 쓰는 수정자 없는 키는 싣지 않는다"고 정했다(`docs/key-propagation-design.md:69`). 가상 목록은 다중 선택일 때 Ctrl+A·Ctrl+Space만 답한다(`src/ui/virtual_list_element.cpp:865-876`). 설정에 따라 서는 Shift+↑↓(범위 고르기, `:600`의 주석 "Shift는 범위, Ctrl은 커서만 옮기기다")와 계층 목록의 ←→(`virtual_list_config::tree_keys`)도 답하지 않는다.

**luil 문서의 까닭에 대하여.** 기본 목록을 늘리자는 것이 아니다. 단축키 충돌을 알리는 쓰임에는 지금 규칙이 맞다. 도움말처럼 "이 구역에서 쓰는 키 전부"가 필요한 쪽만 고르는 범위를 바란다.

**제안 API(선택).**

```cpp
enum class key_hint_scope
{
    shortcuts,   // 지금 규칙이다 (수정자 조합만).
    all,         // 수정자 없는 키와 범위 키도 싣는다.
};

class ui_element
{
public:
    // 기존 `key_hints()`는 `key_hints(key_hint_scope::shortcuts)`와 같다.
    [[nodiscard]] virtual std::vector<key_hint> key_hints(key_hint_scope scope) const;
};
```

**받아들일 기준.** `all`에서 다중 선택 가상 목록은 ↑↓·Home·End·Page·Shift+↑↓를 답하고, 단일 선택이면 Shift+↑↓가 없다. 계층 목록(`set_expanded`)이고 `tree_keys`가 켜진 목록만 ←→(접기·펴기)를 답한다. 기본 범위의 답과 기존 test는 그대로다.

---

## 요청 27. 경로 줄임: 마지막 이름을 통째로 남기기 (새 요청)

**중요도: 보통.**

**필요한 것.** 한 줄에 들지 않는 파일 경로를 줄일 때 마지막 조각(파일·폴더 이름)을 통째로 남기고 그 앞의 가운데를 줄이는 줄임 방식이다. 마지막 이름마저 들지 않을 때만 그 이름의 가운데를 줄인다.

**흔한 쓰임.** 파일 목록의 경로 열, 최근 항목 메뉴, 확인 대화상자의 대상 경로, 상태 줄과 알림의 "복사를 마쳤습니다 — <경로>". Win32의 `PathCompactPath`와 `DrawText`의 `DT_PATH_ELLIPSIS`가 같은 규칙이다(`C:\Users\…\Documents\report.docx`). 사용자가 경로에서 가장 먼저 찾는 것은 마지막 이름이다.

**지금 luil에서 안 되는 점.**
- 줄임 방향은 `text_elide { end, middle, start }` 셋이다(`include/luil/ui/text_block.h:26-32`).
- 헤더는 가운데 줄임을 "경로처럼 끝이 중요한 글"에, 앞 줄임을 "긴 경로에서 파일 이름이 가장 중요할 때"에 쓰라고 적는다(`include/luil/ui/draw_primitives.h:173`, `:176`).
- 가운데 줄임(`elide_text_middle`, `src/ui/draw_primitives.cpp:451-481`)은 남길 글자 수를 앞뒤 반씩 나눈다. 구분자를 보지 않으므로 마지막 이름이 남길 글의 절반보다 길면 그 이름 한가운데가 잘린다. 앞 줄임(`start`)은 이름을 남기지만 드라이브와 첫 폴더를 잃는다. 둘 다 "이름은 통째로, 그 앞은 될 수 있는 한"을 하지 못한다.
- 그래서 호출하는 쪽은 구분자로 경로를 쪼개 글 폭을 재며 스스로 줄인다. 같은 줄임을 표 칸(`table_column::elide`), label(`label_config::elide`), 글자 단추(`text_button_config::elide`), 글 덩어리(`text_block_style::elide`)마다 맞추기 어렵다.

**제안 API(선택).**

```cpp
enum class text_elide
{
    end,
    middle,
    start,
    // 경로다. 마지막 조각(마지막 구분자 뒤)을 통째로 남기고 그 앞의 가운데를 줄인다. 첫 조각(드라이브·루트)을 될 수 있는 한 남긴다.
    //  - 마지막 조각만으로도 넘치면 그 조각의 가운데를 줄인다 (확장자가 남는다).
    //  - 구분자는 `\`와 `/`다. 구분자가 없으면 `middle`과 같다.
    path,
};

// `elide_text_middle`의 짝이다.
[[nodiscard]] std::u8string elide_text_path(std::u8string_view text, float max_width, const SkFont& font);
```

**받아들일 기준.** `C:\Users\name\Documents\Projects\2026\quarterly-report-final.docx`를 여러 폭에서 줄이면 마지막 이름이 통째로 남고(`C:\Users\…\quarterly-report-final.docx`), 그것도 들지 않으면 이름의 가운데가 줄어 확장자가 남는다. 구분자 없는 글은 `middle`과 같다. `text_elide`를 받는 칸 모두에서 같은 결과다. 기존 셋의 결과와 test는 그대로다.

### 27.1 luil이 짓는 한 줄 글의 줄임 방향과 온전한 이름

**중요도: 보통.**

**필요한 것.** 알림(toast)·정보 막대 제목처럼 luil이 짓는 한 줄 글도 줄임 방향을 고르고, 줄어든 글의 전체를 툴팁으로 볼 수 있다. 접근 이름은 늘 온전한 글이다.

**흔한 쓰임.** "복사를 마쳤습니다 — <경로>", "<경로>을(를) 열 수 없습니다" 같은 알림. 끝 줄임이면 경로의 마지막 이름이 잘린다.

**지금 luil에서 안 되는 점.**
- 알림 글은 한 줄(`max_lines` 1, `include/luil/ui/toast_element.h:45`)이면 끝을 줄이고, 여러 줄이면 마지막 줄의 끝을 줄인다(`:42-44`). 방향을 고를 칸이 없다. 정보 막대 제목도 "한 줄이다. 길면 끝을 줄인다"(`include/luil/ui/info_bar_element.h:34-35`)이다.
- 알림의 접근 이름은 `config.text`다(`src/ui/toast_element.cpp:265-267`). 호출하는 쪽이 글을 미리 줄이면 화면 읽기도 줄어든 글을 읽는다.
- 알림 요소는 `toast_stack_element`가 짓고 `toast_config`에는 본문 툴팁 칸이 없다(동작 단추의 `action_tooltip`뿐, `toast_element.h:47`). 줄어든 알림 글의 전체를 볼 길이 없다.

**제안 API(선택).** `toast_config::elide`(기본 `end`), `toast_config::tooltip`(비면 없다), `info_bar_config::title_elide`(기본 `end`). 모두 `text_elide`(27의 `path` 포함)를 받는다. 글이 줄어들면 전체 글을 툴팁으로 띄우는 선택(`tooltip_when_elided`)도 좋다.

**받아들일 기준.** 기본값에서 raster가 그대로다. `elide = path`인 한 줄 알림에서 긴 경로의 마지막 이름이 보인다. 접근 이름은 늘 온전한 `text`다. 툴팁을 주면 알림 본문에 머물 때 뜨고, 동작 단추 위에서는 단추의 툴팁이 뜬다.

---

## 요청 28. 문자열 툴팁의 줄 바꿈과 최대 폭 (새 요청)

**중요도: 보통.**

**필요한 것.** `set_tooltip(text)`처럼 문자열로 주는 툴팁이, 호출하는 쪽이 최대 폭을 정하면 그 폭에서 줄을 바꾸고, `\n`을 줄 바꿈으로 읽으며, 창보다 넓은 글을 잘라 버리지 않는다.

**흔한 쓰임.** 줄어든 긴 경로의 전체를 툴팁으로 보이는 일(깊은 경로는 창 폭보다 길다), 두세 줄 설명(이름·크기·수정한 날), 꺼진 단추의 까닭. Win32 툴팁 컨트롤도 최대 폭(`TTM_SETMAXTIPWIDTH`)을 주면 여러 줄 툴팁이 되어 줄을 바꾼다.

**지금 luil에서 안 되는 점.**
- 문자열 툴팁은 작은 글꼴(`ui_metrics::small_font_size`) 한 줄로 그리고, 상자 높이는 `22 * scale`로 고정, 폭은 글 폭 + 좌우 여백이다(`src/ui/ui_tree.cpp:884-890`, 그리기 `:900`). 줄 바꿈 문자도 줄로 나누지 않는다.
- 상자 폭이 창 폭보다 넓으면 창 폭으로 자른다(`tooltip_bounds`의 `std::min(width, window.width)`, `src/ui/ui_tree.cpp:35`). 줄임표 없이 글 끝이 잘린다.
- 여러 줄은 커스텀 내용(`set_tooltip_content`, 폭을 받는 `make_markdown_tooltip`, `include/luil/ui/markdown_element.h:79`)으로만 된다. 그런데 문자열만 받는 자리가 많다. 칸 툴팁(`ui_region::tooltip`), 가상 목록 행(`virtual_list_item::tooltip`, `include/luil/ui/virtual_list_element.h:51`), 탭(`tab_item::tooltip`, `include/luil/ui/tab_bar_element.h:86`), 체크 상자(`check_config::tooltip`, `include/luil/ui/check_element.h:49`), 알림·정보 막대 동작 단추(`action_tooltip`)다.

**제안 API(선택).**

```cpp
struct ui_metrics
{
    // ... 기존 필드
    // 문자열 툴팁이 줄을 바꾸는 폭이다 (논리 픽셀). 0이면 지금처럼 한 줄이다.
    float tooltip_max_width { 0.0f };
    // 문자열 툴팁의 최대 줄 수다. 넘치면 마지막 줄 끝을 줄인다. 0이면 제한이 없다.
    std::size_t tooltip_max_lines { 0 };
};
```

- 최대 폭을 주면 줄 바꿈 규칙은 label의 `wrap`과 같은 글 배치 규칙이다(`include/luil/ui/label_element.h:40-45`). `\n`도 줄을 바꾸고, 창보다 넓은 글은 최대 폭과 창 폭 가운데 좁은 쪽에서 줄을 바꾼다.
- 기본값(0)은 지금 그대로 한 줄이다. `\n`을 줄로 나누지 않고, 창보다 넓은 글은 지금처럼 창 폭에서 자른다. 기존 툴팁의 모양을 바꾸지 않으려는 것이다.
- 접근 도움말로 가는 글은 바뀌지 않는다.

**받아들일 기준.** 기본값(0)에서 raster가 그대로다(`\n`이 든 글과 창보다 넓은 글도). 최대 폭을 주면 긴 글이 여러 줄로 서고 상자 높이가 줄 수만큼 는다. 그때 `\n`이 줄을 바꾸고, 창보다 긴 글이 잘리지 않고 창 안에서 줄을 바꾼다. 배율 1·1.5·2에서 상자가 창 안에 든다. 자리 규칙(포인터 아래, 넘치면 위로)은 그대로다. 칸 툴팁·행 툴팁에도 같은 규칙이다.

---

## 요청 29. 읽기만 하는 커스텀 툴팁이 누름과 휠을 뒤 화면에 넘기기 (새 요청)

**중요도: 보통.**

**필요한 것.** 커스텀 툴팁(`set_tooltip_content`)의 내용이 읽기만 하는 글이면, 포인터가 떠 있는 상자 안에 있어도 누름·휠·이동이 상자가 없는 것처럼 뒤 화면에 가게 하는 선택.

**흔한 쓰임.** 히트맵, 달력 격자, 타임라인, 간트 차트처럼 칸이 빽빽한 화면. 칸에 잠시 머물면 이름·값·분류를 여러 줄로 보인다. 상자는 멈춘 포인터 바로 아래에 서므로 포인터를 조금만 내려도 상자 안에 든다. 이때 사용자는 그 자리의 칸을 누르거나 휠로 확대하려 한다. Win32 툴팁 컨트롤은 같은 쓰임에 `TTF_TRANSPARENT`(툴팁이 받은 마우스 메시지를 부모 창에 넘긴다)를 둔다.

**지금 luil에서 안 되는 점.**
- 떠 있는 상자 안의 누름은 단추를 가리지 않고 상자의 것이다(`src/ui/ui_interaction.cpp:4417-4424`). 뗌에서는 내용 요소에 달린 그 단추의 액션만 실행한다(`:4441-4452`). 내용에 액션이 없으면 아무 일도 없고, 상자도 닫히지 않아 다시 눌러도 같다.
- 휠도 상자가 갖는다. 흘릴 내용이 없어도 같다(`:4466-4475`).
- 상자 안에서 움직이는 동안에는 hover도 원래 요소에 머문다(`:4400-4408`).
- 자동 시험으로 쟀다. 칸이 빽빽한 화면의 같은 자리에서, 상자가 없을 때는 왼쪽·가운데·오른쪽 누름과 휠이 아래 칸의 액션을 하나씩 냈고, 상자가 뜬 뒤에는 넷 다 아무것도 내지 않았으며 상자는 열린 채였다.
- 호출하는 쪽이 내용에 액션을 달아 일부를 메꿀 수는 있다(누른 자리와 상관없는 명령일 때). 그러나 내용은 뒤 화면의 어느 칸을 누른 것인지 알 수 없고, 휠은 내용에 액션을 달 길이 없으며, 내용 둘레의 여백(`padding`)에서는 누름이 그대로 버려진다(`src/ui/ui_tree.cpp:186`).
- `set_tooltip_passthrough`는 툴팁을 단 칸의 누름을 그 아래 행에 넘기는 것이다(`docs/tooltip-design.md` "누름을 통과시키는 칸"). 떠 있는 상자에는 미치지 않는다. 문자열 툴팁은 누름을 받지 않지만 한 줄이다(요청 28).

**luil 문서의 까닭에 대하여.** 문서는 툴팁 영역의 포인터·클릭·휠이 뒤 화면으로 새지 않는다고 정했다(`docs/tooltip-design.md` "Hover와 입력 수명"). 포인터를 상자로 옮겨 링크를 누르거나 긴 글을 흘려 읽는 툴팁에는 맞는 규칙이다. 누를 것도 흘릴 것도 없는 설명 상자에는 그 까닭이 없다.

**제안 API(선택).**

```cpp
struct tooltip_config
{
    // ... 기존 필드
    // 상자가 포인터를 받지 않는다. 누름·휠·이동은 상자가 없는 것처럼 뒤 화면의 것이다.
    // 켜면 내용의 액션과 흘리기는 쓰이지 않는다.
    bool pointer_passthrough { false };
};
```

- 켜면 상자 안의 누름과 휠은 지금 상자 밖에서 할 때와 같다. 상자를 닫고 그 자리의 요소가 받는다.
- 포인터가 상자와 겹친 원래 요소 위에서 움직이면 상자는 열린 채고, 다른 요소 위로 가면 닫히며 그 요소의 시계가 선다.

**받아들일 기준.** 기본값에서 지금 그대로다(마크다운 링크와 긴 내용의 흘리기 포함). 켜면 상자 안의 왼쪽·가운데·오른쪽·뒤로·앞으로 누름, 두 번 누르기, 휠이 상자가 없을 때와 같은 요소의 같은 액션을 낸다. 여백에서도 같다. 커서 모양도 뒤 화면의 것이다. 배율 1·1.5·2에서 같다.

<!-- LUIL-REQUEST-END -->

---
---

# 2부 — 내부 메모 (보내지 않음)

이 아래는 보내지 않는다. 앱 이름, 앱 파일:줄, 근거, 확인하지 못한 것이 있다.

2.1~2.6은 앞 판(luil `e79c480` 기준) 때 쓴 메모다. 그 안의 요청 번호와 "1부"는 앞 판 1부(`c797aa9`의 이 파일)를 가리킨다 — 번호 매김은 새 1부와 같지만 새 1부에서는 다 들어온 요청이 빠졌다. luil `7695e7d`와 다시 대조한 결과와 판 올림 뒤 앱에서 한 일은 2.7이다. 2.1~2.6은 그 대조에 맞춰 덧붙이기만 했다(2.1의 여섯 번째 대조 항목, 2.4 머리 문단과 행 끝의 "(걷음)"·"(바뀜)"·"(여섯 번째)", 2.4 끝의 번호 인용 문단, 2.5·2.6의 "여섯 번째:").

## 2.1 기준과 한계

- luil 서브모듈 핀은 `e79c48053f53ae540db373e914c6bfadaa4f68a4`(2026-11-20)다. 이번 대조(2026-12-14)에서도 `third_party/luil`의 `git status --short`는 비어 있었고 핀은 바뀌지 않았다. 그래서 요청 1~14의 luil 파일:줄은 다시 훑지 않고 이전 판의 값을 믿었다(이번에 다시 연 줄은 아래 표의 근거에 적었다). 이 작업에서 luil은 읽기만 했다.
- 이번 판은 두 번째 대조다. 3차 가(`s3_reports`)·3차 나(`s3n_reports`)·2차(`s2_results`) 보고의 "luil 한계" 절과 본문에서 후보 56개를 모아 luil 소스에 다시 대조했다. 새 요청 15~22와 소항목 2.5·4.6~4.9·6.4를 더했고, 이미 있는 것(나)과 틀린 것·의도인 것(다)은 1부에서 뺐다.
- 모든 판단은 헤더·구현·luil 문서를 읽은 것이다. 실행해 확인한 것은 없다(뒤 대조에서 앱 시험으로 재현한 2.6·6.7은 예외다 — 2.5의 "(이번 판)" 2.6 줄과 "(다섯 번째)" 6.7 줄). 특히 6.1~6.4와 8.2, 21(선택 비용의 실측은 앱 쪽 측정)은 "코드를 읽고 의심한 것"이다. 6.3은 앱이 같은 상황을 만나 우회한 증거가 있다(2.4).
- 앱 파일:줄은 이 판을 쓴 시점(앱 HEAD `ad665db`)의 것이다. 줄 번호 옆에 심볼 이름을 함께 적었다. 뒤 대조에서 더하거나 고친 행의 기준 커밋은 아래 대조 항목과 2.4 머리에 적었다.
- 1부의 제안 API 이름·기본값은 초안이다.
- **세 번째 대조(luil 요청 모음 2).** 앞 판 1부(요청 1~22)는 이미 luil 쪽 담당 세션에 세 부분으로 보냈다(`luil_sent_log.md`). 그래서 이 판은 요청 1~22의 번호와 본문을 바꾸지 않고, 목차 줄 몇 개와 "읽는 법"의 소항목 목록만 고쳤다. 새 내용은 소항목 2.6·6.5·12.5·12.6·16.4와 요청 23~26이다. 근거는 `s3n_check`의 review_1·review_2·verify·fix_a·fix_b·feat_scan 보고다. 이번에도 `third_party/luil`은 읽기만 했고 `git rev-parse HEAD`가 `e79c48053f53ae540db373e914c6bfadaa4f68a4`, `git status --short`가 빈 채였다.
- **네 번째 대조(luil 요청 모음 3).** 소항목 2.6·6.5·12.5·12.6·16.4와 요청 23~26은 아직 보내지 않았다(그 뒤 이 대조에서 더한 소항목과 함께 2026-12-14 덧붙임으로 보냈다 — `luil_sent_log.md`의 "덧붙임 (2026-12-14, 두 번째 보냄)"). 그 사이 이번 단계(고침 3·4, 검토 둘, 마지막 확인 2)의 보고가 나와, 2.6의 전제를 앱 쪽 시험으로 확인했고(전제가 맞았다: 고침 3 보고 첫 줄 "표 Shift+F10 고치기 전: 실패") 보고들의 "luil 한계"를 소스에 대조해 소항목 4.10·6.6·9.1·23.1·26.1을 더했다. 요청 1~22의 본문은 이번에도 바꾸지 않았고 바뀐 것은 목차 5줄과 "읽는 법"의 소항목 목록 한 줄이다. 기준 luil 커밋은 그대로 `e79c48053f53ae540db373e914c6bfadaa4f68a4`(`git -C third_party/luil log -1`)이고 `git status --short`는 비어 있었다. 이번에 더한 행(2.4의 "(이번 판 2)" 표시)의 앱 HEAD는 `93e5de6`이다.
- 앞 판의 앱 파일:줄은 앱 HEAD `ad665db` 기준이고 이번에 더한 행(2.4의 "(이번 판)" 표시)은 앱 HEAD `7228724` 기준이다. 앞 행을 이번에 다시 확인한 것은 아니다. 그사이 `src`가 바뀌어 어긋난 줄이 있을 수 있다. 다섯 번째 대조에서 더하거나 고친 행(2.4의 "(다섯 번째)" 표시와 9.1 행의 줄 번호)은 앱 HEAD `a62046e` 기준이다.
- **다섯 번째 대조(꺼진 단추의 커서 점검).** 소항목 6.7·9.2를 더했다(`0f98461`). 그 뒤 앱 전체 훑기(`a62046e`)와 검증 보고(`s3p_check`의 verify_cursor·cursor2)를 따라 6.7에 luil 쪽 사례(체크 상자·라디오, 드롭다운, 꺼진 목록 행, 묶음째 끈 선택 묶음의 칸)를 보태고 9.2 기준에 "Tab 자리에서 빠진다"를 더했다. 6.7은 앱 시험으로 재현했다(C74, 2.5의 "(다섯 번째)" 줄). 1부 6.7·9.2는 2026-12-15에 덧붙임 3으로 보냈다(`279afa2`의 1부 본문 그대로, 목차 두 줄·읽는 법 목록·9.1·26.1 낱말이 바뀐 것도 함께 알림). 이미 보낸 요청 1~26의 본문은 다음 문장의 두 낱말 말고 바꾸지 않았고, 이미 보낸 목차 두 줄(요청 6·9)과 읽는 법의 소항목 목록에는 6.7·9.2를 더했다(덧붙임 3에 알렸다). 그 밖에 1부에서 바꾼 것은 이미 보낸 9.1·26.1(2026-12-14 덧붙임) 흔한 쓰임의 낱말(경고 막대 → 알림 막대) 둘이고, 덧붙임 3에 함께 알렸다. 그 뒤 검증(`s3p_check`의 verify_cursor2)이 묶음째 끈 선택 묶음의 칸은 앱이 `children()`으로 닿는다고 짚어, 앱이 칸까지 끄게 고쳤다(`e4e1f4f`, C74와 2.4 "(다섯 번째)" 행). 1부 6.7의 그 사례는 luil 쪽 사실이라 그대로 둔다. 기준 luil 커밋은 그대로 `e79c48053f53ae540db373e914c6bfadaa4f68a4`이고 `git status --short`는 비어 있었다.
- **여섯 번째 대조(luil `7695e7d`, 2026-12-15).** luil 서브모듈을 GitHub main `7695e7d8f0d2382a7dfadcda8a60ff56d44fdfc9`(2026-12-15)로 올렸다(앱 `9849230`). luil 역사가 다시 쓰여 앞 핀 `e79c480`은 `7695e7d`의 조상이 아니다(옛 객체는 아직 읽힌다). 그래서 들어온 것을 커밋 차이로 가르지 않고, 앞 판 1부의 요청 72개(소항목을 하나씩 셈)를 `7695e7d`의 헤더·구현·문서·시험에서 새로 읽고 공개 이름은 컴파일 탐침으로 확인했다(2.7). 1부는 남은 요청만 다시 썼고 앞 판 1부는 `c797aa9`에 있다. 이번에도 `third_party/luil`은 읽기만 했고 `git status --short`가 비어 있었다. 새 1부는 아직 보내지 않았다.

## 2.2 후보 검증 결과

판정은 "요청"(1부에 있음), "이미 있음"(luil에 있어 요청에서 뺌), "틀림"(후보의 사실이 다름), "의도"(luil 설계가 이유를 적어 둔 동작), "확인 못 함"이다.

| 후보 | 판정 | 근거(luil 기준) | 1부 |
| --- | --- | --- | --- |
| caption 앱 아이콘 색 | 요청 | 아이콘이 `context.palette.caption.foreground`로 그려진다(`src/ui/caption_element.cpp:159,167`), `caption_config`에 색 칸 없음 | 14 |
| caption 제목의 보조 글 | 요청 | 제목은 `std::u8string` 하나·한 붓으로 한 번(`caption_element.h:39`, `.cpp:175`) | 14 |
| caption 앱 단추 폭 | 요청 | "폭은 창 버튼과 같다"(`caption_element.h:48-49`), 배치는 한 `button_width`(`.cpp:133,138-139`). 단 v0.2 앱 caption에는 앱 단추가 없다(2.4) | 14 |
| caption 제목 시작 위치 | 이미 있음 | `caption_config::metrics`(`application_icon_slot_width`·`title_icon_gap`·`title_left_padding`, `caption_metrics.h:7-17`)로 조정 | 없음 |
| caption 가운데에 요소 | 이미 있음 | `set_caption_client(true)`(`ui_element.h:1328`)와 `docs/caption-button-design.md:76-91` | 없음 |
| table 머리글 구분선 | 요청 | 머리글 칸이 조건 없이 오른쪽에 선을 긋는다(`src/ui/table_element.cpp:563-564`). `resizable`은 손잡이만 막는다(`:645`) — "resizable로 되지 않느냐"는 반론은 기각 | 4.1 |
| table 열 접근 이름 | 요청 | `table_column::header`가 글이자 이름(`table_element.h:40-41`), 칸 이름 `header_`(`.cpp:584`) | 4.2 |
| table 열별 여백·가운데 정렬 | 요청 | `table_cell_padding` 상수(`table_element.h:85`, `.cpp:112-113`), `column_align`에 start·end뿐(`:28-32`) | 4.3 |
| table 머리글 칸에 글만 | 요청 | 머리글 칸은 글+화살표만(`.cpp:555-577`), `table_config`에 머리글 builder 없음 | 4.4 |
| check 상자 크기·모서리 | 요청(낮음) | `check_box_size` 상수·테마 반지름(`check_element.h:66`, `.cpp:122,135,162,189`) | 12.2 |
| choice_group 칸별 비활성 | 요청 | `choice_item`에 값·글뿐(`choice_group_element.h:31-36`), `set_enabled`는 자식에 안 번짐(`ui_element.cpp:294-297`) | 5 |
| 비활성 라디오가 흐리지 않음 | 요청(결함) | 라디오 칸은 hover에만 `enabled()`를 쓴다(`choice_group_element.cpp:50,56,60-67,75`). 보고의 "선택 묶음도 흐리지 않다"는 **틀림** — 선택 묶음 칸은 흐리다(`:128,143-144`) | 5 |
| 라디오 묶음 폭 답 | 요청 | `preferred_size`가 라디오에 `nullopt`(`choice_group_element.cpp:271-274`) | 5 |
| 글자 회색조 | 요청 | `set_text_render_quality`는 창 생성·`WM_SETTINGCHANGE`마다 덮어쓰인다(`win32_window.cpp:411,1344`) | 10 |
| info bar 한 줄 배치 | 요청 | 제목·본문이 위아래, 최소 높이 상수 40(`info_bar_element.cpp:98,122-132`, `.h:14`). "늘 두 줄"은 부정확 — 하나만 쓰면 한 줄이다 | 9 |
| breadcrumb 지금 자리 칩 | 요청(낮음) | 지금 자리는 바탕이 없다(`breadcrumb_element.cpp:60-61`) | 8.4 |
| breadcrumb 앞쪽(루트)부터 접힘 | 의도 + 요청 | 설계 의도(`docs/breadcrumb-design.md` "접기"). 접힌 조각은 `open_collapsed`로 받는다(`breadcrumb_element.h:33`). 앞 조각을 남기는 선택만 요청 | 8.1 |
| breadcrumb 마지막 조각을 못 누름 | 의도 | `current == false`일 때만 `navigate`를 단다(`breadcrumb_element.cpp:143`), 설계 문서에도 "지금 자리는 누를 것이 없다". 단독 요청 안 함 | 없음 |
| breadcrumb 맞춤 크기면 접히지 않음 | 요청 | `preferred_size`가 `available_width`를 안 쓰고(`.cpp:272-275`), 가로 stack 맞춤은 무한 폭으로 묻고 답을 그대로 자리로 준다(`stack_element.cpp:77,135-136`). 막대의 결함이 아니라 stack에 축소가 없는 것 | 8.2 |
| breadcrumb 조각 글리프 | 요청 | `breadcrumb_segment`에 글리프 없음(`breadcrumb_element.h:11-18`) | 8.3 |
| 같은 요소에서 Enter와 Space·누름을 못 가름 | 요청 | `process_activation_key`가 두 키를 `left_click`으로(`ui_interaction.cpp:4319-4345`), `activate`는 한 메시지(`virtual_list_element.h:165-176`) | 2.1 |
| 행에 가운데 누름 훅이 없음 | 요청 | `virtual_list_config`에 없음, 행은 목록이 짓는다(`virtual_list_element.cpp:903`), 가운데 누름은 눌린 요소 자신의 액션만(`ui_interaction.cpp:1487`) | 2.2 |
| 칸이 많은 요소의 칸별 hover·tooltip | 요청(낮음) | tooltip·hover 단위가 요소(`ui_element.h:1264`) | 2.4 |
| 토글 칩에 색 견본·글리프 | 요청(낮음) | `check_config`에 칸 없음, 칩 폭 계산(`check_element.cpp:308-313`) | 12.3 |
| 배지 warning·error 글리프 | 의도 + 요청(낮음) | 고대비에서 색만으로 말하지 않는 설계(`badge_element.h:15-20,35-37`). 심각도가 아닌 범주 색만 요청 | 12.4 |
| 메뉴: 체크·라디오에 아이콘 병용 | 요청 | `menu_element.cpp:82-84` | 3 |
| 메뉴: mixed 상태 | 요청 | `menu_item_config`에 없음(`menu_element.h:13-36`), `accessibility()`가 `mixed`를 싣지 않음(`.cpp:128-142`) | 3 |
| 메뉴: 꺼진 이유·설명 칸, HelpText 빔 | 요청 | 칸 없음, 메뉴 항목에 tooltip 없음 | 3 |
| 메뉴: 누를 수 없는 묶음 제목 줄 | 요청 | `menu_item_kind`가 3종(`menu_element.h:11`) | 3 |
| 메뉴: 오른쪽 글이 UIA로 안 나감 | 요청 | `accessibility()`가 `access_key`만 싣는다(`.cpp:139-140`), `AcceleratorKey` 구현 없음 | 3 |
| 메뉴: 폭 상한 없음 | 이미 있음 | `menu_popup_config::width`(`menu_popup.h:16-17`)로 폭을 직접 줄 수 있고 `menu_element::width_for`(`menu_element.h:97`)는 공개라 호출하는 쪽이 `min(측정, 상한)`을 줄 수 있다. 글은 `draw_text_within`으로 줄어든다 | 없음 |
| 메뉴: 구분선이 반픽셀에 걸림 | 요청(결함) | `menu_element.cpp:290-291`, AA 붓 `draw_primitives.cpp:174-180` | 6.1 |
| 메뉴: 접근 키 밑줄을 늘 그음 | 요청 | `ui_interaction.cpp:4717`, 설계 문서 결정 8이 길 c를 대안으로 적음(`menu-bar-design.md:180-186`) | 7.1 |
| 메뉴 막대 항목 강조가 줄 전체 | 요청(낮음) | 항목 칸이 막대 높이(`menu_bar_element.cpp:316`), 바탕이 그 칸 전체(`:79`) | 7.2 |
| 막대 하위 메뉴 popup 놓기 도우미 없음 | 요청 | `menu_popup.h:55`는 최상위만, 데모도 손으로 계산(`examples/demo/shell_menu.cpp:232-267`) | 7.3 |
| 우클릭 메뉴를 UIA로 못 엶 | 요청 | `access_command`에 없음(`accessibility.h:187-208`), `ShowContextMenu` 없음 | 1 |
| 포인터 X1·X2 | 요청 | `pointer_button`에 없음(`ui_events.h:16-22`), `WM_XBUTTON*`·`WM_APPCOMMAND` 처리 없음 | 2.3 |
| 텍스트 입력 꼬리 글·경고 상태 | 요청(낮음) | 오른쪽 부속은 지우기·스핀뿐(`dialog_elements.h:232-`) | 13.2 |
| 진행 막대 한 값 한 색 | 요청(낮음) | `progress_config`(`progress_element.h:6-15`) | 13.3 |
| tab_bar 탭 폭 고정(160) | 틀림 | `tab_bar_config::tab_width`·`min_tab_width`로 설정·축소 가능(`tab_bar_element.h:140-145`). 내용에 맞춘 폭은 없다. 다만 이전 판이 "앱이 쓰는 곳이 없다"고 적은 것은 이제 틀렸다 — 도움말 대화상자와 설정 성격의 대화상자가 탭 막대를 쓴다(`help_dialog.cpp:238`, `rules_dialog.cpp:745`). 폭 고정의 불편은 20.4로 올렸다 | 없음 |
| toast 기본 폭 320 | 틀림 | `toast_stack_config::width`로 설정(`toast_element.h:56`) | 없음 |
| toast 놓는 자리가 네 모서리뿐 | 요청(낮음) | `toast_corner`(`toast_element.h:37-42`) | 13.1 |
| toast 동작 단추 폭 64 고정 | 요청(낮음) | `toast_action_width` 상수(`toast_element.h:61`) | 13.1 |
| 글자 단추 글·글리프 크기 | 요청(낮음) | 상수·스타일 값(`dialog_elements.cpp:264,279-280,864-867`) | 12.1 |
| button_element active가 UIA checked로 안 나감 | 요청 | `button_element.h:34`, `accessibility()` 재정의 없음 | 1 |
| logic thread에서 보낼 UI 명령이 enum뿐 | 요청(부분) | `post_ui_command`는 고정 enum, `app_ui_command`·`capture_request`는 logic에서 직접 게시하는 함수가 없다(`app_host.h:745,753`). "정해진 enum뿐"은 반만 맞다 — 요소 액션이 돌려주는 길로는 앱 정의 명령이 간다 | 11 |
| shortcut_label이 화살표를 "Alt+Left"로 씀 | 이미 있음 | `menu_item_config::shortcut_text`는 호출하는 쪽이 정하는 글이고 `shortcut_label`은 `menu_item_from`의 기본값일 뿐(`commands.h:56,62`). 앱이 이미 직접 쓴다 | 없음 |
| virtual_list 행 hover 바탕 모서리 | 요청(결함) | `virtual_list_element.cpp:185-195` 사각형, 고른 행은 `draw_row_selection` 둥근 모양(`draw_primitives.cpp:571-585`) | 6.2 |
| 항목마다 접근 역할을 못 줌 | 요청 | `row_role`은 목록 전체(`virtual_list_element.h:236`) | 4.5 |
| list_config::reorder가 list_item 행만 | 확인 못 함 | `virtual_list_config`에 `drag`·`accepts_drop`·`drop`과 `drop_target::custom_highlight`가 있으나(`virtual_list_element.h`, `ui_element.h:338-351`) `accepts_drop`은 행 위에 놓는 용도로 문서화돼 있어, 행 사이에 끼워 넣는 순서 바꾸기가 되는지는 `docs/virtual-list-design.md`를 읽어 확인하지 못했다. 1부에 넣지 않음 | 없음 |
| draw_context에서 글 폭을 잴 길이 없음 | 틀림 | `measure_text(text, SkFont)`가 `draw_primitives.h:140`에 공개이고 `make_text_font`는 `text_block.h:65`다. luil 메뉴가 그리기에서 쓴다(`menu_element.cpp:100`) | 없음 |
| 불투명(hit_opaque)이 조상의 끌어 놓기를 가림 | 요청(결함 후보) | `ui_element.cpp:627-654` | 6.3 |
| capture_request 연결 문서 | 이미 있음 | `docs/win32-surface-design.md:64`, `docs/concepts/input-pump.md:26`, 예제 `examples/widgets/controls_section.cpp`. 형식은 무손실 WebP뿐(PNG는 `docs/image-encode-design.md:19`의 다시 인코딩 안내) | 없음 |
| (후보 밖) app inbox 용량 고정 | 의도된 한계 — 1부에서 뺌 | `src/host/app_host.cpp:80` 1024·reject_newest. `app_host.h:788-789`가 "의도된 한계"라 적고 `docs/concepts/input-pump.md:22`가 포화 시 거절과 `app_inbox_statistics()`로 확인하는 것을 정책으로 적는다. 게시 함수가 거절을 반환하는 길도 있다(`app_host.h:724-728`, 이 문서에서는 이유를 끝까지 읽지 못함). 정책을 바꿀 설정이 없다는 사실만 확인했고 요청할 만한 근거는 못 찾았다 | 없음 |

이번(세 번째) 대조에서 더한 후보 10개와 판정이 바뀐 1개는 아래 후보표의 C57~C66과 C33에 있다. 네 번째 대조에서 더한 후보 7개(가 5, 다 2)는 C67~C73이고, 이어 적은 행은 C29·C33·C57·C62다. 다섯 번째 대조(꺼진 단추의 커서 점검)에서 더한 후보 2개(가 2)는 C74·C75다.

### 이번 대조에서 모은 후보 75개 (가·나·다)

판정은 **가**(luil에 정말 없다 → 1부 요청), **나**(luil에 이미 있다 → 앱이 쓰면 됨, 1부에서 뺌), **다**(보고가 틀렸거나 재현되지 않거나 의도다 → 1부에서 뺌)다. 한 후보의 일부만 맞으면 맞는 부분으로 가르고 비고에 적었다. 집계: **가 59, 나 9, 다 7 (합 75)**. 앞 대조의 56개(가 42·나 8·다 6)에 이번 대조의 새 후보 10개(가 9·나 1)를 더하고, 판정이 바뀐 C33(다→가)을 옮기고, 네 번째 대조의 새 후보 7개(가 5·다 2)와 다섯 번째 대조의 새 후보 2개(가 2)를 더한 값이다. 이 집계는 75개 전부이며, 기존 요청과 겹치는 12개("요청(기존)", `가`에 든다; 앞 11개에 C61)를 포함한다. 앞 대조의 새 요청은 겹치는 11개를 뺀 `가` 31개와 기존 요청의 확장분에서 나왔다. 앱이 쓸 수 있는 "나"의 사용법은 scratchpad의 `luil_app_can_use.md`에 따로 있다.

| ID | 후보 | 출처 보고 | 판정 | 근거(luil 기준) | 1부 |
| --- | --- | --- | --- | --- | --- |
| C01 | 마우스 X1·X2(뒤로·앞으로) 없음 | 3차 가 c, 3차 가 review, 3차 가 docs | **가** (요청(기존)) | `pointer_button`에 없음(`include/luil/ui/ui_events.h:16-22`), `src`·`include`에 `WM_XBUTTON*`·`WM_APPCOMMAND` 처리 없음(검색 결과 없음). 앱은 탐색 막대를 만들고도 이 단추를 못 받는다(2.4) | 2.3 |
| C02 | 분할 손잡이에 두 번 누르기 없음 | 3차 가 c | **가** (요청) | 끌기 대상의 뗌은 클릭이 아니다(`src/ui/ui_interaction.cpp:1553-1565`), `split_handle_config`에 `reset` 같은 칸 없음(`split_handle_element.h:41-61`) | 17.2 |
| C03 | 두 번 누르기가 수식 키를 버림 | 3차 가 c | **가** (요청(표현 정정)) | "버린다"는 반만 맞다. 수식 키는 결과 액션의 문맥으로 전달된다(`ui_interaction.cpp:1632-1635`). 빠진 것은 **인식 조건**이다(`:1617-1621`는 수식 키를 안 본다). 그래서 요청을 "두 번 누르기로 세는 조건에 수식 키 구분"으로 좁혔다 | 17.1 |
| C04 | 칸 단위 휠 한 단계에 포인터 자리 없음 | 3차 가 c | **나** (이미 있음) | `scroll_source::step(int steps)`(`ui_element.h:631-636`) 자체에는 자리가 없지만 `interaction_policy::on_wheel(tree, mouse_wheel_event, delta)`가 x·y를 받는다(`ui_interaction.h:318`, `ui_events.h:223-235`). 앱이 이미 이 길을 쓴다 | 없음 |
| C05 | 체크 열이 Space를 소비하고 행마다 상자 유무를 못 고름 | 3차 가 a, 3차 가 b | **가** (요청(부분 정정)) | Space는 `rows.activate`가 비었을 때만 표의 체크가 된다(`table_element.h:137-138`, `.cpp:853-858`)는 점은 보고보다 좁다. 빠진 것은 "상자 없는 행"(`check_state`가 3값, `check_element.h:52-57`)과 "Space는 표가 쓰지 않기"(포인터 쪽 `check.toggle`이 같은 `toggle_check`에 묶임, `table_element.cpp:235`) | 4.9 |
| C06 | F6 영역 순환 없음 | 3차 가 a | **가** (요청) | `key_code::f6`만 있고(`surface_input.cpp:205`) 순환 구성 없음. luil은 탈출 키를 예약하지 않는 규약이라(`docs/teaching-tip-design.md:179`) 켜는 선택으로 요청 | 18 |
| C07 | 경로 막대가 앞부터 접힘, 맞춤으로 담으면 접히지 않음 | 3차 가 c | **가** (요청(기존)) | `breadcrumb_element.cpp:187-196`, `:272-275`, `stack_element.cpp:77,135-136`. 접힌 뒤의 폭을 정적으로 묻는 짝이 없는 것을 8.2에 더했다(`breadcrumb_element.h:69`는 접을 수만 답한다) | 8.1·8.2 |
| C08 | virtual_list에 구분 항목 없음 | 3차 가 a | **가** (요청(확장)) | `virtual_list_item`에 역할·구분 칸 없음(`virtual_list_element.h:23-45`). 행은 목록이 짓고(`virtual_list_element.cpp:903`) 구분을 말하는 칸이 없어, 구분 줄을 `enabled = false` 항목으로 흉내 내면 이름 없는 목록 항목이 남는다는 보고는 읽은 근거로 맞아 보인다 | 4.5 |
| C09 | virtual_list 행 툴팁 없음 | 3차 가 a, b | **가** (요청) | `virtual_list_item`·`virtual_list_config`에 툴팁 칸 없음. 행 안 요소에 달면 C10에 걸린다 | 15.2 |
| C10 | 툴팁이 있으면 요소가 누르기를 잡음 | s2 fix·quick·review, 3차 가 a·b | **가** (요청) | `interactive()`(`ui_element.cpp:265-268`), 누름은 hit 요소의 액션만(`ui_interaction.cpp:4041-4046`), 조상으로 올라가지 않음. `hover_region_target`(`ui_element.h:734-741`)은 툴팁 상자를 못 띄운다 | 15.1 |
| C11 | 표 머리글에 세 상태 체크 상자 없음 | 3차 가 b | **가** (요청(기존)) | `table_header_cell_element`는 글+화살표(`table_element.cpp:497-590`), `build_header` 없음 | 4.4 |
| C12 | 표의 세로 막대 폭 16 고정 | 3차 가 fix | **나** (이미 있음) | `scroll_area_bar_width`가 공개 상수다(`scroll_area_element.h:103`, 표는 `table_element.cpp:1024`에서 씀). 호출하는 쪽이 같은 상수를 빼면 된다. 앱이 이미 쓴다(`artifact_table.cpp:58`, `help_dialog.cpp:394`). 폭을 바꾸자는 요구는 근거를 못 찾아 뺀다 | 없음 |
| C13 | 표 머리 칸·열 경계 손잡이에 UIA 동작 없음 | s2 verify·fix·quick, 3차 가 verify | **가** (요청) | `header_item`은 이름뿐(`table_element.cpp:584`), 손잡이도 이름뿐(`:485`), Invoke는 `button`·`link`·`menu_item`에만(`uia_provider.cpp:135-139`), `access_info`에 정렬 칸 없음(`accessibility.h:130-186`) | 16.3 |
| C14 | 정렬 글리프가 화살표 고정 | 3차 가 verify | **가** (요청(낮음)) | `table_element.cpp:571-574` | 4.7 |
| C15 | sidebar_element에 접근 이름 없음 | 3차 가 a | **가** (요청) | `sidebar_config`는 손잡이 이름만(`sidebar_element.h:49`), 판 자체는 `accessibility()`를 재정의하지 않는다 | 16.2 |
| C16 | text_button의 접근 이름이 보이는 글 | 3차 가 fix | **가** (요청) | `dialog_elements.cpp:389-398` | 16.1 |
| C17 | text_button에 줄임 없음 | 3차 가 fix·review | **나** (이미 있음(부분)) | 좁은 자리에서는 `…`로 줄여 그린다(`dialog_elements.cpp:284`의 `draw_text_within`). 앱이 글 자체를 어림해 잘랐던 까닭은 맞춤 항목이 줄지 않기 때문이고 이는 C19(8.2)에 있다. 유연 항목(`weight > 0`)은 `minimum`·`maximum`을 지키며 좁은 자리에서 줄어든다(`stack_element.h:67-94`, `stack_element.cpp:128-140`). 다만 `maximum`에 글 폭을 넣으려면 글 폭을 미리 알아야 해 앱 쪽 측정이 필요하다 | 8.2(남은 부분) |
| C18 | toast가 한 줄·높이 40 | 3차 가 fix, 3차 나 d1 | **가** (요청(기존 13.1 확장)) | `toast_height`(`toast_element.h:60`), `toast_element.cpp:99` | 13.1 |
| C19 | 맞춤+최대+줄임 칸 없음 | 3차 가 fix | **가** (요청(기존 8.2 확장)) | fit은 `length`·`weight`·`maximum`을 쓰지 않는다(`stack_element.h:88-94`, `.cpp:135-136`) | 8.2 |
| C20 | 배율(DPI)을 바꾸는 길이 없음 | 3차 가 verify | **가** (요청) | `GetDpiForWindow`만(`win32_window.cpp:758,3486,3645`), 재정의 설정 없음 | 22 |
| C21 | 큰 선택의 frame 비용이 선형 | 3차 가 b | **가** (요청) | `build_rows`가 frame마다 모델 전체를 훑음(`virtual_list_element.cpp:1030-1063`), `access_item_probe`의 `std::find`(`:1200`) | 21 |
| C22 | 대화상자 머리에 글리프 칸 없음 | s2 fix·quick·verify·settings·rules, 3차 나 h | **가** (요청) | `dialog_caption_config`(`dialog_elements.h:32-50`) | 20.1 |
| C23 | `tab_item`에 툴팁 칸 없음 | 3차 나 h | **가** (요청) | `tab_bar_element.h:70-83` | 15.3 |
| C24 | 마크다운 링크에 툴팁 없음 | 3차 나 h | **가** (요청(낮음)) | `markdown_link`가 툴팁을 달지 않음(`markdown_element.cpp:236-250`). 보고의 "owner를 받지 못한다"는 근거를 못 찾았다(id에 `this->id().owner`가 들어 있다, `:335`) — 툴팁만 요청 | 15.3 |
| C25 | `access_role`에 status 없음 | 3차 나 h·d1 | **나** (이미 있음) | `label_element`는 `static_text`로 읽히고(`label_element.cpp:105-108`) `set_live_region(access_live::polite)`(`ui_element.h:1279`, `ui_element.cpp:330`)로 알린다. 상태 줄 전용 역할은 `status_bar`가 이미 있다(`accessibility.h` 역할 열거). 앱의 도움말 개수가 이 길을 쓴다 | 없음 |
| C26 | 메뉴 키(VK_APPS) 없음 | 3차 나 h, 3차 가 b | **가** (요청(기존)) | `key_code`에 없음(`ui_events.h:267-`), `src/win32`에 처리 없음 | 1 |
| C27 | 지우기 단추·흘림 막대가 Tab 자리가 아님 | 3차 나 h | **다** (의도) | 지우기·닫기 단추는 "칸 안의 보조 버튼"이라 Tab 자리가 아니다(`dialog_elements.cpp:333-337`의 주석, 탭의 닫기와 같은 판단). 요청하지 않는다 | 없음 |
| C28 | stack에 접근 역할·이름을 못 줌(`add_child` protected) | 3차 나 h | **가** (요청) | `ui_element`에 역할 setter 없음(`ui_element.h` `set_access_name` `:1273`, `set_access_handler` `:1311`뿐) | 16.2 |
| C29 | 정보 막대 동작 단추에 툴팁 없음 | 3차 나 d1 | **가** (요청) | `info_bar_config`(`info_bar_element.h:32-37`), `info_bar_element.cpp:157-158`은 닫기만. (네 번째 대조) 막대 단추를 끈 상태로 세우는 칸은 따로 C67(9.1) | 15.3 |
| C30 | 진행 막대 채움이 `accent` 고정(임계값 경고색) | 3차 나 d1 | **가** (요청(기존)) | `progress_element.h:6-15,23` | 13.3 |
| C31 | toast_corner에 가운데 없음 | 3차 나 d1 | **가** (요청(기존)) | `toast_element.h:37-42` | 13.1 |
| C32 | 메뉴 높이 상한·흘리기 없음 | 3차 나 d2a | **가** (요청) | `menu_config`·`menu_popup_config`에 없음(`menu_element.h:41-55`, `menu_popup.h:9-21`), `field_popup.cpp:66-70`는 둘 다 모자라면 아래에 두고 host가 민다. 같은 근거로 "화면만큼 긴 메뉴가 단추를 덮은" 사건이 설명된다 | 19 |
| C33 | UIA 쓰기가 약 2초 걸림 | 3차 나 d2a, 마지막 확인 verify §7 | **가** (요청(결함 후보, 원인 미확정)) | **앞 판은 다(근거 부족)였으나 이번에 바꿨다.** 마지막 확인이 다중 장면에서 쟀다: 읽기 4~42 ms, `Toggle()` 한 번 2017·2011·2008 ms(고정). provider는 비동기로 게시하고 바로 돌아오는 것으로 읽혀(`uia_provider.cpp:1028-1066`, `window_surface.cpp:242-251`) 원인은 못 찾았다 — luil 예제로는 재지 못했고 클라이언트 쪽일 수 있다. 그래서 "조사 요청"으로만 올렸고 기준에 "예제에서 재 보고 수십 ms면 닫는다"를 넣었다. (네 번째 대조) 마지막 확인 2(`s3o_check\verify_2.md`)에서도 닫기 Invoke 뒤 약 2초에야 초점이 읽혔다(쓰기 지연과 구분하지 못함, 새 측정이 아니라 같은 증상) | 6.5 |
| C34 | 메뉴 막대·명령 찾기로 연 대화상자의 연 자리를 모름 | 3차 나 d2b | **가** (요청(원인 정정)) | 보고는 "luil이 초점을 막대로 옮긴다"고 적었으나 틀렸다 — 막대는 키보드 초점을 옮기지 않는다(`docs/menu-bar-design.md:114`). 진짜 빠진 것은 액션 문맥에 초점이 없는 것이다(`ui_element.h:103-117`, `menu_message_factory` `menu_element.h:39`) | 2.5 |
| C35 | `check_element`가 보이는 글을 이름보다 먼저 읽음 | 3차 나 d2b | **가** (요청) | `check_element.cpp:286` | 16.1 |
| C36 | 대화상자 머리 닫기의 접근 이름이 툴팁 | 3차 나 d2b | **가** (요청) | `dialog_elements.cpp:118`, `dialog_elements.h:43` | 16.1 |
| C37 | 모달 뒤 요소가 UIA에 IsEnabled=True로 읽힘 | 3차 나 d2b | **다** (뺌(확인 못 함)) | luil은 가둠 뒤 요소의 실행을 거절한다(`access_reachable`, `uia_provider.cpp:1044,1516,1549,2077`). 속성 읽기가 어떻게 나오는지는 소스로 확인하지 못했다. 이전부터 있던 것이라 요청하지 않는다 | 없음 |
| C38 | 표 본문 List가 Selection 패턴을 냄(앱이 끌 수 없음) | 3차 나 d2b | **다** (의도) | list 역할의 기본이다(`virtual_list`가 선택 container). 보고도 의도라 적었다 | 없음 |
| C39 | 선택 묶음 칸 안쪽 여백이 14 고정 | s2 docs·fix·rules | **가** (요청(낮음)) | `choice_segment_padding`(`choice_group_element.h:70`, `.cpp:152,179`) | 20.3 |
| C40 | 선택 묶음 칸별 비활성, 라디오 비활성 그리기 | s2 docs·fix | **가** (요청(기존)) | `choice_group_element.h:31-36`, `.cpp:50-75` | 5 |
| C41 | 라벨·한 줄 입력에 글꼴 종류(코드 글꼴) 없음 | s2 docs·rules | **가** (요청) | `label_config`·`text_input_config`에 없음, `text_area_config`에만 `text_face`(`text_area_element.h:90,115`) | 20.2 |
| C42 | `measure_context`가 UI 글꼴로만 잼 | s2 quick·rules | **가** (요청) | `ui_element.h:768-775` | 20.2 |
| C43 | 초점이 있으면 자리표시 글을 안 그림 | s2 fix·quick | **다** (의도) | `text_area_config`가 "비어 있고 초점이 없을 때만"이라 적었고(`text_area_element.h:94`), 한 줄 칸도 같다(`dialog_elements.cpp:712`). 요청하지 않는다 | 없음 |
| C44 | 드롭다운 접근 이름이 placeholder | s2 fix·review·settings | **가** (요청) | `dropdown_element.cpp:101-104` | 16.1 |
| C45 | 한 줄 칸이 Enter를 소비하지 않음(앱이 key handler로 우회) | s2 fix·review | **나** (이미 있음) | Enter는 칸이 쓰지 않으면 초점에서 root 쪽 `key_handler`로 흐르고 마지막에 기본 단추다(`docs/enter-default-design.md`의 "Enter 처리 순서" 4·6). `text_input_config::submit`은 Android 확정 단추 전용이다(`dialog_elements.h:258-261`) | 없음 |
| C46 | 탭 폭 고정, 배지가 오른쪽 끝에 붙음 | s2 fix·verify·rules | **가** (요청(낮음)) | `tab_bar_config::tab_width`(`tab_bar_element.h:140`), `tab_bar_element.cpp:746-757` | 20.4 |
| C47 | list_element의 고른 줄 글리프 색·줄 끝 배지 칸 없음 | s2 settings | **나** (이미 있음) | `list_item`은 고정이지만(`list_element.h:22-35`) 줄 안을 직접 짓는 `virtual_list_config::build_row`가 있다(`virtual_list_element.h:56,142`). 앱의 설정 범주 목록이 겹친 배지로 메우고 있어(`settings_dialog.cpp:614-649`) 바꿀 수 있다 | 없음 |
| C48 | toast 동작 단추를 끈 모양 | s2 fix | **나** (이미 있음) | 라벨과 액션이 모두 있어야 단추를 짓는다(`toast_element.h:24-26`). 비우면 단추가 없다. 단추 툴팁은 C29와 같이 15.3 | 15.3(툴팁만) |
| C49 | 선택 묶음 칸 id가 owner 없이 값 그대로 | s2 settings | **가** (요청(결함 후보)) | `choice_group_element.cpp:28,99` | 6.4 |
| C50 | panel_element가 바탕 없으면 표면색 | s2 rules | **나** (이미 있음) | `panel_config::background` 선택자로 색을 정한다(`panel_element.cpp:37`). 투명이 필요하면 알파 0 선택자(읽은 추정, 그려 보지 않았다) | 없음 |
| C51 | 표 열에 남는 폭 채우기가 없음 | s2 rules, 3차 가 fix | **가** (요청) | `table_column`(`table_element.h:34-46`) | 4.6 |
| C52 | 표 트리 열의 직접 지은 칸이 여백만큼 왼쪽 | 3차 가 a | **가** (요청(낮음)) | `table_element.cpp:107-113`, `:293-306`, `:326-331` | 4.8 |
| C53 | 초점 컨트롤의 실행이 기본 단추보다 앞섬 | s2 quick | **다** (의도) | `docs/enter-default-design.md` "Enter 처리 순서" 2. 요청하지 않는다 | 없음 |
| C54 | 분할 손잡이 키 한 칸이 8 px 상수 | 3차 가 review | **가** (요청(낮음)) | `split_handle_element.h:38-39` | 17.3 |
| C55 | 우클릭 메뉴를 UIA로 못 엶 | 3차 가 b, s2 verify | **가** (요청(기존)) | `access_command`에 없음(`accessibility.h:187-208`), `ShowContextMenu` 없음 | 1 |
| C56 | 좁은 열의 여백·가운데 정렬 부재(열을 일부러 넓혀야 함) | 기존 문서 2.4 | **가** (요청(기존)) | `table_cell_padding` 상수(`table_element.h:85`), `column_align`에 start·end뿐(`:28-32`) | 4.3 |
| C57 | Shift+F10이 초점 조상에서만 right_click을 찾음(한 요소 안 칸이 여럿이면 닿지 않음) | 3차 가 fix_b, 3차 나 review_1 F6 | **가** (요청(근거 확장)) | review_1은 "luil을 고칠 일은 아니다"라고 적었으나 부분만 맞다. 앱이 컨테이너에 `right_click`을 거는 길은 있다(앱은 그렇게 했다). 그러나 길은 `ui_tree::ancestry_of`의 root~대상 경로뿐이고(`src/ui/ui_tree.cpp:336-344`) Shift+F10이 거기서만 찾는다(`ui_interaction.cpp:3631-3642`). 더 중요한 것: luil 자신의 가상 목록이 `right_click`을 **행에만** 달고(`virtual_list_element.cpp:941-943`) 키보드 초점은 목록에 있어(`:108`, `:521`) `virtual_list_config::context_menu`가 Shift+F10으로 닿지 않는 것으로 읽힌다(실행 미확인). 이 앱 표 본문도 같은 길이었고 앱 쪽 시험이 재현했다(네 번째 대조: 고침 3의 시험, 고치기 전 실패 4건, 커밋 76d4056; 2.4) | 2.6 |
| C58 | 이름 있는 요소의 자식을 접근 tree에서 숨길 길이 없음 | 3차 가 fix_b | **가** (요청) | 보고의 줄 번호(약 150)는 틀렸고 실제는 `src/ui/accessibility.cpp:18-31`(역할 `none` 구조만 접음), 좌표 질의 `:37-52`. UIA의 컨트롤·콘텐츠 뷰 속성도 늘 참이다(`uia_provider.cpp:1331-1334`). `access_info`에 칸 없음(`accessibility.h:130-186`) | 16.4 |
| C59 | 화면 밖 래스터가 공개 API에 없음 | 마지막 확인 verify E·fix_b | **가** (요청, 보고의 범위를 좁힘) | 보고의 "비공개 헤더 `src/app/frame_state.h:142`"는 경로가 틀렸다 — 실제는 `src/host/frame_state.h:142`. 또 tree 그리기 자체는 공개 길이 있다: `draw_context`(`ui_element.h:857`)+`tree.draw`, 시험 도우미 `tests/raster_probe.cpp`가 공개 헤더만 쓴다. 없는 것은 창과 같은 글꼴 해석(`src/host/font_registry.h:68-69,78` 비공개)·팝업/막 층을 포함한 frame 한 장 그리기·리소스 없는 아이콘 글꼴(`fonts.h:19-20`)이다 | 23 |
| C60 | 한글 등 대체 글꼴을 앱이 정할 수 없음 | 마지막 확인 verify D | **가** (요청(낮음)) | `set_ui_typeface_families`는 처음 찾은 가족 하나(`font_registry.cpp:283-312`, `fonts.h:25-28`), 대체는 시스템이 고름(`font_registry.cpp:573-612`). 공개 `set_font_fallback`(`draw_primitives.h:70-72`)은 플랫폼 소유라 창이 덮고 거둔다(`win32_window.cpp:408,438`) | 24 |
| C61 | 입력 칸의 글꼴이 `text_face::ui`로 고정 | 마지막 확인 verify D | **가** (요청(기존), 보고 부분 정정) | 보고의 `text_area_element.h:115`는 설정 가능한 `text_area_config::face`다(`:90`의 `enum class text_face { ui, code }`) — 여러 줄 칸은 고를 수 있다. 한 줄 입력(`text_input_config`)과 라벨(`label_config`)에는 칸이 없다. 앞 판의 20.2와 같다 | 20.2 |
| C62 | 라이트 입력 칸 테두리 대비가 약함 | 마지막 확인 verify F8, fix_b | **가** (요청(낮음, 기본값)) | 팔레트는 앱이 덮을 수 있다(`ui_frame::style`, `app_host.h:497`; `ui_style::light`, `ui_style.h:191-192`)는 점에서 보고의 "luil 팔레트 문제"는 반만 맞다. 그래도 내장 값 `#1f1f1f59`(`assets/style.json:47-48`)는 흰 표면 위 약 2.1:1(채움 `#1f1f1f14` 위 약 2.1~2.5:1)로 3:1에 못 미친다(계산, 픽셀 측정 아님). 다크 `#ffffff59`는 `#2d2d30` 위 약 3.0:1이다. (네 번째 대조) 앱은 알파만 0x59→0x80으로 덮었고(f4f9b71) 그려진 대비는 배율 1·1.5에서 1.69·2.30이라 그리기 쪽 원인이 따로 있다(C71, 6.6) | 12.6 |
| C63 | 글자 단추의 줄임이 끝뿐 | 3차 가 fix_b | **가** (요청(낮음)) | `text_button_config`에 줄임 칸 없음(`dialog_elements.h:103-151`), 그리기는 `draw_text_within`(`dialog_elements.cpp:284`)이 끝 줄임으로 고정. `text_elide`는 라벨·표·`text_block_style`에만 있다(`label_element.h:39`, `table_element.h:50`, `text_block.h:74`). 가운데·앞 줄임 함수는 공개(`draw_primitives.h:148,152`). 앞 판 C17("나", 단추는 끝을 `…`로 줄여 그림)의 "남은 부분"을 구체로 올린 것이다 | 12.5 |
| C64 | 컨트롤이 받는 키를 되물을 길이 없음(단축키 안내를 손으로 적음) | 3차 나 review_1 F13 | **가** (요청(낮음)) | `include/luil`에 키 안내 질의가 없다(검색 결과 없음). 명령 단축키만 `effective_shortcuts`로 열거(`docs/keyboard-shortcut-design.md:40`). 가상 목록의 키는 `virtual_list_element.cpp:538-600`에만 있다. review_1은 "luil을 고칠 일은 아니다"가 아니라 "손으로 적어야 한다"고만 적었다 | 25 |
| C65 | 대화상자를 닫은 뒤 초점이 돌아갈 자리가 하나뿐 | 3차 나 review_2 C(의심), 마지막 확인 verify F2 | **가** (요청) | `modal_host_config::focus_return`은 id 하나(`modal_host_element.h:64`), 받을 수 없으면 초점 없음(`ui_interaction.cpp:4705-4712`). 시트·안내 팁·메시지 상자도 같다(`sheet_host_element.cpp:278`, `teaching_tip_element.cpp:578`, `message_box.h:73-74`). 보고들은 앱 쪽 고침(닫는 길 둘의 전환 검사)을 말했으나 luil 쪽 빈자리도 있다 | 26 |
| C66 | 우클릭 메뉴 같은 팝업은 자기 창이라 화면 캡처가 따로 | 마지막 확인 verify 8절 | **나** (이미 있음) | 팝업을 UIA로 열 수 없다는 부분은 C55(요청 1)와 같다. 캡처는 `capture_request::surface`가 "보조 창·popup은 자기 id를 준다"(`ui_events.h:783-790`)로 팝업을 직접 찍고 창이 가려졌거나 다른 desktop에 있어도 같은 그림이다. 앱은 이 길을 쓰지 않았다 | 없음 |
| C67 | 정보 막대 동작 단추를 꺼진 상태로 세울 칸이 없음 | 고침 3 fix_e, 고침 4 fix_g, 검토 b, 마지막 확인 2 | **가** (요청(낮음)) | `info_bar_config`(`info_bar_element.h:19-42`)에 활성 칸이 없고 단추는 글 하나로 지어진다(`info_bar_element.cpp:43,146`). 꺼진 요소의 툴팁은 요소 수준에서 선다(`ui_element.cpp:265-267`, `accessibility.cpp:122-124`). 툴팁 칸은 C29(15.3)와 짝이다. toast는 C48대로 "글을 비워 없앤다"를 그대로 두고 막대만 올린다(단추를 없애면 막대의 배치가 바뀌고 까닭을 말할 수 없다는 쓰임이 막대에서만 나왔다) | 9.1 |
| C68 | 표가 세울 막대를 배치 전에 물을 길이 없음 | 고침 4 fix_g B1, 검토 b | **가** (요청(낮음)) | 막대 결정이 `arrange` 안이다(`table_element.cpp:1018-1035`). 공개된 것은 조각뿐이다: `table_content_width`(`table_element.h:186`), `scroll_area_bar_width`(`scroll_area_element.h:103`). 앞 판 C12(나)는 막대 폭 상수만 다뤘고 이번은 두 막대의 상호작용을 한곳에서 물을 길이다 | 4.10 |
| C69 | 초점을 쥔 요소가 사라지면 초점만 거둠 | 고침 4 fix_g, 검토 b B3 | **가** (요청(선택 기능)) | `update_focus`가 사라진·꺼진·가려진 요소의 초점을 거둔다(`ui_interaction.cpp:4640-4646`, `set_tree` 주석 `:174-176`). 되돌리는 길은 가둠의 `focus_return`뿐이다(`:4705-4712`). 검토 b는 "설계상 그렇고 결함으로 보지 않는다"고 적었고 맞다. 그래서 결함이 아니라 `clear`를 기본으로 두는 선택 기능으로 올렸다 | 26.1 |
| C70 | 창 없는 프로세스의 한글 글 폭이 창보다 좁음 | 고침 4 fix_g | **가** (요청) | 해석기 등록이 창 안(`win32_window.cpp:408,438`)이고 해석기 형식도 창 파일 안 비공개다(`:3911,3929`). 헤더가 "test가 이 경로다"라고 적는다(`draw_primitives.h:70-72`). 보고의 경로 `src/text/font_registry.cpp`·`src/render/draw_primitives.cpp`는 틀렸고 실제는 `src/host/font_registry.cpp:573-612`, `src/ui/draw_primitives.cpp:103-124`다. **보고의 원인과 다르게 읽었다.** 보고는 "글꼴 관리자가 대체를 주지 않는다"고 적었으나 대체를 고르는 등록부 함수는 창과 무관하게 있고, 빠진 것은 그것을 그리기·측정에 끼우는 해석기의 등록이다(두 길 모두 `installed_fallback`을 읽는다: `draw_primitives.cpp:196`, `:256-260`). 앱 시험 가운데 `snapshot_tests.cpp:202`는 비공개 헤더로 해석기를 끼우고 `states_tests.cpp`는 끼우지 않는다. 한글이 좁게 재진다는 것은 관찰이고 두 구성을 나란히 재지는 않았다 | 23.1 |
| C71 | 입력 칸 1px 테가 가장자리 위에 그어져 번짐 | 고침 4 fix_f·fix_g, 마지막 확인 2 발견 2 | **가** (요청(결함 후보, 그려진 픽셀 측정)) | 입력 계열 다섯 요소가 상자와 같은 사각형에 stroke를 긋는다(`dialog_elements.cpp:688-691` 외 넷). 정보 막대·panel은 반 픽셀 오므린다(`info_bar_element.cpp:222-225`, `panel_element.cpp:64-68`). 보고가 든 `dialog_elements.cpp:688-690`은 맞고 같은 문제가 다섯 곳이며 toast·group·tooltip도 같다는 점을 더했다. 그려진 픽셀 측정은 호출하는 쪽 시험의 래스터(`fix_f.md` 2절의 표)이고 실제 화면 캡처나 luil raster로 재현하지 않았다 | 6.6 |
| C72 | 흘리는 창에 자체 상태가 없어 앱이 흘림 자리를 든다 | 고침 4 fix_f | **다** (의도) | `scroll_area_config::scroll_offset`은 앱 상태다(`scroll_area_element.h:51-60`). 불변 tree의 설계이고 흘림 변화는 메시지 하나로 받는다. 카드 안 작은 흘림마다 상태 칸이 드는 불편은 있으나 빈자리나 결함이 아니다 | 없음 |
| C73 | 입력 칸 테두리만 따로 덮는 칸이 없음 | 고침 4 fix_f | **다** (보고가 반만 맞음) | `input_border`를 읽는 luil 요소는 입력 칸 다섯뿐이다(`calendar_element.cpp:513`, `color_picker_element.cpp:755`, `dialog_elements.cpp:688`, `dropdown_element.cpp:69`, `text_area_element.cpp:893`; `src`·`include` 검색). 앱이 직접 그리는 입력 칸 아닌 테가 같은 슬롯을 읽어 옛 색으로 되돌려야 했던 것은 앱 쪽 선택이다(`quiet_border`). 내장 기본값 요청은 12.6 | 12.6 |
| C74 | 꺼진 요소가 손 모양 커서를 남김 | 커서 점검 | **가** (요청(결함 후보, 앱 시험으로 재현)) | `cursor_at`이 `enabled()`를 보지 않는다(`ui_element.cpp:756-778`). hit test와 `interactive()`도 보지 않는다(`:571-594`, `:265-280`). 막대 단추는 지을 때 손 모양이다(`info_bar_element.cpp:148,160`). luil 자신도 꺼진 채 손 모양을 건다(`menu_element.cpp:36,44`, `split_button_element.cpp:148,154,183,185`). 꺼진 상태를 커서에 반영하는 곳은 찾지 못했다 — 달력의 고를 수 없는 날(`calendar_element.cpp:316-318`)과 경로 막대의 지금 자리(`breadcrumb_element.cpp:143-145`)는 지을 때 거르는 것이고, `cursor_at`을 재정의하는 글 속 링크(`text_link_element.cpp:75-81`)도 `enabled()`는 보지 않는다. 앱 시험으로 재현했다: 고치기 전 Debug에서 꺼진 X·[다시 읽기] 가운데의 `ui_tree::cursor_at`이 화살표가 아니어서 단언 4건이 실패했다(`tests/states_tests.cpp:1750` 1건, `:3510` 스캔·판정·멈춘 스캔 대기 3건, 시험 줄은 `0361526` 기준 — 시험 325개 중 2개 실패, 단언 4건 실패). 같은 자리의 hit가 그 단추라는 단언과 켜진 단추가 손 모양이라는 단언은 통과했다. 뒤 앱 전체 훑기(`a62046e`)에서 앱 도우미와 직접 지은 luil 요소는 앱이 고쳤다. 묶음째 끈 선택 묶음의 칸(`choice_group_element.cpp:37,107`, 묶음의 `set_enabled`는 묶음 자신만 꺼 칸은 켜진 채)은 luil 쪽 사실로 남지만, 앱은 그 칸에 `children()`으로 닿아 칸까지 끄고 화살표로 둔다(`e4e1f4f`; 고치기 전 Debug에서 꺼진 적용 범위 칸 가운데의 커서가 화살표가 아니고 칸이 켜져 있어 시험 326개 중 2개 실패, 단언 12건 실패. hit가 그 칸이라는 단언과 켜진 묶음의 칸이 손 모양이라는 단언은 통과했다). 앱이 닿지 못해 손 모양으로 남는 것은 luil이 popup 안에 짓는 꺼진 메뉴 항목(`menu_element.cpp:36,44`)이다(2.4 "(다섯 번째)" 행) | 6.7 |
| C75 | 정보 막대 닫기 단추를 꺼진 상태로 세울 칸이 없음 | 커서 점검 | **가** (요청(낮음)) | `info_bar_config`에 닫기 활성 칸이 없다(`info_bar_element.h:19-42`). `close_tooltip`이 툴팁이자 접근 이름이다(`:36-37`, `info_bar_element.cpp:154-163`). 닫기 자리는 `has_close`일 때만 잡는다(`:99,110-111`). C67(9.1)의 닫기 단추 판이고, 이름 칸은 16.1의 `close_access_name`과 짝이다 | 9.2 |

`가` 가운데 앞 판의 요청과 이어지는 것(C01·C07·C11·C18·C19·C26·C30·C31·C40·C55·C56, 이번 C61)은 새 요청이 아니라 기존 요청의 근거를 더하거나 소항목을 넓힌 것이다. 새 요청 번호(15~22)와 새 소항목(2.5·4.4 예시·4.5 구분 줄·4.6~4.9·6.4·8.2 확장·13.1 줄 수·17·20)이 나머지 `가`를 받는다.

**뺀 것 정리.**
- 나(9): C04 휠 자리, C12 막대 폭, C17 글자 단추 줄임(부분), C25 status, C45 Enter, C47 목록 줄 내용, C48 알림 단추, C50 panel 바탕, 이번 C66 팝업 캡처.
- 다(7): C27 Tab 자리, C37 모달 뒤 IsEnabled, C38 Selection 패턴, C43 자리표시 글, C53 Enter 순서, 네 번째 대조의 C72 흘림 자리, C73 입력 칸 테두리만 덮는 칸. (C33 UIA 쓰기 2초는 세 번째 대조에서 가로 올렸다.)
- 이번 대조에서 앞 후보와 **겹쳐 새 행으로 세지 않은 것**: 3차 나 review_2의 "메뉴 높이 상한"(=C32), "메뉴 막대로 연 대화상자의 연 자리"(=C34), 마지막 확인의 "우클릭 메뉴를 UIA로 못 엶"(=C55)과 3차 나 feat_scan의 "행 툴팁을 달 수 없음"(=C09·C10; 쓰임으로 "행이 아직 계산 중이라는 안내"를 15.2에 더할 수 있으나 1부는 고정이라 더하지 않았다). review_2가 C34의 근거로 든 `ui_interaction.cpp:297-311`은 열기 전후 초점을 세는 주석일 뿐 연 자리를 알려 주는 코드가 아니라 근거로 쓰지 않았다.
- 보고 내용이 틀린 점(요청은 남기고 표현만 고친 것): C03(수식 키는 문맥으로 전달된다), C05(Space는 `rows.activate`가 비었을 때만), C24(owner 근거 없음), C34(막대가 초점을 옮긴다는 원인이 틀림), 이번 C57(고칠 일이 아니라는 말은 부분만 맞음), C58(줄 번호), C59(경로와 "공개 API가 아예 없다"는 범위), C61(입력 칸 `face`는 설정 가능).

### 이전 판 문서의 요청 1~9가 어디로 갔는가

| 이전 | 지금 |
| --- | --- |
| 요청 1(caption) | 요청 14, 중요도를 낮춤(v0.2 앱 caption은 앱 단추 없이 아이콘·제목만 쓴다) |
| 요청 2·3·4 | 요청 4.1·4.2·4.3 |
| 요청 5(check 상자) | 요청 12.2 |
| 요청 6(지금 자리 칩) | 요청 8.4 |
| 요청 7(info bar) | 요청 9 |
| 요청 8(choice_group) | 요청 5 |
| 요청 9(글자 회색조) | 요청 10 |
| 이전 앱 1·3·4·5 | 아래 2.3 "luil에 이미 있음" |
| 이전 앱 2(`>` 구분자) | 해소. v0.2 앱은 루트 조각을 따로 세우고(`root_crumb_element`) 나머지만 luil 막대로 그린다 |

## 2.3 luil에 이미 있음 — 앱이 쓰면 됨

- **경로 막대의 접힌 조각 메뉴.** `breadcrumb_config::open_collapsed`(`breadcrumb_element.h:33`)와 `collapsed_label`. 앱은 이미 쓰고 있다(`src/presentation/views/main_view.cpp`의 `make_path_bar`, `crumbs.open_collapsed`). 접는 방향(앞부터)과 지금 자리가 누를 수 없는 것은 설계 의도다.
- **경로 막대의 `>`.** 조각 사이 꺾쇠는 luil이 이미 긋는다(`breadcrumb_element.cpp:81-85,255-262`). 아래 단계가 없는 조각 사이는 누를 수 없는 흐린 꺾쇠, `has_children`이고 `open_children`이 있으면 꺾쇠 단추다.
- **caption 제목 시작 위치.** 시안의 제목 시작(36px)과 luil 기본(46px = 슬롯 40 + 간격 6)의 차이는 `caption_config::metrics`로 조정한다(`application_icon_slot_width = 36`, `title_icon_gap = 0` — 아이콘이 슬롯 가운데라 시안과 2px 차이). `application_icon_slot_width`는 시스템 메뉴 칸의 판정 폭이기도 하다(`src/win32/window_mode.cpp:56`). 정확히 맞추려면 `application_icon = 0`, `title_left_padding = 36`으로 두고 caption 위에 `glyph_element`를 겹친다. 현재 앱(`app_caption.cpp`)은 어느 쪽도 하지 않았다.
- **caption 안의 임의 요소.** `ui_element::set_caption_client(true)`(`ui_element.h:1328`)와 `docs/caption-button-design.md:76-91`.
- **확인 대화상자의 기본 단추를 채우지 않기.** `text_button_config::fill`·`label_color` 선택자(`dialog_elements.h:150-151` 부근)로 보통 단추 색을 덮는다. 대가는 hover·눌림에도 그 색 그대로이고 Enter 대상 표시가 키보드 초점 테뿐이라는 것(문서화됨). 현재 앱은 `default_button`을 그대로 쓴다(`view_parts.cpp`의 `default_button`).
- **글자 회색조의 임시 길.** `set_text_render_quality(grayscale)`는 있으나 창 생성·`WM_SETTINGCHANGE`마다 덮인다. 앱은 지금 이 함수를 부르지 않는다. 요청 10이 반영되기 전까지는 frame마다 부르는 길뿐이다.
- **메뉴 폭 상한.** 위 표 참조. `menu_popup_config::width`에 `min(menu_element::width_for(...), 상한)`을 준다.
- **`shortcut_text` 직접 쓰기.** 화살표를 "Alt+←"로 쓰려면 호출하는 쪽이 글을 정한다. 앱이 이미 한다(`commands.cpp`의 `command_spec` 주석과 단축키 글).
- **tab 폭.** `tab_bar_config::tab_width`·`min_tab_width`. 토스트 폭 `toast_stack_config::width`.
- **그리기에서 글 폭.** `luil::measure_text(std::u8string_view, const SkFont&)`와 `luil::make_text_font(draw_context, text_font)`. 앱의 커스텀 요소가 이미 쓴다(`src/presentation/ui/treemap_element.cpp:98-99,332`에서 `make_text_font`·`measure_text`를 호출함을 확인).
- **화면 캡처.** `capture_request`는 요소 액션이 돌려주는 길로 이미 연결돼 있다. 문서 위치는 위 표.
- **우클릭 메뉴의 키보드 길.** Shift+F10은 이미 `right_click` 액션을 낸다(`ui_interaction.cpp:3627-3643`). 없는 것은 UIA와 Apps 키(요청 1)와, 초점 요소 안 칸을 겨냥하는 길(요청 2.6).
- **(이번 대조에서 더함) 입력 칸 테두리 색을 앱이 정하는 길.** `ui_frame::style`(`app_host.h:497`)의 `ui_style::light`·`dark`(`ui_style.h:191-192`). 내장 값의 대비는 12.6.
- **(이번) 팝업·보조 창 캡처.** `capture_request::surface`(`ui_events.h:783-790`)가 팝업 id를 받는다. 형식은 WebP뿐이라 PNG는 `encode_png`(`image_encode.h:30`)로 다시 인코딩한다.
- **(이번) 가운데·앞 줄임 함수.** `elide_text_middle`·`elide_text_start`(`draw_primitives.h:148,152`). 직접 그리는 요소는 쓸 수 있다(글자 단추는 12.5).
- **(이번) 입력 칸·직접 그리는 글의 글꼴.** 여러 줄 칸은 `text_area_config::face`(`text_area_element.h:90,115`), 직접 그리는 글은 `text_font::typeface`(`text_block.h:42-53`)와 `make_text_font`(`text_block.h:65`). 한 줄 입력·라벨은 20.2.
- **(이번) 리소스 없는 아이콘 글꼴.** `load_typeface_file`(`fonts.h:17`)로 `assets/codicons/codicon.ttf`를 읽는다. `load_codicon_typeface`는 실행 파일 리소스가 필요하다(23).
- **(이번) 요소 트리 그리기.** `draw_context`(`ui_element.h:857`)를 채워 `tree.draw`를 부르는 길이 공개돼 있다(23의 첫 걸음).
- **(네 번째) 꺼진 요소의 툴팁.** 툴팁이 있으면 꺼진 요소도 포인터를 받아 툴팁이 서고(`ui_element::interactive`, `ui_element.cpp:265-267`) 그 글이 접근 도움말이 된다(`accessibility.cpp:122-124`). 막대 안에서 지어지는 단추에 닿을 설정 칸이 없는 것이 9.1이다.

- **(이번 대조에서 더함)** 위 "나" 8건은 `luil_app_can_use.md`에 쓰는 법과 걷어낼 앱 우회를 따로 적었다: 휠 포인터 자리(`on_wheel`), 표 막대 폭(`scroll_area_bar_width`), 글자 단추의 말줄임(좁은 슬롯), 상태 글(`label_element`+`set_live_region`), 한 줄 칸의 Enter(`key_handler`·기본 단추), 목록 줄 안(`build_row`), 알림 단추 끄기(라벨 비우기), panel 바탕(`background` 선택자).

## 2.4 앱 쪽 우회와 앱 파일:줄

앱 이름은 Workspace Cleaner(`wsc`)다. 경로는 `S:\Lusain\workspace-cleaner\src\presentation` 아래이고 줄 번호는 앱 HEAD `ad665db` 기준이다. 뒤에 더한 행은 표시로 가른다: "(이번 판)"은 `7228724`, "(이번 판 2)"는 `93e5de6`, "(다섯 번째)"는 `a62046e` 기준이고, 행에 HEAD를 따로 적었으면 그것이 앞선다. 9.1 행의 줄 번호는 다섯 번째 대조에서 `a62046e` 기준으로 고쳤다. 여섯 번째 대조(luil `7695e7d`, 2.7)에서 행의 둘째 칸(앱 쪽 우회·현황) 끝에 덧붙인 표시는 셋이다: "(걷음, <커밋>)"은 그 커밋에서 우회를 걷은 것(무엇을 걷었는지는 바로 뒤 문장), "(바뀜, <커밋>)"은 우회가 새 luil 길로 바뀐 것, "(여섯 번째)"는 현황만 덧붙인 것이다. 덧붙인 글의 앱 파일:줄은 `0361526` 기준이다(`b0885b2`에서 적었고, 뒤 커밋 `ce3efb9`·`581a7b1`이 줄을 밀어 어긋난 것은 `aed7b40`·`0361526`에서 옮겼다). 앞 대조 행 몇 곳의 `tests/states_tests.cpp` 인용도 `0361526` 줄로 옮겼고(`aed7b40`과 그 뒤 검토 고침), 그 행에 시험 줄의 기준을 따로 적었다. `0361526` 뒤 커밋이 민 줄은 옮기지 않았다. 덧붙이지 않은 행은 이번에 다시 확인하지 않았다(우회가 남았는지와 줄 번호 모두). 그 요청이 luil에 들어왔는지와 앱이 아직 쓰지 않는 까닭은 2.7 표에 있다.

| 요청 | 앱 쪽 우회·현황 | 앱 파일(심볼) |
| --- | --- | --- |
| 1 아이콘 토글 상태 | 도구 단추를 `luil::button_element` 대신 직접 그린다. 같은 모양으로 그리고 `checked`를 접근 정보에 싣는다(UIA Toggle) | `views/view_parts.cpp:366-411`(`tool_button`의 생성자·`draw`·`accessibility`), 쓰임 `views/artifact_table.cpp:632-645`, `views/main_view.cpp:480` |
| 1 컨텍스트 메뉴 | 마우스 우클릭과 Shift+F10뿐이다. UIA로 열 수 없어 화면 확인에서는 코드와 테스트로만 봤다. 도움말이 적던 "메뉴 키"는 luil에 키가 없어 뺐다 (걷음, `e8aaa2c`) luil `7695e7d`부터 메뉴 키가 Shift+F10과 같은 키보드 메뉴로 가므로(`key_code::context_menu`) 도움말의 우클릭 메뉴 줄을 "Shift+F10 또는 메뉴 키"로 되돌렸다. 메뉴 키와 보조 기술의 ShowContextMenu가 표·크기 지도·경로 막대 루트에서 같은 메뉴를 여는지 시험이 본다(`tests/access_tests.cpp:1676` 부근). (앱 확인) 뒤에 실제 앱에서 `IUIAutomationElement3::ShowContextMenu`로 표 행 메뉴를 열어 보았다(2.7의 2.6 행). | `views/node_menu.cpp`, `views/artifact_table.cpp:772`(`body.context_menu`), `views/help_dialog.cpp`(단축키 표) |
| 2.1 Enter와 Space | 표 본문에 `activate`를 두지 않는다. 두면 표가 두 키를 삼켜 한 메시지가 된다. Space(체크)와 Enter(확대)는 명령 표의 단축키로 갈린다 | `views/artifact_table.cpp:769-771` |
| 2.3 X1·X2 | 뒤로·앞으로 단추와 Alt+←·→는 만들었지만 마우스 X1·X2는 받을 길이 없어 만들지 못했다 (바뀜, `46b876d`) 마우스 X1·X2(`ui_trigger::back_click`·`forward_click`)가 들어와, 작업 영역 틀과 메뉴 막대 줄에 두 액션을 달아 뒤로·앞으로 명령을 낸다(`views/view_parts.cpp`의 `set_side_button_commands`). 키보드의 브라우저 뒤로·앞으로 키는 이름 없이 플랫폼 대역 값으로만 정책에 오고 `back_click`·`forward_click`으로 가지 않는다(1부 2.3). | `views/main_view.cpp:480`(`navigate-back`) |
| 2.4 칸별 hover·tooltip | 크기 지도 칸마다 `tile_element`를 만든다. tooltip·hover·누름·머무름·접근성 항목을 칸 요소가 맡는다 (여섯 번째) `ui_element::set_regions`·`region_at`이 들어왔으나 보조 기술의 칸 항목이 없어 칸 요소를 그대로 둔다(1부 2.4). | `ui/treemap_element.cpp`(`tile_element`, `set_tooltip` `:203-205`, `set_hover_dwell`) |
| 2.5 명령을 시킨 자리 | 키로 온 명령은 정책이 `snapshot.focused`를 `origin`에 담는다. 메뉴·명령 찾기로 온 명령은 알 수 없어 대화상자가 "마지막으로 고른 영역"으로 되돌린다 (여섯 번째) `ui_action_context::focused`가 들어왔고, 메뉴는 끝 항목을 고르면 같은 문맥으로 `after_select`를 불러 고른 항목(`element`)과 시킨 자리(`focused`)를 함께 준다. 그래서 메뉴 막대에서 키로 고른 명령의 자리는 지금 luil로 알 수 있다. 포인터로 고르면 메뉴 popup 항목이 누를 때 초점을 거둬 `focused`가 빈 id다(임시 시험으로 확인, 1부 2.5). 명령 찾기는 앱이 열 때 초점을 검색 칸으로 옮기므로 연 자리를 열 때 기억해야 한다. 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다(`intents.h`의 `run_command_intent::origin` 주석, `3c056e9`에서 고치고 이번에 포인터 경로를 갈라 다시 고침). 처음 이 칸에 적은 "메뉴는 그것을 항목을 모르는 `after_select`에만 싣는다"는 틀렸다(2.7 "조사 정정·보탬"). | `cleaner_driver.cpp:5486-5488`(`run_command_intent`의 `origin`·`origin_pane`), `app_state.h:713-717`(`dialog_focus_return`, `dialog_return`), `views/delete_dialogs.cpp:445`, `views/help_dialog.cpp:840`, `views/quick_rule_dialog.cpp:571` |
| 3 메뉴: 꺼진 이유·부가 글 | 오른쪽 글 칸에 단축키 대신 부가 정보(개수·규칙·최근 항목 상세)를 `status.detail`로 넣는다. 꺼진 이유는 별도 경로(명령 표의 `reason`)로 보인다 (바뀜, `50a43de`) 새 luil은 메뉴 오른쪽 글을 보조 기술에 단축키로 알리므로, 부가 정보 항목은 `menu_trailing_kind::detail`을 달아 도움말로 읽히게 한다(`commands.cpp:432-434`, 기본 규칙 묶음 `:211`). | `commands.cpp:343,373,393,412,421,426`(`make_item`·`dynamic_spec`의 `shortcut_text = status.detail`) |
| 3 메뉴: 체크·라디오 아이콘 | 체크·라디오 항목은 아이콘을 비운다("표식 칸을 쓴다") | `commands.cpp:428-430`(`make_item` 끝의 `item.icon = 0`) |
| 4.3 열별 여백 | 시안은 34px인 등급·비용 열을 38px로 넓혔다 | `views/delete_dialogs.cpp:32`(`grade_column_width`), `views/artifact_table.cpp`의 열 폭 상수 |
| 4.2·4.4 머리글 | 체크 열 머리글은 빈 글이고 "전체 체크" 상자는 표 위 머리 줄에 직접 짓는다(세 상태). 필터·잠금 단추도 같은 줄이다 | `views/artifact_table.cpp:51,882-900`(`header_check_owner`, 머리 체크 상자), `:540`(`build_artifact_head`), `:632-645` |
| 4.5 구분 줄 | 사이드바의 구분선을 `enabled = false` 항목으로 두고 구분선 요소를 그린다. UIA에 이름 없는 ListItem이 보인다 | `views/workspace_sidebar.cpp:205`(`separator_element`), `:438`(`.enabled = false` 항목), `:456` |
| 4.6 열 폭 | 설명 열 폭을 창·대화상자 폭에서 직접 계산해 준다 | `views/artifact_table.cpp:146`(`fixed` 합), `views/rules_dialog.cpp:1682`(설명 열 폭 계산 주석) |
| 4.8 직접 지은 칸 | 묶음 칸이 스스로 `table_cell_padding`만큼 들인다 | `views/artifact_table.cpp:298-347`(`make_group_cell`) |
| 4.9 체크 열 | 체크 칸을 `build_cell`로 직접 짓는다(상자 없는 행이 있고 Space가 앱 명령이라서) (여섯 번째) `check_state::none`·`table_check_space`가 들어왔으나 상자 없는 행의 표식과 상자의 이름·툴팁을 정할 길이 없어 그대로다(1부 4.9, 까닭은 `docs/design.md:735`). | `views/artifact_table.cpp:273`(`make_check_cell`), `:832` |
| 4.10 배치 전 막대 묻기 (이번 판 2) | 표 아래 자리를 세려고 luil의 식(열 합 + 세로 막대 자리 > 폭)을 `table_scroll_limit`로 되풀이하고 넘치면 `scroll_area_bar_width`를 더한다. 고침 4의 "표가 행 6개를 지킨다" 결정이 가로 막대를 빠뜨려 어긋났고(검토 B1) 막대 폭을 더해 고쳤다 | `views/artifact_table.cpp:537-542`(`table_scroll_limit`와 `horizontal_bar`), `cleaner_driver.cpp:886-915` |
| 5 라디오 | 비활성 라디오는 칸마다 묶음 하나로 쪼개 `set_enabled(false)`를 걸고 `dimmed(...)` 감싸개로 흐리게 한다. 폭은 고정으로 준다 | `views/settings_dialog.cpp:167`(`dimmed`), `:296`, `:565` |
| 6.3 끌어 놓기 | 크기 지도가 `hit_opaque`라 아래의 drop 대상을 가린다. 그래서 크기 지도 자신도 폴더 끌어 놓기를 직접 받는다 | `ui/treemap_element.cpp:426-428`(`set_hit_opaque`, `set_drop_target`) |
| 6.6 입력 칸 테 번짐 (이번 판 2) | 앱 쪽 우회 없음. 라이트 입력 칸 테두리의 색만 짙게 덮었고(12.6 행) 그려진 픽셀 대비는 배율 1·1.5에서 1.69·2.30으로 3:1 아래라 접근성 발견으로 남았다(마지막 확인 2 발견 2, 고침 4의 남은 문제) (여섯 번째) 12.6 행의 덮기는 `9849230`에서 걷었다. (앱 확인) luil `7695e7d`의 `draw_inset_border`로 그린 라이트 입력 칸 테를 Release 앱 화면 캡처에서 쟀다. 가장 옅은 변의 바깥 흰 표면 쪽 대비는 배율 1에서 3.32:1, 1.5에서 3.15:1, 2에서 3.64:1로 3:1을 넘었다. 칸이 픽셀 경계에서 비켜 놓인 변은 두 줄로 번져(배율 1.5 왼쪽 변은 온전히 칠한 줄이 없고 칸 바탕과 2.69:1) 늘 3:1이라 할 수 없다(`design.md`의 입력 칸 테두리 항목). 남은 몫은 1부 6.6이다. | `app_style.cpp:6-18`, 시험 `tests/presentation_tests.cpp`("라이트 테마 입력 칸 테두리만 흰 표면·창 바탕 위 3:1을 넘고 …") |
| 7.3 하위 메뉴 | 데모와 같은 손계산으로 부모 항목의 위 끝을 센다 | `views/menu_bar_row.cpp:160-192`(`submenu_y`) |
| 8.1·8.2 경로 막대 | 루트 조각을 따로 세우고(`root_crumb_element`), 나머지 조각만 luil 막대에 담는다. 줄(`path_bar_element`)이 남은 폭을 직접 나눠 막대가 접히게 한다(맞춤으로 담으면 넘친다). 꼬리 글 자리는 막대 자식들의 bounds로 센다 (여섯 번째) 경로 막대의 우회는 그대로다(`breadcrumb_config::pinned_leading`·`stack_item::fit`·`breadcrumb_element::width_for`는 아직 쓰지 않는다. 남은 몫은 1부 8.1·8.3). `stack_item::shrink`는 대화상자의 경로 줄에 쓰기 시작했다(`9dcd5e1`, `views/delete_dialogs.cpp:214-215`, `views/quick_rule_dialog.cpp:463`, `views/rules_dialog.cpp:1522`). (앱 확인 뒤, `97ff510`) 지금 자리 조각이 다 접고도 들지 않아 줄면, 줄이 막대를 배치한 뒤 그 조각 요소(`breadcrumb_segment_id`)를 찾아 받은 폭이 그 조각 하나의 `breadcrumb_element::width_for`보다 좁을 때 `set_tooltip`으로 전체 이름을 단다 — 1부 8.1의 3번(조각 툴팁) 우회다. 라벨 없는 조각과 앞 조각의 툴팁은 여전히 없다. (마지막 검토 뒤) 지금 자리 조각이 줄면 그 뒤 하위 꺾쇠가 폭 0을 받아 막대 오른쪽 끝 밖에 그려지고 포인터로 누를 수 없다(앱 확인, 960×600 배율 1의 긴 폴더 이름. 1280×800에서는 제 폭으로 선다). luil 배치(`place`)에서 생기고 앱이 피하려면 막대 폭 나눔을 바꿔야 해 우회를 두지 않았다 — 1부 8.1의 4번이다. | `views/main_view.cpp:124`(`root_crumb_element`), `:226`(`path_bar_element`), `:352`(`make_path_bar`), `:367-379`(`open_collapsed`) |
| 8.2 글자 단추 줄임 | 칩 이름을 글자 수로 어림해 잘라 넣는다(`elide_middle` + `estimated_text_width`). 그래서 접근 이름이 잘린 글이다 | `views/artifact_table.cpp:556-600`(`chip_limit`, `make_text_button(u8"artifact-head-workspace", ...)`) |
| 9 info bar | 제목과 본문을 위아래로 쓴다(`max_lines = 2`). 한 줄 배치는 쓰지 않았다 | `views/main_view.cpp:609`(`make_notice_config`), `:616` |
| 9.1 동작 단추 끄기 (이번 판 2) | 스캔·판정·삭제 중에는 막대의 [다시 읽기]를 꺼야 해서, 지은 막대의 `info_bar_action` 자식을 찾아 `set_enabled(false)`와 `set_tooltip`을 건다(꺼져도 툴팁은 선다). 설정 칸이 생기면 이 찾기를 걷는다 (바뀜, `168c6c0`) 켜진 동작 단추의 툴팁은 새 칸 `info_bar_config::action_tooltip`으로 넘긴다(지은 단추를 찾아 다는 길은 걷었다). 끄는 일과 까닭 툴팁의 찾기는 남는다 — `action_enabled`로 꺼도 손 모양 커서가 남아(1부 6.7) 커서를 되돌리려면 찾아야 하고, 닫기 단추(9.2)는 끌 칸이 없다. | `views/main_view.cpp:651-680`(`make_notice_bar`, 줄 번호는 `a62046e` 기준) |
| 6.7·9.2 꺼진 단추의 커서·닫기 끄기 (다섯 번째) | 9.1 행의 찾기를 닫기 단추(`info_bar_close`)에도 쓴다. 끄는 두 갈래에서 `set_enabled(false)`·`set_tooltip`(까닭)과 함께 `set_cursor(ui_cursor::arrow)`를 건다. 켜진 단추는 건드리지 않는다. 6.7이 받아들여지면 커서 줄을, 9.2가 받아들여지면 닫기 단추 찾기를 걷는다 | `views/main_view.cpp:651-680`(`make_notice_bar`), 시험 `tests/states_tests.cpp:1748-1750,1759-1765,3505-3510`(시험 줄은 `0361526` 기준) |
| 6.7 꺼진 도우미 단추의 커서 (다섯 번째) | 앱 도우미(아이콘·글자·도구 단추)가 지을 때 켜짐에 맞는 커서를 건다(`button_cursor`: 켜지면 손 모양, 꺼지면 화살표). luil이 지을 때 손 모양을 거는 체크 상자(라디오)·드롭다운을 앱이 끌 때도 같이 건다. 6.7이 받아들여지면 커서를 고르는 줄을 걷는다. 묶음째 끈 선택 묶음의 칸(적용 범위 토글 셋)은 앱이 묶음의 `children()`으로 칸마다 `set_enabled(false)`와 화살표를 건다(`disable_choice_group`, `e4e1f4f` 기준). 칸이 꺼지면 luil이 흐린 글자·hover 없음으로 그리고 누름 판정에서도 빠진다. 5·6.7이 받아들여지면 칸을 끄는 줄을 걷는다. 앱이 손대지 않고 남긴 것: 꺼진 메뉴 항목(열 메뉴의 열 폭 되돌리기, 예외 추가 메뉴의 폴더 고르기, 메뉴 막대·우클릭·명령 찾기의 꺼진 명령, 경로 메뉴의 빈 항목)은 luil이 popup 안에 지어 앱이 항목마다 커서를 바꿀 길이 없어 손 모양이 남는다(6.7) (걷음, `0c7b5cc`) 묶음째 끈 선택 묶음의 칸을 앱이 칸마다 끄던 줄을 걷었다. luil `7695e7d`의 선택 묶음은 배치에서 칸까지 끄므로(`choice_group_element::arrange`의 `set_parent_enabled`, 요청 5) `disable_choice_group`은 묶음만 끄고 칸에는 화살표 커서만 건다(`views/view_parts.cpp:294-300`). 커서를 고르는 줄은 6.7이 남아 그대로다(1부 6.7). | 줄 번호는 `tests/states_tests.cpp`만 `0361526` 기준이고 나머지는 모두 `e4e1f4f` 기준이다(표 머리의 "(다섯 번째)" 기준보다 앞선다). `views/view_parts.h:44-46`, `views/view_parts.cpp:237-240`(`button_cursor`)·`:265`(`make_icon_button`)·`:459`(`make_text_button`)·`:535`(`tool_button`), `views/quick_rule_dialog.cpp:225-227`(라디오)·`:292-293`(드롭다운). 선택 묶음 칸 `views/view_parts.h:48-52`, `views/view_parts.cpp:242-254`(`disable_choice_group`), `views/quick_rule_dialog.cpp:358,366`, `views/rules_dialog.cpp:632-633`. 남긴 곳 `views/artifact_table.cpp:1061`, `views/rules_dialog.cpp:2115`, `commands.cpp:405,441,990`, `views/main_view.cpp:844`. 시험 `tests/states_tests.cpp:3656-3709`(뒤로·예외 삭제는 `:3691-3709`), `tests/quick_rule_tests.cpp:531-547,1192-1200`(라디오·드롭다운), 선택 묶음 칸 `tests/quick_rule_tests.cpp:153-181,1201-1205,1229-1238,1278-1283,1304-1314` |
| 13.1 toast | 폭 slot을 가운데에 잡고 여백 0으로 한 모서리에 붙여 가운데 쌓음을 흉내 낸다. 대화상자가 떠 있으면 그 빈 띠를 찾아 옮긴다(`place_toasts`) (여섯 번째) 가운데 자리(`toast_corner::top_center`·`bottom_center`)와 여러 줄(`toast_config::max_lines`)이 들어왔으나 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다(`views/toasts.cpp:315-317`). (바뀜, `ce3efb9`) 여러 줄은 쓴다: 줄 수 상한 3(`toast_max_lines`)을 주고, `place_toasts`가 장마다 `toast_element::height_for`로 높이를 잰다(`docs/design.md:408`·`:409`). 가운데 자리는 아직 쓰지 않는다. | `views/toasts.cpp:116`(`place_toasts`), `:289-311`(`make_toast_configs`), `cleaner_driver.cpp:4529-4541` |
| 13.3 진행 막대 | 90% 경고색을 위해 드라이브 게이지를 직접 그린다 | `views/summary_bar.cpp:127`(`drive_gauge`) |
| 14 caption | 아이콘·제목("앱 이름 — 작업 영역 이름", 한 색)·창 단추뿐이고 앱 단추가 없다. 아이콘은 caption 글자색이다 | `views/app_caption.cpp:6-19` |
| 15.1·15.2 툴팁이 누르기를 잡음 | 표의 이름 칸과 사이드바 행에는 행 툴팁을 달지 않았다(누름이 행에 닿지 않는다). 이름 칸은 접근 이름이 전체 글이다 (여섯 번째) 규칙·예외 목록 행에는 `virtual_list_item::tooltip`(요청 15.2)으로 두 줄 전체 글을 단다(`9dcd5e1`, `views/rules_dialog.cpp:824`). 표 이름 칸·사이드바 행은 그대로다 — 누름을 넘기는 툴팁(`ui_element::set_tooltip_passthrough`, 15.1)이 들어왔으나 앱은 아직 쓰지 않는다(시안·결정, 그때의 `views/artifact_table.cpp:303-305` 주석과 `docs/design.md`의 "행 툴팁" 행). (바뀜, `581a7b1`) 둘 다 쓴다. 사이드바 작업 영역·"전체" 행과 시작 화면 최근 행은 행 툴팁(15.2)으로 시안의 경로 글을 단다. 표 이름 칸은 줄이지 않은 이름을 누름을 넘기는 칸 툴팁(15.1)으로 단다. 묶음 행의 이름·개수 라벨(앱의 `make_label`이 라벨마다 제 글을 툴팁으로 단다)과 보호 행 자물쇠는 툴팁 때문에 그 위의 누름이 행에 닿지 않았다 — 이것들도 누름을 넘긴다. | `views/workspace_sidebar.cpp:412-425`(`workspace_tooltip`·`all_tooltip`)·`:499`·`:571`·`:576`, `views/welcome_view.cpp:790-792`, `views/artifact_table.cpp:300-317`(`name_cell`)·`:378-386`(자물쇠)·`:488-497`(묶음 이름·개수), 시험 `tests/path_elision_tests.cpp:1345`·`:1420`·`:1567` |
| 16.1 접근 이름 | 상세 카드에서 상자와 "체크" 글을 따로 나눠 상자에 이름을 준다. 드롭다운은 placeholder에 이름을 넣는다. 머리 닫기는 이름을 "닫기"로 두고 툴팁의 단축키를 뺀다 (걷음, `50a43de`) 드롭다운 이름을 placeholder에 넣던 것을 걷었다. 새 luil 드롭다운은 `set_access_name`을 이름으로, placeholder를 도움말로 읽어 이름이 두 번 읽혔으므로 이름은 `set_access_name`으로 준다(`views/settings_dialog.cpp:560`, `views/quick_rule_dialog.cpp:298-299`). 머리 닫기는 그대로다 — `dialog_caption_config::close_access_name`이 들어왔으나 앱은 아직 쓰지 않는다(시안·결정, `docs/design.md:436`). | `views/detail_card.cpp:221`(`set_access_name`), `views/settings_dialog.cpp:558-559`(드롭다운 placeholder), `views/*_dialog.cpp`의 `caption.close_tooltip`(예: `help_dialog.cpp`, 문구 "닫기") |
| 16.2 구조 요소 이름 | 자식 하나를 감싸 역할과 이름을 주는 감싸개를 직접 만들었다. 사이드바는 판에 이름을 못 줘 감싸개로 준다 | `views/view_parts.cpp:261-290`(`access_frame`), `views/help_dialog.cpp:117`, `views/workspace_sidebar.cpp:304`(`workspace-sidebar-region`) |
| 17.1 두 번 누르기 수식 키 | 칸의 `double_click` 액션이 `context.control`을 보고 체크 뒤집기로 되돌린다 (여섯 번째) `interaction_config::double_click_with_modifiers`가 들어왔으나 Win32 창 앱이 켤 길이 없어 그대로다(1부 18). | `ui/treemap_element.cpp:216,223`, `cleaner_driver.cpp:750` |
| 17.2 분할 손잡이 두 번 누르기 | `finish`에서 앱이 시각을 재어 두 번 누르기를 가른다(`panel_double_click_time`) | `cleaner_driver.cpp:57`(`panel_double_click_time`), `:3133-3150`(`finish_panel_resize`) |
| 18 F6 | 정책 `on_key`가 `ui_tree::within`으로 지금 영역을 찾고 `focus_request`로 옮긴다 (여섯 번째) 영역 순환(`ui_element::set_focus_region`, `interaction_config::region_cycle_keys`)이 들어왔으나 Win32 창 앱이 키를 켤 길이 없어 그대로다(1부 18, `cleaner_driver.cpp:6290-6291`). | `cleaner_driver.cpp:190`(`next_focus_pane`), `:5459-5461` |
| 19 긴 메뉴 | "…" 메뉴가 단추 아래에 다 들어가게 항목 수를 줄이고 맨 위에 "위 단계 N개…" 줄로 묶는다(고르면 묶은 조각들로 메뉴를 다시 연다) | `views/main_view.cpp:741-765`(`path_menu_kind::collapsed`), `:641-650`(`path_collapsed_more_key`) |
| 20.1 대화상자 글리프 | 머리 글리프를 그릴 길이 없어 그리지 않는다. 앱 쪽에는 우회를 두지 않았다 (바뀜, `738af29`) 도움말·규칙·예외 관리·설정·빠른 지정의 머리에 `dialog_caption_config::glyph`·`glyph_color`로 시안의 글리프를 그린다(`views/view_parts.cpp`의 `set_caption_glyph`). | `views/view_parts.cpp`(`set_caption_glyph`), 부르는 곳 `views/help_dialog.cpp`·`views/rules_dialog.cpp`·`views/settings_dialog.cpp`·`views/quick_rule_dialog.cpp` |
| 20.2 코드 글꼴 | 코드 글꼴 글을 직접 그리는 `mono_text`를 만들고 폭은 글자 종류별로 어림한다(`mono_text_width`) | `views/view_parts.cpp:802-878`, `views/quick_rule_dialog.cpp:189,230`, `views/rules_dialog.cpp:1009` |
| 20.3 선택 묶음 여백 | 앱 쪽 우회는 찾지 못했다(요청은 보고에서 온 것이고 앱 줄 근거가 없다) | — |
| 20.4 탭 | 탭 한 칸의 폭(`tab_bar_config::tab_width`)을 상수로 정한다(규칙 쪽 176, 좁은 창 150, 도움말은 자기 상수). 배지는 오른쪽 끝에 붙는 대로 둔다 (여섯 번째) 내용 맞춤 폭(`tab_width_mode::fit_content`)과 배지 자리가 들어왔으나 배치 전에 막대 전체 폭을 물을 길이 없어 그대로다(1부 20.4). | `views/rules_dialog.cpp:52,55,733,745-753`, `views/help_dialog.cpp:238-245` |
| 21 큰 선택 | 앱은 선택을 줄이지 못한다(체크와 선택이 다르다). 측정은 3차 가 b 보고(Debug 3 frame, 1만 행 133 ms / 5만 행 377 ms, 선택 없으면 22 ms) | `views/artifact_table.cpp`의 `rows`, 보고 `s3_reports/b_table.md` |
| 22 배율 | 시스템 배율을 바꾸지 않고 `interaction_controller`·접근성 테스트에서 배율 1.5·2.0을 넣어 본다 | `tests/access_tests.cpp:462-503` 외 |
| (1부에서 뺀 app inbox) | 작업 스레드 결과를 앱이 둔 큐(`result_relay`)에 쌓고 깨우기 메시지만 inbox에 넣는다. luil의 의도된 한계를 앱이 감싼 것이라 요청으로 올리지 않았다 | `result_relay.h`, `.cpp`, `cleaner_driver.cpp:5376`(`relay()`) |
| 2.6 컨텍스트 메뉴 키 (이번 판 2, HEAD `93e5de6`) | 크기 지도 요소가 고른 칸 가운데에 `right_click` 액션을 다시 건다(칸 자리는 배치에서야 알므로 `arrange`에서). 표 본문은 표 목록을 감싸는 겉(`table_menu_key_host`)이 목록 자신에 `right_click`을 달고, 커서 행(없으면 첫 보이는 행, 흘러 가려졌으면 `table_scroll_to_intent`로 보이게 한 뒤)의 메뉴를 그 행 가운데에 연다. **앞 판의 "앱 쪽 확인이 필요하다"는 확인됐다.** 같은 입력 제어기로 보낸 Shift+F10이 고치기 전에는 동작을 하나도 내지 않았다(고침 3 보고 `s3o_check\fix_e.md` 3절, 증거 `fe\pre_f10_keep.txt` 290 test 중 4 실패). 그래서 2.6의 전제는 맞고 1부는 "호출하는 쪽의 시험으로 재현했다"를 더했다 (바뀜, `9849230`) luil `7695e7d`는 표 목록의 Shift+F10·메뉴 키를 키보드 메뉴 문맥(`action_origin::keyboard_context_menu`)으로 커서 행의 행 메뉴에 먼저 보낸다. 앱은 그 문맥이면 `table_key_menu`로 행을 고르고, 가려진 행이면 메뉴 열기 메시지에 흘릴 자리를 실어 driver가 먼저 흘린다(`views/artifact_table.cpp:931-937`). `table_menu_key_host`는 보조 기술의 ShowContextMenu가 닿는 목록 자신의 우클릭으로 남는다(`e8aaa2c`의 변이: 끄면 목록 자리 ShowContextMenu 단언이 실패). 크기 지도의 칸 겨냥 우회는 그대로다. | `ui/treemap_element.cpp:528-540`, `views/artifact_table.cpp:117-130`(`table_menu_key_host`)·`:1014`, 시험 `tests/access_tests.cpp:1249`, 커밋 76d4056 |
| 6.5 UIA 쓰기 (이번 판, 이번 판 2에서 보강) | 앱 쪽 우회 없음. 되돌리기 알림(6초)이 UIA 쓰기 2초씩 사이에 사라져 알림 되돌리기를 UIA로 시험하지 못했다. 마지막 확인 2(`s3o_check\verify_2.md`)에서 결과 카드를 닫는 Invoke 뒤의 초점이 0.01초에 없고 2.07초에 크기 지도였다(80 ms 간격 읽기, `v_a2.log`). 앱의 지연인지 쓰기 지연인지 가르지 못했고 쓰기 시간을 따로 재지는 않았다. (앱 확인, `7695e7d`) 뒤에 쓰기 호출 시간을 따로 쟀다 — 종류와 상관없이 약 2.0초이고 상태는 호출이 돌아온 뒤 3~30 ms 안에 바뀌어 있었다(1부 6.5). 결과 카드 닫기 뒤 초점이 2초 뒤에야 읽힌 것은 이 쓰기 지연으로 설명된다 | 마지막 확인 보고 verify §1·§7, `cleaner_driver.cpp:47`(알림 시간) |
| 12.5 글자 단추 줄임 (이번 판) | 앞 행 "8.2 글자 단추 줄임"과 같다. 칩 이름을 가운데 줄임으로 짧게 만들어 넣고(최대 12자 어림) 접근 이름은 줄이지 않은 글로 따로 준다 | `views/artifact_table.cpp:556-600`(`chip_limit`, `elide_middle`) |
| 12.6 입력 칸 테두리 (이번 판 2에서 고침) | 앱은 `ui_frame::style`로 라이트 `input_border`의 알파만 0x59→0x80으로 덮었다(색 대비 3.23:1, f4f9b71). 같은 슬롯을 읽는 앱의 직접 그리기 세 곳(크기 지도 작업 영역 칸 테, 끌어 놓기 점선, 사이드바 막대 바탕)은 `quiet_border`로 옛 값을 되돌렸다. 12.6이 받아들여지면 덮기와 `quiet_border`를 걷는다. 그려진 픽셀 대비는 6.6 (걷음, `9849230`) 라이트 `input_border`를 `ui_frame::style`로 덮던 것을 걷었다. luil `7695e7d`의 내장 라이트 `input_border`가 `#1f1f1f80`이 되어(요청 12.6) frame은 내장 스타일을 쓴다. 입력 칸이 아닌 테 세 곳은 시안 값 `#1f1f1f59`를 상수 `light_quiet_border`로 두고 `quiet_border`가 그것을 준다(`app_style.h:13-17`) — 우회가 아니라 시안 값이다. | `app_style.cpp:6-24`, `app_style.h:1-10`, 보고 `s3o_check\fix_f.md` 2절, `verify_2.md` 발견 2 |
| 16.4 안쪽 숨기기 (이번 판) | 글 조각 여럿을 이름 하나로 읽히게 하는 `access_leaf`를 만들어, 조각을 tree 자식이 아닌 소유 객체로 둔다 | `views/view_parts.cpp:297-330`(`access_leaf`), 쓰임 `views/help_dialog.cpp:617,772`, `views/rules_dialog.cpp:741` |
| 23 창 없이 그리기 (이번 판) | 앱 시험이 luil의 비공개 소스 디렉터리를 include 경로에 더해 `draw_frame`·`font_registry`를 쓴다 (여섯 번째) 그대로다. 공개 `render_frame`이 들어왔으나 코드 글꼴을 정하는 길이 비공개라(1부 23) 두 시험은 비공개 헤더를 계속 읽는다(`tests/path_elision_tests.cpp:38-40`, `tests/snapshot_tests.cpp:15-18`). | `tests/CMakeLists.txt:31`(`LUIL_SOURCE_DIRECTORY`), `tests/snapshot_tests.cpp:17-18,284`. 적용 범위 경로 줄임 고침에서 같은 헤더 둘과 `draw_frame`을 쓰는 둘째 시험 `tests/path_elision_tests.cpp`가 더해졌다 |
| 23.1 창 없는 글 폭 (이번 판 2) | 시험 프로세스의 글 폭 측정이 한글을 창보다 좁게 재서, 한글 글줄이 한 줄에 드는지 보는 시험은 한글을 넉넉히 세는 추정 함수(`hangul_safe_width`)로 글 자리의 90%까지만 쓰게 했다 | `tests/states_tests.cpp:425`(`hangul_safe_width`), `:990-1004` |
| 24 글꼴 대체 | 앱은 UI 글꼴 목록에 "Segoe UI", "Malgun Gothic"을 주고 대체는 시스템에 맡긴다. 한글 글꼴은 모양으로만 확인했다 | `src/platform/win32/main.cpp:87` |
| 25 키 목록 | 단축키 탭의 지역 키(표·크기 지도 키)를 손으로 적는다 (여섯 번째) `ui_element::key_hints`가 들어왔으나 수식 키 없는 키는 싣지 않아 그대로다(1부 25). | `help_content.cpp`(`.local(...)` 줄들, 예 `:266-267`) |
| 26 초점 되돌리기 | 대화상자를 연 자리 뒤에 후보를 앞에서부터 보는 목록(`dialog_return`)을 앱이 만들어 닫히는 frame에서 직접 초점을 옮긴다. 대화상자 설정의 `focus_return`에는 첫 후보만 준다 | `cleaner_driver.cpp:309-350`(`make_dialog_return`, `dialog_return`), `:4049`, `views/delete_dialogs.cpp:445`, `views/settings_dialog.cpp:750` |
| 26.1 사라진 초점 (이번 판 2) | 막대가 걷히면 그 단추에 있던 초점이 사라지므로(luil은 거두기만 한다) 걷는 길마다 앱이 후보 목록(`dialog-return`)으로 초점을 새로 청한다. 타이머·작업 결과로 걷히는 길에서 빠뜨리면 초점이 비는 것을 검토가 찾아(B3) 고쳤다 (여섯 번째) `focus_removal::nearest`가 들어왔으나 Win32 창 앱이 켤 길이 없어 그대로다(1부 18). | `cleaner_driver.cpp:1649-1655`(다시 읽기 성공 뒤), `:4310`(`dialog-return` 처리) |
| 29 툴팁 상자의 누름 (마지막에 더함) | 여러 줄 툴팁의 글에 뒤로·앞으로 액션을 단다. 나머지 누름과 휠은 우회가 없다 — 상자 안에서는 크기 지도의 고르기·체크·우클릭 메뉴·휠 확대가 듣지 않는다(`docs/design.md` "크기 지도"). 요청이 들어오면 두 툴팁에 새 칸을 켜고 글의 액션을 걷는다 | `views/view_parts.cpp`(`set_side_button_commands`), `ui/treemap_element.cpp`(`make_tile_tooltip`), `views/summary_bar.cpp`(`drive_gauge`) |

다음 요청은 앱 쪽에서 맞는 우회·근거를 찾지 못했다(앱이 아직 그 기능을 쓰지 않거나, 요청이 일반 지식에서 나온 것이다): 2.2 가운데 누름, 3의 `mixed`, 11 앱 정의 UI 명령·화면 남기기의 logic thread 게시, 12.1~12.4(글자 단추의 글 크기·최소 폭은 8.2의 칩 줄임과만 이어진다), 13.2, 16.3, 17.3, 4.7. 이들은 "쓰임이 흔하다"는 판단이 근거이고 앱 수요로는 확인하지 못했다.

요청 번호를 가리키는 곳을 `요청 [0-9]`·`luil 요청`·`luil-requests`로 저장소 전체(`third_party`·`build`와 이 파일 제외)에서 찾고, `luil`이 든 줄의 맨 번호(`12.6` 같은 꼴)도 따로 찾았다(여섯 번째 대조, `b0885b2` 기준). 번호를 적은 곳은 `docs/design.md:102`(12.6), `:103`(6.6), `:206`(2.6), `:264`(5와 6.7 두 번), `src/presentation/app_style.h:5`("luil이 12.6을 받아"), `tests/presentation_tests.cpp:2515`("luil 12.6 앞의 내장값")이다. 번호 없이 이 문서를 가리키는 곳은 `docs/design.md:719`와 `README.md:60`이다. 이 가운데 6.6·6.7은 새 1부에 남았다. 5·2.6·12.6은 다 들어와 새 1부에서 빠졌으므로 그 번호는 2.7 표와 앞 판 1부(`c797aa9`)로 찾는다. 요청 번호를 바꾸면 이곳들을 함께 고친다.

## 2.5 확인하지 못한 것

- 위 판단 가운데 **실행으로 확인한 것은 없다**(예외는 아래 "(이번 판)" 2.6 줄과 "(다섯 번째)" 6.7 줄 — 앱 시험으로 재현했다). 특히 6.1~6.4, 8.2, 15.1(조상으로 올라가지 않는다는 읽은 결론), 16.3, 21은 코드를 읽은 뒤의 예상이다. **여섯 번째:** 2.7의 대조는 공개 이름을 컴파일 탐침으로, 앱이 쓰기 시작한 것은 앱 시험으로 확인했다(2.7의 "확인 방법"). 6.7은 `7695e7d`에서 앱 시험의 변이로 다시 재현했다. 그 밖에는 여전히 읽은 판단이다. 15.1은 뒤에 앱 시험으로 재현했다(`581a7b1`, 아래 15.1 줄).
- 1부 요청 2.2의 행 가운데 누름이 앱이 지은 행 내용에 액션을 달아 해결될 수 있는지는 확인하지 못했다. 가운데 누름은 눌린 요소 자신의 액션만 실행되고, 행 내용이 눌림 대상(hit)이 되면 왼쪽 누름·고르기와 어떻게 섞이는지는 읽지 못했다. 그래서 1부는 "목록이 짓는 행에는 앱이 액션을 달 길이 없다"는 읽은 사실까지만 적었다. **여섯 번째:** luil이 목록 쪽 길(`virtual_list_config::middle_click`)을 더했고, `build_row`가 지은 내용 가운데 그 버튼의 액션을 든 것 위의 누름은 그것의 몫이라고 적었다(`include/luil/ui/virtual_list_element.h:305-308`).
- 2.4(칸별 hover)의 `region_at` 같은 가상 함수가 배치·hit 비용에 미치는 영향은 모른다. **여섯 번째:** `region_at`이 들어왔다(`include/luil/ui/ui_element.h:1391-1400`). 비용은 재지 않았다.
- 8.2의 `stack_item::shrink`가 stack의 다른 규칙(`distribute_flexible`의 하한·상한)과 어떻게 합쳐져야 하는지는 정하지 않았다. **여섯 번째:** luil이 정했다 — 모자란 만큼을 줄어드는 맞춤 항목들이 `minimum`까지의 여유에 비례해 나눠 내고, 유연 항목의 하한도 모자람에 센다(`include/luil/ui/stack_element.h:95-101`). 앱은 대화상자의 경로 줄에 쓴다(`9dcd5e1`).
- 요청 4.5에서 `grouped_list_element`의 머리행 역할은 읽었으나, 표 본문 행에 같은 방식을 적용하는 길은 읽지 못했다. **여섯 번째:** luil이 `virtual_list_item::role`(`virtual_list_item_role`)로 행마다 역할을 주게 했다. 앱은 아직 쓰지 않는다(2.7).
- 요청 2.1에서 `set_key_handler`가 활성화 키보다 뒤라는 것은 호출 순서(`ui_interaction.cpp:3650` 대 `:3697`)를 읽어 판단한 것이고 실행으로 확인하지 않았다. **여섯 번째:** luil이 `virtual_list_config::activate_with`로 Enter·Space·보조 기술을 문맥의 `origin`으로 가르게 했다(`include/luil/ui/virtual_list_element.h:301-304`). 처리기 순서는 다시 보지 않았다.
- 15.1의 "툴팁 요소가 누름을 조상에게 넘기지 않는다"는 `run_trigger`(`ui_interaction.cpp:4041-4046`)와 hit test(`ui_element.cpp:586-593`)를 읽은 결론이다. 세 보고가 같은 증상을 실행으로 봤다는 것이 보강이지만 luil에서 재현한 것은 아니다. **여섯 번째:** luil이 누름을 넘기는 툴팁(`ui_element::set_tooltip_passthrough`, `include/luil/ui/ui_element.h:1389`)을 더했다. 앱은 아직 쓰지 않는다. (바뀜, `581a7b1`) 앱이 표 이름 칸·묶음 행 라벨·자물쇠에 쓴다. 고치기 전 앱 시험에서 툴팁만 있는 묶음 이름 라벨과 자물쇠 위의 누름이 행을 고르지 못했고 hover도 행이 아니라 그 요소에 섰다. 고친 뒤 넘기기를 끈 변이에서는 표 시험이 단언 31건(넘기기 값 6, hover 4, 누르기 11, 우클릭 4, 두 번 누르기 6)으로 실패했다 — 툴팁 요소가 누름을 조상에게 넘기지 않는다는 읽은 결론이 앱 시험으로 확인됐다. luil 예제로는 실행하지 않았다.
- 요청 2.5는 보고의 원인(막대가 초점을 옮긴다)이 틀렸음을 `docs/menu-bar-design.md:114`로 고쳤다. 실제로 초점이 그대로인지는 실행으로 보지 않았다. **여섯 번째:** luil 헤더가 메뉴 막대·메뉴는 누르는 동안 초점을 옮기지 않는다고 적는다(`include/luil/ui/ui_element.h:148-149`). 실행으로는 여전히 보지 않았다. **(이번에 실행으로 봄)** 앱 시험 실행 파일에 임시 시험을 넣어 `make_menu_popup`의 끝 항목을 popup 표면에서 누르고 떼자, 누르기 전 주 tree의 단추에 있던 초점이 거둬지고 `after_select` 문맥의 `focused`가 빈 id였다. 메뉴 popup 항목에는 누름의 초점 보존이 없다(1부 2.5). 메뉴 막대 항목 자신을 누를 때 초점이 그대로인지는 보지 않았다(막대는 초점 보존을 건다, `src/ui/menu_bar_element.cpp:46`·`:208`). 임시 시험은 결과를 적은 뒤 걷었다.
- 16.3의 `access_info::sort`와 손잡이 값 쓰기는 UIA의 어느 속성·패턴에 대응시킬지 정하지 않았다. **여섯 번째:** luil이 머리글은 `access_sort`(`include/luil/ui/accessibility.h:100`, `access_info::sort`는 `:190`)로, 열 폭은 절대 폭을 받는 `table_config::resize_column_to`(`include/luil/ui/table_element.h:238`)로 정했다.
- 20.2의 `measure_context::text_width`에 글꼴 종류를 더하는 방식이 luil의 글꼴 측정기 주입 규약(`text_font::measurer`)과 맞는지는 읽지 못했다. **여섯 번째:** luil이 글꼴 종류(`face`)를 받는 `measure_context::text_width`를 더했고, 넣은 측정기가 글꼴보다 앞선다고 적었다(`include/luil/ui/ui_element.h:825-828`).
- 다(6)로 가른 C33(UIA 쓰기 2초)과 C37(모달 뒤 IsEnabled)은 "재현·근거 없음"이지 "없다"는 증명이 아니다. 앞으로 실행으로 다시 보면 요청이 될 수 있다.
- C50(panel 바탕에 알파 0)은 읽은 추정이다. 그려 보지 않았다.
- 1부 제안 API가 luil의 설계 문서가 이미 정한 이름과 겹치는지는 모른다(예: 메뉴의 설명 줄·제목 줄에 대한 결정이 따로 있을 수 있다). **여섯 번째:** 새 1부의 제안 이름은 `7695e7d`의 소스·문서에서 찾아 같은 이름이 없음을 확인했다. 설계 문서의 결정과 뜻이 겹치는지는 그대로 모른다.
- 제출 형식(이슈 템플릿·작업 지시문 양식)을 모른다. 대상이 정해지면 1부를 그 양식에 맞춰 나눈다. 요청은 서로 독립이라 하나씩 떼어 낼 수 있다.
- 1부에 앱 이름·경로·화면 이름이 없는지는 `LUIL-REQUEST-BEGIN`~`LUIL-REQUEST-END` 사이만 검색으로 확인했다(scratchpad의 `luil_1.md`, 앞 판은 `luil_2.md`, 이번 판은 `luil_3.md`). 다섯 번째 대조에서도 6.7·9.2를 고친 뒤 같은 범위를 앱 낱말 목록(앱 이름·약칭, 앱 화면 낱말, 앱 경로·파일 이름, 사용자 이름, 우회 낱말)으로 다시 찾았고 걸린 것이 없었다. 앞 검증이 찾은 9.1·26.1 흔한 쓰임의 "경고 막대"는 "알림 막대"로 바꿨다(`s3p_check/cursor2/leak.txt`). **여섯 번째:** 새 1부(남은 요청)도 같은 범위를 앱 낱말 목록으로 찾았고 걸린 것이 없었다(목록과 방법은 2.7의 "확인 방법의 자세한 내용").
- (이번 판) 2.6: 가상 목록·표 본문의 Shift+F10이 열리지 않는다는 것은 코드(`ui_interaction.cpp:3631-3642`, `virtual_list_element.cpp:941-943`, `:108`, `:521`)를 읽은 결론이다. 네 번째 대조에서 앱 쪽 자동 시험이 재현했지만(고치기 전 실패) luil 예제로는 실행하지 않았다. 목록 행이 키보드 초점을 따로 받는 길이 있는지(`ui_element::focusable`의 쓰임)는 끝까지 보지 못했다. **여섯 번째:** luil이 `ui_element::keyboard_context_menu_target`과 `action_origin::keyboard_context_menu`(`6d7d11d5`)로 키보드 메뉴의 자리를 정하게 했고 가상 목록은 커서 행으로 보낸다. 앱 표는 그 길로 바뀌었고(`9849230`), 앱 시험(`tests/access_tests.cpp:1641`·`:1643`)이 그 길에 기대는 것을 변이로 확인했다. luil 예제로는 여전히 실행하지 않았다.
- (이번 판) 6.5: 읽기와 쓰기의 시간 차는 마지막 확인 보고가 앱에서 잰 값이다. luil 예제로는 재지 못했고, 클라이언트(PowerShell UI Automation 래퍼) 쪽 원인일 가능성을 못 지웠다. 그래서 1부에서 "원인 미확정"으로 적었다. **여섯 번째:** `7695e7d`에서 다시 재지 않았다. 읽은 경로(보조 기술의 누름이 창 메시지로 게시되는 자리)는 1부 6.5에 적었다. **(앱 확인)** 뒤에 실제 앱을 띄워 `7695e7d`에서 다시 쟀다. 쓰기는 여전히 약 2초이고 읽기는 빠르다(1부 6.5의 값). luil 예제로는 여전히 재지 않았고, 클라이언트 쪽 원인도 지우지 못했다. 그래서 판정은 빠짐 그대로이고 6.5는 1부에 남는다.
- (이번 판) 12.6: 대비 수치는 `assets/style.json`의 값으로 계산했다(표면 위 합성). 그려진 픽셀을 재지 않았고, 입력 칸 채움과 테두리가 겹치는 순서는 그리기 코드에서 확인하지 않아 범위(2.1~2.5:1)로 적었다. **여섯 번째:** luil이 내장 값을 `#1f1f1f80`으로 바꿨다(`61ca09c2`, `assets/style.json:48`). 앱 시험은 이제 내장 값이 두 바탕에서 3:1을 넘는지 본다(`9849230`, `tests/presentation_tests.cpp:2515` 부근). 그려진 픽셀은 여전히 재지 않았다.
- (이번 판) 16.4: 숨은 자식에 초점이 서는 경우 보조 기술의 초점 질의가 어떻게 답하는지(`accessibility_focus`)는 읽지 못했다. 1부의 기준 문장은 제안이다. **여섯 번째:** luil이 `ui_element::set_access_leaf`(`include/luil/ui/ui_element.h:1440`)를 더했다. 숨은 자식의 초점 질의는 다시 읽지 않았다.
- (이번 판) 23: 제안 함수 이름·`render_options`는 초안이다. 팝업·모달 막을 합성하는 규약이 `draw_frame`(`frame_state.cpp:84`)과 `ui_popup`의 배치를 그대로 쓸 수 있는지는 읽지 못했다. **여섯 번째:** luil이 `render_options`·`render_frame`(`include/luil/app/frame_render.h:15-48`)으로 정했고 팝업도 그린다(`render_options::popups`). 남은 것은 코드 글꼴 가족을 정하는 공개 길이다(1부 23, 헤더 `:47`).
- (이번 판) 24: `font_settings`(`ui_frame::fonts`)가 대체 가족을 이미 받을 수 있는지는 `include/luil/app/app_host.h`의 해당 구조체를 끝까지 읽지 못했다. **여섯 번째:** `font_settings`는 UI·코드 가족 둘뿐이다(`include/luil/theme/appearance.h:56-65`). 대체 가족은 `set_ui_fallback_families`(`include/luil/text/fonts.h:42`)로 들어왔다.
- (이번 판) 26: 닫힘 감지와 대체 후보 평가가 같은 frame 안에서 도는지(`ui_interaction.cpp:4705`는 가둠이 사라진 frame의 `set_tree`에서 돈다)는 읽은 결론이고, 작업 스레드 결과로 닫히는 경로(마지막 확인 verify F2와 3차 나 review_2 C의 "닫힌 뒤 초점 없음")가 luil의 이 코드와 직접 관련 있는지는 실행으로 가르지 못했다. **여섯 번째:** luil이 대체 자리 목록(`ui_element::set_focus_return_fallbacks`, `include/luil/ui/ui_element.h:1527`)을 더했다. 작업 스레드 결과로 닫히는 경로와의 관계는 다시 보지 않았다.
- (네 번째) 4.10: 제안 함수가 배치 전에 본문 전체 높이(`body_content_height`)를 알 수 있는지(행 높이가 균일하지 않은 표)는 읽지 못했다. 그래서 그 값을 호출하는 쪽이 넘기는 인자로 적었다. **여섯 번째:** luil이 그 값을 인자로 받는 `table_scrollbars_for(config, body_content_height, width, height, scale)`(`include/luil/ui/table_element.h:312`)로 정했다.
- (네 번째) 6.6: 그려진 픽셀 대비는 앱 시험이 그린 래스터(스냅숏)에서 잰 값이고 luil raster로 재현하지 않았다. 반 픽셀 오므린 선이 배율 1.25·1.5에서 한 줄로 떨어지는지는 계산하지 않았다(기준은 `round(scale)` 줄이라 적었다). **여섯 번째:** `7695e7d`의 `draw_inset_border`는 두께의 반만큼 들여 반올림 없이 긋는다(`src/ui/draw_primitives.cpp:208-219`). 정렬된 상자에서 두께가 배율과 같은 선은 배율 1.25면 둘째 줄에 25%, 1.5면 50%가 걸리고, 정렬되지 않은 상자는 더 나쁘다. 계산이고 그려 보지 않았다(1부 6.6). **앱 확인:** 뒤에 앱 화면 캡처로 배율 1·1.5·2의 테 픽셀을 쟀다. 계산과 같은 모양이었다(1부 6.6).
- (네 번째) 9.1: 꺼진 단추가 Tab 자리에서 빠진다는 것은 `update_focus`가 꺼진 요소의 초점을 거두는 것(`ui_interaction.cpp:4644`)과 일반 규약에서 읽은 추정이다. 접근 정보의 비활성은 `access_info_of`가 `enabled`를 싣는 것으로 읽었다(`accessibility.cpp:121`). **여섯 번째:** luil 헤더가 꺼진 동작 단추는 Tab이 건너뛰고 보조 기술에 비활성으로 읽힌다고 적었다(`include/luil/ui/info_bar_element.h:62-63`).
- (네 번째) 23.1: 창 없는 프로세스에서 `fallback_typeface`가 시스템 글꼴 관리자를 실제로 만들 수 있는지(`platform_font_source().make_system_manager()`)는 읽지 못했다. 시험 프로세스에서 한글 폭이 좁게 재진다는 것은 앱 시험의 관찰이고, 해석기를 끼운 경우와 나란히 재 보지 않았다(원인은 읽은 결론). **여섯 번째:** luil이 `scoped_registry_font_fallback`(`include/luil/text/fonts.h:63`)을 더했다. 앱 시험의 `hangul_safe_width`(`tests/states_tests.cpp:428`)는 아직 걷지 않았고 나란히 재 보지도 않았다.
- (네 번째) 26.1: "가까운 자리" 규칙이 luil의 초점 진입 설계(`docs/focus-entry-design.md`)와 맞는지는 읽지 못했다. `prior_tree_`가 쥐는 물러나는 tree가 한 번의 `set_tree` 동안만 사는지, 그 사이 두 번 연달아 사라진 요소를 찾을 수 있는지도 끝까지 보지 않았다. **여섯 번째:** luil이 `focus_removal::nearest`(`include/luil/ui/ui_interaction.h:449`)로 정했다. Win32 창 앱은 아직 켤 수 없다(1부 18).
- (다섯 번째) 6.7: 꺼진 단추 위의 손 모양은 앱 쪽 자동 시험이 재현했다. 고치기 전 Debug에서 정보 막대의 꺼진 단추(`d8f90c1` 앞, 시험 325개 중 2개 실패, 단언 4건 실패)와 앱 도우미·빠른 지정의 꺼진 단추·선택지(`a62046e` 앞, 시험 326개 중 3개 실패, 단언 5건 실패)의 `ui_tree::cursor_at`이 화살표가 아니었다. 묶음째 끈 적용 범위 선택 묶음의 칸도 그 뒤 앱 시험으로 재현했다(`e4e1f4f` 앞, 시험 326개 중 2개 실패, 단언 12건 실패 — 칸 가운데의 커서가 손 모양이고 칸이 켜져 있었다). luil 쪽 원인(`cursor_at`·hit test·`interactive()`가 `enabled()`를 보지 않음, 지을 때 손 모양을 거는 자리들)과 꺼진 메뉴 항목·목록 행이 손 모양이라는 것은 코드를 읽은 결론이고, luil 예제로는 실행하지 않았다. 창이 `ui_tree::cursor_at`의 값을 그대로 쓰는지(`window_surface.cpp:120-140`)도 읽은 것이다. **여섯 번째:** `7695e7d`에서도 앱 시험의 변이로 다시 재현했다 — 앱 `8f46085`에서 꺼진 컨트롤에 화살표를 거는 앱 줄을 걷자 334개 가운데 6개가 실패했다(단언 17건, luil이 짓는 컨트롤 위 13건, 2.7). 창이 `ui_tree::cursor_at`을 쓰는 자리는 `src/win32/window_surface.cpp:122-141`이다.

## 2.6 `docs/design.md`에 바뀌어야 할 문구

- 토스트 행의 "네 모서리뿐", "폭 64 고정"은 요청 13.1과 맞는다(줄 수 1은 13.1의 줄 수 항목과 맞는다). 요청이 받아들여지면 "앱이 가운데에 slot을 준다" 문구를 걷으면 된다. design.md는 줄 번호가 아니라 글로 찾는다. **여섯 번째:** 요청 13.1은 `7695e7d`에 들어왔다(`toast_corner::top_center`·`bottom_center`, `toast_config::action_width`·`max_lines`). design.md의 토스트 줄은 `bf293af`에서 이미 고쳤고(`docs/design.md:123`·`:408`, 그때의 "긴 알림" 행), 앱이 가운데 자리·여러 줄을 쓰는 것은 시안·결정이 먼저다. (바뀜, `ce3efb9`) 여러 줄은 쓴다. 그 커밋에서 토스트 줄(`docs/design.md:123`·`:408`·`:409`)을 고치고 "긴 알림" 행을 걷었다. 가운데 자리는 아직 시안·결정이 먼저다.
- 새로 더해진 항목(행 툴팁, 두 번 누르기 인식, F6 순환, 메뉴 높이, 대화상자 머리 글리프)에 대해 design.md가 "luil이 아직 받지 않는다"고 적은 곳이 있으면 이 문서의 요청 번호를 덧붙이면 된다(지금 요청 번호를 가리키는 문구는 `docs/design.md:264`의 포인터 모양 줄과 `src/presentation/app_style.h:5`뿐이고, 이 다섯 항목을 가리키는 것은 없다 — 2.4 끝의 검색). 포인터 모양 줄은 6.7이 받아들여지면 "아직 손 모양이 남는다"를, 5·6.7이 받아들여지면 선택 묶음의 칸을 앱이 끈다는 문구를 걷는다. **여섯 번째:** 다섯 항목(행 툴팁 15.1·15.2, 두 번 누르기 17.1·17.2, F6 순환 18, 메뉴 높이 19, 대화상자 머리 글리프 20.1)은 모두 `7695e7d`에 칸이 생겼다(17.1·18은 Win32 창 앱이 켤 길이 없다). 앱 주석과 design.md는 `0c7b5cc`·`bf293af`·`8f46085`에서 새 칸과 "앱은 아직 쓰지 않는다 — 시안·결정이 먼저다"를 적었다. 지금 요청 번호를 가리키는 곳은 2.4 끝 문단에 다시 적었다. 포인터 모양 줄(`docs/design.md:264`)은 `bf293af`에서 요청 5가 들어온 것에 맞춰 고쳤고, 남은 6.7 문구는 새 1부 6.7이 받아들여지면 걷는다. (바뀜, `581a7b1`) 행 툴팁(15.1·15.2)은 쓴다. 그 커밋에서 사이드바의 "[ ] 행 툴팁"을 [x]로 하고(`docs/design.md:778`), "시안과 다르게 구현한 곳"의 행 툴팁 행을 남은 차이(사이드바 체크 크기·최근 행 산출물 칸의 부분 툴팁) 행으로 바꿨다(`docs/design.md:733`). (바뀜, `738af29`) 대화상자 머리 글리프(20.1)도 쓴다. design.md의 그 `[ ]` 항목과 차이 표 행을 걷고 "대화상자 공통"에 글리프 목록을 적었다.

## 2.7 luil 7695e7d 대조 결과(2026-12-15)

luil 서브모듈을 `7695e7d8f0d2382a7dfadcda8a60ff56d44fdfc9`(2026-12-15, GitHub main)로 올린 뒤(앱 `9849230`) 앞 판 1부의 요청 72개(소항목을 하나씩 셈)를 그 판과 다시 대조했다. 앞 판 핀 `e79c480`은 역사가 다시 쓰여 `7695e7d`의 조상이 아니므로, 커밋 차이로 가르지 않고 `7695e7d`의 헤더·구현·문서·시험을 직접 읽었다. luil 파일:줄은 luil 저장소 기준 경로다. 앱 파일:줄은 `0361526` 기준이고(처음 `b0885b2`에서 적었고, 뒤 커밋이 밀어 어긋난 줄은 `aed7b40`·`0361526`에서 옮겼다. `0361526` 뒤 커밋이 민 줄은 옮기지 않았다), 2.4처럼 `views/`·`ui/`로 시작하거나 맨 파일 이름인 것은 `src/presentation/` 아래다. 이 대조 동안 luil은 읽기만 했다.

- **판정 수.** 반영 54, 다른 길로 반영 6(2.6·4.10·6.2·6.4·12.4·16.3), 일부 10(2.3·2.4·2.5·6.6·9.2·17.1·18·23·25·26.1), 빠짐 2(6.5·6.7). 2.5는 다른 길로 반영에서 일부로 다시 고쳤다(아래 "조사 정정·보탬").
- **새 1부로 간 것.** 일부·빠짐 12개는 남은 몫만 새 1부에 다시 썼다(17.1·18·26.1은 "Win32 창 앱이 `interaction_config`를 정할 길" 하나로 묶어 1부 18). 2.5는 처음 일부로 판정해 1부에 썼으나 뒤에 다른 길로 반영으로 고치고 1부에서 뺐다가, 포인터로 고른 메뉴 항목의 문맥에 명령을 시킨 자리가 실리지 않는 것을 임시 시험으로 보고 다시 일부로 고쳐 그 몫만 1부 2.5에 새로 썼다(아래 "조사 정정·보탬"). 반영·다른 길로 반영 가운데 받은 칸을 쓰려다 남는 몫이 드러난 4.9·8.1·8.3·12.4(13.3의 색 선택자 포함)·20.4도 새 요청 글로 남겼다. 새 요청 27(경로 줄임: 마지막 이름을 통째로 남기기, 27.1은 알림·정보 막대의 쓰임)과 28(문자열 툴팁의 줄 바꿈과 최대 폭)은 경로 표시 고침(`9dcd5e1`·`b0885b2`)에서 나왔다. 29(읽기만 하는 커스텀 툴팁이 누름과 휠을 뒤 화면에 넘기기)는 뒤에 마우스 뒤로·앞으로 단추의 검토(`1971adb`)에서 나왔다. 앱에 쓸 자리가 없는 것은 1부에 쓰지 않았다.
- **판정 낱말.** "반영"은 요청한 쓰임이 공개 API나 기본 동작으로 들어온 것, "다른 길로 반영"은 요청과 다른 모양(다른 API, 주석으로 정한 규약, 인자로 받는 값)으로 같은 쓰임이 풀린 것, "일부"는 한 몫이 남은 것, "빠짐"은 들어온 것이 없는 것이다.
- **앱에서 한 일의 낱말.** "씀"은 이번에 쓰기 시작했거나 우회를 걷은 것이다. "기본값으로 들어옴"은 앱 코드를 바꾸지 않고 판 올림으로 동작이 바뀐 것이다. "안 씀(시안·결정)"은 쓰면 화면이 바뀌어 시안과 결정이 먼저인 것이고, 앱 주석이나 design.md에 "앱은 아직 쓰지 않는다 — 시안·결정이 먼저다"로 적었다(`0c7b5cc`·`bf293af`·`8f46085`·`3c056e9`, 괄호 안이 그 자리). "안 씀(보류)"은 쓸 수 있으나 이번 범위 밖이거나 남은 몫이 있어 미룬 것이고, "다음에 쓸 후보"는 조사가 쓰기를 권한 것이다. "안 씀(쓸 자리 없음)"은 앱에 그 쓰임이 없는 것이다.
- **확인 방법의 낱말.** "컴파일"은 공개 이름의 컴파일 탐침, "음성 컴파일"은 없다고 판정한 이름이 컴파일 오류가 나는지 본 것, "시험"은 앱 시험(괄호 안의 재현은 고치기 전 실패, 변이는 고친 줄을 걷었을 때 실패), "읽음"은 소스·문서를 읽은 것, "계산"은 손으로 셈한 것이다. "앱"은 실제 앱을 띄워 본 확인이다. 대개 UI Automation으로 읽고 조작했다(다른 작업의 앱 확인 결과를 옮겼다. 별도 데스크톱, 배율 1, 표시한 곳은 배율 2). 창을 화면 캡처해 픽셀을 읽은 확인(6.6)도 이 낱말로 적고 그 배율을 괄호에 적었다. 괄호 안이 본 것이다. 자세한 것은 표 아래에 있다.

| 요청 | luil 판정 | luil 근거(API·커밋) | 앱에서 한 일 | 확인 방법 |
| --- | --- | --- | --- | --- |
| 1 아이콘 토글·컨텍스트 메뉴 | 반영 | `button_config::toggle`, `access_command::show_context_menu`, `key_code::context_menu` (`9768429d`) | 씀: 메뉴 키가 키보드 메뉴로 가므로 도움말 줄을 고치고 메뉴 키·ShowContextMenu 시험을 더함(`e8aaa2c`). 토글은 안 씀(시안·결정, `views/view_parts.h:189-191`) | 컴파일·시험(변이)·앱(ShowContextMenu가 표 행 메뉴를 연다 — 2.6 행) |
| 2.1 Enter·Space 가르기 | 반영 | `action_origin`(`keyboard_enter`·`keyboard_space`·`keyboard`·`assistive_technology`·`keyboard_context_menu`), `ui_action_context::origin`, `virtual_list_config::activate_with`, `virtual_list_pick_factory` (`9b37fbbd`·`7d12d30f`·`836cb5b5`) | 씀: 표의 행 메뉴가 `origin`으로 키보드 메뉴를 가른다(`9849230`, `views/artifact_table.cpp:934`). `activate_with`는 안 씀(시안·결정, `views/artifact_table.cpp:921-922`) | 컴파일·시험(변이) |
| 2.2 목록 행 가운데 누름 | 반영 | `virtual_list_config::middle_click` (`9b37fbbd`) | 안 씀(쓸 자리 없음): 표에 가운데 누름 설계가 없다. 크기 지도는 자기 요소의 `ui_trigger::middle_click`을 이미 쓴다(`ui/treemap_element.cpp:265`) | 컴파일 |
| 2.3 뒤로·앞으로 단추 | 일부 → 1부 2.3 | 마우스 `pointer_button::back`·`forward`, `ui_trigger::back_click`·`forward_click` (`cd822255`·`b39a1773`). 키보드의 브라우저 키는 "아직 옮기지 않는다"(`docs/concepts/interaction.md:13`) — 이름 없이 플랫폼 대역 값으로 정책에 오고 `back_click`·`forward_click`으로 가지 않는다(`src/win32/surface_input.cpp:238-244`) | 씀: 작업 영역 틀과 메뉴 막대 줄(`46b876d`, `views/view_parts.cpp`의 `set_side_button_commands`), 여러 줄 툴팁의 글(`1971adb`)에 두 액션을 단다 | 컴파일·읽음·시험·앱(띄운 앱의 창에 `WM_XBUTTON*` 메시지를 보내 크기 지도·표·메뉴 막대 줄·요약 막대에서 뒤로·앞으로 가는 것, 끌면 취소되는 것, 대화상자 위에서 아무 일 없는 것을 봄. 배율 1·1.5. 진짜 마우스로 누르지는 않았고, 툴팁 상자 안의 누름은 시험으로만 봄) |
| 2.4 요소 안 칸별 hover·툴팁·접근성 | 일부 → 1부 2.4 | `ui_element::set_regions`·`region_at`, `ui_region`(`key`·`bounds`·`tooltip`), `interaction_snapshot::hovered_region` (`9ab27cc5`·`4e7b779a`·`56b8889e`). 보조 기술의 칸 항목은 아직 없다(`docs/region-hover-design.md:23`) | 안 씀(보류): 접근성 몫이 없어 칸 요소(`tile_element`)를 걷을 수 없다 | 컴파일·읽음 |
| 2.5 명령을 시킨 자리 | 일부 → 1부 2.5 | `ui_action_context::focused`·`focused_surface`, `ui_element::preserves_pointer_focus` (`9b37fbbd`·`7d12d30f`). 메뉴의 끝 항목은 `select(key)` 뒤 같은 문맥으로 `after_select`를 부르고, 그 문맥의 `element`가 고른 항목(`{menu_item, key}`)이다(`src/ui/menu_element.cpp:33`·`:46-59`). 요청한 짝(`menu_select_context`)은 없다. 메뉴 popup 항목에는 누름의 초점 보존이 없어 포인터로 고르면 `focused`가 빈 id다(`src/ui/menu_element.cpp:41`, `src/ui/ui_interaction.cpp:1529-1565`) | 안 씀(시안·결정): 메뉴 막대에서 키로 고른 명령은 `after_select` 문맥으로 초점을 돌려줄 수 있다. 포인터로 고른 명령은 메뉴 popup 도우미가 지은 그대로는 자리를 알 수 없다(popup 뿌리를 다시 지어 초점 보존을 걸면 메울 수 있으나 도우미의 일을 되풀이한다. 코드로 읽음, 1부 2.5). 명령 찾기는 앱이 열 때 검색 칸에 초점을 주므로 연 자리를 열 때 기억해야 한다(앱 주석 `intents.h`의 `run_command_intent::origin`, `docs/design.md` 도움말의 "열릴 때 초점", `3c056e9`에서 고치고 이번에 포인터 경로를 갈라 다시 고침) | 컴파일·음성 컴파일·읽음·시험(임시: popup 항목을 포인터로 눌러 `focused`가 빈 id임을 봄, 결과를 적고 걷음) |
| 2.6 컨텍스트 메뉴 키의 지금 칸 | 다른 길로 반영 | `context_menu_target`, `ui_element::keyboard_context_menu_target`, `action_origin::keyboard_context_menu` (`6d7d11d5`). 가상 목록은 커서 행의 행 메뉴로 먼저 보낸다 | 씀: 표의 Shift+F10·메뉴 키를 새 길로 받고 가려진 행은 흘려 보인다(`9849230`, `views/artifact_table.cpp:931-937`). 목록 자신의 우클릭(`table_menu_key_host`)은 보조 기술의 ShowContextMenu 자리로 남는다(`e8aaa2c`). 크기 지도의 칸 겨냥 우회는 그대로 | 컴파일·시험(변이)·앱(1440×900. 창 밖에 지어진 표 행에 ShowContextMenu를 보내자 표가 60 흘러 그 행이 들어와 골라지고 메뉴가 그 행 세로 가운데에 섰다. 화면 안 행은 흘리지 않고 그 행 가운데에 섰다. 지어지지 않은 행과 루트를 고른 채 아래쪽 행에 여는 경우는 앱으로 보지 않았다) |
| 3 메뉴 항목 표현력 | 반영 | `menu_item_kind::header`, `menu_trailing_kind`(`shortcut`·`detail`), `menu_item_config::mixed`·`description`·`trailing_kind`, `menu_config::separate_mark_column` (`967fd84e`·`f8afc584`) | 씀: 부가 정보를 `menu_trailing_kind::detail`로 단다(`50a43de`, `commands.cpp:432-434`·`:211`). 묶음 제목·일부 상태·설명 줄·표식 칸 나눔은 안 씀(보류) | 컴파일·시험(재현·변이) |
| 4.1 머리글 열 구분선 | 반영 | `table_header_separators`(`all`·`resizable_only`·`none`), `table_config::header_separators` (`5d8ca47a`·`309d90b3`) | 안 씀(쓸 자리 없음): 기본 `all`이 지금 그림이다 | 컴파일 |
| 4.2 열 접근 이름 | 반영 | `table_column::access_name`, `table_column_access_name` (`5d8ca47a`·`309d90b3`) | 안 씀(보류, 다음에 쓸 후보) | 컴파일 |
| 4.3 열별 여백·가운데 정렬 | 반영 | `column_align::center`, `table_column::cell_padding`, `table_column_padding` (`5d8ca47a`·`309d90b3`) | 안 씀(시안·결정, `docs/design.md:732`) | 컴파일 |
| 4.4 머리글 칸 내용 | 반영 | `table_config::build_header`, `table_header_builder` (`13d89009`·`bcebd6c4`) | 안 씀(시안·결정, `docs/design.md:295`) | 컴파일 |
| 4.5 행별 접근 역할 | 반영 | `virtual_list_item::role`, `virtual_list_item_role` (`4b3e88fd`·`81865975`·`b3e5d259`) | 안 씀(보류, 다음에 쓸 후보 — 사이드바 구분선 항목) | 컴파일 |
| 4.6 남는 폭을 채우는 열 | 반영 | `table_column::weight`, `table_column_widths` (`6962e2f8`·`486733f2`·`468aa93b`) | 안 씀(보류, 다음에 쓸 후보) | 컴파일 |
| 4.7 정렬 글리프 | 반영 | `table_sort_glyphs`, `table_config::sort_glyphs` (`b712974e`) | 안 씀(보류, 다음에 쓸 후보) | 컴파일 |
| 4.8 직접 지은 칸의 시작 자리 | 반영 | `table_config::inset_built_cells` (`2bcff789`) | 안 씀(시안·결정, `views/artifact_table.cpp:472-473`) | 컴파일 |
| 4.9 체크 열 | 반영(남은 몫 → 1부 4.9) | `check_state::none`, `table_check_space`(`toggle`·`ignore`), `table_config::check_space` (`66559efb`) | 안 씀(보류): 상자 없는 행의 표식과 상자의 이름·툴팁을 정할 길이 없다(까닭은 `docs/design.md:735`) | 컴파일·읽음 |
| 4.10 배치 전 막대 묻기 | 다른 길로 반영 | `table_scrollbars`, `table_scrollbars_for` — 본문 높이를 인자로 받는다 (`788a1b56`) | 안 씀(보류, 다음에 쓸 후보) | 컴파일 |
| 5 선택 묶음 칸별 비활성 | 반영 | `choice_item::enabled`, `ui_element::set_parent_enabled` — 배치에서 칸을 묶음과 함께 끈다 (`9bf611d6`·`4a652cb9`) | 씀: 칸 끄기 중복을 걷음(`0c7b5cc`, `views/view_parts.cpp:294-300`). 칸 커서는 6.7이라 그대로 | 컴파일·시험(변이) |
| 6.1 메뉴 구분선 반 픽셀 | 반영 | 구분선 두께를 `max(1, round(scale))`로 (`1f2caa59`) | 기본값으로 들어옴 | 읽음 |
| 6.2 목록 hover 바탕 모양 | 다른 길로 반영 | `row_fill_shape`(`selection`·`full`), `virtual_list_config::hover_shape`, `draw_row_fill` (`9647eb00`) | 기본값으로 들어옴(기본이 고른 행과 같은 모양) | 컴파일 |
| 6.3 불투명 자식의 끌어 놓기 가림 | 반영 | `ui_element::set_drop_transparent`, `drop_hit_test` (`883e739e`) | 안 씀(보류, 다음에 쓸 후보 — 크기 지도의 끌어 놓기 받기) | 컴파일 |
| 6.4 선택 묶음 칸 id | 다른 길로 반영 | 규약을 헤더 주석으로 적음(`include/luil/ui/choice_group_element.h:48-50`, `96de52b7`) | 안 씀(쓸 자리 없음): 앱은 규약대로 짓는다 | 읽음 |
| 6.5 UIA 쓰기 약 2초 | 빠짐 → 1부 6.5 | — | 앱 우회 없음 | 읽음·앱(`7695e7d`에서 다시 잼: Toggle 2006~2016, Invoke 2000~2014, Select 2002~2016, Expand·Collapse 2000~2016, ShowContextMenu 2007 ms. 앞 판 Toggle 2008~2017과 같다. 읽기는 빈 왕복 31.6~63.6, 이름 읽기 0.14~0.18 ms) |
| 6.6 입력 칸 테 번짐 | 일부 → 1부 6.6 | `draw_inset_border`로 테를 상자 안에 긋는다 (`985675aa`). 두께·자리를 물리 픽셀에 맞추지 않는다(`src/ui/draw_primitives.cpp:208-219`) | 기본값으로 들어옴. 라이트 입력 칸 테의 바깥 쪽 대비가 배율 1·1.5·2에서 3.32·3.15·3.64:1로 3:1을 넘었으나, 비켜 놓인 변은 두 줄로 번진다(1.5의 왼쪽 변) | 컴파일·읽음·계산·앱(Release 앱 화면 캡처의 테 픽셀, 배율 1·1.5·2) |
| 6.7 꺼진 요소의 손 모양 커서 | 빠짐 → 1부 6.7 | — | 우회 그대로(꺼진 컨트롤에 화살표를 건다) | 시험(변이)·읽음 |
| 7.1 접근 키 밑줄 정책 | 반영 | `menu_config::show_access_underline`, `make_submenu_popup` (`158468e7`) | 씀: 하위 메뉴 밑줄을 연 방법에 맞춤(`50a43de`, `views/menu_bar_row.cpp:178`) | 컴파일·시험(재현) |
| 7.2 막대 항목 강조 높이 | 반영 | `menu_bar_config::item_inset` (`158468e7`) | 안 씀(보류): 얻는 것은 위아래 2px의 누름 자리이고 메뉴 자리가 바뀌어 디자인 판단이 따른다 | 컴파일 |
| 7.3 하위 메뉴 놓기 도우미 | 반영 | `make_submenu_popup`, `menu_element::item_top` (`158468e7`) | 안 씀(보류, 다음에 쓸 후보 — `submenu_y` 손계산) | 컴파일 |
| 8.1 앞 조각 고정 | 반영(남은 몫 → 1부 8.1·8.3) | `breadcrumb_config::pinned_leading` (`e963e55d`) | 안 씀(보류): 고정 조각의 굵기·지금 자리 몫이 남았다 | 컴파일 |
| 8.2 맞춤 폭에서 접힘 | 반영 | `stack_item::fit`·`shrink`, `breadcrumb_element::width_for` (`e963e55d`·`740638ff`) | 씀: `stack_item::shrink`를 대화상자의 경로 줄에(`9dcd5e1`, `views/delete_dialogs.cpp:214-215`, `views/quick_rule_dialog.cpp:463`, `views/rules_dialog.cpp:1522`). 경로 막대의 우회는 그대로 | 컴파일·시험(재현)·앱(빠른 지정의 대상 상자·패턴 칩·범위 힌트와 삭제 확인의 경로 칸이 긴 경로의 가운데를 줄여 끝 폴더 이름을 남겼다. 접근 도움말은 줄이지 않은 글이다 — 대상 상자는 절대 경로, 삭제 확인 경로 칸은 연 폴더 기준 상대 경로, 패턴 칩은 전체 패턴) |
| 8.3 조각 앞 글리프 | 반영(남은 몫 → 1부 8.1·8.3) | `breadcrumb_segment::glyph`·`access_name` (`e963e55d`) | 안 씀(보류): 글리프 크기와 조각 툴팁이 없다 | 컴파일 |
| 8.4 지금 자리 칩 | 반영 | `breadcrumb_config::current_background` (`e963e55d`) | 안 씀(쓸 자리 없음): 칩을 쓰지 않는다 | 컴파일 |
| 9 정보 막대 한 줄 배치 | 반영 | `info_bar_layout`(`stacked`·`inline_text`), `info_bar_config::layout`·`minimum_height` (`0ecac141`) | 안 씀(보류): 지금 시안이 위아래 배치다 | 컴파일 |
| 9.1 동작 단추 끄기 | 반영 | `info_bar_config::action_enabled`·`action_tooltip` (`69e4c95d`) | 씀: 켜진 동작 단추의 툴팁을 `action_tooltip`으로(`168c6c0`). `action_enabled`는 안 씀 — 꺼도 손 모양 커서가 남아(1부 6.7) 찾아 끄는 우회가 그대로 필요하다 | 컴파일·시험·앱(막대 [목록 보기]의 접근 도움말. 배율 1·1.5. 툴팁이 뜬 모습은 보지 않음) |
| 9.2 닫기 단추 끄기 | 일부 → 1부 9.2 | `info_bar_config::close_access_name`만 (`b9c24984`). 닫기 단추를 끄는 칸은 없다 | 우회 그대로 | 컴파일·음성 컴파일·읽음 |
| 10 글자 그리기 품질 정책 | 반영 | `text_render_policy`, `set_text_render_policy` (`5b1334b3`·`881b7990`) | 안 씀(쓸 자리 없음): 회색조 요구가 없다 | 컴파일 |
| 11 logic thread의 UI 명령 | 반영 | `app_host::post_app_ui_command`·`post_capture_command`, `capture_command` (`53610a43`) | 안 씀(쓸 자리 없음) | 컴파일 |
| 12.1 글자 단추 치수 | 반영 | `text_button_config`의 `content_align`·`font_size`·`glyph_size`·`padding`·`minimum_width`·`trailing_text` (`56a2d264`) | 안 씀(쓸 자리 없음): 치수를 바꿀 자리가 없다 | 컴파일 |
| 12.2 체크 상자 크기·모서리 | 반영 | `check_config::box_size`·`corner_radius` (`56a2d264`) | 안 씀(쓸 자리 없음): 기본이 시안이다 | 컴파일 |
| 12.3 토글 칩 글리프·견본 | 반영 | `check_config::chip_glyph`·`chip_swatch` (`56a2d264`) | 안 씀(쓸 자리 없음): 범례 칩 모양이 다르다 | 컴파일 |
| 12.4 배지 범주 색 | 다른 길로 반영(남은 몫 → 1부 12.4) | `badge_config::tone_color` — literal 설정을 위해 함수 포인터 (`56a2d264`) | 안 씀(쓸 자리 없음): 배지 모양이 시안과 다르다. 선택자가 캡처를 받지 못하는 몫은 1부 12.4 | 컴파일 |
| 12.5 글자 단추 줄임 | 반영 | `text_button_config::elide`, `label_config::elide`, `draw_text_within`, `elide_text_as`, `stack_item::shrink` (`935a5a95`) | 안 씀(시안·결정, `views/artifact_table.cpp:689-692`) | 컴파일 |
| 12.6 라이트 입력 칸 테두리 대비 | 반영 | 내장 라이트 `input_border`가 `#1f1f1f80`(`assets/style.json:48`) (`61ca09c2`·`985675aa`) | 씀: 앱 스타일 덮기를 걷음(`9849230`) | 읽음·시험 |
| 13.1 toast | 반영 | `toast_config::action_width`·`max_lines`·`action_tooltip`, `toast_corner::top_center`·`bottom_center`, `toast_element::action_width_for`·`height_for` (`c96cd65e`·`740638ff`) | 씀(`ce3efb9`: max_lines 3, 장마다 height_for). 가운데 자리·`action_width`·`action_tooltip`은 안 씀(시안·결정, `views/toasts.cpp:315-317`) | 컴파일·시험(재현·변이)·앱(없는 최근 폴더를 연 알림이 세 줄 420×77로 섰고 [빼기] 64×24는 세로 가운데다. 배율 2에서 840×154. 접근 이름은 줄이지 않은 전체 글. 세 줄에도 넘친 경로는 마지막 줄 끝이 잘렸다 — design.md에 적힌 동작) |
| 13.2 입력 칸 꼬리 글·경고 | 반영 | `text_input_config::trailing_text`·`warning`·`warning_text`, `text_input_element::trailing_width_for` (`affe8842`·`42189e0c`) | 안 씀(쓸 자리 없음): 시안이 placeholder다 | 컴파일 |
| 13.3 진행 막대 구간 | 반영(색 선택자 몫 → 1부 12.4) | `progress_segment`(`value`·`color`·`label`), `progress_config::segments`·`tone` (`50bde6e7`) | 안 씀(시안·결정, `docs/design.md:125`) | 컴파일 |
| 14 caption | 반영 | `caption_config::application_icon_color`·`subtitle`, `caption_ui_metrics::app_button_width` (`f98ad076`) | 안 씀(보류, 다음에 쓸 후보 — 아이콘 색) | 컴파일 |
| 15.1 툴팁이 누름을 넘김 | 반영 | `ui_element::set_tooltip_passthrough` (`6a904620`) | 씀(`581a7b1`): 표 이름 칸(줄이지 않은 이름), 묶음 행의 이름·개수 라벨, 보호 행 자물쇠(`views/artifact_table.cpp:315-316`·`:385`·`:492-496`). 규칙 칸은 시안에 툴팁이 없어 달지 않는다 | 컴파일·시험(재현·변이)·앱(표 이름 칸의 도움말이 줄이지 않은 상대 경로이고 꼬리가 없다. 깊은 경로에서 칸 글이 가운데 줄어도 도움말은 전체다. 묶음 제목의 도움말은 작업 영역 이름) |
| 15.2 목록·표 행 툴팁 | 반영 | `virtual_list_item::tooltip` (`6a904620`) | 씀: 규칙·예외 목록 행(`9dcd5e1`, `views/rules_dialog.cpp:824`), 사이드바 작업 영역·"전체" 행과 시작 화면 최근 행(`581a7b1`, `views/workspace_sidebar.cpp:571`·`:576`, `views/welcome_view.cpp:792`) | 컴파일·시험(재현)·앱(작업 영역 행의 도움말 "<경로> — CMake 작업 영역 · 후보 2개", "전체" 행 "<연 폴더> — 모든 작업 영역의 후보를 함께 봅니다", 최근 행 "<경로> 열기", 빼기 단추 "목록에서 빼기 (Delete)") |
| 15.3 탭·동작 단추·링크 툴팁 | 반영 | `tab_item::tooltip`, `info_bar_config::action_tooltip`, `toast_config::action_tooltip`, `markdown_config::link_tooltip` (`bf21aa56`) | 씀: 도움말 탭 셋과 막대 [목록 보기]의 툴팁(`168c6c0`). `toast_config::action_tooltip`(13.1 행)과 `markdown_config::link_tooltip`은 안 씀(시안·결정, `views/help_dialog.cpp:176-177`) | 컴파일·시험·앱(도움말 탭 셋의 접근 도움말. 배율 1·1.5. 툴팁이 뜬 모습은 보지 않음) |
| 16.1 접근 이름 앞세우기 | 반영 | `ui_element::explicit_access_name`, `dialog_caption_config::close_access_name`, `info_bar_config::close_access_name` (`b9c24984`) | 씀: 드롭다운 placeholder를 걷고 `set_access_name`(`50a43de`, `views/settings_dialog.cpp:560`, `views/quick_rule_dialog.cpp:298-299`). 대화상자 닫기의 `close_access_name`은 안 씀(시안·결정, `docs/design.md:436`) | 컴파일·시험(재현·변이) |
| 16.2 구조 요소 역할 | 반영 | `ui_element::set_access_role` (`b9c24984`) | 안 씀(시안·결정, `views/view_parts.h:84-85`) | 컴파일 |
| 16.3 머리글·손잡이 UIA 동작 | 다른 길로 반영 | `access_sort`, `access_info::sort`, `table_config::resize_column_to` (`bcebd6c4`) | 안 씀(보류, 다음에 쓸 후보 — 열 폭 값 쓰기) | 컴파일 |
| 16.4 안쪽 숨기기 | 반영 | `ui_element::set_access_leaf` (`114f59d7`·`9fdab0fd`·`2ba548ae`) | 안 씀(시안·결정, `views/view_parts.h:106-107`) | 컴파일 |
| 17.1 두 번 누르기 수식 키 | 일부 → 1부 18 | `interaction_config::double_click_with_modifiers` (`4686fe44`). Win32 창 앱은 켤 길이 없다 | 안 씀(보류): 켤 길이 없다 | 컴파일·음성 컴파일·읽음 |
| 17.2 분할 손잡이 두 번 누르기 | 반영 | `split_handle_config::reset` (`c524c9ac`·`c627669b`) | 안 씀(시안·결정, `cleaner_driver.h:425-427`) | 컴파일 |
| 17.3 키 한 칸 | 반영 | `split_handle_config::key_step`·`key_page_step` (`c524c9ac`) | 안 씀(쓸 자리 없음): 기본 간격으로 충분하다 | 컴파일 |
| 18 F6 영역 순환 | 일부 → 1부 18 | `ui_element::set_focus_region`, `ui_tree::next_focus_region`, `interaction_config::region_cycle_keys` (`311f5d74`·`6718d6f9`). `interaction_controller::move_focus_region`은 private이고 Win32 창 앱은 키를 켤 길이 없다 | 안 씀(보류): Win32 창 앱이 키를 켤 길이 없다(앱 주석 `cleaner_driver.cpp:6290-6291`) | 컴파일·음성 컴파일·읽음 |
| 19 긴 메뉴 | 반영 | `menu_config::maximum_height`·`scroll_offset`, `menu_popup_config::fit_to_limit` (`a62c9d1f`·`13a67ba6`·`e67bda85`·`6f0f998e`) | 안 씀(시안·결정, `views/main_view.cpp:888-889`) | 컴파일 |
| 20.1 대화상자 머리 글리프 | 반영 | `dialog_caption_config::glyph`·`glyph_color` (`4a652cb9`) | 씀: 도움말·규칙·예외 관리·설정·빠른 지정의 머리(`738af29`, `views/view_parts.cpp`의 `set_caption_glyph`) | 컴파일·시험·앱(다섯 대화상자의 머리에 글리프가 서고 열지 못한 폴더 목록에는 없음. 어두운 테마 배율 1, 산출물로 지정을 뺀 넷은 밝은 테마 배율 1.5도 봄) |
| 20.2 코드 글꼴과 폭 | 반영 | `label_config::face`, `text_input_config::face`, 글꼴 종류를 받는 `measure_context::text_width` (`6ac114c6`·`b14f1bc0`) | 안 씀(시안·결정, `views/view_parts.h:363-368`, `docs/design.md:725`) | 컴파일 |
| 20.3 선택 묶음 칸 여백 | 반영 | `choice_group_config::segment_padding` (`4a652cb9`) | 안 씀(시안·결정, `docs/design.md:723`) | 컴파일 |
| 20.4 탭 내용 맞춤 폭·배지 자리 | 반영(남은 몫 → 1부 20.4) | `tab_width_mode`, `tab_badge_placement`, `tab_bar_config::width_mode`·`max_tab_width`·`badge_placement` (`99ea335f`·`d7947250`) | 안 씀(보류): 배치 전에 막대 전체 폭을 물을 길이 없다 | 컴파일 |
| 21 큰 선택 비용 | 반영 | `virtual_list_selection_view`, `virtual_list_selection_of`·`virtual_list_selection_all_except`, `virtual_list_config::selection_view` (`78e2996d`·`7de78987`) | 안 씀(보류): 판 올림만으로 비용의 큰 몫이 준다고 읽었다. 다시 재고 정한다 | 컴파일 |
| 22 화면 배율 재정의 | 반영 | `win32::window_config::scale_override`, 환경 변수 `LUIL_SCALE` (`e24c519f`·`ad22f04f`·`ab9ca5ff`·`fa16893a`) | 안 씀(쓸 자리 없음): 환경 변수로 충분하다 | 컴파일 |
| 23 창 없이 그리기 | 일부 → 1부 23 | `render_options`, `render_frame` (`0ad0513b`·`17f123d2`). 코드 글꼴을 정하는 `set_configured_fonts`는 비공개다 | 안 씀(보류): 코드 글꼴을 정할 공개 길이 없어 시험은 비공개 헤더를 계속 읽는다(앱 주석 `tests/path_elision_tests.cpp:38-40`, `tests/snapshot_tests.cpp:15-18`) | 컴파일·음성 컴파일·읽음 |
| 23.1 창 없는 글 폭 | 반영 | `scoped_registry_font_fallback` (`0ad0513b`·`17f123d2`) | 안 씀(보류, 다음에 쓸 후보 — `hangul_safe_width`, `tests/states_tests.cpp:428`) | 컴파일 |
| 24 글꼴 대체 목록 | 반영 | `set_ui_fallback_families` (`c861ec9a`·`81540e25`) | 안 씀(보류, 다음에 쓸 후보) | 컴파일 |
| 25 받는 키 목록 | 일부 → 1부 25 | `ui_element::key_hints`, `key_hint` (`c4e7e68e`). 수식 키 없는 키는 싣지 않는다(`docs/key-propagation-design.md:69`) | 안 씀(보류): 답하는 키가 둘뿐이다 | 컴파일·읽음 |
| 26 초점 되돌리기 대체 자리 | 반영 | `ui_element::set_focus_return_fallbacks`, 대화상자 설정의 `focus_return_fallbacks` (`761d0cb3`) | 안 씀(보류): driver가 같은 결과를 내고 시험이 지킨다 | 컴파일 |
| 26.1 사라진 초점 | 일부 → 1부 18 | `focus_removal`(`clear`·`nearest`), `interaction_config::focus_on_removal` (`761d0cb3`). Win32 창 앱은 켤 길이 없다 | 안 씀(보류): 켤 길이 없다 | 컴파일·음성 컴파일·읽음 |

### 판 올림이 강제한 고침과 그 뒤 앱 고침

모두 로컬 커밋이고 push하지 않았다. 시험 수는 그 커밋에서 돌린 Debug 시험(`wsc_tests`)이다. 문서만 고친 `bf293af`·`46ec198` 말고는 모두 Debug 시험 빌드와 소스 스타일 검사(158개)를 통과했다.

| 커밋 | 갈래 | 한 일 | 확인 |
| --- | --- | --- | --- |
| `9849230` | 판 올림 | 서브모듈 `e79c480` → `7695e7d`. 내장 입력 칸 테두리(12.6)에 맞춰 앱 스타일 덮기를 걷고, 입력 칸이 아닌 테는 시안 상수 `light_quiet_border`로 둠. 새 luil이 표 목록의 Shift+F10을 커서 행의 행 메뉴로 먼저 보내므로, 키로 온 문맥이면 앱의 커서 행 규칙으로 행을 고르고 가려진 행은 흘림(2.6) | 330개 0 실패. 변이: 키 문맥 갈래나 driver의 흘리기를 끄면 `tests/access_tests.cpp:1641`·`:1643` 실패 |
| `50a43de` | 판 올림 | 새 luil이 메뉴 오른쪽 글을 단축키로 알려 부가 정보를 `menu_trailing_kind::detail`로(3), 포인터로 연 막대의 하위 메뉴 밑줄을 연 방법대로(7.1), 드롭다운이 placeholder를 도움말로 읽어 이름이 두 번 읽히던 것을 `set_access_name`으로(16.1) | 고치기 전 7곳 실패 재현, 변이, 333개 0 실패 |
| `e8aaa2c` | 판 올림 | 메뉴 키가 키보드 메뉴로 가므로(1) 도움말 우클릭 줄을 "Shift+F10 또는 메뉴 키"로. 메뉴 키·ShowContextMenu 시험을 더함 | 변이: `table_menu_key_host`를 끄면 목록 자리 ShowContextMenu 단언 실패. 334개 0 실패 |
| `0c7b5cc` | 정리 | 선택 묶음 칸 끄기 중복을 걷음(5). `7695e7d`에서 틀린 "luil에 없다" 주석을 고치고 "앱은 아직 쓰지 않는다 — 시안·결정이 먼저다"를 적음 | 변이: 칸 끄기 줄을 빼도 꺼진 칸 단언 통과. 334개 0 실패 |
| `bf293af` | 문서 | `docs/design.md`의 luil 한계 글을 `7695e7d`에 맞춤 | 문서 스타일 검사(9개) 통과 |
| `8f46085` | 문서 | 남은 주석에 새 칸을 적고, 표 체크 열의 남은 까닭(`docs/design.md:735`)과 인용 줄을 바로잡음 | 334개 0 실패, 문서 스타일 검사 통과 |
| `9dcd5e1` | 경로 표시 | 끝이 잘리던 경로를 가운데 줄임으로 바꿔 끝 폴더 이름을 남김. `stack_item::shrink`(8.2)와 `virtual_list_item::tooltip`(15.2)을 처음 씀. 새 시험 6개(`tests/path_elision_tests.cpp`) | 고치기 전 새 시험 6개 모두 실패, 340개 0 실패 |
| `b0885b2` | 경로 표시 | 크기 지도 툴팁의 근거 줄이 꼬리를 남기고 끝 폴더 이름도 보이게 함(`treemap_cell::tooltip_note_span`) | 줄일 부분을 비운 판에서 실패, 340개 0 실패 |
| `46ec198` | 문서 | 시안에 여러 줄 알림(`StatesV2`, 이 보드만 1280×900), 결과 카드 머리 아래 경로 줄(`Result`), 도움말 우클릭 줄 "Shift+F10 또는 메뉴 키"(`HelpShortcuts`·`HelpShortcutsLight`)를 그림 | 바뀐 생성 보드 셋만 다시 뽑힘, 미리보기 넷 눈 확인, 문서 스타일 검사 통과 |
| `ce3efb9` | 경로 표시 | 긴 알림이 줄을 바꿔 세 줄까지 보임(13.1 `max_lines` 3). `place_toasts`가 장마다 `height_for`로 높이를 재고 대화상자 띠·틈 판정에 씀. 새 시험 4개 | 고치기 전 새 시험 3개에서 단언 19건 실패, 변이(자리 고르기 높이를 40 고정)에서 단언 51건 실패, 344개 0 실패 |
| `581a7b1` | 행 툴팁 | 사이드바 작업 영역·"전체" 행과 시작 화면 최근 행에 시안의 행 툴팁(15.2), 표 이름 칸에 누름을 넘기는 칸 툴팁(15.1). 툴팁 때문에 누름을 가로채던 묶음 행의 이름·개수 라벨과 보호 행 자물쇠도 넘기게 함. 새 시험 3개와 스캔 중 사이드바 단언 | 고치기 전 새로 쓰거나 단언을 더한 시험 4개에서 단언 27건 실패, 변이(표의 누름 넘기기 넷을 끔)에서 단언 31건 실패, 347개 0 실패 |
| `5a26585` | 표 메뉴 | 키(Shift+F10·메뉴 키)와 보조 기술(ShowContextMenu)로 연 표 행 메뉴가 가려진 행을 흘려 들이고, 연 뒤의 그 행 자리에 섬(2.6). 키는 커서 행(없으면 맨 위의 다 보이는 행), 보조 기술은 받은 항목의 행이다. 창 밖에 지은 커서 행과 아직 짓지 않은 행(probe)도 시험함 | 고치기 전 새 시험에서 단언 24건 실패, 변이(커서가 없을 때 첫 행)에서 단언 36건 실패, 348개 0 실패 |
| `d220927` | 글자 크기 | 규칙 미리 보기의 문장이 글자 크기를 키워 두 줄이 되어도 범위 줄과 겹치지 않게, 묶음을 맞춤 높이로 쌓음 | 고치기 전 새 시험에서 단언 5건 실패(겹침 2·14·26px), 349개 0 실패 |
| `495d8bc` | 행 툴팁 | 시작 화면 최근 행의 빼기 단추 툴팁을 시안처럼 "목록에서 빼기 (Delete)"로. 접근 이름은 "목록에서 빼기" 그대로 | 고치기 전 툴팁 단언 1건 실패, 349개 0 실패 |
| `3c056e9` | 문서 | 설계 문서·주석의 틀린 luil 전제(메뉴의 `after_select` 문맥, 2.5)와 앱 글꼴에서 참이 아닌 주장을 바로잡고, 남은 문제(표 두 번 누르기, 툴팁 근거 끝 이름의 줄임)를 적음 | 349개 0 실패, 문서 스타일 검사 통과 |

### 앱 확인 뒤 고침

앱 확인(실제 앱, UI Automation)과 그 뒤의 검토가 찾은 것을 고친 로컬 커밋이다. push하지 않았다. 시험 수는 그 커밋에서 돌린 Debug 시험(`wsc_tests`)이고, 소스·docs 스타일 검사도 함께 통과했다. luil 요청과 닿는 것은 2.5(`7c57ccf`가 판정을 일부로 다시 고침, 마지막 문서 고침이 호출하는 쪽 우회와 그 비용을 보탬), 2.6(`1455014`, 남은 경우), 6.6(`f75b513`·`c7895a0`, 화면 측정), 8.1(`97ff510`, 조각 툴팁을 앱이 메꿈. 마지막 검토 뒤 4번 하위 꺾쇠 자리를 1부에 더함)이다.

| 커밋 | 갈래 | 한 일 | 확인 |
| --- | --- | --- | --- |
| `1455014` | 표 메뉴 | 루트를 고른 채 아래쪽 행에 키·보조 기술로 연 표 메뉴는 그 행을 고르며 상세 카드가 높아져 목록 창이 줄었다. 고른 뒤 첫 배치의 창 높이로 흘림을 다시 재고(`node_menu_state::reveal_pending`, `table_row_reveal_scroll`), 그래도 창 밖이면 메뉴를 목록 창 안의 가까운 끝에 세움(2.6의 남은 경우) | 고치기 전 새 시험 단언 9건 실패, 표지를 끈 변이에서 9건 실패, 350개 0 실패 |
| `1cadd9c` | 시안 | 줄어든 경로 조각의 툴팁과 크기 지도 툴팁 이름의 줄임을 MainV2 주석으로 적음(그림은 그대로) | 다시 뽑은 보드 13장의 차이가 주석 줄뿐 |
| `fd90821` | 경로 표시 | 크기 지도 툴팁 첫 줄은 " · 크기"를 남기고 이름의 가운데를 줄이고, 안쪽 칸 둘째 줄은 후보 이름만 가운데를 줄임(`treemap_cell::tooltip_class_span`) | 고치기 전 새 시험 단언 3건 실패, 351개 0 실패 |
| `97ff510` | 경로 표시 | 경로 막대의 지금 자리 조각이 다 접고도 들지 않아 줄면 전체 이름을 툴팁으로 닮(1부 8.1의 조각 툴팁을 앱이 메꿈) | 고치기 전 새 시험 단언 1건 실패, 352개 0 실패 |
| `7c57ccf` | 문서 | 메뉴 `after_select` 문맥의 `focused`를 키 경로(초점 그대로)와 포인터 경로(빈 id)로 갈라 적고 2.5를 일부로 다시 판정, 1부 2.5를 씀(임시 시험으로 확인) | 문서 스타일 검사 통과, 1부 누출 검사 걸린 것 없음 |
| `31143e1` | 문서 | 여러 줄 알림이 경로 구분자 `\` 앞에서 줄을 바꾸는 범위를 좁혀 적음(라틴·숫자·한글로 끝나는 이름 뒤에서만 붙는다) | 다시 뽑은 보드 차이 없음 |
| `e87bd48` | 시작 화면·표 | 최근 목록 고정 묶음 머리를 시안대로 "고정"으로, 표 행 정렬의 동률을 키 오름차순(묶음은 작업 영역 키)으로 고정 | 고치기 전 단언 3건 실패, 변이 3건 실패, 353개 0 실패 |
| `824dfcb` | 규칙·표 | 좁은 규칙 미리 보기 묶음 머리의 "처음 체크"를 둘째 줄로 옮기고 줄 높이를 18로, 표·사이드바 찾기 칸의 지우기 단추를 글이 있을 때만 세움 | 고치기 전 단언 13건 실패, 355개 0 실패 |
| `6570e64` | 문서 | 삭제 확인 "취소"가 강조색으로 채워지는 까닭(luil 기본 단추의 기본 모양이 채움이다)을 design.md 차이 표에 적음. 처음에는 "회색 기본 단추를 고를 칸이 없다"고 적었으나 `text_button_config`의 `fill`·`label_color` 선택자로 칠할 수 있어(hover·눌림 색은 잠긴다) 아래 마지막 문서 고침에서 바로잡음 | 문서 스타일 검사 통과 |
| `7da1a99` | 문서 | 메뉴를 키로 고른 길은 코드로만 읽었음을 1부 2.5·design.md·`intents.h` 주석에 근거 줄과 함께 적음 | 소스·문서 스타일 검사 통과 |
| `f75b513` | 문서 | 라이트 입력 칸 테의 그려진 대비를 배율 1·1.5·2의 화면 캡처로 재어 1부 6.6과 이 절의 6.6 행에 적음 | 1부 누출 검사 걸린 것 없음, 문서 스타일 검사 통과 |
| `c7895a0` | 문서 | 1부 6.6의 배율 2 왼쪽 변 측정 글을 잰 값에 맞춤 | 문서 스타일 검사 통과 |
| `630528b` | 문서 | 삭제 확인 경로 칸 툴팁이 연 폴더 기준 상대 경로임을 design.md와 `path_cell` 주석에 적음 | 소스·문서 스타일 검사 통과 |
| `f943e37` | 규칙 | 좁은 미리 보기 묶음 머리의 줄 높이를 11px 라벨의 줄 높이로 재어 OS 텍스트 크기를 따르게 하고, 한 줄에 들지 않으면 제목·수치의 끝을 줄이고 "처음 체크"는 지킴(`824dfcb`의 덜 된 고침) | 넓힌 시험(글자 크기 1~2.25 × 배율 1·1.5·2)에서 고치기 전 단언 39건 실패, 355개 0 실패 |
| `e98585b` | 시험 | `1455014`의 메뉴 자리 끝 갈래(메뉴를 연 행이 흘러 목록 창 밖이면 목록 창 끝에 선다)를 잡는 시험을 더함 | 끝 갈래를 걷은 변이에서 단언 4건 실패, 357개 0 실패(다음 커밋의 시험과 함께 돌림) |
| `2c453b6` | 시험 | `e87bd48`의 작업 영역 묶음 동률 기준(이름, 그다음 작업 영역 키 오름차순)을 잡는 시험을 더함 | 동률 기준을 걷은 변이에서 단언 6건 실패, 357개 0 실패 |
| `326fbe6` 외 | 문서 | 위 `6570e64`의 틀린 전제를 design.md 차이 표에서 바로잡고, 도움말 "열릴 때 초점"·1부 2.5·이 절 2.5 행에 호출하는 쪽 우회와 그 비용을 적고, 여러 줄 알림의 줄 바꿈 범위를 luil 규칙에 맞추고(`states.py` 설명 포함), 1부 "읽는 법"·확인 방법 낱말·6.6 행·8.2 행·이 절 머리 문장을 고침 | 1부 누출 검사 걸린 것 없음, 다시 뽑은 보드 차이 없음, 문서 스타일 검사 통과. 뒤따른 문서 커밋이 `.`·`-`로 시작하는 이름은 `\` 뒤에서도 붙는다는 것과 이 행의 해시를 더함 |
| `25f1e20` | 규칙·목록 | 기본 규칙 표의 이름·"짐작" 배지·설명 칸·자물쇠와 못 연 폴더 목록의 까닭 줄에 단 툴팁이 누름을 가로채 그 글 위를 눌러도 행을 고르지 못했다. 툴팁이 누름을 행으로 넘기게 함(`set_tooltip_passthrough`, 산출물 표 `581a7b1`과 같은 방법). 이번 판 전부터 있던 결함이다 | 고치기 전 새 시험 단언 14건 실패, 358개 0 실패 |
| 뒤 문서 고침 | 문서 | 1부 8.1에 4번(지금 자리 조각이 줄면 하위 꺾쇠가 폭 0으로 막대 밖에 그려지고 포인터로 누를 수 없다)을 더하고 목차·읽는 법·이 절의 8.1·8.2 행을 맞춤 | 1부 누출 검사 걸린 것 없음, 문서 스타일 검사 통과 |

### 시안·결정 뒤에 쓴 칸

위 표에서 "안 씀(시안·결정)"이던 칸 가운데 사용자가 넣기로 정한 것이다. 로컬 커밋이고 push하지 않았다. 시험 수는 그 커밋에서 돌린 Debug 시험(`wsc_tests`)이고, 소스·docs 스타일 검사도 함께 통과했다. 이 절의 앱 파일은 줄 번호 대신 심볼로 적는다.

| 커밋 | 요청 | 한 일 | 확인 |
| --- | --- | --- | --- |
| `d67a4ab` | 2.3 | 시안이 먼저다. 듣는 자리와 듣지 않는 자리(제목 막대·알림 위·대화상자)를 design.md에 정하고, 도움말 단축키 보드 둘의 뒤로·앞으로 줄에 마우스 단추를, 설정을 읽지 못한 실행 보드(`SettingsTrouble`)의 작은 대화상자 머리 둘에 글리프를 더함 | 고치지 않은 생성기가 보드 22장을 그대로 다시 냄, 고친 뒤 바뀐 보드는 셋 |
| `46b876d` | 2.3 | 마우스 X1·X2가 메뉴 막대 줄과 작업 영역 화면 어디서나 뒤로·앞으로 명령을 냄. 도움말 단축키 탭의 두 줄에 마우스 단추를 보임 | 단추를 달기 전 새 시험 단언 10건, 도움말 줄을 고치기 전 6건 실패, 360개 0 실패. 열린 메뉴가 있을 때는 luil 코드(`src/win32/window_surface.cpp:704-721`)로 읽고, 뒤에 띄운 앱의 창에 `WM_XBUTTON*` 메시지를 보내 확인(보기 메뉴·경로 꺾쇠 메뉴·표 행 메뉴·크기 지도 칸 메뉴·명령 찾기 밖을 누르면 닫고 감, 경로 꺾쇠 메뉴·표 행 메뉴·명령 찾기 위에서는 아무 일 없음) |
| `168c6c0` | 9.1·15.3 | 도움말 탭 셋의 툴팁, 막대 [목록 보기]의 툴팁 | 툴팁을 달기 전 새 단언 10건 실패, 361개 0 실패 |
| `738af29` | 20.1 | 도움말·규칙·예외 관리·설정·빠른 지정 둘의 머리 글리프. 열지 못한 폴더 목록은 시안대로 없음 | 넣기 전 새 시험 단언 20건 실패(그린 픽셀을 손으로 지은 머리와 견줌), 362개 0 실패 |
| `1971adb` | 2.3·29 | 떠 있는 여러 줄 툴팁 상자(크기 지도 칸·드라이브 게이지) 안에 포인터가 들면 X1·X2가 먹히던 것을, 상자의 글(`tooltip_lines`)에도 두 액션을 달아 고침. 나머지 누름과 휠, 글 둘레의 여백은 luil이 삼킨 채라 1부 29로 적음 | 고치기 전 새 시험 단언 7건 실패, 363개 0 실패(Release도 같음). 왼쪽·가운데·오른쪽 누름과 휠은 커밋하지 않은 임시 시험으로 잼: 상자가 없으면 넷 다 액션 하나, 뜨면 넷 다 0 |

### 확인 방법의 자세한 내용

- **컴파일 탐침.** 요청마다 판정한 공개 이름을 블록 하나로 쓴 C++ 파일을 luil `include`만 넣고 MSVC `/Zs /std:c++20 /permissive- /W4`로 컴파일했다. 블록 68개(공개 이름이 없는 6.1·6.4·6.5·6.7은 뺐다)에서 오류·경고가 없었다. "없다"·"닿을 수 없다"로 판정한 이름 9개는 따로 켠 음성 블록에서 모두 컴파일 오류였다: `info_bar_config::close_enabled`·`close_disabled_tooltip`(9.2), `win32::window_config::interaction`·`win32::window_environment::interaction`(17.1·18·26.1), private인 `interaction_controller::move_focus_region`(18), `menu_select_context`(2.5), 공개 헤더에 없는 `set_configured_fonts`·`configured_code_typeface`와 경로를 받는 `load_codicon_typeface`(23). 탐침 파일은 작업용 임시 폴더에만 두었다.
- **빌드·시험.** 문서만 고친 `bf293af` 말고 위 커밋마다 `cmake --build --preset vs2026-tests-debug`와 `build\vs2026-tests\tests\Debug\wsc_tests.exe`를 돌렸다. 이 절을 쓰기 전 HEAD `b0885b2`에서 다시 돌려 빌드 종료 코드 0, "340 test(s), 0 failure(s)"였다.
- **6.7 변이.** `8f46085`에서 앱이 꺼진 컨트롤에 화살표 커서를 거는 줄(정보 막대의 동작·닫기 단추, 빠른 지정의 라디오·드롭다운, 앱 도우미 단추, 선택 묶음 칸)을 걷고 시험하자 334개 가운데 6개가 실패했다(단언 17건). luil이 짓는 컨트롤 위 단언이 13건(선택 묶음 칸 6, 드롭다운 1, 라디오 2, 정보 막대 동작 단추 1, 닫기 단추 3), 앱이 짓는 단추 위가 4건이다(`tests/quick_rule_tests.cpp:179`·`:546`·`:1271`, `tests/states_tests.cpp:1750`·`:3510`·`:3679`). 되돌린 뒤 334개 0 실패.
- **읽음·계산.** 6.1·6.4는 구현과 주석을 읽었다. 6.6의 번짐은 `draw_inset_border`(`src/ui/draw_primitives.cpp:208-219`)를 읽고 셈했고, 뒤에 앱 화면 캡처로 배율 1·1.5·2의 테 픽셀을 쟀다(1부 6.6). 6.5는 이 대조에서 앞 판 측정을 다시 하지 않았고, 뒤에 앱 확인이 `7695e7d`에서 다시 쟀다(1부 6.5, 위 표의 6.5 행).
- **1부 누출 검사.** `LUIL-REQUEST-BEGIN`~`LUIL-REQUEST-END` 사이만 Python으로 읽어 앱 낱말 목록을 찾았다. 목록은 앱 이름·약칭(workspace, cleaner, wsc), 앱 화면 낱말(작업 영역, 작업 공간, 산출물, 크기 지도, 트리맵, 사이드바, 빠른 지정, 규칙·예외, 휴지통, 상세 카드, 요약 막대, 명령 찾기, 적용 범위), 사용자·경로(Lusain, yuldk, `S:\`, `src/presentation`), 앱 커밋 해시, 앱 시험 파일 이름, 앱 시험 수, 앱에만 있는 심볼 이름이다. 걸린 것이 없었다. 따로 눈으로 본 낱말 가운데 "앱"(11곳)은 모두 일반 뜻("Win32 창 앱" 등)이고 "후보"(1곳)는 요청 6 묶음 제목의 "결함 후보"다. 앱 파일 이름 검사에 걸린 `design.md`는 luil 문서 이름(`region-hover-design.md` 등)의 꼬리다. 백틱으로 적은 이름을 luil 소스와 앱에서 찾아, luil에 없는 것은 새로 제안한 이름·Win32 API 이름·예시 낱말뿐이고 새로 제안한 이름은 luil과 앱 어디에도 없음을 확인했다. 1부의 luil 파일:줄 인용 133개는 모두 luil 원문에서 열어 보았다(없는 파일·파일 끝을 넘는 줄 0).
- **문서 스타일.** 이 파일을 고친 뒤 `scripts/check_source_style.ps1 -root docs`를 돌려 9개 파일이 통과했다. 기본 소스 스타일 검사(158개)도 통과했다.
- **(앱 확인 뒤) 1부 다시 검사.** 1부에 2.5를 다시 넣고 6.5에 `7695e7d` 값을 더한 뒤, 같은 범위를 위 앱 낱말 목록에 이번 커밋 해시와 앱 화면 낱말 몇(최근 행·최근 목록·고정됨)을 더해 찾았고 걸린 것이 없었다. "앱"(13곳)은 모두 일반 뜻이다. 코드 블록 밖의 luil 파일:줄 인용(범위의 두 끝을 따로 세어 193개)이 모두 luil 원문에 있다(없는 파일·파일 끝을 넘는 줄·앞 파일 없는 `:줄` 0). 2.5에 새로 적은 인용(`include/luil/ui/ui_element.h:148-149`, `docs/concepts/interaction.md:30`, `src/ui/menu_bar_element.cpp:46`·`:208`, `src/ui/combo_box_element.cpp:15-19`·`:184`, `src/ui/menu_element.cpp:41`·`:51-59`, `src/host/menu_popup.cpp:14-58`, `src/ui/ui_interaction.cpp:1529-1565`)은 열어 내용을 보았다.
- **(마지막 검토 뒤) 1부 다시 검사.** 1부 "읽는 법"에 6.6의 화면 측정을 더하고 2.5 "지금 luil에서 안 되는 점"에 호출하는 쪽 우회와 그 비용을 한 줄 더한 뒤, 같은 범위를 위 앱 낱말 목록에 앱 화면 낱말 몇(삭제 확인·묶음 머리·처음 체크)과 앱 파일 이름(`intents.h`·`path_cell`)과 최근 앱 커밋 해시 400개를 더해 찾았다. 걸린 것은 앞 검사에서 본 luil 시험 파일 이름(`tests/region_hover_tests.cpp` 등)·luil 설계 문서 이름의 꼬리 `design.md`·일반 뜻의 "미리 보기"뿐이다. "앱"(13곳)은 모두 일반 뜻이다. 새로 적은 인용(`src/ui/ui_interaction.cpp:1531`, `include/luil/ui/menu_element.h:148-149`, `include/luil/ui/ui_element.h:1374`, `include/luil/ui/ui_tree.h:342-343`, `src/host/menu_popup.cpp:55-56`)은 열어 내용을 보았다. 새 요청이 없어 1부 목차와 이 절의 판정 수는 그대로다.
- **(꺾쇠 요청 뒤) 1부 다시 검사.** 1부 8.1에 4번을 더한 뒤 같은 범위를 앞의 앱 낱말 목록에 앱 화면 낱말 몇(못 연 폴더·열지 못한 폴더·기본 규칙·자물쇠·짐작·까닭)과 앱 시험 파일 이름과 최근 앱 커밋 해시 400개를 더해 찾았다. 걸린 것은 일반 뜻의 "까닭"·"짐작"과 4.9의 예("자물쇠를 두는 파일 목록")뿐이다. 새로 적은 인용(`src/ui/breadcrumb_element.cpp:202-213`·`:293`·`:297`, `src/ui/button_element.cpp:119`, `src/ui/draw_primitives.cpp:693-701`, `src/ui/ui_element.cpp:39-42`)은 열어 내용을 보았다. 새 요청 번호가 없어 1부 목차의 줄 수와 이 절의 판정 수는 그대로다.
- **(요청 29 뒤) 1부 다시 검사.** 1부에 29를 더하고 목차·머리말·읽는 법을 맞춘 뒤, 같은 범위를 앞의 앱 낱말 목록에 앱 화면 낱말 몇(드라이브 게이지·확대 기록·목록 보기)과 앱 심볼 몇(`set_side_button_commands`·`tooltip_lines`)과 최근 앱 커밋 해시 600개를 더해 찾았다. 걸린 것은 앞 검사에서 본 일반 뜻의 "후보"·"자물쇠"·"짐작" 하나씩뿐이다. 29에 적은 인용(`src/ui/ui_interaction.cpp:4400-4408`·`:4417-4424`·`:4441-4452`·`:4466-4475`, `src/ui/ui_tree.cpp:186`, `docs/tooltip-design.md`의 두 절)은 열어 내용을 보았다. 1부 목차는 17줄이 됐다. 29는 앞 판에 없던 요청이라 이 절의 판정 수는 그대로다.

### 조사 정정·보탬

- 11의 `capture_command`는 `include/luil/ui/ui_events.h:863`에 있다(조사 메모는 `include/luil/app/ui_events.h:863`으로 적었다).
- 14의 `app_button_width`는 `caption_ui_metrics`의 칸이다(`include/luil/ui/caption_metrics.h:20`).
- 18의 `interaction_controller::move_focus_region`은 private이다(`include/luil/ui/ui_interaction.h:975`, `private:`은 `:570`). 공개 길은 `ui_tree::next_focus_region`(`include/luil/ui/ui_tree.h:180`)이다.
- 6.4의 규약 주석은 `96de52b7`에서 들어왔다(`git log -S`로 찾음).
- **(검토 뒤 고침) 1부 2.3.** 처음 "호출하는 쪽은 이 키를 단축키로도 받을 수 없다"고 적었으나 틀렸다. 이름 없는 키는 플랫폼 대역 값으로 `key_pressed_event`에 실려 정책에 온다(`src/win32/surface_input.cpp:238-244`, `include/luil/ui/ui_events.h:348-351`, 정책에 넘기는 자리 `src/ui/ui_interaction.cpp:3927`). 그래서 제안 (a)(이름 키로 옮기기)의 기준은 지금 판에서도 참이었다. (a)는 볼륨 키를 대역에 둔 까닭(`ui_events.h:355-356`)과 부딪쳐 뺐고, (b)는 정책이 받지 않은 키에만 걸어 그 키를 이미 받는 앱의 동작이 그대로이게 고쳤다. 판정(일부)은 그대로다.
- **(검토 뒤 고침) 1부 2.5.** 처음 "어느 항목인가와 어디서 시켰는가가 두 메시지로 나뉜다"며 일부로 판정해 1부에 썼으나 틀렸다. 끝 항목의 액션은 `select(key)` 뒤 같은 문맥으로 `after_select`를 부르고(`src/ui/menu_element.cpp:46-59`), 그 문맥의 `element`가 고른 항목(`{menu_item, key}`, `:33`)이며 `focused`·`origin`도 실린다(`src/ui/ui_interaction.cpp:4272-4277`·`:4324-4331`). 그래서 다른 길로 반영으로 고치고 1부에서 뺐다. 남는 불편은 요청으로 남기지 않았다 — `select`가 비면 항목이 눌리지 않아 빈 메시지라도 돌려줘야 하고(`menu_element.cpp:46-48`), 메뉴 막대 popup에서 앱이 `after_select`를 채우면 `make_menu_bar_popup`이 넣던 막대 닫기(`src/host/menu_popup.cpp:68-69`)를 앱이 함께 내야 한다(뒤 것을 luil이 바꾸면 기본 동작이 바뀐다). 명령 찾기는 앱이 열 때 초점을 검색 칸으로 옮기므로(`cleaner_driver.cpp:3548`·`:4586-4587`) 문맥의 `focused`가 검색 칸이다. 연 자리는 앱이 열 때 기억할 몫이고, 앞 판이 제안한 `run_with_context`로도 풀리지 않는다. 같은 전제를 적은 `docs/design.md`·`intents.h`는 `3c056e9`에서 고쳤다. 위 음성 컴파일의 `menu_select_context`는 여전히 없는 이름이다. **(다시 고침)** 위 결론은 키로 고른 경우에만 참이다. 헤더 주석(`include/luil/ui/ui_element.h:148-149`)의 "메뉴는 누르는 동안 초점을 옮기지 않는다"를 믿고 포인터 경로를 실행으로 보지 않았다. 앱 시험 실행 파일에 임시 시험을 넣어 `make_menu_popup`의 끝 항목을 popup 표면에서 누르고 떼자 누르기 전의 초점(주 tree의 단추)이 거둬지고 `after_select` 문맥의 `focused`가 빈 id였다. 메뉴 항목은 Tab 자리에서만 빠지고(`src/ui/menu_element.cpp:41`) 누름의 초점 보존이 없어, 누름의 초점 처리(`src/ui/ui_interaction.cpp:1529-1565`)가 초점을 거둔다. 그래서 판정을 일부로 다시 고치고, 그 몫(메뉴 popup 항목의 누름도 초점을 지킨다)을 1부 2.5에 범용 요청으로 썼다. `docs/design.md` 도움말 "열릴 때 초점"과 `intents.h`의 주석도 키 경로와 포인터 경로로 갈라 고쳤다.
- **(검토 뒤 고침) 1부 6.7.** 자동 시험 설명에서 정보 막대 동작 단추를 "`action_enabled = false`인" 단추라 적었으나, 시험은 지은 막대에서 그 단추를 찾아 끈 것이다(`views/main_view.cpp:660-672`, 앱은 `action_enabled`를 쓰지 않는다). luil의 `action_enabled`도 손 모양을 건 뒤 같은 단추를 꺼(`src/ui/info_bar_element.cpp:195`·`:200`) 같은 상태가 되므로 결론은 그대로이고 글만 고쳤다.
- **(검토 뒤 고침) 1부 28.** "최대 폭을 정하지 않았어도 창보다 넓은 글은 줄을 바꾼다"와 `\n` 규칙이 "기본값(0)에서 raster가 그대로다"와 부딪쳤다. 둘을 "최대 폭을 주면" 아래로 옮겨, 기본값은 지금 그대로 한 줄(창 폭에서 자름)이다.
- **(검토 뒤 고침) 2부 인용의 기준.** `aed7b40`이 앞 대조 행의 `tests/states_tests.cpp` 인용 가운데 일부만 옮겨(2.2 C74의 `:1750`, 2.4 6.7·9.2 행의 `1748-1750`, 6.7 도우미 행의 `3656-3709`) 한 인용 안에 기준이 섞였다. 나머지(`:3510`, `1759-1765,3505-3510`, `:3691-3709`)도 `0361526` 줄로 옮기고 행에 시험 줄의 기준을 적었다. 2.4·2.7 머리의 "`b0885b2` 기준"도 `0361526`으로 고쳤다. 덧붙인 글과 2.7 표의 앱 인용을 `b0885b2`와 `0361526`에서 견주어, 줄이 바뀐 인용이 `0361526`에서 인용한 내용을 가리키는 것을 보았다.
- **(검토 뒤 고침) 1부 누출 검사를 다시 했다.** 위 "확인 방법"의 낱말 목록(앱 이름·화면 낱말·사용자·경로·앱 커밋 해시·앱 시험 파일 이름·앱 심볼 몇)으로 1부만 읽어 걸린 것이 없었다. 1부의 luil 파일:줄 인용 131개(2.5를 빼고 2.3에 더한 뒤)가 모두 luil 원문에 있고(없는 파일·파일 끝을 넘는 줄 0), 새로 적은 인용은 열어 내용을 보았다.

### 하지 않은 것

- 표의 "씀" 말고는 새 luil 칸을 쓰지 않았다. 시안·결정이 먼저인 것과 보류한 것의 까닭은 표에 있다.
- 판 올림 뒤 그려진 입력 칸 테의 대비를 다시 재지 않았다(6.6, 뒤에 앱 확인에서 쟀다 — 1부 6.6). 도움말 시안 보드(`docs/design/generator/help.py`)도 다시 뽑지 않았다(뒤에 `46ec198`에서 다시 뽑았다).
- 보조 기술이 흘러 가려진 표 행 항목에 직접 ShowContextMenu를 보내는 경우는 그때 시험하지 않았다(뒤에 `5a26585`에서 창 밖에 지은 커서 행과 아직 짓지 않은 행에 보내는 시험을 더했다). 메뉴 키(VK_APPS)의 키 옮김(luil `src/host/key_mapping.cpp:43`)은 읽기만 했고 실제 키로 누르지 않았다.
- 경로 표시 고침에서 알림 본문(툴팁 칸과 줄임 방향이 없다, 1부 27.1), 사이드바의 작업 영역 이름, 시작 화면의 최근 목록 이름은 손대지 않았다. 경로를 문장 끝에 붙이는 원천 글(`src/infrastructure/win32/settings_store.cpp:753-754`)은 고치자는 제안만 했다. 끝이 잘리는 남은 자리 몇 곳은 툴팁·접근 이름만 전체 글이고, 문자열 툴팁은 한 줄이다(1부 28). 알림 본문은 뒤에 `ce3efb9`에서 줄을 바꿔 세 줄까지 보이게 했다. 세 줄을 넘는 글은 여전히 마지막 줄의 끝을 줄인다(1부 27.1의 남은 몫). 사이드바와 최근 목록의 행에는 뒤에 `581a7b1`에서 시안의 행 툴팁(경로 전체)을 달았다. 이름의 줄임은 그대로다.
- 행 툴팁 고침(`581a7b1`)에서 시안의 행 안 부분 툴팁(사이드바 행의 체크 크기, 최근 행의 산출물 칸)과 빼기 단추 툴팁의 "(Delete)"는 하지 않았다(빼기 단추는 뒤에 `495d8bc`에서 시안대로 달았다). 라벨이 제 글을 툴팁으로 다는 같은 모양이 규칙·예외 관리의 기본 규칙 표 이름 칸(`views/rules_dialog.cpp:1887`, "짐작" 배지 `:1896`)과 열지 못한 폴더 목록의 까닭 줄(`views/scan_errors_dialog.cpp:90`)에도 있다. 그 위의 누름이 행에 닿는지는 그때 시험하지 않았고 고치지 않았다. 뒤에 `25f1e20`에서 이것들(같은 표의 설명 칸·자물쇠 포함)도 누름을 행으로 넘기게 고쳤다(위 "앱 확인 뒤 고침" 표, 시험 `tests/path_elision_tests.cpp`).
- 이 대조에서는 앱을 띄워 화면으로 보지 않았다. 확인은 빌드·시험·컴파일·읽기로 했다. 뒤에 다른 작업이 앱을 띄워 UI Automation으로 보았고, 그 결과(쓰기 지연, 여러 줄 알림, 행 툴팁, ShowContextMenu, 대화상자 경로 줄임)를 표의 "앱" 확인과 1부 6.5에 옮겼다. 앱 확인이 찾은 앱 결함은 아래 "앱 확인 뒤 고침"에 있다.
- push하지 않았다. 위 커밋은 모두 로컬에만 있다.
