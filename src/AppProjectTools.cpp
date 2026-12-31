// Manager window: a project's copy, archive, tags and size on disk, and what its git repository holds.
#include "AppShared.h"

#include <mkkit/Status.h>

namespace mkmanager {
namespace {

void wake() {
    SDL_Event event{};
    event.type = SDL_EVENT_USER;
    SDL_PushEvent(&event);
}

std::string parentOf(const std::string& directory) { return directory.substr(0, directory.find_last_of("\\/")); }

std::string today() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char text[16];
    std::strftime(text, sizeof text, "%Y-%m-%d", &local);
    return text;
}

void dialogTitle(const std::string& text) {
    theme::FontScope font(theme::kBody, true);
    ImGui::TextUnformatted(text.c_str());
}

} // namespace

App::App() : m_git([](const std::vector<std::string>& args, std::string& output) { return runProcess(args, output); }, wake) {}

// --------------------------------------------------------------------------------------------------------------- Git

void App::readGitStates() {
    m_gitRead = ImGui::GetTime();
    std::vector<std::string> folders;
    for (const Project& p : m_catalog.projects())
        if (p.valid && !p.temp && isGitProject(p.directory)) folders.push_back(p.directory);
    m_git.read(std::move(folders));
}

void App::focusGained() {
    if (ImGui::GetTime() - m_gitRead > 5.0) readGitStates();
    // A window that stays open for days hears of new versions, too
    constexpr Uint64 kReleasesAge = 6ull * 60 * 60 * 1000;
    if (m_releasesFetched && !m_jobListsReleases && SDL_GetTicks() - m_releasesTime > kReleasesAge) m_releasesFetched = false;
}

// ------------------------------------------------------------------------------------------------- Last opened, tags

long long App::lastOpened(const Project& p) const {
    const auto it = m_opened.find(p.directory);
    return it == m_opened.end() ? 0 : it->second;
}

bool App::matchesList(const Project& p) const {
    const ProjectRecord* record = m_records.find(p.directory);
    const auto tagged = [&](const auto& test) { return record && std::any_of(record->tags.begin(), record->tags.end(), test); };
    if (!m_tagFilter.empty() && !tagged([&](const std::string& t) { return t == m_tagFilter; })) return false;
    return containsNoCase(p.name, m_search) || containsNoCase(p.directory, m_search) || tagged([&](const std::string& t) { return containsNoCase(t, m_search); });
}

// The tags in use, above the list: one click shows only the projects with it, another shows all again
void App::tagFilterRow() {
    std::vector<std::string> tags;
    for (const std::string& t : m_records.allTags())
        if (std::any_of(m_catalog.projects().begin(), m_catalog.projects().end(), [&](const Project& p) {
                const ProjectRecord* r = m_records.find(p.directory);
                return r && std::find(r->tags.begin(), r->tags.end(), t) != r->tags.end();
            }))
            tags.push_back(t);
    if (std::find(tags.begin(), tags.end(), m_tagFilter) == tags.end()) m_tagFilter.clear();
    if (tags.empty()) return;
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    for (size_t i = 0; i < tags.size(); ++i) {
        const float width = ImGui::CalcTextSize(tags[i].c_str()).x + ImGui::GetStyle().FramePadding.x * 2;
        if (i > 0) {
            ImGui::SameLine();
            if (ImGui::GetCursorScreenPos().x + width > right) ImGui::NewLine();
        }
        const bool on = tags[i] == m_tagFilter;
        ImGui::PushID(static_cast<int>(i));
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, theme::accent());
        if (ImGui::Button(tags[i].c_str())) m_tagFilter = on ? std::string() : tags[i];
        if (on) ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s", on ? tr("Show every project again") : tr("Show only the projects with this tag"));
        ImGui::PopID();
    }
}

void App::openTags(const Project& p) {
    m_toolsProject = p.directory;
    const ProjectRecord* r = m_records.find(p.directory);
    std::snprintf(m_tagText, sizeof m_tagText, "%s", r ? joinTags(r->tags).c_str() : "");
    m_openTags = true;
}

void App::tagsDialog() {
    if (m_openTags) {
        ImGui::OpenPopup("##tags");
        m_openTags = false;
    }
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    if (!beginDialog("##tags", ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) return;
    dialogTitle(trf("Tags of %s", folderName(m_toolsProject).c_str()));
    const float width = 420.0f * dpi;
    ImGui::SetNextItemWidth(width);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##text", tr("prototype, 2D, client work"), m_tagText, sizeof m_tagText);
    const std::vector<std::string> now = parseTags(m_tagText);
    const std::vector<std::string> known = m_records.allTags();
    float x = 0.0f;
    for (size_t i = 0; i < known.size(); ++i) { // tags other projects have: a click adds or takes away
        const float w = ImGui::CalcTextSize(known[i].c_str()).x + ImGui::GetStyle().FramePadding.x * 2;
        if (i > 0 && x + w < width) ImGui::SameLine();
        else x = 0.0f;
        x += w + ImGui::GetStyle().ItemSpacing.x;
        const auto have = std::find(now.begin(), now.end(), known[i]);
        ImGui::PushID(static_cast<int>(i));
        if (have != now.end()) ImGui::PushStyleColor(ImGuiCol_Button, theme::accent());
        if (ImGui::Button(known[i].c_str())) {
            std::vector<std::string> next = now;
            if (have != now.end()) next.erase(next.begin() + (have - now.begin()));
            else next.push_back(known[i]);
            std::snprintf(m_tagText, sizeof m_tagText, "%s", joinTags(next).c_str());
        }
        if (have != now.end()) ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::TextDisabled("%s", tr("Separate them with commas. Only this PC sees them."));
    ImGui::Spacing();
    bool close = false;
    if (actionButton(kIconEdit, tr("Save Tags"), true) || mkkit::confirmPressed()) {
        if (!m_records.setTags(m_toolsProject, now)) setStatus(trf("Cannot write %s", mkcontract::userPath("manager_projects.txt").c_str()), true);
        close = true;
    }
    ImGui::SameLine();
    if (actionButton(kIconCancel, tr("Cancel")) || mkkit::cancelPressed()) close = true;
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// --------------------------------------------------------------------------------------------------------- Duplicate

void App::openDuplicate(const Project& p) {
    m_toolsProject = p.directory;
    std::snprintf(m_copyLocation, sizeof m_copyLocation, "%s", parentOf(p.directory).c_str());
    std::string name = p.name + "Copy";
    for (int n = 2; mkcontract::pathExists(pathJoin(m_copyLocation, name)); ++n) name = p.name + "Copy" + std::to_string(n);
    std::snprintf(m_copyName, sizeof m_copyName, "%s", name.c_str());
    m_saveTemplate = false;
    m_openDuplicate = true;
}

void App::openSaveTemplate(const Project& p) {
    m_toolsProject = p.directory;
    std::string name = p.name;
    for (int n = 2; mkcontract::pathExists(pathJoin(templatesRoot(), name)); ++n) name = p.name + std::to_string(n);
    std::snprintf(m_copyName, sizeof m_copyName, "%s", name.c_str());
    m_saveTemplate = true;
    m_openDuplicate = true;
}

void App::duplicateDialog() {
    if (m_openDuplicate) {
        ImGui::OpenPopup("##duplicate");
        m_openDuplicate = false;
    }
    if (!beginDialog("##duplicate", ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) return;
    const float width = 480.0f * ImGui::GetStyle().FontScaleDpi;
    dialogTitle(trf(m_saveTemplate ? "Save %s as a template" : "Duplicate %s", folderName(m_toolsProject).c_str()));
    ImGui::TextColored(theme::gray(11), "%s", tr("Name"));
    ImGui::SetNextItemWidth(width);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputText("##name", m_copyName, sizeof m_copyName, ImGuiInputTextFlags_AutoSelectAll);
    if (!m_saveTemplate) {
        ImGui::TextColored(theme::gray(11), "%s", tr("Location"));
        ImGui::SetNextItemWidth(width - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
        ImGui::InputText("##location", m_copyLocation, sizeof m_copyLocation);
        ImGui::SameLine();
        if (iconButton(kIconFolder, tr("Location"))) pickFolder(9);
    }
    const std::string target = pathJoin(m_saveTemplate ? templatesRoot() : std::string(m_copyLocation), m_copyName);
    const bool nameOk = validGameName(m_copyName), exists = nameOk && mkcontract::pathExists(target);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    if (!nameOk) ImGui::TextColored(theme::danger(), "%s", tr("Start with a letter; letters, digits and _ only (it becomes the exe name)."));
    else if (exists) ImGui::TextColored(theme::warning(), "%s", trf("%s already exists. Choose another name or location.", target.c_str()).c_str());
    else ImGui::TextDisabled("%s", m_saveTemplate ? tr("New Project can start from it: the project as it is now, without builds and git history.")
                                                  : tr("The copy starts without the builds and without the git history."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    bool close = false;
    ImGui::BeginDisabled(!nameOk || exists || (!m_saveTemplate && !m_copyLocation[0]) || m_job.running());
    if (actionButton(kIconCopy, m_saveTemplate ? tr("Save Template") : tr("Duplicate"), true)) {
        const std::string label = trf(m_saveTemplate ? "Save %s as a template" : "Duplicate %s", folderName(m_toolsProject).c_str());
        if (m_saveTemplate) {
            startJob(jobSpec(label, {managerExe(), "--save-template", m_toolsProject, "--name", m_copyName}, mkkit::StopMode::Ask, jobKey({"savetemplate", m_copyName})));
        } else if (startJob(jobSpec(label, {managerExe(), "--duplicate", m_toolsProject, "--name", m_copyName, "--path", m_copyLocation}, mkkit::StopMode::Ask,
                                    jobKey({"duplicate", target})))) {
            m_jobAdd = target;
        }
        close = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (actionButton(kIconCancel, tr("Cancel")) || mkkit::cancelPressed()) close = true;
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// ----------------------------------------------------------------------------------------------------------- Archive

void App::openArchive(const Project& p) {
    m_toolsProject = p.directory;
    const std::string base = pathJoin(parentOf(p.directory), folderName(p.directory) + "-" + today());
    std::string file = base + ".zip";
    for (int n = 2; mkcontract::pathExists(file); ++n) file = base + "-" + std::to_string(n) + ".zip";
    std::snprintf(m_archiveFile, sizeof m_archiveFile, "%s", file.c_str());
    m_archiveRemove = false;
    m_openArchive = true;
}

void App::archiveDialog() {
    if (m_openArchive) {
        ImGui::OpenPopup("##archive");
        m_openArchive = false;
    }
    if (!beginDialog("##archive", ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) return;
    const float width = 520.0f * ImGui::GetStyle().FontScaleDpi;
    dialogTitle(trf("Archive %s", folderName(m_toolsProject).c_str()));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    ImGui::TextDisabled("%s", tr("Packs the project into one zip file, with its git history and without builds and exports. The project's folder stays."));
    ImGui::PopTextWrapPos();
    ImGui::SetNextItemWidth(width - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
    ImGui::InputText("##file", m_archiveFile, sizeof m_archiveFile);
    ImGui::SameLine();
    if (iconButton(kIconFolder, tr("Location"))) pickFolder(10);
    std::string file = trimmedCopy(m_archiveFile);
    if (!file.empty() && (file.size() < 4 || file.compare(file.size() - 4, 4, ".zip") != 0)) file += ".zip";
    const bool exists = mkcontract::pathExists(file);
    if (exists) ImGui::TextColored(theme::warning(), "%s", tr("This file exists already."));
    checkbox(tr("Take it off the list when it is done"), &m_archiveRemove);
    ImGui::Spacing();
    bool close = false;
    ImGui::BeginDisabled(file.empty() || exists || m_job.running());
    if (actionButton(kIconDownload, tr("Archive"), true)) {
        startJob(jobSpec(trf("Archive %s", folderName(m_toolsProject).c_str()), powershellArgs(installerScript(), {"archive", "-From", m_toolsProject, "-Out", file}),
                         mkkit::StopMode::Ask, jobKey({"archive", file, m_archiveRemove ? m_toolsProject : std::string()})));
        close = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (actionButton(kIconCancel, tr("Cancel")) || mkkit::cancelPressed()) close = true;
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// ------------------------------------------------------------------------------------------------------ Size on disk

void App::startSize(bool clear) {
    stopSize();
    m_sizeStop = false;
    m_sizeBusy = true;
    m_sizeThread = std::thread([this, clear, folder = m_toolsProject] {
        std::string error;
        if (clear) clearBuildFolders(folder, error);
        const DiskUse use = measureProject(folder, m_sizeStop);
        {
            std::lock_guard<std::mutex> lock(m_sizeMutex);
            m_size = use;
            m_sizeError = error;
        }
        m_sizeBusy = false;
        wake();
    });
}

void App::stopSize() {
    m_sizeStop = true;
    if (m_sizeThread.joinable()) m_sizeThread.join();
}

void App::openSize(const Project& p) {
    m_toolsProject = p.directory;
    m_openSize = true;
    startSize(false);
}

void App::sizeDialog() {
    if (m_openSize) {
        ImGui::OpenPopup("##size");
        m_openSize = false;
    }
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    if (!beginDialog("##size", ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) return;
    const float width = 420.0f * dpi;
    dialogTitle(trf("Size of %s", folderName(m_toolsProject).c_str()));
    ImGui::Dummy(ImVec2(width, 0));
    const bool counting = m_sizeBusy;
    DiskUse use;
    std::string error;
    {
        std::lock_guard<std::mutex> lock(m_sizeMutex);
        use = m_size;
        error = m_sizeError;
    }
    const auto row = [&](const char* name, std::uint64_t bytes, bool strong = false) {
        theme::FontScope font(theme::kBody, strong);
        ImGui::TextUnformatted(name);
        const std::string text = counting ? std::string("...") : mkkit::bytesText(bytes);
        ImGui::SameLine(ImGui::GetCursorStartPos().x + width - ImGui::CalcTextSize(text.c_str()).x);
        ImGui::TextUnformatted(text.c_str());
    };
    row(tr("Game files"), use.total - use.build - use.exported - use.git);
    row(tr("Builds"), use.build);
    row(tr("Exports"), use.exported);
    if (counting || use.git > 0) row(tr("Git history"), use.git);
    ImGui::Separator();
    row(tr("Together"), use.total, true);
    ImGui::Spacing();
    const bool open = editorOpen(m_toolsProject);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    if (!error.empty()) ImGui::TextColored(theme::danger(), "%s", trf("Could not clear everything: %s", error.c_str()).c_str());
    if (open) ImGui::TextColored(theme::warning(), "%s", tr("Close the editor first to clear the build folders."));
    else ImGui::TextDisabled("%s", tr("Clearing the build folders deletes only what the next build makes again. That build takes longer."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    ImGui::BeginDisabled(counting || open || use.clearable == 0 || (m_job.running() && !m_job.quiet()));
    if (actionButton(kIconRemove, counting || use.clearable == 0 ? std::string(tr("Clear Build Folders")) : trf("Clear Build Folders (%s)", mkkit::bytesText(use.clearable).c_str())))
        startSize(true);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (actionButton(kIconCancel, tr("Close")) || mkkit::cancelPressed()) {
        m_sizeStop = true; // counting ends; clearing goes on
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void App::showRowDialog(const std::string& name, const std::string& folder) {
    static const std::pair<const char*, RowAction> kDialogs[] = {{"--change-engine-dialog", RowAction::ChangeEngine}, {"--duplicate-dialog", RowAction::Duplicate},
                                                                 {"--archive-dialog", RowAction::Archive},            {"--tags-dialog", RowAction::Tags},
                                                                 {"--size-dialog", RowAction::Size},                  {"--export-dialog", RowAction::Export}};
    for (const auto& [option, action] : kDialogs)
        if (name == option) requestRow(folder, action);
}

} // namespace mkmanager
