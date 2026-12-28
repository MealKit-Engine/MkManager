// Manager window: which engine a project uses. The dialog shows what the picked engine's upgrade_project.ps1 would change before it runs.
#include "AppShared.h"

namespace mkmanager {

void App::openEngineChange(const Project& p) {
    m_changeProject = p.directory;
    m_changeEngine.clear();
    m_changeRelease.clear();
    m_changeChecked.clear();
    m_changes.clear();
    m_changeError.clear();
    // The engine it opens with, when the project was made with another version (the row's [Upgrade]); else the newest other one
    const Engine* now = m_catalog.engineFor(p);
    if (now && m_catalog.needsUpgrade(p)) m_changeEngine = now->directory;
    else {
        const Engine* best = nullptr;
        for (const Engine& e : m_catalog.engines())
            if (e.version != p.engineVersion && (!best || versionLess(best->version, e.version))) best = &e;
        if (best) m_changeEngine = best->directory;
    }
    m_openEngineChange = true;
}

void App::engineChangeDialog() {
    if (m_openEngineChange) {
        ImGui::OpenPopup("##changeengine");
        m_openEngineChange = false;
    }
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const ImVec2 screen = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSize(ImVec2(std::min(640.0f * dpi, screen.x * 0.95f), std::min(520.0f * dpi, screen.y * 0.95f)), ImGuiCond_Appearing);
    if (!beginDialog("##changeengine", ImGuiWindowFlags_NoTitleBar)) return;
    const Project* project = nullptr;
    for (const Project& p : m_catalog.projects())
        if (p.valid && sameDirectory(p.directory, m_changeProject)) project = &p;
    if (!project) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    const Engine* now = m_catalog.engineFor(*project);
    const Engine* picked = nullptr;
    for (const Engine& e : m_catalog.engines())
        if (sameDirectory(e.directory, m_changeEngine)) picked = &e;
    {
        theme::FontScope font(theme::kBody, true);
        ImGui::TextUnformatted(trf("Engine of %s", project->name.c_str()).c_str());
    }
    if (!project->engineVersion.empty()) ImGui::TextDisabled("%s", trf("Now: %s", project->engineVersion.c_str()).c_str());
    ImGui::Spacing();

    const std::string preview = picked ? picked->version : !m_changeRelease.empty() ? trf("%s, not installed", m_changeRelease.c_str()) : std::string(tr("Choose an engine"));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##engine", preview.c_str())) {
        for (const Engine& e : m_catalog.engines()) {
            ImGui::PushID(e.directory.c_str());
            if (ImGui::Selectable(e.version.c_str(), &e == picked)) {
                m_changeEngine = e.directory;
                m_changeRelease.clear();
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s", e.directory.c_str());
            ImGui::PopID();
        }
        for (const Release& r : m_releases) {
            if (m_catalog.hasEngineVersion(r.version)) continue;
            if (ImGui::Selectable(r.version.c_str(), r.version == m_changeRelease)) {
                m_changeRelease = r.version;
                m_changeEngine.clear();
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s", trf("not installed, %.0f MB", static_cast<double>(r.size) / (1024.0 * 1024.0)).c_str());
        }
        ImGui::EndCombo();
    }

    const std::string target = picked ? picked->version : m_changeRelease;
    const bool same = picked && now && sameDirectory(now->directory, picked->directory) && picked->version == project->engineVersion;
    ImGui::PushTextWrapPos(0.0f);
    if (!target.empty() && versionLess(target, project->engineVersion))
        ImGui::TextColored(theme::warning(), "%s", tr("This engine is older. Files the project saved with the newer one may not open in it: keep a copy, or commit first."));
    if (picked && picked->editorExe.empty()) ImGui::TextColored(theme::warning(), "%s", tr("Its editor isn't built yet: build it on the Engines tab."));
    ImGui::PopTextWrapPos();

    // What would change, asked of the picked engine's own script
    const std::string script = picked ? pathJoin(picked->directory, "tools/upgrade_project.ps1") : std::string();
    const bool checked = picked && sameDirectory(m_changeChecked, picked->directory);
    if (picked && !same && !checked && !m_job.running())
        m_job.start(quietJob(tr("Engine change"), powershellArgs(script, {"-Project", project->directory, "-DryRun"}), jobKey({"changecheck", picked->directory})));
    const float buttons = ImGui::GetFrameHeightWithSpacing() + ImGui::GetTextLineHeightWithSpacing();
    if (ImGui::BeginChild("##changes", ImVec2(0, -buttons), ImGuiChildFlags_Borders)) {
        if (same) ImGui::TextDisabled("%s", tr("The project uses this engine."));
        else if (!picked) ImGui::TextDisabled("%s", m_changeRelease.empty() ? tr("Choose an engine to see what changes.") : tr("Install it first; then this window shows what changes."));
        else if (!checked) ImGui::TextDisabled("%s", tr("Reading what changes..."));
        else if (!m_changeError.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::danger());
            ImGui::TextWrapped("%s", m_changeError.c_str());
            ImGui::PopStyleColor();
        } else {
            const auto group = [&](const char* what, const char* heading, const ImVec4& color) {
                bool first = true;
                for (const UpgradeChange& c : m_changes) {
                    if (c.what != what) continue;
                    if (std::exchange(first, false)) ImGui::TextColored(color, "%s", heading);
                    ImGui::Bullet();
                    ImGui::TextWrapped("%s", c.file.c_str());
                }
            };
            if (m_changes.empty()) ImGui::TextDisabled("%s", tr("Only the engine lines of mealkit.project change."));
            group("modified", tr("You changed these: yours stay, the new ones are put beside them as .new"), theme::warning());
            group("updated", tr("Replaced with the new version"), theme::gray(11));
            group("converted", tr("Converted to the new format"), theme::gray(11));
            group("added", tr("Added"), theme::gray(11));
            group("removed", tr("Removed"), theme::gray(11));
        }
    }
    ImGui::EndChild();
    ImGui::TextDisabled("%s", tr("What is replaced is kept in the project's .upgrade_backup folder."));

    bool close = false;
    if (!m_changeRelease.empty() && !picked) {
        const JobState state = jobState(jobKey({"engine", m_changeRelease}));
        ImGui::BeginDisabled(state != JobState::None);
        if (actionButton(kIconDownload, trf("Install Engine %s", m_changeRelease.c_str()), true)) {
            m_changeAfterInstall = project->directory + "\t" + m_changeRelease;
            for (const Release& r : m_releases)
                if (r.version == m_changeRelease) requestEngineInstall(r);
            close = true;
        }
        ImGui::EndDisabled();
    } else {
        ImGui::BeginDisabled(!checked || !m_changeError.empty() || same || m_job.running());
        if (actionButton(kIconUp, tr("Change Engine"), true)) {
            if (editorOpen(project->directory)) setStatus(trf("Close the editor of %s first, then change its engine.", project->name.c_str()), true);
            else
                startJob(jobSpec(trf("Change %s to engine %s", project->name.c_str(), picked->version.c_str()), powershellArgs(script, {"-Project", project->directory}),
                                 mkkit::StopMode::None, jobKey({"changeengine", project->directory, picked->directory})));
            close = true;
        }
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    if (actionButton(kIconCancel, tr("Cancel")) || mkkit::cancelPressed()) close = true;
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void App::finishEngineChange(bool ok) {
    if (!ok) return;
    const std::string key = m_job.key();
    const size_t a = key.find('\t'), b = key.find('\t', a + 1);
    const std::string folder = key.substr(a + 1, b - a - 1), engineFolder = key.substr(b + 1);
    // The script leaves a relative engine line alone, which still leads to the engine before
    Project p;
    Engine engine;
    if (!readProject(folder, p) || !readEngine(engineFolder, engine)) return;
    if (!p.engine.empty() && !sameDirectory(p.engine, engine.directory) && !setProjectEngine(folder, engine.directory))
        return setStatus(trf("Cannot update the engine line of %s", p.name.c_str()), true);
    int kept = 0;
    for (const UpgradeChange& c : parseUpgradePreview(m_job.output())) kept += c.what == "modified" ? 1 : 0;
    if (kept > 0) setStatus(trf("%s uses engine %s now. %d of your files stayed: compare them with the .new files beside them.", p.name.c_str(), engine.version.c_str(), kept), false);
    else setStatus(trf("%s uses engine %s now", p.name.c_str(), engine.version.c_str()), false);
}

} // namespace mkmanager
