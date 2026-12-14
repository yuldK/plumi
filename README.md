# Workspace Cleaner

C++ 작업 영역에 쌓인 빌드 산출물을 찾아서 휴지통으로 정리하는 Windows 앱입니다. 작업 영역(또는 작업 영역이 여럿 든 폴더)을 열면 디스크를 훑어 CMake·Visual Studio 빌드 트리와 `.vs`, 의존성 내려받기 폴더 같은 산출물 후보를 규칙으로 판정하고, 크기 지도와 표로 보여 줍니다. 후보마다 등급(확실·후보·검토·보호)과 다시 만드는 비용을 붙이고, 사용자가 체크한 것만 휴지통으로 옮깁니다. 규칙과 예외는 앱 안에서 고칠 수 있습니다. UI는 [luil](https://github.com/yuldk/luil)(Skia + Win32, C++20)로 만들었고 판은 0.2.0입니다.

## 안전 원칙

- 지우지 않고 **휴지통으로만** 옮깁니다(고정 드라이브만). 휴지통에 넣지 못하는 항목(용량 초과 등)은 Windows가 영구 삭제할지 먼저 묻고, 그렇게 지운 항목은 결과에 따로 적습니다.
- 지우기 **직전에 다시 확인**합니다. 스캔한 뒤 경로가 바뀌었거나 표지가 사라졌거나 링크·`.git`이 생긴 항목은 건너뛰고 까닭을 결과에 적습니다.
- 손으로 쓴 파일이 들어 있을 것 같은 항목(수동 파일 의심)은 **일괄 체크로 새로 체크하지 않습니다.** 하나씩 직접 체크할 수 있고, 계획에 들면 확인 대화상자가 목록을 보이며 "목록을 확인했습니다"를 켜야 실행됩니다.
- 보호 항목(`.git`, 작업 영역 루트, 프로젝트 정의 파일 등)과 읽어 들인 사용자 예외로 지키는 곳은 어느 길로도 체크되지 않습니다. 범위를 바꾸거나 따로 열거나 다시 스캔하거나 규칙을 저장해도 마찬가지이고, 작업 영역 루트나 그것을 품은 폴더를 가리킨 예외는 범위를 풀 수 없습니다.
- 설정 파일이 있는데 읽지 못했거나 깨졌으면 그 실행에는 사용자 예외가 **없습니다.** 예외로 지키던 폴더를 손이나 일괄 체크로 고를 수 있으므로, 그 실행은 처음 체크를 모두 끄고(보호 항목은 그대로 지킵니다) 화면 맨 위에 경고 막대를 두며, 휴지통으로 옮기기 전에 확인 창의 경고를 읽고 "목록을 확인했습니다"를 켜야 합니다. 원본 설정 파일은 덮어쓰지 않습니다(읽지 못한 실행은 저장하지 않고, 깨진 파일은 `.bad`로 옮깁니다). 읽지 못한 경우는 막대의 [다시 읽기]로 사용자 규칙과 처음 체크를 되살릴 수 있습니다.
- 깨진 파일을 `.bad`로 옮기면 그 사실을 새 설정 파일에 표시해 두어(`unreviewed_bad_file`), **경고를 닫기 전까지는 다음 실행도 처음 체크를 끄고** 경고 막대("깨져서 옮긴 설정의 사용자 규칙·예외가 빠져 있을 수 있습니다…")와 삭제 확인의 경고·"목록을 확인했습니다"를 이어 갑니다. `.bad`에 남은 사용자 규칙·예외는 앱이 되살리지 않으므로, 그 파일을 보고(막대의 [설정 폴더 열기]) 필요한 것을 규칙·예외 관리에 다시 넣은 뒤 막대의 X → [경고 닫기]로 닫으면 처음 체크가 다시 켜집니다. 닫아도 `.bad`는 지우지 않습니다.
- 규칙을 저장하거나 설정을 다시 읽은 뒤 새 판정이 오기 전에는 휴지통으로 옮길 수 없습니다. 판정이 지금 규칙·예외보다 낡았을 때(스캔을 멈췄거나 판정이 오류로 끝났을 때 포함)도 같습니다. 옛 판정의 체크로, 새로 지켜진 폴더가 지워지지 않게 하기 위해서입니다. 스캔을 멈췄으면 멈춘 스캔이 끝나는 대로 다시 판정하고(화면은 그 스캔을 기다리지 않습니다), 판정이 오류로 끝났으면 다시 스캔(F5)하면 풀립니다.
- 알려진 한계: 위 표시는 설정 파일의 `unreviewed_bad_file` 키라, **이 키를 모르는 예전 빌드로 설정을 한 번이라도 저장하면 표시가 사라져** 그 뒤 실행은 경고 없이 처음 체크를 켜고 시작합니다. 거꾸로 경고를 닫은 뒤 설정 파일만 지우면 옆에 남은 `.bad` 때문에 다음 실행이 다시 경고합니다(`.bad`를 치우거나 경고를 다시 닫으면 됩니다). 또 파일 형식은 맞지만 읽을 수 없는 예외 항목(id가 없거나 모르는 종류)은 경고 없이 건너뜁니다.
- 설정 파일이 있으면 휴지통으로 옮길 때마다 계획과 결과를 설정 파일 옆 `logs\delete-YYYYMMDD.jsonl`에 남깁니다. 로그는 로컬에만 둡니다.

## 빌드와 테스트

필요한 것은 Windows 11 SDK(10.0.22621.0 이상), Visual Studio 2022 또는 2026(MSVC 19.40 이상), CMake 4.2 이상입니다. luil은 서브모듈이라 처음에 받아야 합니다.

```powershell
git submodule update --init --recursive

# 앱 (VS 2026 기준. VS 2022는 vs2022로 바꿉니다)
cmake --preset vs2026
cmake --build --preset vs2026-debug       # 또는 vs2026-release

# 테스트
cmake --preset vs2026-tests
cmake --build --preset vs2026-tests-debug
ctest --preset vs2026-tests-debug         # 또는 vs2026-tests-release
```

프리셋 이름은 `CMakePresets.json`이 정합니다.

| 종류 | 이름 |
| --- | --- |
| 구성(configure) | `vs2022`, `vs2026`, `vs2022-tests`, `vs2026-tests`, `vs2022-analysis`, `vs2026-analysis` |
| 빌드(build) | `vs2022-debug`, `vs2022-release`, `vs2026-debug`, `vs2026-release`, `vs2022-tests-debug`, `vs2022-tests-release`, `vs2026-tests-debug`, `vs2026-tests-release`, `vs2022-analysis`, `vs2026-analysis` |
| 테스트(test) | `vs2022-tests-debug`, `vs2022-tests-release`, `vs2026-tests-debug`, `vs2026-tests-release` |

결과물은 `build/<프리셋 이름>/` 아래에 생기고 앱은 `workspace-cleaner.exe`입니다. 소스 스타일(CRLF·UTF-8 무 BOM 등)은 `scripts\check_source_style.ps1`로 검사합니다.

## 실행

```text
workspace-cleaner.exe [<작업 영역 폴더>] [--folder] [--settings=<설정 파일>] [--theme=system|light|dark] [--position=x,y]
```

- `<작업 영역 폴더>`: 시작하면서 바로 엽니다. 없으면 시작 화면이 뜹니다.
- `--folder`: 그 폴더를 여러 작업 영역이 든 폴더로 엽니다(파일 ▸ 폴더 열기와 같습니다).
- `--settings=<설정 파일>`: 설정 파일 위치입니다. 없으면 환경 변수 `WSC_SETTINGS_PATH`, 그것도 없으면 `%LOCALAPPDATA%\workspace-cleaner\settings.json`입니다. 상대 경로(`--settings=s.json`)는 시작할 때의 작업 폴더를 기준으로 한 번 절대 경로로 정합니다.
- `--theme=system|light|dark`: 테마를 이번 실행에만 고정합니다(설정에 쓰지 않습니다).
- `--position=x,y`: 창 위치를 물리 픽셀로 정합니다. 저장해 둔 위치는 쓰지 않습니다.

## 문서

- [docs/spec.md](docs/spec.md): 제품 기능 명세(흐름, 화면 목록, 데이터 모델, 안전 원칙).
- [docs/design.md](docs/design.md): 화면 설계와 수치, v0.2 UX 체크 목록. 구현이 하나씩 지워 나갑니다.
- [docs/luil-requests.md](docs/luil-requests.md): luil에 보낼 요청 글(1부)과 luil이 받지 못해 앱이 우회한 곳의 기록(2부).
- [docs/design/](docs/design/): 시안 보드(`*.dc.html`)와 미리보기(`preview/*.png`). 손으로 고치지 않고 `docs/design/generator`의 스크립트를 고친 뒤 `python docs/design/generator/regen.py`로 다시 만듭니다(Microsoft Edge가 필요합니다).
- [docs/research.md](docs/research.md): 규칙과 휴지통 동작을 조사한 기록.
