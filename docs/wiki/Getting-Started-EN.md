# Scan and clean up a folder

[Home](Home.md) · [한국어](Getting-Started-KO.md) · [Quick Cleanup](Quick-Cleanup-EN.md)

## Choose a folder

Run `Plumi.exe` and choose **Open Folder** (`Ctrl+O`). Any folder will do, including a collection of documents or photos. This walkthrough uses `C:\work\PlumiDemo\Projects\Atlas`.

![Start screen with Open Folder, Quick Cleanup, Find Workspaces and recent folders](images/en/welcome.png)

- Drop a folder onto the window to let Plumi choose a scan mode. Use **Open Folder** to treat the whole folder as one workspace.
- Pin a recent folder to keep it near the top. Removing a recent entry leaves the folder on disk.
- Press `Esc` to stop a scan. Press `F5` to rescan after files change.

## Read the treemap

![The Atlas treemap with build selected and the matching evidence and candidates on the right](images/en/main.png)

1. **Choose a large rectangle** on the left. Its area represents the size of the file or folder. Double-click a folder or press `Enter` to zoom in. Use the path above the map to go back.
2. **Read the details** at the top right. The selected `build` folder takes 22.9 MB. Plumi found `CMakeCache.txt` and `CMakeFiles` and verified that the source path matches this project.
3. **Review the checkboxes** under **Candidates**. Selecting a row updates its details. Use the checkbox to include it in the cleanup plan. Press `Ctrl+F` to search by name or path.
4. **Read the totals** at the bottom. Atlas takes 52.1 MB and its candidates account for 43.5 MB. Only four items totaling 34.9 MB are checked.

`preview\node_modules` starts unchecked because restoring it requires a download. `export.tmp` requires individual review. [Learn about grades and costs](Rules-EN.md).

## Move items to the Recycle Bin

1. Close programs using the files and pause builds and syncing. Clear any items you need or [add an exclusion](Rules-EN.md).
2. Select **Move to Recycle Bin** (`Ctrl+Shift+Delete`) to open the confirmation dialog. **Checked items hidden by a search, filter or collapsed group are included.** Scroll through the whole list.
3. Choose **Cancel** to change the plan. If **I reviewed the list** appears, check it after reviewing the warnings. Choose **Move to Recycle Bin** in the dialog to proceed.

![Confirmation dialog listing the four checked paths and their sizes](images/en/confirm.png)

> Windows may permanently delete items that exceed the Recycle Bin’s capacity. Cancel and review your selection if Windows asks for permanent deletion or you need to keep a file.

Plumi checks paths and file details again before each move. Review the results for moved, skipped, failed or permanently deleted items. Free space may barely change while items remain in the bin. [Troubleshoot skipped files and recovery](Settings-EN.md).

## Compare projects

Choose **Find Workspaces** (`Ctrl+Shift+O`) and open a parent folder such as `C:\work\PlumiDemo\Projects`. Select **All** or a project in the left sidebar to change the scope of the treemap and candidate list.

![Four workspaces with separate size and candidate totals for Atlas, Canvas, Drift and Beacon](images/en/workspaces.png)

Plumi found four projects. Files outside those projects contribute to the total size but are ineligible for cleanup in this mode. To check a general folder for temporary files, close the workspace with `Ctrl+W` and reopen it with **Open Folder**.
