# workspace-cleaner 제품 기능 명세

판: 초안 1 (2026-12-13). 근거와 출처는 [research.md](research.md)에 있다. 이 문서의 규칙 ID(CM-xx, VS-xx, OT-xx, PR-xx)는 research.md 3.4절을 가리킨다.
표기: **[결정]**은 조사 결과가 갈려서 이 문서가 고른 것이다. **[추측]**은 실측 전 판단이다.

---

## 1. 목표와 비목표

### 1.1 목표

1. C++ 작업 영역을 열어 **빌드 산출물을 찾아 안전하게 지운다.** 1차는 CMake 프로젝트, 이후 Visual Studio 2010+ vcxproj/sln(레거시 포함)으로 넓힌다.
2. **전체 크기와 산출물 크기를 한 화면에서 보인다.** 트리맵(면적 = 크기)과 산출물 목록을 연동한다.
3. 판정은 **기계적(규칙 기반)이 기본**이다. 모든 판정에 규칙 ID와 근거 문자열을 붙여 "왜 산출물인가"를 설명할 수 있어야 한다.
4. 이후 SpaceSniffer처럼 **어떤 폴더 아래의 모든 작업 영역**을 한 트리맵에 보이고, 작업 영역마다 산출물 비율을 보인다.
5. 선택적으로 Anthropic API 키나 설치된 Claude Code CLI로 **애매한 폴더에 대한 AI 보조 판정**을 받는다. AI는 제안만 하고 결정하지 않는다.

### 1.2 비목표

- 범용 디스크 정리기(임시 파일, 브라우저 캐시, 시스템 폴더)가 아니다.
- 드라이브 전체 MFT 스캔은 v0.1~v0.2 범위가 아니다.
- 빌드 시스템을 실행하지 않는다(`cmake --build --target clean` 위임은 이후 선택 기능).
- 사용자 빌드 트리에 쓰기를 하지 않는다(CMake File API query 파일 생성 포함). 읽기만 한다.
- git 상태를 바꾸지 않는다. worktree·서브모듈은 보여 주기만 하고 `git worktree remove` 같은 명령은 안내만 한다.
- 다른 프로세스를 종료하거나 파일 잠금을 강제로 풀지 않는다.
- macOS·Linux 지원(luil이 Windows 전용 생성기만 허용한다).

---

## 2. 용어

| 용어 | 뜻 |
|---|---|
| 작업 영역 | 사용자가 연 폴더. v0.1에서는 루트에 `CMakeLists.txt`가 있는 폴더 하나 |
| 소스 루트 | 빌드 트리의 `CMAKE_HOME_DIRECTORY`가 가리키는 폴더 |
| 빌드 트리 | CM-01 마커를 만족하는 폴더 |
| 후보 | 규칙이 산출물이라고 본 노드. 신뢰도와 재생성 비용을 가진다 |
| 신뢰도 | C 확실 / H 높음 / M 중간 / A AI 판정 필요 / P 보호 (research.md 3.3) |
| 재생성 비용 | R0 즉시 / R1 재빌드 / R2 재다운로드 / R3 재생성 불가 |
| 삭제 단위 | 실제로 휴지통에 보내는 경로. 후보 폴더 통째, 또는 분할된 하위들 |
| 경계 | 하위에 `.git`(파일·폴더)이 있어 상위를 통째로 지울 수 없는 곳(PR-02) |

---

## 3. 사용자 흐름

### 3.1 v0.1 기본 흐름

1. **열기**: 앱을 켜면 시작 화면(S0). "작업 영역 열기"를 누르면 폴더 선택 대화상자. 창에 폴더를 끌어 놓아도 된다.
2. **스캔**(S1): 병렬로 크기를 재고 진행률(항목 수, 바이트, 현재 경로)을 보인다. 언제든 취소할 수 있다. 끝나면 규칙 판정을 붙인다.
3. **둘러보기**(S2): 트리맵에서 산출물이 색으로 드러난다. hover하면 이름·크기·분류·근거가 툴팁으로, 클릭하면 선택(표와 상세가 따라감), 더블클릭하면 그 폴더로 확대, Backspace·위로 버튼·경로 막대로 상위 복귀.
4. **고르기**: 산출물 표에서 체크한다. C·H는 기본 체크, M·A는 기본 해제, P는 체크할 수 없다. 하단 요약 막대에 전체/산출물/선택 크기가 즉시 갱신된다.
5. **확인**(S3): "휴지통으로 이동"을 누르면 확인 대화상자가 삭제 계획(건수, 합계, 상위 항목, 경고)을 보인다. 기본 초점은 "취소"다.
6. **실행**(S4): 전용 스레드가 삭제 단위마다 휴지통으로 보낸다. 진행률과 취소(남은 단위 건너뛰기)를 보인다.
7. **결과**(S5): 이동한 용량과 건수, 실패 목록(원인), 영구 삭제로 바뀐 항목, 로그 위치를 보인다. 자동으로 다시 스캔해 화면을 갱신한다.

### 3.2 예외 흐름

- 루트에 `CMakeLists.txt`가 없다: 정보 막대로 "CMake 작업 영역이 아님"을 알리되 스캔은 한다(크기 지도는 쓸모 있다). 산출물 판정은 마커가 있는 빌드 트리만. **v0.2 폴더 열기(여러 작업 영역)**에서는 이 막대 대신, 작업 영역을 하나도 찾지 못했을 때만 주의 막대 "이 폴더 아래에서 작업 영역을 찾지 못했습니다." + [작업 영역으로 열기]를 낸다(3.4절).
- 접근 거부 폴더: 그 폴더만 "접근 불가"로 표시, 합계에 "일부 누락" 배지.
- 스캔 취소: 부분 결과를 버리고 시작 화면 또는 이전 결과로 돌아간다 [결정: v0.1은 부분 결과를 보이지 않는다].
- 삭제 직전 재검증 실패(경로가 바뀜, 마커가 사라짐, 재분석 지점이 생김): 그 단위는 건너뛰고 결과에 "건너뜀(재검증 실패) · <까닭>"으로 남긴다. **v0.2**: 다시 스캔하면 풀리는 까닭(이미 없음, 링크로 바뀜, 마커가 사라짐, .git이 생김, 폴더·파일 종류가 바뀜, 새 항목이 생김)이 하나라도 있으면 결과 카드에 "다시 스캔" 단추와 "건너뛴 N개는 다시 스캔하면 다시 고를 수 있습니다."를 보인다(6.5절 `delete_skip_reason`).
- **v0.2 폴더 열기 바로잡기**: "폴더 열기"(여러 작업 영역)로 고른 폴더가 그 자체로 작업 영역이면(작업 영역 찾기와 같은 판단 `is_workspace_root`: `.git`, `CMakeLists.txt`, `*.sln`·`*.slnx`) 작업 영역 하나로 판정한다. 그러지 않으면 그 폴더 안의 서브모듈(`third_party\luil` 등)이 바깥 작업 영역 없이 따로 열려, 그 안의 빌드 트리가 "다른 저장소 소속"으로 내려가지 않는다. 알림 "이 폴더는 작업 영역입니다 — 작업 영역 하나로 열었습니다"(8초)를 한 번 띄우고, 창 제목·최근 목록·다시 스캔은 실제로 쓴 방식(작업 영역)을 따른다.
- 고정 드라이브가 아니다(`GetDriveTypeW` ≠ `DRIVE_FIXED`): 휴지통이 없을 수 있으므로 v0.1은 삭제 버튼을 끄고 이유를 툴팁으로 보인다.

### 3.3 v0.2 규칙·예외·설정 흐름

- **산출물 조건·예외 폴더 관리**: 규칙 ▸ 규칙·예외 관리…(Ctrl+Shift+R), 메뉴 막대 줄의 규칙 단추, 규칙 ▸ 산출물 조건 추가…·예외 폴더 추가…, 기본 규칙 ▸ 규칙별로 켜고 끄기…, 설정의 "관리…", 빠른 지정의 "자세히 편집…"으로 연다. 모달 하나에 탭 셋(산출물 조건 · 예외 폴더 · 기본 규칙)이 있다.
  1. 편집은 **사본(draft)**에 한다. 닫으려 할 때 바뀐 것이 있으면 "바꾼 내용을 저장할까요?"로 묻는다. 즉시 적용으로 하지 않은 이유는 조건과 예외가 무엇이 체크되고 휴지통으로 가는지를 바꾸기 때문이다.
  2. 사본을 바꿀 때마다 **미리 보기**가 다시 센다(치고 150ms 뒤). 지금 연 곳의 스캔 결과에 사본을 적용해 새 후보, 짐작 판정을 대신하는 곳, 다른 규칙이 먼저인 곳, 보호되는 곳, 후보에서 빠지는 곳을 센다. 연 곳이 없으면 "작업 영역을 열면 맞는 곳을 미리 봅니다.", 스캔 중이면 "스캔이 끝나면 셉니다."를 보인다.
  3. "저장"은 사본 전체를 `saved_settings::user_rules`에 한 번에 쓰고 **다시 판정한다. 다시 스캔하지 않는다.** 후보가 새로 잡히면 알림 "규칙을 저장했습니다 — 후보 N곳이 새로 잡혔습니다" [되돌리기](6초)로 알리고, 되돌리면 저장 전 규칙으로 돌아간다. 패턴 오류가 있거나 바뀐 것이 없으면 "저장"은 꺼진다.
  4. 조건 목록의 순서는 우선순위다. 같은 곳에 여러 조건이 맞으면 위에 있는 켜진 조건 하나가 판정한다. 예외는 모두 보호(P)라 순서가 없다.
  5. 기본 규칙 탭은 끌 수 있는 14개를 `disabled_rules`로 켜고 끈다. 보호(P) 규칙 5개는 끌 수 없다. 끈 규칙이 잡던 곳은 "판정 없음"이 되고 산출물 조건이 대신 잡을 수 있다.
- **빠른 지정**: 표·크기 지도의 우클릭, 상세 카드, 규칙 메뉴에서 선택한 폴더를 바로 "산출물로 지정"(Ctrl+M, 같은 이름 모두)하거나 "예외로 지정"(Ctrl+E)한다. 작은 대화상자가 맞출 범위("이 폴더만" · "같은 이름 모두" · 직접 입력)와 맞는 곳 미리 보기를 보이고, "조건 만들기"·"예외로 지정"이 사본 없이 바로 저장하고 다시 판정한다. 알림 "조건 US-2를 만들었습니다 — N곳이 새로 잡혔습니다" / "예외로 지정했습니다 — <패턴>" [되돌리기]. 세부 설정이 필요하면 "자세히 편집…"이 대화상자를 닫고 관리 화면의 새 항목으로 이어 준다. 지정할 수 없는 곳(이미 확인한 기본 판정이 있거나 보호 중이거나 폴더가 아님)은 메뉴가 꺼지고 상세 카드 단추의 툴팁이 까닭을 쓴다.
- **설정은 바꾸면 바로 적용하고 저장한다.** 단추는 "닫기" 하나다. 판정의 두 스위치는 다시 판정하되 다시 스캔하지 않고, 손으로 바꾼 체크는 판정이 그대로인 곳에서 이어 간다. 저장하지 못하면 대화상자 위에 오류 막대와 [다시 시도], 그 밖에서는 알림 [재시도]를 보인다.

### 3.4 v0.2 여러 작업 영역·표·크기 지도 흐름

- **여러 작업 영역 화면**: 파일 ▸ 폴더 열기(여러 작업 영역)…(Ctrl+Shift+O)로 연다. `classification::workspaces`가 찾은 작업 영역(바로 아래에 `CMakeLists.txt`·`*.sln`·`*.slnx`·`.git`이 있는 폴더, 크기 내림차순, 종류 CMake·VS·저장소)이 왼쪽 사이드바의 행과 크기 지도의 첫 단계 칸이 된다. 어느 작업 영역에도 들지 않은 곳은 점선 칸이고 판정하지 않는다. 스캔이 끝나야 사이드바가 선다(스캐너가 스캔 도중 작업 영역을 알려 주지 않는다).
  1. **사이드바**: 폭 248(200~360), 보기 ▸ 작업 영역 목록(Ctrl+Shift+B)으로 접고 편다. 보임과 폭은 `saved_settings`(`sidebar_visible`·`sidebar_width`)에 저장한다. "전체" 행 + 작업 영역 행(종류·전체 크기·산출물 몫 막대·체크한 크기) + 아래 줄 "작업 영역 밖 N곳"(누르면 크기 지도에서 밖 칸만 또렷하게 한다). 찾기와 정렬(크기·이름·산출물 크기·체크한 크기·종류)은 목록만 바꾸고 실행하는 동안만 기억한다.
  2. **선택과 확대**: "전체"가 처음이다. 행이나 지도의 작업 영역 칸을 누르면 그 작업 영역을 고르고(표는 그 작업 영역의 후보만, 상세 카드는 작업 영역 요약, 표 머리에 칩 "<이름> ×"), 두 번 누르기·Enter·"여기로 확대"는 확대다. 칩이나 "전체"는 거르기·선택·확대를 모두 푼다. 작업 영역 밖 노드를 고르면 거르기를 푼다. 확대로 들어간 작업 영역을 표와 사이드바가 따른다.
  3. **표와 요약**: "전체"일 때 표는 작업 영역 묶음 행(접기, 세 상태 체크) 아래에 후보 행이 선 트리다. 요약 막대에 작업 영역 수가 붙는다.
  4. **규칙의 "이 작업 영역"**: 고른 대상이 속한 작업 영역 → 확대한 작업 영역 → 사이드바로 고른 작업 영역 순이다. 대상이 작업 영역 밖이거나 "전체"를 보고 있으면 묶지 않는다(연 폴더는 작업 영역이 아니다). 예외 폴더 추가는 폴더를 먼저 골라 작업 영역 안의 것(작업 영역 루트 자신과 작업 영역을 품은 폴더 포함)만 받는다.
  5. 작업 영역을 하나도 찾지 못하면 주의 막대 "이 폴더 아래에서 작업 영역을 찾지 못했습니다." + [작업 영역으로 열기]를 낸다. 영역 사이 초점은 F6 / Shift+F6이다(사이드바 → 크기 지도 → 상세 카드 → 표 → 요약 막대).
- **다중 선택과 일괄 체크**: 표는 Ctrl·Shift 누르기, Shift+↑↓, Ctrl+A로 여러 행을 고른다. Space·체크 상자·우클릭 "N개 항목 체크"는 고른 행 모두에 같은 값을 주고 경로 복사는 줄을 바꿔 잇는다. 표 머리의 세 상태 체크 상자는 보이는 후보 기준이다. 묶음 체크 상자, 묶음 행의 Space, 사이드바로 고른 작업 영역의 분류별 체크도 같은 일괄 체크다. **새로 만든 길을 포함해 모든 일괄 체크는 `apply_bulk_check` 하나를 거쳐** 수동 파일 의심 행을 새로 체크하지 않고(해제는 한다) 건너뛴 수를 알린다(5.1.1). [되돌리기]는 그 뒤 손으로 바꾼 행의 값을 덮지 않고, 새 변경이 생기면 앞선 되돌리기 단추를 거두며, 다른 작업 영역을 열거나 닫으면 체크는 되살리지 않는다. 표 머리글 우클릭으로 열(크기·등급·비용·규칙)을 숨기고 경계를 끌어 폭을 바꾸며, 숨김과 폭은 `saved_settings::table_columns`에 저장한다.
- **경로 막대와 기록**: 뒤로·앞으로(Alt+←/→)·위로 단추, 경로 조각(누르면 그 폴더로, 우클릭 "경로 복사"·"탐색기에서 보기"), 조각 뒤 꺾쇠(그 폴더의 하위 폴더를 크기 큰 순 20개까지 + "N개 더…"), 접힌 앞 조각의 "…"가 있다. 확대 자리는 50개까지 쌓고 새로 확대하면 앞으로 기록을 지운다. 확대해 들어가면 경로 뒤에 "지금 폴더 크기 · 전체의 N%"를 보인다. 깊이에는 제한이 없다.
- **크기 지도 상호작용**: 누르기 = 선택, 두 번 누르기 = 확대, Ctrl+누르기·가운데 누르기 = 선택과 확대를 바꾸지 않고 그 칸의 체크만 뒤집기(체크할 수 없는 칸은 아무 일도 없다), 휠 = 한 칸에 한 단계씩 확대·복귀, 범례 칩 = 그 분류만 강조(Ctrl+누르기로 묶음), 분할 손잡이 = 패널 폭(320~640, 두 번 누르기 420).

---

## 4. 화면 구성 (시안이 따를 목록)

시안은 아래 **상태별 화면**을 모두 그린다. 창 기본 크기 1280×800 논리 px, 최소 960×600. 테마는 다크 기본, 라이트도 같은 배치로 성립해야 한다. 글꼴은 맑은 고딕 → Segoe UI 순.

### 4.0 공통 틀

```text
┌ caption ───────────────────────────────────────────────────────────────┐
│ [아이콘] workspace-cleaner — <작업 영역 이름>   [열기][다시 스캔][설정]  _ □ X │
├ 탐색 막대 ─────────────────────────────────────────────────────────────┤
│ [↑] 경로 막대: cyella > build > vs2026        범례: ■확실 ■후보 ■검토 ■의존성 ■보호 ■기타 │
├──────────────────────────────────────────┬┬────────────────────────────┤
│                                          ││ 상세 카드                   │
│              트리맵                        ││  경로·크기·파일 수·분류      │
│                                          ││  신뢰도·재생성 비용·근거      │
│                                          │├────────────────────────────┤
│                                          ││ 산출물 표                   │
│                                          ││ [v] 이름 | 크기 | 신뢰도 | 비용│
│                                          ││   (트리 열, 삼상 체크)        │
├──────────────────────────────────────────┴┴────────────────────────────┤
│ 요약 막대: 전체 4.2 GB · 산출물 3.1 GB (74%) · 선택 2.9 GB (12개)   [휴지통으로 이동] │
└────────────────────────────────────────────────────────────────────────┘
```

- **caption**: `caption_element` + `caption_config::app_buttons`(codicon `icon_folder_opened` 열기, `icon_refresh` 다시 스캔, `icon_settings_gear` 설정). 아이콘 버튼에는 툴팁 필수.
- **탐색 막대**: 위로 버튼(글리프는 `mapping.json`에서 확인해 고른다 [추측: `arrow_up` 계열], 루트에서는 비활성) + `breadcrumb_element` + 범례(색 칩 + 이름 + 해당 합계 크기).
- **트리맵**: 가로 남는 공간 전부(flexible). 오른쪽 패널과 사이에 `split_handle_element`(6px). 오른쪽 패널 기본 폭 420, 범위 320~640.
- **오른쪽 패널**: 위 상세 카드(내용 높이), 아래 산출물 표(나머지).
- **요약 막대**: 높이 40. 왼쪽 숫자들, 오른쪽 위험 버튼 "휴지통으로 이동"(선택이 0이면 비활성).

### 4.1 화면 목록

| ID | 상태 | 요소 |
|---|---|---|
| S0 | 시작(빈 상태) | 가운데 카드: 앱 이름, 한 줄 설명("C++ 빌드 산출물을 찾아 정리합니다"), 큰 버튼 "작업 영역 열기", 보조 문구 "폴더를 창에 끌어 놓아도 됩니다", 최근 연 작업 영역 목록(최대 5개, v0.1은 마지막 1개만이어도 된다). caption의 다시 스캔은 비활성 |
| S1 | 스캔 중 | 트리맵 자리에 진행 카드: `progress_element`는 총량을 모르므로 쓰지 않고 `spinner_element` + "파일 12,345개 · 폴더 1,203개 · 3.2 GB", 현재 경로(가운데 생략), 경과 시간, "취소" 버튼. 오른쪽 패널은 비어 있음. 작업 표시줄 진행 표시는 `ui_frame::taskbar`로 낸다(불확정 상태 지원 여부는 [추측], 없으면 생략) |
| S2 | 메인 | 4.0 공통 틀 전부. 아래 4.2~4.4의 세부 |
| S2-h | 메인 + hover | 트리맵 칸 hover 강조(테두리 2px + 밝기), 툴팁 "이름 · 크기 · 분류 · 규칙 ID". 같은 노드가 표에서도 hover 색 |
| S2-m | 메인 + 우클릭 메뉴 | 칸·표 행 공통 메뉴: 탐색기에서 보기, 경로 복사, 여기로 확대, 선택/선택 해제, (비활성) AI에게 판정 요청 |
| S3 | 삭제 확인 | 모달 메시지 상자(`make_message_box`, severity warning). 제목 "휴지통으로 이동", 본문: "12개 항목, 2.9 GB를 휴지통으로 옮깁니다." + 상위 5개 경로와 크기 + 경고 절(R2 재다운로드 항목, 고아 빌드 트리, VS가 열려 있을 수 있는 `.vs`) + "휴지통 용량을 넘는 항목은 영구 삭제될 수 있습니다"(셸이 따로 묻는지는 실측 전이다 [추측], 8.3-11). 버튼: "휴지통으로 이동"(destructive), "취소"(기본). **v0.2**: 계획에 수동 파일 의심 판정이 있으면 제목 아래 경고 묶음("손으로 쓴 파일이 의심되는 항목 N개 — 소스가 들어 있을 수 있습니다" + "<경로> — <이름>, …" 3행까지)과 "목록을 확인했습니다" 체크가 서고, 그 체크를 켜야 "휴지통으로 이동"이 켜진다(5.1.1). 표의 행 수는 창 최소 크기에서도 단추가 보이게 1~5행으로 줄인다 |
| S4 | 삭제 중 | 요약 막대 자리 또는 모달 카드: `progress_element`(완료 단위 / 전체 단위), 현재 경로, "남은 항목 취소". 트리맵·표는 비활성(회색 덮개) |
| S5 | 결과 | 정보 막대(success 또는 warning) + 결과 카드: "2.7 GB를 휴지통으로 옮겼습니다 (11/12)". 실패 표(경로, 원인: 잠김·권한·재검증 실패, 잠근 프로세스 이름 힌트), "영구 삭제로 처리됨" 항목, "휴지통을 비우기 전까지 디스크 공간은 확보되지 않습니다" 안내, "로그 열기" 링크 버튼. 닫으면 재스캔된 S2. **v0.2**: 건너뛴 행은 "건너뜀(재검증 실패) · <까닭>"으로 까닭을 보이고, 다시 스캔하면 풀리는 까닭이 있으면 "건너뛴 N개는 다시 스캔하면 다시 고를 수 있습니다." 줄과 "다시 스캔" 단추(닫기 왼쪽)가 선다 |
| S6 | 오류·주의 | 탐색 막대 아래 `info_bar_element`: CMake 작업 영역 아님(info), 일부 폴더 접근 불가(warning), 고정 드라이브 아님(warning), 스캔 실패(error) |
| S7 | 설정 | 모달 또는 전체 패널. 묶음: (1) 표시: 테마(시스템/라이트/다크), 크기 단위(논리/할당, v0.1은 할당 고정·비활성 표시), (2) 판정: "중간(M) 항목도 기본 선택"(꺼짐), "재다운로드(R2) 항목 기본 선택"(꺼짐), (3) **AI 보조(v0.1은 자리만)**: 사용 안 함 / Anthropic API 키 / Claude Code CLI 라디오(뒤 둘은 비활성 + "다음 판에서 지원" 배지), API 키 입력칸(`secret`, 비활성), 모델 선택(비활성), 전송 내용 고지 문구, (4) 정보: 판번, 로그 폴더 열기, 제3자 고지 |
| S7 (v0.2) | 설정 | 모달 800×720, 단추는 "닫기" 하나이고 바꾸면 바로 적용·저장한다. 범주 여섯: 일반(삭제 뒤 다시 스캔, 최근 목록 비우기, 설정 파일 위치) · 표시(테마, 크기 기준, 보호 행 숨기기) · 판정(검토(M)·다시 받기(R2) 처음 체크) · 규칙·예외(개수 요약과 "관리…") · AI 보조(꺼진 자리) · 정보(판, 로그 폴더 열기, 제3자 고지). 시안 `SettingsV2.dc.html`, 수치는 design.md |
| S10 | 규칙·예외 관리 | 모달 1080×652. 탭 셋, 목록 │ 편집 폼 │ 미리 보기 3열, 기본 규칙 표, 우선순위 줄. 3.3절의 흐름. 시안 `Rules`·`RulesExclusions`·`RulesBuiltin` |
| S11 | 빠른 지정 | 모달 폭 468. "산출물로 지정"과 "예외로 지정" 둘. 시안 `QuickRule.dc.html` |
| S8 | (v0.2) 여러 작업 영역 | 폴더 열기(여러 작업 영역)로 연 화면. 왼쪽 사이드바(작업 영역 목록: 이름, 종류, 전체 크기, 산출물 막대, 체크한 크기, 찾기·정렬, "작업 영역 밖 N곳"), 작업 영역 칸이 첫 단계인 크기 지도, 작업 영역 묶음 행이 있는 산출물 표, 작업 영역 요약 상세 카드. 3.4절. 시안 `WorkspacesV2.dc.html`, 수치는 design.md |

### 4.2 트리맵

- **배치**: squarified(research.md 7.1), 크기 내림차순, 동률은 이름순. 현재 확대 노드를 루트로 하여 단계 수 제한 없이 중첩해 그리고, 폴더 칸은 안쪽 내용 칸이 폭 28·높이 20·넓이 1,600(논리 px)을 모두 넘을 때만 안을 그린다(v0.2). 확대는 `.git`과 산출물 안쪽까지 몇 단계든 들어간다. 폴더 칸은 위쪽 헤더 띠(높이 18, 이름 + 크기)를 두고 그 안에 자식을 배치한다. 칸 사이 여백 2px(중첩 깊이를 보이는 장치). **v0.2 지금 동작**: 개관(확대 루트가 그 산출물 밖)에서 `.git`(PR-01)은 통째로 한 칸이고 산출물(보호가 아닌 판정) 안은 한 단계만 연다(시안 `MainV2`는 여러 단계를 그려 정본 결정을 기다린다 — design.md 크기 지도 절). 그 노드로, 또는 그 안으로 확대해 들어가면 닫지 않고 크기 기준으로 끝까지 연다. 보호 판정(서브모듈 경계) 안은 개관에서도 펼친다. 폴더 열기의 작업 영역 밖은 가장 바깥 칸 하나로 닫는다.
- **색**: 노드의 최종 분류(6.4절)로 정한다. 칸 크기에 따라 라벨은 "이름 + 크기"(넓음) → "이름"(중간) → 없음(작음, 툴팁만).
- **작은 칸**: 4×4 px 미만은 요소로 만들지 않고 "기타 N개" 칸으로 묶는다. **v0.2**: 이름 라벨은 폭 48·높이 15 이상일 때, "+N" 라벨은 폭 24 이상일 때만 그리고 보조 기술에도 같은 문턱부터 공개한다. 범례로 한 분류만 강조하면 강조 밖 칸은 채움과 테의 알파만 35%로 낮춘다.
- **음영**: v0.1은 평면 색 + 1px 어두운 테두리. cushion 음영은 v0.2.
- **형태 단서**: 색만으로 구분하지 않는다. 후보(H)는 실선 테두리 강조, 검토(M/A)는 사선 무늬, 보호(P)는 자물쇠 글리프(칸이 충분히 클 때).
- **상호작용**: hover 강조 + 툴팁, 클릭 선택(표·상세 동기화), 더블클릭 확대(파일 칸이면 부모로), 오른쪽 클릭 메뉴, Backspace 상위, 키보드 위=부모 / 아래=첫 자식 / 좌우=형제. **v0.2**: Ctrl+클릭·가운데 클릭은 그 칸의 체크만 뒤집고, 휠은 한 단계씩 확대·복귀하며, 경로 막대·뒤로·앞으로·범례 칩이 함께 쓰인다(3.4절). 키보드 초점은 선택 칸에 초점 테로 보인다.
- **선택 표시**: 선택된 칸은 굵은 강조색 테두리. 체크된 칸은 작은 체크 표시(칸이 클 때).

### 4.3 상세 카드

- 이름(큰 글씨), 전체 경로(앞 생략, 복사 버튼), 할당 크기 / 논리 크기, 파일 수 · 폴더 수, 마지막 수정 시각(하위 최신 mtime).
- 분류 배지 + 신뢰도 배지(C/H/M/A/P) + 재생성 비용 배지(R0~R3, R2는 경고 색).
- **근거 목록**: 규칙 ID와 근거 문자열들. 예: `CM-01 CMakeCache.txt + CMakeFiles/`, `CMAKE_HOME_DIRECTORY = S:/Lusain/cyella`, `생성기 Visual Studio 18 2026`.
- 경계·차단 정보: "하위에 git 저장소 3개(wt-mac, wt-merge, wt-nodes) — 통째 삭제 불가".

### 4.4 산출물 표

- `table_element`, 트리 열 = 이름, 삼상 체크 열 = 이름.
- 열: 이름(트리), 크기(오른쪽 정렬 + 작은 막대), 신뢰도, 비용, 분류, 규칙. 기본 정렬은 크기 내림차순.
- 행: 1단계 = 후보(빌드 트리, `.vs`, VS 출력 폴더 등), 펼치면 하위 상위 N개(기본 20개, 크기순) 폴더. 하위 행은 정보용이며 체크는 상위 후보 단위로만 한다 [결정: v0.1은 부분 선택 없음]. 단, 경계 때문에 분할된 후보는 분할된 단위들을 하위 행으로 두고 각각 체크한다.
- P 행은 표에 보이되(회색, 자물쇠) 체크할 수 없다. 기본 필터 "P 숨기기" 토글은 v0.2에서 구현했다.
- 표의 행 선택과 트리맵 선택은 같은 상태를 쓴다.
- **v0.2**: 다중 선택(Ctrl·Shift·Ctrl+A), 세 상태 머리 체크 상자, 열 보이기·폭, 분류 거르기·보호 행 숨기기 단추, 작업 영역 묶음 행(3.4절). 같은 상태를 쓰는 것은 표의 "커서 행"이고 여러 행을 고르면 상세 카드는 "N개 선택" 요약이 된다.

---

## 5. 기능 목록 (단계별)

### 5.1 v0.1 초벌 (이번 구현 범위)

하루 안에 자율 구현해 띄울 수 있는 크기로 잡았다. **필수**는 이번 초벌에서 반드시 동작해야 하는 것(계산된 작업 지시의 범위), **여유**는 필수가 끝난 뒤 시간이 남으면 넣고 아니면 v0.2로 넘기는 것이다.

| # | 우선 | 기능 | 세부 |
|---|---|---|---|
| F1 | 필수 | 작업 영역 열기 | 폴더 선택 대화상자(`file_dialog_kind::folder`). 루트 `CMakeLists.txt` 확인. (여유: 창에 폴더 끌어 놓기) |
| F2 | 필수 | 병렬 스캔 | `FindFirstFileExW(FindExInfoBasic, FIND_FIRST_EX_LARGE_FETCH)` + 디렉터리 작업 큐 스레드 풀(`clamp(hw, 2, 8)`), `\\?\` 경로, 재분석 지점 비추적, 클라우드 속성 항목은 할당 0, 취소(`std::stop_token`) |
| F3 | 필수 | 진행률 | 원자 카운터 스냅숏을 `next_tick`/`tick`(100ms)으로 화면에 반영. 메시지를 쏟지 않는다 |
| F4 | 필수 | 크기 | 논리 크기 + 클러스터 반올림 할당 크기(압축·스파스만 `GetCompressedFileSizeW`). 표시는 할당 크기. 하드링크 중복 제거 안 함 |
| F5 | 필수 | 규칙 판정 | 아래 5.1.1의 규칙 집합. 모든 판정에 규칙 ID·근거 |
| F6 | 필수 | 트리맵 | 4.2절. squarified, 중첩, 분류 색, hover·툴팁, 클릭 선택, 더블클릭 확대, 상위로(버튼·Backspace), 경로 막대. (여유: 사선 무늬·자물쇠 글리프 같은 형태 단서, 화살표 키 이동) |
| F7 | 필수 | 산출물 표 | 4.4절. 체크 열, 크기 정렬, 트리맵과 선택 동기화. (여유: 트리 열로 하위 펼치기) |
| F8 | 필수 | 요약 막대 | 전체 / 산출물(C+H+M+A 합계와 비율) / 선택 크기와 개수 |
| F9 | 필수 | 휴지통 삭제 | 확인 대화상자(S3) → 전용 STA 스레드에서 `IFileOperation` + `FOFX_RECYCLEONDELETE`, 삭제 단위별 실행, 직전 재검증, `PostDeleteItem`으로 영구 삭제 전환 감지, 결과 요약(S5), 완료 후 재스캔 |
| F10 | 필수 | AI 자리 | `artifact_advisor` 인터페이스와 `null_advisor` 구현, 설정 화면(S7)의 비활성 자리 |
| F11 | 여유 | 상세 카드 | 4.3절. 필수 단계에서는 선택 노드의 경로·크기·규칙 ID·근거를 툴팁과 요약 막대로 대신한다 |
| F12 | 여유 | 삭제 진행·취소 | S4 진행률과 "남은 항목 취소". 필수 단계에서는 모달 스피너로 대신한다 |
| F13 | 여유 | 로그 | JSONL 로그(설정 파일 폴더 아래 `logs\delete-YYYYMMDD.jsonl`, 날짜는 UTC) |
| F14 | 여유 | 우클릭 메뉴 | 탐색기에서 보기(`reveal_in_file_manager`), 경로 복사, 확대, 선택 토글 |
| F15 | 여유 | 설정 저장 | 테마, M/R2 기본 선택 여부. `%LOCALAPPDATA%\workspace-cleaner\settings.json`(`replace_file_atomically`). 최근 연 작업 영역 |
| F16 | 여유 | 단위 테스트·fixture | 5.1.2의 6번. fixture 생성 스크립트는 삭제 검증(5.1.2의 5번)에 필요하므로 F9와 함께 만든다 |

#### 5.1.1 v0.1 규칙 집합

| 규칙 | v0.1 처리 |
|---|---|
| CM-01 | C. 디렉터리 전수 검사(이름 무관). `CMakeCache.txt`를 읽어 `CMAKE_HOME_DIRECTORY`, `CMAKE_CACHEFILE_DIR`, `CMAKE_GENERATOR`, `CMAKE_INSTALL_PREFIX`, `FETCHCONTENT_BASE_DIR`, `VCPKG_INSTALLED_DIR`를 근거로 남긴다 |
| CM-02 | H(고아) |
| CM-03 | M(복사·이동) |
| CM-04 | 인소스 빌드 감지만. 폴더는 P, 경고 정보 막대 "인소스 빌드는 v0.2에서 파일 단위로 정리" |
| CM-06 | 컨테이너. 자체 등급 없음. 마커가 없는 하위는 A(기본 해제) |
| CM-11, CM-12 | 빌드 트리 안 `_deps`, `vcpkg_installed`를 R2로 표시(트리 등급은 유지, 확인 대화상자에 경고) |
| CM-13, 15, 16, 17 | 빌드 트리에 포함(별도 처리 없음) |
| VS-01/03 | 작업 영역 루트(및 빌드 트리가 아닌 하위)의 `.vs/`. VS-02 파일(`tasks.vs.json`, `launch.vs.json`, `.suo`)이 없으면 H, 있으면 M. 근거에 "VS가 열려 있으면 잠겨 실패할 수 있음" |
| VS-07/08(대표 디렉터리) | 빌드 트리 밖의 `x64\Debug`, `x64\Release`, `Win32\...`, `ARM64\...`, 루트·프로젝트 폴더의 `Debug`, `Release`. **VS-09 마커**(`*.tlog` 폴더 또는 `*.lastbuildstate`)가 있으면 H, 없으면 M(기본 해제). vcxproj 파싱은 v0.2 |
| VS-04 | 레거시 `ipch/` 폴더만 H. 낱개 파일 규칙(`*.sdf` 등)은 v0.2 |
| OT-09 | `__pycache__/`만 H(R0). `node_modules`, `.venv`는 v0.2 |
| PR-01, 02, 05, 06, 07, 08 | 적용. 8장. P는 그 노드를 **삭제 단위로 쓰지 못하게** 할 뿐, 하위 노드의 판정을 막지 않는다 |
| 다른 저장소 소속 빌드 트리 | CM-01을 만족해도 PR-02 경계(worktree·서브모듈) 안에 있거나 `CMAKE_HOME_DIRECTORY`가 열린 루트 하위가 아니면 H로 낮추고 **기본 해제**한다. 근거에 "다른 저장소 소속(<경계 이름>)" [결정] |
| PR-03, 04(git 추적·미추적) | **v0.2**. v0.1은 git을 실행하지 않는다. 대신 아래 대체 규칙을 둔다 |

**v0.1에서 git 검사가 없는 대신 지키는 것**
- C는 CM-01 마커로만 준다. 생성기가 만든 빌드 트리가 git에 추적되는 일은 드물다 [추측].
- 이름만 맞는 후보(마커 없는 VS 출력 폴더, CM-06 하위)는 M·A로 두고 기본 해제한다.
- 후보 안에서 `.git`(파일·폴더)을 만나면 PR-02로 통째 삭제를 막고 분할한다.
- 후보 최상위에 `CMakeLists.txt`, `*.sln`, `*.slnx`, `*.vcxproj`(빌드 트리 밖), `.cpp`/`.h`/`.md`/`.ps1`/`.py` 같은 손으로 쓴 파일이 보이면 근거에 "수동 파일 의심"을 붙이고 한 단계 강등한다(빌드 트리 C는 유지하되 해당 파일 목록을 상세 카드에 보인다).
- **v0.2**: 산출물 조건(US-*)과 설치 위치(CM-07) 후보는 최상위만이 아니라 아래 전체를 본다. 깊은 곳에서 찾으면 근거가 "수동 파일 의심(하위): <상대 경로>"이고, `.vscode`·`.idea`·`.claude` 같은 사람이 관리하는 설정 폴더를 품으면 "사람이 관리하는 설정 폴더(<이름>)"다.
- **v0.2**: 수동 파일 의심이 붙어 강등된 후보는 "검토(M) 항목도 처음부터 체크"를 켜도 처음에는 체크하지 않는다.
- **v0.2 수동 파일 의심 표시**: 판정에 구조화한 표시(`verdict::handwritten_suspect`, 찾은 이름 `handwritten_names` 최대 5개)를 단다. 표시는 의심이 서고, 사용자 조건이거나 다른 저장소 강등 전 등급이 C가 아닐 때만 붙는다 — 마커로 확인한 빌드 트리(CM-01·CM-05)는 안에 `.cpp`가 있어도 표시하지 않는다(생성 소스가 흔하다). PR-07로 보호로 바뀐 판정은 표시를 지운다.
- **v0.2 일괄 체크**: "모두 체크"·"체크 반전"·"<분류> 모두 체크"는 표시된 행을 **새로 체크하지 않는다**(해제는 한다). 건너뛴 행이 있으면 "손으로 쓴 파일이 의심되는 항목 N개는 체크하지 않았습니다 — 한 행씩 확인하고 체크하세요"를 알린다. 한 행씩 체크하는 것(체크 칸, 선택 행 체크, 노드 메뉴)은 그대로 된다. 분류 메뉴의 "모두 체크됨"은 표시되지 않은 행만 센다. 다시 스캔으로 체크를 들고 갈 때도 새로 표시가 선 행의 체크는 되살리지 않는다. 같은 규칙이 표 머리 체크 상자, 여러 행 선택, 묶음 체크, 사이드바로 고른 작업 영역의 분류별 체크에도 선다(3.4절). [되돌리기]는 그 뒤 손으로 바꾼 행을 덮지 않는다.
- **v0.2 확인 대화상자의 의심 묶음**: 계획에 표시된 판정이 있으면 대화상자 위쪽에 경고 묶음 "손으로 쓴 파일이 의심되는 항목 N개 — 소스가 들어 있을 수 있습니다"와 행("<경로> — <이름>, <이름>, <이름> …", 3행까지, 나머지는 "외 N개")을 보이고, "목록을 확인했습니다" 체크를 켜야 "휴지통으로 이동"이 켜진다. 실행 요청이 와도 이 체크가 꺼져 있으면 driver가 무시한다.
- **v0.2**: 프로젝트 정의 파일(`CMakeLists.txt`, `*.sln`, `vcpkg.json`, `*.user` 같은 것)과 설정 폴더 안의 파일은 산출물 조건이 맞아도 후보로 만들지 않는다.
- **v0.2**: 산출물 조건이 흡수한 빌드 트리가 가리키는 소스 루트는 후보 밖에 있어도 PR-07로 지킨다. 범위를 둔 예외는 그 작업 영역을 품은 상위 폴더나 그 안의 하위 폴더를 열어도 지킨다.
- **v0.2 삭제 직전 재검증**: 모든 항목은 스캔 때의 종류(폴더·파일)를 계획에 싣고, 삭제 직전에 종류가 바뀌었으면 건너뛴다. 바로 아래 이름 대조(`verify_children`, 스캔 때 없던 이름이 보이면 "다시 스캔하세요"로 건너뜀)는 **산출물 조건(US-\*)과 짐작 판정(CM-06 이름만 맞은 build·out, CM-07 설치 위치)** 에만 한다(`needs_child_check`). 이름 규칙(`.vs`·`x64\Debug`·`__pycache__`)은 IDE·빌드가 늘 새 파일을 쓰는 자리라 대조하면 거의 늘 건너뛰었다(실측: 스캔 뒤 `new.txt` 하나로 VS-03·VS-07이 모두 건너뜀). 계획은 보호(P) 노드를 품은 단위와 예외·`.git`·링크 아래의 단위를 마지막으로 한 번 더 거른다.

#### 5.1.2 v0.1 완료 기준

1. `cmake --preset`(VS 18 2026 x64)으로 구성·빌드되고 앱이 뜬다.
2. `S:\Lusain\cyella`를 열면 `build\vs2026`이 C(R1)로, `third_party\luil` 서브모듈이 경계로 보인다. **스캔·판정만 하고 지우지 않는다.**
3. `S:\Lusain\luil`을 열면 `build\video-vs`가 C, `build\wt-*`가 경계(P), 그 안의 `build\vs2026-tests`가 H(기본 해제, 다른 저장소 소속), `build\video-benchmark` 등이 A(기본 해제)로 보인다. **지우지 않는다.**
4. `S:\Lusain\ahc-audio-manager`의 정션(`app\media` 등)이 링크 노드로 표시되고 크기에 들어가지 않는다.
5. 삭제는 스크립트로 만든 **fixture 작업 영역**(scratchpad 아래, CMake 빌드 트리 + `.vs` + `x64\Debug` + 중첩 `.git` + 정션 + 읽기 전용 파일 포함)에서만 검증한다. 실제 저장소에 대한 삭제 실행은 사용자가 직접 한다.
6. 단위 테스트(WSC_BUILD_TESTS): `CMakeCache.txt` 파서, 경로 정규화, squarified 배치(면적 보존·겹침 없음), 분류기(가짜 파일 시스템으로 CM-01~04, PR-02, PR-05).

### 5.2 v0.2

- **영구 삭제 모드**: `FileDispositionInfoEx`(DELETE | POSIX | IGNORE_READONLY) 직접 재귀, 폴백, 별도 확인.
- **git 연동**: PR-03(추적 파일), PR-04(미추적 강등), `check-ignore -v`의 `.gitignore:줄`을 근거로 표시. 서브모듈·worktree는 각자 저장소에서. `GIT_OPTIONAL_LOCKS=0`.
- **인소스 빌드 파일 단위 정리**(CM-04), **설치 산출물**(CM-07~10), 프리셋 후보(CM-05).
- **열거 교체**: `FileIdExtdDirectoryInfo` 일괄 조회로 실제 `AllocationSize`, `(볼륨, FILE_ID_128)` 하드링크 중복 제거, "실제 해제량" 표시.
- **cushion 음영**, 색 기준 전환(분류 / 수정 시각 / 크기), 논리·할당 크기 전환.
- **필터·검색**: 이름·경로 검색, 크기·나이 조건(SpaceSniffer 문법 단순화), P 숨기기.
- **잠금 힌트**: Restart Manager로 잠근 프로세스 이름, "실패 항목만 재시도".
- **휴지통 용량 사전 경고**(실측 결과에 따라), 스캔 중 부분 결과 표시.
- 결과 JSON/CSV 내보내기, 정리 전후 비교(재스캔 차이).
- **산출물 조건·예외 폴더 관리**(구현): 사본 편집 → 미리 보기 → 저장 즉시 다시 판정(다시 스캔 없음), 조건 순서가 우선순위, 기본 규칙 켜고 끄기(`disabled_rules`). 3.3절.
- **빠른 지정**(구현): 폴더 하나를 산출물 조건 또는 예외로 바로 지정하고 되돌린다. 3.3절.
- **설정 v0.2**(구현): 바꾸면 바로 적용·저장, 판정 스위치는 다시 스캔하지 않고 다시 판정한다. 3.3절.
- **수동 파일 의심**(구현): 일괄 체크가 새로 체크하지 않고, 확인 대화상자가 목록과 "목록을 확인했습니다"를 요구한다. 8.3의 12.
- **여러 작업 영역 화면**(구현): 사이드바·작업 영역 칸·묶음 표·작업 영역 요약 카드. 3.4절.
- **표 다중 선택과 일괄 체크**(구현): Ctrl·Shift·Ctrl+A, 여러 행 체크·복사, 머리 세 상태 체크 상자, 열 보이기·폭 저장, 예외 폴더 추가의 폴더 고르기. 3.4절.
- **경로 막대·크기 지도 상호작용**(구현): 뒤로·앞으로·위로, 하위 폴더 꺾쇠 메뉴, 조각 우클릭, 확대 요약, 범례 칩 강조, Ctrl·가운데 클릭 체크, 휠 확대, 분할 손잡이 두 번 누르기. 3.4절.
- **아직 없음**: 단축키 표·판정 방식·정보 대화상자(도움말 메뉴 세 항목은 꺼져 있다), 스캔 중 사이드바가 찾은 순서대로 늘어나는 것(스캐너가 작업 영역 발견을 알려야 한다), 사이드바 행 툴팁, 마우스 X1·X2(뒤로·앞으로)(luil이 받지 않는다), 시작 화면의 "판정 방식 보기"(대화상자가 없다), 드라이브 남은 공간 표시.
- `node_modules`, `.venv`, Qt(OT-01), clangd/ccls 캐시(OT-03/04), CPack(OT-07), 레거시 IntelliSense 낱개 파일(VS-04).

### 5.3 v0.3 이후

- **Visual Studio 레거시(vcxproj/sln)**: `.sln`·`.slnx` 파싱(VS-15), 구성·플랫폼 쌍, 조건부 PropertyGroup의 `OutDir`/`IntDir`, `Directory.Build.props`(MSBuild 15+), `<Import>` 매크로 전개(VS-10), 기본 경로(VS-07/08, `ShortProjectName` 규칙), 공유 IntDir 감지, VS-11~14 확장자 규칙, 선택적 `msbuild -pp`. VS2010~2015 툴링 차이는 실측 후 반영.
- **다중 작업 영역 트리맵(S8)**: v0.2에서 구현했다(5.2절). 이후로 남은 것은 중복 의존성 캐시 묶음(같은 Skia prep 두 벌 등)과 색 태그다.
- **AI 보조**: 7.5절 인터페이스의 두 구현(Messages API, Claude Code CLI), 전송 미리보기·동의, 비용 추정, `luil::store_secret` 키 보관.
- **빠른 스캔**: 관리자 권한 MFT/USN(선택), 스캔 캐시, USN 증분 갱신.
- **부분 정리**: 오래된 구성만(N일), `ninja -t cleandead`·`cmake --build --target clean` 위임(Ninja·Makefile 한정 표시).
- **전역 캐시 패널**: ccache, vcpkg(`buildtrees`, `packages`, `downloads`, `%LOCALAPPDATA%\vcpkg\archives`), Conan.
- **규칙 파일**: 사용자·프로젝트별 규칙(JSON), 제외 목록, 최근 수정 보호(`--keep-days` 상당), 예약 정리·CLI 모드.
- Unreal(`*.uproject`, `Saved`·`Build` 과잉 삭제 주의), Meson, Qt Creator.

---

## 6. 산출물 규칙 엔진 데이터 모델

### 6.1 열거형

```cpp
namespace wsc
{
    enum class confidence : std::uint8_t { certain, high, medium, needs_ai, protected_ };   // C H M A P
    enum class regen_cost : std::uint8_t { r0_instant, r1_rebuild, r2_redownload, r3_irreplaceable };
    enum class artifact_category : std::uint8_t
    {
        build_tree,        // CM-01~03
        intermediate,      // VS IntDir
        final_output,      // VS OutDir
        install_output,    // CM-07~08
        ide_cache,         // .vs, ipch, clangd
        dependency_cache,  // _deps, vcpkg_installed, *-prep
        generated_source,  // AUTOGEN, moc
        test_output,       // Testing/
        package,           // CPack
        user_settings,     // PR-06
        source,            // 소스·프로젝트 정의
        container,         // CM-06 (자체 등급 없음)
        boundary,          // PR-02 중첩 저장소·worktree
        link,              // PR-05 재분석 지점
        unknown,
    };
    enum class rule_scope : std::uint8_t { directory, file, container, marker_only };
    enum class delete_unit_kind : std::uint8_t { whole, split, file_only, none };
}
```

### 6.2 규칙 정의 (정적 카탈로그)

```cpp
struct artifact_rule
{
    std::u8string_view id;              // "CM-01"
    std::u8string_view name;            // "CMake 빌드 트리"
    artifact_category category;
    confidence base_confidence;         // 조건이 모두 맞을 때의 등급
    regen_cost cost;
    rule_scope scope;
    std::u8string_view summary;         // UI 툴팁·상세 카드용 한 줄
    std::u8string_view source_url;      // research.md 근거
};
```

- 카탈로그는 v0.1에서 코드 안 `constexpr` 배열이다. v0.3에서 JSON 규칙 파일로 확장할 수 있게 **판정 로직(함수)과 메타데이터(표)를 분리**한다.
- 규칙 함수 시그니처: `std::optional<rule_match> (const scan_node&, const probe_context&)`. `probe_context`는 마커 파일 읽기(`CMakeCache.txt`)를 추상화한 포트다.

### 6.3 스캔 트리

```cpp
using node_index = std::uint32_t;          // 노드는 벡터에 평탄하게, 부모·자식은 인덱스
struct scan_node
{
    node_index parent;
    std::u8string name;                    // 이름만. 전체 경로는 부모를 따라 조립
    std::uint64_t logical_bytes;           // 하위 합계(폴더) 또는 자기 크기(파일)
    std::uint64_t allocated_bytes;
    std::uint32_t file_count, dir_count;   // 하위 합계
    std::int64_t newest_write_time;        // 하위 최신 mtime (FILETIME)
    std::uint32_t attributes;
    std::uint16_t flags;                   // is_dir, reparse, cloud, access_denied, has_git_marker, partial
    std::uint32_t first_child, child_count; // 크기 내림차순으로 정렬된 자식 구간
};
struct scan_result
{
    std::wstring root_path;                // \\?\ 정규화
    std::vector<scan_node> nodes;
    std::uint64_t cluster_size;
    std::uint32_t error_count;
    std::vector<verdict> verdicts;         // 분류 결과 (6.4)
};
```

- 결과는 `std::shared_ptr<const scan_result>`로 logic 스레드에 넘기고 이후 읽기 전용이다. 체크·선택·확대 같은 화면 상태는 driver가 따로 들고 노드 인덱스로 가리킨다.
- 노드 키(트리맵 칸 id, 표 행 key)는 루트 기준 상대 경로 문자열이다. 재스캔 후에도 hover·선택이 유지된다.

### 6.4 판정 결과

```cpp
struct verdict
{
    node_index node;
    std::u8string_view rule_id;            // 최종 결정 규칙
    artifact_category category;
    confidence grade;                      // 보호 강등 반영 후 최종 등급
    regen_cost cost;                       // 하위에 R2가 있으면 최대값과 별도 표시
    bool contains_redownload;              // _deps, vcpkg_installed 포함
    std::vector<std::u8string> evidence;   // "CMAKE_HOME_DIRECTORY = S:/...", "CMakeFiles/ 있음"
    delete_unit_kind unit;
    std::vector<node_index> split_units;   // unit == split일 때 실제 삭제 단위
    std::vector<node_index> blockers;      // 경계(.git), 재분석 지점, 수동 파일
    bool default_checked;                  // C·H → true (설정에 따라 M, R2 조정)
    bool handwritten_suspect;              // v0.2: 수동 파일 의심 표시(일괄 체크가 새로 체크하지 않는다)
    std::vector<std::u8string> handwritten_names; // v0.2: 찾은 손으로 쓴 파일·설정 폴더(최대 5개)
    std::u8string yielded_rule_id;         // v0.2: 사용자 조건에 자리를 내준 짐작 규칙(CM-06·CM-07) 번호, 없으면 빈 값
    enum class origin : std::uint8_t { rule, ai_suggestion } source;
};
```

- **최종 등급 = min(규칙 등급, 보호 강등)**. P가 항상 이긴다. AI 제안은 `origin::ai_suggestion`이고 C가 될 수 없으며 `default_checked`는 항상 false다.
- **화면 분류(색)**: 확실(C), 후보(H), 검토(M·A), 의존성(R2를 포함한 C·H), 보호·경계·링크(P), 기타(판정 없음). 소스 폴더는 "기타"에 포함한다.
- **v0.2 작업 영역 목록**: `classification::workspaces`(`discovered_workspace`: 노드, 종류 `workspace_kind`(cmake · visual_studio · repository), `has_git`)는 폴더 열기(`open_mode::folder_of_workspaces`)에서 찾은 작업 영역이며 할당 크기 내림차순이다. 작업 영역 방식에서는 비어 있다. 사이드바·작업 영역 칸·묶음 표가 이 목록과 `presentation/workspace_groups`가 만드는 개관(작업 영역별 전체·산출물·체크·후보)을 쓴다.
- **v0.2 공개 함수**(`domain/classifier.h`): `is_workspace_root`·`effective_open_mode`(폴더 열기 바로잡기), `user_rule_matches`·`user_exclusion_matches`(조건·예외 하나가 맞는 노드를 분류기와 같은 범위·순서로 찾는다), `group_rule_preview`(맞은 노드를 새 후보·짐작 대신·다른 규칙이 먼저·후보 안쪽·판정 없음으로 묶는다). 모두 입력만 읽는 순수 함수라 어느 스레드에서 불러도 된다. `classify`도 입력을 바꾸지 않으므로 여러 스레드가 같은 `scan_result`를 함께 넘겨도 된다(파일 읽기 콜백은 부른 스레드에서 돈다).
- **v0.2 값 비교**: `user_artifact_rule`·`user_exclusion`·`user_rule_set`·`classify_options`는 기본 `operator==`를 둔다. driver는 스캔을 시작할 때의 옵션과 지금 옵션을 값으로 견주어 다시 판정할지 정한다(판 번호를 세던 것을 대신한다).

### 6.5 삭제 계획

```cpp
struct delete_item
{
    std::wstring path;                     // \\?\ 정규화 절대 경로
    node_index node;
    std::uint64_t allocated_bytes;
    std::u8string_view rule_id;
    std::wstring expected_marker;          // 재검증용 (CMakeCache.txt 경로 등, 없으면 빈 값)
};
struct delete_plan { std::u8string run_id; std::vector<delete_item> items; std::uint64_t total_bytes; };
enum class delete_outcome : std::uint8_t { recycled, permanent_fallback, failed, skipped_revalidation, cancelled };
// v0.2: 재검증에서 건너뛴 까닭. 로그에는 ASCII 이름("missing", "new_child" …)으로 쓴다.
enum class delete_skip_reason : std::uint8_t { none, missing, reparse_point, outside_workspace, marker_missing, git_appeared, kind_changed, new_child, other };
struct delete_report_item { delete_item item; delete_outcome outcome; std::int32_t hresult; std::uint32_t win32_error; std::u8string hint;
                            delete_skip_reason skip_reason; std::wstring skip_detail; };   // detail: 새 항목 이름 등
// rescan_resolves(reason): missing·reparse_point·marker_missing·git_appeared·kind_changed·new_child면 참(다시 스캔하면 다시 고를 수 있다).
// domain에는 Win32 형을 두지 않는다. HRESULT·DWORD 값은 정수로 담는다.
```

---

## 7. 앱 내부 구조

### 7.1 계층과 디렉터리

현재 골격(namespace `wsc`, 단일 정적 라이브러리 `wsc_lib`, 실행 파일 `workspace-cleaner`)을 따른다. 계층은 **domain → application → infrastructure → presentation → platform** 방향으로만 의존하고, target이 아니라 디렉터리로 지킨다.

| 계층 | 디렉터리 | 내용 | 의존 |
|---|---|---|---|
| domain | `src/domain/` | `scan_node`·`scan_result`, `artifact_rule` 카탈로그, `classifier`(순수 함수, `probe_context` 포트 사용), `cmake_cache_parser`(문자열 → 키·값), `path_key`(정규화·대소문자 무시 비교), `treemap_layout`(squarified, 순수), `delete_plan` 작성, `format_size` | 표준 라이브러리만. Win32·luil 없음 |
| application | `src/application/` | 포트 인터페이스(`directory_enumerator`, `marker_reader`, `recycle_bin`, `artifact_advisor`, `settings_store`, `delete_log`), `scan_job`(열거 → 집계 → 분류 묶음), `delete_job`(재검증 → 실행 → 보고), 진행 스냅숏 | domain |
| infrastructure | `src/infrastructure/win32/` | `win32_directory_enumerator`(FindFirstFileExW + 스레드 풀), `win32_marker_reader`, `shell_recycle_bin`(IFileOperation, STA 스레드), `jsonl_delete_log`, `json_settings_store`, `null_advisor`; v0.2 `posix_permanent_deleter`, `restart_manager_lock_probe`; 이후 `messages_api_advisor`, `claude_cli_advisor` | application, Win32, luil 플랫폼 서비스 |
| presentation | `src/presentation/` | `cleaner_app`(driver·policy·delegate), intent 정의, 화면 상태(`view_state`: 확대 노드, 선택, 체크, 표 펼침·스크롤, 패널 폭), 뷰 빌더(`welcome_view`, `scan_view`, `main_view`, `confirm_dialog`, `result_view`, `settings_view`), v0.2 `commands`(명령 표와 꺼지는 조건), `rules_editor`(사본 편집 상태, 패턴 검사, 미리 보기 계산), `rules_preview_controller`(미리 보기 워커), `quick_rule`(빠른 지정 상태·미리 보기 글), `workspace_groups`(작업 영역 개관·고르기·"이 작업 영역" 정하기), 뷰 `rules_dialog`·`quick_rule_dialog`·`settings_dialog`·`detail_card`·`artifact_table`·`node_menu`·`menu_bar_row`·`toasts`·`workspace_sidebar`, 커스텀 요소 `treemap_element`·`treemap_tile`, 분류 색표 | application, luil UI |
| platform | `src/platform/win32/` | `main.cpp`(DPI, `com_sta_scope`, 글꼴, `run_application_window`), 리소스(manifest `PerMonitorV2`·`longPathAware`, 아이콘 105) | 전부 |
| tests | `tests/` | domain 단위 테스트, fixture 생성 스크립트 | domain, application |

### 7.2 스레드 모델

| 스레드 | 하는 일 | 상태 소유 |
|---|---|---|
| UI (luil) | 창, 그리기 | 없음 |
| input (luil) | `interaction_policy`: 휠(`route_wheel`), 초점(`route_reveal`), 메뉴, (v0.2) 텍스트 입력 | 없음 |
| logic (luil) | `logic_driver::handle`·`tick`: 모든 앱 상태 변경, frame 조립, 트리맵 배치 캐시 | **앱 상태 전부** |
| 스캔 풀(N개) | 열거·집계, 끝나면 한 스레드가 분류까지. `set_background_priority(true)` | 작업 지역 데이터만 |
| 삭제 스레드(1개) | `CoInitializeEx(COINIT_APARTMENTTHREADED)` 후 `IFileOperation` | 계획 사본만 |
| 미리 보기 워커(1개, v0.2) | 규칙·예외 관리와 빠른 지정의 "맞는 곳" 세기(`rules_preview_controller`). "가장 최근 요청" 한 칸만 두고 시작하지 않은 앞 요청은 갈아 끼운다(사본은 친 뒤 150ms가 지나야 요청한다). 늦게 온 결과는 번호(generation)로 버린다. 스레드는 처음 요청할 때 띄운다 | 요청에 실린 입력 사본만 |

- 진행률: 워커는 원자 카운터와 mutex로 보호한 "현재 경로"만 갱신한다. driver의 `next_tick()`이 작업 중에만 `now + 100ms`를 돌려주고 `tick`에서 스냅숏을 상태로 옮긴다.
- 완료·실패·삭제 결과: relay 큐(mutex + vector, 깨우는 메시지는 한 번만 `post_app_message_ticketed`)로 logic에 넘긴다. inbox가 차면 메시지가 조용히 버려지므로 결과를 메시지 하나하나로 쏟지 않는다.
- 취소: `std::stop_source`. `cancel()`·`stop_workers()`에서 요청하고 join한다. 종료 예산(3초) 안에 끝나도록 열거 루프는 항목마다 stop을 확인한다.
- 예외는 오류 전달에 쓰지 않는다. 워커 오류는 결과 구조체의 오류 코드로 나른다.

### 7.3 스캐너

- 입력: 루트 경로, 스레드 수, stop token. 출력: `scan_result`.
- 디렉터리 작업 큐 + `pending` 카운터. 워커별로 노드를 모은 뒤 끝에서 하나의 평탄 벡터로 합치고 하위 합계를 롤업한다.
- 재분석 지점은 노드로 기록만(`link`), 하위로 내려가지 않고 크기 0. 클라우드 속성(`RECALL_ON_DATA_ACCESS`, `RECALL_ON_OPEN`, `OFFLINE`)은 할당 0 + `cloud` 플래그.
- 접근 거부는 `access_denied` 플래그 + `error_count`.
- `.git` 파일·폴더를 만나면 부모 노드에 `has_git_marker`를 세운다(`.git` 폴더 안으로는 크기만 재고 분류 대상에서 뺀다).
- 마커 파일 이름(`CMakeCache.txt`, `CMakeFiles`, `*.tlog`, `*.lastbuildstate`, `tasks.vs.json` 등)은 열거 중 플래그로 기록해 두어 분류기가 파일 시스템을 다시 훑지 않게 한다.

### 7.4 규칙 엔진(분류기)

1. 마커 노드 수집: `CMakeCache.txt`가 있는 디렉터리 전부 → `marker_reader`로 캐시 파싱 → CM-01~04 판정.
2. 빌드 트리 내부 검사: `.git` 경계(PR-02), 재분석 지점, 수동 파일 의심 → `delete_unit_kind`와 `split_units` 결정. `_deps`·`vcpkg_installed` → `contains_redownload`.
3. 빌드 트리가 아닌 영역에 이름 규칙 적용: `.vs`(VS-01/03), VS 출력 폴더(VS-07/08 + VS-09 마커), `ipch`, `__pycache__`, 컨테이너(CM-06) 하위 A.
4. 보호 규칙으로 최종 덮어쓰기(PR-01, 02, 05, 06, 07, 08). 중첩 후보는 가장 바깥 후보만 남긴다(안쪽은 근거로 흡수).
5. `default_checked` 결정(설정 반영).

분류기는 domain의 순수 함수로, 가짜 `probe_context`로 테스트한다.

### 7.5 AI 어댑터 인터페이스 (v0.1은 인터페이스와 `null_advisor`만)

```cpp
struct ai_candidate_summary
{
    std::u8string id;                          // 요청 안에서만 쓰는 불투명 id
    std::u8string relative_path;               // 루트 기준 상대 경로 (절대 경로·사용자명 금지)
    std::uint64_t bytes;
    std::uint32_t file_count, dir_count;
    std::uint32_t age_days;
    std::vector<std::u8string> child_names;    // 최대 40, 잘리면 truncated = true
    bool truncated;
    std::vector<std::pair<std::u8string, std::uint64_t>> extension_histogram;  // 상위 10
    std::vector<std::u8string> present_markers; // 이름만 (내용 금지)
    std::u8string_view rule_id;
    confidence rule_grade;
};
struct ai_item_verdict
{
    std::u8string id;
    enum class kind : std::uint8_t { artifact, source, dependency, unknown } verdict;
    float confidence;                          // 0~1, 클라이언트가 범위 검증
    std::u8string reason;
    std::vector<std::u8string> evidence;       // 입력에 있던 이름만 허용
};
struct ai_request_estimate { std::uint32_t items; std::uint32_t input_tokens; double usd_upper_bound; };
// C++20이므로 std::expected(C++23)를 쓰지 않는다.
struct ai_result
{
    bool ok;
    std::vector<ai_item_verdict> items;        // ok일 때
    std::u8string error;                       // 실패일 때 ("AI 판정 실패" 표시에 쓰는 사유)
};

class artifact_advisor
{
public:
    virtual ~artifact_advisor() = default;
    virtual std::u8string_view name() const = 0;          // "사용 안 함", "Anthropic API", "Claude Code CLI"
    virtual bool available() const = 0;                    // 키 존재, CLI 탐지 등
    virtual ai_request_estimate estimate(std::span<const ai_candidate_summary>) const = 0;
    // 워커 스레드에서 비동기 실행. 결과는 콜백 하나로(성공이면 items, 실패면 오류 문자열). 취소 가능.
    virtual void request(std::vector<ai_candidate_summary> batch, std::stop_token stop,
        std::function<void(ai_result)> done) = 0;
};
```

- 결과 적용 규칙: 응답의 id가 요청에 없으면 버린다. 기계적 거부권(소스 마커·소스 확장자 다수)이 있으면 무시한다. 적용해도 `origin::ai_suggestion`, 등급은 H/M/P 중 하나, 기본 해제.
- 이후 구현: `messages_api_advisor`(luil `net::http_client`, `claude-haiku-5-5` 기본, 실패 시 `claude-sonnet-5-5`, 키는 `luil::store_secret`), `claude_cli_advisor`(`CreateProcessW` + 파이프, 빈 임시 작업 디렉터리, `--tools "" --disallowedTools "mcp__*" --no-session-persistence --max-budget-usd`, Job Object 타임아웃). 상세는 research.md 8장.

### 7.6 삭제기

- **v0.1 `shell_recycle_bin`**: 전용 STA 스레드. 단위마다 `IFileOperation`(플래그 `FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT`), sink의 `PostDeleteItem`에서 `hrDelete`와 `psiNewlyCreated`(NULL이면 `permanent_fallback`)를 기록. 실패해도 다음 단위로 진행.
  - [결정] `FOF_NOERRORUI`는 v0.1에서 넣지 않는다. 휴지통 용량 초과 시 셸이 직접 묻게 해서 사용자가 영구 삭제를 고르게 한다. 실측(8.3절) 후 v0.2에서 다시 정한다.
- **직전 재검증**(`delete_job`): 경로 존재, 재분석 지점 아님, `GetFinalPathNameByHandleW`로 얻은 실제 경로가 작업 영역 루트 하위, `expected_marker` 존재(빌드 트리면 `CMakeCache.txt`), 하위에 새 `.git`이 생기지 않았음(1단계 확인).
- **v0.2 건너뛴 까닭**: 재검증 실패마다 `delete_skip_reason`을 단다. 경로 형식·루트 자신·`.git` 성분·속성·열기·프로필·드라이브 같은 실패는 `other`, 작업 영역 밖은 `outside_workspace`(다시 스캔해도 풀리지 않는다), 최종 경로가 계획과 다르면 `reparse_point`다. 결과 줄(`event: result`)의 항목마다 `"reason"`(건너뛰지 않았으면 빈 문자열)을, 값이 있으면 `"detail"`을 쓴다. `parse_delete_log_line`은 이 키가 없는 옛 줄도 읽는다 — `event`가 없으면 `result`, 까닭이 없는 건너뜀은 `other`, 모르는 이름도 `other`다.
- **v0.2 `posix_permanent_deleter`**: research.md 6.4의 직접 재귀 + `FileDispositionInfoEx`.

### 7.7 트리맵 레이아웃과 요소

- `treemap_layout`(domain): 입력은 확대 노드, 목표 사각형(논리 px), 안을 그릴 최소 내용 칸(28×20·넓이 1,600), 최소 칸 크기(4px), 헤더 높이(18), 여백(2), 닫을 폴더(`keep_closed`). 단계 수 제한은 없다(v0.2). 출력은 `{ node_index, rect, depth, is_group_other }` 배열. 같은 입력이면 같은 출력.
- **v0.2 크기 기준**: `treemap_options::measure`(`allocated` 기본, `logical`)로 칸 크기를 고른다. `logical`이면 자식 구간을 논리 크기로 안정 정렬해 배치한다. 예전에 driver가 논리 크기로 갈아 끼운 `scan_result` 사본을 만들던 우회를 대신한다(같은 배치임을 테스트로 확인).
- 캐시 키: (scan_result 판, 확대 노드, 사각형 크기, 배율, 크기 기준). 이 중 하나가 바뀔 때만 다시 계산한다. `make_frame`은 캐시만 읽는다.
- `treemap_element`(presentation): 컨테이너 요소. 칸마다 `treemap_tile` 자식(id = `{ kind_tile, 상대 경로 키 }`)을 만들고 툴팁·커서·클릭·더블클릭·우클릭 action을 단다. 접근성은 컨테이너 `list`, 칸 `list_item`.
- 칸 수 상한(1,500)을 넘으면 넓은 칸부터 예산을 주고, 남은 가장 작은 칸부터 그 폴더의 "+N" 칸으로 덜어낸다. 덜어낸 칸의 크기는 "+N" 칸이 그대로 차지한다(v0.2, Release 실측 550칸 짓기 2ms 안팎). "+N" 글은 칸 폭 24 이상일 때만 쓴다. 작업 영역 칸(`treemap_cell::role`이 workspace)은 채우지 않고 1px 테와 머리 띠를 두고, 작업 영역 밖 칸(outside)은 점선 테에 안을 그리지 않는다.
- 색은 팔레트 역할에서 고른다 [추측: 시안에서 확정]. 확실 = `error_accent` 계열, 후보 = `warning_accent`, 검토 = `warning_accent` 낮은 채도 + 사선, 의존성 = `syntax_type` 계열, 보호 = `secondary_foreground` 회색, 기타 = `surface_background`보다 약간 밝은 중립. 고대비 테마에서는 OS 색으로 접히므로 형태 단서가 필수다.

---

## 8. 안전 원칙

### 8.1 판정

1. **'확실'은 CMake 마커로만**(CM-01). 이름, `.gitignore`, 프리셋, AI는 등급을 C로 올리지 못한다.
2. **보호가 항상 이긴다.** 최종 등급 = min(규칙 등급, 보호 강등).
3. **이름만 맞으면 기본 해제**(M·A). 마커 없는 `build/`는 컨테이너일 뿐이다(`luil/build` 반례).
4. **경로 비교는 정규화 + 대소문자 무시.**
5. **확장자 규칙은 확인된 빌드 트리 안에서만**(v0.2 이후 적용 시).

### 8.2 탐색과 크기

1. 재분석 지점(정션, 심볼릭 링크, 마운트 지점, 그 밖의 태그)은 **따라가지 않고, 크기에 넣지 않고, 대상을 지우지 않는다**(`ahc-audio-manager\app\*` → `D:\` 반례).
2. 클라우드 플레이스홀더는 재분석 태그가 숨겨질 수 있으므로 속성(`RECALL_*`, `OFFLINE`)으로도 거르고, 내용을 읽지 않는다.
3. 사용자 빌드 트리와 저장소에 아무것도 쓰지 않는다. git은 v0.2에서 읽기 명령만, `GIT_OPTIONAL_LOCKS=0`.

### 8.3 삭제

1. **휴지통이 기본**이다 [결정]. v0.1은 휴지통만 지원한다. 영구 삭제는 v0.2에서 별도 확인과 함께.
2. **계획 → 확인 → 실행**을 건너뛰지 않는다. 확인 대화상자의 기본 버튼은 "취소"이고, 파괴 버튼은 Enter 대상이 아니다.
3. **절대 대상이 아닌 것**: 드라이브 루트, 사용자 프로필 루트, 작업 영역 루트와 그 조상, 각 빌드 트리의 `CMAKE_HOME_DIRECTORY`, `.git`과 그 안, 프로젝트 정의 파일, 사용자 설정 파일(PR-06).
4. **중첩 저장소가 든 후보는 통째로 지우지 않는다**(PR-02). 분할해 저장소 바깥만 단위로 만든다. worktree는 `git worktree remove` 안내만.
5. **재분석 지점이 든 후보는 v0.1에서 통째 휴지통 이동을 하지 않는다.** 셸이 정션을 어떻게 옮기는지 실측 전이므로, 링크를 피해 분할하거나(분할이 가능하면) 그 후보를 "삭제 불가 — 링크 포함"으로 둔다 [결정].
6. **직전 재검증**에 실패한 단위는 건너뛰고 까닭(`delete_skip_reason`)을 결과 카드와 로그에 남긴다.
7. **R2(재다운로드)** 항목은 기본 해제를 권하고 확인 대화상자에 따로 적는다.
8. **고정 드라이브가 아니면** v0.1은 삭제를 막는다.
9. **잠긴 파일**은 건너뛰고 보고한다. 프로세스를 종료하거나 핸들을 강제로 닫지 않는다.
10. **모든 실행을 로그로 남긴다**(JSONL, 로컬 전용, 외부·AI로 보내지 않음). 실행 직전에 계획 한 줄(`"event": "plan"`, 항목별 경로·크기·규칙), 끝난 뒤 결과 한 줄(`"event": "result"`, 항목별 결과·HRESULT)을 쓰고, 줄마다 바로 디스크에 내린다. 앱이 도중에 죽어도 무엇을 지우려 했는지가 남는다.
11. **첫 실제 삭제 전에 실측할 것**(research.md 6.5): 휴지통 용량 초과 시 `IFileOperation` 거동, 휴지통으로 보내는 폴더 안의 정션 처리, `SHCreateItemFromParsingName`의 긴 경로(`\\?\`) 지원, `PostDeleteItem`의 영구 삭제 감지. v0.1 검증은 fixture에서만 한다.
12. **수동 파일 의심 표시가 붙은 후보는 일괄 명령으로 새로 체크하지 않는다**(v0.2). 계획에 들면 확인 대화상자가 목록을 보이고 "목록을 확인했습니다"를 켜야 실행할 수 있다. 새 일괄 체크 길(표 머리 체크 상자, 여러 행 선택의 체크 상자·Space·우클릭, 묶음 체크 상자와 묶음 행의 Space, 작업 영역 단위 분류별 체크)도 모두 `apply_bulk_check` 하나를 거친다.

### 8.4 AI

1. 옵트인이다. 기본은 "사용 안 함".
2. 파일 내용·절대 경로·사용자명·환경 변수·키를 보내지 않는다. 처음 한 번 전송 페이로드 미리보기와 비용 추정을 보이고 동의를 받는다.
3. 이름은 신뢰할 수 없는 입력으로 다룬다(지침과 데이터 분리, JSON 이스케이프, id·enum 출력).
4. AI 결과는 제안 배지일 뿐 자동 선택·자동 삭제로 이어지지 않는다. 기계적 거부권이 우선한다.
5. CLI 경로는 스캔 대상 작업 영역을 작업 디렉터리로 쓰지 않는다(프로젝트 훅·MCP 실행 방지).
6. API 키는 자격 증명 관리자(`luil::store_secret`)에만, 설정 파일·로그·URL에는 쓰지 않는다.

---

## 9. 열린 질문

| 질문 | 정할 때 |
|---|---|
| 트리맵 범주 색 최종값(다크·라이트·고대비) | 시안 |
| 오른쪽 패널을 표 중심으로 둘지, 상세 카드를 접을 수 있게 할지 | 시안 |
| 휴지통 용량 초과 처리(사전 경고 / 셸 프롬프트 / 영구 전환 자동) | 8.3-11 실측 후 |
| 칸 수 상한과 "기타" 접기 기준 | v0.1 구현 중 실측 |
| 구독 로그인으로 `claude -p`를 외부 앱이 부르는 것의 약관 허용 여부 | AI 보조 착수 전 |
| VS2010~2015 툴셋의 OutDir/IntDir 기본값이 v180과 같은지 | VS 레거시 착수 전 |
| `.gitmodules`의 luil URL(GitHub)과 로컬 main(e79c480)이 갈라진 문제를 어떻게 고정할지 | 저장소 정리 시 |
