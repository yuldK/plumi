# luil 범용 기능 요청 초안

이 문서는 luil에 낼 범용 기능 요청의 **제출 전 초안**이다. 제출 대상(저장소 이슈·작업 지시문 등)은 아직 정하지 않았다.

- 이 문서는 내부용이다. 제출할 때는 "요청" 절의 요청 하나(`### 요청 N` 한 덩어리)만 그대로 떼어 붙여 넣는다. 요청 덩어리는 서로 독립이라 하나씩 따로 낼 수 있다.
- "앱에서 고칠 것"과 "근거" 절은 내부 메모라 앱 맥락과 저장소 경로가 있다. 제출하지 않는다.
- 근거로 읽은 luil 기준 커밋: `e79c48053f53ae540db373e914c6bfadaa4f68a4`. 읽은 시점에 `third_party/luil`의 `git status --short`는 비어 있었다(작업 트리 깨끗함). 이 작업에서 luil은 읽기만 했다.
- 근거의 `파일:줄`은 모두 luil 저장소 기준 경로이고 위 커밋의 줄 번호다. 코드는 읽기만 했고 이 문서의 판단은 **실행해 확인하지 않았다**(헤더·구현 읽기 근거).

## 분류 요약

보고된 후보 a~f와 비교 중 더 찾은 g를 하나씩 확인한 결과다.

| 후보 | 항목 | 분류 | 번호 |
| --- | --- | --- | --- |
| a | caption 앱 아이콘 색 | 요청 | 요청 1 |
| a | caption 제목 시작 위치 10px 오른쪽 | 앱에서 고칠 것(`caption_ui_metrics`) | 앱 1 |
| b | 머리글 열 구분선을 끌 수 없음 | 요청 | 요청 2 |
| b | 체크 열 머리글의 접근 이름이 보이는 글과 한 칸 | 요청 | 요청 3 |
| b | 좁은 열에서 머리글이 잘림(머리글 안쪽 여백) | 요청(가운데 정렬 포함) | 요청 4 |
| b | 체크 상자 모양을 바꿀 수 없음 | 요청(우선순위 낮음, 근거 약함) | 요청 5 |
| c | 경로 막대 `>` 구분자 없음 | 앱에서 고칠 것(이미 있음) | 앱 2 |
| c | 경로 막대 루트 조각의 칩 배경 | 요청(우선순위 낮음) | 요청 6 |
| d | info bar 제목·본문이 늘 두 줄 | 요청(인라인 배치와 낮은 높이) | 요청 7 |
| e | 꺼진 라디오가 흐리게 그려지지 않음 | 요청(칸별 비활성 포함) | 요청 8 |
| f | 글자 둘레 색 번짐을 회색조로 | 요청(임시 우회는 앱 4) | 요청 9 |
| g | caption 앱 단추 폭이 창 버튼 폭과 같음 | 요청 | 요청 1 |
| g | caption 제목의 보조 글(흐린 글) | 요청 | 요청 1 |
| g | 기본 단추를 채우지 않고 초점 테로만 보이기 | 앱에서 고칠 것(이미 있음) | 앱 3 |
| g | caption 가운데에 요소 두기 | 앱에서 고칠 것(이미 있음) | 앱 5 |

요청 9건, 앱에서 고칠 것 5건이다. 요청 우선순위는 높음 = 요청 2·3·4·7·8, 보통 = 요청 1·9, 낮음 = 요청 5·6이다.

## 요청

### 요청 1. caption: 앱 아이콘 색, 제목의 보조 글, 앱 단추 폭

**왜 필요한가.** 에디터·IDE·파일 관리자는 창 제목 줄 왼쪽에 브랜드 색 아이콘을 두고, 제목 뒤에 열린 문서나 폴더 이름을 흐린 글로 잇는 모양을 흔히 쓴다("프로그램 이름 — 문서 이름"). 또 제목 줄 오른쪽에는 창 버튼(최소화·최대화·닫기)보다 좁고 촘촘한 명령 단추를 두는 구성이 많다. 지금 caption은 아이콘을 항상 caption 글자색으로 그리고, 제목은 한 가지 색의 한 줄이며, 앱 단추의 폭이 창 버튼의 폭과 같아 이 구성을 그대로 만들 수 없다. 앱이 caption 위에 따로 요소를 겹쳐 흉내 내면 제목 폭·테마·접근성을 앱이 다시 맞춰야 한다.

**바라는 동작.**
1. 앱 아이콘의 색을 앱이 팔레트 역할로 고를 수 있다. 비워 두면 지금처럼 caption 글자색이다.
2. 제목 뒤에 이어 그리는 보조 글(`subtitle`)을 둘 수 있다. 보조 글은 제목보다 흐린 색이고, 폭이 모자라면 **보조 글을 먼저** 줄이고 그다음에 제목을 줄인다. 제목과 보조 글 사이 구분(" — " 같은 것)은 앱이 글에 넣는다.
3. 앱 단추의 폭을 창 버튼 폭과 따로 정할 수 있다. 비워 두면 지금처럼 창 버튼 폭과 같다.
4. 보조 기술이 읽는 caption 이름은 제목과 보조 글을 공백으로 이은 글이다.

**제안 API.** 기존 `caption_config`·`caption_ui_metrics`에 필드를 더한다.

```cpp
struct caption_config
{
    // ... 기존 필드
    // 앱 아이콘 색을 팔레트에서 고르는 선택자다. 비어 있으면 caption 글자색이다.
    // 구체 색이 아니라 선택자인 이유는 text_button_config::fill과 같다(고대비·테마를 따라온다).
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

**수용 기준.**
- `application_icon_color`를 준 caption의 아이콘 색이 어두운 팔레트와 밝은 팔레트에서 각각 선택자가 고른 색이다. 비우면 기존 그림과 같다(기존 raster test가 그대로 통과한다).
- 고대비 팔레트에서 선택자의 색이 고대비 규칙을 따른다(다른 `fill`·`label_color` 선택자의 규칙과 같다).
- `subtitle`이 있으면 제목 끝에서 일정한 간격으로 이어 그려지고, 폭이 줄어드는 test에서 보조 글이 먼저 `…`로 줄고 제목은 그 뒤에 줄어든다.
- `caption_element::accessibility()`의 이름이 제목 + 공백 + 보조 글이다. 보조 글이 비면 기존 이름과 같다.
- `app_button_width`가 0이 아니면 앱 단추의 자리 폭이 그 값이고 창 버튼은 `button_width` 그대로다. 그리기(`caption_element`)와 비클라이언트 판정(`caption_layout`)이 같은 값을 보는 기존 일치 test에 이 경우를 더한다. 0이면 기존과 같다.
- 데모의 caption에 세 설정을 켠 예를 둔다.

### 요청 2. table: 머리글 열 구분선을 끌 수 있게

**왜 필요한가.** 데이터 표는 머리글에 열 사이 세로선을 그리는 모양과, 선 없이 글자만 두고 머리글 아래 가로선 하나로 끝내는 모양이 모두 흔하다. 지금 `table_element`는 머리글 칸마다 오른쪽에 짧은 세로선을 **항상** 그린다. 열 폭을 못 끌게(`resizable = false`) 해도 선이 남아서, "끌 수 있는 경계를 알린다"는 선의 목적과도 어긋난다.

**바라는 동작.** 머리글 구분선을 표 단위로 고를 수 있다. 기본값은 지금 동작(모든 열 오른쪽에 그림)이다.
- `all`: 지금과 같다.
- `resizable_only`: 끌 수 있는 열(`table_column::resizable`)의 오른쪽 경계에만 그린다.
- `none`: 그리지 않는다. 열 경계를 끄는 손잡이(`table_column_grip`)의 동작과 커서는 그대로다.

**제안 API.**

```cpp
enum class table_header_separators
{
    all,
    resizable_only,
    none,
};

struct table_config
{
    // ... 기존 필드
    table_header_separators header_separators { table_header_separators::all };
};
```

**수용 기준.**
- 기본값에서 기존 raster test와 배율 1·1.5·2의 열 경계 일치 test가 그대로 통과한다.
- `none`에서 머리글 칸의 오른쪽 구분선 픽셀이 칠해지지 않고, 머리글 아래 가로선과 정렬 화살표는 그대로다.
- `resizable_only`에서 `resizable = false` 열의 오른쪽에는 선이 없고 `true` 열에는 있다.
- 가로 스크롤과 고정 열(`frozen_columns`)이 있는 표에서도 같은 규칙이 선다.
- `none`에서도 열 경계 끌기가 폭 변화량을 낸다(기존 손잡이 test).
- 표 데모에 선택 상자나 전환 단추로 세 값을 보이는 예를 둔다.

### 요청 3. table: 열의 접근 이름을 보이는 머리글 글과 따로

**왜 필요한가.** 선택 상자 열, 아이콘 열, 상태 점 열처럼 머리글에 보일 글이 없거나 한두 글자뿐인 열이 있다. 보조 기술(화면 읽기)은 그런 열의 머리글을 "선택", "상태"처럼 읽어야 한다. 지금 `table_column::header`는 화면에 그리는 글이면서 보조 기술이 읽는 열 이름이라, 글자 없이 두면 이름이 빈 머리글 항목(HeaderItem)이 되고, 글자를 넣으면 화면에도 그 글이 보인다.

**바라는 동작.** 열에 접근 이름을 따로 줄 수 있다. 비어 있으면 지금처럼 `header`가 이름이다. 값이 있으면 머리글 칸(`header_item`)과 열 경계 손잡이의 접근 이름이 이 값이고, 화면에 그리는 글은 `header` 그대로다.

**제안 API.**

```cpp
struct table_column
{
    // ... 기존 필드
    // 보조 기술이 읽는 열 이름이다. 비어 있으면 header다.
    std::u8string access_name {};
};
```

**수용 기준.**
- `header`가 비고 `access_name`이 "선택"인 열의 머리글 칸이 UIA에서 이름 "선택"인 HeaderItem으로 읽힌다(`uia_provider` test).
- `access_name`이 비면 기존과 같다.
- 열 경계 손잡이(`access_role::handle`)의 이름도 같은 규칙으로 정해진다.
- 정렬 표시나 재배치 같은 기존 접근성 동작이 달라지지 않는다.

### 요청 4. table: 열별 안쪽 여백과 가운데 정렬

**왜 필요한가.** 상태·점수·단위·순위처럼 한두 글자를 보이는 좁은 열은 표에 흔하다. 지금 칸 안쪽 여백은 상수 `table_cell_padding`(8) 하나라, 칸 폭이 글자 폭에 여백 16을 더한 값보다 좁으면 머리글 글자가 `…`로 줄거나 잘린다. 앱은 열을 일부러 넓혀야 해서 밀집 표를 만들 수 없다. 또 이런 열은 가운데 정렬이 자연스러운데 `column_align`에는 `start`와 `end`만 있다.

**바라는 동작.**
1. 열마다 좌우 안쪽 여백을 정할 수 있다. 비워 두면 지금의 `table_cell_padding`이다. 머리글과 본문이 같은 값을 써서 글의 끝이 맞는다(기존 규약).
2. `column_align::center`를 더한다. 머리글과 본문 칸 글이 칸 가운데에 선다. 글이 들어가지 않으면 시작에서 자르고 `elide`를 따른다.

**제안 API.**

```cpp
enum class column_align
{
    start,
    end,
    center,
};

struct table_column
{
    // ... 기존 필드
    // 칸 글의 좌우 안쪽 여백이다 (논리 픽셀). 음수면 table_cell_padding이다.
    float cell_padding { -1.0f };
};
```

**수용 기준.**
- 폭 30, `cell_padding = 4`인 열에서 두 글자 머리글이 잘리지 않고, 기본 여백(8)에서는 지금처럼 잘린다.
- `center` 열의 머리글과 본문 칸 글의 가운데가 열 폭의 가운데와 같다. 정렬 화살표가 있으면 글 자리가 화살표 몫만큼 줄고 그 안에서 가운데에 선다.
- `cell_padding`이 음수(기본)인 표의 raster가 기존과 같다.
- 앱이 짓는 칸(`build_cell`)에는 영향이 없고 표가 그리는 글(`cell_text`)과 머리글에만 적용된다고 문서에 적는다.
- 배율 1·1.5·2에서 머리글과 본문의 경계·글 위치가 물리 픽셀까지 같다(기존 test 확장).

### 요청 5. check: 상자 크기와 모서리를 요소별로

**왜 필요한가.** 행 높이가 24 이하인 밀집 목록·표는 체크 상자를 조금 작게(예: 13px), 모서리를 조금 더 둥글거나 각지게 쓰고 싶을 수 있다. 지금 상자 크기는 상수 `check_box_size`(14)이고 모서리는 테마 전체의 `control_corner_radius`라, 체크 상자만 바꾸려면 테마를 건드려 버튼 등 다른 컨트롤까지 바뀐다. 우선순위는 낮다.

**바라는 동작.** `check_style::checkbox`(와 라디오)의 상자 크기와 모서리 반지름을 요소별로 정할 수 있다. 비워 두면 지금 값이다. 상자가 바뀌어도 라벨 자리와 `check_element::height_for`·`indicator_width_for`는 같은 식으로 새 크기를 따른다.

**제안 API.**

```cpp
struct check_config
{
    // ... 기존 필드
    // 표시 부분의 한 변이다 (논리 픽셀). 0이면 check_box_size다.
    float box_size { 0.0f };
    // 체크박스 모서리 반지름이다 (논리 픽셀). 음수면 테마의 control_corner_radius다.
    float corner_radius { -1.0f };
};
```

**수용 기준.**
- 기본값에서 기존 raster test가 그대로 통과한다.
- `box_size = 12`이면 `indicator_width_for`와 그린 상자가 12를 기준으로 서고, 체크 표시·일부 상태 줄이 비율대로 줄어 상자 밖으로 나가지 않는다.
- `corner_radius = 0`이면 각진 상자, 큰 값이면 상자의 반을 넘지 않게 다듬어진다.
- 비활성·hover·초점 표시가 바뀐 크기에서도 어긋나지 않는다.

### 요청 6. breadcrumb: 지금 자리 조각의 바탕 칩

**왜 필요한가.** 경로 막대에서 지금 자리 조각을 평소에도 옅은 바탕 칩으로 보이게 하는 디자인이 있다(탭이나 알약 모양으로 "여기"를 강조). 지금 `breadcrumb_element`는 지나온 조각이 hover일 때만 바탕을 칠하고 지금 자리는 진한 글씨로만 구분한다. 우선순위는 낮다.

**바라는 동작.** 지금 자리 조각(마지막 조각)에 평소 바탕을 칠하는 선택자를 둘 수 있다. 비워 두면 지금처럼 바탕이 없다. 칠하는 모양은 조각의 hover 바탕과 같은 모서리를 쓴다. 지금 자리는 누를 것이 없으므로 hover 효과는 그대로 없다. 접근성 역할·이름은 바뀌지 않는다.

**제안 API.**

```cpp
struct breadcrumb_config
{
    // ... 기존 필드
    // 지금 자리 조각의 평소 바탕을 팔레트에서 고르는 선택자다. 비어 있으면 바탕이 없다.
    std::function<ui_color(const ui_color_palette&)> current_background {};
};
```

**수용 기준.**
- 비우면 기존 raster와 같다.
- 선택자를 주면 마지막 조각의 사각형만 그 색으로 칠해지고 지나온 조각은 그대로다.
- 조각이 하나뿐인 막대에서도 그 조각이 지금 자리로 칠해진다.
- 폭이 모자라 앞쪽 조각이 접혀도(`collapsed_count`) 지금 자리 칩은 남는다.
- 고대비에서 선택자의 색이 규칙을 따른다.

### 요청 7. info bar: 제목과 본문을 한 줄에 잇는 배치와 낮은 높이

**왜 필요한가.** 작업 결과·동기화 상태처럼 짧은 알림은 한 줄에 "굵은 제목 + 흐린 설명"을 잇고 막대 높이도 낮게(약 32px) 쓰는 경우가 많다. 지금 `info_bar_element`는 제목과 본문이 항상 위아래로 선다(제목이 한 줄, 본문이 그 아래). 한 줄이려면 제목만 쓰거나 본문만 써야 하고, 둘을 함께 보이면 최소 높이 40을 넘겨 두 줄 막대가 된다. 또 최소 높이 `info_bar_minimum_height`(40)는 상수라 `control_size`로 키울 수만 있고 줄일 수 없다. 앱이 이를 맞추려면 제목 글에 본문을 이어 붙여 색 구분을 잃거나 막대를 직접 그려야 한다.

**바라는 동작.**
1. 배치를 고를 수 있다. `stacked`는 지금과 같다. `inline_text`는 제목 뒤에 본문을 같은 줄에 이어 그린다. 본문은 흐린 색이고, 폭이 모자라면 본문의 끝부터 줄인다(제목은 마지막까지 남는다). `inline_text`에서 본문은 줄을 바꾸지 않는다(`max_lines`는 무시된다).
2. 최소 높이를 막대별로 정할 수 있다. 비워 두면 `info_bar_minimum_height`다. 값은 한 줄 높이와 위아래 여백 바닥(한 줄 높이에 위아래 여백 바닥 8씩을 더한 값)보다 작아지지 않게 다듬는다.
3. 접근 이름은 지금처럼 심각도 낱말, 제목, 본문을 공백으로 이은 글이다(배치와 무관).

**제안 API.**

```cpp
enum class info_bar_layout
{
    // 제목 아래에 본문이 선다 (기본).
    stacked,
    // 제목 뒤에 본문이 같은 줄에 이어진다.
    inline_text,
};

struct info_bar_config
{
    // ... 기존 필드
    info_bar_layout layout { info_bar_layout::stacked };
    // 최소 높이다 (논리 픽셀). 0이면 info_bar_minimum_height다.
    float minimum_height { 0.0f };
};
```

**수용 기준.**
- 기본 설정에서 `info_bar_element::measure`와 기존 raster·접근성 test가 그대로 통과한다.
- `inline_text`에서 `measure(...).height`가 한 줄 막대의 높이이고(`minimum_height = 32` 기준 32), 글리프·제목·본문·닫기 단추가 같은 줄의 가운데에 선다.
- 폭을 줄이는 test에서 본문이 먼저 `…`로 줄고, 본문이 완전히 사라진 뒤에야 제목이 줄어든다.
- 동작 단추가 있는 막대에서 단추가 옆에 서는 규칙(`info_bar_side_action_minimum_text`)이 `inline_text`에서도 선다.
- `minimum_height`가 한 줄 높이와 여백 바닥으로 다듬어지는 경계 test.
- 데모 정보 막대 페이지에 `inline_text` 예를 더한다.

참고: 심각도별 색 바탕은 이 요청에 넣지 않는다. luil의 정보 막대 설계가 중립 바탕을 의도로 정했다.

### 요청 8. choice_group: 칸별 비활성, 비활성 라디오 그리기, 라디오의 폭 답

**왜 필요한가.** 설정 화면에서 "아직 쓸 수 없는 선택지"를 같은 묶음 안에 흐리게 두는 일은 흔하다(조건이 안 맞는 옵션, 준비 중인 옵션). 지금 `choice_group_element`는 두 가지가 모자란다.
1. **라디오 모양(`choice_style::radio`)은 비활성이어도 흐리게 그려지지 않는다.** 선택 묶음(`toggle`)의 칸은 `enabled()`를 보고 글자색을 `disabled_foreground`로 낮추지만, 라디오 칸은 hover 바탕에만 `enabled()`를 쓰고 고리·점·글자는 항상 활성 색이다.
2. **칸 하나만 비활성으로 둘 수 없다.** `choice_item`에 활성 여부가 없고, 묶음에 `set_enabled(false)`를 걸어도 칸의 `enabled()`는 그대로다(`ui_element::set_enabled`가 자식으로 번지지 않는다). 그래서 같은 묶음 안에서 일부만 못 쓰게 하려면 묶음을 칸마다 쪼개야 하고, 그러면 한 선택 container(`radio_group`)로 읽히지 않으며 방향키 이동도 끊긴다.
3. 라디오 묶음은 `preferred_size`가 `nullopt`라 `add_fit`처럼 내용 폭을 쓰는 배치에서 폭이 0이 된다. 라벨 글 폭에 맞는 폭을 답하면 담는 쪽이 고정 폭을 추측하지 않아도 된다.

**바라는 동작.**
1. `choice_item`에 `enabled`를 둔다(기본 참). 거짓인 칸은 눌리지 않고, 방향키 이동·글자 찾기·초점 순서에서 건너뛰며, 선택 상태가 있어도 흐리게 그린다. 보조 기술에는 비활성으로 읽힌다.
2. 라디오 칸의 고리·안쪽 점·글자가 비활성이면 `disabled_foreground` 계열로 낮아진다(선택 묶음의 칸이 하는 것과 같은 규칙, 고대비 포함).
3. 묶음 자체가 비활성(`set_enabled(false)`)이면 모든 칸이 비활성으로 선다.
4. 라디오 묶음이 선택 묶음처럼 `preferred_size`를 답한다(가장 긴 글 + 표시 부분 + 여백의 폭, `height_for` 높이).

**제안 API.**

```cpp
struct choice_item
{
    std::u8string value {};
    std::u8string label {};
    // 거짓이면 이 칸은 눌리지 않고 흐리게 그려진다.
    bool enabled { true };
};
```

**수용 기준.**
- `enabled = false`인 라디오·선택 묶음 칸의 raster가 활성 칸과 다르고 글자색이 `disabled_foreground`다(어두운·밝은·고대비 팔레트).
- 비활성 칸을 누르거나 방향키·글자 찾기로 고를 수 없고, `select` 메시지가 나가지 않는다. Tab·방향키 순서가 그 칸을 건너뛴다.
- 묶음에 `set_enabled(false)`를 건 뒤 모든 칸이 비활성으로 그려진다.
- UIA에서 비활성 칸이 IsEnabled = false이고 SelectionItem 패턴이 선택을 막는다.
- 라디오 묶음의 `preferred_size`가 가장 긴 라벨 폭 기준이고, `add_fit`으로 담았을 때 라벨이 잘리지 않는다.
- 기본값(모든 칸 활성)에서 기존 test가 그대로 통과한다.

### 요청 9. 글자 그리기 품질: 앱이 회색조를 고를 수 있게

**왜 필요한가.** 글자 둘레의 색 번짐(LCD 서브픽셀 안티앨리어싱)은 화면 캡처, 투명·반투명 합성, 회전·확대, 일관된 모양이 중요한 제품에서 바라지 않는 경우가 있다. 앱은 "이 앱은 항상 회색조로 그린다"고 정할 수 있어야 한다. 지금 `set_text_render_quality`(`draw_primitives.h`)는 공개 함수지만 프로세스 전체의 값 하나이고, Win32 창이 **만들어질 때와 OS 설정이 바뀔 때(`WM_SETTINGCHANGE`)마다** OS의 글꼴 다듬기 설정으로 덮어쓴다. 그래서 앱이 시작할 때 한 번 정해도 곧 OS 값으로 돌아가고, 앱이 매 프레임 다시 부르는 길밖에 없다.

**바라는 동작.** 앱이 글자 그리기 품질의 **정책**을 정한다. 정책은 OS 설정을 읽는 쪽보다 앞서고, OS 설정이 바뀌어도 앱이 정한 정책이 남는다.
- `follow_system`(기본): 지금 동작이다. OS 설정이 ClearType이면 LCD, 아니면 회색조.
- `grayscale`: OS 설정과 무관하게 회색조.
- `subpixel_lcd`: OS 설정과 무관하게 LCD를 청하되, 표면이 LCD를 지원하지 않으면(투명 합성 등) 지금처럼 회색조로 낮아진다(기존 규칙 유지).

**제안 API.** 기존 `text_render_quality`는 그대로 두고, 정책 설정 함수를 더한다.

```cpp
enum class text_render_policy
{
    follow_system,
    grayscale,
    subpixel_lcd,
};

// 앱이 시작할 때 한 번 정한다. 플랫폼이 OS 설정을 다시 읽어도 이 정책이 먼저다.
void set_text_render_policy(text_render_policy policy) noexcept;
```

**수용 기준.**
- 정책을 정하지 않으면 기존 동작·test가 그대로다.
- `grayscale`을 정한 뒤 플랫폼의 OS 설정 재읽기(`WM_SETTINGCHANGE` 경로)를 흉내 내도 `text_render_quality`가 회색조로 남는다(platform test).
- `grayscale`에서 같은 문구를 어두운·밝은 배경에 그려 본 raster가 색 번짐 없이(모든 글자 픽셀에서 R=G=B 계열의 회색조 보간) 나온다.
- `follow_system`에서 OS가 ClearType일 때 기존처럼 LCD가 켜지고, 투명 WebView hole이 있는 frame은 지금처럼 LCD가 꺼진다.
- 정책이 소수 위치 글리프 배치·자간 규칙에 영향을 주지 않는다(`draw_primitives.h`가 문서화한 "어느 쪽이든 글리프를 픽셀 격자에 스냅하지 않는다").

## 앱에서 고칠 것 (luil에 이미 있음)

이 절은 내부 메모다. 앱(Workspace Cleaner, `wsc`)이 luil의 기존 설정 칸·함수로 해결할 수 있는 것이다. 코드는 이 작업에서 고치지 않았다.

### 앱 1. caption 제목 시작 위치와 창 버튼 폭

- 증상: 제목 글자 시작이 시안(36px)보다 10px 오른쪽(46px)이다. 시안은 왼쪽 여백 12 + 아이콘 16 + 간격 8 = 36이다(`docs/design/Main.dc.html:34-35`).
- 원인: luil의 기본 치수가 `application_icon_slot_width 40` + `title_icon_gap 6` = 46이다(`third_party/luil/include/luil/ui/caption_metrics.h:11,13`, `third_party/luil/src/ui/caption_element.cpp:162-168`).
- 고치는 길(둘 중 하나):
  - 간단한 길: `caption_config::metrics`(`caption_element.h:44`)에서 `application_icon_slot_width = 36`, `title_icon_gap = 0`이면 제목이 36에서 시작한다. 아이콘은 슬롯 가운데라 왼쪽 10에 선다(시안 12, 2px 차이).
  - 정확한 길: `application_icon = 0`으로 luil 아이콘을 끄고, `title_left_padding = 36`(아이콘이 없으면 제목은 이 값에서 시작한다, `caption_element.cpp:162`)으로 정한 뒤, caption 위에 `glyph_element`를 겹쳐 아이콘을 x = 12에 그린다. `glyph_config::color`(`glyph_element.h:17`)로 accent 색을 줄 수 있어 **아이콘 색(요청 1의 첫 항목)도 요청이 들어올 때까지 임시로 해결된다.** 색은 구체 색이라 테마가 바뀔 때 tree를 다시 지을 때만 따라온다.
- 주의: `application_icon_slot_width`는 시스템 메뉴 칸의 판정 폭이기도 하다(`third_party/luil/src/win32/window_mode.cpp:56`). 값을 줄이면 그 칸도 줄어든다. 창(`window_config.caption`)과 tree의 `caption_element`는 `make_app_caption`이 같은 값으로 짓는 구조라 한 곳(`src/presentation/views/app_caption.cpp`)만 고치면 둘이 함께 바뀐다.
- 창 버튼 폭은 `button_width`(기본 42, `caption_metrics.h:10`)로 46으로 맞출 수 있다. 다만 앱 단추 폭이 같이 46이 된다(`caption_element.cpp:133,138-139`). 시안은 앱 단추 28, 창 버튼 46이라 이 차이는 요청 1의 세 번째 항목이 있어야 맞는다.

### 앱 2. 경로 막대의 `>` 구분자

- 후보 보고("조각 사이 `>`가 없다")는 사실과 다르다. luil은 조각 사이에 이미 꺾쇠를 긋는다. 아래 단계가 없는 조각 사이에는 누를 수 없는 흐린 꺾쇠 글리프를, `has_children`이면서 `open_children`이 있으면 누를 수 있는 꺾쇠 단추를 둔다(`third_party/luil/src/ui/breadcrumb_element.cpp:82-85,255-262`, `third_party/luil/docs/breadcrumb-design.md:21`).
- 앱이 `>`를 못 본 이유: v0.1은 조각이 루트 하나뿐이라 뒤에 올 조각이 없다. 시안의 `>` 뒤 글("하위 폴더를 두 번 눌러 들어갑니다")은 조각이 아니라 앱이 따로 놓은 힌트 글이다(`src/presentation/views/main_view.cpp:87-98`).
- 고치는 길: 루트 조각을 `has_children = true`로 두고 `open_children`을 비워 두면 `has_separator`가 참이 되어(`breadcrumb_element.cpp:83-85`) 루트 뒤에도 흐린 꺾쇠가 그려진다(단추는 `open_children`이 없으면 만들지 않는다, `:156`). 눌러서 하위 폴더 메뉴를 열려면 `open_children`을 주고 메뉴를 앱이 연다(v0.2 "하위 폴더 메뉴"와 맞는다). 폴더를 한 단계 들어가면 조각이 둘 이상이라 꺾쇠는 지금도 그려진다.
- 확인하지 않은 것: 위는 코드를 읽고 한 판단이고 실제로 그려 보지 않았다.

### 앱 3. 되돌릴 수 없는 확인 대화상자의 기본 단추를 채우지 않기

- 시안의 확인 대화상자는 기본 단추 "취소"를 중립색으로 두고 초점 테로만 보이는데, 현재 화면은 "취소"가 강조색으로 가득 채워진다. `default_button`이 강조색 채움(`solid_accent`)으로 그려지기 때문이다(`third_party/luil/src/ui/dialog_elements.cpp:181-182`, `dialog_elements.h:117,166`).
- 고치는 길: `text_button_config::fill`·`label_color` 선택자(`dialog_elements.h:150-151`)로 채움과 글자색을 팔레트의 보통 버튼 색으로 덮는다(`dialog_elements.cpp:238-258,296-311`). `default_button`은 그대로 두어 Enter 대상은 유지된다.
- 대가(문서에 적힌 것): 선택자를 준 버튼은 hover·눌림에도 그 색 그대로다(`dialog_elements.h:140-147`). 또 "Enter가 여기로 간다"는 표시가 채움이 아니라 키보드 초점 테뿐이다. 위험 단추 "휴지통으로 이동"과 한 대화상자에 있으므로 이 대가를 받아들일지는 디자인 판단이다. 호출 지점은 `src/presentation/views/delete_dialogs.cpp:361-365`, 단추 조립은 `src/presentation/views/view_parts.cpp:106-127`이다.

### 앱 4. 글자 회색조 임시 우회 (요청 9가 들어오기 전까지)

- 공개 함수 `set_text_render_quality(text_render_quality::grayscale)`(`third_party/luil/include/luil/ui/draw_primitives.h:87`)가 있고 값은 프로세스 전체의 원자 변수다(`third_party/luil/src/ui/draw_primitives.cpp:48-57`).
- 한계: 플랫폼이 창을 만들 때와 `WM_SETTINGCHANGE`마다 OS 값으로 덮어쓴다(`third_party/luil/src/win32/win32_window.cpp:411,1344`). 그래서 시작할 때 한 번 부르는 것으로는 부족하다. UI 스레드에서 tree를 짓는 길(frame마다)에서 부르면 덮여도 다음 frame에 돌아온다.
- 앱은 지금 이 함수를 어디서도 부르지 않는다(`src` 검색 결과 없음). 회색조를 확정하려면 요청 9를 내는 편이 낫다. 이 우회는 **실행해 확인하지 않았다**.

### 앱 5. caption 가운데에 요소 두기

- 시안 S8(`Workspaces.dc.html`)은 caption 제목 옆에 알약 표지를 둔다. luil은 caption 안에 임의의 요소를 둘 길을 이미 연다. 요소에 `set_caption_client(true)`(`third_party/luil/include/luil/ui/ui_element.h:1328`)를 달고 caption 다음에 담아 그 위에 겹치면 비클라이언트 판정이 그 자리를 `HTCLIENT`로 답한다(`third_party/luil/docs/caption-button-design.md:76-91`). 데모는 caption 가운데에 "명령 찾기" 단추를 세운다.
- 그 표지는 "다음 판 기능 — 참고 시안"이라는 시안 주석 성격이라 제품에 넣을지는 별도 판단이다. 필요해지면 luil 요청 없이 앱에서 한다.

## 근거

헤더(`third_party/luil/include/luil/`)와 구현(`third_party/luil/src/`)을 읽은 판단이다. 줄 번호는 위 기준 커밋이다. 코드는 읽기만 했고 실행하지 않았다.

### a. caption

- 아이콘 색: 아이콘은 `context.palette.caption.foreground`로 그린다(`src/ui/caption_element.cpp:159,167`). `caption_config`에는 색 칸이 없다(`include/luil/ui/caption_element.h:37-51`). → 요청 1. 시안은 아이콘이 `#009070`(accent)(`docs/design/Main.dc.html:34`).
- 제목 위치: 위 앱 1. 시안 36 대 luil 46(40 + 6, `include/luil/ui/caption_metrics.h:11,13`). 보고된 "약 10px"가 맞다.
- 보조 글: 제목은 `std::u8string` 하나이고 한 `SkPaint`로 한 번 그린다(`caption_element.h:39`, `caption_element.cpp:175`). 시안은 "— cyella" 부분을 흐린 색으로 둔다(`Main.dc.html:35`). → 요청 1.
- 앱 단추 폭: "폭은 창 버튼과 같다"(`caption_element.h:48-49`), 구현은 한 `button_width`로 놓는다(`caption_element.cpp:133,138-139`). 시안은 앱 단추 28, 창 버튼 46(`Main.dc.html:37-43`). → 요청 1.

### b. 표

- 머리글 열 구분선: 머리글 칸이 조건 없이 오른쪽에 세로선을 긋는다(`src/ui/table_element.cpp:563-564`). `table_column::resizable`은 손잡이만 막는다(`include/luil/ui/table_element.h:53`). `table_config`에 끄는 칸이 없다. → 요청 2.
- 체크 열 머리글 이름: `table_column::header`는 "머리글의 글이자 보조 기술이 읽는 열 이름"(`table_element.h:38-40`)이고 머리글 칸 이름은 `header_`다(`table_element.cpp:584`, 손잡이는 `:485`). 앱의 체크 열 머리글은 빈 문자열이다(`src/presentation/views/artifact_table.cpp:43`). → 요청 3.
- 좁은 열 머리글 잘림: 칸 안쪽 여백은 `inline constexpr float table_cell_padding { 8.0f }`(`table_element.h:85`)이고 머리글도 같은 도우미로 그린다(`table_element.cpp:112-113,579`). 열마다 바꿀 칸이 없다. 사용할 수 있는 정렬은 `start`·`end`뿐이다(`table_element.h:28-32`, `table_element.cpp:123-131`). 시안은 34px 열에 등급·비용 글자를 가운데 정렬한다(`Main.dc.html:26,152-154`). 앱은 열을 38로 넓혀 두었다(`artifact_table.cpp:22-25`, `docs/design.md`의 표 절). → 요청 4.
- 체크 상자 모양: 상자 크기는 `check_box_size`(14) 상수(`include/luil/ui/check_element.h:66`), 모서리는 테마의 `control_corner_radius`(`src/ui/check_element.cpp:162,189`, 값 3은 `include/luil/theme/ui_style.h:51`)이고 `check_config`에 칸이 없다(`check_element.h:30-49`). 다만 시안의 상자는 브라우저 기본 체크 상자(`<input type="checkbox" style="accent-color:...">`, `Main.dc.html:146,152`)라 **맞출 대상이 아니다.** 그래서 보고의 "모양을 바꿀 수 없다"는 한계 사실은 맞지만 요청 근거가 약하다. 요청 5는 일반 기능(밀집 목록)으로만 쓰고 우선순위를 낮춘다. 앱은 표 안에서 체크 열 기능(`check_column`)을 쓰지 않고 칸을 직접 짓는다(`artifact_table.cpp:53-70,160`).

### c. 경로 막대

- `>` 구분자: 앱 2. 이미 있다. 보고는 틀렸다.
- 루트 조각 칩: 지나온 조각은 hover일 때만 바탕을 칠하고, 지금 자리(`current_`)는 바탕을 칠하지 않는다(`src/ui/breadcrumb_element.cpp:60-61`). 설정에 바탕 칸이 없다(`include/luil/ui/breadcrumb_element.h:23-51`). 시안은 루트 조각에 `#ffffff1a` 바탕을 둔다(`Main.dc.html:51`). 앱이 막대 전체를 바탕 있는 panel로 감싸 흉내 낼 수 있지만(조각이 하나일 때) 조각이 여럿이면 지금 자리만 칠하지 못한다. → 요청 6(낮음).

### d. info bar

- 늘 두 줄: 제목은 한 줄, 본문은 그 아래다. 높이 계산이 `max(한 줄, 제목 높이 + 본문 높이)`이고(`src/ui/info_bar_element.cpp:122-132`) 그림도 제목 아래에 본문 상자를 놓는다(`:241-246`). 제목만 또는 본문만이면 한 줄이라 "늘 두 줄"은 정확하지 않고, 정확한 한계는 "둘을 함께 쓰면 두 줄이고 한 줄 배치가 없다"이다.
- 높이: 최소 높이는 `max(info_bar_minimum_height, control_size)`(`info_bar_element.cpp:98`)이고 상수가 40이다(`include/luil/ui/info_bar_element.h:14`). 더 낮출 길이 없다. 시안은 32(`docs/design/Result.dc.html:67`). → 요청 7.
- 심각도 색 바탕(시안의 `#422427` 바탕)은 요청하지 않는다. luil 설계가 중립 바탕을 정했고 심각도 바탕의 대가와 `notice_background` 재사용 불가의 까닭을 적어 두었다(`docs/info-bar-design.md:107,141-143`).

### e. 라디오·선택 묶음

- 라디오 칸의 그리기가 `enabled()`를 hover 바탕에만 쓰고(`src/ui/choice_group_element.cpp:50`) 고리·점·글자는 활성 색으로 그린다(`:56,60-67,75`). 선택 묶음 칸은 비활성이면 글자색을 낮추고 판도 낮춘다(`:128,143-144`). → 요청 8의 2번. 보고("꺼진 라디오·선택 묶음이 흐리게 그려지지 않는다")는 **라디오는 맞고 선택 묶음은 틀리다.**
- 칸별 비활성: `choice_item`은 `value`·`label`뿐이다(`include/luil/ui/choice_group_element.h:31-36`). `ui_element::set_enabled`는 자기 값만 바꾼다(`src/ui/ui_element.cpp:294-297`)라 묶음에 걸어도 칸의 `enabled()`는 그대로다. → 요청 8의 1·3번.
- 라디오의 폭 답: `preferred_size`가 라디오에는 `std::nullopt`다(`src/ui/choice_group_element.cpp:271-274`, 문서는 `choice_group_element.h:90`). 앱은 라디오 묶음을 고정 폭으로 담는다(`src/presentation/views/settings_dialog.cpp:35,151-152`). → 요청 8의 4번.
- 앱의 현재 우회: 비활성 라디오를 칸마다 묶음 하나로 쪼개 `set_enabled(false)`를 걸고 `dimmed(...)` 감싸개로 흐리게 한다(`settings_dialog.cpp:141-156`). 요청 8이 반영되기 전까지 이 우회를 유지한다.

### f. 글자 둘레 색 번짐

- 공개 함수와 값은 있으나(`include/luil/ui/draw_primitives.h:78-87`, `src/ui/draw_primitives.cpp:48-57`) 플랫폼이 창을 만들 때(`src/win32/win32_window.cpp:411`)와 설정이 바뀔 때(`:1344`) OS 값으로 덮어쓴다. 앱이 정하는 정책 칸이 없다. 우회는 앱 4. → 요청 9.

### g. 더 찾은 것

- 기본 단추 채움: 앱 3(이미 있음).
- caption 가운데 요소: 앱 5(이미 있음).
- caption 보조 글·앱 단추 폭: 요청 1에 합쳤다.
- 요청 아님으로 본 것: 설정 대화상자의 좌측 메뉴·드롭다운·비밀번호 칸 구성은 시안과 구현의 범위 차이이고(`docs/design.md`의 S7 구현 범위), luil 요소의 한계가 아니다. 트리맵·범례·상세 카드 같은 앱 자체 요소의 차이도 luil 한계가 아니다.

### 이 문서가 확인하지 못한 것

- luil 제출 형식(이슈 템플릿·작업 지시문 양식)을 모른다. 대상이 정해지면 요청 덩어리의 머리를 그 양식에 맞춘다.
- 제안 API의 이름·기본값은 luil의 기존 규칙(`*_config` 구조체, 선택자는 `std::function<ui_color(const ui_color_palette&)>`, 0·빈 값이 기존 동작)을 따라 쓴 초안이다. luil 쪽 설계 문서가 다른 이름을 정하면 그것을 따른다.
- 위 판단 중 실행으로 확인한 것은 없다. 특히 앱 2·앱 3·앱 4는 코드를 읽은 뒤의 예상이라 적용하는 쪽이 화면으로 확인해야 한다.
