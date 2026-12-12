# C++ 빌드 산출물 판정 규칙 설계 (workspace-cleaner용)

조사 범위는 S:\Lusain 아래 cyella, ahc, ahc-audio-manager, luil 네 저장소이고, ahc-grammar는 대조용으로 봤다. 모두 읽기만 했다. git은 `GIT_OPTIONAL_LOCKS=0`으로 읽기 명령만 썼다. S:\Lusain\workspace-cleaner는 다른 단계가 쓰는 중이라 근거로 쓰지 않았다.
- 표기: 각 주장 뒤에 [출처]를 붙였다. 문서로 확인하지 못한 것은 **(추측)**이라고 적었다.
- 로컬에는 `.sln`, 손으로 쓴 vcxproj, `.vs/`, `_deps`, `vcpkg_installed`, Ninja 빌드가 하나도 없다. 그래서 2절(VS/MSBuild)과 해당 항목은 **문서만 근거**로 삼았다.

---

## 0. 핵심 결론 (로컬 반례에서 나온 설계 원칙)

1. **이름(`build/`)이나 "git이 무시함"만으로는 '확실'을 줄 수 없다.**
   - `S:\Lusain\luil\build\`는 `.gitignore:1:/build/`로 무시되고 `git status --ignored`에서도 `!! build/`로 나온다.
   - 그런데 그 안에는 다음이 섞여 있다.
     - git worktree 3개: `wt-mac`, `wt-merge`, `wt-nodes`. 각 1.4G이고 `.git` 파일 안에 `gitdir: S:/Lusain/luil/.git/worktrees/wt-*`가 있다.
     - 손으로 만든 실험 폴더: `video-benchmark`(204M, `.cpp`·`.py`·`CMakeLists.txt`·`README.md`), `video-probe`, `video-theme`, `verify-docked`.
     - 보고서 파일: `macos-cleanup-report.md`
   - CMake 마커(`CMakeCache.txt`)가 있는 것은 `video-vs`(429M) 하나뿐이다.
   - 기존 도구 kondo는 `CMakeLists.txt`가 있는 폴더의 `build`, `cmake-build-debug`, `cmake-build-release`를 통째로 지운다 [https://raw.githubusercontent.com/tbillington/kondo/master/kondo-lib/src/lib.rs]. 이 방식이면 luil에서 worktree 3개와 실험 원본이 함께 사라진다.
2. **'확실'은 디스크의 CMake 마커로만 준다.** 조건은 `CMakeCache.txt`와 `CMakeFiles/`가 함께 있고, `CMAKE_CACHEFILE_DIR`이 자기 경로와 같고, `CMAKE_HOME_DIRECTORY`가 실제 소스 루트를 가리키는 것이다. 프리셋과 이름 규칙은 **후보를 만드는 데에만** 쓴다.
   - luil의 실제 빌드 폴더 이름(`video-vs`)은 어떤 프리셋 이름과도 맞지 않는다. 프리셋은 `${sourceDir}/build/${presetName}`이다.
3. **경로 비교는 정규화하고 대소문자를 구분하지 않는다.** `CMakeCache.txt` 안에서도 `CMAKE_CACHEFILE_DIR:INTERNAL=s:/Lusain/luil/build/video-vs`(소문자 드라이브)와 `CMAKE_HOME_DIRECTORY:INTERNAL=S:/Lusain/luil`이 섞여 있다.
4. **재분석 지점(정션·심볼릭 링크)은 따라 들어가지도, 크기에 넣지도, 대상을 지우지도 않는다.**
   - `ahc-audio-manager\app\media`, `pacing`, `samples`는 모두 Junction이고 대상은 `D:\ahc-audio\campaign-dubbing-studio\...`이다.
   - `.gitignore`에도 "tools/link-assets.mjs 가 연결한 생성물 (원본은 D:\ahc-audio)"이라고 적혀 있다.
   - 재귀 삭제가 정션을 따라가면 D: 드라이브의 원본이 지워진다.
5. **확장자 규칙은 '확인된 빌드 트리 안'에서만 쓴다.**
   - `.bin`: cyella에서 `tests/data/git/err_*.bin`이 **git에 추적되는 테스트 데이터**다. 동시에 CMake 빌드 트리에도 `.bin`이 2개(2.3MB) 있다.
   - `testing/`: `ahc-grammar\testing\`은 추적되는 소스 26개(`.ts`)다. Windows는 대소문자를 구분하지 않으므로, CTest의 `Testing/` 이름 규칙을 빌드 트리 밖에 쓰면 소스를 지운다.
6. **설치 폴더는 디렉터리 단위가 아니라 `install_manifest.txt`의 파일 단위로 판정한다.** 설치 접두사가 작업 영역 밖이면(`C:/Program Files/luil`) 아예 다루지 않는다.
7. **서브모듈은 자기 저장소 기준으로 git 판정을 따로 한다.**
   - `cyella/third_party/luil/third_party/skia-prep`(629M)와 `skia-prep-archives`(170M)는 상위 cyella 저장소에서는 보이지 않는다. 서브모듈 luil의 `.gitignore:7`, `:9`로 무시된다.
   - 다시 만들려면 재다운로드가 필요하다. → '재다운로드' 경고 등급의 대표 예다.
8. **무시됨 ≠ 산출물.** git이 무시하지만 사용자 설정·데이터인 예:
   - `CMakeUserPresets.json`: github/gitignore의 CMake.gitignore에도 들어 있지만 사용자 프리셋이다.
   - `/.claude/settings.local.json`, `/studio.config.local.json`
   - `/.ahc/`: 앱 저장 데이터
   - `/dist/`: 서명된 APK
   - `/docs/posts/`: 글 초안
   - `*.bundle`: 이전용 묶음
   - `/app/catalog.js`: 도구 생성물이지만 원본이 외부에 있다.
   - `check-output/`: 검증 출력

---

## 1. 로컬 실제 관찰 (크기·구조)

| 경로 | 크기 | 구조와 의미 |
|---|---|---|
| `S:\Lusain\cyella\build\vs2026` | 925M | VS 18 2026 생성기. `CMAKE_HOME_DIRECTORY=S:/Lusain/cyella`, `CMAKE_INSTALL_PREFIX=S:/Lusain/cyella/bin`. 하위 크기: `src` 649M, `third_party` 272M, `CMakeFiles` 2.7M, `.cmake` 1.6M. 확장자 합계: `.lib` 468.6MB(3개), `.obj` 416.4MB(431개), `.tlog` 17.2MB(94개), `.exe` 14.7MB. Release 빌드라 `.pdb`·`.ilk`는 없다. `.cmake/api/v1/query/client-vscode/query.json`과 `reply/`(codemodel-v2, cache-v2 등)가 있다. 프리셋은 `binaryDir` `${sourceDir}/build/${presetName}`, `installDir` `${sourceDir}/bin`이다. |
| `S:\Lusain\cyella\bin` | 15M | 설치 산출물. `build/vs2026/install_manifest.txt`에 11개 항목이 있고 `bin`의 실제 파일 11개와 정확히 같다(`cyella.exe`, `cyella-askpass.exe`, `cyella-rebase-editor.exe`, `diff-viewer/**`). `.gitignore:1:/bin/`. |
| `S:\Lusain\ahc-audio-manager\build\vs2026` | 1.5G | Debug와 Release가 섞여 있다. `.obj` 517.6MB(486개), `.lib` 498.5MB(6개), `.pdb` 245.1MB(7개), `.ilk` 190.6MB(2개), `.exe` 51.4MB, `.tlog` 21.1MB(138개), `.lastbuildstate` 17개. 하위 크기: `third_party` 940M(서브프로젝트 luil 빌드), `Debug` 264M, `Release` 25M. `CMAKE_INSTALL_PREFIX=C:/Program Files/ahc_dubbing_studio`이므로 작업 영역 밖이다. |
| `S:\Lusain\ahc-audio-manager\build\trial` | 510K | 마커가 없다. `flow1~7.ps1`, `settings.json`, `shot-*.png`이 있는 **수동 시험 폴더**다. → AI 판정 필요. |
| `S:\Lusain\ahc-audio-manager\check-output` | 14M | 무시되는 검증 출력. 빌드 산출물은 아니다. → 중간 또는 AI. |
| `S:\Lusain\luil\build\video-vs` | 429M | 마커가 있는 빌드 트리(VS 18 2026, 소스 `S:/Lusain/luil`, 접두사 `C:/Program Files/luil`). 다만 안에 `default-text-check/{include,other,src}`가 있는데, 생성물인지 수동 배치물인지 확인하지 못했다 **(추측: 시험 생성물)**. |
| `S:\Lusain\luil\build\wt-mac`, `wt-merge`, `wt-nodes` | 각 1.4G | **git worktree**다. 미커밋 변경은 3개 모두 0건이다. wt-nodes는 상류 대비 1커밋 앞서 있다. wt-merge는 detached라 상류 비교가 안 된다. 각 worktree 안에도 `build/vs2026-tests` 빌드 트리와 `*.log`가 있다(`wt-nodes/build/build-release.log` 등). |
| `S:\Lusain\luil\build\video-benchmark` 외 | 204M, 19M, 67M, 19M | 마커가 없다. 손으로 쓴 소스·스크립트·측정 결과가 섞여 있다. → 보호 또는 AI. |
| `S:\Lusain\cyella\third_party\luil` | 867M | 서브모듈(`gitdir: ../../.git/modules/third_party/luil`). 그 안의 `third_party/skia-prep` 629M과 `skia-prep-archives` 170M, `webview2-prep` 14M과 `webview2-prep-archives` 8.9M은 `scripts/fetch_skia.ps1` 등이 내려받는다. 판번은 `third_party/skia-prep*.json`이 고정한다(luil `.gitignore` 주석). 서브모듈 쪽 `build/`는 비어 있다. |
| `S:\Lusain\ahc-audio-manager\third_party\luil\third_party\skia-prep` | 629M | 위와 같은 재다운로드 캐시. 서브모듈마다 하나씩 중복된다. |
| `S:\Lusain\ahc\third_party\luil` | 0 | 초기화되지 않은 서브모듈. |

해석: 작업 영역 크기의 대부분은 `.obj`, `.lib`, `.pdb`, `.ilk`와 서브모듈의 Skia 준비물이 차지한다. 이 넷만 정확히 잡아도 회수 공간의 90% 이상이다 **(로컬 관찰 기반 추정)**.

---

## 2. 등급 정의

**신뢰도**
- **확실 (C)**: 기계적 증거가 모두 맞는다. 묻지 않고 기본 선택한다(그래도 휴지통·확인 단계는 거친다).
- **높음 (H)**: 강한 증거가 있지만 사용자 상태 손실이나 경계 사례 가능성이 있다. 기본 선택하되 표시한다.
- **중간 (M)**: 정황 증거뿐이다(이름, 무시 규칙, 확장자). 기본 해제한다.
- **AI 판정 필요 (A)**: 마커가 없고 내용이 섞여 있다. 기본 해제하며, AI 판정은 '설명과 등급 제안'만 하고 등급을 C로 올리지는 못한다.
- **보호 (P)**: 목록에 보여 주기만 하고 삭제 대상에 넣지 않는다.

**재생성 비용**
- **R0**: 즉시 재생성. 열기나 configure만으로 돌아온다(IDE 캐시, CMake 캐시 등).
- **R1**: 다시 빌드해야 한다(분~시간 단위). 예: .obj, .lib.
- **R2**: 네트워크에서 다시 받아야 한다. 예: FetchContent, vcpkg, Skia prep, conan. → **별도 경고**를 띄우고 기본 해제를 권한다.
- **R3**: 재생성할 수 없다. 사용자 데이터이거나 원본이 사라진 상태다. → P 또는 A.

---

## 3. 규칙 표

### 3.1 CMake

| ID | 규칙 이름 | 조건 | 범주 | 신뢰도 | 재생성 비용 | 근거 |
|---|---|---|---|---|---|---|
| CM-01 | CMake 빌드 트리 (아웃오브소스) | 폴더 D에 `CMakeCache.txt`와 `CMakeFiles/`가 있다. `CMAKE_CACHEFILE_DIR`을 정규화하면 D와 같다(대소문자 무시). `CMAKE_HOME_DIRECTORY`(=S)가 존재하고 `S/CMakeLists.txt`가 있다. S ≠ D이고, S는 D의 하위가 아니다. | 빌드 트리 | C, 단 4장 '트리 내부 검사'를 통과해야 한다 | R1 (안에 `_deps`·`vcpkg_installed`가 있으면 R2) | CMAKE_HOME_DIRECTORY는 "Path to top of source tree"이고 build tree의 CMakeCache.txt를 읽을 때 소스 위치를 찾는 데 쓰인다 [https://cmake.org/cmake/help/latest/variable/CMAKE_HOME_DIRECTORY.html]. 로컬: `cyella/build/vs2026`, `ahc-audio-manager/build/vs2026`, `luil/build/video-vs` |
| CM-02 | 고아 빌드 트리 | CM-01과 같지만 S가 없거나 `CMakeLists.txt`가 없다(소스 이동·삭제). | 빌드 트리 | H | R3에 가깝다. 소스가 없어 재빌드할 수 없으므로 산출물로서의 가치도 낮다. | 같은 문서. 고아 판단은 설계 판단이다 **(추측)**. |
| CM-03 | 복사·이동된 빌드 트리 | `CMakeCache.txt`가 있지만 `CMAKE_CACHEFILE_DIR` ≠ D. | 빌드 트리 | M | R1 | CMake는 캐시 경로가 다르면 재사용을 거부한다 **(추측, 일반 지식)**. |
| CM-04 | 인소스 빌드 | `CMAKE_CACHEFILE_DIR` == `CMAKE_HOME_DIRECTORY`. | 빌드 파일만 | 폴더 삭제 **금지**. 파일 단위로 판정: `CMakeCache.txt`, `CMakeFiles/`, `cmake_install.cmake`, `CTestTestfile.cmake`, 생성된 `*.vcxproj`·`*.slnx`·`Makefile`·`build.ninja`, 그리고 **git 미추적**인 것만 H. | R1 | github/gitignore CMake.gitignore 목록 [https://raw.githubusercontent.com/github/gitignore/main/CMake.gitignore] |
| CM-05 | 프리셋 binaryDir 후보 | `CMakePresets.json`과 `CMakeUserPresets.json`(앞의 것을 암묵적으로 include)을 합친다. 숨김이 아닌 configurePreset마다 `inherits`(앞의 것 우선)를 풀고 매크로를 전개한 `binaryDir`. 상대 경로면 소스 기준으로 해석한다. 생략되면 후보를 만들지 않는다. | 후보 생성 | 디스크에 CM-01 마커가 있으면 C, 없으면 후보에서 제외하거나 M | — | binaryDir·installDir의 상대 경로 해석, 매크로(`${sourceDir}`, `${sourceParentDir}`, `${sourceDirName}`, `${presetName}`, `${generator}`, `${hostSystemName}`, `${fileDir}`, `${dollar}`, `${pathListSep}`, `$env{}`, `$penv{}`, `$vendor{}`), inherits·include 규칙, CMakeUserPresets 암묵 include [https://cmake.org/cmake/help/latest/manual/cmake-presets.7.html] |
| CM-06 | 흔한 빌드 폴더 이름 | `build`, `build-*`, `cmake-build-*`(CLion), `out/build/*`(VS 기본 프리셋), `bld`, `_build`. 바로 아래에 마커가 없다. | 후보 또는 컨테이너 | 그 자체로는 P에 가까운 **컨테이너**. 하위를 따로 판정한다. 마커가 있는 하위만 C. | — | VS 기본 프리셋 `"binaryDir": "${sourceDir}/out/build/${presetName}"` [https://learn.microsoft.com/en-us/cpp/build/cmake-presets-vs?view=msvc-170]. kondo의 CMake 폴더 목록 [https://raw.githubusercontent.com/tbillington/kondo/master/kondo-lib/src/lib.rs]. 로컬 반례: `luil/build` |
| CM-07 | 설치 산출물 (매니페스트 일치) | 빌드 트리의 `install_manifest.txt`에 적힌 파일. 각 경로가 작업 영역 루트 하위이고 git 미추적이다. | 설치 산출물 | H(파일 단위). 파일을 지운 뒤 빈 폴더만 제거한다. | R1 (`cmake --install` 다시 실행) | CMake.gitignore에 `install_manifest.txt`가 있다. 로컬: cyella의 매니페스트 11개 = `bin` 파일 11개 |
| CM-08 | 설치 폴더의 매니페스트 외 파일 | `CMAKE_INSTALL_PREFIX`(또는 프리셋 `installDir`) 아래에 있으나 매니페스트에 없는 파일. | 설치 산출물? | M. 매니페스트는 마지막 install 실행 기록일 뿐이라 이전 설치의 잔재인지, 사용자가 넣은 파일인지 구분할 수 없다. | R1 또는 R3 | installDir은 `CMAKE_INSTALL_PREFIX`로 쓰인다 [https://cmake.org/cmake/help/latest/manual/cmake-presets.7.html] |
| CM-09 | 작업 영역 밖 설치 접두사 | `CMAKE_INSTALL_PREFIX`가 작업 영역 루트 밖이다(예: `C:/Program Files/luil`). | — | P(대상 아님) | — | 로컬: luil `video-vs`, ahc-audio-manager `vs2026` |
| CM-10 | 설치 접두사 = 소스 루트 또는 소스를 포함 | prefix가 S이거나 S의 상위다. | — | P. 매니페스트 파일 단위로만, 그것도 M. | — | 설계 판단 **(추측)** |
| CM-11 | FetchContent | 빌드 트리 안 `_deps/<name>-src`, `-build`, `-subbuild`. 기본값은 `FETCHCONTENT_BASE_DIR=${CMAKE_BINARY_DIR}/_deps`. 캐시에서 `FETCHCONTENT_BASE_DIR`을 읽어 트리 밖에 있으면 따로 후보를 만든다. | 의존성 캐시 | 트리 안이면 C(트리에 포함), 트리 밖이면 H | **R2**. `FETCHCONTENT_FULLY_DISCONNECTED=ON` 환경이면 다시 받지 못한다는 경고를 낸다. | [https://cmake.org/cmake/help/latest/module/FetchContent.html]. `FETCHCONTENT_SOURCE_DIR_<NAME>`가 설정되어 있으면 그 경로는 **로컬 소스**이므로 P. 로컬 관찰 없음(문서 근거만). |
| CM-12 | vcpkg 매니페스트 모드 설치물 | 빌드 트리 안 `vcpkg_installed/`(기본 `${CMAKE_BINARY_DIR}/vcpkg_installed`). 캐시의 `VCPKG_INSTALLED_DIR`이 소스 루트 등을 가리키면 별도 후보로 만든다. | 의존성 캐시 | 트리 안이면 C, 밖이면 H. 클래식 모드 `${VCPKG_ROOT}/installed`는 P(다른 프로젝트와 공유). | **R2** (바이너리 캐시가 있으면 R1에 가깝다) | [https://learn.microsoft.com/en-us/vcpkg/users/buildsystems/cmake-integration] |
| CM-13 | CTest 결과 | **빌드 트리 안의** `Testing/`. 트리 밖 같은 이름은 무시한다. | 테스트 산출물 | C(트리 내) | R1 | CMake.gitignore의 `Testing`. 반례: `ahc-grammar/testing`(추적 소스 26개) |
| CM-14 | compile_commands.json | 빌드 트리 안이면 트리에 포함된다. 소스 루트에 있으면 git 미추적이고 실파일인 경우 M, 추적되면 P, 링크면 링크만 M. | IDE 보조 | C / M / P | R0~R1 | CMake.gitignore, Qt.gitignore(`compile_commands.json`) |
| CM-15 | Ninja 상태 파일 | `.ninja_log`, `.ninja_deps`, `build.ninja`. 빌드 트리 안에만 둔다. 이 파일은 `builddir`에 저장된다. | 빌드 트리 표식 | C(트리에 포함). Ninja 트리의 **보조 마커**로도 쓴다. | R1 | [https://ninja-build.org/manual.html] |
| CM-16 | CMake File API 응답 | 빌드 트리 안 `.cmake/api/v1/{query,reply}`. | 빌드 트리 | C(트리에 포함) | R0 | [https://cmake.org/cmake/help/latest/manual/cmake-file-api.7.html]. 로컬: `cyella/build/vs2026/.cmake/api/v1/query/client-vscode` |
| CM-17 | Qt AUTOGEN 생성물 | 빌드 트리 안 `<target>_autogen/`(`AUTOGEN_BUILD_DIR` 미설정 시 `CMAKE_CURRENT_BINARY_DIR/<target>_autogen`). | 생성 소스 | C(트리에 포함) | R1 | [https://cmake.org/cmake/help/latest/prop_tgt/AUTOGEN_BUILD_DIR.html] |

### 3.2 Visual Studio / MSBuild (vcxproj, VS2010 이후) — 로컬 사례 없음, 문서 근거

| ID | 규칙 이름 | 조건 | 범주 | 신뢰도 | 재생성 비용 | 근거 |
|---|---|---|---|---|---|---|
| VS-01 | `.vs/` 캐시 하위 | `.sln`·`.slnx`·CMakeLists.txt 루트의 `.vs/` 아래 `**/ipch/`, `*.VC.db`, `*.VC.opendb`, `*.opendb`, `Browse.VC.db`, `FileContentIndex/` 등의 DB와 인덱스 | IDE 캐시 | H | R0 (다시 열면 재생성, 인덱싱 시간 소요) | VisualStudio.gitignore "Cache/options directory generated by Visual Studio since 2015" `.vs/`, "Visual C++ cache files" `ipch/ *.opendb *.opensdf *.sdf *.VC.db` [https://raw.githubusercontent.com/github/gitignore/main/VisualStudio.gitignore]. `.vs` 안의 정확한 하위 배치(`.vs/<sln>/v17/ipch`, `Browse.VC.db` 위치)는 공식 문서로 확인하지 못했다 **(추측)**. |
| VS-02 | `.vs/` 사용자 구성 | `.vs/` 안의 `tasks.vs.json`, `launch.vs.json`, `.suo`(`.vs/<sln>/v1x/.suo`) | 사용자 설정 | **P** (기본 보존) | R3 (사용자가 쓴 파일) | "This creates (or opens) the tasks.vs.json file in the .vs folder" [https://learn.microsoft.com/en-us/cpp/build/open-folder-projects-cpp?view=msvc-170]. .suo는 solution options [https://learn.microsoft.com/en-us/cpp/build/reference/project-and-solution-files?view=msvc-170] |
| VS-03 | `.vs/` 통째 | VS-02 파일이 없을 때만 | IDE 캐시 | H. VS-02 파일이 있으면 M. | R0 | MS 문제 해결 안내: "Delete the .vs folder at the root your project" [https://learn.microsoft.com/en-us/cpp/build/cmake-presets-vs?view=msvc-170] |
| VS-04 | 레거시 IntelliSense 캐시 | 솔루션 폴더의 `*.sdf`, `*.opensdf`, `ipch/`(VS2010~2013), `*.ncb`(VS2008 이하), `*.aps` | IDE 캐시 | H (git 미추적일 때) | R0 | .sdf는 "browsing database file … generated by parsing the header files" [https://learn.microsoft.com/en-us/cpp/build/reference/project-and-solution-files?view=msvc-170]. gitignore 목록. IntelliSense 대체 위치는 기본값이 TEMP다 [https://learn.microsoft.com/en-us/visualstudio/ide/reference/options-text-editor-c-cpp-advanced] |
| VS-05 | 솔루션 옵션 `.suo` | 솔루션 폴더의 `*.suo`(레거시 위치) | 사용자 상태 | P(기본). 사용자가 켜면 M. | R3에 가깝다(중단점·열린 창 상태) | 위 문서와 gitignore "User-specific files" |
| VS-06 | `*.vcxproj.user`, `*.user`, `*.rsuser` | — | 사용자 설정 (디버그 인수·작업 폴더) | **P** | R3 | VisualStudio.gitignore "User-specific files" `*.suo *.user *.rsuser`. Learn 문서는 이 파일을 VS2008 이전 프로젝트에서 이전한 "migration user file"로 설명한다. |
| VS-07 | 기본 OutDir 후보 | `.sln` 기준 `$(SolutionDir)$(Configuration)\`(Win32), `$(SolutionDir)$(Platform)\$(Configuration)\`(그 밖). 단 vcxproj·`Directory.Build.props`·`.props`에 `<OutDir>` 재정의가 없을 때. | 최종 산출물 | 디스크 확인(VS-09)과 함께 H. 확인되지 않으면 M. | R1 | 설치된 v180 `Microsoft.Cpp.MSVC.Toolset.Common.props` 41~42행 (`C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Microsoft\VC\v180\`). Learn 문서는 Win32 형태 `$(SolutionDir)$(Configuration)\`만 적는다 [https://learn.microsoft.com/en-us/cpp/build/reference/general-property-page-project?view=msvc-170]. 구버전 툴셋(v100~v140)의 기본값은 검증하지 못했다 **(추측: 동일)**. |
| VS-08 | 기본 IntDir 후보 | 프로젝트 폴더 기준 `$(Configuration)\`(Win32) 또는 `$(Platform)\$(Configuration)\`. SolutionDir가 비었거나 프로젝트 폴더와 같으면 `$(ShortProjectName)\[$(Platform)\]$(Configuration)\`. 이름이 16자를 넘으면 앞 8자와 GUID 8자로 줄인다. | 중간 산출물 | 디스크 확인과 함께 C | R1 | 같은 props 24~37행. Learn: IntDir 기본 `$(Configuration)\` |
| VS-09 | MSBuild 출력 폴더 디스크 확인 | 후보 폴더 안에 `*.tlog/` 폴더(`*.tlog` 파일), `*.lastbuildstate`, `<Proj>.log`(= `$(IntDir)$(MSBuildProjectName).log`)가 있다. | 마커 | 후보를 C/H로 올리는 증거 | — | Build Log 기본값 `$(IntDir)$(MSBuildProjectName).log` [https://learn.microsoft.com/en-us/cpp/build/reference/general-property-page-project?view=msvc-170]. 로컬: CMake가 만든 vcxproj 트리에서 `.tlog` 94·138개, `.lastbuildstate` 11·17개를 관찰했다. |
| VS-10 | OutDir/IntDir 재정의 파싱 | vcxproj의 `<PropertyGroup Condition="'$(Configuration)|$(Platform)'=='…'">`에 있는 `<OutDir>`·`<IntDir>`. 프로젝트 폴더에서 위로 올라가며 **처음 만나는** `Directory.Build.props`(그 안의 `GetPathOfFileAbove` 연쇄 Import 포함). `<Import Project="*.props">`. 매크로 `$(SolutionDir) $(ProjectDir) $(Configuration) $(Platform) $(ProjectName) $(MSBuildProjectName) $(MSBuildThisFileDirectory)`를 전개한다. 전개할 수 없는 속성(조건식·속성 함수)이 남으면 M으로 내리거나, 가능할 때 `msbuild -pp`로 전처리 결과를 쓴다(선택 기능). | 후보 생성 | 후보만. 판정은 VS-09로. | — | Directory.Build.props는 위로 탐색하다 처음 찾은 곳에서 멈추고 Microsoft.Common.props가 일찍 import한다. `msbuild /pp`로 확인할 수 있다 [https://learn.microsoft.com/en-us/visualstudio/msbuild/customize-by-directory]. MSBuild 15(VS2017)부터 자동 import된다 [https://learn.microsoft.com/en-us/visualstudio/msbuild/what-s-new-in-msbuild-15-0]. 따라서 **VS2010~2015 툴링으로만 빌드하는 프로젝트에는 해당하지 않을 수 있다 (추측)**. |
| VS-11 | 중간 산출물 확장자 (트리 안) | VS-08로 확인된 IntDir 안의 `*.obj *.pch *.idb *.pdb(vc*.pdb) *.tlog *.lastbuildstate *.res *.ipch *.iobj *.ipdb *.ilk *.exp *.log *_i.c *_p.c *.manifest *.recipe` | 중간 산출물 | C(폴더 단위로 이미 포함) | R1 | VisualStudio.gitignore 목록. MS "Extensions to Delete on Clean" 개념(Clean은 IntDir에서 지정 확장자와 알려진 출력 삭제) [https://learn.microsoft.com/en-us/cpp/build/reference/general-property-page-project?view=msvc-170] |
| VS-12 | 최종 산출물 확장자 (OutDir 안) | `*.exe *.dll *.lib *.pdb *.ilk *.exp *.map` | 최종 산출물 | git 미추적이면 H. 추적되는 파일이 하나라도 있으면 그 파일은 P, 폴더는 M. | R1 | 위와 같음 |
| VS-13 | 트리 밖 낱개 확장자 | 확인된 출력 폴더 밖의 `*.obj *.pdb *.ilk *.iobj *.ipdb *.idb *.pch *.tlog` | 낱개 잔재 | 미추적이면 M, 추적이면 P | R1 | 설계 판단 |
| VS-14 | 트리 밖 바이너리·라이브러리 | 확인된 출력 폴더 밖의 `*.lib *.a *.dll *.so *.exe *.bin *.zip` | **위험** | A 또는 P(추적이면 P). 소스 트리에 체크인한 서드파티 라이브러리일 수 있다. | R3 | 로컬 반례: cyella `tests/data/git/*.bin`(추적). Qt.gitignore가 `*.dll *.a`를 통째로 무시하는 것도 체크인 감지가 git 기준이어야 하는 이유다. |
| VS-15 | 솔루션 기준 해석 | `.sln`(텍스트: `Project("{GUID}") = "Name", "rel\path.vcxproj", "{GUID}"`)과 `.slnx`(XML, `<Project Path=…>`)를 파싱한다. `SolutionConfigurationPlatforms`에서 Configuration|Platform 쌍을 얻고 SolutionDir = .sln 폴더(끝 `\` 포함)로 둔다. | 후보 생성 | — | — | .sln 정의 [https://learn.microsoft.com/en-us/cpp/build/reference/project-and-solution-files?view=msvc-170]. 로컬 CMake 생성 트리에서 `.slnx`를 확인했다(`cyella.slnx`, `ahc_dubbing_studio.slnx`). |
| VS-16 | 생성된 vcxproj | CMake 빌드 트리 안의 `*.vcxproj`, `*.filters`, `*.slnx`, `ALL_BUILD`, `ZERO_CHECK`, `INSTALL` | 생성물 | C(트리에 포함). 트리 밖 vcxproj는 **소스이므로 P**. | R0 | 로컬 관찰 |
| VS-17 | vcproj (VS2008 이하) | `*.vcproj`, `*.ncb`, `*.suo`(구형) | — | 1차 범위 밖. `*.ncb`만 H, 나머지는 언급만. | — | 프로젝트 파일 이력: "In earlier versions, this file was named Projname.vcproj or Projname.dsp" [https://learn.microsoft.com/en-us/cpp/build/reference/project-and-solution-files?view=msvc-170] |

### 3.3 기타 공통

| ID | 규칙 이름 | 조건 | 범주 | 신뢰도 | 재생성 비용 | 근거 |
|---|---|---|---|---|---|---|
| OT-01 | Qt qmake 생성물 | 미추적인 `moc_*.cpp moc_*.h qrc_*.cpp ui_*.h *.moc object_script.*`, 루트의 `.qmake.stash`, `.qmake.cache`. qmake 섀도 빌드 폴더 `build-*`(Makefile·`.qmake.stash` 포함)는 컨테이너 규칙을 따른다. | 생성 소스 | 미추적이면 H, 추적이면 P. `*.pro.user`, `CMakeLists.txt.user*`는 **P**(사용자 설정). | R1 | [https://raw.githubusercontent.com/github/gitignore/main/Qt.gitignore] |
| OT-02 | conan 2 생성물 | `conanfile.py`·`conanfile.txt`가 있는 루트의 `build/generators/`(cmake_layout 기본). conan이 생성한 `CMakeUserPresets.json`. | 생성물 | generators는 H. `CMakeUserPresets.json`은 conan이 만들었다고 확인될 때만 M, 아니면 P. 사용자 프리셋이 있으면 conan은 생성하지 않는다. | R2 (`conan install` 재실행, 캐시가 있으면 R1) | Conan 2 문서: layout이 있으면 소스 폴더에 CMakeUserPresets.json을 생성하고, 이미 있고 Conan이 만든 것이 아니면 건너뛴다. 기본 generators 폴더는 `build/generators` [https://docs.conan.io/2/reference/tools/cmake/cmaketoolchain.html], [https://docs.conan.io/2/reference/tools/cmake/cmake_layout.html]. conan 로컬 캐시(`~/.conan2`)는 작업 영역 밖이라 P. |
| OT-03 | clangd 인덱스 | `compile_commands.json` 옆의 `.cache/clangd/index/` | IDE 캐시 | H. `.cache/` 안의 다른 하위는 M. | R0 (재인덱싱) | "located in .cache/clangd/index/ next to compile_commands.json" [https://clangd.llvm.org/design/indexing] |
| OT-04 | ccls 캐시 | 루트의 `.ccls-cache/` | IDE 캐시 | H | R0 | 일반 관례 **(추측: 공식 문서 미확인)** |
| OT-05 | ccache | 작업 영역 안 `CCACHE_DIR` 또는 `cache_dir` 지정 폴더만 | 컴파일 캐시 | M. 기본 위치는 작업 영역 밖(`%USERPROFILE%\.ccache` 또는 `%LOCALAPPDATA%\ccache`)이므로 P(범위 밖). | R1 (캐시 손실은 빌드 속도만 잃는다) | [https://ccache.dev/manual/latest.html] |
| OT-06 | Doxygen 출력 | `Doxyfile`의 `OUTPUT_DIRECTORY`(+ `HTML_OUTPUT`, `LATEX_OUTPUT`, 기본 `html/`, `latex/`) | 문서 산출물 | 미추적이고 Doxyfile에서 경로가 확인되면 H, 이름만 맞으면 M | R1 | Doxygen 설정 문서 [https://www.doxygen.nl/manual/config.html#cfg_output_directory] **(이번에 열어 보지 못함, 일반 지식)** |
| OT-07 | CPack 산출물 | 빌드 트리 안 `_CPack_Packages/`, `*.zip *.msi *.exe` 패키지 | 패키지 | 트리 안이면 C. 트리 밖 `dist/` 등은 A. | R1 | CMake.gitignore `_CPack_Packages/`. 반례: ahc `/dist/`(서명된 APK, `.gitignore` 주석) |
| OT-08 | 프로젝트 스크립트가 받는 준비물 | 서브모듈·저장소의 `.gitignore`가 무시하고 이름이 `*-prep`, `*-prep-archives`, `*-tools`이거나 루트에 같은 이름의 `*.json` 고정 파일이 있다(`skia-prep.json` 등). | 의존성 캐시 | H이지만 **R2 경고 등급**, 기본 해제 | **R2** (예: Skia 629M과 170M 재다운로드) | luil `.gitignore` 주석 "scripts/fetch_skia.ps1이 내려받아 푸는 자리… 판번은 … skia-prep*.json이 고정". 일반화 규칙은 **(추측)**이다. 프로젝트별 규칙 파일로 등록하게 하는 편이 낫다. |
| OT-09 | Python·Node 잔재 | `__pycache__/`, `node_modules/`, `.venv/` | 다른 생태계 | `__pycache__`는 H(R0). `node_modules`·`.venv`는 H이지만 R2. | R0/R2 | ahc-audio-manager `.gitignore`. 로컬: `luil/build/video-benchmark/__pycache__` |

### 3.4 보호 규칙 (항상 우선)

| ID | 규칙 이름 | 조건 | 처리 | 근거 |
|---|---|---|---|---|
| PR-01 | git 메타데이터 | `.git` 폴더, `.git/modules`, `.git/worktrees` | 절대 대상 아님 | 당연 |
| PR-02 | 중첩 작업 영역 경계 | `.git` **파일**(`gitdir:`이 `…/.git/worktrees/*` 또는 `…/.git/modules/*`를 가리킴)이나 `.git` 폴더가 있는 하위 폴더. **확인된 빌드 트리의 FetchContent `_deps/*-src` 안에 있는 것은 예외**(R2 의존성 클론). | 상위 산출물 범위에서 잘라 내고 별도 작업 영역으로 재귀 판정. 상위 폴더를 통째로 지우는 것을 금지한다. worktree 정리는 `git worktree remove`를 안내만 한다. | 로컬: `luil/build/wt-*`(`git worktree list`에 나온다), 서브모듈 `cyella/third_party/luil` |
| PR-03 | git 추적 파일 | 해당 저장소(서브모듈이면 서브모듈 자신)에서 `git ls-files -z -- <path>` 결과가 있는 파일 | 그 파일은 P. 그 파일을 포함한 폴더는 통째 삭제 금지, 파일 단위로 강등. | 반례: cyella `tests/data/git/*.bin`, ahc-grammar `testing/*.ts` |
| PR-04 | 미추적·비무시 파일 | 산출물 후보 안에 `git status --porcelain=v1 -z --untracked-files=all`의 `??`(무시되지 않은 새 파일)가 있다 | 후보를 한 단계 강등한다(새로 만든 소스일 수 있음) | 설계 판단 |
| PR-05 | 재분석 지점 | `FILE_ATTRIBUTE_REPARSE_POINT`(정션, 심볼릭 링크, 마운트 지점) | 탐색·크기 합산·대상 삭제 금지. 링크 자체만 M으로 별도 표시한다. 삭제 구현은 `RemoveDirectoryW`로 링크만 없앤다. | 로컬: `ahc-audio-manager/app/{media,pacing,samples}` → `D:\ahc-audio\...` |
| PR-06 | 사용자 설정 파일 | `CMakeUserPresets.json`, `*.vcxproj.user`, `*.user`, `*.suo`, `.vs/**/launch.vs.json`, `.vs/**/tasks.vs.json`, `*.pro.user*`, `CMakeLists.txt.user*`, `*.local.json`, `.claude/`, `.env` | P | VisualStudio.gitignore "User-specific files". Open Folder 문서. 로컬 `.gitignore`들 |
| PR-07 | 소스 루트 자체·조상 | 열린 작업 영역 루트, 그 조상, 각 빌드 트리의 `CMAKE_HOME_DIRECTORY` | P | 설계 판단 |
| PR-08 | 프로젝트 정의 파일 | 빌드 트리 밖의 `CMakeLists.txt`, `*.cmake`, `CMakePresets.json`, `*.sln`, `*.slnx`, `*.vcxproj`, `*.vcxproj.filters`, `*.props`, `*.targets`, `vcpkg.json`, `conanfile.*` | P | 당연 |
| PR-09 | 원천 데이터·초안 | 무시되지만 산출물 규칙에 맞지 않는 것: `.ahc/`, `dist/`, `docs/posts/`, `*.bundle`, `check-output/`, `build/trial` 같은 수동 폴더 | A(설명만, 기본 해제) | 로컬 `.gitignore` 주석 |
| PR-10 | 열려 있는 파일 | 삭제 직전 다른 프로세스가 독점으로 연 `.pdb`, `.ilk`, `.VC.db` | 건너뛰고 보고한다(VS·빌드가 실행 중) | 설계 판단 **(추측)** |

---

## 4. 판정 알고리즘 의사코드

```text
입력: root(작업 영역 루트 또는 상위 스캔 폴더), options{use_git=true, allow_ai=false}
출력: 노드 트리(크기, 범주, 신뢰도, 재생성 비용, 근거 문자열 목록)

norm(p) = 절대경로화 → '/'를 '\'로 → 끝 구분자 제거 → \\?\ 제거 → 대문자화(비교용)

1) 작업 영역 발견 (재귀, 재분석 지점은 건너뜀)
   walk(dir):
     if dir is reparse_point: emit(link_node, M, "링크 – 대상 미탐색"); return
     if exists(dir/.git):                         # 폴더 또는 gitdir: 파일
        if dir under confirmed_build_tree and in _deps/*-src: mark dep_clone
        else: repos.push(dir)                     # 서브모듈·worktree 포함
     if exists(dir/CMakeLists.txt) and (dir is repo root or no parent CMakeLists): workspaces.push(cmake, dir)
     if any(dir/*.sln|*.slnx|*.vcxproj): workspaces.push(msbuild, dir)
     for child in subdirs(dir): walk(child)

2) 빌드 트리 마커 스캔 (이름과 무관하게 전수)
   for each dir D (walk 결과, reparse 제외):
     if exists(D/CMakeCache.txt):
        cache = parse_cache(D/CMakeCache.txt)    # KEY:TYPE=VALUE 줄
        S = cache.CMAKE_HOME_DIRECTORY; C = cache.CMAKE_CACHEFILE_DIR
        if not exists(D/CMakeFiles):          tree(D, M, "캐시만 있음")
        elif norm(C) != norm(D):              tree(D, M, "복사·이동된 캐시")       # CM-03
        elif norm(S) == norm(D):              in_source(D)                          # CM-04
        elif not exists(S/CMakeLists.txt):    tree(D, H, "고아: 소스 없음")          # CM-02
        else:                                 tree(D, C, "마커+소스 일치", src=S)    # CM-01
        보조 정보: generator, CMAKE_INSTALL_PREFIX, FETCHCONTENT_BASE_DIR,
                   VCPKG_INSTALLED_DIR, .cmake/api/v1/reply/index-*.json(가장 큰 이름)
        install_manifest.txt 있으면 → manifest_files(D)
     elif exists(D/build.ninja) and exists(D/.ninja_log): tree(D, H, "Ninja 단독")
     elif has(D, *.tlog dir or *.lastbuildstate):        msbuild_out_candidate(D)

3) 프리셋·MSBuild로 후보 보강 (판정을 올리지는 않음)
   presets = load(CMakePresets.json) + load(CMakeUserPresets.json, implicit include)
   for p in configurePresets where !hidden:
       resolve inherits (앞 항목 우선), include 파일 포함
       bd = expand(p.binaryDir, {sourceDir, sourceParentDir, sourceDirName, presetName,
                                  generator, hostSystemName, fileDir, dollar, pathListSep,
                                  env/penv})                 # $vendor{} 있으면 건너뜀
       if relative(bd): bd = sourceDir/bd
       if exists(bd) and bd not in trees: note(bd, "프리셋 경로이나 마커 없음") → M
       installDir도 같은 방식으로 → install 후보
   for sln in *.sln|*.slnx: for proj in projects(sln): for (cfg,plat) in pairs:
       out = resolve(OutDir) ?? default(plat=="Win32" ? "$(SolutionDir)$(Configuration)\" : "$(SolutionDir)$(Platform)\$(Configuration)\")
       int = resolve(IntDir) ?? default(... ShortProjectName 규칙 ...)
       resolve = vcxproj PropertyGroup(조건 일치) > Import된 props > 첫 Directory.Build.props
       unresolved 토큰이 남으면 → 후보 M, 근거에 "전개 불가 속성" 기록
       if exists(dir) and VS-09 마커: H(OutDir) / C(IntDir)

4) 트리 내부 검사 (C 등급을 유지하는 조건)
   for tree T with grade C/H:
       stop = []
       for node in T (reparse 제외):
           if node has .git and not (T.fetchcontent && node under _deps/*-src): stop.add(node)  # PR-02
           if git_tracked(node): stop.add(node)                                               # PR-03
       if stop nonempty: T를 "통째 삭제 불가"로 표시 → stop 노드를 제외한 형제·자식 단위로 분할
       if 최상위에 *.md|*.ps1|*.py|*.cpp 등 CMake가 만들지 않는 수동 파일 존재:
           근거에 "수동 파일 의심" 추가, 그 파일만 M (트리 나머지는 C 유지)   # (추측: 휴리스틱)
       _deps, vcpkg_installed 하위는 재생성 비용 R2로 따로 표시(트리 등급은 유지)

5) 컨테이너·이름 규칙
   for dir named build|build-*|cmake-build-*|out|bld|_build without own marker:
       container(dir)  # 자체 등급 없음, 크기는 하위 합계
       for child in dir: if child not already classified:
           if child is repo/worktree: P(경계)
           elif ignored(child) and only build-like extensions: M
           else: A  (수동 실험·보고서 가능성)

6) 그 밖의 규칙 적용 (VS-01~06, OT-01~09, CM-11~17), 보호 규칙 PR-* 최종 덮어쓰기
   최종 등급 = min(규칙 등급, 보호 강등)  # P가 항상 이김
   git 미추적 + 무시됨 → 근거 +1(등급 상승 불가), 미추적 + 비무시 → 한 단계 강등

7) AI 보조 (선택)
   A 노드에 대해 요약(경로, 상위 3단계 트리, 확장자 분포, 상위 20개 파일명, .gitignore 해당 줄 주석,
                 mtime 범위)만 보낸다. 파일 내용은 보내지 않는다.
   응답은 {category, suggested_grade ∈ {H,M,P}, reason}. C는 금지. 사용자 확인 없이 선택하지 않는다.

8) 삭제 실행 (판정과 분리)
   - 기본은 휴지통(IFileOperation, FOFX_RECYCLEONDELETE). 영구 삭제는 옵션.
   - 삭제 직전에 다시 확인: 마커 존재, 경로 정규화 일치, reparse 아님, git 추적 없음
   - 폴더 삭제 시 재분석 지점은 링크만 제거하고 대상으로 내려가지 않는다.
   - 설치 산출물은 manifest 파일 단위로 지운 뒤 빈 폴더만 제거한다.
   - 실패(잠김)는 건너뛰고 목록으로 보고한다.
```

git 질의 방법(저장소마다, 서브모듈과 worktree는 각자의 작업 폴더에서 따로 실행)
- 환경: `GIT_OPTIONAL_LOCKS=0`. 인덱스를 갱신하는 명령은 쓰지 않는다.
- 추적 여부: `git -C <repo> ls-files -z --cached -- <relpath>`
- 무시 여부와 근거 줄: `git -C <repo> check-ignore -v -z --stdin`. 여러 경로를 한 번에 넣는다. 출력의 `.gitignore:줄번호` 주석을 근거 문자열로 쓴다.
- 미추적·무시 일괄 조회: `git -C <repo> status --porcelain=v1 -z --ignored=matching --untracked-files=normal`. 무시된 폴더는 `dir/` 한 줄로 끝나 대형 트리를 훑지 않는다.
- worktree 목록: `git -C <repo> worktree list --porcelain`

CMake File API 활용(선택, 정확도 향상)
- 빌드 트리에 `.cmake/api/v1/query/client-workspace-cleaner/query.json`을 두면 다음 configure 때 응답이 생긴다.
- 그러면 codemodel-v2의 `paths.source`·`paths.build`, 대상별 `artifacts[].path`, `install.prefix`·`destinations`, cache-v2를 정확히 얻을 수 있다 [https://cmake.org/cmake/help/latest/manual/cmake-file-api.7.html].
- 단, 쿼리 파일을 쓰는 것은 사용자 빌드 트리에 쓰기를 하는 것이다. 기본은 이미 있는 `reply/`만 읽는다(로컬 cyella에는 VS Code가 만든 응답이 있다).

---

## 5. 구현 메모

- `CMakeCache.txt` 파싱: 줄 형식은 `NAME:TYPE=VALUE`다. `//`와 `#`는 주석이다. 필요한 키는 `CMAKE_HOME_DIRECTORY`, `CMAKE_CACHEFILE_DIR`, `CMAKE_GENERATOR`, `CMAKE_INSTALL_PREFIX`, `CMAKE_CONFIGURATION_TYPES`, `CMAKE_BUILD_TYPE`, `FETCHCONTENT_BASE_DIR`, `VCPKG_INSTALLED_DIR`, `CMAKE_TOOLCHAIN_FILE`이다.
- 크기 계산: 재분석 지점을 제외한다. 하드링크 중복 계산 여부를 표시한다. 큰 트리라 백그라운드 스레드에서 `FindFirstFileExW(FindExInfoBasic, FIND_FIRST_EX_LARGE_FETCH)`로 훑는 것을 권한다 **(추측: 성능 판단)**.
- 같은 서브모듈 준비물(Skia prep 629M)이 cyella와 ahc-audio-manager에 중복되어 있다. 상위 폴더 스캔 모드에서는 "중복 의존성 캐시"로 묶어 보여 주면 효과가 크다 **(제안)**.
- `video-vs/default-text-check`처럼 확인된 트리 안의 정체 불명 하위가 있으므로, 트리 단위 C 등급이어도 UI에서 상위 N개 하위 폴더를 펼쳐 보이게 하는 것을 권한다.

## 6. 출처

- CMake presets: https://cmake.org/cmake/help/latest/manual/cmake-presets.7.html
- CMake FetchContent: https://cmake.org/cmake/help/latest/module/FetchContent.html
- CMake File API: https://cmake.org/cmake/help/latest/manual/cmake-file-api.7.html
- CMAKE_HOME_DIRECTORY: https://cmake.org/cmake/help/latest/variable/CMAKE_HOME_DIRECTORY.html
- AUTOGEN_BUILD_DIR: https://cmake.org/cmake/help/latest/prop_tgt/AUTOGEN_BUILD_DIR.html
- VS CMake presets: https://learn.microsoft.com/en-us/cpp/build/cmake-presets-vs?view=msvc-170
- vcpkg CMake 통합: https://learn.microsoft.com/en-us/vcpkg/users/buildsystems/cmake-integration
- MSBuild General 속성 페이지: https://learn.microsoft.com/en-us/cpp/build/reference/general-property-page-project?view=msvc-170
- 프로젝트·솔루션 파일: https://learn.microsoft.com/en-us/cpp/build/reference/project-and-solution-files?view=msvc-170
- Directory.Build.props: https://learn.microsoft.com/en-us/visualstudio/msbuild/customize-by-directory
- What's new in MSBuild 15: https://learn.microsoft.com/en-us/visualstudio/msbuild/what-s-new-in-msbuild-15-0
- Open Folder: https://learn.microsoft.com/en-us/cpp/build/open-folder-projects-cpp?view=msvc-170
- IntelliSense 대체 위치: https://learn.microsoft.com/en-us/visualstudio/ide/reference/options-text-editor-c-cpp-advanced
- 로컬 VS 설치 props: `C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Microsoft\VC\v180\Microsoft.Cpp.MSVC.Toolset.Common.props`
- gitignore 템플릿: https://raw.githubusercontent.com/github/gitignore/main/VisualStudio.gitignore, https://raw.githubusercontent.com/github/gitignore/main/CMake.gitignore, https://raw.githubusercontent.com/github/gitignore/main/Qt.gitignore
- Ninja 매뉴얼: https://ninja-build.org/manual.html
- clangd 인덱싱: https://clangd.llvm.org/design/indexing
- ccache 매뉴얼: https://ccache.dev/manual/latest.html
- Conan 2: https://docs.conan.io/2/reference/tools/cmake/cmaketoolchain.html, https://docs.conan.io/2/reference/tools/cmake/cmake_layout.html
- kondo: https://raw.githubusercontent.com/tbillington/kondo/master/kondo-lib/src/lib.rs
- 로컬 근거 파일: `S:\Lusain\cyella\CMakePresets.json`, `S:\Lusain\cyella\build\vs2026\CMakeCache.txt`, `S:\Lusain\cyella\build\vs2026\install_manifest.txt`, `S:\Lusain\luil\.gitignore`, `S:\Lusain\luil\build\video-vs\CMakeCache.txt`, `S:\Lusain\luil\build\wt-*\.git`, `S:\Lusain\ahc-audio-manager\.gitignore`, `S:\Lusain\ahc-audio-manager\app\{media,pacing,samples}`(정션), `S:\Lusain\ahc\.gitignore`, `S:\Lusain\ahc-grammar\testing\`

아무것도 지우거나 쓰지 않았고, 보고서 파일도 만들지 않았다.