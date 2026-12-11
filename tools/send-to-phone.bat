@echo off
:: "Send to" handler: copies each selected file into local_dir.
:: The plugin's SyncEngine merges them into the Syncthing folder.
set "DEST=C:\Users\nates\Documents\NppSync"
for %%F in (%*) do copy /y "%%~F" "%DEST%\" >nul
