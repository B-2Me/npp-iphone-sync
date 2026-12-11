# NppIphoneSync

A Notepad++ plugin that syncs a notes folder with an iPhone — **no Apple
Developer account required**. The plugin never talks to Apple; it syncs a local
folder with a "remote" folder that your phone can reach through whatever
transport you choose (SMB share, iCloud Drive, Syncthing, ...).

## How it works

```
Notepad++  ⇄  local_dir   ⇄  [SyncEngine]  ⇄  remote_dir  ⇄  iPhone
             (edit here)      two-way merge   (folder the    (via SMB share,
                                             phone can see)  iCloud, Syncthing)
```

The plugin mirrors `local_dir` ↔ `remote_dir` both ways:

- watches both directories (`ReadDirectoryChangesW`, 1.5 s debounce; polling
  fallback when a folder can't be watched)
- syncs on startup, on change, when you save a file inside `local_dir`, and on
  demand via **Plugins → iPhone Sync → Sync now**
- change detection: size + mtime vs. last-sync state (4 s tolerance for
  SMB/FAT timestamp granularity); content hash when both sides differ
- conflicts: **last-writer-wins**, losing copy preserved in
  `local_dir\.conflicts\` — nothing is ever silently lost
- deletions propagate both ways
- log: `%APPDATA%\Notepad++\plugins\config\NppIphoneSync.log`

## Pick your transport

`remote_dir` is just a folder. What makes it reach the phone is your choice:

### SMB share (most private, no cloud)

Share a folder on this PC; the iPhone connects directly.

1. Run `tools\setup-smb-share.ps1` as admin (creates `C:\NppSync`, shares it).
2. Set `remote_dir=C:\NppSync`.
3. iPhone: **Files** → ⋯ → *Connect to Server* → `smb://YOUR-PC` (or Tailscale
   IP — works off-LAN over your tailnet).
4. Edit on iPhone with **Runestone** (free, opens files in place via Files) or
   **FileBrowser** (paid, best SMB client, built-in editor).

Traffic never leaves your LAN/tailnet. Notes live only on your hardware.

### iCloud Drive (least friction, works anywhere)

1. Install *iCloud for Windows*, sign in, enable iCloud Drive.
2. Set `remote_dir=%USERPROFILE%\iCloudDrive\NppSync`.
3. On iPhone, files appear in **Files → iCloud Drive → NppSync**; edit with
   Runestone / Pretext / iA Writer / etc.
4. Privacy: enable **Advanced Data Protection** (Settings → iCloud → ADP) —
   iCloud Drive then syncs end-to-end encrypted, which is materially better
   than a "private" GitHub repo (access-controlled plaintext on GitHub's
   servers).

### Syncthing (E2E, no server, works over internet) — **active setup**

1. Syncthing on the PC shares `remote_dir` folder.
2. iPhone: **Synctrain** (free, open source, 4.9★ — recommended) or
   **Möbius Sync** ($4.99 one-time, closed source, 20 MB free cap). Files
   surface in the Files app via a file-provider extension → edit with
   Runestone etc.
3. Fully encrypted device-to-device; no cloud at all.

Setup sketch: run a Syncthing instance on the PC sharing `remote_dir`
(a dedicated `syncthing.exe --home <dir>` with a pinned
`listenAddresses` port avoids clashing with any existing instance), pair
the phone by device ID, and share the folder. In Synctrain set the PC
peer's address to `tcp://<pc-ip>:<port>` for direct LAN sync; note iOS
only syncs while the app runs, so shorten the folder's rescan interval.

### Git (version history)

Set `remote_dir` to a git working copy and use *Send current file* / sync as
normal; commit/push separately or wrap sync in a script. For real privacy use a
self-hosted remote (Gitea etc.) or git-crypt — a GitHub "private" repo is only
access-controlled, not encrypted from the provider.

### WebDAV (planned, phase 2)

The sync engine already talks to an `IFileStore` interface
(`src/sync/FileStore.h`); a `WebDavStore` implementing PROPFIND/GET/PUT/DELETE
over WinHTTP slots in without touching the merge logic.

## Settings

`Plugins → iPhone Sync → Settings...` opens the INI in Notepad++;
**saving it reloads the plugin config** (no restart needed).

File: `%APPDATA%\Notepad++\plugins\config\NppIphoneSync.ini`

```ini
[sync]
local_dir=C:\Users\you\Documents\NppSync   ; what you edit in NPP
remote_dir=                                 ; folder the phone can reach
auto_sync=1                                 ; watch/poll sync
sync_on_save=1                              ; sync after saving inside local_dir
poll_seconds=30                             ; fallback if dir watch fails; 0=off

exclude=*.tmp,build/                        ; globs never synced ('*','?', trailing '/' = dir)
include=                                    ; if set, ONLY matching files sync

git_auto_commit=0                           ; commit remote_dir changes (if it's a git repo)
git_push=0                                  ; also push after auto-commit
git_commit_message=                         ; empty = 'npp-iphone-sync auto-commit'
```

## Build

Requires MSVC (VS 2022/2026). With the CMake bundled in VS:

```powershell
$cmake = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -A x64
& $cmake --build build --config Release
# -> build\bin64\Release\NppIphoneSync.dll
```

(Any CMake ≥ 3.21 with a VS or Ninja generator works.)

## Deploy

Recommended: double-click `tools\install.cmd` — it asks for elevation once
(UAC) and creates a **junction** from
`C:\Program Files\Notepad++\plugins\NppIphoneSync` to `build\bin64\Release`.
After that, every `cmake --build` output is already "deployed" — just restart
Notepad++.

Alternative: `tools\deploy.ps1` (admin prompt) copies the DLL into the same
plugin folder; use it for a standalone install not tied to the build dir.

Installed Notepad++ only loads plugins from `%ProgramFiles%\Notepad++\plugins`,
so the initial install needs elevation either way.
Restart Notepad++; menu appears under **Plugins → iPhone Sync**.

## Menu commands

| Command                    | What it does                                        |
|----------------------------|-----------------------------------------------------|
| Sync now                   | full two-way merge, status line in the status bar   |
| Send current file to phone | pushes the current file into `remote_dir`           |
| Auto-sync                  | toggle watch/poll/save-triggered syncing            |
| Open remote folder         | Explorer on `remote_dir`                            |
| Settings...                | opens the INI in Notepad++ (save = live reload)     |
| Sync panel                 | dockable status panel: last sync + conflict list     |

## Context-menu integration

**Editor right-click** — add to `%APPDATA%\Notepad++\contextMenu.xml` inside
`<ScintillaContextMenu>` (restart NPP to apply):

```xml
<Item PluginEntryName="iPhone Sync" PluginCommandItemName="Sync now"/>
<Item PluginEntryName="iPhone Sync" PluginCommandItemName="Send current file to phone" ItemNameAs="Send to phone"/>
```

**Explorer right-click → Send to** — drop a shortcut to
`tools\send-to-phone.bat` into `shell:sendto`
(`%APPDATA%\Microsoft\Windows\SendTo`) and it shows up as
"Send to phone" for any file selection (copies into `local_dir`,
per-user, no admin).

## Roadmap / ideas

- `WebDavStore` backend (WinHTTP PROPFIND/GET/PUT) for self-hosted servers
- multiple `local_dir`/`remote_dir` pairs
- publish to the Notepad++ plugins list (nppPluginList)

## License

Plugin interface headers and DLL scaffolding derive from the official
Notepad++ plugin template — GPL-2.0 (see `license.txt`).
