# Plumi

[한국어](README.md) · [User guide](docs/wiki/Home.md) · [Build and run](#build-and-run)

**Plumi 0.2.0** helps you see what takes up space on Windows and clean up temporary files, browser caches and build output. Use the treemap to find large folders. Select a candidate to see why Plumi flagged it and what it would take to recreate it.

![Treemap and cleanup candidates for the sample Atlas project](docs/wiki/images/en/main.png)

## Choose a starting point

| Goal | Start with | What you can review |
| --- | --- | --- |
| Clear temporary files or a browser cache | [Quick Cleanup](docs/wiki/Quick-Cleanup-EN.md) | One detected temporary folder or browser profile |
| Find large files in a folder | [Open Folder](docs/wiki/Getting-Started-EN.md) · `Ctrl+O` | File sizes, cleanup candidates and protected items |
| Compare projects | [Find Workspaces](docs/wiki/Getting-Started-EN.md#compare-projects) · `Ctrl+Shift+O` | Disk usage and candidates for each project under a parent folder |
| Keep a folder safe | [Rules → Manage Rules and Exclusions](docs/wiki/Rules-EN.md) · `Ctrl+Shift+R` | The paths an exclusion protects and its effect on the candidate list |

**Quick Cleanup** finds `.tmp`, `.temp`, `.log` and `.dmp` files last modified at least seven days ago in the user and Windows temporary folders. It also finds cache data in the default profile locations for Chrome, Edge, Brave and Firefox. Cookies, browsing history and saved passwords stay out of the plan. Close the browser first.

**Regular scans** use 30 built-in rules for CMake, Visual Studio, Node.js, Python, Rust, JVM and .NET projects, plus general temporary files and caches. [See how each rule works](docs/wiki/Rules-EN.md), including which candidates require individual review or a new download.

## Before you clean up

1. Check the selected paths and total. Regular scans can start with some boxes checked. Quick Cleanup and administrator scans start with all boxes clear.
2. Choose **Move to Recycle Bin** to review the full list. It includes checked items hidden by a search or filter. Pause builds and syncing. Clear any items you want to keep.
3. After you confirm, Plumi rechecks each item and asks Windows to move it to the Recycle Bin. **Windows may permanently delete items that exceed the bin’s capacity.** Read the Windows prompt and check the results.

See [Settings and troubleshooting](docs/wiki/Settings-EN.md) for administrator access, settings recovery and log locations. To switch languages, open **Settings → General → Language** and restart Plumi.

## Build and run

Use Windows x64, Visual Studio 2022 or 2026 with MSVC 19.40 or newer, Windows SDK 10.0.22621.0 or newer, and CMake 4.2 or newer. For Visual Studio 2022, replace `vs2026` with `vs2022` in the presets and paths below.

```powershell
git clone --recurse-submodules https://github.com/yuldk/plumi.git
Set-Location plumi
.\third_party\luil\scripts\fetch_skia.ps1 -Target win-x64 -Configuration Debug,Release
cmake --preset vs2026
cmake --build --preset vs2026-release
.\build\vs2026\src\Release\Plumi.exe
```

For an existing checkout, run `git submodule update --init --recursive` to get [luil](https://github.com/yuldk/luil). See [CMakePresets.json](CMakePresets.json) for all build configurations.

```powershell
cmake --preset vs2026-tests
cmake --build --preset vs2026-tests-release
ctest --preset vs2026-tests-release
.\scripts\check_source_style.ps1
```

- [Command line and settings](docs/wiki/Settings-EN.md#command-line-options) · [Prepare a GitHub Wiki](docs/wiki-publishing.md)
- [Product specification](docs/spec.md) · [UI design](docs/design.md) · [Mockup generator](docs/design/generator/) · [luil integration](docs/luil-requests.md)
- [Research](docs/research.md) · [Review findings and limitations](docs/review.md)

Plumi embeds the [Korean](assets/locales/ko.json) and [English](assets/locales/en.json) catalogs. Keep keys and named arguments in sync. CTest checks for missing entries and arguments. Text handling includes [MIT-licensed code from Cyella](docs/licenses/cyella.md).

The executable also embeds the [app icon](assets/plumi.svg) and [light](assets/plumi-title.svg) and [dark](assets/plumi-title-dark.svg) wordmarks. After editing the icon SVG, use Node.js with `sharp` to run `node scripts/generate_app_icon.js` and refresh the [ICO](assets/plumi.ico).
