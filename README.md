# MkManager

Hub app for the [MealKit Engine](https://github.com/MealKit-Engine/MealKit) tool family: your projects, the engine versions they use, and the MealKit tools, in one window. Free, MIT.

> **Beta (v0.x).** MealKit is under active development: APIs and file formats may change between versions, and projects are moved forward with the upgrade tool. Feedback and bug reports are welcome.

- **Language packs** (Settings > General): installs, updates and removes languages of the editor and the tools from the release index into `<user folder>/languages`.
- **Projects**: recent and favorite projects (the same list the editor keeps), search, create a new project, import a game's folder or a folder of several games (or drag it into the window), open it in its engine's editor, show the folder. Rows show tags (with a filter), the last opened time, a branch other than main and what git hasn't sent. [Change Engine...] lists what the engine's `upgrade_project.ps1 -DryRun` would change first. [Play] (`Ctrl+Enter`: build and run without the editor), [Open in Code Editor] (VS Code, when `code` is on PATH), [Duplicate...], [Save as Template...] (New Project lists it under [My templates]; `--save-template`), [Archive...] and [Size on Disk...] (clears build folders). [Build & Export...] runs the engine's `build.ps1` for this system, web, Android and Windows. New Project has a picker for the registry's source modules (`new_project.ps1 -Modules`; `--modules a,b` on the command line). A project's modules are managed afterwards in the editor's [Modules] window.
- **Mods**: a project's menu has [Mods...] for the mods of the game itself (`<game data>/<project name>/mods`, `src/AppMods.cpp`; `--mods-dialog <folder>` for screen checks). Not the same as a project's source modules.
- **Jobs**: installs, [Get Game...], [Sync] and editor builds run in the background, one after another. The strip at the bottom shows how far they are (bytes, when something is downloaded), [Stop], and [Resume] or [Try Again] afterwards. [Jobs] in the header keeps the last 20 with what they printed.
- **Settings > Engines**: the engines your projects point to, plus folders you add. [Remove from List] takes one off that no listed project uses; its folder stays. [Remove from this PC...] deletes one the Manager installed. Builds an engine's editor when it is missing. Installs engines from the release index (`scripts/install.ps1`: download, SHA-256 check, extract, after checking the free disk space) without building them; [Check Files] and [Repair] compare an installed engine with what was installed and put back what is damaged, older versions and release notes included.
- **Updates itself**: the installed copy downloads a newer Manager from the release index in the background (`install.ps1 stage`, into `manager/.update`) and tries whether it starts; the next start puts it in place (`install.ps1 apply`) and goes on as the new version. It waits while another Manager is open, and a failed update leaves the old one working. **Settings > General**: [Restart Now], and [Update MkManager automatically] to turn it off. A copy from a package manager or a build folder never updates itself.
- **Learn**: links to the manual's tutorials, the sample games of the newest engine (each opens New Project on it) and the release notes of engines, Manager and tools.
- **Support** (Settings): one diagnostics zip for a bug report, the settings, shortcuts and saved panel layouts of the whole suite in one file to move to another PC (no passwords, no folders of this PC), and a proxy for downloads, sync and builds. Nothing is sent anywhere.
- **Tools**: every MealKit tool of the release index (MkAudio, MkUI, MkRender, ...) and every installed one in one list, each with one button: install (matched to an installed engine), update, or open with the project picked above the cards. Update All, [Go Back] to the version before (one is kept), uninstall, and Open with Tool on the selected project (installs first when needed). MealKit-MCP (manifest `kind mcp`) has no window: its button copies the command that adds it to Claude Code for that project.

The Manager does not link the engine. It talks to it only through files and command lines, so one Manager works with every engine version:

| What | Where |
|---|---|
| recent and favorite projects (shared with the editor) | `%LOCALAPPDATA%\MealKit\recent_projects.txt`, `favorite_projects.txt` |
| engines added in the Manager | `%LOCALAPPDATA%\MealKit\engines.txt` |
| the last finished jobs, for [Jobs] and `--jobs` | `%LOCALAPPDATA%\MealKit\manager_jobs.txt` |
| the Manager's own settings | `%LOCALAPPDATA%\MealKit\manager_settings.txt`: `previewReleases on` when preview versions are offered, `autoUpdate off` when the Manager doesn't update itself, `updateFailed <version>` for one it doesn't try again, `proxy <address>` |
| tags and last opened times of projects | `%LOCALAPPDATA%\MealKit\manager_projects.txt` |
| language (no line: the system's), theme, sizes and extra tool folders, shared with the editor and the tools | `%LOCALAPPDATA%\MealKit\editor_settings.txt` (`language`, `theme`, `interfaceScale`, `uiScale`, `wayland`, `toolPath` lines) |
| a project's engine | `mealkit.project`: `engine <folder>`, `engineVersion <version>` |
| an engine | `VERSION`, `build\Editor\bin\MkEditor.exe`, `tools\new_project.ps1`, `tools\upgrade_project.ps1` |
| tools | `%LOCALAPPDATA%\MealKit\tools\<tool>\mealkit-tool.txt` |

When MkEditor is started without `--project`, it starts an installed Manager (`%LOCALAPPDATA%\MealKit\manager\MkManager.exe --engine <that engine>`) instead of its own project manager.

## Build

Windows, Visual Studio 2022 (C++ workload), CMake 3.25+, Ninja:

```bat
build.bat            :: build\windows\bin\MkManager.exe + tests
build.bat install    :: also install to %LOCALAPPDATA%\MealKit\manager
```

Linux (Ubuntu): a C++20 compiler, CMake 3.25+, Ninja and PowerShell 7 (`pwsh`); from the MealKit workspace, `.claude/scripts/mk-build.ps1 -Repo MkManager` builds into `build/linux`. It reads the release index's `linux-x64` entries (`platform` field; an entry without one is `windows-x64`). `pwsh -File scripts/package.ps1` writes `mealkit-manager-<version>-linux-x64.zip`; run from the unzipped folder, the Manager installs itself into `~/.local/share/MealKit/manager` with an application menu entry (`install.ps1 self`; update and `--uninstall` work like on Windows).

Linux packaging: `packaging/aur/mealkit-manager-bin` holds the AUR PKGBUILD for the Linux release zip. After a release `pwsh -File scripts/update_aur.ps1` brings it to the version in the release index (`-Check` only compares).

Other platforms: `cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build/linux && ctest --test-dir build/linux` (`build/<os>`: `linux`, `macos`).

## Command line

```
MkManager [--engine <engine folder>] [--lang <code>]
MkManager --list                                   print engines, projects and tools
MkManager [--engine <folder>] --new <Name> --path <folder> [--template arena|empty|empty2d|coop|racing|<sample repo address or folder>]   create a project without a window (empty: engine 0.7.21+; coop, sample repos: engines with samples.lock)
MkManager --open <project folder>                  open a project in its engine's editor
MkManager (from an unzipped package, SETUP beside it)   install into %LOCALAPPDATA%\MealKit\manager with Start menu + desktop shortcuts, start it
MkManager --releases                               engines in the release index (the published one, or MEALKIT_RELEASE_INDEX: url or path)
MkManager --get <git address> [--path <location>]  clone a game, add it to the list and install the engine version it needs; the same again goes on with a get that was stopped
MkManager --import <folder>                        add a project to the list, or every project inside the folder
MkManager --save-template <project folder> --name <Name>   keep a project as a template; --new <N> --template <Name> starts from it
MkManager --remove-engine <engine folder>          take an engine off the list; its folder stays (refused while a listed project uses it)
MkManager --duplicate <project folder> --name <Name> [--path <folder>]   copy a project under a new name, without builds and git history
MkManager --tags <project folder> ["<tag>, <tag>"]    print or set a project's tags
MkManager --jobs [<number>]                        the window's last finished jobs, newest first; with a number also that one's output
MkManager --sync <project folder> [--mine <file>]... [--received <file>]...   commit my changes, receive, build the game code, push (the project menu's [Sync]); after "conflicts" run again with a choice per file
MkManager --sync-abort <project folder>            give up an open merge
MkManager --install-tool <name>                    install or update a tool from the index into %LOCALAPPDATA%\MealKit\tools\<name> (refused while it or the editor runs)
MkManager --install-engine <version>               download, check and install one into %LOCALAPPDATA%\MealKit\engines\<version>
MkManager --uninstall [--yes]                      remove the installed Manager, its shortcuts and Installed apps entry (engines stay)
MkManager --frames N --capture shot.png            draw N frames, save the last one, quit
```

### Stopping and going on

`--get`, `--sync`, `--install-engine` and `--install-tool` stop on Ctrl+C at the next safe point, as [Stop] does in the window. Doing the same again goes on:

- **Installs** keep the part that was downloaded (`.downloads` beside the installed engines or tools) and ask the server for the rest. The SHA-256 of the whole file is checked as always, and nothing installed is touched before that.
- **`--get`** works in steps that stay (`src/Get.h`): newest version, files, big files (Git LFS, one by one), then the history. Only the step it was stopped in begins again. Until it is finished the folder has `.git/mealkit-get`.
- **`--sync`** (exit code 7, `SYNC stopped`) has my changes committed. If it was already building what it received, this PC goes back to the version that works, and the next sync goes on with the same merge and the choices made in it.

`install.ps1 setup` (compiler, git through winget) can't be stopped from here: Windows shows its own window for it, with a cancel button.

`--drop <folder>` (as if dragged into the window), `--jobs-dialog`, `--ui-scale <percent>` and, each with a project folder, `--change-engine-dialog`, `--duplicate-dialog`, `--archive-dialog`, `--tags-dialog`, `--size-dialog` and `--export-dialog` are for screen checks.

### The release index

`install.ps1` reads `index.json` of MealKit-Releases. Entries under `preview` are used only with `-Preview` (Settings > General > [Get preview versions]). With a public key in `$indexKeys` it reads only an index signed with that key; there is none yet. The engine's `tools/release_index.ps1` writes and signs the index.

Every action is in one command table: Ctrl+P opens the command palette, F1 lists the shortcuts (click one to change it; kept in `shortcuts.txt` in the app's folder), and `--command <name>` / `--palette <text>` drive them from the command line.

## Working on it

- `ctest -R golden` compares the window with the approved pictures in `tests/window`; after a change you meant, `MKKIT_GOLDEN_UPDATE=1 ctest -R golden` and look at the pictures before committing them.

- It doesn't link the engine: it talks to the engine, the editor and the tools only through files and command lines, and calls the engine's own scripts (`tools\new_project.ps1`, `upgrade_project.ps1`, `build.bat`) as they are. A feature those scripts lack is built in the engine first.
- The user folder, tool manifests, module list lines and the live protocol version come from [MealKit-Contract](https://github.com/MealKit-Engine/MealKit-Contract) (`third_party/mkcontract`); change them there and copy a tag in with its `tools/vendor.ps1`.
- Data is in `src/Catalog.*` (no window, under test), running other programs in `src/Job.*` (background jobs: MkKit's `mkkit/Jobs.h`; the window's side of them `src/AppJobs.cpp`), the screen in `src/App.*`. SDL and Dear ImGui stay at the same versions as MkAudio.
- Contributing: see the [MealKit contributing guide](https://github.com/MealKit-Engine/.github/blob/main/CONTRIBUTING.md).

## Third-party

[SDL3](https://github.com/libsdl-org/SDL) (zlib) and [Dear ImGui](https://github.com/ocornut/imgui) (MIT) in `third_party/`, the same versions as MkAudio (plus Fluent UI System Icons in `third_party/fluent-icons` and Pretendard in `third_party/pretendard`, copied next to the exe).
[mkcontract](https://github.com/MealKit-Engine/MealKit-Contract) (MIT) in `third_party/mkcontract/` reads and writes the shared files in the table above, the same code MkEditor uses
(its `docs/CONTRACT.md` is the spec). Update it with that repo's `tools/vendor.ps1 -To third_party/mkcontract`.
[MkKit](https://github.com/MealKit-Engine/MkKit) (MIT) in `third_party/mkkit/` is the suite's theme, widgets, strings and language setting. Change them there and copy a tag in with its `tools/vendor.ps1 -To third_party/mkkit`.

The project list has [Get Game...] (a git address and a folder: `--get`) and a Sync button on every project that lives in a git repository (`--sync`). `--get-dialog` opens the Get Game window for screen checks.

A private repository (or one without push rights) makes `--get`/`--sync` stop with `LOGIN-NEEDED` / `SYNC login-needed` (exit code 6); the screen offers [Sign in to GitHub] (`--login`: `install.ps1 login`, Git Credential Manager's browser sign-in, else `gh auth login`) and runs the action again. `install.ps1 check` reports git too; `install.ps1 setup -Name git|compiler` installs them with winget (the banner's [Install] buttons, Windows). `--login-dialog` is for screen checks.

Big binary files (a game whose `.gitattributes` has `filter=lfs` rules) go through Git LFS, so every PC needs git-lfs (Git for Windows includes it; `install.ps1 check` has an `lfs` line, the banner warns, `--get` and `--sync` stop with a clear message without it, and run `git lfs install --local` themselves). `--get` also pulls the LFS files after the clone. Files marked `lockable` can be locked so two people never edit one: the project menu's [Locks...] window (`--locks-dialog <folder>` for screen checks) lists who holds what and locks/unlocks; the same from a terminal: `--locks <folder>`, `--lockable <folder>`, `--lock <folder> <path>`, `--unlock <folder> <path> [--force]`. Locks live on the git host (GitHub supports them for LFS files); the GitHub LFS quota (1 GB storage, 1 GB bandwidth a month on a free account) is what limits a big game.

A game's change history is the project menu's [History...] window (`--history-dialog <folder>`): the saved steps newest first, the files each one changed, [Restore file] for one file and [Go back to this step] for the whole game. Going back never deletes anything: it commits my unsaved changes first ("Before going back to ..."), then adds a new entry with the old state, so it can be undone the same way; [Sync] shares it. From a terminal: `--history <folder> [<path>] [--limit N]`, `--history-files <folder> <hash>`, `--restore <folder> <hash> [<path>]`.

Review: the project menu's [Share for review...] (`--share <folder> [--title <text>]`, `--share-dialog <folder>` for screen checks) commits my changes, moves them to a branch of their own (`<account>/<title>-<time>`; the main branch here stays where the others left it), pushes it and opens a pull request with `gh` when it is installed and signed in, else prints the link that opens the page for it (`SHARE ok branch=...`, `PR <url>` / `LINK <url>`). On a branch, [Sync] keeps sending to the same branch and pull request. [Back to main] (`--back-to-main <folder>`) commits what is open and returns to the main branch; [Sync] then brings in what was merged.

Settings has a shared build cache: a ccache storage address (`http://host:8080|layout=bazel`, `file:/mnt/team/ccache`, kept as `buildCache` in manager_settings.txt) that every build the Manager starts inherits as `CCACHE_REMOTE_STORAGE` (a value already in the environment wins). Linux/macOS builds use ccache (cmake/MealKit.cmake); MSVC builds on Windows don't, so there it changes nothing.

The header's profile circle (left of Settings) shows the GitHub account git signs in with (its public picture, cached in the user folder; `install.ps1 avatar`) and opens the account window: sign in, sign out (`--logout`, `install.ps1 logout`) and git. `--account-dialog` is for screen checks.

## Third-party notices

`THIRD_PARTY_NOTICES.txt` holds the licenses of everything the program links or ships; every package has it. It is written by
`pwsh -NoProfile -File tools/gen_notices.ps1` from `third_party/<lib>/mealkit.txt` and the libraries' own license files, never by hand.
A new library needs that `mealkit.txt`; the `mkmanager_notices` test fails without it, or when the file is out of date (also after copying in
another version of MkKit or another library of ours).
