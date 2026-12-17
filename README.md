<h1 align="center">
  <img src="assets/plumi.svg" alt="" width="21%" align="middle">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/plumi-title-dark.svg">
    <img src="assets/plumi-title.svg" alt="Plumi" width="42%" align="middle">
  </picture>
</h1>

<p align="center">Windows용 디스크 공간 정리 도구</p>

<p align="center">
  <a href="README.en.md">English</a> ·
  <a href="docs/wiki/Home.md">사용 설명서</a> ·
  <a href="#빌드-및-실행">빌드 및 실행</a>
</p>

Plumi의 크기 지도에서 공간을 많이 차지하는 폴더를 찾아보세요. 임시 파일, 브라우저 캐시, 빌드 산출물이 정리 후보에 오른 이유를 확인하고 원하는 항목만 휴지통으로 옮길 수 있습니다.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/wiki/images/ko/main-dark.png">
  <img src="docs/wiki/images/ko/main.png" alt="Plumi에서 Atlas 폴더를 스캔한 결과와 크기 지도, 정리 후보 목록">
</picture>

## 어디부터 정리할까요?

| 하려는 일 | 시작 화면에서 선택 | 확인할 내용 |
| --- | --- | --- |
| 임시 파일이나 브라우저 캐시 비우기 | [빠른 정리](docs/wiki/Quick-Cleanup-KO.md) | 자동으로 찾은 임시 폴더 또는 브라우저 프로필 한 곳 |
| 큰 파일이 있는 폴더 찾기 | [폴더 열기](docs/wiki/Getting-Started-KO.md) · `Ctrl+O` | 파일과 폴더의 크기, 정리 후보와 보호 항목 |
| 여러 프로젝트 비교하기 | [여러 작업 영역 찾기](docs/wiki/Getting-Started-KO.md#여러-프로젝트-비교하기) · `Ctrl+Shift+O` | 상위 폴더 안의 프로젝트별 크기와 정리 가능한 용량 |
| 특정 폴더 보관하기 | [규칙 → 규칙·예외 관리](docs/wiki/Rules-KO.md) · `Ctrl+Shift+R` | 예외를 적용할 경로와 후보 목록의 변화 |

**빠른 정리**는 사용자·Windows 임시 폴더에서 마지막 수정 후 7일 이상 지난 `.tmp`, `.temp`, `.log`, `.dmp` 파일을 찾습니다. Chrome, Edge, Brave, Firefox는 기본 위치에 있는 프로필별 캐시 데이터 폴더를 찾습니다. 쿠키, 방문 기록, 저장된 비밀번호는 대상에서 제외합니다. 브라우저를 먼저 닫아 주세요.

**일반 스캔**에는 30개 기본 규칙이 있습니다. CMake, Visual Studio, Node.js, Python, Rust, JVM, .NET 프로젝트와 일반 임시 파일 및 캐시를 지원합니다. [도구별 판정 기준](docs/wiki/Rules-KO.md)에서 직접 체크해야 하는 항목과 다시 내려받아야 하는 항목을 확인하세요.

## 정리하기 전에

1. **체크된 항목**과 합계를 살펴보세요. 일반 스캔에서는 일부 후보가 처음부터 체크됩니다. 빠른 정리와 관리자 모드에서는 직접 체크합니다.
2. **휴지통으로 이동**을 눌러 전체 목록을 확인하세요. 검색이나 필터로 가려진 체크도 포함됩니다. 빌드와 동기화를 멈추고 보관할 항목은 체크를 해제하세요.
3. 확인을 마치면 Plumi가 각 항목을 다시 검사하고 Windows에 휴지통 이동을 요청합니다. **휴지통 용량을 초과하면 영구 삭제될 수 있습니다.** Windows의 경고와 이동 결과를 확인하세요.

[설정과 문제 해결](docs/wiki/Settings-KO.md)에서 관리자 권한으로 다시 스캔하는 방법, 설정 복구와 로그 위치를 안내합니다. 언어는 **설정 → 일반 → 언어**에서 변경하며 다음 실행부터 적용됩니다.

## 빌드 및 실행

Windows x64에서 Visual Studio의 C++ 데스크톱 개발 도구, Windows SDK와 CMake를 준비하세요. [빌드 요구 사항](CMakeLists.txt)을 확인한 뒤, 아래 목록에서 설치한 Visual Studio에 맞는 기본 프리셋을 선택하세요. 이름 끝에 `-tests`나 `-analysis`가 붙지 않은 항목입니다.

```powershell
git clone --recurse-submodules https://github.com/yuldk/plumi.git
Set-Location plumi
.\third_party\luil\scripts\fetch_skia.ps1 -Target win-x64 -Configuration Debug,Release
cmake --list-presets
$preset = Read-Host "기본 프리셋 이름"
cmake --preset $preset
cmake --build --preset "$preset-release"
& ".\build\$preset\src\Release\Plumi.exe"
```

이미 복제했다면 `git submodule update --init --recursive`로 [luil](https://github.com/yuldk/luil)을 준비하세요. 같은 PowerShell 창에서 다음 명령으로 [테스트 프리셋](CMakePresets.json)을 실행할 수 있습니다.

```powershell
cmake --preset "$preset-tests"
cmake --build --preset "$preset-tests-release"
ctest --preset "$preset-tests-release"
.\scripts\check_source_style.ps1
```

- [실행 옵션과 설정 경로](docs/wiki/Settings-KO.md#실행-옵션) · [GitHub Wiki용 파일 준비](docs/wiki-publishing.md)
- [제품 명세](docs/spec.md) · [화면 설계](docs/design.md) · [시안 생성기](docs/design/generator/) · [luil 연동 기록](docs/luil-requests.md)
- [조사 자료](docs/research.md) · [검토 기록과 남은 위험](docs/review.md)

[한국어](assets/locales/ko.json)와 [영어](assets/locales/en.json) 문구는 실행 파일에 포함됩니다. 두 파일의 키와 인자 이름을 맞추세요. CTest가 누락된 문구와 인자를 검사합니다. 문구 처리에는 [Cyella의 MIT 라이선스 코드](docs/licenses/cyella.md)를 사용했습니다.

[앱 아이콘](assets/plumi.svg)과 [라이트](assets/plumi-title.svg)·[다크](assets/plumi-title-dark.svg) 타이틀도 실행 파일에 포함됩니다. 아이콘 SVG를 수정했다면 Node.js와 `sharp`가 설치된 환경에서 `node scripts/generate_app_icon.js`로 [ICO](assets/plumi.ico)를 다시 만드세요.
