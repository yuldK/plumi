# Windows temporary files and browser caches

[Home](Home.md) · [한국어](Quick-Cleanup-KO.md) · [Regular folder scans](Getting-Started-EN.md)

## Find locations automatically

Choose **Quick Cleanup** on the start screen or **File → Quick Cleanup** while viewing a folder. Plumi lists the default locations it can verify for the current account. Use the path and profile label to distinguish multiple profiles in the same browser.

![Detected temporary folders and browser caches grouped by browser and profile](images/en/quick-cleanup.png)

Click a row or use the arrow keys and press `Enter`. Plumi scans one location at a time. Quick Cleanup locations stay out of Recent Folders.

| Location | What you can check |
| --- | --- |
| User temporary files, Windows temporary files | Individual `.tmp`, `.temp`, `.log` and `.dmp` files last modified **at least seven days ago** |
| Chrome, Microsoft Edge, Brave | One `Cache\Cache_Data` folder in a profile such as `Default` or `Profile 1` |
| Firefox | The `cache2\entries` folder in a profile |

## Clean up one temporary file

![Six files in the temporary folder, with four eligible candidates and no boxes checked](images/en/temp.png)

1. Select **User temporary files**. In this example, four of six files qualify. The recently modified `current.tmp` and the document `notes.txt` are left out.
2. Review the path and size of `preview.tmp` and check just that row. Keep logs and dumps you may need for troubleshooting. Every Quick Cleanup scan starts with all boxes clear.
3. Choose **Move to Recycle Bin**. The example shows one item, `preview.tmp`, totaling 6.6 MB.
4. Check **I reviewed the list** and choose **Move to Recycle Bin**. If Windows asks about permanent deletion, cancel and verify that you can afford to lose the file.

![Quick Cleanup confirmation with one file and the required review checkbox](images/en/quick-review.png)

The temporary folder itself stays in place. [Regular scans](Rules-EN.md) use a different rule for `.tmp` files.

## Clear a browser cache

Close the browser, then verify the profile name and path. The **entire cache data folder** for that profile is a single candidate. Cookies, browsing history and saved passwords are excluded. Sites may download some resources again on your next visit.

- Plumi skips an empty cache or one containing an exclusion, a link or an unreadable item.
- If files appear, disappear or change size or modification time during review, Plumi skips the move. Close the browser and press `F5` to rescan.
- After moving the cache, close the results to choose another location. The browser may create a new cache when it next runs.

## If a location is missing

Plumi looks for the current user’s `%LOCALAPPDATA%\Temp` and the `Temp` folder under the Windows directory. It checks existing default locations on fixed local drives. Custom cache paths and linked folders may be absent. If Windows denies access to the system temporary folder, [restart as administrator](Settings-EN.md) and open Quick Cleanup again.
