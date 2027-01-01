// MkManager executable: SDL3 window + SDL_Renderer + Dear ImGui (same framework as the MkAudio tool). The actual screen is App.
//   MkManager [--engine <engine folder>] [--lang <code>] [--frames N --capture <png>]   (--new-dialog: open [New Project], --settings / --engines: open Settings at General / Engines, --tools: start on the Tools page, --learn: on the Learn page, --support: Settings at Support)
//   MkManager --list      prints project/engine/tool lists without a window (for tests/scripts)
//   MkManager [--engine <engine>] --new <name> --path <location> [--template arena|empty|empty2d|coop|racing|<sample repo address or folder>] [--modules a,b]   new project without a window (same script as the screen's [New Project])
//   MkManager --get <git address> [--path <location>]       clones a game, adds it to the list and installs the engine version it needs
//   MkManager --sync <project folder> [--mine <file>]... [--received <file>]...   commit my changes, receive, build, push (prints SYNC lines, exit code: Sync.h);
//                  after "conflicts" run it again with a choice per listed file;   --sync-abort <project folder>   gives up an open merge
//   MkManager --import <project folder>                      adds a project folder to the list;   --remove-engine <engine folder>   takes an engine off it (the folder stays)
//   MkManager --save-template <project folder> --name <Name>   keep a project as a starting point; --new <N> --template <Name> uses it
//   MkManager --duplicate <project folder> --name <NewName> [--path <location>]   a copy without builds and git history, under a new name, added to the list
//   MkManager --tags <project folder> [<tag,tag>]             prints a project's tags, or sets them ("" clears them)
//   MkManager --jobs [<number>]                               the window's last finished jobs, or one of them with its output
//   MkManager --open <project folder>                         opens that project in its engine's editor without a window
//   MkManager --releases | --install-engine <version> | --install-tool <name>   the release index (MEALKIT_RELEASE_INDEX) / install from it
//   (run from a downloaded package, with SETUP beside the exe)          installs itself with shortcuts and starts the installed copy (--no-launch: doesn't start it)
//   MkManager --uninstall [--yes]                                 remove the installed Manager, its shortcuts and its Installed apps entry
//   MkManager --version
#include "App.h"
#include "AppShared.h"
#include "Get.h"
#include "History.h"
#include "SelfUpdate.h"
#include "Share.h"
#include "Lfs.h"
#include "ManagerLogo.h"
#include "Theme.h"
#include "Strings.h"
#include "SyncGlue.h"

#include <mkcontract/Files.h>
#include <mkcontract/Project.h>
#include <mkcontract/User.h>


#include <mkkit/Crash.h>
#include <mkkit/SdlApp.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#if defined(_WIN32)
#include <process.h> // _getpid (--uninstall)
#else
#include <unistd.h>
#define _getpid getpid
#endif

namespace {

int printList(const mkmanager::Catalog& catalog) {
    for (const mkmanager::Engine& e : catalog.engines())
        std::printf("engine: %s %s%s\n", e.version.c_str(), e.directory.c_str(), e.editorExe.empty() ? " (editor not built)" : "");
    for (const mkmanager::Project& p : catalog.projects()) {
        const mkmanager::Engine* engine = catalog.engineFor(p);
        std::printf("project: %s %s engine %s%s%s\n", p.valid ? p.name.c_str() : "(missing)", p.directory.c_str(),
                    engine ? engine->version.c_str() : "(not found)", p.favorite ? " favorite" : "",
                    catalog.needsUpgrade(p) ? " upgrade" : "");
    }
    for (const mkmanager::Tool& t : catalog.tools())
        std::printf("tool: %s %s protocol %u %s%s\n", t.name.c_str(), t.version.c_str(), t.protocol, t.exe.c_str(),
                    t.protocol != mkmanager::kLiveProtocol ? " (protocol differs)" : "");
    std::fflush(stdout);
    return 0;
}

// --new: same as [New Project] on the screen (the first engine's new_project.ps1; on success, to the top of the recent list)
int newProject(mkmanager::Catalog& catalog, const std::string& name, const std::string& path, const std::string& projectTemplate, const std::string& modules) {
    if (catalog.engines().empty()) {
        std::printf("No engine found (use --engine <folder>)\n");
        return 1;
    }
    const mkmanager::Engine& engine = catalog.engines()[0];
    std::vector<std::string> args = {"-Name", name, "-Path", path};
    if (!projectTemplate.empty()) args.insert(args.end(), {"-Template", projectTemplate}); // engines from 0.7.21
    if (!modules.empty()) args.insert(args.end(), {"-Modules", modules});                  // comma-separated source module names
    std::string output;
    const int code = mkmanager::runProcess(mkmanager::powershellArgs(mkcontract::joinPath(engine.directory, "tools/new_project.ps1"), args), output);
    std::printf("%s", output.c_str());
    if (code != 0) {
        std::printf("new project failed (exit code %d)\n", code);
        return 1;
    }
    catalog.addRecent(mkcontract::joinPath(path, name));
    std::printf("created %s with engine %s\n", mkcontract::joinPath(path, name).c_str(), engine.version.c_str());
    return 0;
}

// --open: same as [Open in Editor] on the screen
int openProject(const mkmanager::Catalog& catalog, const std::string& directory) {
    mkmanager::Project project;
    if (!mkmanager::readProject(directory, project)) {
        std::printf("%s has no mealkit.project\n", directory.c_str());
        return 1;
    }
    bool byVersion = false;
    const mkmanager::Engine* engine = catalog.engineFor(project, &byVersion);
    if (!engine || engine->editorExe.empty()) {
        std::printf("engine of %s not found or its editor is not built\n", project.name.c_str());
        return 1;
    }
    if (byVersion) { // same as the screen: the engine line follows the engine found by version
        if (!mkmanager::setProjectEngine(project.directory, engine->directory)) return 1;
        std::printf("engine line of %s now %s\n", project.name.c_str(), engine->directory.c_str());
    }
    std::string error;
    if (!mkmanager::launchDetached({engine->editorExe, "--project", project.directory}, error)) {
        std::printf("cannot start the editor: %s\n", error.c_str());
        return 1;
    }
    mkmanager::ProjectRecords().setOpened(project.directory, static_cast<long long>(std::time(nullptr)));
    std::printf("opened %s with %s\n", project.name.c_str(), engine->editorExe.c_str());
    return 0;
}

// --releases / --install-engine <version>: same as the [Engines] tab's install list and [Install] (scripts\install.ps1 beside the exe)
int installCommand(const std::string& version, const std::string& tool) {
    const std::string index = mkmanager::releaseIndex();
    if (index.empty()) {
        std::printf("No release index yet (set MEALKIT_RELEASE_INDEX)\n");
        return 1;
    }
    const char* base = SDL_GetBasePath();
    const std::string script = std::string(base ? base : "") + "install.ps1";
    std::vector<std::string> args = {"list", "-Index", index};
    if (!tool.empty()) args = {"tool", "-Index", index, "-Name", tool, "-Root", mkmanager::toolsRoot()};
    else if (!version.empty()) args = {"engine", "-Index", index, "-Version", version, "-Root", mkmanager::enginesRoot()};
    std::string output;
    const int code = mkmanager::runLong(mkmanager::powershellArgs(script, args), output, mkkit::StopMode::Ask);
    if (!tool.empty()) {
        std::printf("%s", output.c_str());
        return code;
    }
    if (version.empty()) {
        if (code != 0) std::printf("%s", output.c_str());
        for (const mkmanager::Release& r : mkmanager::parseReleaseList(output))
            std::printf("release: %s %llu %s\n", r.version.c_str(), r.size, r.url.c_str());
        for (const mkmanager::ToolRelease& t : mkmanager::parseToolReleases(output))
            std::printf("tool: %s %s protocol %u\n", t.name.c_str(), t.version.c_str(), t.protocol);
        return code;
    }
    std::printf("%s", output.c_str());
    const std::string folder = mkmanager::installedFolder(output);
    if (code != 0 || folder.empty()) return 1;
    mkmanager::Catalog().addEngine(folder);
    std::printf("engine %s added to the engine list\n", version.c_str());
    return 0;
}

// --login: sign in to GitHub for git (install.ps1 login); the credential stays with git's own helper, the Manager never sees it
// --logout: sign out of GitHub for git (install.ps1 logout)
int logoutCommand() {
    const char* base = SDL_GetBasePath();
    std::string output;
    const int code = mkmanager::runProcess(mkmanager::powershellArgs(std::string(base ? base : "") + "install.ps1", {"logout"}), output);
    std::printf("%s", output.c_str());
    return code == 0 ? 0 : 1;
}

int loginCommand(const std::string& codeFile) {
    std::vector<std::string> loginArgs = {"login"};
    if (!codeFile.empty()) loginArgs.insert(loginArgs.end(), {"-Out", codeFile});
    const char* base = SDL_GetBasePath();
    std::string output;
    const int code = mkmanager::runLong(mkmanager::powershellArgs(std::string(base ? base : "") + "install.ps1", loginArgs), output);
    std::printf("%s", output.c_str());
    return code == 0 ? 0 : 1;
}

// --get: gets a game repository (the same as the screen's [Get Game]) into <location>/<repository name>, adds it to the project list, and installs
// the engine version its mealkit.project asks for when this PC doesn't have exactly that one (collaboration design: notes/archive/COLLABORATION_PROPOSAL).
// Stopped or cut off, the same command goes on (Get.h); exit code 7 when it was stopped
int getGame(mkmanager::Catalog& catalog, const std::string& address, const std::string& location) {
    const std::string name = mkmanager::repoFolderName(address);
    if (name.empty()) {
        std::printf("cannot make a folder name from %s\n", address.c_str());
        return 1;
    }
    const std::string destination = mkcontract::joinPath(location, name);
    SDL_setenv_unsafe("GIT_TERMINAL_PROMPT", "0", 1); // no hidden password question: a private repository fails with a message instead of waiting
    // Games keep big files with Git LFS: without git-lfs the clone would hold pointer text instead of the files
    if (!mkmanager::lfsAvailable(mkmanager::runProcess)) {
        std::printf("git-lfs isn't installed on this PC (Git for Windows includes it; Linux: install the git-lfs package). Install it, then get the game again.\n");
        return 1;
    }
    const auto stopped = [&] {
        std::printf("stopped. Get the game again to go on\n");
        return 7;
    };
    mkmanager::GetHooks hooks;
    hooks.run = mkmanager::runProcess;
    hooks.runLong = [](const std::vector<std::string>& args, std::string& output) { return mkmanager::runLong(args, output); };
    hooks.stopped = mkmanager::stopWanted;
    const mkmanager::GetResult got = mkmanager::getGame(address, destination, hooks);
    if (got.state == mkmanager::GetState::Stopped) return stopped();
    if (got.state != mkmanager::GetState::Done) {
        std::printf("%s\n", got.detail.c_str());
        if (got.state != mkmanager::GetState::LoginNeeded) return 1;
        std::printf("LOGIN-NEEDED\n"); // the screen offers [Sign in to GitHub] and tries again
        return 6;
    }
    catalog.addRecent(destination);
    mkmanager::Project project;
    if (!mkmanager::readProject(destination, project)) {
        mkmanager::finishGet(destination);
        std::printf("got %s, but it has no mealkit.project\n", destination.c_str());
        return 1;
    }
    catalog.load();
    const mkmanager::Engine* engine = catalog.engineFor(project);
    const bool exact = engine && (project.engineVersion.empty() || engine->version == project.engineVersion);
    if (!exact && !project.engineVersion.empty()) {
        std::printf("engine %s is needed, installing it\n", project.engineVersion.c_str());
        if (installCommand(project.engineVersion, std::string()) != 0) {
            if (mkmanager::stopWanted()) return stopped();
            std::printf("the game is in %s, but engine %s couldn't be installed\n", destination.c_str(), project.engineVersion.c_str());
            return 1;
        }
        catalog.load();
    }
    mkmanager::finishGet(destination);
    std::printf("got %s (engine %s)\n", destination.c_str(), project.engineVersion.c_str());
    return 0;
}

// --import: a project folder (or its mealkit.project) into the list, as dragging it into the window does
int importProject(mkmanager::Catalog& catalog, const std::string& path) {
    mkmanager::Project project;
    if (!mkmanager::readProject(mkmanager::droppedProject(path), project)) {
        std::vector<std::string> found = mkmanager::findProjects(path); // a folder of games
        if (found.empty()) {
            std::printf("%s has no mealkit.project\n", path.c_str());
            return 1;
        }
        if (found.size() > mkcontract::kMaxRecent) found.resize(mkcontract::kMaxRecent);
        for (auto it = found.rbegin(); it != found.rend(); ++it) catalog.addRecent(*it);
        for (const std::string& dir : found) std::printf("imported %s\n", dir.c_str());
        return 0;
    }
    catalog.addRecent(project.directory);
    std::printf("imported %s: %s\n", project.name.c_str(), project.directory.c_str());
    return 0;
}

// --duplicate: the screen's [Duplicate...] runs this as a job. Exit code 7 when it was stopped
int duplicateProject(mkmanager::Catalog& catalog, const std::string& folder, const std::string& name, const std::string& location) {
    mkmanager::Project project;
    if (!mkmanager::readProject(folder, project)) {
        std::printf("%s has no mealkit.project\n", folder.c_str());
        return 1;
    }
    const mkmanager::Engine* engine = catalog.engineFor(project);
    const std::string script = engine ? mkcontract::joinPath(engine->directory, "tools/rename_project.ps1") : std::string();
    if (!engine || project.engine.empty() || !mkcontract::pathExists(script)) {
        std::printf("the engine of %s is needed for a copy: its script gives the copy its name\n", project.name.c_str());
        return 1;
    }
    if (!mkmanager::validGameName(name.c_str())) {
        std::printf("--name starts with a letter and has only letters, digits and _\n");
        return 1;
    }
    const std::string target = mkcontract::joinPath(mkcontract::normalizeDirectory(location.empty() ? mkcontract::joinPath(project.directory, "..") : location), name);
    std::string error;
    const auto progress = [](std::uint64_t done, std::uint64_t total) { mkkit::reportProgress({done, total, -1.0f, mkmanager::trn("Copying")}); };
    if (!mkmanager::copyProject(project.directory, target, mkmanager::stopWanted, progress, error)) {
        std::printf("%s\n", error.c_str());
        return mkmanager::stopWanted() ? 7 : 1;
    }
    mkkit::reportCommit();
    // A relative engine line leads elsewhere from another place
    mkmanager::Project copy;
    if (mkmanager::readProject(target, copy) && !mkmanager::sameDirectory(copy.engine, project.engine)) mkmanager::setProjectEngine(target, engine->directory);
    std::string output;
    const int code = project.name == name ? 0 : mkmanager::runProcess(mkmanager::powershellArgs(script, {"-Project", target, "-Name", name}), output);
    std::printf("%s", output.c_str());
    catalog.addRecent(target);
    if (code != 0) {
        std::printf("the copy is in %s, but it still has the name %s\n", target.c_str(), project.name.c_str());
        return 1;
    }
    std::printf("duplicated %s to %s\n", project.name.c_str(), target.c_str());
    return 0;
}

// --save-template: the project as a starting point for new ones, without its builds and history
int saveTemplate(mkmanager::Catalog& catalog, const std::string& folder, const std::string& name) {
    mkmanager::Project project;
    if (!mkmanager::readProject(folder, project)) {
        std::printf("%s has no mealkit.project\n", folder.c_str());
        return 1;
    }
    const mkmanager::Engine* engine = catalog.engineFor(project);
    if (!engine || project.engine.empty()) {
        std::printf("the engine of %s is needed: it names the projects made from the template\n", project.name.c_str());
        return 1;
    }
    if (!mkmanager::validGameName(name.c_str())) {
        std::printf("--name starts with a letter and has only letters, digits and _\n");
        return 1;
    }
    const std::string target = mkcontract::joinPath(mkmanager::templatesRoot(), name);
    std::string error;
    const auto progress = [](std::uint64_t done, std::uint64_t total) { mkkit::reportProgress({done, total, -1.0f, mkmanager::trn("Copying")}); };
    std::error_code ec;
    std::filesystem::create_directories(mkcontract::pathOf(mkmanager::templatesRoot()), ec);
    if (!mkmanager::copyProject(project.directory, target, mkmanager::stopWanted, progress, error)) {
        std::printf("%s\n", error.c_str());
        return mkmanager::stopWanted() ? 7 : 1;
    }
    mkmanager::setProjectEngine(target, engine->directory);
    std::printf("saved %s as the template %s\n", project.name.c_str(), name.c_str());
    return 0;
}

// --tags <folder> [<tag,tag>]
int tagsCommand(const std::string& folder, const std::string* tags) {
    mkmanager::ProjectRecords records;
    const std::string directory = mkcontract::normalizeDirectory(folder);
    if (tags) return records.setTags(directory, mkmanager::parseTags(*tags)) ? 0 : 1;
    records.load();
    const mkmanager::ProjectRecord* r = records.find(directory);
    std::printf("%s\n", r ? mkmanager::joinTags(r->tags).c_str() : "");
    return 0;
}

// --remove-engine: off the list, the folder stays
int removeEngine(mkmanager::Catalog& catalog, const std::string& folder) {
    for (const mkmanager::Engine& e : catalog.engines()) {
        if (!mkmanager::sameDirectory(e.directory, folder)) continue;
        const std::vector<std::string> users = catalog.projectsUsing(e);
        for (const std::string& name : users) std::printf("%s uses it\n", name.c_str());
        if (!users.empty()) return 1;
        catalog.removeEngine(folder);
        std::printf("took engine %s off the list, its folder stays: %s\n", e.version.c_str(), folder.c_str());
        return 0;
    }
    std::printf("%s is not in the engine list\n", folder.c_str());
    return 1;
}

// --jobs: the last finished jobs of the window, newest first; --jobs <number> also prints that one's output (1 = the newest)
int printJobs(int number) {
    mkkit::Jobs jobs;
    jobs.keepHistory(mkmanager::jobsFile());
    int i = 0;
    for (const mkkit::JobRecord& r : jobs.history()) {
        if (++i != number && number > 0) continue;
        std::printf("%d %s %s (%.0f s)\n", i, r.outcome == mkkit::JobOutcome::Done ? "done" : r.outcome == mkkit::JobOutcome::Stopped ? "stopped" : "failed", r.label.c_str(),
                    r.seconds);
        if (number > 0) std::printf("%s", r.output.c_str());
    }
    return number > i ? 1 : 0;
}

// --sync / --sync-abort: the screen's [Sync] runs this as a job (the same code, a process of its own), scripts can too
int syncCommand(const std::string& folder, const std::map<std::string, bool>& choices, bool abort) {
    mkmanager::Sync sync = mkmanager::makeProjectSync(folder);
    SDL_setenv_unsafe("GIT_TERMINAL_PROMPT", "0", 1); // a private repository without a login fails with a message instead of waiting for a password
    mkmanager::SyncResult result = abort ? sync.abort() : choices.empty() ? sync.start() : sync.resolve(choices);
    std::printf("%s", mkmanager::formatSyncResult(result).c_str());
    return mkmanager::syncExitCode(result.state);
}

// --locks / --lock / --unlock / --lockable: the Locks window runs these as jobs (Git LFS file locks; the same sign-in as pushing)
//   --locks <folder>              LOCK<TAB>mine|other<TAB>path<TAB>owner per lock
//   --lock <folder> <path>        takes the lock; --unlock <folder> <path> [--force] gives it back
//   --lockable <folder>           PATH <file> per file marked lockable in .gitattributes
// --share <folder> [--title <text>] / --back-to-main <folder>: my work on a branch with a pull request, and back to the main branch
int shareCommand(bool back, const std::string& folder, const std::string& title) {
    SDL_setenv_unsafe("GIT_TERMINAL_PROMPT", "0", 1);
    mkmanager::Share share(folder, mkmanager::runProcess);
    const mkmanager::ShareResult result = back ? share.backToMain() : share.share(title);
    std::printf("%s", mkmanager::formatShare(result).c_str());
    return result.ok ? 0 : result.loginNeeded ? 6 : 1;
}

// --history <folder> [<path>] [--limit N] / --history-files <folder> <hash> / --restore <folder> <hash> [<path>]
int historyCommand(const std::string& what, const std::string& folder, const std::string& arg1, const std::string& arg2, int limit) {
    mkmanager::History history(folder, mkmanager::runProcess);
    std::string error;
    bool ok = false;
    if (what == "list") {
        std::vector<mkmanager::HistoryEntry> entries;
        ok = history.list(limit, arg1, entries, error);
        if (ok) std::printf("%s", mkmanager::formatHistory(entries).c_str());
    } else if (what == "files") {
        std::vector<mkmanager::HistoryChange> files;
        ok = history.changes(arg1, files, error);
        if (ok) std::printf("%s", mkmanager::formatChanges(files).c_str());
    } else {
        ok = history.restore(arg1, arg2, error);
    }
    if (!ok) std::printf("%s\n", error.c_str());
    return ok ? 0 : 1;
}

int lockCommand(const std::string& what, const std::string& folder, const std::string& path, bool force) {
    SDL_setenv_unsafe("GIT_TERMINAL_PROMPT", "0", 1);
    mkmanager::LfsLocks locks(folder, mkmanager::runProcess);
    std::string error;
    if (what == "lockable") {
        for (const std::string& file : locks.lockable()) std::printf("PATH %s\n", file.c_str());
        return 0;
    }
    bool ok = false;
    if (what == "list") {
        std::vector<mkmanager::LfsLock> list;
        ok = locks.list(list, error);
        if (ok) std::printf("%s", mkmanager::formatLocks(list).c_str());
    } else if (what == "lock") {
        ok = locks.lock(path, error);
    } else {
        ok = locks.unlock(path, force, error);
    }
    if (!ok) {
        std::printf("%s\n", error.c_str());
        if (mkmanager::needsLogin(error)) std::printf("LOGIN-NEEDED\n");
        return mkmanager::needsLogin(error) ? 6 : 1;
    }
    return 0;
}

// A downloaded Manager package (scripts\package.ps1) has a SETUP file beside the exe. Run from there, the Manager installs itself into
// <user folder>\manager with its Start menu and desktop shortcuts (install.ps1 self), starts the installed copy and quits.
// Returns -1 when this isn't a package run (go on normally), otherwise the exit code.
int setupFromPackage(bool launch) {
    const char* base = SDL_GetBasePath();
    const std::string from = mkcontract::normalizeDirectory(base ? base : "");
    const std::string to = mkcontract::joinPath(mkmanager::userDirectory(), "manager");
    if (from.empty() || !SDL_GetPathInfo(mkcontract::joinPath(from, "SETUP").c_str(), nullptr) || mkcontract::sameDirectory(from, to)) return -1;
    std::string output;
    const int code = mkmanager::runProcess(mkmanager::powershellArgs(mkcontract::joinPath(from, "install.ps1"), {"self", "-From", from, "-To", to}), output);
    std::printf("%s", output.c_str());
    if (code != 0) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "MkManager", ("Installing MkManager failed.\n\n" + output).c_str(), nullptr);
        return 1;
    }
    if (!launch) return 0;
    std::string error;
    if (!mkmanager::launchDetached({mkcontract::joinPath(to, std::string("MkManager") + mkmanager::kExeSuffix)}, error)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "MkManager", ("Cannot start the installed MkManager: " + error).c_str(), nullptr);
        return 1;
    }
    return 0;
}

// A newer Manager that was downloaded the last time (SelfUpdate.h) goes in place before the window shows, and starts with this one's arguments.
// true: it did, this process is done. Whatever goes wrong, this version starts as usual
bool applyStagedUpdate(int argc, char** argv) {
    if (!mkmanager::installedCopy()) return false;
    const mkmanager::StagedUpdate staged = mkmanager::stagedUpdate();
    if (!mkmanager::shouldApply(staged, MKMANAGER_VERSION, mkmanager::updateChoice())) return false;
    std::string output;
    const int code = mkmanager::runProcess(mkmanager::powershellArgs(mkmanager::installerScript(), {"apply", "-To", mkmanager::managerFolder(), "-CallerPid",
                                                                                                    std::to_string(static_cast<unsigned long>(_getpid()))}),
                                           output);
    if (code == mkmanager::kUpdateWaits) return false;
    if (code != 0) {
        mkmanager::writeSetting("updateFailed", staged.version); // not at every start again; Settings > General still offers it
        std::printf("%s", output.c_str());
        return false;
    }
    std::vector<std::string> args = {mkmanager::managerExe()};
    args.insert(args.end(), argv + 1, argv + argc);
    args.push_back("--updated");
    std::string error;
    return mkmanager::launchDetached(args, error);
}

// An update renames the running exe to MkManager.old.exe (MkManager.old on Linux; install.ps1 update); the next start deletes it
void removeOldExe() {
    const char* base = SDL_GetBasePath();
    if (!base) return;
    std::error_code ec;
    std::filesystem::remove(mkcontract::pathOf(mkcontract::joinPath(base, std::string(mkcontract::kManagerExe) + ".old" + mkmanager::kExeSuffix)), ec);
}

// --uninstall (Windows "Installed apps" runs it): asks, then a detached install.ps1 uninstall waits for this process to quit and removes
// the shortcuts, the uninstall entry and the Manager folder. Engines, tools and the user lists stay (--yes: no question, for tests)
int uninstallManager(bool assumeYes) {
    const std::string to = mkcontract::joinPath(mkmanager::userDirectory(), "manager");
    if (!assumeYes) {
        const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Uninstall"},
                                                    {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"}};
        const std::string text = "Remove MkManager, its shortcuts and " + to +
                                 "?\n\nInstalled engines, tools and your projects are kept (" + mkmanager::userDirectory() + ").";
        const SDL_MessageBoxData box = {SDL_MESSAGEBOX_WARNING, nullptr, "MkManager", text.c_str(), 2, buttons, nullptr};
        int pressed = 0;
        if (!SDL_ShowMessageBox(&box, &pressed) || pressed != 1) return 1;
    }
    const char* base = SDL_GetBasePath();
    // A copy of the script in the temp folder runs it, since the Manager folder (and the script in it) is being deleted
    const std::filesystem::path script = std::filesystem::temp_directory_path() / "mealkit-manager-uninstall.ps1";
    std::error_code ec;
    std::filesystem::copy_file(mkcontract::pathOf(mkcontract::joinPath(base ? base : "", "install.ps1")), script,
                               std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        std::printf("cannot copy install.ps1: %s\n", ec.message().c_str());
        return 1;
    }
    std::string error;
    if (!mkmanager::launchDetached(mkmanager::powershellArgs(mkcontract::utf8Of(script),
                                                             {"uninstall", "-To", to, "-WaitPid", std::to_string(static_cast<unsigned long>(_getpid()))}),
                                   error)) {
        std::printf("cannot start the uninstaller: %s\n", error.c_str());
        return 1;
    }
    std::printf("uninstalling %s\n", to.c_str());
    return 0;
}

// Window placement kept between runs: manager_window.txt in the user folder ("x y w h maximized" keys, Manager only)
struct Placement {
    int x = 0, y = 0, w = 0, h = 0;
    bool maximized = false;
    bool valid() const { return w >= 400 && h >= 300; }
};

std::string placementPath() { return mkcontract::userPath("manager_window.txt"); }

Placement loadPlacement() {
    Placement p;
    const std::string path = placementPath();
    if (path.empty()) return p;
    auto key = [&](const char* name) { return std::atoi(mkcontract::readKey(path, name).c_str()); };
    p.x = key("x");
    p.y = key("y");
    p.w = key("w");
    p.h = key("h");
    p.maximized = key("maximized") != 0;
    return p;
}

// The normal (not maximized/minimized) placement, called on every move/resize so maximizing keeps the size it returns to
void trackPlacement(SDL_Window* window, Placement& normal) {
    if (SDL_GetWindowFlags(window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN)) return;
    SDL_GetWindowSize(window, &normal.w, &normal.h);
    SDL_GetWindowPosition(window, &normal.x, &normal.y);
}

void savePlacement(SDL_Window* window, Placement p) {
    const std::string path = placementPath();
    if (path.empty() || !p.valid()) return;
    p.maximized = (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) != 0;
    char text[160];
    std::snprintf(text, sizeof text, "x %d\ny %d\nw %d\nh %d\nmaximized %d\n", p.x, p.y, p.w, p.h, p.maximized ? 1 : 0);
    mkcontract::writeFile(path, text);
}

// The saved position only if part of the window's title bar is on some display (a monitor may have been unplugged)
bool onSomeDisplay(const Placement& p) {
    int count = 0;
    SDL_DisplayID* displays = SDL_GetDisplays(&count);
    bool found = false;
    for (int i = 0; i < count && !found; ++i) {
        SDL_Rect r;
        if (!SDL_GetDisplayUsableBounds(displays[i], &r)) continue;
        found = p.x + 100 > r.x && p.x < r.x + r.w - 100 && p.y >= r.y - 10 && p.y < r.y + r.h - 50;
    }
    SDL_free(displays);
    return found;
}

} // namespace

namespace {

// --help. Windows: these are programs without a console, and SDL_Log reaches the one they were started from
const char* const kHelp = R"HELP(Usage: MkManager [options]

Window:
  --engine <folder>       the engine to use
  --lang <code>           language of this run (en, ko, ...)
  --theme <name>          dark, light, contrast or system
  --ui-scale <percent>    size of text and controls;  --text-size <percent>
  --size <w>x<h>          window size
  --frames <n>            quit after n frames;  --capture <png> saves the last one
  --click <x>,<y>, --press <key>   with --frames: input for screen checks
  --version               print the version
  --help, -h              print this

Without a window:
  --list                  projects, engines and tools
  --new <name> --path <folder> [--template arena|empty|empty2d|coop|racing|<repo or folder>] [--modules a,b]
  --get <git address> [--path <folder>]   clone a game and install its engine
  --import <project folder>,  --remove-engine <engine folder>
  --open <project folder>             open it in its engine's editor
  --duplicate <folder> --name <new name> [--path <folder>]
  --save-template <folder> --name <name>
  --tags <folder> [<tag,tag>]         print or set tags ("" clears them)
  --jobs [<number>]                   the last finished jobs, or one with its output
  --sync <folder> [--mine <file>]... [--received <file>]...,  --sync-abort <folder>
  --locks <folder>, --lockable <folder>, --lock <folder> <path>, --unlock <folder> <path> [--force]
  --history <folder> [<path>] [--limit <n>], --history-files <folder> <hash>
  --restore <folder> <hash> [<path>]
  --share <folder> [--title <text>],  --back-to-main <folder>
  --releases, --install-engine <version>, --install-tool <name>
  --login, --logout       GitHub sign-in for git
  --uninstall [--yes]
)HELP";

bool printedHelp(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") != 0 && std::strcmp(argv[i], "-h") != 0) continue;
#ifdef _WIN32
        SDL_Log("%s", kHelp);
#else
        std::fputs(kHelp, stdout);
#endif
        return true;
    }
    return false;
}

} // namespace

int main(int argc, char** argv) {
    if (printedHelp(argc, argv)) return 0;
    std::string engine, newName, newPath, newTemplate, newModules, open;
    mkkit::CommonArgs common; // --frames, --capture, --lang (mkkit/AppFrame.h)
    bool support = false, learn = false, list = false, releases = false, enginesTab = false, toolsTab = false, settings = false, newDialog = false, noLaunch = false, uninstall = false, assumeYes = false, getDialog = false, loginOnly = false, logoutOnly = false, loginDialog = false, accountDialog = false, updated = false;
    std::string lockWhat, lockFolder, lockPath, locksDialogFolder;
    bool lockForce = false;
    std::string historyWhat, historyFolder, historyArg1, historyArg2, historyDialogFolder;
    int historyLimit = 200;
    std::string shareFolder, shareTitle, shareDialogFolder;
    bool shareBack = false;
    std::string loginCodeFile, installVersion, installTool, askEngine, modsDialog, getAddress, syncFolder, syncDialog, importFolder, engineToRemove;
    std::string templateFolder, duplicateFolder, copyName, tagsFolder, tagsText, rowDialog, rowDialogFolder;
    bool setTags = false;
    std::vector<std::string> drops;
    SDL_setenv_unsafe("NO_COLOR", "1", 0); // PowerShell's errors go into the job list and the log, not a terminal: no color codes
    int jobsNumber = -1;
    bool jobsDialog = false;
    std::map<std::string, bool> syncChoices;
    bool syncAbort = false;
    for (int i = 1; i < argc; ++i) {
        if (common.take(i, argc, argv)) continue;
        if (std::strcmp(argv[i], "--engine") == 0 && i + 1 < argc) engine = argv[++i];
        else if (std::strcmp(argv[i], "--new") == 0 && i + 1 < argc) newName = argv[++i];
        else if (std::strcmp(argv[i], "--template") == 0 && i + 1 < argc) newTemplate = argv[++i];
        else if (std::strcmp(argv[i], "--modules") == 0 && i + 1 < argc) newModules = argv[++i];
        else if (std::strcmp(argv[i], "--path") == 0 && i + 1 < argc) newPath = argv[++i];
        else if (std::strcmp(argv[i], "--open") == 0 && i + 1 < argc) open = argv[++i];
        else if (std::strcmp(argv[i], "--get") == 0 && i + 1 < argc) getAddress = argv[++i];
        else if (std::strcmp(argv[i], "--import") == 0 && i + 1 < argc) importFolder = argv[++i];
        else if (std::strcmp(argv[i], "--remove-engine") == 0 && i + 1 < argc) engineToRemove = argv[++i];
        else if (std::strcmp(argv[i], "--jobs") == 0) jobsNumber = i + 1 < argc && std::atoi(argv[i + 1]) > 0 ? std::atoi(argv[++i]) : 0;
        else if (std::strcmp(argv[i], "--duplicate") == 0 && i + 1 < argc) duplicateFolder = argv[++i];
        else if (std::strcmp(argv[i], "--save-template") == 0 && i + 1 < argc) templateFolder = argv[++i];
        else if (std::strcmp(argv[i], "--name") == 0 && i + 1 < argc) copyName = argv[++i];
        else if (std::strcmp(argv[i], "--tags") == 0 && i + 1 < argc) {
            tagsFolder = argv[++i];
            if (i + 1 < argc && std::strncmp(argv[i + 1], "--", 2) != 0) tagsText = argv[++i], setTags = true;
        } else if (const std::string option = argv[i]; option.size() > 9 && i + 1 < argc && // screen checks: App::showRowDialog
                 (option == "--change-engine-dialog" || option == "--duplicate-dialog" || option == "--archive-dialog" || option == "--tags-dialog" ||
                  option == "--size-dialog" || option == "--export-dialog")) rowDialog = option, rowDialogFolder = argv[++i];
        else if (std::strcmp(argv[i], "--jobs-dialog") == 0) jobsDialog = true;
        else if (std::strcmp(argv[i], "--drop") == 0 && i + 1 < argc) drops.push_back(argv[++i]); // screen checks: as if dragged into the window
        else if (std::strcmp(argv[i], "--sync-dialog") == 0 && i + 1 < argc) syncDialog = argv[++i];
        else if (std::strcmp(argv[i], "--sync") == 0 && i + 1 < argc) syncFolder = argv[++i];
        else if (std::strcmp(argv[i], "--sync-abort") == 0 && i + 1 < argc) syncFolder = argv[++i], syncAbort = true;
        else if (std::strcmp(argv[i], "--mine") == 0 && i + 1 < argc) syncChoices[argv[++i]] = true;
        else if (std::strcmp(argv[i], "--received") == 0 && i + 1 < argc) syncChoices[argv[++i]] = false;
        else if (std::strcmp(argv[i], "--list") == 0) list = true;
        else if (std::strcmp(argv[i], "--releases") == 0) releases = true;
        else if (std::strcmp(argv[i], "--engines") == 0) enginesTab = true;
        else if (std::strcmp(argv[i], "--tools") == 0) toolsTab = true;
        else if (std::strcmp(argv[i], "--settings") == 0) settings = true;
        else if (std::strcmp(argv[i], "--support") == 0) support = true;
        else if (std::strcmp(argv[i], "--learn") == 0) learn = true;
        else if (std::strcmp(argv[i], "--new-dialog") == 0) newDialog = true;
        else if (std::strcmp(argv[i], "--get-dialog") == 0) getDialog = true;
        else if (std::strcmp(argv[i], "--locks") == 0 && i + 1 < argc) lockWhat = "list", lockFolder = argv[++i];
        else if (std::strcmp(argv[i], "--locks-dialog") == 0 && i + 1 < argc) locksDialogFolder = argv[++i];
        else if (std::strcmp(argv[i], "--lockable") == 0 && i + 1 < argc) lockWhat = "lockable", lockFolder = argv[++i];
        else if (std::strcmp(argv[i], "--lock") == 0 && i + 2 < argc) lockWhat = "lock", lockFolder = argv[i + 1], lockPath = argv[i + 2], i += 2;
        else if (std::strcmp(argv[i], "--unlock") == 0 && i + 2 < argc) lockWhat = "unlock", lockFolder = argv[i + 1], lockPath = argv[i + 2], i += 2;
        else if (std::strcmp(argv[i], "--force") == 0) lockForce = true;
        else if (std::strcmp(argv[i], "--history") == 0 && i + 1 < argc) {
            historyWhat = "list", historyFolder = argv[++i];
            if (i + 1 < argc && argv[i + 1][0] != '-') historyArg1 = argv[++i];
        } else if (std::strcmp(argv[i], "--limit") == 0 && i + 1 < argc) historyLimit = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--history-files") == 0 && i + 2 < argc) historyWhat = "files", historyFolder = argv[i + 1], historyArg1 = argv[i + 2], i += 2;
        else if (std::strcmp(argv[i], "--restore") == 0 && i + 2 < argc) {
            historyWhat = "restore", historyFolder = argv[i + 1], historyArg1 = argv[i + 2], i += 2;
            if (i + 1 < argc && argv[i + 1][0] != '-') historyArg2 = argv[++i];
        } else if (std::strcmp(argv[i], "--share") == 0 && i + 1 < argc) shareFolder = argv[++i];
        else if (std::strcmp(argv[i], "--title") == 0 && i + 1 < argc) shareTitle = argv[++i];
        else if (std::strcmp(argv[i], "--back-to-main") == 0 && i + 1 < argc) shareFolder = argv[++i], shareBack = true;
        else if (std::strcmp(argv[i], "--share-dialog") == 0 && i + 1 < argc) shareDialogFolder = argv[++i];
        else if (std::strcmp(argv[i], "--history-dialog") == 0 && i + 1 < argc) historyDialogFolder = argv[++i];
        else if (std::strcmp(argv[i], "--login") == 0) loginOnly = true;
        else if (std::strcmp(argv[i], "--logout") == 0) logoutOnly = true;
        else if (std::strcmp(argv[i], "--account-dialog") == 0) accountDialog = true;
        else if (std::strcmp(argv[i], "--login-code-file") == 0 && i + 1 < argc) loginCodeFile = argv[++i];
        else if (std::strcmp(argv[i], "--login-dialog") == 0) loginDialog = true;
        else if (std::strcmp(argv[i], "--ask-engine") == 0 && i + 1 < argc) askEngine = argv[++i];
        else if (std::strcmp(argv[i], "--mods-dialog") == 0 && i + 1 < argc) modsDialog = argv[++i];
        else if (std::strcmp(argv[i], "--no-launch") == 0) noLaunch = true;
        else if (std::strcmp(argv[i], "--updated") == 0) updated = true; // the version before started this one
        else if (std::strcmp(argv[i], "--uninstall") == 0) uninstall = true;
        else if (std::strcmp(argv[i], "--yes") == 0) assumeYes = true;
        else if (std::strcmp(argv[i], "--install-engine") == 0 && i + 1 < argc) installVersion = argv[++i];
        else if (std::strcmp(argv[i], "--install-tool") == 0 && i + 1 < argc) installTool = argv[++i];
        else if (std::strcmp(argv[i], "--version") == 0) {
            std::printf("MkManager %s\n", MKMANAGER_VERSION);
            return 0;
        }
    }
    if (uninstall) return uninstallManager(assumeYes);
    if (!syncFolder.empty() || !getAddress.empty() || !installVersion.empty() || !installTool.empty() || !duplicateFolder.empty() || !templateFolder.empty() || loginOnly) mkmanager::watchInterrupt();
    if (!tagsFolder.empty()) return tagsCommand(tagsFolder, setTags ? &tagsText : nullptr);
    if (jobsNumber >= 0) return printJobs(jobsNumber);
    if (!syncFolder.empty()) return syncCommand(syncFolder, syncChoices, syncAbort);
    mkmanager::applyProxy(mkmanager::readSetting("proxy"));
    mkmanager::applyBuildCache(); // the sync's game build and every other job below inherit the team cache
    if (!shareFolder.empty()) return shareCommand(shareBack, shareFolder, shareTitle);
    if (!historyWhat.empty()) return historyCommand(historyWhat, historyFolder, historyArg1, historyArg2, historyLimit);
    if (!lockWhat.empty()) return lockCommand(lockWhat, lockFolder, lockPath, lockForce);
    if (loginOnly) return loginCommand(loginCodeFile);
    if (logoutOnly) return logoutCommand();
    removeOldExe();
    if (releases || !installVersion.empty() || !installTool.empty()) return installCommand(installVersion, installTool);
    const bool windowless = list || !newName.empty() || !open.empty() || !getAddress.empty() || !importFolder.empty() || !engineToRemove.empty() || !duplicateFolder.empty() || !templateFolder.empty();
    if (common.frames == 0 && !windowless) {
        const int setup = setupFromPackage(!noLaunch);
        if (setup >= 0) return setup;
        if (applyStagedUpdate(argc, argv)) return 0;
    }
    if (windowless) {
        if (!engine.empty()) {
            mkmanager::Engine probe;
            if (mkmanager::readEngine(engine, probe)) mkmanager::Catalog().addEngine(engine);
        }
        mkmanager::Catalog catalog;
        catalog.load(engine);
        if (!newName.empty()) {
            for (const mkmanager::UserTemplate& t : mkmanager::userTemplates()) // one of the user's own templates: a copy under the new name
                if (t.name == newTemplate) return duplicateProject(catalog, t.directory, newName, newPath.empty() ? "." : newPath);
            return newProject(catalog, newName, newPath.empty() ? "." : newPath, newTemplate, newModules);
        }
        if (!templateFolder.empty()) return saveTemplate(catalog, templateFolder, copyName);
        if (!open.empty()) return openProject(catalog, open);
        if (!getAddress.empty()) return getGame(catalog, getAddress, newPath.empty() ? "." : newPath);
        if (!importFolder.empty()) return importProject(catalog, importFolder);
        if (!duplicateFolder.empty()) return duplicateProject(catalog, duplicateFolder, copyName, newPath);
        if (!engineToRemove.empty()) return removeEngine(catalog, engineToRemove);
        return printList(catalog);
    }

    const bool automated = common.frames > 0; // docs/tests captures keep the fixed size
    Placement placement, normal;
    mkmanager::App app;
    mkkit::SdlAppHooks hooks;
    std::string ownFolder;
    hooks.beforeShow = [&](SDL_Window* window) {
        if (!automated) placement = loadPlacement();
        if (!placement.valid()) return;
        SDL_SetWindowSize(window, placement.w, placement.h);
        if (onSomeDisplay(placement)) SDL_SetWindowPosition(window, placement.x, placement.y);
        else SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    };
    hooks.shown = [&](SDL_Window* window) {
        trackPlacement(window, normal);
        if (placement.maximized) SDL_MaximizeWindow(window);
    };
    std::string crashReport;
    hooks.start = [&](const mkkit::SdlAppHost& host) {
        app.window = host.window;
        app.iconFont = host.iconFont;
        app.renderer = host.renderer;
        app.syncDesktopEntries = !automated && !std::getenv("MEALKIT_USER_DIR");
        app.selfUpdate = !automated && mkmanager::installedCopy();
        ownFolder = common.userDir("MealKit Manager"); // the settings folder keeps its first name
        app.init(engine, ownFolder);
        app.shell().commandLine(common.commands, common.palette ? common.palette->c_str() : nullptr);
        if (!common.lang.empty()) mkmanager::setLanguage(common.lang);
        if (updated) app.showUpdated();
        app.showCrash(crashReport);
        if (enginesTab) app.showEngines();
        if (toolsTab) app.showToolsPage();
        if (settings) app.showSettings();
        if (support) app.showSupport();
        if (learn) app.showLearnPage();
        if (newDialog) app.showNewProject();
        if (getDialog) app.showGetGame();
        if (loginDialog) app.showLogin();
        if (accountDialog) app.showAccount();
        if (!locksDialogFolder.empty()) app.showLocks(locksDialogFolder);
        if (!historyDialogFolder.empty()) app.showHistory(historyDialogFolder);
        if (!shareDialogFolder.empty()) app.showShare(shareDialogFolder);
        if (!askEngine.empty()) app.showEngineInstall(askEngine);
        if (!modsDialog.empty()) app.showMods(modsDialog);
        if (jobsDialog) app.showJobs();
        if (!rowDialog.empty()) app.showRowDialog(rowDialog, rowDialogFolder);
        for (const std::string& path : drops) app.dropPath(path);
        if (!syncDialog.empty()) {
            std::vector<std::string> files;
            for (size_t from = 0; from <= syncDialog.size();) {
                const size_t comma = syncDialog.find(',', from);
                files.push_back(syncDialog.substr(from, comma == std::string::npos ? std::string::npos : comma - from));
                if (comma == std::string::npos) break;
                from = comma + 1;
            }
            app.showSyncConflicts(files);
        }
    };
    hooks.event = [&](const SDL_Event& event) {
        if (event.type == SDL_EVENT_WINDOW_MOVED || event.type == SDL_EVENT_WINDOW_RESIZED) trackPlacement(app.window, normal);
        if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) app.focusGained();
        if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) app.dropPath(event.drop.data);
    };
    hooks.frame = [&](double) { app.frame(); };
    hooks.still = [] { return true; };
    hooks.done = [&] { return app.quitRequested; };
    hooks.stop = [&] {
        if (!automated) savePlacement(app.window, normal);
        // SDL makes the folder when asked for it; with nothing written there it goes again
        std::error_code ec;
        if (!ownFolder.empty()) std::filesystem::remove(mkcontract::pathOf(ownFolder), ec); // only when empty
    };
    // Installed here and not by runSdlApp: there is no layout to name the folder after
    crashReport = mkkit::installCrashReports("MkManager", MKMANAGER_VERSION, common.userDir("MealKit Manager"));
    // One window: there is no layout to save
    return mkkit::runSdlApp({.title = "MkManager", .width = 1100, .height = 680, .screen = mkkit::Screen::Occasional,
                             .iconPng = mkmanager::kManagerLogoPng, .iconPngSize = sizeof(mkmanager::kManagerLogoPng)}, common, hooks);
}
