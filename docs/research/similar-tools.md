# 유사 도구 조사 보고서 (workspace-cleaner)

조사일: 2026-12-13. 표기 규칙: **[추측]**은 출처로 확인하지 못한 판단이다. "확인 못함"은 찾아본 자료에 내용이 없었다는 뜻이다. "검색 범위에서 찾지 못함"은 없다는 단정이 아니다.

---

## 0. 한눈에 보기

- **두 부류의 도구가 서로의 빈자리를 채우지 못한다.**
  - 디스크 시각화 도구(SpaceSniffer, WizTree, WinDirStat 등)는 트리맵과 빠른 스캔이 강하다. 그러나 "이 폴더가 빌드 산출물인가"라는 개념이 없다.
  - 개발 산출물 정리 도구(npkill, kondo, clean-dev-dirs 등)는 마커 파일과 디렉터리 이름으로 판정한다. 화면은 목록뿐이고 트리맵은 없다.
  - 두 쪽을 합친 도구는 검색 범위에서 찾지 못했다. 우리 앱이 들어갈 자리가 여기다.
- **C/C++ 지원은 정리 도구 쪽에서도 가장 약한 축이다.**
  - kondo는 `CMakeLists.txt`가 있으면 `build`, `cmake-build-debug`, `cmake-build-release` 세 이름만 지운다.
  - kondo 관리자는 CMake Discourse에서 `mkdir build && cd build && cmake ..` 패턴 하나만 지원한다고 인정했다.
  - clean-dev-dirs는 `build/`만 지운다.
  - reclaim의 지원 목록에는 C/C++가 없다.
  - Visual Studio C++(vcxproj) 산출물을 확장자 단위로 다루는 도구는 상용인 Visual Studio Project Cleaner(softwareverify) 정도만 찾았다.

---

## 1. 디스크 시각화 도구

이 부류에는 공통적으로 산출물 탐지 개념(마커 파일·설정 파싱)과 언어·빌드 시스템 지원이 없다. 그래서 두 항목은 표에서 뺐다.

| 도구 | 플랫폼 | 시각화 | 삭제 방식 | 안전장치 | 스캔 속도 기법 | 그 밖의 기능 | 출처 |
|---|---|---|---|---|---|---|---|
| SpaceSniffer | Windows 전용, 포터블, 프리웨어(소스 비공개). 최신 2.2.0.27(2026-03-25, 위키백과 기준) | 트리맵. 한 번 클릭하면 내용을 보이고, 두 번 클릭하면 확대한다 | 확인 못함 | 색 태그(Ctrl+1 등으로 빨강·노랑·초록·파랑)로 "확인함/무시/삭제 예정"을 표시한다 | 확인 못함. NTFS ADS(대체 데이터 스트림) 스캔은 지원한다 | 필터 문법이 있다. 예: `*.jpg;>1mb;<3months;\|:yellow`(`\|`는 제외, `:red`/`:all`은 태그 필터). 텍스트 보고서를 내보내는 모듈이 있고 CLI 사용도 가능하다고 한다. 파일 변경 실시간 반영은 확인 못함 | http://www.uderzo.it/main_products/space_sniffer/ , https://en.wikipedia.org/wiki/SpaceSniffer , https://www.techspot.com/news/92179-spacesniffer-you-recover-disk-space-minimum-effort.html |
| WizTree | Windows | 트리맵 + 트리 뷰 + 파일 뷰. 트리맵 이미지 내보내기는 제3자 요약에만 있어 미검증 | Delete는 휴지통으로, Shift+Delete는 영구 삭제 | 확인 못함 | NTFS MFT를 직접 읽는다. 관리자 권한과 로컬 NTFS가 필요하고, 아니면 일반 API로 폴더를 순회한다. 작은 폴더는 일반 API가 더 빠를 수 있어 Ctrl을 누르면 MFT 방식을 강제한다 | CSV·MFT 내보내기/가져오기. CLI 옵션: `/export`, `/filter`, `/filterexclude`, `/filterfullpath`, `/admin=1`, `/sortby`. 와일드카드 파일 이름 검색 | https://www.ghacks.net/2021/06/18/disk-space-analyzer-wiztree-4-00-has-been-released/ , https://diskanalyzer.com/guide , https://windowsforum.com/windows-news.4/wiztree-4-32-fixes-csv-filter-totals-adds-windows-on-arm-support.441717/ |
| WinDirStat 2.x | Windows | 트리맵, 선버스트, 플레임 그래프. 2.8.0에서 Hilbert/Moore 배치 추가. 확장자 목록과 트리맵 색이 연동된다 | 열기·이동·삭제. 휴지통 여부는 확인 못함 | 정리 전에 탐색기에서 검토하고 다시 새로고침하는 흐름. 불완전한 스캔은 표시하고 이미 찾은 항목은 유지한다. 제외 설정은 확인 못함 | 관리자 권한이면 로컬 NTFS 가속 스캔(MFT라는 명시는 없음). 일시정지·재개 지원 | 경로·이름·크기·나이 필터(정규식). 해시 기반 중복 찾기. 논리 크기와 물리 크기 비교, 하드링크 표시. 사용자 정의 정리 명령, NTFS 압축, 하드링크 중복 제거. CSV/JSON 저장·불러오기, `/SaveTo`, `/LoadFrom` CLI. S3·Azure·WebDAV 스캔 | https://github.com/windirstat/windirstat , https://alternativeto.net/news/2024/10/windirstat-releases-first-update-in-19-years-with-many-new-features-and-improvements |
| TreeSize Professional | Windows(상용) | 트리맵, 막대 차트, 파이 차트. 스캔 중에도 결과를 볼 수 있다 | 보관·복사·이동·삭제, 일괄 이름 변경 | 스캔 포함·제외 규칙 | 병렬 스캔 스레드 수 자동 최적화(Free 2개, Pro 최대 32개). MFT 사용은 확인 못함 | 소유자·파일 형식·파일 나이 분포 통계. 중복 찾기(MD5/SHA256)와 하드링크 중복 제거. **스캔 결과를 저장해 현재 스캔과 비교**. Excel·PDF·HTML·CSV·SQLite 내보내기. 예약 스캔(에디션별 차이는 출처마다 다름) | https://www.jam-software.com/treesize/features.shtml , https://manuals.jam-software.com/treesize_free/EN/treesize_professional__persona.html |
| GrandPerspective | macOS, GPL | 트리맵 | 뷰에서 바로 삭제 | 이름·경로·크기·형식·하드링크 여부로 필터를 만들어 가리기, 걸러내기, 스캔 제외에 쓴다 | 확인 못함 | **정리 전후 비교용 다시 스캔**, Quick Look, Finder에서 보기 | https://grandperspectiv.sourceforge.net/ , https://apps.apple.com/us/app/id1111570163 |
| DaisyDisk | macOS(상용) | 선버스트 | **수집기(collector)에 끌어다 놓고 Delete 버튼을 눌러야 지워진다.** 수집기에서 항목을 뺄 수 있다. 삭제는 영구 | 보호된 시스템 폴더(/System 등)는 수집기에 넣을 수 없다 | 확인 못함 | "숨은 공간" 집계, APFS 로컬 스냅샷 표시. 지워도 스냅샷 때문에 바로 해제되지 않는 경우를 안내한다 | https://daisydiskapp.com/guide/deleting-files , https://daisydiskapp.com/guide/4/en/TipsAndTricks/ |
| QDirStat | Linux/Unix | 트리맵(파일 범주별 색), 트리 | **사용자 정의 정리 동작**(휴지통, 즉시 삭제, 압축 후 삭제, 정크 삭제 등). `%d` 같은 자리표시자, 셸 선택, 출력 창 표시 정책. refresh policy(`AssumeDeleted`, `RefreshParent`)가 있다는 것은 릴리스 노트로 확인 | 제외 규칙(마지막 경로 요소 기준, 와일드카드·정규식) | 기본은 파일 시스템 경계를 넘지 않는다. `.qdirstat.cache.gz` 캐시 파일을 다시 쓴다 | 확장자 통계에서 해당 파일을 미리 선택하는 기능, 파일 나이 통계, 가장 큰/새/오래된 파일 보기 | https://github.com/shundhammer/qdirstat , https://github.com/shundhammer/qdirstat/releases/tag/1.7.1 |
| Filelight | KDE(Linux 중심, Windows판 있음) | 선버스트(동심원). 클릭하면 그 지점으로 다시 중심을 잡는다 | 우클릭 메뉴로 삭제 | 확인 못함 | 확인 못함 | Dolphin 등 파일 관리자 통합. **충돌**: 한 목록은 "중단됨"으로 표시하지만 KDE 앱 페이지에 26.08.3 릴리스가 있다 | https://apps.kde.org/filelight , https://en.wikipedia.org/wiki/Filelight |
| dua-cli | 크로스플랫폼 CLI/TUI | 목록(TUI) | 영구 삭제 또는 휴지통(설정으로 둘 다 끌 수 있음) | "다단계 과정"으로 실수 삭제를 막는다고 함. `--ignore-from`(gitignore 형식) | 기본 병렬 스캔으로 디스크를 포화시킨다 | 항목 100만 개에 약 60MB 메모리 | https://raw.githubusercontent.com/Byron/dua-cli/main/README.md |
| gdu | 크로스플랫폼 CLI/TUI + 웹 UI | 목록. 웹 UI에는 도넛 차트와 트리맵 | `d` 삭제, `D` 휴지통, `e` 디렉터리 비우기. 백그라운드 삭제 | `-i/-I/-X`, `-G`(gitignore) 제외 | SSD 병렬 스캔, `--sequential`(HDD) | **`--exclusive-size`(지웠을 때 실제로 해제되는 양)**, 항목 수와 mtime, 나이 필터, ncdu 호환 JSON 내보내기/가져오기, SQLite/Badger에 결과 저장 | https://github.com/dundee/gdu |
| diskonaut | Linux/macOS/Windows TUI | 터미널 트리맵 | 툴 안에서 삭제. 확인 단계는 확인 못함 | 확인 못함 | **스캔 중에도 탐색 가능** | 세션 동안 해제한 용량 카운터 | https://github.com/imsnif/diskonaut |
| ncdu | Unix TUI | 목록 | 삭제 가능. 맨페이지에 `--confirm-delete`/`--no-confirm-delete`가 있다 | 제외 파일은 표시되지만 합계에서 빠진다(맨페이지) | 2.5부터 병렬 스캔(`-t8`, 기본 꺼짐) | JSON과 바이너리(2.6, `-O`) 내보내기 | https://dev.yorhel.nl/ncdu , https://manpages.debian.org/ncdu.1.en |
| dust | CLI | 막대가 붙은 트리 출력 | **충돌**: 한 출처는 du 대체(삭제 없음), 다른 출처는 대화형 삭제가 있다고 함. 확인 못함 | – | – | – | https://www.net7.be/blog/article/linux_storage_utilization_from_command_line.html |

---

## 2. 개발 산출물 정리 도구

| 도구 | 플랫폼 | 탐지 방식 | 지원 언어·빌드 시스템 | 시각화 | 삭제 방식 | 안전장치 | 속도·기타 | 출처 |
|---|---|---|---|---|---|---|---|---|
| npkill | Node(크로스플랫폼) TUI | 디렉터리 이름(타깃 목록)과 프로필 | node 기본. python, rust, 게임 엔진 등 프로필과 `.npkillrc` 사용자 프로필 | 목록(크기, last_mod). 정렬은 size/path/age | 영구(rm -rf 상당). `--dry-run`, `-D --delete-all`, `-y` | 앱이 쓰는 폴더는 ⚠️ "sensitive"로 표시. `.git`은 기본 무시. `-E` 제외 패턴. `--older-than`. **충돌**: 옛 문서는 `-x`를 "숨김 디렉터리 제외"로, 다른 글은 `-x --exclude-sensitive`로 설명한다. 현재 README는 기본으로 숨기고 `--include-sensitive`로 보이게 한다 | `--no-size`/`--no-age`로 빠른 스캔. `/`로 정규식 검색. 다중 선택. `--json`, `--json-stream`. Node API | https://github.com/voidcosmos/npkill , https://flaviocopes.com/npkill/ |
| kondo (+kondo-ui) | Win/macOS/Linux, CLI와 GUI | **마커 파일 → 고정 디렉터리 이름.** 첫 매치에서 하위 탐색을 멈춘다. 점으로 시작하는 디렉터리는 건너뛴다 | 20종 이상. CMake: `CMakeLists.txt`이면 `build`, `cmake-build-debug`, `cmake-build-release`. Unreal: `*.uproject`이면 `Binaries`, `Build`, `Saved`, `DerivedDataCache`, `Intermediate`. .NET: `*.csproj`이면 `bin`, `obj`. Unity, Godot 등 | 목록 | README는 "사실상 확인 프롬프트가 붙은 `rm -rf`"라고 한다. 휴지통은 확인 못함. dry-run은 제3자 글에만 있음 | **충돌**: kondo-lib 코드에는 나이 필터가 없지만 CLI에는 `--older 3M`이 있다. symlink를 따를지, 같은 파일 시스템으로 제한할지 옵션이 있다 | – | https://github.com/tbillington/kondo/ , https://docs.rs/kondo-lib/latest/src/kondo_lib/lib.rs.html , https://discourse.cmake.org/t/supporting-cmake-in-kondo/10776 |
| cargo-sweep | Rust | Cargo target 내부를 시간, 툴체인, 스탬프 기준으로 본다 | Rust | – | `--dry-run` 권장 | **부분 정리**: `--time 30`, 설치되지 않은 툴체인 산출물만 지우기, `--stamp`/`--file`로 "그 사이에 쓰이지 않은 것"만 지우기 | – | https://github.com/holmgr/cargo-sweep , https://docs.rs/crate/cargo-sweep/latest |
| cargo-clean-all | Rust | target 디렉터리 | Rust | 삭제 전에 프로젝트별 크기와 합계 목록 | 영구 | `-i` 대화형, `--keep-size`, `--keep-days`(target 내용의 mtime으로 마지막 빌드 시각을 추정) | – | https://github.com/dnlmlr/cargo-clean-all |
| clean-dev-dirs | Rust CLI, Windows 포함 | 마커와 산출물 디렉터리가 **둘 다** 있어야 한다. C/C++: `CMakeLists.txt` 또는 `Makefile` + `build/`. 이름은 `project()`에서 읽는다. .NET: `.csproj` + `bin/`·`obj/` | 16개 생태계 | 목록. 정렬 size/age/name/type | **기본은 휴지통**, `--permanent`, `--dry-run` | `--keep-days`, `--keep-size`, `--skip`, `--name`(glob/regex), `--max-depth`, `-i` | 멀티스레드 스캔(`--threads`). 설정 파일(`%APPDATA%`), `--json` | https://docs.rs/crate/clean-dev-dirs/2.7.1/source/README.md |
| reclaim | CLI | **`build`, `bin`, `obj`, `target` 같은 일반 이름은 옆에 마커 파일이 있을 때만 잡는다** | Node, Rust, .NET, Gradle, Xcode 등. **C/C++는 목록에 없음** | 1MB 이상만 표시하는 대화형 선택기 | 확인한 것만 삭제. `--dry-run`은 `--yes`와 함께 써도 지우지 않는다 | `--skip-recent`, `.reclaimignore`, `--exclude`, `--min-size-mb`. 재생성 가능한 패턴만 다루고 "큰 파일 찾기"는 하지 않는다 | 병렬 크기 계산, `--json` | https://github.com/Ysh204/reclaim |
| dev-sweep | CLI | 확인 못함(docs.rs 404) | 검색 요약상 .NET `bin/`·`obj/` 포함 | – | – | – | – | https://docs.rs/crate/dev-sweep/0.1.3 (검색 결과만) |
| devclean(HuakunShen), devclean(jaytuduri), devbroom, devstrip | 각각 GUI 또는 TUI | 주로 이름 기반 | Node/Rust/Python 위주. bin/obj와 C++는 확인 못함 | – | – | – | – | https://github.com/HuakunShen/devclean , https://github.com/jaytuduri/devclean , https://pypi.org/project/devbroom/ |
| Dev-FileCleaner | **Windows, C++ GUI**(가장 가까운 형태) | 확인 못함(저장소가 404여서 블로그만 봄) | 글에는 node_modules 예시만 있음 | GUI | 사용자가 명시적으로 요청할 때만 삭제. 휴지통 여부 확인 못함 | "원클릭 마법"을 피하고 검토를 거치는 설계 | – | https://dev.to/usero0/i-built-a-c-tool-to-clean-development-junk-files-on-windows-2a0c |
| .NET 계열(dotnet-cleanup, DotnetSuperClean, artclean, VsCleanerTool, DeleteBinObj) | .NET 글로벌 도구 | `bin`/`obj` 이름. VsCleanerTool은 `.vs`도 | .NET | 목록 | dotnet-cleanup은 **임시 폴더로 옮긴 뒤 삭제**. artclean은 영구 삭제 후 `dotnet restore` | 미리보기/dry-run | – | https://github.com/sebnilsson/DotnetCleanup , https://www.nuget.org/packages/DotnetSuperClean , https://www.nuget.org/packages/Invex.Tools.ArtifactClean , https://www.nuget.org/packages/VsCleanerTool . 이름이 정확히 "dotnet-clean"인 도구와 VS 확장 "Project Cleaner"는 검색 범위에서 찾지 못함 |
| VS Super Clean(VS 2022+ 확장) | Windows/VS | 솔루션·프로젝트 노드 우클릭 → `bin`·`obj` 삭제. 경로 결정 방식은 확인 못함 | .NET 위주 | – | 영구로 보임 | 확인 못함 | MSBuild Clean보다 빠름 | https://www.github.com/CalvinAllen/vs-super-clean |
| CleanProject(Ron Jacobs) | Windows, VS·탐색기 우클릭·CLI | `bin`, `obj`, `TestResults`, ReSharper 폴더 | .NET | – | 정리하거나 zip으로 묶기. 소스 제어 바인딩도 제거 | – | – | https://learn.microsoft.com/en-us/archive/blogs/rjacobs/cleanproject-cleans-visual-studio-solutions-for-uploading-or-email |
| Visual Studio Project Cleaner(softwareverify, 상용) | Windows | **확장자 기반** 20종: `.aps .bak .bsc .exp .idb .ilk .intermediate.manifest .ipch .lastbuildstate .plg .log .ncb .obj .opt .pch .res .sbr .sdf .suo .tlog` | VC++ | 확인 못함 | 확인 못함 | 문서는 "자동 정리되지 않는 임시 파일이거나 VS가 다시 만드는 파일"이라고만 한다. 유형별 위험도 구분은 없다 | – | https://softwareverify.com/documentation/html/visualStudioProjectCleaner/visual-studio.html |
| nCubed/VisualStudioCleaner, MS 블로그 PowerShell | Windows | 이름 기반: `bin, obj, bld, Backup, _UpgradeReport_Files, Debug, Release, ipch` | VS | – | 영구 | 작성자 스스로 "같은 이름의 폴더도 지워진다"고 경고 | – | https://github.com/nCubed/VisualStudioCleaner , https://learn.microsoft.com/en-my/archive/blogs/rbrundritt/cleaning-up-visual-studio-project-folders-using-powershell |
| DevCleaner for Xcode | macOS GUI + CLI | **알려진 전역 위치** 스캔(DerivedData, Archives, Device Support). 경로 변경 가능 | Xcode | 형식·위치·크기 목록 | 확인 못함 | – | 프로젝트 폴더가 아니라 전역 캐시를 다룬다는 점이 특징 | https://mac.softpedia.com/get/Developer-Tools/DevCleaner.shtml , https://dev.to/markkazakov/freeing-up-xcode-garbage-with-devcleaner-3cl0 |
| BleachBit | Win/Linux | CleanerML(XML)로 정리 규칙을 정의 | 6.0.2에서 VS Code 계열 추가. Visual Studio IDE용 클리너는 검색 범위에서 찾지 못함 | 목록 | 미리보기 후 삭제 | 각 옵션은 무엇을 지우는지 정확히 설명해야 한다는 기여 지침 | 규칙을 데이터 파일로 확장할 수 있다 | https://docs.bleachbit.org/cml/cleanerml.html , https://www.bleachbit.org/news/bleachbit-602 , https://docs.bleachbit.org/cml/contributing.html |
| `git clean -X` | git | **.gitignore에 걸린 파일만** 대상(`-x`는 추적되지 않는 모든 파일) | 저장소 무관 | – | 영구. `-n` 드라이런, `-d` 디렉터리 포함 | – | – | https://kernel.org/pub/software/scm/git/docs/git-clean.html |
| Unreal 정리 스크립트(PowerShell, 배치) | Windows | 고정 이름 | UE | – | 영구, 확인 프롬프트 | 커뮤니티 의견: `Saved`에는 Autosaves와 Crashes가 있으니 백업 권장. 엔진 소스 빌드의 Intermediate와 Binaries는 지우면 안 된다 | – | https://github.com/pyoneerC/Unreal-Engine-Project-Cleaner , https://forums.unrealengine.com/t/what-files-can-or-should-i-delete-temp-files-cache-binaries/655720 |

---

## 3. 빌드 시스템과 IDE 자체의 정리 수단(규칙의 근거)

**CMake 빌드 트리 식별**
- `CMakeCache.txt`의 `CMAKE_HOME_DIRECTORY`는 빌드 트리에서 소스 디렉터리를 찾는 데 쓰는 내부 캐시 항목이다.
- KDevelop은 빌드 디렉터리에 `CMakeCache.txt`가 있는지 보고, 파일 API 응답이 낡았는지는 타임스탬프로 판단한다.
- 파일 API는 `<build>/.cmake/api/v1/`에 있다. CMake는 generate 때마다 `reply/index-*.json`을 쓴다.
- 출처: https://cmake.org/cmake/help/v4.1/variable/CMAKE_HOME_DIRECTORY.html , https://cmake.org/cmake/help/v4.1/command/cmake_file_api.html , https://sources.debian.org/src/kdevelop/4%3A24.12.3-1/plugins/cmake/cmakefileapi.cpp

**빌드 디렉터리 관례**
- Visual Studio 예시 프리셋은 `"binaryDir": "${sourceDir}/out/build/${presetName}"`를 쓴다. CMakePresets.json이나 CMakeUserPresets.json이 없으면 VS는 기본 프리셋으로 돌아간다. 프리셋의 `binaryDir`는 매크로를 확장한다.
- CLion은 기본으로 `cmake-build-debug`, `cmake-build-release`를 쓴다. "Reset Cache and Reload Project"는 캐시를 재설정할 뿐 디렉터리를 지운다는 근거는 찾지 못했다.
- `binaryDir`가 없을 때 VS가 무엇을 쓰는지는 확인 못함.
- 출처: https://learn.microsoft.com/en-us/cpp/build/cmake-presets-vs , https://cmake.org/cmake/help/v4.4/manual/cmake-presets.7.html , https://www.jetbrains.com/help/clion/cmake-cache.html.md

**CMake와 Ninja의 정리 기능**
- `ADDITIONAL_CLEAN_FILES`(3.15 이상)는 **Ninja와 Makefile 생성기에서만** 동작하고 다른 생성기에서는 무시된다.
- `ninja -t cleandead`는 빌드 로그에는 있지만 현재 매니페스트가 더 이상 만들지 않는 산출물을 지운다. 이것이 C++판 "부분 정리"다.
- Kitware 쪽 의견(Ben Boeckel): `clean` 타깃은 Makefile과 Ninja에서 되고, IDE 생성기는 이름이 다를 수 있다.
- 출처: https://cmake.org/cmake/help/v4.1/prop_tgt/ADDITIONAL_CLEAN_FILES.html , https://gn.googlesource.com/gn/+/main/src/gn/command_clean_stale.cc , https://discourse.cmake.org/t/supporting-cmake-in-kondo/10776

**MSBuild와 VC++**
- .NET 쪽 Clean은 `FileWrites` 목록을 `obj\...\*.FileListAbsolute.txt`에 기록해 두고 그것을 지운다.
- C++ 쪽 `CPPClean` 태스크는 `FoldersToClean`, `FilePatternsToDeleteOnClean`, `FilesExcludedFromClean`으로 지울 대상을 정한다.
- 공유 IntDir 문제: MS 블로그에 따르면 Clean은 중간 디렉터리의 로그 파일을 보고, 마지막으로 빌드한 프로젝트가 쓴 것만 지운다. 그래서 IntDir을 공유하면 찌꺼기가 남는다.
- C++ Clean이 정확히 tlog를 근거로 지운다는 공식 문서는 찾지 못함 **[추측]**.
- `$(OutDir)`·`$(IntDir)`는 상대 경로이면 프로젝트 디렉터리를 기준으로 하고, 구성별 조건부 PropertyGroup으로 정의되는 경우가 많다(예: `$(SolutionDir)$(Platform)\$(Configuration)\`).
- 출처: https://www.oreilly.com/library/view/inside-the-microsoft/9780735626287/ch08s07.html , https://learn.microsoft.com/en-us/previous-versions/visualstudio/visual-studio-2015/msbuild/cppclean-task?view=vs-2015 , https://learn.microsoft.com/nl-nl/archive/blogs/dsvc/having-common-intermediate-directory-causes-all-project-targets-to-be-deleted , https://msdn.microsoft.com/library/c02as0cs , https://docs.rs/crate/dependency_runner/latest/source/src/vcx.rs

**VS의 `.vs`, `ipch`, `Browse.VC.db`**
- VS가 다시 만들기 때문에 대체로 지워도 된다는 것이 커뮤니티의 견해다.
- 사례: 1GB를 넘게 커진 경우, VS 실행 중 `db.lock` 잠금 오류, `.vs`에 사용자별 설정(중단점, 열린 문서)이 들어 있음.
- "Always Use Fallback Location"을 켜면 ipch를 프로젝트 밖으로 옮길 수 있다.
- 공식 문서 근거는 약하다.
- 출처: https://learn.microsoft.com/en-us/answers/questions/1034528/visual-studio-spawning-massive-amount-of-ipch-file , https://weblog.west-wind.com/posts/889052.aspx , https://learn.microsoft.com/en-us/answers/a/379827

**전역 캐시(프로젝트 폴더 밖)**
- ccache: `-C`는 전체 비우기(설정은 유지), `-c`는 한도에 맞게 정리, `--evict-older-than 30d` 지원. https://ccache.dev/manual/4.12.html
- vcpkg: 루트의 `packages`, `buildtrees`, `downloads`는 지워도 된다(FAQ). `--clean-after-build`가 있다. 바이너리 캐시는 `%LOCALAPPDATA%\vcpkg\archives`이고 `VCPKG_DEFAULT_BINARY_CACHE`로 옮길 수 있다. https://learn.microsoft.com/en-us/vcpkg/about/faq , https://learn.microsoft.com/en-us/vcpkg/users/binarycaching
- Conan 2: `conan cache clean "*"`에 `-s`(source), `-b`(build), `-d`(download), `-t`(temp) 플래그가 있다. https://docs.conan.io/2.4/reference/commands/cache.html

**Windows 플랫폼 사항**
- 휴지통 용량을 넘는 항목은 "너무 커서 휴지통에 넣을 수 없음" 프롬프트가 뜨고, 승인하면 영구 삭제된다. `IFileOperation`이 이런 경우 어떻게 처리하는지는 확인 못함. https://www.thewindowsclub.com/this-file-is-too-big-to-recycle-windows
- Dev Drive(ReFS)에서는 24H2부터 CoW 블록 클론이 기본으로 쓰인다. 그래서 복사된 산출물이 블록을 공유할 수 있다. https://devblogs.microsoft.com/engineering-at-microsoft/copy-on-write-performance-and-debugging/ , https://learn.microsoft.com/en-us/windows/dev-drive/
- 빠른 스캔은 MFT 또는 USN(`FSCTL_ENUM_USN_DATA`) 열거를 쓰고 관리자 권한이 필요하다. 권한이 없으면 FindFirstFileEx 순회로 돌아간다. https://learn.microsoft.com/en-us/archive/blogs/ntdebugging/ntfs-misreports-free-space , https://awesome.ecosyste.ms/projects/github.com%2Fnathannncurtis%2Fcanopy

---

## 4. 우리 앱에 가져올 만한 기능(우선순위)

### 1차 필수(단일 CMake 프로젝트, 초벌 앱)

1. **작업 영역 열기와 CMake 인식**
   - 루트의 `CMakeLists.txt`로 소스 루트를 판정한다.
   - 빌드 트리는 이름이 아니라 **`CMakeCache.txt`가 있는지와 `CMAKE_HOME_DIRECTORY`가 열린 소스 루트를 가리키는지**로 판정한다. 이렇게 하면 kondo의 고정 이름 문제와 소스 밖 빌드를 함께 해결한다.
   - 보조 규칙: `CMakePresets.json`/`CMakeUserPresets.json`의 `binaryDir` 매크로 확장, `out/build/*`, `cmake-build-*`, `build*/`.
   - 출처: CMAKE_HOME_DIRECTORY 문서, VS 프리셋 문서, kondo 소스.
2. **판정 신뢰도 단계** — reclaim의 "마커 옆일 때만"과 npkill의 sensitive 표시에서 가져온다.
   - "확실": CMakeCache가 있는 빌드 트리.
   - "높음": `.vs`, `ipch`, `out/`.
   - "검토 필요": 이름만 맞는 경우.
   - "보호": 소스 마커가 있는 디렉터리와 git 추적 파일을 포함한 디렉터리.
3. **크기 집계**
   - 전체 작업 영역 크기, 산출물 합계, 비율, 항목별 크기.
   - 하드링크 중복을 제외한 "실제 해제량"(gdu `--exclusive-size`, WinDirStat의 논리·물리 크기 개념).
4. **트리맵 시각화** — WinDirStat, SpaceSniffer.
   - 산출물을 색으로 강조하고, 클릭하면 선택, 두 번 클릭하면 확대한다.
   - 목록 패널과 선택 상태를 연동한다(QDirStat, WinDirStat).
5. **미리보기 후 삭제 흐름** — DaisyDisk 수집기, reclaim, clean-dev-dirs.
   - 체크박스로 고르고, "정리 대기열"에서 합계를 확인한 뒤 확인 대화상자를 거친다.
   - 드라이런은 기본으로 켠다.
   - **휴지통이 기본, 영구 삭제는 선택**(clean-dev-dirs 기본값).
   - 휴지통 용량을 넘는 경우는 사전에 알린다.
6. **안전장치**
   - 최근 수정 보호: `--keep-days`, `--skip-recent`.
   - 사용자 제외 목록.
   - 소스 루트 자체와 그 상위는 절대 지우지 않는다.
   - 열린 IDE나 잠긴 파일은 삭제 전에 감지해 경고한다(`.vs` `db.lock` 사례).
7. **삭제 실패 보고**
   - 읽기 전용 속성, 긴 경로, 잠김을 항목별 결과로 남긴다.
   - 이 항목은 출처가 아니라 Windows에서 흔한 실패 원인에 기댄 설계 판단이다 **[추측]**.

### 1차 권장

- 스캔 중 점진 표시와 취소(diskonaut, TreeSize, WinDirStat의 일시정지).
- 정렬과 필터: 크기, 나이, 범주, 경로 검색. SpaceSniffer 필터 문법을 단순화해서 쓴다.
- 빌드 트리별 "마지막 빌드 시각" 표시. cargo-clean-all처럼 산출물 내용의 mtime으로 추정한다.
- VS 계열 IDE 캐시 범주: `.vs`, `ipch`, `*.VC.db`. VS가 열려 있으면 경고하고 사용자 설정 손실을 고지한다.
- 보조 판정에 `git check-ignore`를 쓴다(`git clean -X`와 같은 뜻). 단 무시된 파일 가운데 비밀이나 로컬 설정(예: `.env`, `CMakeUserPresets.json`)은 보호 목록에 둔다 **[추측: 위험 시나리오]**.
- 세션 해제량 카운터(diskonaut).
- 결과 JSON/CSV 내보내기(npkill, clean-dev-dirs, WinDirStat, gdu).

### 후속

- **다중 작업 영역**: 루트 폴더 아래 모든 프로젝트를 트리맵으로 본다(SpaceSniffer). 태그(SpaceSniffer)와 프로젝트별 "산출물 비율" 오버레이를 쓴다.
- **Visual Studio 2010 이후 vcxproj/sln 파싱**
  - 구성별 조건부 `OutDir`/`IntDir` 해석, `Directory.Build.props`.
  - 기본 `$(SolutionDir)$(Platform)\$(Configuration)\` 경로(`x64\Debug` 등).
  - 공유 IntDir 감지.
  - VS Project Cleaner의 확장자 목록(`.obj .pch .ipch .tlog .ilk .idb .pdb?` 등)으로 개별 파일 범주를 만든다.
- **부분 정리**: `ninja -t cleandead`, `cmake --build --target clean`에 위임하는 모드(Ninja·Makefile 한정임을 표시). cargo-sweep식 "N일 이상 쓰이지 않은 구성만" 정리.
- **전역 캐시 패널**: ccache, vcpkg(`buildtrees`, `packages`, `downloads`, `%LOCALAPPDATA%\vcpkg\archives`), Conan 캐시. DevCleaner for Xcode식 "알려진 위치" 스캔.
- **빠른 스캔**: 관리자 권한일 때 MFT/USN 열거(WizTree). 스캔 캐시(QDirStat `.qdirstat.cache.gz`, gdu `--db`)로 다시 열 때 비용을 줄인다. 이후 USN으로 증분 갱신.
- **규칙 확장**: 규칙 파일(npkill `.npkillrc`, BleachBit CleanerML 방식). 사용자 정의 정리 동작(QDirStat: 명령, 자리표시자, 새로고침 정책).
- **AI 보조(선택)**
  - 규칙이 "검토 필요"로 남긴 폴더에 대해서만 경로, 확장자 분포, 상위 파일 이름 요약을 Anthropic API나 claude CLI에 보내 판정한다.
  - 파일 내용은 보내지 않고, 옵트인으로 한다 **[설계 제안]**.
- **스냅샷 비교**: 정리 전후, 지난주 대비(TreeSize, GrandPerspective).
- **기타**: 예약 정리와 CLI 모드(WizTree, WinDirStat, TreeSize). Unreal(`*.uproject`), Qt Creator, Meson 등 추가 생태계.

---

## 5. 경쟁 도구들이 공통으로 놓치는 C++ 특유의 틈

1. **빌드 디렉터리 이름이 자유롭다.**
   - kondo는 `build`, `cmake-build-debug`, `cmake-build-release` 세 이름에 고정되어 있다(kondo-lib 소스). 관리자는 Discourse에서 "기본 지원"만 있다고 인정했고, 다른 이름, 중첩 구성, 절대 경로를 쓰는 소스 밖 빌드, `cmake .`는 지원하지 않는다고 적었다.
   - clean-dev-dirs는 `build/`만 지운다.
   - `out/build/<preset>`(VS 프리셋 예시)이나 `build-release-clang` 같은 이름은 빠진다.
   - `CMakeCache.txt`와 `CMAKE_HOME_DIRECTORY`로 역연결하는 도구는 검색 범위에서 찾지 못했다.
2. **소스 안 빌드(`cmake .`)에서는 산출물이 소스와 섞인다.**
   - 디렉터리 단위 삭제 도구는 원리상 다룰 수 없다. kondo 관리자도 미지원으로 열거했다.
   - 파일 단위 판정(`CMakeFiles/`, `CMakeCache.txt`, 생성기 파일 등)이 필요하다 **[추측: 구체 패턴은 미검증]**.
3. **VC++ 산출물은 bin/obj 패턴에 맞지 않는다.**
   - .NET 계열 도구(VS Super Clean, DotnetSuperClean, CleanProject 등)는 `bin`/`obj` 이름만 본다.
   - C++ vcxproj 출력은 `$(SolutionDir)$(Platform)\$(Configuration)\` 같은 구성별 경로로 흩어지므로 이 패턴에 걸리지 않는다.
   - `OutDir`/`IntDir`를 해석하는 정리 도구는 찾지 못했다. 파서 예시로는 dependency_runner 크레이트만 찾았다.
4. **VS "Clean Solution"은 깨끗하지 않다.**
   - `.vs`, `ipch`, `Browse.VC.db`, tlog가 남는다(softwareverify 문서, MS Q&A).
   - IntDir을 공유하면 마지막 프로젝트 것만 지운다(MS 블로그).
   - `.vs`에는 사용자 설정이 섞여 있고, VS가 열려 있으면 잠긴다.
5. **정리 타깃이 생성기마다 다르다.**
   - `ADDITIONAL_CLEAN_FILES`는 Ninja와 Makefile에서만 동작한다.
   - VS 생성기의 clean은 이름과 동작이 다르다. 그래서 "빌드 시스템에 위임"하는 방식은 생성기에 따라 조건이 붙는다.
6. **C++에는 부분 정리 개념이 거의 없다.**
   - Rust에는 cargo-sweep(시간, 툴체인, 스탬프)이 있지만 C++ 쪽에는 `ninja -t cleandead` 정도뿐이다.
   - 오래된 구성만 지우는 GUI 도구는 찾지 못했다.
7. **의존성과 캐시가 프로젝트 밖에 있다.**
   - vcpkg `buildtrees`/`packages`/`downloads`, `%LOCALAPPDATA%\vcpkg\archives`, ccache, Conan 캐시는 프로젝트 단위 도구의 범위를 벗어난다.
   - 디스크 시각화 도구는 이것들을 보여 주지만 "재생성 가능"이라는 의미는 주지 않는다.
8. **FetchContent와 ExternalProject의 `_deps` 내부.**
   - 빌드 트리 안에 소스 복사본과 그 `.git`(읽기 전용 객체 파일)이 들어 있다. Windows에서 일반 삭제가 실패하거나 긴 경로 문제가 생길 수 있다 **[추측: 출처 없음, 경험칙]**.
9. **게임 엔진 C++ 프로젝트의 과잉 삭제.**
   - kondo는 Unreal의 `Saved`와 `Build`까지 지운다.
   - 커뮤니티에 따르면 `Saved`에는 Autosaves와 Crashes가 있다.
   - `Build/`에 플랫폼별 리소스(아이콘 등)가 들어갈 수 있어 무조건 산출물로 보기 어렵다 **[추측]**.
10. **실제 해제량이 표시와 다를 수 있다.**
    - 하드링크, ReFS/Dev Drive의 CoW 블록 클론(24H2 기본), 휴지통 보관 때문에 표시 크기와 실제 해제량이 어긋날 수 있다.
    - gdu의 `--exclusive-size`와 DaisyDisk의 "purgeable" 안내 외에 이를 다루는 개발 정리 도구는 찾지 못했다.
11. **시각화와 의미 판정이 분리되어 있다.**
    - 트리맵 도구(WinDirStat, SpaceSniffer, WizTree)에는 "산출물" 범주가 없고, 정리 도구(npkill, kondo, clean-dev-dirs, reclaim)에는 트리맵이 없다.
    - 프로젝트 내부 비율(소스 대 산출물)을 보여 주는 도구는 검색 범위에서 찾지 못했다.

---

## 6. 확인하지 못한 항목과 상충 정리

- **확인 못함**:
  - kondo의 휴지통 여부와 dry-run(제3자 글에만 있음).
  - WinDirStat의 휴지통 여부와 제외 설정.
  - TreeSize의 MFT 사용.
  - SpaceSniffer의 실시간 변경 반영과 스캔 기법.
  - `IFileOperation`이 휴지통 용량 초과 때 영구 삭제로 넘어가는지.
  - ncdu의 삭제 확인 세부.
  - diskonaut의 확인 단계.
  - Dev-FileCleaner와 dev-sweep의 세부(저장소·문서 404).
  - 이름이 정확히 "dotnet-clean"인 도구와 VS 확장 "Project Cleaner"(검색 범위에서 찾지 못함).
- **상충**:
  - npkill `-x`의 의미(옛 문서와 현재 README).
  - kondo 나이 필터(라이브러리에는 없고 CLI에는 `--older`).
  - dust의 대화형 삭제 여부.
  - Filelight의 중단 여부(26.08.3 릴리스 존재).
  - SpaceSniffer 최신 버전(위키백과 2.2.0.27, MajorGeeks 2.1.0.27).
  - TreeSize 예약 스캔의 에디션 범위.

작업 폴더 `S:\Lusain\workspace-cleaner`에는 아무 파일도 만들지 않았다(조사만 했다).