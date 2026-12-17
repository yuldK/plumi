# Plumi Wiki 배포 준비 · Preparing the Plumi Wiki

[사용 설명서 원본 · Guide source](wiki/Home.md) · [GitHub Wiki](https://github.com/yuldk/plumi/wiki)

## 한국어

`docs/wiki`에서 페이지와 이미지를 관리합니다. 저장소에서 바로 읽을 수 있도록 원본에는 상대 경로를 사용합니다. 본문은 언어별 네 페이지, 공통 홈과 사이드바로 구성됩니다.

| 작업 | 파일 |
| --- | --- |
| 진입점과 탐색 | `Home.md`, `_Sidebar.md` |
| 한국어 / 영어 | 같은 이름의 `-KO.md` / `-EN.md` |
| 예시 화면 | `images/ko/` / `images/en/` |

저장소 루트에서 PowerShell로 실행하세요.

```powershell
.\scripts\export_wiki.ps1
```

1. 스크립트는 문서 링크와 파일 이름을 검사한 다음 `build/plumi-wiki.zip`을 만듭니다. 원본은 그대로 두고 ZIP 안에서만 문서 링크를 [GitHub Wiki의 페이지 주소](https://docs.github.com/en/communities/documenting-your-project-with-wikis/editing-wiki-content)로 바꿉니다. 그림은 Wiki 저장소의 `images` 폴더에 함께 넣습니다.
2. 게시할 때는 [GitHub의 Wiki 페이지 관리 안내](https://docs.github.com/en/communities/documenting-your-project-with-wikis/adding-or-editing-wiki-pages)에 따라 Wiki를 준비하세요. 첫 페이지가 있으면 `https://github.com/yuldk/plumi.wiki.git`을 별도 폴더에 복제할 수 있습니다.
3. ZIP의 내용을 **Wiki 저장소의 루트**에 맞춰 복사하세요. 기존 `Home.md`와 `_Sidebar.md`가 있으면 변경점을 먼저 비교하세요. 게시 후 홈에서 두 언어의 링크, 이미지와 사이드바를 확인하세요. 스크립트는 원격 저장소에 접근하거나 게시하지 않습니다.

### 화면을 교체할 때

- Windows UI Automation으로 별도 설정의 Plumi 창을 조작합니다. 라이트 테마와 인디고 강조색을 사용하고, `main-dark.png`만 같은 폴더를 다크 테마로 촬영합니다.
- 예시 경로는 `C:\work\PlumiDemo`입니다. 촬영용 빌드에서 빠른 정리 탐색 루트와 드라이브 용량은 예시 값으로 지정했고 휴지통 이동은 비활성화했습니다. 배포 앱에서 개인 브라우저 프로필을 열어 촬영하지 마세요.
- 최근 폴더, 경로 표시줄, 설정 파일, 프로필 이름과 확인 창을 검수하세요. 같은 화면을 두 언어로 촬영하고 이미지 설명도 함께 갱신하세요.

## English

Edit the pages in `docs/wiki`. Each topic has a `-KO.md` and a `-EN.md` file. Screenshots use matching names under `images/ko` and `images/en`. `Home.md` and `_Sidebar.md` provide shared navigation.

Run `.\scripts\export_wiki.ps1` from the repository root. It validates local links and writes `build/plumi-wiki.zip` with [Wiki page links](https://docs.github.com/en/communities/documenting-your-project-with-wikis/editing-wiki-content) and all referenced images. Exporting does not contact GitHub or publish changes.

For publication, [initialize the Wiki](https://docs.github.com/en/communities/documenting-your-project-with-wikis/adding-or-editing-wiki-pages) if necessary and clone `https://github.com/yuldk/plumi.wiki.git` separately. Copy the archive contents to the Wiki checkout root. Compare any existing home page and sidebar before replacing them. After publication, verify the links, sidebar and images in both languages.

Use Windows UI Automation with isolated settings for replacement screenshots. The examples use a light theme with indigo accents and one dark comparison per language. The capture build uses demo roots under `C:\work\PlumiDemo`, sample drive totals and a disabled Recycle Bin operation. Review recent folders, file paths, profiles, dialogs and settings before adding a screenshot.
