// Manager window: settings, engine install, opening projects, scripts, folder picks.
#include "AppShared.h"

namespace mkmanager {

// Settings: a modal with General and Engines on its left (the things people change now and then; docs/UX_REVIEW.md 3.4)
void App::settingsPopup() {
    if (m_openSettings) {
        ImGui::OpenPopup("##settings");
        m_openSettings = false;
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x * 0.8f, viewport->WorkSize.y * 0.8f));
    m_settingsShown = false;
    if (!ImGui::BeginPopupModal("##settings", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) return;
    m_settingsShown = true;
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    // The strip moves in here: the one below can't be clicked while Settings is open, and engines are installed from this page
    const float strip = statusVisible() ? ImGui::GetFrameHeightWithSpacing() : 0.0f;
    {
        theme::FontScope font(theme::kSubtitle, true);
        ImGui::TextUnformatted(tr("Settings"));
    }
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
    if (iconButton(kIconCancel, tr("Close"), false, "Esc") || (mkkit::cancelPressed() && !ImGui::GetIO().WantTextInput))
        ImGui::CloseCurrentPopup();
    ImGui::Spacing();

    struct Item {
        SettingsPage page;
        const char* glyph;
        const char* label;
    };
    const Item items[] = {{SettingsPage::General, kIconSettings, tr("General")}, {SettingsPage::Engines, kIconEngines, tr("Engines")}};
    // Nav items: padded off the panel's edges, each label vertically centered with a gap from the left wall
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * dpi, 8.0f * dpi));
    ImGui::BeginChild("##settingsnav", ImVec2(190.0f * dpi, -strip), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    const float itemHeight = 40.0f * dpi;
    for (const Item& item : items) {
        const bool current = m_settingsPage == item.page;
        ImGui::PushID(item.label);
        ImGui::PushStyleColor(ImGuiCol_Header, theme::gray(5));
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##nav", current, 0, ImVec2(0, itemHeight))) m_settingsPage = item.page;
        ImGui::PopStyleColor();
        theme::FontScope font(theme::kBody, current);
        const std::string label = iconLabel(item.glyph, item.label);
        const float textY = at.y + (itemHeight - ImGui::GetTextLineHeight()) * 0.5f;
        ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + 12.0f * dpi, textY), ImGui::GetColorU32(current ? theme::gray(12) : theme::gray(11)),
                                            label.c_str());
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##settingspage", ImVec2(0, -strip), ImGuiChildFlags_AlwaysUseWindowPadding);
    if (m_settingsPage == SettingsPage::General) generalSettings();
    else enginesTab();
    ImGui::EndChild();
    if (strip > 0.0f) statusBar();
    ImGui::EndPopup();
}

void App::generalSettings() {
    pageTitle(tr("General"));
    ImGui::Spacing();

    // Language: the editor settings' language line, shared with the editor and the tools (docs/UX_REVIEW.md 3.4)
    {
        const std::string current = language();
        const char* preview = "English";
        for (const mkkit::Language& l : mkkit::languages()) // each in its own language, never translated
            if (l.code == current) preview = l.name.c_str();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr("Language"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(200.0f * ImGui::GetStyle().FontScaleDpi);
        if (ImGui::BeginCombo("##language", preview)) {
            for (const mkkit::Language& l : mkkit::languages())
                if (ImGui::Selectable(l.name.c_str(), l.code == current) && l.code != current) {
                    if (!mkkit::saveLanguage(l.code)) setStatus(trf("Cannot save the language: %s", userDirectory().c_str()), true);
                }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", tr("The editor and the tools use the same language."));
        ImGui::PopTextWrapPos();
    }
    // The size of text and controls on top of the display's own scale; this window only
    {
        static constexpr int kScales[] = {75, 90, 100, 110, 125, 150, 175, 200};
        const auto text = [](int percent) { return std::to_string(percent) + "%"; };
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr("Size of text and buttons"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110.0f * ImGui::GetStyle().FontScaleDpi);
        if (ImGui::BeginCombo("##uiscale", text(m_uiScale).c_str())) {
            for (const int percent : kScales)
                if (ImGui::Selectable(text(percent).c_str(), percent == m_uiScale)) {
                    m_uiScale = percent;
                    writeSetting("uiScale", percent == 100 ? std::string() : std::to_string(percent));
                }
            ImGui::EndCombo();
        }
    }
    languagePacks();
    ImGui::Spacing();
    ImGui::SeparatorText(tr("New projects"));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr("Default location"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::InputText("##location", m_newLocation, sizeof(m_newLocation), ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit())
        saveProjectLocation(m_newLocation);
    ImGui::SameLine();
    if (iconButton(kIconFolder, tr("Location"))) pickFolder(3);

    ImGui::Spacing();
    ImGui::SeparatorText(tr("Shared build cache"));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", tr("Optional: a ccache storage address your team shares (http://host:8080|layout=bazel, file:/mnt/team/ccache). Builds on Linux and macOS fetch what a team mate already compiled; changes apply after a restart."));
    ImGui::PopTextWrapPos();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##buildcache", tr("Empty: every PC compiles for itself"), m_buildCache, sizeof(m_buildCache), ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit())
        saveBuildCache(m_buildCache);

    ImGui::Spacing();
    ImGui::SeparatorText("MkManager");
    ImGui::TextUnformatted(trf("Version %s", MKMANAGER_VERSION).c_str());
    // A newer Manager in the release index: applied only to the installed copy (a dev build in buildin is left alone)
    if (managerUpdateAvailable()) {
        ImGui::TextColored(theme::accent(), "%s", managerUpdateText().c_str());
        if (!m_managerRelease.notes.empty()) {
            ImGui::SameLine();
            if (iconButton(kIconOutput, tr("What's New"), true, nullptr, tr("What's New"))) showNotes("MkManager " + m_managerRelease.version, m_managerRelease.notes);
        }
        if (!installedCopy()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%s", tr("This copy doesn't update itself. If a package manager installed it, update it there."));
            ImGui::PopTextWrapPos();
        } else if (m_update.running()) {
            const std::string progress = mkkit::progressText(m_update.progress());
            ImGui::TextDisabled("%s  %s", tr("Downloading"), progress.c_str());
        } else {
            ImGui::BeginDisabled(m_job.running());
            if (actionButton(kIconSync, managerUpdateReady() ? tr("Restart Now") : tr("Update and Restart"), true)) updateManager();
            ImGui::EndDisabled();
        }
    }
    if (installedCopy()) {
        bool automatic = updateChoice().automatic;
        if (checkbox(tr("Update MkManager automatically"), &automatic)) {
            writeSetting("autoUpdate", automatic ? std::string() : "off");
            if (automatic) stageUpdate();
            else m_update.stop();
        }
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", tr("Downloads a new version in the background. The next start switches to it."));
        ImGui::PopTextWrapPos();
    }
    if (checkbox(tr("Get preview versions"), &m_previewReleases)) {
        writeSetting("previewReleases", m_previewReleases ? "on" : std::string());
        readReleases();
        writeAvailableToolsFile();
        stageUpdate();
    }
    ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", tr("Versions of MkManager, the engine and the tools that are still being tried out."));
    ImGui::PopTextWrapPos();
    ImGui::TextDisabled("%s", userDirectory().c_str());
    ImGui::SameLine();
    if (iconButton(kIconFolderOpen, tr("Show Folder"), true)) SDL_OpenURL(("file:///" + userDirectory()).c_str());
    // No glyph of its own: words (engine docs/TOOL_DESIGN.md section 1)
    if (ImGui::Button(tr("Keyboard Shortcuts"))) {
        m_shell.showShortcuts();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SetItemTooltip("%s", m_shell.commands.shortcutOf("Keyboard Shortcuts").c_str());
}

// [Update and Restart], [Restart Now]: finishJob starts the new Manager
void App::updateManager() {
    std::vector<std::string> args = {"apply", "-To", managerFolder()};
    if (!managerUpdateReady()) args = withPreview({"update", "-Index", releaseIndex(), "-To", managerFolder()});
    startJob(jobSpec(tr("Manager update"), powershellArgs(installerScript(), args), mkkit::StopMode::Ask, "update"));
}

bool App::managerUpdateReady() const {
    return managerUpdateAvailable() && !m_update.running() && m_stagedVersion == m_managerRelease.version;
}

std::string App::managerUpdateText() const {
    if (managerUpdateReady() && updateChoice().automatic) return trf("MkManager %s is ready. It starts the next time you open MkManager.", m_managerRelease.version.c_str());
    return trf("MkManager %s is available.", m_managerRelease.version.c_str());
}

// After the release list was read: gets a newer Manager ready, silently. Without a connection the next list tries again
void App::stageUpdate() {
    if (!selfUpdate || m_update.running()) return;
    StagedUpdate staged = stagedUpdate();
    if (!staged.version.empty() && !m_managerRelease.version.empty() && staged.version != m_managerRelease.version) { // withdrawn, a preview not wanted any more, or older
        std::error_code ec;
        std::filesystem::remove_all(mkcontract::pathOf(mkcontract::joinPath(managerFolder(), ".update")), ec);
        staged = {};
    }
    m_stagedVersion = staged.version;
    if (!shouldStage(m_managerRelease.version, staged, MKMANAGER_VERSION, updateChoice())) return;
    mkkit::JobSpec spec = quietJob(tr("Manager update"), powershellArgs(installerScript(), withPreview({"stage", "-Index", releaseIndex(), "-To", managerFolder()})),
                                   jobKey({"stage", m_managerRelease.version}));
    spec.stop = mkkit::StopMode::Ask;
    m_update.start(std::move(spec));
}

void App::takeStagedUpdate() {
    if (!m_update.takeFinished()) return;
    m_stagedVersion = stagedUpdate().version;
    if (m_update.exitCode() == kUpdateDoesNotRun) writeSetting("updateFailed", m_update.key().substr(m_update.key().find('\t') + 1));
}

void App::installLanguage(const std::string& code) {
    queueJob(jobSpec(trf("Install language %s", code.c_str()),
                     powershellArgs(installerScript(), {"language", "-Index", releaseIndex(), "-Name", code, "-Root", languagesRoot()}), mkkit::StopMode::Ask,
                     jobKey({"language", code})));
}

// Language packs for the editor and the tools (docs: engine DECISIONS 2026-12-16 "Language packs"): one row per pack in the release index, then the installed ones the
// index doesn't list. A pack is one file in <user folder>/languages; each scans it at start next to its own languages
void App::languagePacks() {
    if (m_languageReleases.empty() && m_installedLanguages.empty()) return;
    ImGui::Spacing();
    ImGui::SeparatorText(tr("Language packs"));
    const bool busy = m_job.running();
    const auto row = [&](const std::string& code, const std::string& name, const std::string& installed, const LanguageRelease* release) {
        ImGui::PushID(code.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s (%s)", name.c_str(), code.c_str());
        if (!installed.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", installed.c_str());
        }
        ImGui::BeginDisabled(busy);
        const bool have = std::any_of(m_installedLanguages.begin(), m_installedLanguages.end(), [&](const InstalledLanguage& l) { return l.code == code; });
        const bool newer = release && have && versionLess(installed, release->version);
        if (release && (!have || newer)) {
            ImGui::SameLine();
            if (actionButton(have ? kIconSync : kIconDownload, have ? tr("Update") : tr("Install"))) installLanguage(code);
        }
        if (have) {
            ImGui::SameLine();
            if (actionButton(kIconRemove, tr("Remove")))
                startJob(jobSpec(trf("Remove language %s", code.c_str()),
                                 powershellArgs(installerScript(), {"removelanguage", "-Name", code, "-Root", languagesRoot()}), mkkit::StopMode::None,
                                 jobKey({"removelanguage", code})));
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    };
    for (const LanguageRelease& r : m_languageReleases) {
        std::string installed;
        for (const InstalledLanguage& l : m_installedLanguages)
            if (l.code == r.code) installed = l.version;
        row(r.code, r.name, installed, &r);
    }
    for (const InstalledLanguage& l : m_installedLanguages)
        if (std::none_of(m_languageReleases.begin(), m_languageReleases.end(), [&](const LanguageRelease& r) { return r.code == l.code; })) row(l.code, l.name, l.version, nullptr);
}

// Tools of the release index made for this engine's MINOR and this Manager's protocol, not installed at that version yet (newest per name)
std::vector<const ToolRelease*> App::toolsForEngine(const std::string& version) const {
    std::vector<const ToolRelease*> out;
    const std::string minor = minorOf(version);
    for (const ToolRelease& r : m_toolReleases) {
        if (r.protocol != kLiveProtocol || std::find(r.engines.begin(), r.engines.end(), minor) == r.engines.end()) continue;
        const Tool* installed = m_catalog.installedTool(r.name);
        if (installed && !versionLess(installed->version, r.version)) continue;
        auto same = std::find_if(out.begin(), out.end(), [&](const ToolRelease* t) { return t->name == r.name; });
        if (same == out.end()) out.push_back(&r);
        else if (versionLess((*same)->version, r.version)) *same = &r;
    }
    return out;
}

void App::requestEngineInstall(const Release& release) {
    const std::vector<const ToolRelease*> tools = toolsForEngine(release.version);
    if (tools.empty()) {
        installEngine(release.version);
        return;
    }
    m_engineToInstall = release;
    m_engineTools.clear();
    for (const ToolRelease* t : tools) m_engineTools.push_back({t->name, true});
}

void App::engineInstallPopup() {
    if (!m_engineTools.empty() && !ImGui::IsPopupOpen("##engineinstall")) ImGui::OpenPopup("##engineinstall");
    if (!beginDialog("##engineinstall", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) return;
    const std::vector<const ToolRelease*> tools = toolsForEngine(m_engineToInstall.version);
    {
        theme::FontScope font(theme::kBody, true);
        ImGui::TextUnformatted(trf("Install engine %s", m_engineToInstall.version.c_str()).c_str());
    }
    if (!m_engineToInstall.notes.empty()) {
        ImGui::SameLine();
        if (iconButton(kIconOutput, tr("What's New"), true)) {
            showNotes(trf("Engine %s", m_engineToInstall.version.c_str()), m_engineToInstall.notes);
            notesDialog(); // over this window
        }
    }
    ImGui::TextDisabled("%s", tr("Tools for this engine can come along:"));
    ImGui::Spacing();
    double total = static_cast<double>(m_engineToInstall.size);
    ImGui::TextUnformatted(trf("Engine %s", m_engineToInstall.version.c_str()).c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("%.0f MB", static_cast<double>(m_engineToInstall.size) / (1024.0 * 1024.0));
    for (auto& [name, on] : m_engineTools) {
        const ToolRelease* release = nullptr;
        for (const ToolRelease* t : tools)
            if (t->name == name) release = t;
        if (!release) continue;
        checkbox((name + " " + release->version + "##" + name).c_str(), &on);
        ImGui::SameLine();
        ImGui::TextDisabled("%.0f MB", static_cast<double>(release->size) / (1024.0 * 1024.0));
        if (on) total += static_cast<double>(release->size);
    }
    ImGui::Separator();
    ImGui::TextUnformatted(trf("Total %.0f MB", total / (1024.0 * 1024.0)).c_str());
    ImGui::Spacing();
    bool close = false;
    if (actionButton(kIconDownload, tr("Install"), true)) {
        std::vector<std::string> chosen;
        for (const auto& [name, on] : m_engineTools)
            if (on) chosen.push_back(name);
        installEngine(m_engineToInstall.version, chosen);
        close = true;
    }
    ImGui::SameLine();
    if (actionButton(kIconCancel, tr("Cancel")) || mkkit::cancelPressed()) close = true;
    if (close) {
        m_engineTools.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// The tools picked with it wait in the queue: they are matched to installed engines, and aren't installed when the engine isn't
void App::installEngine(const std::string& version, const std::vector<std::string>& tools) {
    if (jobState(jobKey({"engine", version})) != JobState::None) return;
    std::string names;
    for (const std::string& t : tools) names += (names.empty() ? "" : ",") + t;
    const std::string key = names.empty() ? jobKey({"engine", version}) : jobKey({"engine", version, names});
    queueJob(jobSpec(trf("Install engine %s", version.c_str()),
                     powershellArgs(installerScript(), {"engine", "-Index", releaseIndex(), "-Version", version, "-Root", enginesRoot()}), mkkit::StopMode::Ask, key));
    for (const std::string& t : tools) installTool(t, key);
}

void App::openProject(const Project& project) {
    bool byVersion = false;
    const Engine* engine = m_catalog.engineFor(project, &byVersion);
    if (!engine) {
        setStatus(trf("The engine of %s was not found: %s", project.name.c_str(), project.engine.c_str()), true);
        return;
    }
    if (engine->editorExe.empty()) {
        setStatus(trf("The editor of engine %s is not built yet - build it on the Engines tab.", engine->version.c_str()), true);
        return;
    }
    // Found by version: point the engine line at this PC's engine, since the project's build.bat builds with that folder
    std::string repointed;
    if (byVersion) {
        if (!setProjectEngine(project.directory, engine->directory)) {
            setStatus(trf("Cannot update the engine line of %s", project.name.c_str()), true);
            return;
        }
        repointed = trf(" (engine line now %s)", engine->directory.c_str());
    }
    std::string error;
    if (!launchDetached({engine->editorExe, "--project", project.directory}, error)) {
        setStatus(trf("Cannot start the editor: %s", error.c_str()), true);
        return;
    }
    m_records.setOpened(project.directory, static_cast<long long>(std::time(nullptr)));
    m_catalog.addRecent(project.directory); // the editor adds it too when opening, but this fixes the list order right away
    setStatus(trf("Opened %s", project.name.c_str()) + repointed, false);
    // The editor takes over from here: the Manager closes, unless a job of its own still runs
    if ((!m_job.running() || m_job.quiet()) && m_job.waiting().empty()) quitRequested = true;
    else reload();
}

void App::runScript(const std::string& label, const std::string& script, const std::vector<std::string>& args,
                    const std::string& addOnSuccess) {
    if (startJob(jobSpec(label, powershellArgs(script, args)))) m_jobAdd = addOnSuccess;
}

void App::pickFolder(int purpose, const std::string& project) {
    {
        std::lock_guard<std::mutex> lock(m_pickMutex);
        m_pickPurpose = purpose;
        m_pickProject = project;
        m_picked = "\x01"; // waiting
    }
    g_pickTarget = {&m_pickMutex, &m_picked};
    const char* start = purpose == 2 || purpose == 3 ? m_newLocation : purpose == 6 ? m_getLocation : purpose == 9 ? m_copyLocation : nullptr;
    std::string parent;
    if (purpose == 5) {
        parent = project.substr(0, project.find_last_of("\\/"));
        start = parent.c_str();
    }
    SDL_ShowOpenFolderDialog(onFolderPicked, &g_pickTarget, window, start, false);
}

void App::takePickedFolder() {
    std::string picked;
    int purpose;
    {
        std::lock_guard<std::mutex> lock(m_pickMutex);
        if (m_pickPurpose < 0 || m_picked == "\x01") return;
        picked = m_picked;
        purpose = m_pickPurpose;
        m_pickPurpose = -1;
    }
    if (picked.empty()) return;
    if (purpose == 0) {
        if (!importProject(picked)) return;
    } else if (purpose == 1) {
        Engine e;
        if (!readEngine(picked, e)) {
            setStatus(trf("%s is not a MealKit engine folder (VERSION, tools\\new_project.ps1)", picked.c_str()), true);
            return;
        }
        m_catalog.addEngine(e.directory);
        setStatus(trf("Added engine %s", e.version.c_str()), false);
    } else if (purpose == 8) { // [Find Engine...] of a project whose engine isn't in the list
        Engine e;
        if (!readEngine(picked, e)) {
            setStatus(trf("%s is not a MealKit engine folder (VERSION, tools\\new_project.ps1)", picked.c_str()), true);
            return;
        }
        m_catalog.addEngine(e.directory);
        reload();
        // An engine of the version the project names is used by itself; otherwise the project has to point at it
        for (const Project& p : m_catalog.projects()) {
            if (!sameDirectory(p.directory, m_pickProject) || m_catalog.engineFor(p)) continue;
            if (!setProjectEngine(p.directory, e.directory)) {
                setStatus(trf("Cannot write %s", pathJoin(p.directory, mkcontract::kProjectFile).c_str()), true);
                return;
            }
        }
        setStatus(trf("Added engine %s", e.version.c_str()), false);
    } else if (purpose == 4) { // the missing project is here now
        Project p;
        if (!readProject(picked, p)) {
            setStatus(trf("%s has no mealkit.project", picked.c_str()), true);
            return;
        }
        m_catalog.replaceProject(m_pickProject, p.directory);
        m_records.moved(m_pickProject, p.directory);
        m_selected = p.directory;
        setStatus(trf("Found %s: %s", p.name.c_str(), p.directory.c_str()), false);
    } else if (purpose == 5) { // move into the picked folder, keeping the folder's own name
        const std::string leaf = m_pickProject.substr(m_pickProject.find_last_of("\\/") + 1);
        const std::string to = pathJoin(picked, leaf);
        if (sameDirectory(to, m_pickProject)) return;
        m_confirmMoveFor = m_pickProject;
        m_confirmMoveTo = to;
    } else if (purpose == 7) { // [Mods...] > [Prepare Models...]: the mod folder to cook
        if (m_modCookTool.empty() || !startJob(jobSpec(trf("Prepare models in %s", picked.c_str()), {m_modCookTool, picked}))) return;
        setStatus(trf("Preparing models in %s...", picked.c_str()), false);
        return;
    } else if (purpose == 9) {
        std::snprintf(m_copyLocation, sizeof(m_copyLocation), "%s", picked.c_str());
        return;
    } else if (purpose == 10) { // the archive keeps its file name
        const std::string file = m_archiveFile;
        std::snprintf(m_archiveFile, sizeof(m_archiveFile), "%s", pathJoin(picked, folderName(file)).c_str());
        return;
    } else if (purpose == 6) { // where [Get Game] puts the game
        std::snprintf(m_getLocation, sizeof(m_getLocation), "%s", picked.c_str());
    } else {
        std::snprintf(m_newLocation, sizeof(m_newLocation), "%s", picked.c_str());
        if (purpose == 3) saveProjectLocation(m_newLocation);
    }
    reload();
}

} // namespace mkmanager
