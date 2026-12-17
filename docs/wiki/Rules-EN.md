# Rules, recovery costs and exclusions

[Home](Home.md) · [한국어](Rules-KO.md) · [Settings and troubleshooting](Settings-EN.md)

## Protect a folder first

Suppose you have hand-edited files in `Atlas\build` and want Plumi to leave that folder alone.

1. Select `build` in the treemap or candidate list. Choose **Exclude** in the details panel.
2. Select **This folder only** and **This workspace**. **All with this name** and **All workspaces** can extend the exclusion to other folders or projects.
3. Check the preview. In this example, the exclusion protects one folder totaling 22.9 MB and removes one candidate.
4. Choose **Add exclusion**. Plumi clears the folder’s checkbox if it was checked. To edit the exclusion later, press `Ctrl+Shift+R` and open **Exclusions**.

![The exclusion preview protects only the build folder in the Atlas workspace](images/en/exclusion.png)

## Read grades and costs together

The **grade** describes the strength of the evidence. The **cost** tells you what it takes to recreate an item.

| Grade | What to look for |
| --- | --- |
| C · Certain | Strong evidence such as matching build markers and paths. Check for files you edited by hand. |
| H · High | The item matches a known output pattern. Check whether it needs reinstalling or downloading. |
| M · Medium | Review the contents. For example, a diagnostic log might be worth keeping. |
| A · Further review | The name alone provides limited evidence. You decide what to keep in this version. |
| P · Protected | Workspace roots, `.git`, project definitions and other protected items cannot be checked. |

- **R0** means immediate regeneration, **R1** a rebuild and **R2** a new download. **R3** means the item cannot be regenerated automatically.
- R2 items such as `node_modules` start unchecked by default. Bulk checks skip items that may contain user-created files.
- Back up local edits inside a FetchContent checkout before cleanup. Plumi does not check for uncommitted Git changes.

## Inspect built-in rules

Open **Rules → Manage Rules and Exclusions → Built-in**. You can also press `Ctrl+Shift+R` to open the manager. Search by name or ID and review the number and size of matches. Of the 30 rules for regular scans, 25 can be toggled. Five protection rules stay on.

![Built-in rules with IDs, grades, costs, matches and descriptions](images/en/rules.png)

| Tool or location | Examples of evidence and output |
| --- | --- |
| CMake, Visual Studio | `CMakeCache.txt`, build trees, intermediate files and `.vs` caches |
| Node.js, web | Package files alongside `node_modules`, generated output in `.next`, `.nuxt`, `.svelte-kit` and `.parcel-cache`, plus `*.tsbuildinfo` |
| Python | `__pycache__` and tool or project markers for `.pytest_cache`, `.mypy_cache` and `.ruff_cache` |
| Rust, Java, Kotlin | Cargo and Maven `target` folders, Gradle `build` folders and the output inside them |
| .NET | Build or NuGet restore files in `bin` and `obj` under C#, F# and Visual Basic projects |
| General folders | `*.tmp`, `*.temp`, `Thumbs.db`, `ehthumbs.db` and caches with a valid `CACHEDIR.TAG` |

In regular scans, temporary files (`FS-01`) and tagged cache folders (`FS-03`) require an **individual check after each scan**. [Quick Cleanup](Quick-Cleanup-EN.md) uses only `QT-01` or `QC-01`, depending on the location.

## Add a cleanup rule

For this example, a tool creates a folder named `scratch-output` each time it runs.

1. Open **Rules → Add Cleanup Rule**. Choose **Folder name** and enter `scratch-output`.
2. Start with the current workspace. Use the preview to decide whether the rule should cover folders with the same name in other projects.
3. Verify the matching paths before saving. To change or disable the rule, open **Cleanup rules** in the manager.

User rules cannot override exclusions or protection rules. You can add exclusions during Quick Cleanup, but user rules cannot expand the scope of that scan.
