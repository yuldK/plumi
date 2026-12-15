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
- 제안 API의 이름·기본값은 luil의 기존 규약(`*_config` 구조체, 색은 `std::function<ui_color(const ui_color_palette&)>` 선택자, 0·빈 값이 기존 동작)을 따라 쓴 초안이다. luil의 설계가 다르면 그쪽을 따른다.
- "중요도"는 높음·보통·낮음이다. 높음은 앱이 라이브러리 밖에서 메꾸기 어려운 것이다.
- 요청은 서로 독립이라 하나씩 떼어 보내도 된다. 어떤 요청에 속하는 작은 빈자리는 그 요청의 소항목(2.5, 2.6, 4.6~4.10, 6.4~6.7, 9.1, 9.2, 12.5, 12.6, 16.4, 23.1, 26.1 등)으로 묶었다.

## 목차

| 번호 | 요청 | 중요도 |
| --- | --- | --- |
| 1 | 보조 기술·키보드 공백: 아이콘 토글 단추의 켜짐 상태, 컨텍스트 메뉴 열기 | 높음 |
| 2 | 입력의 의미를 가르는 정보: 실행 키 구분, 행 가운데 누름, 뒤로·앞으로 단추, 요소 안 영역별 hover, 명령을 시킨 자리, 컨텍스트 메뉴 키의 겨냥 자리 | 높음 |
| 3 | menu: 항목 표현력 — 아이콘과 표식 병용, 일부 상태, 설명 줄, 묶음 제목, 오른쪽 글의 뜻 | 높음 |
| 4 | table·목록: 머리글 구분선, 열 접근 이름, 열별 여백과 가운데 정렬, 머리글 칸 내용, 행별 접근 역할, 남는 폭 열, 정렬 글리프, 직접 지은 칸의 자리, 체크 상자 열, 배치 전에 표가 세울 막대 묻기 | 높음 |
| 5 | choice_group: 칸별 비활성, 비활성 라디오 그리기, 라디오의 폭 답 | 높음 |
| 6 | 결함 후보: 메뉴 구분선 번짐, 목록 hover 바탕 모양, 불투명 자식의 끌어 놓기 가림, 선택 묶음 칸 id 겹침, UIA 쓰기 호출 지연(원인 미확정), 입력 칸 1px 테의 번짐, 꺼진 요소의 손 모양 커서 | 보통 |
| 7 | 메뉴 막대·하위 메뉴: 접근 키 밑줄 정책, 항목 강조 모양, 하위 메뉴 popup 놓기 도우미 | 보통 |
| 8 | breadcrumb·stack: 앞 조각 고정, 맞춤 배치에서 접힘·줄어듦, 조각 글리프, 지금 자리 칩 | 보통 |
| 9 | info bar: 제목과 본문을 한 줄에 잇는 배치와 낮은 높이, 동작 단추를 꺼진 상태로 세우기, 닫기 단추를 꺼진 상태로 세우고 까닭 말하기 | 보통 |
| 10 | 글자 그리기 품질 정책: 앱이 회색조를 고를 수 있게 | 보통 |
| 11 | app host: UI thread 전용 요청(앱 정의 UI 명령, 화면 남기기)을 logic thread에서 직접 보내기 | 보통 |
| 12 | 작은 컨트롤의 치수와 구성: 글자 단추, 체크 상자, 토글 칩 색 견본, 배지 범주 색, 글자 단추의 줄임 자리, 라이트 입력 칸 테두리 대비 | 낮음 |
| 13 | 표현 확장: toast 위치·단추 폭·줄 수, 텍스트 입력의 꼬리 글·경고 상태, 진행 막대의 구간 | 낮음 |
| 14 | caption: 앱 아이콘 색, 제목의 보조 글, 앱 단추 폭 | 낮음 |
| 15 | 툴팁과 포인터: 누르기를 가로채지 않는 툴팁, 행·탭·동작 단추·링크의 툴팁 | 높음 |
| 16 | 접근 정보: 보이는 글과 따로 주는 접근 이름, 구조 요소의 역할·이름, 머리글·손잡이의 동작, 안쪽 숨기기 | 높음 |
| 17 | 두 번 누르기와 분할 손잡이: 수식 키 구분, 손잡이 두 번 누르기, 키 한 칸 | 보통 |
| 18 | 키보드 영역 순환(F6) | 보통 |
| 19 | 긴 메뉴: 높이 제한과 흘리기 | 보통 |
| 20 | 대화상자 머리 글리프, 코드 글꼴, 선택 묶음 안쪽 여백, 탭의 내용 맞춤 폭 | 보통 |
| 21 | 큰 선택의 frame 비용 | 보통 |
| 22 | 화면 배율 재정의 | 낮음 |
| 23 | 창 없이 한 화면 그리기: 창과 같은 글꼴·팔레트로 비트맵에, 창 없는 프로세스의 글 폭 | 보통 |
| 24 | 글꼴 대체 목록: 기본 글꼴에 없는 글자를 그릴 글꼴을 앱이 순서로 정함 | 낮음 |
| 25 | 요소가 받는 키의 목록 질의 | 낮음 |
| 26 | 대화상자를 닫은 뒤 초점 되돌리기의 대체 자리, 초점을 쥔 요소가 사라질 때 가까운 자리로 | 보통 |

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
- `toggle = true`인 아이콘 단추가 UIA에서 Toggle 패턴과 `ToggleState`(켜짐·꺼짐)를 낸다. Invoke는 내걸지 않는다(상태를 든 것은 그 상태의 패턴으로 실행한다는 기존 규약). 기본값에서는 기존 접근성 test가 그대로다.
- `access_command::show_context_menu`가 `right_click` 액션이 있는 요소에서는 그 액션을 내고, 없거나 비활성인 요소에서는 "할 수 없는 일"로 답한다(`plan_access_request`의 기존 규약).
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

### 2.5 명령을 시킨 자리(키보드 초점)를 알 수 있게

**필요한 것.** 메뉴 막대·메뉴·도구 막대처럼 초점을 옮기지 않고 명령만 내는 길로 실행된 액션이, 그 순간 키보드 초점이 어느 요소에 있었는지 안다.

**흔한 쓰임.** 메뉴의 "설정"으로 연 대화상자를 닫을 때 초점을 연 자리로 돌려주는 일. 목록과 편집 영역이 함께 있는 창에서 메뉴의 "삭제"가 지금 초점이 선 쪽을 대상으로 삼는 일. 키 단축키로 온 명령은 키 정책이 초점을 알지만(`interaction_policy::on_key`는 `interaction_snapshot`을 받는다 — `include/luil/ui/ui_interaction.h:343`), 같은 명령이 메뉴로 오면 알 길이 없어 두 길의 동작이 갈린다.

**지금 luil에서 안 되는 점.** 메뉴 막대와 그 메뉴는 키보드 초점을 옮기지 않고 상태로만 선다(`docs/menu-bar-design.md:114`). 그래서 메뉴 항목의 선택은 `menu_message_factory`(`include/luil/ui/menu_element.h:39`)로 키 하나만 나가고, 받는 쪽에는 초점이 어디였는지를 알려 주는 값이 없다. `ui_action_context`(`include/luil/ui/ui_element.h:103-117`)에는 눌린 요소·좌표·수식 키뿐이고, 클릭 경로의 `interaction_policy::on_click`(`ui_interaction.h:372`)은 요소 하나만 받는다.

**제안 API(선택).**

```cpp
struct ui_action_context
{
    // ... 기존 필드
    // 이 액션이 실행되던 순간 키보드 초점이 있던 요소다. 없으면 빈 id다.
    // 포인터·보조 기술·메뉴로 실행된 액션에서도 채운다 (키 액션은 이미 정책이 snapshot으로 안다).
    ui_element_id focused_before {};
};
```

**받아들일 기준.** 목록에 초점이 선 채 메뉴 막대에서 항목을 고르면 그 항목의 액션 문맥이 목록의 id를 담는다. 초점이 없던 창에서는 빈 id다. 기존 필드와 동작은 그대로다. 같은 값을 `menu_message_factory`가 쓸 수 있는 짝(예: `menu_select_context`)을 갖는다.

### 2.6 컨텍스트 메뉴 키가 초점 요소 안의 "지금 칸"을 겨냥하게

**중요도: 높음.**

**필요한 것.** 키보드의 컨텍스트 메뉴(Shift+F10, 요청 1의 Apps 키)가 마우스 오른쪽 클릭과 같은 메뉴를 같은 대상으로 연다. 키보드 초점은 요소 하나에 서 있고 "지금 칸"은 그 요소가 속으로 쥐는 컨트롤(목록·표·트리맵·달력 격자)에서도 그렇다.

**흔한 쓰임.** 파일 목록에서 화살표로 고른 행에 Shift+F10을 눌러 "이름 바꾸기·복사" 메뉴를 여는 일. 달력에서 커서가 선 날짜의 메뉴를 키보드로 여는 일. 마우스를 못 쓰는 사용자에게 오른쪽 클릭 메뉴가 닿는 유일한 길이다.

**지금 luil에서 안 되는 점.**
- Shift+F10은 초점이 선 요소와 그 조상 가운데 `right_click` 액션이 있는 첫 요소를 실행한다(`src/ui/ui_interaction.cpp:3631-3642`). 찾는 길은 root에서 초점 요소까지의 경로뿐이고(`ui_tree::ancestry_of`, `src/ui/ui_tree.cpp:336-344`) 좌표는 그 요소 상자의 가운데다(`ui_interaction.cpp:3641-3642`). 초점 요소의 **자손**은 보지 않는다.
- luil의 가상 목록은 행 요소에만 `right_click`을 단다(`src/ui/virtual_list_element.cpp:941-943`). 키보드 초점은 행이 아니라 목록 자신에 서고(행은 Tab 자리가 아니고 목록이 자리다, `:108`, `:521`) 목록 자신에는 `right_click`이 없다(목록이 거는 `left_click`은 Space·Enter용이다, `:529`). 그래서 읽은 결론으로는 `virtual_list_config::context_menu`(`include/luil/ui/virtual_list_element.h:192`)와 그 위에 선 표 본문의 컨텍스트 메뉴는 마우스로만 열리고 Shift+F10으로는 열리지 않는다. 호출하는 쪽의 자동 시험으로 재현했다. 초점이 표 본문의 목록에 선 채 Shift+F10을 보내는 시험에서 동작이 하나도 나오지 않았고, 커서 행이 보일 때·창 밖으로 흘러 가려졌을 때·커서가 없을 때 모두 같았다(luil 예제로 재지는 못했다).
- 칸마다 자식 요소를 만드는 시각화나 칸을 요소 속에서 그리는 컨트롤도 같다. 요소 전체에 `right_click`을 달면 키가 닿지만 좌표가 상자 가운데로 고정돼 어느 칸인지 알 수 없고, 입력의 출처가 없어(요청 2.1) 마우스 오른쪽 클릭과 키를 가를 수 없다. 목록이 쥔 커서 행이 어느 행인지, 그 행이 창 밖으로 흘러 가려져 있으면 보이게 흘린 뒤 열어야 하는 일을 호출하는 쪽이 따로 해야 한다.

**제안 API(선택).**

```cpp
struct context_menu_target
{
    // 우클릭 액션을 실행할 요소다 (보통 지금 행·칸). 비면 초점 요소 자신이다.
    ui_element_id element {};
    // 액션 문맥의 좌표다 (tree 좌표). 메뉴가 놓일 자리이기도 하다.
    float x { 0.0f };
    float y { 0.0f };
};

class ui_element
{
public:
    // 키보드 컨텍스트 메뉴의 겨냥 자리다. 초점이 이 요소에 있을 때 컨트롤러가 묻는다.
    // 값이 있으면 그 요소의 `right_click` 액션을 그 좌표로 실행하고, 비어 있으면 지금처럼 조상을 찾는다.
    [[nodiscard]] virtual std::optional<context_menu_target> keyboard_context_menu_target() const;
};
```

요청 2.1의 `action_origin`에 값 `keyboard_context_menu`를 더하면 같은 액션이 마우스와 키를 가를 수 있다. 가상 목록은 이 함수를 기본으로 재정의해 커서 행(없으면 없음)과 행 상자 가운데를 답한다.

**받아들일 기준.**
- 가상 목록·표에서 커서가 선 행에 Shift+F10을 누르면 그 행 키로 `context_menu`가 행 상자 가운데 좌표로 나간다. 고르기·커서·초점은 바뀌지 않는다. 커서가 없거나 비활성 행이면 아무 일도 없다. 커서 행이 창 밖이면 먼저 보이게 하거나 목록 상자 가운데에 놓는다.
- 함수를 재정의한 요소는 지금 칸을 대상으로 메뉴가 열린다. 재정의하지 않은 요소는 조상 찾기 그대로다.
- 기본값에서 기존 test가 그대로 통과한다. 텍스트 칸의 편집 메뉴(`text_edit_menu`)와 겹치지 않는다.

---

## 요청 3. menu: 항목 표현력 — 아이콘과 표식 병용, 일부 상태, 설명 줄, 묶음 제목, 오른쪽 글의 뜻

**중요도: 높음**

**필요한 것.**
1. 체크·라디오 항목이 자기 아이콘과 표식을 함께 보인다.
2. 체크 항목의 "일부 켜짐"(가운데 줄) 상태.
3. 항목 아래(또는 옆)에 흐린 설명 한 줄 — 보통 꺼진 이유나 한 줄 안내.
4. 누르지 않는 묶음 제목 줄("최근 항목", "프로젝트 설정").
5. 오른쪽 글이 단축키인지 부가 정보(개수·분류 이름)인지 구분하고, 보조 기술에 맞게 내보낸다.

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
- `description`이 있는 항목은 줄이 늘어난 높이를 `menu_element::height_for`와 배치가 같은 값으로 쓰고, 꺼진 항목에서도 HelpText로 읽힌다. 키보드 탐색이 건너뛰는 규약(비활성)은 그대로다.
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

**기준.** `header`가 비고 `access_name`이 "선택"인 열의 머리글 칸이 UIA에서 이름 "선택"인 HeaderItem으로 읽힌다. 열 경계 손잡이(`access_role::handle`)의 이름도 같은 규약이다. `access_name`이 비면 기존과 같다. 정렬 표시·재배치의 기존 접근성 동작이 달라지지 않는다.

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

**왜 필요한가.** 머리글에 "전체 선택" 체크 상자(켜짐·꺼짐·일부 켜짐의 세 상태), 필터 단추, 아이콘이 들어가는 표가 많다.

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

**구분 줄도 같은 자리다.** 같은 목록 안의 묶음 사이 가로선은 지금 `enabled = false` 항목으로 흉내 낼 수밖에 없고(`virtual_list_item`에 구분을 말하는 칸이 없다 — `virtual_list_element.h:23-45`), 그러면 고를 수는 없어도 이름 없는 목록 항목으로 접근 tree에 남아 항목 수와 위치가 어긋나고 보조 기술이 선택을 시도하면 오류가 난다. `role = separator`로 지정한 항목은 이름 없는 목록 항목이 아니라 구분선으로 읽혀야 한다.

**기준.** 제목 항목이 UIA에서 선택 가능한 항목이 아니라 지정한 역할로 읽히고, 항목 수·위치 계산에서 빠진다. 구분 항목은 접근 tree에서 이름 없는 목록 항목이 되지 않는다. 키보드 이동은 그 항목을 건너뛴다(`enabled = false`와 같은 규약). 비우면 기존과 같다.

### 4.6 남는 폭을 채우는 열

**필요한 것.** 이름·설명처럼 표 폭이 바뀌면 같이 늘고 줄어야 하는 열, 열마다 비율로 폭을 나누는 표.

**지금 안 되는 점.** `table_column`의 폭은 고정 값 하나(`width`)와 하한(`min_width`)뿐이다(`include/luil/ui/table_element.h:34-46`). 호출하는 쪽이 표 폭을 알아야만 남는 폭을 계산해 열마다 다시 주어야 하고, 폭이 바뀌는 frame에는 한 frame 어긋난 값이 그려질 수 있다.

**제안 API(선택).** `table_column::weight`(0이면 고정 폭 — 지금과 같다). 0보다 큰 열은 고정 폭 열과 세로 막대 자리를 뺀 나머지를 `weight` 비율로 나눠 갖고 `min_width` 밑으로는 줄지 않는다. 경계를 끌면 `resize_column`이 지금처럼 변화량을 알리고, 그 열을 고정 폭으로 바꿀지는 호출하는 쪽이 정한다.

**기준.** 표 폭을 줄이거나 늘리면 같은 frame에 열 폭이 따라가고, 배율 1·1.5·2에서 열 경계가 물리 픽셀까지 일치한다. 가로 스크롤·고정 열(`frozen_columns`)에서도 같다. `weight`를 비우면 기존 raster·test와 같다.

### 4.7 정렬 글리프 고르기

**지금 안 되는 점.** 정렬 방향 표시는 위·아래 화살표 글리프로 고정이다(`src/ui/table_element.cpp:571-574`). 꺾쇠나 삼각형을 쓰는 디자인 체계에서는 표만 다른 모양이 된다.

**제안 API(선택).** `table_config::sort_glyphs`(`{ char32_t ascending; char32_t descending; }`, 0이면 지금의 화살표). 자리·크기·색은 그대로다.

**기준.** 비우면 raster가 같다. 값을 주면 오름·내림에 해당하는 글리프가 같은 자리에 그려지고 고대비에서 색 규약이 같다.

### 4.8 직접 지은 칸의 시작 자리

**지금 안 되는 점.** 표가 그리는 글은 칸 왼쪽(트리 열이면 들여쓰기와 삼각형 뒤)에서 `table_cell_padding`만큼 더 들어가 시작한다(`src/ui/table_element.cpp:107-113`, `:326-331`). 호출하는 쪽이 지은 칸(`build_cell`)은 같은 자리에 여백 없이 서고(`:303-306`), 트리 열의 삼각형은 여백 뒤에 선다(`:295`). 그래서 같은 열 안에서 직접 지은 칸이 표가 그린 글보다 여백만큼 왼쪽에 놓이고, 지은 칸이 스스로 `table_cell_padding`만큼 들여야 한다.

**제안.** 둘 중 하나. (a) `table_config::inset_built_cells`(기본 거짓 — 지금과 같다)를 참으로 하면 지은 칸에도 같은 여백을 준다. (b) 문서에 "지은 칸은 칸 전체를 받는다"를 적는다(4.3의 문서 문구와 함께).

**기준.** (a)를 고르면 기본값에서 raster가 같고, 참일 때 지은 칸의 왼쪽이 같은 열 글의 왼쪽과 같다(트리 열 포함). 배율 1·1.5·2에서 물리 픽셀까지 같다.

### 4.9 체크 상자 열: 행마다 상자 유무, Space의 쓰임

**필요한 것.** (1) 묶음 머리 행·잠긴 행처럼 **체크 상자가 없는 행**이 섞인 표. (2) Space를 체크가 아닌 다른 명령(미리 보기·열기)에 쓰는 표에서도 포인터로 체크 상자는 쓰기.

**지금 안 되는 점.**
1. 체크 상태는 `unchecked`·`checked`·`mixed` 셋뿐이라(`include/luil/ui/check_element.h:52-57`) 체크 상자 열을 정하면 모든 행에 상자가 선다(`src/ui/table_element.cpp:225-243`). 상자를 빼려면 열을 직접 지은 칸(`build_cell`)으로 바꿔 체크 상자와 그 키 처리를 모두 다시 만들어야 한다.
2. `toggle_check`가 있으면 본문이 Space를 쓰지 않을 때(`rows.activate`가 비었을 때) Space가 곧 체크 토글이다(`table_element.h:137-138`, `table_element.cpp:853-858`). 포인터 쪽 `check.toggle`도 같은 `toggle_check`에 묶여(`:235`) "상자는 누르되 Space는 다른 일에" 같은 구성이 없다.

**제안 API(선택).** `check_state::none`(상자를 세우지 않고 칸 자리만 비운다). `table_config::check_space`(`toggle`(지금) / `ignore`(Space를 표가 쓰지 않고 위로 흘린다)).

**기준.** `none`인 행에는 상자·접근 항목이 없고 Space·클릭이 아무 일도 하지 않는다. `ignore`에서 Space가 `key_handler`·앱 단축키로 흐르고 상자 클릭은 지금처럼 `toggle_check`를 낸다. 기본값에서 기존 test가 그대로다.

### 4.10 배치 전에 표가 세울 스크롤 막대를 묻기

**중요도: 낮음.**

**필요한 것.** 표를 담는 쪽이 배치 전에, 주어진 크기에서 표가 가로·세로 막대를 세울지 순수 함수로 묻는다.

**흔한 쓰임.** 표 아래에 요약 줄·상태 줄을 붙이는 화면에서 창이 낮을 때도 표가 머리글과 행 몇 개를 지키도록 다른 덩어리의 높이를 정하는 일. 가로 막대가 서면 본문이 막대 높이만큼 낮아지므로 막대가 서는지를 먼저 알아야 한다.

**지금 luil에서 안 되는 점.**
- 표는 두 막대를 배치 안에서, 서로의 자리를 줄이는 규칙으로 함께 정한다. 세로 막대는 본문 영역이 막대를 세우는 식(`scroll_area_element::bar_takes_space`, `src/ui/scroll_area_element.cpp:63-68`)과 같고, 가로 막대는 열 폭의 합이 (폭 − 세로 막대 폭)을 넘을 때 서며, 가로 막대가 서면 세로 막대 여부를 한 번 더 따진다(`src/ui/table_element.cpp:1018-1035`). 본문은 높이가 있는 첫 배치에서 행을 지으므로 한 번 배치해 보고 다시 배치할 수도 없다(같은 자리의 주석).
- 공개된 것은 조각뿐이다. 열 폭의 합 `table_content_width`(`include/luil/ui/table_element.h:186`)와 막대 폭 상수 `scroll_area_bar_width`(`include/luil/ui/scroll_area_element.h:103`)다. 두 막대가 서로 영향을 주는 규칙은 .cpp 안에만 있어 호출하는 쪽이 같은 식을 되풀이해야 한다. 한쪽 막대를 빠뜨리면 아래 줄이 표를 밀어 행이 덜 보이는 식으로 어긋나는데 luil의 test는 이를 잡지 못한다. 같은 식이 두 곳에 살면 언젠가 어긋난다는 것은 luil 자신이 적어 둔 이유이기도 하다(`src/ui/scroll_area_element.cpp:72-76`).

**제안 API(선택).** 이름·인자는 초안이다.

```cpp
struct table_scrollbars
{
    bool vertical { false };
    bool horizontal { false };
};

// 배치와 같은 식으로 정한 막대다. `width`·`height`는 표 전체(머리글 포함)의 크기이고
// `body_content_height`는 본문 행 전체의 높이다 (논리 픽셀).
[[nodiscard]] table_scrollbars table_scrollbars_for(const table_config& config, float body_content_height, float width, float height, float scale) noexcept;
```

`table_element::arrange`가 이 함수를 그대로 불러 막대를 정하면 두 식이 어긋날 수 없다.

**받아들일 기준.**
- 같은 입력에서 `arrange`가 세운 막대와 함수의 답이 같다. 둘 다 없음·세로만·가로만·가로 막대가 서서 세로 막대가 따라 서는 경계·둘 다 서는 경우를 배율 1·1.5·2로 잠근다.
- 기본값에서 기존 test와 raster가 그대로 통과한다.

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
- 라디오 칸의 고리·안쪽 점·글자가 비활성이면 `disabled_foreground` 계열로 낮아진다(선택 묶음의 칸이 하는 것과 같은 규약, 고대비 포함).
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

`ui_element::drop_hit_test`(`src/ui/ui_element.cpp:627-654`)는 자식을 먼저 훑고, `hit_opaque` 자식이 그 자리를 덮으면 `blocked`를 돌려주어 조상의 `drop_target`을 보지 않고 끝낸다(`include/luil/ui/ui_element.h:355-361`, `include/luil/ui/ui_tree.h:86-92`). 메뉴·scrim·toast에는 맞는 규약이지만, 클릭을 흡수하려고 `hit_opaque`를 켠 평범한 카드·패널이 있는 화면에서는 조상에 단 파일 끌어 놓기가 그 자리에서만 거절된다. OS 파일 끌어 놓기는 "찾지 못함"일 때만 창 전체 처리로 물러서므로(`ui_element.h:355-356`) 거절 자리가 생긴다.

**기준.** 둘 중 하나. (a) `hit_opaque` 요소가 끌어 놓기를 조상에게 통과시키는 설정(`set_drop_transparent(true)`)을 갖는다. (b) 문서에 이 규약을 의도로 적고 "`hit_opaque` 자식을 둔 조상의 drop 대상은 그 자리에서 거절된다"를 명시한다. (a)를 고르면 기본값은 지금처럼 가림이고, 통과를 켠 `hit_opaque` 자식 위의 파일 놓기가 조상에게 전달되는 test가 있다.

### 6.4 선택 묶음 칸의 id가 묶음을 가리지 않는다

라디오 칸과 선택 묶음 칸의 id는 `{ choice, item.value }`다(`src/ui/choice_group_element.cpp:28`, `:99`). 묶음의 `owner`(`choice_group_config::owner`)는 묶음 자신의 id에만 든다(`:193`). 같은 화면에 값이 같은 칸이 있는 묶음이 둘이면(둘 다 "auto"·"all" 같은 값) 칸 id가 겹치고, hover·눌림·초점·초점 진입 칸(`set_focus_entry`, `:200`)이 두 묶음에 걸쳐 섞일 것으로 읽힌다.

**기준.** 칸 id가 묶음 `owner`를 포함한다(또는 같은 효과의 규약을 문서에 적는다). 값이 같은 두 묶음에서 한쪽 칸에 hover·초점을 주어도 다른 쪽 칸이 반응하지 않는 test가 있다. `owner`가 빈 묶음의 id는 기존과 같다.

### 6.5 UIA 쓰기 호출 한 번이 약 2초 걸린다 (원인 미확정)

**지금 보이는 것.** 호출하는 쪽의 측정이다(Windows 11, PowerShell의 UI Automation 클라이언트, 별도 데스크톱에서 띄운 창). 읽기는 빠르다 — 빈 왕복 38 ms, 요소 찾기 42 ms, 속성 읽기 22 ms(세 패턴을 한꺼번에 읽어도 4 ms). 그런데 `TogglePattern.Toggle()` 한 번이 2017·2011·2008 ms로 같았고 클라이언트 쪽 래퍼까지 합치면 2.17~2.19초였다. 요소와 화면의 작업량에 상관없는 고정 값처럼 보인다. 이것은 코드를 읽고 의심한 것이 아니라 실제로 잰 값이지만, luil 예제 창으로는 재지 못했다. 이후 다른 화면의 확인에서도 대화상자의 닫기 단추를 Invoke한 뒤 약 2초가 지나서야 변화(키보드 초점)가 읽혔다. 쓰기 지연과 구분하지 못해서 새 측정이라기보다 같은 증상을 한 번 더 본 것이다.

**luil에서 읽은 것.** provider의 쓰기는 요청을 창에 게시하고 바로 돌아오는 것으로 읽힌다(`src/win32/uia_provider.cpp:1028-1066`, `src/win32/window_surface.cpp:242-251`의 `accessibility_dispatch`는 `PostMessageW`). 그래서 provider 안에서 기다리는 곳은 찾지 못했다. 가능한 원인은 (a) 호출이 UI thread의 메시지 처리를 거치는 길, (b) Invoked 이벤트 발행(`uia_provider.cpp:728`의 `announce_invoked`)이나 구독자 확인, (c) 클라이언트 쪽 대기다. 확정하지 못했다.

**왜 중요한가.** UIA로 화면을 조작하는 자동 시험이 호출 수 × 2초가 되고, 몇 초 뒤 사라지는 알림(toast)을 누르는 시험처럼 시간 안에 끝나야 하는 시험은 UIA로 할 수 없다. 쓰기 직후 몇백 ms 안의 상태(예: 대화상자를 닫은 직후 키보드 초점이 어디에 서는지)는 읽기를 80 ms 간격으로 되풀이해도 쓰기 지연과 구분되지 않아 재지 못했다.

**기준.** luil 예제 창에서 Invoke·Toggle 한 번의 시간을 읽기와 같은 자릿수(수십 ms)로 재 보고, 그렇다면 이 항목은 닫는다(클라이언트 쪽 원인). 느리다면 원인(위 a·b)을 고치고 호출 시간을 상한으로 잠그는 test(`uia_provider` 수준)를 둔다.

### 6.6 입력 칸의 1px 테가 상자 가장자리 위에 그어져 두 픽셀로 번진다

**지금 보이는 것.** 입력 계열 다섯 요소는 테를 요소 상자와 같은 사각형에 stroke로 긋는다(두께 `1 * scale`). 한 줄 입력(`src/ui/dialog_elements.cpp:688-691`), 드롭다운(`src/ui/dropdown_element.cpp:69-72`), 여러 줄 입력(`src/ui/text_area_element.cpp:893-896`), 날짜(`src/ui/calendar_element.cpp:513-516`), 색 고르기(`src/ui/color_picker_element.cpp:755-758`)다. stroke는 선의 가운데가 사각형 가장자리에 놓이므로 선의 반은 상자 밖, 반은 안이다. 가장자리가 물리 픽셀 경계에 놓이는 배율 1에서는 한 줄이 두 픽셀 줄에 반씩 걸려 옅게 번지고, 바깥 반은 이웃 쪽으로 나간다. 같은 luil 안의 정보 막대(`src/ui/info_bar_element.cpp:222-225`, 주석 "테가 막대 안쪽에 온전히 들어오도록 반 픽셀 오므린다")와 panel(`src/ui/panel_element.cpp:64-68`, 주석 "획 전체가 상자 안에 든다")은 반 픽셀 안쪽으로 오므려 한 줄에 긋는다. 같은 모양의 테인 toast(`src/ui/toast_element.cpp:83`)·group(`src/ui/group_element.cpp:121`)·tooltip(`src/ui/ui_tree.cpp:800`)은 오므리지 않는다.

**잰 값.** 호출하는 쪽의 시험이 배율 1·1.5·2로 그린 화면(라이트 테마, 흰 표면 위의 입력 칸)에서 테 픽셀의 밝기를 읽어 대비를 셌다(실제 화면 캡처가 아니라 시험 래스터다). 테 색을 계산 대비 3:1이 넘게(3.23:1) 맞춘 시험 조건에서도 그려진 픽셀의 대비는 배율 1에서 1.69:1, 1.5에서 2.30:1, 2에서 3.23:1이었다. 배율 1·1.5에서는 테가 두 픽셀로 그려졌고 바깥 픽셀의 대비가 그 값이다(안쪽 픽셀과 칸 채움 사이의 값도 1.68·2.23으로 같은 경향이다). 12.6의 대비는 색 값에서 계산한 것이고 이 값은 그려진 결과라서, 색만 올려서는 배율 1·1.5에서 3:1에 닿지 않는다.

**기준.** 다섯 요소(가능하면 같은 모양의 toast·group·tooltip까지)의 테가 반 픽셀 안쪽으로 오므려 그려져, 배율 1·1.25·1.5·2에서 정확히 한 줄(또는 `round(scale)` 줄)의 같은 불투명도 픽셀이다(raster test). 한 도우미(예: `draw_inset_border(canvas, rect, radius, scale, paint)`)를 여러 곳이 공유하면 어긋나지 않는다. 테의 위치가 반 픽셀 바뀌므로 기존 raster 기준 그림은 갱신된다.

### 6.7 꺼진 요소가 손 모양 커서를 남긴다

**지금 보이는 것.** 누를 수 있는 자리를 짓는 요소는 지을 때 `set_cursor(ui_cursor::hand)`를 건다. 정보 막대의 동작·닫기 단추(`src/ui/info_bar_element.cpp:148`, `:160`), 메시지 상자 단추(`src/ui/message_box_element.cpp:247`), 알림 동작 단추(`src/ui/toast_element.cpp:33`), 분할 단추의 화살표·본체(`src/ui/split_button_element.cpp:154`, `:185`), 메뉴 항목(`src/ui/menu_element.cpp:44`), 누름이 있는 체크 상자·라디오(`src/ui/check_element.cpp:108`), 여닫는 동작이 있는 드롭다운(`src/ui/dropdown_element.cpp:34`) 등이다. 이 모양은 그 뒤 `set_enabled(false)`로 꺼도 그대로다.
- `set_enabled`는 `enabled_`만 바꾼다(`src/ui/ui_element.cpp:294-297`).
- `ui_element::cursor_at`은 `cursor_`가 정해져 있으면 `enabled()`를 보지 않고 그 값을 돌려준다(`src/ui/ui_element.cpp:756-778`).
- hit test도 `enabled()`를 보지 않는다(`src/ui/ui_element.cpp:571-594`). `interactive()`는 툴팁·커서·액션 가운데 하나만 있어도 참이라(`:265-280`) 꺼진 요소도 포인터를 받는다. 까닭을 말하려고 툴팁을 단 꺼진 단추는 더 말할 것도 없다.
- 그래서 `ui_tree::cursor_at`(`src/ui/ui_tree.cpp:193-231`)이 꺼진 요소를 집어 손 모양을 돌려주고, 창은 그 값을 그대로 쓴다(`src/win32/window_surface.cpp:120-140`).

결과로 까닭 툴팁을 단 꺼진 단추(9.1·9.2·15.3의 쓰임)가 누를 수 있는 것처럼 보인다. luil이 스스로 꺼진 채 손 모양을 거는 자리도 있다. 꺼진 메뉴 항목은 `set_enabled(item_.enabled)` 뒤에 고르는 액션이 있으면 손 모양을 건다(`src/ui/menu_element.cpp:36`, `:44`). 분할 단추는 화살표(`src/ui/split_button_element.cpp:148`, `:154`)와 본체(`:183`, `:185`)를 끈 채 손 모양을 건다. 목록 행도 꺼진 항목이면 `set_enabled(item_.enabled)` 뒤에 고르는 액션이 있으면 손 모양을 건다(`src/ui/list_element.cpp:99`, `:161`). 선택 묶음은 묶음에 `set_enabled(false)`를 걸어도 칸이 켜진 채 손 모양이다(`src/ui/choice_group_element.cpp:37`, `:107`, 요청 5의 2번). 이 경우는 요소 자신의 `enabled()`만 보아서는 풀리지 않는다.

**luil이 스스로 다루는 곳.** 찾아본 범위(`src`의 `set_cursor`·`cursor_at`)에서 꺼진 상태를 커서에 반영하는 곳은 없다. 가까운 것은 누를 수 없는 자리에 지을 때부터 손 모양을 걸지 않는 경우다. 달력의 고를 수 없는 날은 화살표를 건다(`src/ui/calendar_element.cpp:316-318`). 경로 막대의 지금 자리 조각은 손 모양을 걸지 않는다(`src/ui/breadcrumb_element.cpp:143-145`). `cursor_at`을 재정의하는 요소는 글 속 링크 하나이고, 액션이 있는지와 편집 상태를 볼 뿐 `enabled()`는 보지 않는다(`src/ui/text_link_element.cpp:75-81`). 그래서 이 항목은 지은 뒤 `set_enabled(false)`로 끈 요소 전반에 걸린다.

**바라는 동작.** 꺼진 요소 위에서는 요소가 스스로 정한 꺼진 모양이 없으면 화살표(또는 `inherit`)다. 켜진 요소의 모양, 끌기 중에 잡은 쪽이 정하는 모양, 켜진 글 입력 칸의 글자 모양은 그대로다. `ui_element::cursor_at`의 기본 구현이나 `ui_tree::cursor_at`의 hit 뒤 한 곳에서 다루면, 지을 때 손 모양을 거는 곳들을 하나씩 고치지 않아도 된다.

**받아들일 기준.**
- 지을 때 손 모양을 건 단추를 `set_enabled(false)`로 끄고 툴팁을 달면, 그 가운데에서 `ui_tree::cursor_at`이 화살표(또는 `inherit`)다. 툴팁 hover와 접근 도움말은 지금처럼 선다.
- 꺼진 메뉴 항목과 분할 단추의 꺼진 쪽, 꺼진 목록 행도 같다. 묶음째 끈 선택 묶음의 칸도 같다(요청 5의 "묶음 자체가 비활성이면 모든 칸이 비활성"과 함께).
- 켜진 요소, 끌기 중(`drag`·`pointer_drag`의 잡은 쪽), 켜진 글 입력 칸의 모양은 기존 test 그대로다.
- 요소가 꺼진 동안의 모양을 따로 정하는 길을 둔다면(예: `set_disabled_cursor`) 그 값이 앞선다.

---

## 요청 7. 메뉴 막대·하위 메뉴: 접근 키 밑줄 정책, 항목 강조 모양, 하위 메뉴 popup 놓기 도우미

**중요도: 보통**

### 7.1 접근 키 밑줄을 연 방법으로 가른다

**지금.** 막대 항목은 키보드로 들어왔을 때만 밑줄을 긋는다(`src/ui/menu_bar_element.cpp:92`). 그러나 막대가 열어 둔 메뉴 안의 항목은 막대가 서 있기만 하면 늘 긋는다(`src/ui/ui_interaction.cpp:4717`의 `menu_keys`, 그리기 `src/ui/menu_element.cpp:115-124`). 포인터로 연 메뉴에도 밑줄이 서는 것이다. 이 대가는 luil의 설계 문서가 이미 적어 두었고 대안(길 c)도 있다(`docs/menu-bar-design.md:180-186`, 결정 8 — "`menu_config`에 밑줄 여부 칸을 더하고 `make_menu_bar_popup`이 `state.keyboard`로 채운다").

**요청.** 결정 8의 길 c를 채택한다. `menu_config::show_access_underline`(기본 지금처럼 `menu_keys`를 따른다)을 두고 `make_menu_bar_popup`이 `menu_bar_state::keyboard`로 채운다. 하위 메뉴가 같은 값을 물려받는 길도 문서에 적는다.

**기준.** 포인터로 연 막대 메뉴에는 밑줄이 없고 키보드(Alt/F10)로 연 메뉴에는 항목마다 선다. 접근 키가 라벨에 없을 때 "(N)"을 붙이는 폭 규약은 그대로다(폭이 상태마다 흔들리지 않는다).

### 7.2 막대 항목의 hover·열림 바탕이 줄 전체 높이다

**지금.** 항목 칸이 막대 전체 높이로 배치되고(`src/ui/menu_bar_element.cpp:316`), 그 칸 전체를 둥근 사각형으로 칠한다(`:79`). 막대가 caption 바로 아래에 붙는 창에서는 바탕이 줄 위·아래 끝까지 닿아 항목이 떠 있는 알약 모양이 되지 않는다.

**요청.** `menu_bar_config::item_inset`(논리 픽셀, 기본 0)으로 항목 바탕의 위아래 여백을 정한다. 칸(눌리는 자리)은 그대로고 그림만 줄어든다.

**기준.** 기본 0에서 기존 raster와 같다. 값을 주면 바탕 높이가 줄 높이에서 위아래 여백을 뺀 값이고 글은 줄 가운데에 선다. 눌리는 자리와 접근성 bounds는 줄 전체다.

### 7.3 하위 메뉴 popup을 놓는 도우미

**지금.** `make_menu_bar_popup`(`include/luil/app/menu_popup.h:55`)은 막대 항목 아래의 최상위 메뉴만 놓는다. 하위 메뉴는 호출하는 쪽이 부모 popup 안의 항목 세로 위치(`menu_padding + 앞 항목 높이 합 + 구분선 줄`)를 직접 계산해 `menu_popup_config::x/y`에 주어야 한다. luil의 데모도 그렇게 한다(`examples/demo/shell_menu.cpp:232-267`). 항목 높이·구분선 규약이 라이브러리에서 바뀌면 호출하는 쪽의 계산이 조용히 어긋난다.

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

**기준.** `pinned_leading = 1`에서 폭이 줄어도 첫 조각이 남고, 접힌 조각의 키가 `open_collapsed`에 앞에서부터(고정 조각 제외) 온다. 폭이 첫 조각과 지금 자리를 모두 못 담으면 지금 자리의 글을 줄이는 기존 규약을 쓴다. 0이면 기존 raster·test와 같다.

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

**같은 요구가 막대에만 있지 않다.** 글자 단추·칩·태그처럼 글이 길어질 수 있는 맞춤 항목도 같다. 글자 단추는 자리가 좁으면 글을 `…`로 줄여 그리지만(`src/ui/dialog_elements.cpp:284`의 `draw_text_within`), 맞춤 항목은 원하는 폭을 그대로 받아(`stack_element.cpp:135-136`) 줄 일이 없고, 상한을 주는 유연 항목(`maximum`)은 호출하는 쪽이 글 폭을 미리 재야 정할 수 있다. 보기 함수처럼 글꼴을 쓸 수 없는 자리에서는 글자 수로 어림해 글 자체를 잘라 넣어야 하고, 그러면 접근 이름도 잘린 글이 된다. 맞춤 항목이 "원하는 폭까지, 모자라면 `minimum`까지 줄어듦"을 말할 수 있으면 어림이 필요 없다.

**접힌 뒤의 폭도 묻고 싶다.** `breadcrumb_element::collapsed_count`(`include/luil/ui/breadcrumb_element.h:61`)는 접을 조각의 수만 답한다. 막대 뒤에 다른 요소를 붙이는 배치(꼬리 글·단추)는 막대가 접힌 뒤 실제로 쓴 폭을 알아야 하는데 알려 주는 함수가 없어 자식 bounds를 세어야 한다. `breadcrumb_element::width_for(config, context, available_width)`처럼 접은 뒤의 폭을 정적으로 묻는 짝을 바란다.

**기준.** 가로 stack에서 맞춤 + `shrink` 항목이 남는 자리가 원하는 폭보다 좁으면 그 폭으로 배치되고(막대는 접히고, 글자 단추는 글을 줄이고), 충분하면 원하는 폭 그대로다. `shrink`가 거짓이면 기존 배치와 같다. `width_for`의 답이 같은 폭에서 배치한 막대의 실제 폭과 같다.

### 8.3 조각 앞 글리프

**지금 안 되는 점.** `breadcrumb_segment`는 `key`·`label`·`has_children`뿐이고(`include/luil/ui/breadcrumb_element.h:11-18`) 조각은 글만 그린다(`src/ui/breadcrumb_element.cpp:56-67`). 집·드라이브·폴더 아이콘이 붙는 첫 조각을 만들 수 없다.

**제안.** `breadcrumb_segment::glyph`(codicon 코드포인트, 0이면 없음). 글리프는 조각 글 앞에 서고 같은 hover·접근 이름(글리프는 이름에 넣지 않는다)을 쓴다. 폭 계산(`item_width`, `:87-90`)과 접힘 계산이 글리프 폭을 포함한다.

**기준.** 글리프가 있는 조각이 폭 계산·접힘·hit 영역에서 어긋나지 않는다(배율 1~2). 글리프만 있고 라벨이 빈 조각은 접근 이름이 비지 않도록 `access_name`을 따로 받는다.

### 8.4 지금 자리 조각의 바탕 칩

**왜 필요한가.** 경로 막대에서 지금 자리를 평소에도 옅은 바탕 칩으로 보이게 하는 디자인이 있다. 지금은 지나온 조각이 hover일 때만 바탕을 칠하고 지금 자리는 진한 글씨로만 구분한다(`breadcrumb_element.cpp:60-61`).

**제안.** `breadcrumb_config::current_background`(`std::function<ui_color(const ui_color_palette&)>`, 비면 바탕 없음). 모양은 hover 바탕과 같은 모서리를 쓰고 hover 효과·접근성 역할·이름은 바뀌지 않는다.

**기준.** 비우면 기존 raster와 같다. 선택자를 주면 마지막 조각의 사각형만 그 색으로 칠해진다. 조각이 하나뿐인 막대와 앞쪽이 접힌 막대(`collapsed_count`)에서도 칩이 남는다. 고대비에서 선택자의 색이 규약을 따른다.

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
- 동작 단추가 있는 막대에서 단추가 옆에 서는 규약(`info_bar_side_action_minimum_text`)이 `inline_text`에서도 선다.
- `minimum_height`가 한 줄 높이와 여백 바닥으로 다듬어지는 경계 test가 있다.

참고: 심각도별 색 바탕은 요청하지 않는다. luil의 정보 막대 설계가 중립 바탕을 의도로 정했다(`docs/info-bar-design.md`).

### 9.1 동작 단추를 꺼진 상태로 세우기

**중요도: 낮음.**

**필요한 것.** 정보 막대의 동작 단추를 "꺼진 상태"로 세운다. 까닭은 15.3의 `action_tooltip`으로 말한다.

**흔한 쓰임.** "다시 시도"·"새로 고침" 단추가 달린 알림 막대에서, 작업이 도는 동안에는 단추를 꺼 두고 마우스를 올리면 "작업하는 동안에는 쓸 수 없습니다"라고 말하는 일. 단추를 없애면 막대의 글 폭과 배치가 달라지고 사용자는 단추가 왜 사라졌는지 알 수 없다.

**지금 luil에서 안 되는 점.**
- 막대 설정에는 동작 단추의 활성 칸이 없다(`include/luil/ui/info_bar_element.h:19-42`). 글과 액션이 모두 있어야 단추를 만들고(`src/ui/info_bar_element.cpp:43`) 단추는 글만 담은 `text_button_config`로 지어진다(`:146`). 단추를 없애려면 글을 비워야 하는데, 그러면 단추가 글 옆에 서는지 아래에 서는지 같은 막대의 배치가 달라진다.
- 요소 수준에서는 꺼진 요소도 툴팁이 있으면 포인터를 받아 툴팁이 서고(`ui_element::interactive`, `src/ui/ui_element.cpp:265-267`) 그 글이 접근 도움말로 읽힌다(`src/ui/accessibility.cpp:122-124`). 같은 모양을 설정 칸으로 얻을 길만 없다.

**제안 API(선택).** `info_bar_config::action_enabled`(`bool`, 기본 `true`).

**받아들일 기준.**
- 기본값에서 기존 test와 raster가 그대로 통과한다.
- `false`이면 단추가 꺼진 모양으로 서고, 누르기·Enter·Space가 액션을 내지 않으며, Tab 자리에서 빠지고, 접근 정보가 비활성이다. 막대의 높이와 배치는 켜졌을 때와 같다.
- `action_tooltip`(15.3)이 있으면 꺼진 단추 위에서 툴팁이 서고 접근 도움말이 된다.

### 9.2 닫기 단추를 꺼진 상태로 세우고 까닭을 말하기

**중요도: 낮음.**

**필요한 것.** 정보 막대의 닫기 단추를 같은 자리에 "꺼진 상태"로 세우고, 지금 왜 닫을 수 없는지를 툴팁으로 말한다. 9.1의 닫기 단추 판이다.

**흔한 쓰임.** 오래 걸리는 작업이 도는 동안에는 닫을 수 없는 알림("작업이 끝난 뒤에 닫을 수 있습니다"), 권한이 없어 닫기가 꺼진 공지. 닫기 단추를 없애면 막대의 글 폭이 달라지고 사용자는 왜 닫을 수 없는지 알 수 없다.

**지금 luil에서 안 되는 점.**
- 막대 설정에는 닫기 단추의 활성 칸이 없다(`include/luil/ui/info_bar_element.h:19-42`). `close`가 있으면 단추를 짓고(`:34-35`, `src/ui/info_bar_element.cpp:154`) 단추는 늘 켜진 채다.
- `close_tooltip`은 툴팁이자 접근 이름이다(`include/luil/ui/info_bar_element.h:36-37`). 같은 글을 `set_tooltip`과 `set_access_name`에 함께 준다(`src/ui/info_bar_element.cpp:154-163`). 꺼진 까닭을 툴팁으로 말하려고 이 칸을 바꾸면 접근 이름도 까닭 글이 되어, 접근 이름을 "무엇을 하는 단추인지"로 둘 길이 없다.
- `close`를 비워 단추를 없애면 글 폭이 바뀐다. 닫기 자리는 `has_close`일 때만 잡기 때문이다(`src/ui/info_bar_element.cpp:99`, `:110-111`). 글 줄바꿈과 막대 높이가 함께 달라질 수 있다.
- 요소 수준에서는 지은 닫기 단추를 찾아 끄고 툴팁만 바꿀 수 있다(꺼진 요소도 툴팁이 서고 접근 도움말이 된다 — 9.1과 같다, `src/ui/accessibility.cpp:122-124`). 같은 모양을 설정 칸으로 얻을 길만 없다.

**제안 API(선택).** 이름은 9.1의 `action_enabled`, 15.3의 `action_tooltip`과 맞춘다.

```cpp
struct info_bar_config
{
    // ... 기존 필드
    // 닫기 단추를 켤지다. false면 같은 자리에 꺼진 채 선다.
    bool close_enabled { true };
    // 닫기 단추가 꺼진 동안의 툴팁(접근 도움말)이다. 비면 `close_tooltip`이다. 접근 이름은 바뀌지 않는다.
    std::u8string close_disabled_tooltip {};
};
```

16.1의 `close_access_name`이 받아들여지면 꺼진 동안 `close_tooltip`에 까닭을 주고 이름은 그 칸으로 지킬 수 있다. 그때는 `close_enabled`만 있어도 된다.

**받아들일 기준.**
- 기본값에서 기존 test와 raster가 그대로 통과한다.
- 꺼져도 막대의 높이·글 폭·단추 자리가 켜졌을 때와 같다.
- 누르기·Enter·Space가 `close` 액션을 내지 않고, Tab 자리에서 빠진다.
- 접근 정보가 비활성이다.
- 접근 이름은 그대로(`close_tooltip` 또는 16.1의 이름 칸)이고, 까닭은 툴팁과 접근 도움말로 읽힌다.
- 꺼진 동안의 포인터 모양은 6.7을 따른다.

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
- 정책이 소수 위치 글리프 배치·자간 규약에 영향을 주지 않는다(`draw_primitives.h:74-79`의 "픽셀 격자에 스냅하지 않는다").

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

**기준.** 비우면 raster와 폭이 같다. 있으면 켬/끔과 무관하게 폭이 같고(기존 규약), 고대비에서 색 견본이 접혀도 칩의 테와 글이 남는다.

### 12.4 배지의 범주 색

**지금 안 되는 점.** `badge_tone`은 `neutral`·`accent`·`warning`·`error`뿐이고 `warning`·`error`는 글리프를 함께 그린다(`include/luil/ui/badge_element.h:9-21,50-55`). 이는 고대비에서 색만으로 뜻을 말하지 않으려는 의도로 알고 있다. 그렇다면 심각도가 아닌 범주 이름표(태그, 분류)에 앱이 고른 색을 쓸 길이 없다.

**제안 API(선택).** `badge_config::tone_color`(`std::function<ui_color(const ui_color_palette&)>`)로 바탕·테·글자 색을 팔레트에서 고른다. 심각도가 아니므로 글리프는 붙지 않고, 테(1px)는 지금처럼 늘 둘러서 고대비에서도 배지가 남는다.

**기준.** 비우면 기존 raster와 같다. 선택자를 주면 neutral 모양에 그 색이 입혀지고 고대비에서 선택자의 색이 규약을 따른다.

### 12.5 글자 단추의 줄임 자리

**필요한 것.** 글자 단추·칩의 글이 자리보다 길 때 줄이는 자리를 고른다 — 끝(기본), 가운데, 앞.

**흔한 쓰임.** 파일 이름·경로·해시를 담은 필터 칩이나 "최근 파일" 단추. 가운데를 줄이면 앞 조각과 확장자·끝 조각이 함께 남아 구별된다.

**지금 안 되는 점.** 줄임 자리(`text_elide { end, middle, start }`, `include/luil/ui/text_block.h:27-32`)는 라벨(`include/luil/ui/label_element.h:39`)·표 열(`include/luil/ui/table_element.h:50`)·직접 그리는 글 덩어리(`text_block.h:74`)가 갖는다. 글자 단추 설정(`include/luil/ui/dialog_elements.h:103-151`)에는 없고 그리기는 끝 줄임으로 고정이다(`src/ui/dialog_elements.cpp:284`의 `draw_text_within`, 내부는 끝 줄임 `elide_text`). 가운데·앞 줄임 함수는 공개돼 있어(`include/luil/ui/draw_primitives.h:148,152`) 직접 그리는 요소는 쓸 수 있으나 단추는 쓰지 못한다. 가로 stack의 맞춤 항목은 줄어들지 않으므로(요청 8.2) 호출하는 쪽이 글을 미리 잘라 넣으면 접근 이름도 잘린 글이 된다.

**제안 API(선택).** `text_button_config::elide`(`text_elide`, 기본 `end`)와 `draw_text_within`에 `text_elide`를 받는 짝.

**받아들일 기준.** `middle`이면 폭이 모자랄 때 앞뒤를 남기고 가운데를 `…`로 줄여 그린다(`start`는 앞을 줄인다). 기본값에서 `preferred_size`·기존 raster가 같고 접근 이름은 줄이지 않은 전체 글이다. 링크 모양의 밑줄은 실제로 그려진 폭만큼이다(지금 규약 그대로).

### 12.6 라이트 팔레트의 입력 칸 테두리 대비

**지금 보이는 것.** 입력 칸(텍스트 칸·드롭다운·여러 줄 칸)의 테두리 색 `input_border`(`include/luil/theme/ui_theme.h:146-147`)의 내장 값이 라이트에서 `#1f1f1f59`다(`assets/style.json:47-48`). 흰 표면 위에 합성하면 `#b1b1b1` 안팎이라 표면과의 대비가 약 2.1:1이고(입력 칸 채움 `#1f1f1f14` 위에서는 약 2.1~2.5:1), 비텍스트 구성요소의 경계에 요구되는 3:1(WCAG 1.4.11)에 못 미친다. 다크의 같은 값(`#ffffff59`)은 표면 `#2d2d30` 위에서 약 3.0:1이다. 값은 JSON의 숫자에서 계산한 색 대비다. 그려진 픽셀은 이보다 더 낮다 — 테 색을 계산 대비 3:1이 넘게(3.23:1) 맞춘 시험 조건에서도 시험이 그린 화면의 픽셀 대비는 배율 1에서 1.69:1, 1.5에서 2.30:1이었다(6.6). 옅은 테두리는 화면에서도 칸의 경계가 잘 안 보였다.

**덮는 길은 있다.** 앱은 `ui_frame::style`(`include/luil/app/app_host.h:497`)에 `ui_style::light.input_border`(`include/luil/theme/ui_style.h:191-192`)를 넣어 바꿀 수 있다. 요청은 기본값이다 — 앱마다 같은 값을 덮어야 한다면 기본이 목표를 만족하는 편이 낫다.

**제안.** 라이트 기본 `inputBorder`를 3:1 이상으로 올린다(같은 파일의 `controlBorder` `#1f1f1f8c`가 흰 표면 위 약 3.7:1이다). 내장 두 팔레트의 `input_border`·`control_border`가 `surface_background`와 `window_background` 위에서 3:1 이상임을 잠그는 test를 둔다. 고대비 팔레트는 이미 창 글자색이라 해당 없다(`src/theme/ui_theme.cpp:244-245`).

**받아들일 기준.** 두 내장 팔레트에서 위 대비 test가 통과한다. 다른 요소의 색(구분선·`group_border`)은 바뀌지 않는다.

---

## 요청 13. 표현 확장: toast 위치와 단추 폭, 텍스트 입력의 꼬리 글·경고 상태, 진행 막대의 구간

**중요도: 낮음**

### 13.1 toast

**지금 안 되는 점.** 쌓는 자리는 네 모서리뿐이다(`toast_corner`, `include/luil/ui/toast_element.h:37-42`). 아래 가운데·위 가운데에 두려면 호출하는 쪽이 slot을 가운데에 잡고 여백 0으로 한 모서리에 붙이는 식으로 흉내 내야 한다. 동작 단추 폭은 상수 64(`toast_action_width`, `toast_element.h:61`, 배치 `src/ui/toast_element.cpp:58-61,93`)라 라벨이 긴 단추("실행 취소")가 잘리고, 높이도 40 한 줄이다(`toast_height`, `:60`).

**제안 API(선택).** `toast_corner::top_center`·`bottom_center`. `toast_config::action_width`(0이면 64, 라벨 폭에 맞춘 값은 `action_width_for(label)`로 묻는다).

**기준.** 가운데 모서리에서 스택이 slot 가로 가운데에 서고 `margin`·`spacing`·`maximum_count`가 같은 규약을 따른다. 기본값에서 raster가 같다. `action_width`가 글 폭 예약(`:93`)과 배치에 같은 값으로 쓰인다.

**줄 수.** 알림은 높이 40의 한 줄이고 넘치는 글은 끝을 줄인다(`toast_height`, `toast_element.h:60`, `src/ui/toast_element.cpp:99`). 상태·오류 알림에는 두 줄이 필요한 문구가 있다. `toast_config::max_lines`(기본 1 — 지금과 같다)를 늘리면 폭에서 줄을 바꾸고 높이가 줄 수에 따라 늘어나며, 쌓는 배치와 만료 흐림이 같은 높이를 쓴다. 기준: 기본값에서 raster가 같고, `max_lines = 2`에서 긴 글이 두 줄로 서며 동작 단추가 세로 가운데에 선다.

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
- `application_icon_color`를 준 caption의 아이콘 색이 어두운·밝은 팔레트에서 각각 선택자가 고른 색이다. 비우면 기존 raster와 같다. 고대비에서 선택자의 색이 고대비 규약을 따른다.
- `subtitle`이 있으면 제목 끝에서 일정한 간격으로 이어 그려지고, 폭이 줄어드는 test에서 보조 글이 먼저 `…`로 줄고 제목은 그 뒤에 줄어든다.
- `caption_element::accessibility()`의 이름이 제목 + 공백 + 보조 글이다. 보조 글이 비면 기존 이름과 같다.
- `app_button_width`가 0이 아니면 앱 단추의 자리 폭이 그 값이고 창 버튼은 `button_width` 그대로다. 그리기(`caption_element`)와 창 영역 구분(`caption_layout`)이 같은 값을 보는 기존 일치 test에 이 경우를 더한다. 0이면 기존과 같다.
- 데모의 caption에 세 설정을 켠 예를 둔다.

---

## 요청 15. 툴팁과 포인터: 누르기를 가로채지 않는 툴팁, 행·탭·동작 단추·링크의 툴팁

**중요도: 높음**(15.1·15.2), 낮음(15.3)

### 15.1 툴팁만 달린 요소가 누르기를 가져가지 않게

**필요한 것.** 목록 행 안의 칸·아이콘·잘린 글에 설명 툴팁을 달아도, 그 자리를 누른 것이 행의 고르기·열기·컨텍스트 메뉴로 그대로 간다.

**흔한 쓰임.** 파일 관리자 목록에서 잘린 파일 이름에 전체 경로 툴팁, 메일 목록의 상태 아이콘에 "읽지 않음" 툴팁, 표 칸의 말줄임 글에 전체 글 툴팁. 모두 눌리는 대상은 행이다.

**지금 luil에서 안 되는 점.**
- 툴팁이 있는 요소는 `interactive()`가 참이라 hit 대상이 된다(`src/ui/ui_element.cpp:265-268`, `include/luil/ui/ui_element.h:1150-1152`, hit test `src/ui/ui_element.cpp:586-593`).
- 누름·두 번 누르기·우클릭은 hit된 요소 자신의 액션만 실행하고 조상으로 올라가지 않는다(`src/ui/ui_interaction.cpp:4041-4046`의 `run_trigger`, 클릭 경로 `:1598-1640`). 그래서 액션 없는 툴팁 요소를 누르면 아무 일도 없고 행의 고르기도 일어나지 않는다.
- hit를 받지 않는 대안인 hover 영역(`set_hover_region`, `ui_element.h:1306`)은 들어옴·나감 알림뿐이고 툴팁 상자를 띄우지 못한다.

**원하는 동작.** 툴팁은 그대로 뜨되 포인터 입력(누름·두 번 누르기·우클릭·끌기·길게 누름)은 그 요소가 없는 것처럼 아래 요소로 간다.

**제안 API(선택).**

```cpp
// 참이면 이 요소는 툴팁을 보이기만 하고 포인터 입력은 받지 않는다. 구현 방식(hit test에서 빼고 hover를 따로 가리는 것 등)은 luil이 정한다.
void set_tooltip_passthrough(bool passthrough) noexcept;
```

**받아들일 기준.**
- 행 안의 passthrough 툴팁 칸을 누르거나 두 번 누르거나 우클릭하면 그 행의 `left_click`·`double_click`·`right_click` 액션이 행의 id로 실행된다. 터치의 길게 누르기도 같다.
- 툴팁은 지금처럼 hover로 뜨고 비활성 행에서도 뜬다(`ui_element.h:1152`의 규약).
- 기본값(거짓)에서 기존 test와 raster가 그대로다.

### 15.2 목록·표 행의 툴팁

**필요한 것.** 행 단위로 툴팁을 준다(행의 전체 이름·경로·상태 설명).

**지금 안 되는 점.** `virtual_list_item`(`include/luil/ui/virtual_list_element.h:23-45`)과 `virtual_list_config`에 툴팁 칸이 없다. 행 요소는 목록이 짓고(`src/ui/virtual_list_element.cpp:903`) 행 안에 호출하는 쪽이 요소를 넣을 수 있지만, 거기에 툴팁을 달면 15.1의 문제에 걸린다.

**제안 API(선택).** `virtual_list_item::tooltip`(비면 없음). 행 전체가 hover 대상이고 15.1과 같이 누름은 행에 남는다. 표 본문은 같은 목록 설정을 쓰므로 함께 선다. 비활성 행에서도 툴팁이 뜬다.

**받아들일 기준.** 항목에 툴팁을 준 목록에서 행 위에 머무르면 그 글이 뜨고, 행 고르기·두 번 누르기·컨텍스트 메뉴·접근성 항목이 바뀌지 않는다. 접근성의 보조 설명(HelpText)이 같은 글이다. 비우면 기존과 같다.

### 15.3 탭·동작 단추·링크의 툴팁

**필요한 것.** 글이 줄어들거나 글리프만 있는 자리에 툴팁을 달 수 있다.

**지금 안 되는 점.**
- `tab_item`에 툴팁 칸이 없다(`include/luil/ui/tab_bar_element.h:70-83`). 긴 이름이 잘린 탭이나 아이콘 탭에 전체 이름을 보일 수 없다.
- 정보 막대의 동작 단추에는 툴팁 칸이 없고 닫기 단추에만 `close_tooltip`이 있다(`include/luil/ui/info_bar_element.h:32-37`, `src/ui/info_bar_element.cpp:157-158`). 알림(toast)의 동작 단추도 같다(`include/luil/ui/toast_element.h:20-34`).
- 마크다운의 링크 요소는 도착 주소를 보일 길이 없다(`src/ui/markdown_element.cpp:236-250`의 `markdown_link`는 툴팁을 달지 않고 `markdown_config`에도 칸이 없다).

**제안 API(선택).** `tab_item::tooltip`, `info_bar_config::action_tooltip`, `toast_config::action_tooltip`, `markdown_config::link_tooltip`(`std::function<std::u8string(std::u8string_view destination)>`, 비면 없음).

**받아들일 기준.** 값을 주면 해당 요소에 머무를 때 툴팁이 뜨고 접근성 보조 설명으로 같은 글이 읽힌다. 닫기 단추의 툴팁은 접근 이름이기도 하므로 16.1의 이름 칸과 함께 본다. 비우면 기존과 같다.

---

## 요청 16. 접근 정보: 보이는 글과 따로 주는 접근 이름, 구조 요소의 역할·이름, 머리글·손잡이의 동작

**중요도: 높음**

### 16.1 접근 이름이 보이는 글보다 앞설 수 있게

**필요한 것.** 보이는 글이 줄었거나("a-rea…view ×") 맥락 없이 짧을 때("체크", "열기") 보조 기술에는 완전한 이름("a-area-review 필터 풀기", "파일 3 선택")을 준다.

**지금 luil에서 안 되는 점.** 이름의 우선순위는 `set_access_name` → `search_label` → tooltip이라고 적혀 있다(`include/luil/ui/ui_element.h:1112-1120`). 그런데 컨트롤마다 보이는 글을 먼저 쓴다.
- 글자 단추: `config_.text`가 먼저이고 글이 빌 때만 `access_name()`을 쓴다(`src/ui/dialog_elements.cpp:389-398`).
- 체크·라디오·토글: `config_.label`이 먼저다(`src/ui/check_element.cpp:286`).
- 드롭다운: 이름이 `placeholder`뿐이고 `set_access_name`은 읽지 않는다(`src/ui/dropdown_element.cpp:101-104`).
- 대화상자 머리 닫기: 이름이 곧 툴팁이고 이름 칸이 없다(`src/ui/dialog_elements.cpp:118`, `include/luil/ui/dialog_elements.h:43`). 정보 막대의 닫기도 같다(`info_bar_element.h:37`).
호출하는 쪽은 이름을 바꾸려고 보이는 글과 단추를 쪼개거나(상자와 글을 따로), 글을 비우고 따로 그리거나, 툴팁에 단축키를 섞는 수밖에 없다.

**원하는 동작.**
1. 위 컨트롤이 `set_access_name`을 준 경우 그 값을 접근 이름으로 쓴다(주지 않았으면 지금처럼 보이는 글). 드롭다운은 이름과 안내 글을 가른다.
2. 대화상자 머리·정보 막대·알림처럼 안에 단추를 짓는 합성 요소는 그 단추의 접근 이름을 툴팁과 따로 받는다(예: `close_access_name`). 그러면 "이름은 동작, 툴팁은 이름 + 단축키"를 지킬 수 있다.

**받아들일 기준.** 글이 "닫기"인 단추에 `set_access_name("패널 닫기")`를 주면 UIA 이름이 "패널 닫기"다. 안 주면 기존 이름이다. 드롭다운의 UIA 이름이 안내 글이 아니라 준 이름이다. `close_access_name`이 있으면 닫기 단추의 UIA 이름이 그 글이고 툴팁은 그대로다. 기본값에서 기존 접근성 test가 그대로다.

### 16.2 구조 요소에 역할과 이름

**필요한 것.** 레이아웃 컨테이너(stack·panel·layer·sidebar)를 "탐색 영역", "필터 도구 모음", "목록 영역" 같은 영역(pane·group·navigation·tool_bar·list 등)으로 보조 기술에 이름 붙인다. 시각은 바뀌지 않는다.

**지금 안 되는 점.**
- 요소의 기본 `accessibility()`는 `left_click` 액션이 있고 이름이 있을 때만 button이고 나머지는 구조(`none`)다(`src/ui/ui_element.cpp:707-717`). 그래서 컨테이너에 `set_access_name`을 달아도 접근 tree에 서지 않는다.
- 역할을 정하는 setter가 없다(`ui_element.h`의 `set_access_*`는 이름 `:1273`과 처리기 `:1311`뿐). `stack_element`의 `add_child`·`draw_children`이 protected라 호출하는 쪽이 `accessibility()`를 재정의하는 감싸개를 만들려면 자식 하나만 담는 감싸개를 따로 짜야 한다.
- `sidebar_element`는 손잡이의 이름(`include/luil/ui/sidebar_element.h:49`)만 받고 판 자체에는 이름·역할을 줄 자리가 없다.

**제안 API(선택).** `ui_element::set_access_role(access_role role)` — `pane`·`group`·`navigation`·`tool_bar`·`list`·`status_bar`처럼 구조를 말하는 역할만 허용하고 이름은 `set_access_name`을 쓴다. 자식은 그대로 접근 tree의 하위로 남는다.

**받아들일 기준.** `set_access_role(pane)`과 `set_access_name("탐색")`을 건 stack이 UIA에서 이름 "탐색"인 Pane으로 읽히고 자식이 그 아래에 있다. 설정하지 않은 요소의 접근 tree가 그대로다. `sidebar_element`가 같은 방식으로 이름을 받는다.

### 16.3 표 머리글 칸·열 경계 손잡이의 UIA 동작

**지금 안 되는 점.** 정렬할 수 있는 머리글 칸은 `left_click`이 있는데도(`src/ui/table_element.cpp:542-545`) 접근 정보가 `header_item`과 이름뿐이고(`:584`), UIA의 Invoke는 `button`·`link`·`menu_item` 역할에만 붙는다(`src/win32/uia_provider.cpp:135-139`). 그래서 보조 기술로는 정렬을 시킬 수 없고, `access_info`에 정렬 방향을 말하는 칸도 없다(`include/luil/ui/accessibility.h:130-186`). 열 경계 손잡이(`:485`)는 `handle`과 이름뿐이라 열 폭을 읽거나 바꿀 길이 없다.

**제안 API(선택).** 머리글 칸이 `left_click`이 있으면 Invoke를 내걸고, `access_info::sort`(`none`·`ascending`·`descending`, UIA `ItemStatus`나 `SortOrder` 상당)를 싣는다. 열 경계 손잡이는 `access_range`(최솟값 = `min_width`, 값 = 지금 폭)를 싣고 보조 기술의 값 쓰기를 `resize_column`의 변화량으로 옮긴다.

**받아들일 기준.** 정렬 가능한 머리글 칸을 UIA Invoke하면 `sort_request`가 나가고 방향을 읽을 수 있다. 정렬 불가 열은 Invoke가 없다. 손잡이의 값 쓰기가 `resize_column`을 같은 부호로 낸다. 접근성 test가 `uia_provider` 수준에서 있다.

### 16.4 이름으로 안을 다 말하는 요소의 안쪽을 접근 tree에서 숨기기

**중요도: 보통.**

**필요한 것.** 이름 하나로 읽히게 한 요소의 자식 조각을 보조 기술이 따로 읽지 않게 한다.

**흔한 쓰임.** 목록 행이나 카드가 안에 라벨·배지·글리프를 여럿 담지만 "제목, 부제, 상태"를 이름 하나로 읽히게 하는 일. 굵은 글·코드 글이 섞인 문장을 글 조각 여럿으로 이어 그렸을 때 조각마다 끊겨 읽히는 일. 장식 글리프.

**지금 luil에서 안 되는 점.**
- 접근 tree는 보이는 자식을 모두 싣고, 역할이 `none`인 구조만 접어 그 자식을 올린다(`src/ui/accessibility.cpp:18-31`, 좌표 질의 `:37-52`). 이름을 가진 요소의 자식이라도 이름이나 역할이 있는 자식(글 라벨·단추)은 모두 하위 항목으로 서서, 부모의 이름과 자식이 같은 말을 두 번 읽는다.
- 요소가 자기 자식을 접근 tree에서 빼는 설정이 없다(`access_info`, `include/luil/ui/accessibility.h:130-186`에 해당 칸이 없다). UIA의 컨트롤·콘텐츠 뷰 속성도 요소마다 항상 참이다(`src/win32/uia_provider.cpp:1331-1334`).
- 자식을 빼려면 그 자식들을 tree의 자식이 아니라 요소가 따로 소유하는 객체로 지어 직접 배치하고 그리는 수밖에 없다.

**제안 API(선택).** `ui_element::set_access_leaf(bool)` — 참이면 접근 tree가 이 요소를 잎으로 취급한다. 자식은 `access_children`과 좌표 질의에 오르지 않고, 좌표 질의는 이 요소를 답한다. 포인터·키 동작과 그리기는 바뀌지 않는다. 또는 자식 쪽에 `access_info::decorative`을 주는 방식도 좋다(UIA `IsContentElement`·`IsControlElement`를 거짓으로).

**받아들일 기준.** 이름 있는 요소에 잎을 켜면 UIA 자식 열거가 비고 이름은 그대로 읽힌다. 숨은 자식 위에서 일어난 초점·누르기는 보조 기술에는 잎 요소의 것으로 읽힌다. 기본값에서 기존 접근성 test가 그대로다.

---

## 요청 17. 두 번 누르기와 분할 손잡이: 수식 키 구분, 손잡이 두 번 누르기, 키 한 칸

**중요도: 보통**

### 17.1 두 번 누르기가 수식 키를 구분하게

**필요한 것.** 목록에서 Ctrl+누르기는 "고르기에 더하기·체크 뒤집기", 두 번 누르기는 "열기"인 화면에서, 빠르게 Ctrl+누르기를 두 번 한 것이 "열기"로 둔갑하지 않는다.

**지금 안 되는 점.** 두 번 누르기 인식은 같은 요소·표면·시간·거리와 `double_click` 액션의 유무만 본다(`src/ui/ui_interaction.cpp:1617-1621`). 수식 키는 조건에 들지 않고 결과 액션의 문맥으로만 전달된다(`:1632-1635`). 빠른 두 번째 Ctrl+누르기도 `double_click`이 되어, 호출하는 쪽의 `double_click` 액션이 `control`을 보고 "한 번 더 뒤집기"로 되돌려야 한다.

**제안 API(선택).** `interaction_config::double_click_with_modifiers`(기본 참 — 지금과 같다). 거짓이면 Ctrl·Shift·Alt가 눌린 누름은 두 번 누르기로 세지 않고 각각 `left_click`이다.

**받아들일 기준.** 거짓에서 같은 행을 빠르게 Ctrl+누르기 두 번 하면 `left_click`이 두 번 나가고 `double_click`은 나가지 않는다. 수식 키 없는 두 번 누르기는 그대로다. 기본값에서 기존 test가 그대로다.

### 17.2 분할 손잡이의 두 번 누르기

**필요한 것.** 분할선을 두 번 누르면 기본 폭으로 되돌리거나 내용에 맞추는 동작(사이드바·패널 크기 되돌리기).

**지금 안 되는 점.** 끌기 대상의 뗌은 클릭이 아니라서(`src/ui/ui_interaction.cpp:1553-1565`) `double_click` 액션이 나올 수 없다. `split_handle_config`(`include/luil/ui/split_handle_element.h:41-61`)에는 `resize`·`finish`·`resting_divider`뿐이고 손잡이는 luil이 짓는 요소라 호출하는 쪽이 액션을 달 수도 없다. 움직이지 않고 뗀 누름에도 `finish`는 나가므로(`split_handle_element.h:50-56`), 호출하는 쪽이 `finish` 시각과 누른 동안의 이동량으로 두 번 누르기를 따로 가려낼 수밖에 없고, 그러면 OS의 두 번 누르기 시간·거리 설정(`interaction_config::double_click_time`·`double_click_distance`)을 따르지 못한다.

**제안 API(선택).** `split_handle_config::reset`(`ui_action`). 움직이지 않은 두 번의 누름이 `interaction_config`의 두 번 누르기 시간·거리 안에서 이어지면 낸다. 키보드의 Home(또는 Enter)이 같은 `reset`을 내는 선택도 문서에 적는다.

**받아들일 기준.** 손잡이를 움직이지 않고 두 번 누르면 `reset`이 한 번 나가고 `finish`는 지금처럼 각 누름의 뗌에서 나간다. 4 px 이상 움직인 누름은 두 번 누르기에 들지 않는다. `reset`을 비우면 기존과 같다.

### 17.3 키 한 칸을 정한다

**지금 안 되는 점.** 손잡이의 키보드 한 칸(8)과 쪽 칸(64)이 상수다(`include/luil/ui/split_handle_element.h:38-39`). 판의 크기 단위가 다르거나 8 px이 너무 큰 밀집 화면에서 바꿀 수 없다.

**제안 API(선택).** `split_handle_config::key_step`·`key_page_step`(0이면 지금 상수).

**받아들일 기준.** 값을 주면 ←·→(↑·↓)와 Page 키가 그 거리를 `resize`로 낸다. 비우면 기존과 같다.

---

## 요청 18. 키보드 영역 순환(F6)

**중요도: 보통**

**필요한 것.** 창의 큰 영역(탐색·목록·상세·상태 줄) 사이를 F6·Shift+F6으로 순환하며 초점을 옮긴다. 파일 탐색기·브라우저·편집기에서 흔한 Windows의 규약이다.

**지금 luil에서 안 되는 점.** `key_code::f6`는 있고 플랫폼에서 키로 전달되지만(`src/win32/surface_input.cpp:205`, `src/host/key_mapping.cpp:162`) 영역을 알고 도는 구성이 없다. 호출하는 쪽이 `ui_tree::within`(`include/luil/ui/ui_tree.h:213`)으로 지금 초점이 든 영역을 찾고 다음 영역의 첫 자리로 초점을 직접 옮겨야 하며, 모든 앱이 같은 코드를 쓴다. luil은 탈출 키를 라이브러리가 예약하지 않는 규약이라(`docs/teaching-tip-design.md:179`의 논의) 켜고 끄는 선택이어야 한다.

**제안 API(선택).**

```cpp
// 이 요소를 F6 순환의 한 영역으로 표시한다. 영역에 들어올 때 서는 자리는 기존 focus_entry다.
void set_focus_region(bool region) noexcept;

struct interaction_config
{
    // ... 기존 필드
    // 참이면 F6·Shift+F6이 표시된 영역을 tree 순서로 돈다. 기본은 거짓이라 키는 지금처럼 앱 정책으로 흐른다.
    bool region_cycle_keys { false };
};
```

**받아들일 기준.**
- 영역 셋이 있는 창에서 F6이 첫 → 둘째 → 셋째 → 첫째로 돌고 Shift+F6은 반대다. 각 영역은 `focus_entry`(없으면 첫 Tab 자리)에 선다.
- 영역이 가둠(modal) 밖이면 가둠 안에서는 돌지 않는다. 초점 테가 키보드로 옮긴 것으로 그려진다.
- 접근성에서 영역이 `pane`·`navigation` 등 구조 역할로 읽히면(요청 16.2) 순서가 읽히는 순서와 같다.
- 기본값에서 F6은 지금처럼 앱 정책으로 흐르고 기존 test가 그대로다.

---

## 요청 19. 긴 메뉴: 높이 제한과 흘리기

**중요도: 보통**

**필요한 것.** 항목이 많은 메뉴(최근 항목, 하위 폴더 목록, 긴 드롭다운)가 화면보다 길어도 안쪽에서 흐르며 화면 안에 선다.

**지금 luil에서 안 되는 점.**
- 메뉴 높이는 항목 수로만 정해지고(`include/luil/ui/menu_element.h:70-74`의 상수, `height_for`) 높이 상한이나 흘리기 칸이 `menu_config`(`menu_element.h:41-55`)·`menu_popup_config`(`include/luil/app/menu_popup.h:9-21`)에 없다.
- 놓을 자리는 아래가 모자라면 위로 뒤집고 둘 다 안 들면 아래에 두어 host가 민다(`src/ui/field_popup.cpp:66-70`). 화면만큼 긴 메뉴는 y = 0으로 밀려 앵커 단추와 제목 줄을 덮는다.
- 호출하는 쪽은 항목 수를 미리 줄이고 "위 N개…" 같은 묶음 줄을 만들어야 하는데, 그 줄이 무엇을 보이고 숨기는지 메뉴가 모르므로 키보드 탐색이 어긋난다.

**제안 API(선택).** `menu_config::maximum_height`(논리 픽셀, 0이면 제한 없음 — 지금과 같다). `menu_popup_config`는 0이면 `limit`(표시 영역) 안의 높이를 자동 상한으로 쓰는 `fit_to_limit`을 갖는다. 넘치면 메뉴 안쪽이 흐르고(휠·터치·얇은 막대), 강조 항목은 ↑↓·Home/End·글자 찾기로 늘 보이게 따라간다.

**받아들일 기준.**
- 항목 100개 메뉴가 `limit` 안에 서고 앵커를 덮지 않는다(배율 1·1.5·2). `height_for`가 제한을 반영한다.
- ↑↓로 강조를 옮기면 보이는 자리로 흐르고, 구분선·하위 메뉴 위치 계산(요청 7.3)이 흐른 만큼 어긋나지 않는다.
- UIA에서 메뉴가 Scroll 패턴을 낸다. 제한이 없으면 기존 test와 raster가 그대로다.

---

## 요청 20. 대화상자 머리 글리프, 코드 글꼴, 선택 묶음 안쪽 여백, 탭의 내용 맞춤 폭

**중요도: 보통**(20.1·20.2), 낮음(20.3·20.4)

### 20.1 대화상자 머리의 글리프

**필요한 것.** 설정·확인·도움 대화상자의 제목 앞에 16 px 글리프(톱니·물음표·경고)를 둔다.

**지금 안 되는 점.** `dialog_caption_config`(`include/luil/ui/dialog_elements.h:32-50`)는 제목·닫기·이동·높이·제목 크기뿐이고 글리프 칸이 없다. 호출하는 쪽이 글리프를 따로 그려 겹치면 제목 시작 위치(`src/ui/dialog_elements.cpp`의 `dialog_caption_element::draw`)와 어긋난다.

**제안 API(선택).** `dialog_caption_config::glyph`(codicon, 0이면 없음)와 `glyph_color`(팔레트 선택자, 비면 caption 글자색). 글리프는 제목 앞에 서고 제목 시작이 글리프 폭만큼 밀린다. 접근 이름에는 들지 않는다.

**받아들일 기준.** 비우면 raster가 같다. 값을 주면 글리프가 세로 가운데에 서고 제목이 겹치지 않으며 배율 1~2에서 물리 픽셀까지 같다. 고대비에서 글리프 색이 규약을 따른다.

### 20.2 코드 글꼴과 폭 재기

**필요한 것.** 경로·해시·식별자·패턴처럼 고정폭이 읽기 좋은 값을 라벨과 한 줄 입력 칸에 고정폭으로 그리고, 그 폭을 배치에서 잰다.

**지금 안 되는 점.** 여러 줄 칸에는 `text_face::code`가 있다(`include/luil/ui/text_area_element.h:90,115`). 그러나 `label_config`(`include/luil/ui/label_element.h:27-50`)와 `text_input_config`(`dialog_elements.h:232-`)에는 글꼴 종류 칸이 없다. 폭을 재는 `measure_context::text_width`(`include/luil/ui/ui_element.h:768-775`)도 UI 글꼴로만 잰다. 호출하는 쪽은 글자 폭을 어림해야 하고 한글·기호가 섞이면 틀린다.

**제안 API(선택).** `label_config::face`·`text_input_config::face`(`text_layout_face`, 기본 `ui`)와 `measure_context::text_width(text, size, style, face)`.

**받아들일 기준.** `face = code`인 라벨·입력 칸이 코드 글꼴로 그려지고, `text_width`의 답이 그린 폭과 같다(배율 1·1.5·2, 한글·영문·기호 혼합). 비우면 기존과 같다. 입력 칸의 caret·IME 위치(`offset_at`·`text_span_bounds`)가 코드 글꼴에서도 맞는다.

### 20.3 선택 묶음 칸의 안쪽 여백

**지금 안 되는 점.** 선택 묶음(토글 스타일) 칸의 좌우 안쪽 여백은 상수 14다(`include/luil/ui/choice_group_element.h:70`, 사용 `src/ui/choice_group_element.cpp:152,179`). 칸 폭이 좁은 설정 화면에서 라벨이 일찍 줄고, 좁은 칸 디자인(여백 4~8)은 만들 수 없다.

**제안 API(선택).** `choice_group_config::segment_padding`(음수면 `choice_segment_padding`).

**받아들일 기준.** 값을 주면 `preferred_size`와 그림이 같은 값을 쓰고 글이 칸 안에서 가운데에 선다. 비우면 raster가 같다.

### 20.4 탭의 내용 맞춤 폭과 배지 자리

**지금 안 되는 점.** 탭 폭은 모든 탭에 같은 고정 값이다(`tab_bar_config::tab_width`, `include/luil/ui/tab_bar_element.h:140`; 줄이는 하한 `min_tab_width`뿐). 배지는 탭의 오른쪽 끝에 붙어(`src/ui/tab_bar_element.cpp:746-757`) 이름이 짧은 탭은 글과 배지 사이가 크게 벌어진다.

**제안 API(선택).** `tab_bar_config::tab_width_mode { fixed, fit_content }`(`fit_content`는 탭마다 아이콘·글·배지·여백의 폭, `max_tab_width`·`min_tab_width`로 한계, 넘치면 지금의 흘림·축소)와 `tab_badge_placement { end, after_label }`.

**받아들일 기준.** 기본값(`fixed`·`end`)에서 raster와 배치 test가 같다. `fit_content`에서 짧은 탭은 짧고 배지가 글 뒤에 붙으며 선택·닫기 단추·재배치 끌기·가로 흘림이 그대로 동작한다. 접근 이름은 바뀌지 않는다.

---

## 요청 21. 큰 선택의 frame 비용

**중요도: 보통**

**필요한 것.** 행이 수만~수십만 개인 목록·표에서 "모두 선택"을 해도 frame 시간이 선택의 크기에 선형으로 늘지 않는다.

**지금 luil에서 안 되는 점.**
- 선택이 하나라도 있으면 `virtual_list_element::build_rows`가 frame마다 선택 키 전체로 `unordered_set`을 만들고 모델 전체를 돌며 창 밖에서 고른 행을 찾는다(`src/ui/virtual_list_element.cpp:1029-1063`). 창 밖 선택 행의 상한(`virtual_list_offscreen_selection_limit`)은 짓는 행의 수만 줄일 뿐 훑는 일은 줄이지 않는다.
- `access_item_probe`는 선택 vector를 `std::find`로 훑어(`:1199-1200`) 보조 기술이 모든 항목을 묻는 순간 항목 수 × 선택 수가 된다.
- 호출하는 쪽의 측정(Debug, 3 frame 합)으로는 행 1만 개 전체 선택이 약 133 ms, 5만 개가 약 377 ms였고 선택이 없으면 둘 다 22 ms 안팎이었다. 읽은 근거와 측정이 같은 곳을 가리키지만 luil 쪽에서 재현한 값은 아니다.

**원하는 동작.** 선택을 질의 가능한 값으로 받는다(포함 여부 O(1), 창 가까이의 선택 행 몇 개). 모델 전체를 훑지 않고 보조 기술의 `GetSelection`도 선택 크기에 선형이 아니다.

**제안 API(선택).** `virtual_list_config::selection_view`(`bool contains(key)`와 `std::span`으로 창 근처의 선택 색인을 묻는 함수, 기본은 지금의 `std::vector` 어댑터) 또는 "모두 선택" 상태를 말하는 `selection_all`(빠진 키 집합 포함).

**받아들일 기준.** 모델 10만 행에서 모두 선택이 선택 없음과 같은 자릿수의 frame 비용(test는 연산 횟수나 시간 상한). 보조 기술의 선택 읽기가 정확하다. 기본 어댑터에서 기존 test가 그대로다.

---

## 요청 22. 화면 배율 재정의

**중요도: 낮음**

**필요한 것.** 시스템 배율을 바꾸지 않고 문서 캡처·시각 검증·자동 test에서 150%·200%로 화면을 본다.

**지금 luil에서 안 되는 점.** 창의 배율은 `GetDpiForWindow` 결과로만 정해진다(`src/win32/win32_window.cpp:758,3486,3645`). 이를 덮는 설정이 `include/luil/win32/win32_window.h`와 `include/luil/app/app_host.h`에 없고, `scale`은 창이 호출하는 쪽에 알리는 값일 뿐이다(`app_host.h:213`). 그래서 큰 배율에서의 모양은 시스템 설정을 바꾸지 않는 한 볼 수 없다.

**제안 API(선택).** 창 설정의 `scale_override`(0이면 시스템 값)와 같은 효과의 환경 변수(예: `LUIL_SCALE`). 값은 그 창의 `set_dpi`에 그대로 들어가고 모니터를 옮겨도 유지된다.

**받아들일 기준.** `scale_override = 1.5`로 만든 창이 배율 1.5로 그려지고 `metrics` 메시지의 `scale`이 1.5다. 0이면 기존과 같다.

---

## 요청 23. 창 없이 한 화면 그리기

**중요도: 보통**

**필요한 것.** 창을 띄우지 않고 앱의 화면 한 장(요소 tree와 그 위에 겹치는 팝업·모달 막)을 창이 그리는 것과 같은 글꼴·팔레트로 비트맵에 그린다. 화면 회귀 시험, 배율별 모양 확인, 문서용 이미지에 쓴다.

**지금 luil에서 안 되는 점.**
- tree 하나를 그리는 길은 공개다. `draw_context`(`include/luil/ui/ui_element.h:857`)를 채워 `tree.draw`를 부르면 된다. luil 자신의 시험 도우미가 그렇게 한다(`tests/raster_probe.h`, `tests/raster_probe.cpp`). 그러나 그 도우미는 시험 디렉터리 안이라 설치본이나 소비자 저장소에서 쓸 수 없고, 글꼴을 싣지 않으며(`docs/raster-test-design.md`의 "harness는 typeface를 싣지 않는다") 팝업·모달 막·창 바탕은 담지 않는다.
- 창이 쓰는 그리기 함수 `draw_frame`(`src/host/frame_state.h:142`)과, 설정된 UI·코드 글꼴을 얻는 함수 `configured_ui_typeface`·`configured_code_typeface`·`load_ui_typeface`(`src/host/font_registry.h:68-69,78`)는 비공개 헤더에 있다. 팔레트는 `color_palette_for`(`include/luil/theme/ui_style.h:220`)로 공개지만 글꼴을 같게 얻을 공개 길이 없어, 시험은 비공개 소스 디렉터리를 include 경로에 더해야 창과 같은 그림을 얻는다.
- 내장 아이콘 글꼴은 실행 파일에 리소스가 있어야만 읽힌다(`include/luil/text/fonts.h:19-20`의 `load_codicon_typeface`). 리소스가 없는 시험 실행 파일은 null을 받는다(파일로 읽는 `load_typeface_file`이 있으나 글꼴 파일 위치를 호출하는 쪽이 알아야 한다).
- 실제 창의 화면을 파일로 남기는 `capture_request`(`include/luil/ui/ui_events.h:783-790`)는 살아 있는 창이 있어야 하고 형식이 무손실 WebP뿐이다.

**원하는 동작.** 창 없는 프로세스에서 `ui_frame` 하나(요소 tree·팝업 목록·스타일·외양 선호)와 크기·배율을 주면 창이 그리는 것과 같은 설정(글꼴·한글 같은 대체 글꼴·코드 글꼴·아이콘 글꼴·팔레트·팝업 위치)으로 그린 이미지를 얻는다.

**제안 API(선택).**

```cpp
struct render_options
{
    int width { 0 };         // 물리 픽셀
    int height { 0 };
    float scale { 1.0f };
    // 비면 frame의 외양 선호와 같은 규약으로 푼다.
    std::optional<color_theme> theme {};
    // 시각의 함수인 그림(caret 깜빡임·tooltip 지연·애니메이션)을 같은 장으로 고정한다.
    std::chrono::steady_clock::time_point now {};
};

// 창과 같은 그리기 길로 frame 한 장을 straight alpha RGBA 이미지로 그린다 (`encode_png`로 바로 저장할 수 있다).
[[nodiscard]] ui_image render_frame(const ui_frame& frame, const render_options& options);
```

최소 첫 걸음은 글꼴 해석 함수(`configured_ui_typeface`·`configured_code_typeface`)와 `load_codicon_typeface(path)` 같은 경로 인자를 공개하는 것이다.

**받아들일 기준.**
- 같은 `ui_frame`·크기·배율을 창과 이 함수에 주면 글자 모양·색·팝업 위치가 같다(허용 오차를 test에 적는다). 한글·코드 글꼴·아이콘 글꼴이 창과 같다.
- 모달 막이 선 frame은 막과 대화상자 층이 함께, 팝업이 있는 frame은 팝업이 앵커에 맞춰 합성된다. 배율 1·1.5·2가 모두 된다.
- `luil/tests` 밖에서 링크할 수 있다(창도 GPU도 필요 없다).

### 23.1 창 없는 프로세스의 글 폭이 창보다 좁게 재진다 — 대체 글꼴 해석기

**중요도: 보통.**

**지금 보이는 것.** UI 글꼴에 없는 글자(한글 등)를 대신 그릴 해석기(`set_font_fallback`, `include/luil/ui/draw_primitives.h:70-72`)는 Win32 창이 만들어질 때 등록되고 파괴될 때 거두어진다(`src/win32/win32_window.cpp:408,438`). 해석기 구현(`registry_font_resolver`)은 그 창 파일 안의 비공개 형식이다(`win32_window.cpp:3911,3929`). 헤더 주석도 "등록하지 않으면 대체 없이 기본 typeface로만 그린다 — test가 이 경로다"라고 적는다.

**그래서 생기는 일.** 창 없는 프로세스(화면 시험·이미지 생성)에서는 글꼴에 없는 글자가 대체 없이 그려지고, 글 폭도 같은 경로로 잰다(`measure_line`은 "그리기와 같은 설정으로" 잰다, `src/ui/draw_primitives.cpp:103-124`, 대체가 없을 때의 분기 `:190-200`). 대체 글꼴을 고르는 등록부의 함수(`fallback_typeface`, `src/host/font_registry.cpp:573-612`)는 창과 무관하게 동작하는데 그것을 끼우는 자리만 창 안에 있다. 글자 모양을 `make_font_text_layout`으로 잡는 구성(`LUIL_UI_TEXT_LAYOUT`)도 대체를 같은 해석기에서 얻는다(`text_layout_fallback`, `src/ui/draw_primitives.cpp:256-260`). 호출하는 쪽의 시험 프로세스에서 잰 한글 폭이 창에 그려지는 폭보다 좁게 나오는 것을 관찰했다. 원인은 위 경로라고 추정한다 — 코드를 읽은 추정이고, 해석기를 끼운 프로세스와 끼우지 않은 프로세스를 나란히 재 보지는 않았다. 그래서 한글 글줄이 한 줄에 드는지·잘리는지를 창과 같게 확인하지 못한다.

**제안 API(선택).** 등록부를 쓰는 해석기를 창 없이 끼우고 거두는 공개 함수. 위 23의 `render_frame`이 있다면 그 안에서 같은 해석기를 쓰면 되고, 없더라도 이 함수만으로 폭 측정은 창과 같아진다.

```cpp
// 글꼴 등록부로 대체 글꼴을 고르는 해석기를 이 객체가 사는 동안 끼운다. 사라지면 이전 해석기를 되돌린다.
class scoped_registry_font_fallback
{
public:
    scoped_registry_font_fallback();
    ~scoped_registry_font_fallback();
    scoped_registry_font_fallback(const scoped_registry_font_fallback&) = delete;
    scoped_registry_font_fallback& operator=(const scoped_registry_font_fallback&) = delete;
};
```

**받아들일 기준.**
- 이 객체가 사는 창 없는 프로세스에서 `measure_text`·`measure_context::text_width`의 한글 폭이 같은 설정의 창이 그리는 폭과 같다(배율 1·1.5·2, 굵은 글 포함).
- 객체가 없으면 지금과 같고, 사라지면 이전 해석기로 돌아간다.

---

## 요청 24. 글꼴 대체 목록

**중요도: 낮음**

**필요한 것.** 기본 UI 글꼴에 없는 글자(한글·한자·기호·이모지)를 어느 글꼴로 대신 그릴지 앱이 순서 있는 목록으로 정한다.

**흔한 쓰임.** 라틴은 Segoe UI, 한글은 맑은 고딕, 일본어 화면은 Yu Gothic처럼 디자인 체계가 글꼴 가족을 지정하는 일. 시스템이 고르는 대체 글꼴이 PC마다 달라 글자 폭과 줄 높이가 바뀌는 일을 막는 일.

**지금 luil에서 안 되는 점.**
- `set_ui_typeface_families`(`include/luil/text/fonts.h:25-28`)는 선호 목록에서 **처음으로 찾은 가족 하나**를 UI 글꼴로 고른다(`src/host/font_registry.cpp:283-312`의 `choose_ui_typeface`). 목록의 나머지는 그 가족이 없을 때만 쓰이고 글자별 대체가 아니다.
- 그 가족에 없는 글자는 가족을 지정하지 않고 시스템에 묻는다. `fallback_typeface`가 `matchFamilyStyleCharacter(nullptr, …)`에 사용자 UI 언어만 넘긴다(`src/host/font_registry.cpp:573-612`).
- 공개된 `set_font_fallback`(`include/luil/ui/draw_primitives.h:70-72`)은 "platform이 시작할 때 한 번 등록하고 끝날 때 되돌리는" 자리로 문서화돼 있고, Win32 창이 만들어질 때와 파괴될 때 자기 해석기로 덮고 지운다(`src/win32/win32_window.cpp:408,438`). 앱이 쓸 자리가 아니다.
- 글꼴 얼굴은 `ui`·`code` 둘뿐이다(`include/luil/ui/text_layout.h:12-16`). 직접 그리는 글은 `text_font::typeface`(`include/luil/ui/text_block.h:53`)로 앱 글꼴을 줄 수 있지만 라벨·글자 단추·표 같은 기성 요소는 받지 못한다(요청 20.2와 이어진다).

**제안 API(선택).** `set_ui_fallback_families(std::vector<std::u8string> families)` — 순서 있는 대체 가족 목록이다(언어 태그별 목록을 줄 수 있어도 좋다). 비면 지금처럼 시스템에 묻는다. 글꼴 cache를 비우고 다음 배치부터 반영한다(`register_font_family`와 같은 규약).

**받아들일 기준.**
- 목록에 "A, B"를 주면 UI 글꼴에 없는 글자는 A에 있으면 A로, A에도 없으면 B로 그려진다. 굵기·기울임이 유지된다. 목록에도 없는 글자는 지금처럼 시스템 대체다.
- 글 폭 측정(`measure_text`·`measure_context::text_width`)과 caret 위치가 그려진 폭과 같다.
- 목록을 비우면 기존 동작·test가 그대로다.

---

## 요청 25. 요소가 받는 키의 목록 질의

**중요도: 낮음**

**필요한 것.** 컨트롤이 속으로 받는 키(화살표·Home/End·Page·글자 찾기·Ctrl+Space·접기·펴기 화살표)를 앱이 되물어 단축키 안내 화면에 쓴다. 안내 글이 실제 동작과 어긋나지 않게 한다.

**흔한 쓰임.** 편집기·파일 관리자의 "키보드 단축키" 화면에서 목록·표·트리 구역에 실제 컨트롤이 받는 키를 보이는 일.

**지금 luil에서 안 되는 점.** 명령에 달린 단축키는 열거할 수 있다(`docs/keyboard-shortcut-design.md:40`의 `effective_shortcuts`). 그러나 컨트롤이 속으로 받는 키는 되물을 길이 없다. 가상 목록은 `set_key_handler`·`set_key_step_target`·`set_key_search_target`으로 키를 받고(`src/ui/virtual_list_element.cpp:538-600`) 어떤 키를 받는지는 그 코드와 설정(`multiple_selection`·`select_all`·`toggle_at_cursor`·`tree_keys` 등)에만 있다. `include/luil` 어디에도 키 안내를 답하는 함수가 없다(검색 결과 없음). 그래서 안내 글은 손으로 적고, 컨트롤의 키가 바뀌어도(예: 다중 선택을 켜야 Ctrl+Space가 서는 것) 어긋남을 시험이 잡지 못한다.

**제안 API(선택).**

```cpp
struct key_hint
{
    key_chord keys {};                  // 키와 수식 키
    std::u8string_view identifier {};   // 안정적인 영문 식별자 ("move-cursor", "toggle-at-cursor" …). 문구는 호출하는 쪽이 지역화한다.
};

class ui_element
{
public:
    // 현재 설정에서 이 요소가 받는 키의 목록이다. 비면 없다.
    [[nodiscard]] virtual std::vector<key_hint> key_hints() const;
};
```

**받아들일 기준.** 다중 선택이 켜진 가상 목록은 Ctrl+Space·Ctrl+A를 포함하고 꺼진 목록은 포함하지 않는다. 설정이 바뀌면 목록이 바뀐다. 재정의하지 않은 요소는 빈 목록이고 기존 동작·test가 그대로다.

---

## 요청 26. 대화상자를 닫은 뒤 초점 되돌리기의 대체 자리

**중요도: 보통**

**필요한 것.** 대화상자·시트·안내 팁이 닫힐 때 초점이 돌아갈 자리를 하나가 아니라 순서 있는 목록으로 준다. 첫 자리가 그 사이에 꺼졌거나 사라졌으면 다음 자리로 간다.

**흔한 쓰임.** "보내기" 단추로 연 확인 대화상자가 메일을 보내고 닫히면 그 단추는 보낼 것이 없어 꺼진다. 목록에서 항목을 지우는 대화상자가 닫히면 연 행이 사라진다. 두 경우 모두 키보드 초점이 갈 곳이 없어 사용자가 Tab을 한 번 쳐야 한다.

**지금 luil에서 안 되는 점.**
- `modal_host_config::focus_return`은 id 하나다(`include/luil/ui/modal_host_element.h:64`). 가둠이 사라지는 순간 그 요소가 tree에 없거나 초점을 받을 수 없으면 초점 없음으로 남는다(`src/ui/ui_interaction.cpp:4705-4712`, 같은 자리의 주석 "그 자리가 지금 초점을 받을 수 없으면 … 초점 없음으로 남는다").
- 시트(`src/ui/sheet_host_element.cpp:278`)·안내 팁(`src/ui/teaching_tip_element.cpp:578`)·메시지 상자(`include/luil/ui/message_box.h:73-74`)도 같은 한 자리다.
- 호출하는 쪽은 닫히는 frame에서 다음 자리를 직접 골라 초점 요청 메시지를 보내야 한다. 대화상자가 메시지 처리 밖의 경로(타이머·작업 결과)로 닫히면 그 자리를 놓치기 쉽다.

**제안 API(선택).** `modal_host_config::focus_return_fallbacks`(`std::vector<ui_element_id>`). `focus_return`이 쓸 수 없을 때 앞에서부터 처음으로 초점을 받을 수 있는 것에 세운다. 같은 칸을 `sheet_host_config`·`teaching_tip_config`·`message_box_config`에도 둔다. 마지막 수단으로 "가장 가까운 초점 가능한 자리"를 고르는 선택(`focus_return_nearest`)도 좋다.

**받아들일 기준.**
- `focus_return`이 비활성인 상태에서 대화상자를 닫으면 목록의 처음으로 초점을 받을 수 있는 요소에 초점이 서고, 돌아온 자리의 규약대로 키보드 초점 표시가 켜진다.
- 목록이 모두 쓸 수 없으면 지금처럼 초점 없음이다. 바깥에 다른 가둠이 있으면 지금처럼 값이 쓰이지 않는다(`modal_host_element.h:60-63`의 규약). 비우면 기존 동작·test가 그대로다.

### 26.1 초점을 쥔 요소가 사라지거나 꺼질 때 가까운 자리로

**중요도: 보통.**

**필요한 것.** 키보드 초점이 선 요소가 tree에서 빠지거나 숨거나 꺼졌을 때, 초점을 없애지 않고 그 자리에서 가장 가까운 초점 가능 요소로 옮기는 선택. 대화상자 밖의 일이다(대화상자는 26 본문의 `focus_return`).

**흔한 쓰임.** 알림 막대의 [다시 시도]를 눌렀더니 성공해서 막대가 걷히는 일, 목록에서 고른 항목을 지웠더니 그 행이 사라지는 일, 누른 단추가 작업 중 꺼지는 일. 키보드·화면 읽기 사용자는 초점이 사라지면 지금 자리를 잃고 다음 Tab이 처음부터 시작한다.

**지금 luil에서 안 되는 점.**
- `update_focus`는 초점을 쥔 요소가 새 tree에 없거나 꺼졌거나 보이지 않거나 가둠 밖이면 초점을 거두기만 한다(`src/ui/ui_interaction.cpp:4640-4646`, `set_tree`의 호출과 주석 `:174-176`). 자리를 되돌려 주는 길은 가둠(대화상자)의 `focus_return` 하나뿐이다(`:4705-4712`).
- controller는 물러나는 tree 한 벌을 쥐고 있어서(`prior_tree_`, `:171`) 사라진 요소가 어느 조상 아래 어느 형제 곁에 있었는지 알 수 있지만 쓰지 않는다. 그래서 요소를 걷는 호출하는 쪽이 걷는 frame마다 초점 요청 메시지를 따로 내야 하고, 걷는 일이 메시지 밖(타이머·작업 결과)에서 일어나면 놓치기 쉽다.

**제안 API(선택).** `ui_frame`(또는 `interaction_policy`)의 선택 `focus_on_removal`(`clear`(기본, 지금과 같다) / `nearest`). `nearest`면 사라진 요소의 옛 자리에서 가장 가까운 초점 가능 요소(앞 형제 → 뒤 형제 → 조상 순, 새 tree에 있고 가둠 안인 것)에 키보드 초점을 세우고 초점 표시는 직전 상태를 따른다. 요소마다 `set_focus_successor(id)`로 후계를 미리 정하는 방식도 좋다.

**받아들일 기준.**
- `nearest`에서 초점이 선 단추가 든 막대를 걷으면 초점이 이웃 초점 가능 요소로 옮겨지고, 표시 규약(`focus_visible`)이 유지된다.
- `clear`에서 기존 동작·test가 그대로다. 가둠 밖이 된 요소는 지금처럼 거두며(scrim 뒤로 초점이 새지 않게 하는 규약, `:4628-4631`) `nearest`도 가둠 밖으로 옮기지 않는다.

<!-- LUIL-REQUEST-END -->

---
---

# 2부 — 내부 메모 (보내지 않음)

이 아래는 보내지 않는다. 앱 이름, 앱 파일:줄, 근거, 확인하지 못한 것이 있다.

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
| C74 | 꺼진 요소가 손 모양 커서를 남김 | 커서 점검 | **가** (요청(결함 후보, 앱 시험으로 재현)) | `cursor_at`이 `enabled()`를 보지 않는다(`ui_element.cpp:756-778`). hit test와 `interactive()`도 보지 않는다(`:571-594`, `:265-280`). 막대 단추는 지을 때 손 모양이다(`info_bar_element.cpp:148,160`). luil 자신도 꺼진 채 손 모양을 건다(`menu_element.cpp:36,44`, `split_button_element.cpp:148,154,183,185`). 꺼진 상태를 커서에 반영하는 곳은 찾지 못했다 — 달력의 고를 수 없는 날(`calendar_element.cpp:316-318`)과 경로 막대의 지금 자리(`breadcrumb_element.cpp:143-145`)는 지을 때 거르는 것이고, `cursor_at`을 재정의하는 글 속 링크(`text_link_element.cpp:75-81`)도 `enabled()`는 보지 않는다. 앱 시험으로 재현했다: 고치기 전 Debug에서 꺼진 X·[다시 읽기] 가운데의 `ui_tree::cursor_at`이 화살표가 아니어서 단언 4건이 실패했다(`tests/states_tests.cpp:1610` 1건, `:3370` 스캔·판정·멈춘 스캔 대기 3건 — 시험 325개 중 2개 실패, 단언 4건 실패). 같은 자리의 hit가 그 단추라는 단언과 켜진 단추가 손 모양이라는 단언은 통과했다. 뒤 앱 전체 훑기(`a62046e`)에서 앱 도우미와 직접 지은 luil 요소는 앱이 고쳤다. 묶음째 끈 선택 묶음의 칸(`choice_group_element.cpp:37,107`, 묶음의 `set_enabled`는 묶음 자신만 꺼 칸은 켜진 채)은 luil 쪽 사실로 남지만, 앱은 그 칸에 `children()`으로 닿아 칸까지 끄고 화살표로 둔다(`e4e1f4f`; 고치기 전 Debug에서 꺼진 적용 범위 칸 가운데의 커서가 화살표가 아니고 칸이 켜져 있어 시험 326개 중 2개 실패, 단언 12건 실패. hit가 그 칸이라는 단언과 켜진 묶음의 칸이 손 모양이라는 단언은 통과했다). 앱이 닿지 못해 손 모양으로 남는 것은 luil이 popup 안에 짓는 꺼진 메뉴 항목(`menu_element.cpp:36,44`)이다(2.4 "(다섯 번째)" 행) | 6.7 |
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

앱 이름은 Workspace Cleaner(`wsc`)다. 경로는 `S:\Lusain\workspace-cleaner\src\presentation` 아래이고 줄 번호는 앱 HEAD `ad665db` 기준이다. 뒤에 더한 행은 표시로 가른다: "(이번 판)"은 `7228724`, "(이번 판 2)"는 `93e5de6`, "(다섯 번째)"는 `a62046e` 기준이고, 행에 HEAD를 따로 적었으면 그것이 앞선다. 9.1 행의 줄 번호는 다섯 번째 대조에서 `a62046e` 기준으로 고쳤다.

| 요청 | 앱 쪽 우회·현황 | 앱 파일(심볼) |
| --- | --- | --- |
| 1 아이콘 토글 상태 | 도구 단추를 `luil::button_element` 대신 직접 그린다. 같은 모양으로 그리고 `checked`를 접근 정보에 싣는다(UIA Toggle) | `views/view_parts.cpp:366-411`(`tool_button`의 생성자·`draw`·`accessibility`), 쓰임 `views/artifact_table.cpp:632-645`, `views/main_view.cpp:480` |
| 1 컨텍스트 메뉴 | 마우스 우클릭과 Shift+F10뿐이다. UIA로 열 수 없어 화면 확인에서는 코드와 테스트로만 봤다. 도움말이 적던 "메뉴 키"는 luil에 키가 없어 뺐다 | `views/node_menu.cpp`, `views/artifact_table.cpp:772`(`body.context_menu`), `views/help_dialog.cpp`(단축키 표) |
| 2.1 Enter와 Space | 표 본문에 `activate`를 두지 않는다. 두면 표가 두 키를 삼켜 한 메시지가 된다. Space(체크)와 Enter(확대)는 명령 표의 단축키로 갈린다 | `views/artifact_table.cpp:769-771` |
| 2.3 X1·X2 | 뒤로·앞으로 단추와 Alt+←·→는 만들었지만 마우스 X1·X2는 받을 길이 없어 만들지 못했다 | `views/main_view.cpp:480`(`navigate-back`) |
| 2.4 칸별 hover·tooltip | 크기 지도 칸마다 `tile_element`를 만든다. tooltip·hover·누름·머무름·접근성 항목을 칸 요소가 맡는다 | `ui/treemap_element.cpp`(`tile_element`, `set_tooltip` `:203-205`, `set_hover_dwell`) |
| 2.5 명령을 시킨 자리 | 키로 온 명령은 정책이 `snapshot.focused`를 `origin`에 담는다. 메뉴·명령 찾기로 온 명령은 알 수 없어 대화상자가 "마지막으로 고른 영역"으로 되돌린다 | `cleaner_driver.cpp:5484-5486`(`run_command_intent`의 `origin`·`origin_pane`), `app_state.h:713-717`(`dialog_focus_return`, `dialog_return`), `views/delete_dialogs.cpp:445`, `views/help_dialog.cpp:840`, `views/quick_rule_dialog.cpp:571` |
| 3 메뉴: 꺼진 이유·부가 글 | 오른쪽 글 칸에 단축키 대신 부가 정보(개수·규칙·최근 항목 상세)를 `status.detail`로 넣는다. 꺼진 이유는 별도 경로(명령 표의 `reason`)로 보인다 | `commands.cpp:343,373,393,412,421,426`(`make_item`·`dynamic_spec`의 `shortcut_text = status.detail`) |
| 3 메뉴: 체크·라디오 아이콘 | 체크·라디오 항목은 아이콘을 비운다("표식 칸을 쓴다") | `commands.cpp:428-430`(`make_item` 끝의 `item.icon = 0`) |
| 4.3 열별 여백 | 시안은 34px인 등급·비용 열을 38px로 넓혔다 | `views/delete_dialogs.cpp:32`(`grade_column_width`), `views/artifact_table.cpp`의 열 폭 상수 |
| 4.2·4.4 머리글 | 체크 열 머리글은 빈 글이고 "전체 체크" 상자는 표 위 머리 줄에 직접 짓는다(세 상태). 필터·잠금 단추도 같은 줄이다 | `views/artifact_table.cpp:51,882-900`(`header_check_owner`, 머리 체크 상자), `:540`(`build_artifact_head`), `:632-645` |
| 4.5 구분 줄 | 사이드바의 구분선을 `enabled = false` 항목으로 두고 구분선 요소를 그린다. UIA에 이름 없는 ListItem이 보인다 | `views/workspace_sidebar.cpp:205`(`separator_element`), `:438`(`.enabled = false` 항목), `:456` |
| 4.6 열 폭 | 설명 열 폭을 창·대화상자 폭에서 직접 계산해 준다 | `views/artifact_table.cpp:146`(`fixed` 합), `views/rules_dialog.cpp:1682`(설명 열 폭 계산 주석) |
| 4.8 직접 지은 칸 | 묶음 칸이 스스로 `table_cell_padding`만큼 들인다 | `views/artifact_table.cpp:298-347`(`make_group_cell`) |
| 4.9 체크 열 | 체크 칸을 `build_cell`로 직접 짓는다(상자 없는 행이 있고 Space가 앱 명령이라서) | `views/artifact_table.cpp:273`(`make_check_cell`), `:832` |
| 4.10 배치 전 막대 묻기 (이번 판 2) | 표 아래 자리를 세려고 luil의 식(열 합 + 세로 막대 자리 > 폭)을 `table_scroll_limit`로 되풀이하고 넘치면 `scroll_area_bar_width`를 더한다. 고침 4의 "표가 행 6개를 지킨다" 결정이 가로 막대를 빠뜨려 어긋났고(검토 B1) 막대 폭을 더해 고쳤다 | `views/artifact_table.cpp:537-542`(`table_scroll_limit`와 `horizontal_bar`), `cleaner_driver.cpp:886-915` |
| 5 라디오 | 비활성 라디오는 칸마다 묶음 하나로 쪼개 `set_enabled(false)`를 걸고 `dimmed(...)` 감싸개로 흐리게 한다. 폭은 고정으로 준다 | `views/settings_dialog.cpp:167`(`dimmed`), `:296`, `:565` |
| 6.3 끌어 놓기 | 크기 지도가 `hit_opaque`라 아래의 drop 대상을 가린다. 그래서 크기 지도 자신도 폴더 끌어 놓기를 직접 받는다 | `ui/treemap_element.cpp:426-428`(`set_hit_opaque`, `set_drop_target`) |
| 6.6 입력 칸 테 번짐 (이번 판 2) | 앱 쪽 우회 없음. 라이트 입력 칸 테두리의 색만 짙게 덮었고(12.6 행) 그려진 픽셀 대비는 배율 1·1.5에서 1.69·2.30으로 3:1 아래라 접근성 발견으로 남았다(마지막 확인 2 발견 2, 고침 4의 남은 문제) | `app_style.cpp:6-18`, 시험 `tests/presentation_tests.cpp`("라이트 테마 입력 칸 테두리만 흰 표면·창 바탕 위 3:1을 넘고 …") |
| 7.3 하위 메뉴 | 데모와 같은 손계산으로 부모 항목의 위 끝을 센다 | `views/menu_bar_row.cpp:160-192`(`submenu_y`) |
| 8.1·8.2 경로 막대 | 루트 조각을 따로 세우고(`root_crumb_element`), 나머지 조각만 luil 막대에 담는다. 줄(`path_bar_element`)이 남은 폭을 직접 나눠 막대가 접히게 한다(맞춤으로 담으면 넘친다). 꼬리 글 자리는 막대 자식들의 bounds로 센다 | `views/main_view.cpp:124`(`root_crumb_element`), `:226`(`path_bar_element`), `:352`(`make_path_bar`), `:367-379`(`open_collapsed`) |
| 8.2 글자 단추 줄임 | 칩 이름을 글자 수로 어림해 잘라 넣는다(`elide_middle` + `estimated_text_width`). 그래서 접근 이름이 잘린 글이다 | `views/artifact_table.cpp:556-600`(`chip_limit`, `make_text_button(u8"artifact-head-workspace", ...)`) |
| 9 info bar | 제목과 본문을 위아래로 쓴다(`max_lines = 2`). 한 줄 배치는 쓰지 않았다 | `views/main_view.cpp:609`(`make_notice_config`), `:616` |
| 9.1 동작 단추 끄기 (이번 판 2) | 스캔·판정·삭제 중에는 막대의 [다시 읽기]를 꺼야 해서, 지은 막대의 `info_bar_action` 자식을 찾아 `set_enabled(false)`와 `set_tooltip`을 건다(꺼져도 툴팁은 선다). 설정 칸이 생기면 이 찾기를 걷는다 | `views/main_view.cpp:651-680`(`make_notice_bar`, 줄 번호는 `a62046e` 기준) |
| 6.7·9.2 꺼진 단추의 커서·닫기 끄기 (다섯 번째) | 9.1 행의 찾기를 닫기 단추(`info_bar_close`)에도 쓴다. 끄는 두 갈래에서 `set_enabled(false)`·`set_tooltip`(까닭)과 함께 `set_cursor(ui_cursor::arrow)`를 건다. 켜진 단추는 건드리지 않는다. 6.7이 받아들여지면 커서 줄을, 9.2가 받아들여지면 닫기 단추 찾기를 걷는다 | `views/main_view.cpp:651-680`(`make_notice_bar`), 시험 `tests/states_tests.cpp:1608-1610,1619-1625,3365-3370` |
| 6.7 꺼진 도우미 단추의 커서 (다섯 번째) | 앱 도우미(아이콘·글자·도구 단추)가 지을 때 켜짐에 맞는 커서를 건다(`button_cursor`: 켜지면 손 모양, 꺼지면 화살표). luil이 지을 때 손 모양을 거는 체크 상자(라디오)·드롭다운을 앱이 끌 때도 같이 건다. 6.7이 받아들여지면 커서를 고르는 줄을 걷는다. 묶음째 끈 선택 묶음의 칸(적용 범위 토글 셋)은 앱이 묶음의 `children()`으로 칸마다 `set_enabled(false)`와 화살표를 건다(`disable_choice_group`, `e4e1f4f` 기준). 칸이 꺼지면 luil이 흐린 글자·hover 없음으로 그리고 누름 판정에서도 빠진다. 5·6.7이 받아들여지면 칸을 끄는 줄을 걷는다. 앱이 손대지 않고 남긴 것: 꺼진 메뉴 항목(열 메뉴의 열 폭 되돌리기, 예외 추가 메뉴의 폴더 고르기, 메뉴 막대·우클릭·명령 찾기의 꺼진 명령, 경로 메뉴의 빈 항목)은 luil이 popup 안에 지어 앱이 항목마다 커서를 바꿀 길이 없어 손 모양이 남는다(6.7) | 줄 번호는 모두 `e4e1f4f` 기준이다(표 머리의 "(다섯 번째)" 기준보다 앞선다). `views/view_parts.h:44-46`, `views/view_parts.cpp:237-240`(`button_cursor`)·`:265`(`make_icon_button`)·`:459`(`make_text_button`)·`:535`(`tool_button`), `views/quick_rule_dialog.cpp:225-227`(라디오)·`:292-293`(드롭다운). 선택 묶음 칸 `views/view_parts.h:48-52`, `views/view_parts.cpp:242-254`(`disable_choice_group`), `views/quick_rule_dialog.cpp:358,366`, `views/rules_dialog.cpp:632-633`. 남긴 곳 `views/artifact_table.cpp:1061`, `views/rules_dialog.cpp:2115`, `commands.cpp:405,441,990`, `views/main_view.cpp:844`. 시험 `tests/states_tests.cpp:3516-3569`(뒤로·예외 삭제는 `:3551-3569`), `tests/quick_rule_tests.cpp:531-547,1192-1200`(라디오·드롭다운), 선택 묶음 칸 `tests/quick_rule_tests.cpp:153-181,1201-1205,1229-1238,1278-1283,1304-1314` |
| 13.1 toast | 폭 slot을 가운데에 잡고 여백 0으로 한 모서리에 붙여 가운데 쌓음을 흉내 낸다. 대화상자가 떠 있으면 그 빈 띠를 찾아 옮긴다(`place_toasts`) | `views/toasts.cpp:109`(`place_toasts`), `:262-270`, `cleaner_driver.cpp:3766-3770` |
| 13.3 진행 막대 | 90% 경고색을 위해 드라이브 게이지를 직접 그린다 | `views/summary_bar.cpp:127`(`drive_gauge`) |
| 14 caption | 아이콘·제목("앱 이름 — 작업 영역 이름", 한 색)·창 단추뿐이고 앱 단추가 없다. 아이콘은 caption 글자색이다 | `views/app_caption.cpp:6-19` |
| 15.1·15.2 툴팁이 누르기를 잡음 | 표의 이름 칸과 사이드바 행에는 행 툴팁을 달지 않았다(누름이 행에 닿지 않는다). 이름 칸은 접근 이름이 전체 글이다 | `docs/design.md`의 "행 툴팁(사이드바 행·표 이름 칸)" 행(시안과 다른 곳 표). 툴팁을 단 곳은 행 밖의 칸뿐이다(`views/artifact_table.cpp:261` 체크 상자, `:358` 묶음 이름) |
| 16.1 접근 이름 | 상세 카드에서 상자와 "체크" 글을 따로 나눠 상자에 이름을 준다. 드롭다운은 placeholder에 이름을 넣는다. 머리 닫기는 이름을 "닫기"로 두고 툴팁의 단축키를 뺀다 | `views/detail_card.cpp:221`(`set_access_name`), `views/settings_dialog.cpp:558-559`(드롭다운 placeholder), `views/*_dialog.cpp`의 `caption.close_tooltip`(예: `help_dialog.cpp`, 문구 "닫기") |
| 16.2 구조 요소 이름 | 자식 하나를 감싸 역할과 이름을 주는 감싸개를 직접 만들었다. 사이드바는 판에 이름을 못 줘 감싸개로 준다 | `views/view_parts.cpp:261-290`(`access_frame`), `views/help_dialog.cpp:117`, `views/workspace_sidebar.cpp:304`(`workspace-sidebar-region`) |
| 17.1 두 번 누르기 수식 키 | 칸의 `double_click` 액션이 `context.control`을 보고 체크 뒤집기로 되돌린다 | `ui/treemap_element.cpp:216,223`, `cleaner_driver.cpp:750` |
| 17.2 분할 손잡이 두 번 누르기 | `finish`에서 앱이 시각을 재어 두 번 누르기를 가른다(`panel_double_click_time`) | `cleaner_driver.cpp:57`(`panel_double_click_time`), `:3133-3150`(`finish_panel_resize`) |
| 18 F6 | 정책 `on_key`가 `ui_tree::within`으로 지금 영역을 찾고 `focus_request`로 옮긴다 | `cleaner_driver.cpp:190`(`next_focus_pane`), `:5457-5459` |
| 19 긴 메뉴 | "…" 메뉴가 단추 아래에 다 들어가게 항목 수를 줄이고 맨 위에 "위 단계 N개…" 줄로 묶는다(고르면 묶은 조각들로 메뉴를 다시 연다) | `views/main_view.cpp:741-765`(`path_menu_kind::collapsed`), `:641-650`(`path_collapsed_more_key`) |
| 20.1 대화상자 글리프 | 머리 글리프를 그릴 길이 없어 그리지 않는다. 앱 쪽에는 우회를 두지 않았다 | `views/app_caption.cpp:6-19`, `views/help_dialog.cpp:858`(`caption.close_tooltip`만 채움) |
| 20.2 코드 글꼴 | 코드 글꼴 글을 직접 그리는 `mono_text`를 만들고 폭은 글자 종류별로 어림한다(`mono_text_width`) | `views/view_parts.cpp:802-878`, `views/quick_rule_dialog.cpp:189,230`, `views/rules_dialog.cpp:1009` |
| 20.3 선택 묶음 여백 | 앱 쪽 우회는 찾지 못했다(요청은 보고에서 온 것이고 앱 줄 근거가 없다) | — |
| 20.4 탭 | 탭 한 칸의 폭(`tab_bar_config::tab_width`)을 상수로 정한다(규칙 쪽 176, 좁은 창 150, 도움말은 자기 상수). 배지는 오른쪽 끝에 붙는 대로 둔다 | `views/rules_dialog.cpp:52,55,733,745-753`, `views/help_dialog.cpp:238-245` |
| 21 큰 선택 | 앱은 선택을 줄이지 못한다(체크와 선택이 다르다). 측정은 3차 가 b 보고(Debug 3 frame, 1만 행 133 ms / 5만 행 377 ms, 선택 없으면 22 ms) | `views/artifact_table.cpp`의 `rows`, 보고 `s3_reports/b_table.md` |
| 22 배율 | 시스템 배율을 바꾸지 않고 `interaction_controller`·접근성 테스트에서 배율 1.5·2.0을 넣어 본다 | `tests/access_tests.cpp:462-503` 외 |
| (1부에서 뺀 app inbox) | 작업 스레드 결과를 앱이 둔 큐(`result_relay`)에 쌓고 깨우기 메시지만 inbox에 넣는다. luil의 의도된 한계를 앱이 감싼 것이라 요청으로 올리지 않았다 | `result_relay.h`, `.cpp`, `cleaner_driver.cpp:5374`(`relay()`) |
| 2.6 컨텍스트 메뉴 키 (이번 판 2, HEAD `93e5de6`) | 크기 지도 요소가 고른 칸 가운데에 `right_click` 액션을 다시 건다(칸 자리는 배치에서야 알므로 `arrange`에서). 표 본문은 표 목록을 감싸는 겉(`table_menu_key_host`)이 목록 자신에 `right_click`을 달고, 커서 행(없으면 첫 보이는 행, 흘러 가려졌으면 `table_scroll_to_intent`로 보이게 한 뒤)의 메뉴를 그 행 가운데에 연다. **앞 판의 "앱 쪽 확인이 필요하다"는 확인됐다.** 같은 입력 제어기로 보낸 Shift+F10이 고치기 전에는 동작을 하나도 내지 않았다(고침 3 보고 `s3o_check\fix_e.md` 3절, 증거 `fe\pre_f10_keep.txt` 290 test 중 4 실패). 그래서 2.6의 전제는 맞고 1부는 "호출하는 쪽의 시험으로 재현했다"를 더했다 | `ui/treemap_element.cpp:528-540`, `views/artifact_table.cpp:117-130`(`table_menu_key_host`)·`:1014`, 시험 `tests/access_tests.cpp:1249`, 커밋 76d4056 |
| 6.5 UIA 쓰기 (이번 판, 이번 판 2에서 보강) | 앱 쪽 우회 없음. 되돌리기 알림(6초)이 UIA 쓰기 2초씩 사이에 사라져 알림 되돌리기를 UIA로 시험하지 못했다. 마지막 확인 2(`s3o_check\verify_2.md`)에서 결과 카드를 닫는 Invoke 뒤의 초점이 0.01초에 없고 2.07초에 크기 지도였다(80 ms 간격 읽기, `v_a2.log`). 앱의 지연인지 쓰기 지연인지 가르지 못했고 쓰기 시간을 따로 재지는 않았다 | 마지막 확인 보고 verify §1·§7, `cleaner_driver.cpp:47`(알림 시간) |
| 12.5 글자 단추 줄임 (이번 판) | 앞 행 "8.2 글자 단추 줄임"과 같다. 칩 이름을 가운데 줄임으로 짧게 만들어 넣고(최대 12자 어림) 접근 이름은 줄이지 않은 글로 따로 준다 | `views/artifact_table.cpp:556-600`(`chip_limit`, `elide_middle`) |
| 12.6 입력 칸 테두리 (이번 판 2에서 고침) | 앱은 `ui_frame::style`로 라이트 `input_border`의 알파만 0x59→0x80으로 덮었다(색 대비 3.23:1, f4f9b71). 같은 슬롯을 읽는 앱의 직접 그리기 세 곳(크기 지도 작업 영역 칸 테, 끌어 놓기 점선, 사이드바 막대 바탕)은 `quiet_border`로 옛 값을 되돌렸다. 12.6이 받아들여지면 덮기와 `quiet_border`를 걷는다. 그려진 픽셀 대비는 6.6 | `app_style.cpp:6-24`, `app_style.h:1-10`, 보고 `s3o_check\fix_f.md` 2절, `verify_2.md` 발견 2 |
| 16.4 안쪽 숨기기 (이번 판) | 글 조각 여럿을 이름 하나로 읽히게 하는 `access_leaf`를 만들어, 조각을 tree 자식이 아닌 소유 객체로 둔다 | `views/view_parts.cpp:297-330`(`access_leaf`), 쓰임 `views/help_dialog.cpp:617,772`, `views/rules_dialog.cpp:741` |
| 23 창 없이 그리기 (이번 판) | 앱 시험이 luil의 비공개 소스 디렉터리를 include 경로에 더해 `draw_frame`·`font_registry`를 쓴다 | `tests/CMakeLists.txt:31`(`LUIL_SOURCE_DIRECTORY`), `tests/snapshot_tests.cpp:17-18,284`. 적용 범위 경로 줄임 고침에서 같은 헤더 둘과 `draw_frame`을 쓰는 둘째 시험 `tests/path_elision_tests.cpp`가 더해졌다 |
| 23.1 창 없는 글 폭 (이번 판 2) | 시험 프로세스의 글 폭 측정이 한글을 창보다 좁게 재서, 한글 글줄이 한 줄에 드는지 보는 시험은 한글을 넉넉히 세는 추정 함수(`hangul_safe_width`)로 글 자리의 90%까지만 쓰게 했다 | `tests/states_tests.cpp:350`(`hangul_safe_width`), `:915-929` |
| 24 글꼴 대체 | 앱은 UI 글꼴 목록에 "Segoe UI", "Malgun Gothic"을 주고 대체는 시스템에 맡긴다. 한글 글꼴은 모양으로만 확인했다 | `src/platform/win32/main.cpp:87` |
| 25 키 목록 | 단축키 탭의 지역 키(표·크기 지도 키)를 손으로 적는다 | `help_content.cpp`(`.local(...)` 줄들, 예 `:266-267`) |
| 26 초점 되돌리기 | 대화상자를 연 자리 뒤에 후보를 앞에서부터 보는 목록(`dialog_return`)을 앱이 만들어 닫히는 frame에서 직접 초점을 옮긴다. 대화상자 설정의 `focus_return`에는 첫 후보만 준다 | `cleaner_driver.cpp:309-350`(`make_dialog_return`, `dialog_return`), `:4049`, `views/delete_dialogs.cpp:445`, `views/settings_dialog.cpp:750` |
| 26.1 사라진 초점 (이번 판 2) | 막대가 걷히면 그 단추에 있던 초점이 사라지므로(luil은 거두기만 한다) 걷는 길마다 앱이 후보 목록(`dialog-return`)으로 초점을 새로 청한다. 타이머·작업 결과로 걷히는 길에서 빠뜨리면 초점이 비는 것을 검토가 찾아(B3) 고쳤다 | `cleaner_driver.cpp:1649-1655`(다시 읽기 성공 뒤), `:4310`(`dialog-return` 처리) |

다음 요청은 앱 쪽에서 맞는 우회·근거를 찾지 못했다(앱이 아직 그 기능을 쓰지 않거나, 요청이 일반 지식에서 나온 것이다): 2.2 가운데 누름, 3의 `mixed`, 11 앱 정의 UI 명령·화면 남기기의 logic thread 게시, 12.1~12.4(글자 단추의 글 크기·최소 폭은 8.2의 칩 줄임과만 이어진다), 13.2, 16.3, 17.3, 4.7. 이들은 "쓰임이 흔하다"는 판단이 근거이고 앱 수요로는 확인하지 못했다.

요청 번호를 가리키는 곳을 `요청 [0-9]`·`luil 요청`·`luil-requests`로 저장소 전체(`third_party`·`build` 제외)에서 찾고, 이 식에 걸리지 않는 맨 번호(`12.6` 같은 꼴)도 따로 찾았다(`e4e1f4f` 기준). 번호를 적은 곳은 `docs/design.md:264`(포인터 모양 줄의 "luil 요청 5·6.7", "luil 요청 6.7")와 `src/presentation/app_style.h:5-6`("luil 요청 12.6", "luil이 12.6을 받아")이다. 번호 없이 이 문서를 가리키는 곳은 `docs/design.md:716`과 `README.md:60`이다. `tests`에는 없다. 요청 번호를 바꾸면 이곳들을 함께 고친다.

## 2.5 확인하지 못한 것

- 위 판단 가운데 **실행으로 확인한 것은 없다**(예외는 아래 "(이번 판)" 2.6 줄과 "(다섯 번째)" 6.7 줄 — 앱 시험으로 재현했다). 특히 6.1~6.4, 8.2, 15.1(조상으로 올라가지 않는다는 읽은 결론), 16.3, 21은 코드를 읽은 뒤의 예상이다.
- 1부 요청 2.2의 행 가운데 누름이 앱이 지은 행 내용에 액션을 달아 해결될 수 있는지는 확인하지 못했다. 가운데 누름은 눌린 요소 자신의 액션만 실행되고, 행 내용이 눌림 대상(hit)이 되면 왼쪽 누름·고르기와 어떻게 섞이는지는 읽지 못했다. 그래서 1부는 "목록이 짓는 행에는 앱이 액션을 달 길이 없다"는 읽은 사실까지만 적었다.
- 2.4(칸별 hover)의 `region_at` 같은 가상 함수가 배치·hit 비용에 미치는 영향은 모른다.
- 8.2의 `stack_item::shrink`가 stack의 다른 규칙(`distribute_flexible`의 하한·상한)과 어떻게 합쳐져야 하는지는 정하지 않았다.
- 요청 4.5에서 `grouped_list_element`의 머리행 역할은 읽었으나, 표 본문 행에 같은 방식을 적용하는 길은 읽지 못했다.
- 요청 2.1에서 `set_key_handler`가 활성화 키보다 뒤라는 것은 호출 순서(`ui_interaction.cpp:3650` 대 `:3697`)를 읽어 판단한 것이고 실행으로 확인하지 않았다.
- 15.1의 "툴팁 요소가 누름을 조상에게 넘기지 않는다"는 `run_trigger`(`ui_interaction.cpp:4041-4046`)와 hit test(`ui_element.cpp:586-593`)를 읽은 결론이다. 세 보고가 같은 증상을 실행으로 봤다는 것이 보강이지만 luil에서 재현한 것은 아니다.
- 요청 2.5는 보고의 원인(막대가 초점을 옮긴다)이 틀렸음을 `docs/menu-bar-design.md:114`로 고쳤다. 실제로 초점이 그대로인지는 실행으로 보지 않았다.
- 16.3의 `access_info::sort`와 손잡이 값 쓰기는 UIA의 어느 속성·패턴에 대응시킬지 정하지 않았다.
- 20.2의 `measure_context::text_width`에 글꼴 종류를 더하는 방식이 luil의 글꼴 측정기 주입 규약(`text_font::measurer`)과 맞는지는 읽지 못했다.
- 다(6)로 가른 C33(UIA 쓰기 2초)과 C37(모달 뒤 IsEnabled)은 "재현·근거 없음"이지 "없다"는 증명이 아니다. 앞으로 실행으로 다시 보면 요청이 될 수 있다.
- C50(panel 바탕에 알파 0)은 읽은 추정이다. 그려 보지 않았다.
- 1부 제안 API가 luil의 설계 문서가 이미 정한 이름과 겹치는지는 모른다(예: 메뉴의 설명 줄·제목 줄에 대한 결정이 따로 있을 수 있다).
- 제출 형식(이슈 템플릿·작업 지시문 양식)을 모른다. 대상이 정해지면 1부를 그 양식에 맞춰 나눈다. 요청은 서로 독립이라 하나씩 떼어 낼 수 있다.
- 1부에 앱 이름·경로·화면 이름이 없는지는 `LUIL-REQUEST-BEGIN`~`LUIL-REQUEST-END` 사이만 검색으로 확인했다(scratchpad의 `luil_1.md`, 앞 판은 `luil_2.md`, 이번 판은 `luil_3.md`). 다섯 번째 대조에서도 6.7·9.2를 고친 뒤 같은 범위를 앱 낱말 목록(앱 이름·약칭, 앱 화면 낱말, 앱 경로·파일 이름, 사용자 이름, 우회 낱말)으로 다시 찾았고 걸린 것이 없었다. 앞 검증이 찾은 9.1·26.1 흔한 쓰임의 "경고 막대"는 "알림 막대"로 바꿨다(`s3p_check/cursor2/leak.txt`).
- (이번 판) 2.6: 가상 목록·표 본문의 Shift+F10이 열리지 않는다는 것은 코드(`ui_interaction.cpp:3631-3642`, `virtual_list_element.cpp:941-943`, `:108`, `:521`)를 읽은 결론이다. 네 번째 대조에서 앱 쪽 자동 시험이 재현했지만(고치기 전 실패) luil 예제로는 실행하지 않았다. 목록 행이 키보드 초점을 따로 받는 길이 있는지(`ui_element::focusable`의 쓰임)는 끝까지 보지 못했다.
- (이번 판) 6.5: 읽기와 쓰기의 시간 차는 마지막 확인 보고가 앱에서 잰 값이다. luil 예제로는 재지 못했고, 클라이언트(PowerShell UI Automation 래퍼) 쪽 원인일 가능성을 못 지웠다. 그래서 1부에서 "원인 미확정"으로 적었다.
- (이번 판) 12.6: 대비 수치는 `assets/style.json`의 값으로 계산했다(표면 위 합성). 그려진 픽셀을 재지 않았고, 입력 칸 채움과 테두리가 겹치는 순서는 그리기 코드에서 확인하지 않아 범위(2.1~2.5:1)로 적었다.
- (이번 판) 16.4: 숨은 자식에 초점이 서는 경우 보조 기술의 초점 질의가 어떻게 답하는지(`accessibility_focus`)는 읽지 못했다. 1부의 기준 문장은 제안이다.
- (이번 판) 23: 제안 함수 이름·`render_options`는 초안이다. 팝업·모달 막을 합성하는 규약이 `draw_frame`(`frame_state.cpp:84`)과 `ui_popup`의 배치를 그대로 쓸 수 있는지는 읽지 못했다.
- (이번 판) 24: `font_settings`(`ui_frame::fonts`)가 대체 가족을 이미 받을 수 있는지는 `include/luil/app/app_host.h`의 해당 구조체를 끝까지 읽지 못했다.
- (이번 판) 26: 닫힘 감지와 대체 후보 평가가 같은 frame 안에서 도는지(`ui_interaction.cpp:4705`는 가둠이 사라진 frame의 `set_tree`에서 돈다)는 읽은 결론이고, 작업 스레드 결과로 닫히는 경로(마지막 확인 verify F2와 3차 나 review_2 C의 "닫힌 뒤 초점 없음")가 luil의 이 코드와 직접 관련 있는지는 실행으로 가르지 못했다.
- (네 번째) 4.10: 제안 함수가 배치 전에 본문 전체 높이(`body_content_height`)를 알 수 있는지(행 높이가 균일하지 않은 표)는 읽지 못했다. 그래서 그 값을 호출하는 쪽이 넘기는 인자로 적었다.
- (네 번째) 6.6: 그려진 픽셀 대비는 앱 시험이 그린 래스터(스냅숏)에서 잰 값이고 luil raster로 재현하지 않았다. 반 픽셀 오므린 선이 배율 1.25·1.5에서 한 줄로 떨어지는지는 계산하지 않았다(기준은 `round(scale)` 줄이라 적었다).
- (네 번째) 9.1: 꺼진 단추가 Tab 자리에서 빠진다는 것은 `update_focus`가 꺼진 요소의 초점을 거두는 것(`ui_interaction.cpp:4644`)과 일반 규약에서 읽은 추정이다. 접근 정보의 비활성은 `access_info_of`가 `enabled`를 싣는 것으로 읽었다(`accessibility.cpp:121`).
- (네 번째) 23.1: 창 없는 프로세스에서 `fallback_typeface`가 시스템 글꼴 관리자를 실제로 만들 수 있는지(`platform_font_source().make_system_manager()`)는 읽지 못했다. 시험 프로세스에서 한글 폭이 좁게 재진다는 것은 앱 시험의 관찰이고, 해석기를 끼운 경우와 나란히 재 보지 않았다(원인은 읽은 결론).
- (네 번째) 26.1: "가까운 자리" 규칙이 luil의 초점 진입 설계(`docs/focus-entry-design.md`)와 맞는지는 읽지 못했다. `prior_tree_`가 쥐는 물러나는 tree가 한 번의 `set_tree` 동안만 사는지, 그 사이 두 번 연달아 사라진 요소를 찾을 수 있는지도 끝까지 보지 않았다.
- (다섯 번째) 6.7: 꺼진 단추 위의 손 모양은 앱 쪽 자동 시험이 재현했다. 고치기 전 Debug에서 정보 막대의 꺼진 단추(`d8f90c1` 앞, 시험 325개 중 2개 실패, 단언 4건 실패)와 앱 도우미·빠른 지정의 꺼진 단추·선택지(`a62046e` 앞, 시험 326개 중 3개 실패, 단언 5건 실패)의 `ui_tree::cursor_at`이 화살표가 아니었다. 묶음째 끈 적용 범위 선택 묶음의 칸도 그 뒤 앱 시험으로 재현했다(`e4e1f4f` 앞, 시험 326개 중 2개 실패, 단언 12건 실패 — 칸 가운데의 커서가 손 모양이고 칸이 켜져 있었다). luil 쪽 원인(`cursor_at`·hit test·`interactive()`가 `enabled()`를 보지 않음, 지을 때 손 모양을 거는 자리들)과 꺼진 메뉴 항목·목록 행이 손 모양이라는 것은 코드를 읽은 결론이고, luil 예제로는 실행하지 않았다. 창이 `ui_tree::cursor_at`의 값을 그대로 쓰는지(`window_surface.cpp:120-140`)도 읽은 것이다.

## 2.6 `docs/design.md`에 바뀌어야 할 문구

- 토스트 행의 "네 모서리뿐", "폭 64 고정"은 요청 13.1과 맞는다(줄 수 1은 13.1의 줄 수 항목과 맞는다). 요청이 받아들여지면 "앱이 가운데에 slot을 준다" 문구를 걷으면 된다. design.md는 줄 번호가 아니라 글로 찾는다.
- 새로 더해진 항목(행 툴팁, 두 번 누르기 인식, F6 순환, 메뉴 높이, 대화상자 머리 글리프)에 대해 design.md가 "luil이 아직 받지 않는다"고 적은 곳이 있으면 이 문서의 요청 번호를 덧붙이면 된다(지금 요청 번호를 가리키는 문구는 `docs/design.md:264`의 포인터 모양 줄과 `src/presentation/app_style.h:5`뿐이고, 이 다섯 항목을 가리키는 것은 없다 — 2.4 끝의 검색). 포인터 모양 줄은 6.7이 받아들여지면 "아직 손 모양이 남는다"를, 5·6.7이 받아들여지면 선택 묶음의 칸을 앱이 끈다는 문구를 걷는다.
