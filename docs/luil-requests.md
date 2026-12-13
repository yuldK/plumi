# luil 요청 문서

이 파일은 두 부분으로 나뉜다. 1부는 luil 관리자에게 그대로 복사해 붙여 넣는 글이고, 2부는 보내지 않는 내부 메모다.

- **복사할 범위**는 `LUIL-REQUEST-BEGIN` 주석 줄과 `LUIL-REQUEST-END` 주석 줄 사이다. 두 주석 줄은 복사하지 않는다. 1부에는 이 저장소의 이름·경로·화면 이야기를 넣지 않았고, 처음부터 범용 UI 라이브러리가 갖추면 좋은 기능으로 썼다.
- 2부는 `LUIL-REQUEST-END` 아래의 "2부"다. 앱 쪽 우회, 앱 파일:줄, 검증 결과, 확인하지 못한 것이 있다. 보내지 않는다.
- 이 작업에서 luil 코드는 고치지 않았다(읽기만 했다). 보내는 일은 사용자가 보낼 곳을 고른 뒤에 따로 한다.

---

# 1부 — 보낼 요청 글

(아래 두 주석 줄 사이만 복사한다. 이 제목 줄과 주석 줄은 복사하지 않는다.)

<!-- LUIL-REQUEST-BEGIN -->

# luil 범용 기능 요청 모음

luil(Skia·Win32 C++20 UI 라이브러리)로 메뉴 막대, 표, 목록, 트리맵·달력 같은 칸이 많은 시각화, 설정·확인 대화상자를 가진 일반적인 데스크톱 도구 앱을 만들 때 부딪히는 빈자리를 범용 기능으로 정리했다. 요청은 서로 독립이라 하나씩 따로 받아도 된다. 앞에 놓은 것일수록 호출하는 쪽이 라이브러리 밖에서 메꾸기 어렵거나(보조 기술·입력의 의미) 쓰임이 넓다.

**읽는 법.**
- 기준은 luil 커밋 `e79c48053f53ae540db373e914c6bfadaa4f68a4`이고, 파일:줄은 모두 luil 저장소 기준 경로다. 모든 판단은 헤더·구현을 읽은 것이다. 실행해서 본 것이 아니므로, 그림에 관한 것은 raster test로 잠가 주기를 바란다.
- 새 칸의 기본값은 모두 지금 동작과 같게 잡았다. 기존 test와 raster가 그대로 통과해야 한다는 것이 모든 요청의 공통 기준이다.
- 제안 API의 이름·기본값은 luil의 기존 규칙(`*_config` 구조체, 색은 `std::function<ui_color(const ui_color_palette&)>` 선택자, 0·빈 값이 기존 동작)을 따라 쓴 초안이다. luil의 설계가 다르면 그쪽을 따른다.
- "중요도"는 높음·보통·낮음이다. 높음은 앱이 라이브러리 밖에서 메꾸기 어려운 것이다.

## 목차

| 번호 | 요청 | 중요도 |
| --- | --- | --- |
| 1 | 보조 기술·키보드 공백: 아이콘 토글 단추의 켜짐 상태, 컨텍스트 메뉴 열기 | 높음 |
| 2 | 입력의 의미를 가르는 정보: 실행 키 구분, 행 가운데 누름, 뒤로·앞으로 단추, 요소 안 영역별 hover | 높음 |
| 3 | menu: 항목 표현력 — 아이콘과 표식 병용, 일부 상태, 설명 줄, 묶음 제목, 오른쪽 글의 뜻 | 높음 |
| 4 | table·목록: 머리글 구분선, 열 접근 이름, 열별 여백과 가운데 정렬, 머리글 칸 내용, 행별 접근 역할 | 높음 |
| 5 | choice_group: 칸별 비활성, 비활성 라디오 그리기, 라디오의 폭 답 | 높음 |
| 6 | 결함 후보: 메뉴 구분선 번짐, 목록 hover 바탕 모양, 불투명 자식의 끌어 놓기 가림 | 보통 |
| 7 | 메뉴 막대·하위 메뉴: 접근 키 밑줄 정책, 항목 강조 모양, 하위 메뉴 popup 놓기 도우미 | 보통 |
| 8 | breadcrumb·stack: 앞 조각 고정, 맞춤 배치에서 접힘, 조각 글리프, 지금 자리 칩 | 보통 |
| 9 | info bar: 제목과 본문을 한 줄에 잇는 배치와 낮은 높이 | 보통 |
| 10 | 글자 그리기 품질 정책: 앱이 회색조를 고를 수 있게 | 보통 |
| 11 | app host: UI thread 전용 요청(앱 정의 UI 명령, 화면 남기기)을 logic thread에서 직접 보내기 | 보통 |
| 12 | 작은 컨트롤의 치수와 구성: 글자 단추, 체크 상자, 토글 칩 색 견본, 배지 범주 색 | 낮음 |
| 13 | 표현 확장: toast 위치와 단추 폭, 텍스트 입력의 꼬리 글·경고 상태, 진행 막대의 구간 | 낮음 |
| 14 | caption: 앱 아이콘 색, 제목의 보조 글, 앱 단추 폭 | 낮음 |

---

## 요청 1. 보조 기술·키보드 공백: 아이콘 토글 단추의 켜짐 상태, 컨텍스트 메뉴 열기

**중요도: 높음**

**필요한 것.**
1. 글 없이 아이콘만 있는 토글 단추가 켜짐 상태를 보조 기술에 알린다.
2. 요소의 컨텍스트 메뉴를 보조 기술(UIA)과 컨텍스트 메뉴 키로도 열 수 있다.

**흔한 쓰임.** 도구 막대의 "패널 보이기/숨기기", "굵게", "정렬 켜기" 같은 아이콘 토글. 목록 행·탭·표 머리글에 달린 컨텍스트 메뉴를 스크린 리더의 "컨텍스트 메뉴 열기"나 키보드의 컨텍스트 메뉴 키로 여는 일.

**지금 luil에서 안 되는 점.**
- `include/luil/ui/button_element.h:34`의 `button_config::active`는 "토글 버튼이 켜진 상태"인데 바탕과 글리프 색으로만 나타난다. `button_element`는 `accessibility()`를 재정의하지 않아(헤더 91-103) 기본 구현(`src/ui/ui_element.cpp:706-717`)이 역할 button과 이름만 답한다. 그래서 `access_info::checked`(`include/luil/ui/accessibility.h:135`)가 실리지 않고 UIA Toggle 패턴이 없다. 같은 일을 하는 글자 토글(`check_style::toggle_button`·`toggle_chip`)은 `checked`를 싣는다(`src/ui/check_element.cpp:267-290`). 글 없는 아이콘 토글만 빠져 있다.
- 키보드의 컨텍스트 메뉴는 Shift+F10이 `right_click` 액션을 내는 길뿐이다(`src/ui/ui_interaction.cpp:3627-3643`). `access_command`(`include/luil/ui/accessibility.h:187-208`)에는 대응하는 명령이 없고, UIA의 `IRawElementProviderSimple2::ShowContextMenu` 구현도 `src` 전체에 없다(검색 결과 없음). 컨텍스트 메뉴 키(VK_APPS)에 해당하는 `key_code`도 없고(`include/luil/ui/ui_events.h:267-`) `src/win32`에도 VK_APPS 처리가 없다.

**제안 API(선택).**

```cpp
struct button_config
{
    // ... 기존 필드
    // 참이면 켜고 끄는 단추로 읽는다 (checked = active). 거짓이면 active는 모양만이고 지금과 같다.
    bool toggle { false };
};

enum class access_command
{
    // ... 기존 값
    // 요소의 컨텍스트 메뉴를 열어라. 요소의 right_click 액션을 요소 가운데 좌표로 실행한다.
    show_context_menu,
};

enum class key_code
{
    // ... 기존 값
    // 컨텍스트 메뉴 키(Apps). Shift+F10과 같은 길을 탄다.
    context_menu,
};
```

**받아들일 기준.**
- `toggle = true`인 아이콘 단추가 UIA에서 Toggle 패턴과 `ToggleState`(켜짐·꺼짐)를 낸다. Invoke는 내걸지 않는다(상태를 든 것은 그 상태의 패턴으로 실행한다는 기존 규칙). 기본값에서는 기존 접근성 test가 그대로다.
- `access_command::show_context_menu`가 `right_click` 액션이 있는 요소에서는 그 액션을 내고, 없거나 비활성인 요소에서는 "할 수 없는 일"로 답한다(`plan_access_request`의 기존 규칙).
- `provider`가 `ShowContextMenu`를 구현해 위 명령으로 번역한다(`uia_provider` test).
- Apps 키가 Shift+F10과 같은 요소를 고르고 같은 액션을 낸다. 텍스트 칸의 편집 메뉴(`text_edit_menu`)와 겹치지 않는다.

---

## 요청 2. 입력의 의미를 가르는 정보: 실행 키 구분, 행 가운데 누름, 뒤로·앞으로 단추, 요소 안 영역별 hover

**중요도: 높음**(2.1·2.2), 보통(2.3), 낮음(2.4)

### 2.1 같은 요소에서 Enter와 Space, 누름을 가를 수 있게

**필요한 것.** 한 요소의 액션이 "어떤 입력으로 실행됐는가"를 알 수 있다.

**흔한 쓰임.** 파일 목록에서 Enter는 "열기"이고 Space는 "체크 토글"인 경우. 같은 행을 마우스로 누르는 것(고르기)과 Enter(열기)가 다른 경우.

**지금 안 되는 점.** 초점이 선 요소에 `left_click` 액션이 있으면 Space와 Enter는 같은 경로(`process_activation_key`, `src/ui/ui_interaction.cpp:3650`, 구현 `:4319-4345`)가 그 액션으로 실행한다. `ui_action_context`(`include/luil/ui/ui_element.h:103-117`)에는 좌표와 수식 키만 있고 입력의 출처가 없어 액션은 두 키를 가를 수 없다. 가상 목록의 `activate`도 "Space·Enter"를 한 메시지로 받는다(`include/luil/ui/virtual_list_element.h:165-176`).
- `set_key_handler`(`ui_element.h:216`)로 키를 직접 받는 길은 있다. 그러나 이 길은 활성화 키보다 **뒤**에 묻는다(`ui_interaction.cpp:3697`, 활성화는 `:3650`). 그래서 `left_click` 액션이 있는 요소(활성화 가능한 행·목록)에서는 Space·Enter가 핸들러에 오지 않는다. 두 키를 다르게 쓰려면 `activate`·`left_click`을 아예 포기해야 하고, 그러면 UIA Invoke와 포인터 누름 경로도 같이 포기하게 된다.

**제안 API(선택).**

```cpp
enum class action_origin
{
    pointer,
    keyboard_enter,
    keyboard_space,
    assistive_technology,
};

struct ui_action_context
{
    // ... 기존 필드
    action_origin origin { action_origin::pointer };
};
```

**받아들일 기준.** Space로 실행하면 `keyboard_space`, Enter면 `keyboard_enter`, 클릭이면 `pointer`, UIA Invoke면 `assistive_technology`다. 기존 필드와 동작은 그대로다. 가상 목록은 이 값을 `activate` 메시지에 전달하는 짝(예: 키를 받는 `activate_with`)을 갖는다.

### 2.2 목록 행의 가운데 버튼 누름

**필요한 것.** 가상 목록과 표 본문의 행이 가운데 버튼 누름을 앱에 알린다.

**흔한 쓰임.** 가운데 버튼으로 "새 탭에서 열기"·"닫기". 경로 막대(`breadcrumb_config::middle_click`)와 탭 막대(`tab_bar_config::middle_click_close`)에는 이미 있다.

**지금 안 되는 점.** `virtual_list_config`(`include/luil/ui/virtual_list_element.h`)에는 `select`·`double_click`·`context_menu`는 있고 가운데 누름이 없다. 행 요소는 목록이 짓고(`src/ui/virtual_list_element.cpp:903`) 앱이 액션을 달 수 없다. 가운데 누름은 눌린 요소 자신에게 그 트리거의 액션이 있어야만 실행된다(`src/ui/ui_interaction.cpp:1487`).

**제안 API(선택).** `virtual_list_config::middle_click`(`virtual_list_message_factory`, 행 키를 받는다). 표는 본문 목록 설정을 그대로 쓰므로 함께 선다.

**받아들일 기준.** 행을 가운데 버튼으로 누르면(같은 행 위에서 누르고 뗌) 그 행의 키로 메시지가 나간다. 고르기·커서·초점은 바뀌지 않는다. 비활성 행에서는 나지 않는다. 비워 두면 지금과 같다.

### 2.3 포인터의 뒤로·앞으로 단추

**필요한 것.** 마우스의 X1·X2(뒤로·앞으로) 단추와 `WM_APPCOMMAND`의 브라우저 뒤로·앞으로를 입력으로 받는다.

**흔한 쓰임.** 계층을 확대해 들어가는 화면에서 "상위로"·"다시 앞으로", 문서·탭의 뒤로 가기. 마우스에 이 단추가 있는 사용자가 많다.

**지금 안 되는 점.** `pointer_button`은 `none`·`left`·`right`·`middle`뿐이고(`include/luil/ui/ui_events.h:16-22`), `src/win32`와 `include`에 `WM_XBUTTON*`·`WM_APPCOMMAND` 처리가 없다(검색 결과 없음).

**제안 API(선택).** `pointer_button`에 `back`·`forward`를 더하고 Win32 계층이 `WM_XBUTTONDOWN/UP`과 `WM_APPCOMMAND`(`APPCOMMAND_BROWSER_BACKWARD/FORWARD`)를 이 값으로 옮긴다. 요소 액션에는 `ui_trigger::back_click`·`forward_click`처럼 가운데 누름과 같은 규약(같은 요소 위에서 누르고 뗌, 끌기 문턱을 넘으면 취소)을 쓴다.

**받아들일 기준.** X1·X2를 누르고 뗀 자리의 요소에 해당 액션이 있으면 실행되고, 없으면 아무 일도 없다(입력을 삼키지도 않는다). 기존 단추의 동작이 달라지지 않는다. `WM_APPCOMMAND`로 온 같은 동작이 중복 실행되지 않는다.

### 2.4 요소 하나 안의 영역별 hover·tooltip·접근성

**필요한 것.** 칸이 많은 요소(트리맵, 히트맵, 달력 격자, 타임라인)가 칸마다 자식 요소를 만들지 않고도 칸 단위로 hover, tooltip, 접근성 항목을 낼 수 있다.

**지금 안 되는 점.** tooltip과 hover·눌림의 단위는 요소다(`set_tooltip` — `include/luil/ui/ui_element.h:1264`, `interaction_snapshot::hovered`). 요소 안의 위치만 알려 주는 `hover_region_target`(`ui_element.h:734-741`)은 들어옴·나감·이동 알림뿐이고 tooltip 상자와 hover 표시는 앱이 따로 그려야 한다. 칸 수천 개를 담는 요소는 칸마다 요소·id를 만들어야 한다. 접근성에는 가상 항목 모델(`access_item_model`, `virtual_list_element.h:402-410`)이 있는데 hover·tooltip에는 대응이 없다.

**제안 API(선택).** `ui_element`에 "좌표가 가리키는 하위 영역"을 묻는 가상 함수를 둔다(예: `virtual std::optional<sub_region> region_at(float x, float y) const`). 답에는 하위 id, tooltip 내용, 접근 이름이 담기고, 컨트롤러가 hover·tooltip·UIA 항목에 그 값을 쓴다.

**받아들일 기준.** 칸 1,000개짜리 요소 하나에서 칸 위를 움직이면 칸마다 다른 tooltip이 뜨고, UIA가 칸을 항목으로 읽는다. 답하지 않는 요소의 동작은 그대로다. 칸마다 요소를 만드는 지금 방식과 같은 결과를 test로 비교한다.

---

## 요청 3. menu: 항목 표현력 — 아이콘과 표식 병용, 일부 상태, 설명 줄, 묶음 제목, 오른쪽 글의 뜻

**중요도: 높음**

**필요한 것.**
1. 체크·라디오 항목이 자기 아이콘과 표식을 함께 보인다.
2. 체크 항목의 "일부 켜짐"(가운데 줄) 상태.
3. 항목 아래(또는 옆)에 흐린 설명 한 줄 — 보통 꺼진 이유나 한 줄 안내.
4. 누르지 않는 묶음 제목 줄("최근 항목", "프로젝트 규칙").
5. 오른쪽 글이 단축키인지 부가 정보(개수·규칙 이름)인지 구분하고, 보조 기술에 맞게 내보낸다.

**흔한 쓰임.** 보기 메뉴의 "표시할 열" 체크 목록(아이콘 + 체크), 하위 항목 일부만 켜진 "모두 선택" 항목, 꺼진 명령에 "먼저 폴더를 열어야 합니다"라고 알리는 것, 구분선 대신 제목이 있는 묶음, 오른쪽에 "Ctrl+O" 또는 "12개 · 1.2 GB".

**지금 luil에서 안 되는 점.**
- `src/ui/menu_element.cpp:82-84`에서 체크 항목은 체크 글리프만, 라디오는 글리프 없이 점만 그리고 `menu_item_config::icon`(`include/luil/ui/menu_element.h:19`)은 무시한다.
- `menu_item_config`(`menu_element.h:13-36`)에는 `checked`(bool)뿐이다. `access_info::mixed`(`include/luil/ui/accessibility.h:138`)가 있는데 메뉴 항목의 `accessibility()`는 싣지 않는다(`menu_element.cpp:128-142`).
- 설명·꺼진 이유를 담을 칸이 없다. `access_info::help`(`accessibility.h:169`)는 UIA HelpText로 나가고 tooltip에서 채워지는데 메뉴 항목에는 tooltip이 없어 늘 비어 있다.
- `menu_item_kind`는 `action`·`check`·`radio`뿐이라(`menu_element.h:11`) 누르지 않는 제목 줄이 없다. 꺼진 항목으로 흉내 내면 보조 기술이 "비활성 메뉴 항목"으로 읽는다.
- 오른쪽 글(`shortcut_text`, `menu_element.h:27`)은 화면에만 있다. `menu_item_element::accessibility()`는 `access_key`만 싣고(`menu_element.cpp:139-140`) UIA의 `AcceleratorKey`를 채우는 곳이 `src` 어디에도 없다(웹뷰 설정 외 검색 결과 없음). 또 그 칸에는 단축키 아닌 글도 쓰는데, 그것을 단축키로 알리면 오답이 된다.

**제안 API(선택).**

```cpp
enum class menu_item_kind { action, check, radio, header };  // header: 눌리지 않는 묶음 제목

enum class menu_trailing_kind { shortcut, detail };

struct menu_item_config
{
    // ... 기존 필드
    // check에서만 뜻이 있다. 참이면 checked보다 앞서 가운데 줄로 그리고 보조 기술에는 일부 상태로 읽힌다.
    bool mixed { false };
    // 항목 글 아래에 흐리게 그리는 한 줄이다. 비면 줄을 만들지 않는다.
    // 보조 기술에는 HelpText로 나간다 (꺼진 항목에서도 읽힌다).
    std::u8string description {};
    // shortcut이면 UIA AcceleratorKey로, detail이면 설명(HelpText)으로 나간다.
    menu_trailing_kind trailing_kind { menu_trailing_kind::shortcut };
};

struct menu_config
{
    // ... 기존 필드
    // 참이면 체크·라디오 표식 칸을 아이콘 칸과 따로 둔다. 한 항목이라도 표식과 아이콘을 함께 가지면
    // 모든 항목이 같은 열 구성을 따라 글 시작 위치가 어긋나지 않는다.
    bool separate_mark_column { false };
};
```

**받아들일 기준.**
- `separate_mark_column`이 참인 메뉴에서 체크·라디오 항목의 표식과 아이콘이 함께 보이고, 글 시작 위치가 모든 항목에서 같다. `width_for`·`height_for`가 그림과 같은 값을 낸다. 거짓이면 기존 raster와 같다.
- `mixed`의 체크는 가운데 줄로 그려지고 UIA가 `ToggleState_Indeterminate`로 읽는다(`uia_provider` test). 누름의 결과는 앱이 정한다.
- `description`이 있는 항목은 줄이 늘어난 높이를 `menu_element::height_for`와 배치가 같은 값으로 쓰고, 꺼진 항목에서도 HelpText로 읽힌다. 키보드 탐색이 건너뛰는 규칙(비활성)은 그대로다.
- `header` 항목은 눌리지 않고 ↑↓·글자 찾기·접근 키가 건너뛴다. UIA에서 이름만 있는 글(`static_text`)로 읽히고 메뉴 항목 수·위치 계산에 들어가지 않는다.
- `shortcut` 종류의 오른쪽 글은 UIA `AcceleratorKey`, `detail`은 HelpText로 읽힌다. 비어 있으면 둘 다 비어 있다.
- 고대비 팔레트에서 새 요소(설명·제목)가 읽을 수 있는 대비를 가진다.
- 기본값(새 칸 전부 비움)에서 기존 test와 raster가 그대로 통과한다.

---

## 요청 4. table·목록: 머리글 구분선, 열 접근 이름, 열별 여백과 가운데 정렬, 머리글 칸 내용, 행별 접근 역할

**중요도: 높음**

### 4.1 머리글 열 구분선을 끌 수 있게

**왜 필요한가.** 데이터 표는 머리글에 열 사이 세로선을 긋는 모양과, 선 없이 글자만 두고 머리글 아래 가로선 하나로 끝내는 모양이 모두 흔하다. 지금 머리글 칸은 오른쪽에 짧은 세로선을 **조건 없이** 그린다(`src/ui/table_element.cpp:563-564`). 열 폭을 못 끌게(`table_column::resizable = false`) 해도 선이 남고(`resizable`은 경계 손잡이만 막는다 — `table_element.cpp:645`), "끌 수 있는 경계를 알린다"는 선의 목적과도 어긋난다.

**바라는 동작.** 표 단위로 `all`(지금과 같다), `resizable_only`(끌 수 있는 열의 오른쪽에만), `none`(그리지 않는다)을 고른다. 손잡이의 동작·커서는 그대로다.

```cpp
enum class table_header_separators { all, resizable_only, none };

struct table_config
{
    // ... 기존 필드
    table_header_separators header_separators { table_header_separators::all };
};
```

**기준.** 기본값에서 기존 raster와 배율 1·1.5·2의 열 경계 일치 test가 그대로 통과한다. `none`에서 구분선 픽셀이 칠해지지 않고 머리글 아래 가로선과 정렬 화살표는 그대로다. `resizable_only`는 `resizable = false` 열 오른쪽에 선이 없다. 가로 스크롤·고정 열(`frozen_columns`)이 있는 표에서도 같다. `none`에서도 열 경계 끌기가 폭 변화량을 낸다.

### 4.2 열의 접근 이름을 보이는 머리글 글과 따로

**왜 필요한가.** 선택 상자 열·아이콘 열·상태 점 열처럼 머리글에 보일 글이 없거나 한두 글자뿐인 열이 있다. 보조 기술은 그 열의 머리글을 "선택", "상태"로 읽어야 한다. 지금 `table_column::header`(`include/luil/ui/table_element.h:40-41`)는 화면에 그리는 글이면서 보조 기술의 열 이름이라, 글자 없이 두면 이름 없는 머리글 항목(HeaderItem)이 되고, 글자를 넣으면 화면에도 보인다(`table_element.cpp:584`, 손잡이는 `:485`).

**바라는 동작.** 열에 접근 이름을 따로 줄 수 있다. 비어 있으면 `header`가 이름이다.

```cpp
struct table_column
{
    // ... 기존 필드
    // 보조 기술이 읽는 열 이름이다. 비어 있으면 header다.
    std::u8string access_name {};
};
```

**기준.** `header`가 비고 `access_name`이 "선택"인 열의 머리글 칸이 UIA에서 이름 "선택"인 HeaderItem으로 읽힌다. 열 경계 손잡이(`access_role::handle`)의 이름도 같은 규칙이다. `access_name`이 비면 기존과 같다. 정렬 표시·재배치의 기존 접근성 동작이 달라지지 않는다.

### 4.3 열별 안쪽 여백과 가운데 정렬

**왜 필요한가.** 상태·점수·단위·순위처럼 한두 글자를 보이는 좁은 열은 표에 흔하다. 칸 안쪽 여백이 상수 `table_cell_padding`(8) 하나(`table_element.h:85`, `table_element.cpp:112-113`)라 칸 폭이 글자 폭에 16을 더한 값보다 좁으면 머리글이 `…`로 줄거나 잘린다. 호출하는 쪽은 열을 일부러 넓혀야 해서 밀집 표를 못 만든다. 또 이런 열은 가운데 정렬이 자연스러운데 `column_align`에는 `start`·`end`뿐이다(`table_element.h:28-32`).

**바라는 동작.** 열마다 좌우 안쪽 여백을 정할 수 있다(머리글과 본문이 같은 값을 써서 글의 끝이 맞는다). `column_align::center`를 더한다.

```cpp
enum class column_align { start, end, center };

struct table_column
{
    // ... 기존 필드
    // 칸 글의 좌우 안쪽 여백이다 (논리 픽셀). 음수면 table_cell_padding이다.
    float cell_padding { -1.0f };
};
```

**기준.** 고정 폭 측정기로 두 글자의 폭이 22일 때, 폭 30의 열에서 `cell_padding = 4`면 머리글이 잘리지 않고 기본 여백(8)에서는 잘린다. `center` 열의 머리글·본문 칸 글의 가운데가 열 폭의 가운데와 같다(정렬 화살표가 있으면 글 자리가 화살표 몫만큼 줄고 그 안에서 가운데). 음수(기본)인 표의 raster가 기존과 같다. 표가 그리는 글(`cell_text`)과 머리글에만 적용되고 앱이 짓는 칸(`build_cell`)에는 영향이 없다고 문서에 적는다. 배율 1·1.5·2에서 머리글과 본문의 경계·글 위치가 물리 픽셀까지 같다.

### 4.4 머리글 칸에 글 외의 내용

**왜 필요한가.** 머리글에 "전체 선택" 체크 상자, 필터 단추, 아이콘이 들어가는 표가 많다.

**지금 안 되는 점.** 머리글 칸(`table_header_cell_element`, `src/ui/table_element.cpp:497-590`)은 글 한 줄과 정렬 화살표만 그린다. `table_config`에 머리글 칸을 짓는 길이 없다(본문 칸에는 `build_cell`이 있다).

**제안 API(선택).**

```cpp
// 머리글 칸 하나를 호출하는 쪽이 짓는다. nullptr이면 지금처럼 글 한 줄이다.
using table_header_builder = std::function<std::unique_ptr<ui_element>(const table_column& column)>;

struct table_config
{
    // ... 기존 필드
    table_header_builder build_header {};
};
```

**기준.** `build_header`가 요소를 돌려준 열은 그 요소가 칸 자리에 서고(가로 스크롤·고정 열에서 본문 열과 같은 경계), 정렬 요청(머리글 누름)과 열 경계 끌기가 그 요소 밖 자리에서 그대로 동작한다. 요소 안의 단추를 누르면 정렬이 청해지지 않는다. UIA에서 머리글 칸이 HeaderItem 아래에 그 요소를 자식으로 읽는다. 비우면 기존과 같다.

### 4.5 가상 목록·표 행의 접근 역할을 항목별로

**왜 필요한가.** 묶음 제목 줄·구분 줄이 섞인 목록에서 제목 줄이 "목록 항목"으로 읽히면 항목 수와 위치("12개 중 3번째")가 어긋난다.

**지금 안 되는 점.** 묶음 머리행을 가진 목록(`grouped_list_element`)은 머리행을 `access_role::header`로 이미 읽힌다(`src/ui/grouped_list_element.cpp:61-64`). 그러나 가상 목록·표 본문의 행 역할은 목록 전체에 하나다(`virtual_list_config::row_role`, `include/luil/ui/virtual_list_element.h:236`, 적용은 `src/ui/virtual_list_element.cpp:903`). `virtual_list_item`(`virtual_list_element.h:23-`)에는 역할 칸이 없어 같은 목록 안에 제목 줄을 섞을 수 없다.

**제안 API(선택).** `virtual_list_item::role`(`std::optional<access_role>`, 없으면 `row_role`). 역할이 `header`·`group`·`static_text`·`separator`인 항목은 선택·위치 계산에서 빠진다.

**기준.** 제목 항목이 UIA에서 선택 가능한 항목이 아니라 지정한 역할로 읽히고, 항목 수·위치 계산에서 빠진다. 키보드 이동은 그 항목을 건너뛴다(`enabled = false`와 같은 규칙). 비우면 기존과 같다.

---

## 요청 5. choice_group: 칸별 비활성, 비활성 라디오 그리기, 라디오의 폭 답

**중요도: 높음**(5.1·5.2는 결함을 포함한다)

**왜 필요한가.** 설정 화면에서 "아직 쓸 수 없는 선택지"를 같은 묶음 안에 흐리게 두는 일은 흔하다(조건이 안 맞는 옵션, 준비 중인 옵션).

**지금 luil에서 안 되는 점.**
1. **라디오 모양(`choice_style::radio`)은 비활성이어도 흐리게 그려지지 않는다.** 선택 묶음(`toggle`)의 칸은 `enabled()`를 보고 글자색을 `disabled_foreground`로 낮추는데(`src/ui/choice_group_element.cpp:128,143-144`), 라디오 칸은 hover 바탕에만 `enabled()`를 쓰고 고리·점·글자는 항상 활성 색이다(`:50,56,60-67,75`).
2. **칸 하나만 비활성으로 둘 수 없다.** `choice_item`에는 `value`·`label`뿐이다(`include/luil/ui/choice_group_element.h:31-36`). 묶음에 `set_enabled(false)`를 걸어도 칸의 `enabled()`는 그대로다(`ui_element::set_enabled`는 자기 값만 바꾼다 — `src/ui/ui_element.cpp:294-297`, 칸 쪽에서 `set_enabled`를 부르는 곳이 `choice_group_element.cpp`에 없다). 같은 묶음에서 일부만 못 쓰게 하려면 묶음을 칸마다 쪼개야 하고, 그러면 한 선택 container로 읽히지 않으며 방향키 이동도 끊긴다.
3. 라디오 묶음은 `preferred_size`가 `nullopt`라(`choice_group_element.cpp:271-274`, 문서는 `choice_group_element.h:90`) `add_fit`에서 폭이 0이 된다.

**바라는 동작.**
- `choice_item`에 `enabled`를 둔다(기본 참). 거짓인 칸은 눌리지 않고, 방향키 이동·글자 찾기·초점 순서에서 건너뛰고, 선택 상태가 있어도 흐리게 그리며, 보조 기술에 비활성으로 읽힌다.
- 라디오 칸의 고리·안쪽 점·글자가 비활성이면 `disabled_foreground` 계열로 낮아진다(선택 묶음의 칸이 하는 것과 같은 규칙, 고대비 포함).
- 묶음 자체가 비활성이면 모든 칸이 비활성으로 선다.
- 라디오 묶음이 선택 묶음처럼 `preferred_size`를 답한다(가장 긴 글 + 표시 부분 + 여백의 폭, `height_for` 높이).

```cpp
struct choice_item
{
    std::u8string value {};
    std::u8string label {};
    // 거짓이면 이 칸은 눌리지 않고 흐리게 그려진다.
    bool enabled { true };
};
```

**받아들일 기준.**
- `enabled = false`인 라디오·선택 묶음 칸의 raster가 활성 칸과 다르고 글자색이 `disabled_foreground`다(어두운·밝은·고대비 팔레트).
- 비활성 칸을 누르거나 방향키·글자 찾기로 고를 수 없고 `select` 메시지가 나가지 않으며, Tab·방향키 순서가 건너뛴다.
- 묶음에 `set_enabled(false)`를 건 뒤 모든 칸이 비활성으로 그려진다.
- UIA에서 비활성 칸이 IsEnabled = false이고 SelectionItem 패턴이 선택을 막는다.
- 라디오 묶음의 `preferred_size`가 가장 긴 라벨 폭 기준이고 `add_fit`으로 담았을 때 라벨이 잘리지 않는다.
- 기본값(모든 칸 활성)에서 기존 test가 그대로 통과한다.

---

## 요청 6. 결함 후보: 메뉴 구분선 번짐, 목록 hover 바탕 모양, 불투명 자식의 끌어 놓기 가림

**중요도: 보통.** 아래는 새 기능이 아니라 코드를 읽고 의심되는 어긋남이다. "배율 1에서 계산하면"처럼 읽기 근거를 적었다. 실행으로 확인한 것이 아니므로 raster test로 먼저 재현해 달라.

### 6.1 메뉴 구분선이 반 픽셀에 걸린다

`src/ui/menu_element.cpp:290-291`은 구분선을 `item_box.y - (menu_separator_height * scale) / 2`에 1px 높이 사각형으로 긋는다. 구분선 줄 높이가 9라서 배율 1에서 y가 정수 + 0.5가 되고, 그리는 붓(`solid_paint`, `src/ui/draw_primitives.cpp:174-180`)은 안티앨리어싱이 켜져 있어 선이 두 픽셀 줄에 반씩 걸려 번질 것으로 읽힌다. 같은 계열의 구분선(`src/ui/draw_primitives.cpp:563`)은 안티앨리어싱을 끄고 긋는다.

**기준.** 배율 1·1.25·1.5·2에서 메뉴 구분선이 정확히 한 줄(또는 `round(scale)` 줄)의 불투명 픽셀이다(raster test).

### 6.2 가상 목록의 hover·눌림 바탕이 모서리 없이 줄 전체다

고른 행은 좌우 2px·위아래 1px을 들이고 `row_corner_radius`로 둥글게 그리는데(`src/ui/draw_primitives.cpp:571-585`), hover와 눌림 바탕은 둥글기 없는 전체 사각형이다(`src/ui/virtual_list_element.cpp:185-195`). 같은 행이 hover일 때와 고른 때의 모양이 달라 둥근 행 디자인에서는 어긋난다.

**기준.** hover·눌림 바탕이 고른 행과 같은 들임·모서리(`row_corner_radius`)를 쓴다. 고른 행 위의 hover 표시는 지금처럼 없다. 기존 raster가 바뀐다면 한 줄 설정(`virtual_list_config::row_corner`)으로 옛 모양을 고를 수 있게 한다.

### 6.3 불투명 자식이 조상의 끌어 놓기 대상을 가린다

`ui_element::drop_hit_test`(`src/ui/ui_element.cpp:627-654`)는 자식을 먼저 훑고, `hit_opaque` 자식이 그 자리를 덮으면 `blocked`를 돌려주어 조상의 `drop_target`을 보지 않고 끝낸다(`include/luil/ui/ui_element.h:355-361`, `include/luil/ui/ui_tree.h:86-92`). 메뉴·scrim·toast에는 맞는 규칙이지만, 클릭을 흡수하려고 `hit_opaque`를 켠 평범한 카드·패널이 있는 화면에서는 조상에 단 파일 끌어 놓기가 그 자리에서만 거절된다. OS 파일 끌어 놓기는 "찾지 못함"일 때만 창 전체 처리로 물러서므로(`ui_element.h:355-356`) 거절 자리가 생긴다.

**기준.** 둘 중 하나. (a) `hit_opaque` 요소가 끌어 놓기를 조상에게 통과시키는 설정(`set_drop_transparent(true)`)을 갖는다. (b) 문서에 이 규칙을 의도로 적고 "`hit_opaque` 자식을 둔 조상의 drop 대상은 그 자리에서 거절된다"를 명시한다. (a)를 고르면 기본값은 지금처럼 가림이고, 통과를 켠 `hit_opaque` 자식 위의 파일 놓기가 조상에게 전달되는 test가 있다.

---

## 요청 7. 메뉴 막대·하위 메뉴: 접근 키 밑줄 정책, 항목 강조 모양, 하위 메뉴 popup 놓기 도우미

**중요도: 보통**

### 7.1 접근 키 밑줄을 연 방법으로 가른다

**지금.** 막대 항목은 키보드로 들어왔을 때만 밑줄을 긋는다(`src/ui/menu_bar_element.cpp:92`). 그러나 막대가 열어 둔 메뉴 안의 항목은 막대가 서 있기만 하면 늘 긋는다(`src/ui/ui_interaction.cpp:4717`의 `menu_keys`, 그리기 `src/ui/menu_element.cpp:115-124`). 포인터로 연 메뉴에도 밑줄이 서는 것이다. 이 대가는 luil의 설계 문서가 이미 적어 두었고 대안(길 c)도 있다(`docs/menu-bar-design.md:180-186`, 결정 8 — "`menu_config`에 밑줄 여부 칸을 더하고 `make_menu_bar_popup`이 `state.keyboard`로 채운다").

**요청.** 결정 8의 길 c를 채택한다. `menu_config::show_access_underline`(기본 지금처럼 `menu_keys`를 따른다)을 두고 `make_menu_bar_popup`이 `menu_bar_state::keyboard`로 채운다. 하위 메뉴가 같은 값을 물려받는 길도 문서에 적는다.

**기준.** 포인터로 연 막대 메뉴에는 밑줄이 없고 키보드(Alt/F10)로 연 메뉴에는 항목마다 선다. 접근 키가 라벨에 없을 때 "(N)"을 붙이는 폭 규칙은 그대로다(폭이 상태마다 흔들리지 않는다).

### 7.2 막대 항목의 hover·열림 바탕이 줄 전체 높이다

**지금.** 항목 칸이 막대 전체 높이로 배치되고(`src/ui/menu_bar_element.cpp:316`), 그 칸 전체를 둥근 사각형으로 칠한다(`:79`). 막대가 caption 바로 아래에 붙는 창에서는 바탕이 줄 위·아래 끝까지 닿아 항목이 떠 있는 알약 모양이 되지 않는다.

**요청.** `menu_bar_config::item_inset`(논리 픽셀, 기본 0)으로 항목 바탕의 위아래 여백을 정한다. 칸(눌리는 자리)은 그대로고 그림만 줄어든다.

**기준.** 기본 0에서 기존 raster와 같다. 값을 주면 바탕 높이가 줄 높이에서 위아래 여백을 뺀 값이고 글은 줄 가운데에 선다. 눌리는 자리와 접근성 bounds는 줄 전체다.

### 7.3 하위 메뉴 popup을 놓는 도우미

**지금.** `make_menu_bar_popup`(`include/luil/app/menu_popup.h:55`)은 막대 항목 아래의 최상위 메뉴만 놓는다. 하위 메뉴는 호출하는 쪽이 부모 popup 안의 항목 세로 위치(`menu_padding + 앞 항목 높이 합 + 구분선 줄`)를 직접 계산해 `menu_popup_config::x/y`에 주어야 한다. luil의 데모도 그렇게 한다(`examples/demo/shell_menu.cpp:232-267`). 항목 높이·구분선 규칙이 라이브러리에서 바뀌면 호출하는 쪽의 계산이 조용히 어긋난다.

**제안 API(선택).**

```cpp
// 부모 메뉴의 `key` 항목 오른쪽에 하위 메뉴 popup을 놓는다. 부모 popup의 폭과 항목 자리는 라이브러리가 안다.
[[nodiscard]] ui_popup make_submenu_popup(const ui_popup& parent, const menu_config& parent_menu, std::u8string_view key, menu_config child, menu_popup_config popup, rect_f limit);
```

또는 같은 계산을 공개하는 `menu_element::item_top(const menu_config&, std::u8string_view key)`.

**기준.** 구분선이 낀 메뉴·화면 오른쪽 끝(왼쪽으로 뒤집힘)·배율 1~2에서 하위 메뉴의 위 끝이 부모 항목의 위 끝과 같다. 데모가 이 도우미로 바뀌어 손계산이 사라진다.

---

## 요청 8. breadcrumb·stack: 앞 조각 고정, 맞춤 배치에서 접힘, 조각 글리프, 지금 자리 칩

**중요도: 보통**

**읽은 것(요청이 아닌 것).** luil의 경로 막대는 폭이 모자라면 앞쪽 조각을 "…" 단추로 접고 그 단추가 `open_collapsed`로 접힌 조각의 키를 낸다. 지금 자리(마지막 조각)는 끝까지 남고 누를 것이 없다. 모두 설계 문서(`docs/breadcrumb-design.md`)에 적힌 의도이고 그대로 좋다. 아래는 그 위에 얹는 것이다.

### 8.1 앞쪽 조각을 접지 않고 남긴다

**왜 필요한가.** 어느 작업 공간·드라이브 안인지(맨 앞 조각)와 지금 자리(끝)가 함께 보여야 하는 화면이 많다. 지금은 접기가 항상 맨 앞 조각부터라(`src/ui/breadcrumb_element.cpp:187-196`의 `collapsed_count`) 깊이 들어가면 맨 앞 조각이 먼저 사라진다.

**제안.** `breadcrumb_config::pinned_leading`(0이면 지금과 같다). 앞의 N개 조각은 접지 않고, 접기는 그 다음 조각부터 한다. "…" 단추는 고정 조각 바로 뒤에 선다.

**기준.** `pinned_leading = 1`에서 폭이 줄어도 첫 조각이 남고, 접힌 조각의 키가 `open_collapsed`에 앞에서부터(고정 조각 제외) 온다. 폭이 첫 조각과 지금 자리를 모두 못 담으면 지금 자리의 글을 줄이는 기존 규칙을 쓴다. 0이면 기존 raster·test와 같다.

### 8.2 맞춤 폭에서도 접힌다

**지금 안 되는 점.** 막대의 `preferred_size`는 접지 않은 전체 폭을 답하고 `available_width`를 쓰지 않는다(`src/ui/breadcrumb_element.cpp:272-275`). 가로 stack의 맞춤 항목(`add_fit`)은 자식에게 폭 제한 없이(무한) 묻고 답한 폭을 그대로 자리로 주므로(`src/ui/stack_element.cpp:77`, `:135-136`) 맞춤으로 담은 막대는 접히지 않고 넘친다. 줄어드는 길은 유연 항목(`weight > 0`)의 `minimum`·`maximum`뿐이라(`include/luil/ui/stack_element.h:67-94`) 호출하는 쪽이 `maximum`에 원하는 폭을 미리 재어 넣으면 같은 효과를 낼 수 있다. 맞춤 항목(`fit`)이 스스로 줄어드는 길은 없고, 호출하는 쪽이 매번 미리 재야 한다는 점이 빈자리다.

**제안.** 호출하는 쪽이 미리 재지 않아도 되도록, `stack_item`에 맞춤 항목이 모자랄 때 줄어드는 설정을 더한다.

```cpp
struct stack_item
{
    // ... 기존 필드
    // fit인 항목이 자리가 모자랄 때 `minimum`까지 줄어든다 (CSS의 flex-shrink와 같다).
    //  - 줄어든 폭으로 자식을 다시 배치하므로 접는 막대는 접고 글은 줄인다.
    bool shrink { false };
};
```

**기준.** 가로 stack에서 맞춤 + `shrink` 항목이 남는 자리가 원하는 폭보다 좁으면 그 폭으로 배치되고(막대는 접히고), 충분하면 원하는 폭 그대로다. `shrink`가 거짓이면 기존 배치와 같다.

### 8.3 조각 앞 글리프

**지금 안 되는 점.** `breadcrumb_segment`는 `key`·`label`·`has_children`뿐이고(`include/luil/ui/breadcrumb_element.h:11-18`) 조각은 글만 그린다(`src/ui/breadcrumb_element.cpp:56-67`). 집·드라이브·폴더 아이콘이 붙는 첫 조각을 만들 수 없다.

**제안.** `breadcrumb_segment::glyph`(codicon 코드포인트, 0이면 없음). 글리프는 조각 글 앞에 서고 같은 hover·접근 이름(글리프는 이름에 넣지 않는다)을 쓴다. 폭 계산(`item_width`, `:87-90`)과 접힘 계산이 글리프 폭을 포함한다.

**기준.** 글리프가 있는 조각이 폭 계산·접힘·hit 영역에서 어긋나지 않는다(배율 1~2). 글리프만 있고 라벨이 빈 조각은 접근 이름이 비지 않도록 `access_name`을 따로 받는다.

### 8.4 지금 자리 조각의 바탕 칩

**왜 필요한가.** 경로 막대에서 지금 자리를 평소에도 옅은 바탕 칩으로 보이게 하는 디자인이 있다. 지금은 지나온 조각이 hover일 때만 바탕을 칠하고 지금 자리는 진한 글씨로만 구분한다(`breadcrumb_element.cpp:60-61`).

**제안.** `breadcrumb_config::current_background`(`std::function<ui_color(const ui_color_palette&)>`, 비면 바탕 없음). 모양은 hover 바탕과 같은 모서리를 쓰고 hover 효과·접근성 역할·이름은 바뀌지 않는다.

**기준.** 비우면 기존 raster와 같다. 선택자를 주면 마지막 조각의 사각형만 그 색으로 칠해진다. 조각이 하나뿐인 막대와 앞쪽이 접힌 막대(`collapsed_count`)에서도 칩이 남는다. 고대비에서 선택자의 색이 규칙을 따른다.

---

## 요청 9. info bar: 제목과 본문을 한 줄에 잇는 배치와 낮은 높이

**중요도: 보통**

**왜 필요한가.** 작업 결과·동기화 상태처럼 짧은 알림은 한 줄에 "굵은 제목 + 흐린 설명"을 잇고 막대 높이도 낮게(약 32px) 쓰는 경우가 많다. 지금 정보 막대는 제목과 본문이 항상 위아래로 선다(높이 계산 `max(한 줄, 제목 높이 + 본문 높이)` — `src/ui/info_bar_element.cpp:122-132`, 그림 `:241-246`). 한 줄이려면 제목만 쓰거나 본문만 써야 하고, 둘을 함께 보이면 최소 높이 40을 넘겨 두 줄 막대가 된다. 최소 높이는 `max(info_bar_minimum_height, control_size)`(`info_bar_element.cpp:98`)이고 상수가 40이라(`include/luil/ui/info_bar_element.h:14`) 키울 수만 있고 줄일 수 없다.

**바라는 동작.**
1. 배치를 고를 수 있다. `stacked`는 지금과 같다. `inline_text`는 제목 뒤에 본문을 같은 줄에 이어 그린다. 본문은 흐린 색이고 폭이 모자라면 본문의 끝부터 줄인다(제목은 마지막까지 남는다). `inline_text`에서 본문은 줄을 바꾸지 않는다(`max_lines`는 무시).
2. 최소 높이를 막대별로 정할 수 있다. 비워 두면 `info_bar_minimum_height`다. 값은 한 줄 높이에 위아래 여백 바닥(8씩)을 더한 값보다 작아지지 않게 다듬는다.
3. 접근 이름은 지금처럼 심각도 낱말, 제목, 본문을 공백으로 이은 글이다(배치와 무관).

```cpp
enum class info_bar_layout
{
    stacked,      // 제목 아래에 본문 (기본)
    inline_text,  // 제목 뒤에 본문이 같은 줄에
};

struct info_bar_config
{
    // ... 기존 필드
    info_bar_layout layout { info_bar_layout::stacked };
    // 최소 높이다 (논리 픽셀). 0이면 info_bar_minimum_height다.
    float minimum_height { 0.0f };
};
```

**받아들일 기준.**
- 기본 설정에서 `info_bar_element::measure`와 기존 raster·접근성 test가 그대로 통과한다.
- `inline_text`에서 `measure(...).height`가 한 줄 막대의 높이(`minimum_height = 32` 기준 32)이고, 글리프·제목·본문·닫기 단추가 같은 줄의 가운데에 선다.
- 폭을 줄이는 test에서 본문이 먼저 `…`로 줄고, 본문이 사라진 뒤에야 제목이 줄어든다.
- 동작 단추가 있는 막대에서 단추가 옆에 서는 규칙(`info_bar_side_action_minimum_text`)이 `inline_text`에서도 선다.
- `minimum_height`가 한 줄 높이와 여백 바닥으로 다듬어지는 경계 test가 있다.

참고: 심각도별 색 바탕은 요청하지 않는다. luil의 정보 막대 설계가 중립 바탕을 의도로 정했다(`docs/info-bar-design.md`).

---

## 요청 10. 글자 그리기 품질 정책: 앱이 회색조를 고를 수 있게

**중요도: 보통**

**왜 필요한가.** 글자 둘레의 색 번짐(LCD 서브픽셀 안티앨리어싱)은 화면 캡처, 투명·반투명 합성, 회전·확대, 일관된 모양이 중요한 제품에서 바라지 않는 경우가 있다. 앱은 "항상 회색조로 그린다"고 정할 수 있어야 한다.

**지금 안 되는 점.** `set_text_render_quality`(`include/luil/ui/draw_primitives.h:87`)는 공개 함수지만 프로세스 전체의 값 하나이고(`src/ui/draw_primitives.cpp:48-57,274`), Win32 창이 **만들어질 때와 OS 설정이 바뀔 때(`WM_SETTINGCHANGE`)마다** OS의 글꼴 다듬기 설정으로 덮어쓴다(`src/win32/win32_window.cpp:411,1344`). 그래서 시작할 때 한 번 정해도 곧 OS 값으로 돌아가고, 매 frame 다시 부르는 길밖에 없다.

**바라는 동작.** 앱이 글자 그리기 품질의 **정책**을 정한다. 정책은 OS 설정을 읽는 쪽보다 앞서고, OS 설정이 바뀌어도 앱이 정한 정책이 남는다.
- `follow_system`(기본): 지금 동작.
- `grayscale`: OS 설정과 무관하게 회색조.
- `subpixel_lcd`: OS 설정과 무관하게 LCD를 청한다. 표면이 지원하지 않으면(투명 합성 등) 지금처럼 회색조로 낮아진다.

```cpp
enum class text_render_policy { follow_system, grayscale, subpixel_lcd };

// 앱이 시작할 때 한 번 정한다. 플랫폼이 OS 설정을 다시 읽어도 이 정책이 먼저다.
void set_text_render_policy(text_render_policy policy) noexcept;
```

**받아들일 기준.**
- 정책을 정하지 않으면 기존 동작·test가 그대로다.
- `grayscale`을 정한 뒤 OS 설정 재읽기(`WM_SETTINGCHANGE` 경로)를 흉내 내도 `text_render_quality`가 회색조로 남는다(platform test).
- `grayscale`에서 같은 문구를 어두운·밝은 배경에 그린 raster가 색 번짐 없이(글자 픽셀에서 R=G=B 계열의 회색조 보간) 나온다.
- `follow_system`에서 OS가 ClearType일 때 기존처럼 LCD가 켜지고, 투명 WebView hole이 있는 frame은 지금처럼 LCD가 꺼진다.
- 정책이 소수 위치 글리프 배치·자간 규칙에 영향을 주지 않는다(`draw_primitives.h:74-79`의 "픽셀 격자에 스냅하지 않는다").

---

## 요청 11. app host: UI thread 전용 요청(앱 정의 UI 명령, 화면 남기기)을 logic thread에서 직접 보내기

**중요도: 보통**

**왜 필요한가.** 오래 걸리는 작업이 끝난 순간 앱 상태(logic thread)가 "지금 화면을 파일로 남겨라", "앱 정의 UI 명령(셸 실행·파일 대화상자 같은 것)을 실행하라"를 보내야 하는 경우가 있다.

**지금 안 되는 점.** UI thread 전용 요청의 게시 함수는 클립보드(`post_clipboard_request`)와 정해진 창 명령(`post_ui_command(ui_command)`)뿐이다(`include/luil/app/app_host.h:745,753`). `ui_command`는 고정 열거형이라(`include/luil/ui/ui_events.h:564-585`) 앱이 정의한 명령(`app_ui_command`, `ui_events.h:589-595`)과 화면 남기기(`capture_request`, `ui_events.h:783-790`)를 보내는 길은 **요소 액션이 돌려주는 길**뿐이고 logic thread에서 직접 게시하는 함수가 없다(`take_app_ui_commands`·`take_capture_requests`는 큐를 꺼내는 쪽이다 — `app_host.h:782,786`).

**제안 API(선택).** `app_host::post_app_ui_command(app_ui_command)`와 `app_host::post_capture_command(capture_command)`. `post_ui_command`와 같은 규약(어느 thread에서나 부를 수 있고, 길이 연결되지 않았으면 아무 일도 없다).

**기준.** logic thread에서 게시한 요청이 UI thread의 `execute_app_ui_command`·캡처 경로에서 요소 액션이 낸 것과 같은 순서·인자로 실행된다. 길이 없는 플랫폼에서는 아무 일도 없다.

---

## 요청 12. 작은 컨트롤의 치수와 구성: 글자 단추, 체크 상자, 토글 칩 색 견본, 배지 범주 색

**중요도: 낮음**

### 12.1 글자 단추의 글 크기·글리프 크기·최소 폭·내용 정렬

**지금 안 되는 점.** `text_button_config`(`include/luil/ui/dialog_elements.h:103-`)에는 글 크기·글리프 크기·안쪽 여백·최소 폭·내용 정렬 칸이 없다. 글은 스타일의 본문 크기(`src/ui/dialog_elements.cpp:264`), 글리프는 상수 14(`text_button_icon_size`, `dialog_elements.h:178`, 그리기 `dialog_elements.cpp:279-280`), 안쪽 여백 12·최소 폭 64(`dialog_elements.h:183`, `dialog_elements.cpp:864-867`), 글은 가운데에만 그린다. 메뉴 줄 오른쪽의 작은 단추나 밀집 도구 막대에는 크다. 오른쪽에 단축키 글을 붙일 칸도 없다.

**제안 API(선택).**

```cpp
struct text_button_config
{
    // ... 기존 필드
    // 0이면 스타일의 본문 크기다.
    float font_size { 0.0f };
    // 0이면 text_button_icon_size다.
    float glyph_size { 0.0f };
    // 음수면 text_button_padding · text_button_minimum_width다.
    float padding { -1.0f };
    float minimum_width { -1.0f };
    // 글·글리프를 놓는 쪽이다 (기본 가운데).
    text_button_content_align content_align { text_button_content_align::center };
    // 오른쪽에 흐리게 붙는 글이다 (단축키 같은 것). 비면 없다.
    std::u8string trailing_text {};
};
```

**기준.** 기본값에서 `preferred_size`와 기존 raster가 같다. 값을 주면 `preferred_size`와 그림이 같은 값을 쓴다. `trailing_text`가 접근 이름에 들어가지 않고(단축키는 별도 속성) 폭 계산에 든다.

### 12.2 체크 상자의 크기와 모서리를 요소별로

**지금 안 되는 점.** 상자 크기는 상수 `check_box_size`(14, `include/luil/ui/check_element.h:66`, 쓰임 `src/ui/check_element.cpp:122,135`), 모서리는 테마 전체의 `control_corner_radius`(`check_element.cpp:162,189`)이고 `check_config`(`check_element.h:30-49`)에 칸이 없다. 행 높이가 24 이하인 밀집 목록·표에서 조금 작게(13px)·다른 모서리로 쓰려면 테마를 건드려 다른 컨트롤까지 바뀐다.

**제안 API(선택).** `check_config::box_size`(0이면 `check_box_size`), `check_config::corner_radius`(음수면 테마 값).

**기준.** 기본값에서 raster가 같다. `box_size = 12`이면 `indicator_width_for`와 그린 상자가 12를 기준으로 서고 체크 표시·일부 상태 줄이 비율대로 줄어 상자 밖으로 나가지 않는다. `corner_radius = 0`은 각진 상자, 큰 값은 상자 반을 넘지 않게 다듬는다. 비활성·hover·초점 표시가 바뀐 크기에서도 어긋나지 않는다.

### 12.3 토글 칩의 앞 글리프·색 견본

**왜 필요한가.** 필터 칩 줄에서 칩마다 범주 색을 보이는 작은 점(색 견본)이나 아이콘을 앞에 두는 디자인이 흔하다.

**지금 안 되는 점.** `toggle_chip`은 켜지면 체크 표시가 붙는 칩인데(`include/luil/ui/check_element.h:23-27`) `check_config`에 글리프·색 견본 칸이 없다. 칩 안은 앞 체크 자리와 글뿐이다(`src/ui/check_element.cpp:308-313`의 폭 계산).

**제안 API(선택).** `check_config::chip_glyph`(codicon, 0이면 없음)와 `check_config::chip_swatch`(팔레트 선택자, 비면 없음). 켠 칩의 체크는 그대로 서고, 폭 계산(`preferred_size`)에 앞 요소가 든다. 색 견본의 색만으로 뜻을 말하지 않도록 글은 그대로 필요하다고 문서에 적는다.

**기준.** 비우면 raster와 폭이 같다. 있으면 켬/끔과 무관하게 폭이 같고(기존 규칙), 고대비에서 색 견본이 접혀도 칩의 테와 글이 남는다.

### 12.4 배지의 범주 색

**지금 안 되는 점.** `badge_tone`은 `neutral`·`accent`·`warning`·`error`뿐이고 `warning`·`error`는 글리프를 함께 그린다(`include/luil/ui/badge_element.h:9-21,50-55`). 이는 고대비에서 색만으로 뜻을 말하지 않으려는 의도로 알고 있다. 그렇다면 심각도가 아닌 범주 이름표(태그, 분류)에 앱이 고른 색을 쓸 길이 없다.

**제안 API(선택).** `badge_config::tone_color`(`std::function<ui_color(const ui_color_palette&)>`)로 바탕·테·글자 색을 팔레트에서 고른다. 심각도가 아니므로 글리프는 붙지 않고, 테(1px)는 지금처럼 늘 둘러서 고대비에서도 배지가 남는다.

**기준.** 비우면 기존 raster와 같다. 선택자를 주면 neutral 모양에 그 색이 입혀지고 고대비에서 선택자의 색이 규칙을 따른다.

---

## 요청 13. 표현 확장: toast 위치와 단추 폭, 텍스트 입력의 꼬리 글·경고 상태, 진행 막대의 구간

**중요도: 낮음**

### 13.1 toast

**지금 안 되는 점.** 쌓는 자리는 네 모서리뿐이다(`toast_corner`, `include/luil/ui/toast_element.h:37-42`). 아래 가운데·위 가운데에 두려면 호출하는 쪽이 slot을 가운데에 잡고 여백 0으로 한 모서리에 붙이는 식으로 흉내 내야 한다. 동작 단추 폭은 상수 64(`toast_action_width`, `toast_element.h:61`, 배치 `src/ui/toast_element.cpp:58-61,93`)라 라벨이 긴 단추("실행 취소")가 잘리고, 높이도 40 한 줄이다(`toast_height`, `:60`).

**제안 API(선택).** `toast_corner::top_center`·`bottom_center`. `toast_config::action_width`(0이면 64, 라벨 폭에 맞춘 값은 `action_width_for(label)`로 묻는다).

**기준.** 가운데 모서리에서 스택이 slot 가로 가운데에 서고 `margin`·`spacing`·`maximum_count`가 같은 규칙을 따른다. 기본값에서 raster가 같다. `action_width`가 글 폭 예약(`:93`)과 배치에 같은 값으로 쓰인다.

### 13.2 텍스트 입력의 꼬리 글과 경고 상태

**지금 안 되는 점.** `text_input_config`(`include/luil/ui/dialog_elements.h:232-`)의 오른쪽 부속은 지우기 단추와 숫자 스핀뿐이다. 입력 값 안내("Enter")·단위("MB")·글자 수 같은 꼬리 글을 둘 칸이 없다. 상태는 `invalid`(오류색 테)와 오류 글 한 가지뿐이라 "저장할 수 있지만 확인이 필요하다"는 경고(비오류) 상태를 칸에서 표현하지 못한다.

**제안 API(선택).** `text_input_config::trailing_text`(흐린 글, 폭 계산 `trailing_width_for`에 든다)와 `text_input_config::warning`(경고색 테와 글리프, 오류 글 칸 아래 줄은 경고 글 `warning_text`로 재사용). 접근성에서 경고 글이 `help`로 읽힌다.

**기준.** 비우면 raster가 같다. 꼬리 글이 있어도 입력 글이 보이는 안쪽 폭과 caret·IME 위치가 일치한다(`offset_at`·`text_span_bounds` test). `warning`이 `invalid`와 함께면 오류가 이긴다.

### 13.3 진행 막대

**지금 안 되는 점.** `progress_element`는 값 하나, 색은 `accent` 하나다(`include/luil/ui/progress_element.h:6-15,23`). 디스크 사용량·할당량처럼 구간을 나눠 보이거나(사용/예약/남음), 임계값을 넘으면 경고색으로 바뀌어야 하는 막대를 만들 수 없다.

**제안 API(선택).** `progress_config::segments`(`{ value, color 선택자 }` 목록, 비면 지금 동작)와 `progress_config::tone`(`ui_severity`, 경고·오류 색 선택). 합이 1을 넘으면 마지막 구간을 자른다. 접근성의 값은 합계이고 구간 설명은 `help`로 읽힌다.

**기준.** 비우면 raster가 같다. 구간이 둘 이상이면 앞 구간부터 이어 그려지고 고대비에서 구간 사이 경계가 남는다.

---

## 요청 14. caption: 앱 아이콘 색, 제목의 보조 글, 앱 단추 폭

**중요도: 낮음**

**왜 필요한가.** 에디터·IDE·파일 관리자는 창 제목 줄 왼쪽에 브랜드 색 아이콘을 두고, 제목 뒤에 열린 문서나 폴더 이름을 흐린 글로 잇는 모양을 흔히 쓴다("프로그램 이름 — 문서 이름"). 또 제목 줄 오른쪽에는 창 버튼(최소화·최대화·닫기)보다 좁고 촘촘한 명령 단추를 두는 구성이 많다. 지금 caption은 아이콘을 항상 caption 글자색으로 그리고(`src/ui/caption_element.cpp:159,167`), 제목은 한 가지 색의 한 줄이며(`:175`, `include/luil/ui/caption_element.h:39`), 앱 단추의 폭이 창 버튼의 폭과 같다(`caption_element.h:48-49`, 배치 `caption_element.cpp:133,138-139`). 이 구성을 그대로 만들 수 없다.

**바라는 동작.**
1. 앱 아이콘의 색을 팔레트 역할로 고를 수 있다. 비워 두면 지금처럼 caption 글자색이다.
2. 제목 뒤에 이어 그리는 보조 글(`subtitle`)을 둘 수 있다. 보조 글은 제목보다 흐린 색이고 폭이 모자라면 **보조 글을 먼저** 줄이고 그다음에 제목을 줄인다. 제목과 보조 글 사이 구분(" — ")은 호출하는 쪽이 글에 넣는다.
3. 앱 단추의 폭을 창 버튼 폭과 따로 정할 수 있다. 비워 두면 지금처럼 창 버튼 폭과 같다.
4. 보조 기술이 읽는 caption 이름은 제목과 보조 글을 공백으로 이은 글이다.

**제안 API.**

```cpp
struct caption_config
{
    // ... 기존 필드
    // 앱 아이콘 색을 팔레트에서 고르는 선택자다. 비어 있으면 caption 글자색이다.
    std::function<ui_color(const ui_color_palette&)> application_icon_color {};
    // 제목 뒤에 이어 그리는 흐린 글이다. 비어 있으면 그리지 않는다.
    std::u8string subtitle {};
};

struct caption_ui_metrics
{
    // ... 기존 필드
    // 앱 단추 한 칸의 폭이다. 0이면 button_width다.
    int app_button_width { 0 };
};
```

**받아들일 기준.**
- `application_icon_color`를 준 caption의 아이콘 색이 어두운·밝은 팔레트에서 각각 선택자가 고른 색이다. 비우면 기존 raster와 같다. 고대비에서 선택자의 색이 고대비 규칙을 따른다.
- `subtitle`이 있으면 제목 끝에서 일정한 간격으로 이어 그려지고, 폭이 줄어드는 test에서 보조 글이 먼저 `…`로 줄고 제목은 그 뒤에 줄어든다.
- `caption_element::accessibility()`의 이름이 제목 + 공백 + 보조 글이다. 보조 글이 비면 기존 이름과 같다.
- `app_button_width`가 0이 아니면 앱 단추의 자리 폭이 그 값이고 창 버튼은 `button_width` 그대로다. 그리기(`caption_element`)와 비클라이언트 판정(`caption_layout`)이 같은 값을 보는 기존 일치 test에 이 경우를 더한다. 0이면 기존과 같다.
- 데모의 caption에 세 설정을 켠 예를 둔다.

<!-- LUIL-REQUEST-END -->

---
---

# 2부 — 내부 메모 (보내지 않음)

이 아래는 보내지 않는다. 앱 이름, 앱 파일:줄, 근거, 확인하지 못한 것이 있다.

## 2.1 기준과 한계

- luil 서브모듈 핀은 `e79c48053f53ae540db373e914c6bfadaa4f68a4`다. 읽은 시점에 `third_party/luil`의 `git status --short`는 비어 있었다. 이 작업에서 luil은 읽기만 했다.
- 모든 판단은 헤더·구현·luil 문서를 읽은 것이다. 실행해 확인한 것은 없다. 특히 6.1(구분선 번짐), 6.2(hover 바탕), 6.3(끌어 놓기 가림)은 "코드를 읽고 의심한 것"이다. 6.3은 앱이 같은 상황을 만나 우회한 증거가 있다(아래 2.4).
- 앱 파일:줄은 다른 담당이 `src/`를 고치는 중이라 어긋날 수 있다. 줄 번호 옆에 심볼 이름을 함께 적었다. 이전 판 문서의 앱 줄 번호(예: 체크 열 머리글 `artifact_table.cpp:43`)는 v0.2 작업으로 이미 옮겨 갔다.
- 1부의 제안 API 이름·기본값은 초안이다.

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
| tab_bar 탭 폭 고정(160) | 틀림 | `tab_bar_config::tab_width`·`min_tab_width`로 설정·축소 가능(`tab_bar_element.h:140-145`). 내용에 맞춘 폭은 없다. 앱 `src` 전체에서 `tab_bar`를 검색해 쓰는 곳이 없음을 확인했다 | 없음 |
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
- **우클릭 메뉴의 키보드 길.** Shift+F10은 이미 `right_click` 액션을 낸다(`ui_interaction.cpp:3627-3643`). 없는 것은 UIA와 Apps 키(요청 1).

## 2.4 앱 쪽 우회와 앱 파일:줄

앱 이름은 Workspace Cleaner(`wsc`)다. 경로는 `S:\Lusain\workspace-cleaner` 아래이고 줄 번호는 이 문서를 쓴 시점의 것이다.

| 요청 | 앱 쪽 우회·현황 | 앱 파일(심볼) |
| --- | --- | --- |
| 1 아이콘 토글 상태 | 도구 단추를 `luil::button_element` 대신 직접 그린다. 같은 모양으로 그리고 `checked`를 접근 정보에 싣는다(UIA Toggle) | `src/presentation/views/menu_bar_row.cpp:40-`(`tool_button`, 주석이 이유를 적는다) |
| 1 컨텍스트 메뉴 | 마우스 우클릭과 Shift+F10뿐이다. UIA로는 열 수 없어 이 세션의 화면 확인에서도 우클릭 메뉴는 코드와 테스트로만 봤다 | `src/presentation/views/node_menu.cpp`, `artifact_table.cpp`(`body.context_menu`) |
| 2.1 Enter와 Space | 표 본문에 `activate`를 두지 않는다. 두면 표가 두 키를 삼켜 한 메시지가 된다. Space(체크)와 Enter(확대)는 명령 표의 단축키로 갈린다 | `src/presentation/views/artifact_table.cpp:164-166` |
| 2.4 칸별 hover·tooltip | 크기 지도 칸마다 `tile_element`를 만든다. tooltip·hover·누름·머무름·접근성 항목을 칸 요소가 맡는다 | `src/presentation/ui/treemap_element.cpp`(`tile_element`, `set_hover_dwell`) |
| 3 메뉴: 꺼진 이유·부가 글 | 오른쪽 글 칸에 단축키 대신 부가 정보(개수·규칙·최근 항목 상세)를 `status.detail`로 넣는다. 꺼진 이유는 별도 경로(명령 표의 `reason`)로 보인다 | `src/presentation/commands.cpp`(`make_item`의 `shortcut_text = status.detail`, 397·406·411행 부근) |
| 3 메뉴: 체크·라디오 아이콘 | 체크·라디오 항목은 아이콘을 비운다("표식 칸을 쓴다") | `commands.cpp`(`make_item` 끝의 `item.icon = 0`) |
| 4.3 열별 여백 | 시안은 34px인 등급·비용 열을 38px로 넓혔다 | `src/presentation/views/artifact_table.cpp:25-27`(`grade_column_width`, `cost_column_width` 주석) |
| 4.2·4.4 머리글 | 체크 열의 머리글은 빈 글이고 "전체 체크" 같은 조작은 표 밖 머리 줄(`build_artifact_head`)에 둔다 | `artifact_table.cpp:54`, `build_artifact_head` |
| 5 라디오 | 비활성 라디오는 칸마다 묶음 하나로 쪼개 `set_enabled(false)`를 걸고 `dimmed(...)` 감싸개로 흐리게 한다. 폭은 고정(200)으로 준다 | `src/presentation/views/settings_dialog.cpp:35,125,141-153` |
| 6.3 끌어 놓기 | 크기 지도가 `hit_opaque`라 아래의 drop 대상을 가린다. 그래서 크기 지도 자신도 폴더 끌어 놓기를 직접 받는다 | `src/presentation/ui/treemap_element.cpp:366-368` |
| 7.3 하위 메뉴 | 데모와 같은 손계산으로 부모 항목의 위 끝을 센다 | `src/presentation/views/menu_bar_row.cpp:186-225`(`submenu_y`) |
| 8.1·8.2 경로 막대 | 루트 조각을 따로 세우고(`root_crumb_element` — 루트만 있는 luil 막대는 그 조각이 "지금 자리"라 누를 수 없고, 접기가 앞부터라 루트가 사라지기 때문), 나머지 조각만 luil 막대에 담는다. 줄(`path_bar_element`)이 남은 폭을 직접 나눠 막대가 접히게 한다(맞춤으로 담으면 접히지 않고 넘친다) | `src/presentation/views/main_view.cpp`(`root_crumb_element`, `path_bar_element`, `make_path_bar`) |
| 9 info bar | 제목과 본문을 위아래로 쓴다(`max_lines = 2`). 한 줄 배치는 쓰지 않았다 | `main_view.cpp`(`make_notice_config`) |
| (1부에서 뺀 app inbox) | 작업 스레드 결과를 앱이 둔 큐(`result_relay`)에 쌓고 깨우기 메시지만 inbox에 넣는다. luil의 의도된 한계를 앱이 감싼 것이라 요청으로 올리지 않았다 | `src/presentation/result_relay.h`, `.cpp` |
| 13.1 toast | 폭 420 slot을 가운데에 잡고 여백 0으로 한 모서리에 붙여 가운데 쌓음을 흉내 낸다. 동작 단추 폭 64라 라벨은 네 글자까지 | `src/presentation/views/toasts.cpp:30-41`, `docs/design.md`(토스트 행) |
| 14 caption | v0.2 caption은 아이콘·제목("앱 이름 — 작업 영역 이름", 한 색)·창 단추뿐이고 앱 단추가 없다(명령은 메뉴 막대 줄로 옮겼다). 아이콘은 caption 글자색이다 | `src/presentation/views/app_caption.cpp:6-19` |

다음 요청은 앱 쪽에서 맞는 우회·근거를 찾지 못했다(앱이 아직 그 기능을 쓰지 않거나, 요청이 일반 지식에서 나온 것이다): 2.2 가운데 누름, 2.3 X1·X2, 3의 `mixed`, 11 앱 정의 UI 명령·화면 남기기의 logic thread 게시, 12.1~12.4, 13.2, 13.3. 이들은 "쓰임이 흔하다"는 판단이 근거이고 앱 수요로는 확인하지 못했다.

이전 판의 요청 번호를 가리키는 곳(`src`, `tests`, `docs/spec.md`, `docs/design.md`, `docs/research.md`)을 `요청 [0-9]`와 `luil-requests`로 검색했으나 걸리는 곳이 없었다.

## 2.5 확인하지 못한 것

- 위 판단 가운데 **실행으로 확인한 것은 없다.** 특히 6.1·6.2·6.3과 8.2는 코드를 읽은 뒤의 예상이다.
- 1부 요청 2.2의 행 가운데 누름이 앱이 지은 행 내용에 액션을 달아 해결될 수 있는지는 확인하지 못했다. 가운데 누름은 눌린 요소 자신의 액션만 실행되고, 행 내용이 눌림 대상(hit)이 되면 왼쪽 누름·고르기와 어떻게 섞이는지는 읽지 못했다. 그래서 1부는 "목록이 짓는 행에는 앱이 액션을 달 길이 없다"는 읽은 사실까지만 적었다.
- 2.4(칸별 hover)의 `region_at` 같은 가상 함수가 배치·hit 비용에 미치는 영향은 모른다.
- 8.2의 `stack_item::shrink`가 stack의 다른 규칙(`distribute_flexible`의 하한·상한)과 어떻게 합쳐져야 하는지는 정하지 않았다.
- 요청 4.5에서 `grouped_list_element`의 머리행 역할은 읽었으나, 표 본문 행에 같은 방식을 적용하는 길은 읽지 못했다.
- 요청 2.1에서 `set_key_handler`가 활성화 키보다 뒤라는 것은 호출 순서(`ui_interaction.cpp:3650` 대 `:3697`)를 읽어 판단한 것이고 실행으로 확인하지 않았다.
- 1부 제안 API가 luil의 설계 문서가 이미 정한 이름과 겹치는지는 모른다(예: 메뉴의 설명 줄·제목 줄에 대한 결정이 따로 있을 수 있다).
- 제출 형식(이슈 템플릿·작업 지시문 양식)을 모른다. 대상이 정해지면 1부를 그 양식에 맞춰 나눈다. 요청은 서로 독립이라 하나씩 떼어 낼 수 있다.
- 1부에 앱 이름·경로·화면 이름이 없는지는 `LUIL-REQUEST-BEGIN`~`LUIL-REQUEST-END` 사이만 검색으로 확인했다(보고 참고).

## 2.6 `docs/design.md`에 바뀌어야 할 문구

- 필요한 수정은 없다. 토스트 행(`docs/design.md` 114행)의 "네 모서리뿐", "폭 64 고정"은 이 문서의 요청 13.1과 맞는다. 요청이 받아들여지면 "앱이 가운데에 slot을 준다" 문구를 걷으면 된다.
