# Settings, permissions and troubleshooting

[Home](Home.md) · [한국어](Settings-KO.md) · [Rules and exclusions](Rules-EN.md)

## Change the language and display

Press `Ctrl+,` or use the gear in the top right. Plumi saves changes automatically.

![Settings with language, theme, size basis and default checkbox options](images/en/settings.png)

| Setting | How to use it |
| --- | --- |
| General → Language | Choose **System**, **한국어** or **English** and restart. System uses Korean when the Windows display language is Korean and English otherwise. |
| Display → Theme | Choose System, Light or Dark. A command-line theme override lasts for that session. |
| Display → Size basis | Choose **Size on disk** to compare allocated space or **Logical size** to compare file lengths. |
| Classification | Decide whether review items (M) or items that need a new download (R2) start checked. Both options are off by default. |
| General → Rescan after cleanup | Choose whether to scan again after a move. You can also change this in the confirmation dialog. |

![The same Atlas folder and treemap in dark mode](images/en/main-dark.png)

## If access is denied

Choose **File → Restart as Administrator**. When Plumi cannot read a folder because of permissions, the warning bar and the list of unreadable folders also offer an administrator rescan.

Approve the Windows User Account Control prompt to open a new window and rescan. Cancel to keep the original window and selection. Look for the shield in the new window.

- Administrator scans start with empty checkboxes. Select the items again and check **I reviewed the list** in the confirmation dialog.
- Quick Cleanup reopens a location only if the new account can verify it. Another administrator account may have different browser profiles and exclusions.
- Plumi does not pass a custom `--settings` path to the new window. Check the rules and exclusions before proceeding.

## Troubleshoot a cleanup

| Symptom | What to do |
| --- | --- |
| A checked item is missing from the table | Clear searches and filters, expand collapsed groups and return to **All** in the sidebar. Hidden checks remain in the confirmation list. |
| Move to Recycle Bin is disabled | Check the selected count and warning bar. Plumi must verify the folder on a fixed drive. Wait for scanning or classification to finish. |
| Plumi skipped an item | Pause builds and syncing, close the browser and press `F5`. A new file, a link, `.git` or a change in file size or modification time can cause a skip. |
| You moved something by mistake | Find the item by its original path in the Windows Recycle Bin and choose **Restore**. Permanently deleted items cannot be restored from the bin. |
| A warning reports changed settings or exclusions | Check changes in other windows. Reload settings or reopen Plumi. Cleanup may remain blocked until the latest exclusions can be verified. |

Plumi checks paths and file information immediately before a move. Changes made after that check, or changes that preserve both size and modification time, may escape detection. Back up important files first.

## Find settings and logs

Check **Settings → General → Settings file** for the active path. New installations use `%LOCALAPPDATA%\plumi\settings.json` by default. An existing settings or recovery file can keep an earlier installation’s folder in use so its rules and exclusions remain available.

If Plumi cannot read settings, saved exclusions may be unavailable. Pause cleanup and look for the original file and any `.bad` or `.bad.N` recovery files in the settings folder. Keep the backup and restore missing exclusions before dismissing the warning. Even a partially readable rule list can omit an exclusion you rely on.

Choose **Help → Open Log Folder** to inspect move plans and results. Logs are stored under the settings folder in `logs\delete-YYYYMMDD.jsonl`. Remove account names and private paths before sharing a log.

## Command-line options

```powershell
.\Plumi.exe C:\work\Atlas
.\Plumi.exe C:\work\Projects --folder
.\Plumi.exe --settings=C:\work\demo\settings.json --theme=light --position=80,80
```

| Argument | Effect |
| --- | --- |
| Folder path | Opens that folder. Omit it for the start screen. Quote paths that contain spaces. |
| `--folder` | Looks for multiple workspaces under the given folder. |
| `--settings=path` | Uses a specific settings file. Otherwise Plumi checks the `WSC_SETTINGS_PATH` environment variable, then the default location. Relative paths resolve from the working directory at startup. |
| `--theme=system`, `--theme=light`, `--theme=dark` | Sets the theme for the current session. |
| `--position=x,y` | Places the window at the given physical pixel coordinates instead of the saved position. |

## Useful shortcuts

| Keys | Action |
| --- | --- |
| `Ctrl+O` / `Ctrl+Shift+O` | Open a folder / find workspaces |
| `Ctrl+F` / `Ctrl+Shift+P` | Search candidates / find a command |
| `Space` / `Ctrl+Shift+D` | Toggle checks on selected rows / uncheck all |
| `Ctrl+Shift+R` / `Ctrl+,` | Manage rules and exclusions / open settings |
| `F5` / `Esc` | Rescan / stop a scan in progress |
| `Ctrl+Shift+Delete` / `Ctrl+W` | Open the move confirmation dialog / close the current folder |
