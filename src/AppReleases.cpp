// Manager window: what the release index offers. The list of engines to install, release notes, preview versions, removing an engine and going back to a
// tool's version before.
#include "AppShared.h"

namespace mkmanager {

void App::readReleases() {
    m_releases.clear();
    m_previewEngines.clear();
    for (Release& r : parseReleaseList(m_releaseOutput)) (r.preview && !m_previewReleases ? m_previewEngines : m_releases).push_back(std::move(r));
    m_toolReleases = parseToolReleases(m_releaseOutput);
    if (!m_previewReleases) std::erase_if(m_toolReleases, [](const ToolRelease& t) { return t.preview; });
    m_managerRelease = parseManagerRelease(m_releaseOutput, m_previewReleases);
    m_languageReleases = parseLanguageReleases(m_releaseOutput);
}

void App::showUpdated() { setStatus(trf("MkManager was updated to %s.", MKMANAGER_VERSION), false); }

void App::showCrash(const std::string& report) {
    if (!report.empty()) setStatus(trf("MkManager ended unexpectedly the last time. The report is %s (MkQA opens it).", report.c_str()), true);
}

const Release* App::releaseFor(const Project& p) const {
    for (const Release& r : m_previewEngines) // made with a preview: it needs exactly that one
        if (r.version == p.engineVersion) return &r;
    return Catalog::releaseFor(p, m_releases);
}

std::vector<std::string> App::withPreview(std::vector<std::string> args) const {
    if (m_previewReleases) args.push_back("-Preview");
    return args;
}

// The engines of the index: the newest patch of each MINOR, the older ones on request
void App::releaseTable() {
    const std::vector<std::vector<const Release*>> groups = releasesByMinor(m_releases);
    int older = 0;
    for (const auto& group : groups) older += static_cast<int>(group.size()) - 1;
    const float notes = ImGui::GetFrameHeight();
    if (ImGui::BeginTable("##releases", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn(tr("Version"), ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("0.00.00  ").x + ImGui::CalcTextSize(tr("preview")).x);
        ImGui::TableSetupColumn(tr("Size"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##notes", ImGuiTableColumnFlags_WidthFixed, notes);
        ImGui::TableSetupColumn("##install", ImGuiTableColumnFlags_WidthFixed, actionWidth(kIconDownload, tr("Install")));
        ImGui::TableHeadersRow();
        for (const auto& group : groups) {
            for (const Release* r : group) {
                if (r != group.front() && !m_showOlderEngines) break;
                ImGui::PushID(r->version.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(r->version.c_str());
                if (r->preview) {
                    ImGui::SameLine();
                    ImGui::TextColored(theme::warning(), "%s", tr("preview"));
                }
                ImGui::TableNextColumn();
                ImGui::Text("%.0f MB", static_cast<double>(r->size) / (1024.0 * 1024.0));
                ImGui::TableNextColumn();
                if (!r->notes.empty() && iconButton(kIconOutput, tr("What's New"), true)) showNotes(trf("Engine %s", r->version.c_str()), r->notes);
                ImGui::TableNextColumn();
                const JobState state = jobState(jobKey({"engine", r->version}));
                if (m_catalog.hasEngineVersion(r->version)) ImGui::TextUnformatted(tr("installed"));
                else if (state != JobState::None) ImGui::TextDisabled("%s", state == JobState::Waiting ? tr("Waiting") : tr("Installing..."));
                else if (actionButton(kIconDownload, tr("Install"))) requestEngineInstall(*r);
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    if (older > 0 && actionButton(m_showOlderEngines ? kIconHide : kIconView, m_showOlderEngines ? std::string(tr("Hide Older Versions")) : trf("Show Older Versions (%d)", older)))
        m_showOlderEngines = !m_showOlderEngines;
}

void App::showNotes(const std::string& title, const std::string& address) {
    m_notesTitle = title;
    m_notesAddress = address;
    m_notes.clear();
    m_notesError.clear();
    std::string text;
    if (const std::string file = notesFile(address); !file.empty() && mkcontract::readFile(file, text)) m_notes = parseNotes(text);
    m_openNotes = true;
}

void App::notesDialog() {
    if (m_openNotes) {
        ImGui::OpenPopup("##notes");
        m_openNotes = false;
    }
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const ImVec2 screen = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSize(ImVec2(std::min(760.0f * dpi, screen.x * 0.95f), std::min(560.0f * dpi, screen.y * 0.95f)), ImGuiCond_Appearing);
    if (!beginDialog("##notes", ImGuiWindowFlags_NoTitleBar)) return;
    // Fetched as soon as no other job runs
    if (m_notes.empty() && m_notesError.empty() && !m_job.running())
        m_job.start(quietJob(tr("Release notes"), powershellArgs(installerScript(), {"notes", "-From", m_notesAddress, "-Out", notesFile(m_notesAddress)}), jobKey({"notes", m_notesAddress})));
    {
        theme::FontScope font(theme::kSubtitle, true);
        ImGui::TextUnformatted(trf("What's new in %s", m_notesTitle.c_str()).c_str());
    }
    ImGui::Spacing();
    if (ImGui::BeginChild("##text", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() - ImGui::GetStyle().ItemSpacing.y))) {
        if (!m_notesError.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(theme::danger(), "%s", m_notesError.c_str());
            ImGui::PopTextWrapPos();
        } else if (m_notes.empty()) {
            ImGui::TextDisabled("%s", tr("Reading..."));
        }
        for (const NoteLine& line : m_notes) {
            if (line.kind == NoteLine::Kind::Title) continue; // the dialog has its own
            if (line.kind == NoteLine::Kind::Space) {
                ImGui::Spacing();
                continue;
            }
            const bool heading = line.kind == NoteLine::Kind::Heading;
            theme::FontScope font(heading ? theme::kBodyLarge : theme::kBody, heading);
            const float indent = line.kind == NoteLine::Kind::Bullet ? (14.0f + 16.0f * static_cast<float>(line.indent)) * dpi : 0.0f;
            if (indent > 0.0f) {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(at.x + indent - 8.0f * dpi, at.y + ImGui::GetTextLineHeight() * 0.5f), 2.0f * dpi, ImGui::GetColorU32(theme::gray(11)));
                ImGui::Indent(indent);
            }
            ImGui::TextWrapped("%s", line.text.c_str());
            if (indent > 0.0f) ImGui::Unindent(indent);
        }
    }
    ImGui::EndChild();
    if (!m_notesError.empty()) {
        if (actionButton(kIconRefresh, tr("Try Again"))) m_notesError.clear();
        ImGui::SameLine();
    }
    if (actionButton(kIconCancel, tr("Close")) || mkkit::cancelPressed()) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void App::engineRemovePopup() {
    if (!m_confirmEngineRemove.empty() && !ImGui::IsPopupOpen("##removeengine")) ImGui::OpenPopup("##removeengine");
    if (!beginDialog("##removeengine", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) return;
    const Engine* engine = nullptr;
    for (const Engine& e : m_catalog.engines())
        if (sameDirectory(e.directory, m_confirmEngineRemove)) engine = &e;
    bool close = !engine;
    if (engine) {
        {
            theme::FontScope font(theme::kBody, true);
            ImGui::TextUnformatted(trf("Remove engine %s from this PC?", engine->version.c_str()).c_str());
        }
        ImGui::TextUnformatted(engine->directory.c_str());
        ImGui::TextDisabled("%s", tr("Its folder is deleted. Your projects stay as they are, and it can be installed again."));
        ImGui::Spacing();
        ImGui::BeginDisabled(m_job.running());
        if (actionButton(kIconRemove, tr("Remove Engine"), true)) {
            startJob(jobSpec(trf("Remove engine %s", engine->version.c_str()),
                             powershellArgs(installerScript(), {"removeengine", "-Version", engine->version, "-Root", enginesRoot()}), mkkit::StopMode::None,
                             jobKey({"removeengine", engine->directory})));
            close = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (actionButton(kIconCancel, tr("Cancel")) || mkkit::cancelPressed()) close = true;
    }
    if (close) {
        m_confirmEngineRemove.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void App::goBack(const std::string& name) {
    const Tool* tool = m_catalog.installedTool(name);
    const std::string to = previousToolVersion(name);
    if (!tool || to.empty()) return;
    startJob(jobSpec(trf("Go back to %s %s", name.c_str(), to.c_str()), powershellArgs(installerScript(), {"toolback", "-Name", name, "-Root", toolsRoot()}),
                     mkkit::StopMode::None, jobKey({"toolback", name, tool->version, to})));
}

bool App::finishQuietJob() {
    const std::string key = m_job.key(), what = key.substr(0, key.find('\t'));
    const std::string subject = what.size() < key.size() ? key.substr(what.size() + 1) : std::string();
    const bool ok = m_job.exitCode() == 0;
    if (what == "notes") {
        if (subject != m_notesAddress) return true; // another one was opened meanwhile
        std::string text;
        if (ok && mkcontract::readFile(notesFile(subject), text)) m_notes = parseNotes(text);
        if (m_notes.empty()) m_notesError = m_job.output().empty() ? std::string(tr("Could not read the release notes.")) : m_job.output();
        return true;
    }
    if (what == "changecheck") {
        m_changeChecked = subject;
        m_changes = parseUpgradePreview(m_job.output());
        m_changeError = ok ? std::string() : m_job.output();
        return true;
    }
    if (what == "modules") {
        mkcontract::ModuleList list = mkcontract::parseModuleList(m_job.output());
        if (!ok && list.error.empty()) list.error = m_job.output();
        m_moduleLists[subject] = std::move(list);
        return true;
    }
    return false;
}

} // namespace mkmanager
