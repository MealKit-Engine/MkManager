// Manager window: commands, frame, header, project rename/move, Projects page.
#include "AppShared.h"

#include <mkkit/AppFrame.h>
#include <mkkit/Crash.h>
#include "DesktopEntries.h"
#include "ImageFile.h"
#include "ManagerLogo.h"
#include "kKoreanKitText.h" // generated (mkkit_embed_file)
#include "kKoreanText.h"

namespace mkmanager {

void App::buildCommands(const std::string& userDir) {
    // The selected project, while its page is shown; the command line's palette has no row focus to ask
    const auto selected = [this]() -> const Project* { return m_page == Page::Projects ? selectedProject() : nullptr; };
    const auto idle = [this] { return !m_job.running(); };
    const auto list = [this] { return m_listFocused; };
    const auto onSelected = [selected, idle] { const Project* p = selected(); return p && p->valid && idle(); };
    using namespace mkkit::keys;
    m_shell.help = {.page = "manual/manager.html", .section = {}, .panels = {}, .about = std::string("MkManager ") + MKMANAGER_VERSION}; // Shift+F1
    m_shell.setup(&tr, userDir, iconFont, {
        {.name = trn("New Project"), .chord = kNew, .enabled = idle, .run = [this] { m_openNew = true; }, .section = trn("File")},
        {.name = trn("Sign in to GitHub"), .enabled = idle, .run = [this] { m_openLogin = true; }, .section = trn("File")},
        {.name = trn("Get Game..."), .enabled = idle, .run = [this] { m_openGet = true; }, .section = trn("File")},
        {.name = trn("Import..."), .chord = kOpen, .enabled = idle, .run = [this] { pickFolder(0); }, .section = trn("File")},
        {.name = trn("Jobs"), .run = [this] { m_openJobs = true; }, .section = trn("View")},
        {.name = trn("Settings"), .chord = kSettings, .run = [this] { m_openSettings = true; }, .section = trn("File")},
        {.name = trn("Open in Editor"), .chord = ImGuiKey_Enter, .chord2 = ImGuiKey_KeypadEnter, .enabled = onSelected,
         .run = [this, selected] { if (const Project* p = selected()) requestRow(p->directory, RowAction::Open); }, .section = trn("Edit"),
         .keysApply = list},
        {.name = trn("Play"), .chord = ImGuiMod_Ctrl | ImGuiKey_Enter, .enabled = onSelected,
         .run = [this, selected] { if (const Project* p = selected()) requestRow(p->directory, RowAction::Play); }, .section = trn("Edit"), .keysApply = list},
        {.name = trn("Open in Code Editor"), .enabled = [this, onSelected] { return !m_codeEditor.empty() && onSelected(); },
         .run = [this, selected] { if (const Project* p = selected()) requestRow(p->directory, RowAction::Code); }, .section = trn("Edit")},
        {.name = trn("Sync"), .enabled = onSelected, .run = [this, selected] { if (const Project* p = selected()) requestRow(p->directory, RowAction::Sync); },
         .section = trn("Edit")},
        {.name = trn("Build & Export..."), .enabled = onSelected, .run = [this, selected] { if (const Project* p = selected()) requestRow(p->directory, RowAction::Export); },
         .section = trn("Edit")},
        {.name = trn("Change Engine..."), .enabled = [selected, onSelected] { return onSelected() && !selected()->engine.empty(); },
         .run = [this, selected] { if (const Project* p = selected()) requestRow(p->directory, RowAction::ChangeEngine); }, .section = trn("Edit")},
        {.name = trn("Rename"), .chord = kRename, .enabled = [this, selected, idle] { return selected() && idle() && canRename(*selected()); },
         .run = [this, selected] { if (const Project* p = selected()) startRename(*p); }, .section = trn("Edit"), .keysApply = list},
        {.name = trn("Remove from List"), .chord = kDelete, .enabled = [selected] { return selected() != nullptr; },
         .run = [this, selected] { if (const Project* p = selected()) m_pendingRemove = p->directory; }, .section = trn("Edit"),
         .keysApply = list},
        {.name = trn("Show Folder"), .enabled = [selected] { const Project* p = selected(); return p && p->valid; },
         .run = [selected] { if (const Project* p = selected()) SDL_OpenURL(("file:///" + p->directory).c_str()); }, .section = trn("Edit")},
        {.name = trn("Copy Path"), .enabled = [selected] { return selected() != nullptr; },
         .run = [selected] { if (const Project* p = selected()) SDL_SetClipboardText(p->directory.c_str()); }, .section = trn("Edit")},
        {.name = trn("Search"), .chord = kFind, .run = [this] { m_page = Page::Projects, m_focusSearch = true; }, .section = trn("Edit"),
         .flags = mkkit::kWhileTyping},
        {.name = trn("Projects"), .chord = ImGuiMod_Ctrl | ImGuiKey_1, .run = [this] { m_page = Page::Projects; }, .section = trn("View")},
        {.name = trn("Tools"), .chord = ImGuiMod_Ctrl | ImGuiKey_2, .run = [this] { m_page = Page::Tools; }, .section = trn("View")},
        {.name = trn("Learn"), .chord = ImGuiMod_Ctrl | ImGuiKey_3, .run = [this] { m_page = Page::Learn; }, .section = trn("View")},
        {.name = trn("Refresh"), .chord = kRefresh, .run = [this] { reload(); }, .section = trn("View")},
    });
}

void App::paletteItems(const char* query, const mkkit::Palette::Add& add) {
    if (!m_job.running())
        for (const Project& p : m_catalog.projects()) {
            if (!p.valid) continue;
            const std::string directory = p.directory;
            add(p.name, tr("Open Project"),
                [this, directory] {
                    m_page = Page::Projects;
                    m_selected = directory;
                    requestRow(directory, RowAction::Open);
                },
                mkkit::fuzzyScore(p.name, query));
        }
    for (const ToolRowView& row : toolRows()) {
        if (!row.installed || !row.window) continue;
        const std::string name = row.name;
        add(name, tr("Tools"),
            [this, name] {
                for (const ToolRowView& r : toolRows())
                    if (r.name == name && r.installed) return launchTool(*r.installed, toolProject());
            },
            mkkit::fuzzyScore(name, query));
    }
}

void App::init(const std::string& extraEngine, const std::string& userDir) {
    buildCommands(userDir);
    m_extraEngine = extraEngine;
    Engine probe;
    if (!extraEngine.empty() && readEngine(extraEngine, probe)) m_catalog.addEngine(extraEngine);
    reload();
    static constexpr auto text = [](const auto& bytes) { return std::string_view(reinterpret_cast<const char*>(bytes), sizeof(bytes)); };
    mkkit::embedStrings({{"ko", text(kKoreanText)}, {"ko", text(kKoreanKitText)}}); // CMakeLists.txt says why
    mkkit::loadLanguage();
    // Up to 0.15 the window had a size of its own: it becomes the size of everything, unless one is set already
    if (const int percent = std::atoi(readSetting("uiScale").c_str()); percent > 0 && !userDir.empty()) {
        mkkit::Appearance look = mkkit::readAppearance();
        if (look.scale == 1.0f) look.scale = mkkit::clampUiScale(static_cast<float>(percent) / 100.0f);
        if (mkkit::saveAppearance(look)) writeSetting("uiScale", {});
    }
    std::snprintf(m_proxy, sizeof(m_proxy), "%s", readSetting("proxy").c_str());
    m_previewReleases = readSetting("previewReleases") == "on";
    m_codeEditor = findOnPath("code");
    m_job.keepHistory(jobsFile());
    m_job.wake = [] {
        SDL_Event wake{};
        wake.type = SDL_EVENT_USER; // an idle window redraws and sees the result without a mouse move
        SDL_PushEvent(&wake);
    };
    m_update.wake = m_job.wake;
    const std::string location = defaultProjectLocation();
    std::snprintf(m_newLocation, sizeof(m_newLocation), "%s", location.c_str());
    std::snprintf(m_buildCache, sizeof(m_buildCache), "%s", buildCache().c_str());
    if (!m_catalog.projects().empty()) m_selected = m_catalog.projects()[0].directory;
}

void App::reload() {
    m_catalog.load(m_extraEngine);
    m_installedLanguages = installedLanguages();
    m_gitFolders.clear();
    m_records.load();
    m_opened.clear();
    for (const Project& p : m_catalog.projects()) {
        const ProjectRecord* r = m_records.find(p.directory);
        m_opened[p.directory] = std::max(r ? r->opened : 0, p.valid ? lastLive(p.directory) : 0);
    }
    m_skippedTools.clear();
    for (const Tool& t : m_catalog.tools())
        if (const std::string v = readSetting("skippedTool." + t.name); !v.empty()) m_skippedTools[t.name] = v;
    readGitStates();
    if (syncDesktopEntries && syncLinuxDesktopEntries(m_catalog, currentExecutablePath())) {
        const std::string appsDir = desktopApplicationsFolder();
        if (!appsDir.empty()) {
            std::string error;
            launchDetached({"update-desktop-database", appsDir}, error);
        }
    }
}

void App::frame() {
    mkkit::followLanguage();
    takePickedFolder();
    takePickedIcon();
    takeDrops();
    if (m_job.takeFinished()) {
        if (m_jobChecksToolchain) {
            m_jobChecksToolchain = false;
            m_toolchain = parseToolchain(m_job.output());
        } else if (m_jobListsReleases) { // release list: shows in the [Engines] tab
            m_jobListsReleases = false;
            if (m_job.exitCode() == 0 || m_releaseOutput.empty()) { // without a connection the list from before stays
                m_releaseOutput = m_job.output();
                readReleases();
                writeAvailableToolsFile();
                m_releasesError = m_job.exitCode() != 0 ? m_job.output() : std::string();
            }
            if (m_job.exitCode() == 0) stageUpdate();
        } else if (!finishQuietJob()) {
            finishJob();
        }
    }
    m_job.startNext(); // installs that waited for it
    takeStagedUpdate();
    // Not for an approved picture (tests/window): what this PC has, and how far a job got, would differ from one machine to the next
    if (!m_toolchainRequested && !m_job.running() && !mkkit::goldenRun()) {
        m_toolchainRequested = true;
        if (m_job.start(quietJob(tr("Toolchain check"), powershellArgs(installerScript(), {"check"})))) m_jobChecksToolchain = true;
    }
    // The signed-in account's picture (a public file, cached in the user folder): fetched once per account
    if (!m_job.running() && m_toolchain.checked && !m_toolchain.githubAccount.empty() && m_avatarFor != m_toolchain.githubAccount) {
        m_avatarFor = m_toolchain.githubAccount;
        if (!mkcontract::pathExists(avatarFile()) &&
            m_job.start(quietJob(tr("GitHub picture"), powershellArgs(installerScript(), {"avatar", "-Name", m_avatarFor, "-Out", avatarFile()})))) m_jobAvatar = true;
    }
    // Release list at start too: the [Projects] tab offers the engine a project is missing
    if (!m_releasesFetched && !m_job.running() && !releaseIndex().empty() && !mkkit::goldenRun()) {
        m_releasesFetched = true;
        m_releasesTime = SDL_GetTicks();
        if (m_job.start(quietJob(tr("Engine list"), powershellArgs(installerScript(), {"list", "-Index", releaseIndex()})))) m_jobListsReleases = true;
    }
    if (!m_askEngine.empty() && m_releasesFetched && !m_jobListsReleases) {
        for (const Release& r : std::vector<Release>(m_releases))
            if (r.version == m_askEngine) requestEngineInstall(r);
        m_askEngine.clear();
    }
    takeSupportFiles();
    drawWindow();
}

// No C++ compiler: game code (the game DLL) can't be built here. Shown on the [Projects] and [Engines] tabs
void App::toolchainBanner() {
    if (!m_toolchain.checked || (m_toolchain.compiler && m_toolchain.git && m_toolchain.lfs)) return;
    const ImVec4 warn = theme::warning();
    if (m_toolchain.compiler) { // only git is missing
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(warn, "%s", tr("git or git-lfs isn't installed: Get Game and Sync need them."));
        ImGui::SameLine();
        ImGui::BeginDisabled(m_job.running());
#ifdef _WIN32
        const bool canInstall = true;
#else
        const bool canInstall = !m_toolchain.installCommand.empty();
#endif
        if (canInstall) {
            if (actionButton(kIconDownload, tr("Install git"), true, m_toolchain.installCommand.empty() ? nullptr : m_toolchain.installCommand.c_str())) startSetup("git");
        } else {
            ImGui::TextDisabled("%s", kInstallToolsCommand);
        }
        ImGui::SameLine();
        if (iconButton(kIconRefresh, tr("Check Again"))) m_toolchainRequested = false;
        ImGui::EndDisabled();
        ImGui::Separator();
        return;
    }
    ImGui::TextColored(warn, "%s", tr("No C++ compiler on this PC: game code can't be built, so projects can't open in the editor."));
#ifdef _WIN32
    ImGui::TextUnformatted(tr("Install Visual Studio Build Tools with C++ (about 6 GB), from a terminal:"));
#else
    ImGui::TextUnformatted(tr("Install a C++ compiler, CMake and Ninja, from a terminal:"));
#endif
    const std::string command = m_toolchain.installCommand.empty() ? kInstallToolsCommand : m_toolchain.installCommand; // Linux: of this system's package manager
    static char line[512];
    std::snprintf(line, sizeof(line), "%s", command.c_str());
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Check Again ").x * 2.6f);
    ImGui::InputText("##winget", line, sizeof(line), ImGuiInputTextFlags_ReadOnly);
    ImGui::SameLine();
    if (iconButton(kIconCopy, tr("Copy"))) SDL_SetClipboardText(command.c_str());
    ImGui::SameLine();
    ImGui::BeginDisabled(m_job.running());
#ifdef _WIN32
    if (actionButton(kIconDownload, tr("Install"), true, tr("Installs Visual Studio Build Tools with C++ through winget; Windows asks for permission."))) startSetup("compiler");
    ImGui::SameLine();
#else
    if (!m_toolchain.installCommand.empty()) {
        if (actionButton(kIconDownload, tr("Install"), true, tr("Installs them with this system's package manager; it asks for your password."))) startSetup("compiler");
        ImGui::SameLine();
    }
#endif
    if (iconButton(kIconRefresh, tr("Check Again"))) m_toolchainRequested = false;
    ImGui::EndDisabled();
    ImGui::TextDisabled("%s", tr("Without a compiler, use designer mode: open a project from the shared folder a programmer builds."));
    ImGui::Separator();
}

void App::finishJob() {
    if (!m_job.quiet() && m_job.exitCode() != 0 && !m_job.stopped()) m_jobFailed = true; // a dot on [Jobs]: the next job in line hides the strip's message
    if (m_jobAvatar) { // silent: the circle shows the picture once the file is there (or the first letter if the download failed)
        m_jobAvatar = false;
        m_avatarLoaded.clear();
        return;
    }
    if (m_locksJob != LocksJob::None) {
        finishLocks();
        return;
    }
    if (m_historyJob != HistoryJob::None) {
        finishHistory();
        return;
    }
    if (m_jobShare) {
        finishShare();
        return;
    }
    if (m_jobSetup) { // git or the compiler was installed: look again (a new git isn't on this process's PATH yet)
        m_jobSetup = false;
        m_toolchainRequested = false;
#ifdef _WIN32
        if (m_job.exitCode() == 0) {
            const char* programFiles = std::getenv("ProgramFiles");
            const std::string cmd = std::string(programFiles ? programFiles : "C:\\Program Files") + "\\Git\\cmd";
            const char* path = std::getenv("PATH");
            SDL_setenv_unsafe("PATH", (cmd + ";" + (path ? path : "")).c_str(), 1);
        }
#endif
        setStatus(m_job.exitCode() == 0 ? tr("Installed.") : trf("Install failed: %s", m_job.output().c_str()), m_job.exitCode() != 0);
        return;
    }
    if (m_jobLogout) {
        m_jobLogout = false;
        m_toolchainRequested = false;
        setStatus(m_job.exitCode() == 0 ? tr("Signed out of GitHub.") : trf("Sign-out failed: %s", m_job.output().c_str()), m_job.exitCode() != 0);
        return;
    }
    if (m_jobLogin) { // signed in: run again what asked for it
        m_jobLogin = false;
        if (m_job.stopped()) return setStatus(tr("Sign-in cancelled."), false);
        if (m_job.exitCode() != 0) {
            setStatus(trf("Sign-in failed: %s", m_job.output().c_str()), true);
            m_loginRetrySync.clear();
            m_loginRetryGet = false;
            return;
        }
        setStatus(tr("Signed in to GitHub."), false);
        m_toolchainRequested = false; // read the account name again
        if (!m_loginRetrySync.empty()) {
            const std::string folder = std::exchange(m_loginRetrySync, std::string());
            for (const Project& p : m_catalog.projects())
                if (sameDirectory(p.directory, folder)) {
                    startSync(p);
                    break;
                }
        } else if (std::exchange(m_loginRetryGet, false)) {
            startGetGame(m_getAddress, m_getLocation);
        }
        return;
    }
    if (m_jobGet) { // "got <folder> (engine <version>)" is the command's last line: select the new game
        m_jobGet = false;
        const std::string output = m_job.output();
        if (m_job.exitCode() == 6) {
            m_loginRetryGet = true;
            m_openLogin = true;
            setStatus(tr("This game needs a GitHub sign-in."), true);
            return;
        }
        const size_t at = output.rfind("got ");
        if (m_job.exitCode() == 0 && at != std::string::npos) {
            const size_t end = output.find(" (engine", at);
            if (end != std::string::npos) m_selected = normalizeDirectory(output.substr(at + 4, end - at - 4));
        }
    }
    if (!m_jobSync.empty()) {
        finishSync();
        reload();
        return;
    }
    const bool ok = m_job.exitCode() == 0, stopped = m_job.stopped();
    if (stopped) setStatus(trf("%s: stopped", m_job.label().c_str()), false);
    else setStatus(ok ? trf("%s: done", m_job.label().c_str()) : trf("%s: failed (exit code %d)", m_job.label().c_str(), m_job.exitCode()), !ok);
    m_jobOutput = ok || stopped ? std::string() : m_job.output();
    if (!ok && canRestart(m_job.key())) m_resumeKey = m_job.key();
    const std::string key = m_job.key();
    const std::string what = key.substr(0, key.find('\t'));
    const auto word = [&key](int n) { // the key's words after the first
        size_t from = 0;
        for (; n > 0 && from != std::string::npos; --n) from = key.find('\t', from == 0 ? 0 : from + 1);
        return from == std::string::npos ? std::string() : key.substr(from + 1, key.find('\t', from + 1) - from - 1);
    };
    if (ok && !m_jobAdd.empty()) {
        m_catalog.addRecent(m_jobAdd);
        m_selected = normalizeDirectory(m_jobAdd);
    }
    m_jobAdd.clear();
    if (!m_jobMoveFrom.empty()) {
        if (ok) {
            m_catalog.replaceProject(m_jobMoveFrom, m_jobMoveTo);
            m_records.moved(m_jobMoveFrom, m_jobMoveTo);
            m_selected = normalizeDirectory(m_jobMoveTo);
            setStatus(trf("Moved to %s", m_jobMoveTo.c_str()), false);
        }
        m_jobMoveFrom.clear();
        m_jobMoveTo.clear();
    }
    if (what == "update") { // new files are in place: start the new Manager and quit this one
        std::string error;
        if (ok && launchDetached({mkcontract::joinPath(mkcontract::joinPath(userDirectory(), "manager"), std::string("MkManager") + kExeSuffix), "--updated"}, error))
            quitRequested = true;
        else if (ok)
            setStatus(trf("Updated, but the new Manager didn't start: %s", error.c_str()), true);
        m_stagedVersion = stagedUpdate().version;
    }
    if (what == "language" || what == "removelanguage") {
        m_installedLanguages = installedLanguages();
        mkkit::reloadStrings(); // the list above has the new one at once
        if (ok) setStatus(tr("Language packs changed. The editor and the tools show them the next time they start."), false);
    }
    if (what == "tool") {
        const std::string tool = key.substr(what.size() + 1);
        if (tool == m_openAfterInstall) {
            const std::string project = m_openAfterInstallProject;
            m_openAfterInstall.clear();
            m_openAfterInstallProject.clear();
            if (ok) {
                reload();
                if (const Tool* t = m_catalog.installedTool(tool)) launchTool(*t, project);
            }
        }
    }
    if (what == "engine") {
        const std::string folder = installedFolder(m_job.output());
        if (ok && !folder.empty()) m_catalog.addEngine(folder);
    }
    if (what == "removeengine" && ok) {
        m_catalog.removeEngine(word(1));
        if (sameDirectory(m_extraEngine, word(1))) m_extraEngine.clear();
    }
    if (what == "tool" && ok) writeSetting("skippedTool." + word(1), {});
    if (what == "toolback" && ok) writeSetting("skippedTool." + word(1), word(2)); // not offered again; a newer one is
    if (what == "changeengine") finishEngineChange(ok);
    if (what == "archive" && ok) {
        setStatus(trf("Archived to %s", word(1).c_str()), false);
        m_statusFolder = std::filesystem::path(mkcontract::pathOf(word(1))).parent_path().string();
        if (const std::string project = word(2); !project.empty()) m_catalog.removeRecent(project);
    }
    if (what == "diagnostics") {
        std::error_code ec;
        std::filesystem::remove_all(mkcontract::pathOf(word(2)), ec);
        if (ok) {
            setStatus(trf("Saved to %s", word(1).c_str()), false);
            m_statusFolder = mkcontract::utf8Of(mkcontract::pathOf(word(1)).parent_path());
        }
    }
    if (what == "verifyengine") {
        if (ok) setStatus(trf("Engine %s: all files are fine", word(1).c_str()), false);
        else if (m_job.exitCode() == 2) setStatus(trf("Engine %s has damaged or missing files: [Repair] in its menu puts them back", word(1).c_str()), true);
    }
    if (what == "repairengine" && ok) setStatus(trf("Engine %s is repaired", word(1).c_str()), false);
    if (what == "play" && ok) startGame(word(1), word(2));
    if (what == "code" && ok) startCode(word(1));
    if (what == "savetemplate" && ok) setStatus(trf("Saved as the template %s. New Project lists it.", word(1).c_str()), false);
    if (what == "export" && ok) {
        if (const std::string folder = exportedFolder(m_job.output()); !folder.empty()) {
            setStatus(trf("Exported to %s", folder.c_str()), false);
            m_statusFolder = folder;
        }
    }
    if (what == "newproject" && ok && m_job.output().find("could not add the module") != std::string::npos) {
        setStatus(tr("The project is made, but a module could not be added. The editor's Modules window can add it."), true);
        m_jobOutput = m_job.output();
    }
    reload();
    // [Build Editor and Open]: the project is the build job's third word
    if (what == "build" && ok && !word(2).empty())
        for (const Project& p : m_catalog.projects())
            if (sameDirectory(p.directory, word(2))) {
                openProject(p);
                break;
            }
    // The engine picked in [Change Engine] is here now: back to that window, which shows what changes
    if (what == "engine" && !m_changeAfterInstall.empty()) {
        const std::string waiting = std::exchange(m_changeAfterInstall, {}), folder = waiting.substr(0, waiting.find('\t'));
        if (ok && waiting == folder + "\t" + word(1))
            for (const Project& p : m_catalog.projects())
                if (sameDirectory(p.directory, folder)) {
                    openEngineChange(p);
                    for (const Engine& e : m_catalog.engines())
                        if (e.version == word(1)) m_changeEngine = e.directory;
                }
    }
}

App::~App() {
    m_update.stop(); // the download goes on from there the next time
    stopSize();
    for (auto& [folder, texture] : m_icons)
        if (texture) SDL_DestroyTexture(texture);
    if (m_managerLogo) SDL_DestroyTexture(m_managerLogo);
    for (auto& [name, texture] : m_toolIcons)
        if (texture) SDL_DestroyTexture(texture);
}

SDL_Texture* App::managerLogoTexture() {
    if (m_managerLogoLoaded || !renderer) return m_managerLogo;
    m_managerLogoLoaded = true;
    if (SDL_Surface* surface = SDL_LoadPNG_IO(SDL_IOFromConstMem(kManagerLogoPng, sizeof(kManagerLogoPng)), true)) {
        m_managerLogo = SDL_CreateTextureFromSurface(renderer, surface);
        if (m_managerLogo) SDL_SetTextureScaleMode(m_managerLogo, SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(surface);
    }
    return m_managerLogo;
}

namespace {
std::mutex g_iconMutex;
void SDLCALL onIconPicked(void* userdata, const char* const* filelist, int) {
    std::lock_guard<std::mutex> lock(g_iconMutex);
    *static_cast<std::string*>(userdata) = (filelist && filelist[0]) ? filelist[0] : "";
}
} // namespace

// Click on the selected row's icon: pick a PNG, copied into the project as icon.png (docs/UX_REVIEW.md 3.2)
void App::pickIcon(const std::string& project) {
    {
        std::lock_guard<std::mutex> lock(g_iconMutex);
        m_iconFor = project;
        m_pickedIcon = "\x01";
    }
    static const SDL_DialogFileFilter filter = {"PNG", "png"};
    SDL_ShowOpenFileDialog(onIconPicked, &m_pickedIcon, window, &filter, 1, project.c_str(), false);
}

void App::takePickedIcon() {
    std::string picked, project;
    {
        std::lock_guard<std::mutex> lock(g_iconMutex);
        if (m_iconFor.empty() || m_pickedIcon == "\x01") return;
        picked = m_pickedIcon;
        project.swap(m_iconFor);
    }
    if (picked.empty()) return;
    std::string error;
    if (!setProjectIcon(project, picked, error)) {
        setStatus(trf("Cannot change the icon: %s", error.c_str()), true);
        return;
    }
    m_projectIcons.forget(project);
    reload();
}

void App::resetIcon(const std::string& project) {
    std::string error;
    if (!setProjectIcon(project, "", error)) {
        setStatus(trf("Cannot change the icon: %s", error.c_str()), true);
        return;
    }
    m_projectIcons.forget(project);
    reload();
}

void App::setStatus(const std::string& text, bool error) {
    mkkit::crashLog(text, error ? mkkit::CrashLog::Error : mkkit::CrashLog::Info); // goes into a crash report
    m_status = text;
    m_statusError = error;
    m_statusTime = ImGui::GetTime();
    m_resumeKey.clear();
    m_statusFolder.clear();
    m_buildOpen.clear();
}

// The status strip shows only while a job the user started runs (the start-up toolchain check and release list stay silent),
// for a few seconds after a success, and until closed after a failure or a stop
bool App::statusVisible() const {
    if (m_job.running()) return !m_job.quiet() || !m_job.waiting().empty();
    if (m_status.empty()) return false;
    return m_statusError || !m_resumeKey.empty() || !m_statusFolder.empty() || ImGui::GetTime() - m_statusTime < 4.0;
}

bool App::managerUpdateAvailable() const {
    return !m_managerRelease.version.empty() && versionLess(MKMANAGER_VERSION, m_managerRelease.version);
}

void App::drawWindow() {
    // Not while a popup is open: it has the keys (the palette is one too, the kit leaves it alone)
    m_shell.frame([this](const char* query, const mkkit::Palette::Add& add) { paletteItems(query, add); },
                  ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId));
    m_listFocused = false;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    // The top bar sits flush on the window edge like the other tools' menu bars; the page fills the rest
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::Begin("##manager", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(2);
    header();
    const bool strip = statusVisible();
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const float stripHeight = strip ? ImGui::GetFrameHeightWithSpacing() + 4.0f * dpi : 0.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * dpi, 12.0f * dpi));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * dpi, 8.0f * dpi));
    const bool page = ImGui::BeginChild("##page", ImVec2(0, -stripHeight), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar(3);
    if (page) {
        switch (m_page) {
        case Page::Projects: projectsTab(); break;
        case Page::Tools: toolsTab(); break;
        case Page::Learn: learnTab(); break;
        }
    }
    ImGui::EndChild();
    if (strip) {
        ImGui::SetCursorPos(ImVec2(12.0f * dpi, ImGui::GetCursorPosY() + 2.0f * dpi));
        if (m_settingsShown) ImGui::Dummy(ImVec2(0, 0)); // Settings shows it itself
        else statusBar();
    }
    jobsDialog();
    newProjectPopup();
    syncDialog();
    getGameDialog();
    loginDialog();
    locksDialog();
    historyDialog();
    shareDialog();
    accountDialog();
    loginWaitDialog();
    settingsPopup();
    engineInstallPopup();
    engineRemovePopup();
    engineChangeDialog();
    duplicateDialog();
    archiveDialog();
    tagsDialog();
    sizeDialog();
    exportDialog();
    notesDialog();
    modsDialog();
    renamePopup();
    movePopup();
    ImGui::End();
}

// Top bar (one menu-bar height, like the other tools): logo and name (About, opens the MealKit Engine page), the Projects | Tools
// tabs, settings on the right
void App::header() {
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const float height = ImGui::GetFrameHeight() + 6.0f * dpi;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height), ImGui::GetColorU32(theme::gray(1)));

    // Logo + "MkManager"
    const float inset = 12.0f * dpi;
    const float logo = height - 12.0f * dpi;
    const char* title = "MkManager";
    float titleWidth;
    {
        theme::FontScope font(theme::kBody, true);
        titleWidth = ImGui::CalcTextSize(title).x;
    }
    const ImVec2 aboutMin(origin.x + inset - 4.0f * dpi, origin.y + 3.0f * dpi);
    const ImVec2 aboutSize(logo + 8.0f * dpi + titleWidth + 8.0f * dpi, height - 6.0f * dpi);
    ImGui::SetCursorScreenPos(aboutMin);
    if (ImGui::InvisibleButton("##about", aboutSize)) SDL_OpenURL("https://github.com/MealKit-Engine/");
    if (ImGui::IsItemHovered()) {
        draw->AddRectFilled(aboutMin, ImVec2(aboutMin.x + aboutSize.x, aboutMin.y + aboutSize.y), ImGui::GetColorU32(theme::gray(3)), theme::kFieldRounding);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    ImGui::SetItemTooltip("%s", tr("About MealKit Engine"));
    if (SDL_Texture* texture = managerLogoTexture()) {
        const ImVec2 at(origin.x + inset, origin.y + (height - logo) * 0.5f);
        draw->AddImage(ImTextureRef(reinterpret_cast<ImTextureID>(texture)), at, ImVec2(at.x + logo, at.y + logo));
    }
    float x = origin.x + inset + logo + 8.0f * dpi;
    {
        theme::FontScope font(theme::kBody, true);
        draw->AddText(ImVec2(x, origin.y + (height - ImGui::GetTextLineHeight()) * 0.5f), ImGui::GetColorU32(theme::gray(12)), title);
    }
    x += titleWidth + 28.0f * dpi;

    // Tabs: plain text, the current one in strong text over the accent underline (the suite's tab look)
    struct Item {
        Page page;
        const char* label;
        std::string keys;
    };
    const Item items[] = {{Page::Projects, tr("Projects"), m_shell.commands.shortcutOf("Projects")}, {Page::Tools, tr("Tools"), m_shell.commands.shortcutOf("Tools")},
                          {Page::Learn, tr("Learn"), m_shell.commands.shortcutOf("Learn")}};
    for (const Item& item : items) {
        const bool current = m_page == item.page;
        const float padX = 10.0f * dpi;
        const ImVec2 text = ImGui::CalcTextSize(item.label);
        const ImVec2 min(x, origin.y), size(text.x + padX * 2, height);
        ImGui::SetCursorScreenPos(min);
        ImGui::PushID(item.label);
        if (ImGui::InvisibleButton("##tab", size)) m_page = item.page;
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        if (!item.keys.empty()) ImGui::SetItemTooltip("%s", item.keys.c_str());
        if (hovered && !current) draw->AddRectFilled(ImVec2(min.x, min.y + 3.0f * dpi), ImVec2(min.x + size.x, min.y + size.y - 3.0f * dpi), ImGui::GetColorU32(theme::gray(3)), theme::kFieldRounding);
        draw->AddText(ImVec2(min.x + padX, min.y + (height - text.y) * 0.5f),
                      ImGui::GetColorU32(current ? mkkit::textStrong() : theme::gray(11)), item.label);
        if (current) draw->AddRectFilled(ImVec2(min.x + padX * 0.5f, min.y + height - 2.0f * dpi), ImVec2(min.x + size.x - padX * 0.5f, min.y + height), ImGui::GetColorU32(theme::accent()));
        if (item.page == Page::Tools) { // a dot while a tool update waits (docs/UX_REVIEW.md 3.6)
            bool update = false;
            for (const ToolRowView& row : toolRows()) update |= toolUpdatable(row);
            if (update) draw->AddCircleFilled(ImVec2(min.x + size.x - 4.0f * dpi, min.y + height * 0.5f - 6.0f * dpi), 3.0f * dpi, ImGui::GetColorU32(theme::accent()));
        }
        x += size.x + 2.0f * dpi;
    }

    const float button = height - 6.0f * dpi;
    // Profile circle left of Settings: the GitHub account git signs in with (the first letter), a grey circle with a dot when nobody is
    if (m_toolchain.checked && m_toolchain.git) {
        const float diameter = button - 6.0f * dpi;
        const ImVec2 box(origin.x + width - inset - button * 2.0f - 2.0f * dpi, origin.y + 3.0f * dpi);
        ImGui::SetCursorScreenPos(box);
        if (ImGui::InvisibleButton("##account", ImVec2(button, button))) m_openAccount = true;
        const bool hover = ImGui::IsItemHovered();
        const bool signedIn = !m_toolchain.githubAccount.empty();
        const ImVec2 center(box.x + button * 0.5f, box.y + button * 0.5f);
        const float radius = diameter * 0.5f + (hover ? 1.0f * dpi : 0.0f);
        SDL_Texture* picture = signedIn ? avatarTexture() : nullptr;
        if (picture) {
            draw->AddImageRounded(ImTextureRef(reinterpret_cast<ImTextureID>(picture)), ImVec2(center.x - radius, center.y - radius), ImVec2(center.x + radius, center.y + radius),
                                  ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, radius);
        } else {
            draw->AddCircleFilled(center, radius, ImGui::GetColorU32(signedIn ? theme::accent() : theme::gray(5)));
        }
        if (signedIn && !picture) {
            theme::FontScope font(theme::kBody, true);
            std::string letter(1, static_cast<char>(std::toupper(static_cast<unsigned char>(m_toolchain.githubAccount[0]))));
            const ImVec2 t = ImGui::CalcTextSize(letter.c_str());
            draw->AddText(ImVec2(center.x - t.x * 0.5f, center.y - t.y * 0.5f), IM_COL32(255, 255, 255, 255), letter.c_str());
        } else if (!signedIn) {
            draw->AddCircle(center, diameter * 0.5f * 0.45f, ImGui::GetColorU32(theme::gray(11)), 0, 1.5f * dpi);
            draw->AddCircleFilled(ImVec2(box.x + button - 5.0f * dpi, box.y + 5.0f * dpi), 3.0f * dpi, ImGui::GetColorU32(theme::warning()));
        }
        ImGui::SetItemTooltip("%s", signedIn ? trf("GitHub: %s", m_toolchain.githubAccount.c_str()).c_str() : tr("GitHub: not signed in"));
    }

    // Help, left of Jobs: the manual and the shortcuts, which Shift+F1 and F1 open too
    {
        const ImVec2 box(origin.x + width - inset - button * 4.0f - 14.0f * dpi, origin.y + 3.0f * dpi);
        ImGui::SetCursorScreenPos(box);
        if (ImGui::InvisibleButton("##helpbutton", ImVec2(button, button))) ImGui::OpenPopup("##help");
        if (ImGui::IsItemHovered()) draw->AddRectFilled(box, ImVec2(box.x + button, box.y + button), ImGui::GetColorU32(theme::gray(3)), theme::kFieldRounding);
        ImGui::SetItemTooltip("%s", tr("Help"));
        {
            theme::FontScope font(theme::kBodyLarge, true);
            const ImVec2 g = ImGui::CalcTextSize("?");
            draw->AddText(ImVec2(box.x + (button - g.x) * 0.5f, box.y + (button - g.y) * 0.5f), ImGui::GetColorU32(theme::gray(11)), "?");
        }
        // The window has no padding or spacing of its own here
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * dpi, 8.0f * dpi));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * dpi, 8.0f * dpi));
        if (ImGui::BeginPopup("##help")) {
            if (ImGui::MenuItem(tr("Manual"), "Shift+F1")) m_shell.openManual();
            if (ImGui::MenuItem(tr("Keyboard Shortcuts"), "F1")) m_shell.showShortcuts();
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar(2);
    }

    // Jobs, left of the profile: the last finished ones with their output; a dot after a failure nobody looked at
    {
        const ImVec2 box(origin.x + width - inset - button * 3.0f - 8.0f * dpi, origin.y + 3.0f * dpi);
        ImGui::SetCursorScreenPos(box);
        if (ImGui::InvisibleButton("##jobsbutton", ImVec2(button, button))) m_openJobs = true;
        if (ImGui::IsItemHovered()) draw->AddRectFilled(box, ImVec2(box.x + button, box.y + button), ImGui::GetColorU32(theme::gray(3)), theme::kFieldRounding);
        ImGui::SetItemTooltip("%s", tr("Jobs"));
        const char* glyph = iconFont ? kIconOutput : "=";
        const ImVec2 g = ImGui::CalcTextSize(glyph);
        draw->AddText(ImVec2(box.x + (button - g.x) * 0.5f, box.y + (button - g.y) * 0.5f), ImGui::GetColorU32(theme::gray(11)), glyph);
        if (m_jobFailed) draw->AddCircleFilled(ImVec2(box.x + button - 5.0f * dpi, box.y + 5.0f * dpi), 3.0f * dpi, ImGui::GetColorU32(theme::danger()));
    }

    // Settings: the tooltip is only its shortcut; a dot while a newer Manager waits (Settings > General has the button)
    const ImVec2 gear(origin.x + width - inset - button + 4.0f * dpi, origin.y + 3.0f * dpi);
    ImGui::SetCursorScreenPos(gear);
    if (ImGui::InvisibleButton("##settings", ImVec2(button, button))) {
        if (managerUpdateAvailable()) m_settingsPage = SettingsPage::General;
        m_openSettings = true;
    }
    if (ImGui::IsItemHovered()) draw->AddRectFilled(gear, ImVec2(gear.x + button, gear.y + button), ImGui::GetColorU32(theme::gray(3)), theme::kFieldRounding);
    const std::string settingsKeys = m_shell.commands.shortcutOf("Settings");
    if (managerUpdateAvailable()) ImGui::SetItemTooltip("%s\n%s", settingsKeys.c_str(), managerUpdateText().c_str());
    else ImGui::SetItemTooltip("%s", settingsKeys.c_str());
    {
        const char* glyph = iconFont ? kIconSettings : "*";
        const ImVec2 g = ImGui::CalcTextSize(glyph);
        draw->AddText(ImVec2(gear.x + (button - g.x) * 0.5f, gear.y + (button - g.y) * 0.5f), ImGui::GetColorU32(theme::gray(11)), glyph);
    }
    if (managerUpdateAvailable()) draw->AddCircleFilled(ImVec2(gear.x + button - 5.0f * dpi, gear.y + 5.0f * dpi), 3.0f * dpi, ImGui::GetColorU32(theme::accent()));

    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + height));
}

void App::pageTitle(const char* title) {
    theme::FontScope font(theme::kSubtitle, true);
    ImGui::TextUnformatted(title);
}

std::string App::avatarFile() const { return pathJoin(userDirectory(), "github_" + m_avatarFor + ".png"); }

SDL_Texture* App::avatarTexture() {
    const std::string account = m_toolchain.githubAccount;
    if (account.empty() || !renderer) return nullptr;
    if (m_avatarLoaded == account) return m_avatar;
    m_avatarLoaded = account;
    if (m_avatar) SDL_DestroyTexture(m_avatar);
    m_avatar = nullptr;
    if (SDL_Surface* surface = loadPicture(pathJoin(userDirectory(), "github_" + account + ".png"))) { // GitHub serves a JPEG whatever the name says
        m_avatar = SDL_CreateTextureFromSurface(renderer, surface);
        if (m_avatar) SDL_SetTextureScaleMode(m_avatar, SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(surface);
    }
    return m_avatar;
}

bool App::actionButton(const char* glyph, const std::string& label, bool primary, const char* tooltip) {
    return mkkit::actionButton(glyph, label.c_str(), {.primary = primary, .iconFont = iconFont, .tooltip = tooltip});
}

// The project's icon with the suite's corners (mkkit/Projects.h); a missing project gets the "?" tile
void App::projectTile(const Project& p, float size) {
    m_projectIcons.setRenderer(renderer);
    mkkit::projectPicture(*ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), size, p.valid ? m_projectIcons.get(p) : ImTextureID{},
                          p.valid ? p.name : std::string());
    ImGui::Dummy(ImVec2(size, size));
}

const Project* App::selectedProject() const {
    for (const Project& p : m_catalog.projects())
        if (sameDirectory(m_selected, p.directory)) return &p;
    return nullptr;
}

// "<glyph> label" with the editor's icon glyphs (Fluent UI System Icons) when the icon font is loaded
float App::actionWidth(const char* glyph, const std::string& label) const {
    return mkkit::actionButtonWidth(glyph, label.c_str(), {.iconFont = iconFont});
}

std::string App::iconLabel(const char* glyph, const char* label) const {
    return iconFont ? std::string(glyph) + "  " + label : std::string(label);
}

bool App::iconButton(const char* glyph, const std::string& name, bool small, const char* detail, const std::string& suffix) {
    const bool clicked =
        mkkit::iconButton(glyph, name.c_str(), {.iconFont = iconFont, .small = small, .square = false, .detail = detail, .suffix = suffix.c_str()});
    // Every icon action has a second way in: a right-click item with its name (TOOL_DESIGN section 1)
    bool picked = false;
    if (ImGui::BeginPopupContextItem()) {
        picked = ImGui::MenuItem(iconLabel(glyph, name.c_str()).c_str());
        ImGui::EndPopup();
    }
    return clicked || picked;
}

void App::removeMissingProjects() {
    int removed = 0;
    for (const Project& p : m_catalog.projects())
        if (!p.valid) {
            m_catalog.removeRecent(p.directory);
            ++removed;
        }
    setStatus(trf("Removed %d missing project(s) from the list", removed), false);
    reload();
}

// The engine's own sample projects (no engine line: they live in the engine repo) can't be renamed (rename_project.ps1 refuses too)
bool App::canRename(const Project& p) const {
    const Engine* engine = p.valid ? m_catalog.engineFor(p) : nullptr;
    return engine && !p.engine.empty() && fileExists(pathJoin(engine->directory, "tools/rename_project.ps1"));
}

// An editor running on the project (its live info file and a live process)
bool App::editorOpen(const std::string& project) const {
    for (const mkcontract::live::Instance& i : mkcontract::live::findInstances(project))
        if (i.kind == "editor" && processAlive(i.pid)) return true;
    return false;
}

bool App::canMove(const Project& p) const {
    const Engine* engine = p.valid ? m_catalog.engineFor(p) : nullptr;
    return engine && !p.engine.empty() && fileExists(pathJoin(engine->directory, "tools/move_project.ps1"));
}

void App::movePopup() {
    if (!m_confirmMoveFor.empty() && !ImGui::IsPopupOpen("##move")) ImGui::OpenPopup("##move");
    if (!beginDialog("##move", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) return;
    const Project* project = nullptr;
    for (const Project& p : m_catalog.projects())
        if (sameDirectory(p.directory, m_confirmMoveFor)) project = &p;
    {
        theme::FontScope font(theme::kBody, true);
        ImGui::TextUnformatted(tr("Move the project folder?"));
    }
    ImGui::TextUnformatted(m_confirmMoveFor.c_str());
    ImGui::TextUnformatted(("-> " + m_confirmMoveTo).c_str());
    ImGui::TextDisabled("%s", tr("The build folder is deleted (it holds absolute paths): the game is rebuilt when it opens."));
    ImGui::Spacing();
    bool close = false;
    if (actionButton(kIconFolder, tr("Move"), true) && project) {
        const Engine* engine = m_catalog.engineFor(*project);
        if (editorOpen(project->directory)) setStatus(trf("Close the editor of %s first, then move it.", project->name.c_str()), true);
        else if (engine) {
            m_jobMoveFrom = project->directory;
            m_jobMoveTo = m_confirmMoveTo;
            runScript(trf("Move %s", project->name.c_str()), pathJoin(engine->directory, "tools/move_project.ps1"),
                      {"-Project", project->directory, "-To", m_confirmMoveTo});
            if (!m_job.running()) m_jobMoveFrom.clear();
        }
        close = true;
    }
    ImGui::SameLine();
    if (actionButton(kIconCancel, tr("Cancel")) || mkkit::cancelPressed()) close = true;
    if (close) {
        m_confirmMoveFor.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void App::startRename(const Project& p) {
    if (!canRename(p)) return;
    m_renaming = p.directory;
    std::snprintf(m_renameText, sizeof(m_renameText), "%s", p.name.c_str());
    m_renameFocus = true;
    m_renameActive = false;
}

void App::renamePopup() {
    if (!m_confirmRenameFor.empty() && !ImGui::IsPopupOpen("##rename")) ImGui::OpenPopup("##rename");
    if (!beginDialog("##rename", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) return;
    const Project* project = nullptr;
    for (const Project& p : m_catalog.projects())
        if (sameDirectory(p.directory, m_confirmRenameFor)) project = &p;
    if (project) {
        theme::FontScope font(theme::kBody, true);
        ImGui::TextUnformatted(trf("Rename %s to %s?", project->name.c_str(), m_confirmRenameTo.c_str()).c_str());
    }
    ImGui::TextDisabled("%s", tr("The exe name changes too, and the build folder is deleted: the game is rebuilt when it opens."));
    ImGui::Spacing();
    bool close = false;
    if (actionButton(kIconEdit, tr("Rename"), true) && project) {
        const Engine* engine = m_catalog.engineFor(*project);
        if (editorOpen(project->directory)) setStatus(trf("Close the editor of %s first, then rename it.", project->name.c_str()), true);
        else if (engine)
            runScript(trf("Rename %s", project->name.c_str()), pathJoin(engine->directory, "tools/rename_project.ps1"),
                      {"-Project", project->directory, "-Name", m_confirmRenameTo});
        close = true;
    }
    ImGui::SameLine();
    if (actionButton(kIconCancel, tr("Cancel")) || mkkit::cancelPressed()) close = true;
    if (close) {
        m_confirmRenameFor.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// Grouped by what the actions touch: opening | the folder on disk | the project's name and place | its icon | the list
void App::projectMenu(const Project& p, bool busy) {
    ImGui::BeginDisabled(busy || !p.valid);
    if (ImGui::MenuItem(tr("Open in Editor"), m_shell.commands.shortcutOf("Open in Editor").c_str())) requestRow(p.directory, RowAction::Open);
    if (ImGui::MenuItem(tr("Sync"))) requestRow(p.directory, RowAction::Sync);
    if (isGitProject(p.directory) && ImGui::MenuItem(tr("History..."))) requestRow(p.directory, RowAction::History);
    if (isGitProject(p.directory) && ImGui::MenuItem(tr("Share for review..."))) requestRow(p.directory, RowAction::Share);
    if (isGitProject(p.directory) && ImGui::MenuItem(tr("Back to main"))) requestRow(p.directory, RowAction::BackToMain);
    if (repoUsesLfs(p.directory) && ImGui::MenuItem(tr("Locks..."))) requestRow(p.directory, RowAction::Locks);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(busy || !p.valid || p.engine.empty() || !m_catalog.engineFor(p));
    if (ImGui::MenuItem(tr("Play"), m_shell.commands.shortcutOf("Play").c_str())) requestRow(p.directory, RowAction::Play);
    if (!m_codeEditor.empty() && ImGui::MenuItem(tr("Open in Code Editor"))) requestRow(p.directory, RowAction::Code);
    ImGui::EndDisabled();
    openWithMenu(p);
    ImGui::Separator();
    ImGui::BeginDisabled(busy || !p.valid || !m_catalog.engineFor(p));
    if (ImGui::MenuItem(tr("Build & Export..."))) requestRow(p.directory, RowAction::Export);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(busy || !p.valid || p.engine.empty()); // the engine's own samples have no engine line: they go with it
    if (ImGui::MenuItem(tr("Change Engine..."))) requestRow(p.directory, RowAction::ChangeEngine);
    ImGui::EndDisabled();
    ImGui::Separator();
    ImGui::BeginDisabled(!p.valid);
    if (ImGui::MenuItem(tr("Show Folder"))) SDL_OpenURL(("file:///" + p.directory).c_str());
    ImGui::EndDisabled();
    if (ImGui::MenuItem(tr("Copy Path"))) SDL_SetClipboardText(p.directory.c_str());
    ImGui::Separator();
    ImGui::BeginDisabled(busy || !canRename(p));
    if (ImGui::MenuItem(tr("Rename"), m_shell.commands.shortcutOf("Rename").c_str())) startRename(p);
    ImGui::EndDisabled();
    if (p.valid) {
        ImGui::BeginDisabled(busy || !canMove(p));
        if (ImGui::MenuItem(tr("Move Folder..."))) pickFolder(5, p.directory);
        ImGui::EndDisabled();
    } else if (ImGui::MenuItem(tr("Find Folder..."))) {
        pickFolder(4, p.directory);
    }
    ImGui::BeginDisabled(busy || !canRename(p)); // the copy gets its name from the same engine script
    if (ImGui::MenuItem(tr("Duplicate..."))) requestRow(p.directory, RowAction::Duplicate);
    if (ImGui::MenuItem(tr("Save as Template..."))) requestRow(p.directory, RowAction::SaveTemplate);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!p.valid);
    if (ImGui::MenuItem(tr("Archive..."))) requestRow(p.directory, RowAction::Archive);
    if (ImGui::MenuItem(tr("Size on Disk..."))) requestRow(p.directory, RowAction::Size);
    ImGui::EndDisabled();
    ImGui::Separator();
    ImGui::BeginDisabled(!p.valid);
    if (ImGui::MenuItem(tr("Change Icon..."))) pickIcon(p.directory);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!p.valid);
    if (ImGui::MenuItem(tr("Mods..."))) openMods(p);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!p.valid || p.icon.empty());
    if (ImGui::MenuItem(tr("Use Default Icon"))) resetIcon(p.directory);
    ImGui::EndDisabled();
    ImGui::Separator();
    if (ImGui::MenuItem(tr("Tags..."))) requestRow(p.directory, RowAction::Tags);
    if (ImGui::MenuItem(tr("Favorite"), nullptr, p.favorite)) {
        m_pendingFavorite = p.directory;
        m_pendingFavoriteOn = !p.favorite;
    }
    if (ImGui::MenuItem(tr("Remove from List"), m_shell.commands.shortcutOf("Remove from List").c_str())) m_pendingRemove = p.directory;
}

void App::projectsTab() {
    toolchainBanner();
    const bool busy = m_job.running();
    const std::vector<Project>& projects = m_catalog.projects();
    const std::string importLabel = iconLabel(kIconFolder, tr("Import..."));

    // Nothing in the list yet: say what to do instead of showing an empty table
    if (projects.empty()) {
        mkkit::emptyState(tr("Make a new game, or drag a folder that has mealkit.project in here."), [&] {
            ImGui::BeginDisabled(busy);
            if (actionButton(kIconAdd, tr("New Project"), true)) m_openNew = true;
            ImGui::SameLine();
            if (actionButton(kIconDownload, tr("Get Game..."), false, tr("Receive a game from its git address, with the engine it needs."))) m_openGet = true;
            ImGui::SameLine();
            if (actionButton(kIconFolder, tr("Import..."))) pickFolder(0);
            ImGui::EndDisabled();
        });
        return;
    }

    // Projects whose folder is gone and throwaway ones in %TEMP% stay out of the list until asked for (favorites always show)
    int missing = 0, temp = 0;
    for (const Project& p : projects) {
        if (p.favorite) continue;
        if (!p.valid) ++missing;
        else if (p.temp) ++temp;
    }

    int shown = 0;
    for (const Project& p : projects) shown += matchesList(p) ? 1 : 0;
    const char* sorts[] = {tr("Recent"), tr("Name"), tr("Modified"), tr("Created")};
    const int sortColumns[] = {-1, 1, 4, 3}; // m_sortColumn: -1 recent order, 1 name, 4 modified, 3 created
    const int sortIndex = m_sortColumn < 0 ? 0 : m_sortColumn == 1 ? 1 : m_sortColumn == 4 ? 2 : 3;
    const ImGuiStyle& style = ImGui::GetStyle();
    float sortWidth = 0.0f;
    for (const char* label : sorts) sortWidth = std::max(sortWidth, ImGui::CalcTextSize(label).x);
    sortWidth += ImGui::GetFrameHeight() + style.FramePadding.x * 2;
    // The page's actions end the search row (one toolbar line, docs/UX_REVIEW.md 3.1)
    // Both buttons sit beside each other (Import, then New Project) with the item spacing between and after the sort box
    const float actionsWidth = actionWidth(kIconAdd, tr("New Project")) + actionWidth(kIconFolder, tr("Import...")) + actionWidth(kIconDownload, tr("Get Game...")) +
                               style.ItemSpacing.x * 3;
    const std::string searchHint = iconLabel(kIconSearch, trf("Search (%s)", m_shell.commands.shortcutOf("Search").c_str()).c_str());
    mkkit::searchField("##search", searchHint.c_str(), m_search, sizeof(m_search),
                       {.shown = shown, .total = static_cast<int>(projects.size()), .focus = std::exchange(m_focusSearch, false),
                        .width = ImGui::GetContentRegionAvail().x - sortWidth - actionsWidth - style.ItemSpacing.x});
    ImGui::SameLine();
    ImGui::SetNextItemWidth(sortWidth);
    if (ImGui::BeginCombo("##sort", sorts[sortIndex])) {
        for (int i = 0; i < 4; ++i)
            if (ImGui::Selectable(sorts[i], i == sortIndex)) {
                m_sortColumn = sortColumns[i];
                m_sortAscending = sortColumns[i] == 1; // newest first for the dates
            }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s", tr("Sort (favorites stay on top)"));
    ImGui::SameLine();
    ImGui::BeginDisabled(busy);
    if (actionButton(kIconDownload, tr("Get Game..."), false, tr("Receive a game from its git address, with the engine it needs."))) m_openGet = true;
    ImGui::SameLine();
    if (actionButton(kIconFolder, tr("Import..."), false, tr("Add a game's folder, or a folder with several games in it, to the list. Dragging it into the window does the same."))) pickFolder(0);
    ImGui::SameLine();
    if (actionButton(kIconAdd, tr("New Project"), true, m_shell.commands.shortcutOf("New Project").c_str())) m_openNew = true;
    ImGui::EndDisabled();
    ImGui::Dummy(ImVec2(0, 2.0f));
    tagFilterRow();
    if (missing + temp > 0 && !m_search[0] && m_tagFilter.empty()) {
        // One quiet line, not a red warning: these are leftovers, not something wrong with the user's games
        std::string what;
        if (missing > 0) what = trf("folder gone %d", missing);
        if (temp > 0) what += (what.empty() ? "" : ", ") + trf("temp folder %d", temp);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(theme::gray(11), "%s", (m_showHidden ? trf("Showing %d hidden project(s) (%s)", missing + temp, what.c_str())
                                                                : trf("%d project(s) hidden (%s)", missing + temp, what.c_str()))
                                                      .c_str());
        ImGui::SameLine();
        if (iconButton(m_showHidden ? kIconHide : kIconView, m_showHidden ? tr("Hide") : tr("Show"), true,
                       tr("Projects whose folder is gone, or that live in the temp folder"), m_showHidden ? tr("Hide") : tr("Show")))
            m_showHidden = !m_showHidden;
        if (missing > 0) {
            ImGui::SameLine();
            if (iconButton(kIconRemove, tr("Remove Missing from List"), true,
                           tr("Takes projects whose folder or mealkit.project is gone off the list (nothing is deleted)."), tr("Remove Missing from List")))
                removeMissingProjects();
        }
    }

    projectList(busy);

    // Changes picked in the list, now that it isn't being drawn
    if (!m_pendingFavorite.empty()) {
        m_catalog.setFavorite(m_pendingFavorite, m_pendingFavoriteOn);
        m_pendingFavorite.clear();
        reload();
    }
    if (!m_pendingRemove.empty()) {
        m_catalog.removeRecent(m_pendingRemove);
        setStatus(trf("Removed %s from the list (the folder is kept)", m_pendingRemove.c_str()), false);
        m_pendingRemove.clear();
        reload();
    }
    if (!m_pendingAction.empty()) {
        const std::string folder = m_pendingAction;
        const RowAction action = m_pendingKind;
        m_pendingAction.clear();
        for (const Project& p : m_catalog.projects()) {
            if (!sameDirectory(p.directory, folder)) continue;
            if (!p.valid && action != RowAction::Locate && action != RowAction::Tags) break; // a missing project can only be found again
            if (action == RowAction::Open) openProject(p);
            else if (action == RowAction::BuildAndOpen) {
                if (const Engine* engine = m_catalog.engineFor(p); engine && engine->editorExe.empty()) buildEditor(engine->directory, p.directory);
                else openProject(p);
            }
            else if (action == RowAction::Sync) startSync(p);
            else if (action == RowAction::Share) {
                m_shareFolder = p.directory;
                m_shareBack = false;
                m_shareStage = ShareStage::Ask;
                m_shareTitle[0] = 0;
                m_shareResult = {};
                m_openShare = true;
            }
            else if (action == RowAction::BackToMain) {
                m_shareFolder = p.directory;
                startShare(true);
            }
            else if (action == RowAction::History) {
                m_historyFolder = p.directory;
                m_history.clear();
                m_historyFiles.clear();
                m_historySelected = -1;
                m_historyFilesLoaded = false;
                m_historyListed = false;
                m_historyConfirm = false;
                m_historyMessage.clear();
                m_openHistory = true;
                startHistoryJob(HistoryJob::List, {"--history", p.directory});
            }
            else if (action == RowAction::Locks) {
                m_locksFolder = p.directory;
                m_locks.clear();
                m_lockable.clear();
                m_lockableLoaded = false;
                m_locksListed = false;
                m_locksMessage.clear();
                m_locksFilter[0] = 0;
                m_openLocks = true;
                startLocksJob(LocksJob::List, {"--locks", p.directory});
            }
            else if (action == RowAction::ChangeEngine) openEngineChange(p);
            else if (action == RowAction::Duplicate) openDuplicate(p);
            else if (action == RowAction::SaveTemplate) openSaveTemplate(p);
            else if (action == RowAction::Play) playGame(p);
            else if (action == RowAction::Code) openCode(p);
            else if (action == RowAction::Archive) openArchive(p);
            else if (action == RowAction::Tags) openTags(p);
            else if (action == RowAction::Size) openSize(p);
            else if (action == RowAction::Export) openExport(p);
            else if (action == RowAction::Locate) {
                pickFolder(4, p.directory);
            } else if (action == RowAction::FindEngine) {
                pickFolder(8, p.directory);
            } else if (action == RowAction::InstallEngine) {
                if (const Release* release = releaseFor(p)) requestEngineInstall(*release);
            }
            break;
        }
    }
}

} // namespace mkmanager
