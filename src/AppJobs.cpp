// Manager window: background jobs. The strip at the bottom (progress, stop, what came of it), the [Jobs] window with the last finished ones, and
// starting a stopped or failed one again. A job's key says what it does: the words of jobKey(), "engine" 0.9.4 "MkAudio,MkUI" and so on
#include "AppShared.h"

#include "Get.h"

namespace mkmanager {
namespace {

std::vector<std::string> keyWords(const std::string& key) {
    std::vector<std::string> out;
    for (size_t from = 0;;) {
        const size_t tab = key.find('\t', from);
        out.push_back(key.substr(from, tab == std::string::npos ? std::string::npos : tab - from));
        if (tab == std::string::npos) return out;
        from = tab + 1;
    }
}

bool keyStarts(const std::string& key, const std::string& start) { return key == start || key.rfind(start + "\t", 0) == 0; }

void outputText(const char* id, std::string& text, ImVec2 size) {
    ImGui::InputTextMultiline(id, text.data(), text.size() + 1, size, ImGuiInputTextFlags_ReadOnly);
}

} // namespace

bool App::startJob(mkkit::JobSpec spec) {
    if (!m_job.start(std::move(spec))) return false;
    m_status.clear();
    m_resumeKey.clear();
    m_buildOpen.clear();
    m_jobOutput.clear();
    return true;
}

// Installs wait for their turn; everything else is only offered while nothing runs
void App::queueJob(mkkit::JobSpec spec) {
    if (m_job.running()) m_job.enqueue(std::move(spec));
    else startJob(std::move(spec));
}

App::JobState App::jobState(const std::string& key) const {
    if (m_job.running() && keyStarts(m_job.key(), key)) return JobState::Running;
    for (const mkkit::JobSpec& w : m_job.waiting())
        if (keyStarts(w.key, key)) return JobState::Waiting;
    return JobState::None;
}

std::string App::jobStateText(JobState state) const {
    if (state == JobState::Waiting) return tr("Waiting");
    const std::string progress = mkkit::progressText(m_job.progress());
    return progress.empty() ? std::string(tr("Installing...")) : trf("Installing  %s", progress.c_str());
}

// Whether restartJob knows how to do this again (a rename or an upgrade isn't repeated from here)
bool App::canRestart(const std::string& key) const {
    const std::string what = keyWords(key)[0];
    return what == "engine" || what == "tool" || what == "language" || what == "update" || what == "get" || what == "sync" || what == "build" || what == "export";
}

void App::restartJob(const std::string& key) {
    const std::vector<std::string> words = keyWords(key);
    const auto word = [&](size_t i) { return i < words.size() ? words[i] : std::string(); };
    if (words[0] == "engine") {
        std::vector<std::string> tools;
        std::string name;
        for (const char c : word(2) + ",") {
            if (c != ',') name += c;
            else if (!name.empty()) tools.push_back(std::exchange(name, {}));
        }
        installEngine(word(1), tools);
    } else if (words[0] == "tool") {
        installTool(word(1));
    } else if (words[0] == "language") {
        installLanguage(word(1));
    } else if (words[0] == "update") {
        updateManager();
    } else if (words[0] == "get") {
        startGetGame(word(1), word(2));
    } else if (words[0] == "sync") {
        for (const Project& p : m_catalog.projects())
            if (sameDirectory(p.directory, word(1))) return startSync(p);
        setStatus(trf("%s is not in the project list any more", word(1).c_str()), true);
    } else if (words[0] == "build") {
        buildEditor(word(1), word(2));
    } else if (words[0] == "export") {
        startBuild(word(1), word(2));
    }
}

// The strip: the running job with [Stop], else what came of the last one
void App::statusBar() {
    ImGui::AlignTextToFramePadding(); // on the gutter like the editor status bar, no line above
    if (m_job.running()) {
        mkkit::JobLine line;
        line.progress = m_job.progress();
        // "what" is a text of GitProgress.cpp and SyncGlue.cpp, of install.ps1: trn("Downloading"), trn("Checking files"), or of the engine's new_project.ps1:
        // trn("Getting the template") trn("Copying files") trn("Adding modules"); engines up to 0.9.74 give their last printed line
        const std::string name = line.progress.what.empty() ? m_job.label() + "..." : m_job.label() + ": " + tr(line.progress.what.c_str());
        line.name = name.c_str();
        line.seconds = m_job.seconds();
        line.waiting = static_cast<int>(m_job.waiting().size());
        line.canStop = m_job.canStop() && m_job.key() != "newproject"; // new_project.ps1 reports its step but cannot stop
        line.stopping = m_job.stopping();
        line.iconFont = iconFont;
        if (mkkit::jobLine(line)) m_job.stop();
        return;
    }
    if (m_statusError) ImGui::TextColored(theme::danger(), "%s", m_status.c_str());
    else ImGui::TextUnformatted(m_status.c_str());
    if (!m_jobOutput.empty()) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, theme::danger()); // the failure's output, in the error color
        const bool show = iconButton(kIconOutput, tr("Output"), true);
        ImGui::PopStyleColor();
        if (show) ImGui::OpenPopup("##output");
        if (ImGui::BeginPopup("##output")) {
            if (iconButton(kIconCopy, tr("Copy"), true)) SDL_SetClipboardText(m_jobOutput.c_str());
            outputText("##text", m_jobOutput, ImVec2(ImGui::GetMainViewport()->WorkSize.x * 0.8f, ImGui::GetTextLineHeight() * 20));
            ImGui::EndPopup();
        }
    }
    if (!m_buildOpen.empty()) {
        ImGui::SameLine();
        if (actionButton(kIconBuild, tr("Build Editor and Open"), true)) {
            requestRow(std::exchange(m_buildOpen, {}), RowAction::BuildAndOpen);
            m_page = Page::Projects;
        }
    }
    if (!m_resumeKey.empty()) {
        ImGui::SameLine();
        const char* name = m_statusError ? tr("Try Again") : tr("Resume");
        if (iconButton(kIconRefresh, name, true, nullptr, name)) return restartJob(std::string(m_resumeKey));
    }
    if (!m_statusFolder.empty()) {
        ImGui::SameLine();
        if (iconButton(kIconFolderOpen, tr("Show Folder"), true, nullptr, tr("Show Folder"))) SDL_OpenURL(("file:///" + m_statusFolder).c_str());
    }
    if (m_statusError || !m_resumeKey.empty() || !m_statusFolder.empty()) { // a failure stays until closed, and so does a job that waits to go on
        ImGui::SameLine();
        if (iconButton(kIconCancel, tr("Close"), true)) {
            m_status.clear();
            m_resumeKey.clear();
            m_statusFolder.clear();
            m_buildOpen.clear();
        }
    }
}

// [Jobs]: what runs and waits, then the last finished jobs with their output
void App::jobsDialog() {
    if (m_openJobs) {
        ImGui::OpenPopup("##jobs");
        m_openJobs = false;
        m_jobSelected = 0;
    }
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const ImVec2 screen = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSize(ImVec2(std::min(760.0f * dpi, screen.x * 0.95f), std::min(560.0f * dpi, screen.y * 0.95f)), ImGuiCond_Appearing);
    if (!beginDialog("##jobs", ImGuiWindowFlags_NoTitleBar)) return;
    m_jobFailed = false; // seen
    {
        theme::FontScope font(theme::kBody, true);
        ImGui::TextUnformatted(tr("Jobs"));
    }
    if (m_job.running() && !m_job.quiet()) statusBar();
    std::string drop;
    for (const mkkit::JobSpec& w : m_job.waiting()) {
        ImGui::PushID(w.key.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(w.label.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s", tr("Waiting"));
        ImGui::SameLine();
        if (iconButton(kIconRemove, tr("Don't do it"), true)) drop = w.key;
        ImGui::PopID();
    }
    if (!drop.empty()) m_job.removeWaiting(drop);

    const std::vector<mkkit::JobRecord>& done = m_job.history();
    const float buttons = ImGui::GetFrameHeightWithSpacing() * 1.2f;
    bool close = false;
    std::string again;
    if (done.empty()) {
        ImGui::TextDisabled("%s", tr("Installs, syncs and builds show up here when they are done, with what they printed."));
        ImGui::Dummy(ImVec2(0, std::max(0.0f, ImGui::GetContentRegionAvail().y - buttons)));
    } else {
        m_jobSelected = std::clamp(m_jobSelected, 0, static_cast<int>(done.size()) - 1);
        if (ImGui::BeginChild("##joblist", ImVec2(0, ImGui::GetContentRegionAvail().y * 0.42f), ImGuiChildFlags_Borders)) {
            for (int i = 0; i < static_cast<int>(done.size()); ++i) {
                const mkkit::JobRecord& r = done[i];
                ImGui::PushID(i);
                if (ImGui::Selectable("##row", i == m_jobSelected, 0, ImVec2(0, ImGui::GetTextLineHeightWithSpacing()))) m_jobSelected = i;
                ImGui::SameLine();
                const bool ok = r.outcome == mkkit::JobOutcome::Done, stopped = r.outcome == mkkit::JobOutcome::Stopped;
                const float column = ImGui::GetCursorPosX();
                ImGui::TextColored(ok ? theme::good() : stopped ? theme::warning() : theme::danger(), "%s", ok ? tr("done") : stopped ? tr("stopped") : tr("failed"));
                ImGui::SameLine(column + 80.0f * dpi);
                ImGui::TextUnformatted(r.label.c_str());
                const std::string when = modifiedText(r.finished);
                ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(when.c_str()).x);
                ImGui::TextDisabled("%s", when.c_str());
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        const mkkit::JobRecord& r = done[static_cast<size_t>(m_jobSelected)];
        std::string text = r.output.empty() ? std::string(tr("It printed nothing.")) : r.output;
        ImGui::PushID(m_jobSelected);
        outputText("##output", text, ImVec2(-1, ImGui::GetContentRegionAvail().y - buttons));
        ImGui::PopID();
        if (actionButton(kIconCopy, tr("Copy"))) SDL_SetClipboardText(r.output.c_str());
        ImGui::SameLine();
        if (r.outcome != mkkit::JobOutcome::Done && !r.key.empty() && canRestart(r.key)) {
            ImGui::BeginDisabled(m_job.running());
            if (actionButton(kIconRefresh, r.outcome == mkkit::JobOutcome::Stopped ? tr("Resume") : tr("Try Again"))) again = r.key;
            ImGui::EndDisabled();
            ImGui::SameLine();
        }
        if (actionButton(kIconRemove, tr("Clear"))) m_job.clearHistory();
        ImGui::SameLine();
    }
    if (actionButton(kIconCancel, tr("Close")) || mkkit::cancelPressed()) close = true;
    if (!again.empty()) {
        restartJob(again);
        close = true;
    }
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace mkmanager
