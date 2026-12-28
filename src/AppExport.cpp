// Manager window: building and exporting a project from its row, through the engine's build scripts, and what this PC lacks for each system.
#include "AppShared.h"

namespace mkmanager {
namespace {

std::string platformName(const std::string& platform) {
    if (platform == "windows") return "Windows";
    if (platform == "macos") return "macOS";
    if (platform == "web") return tr("Web browser");
    if (platform == "android") return "Android";
    return "Linux";
}

std::string targetName(const BuildTarget& t) {
    if (t.kind == BuildTarget::Kind::Profile) return t.label;
    if (t.kind == BuildTarget::Kind::Editor) return tr("Game code for the editor");
    return trf("Export for %s", platformName(t.platform).c_str());
}

} // namespace

void App::openExport(const Project& p) {
    const std::string before = m_exportTarget < static_cast<int>(m_exportTargets.size()) ? m_exportTargets[m_exportTarget].config : std::string();
    m_exportProject = p.directory;
    m_exportTargets = buildTargets(p.directory, kBuildOs);
    m_exportTarget = 0;
    for (int i = 0; i < static_cast<int>(m_exportTargets.size()); ++i)
        if (m_exportTargets[i].config == before) m_exportTarget = i;
    m_acceptAndroidLicense = false;
    m_openExport = true;
}

void App::startBuild(const std::string& project, const std::string& config) {
#ifdef _WIN32
    std::vector<std::string> args = {"cmd.exe", "/d", "/c", pathJoin(project, "build.bat"), config};
#else
    std::vector<std::string> args = powershellArgs(pathJoin(project, "build.ps1"), {config});
#endif
    mkkit::JobSpec job = jobSpec(config == "Editor" ? trf("Build %s", folderName(project).c_str()) : trf("Export %s", folderName(project).c_str()), std::move(args),
                                 mkkit::StopMode::Kill, jobKey({"export", project, config})); // what is compiled stays, the next build goes on
    job.readProgress = readBuildProgress;
    startJob(std::move(job));
}

void App::exportDialog() {
    if (m_openExport) {
        ImGui::OpenPopup("##export");
        m_openExport = false;
    }
    if (!beginDialog("##export", ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) return;
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const float width = 540.0f * dpi;
    {
        theme::FontScope font(theme::kBody, true);
        ImGui::TextUnformatted(trf("Build & export %s", folderName(m_exportProject).c_str()).c_str());
    }
    ImGui::Dummy(ImVec2(width, 0));
    // What is missing on this PC for a target; blank when it can be built (or nobody checked)
    const auto missing = [&](const BuildTarget& t) -> std::string {
        if (!t.blocked.empty()) return trf("is built on %s", platformName(t.blocked).c_str());
        if (m_toolchain.checked && !m_toolchain.compiler) return tr("no C++ compiler");
        const Toolchain::Export* tools = t.platform == "web" ? &m_toolchain.web : t.platform == "android" ? &m_toolchain.android
                                         : t.platform == "windows" && std::string(kBuildOs) != "windows" ? &m_toolchain.windows : nullptr;
        return tools && !tools->missing.empty() ? trf("needs %s", tools->missing.c_str()) : std::string();
    };
    for (int i = 0; i < static_cast<int>(m_exportTargets.size()); ++i) {
        const std::string lacks = missing(m_exportTargets[i]);
        ImGui::PushID(i);
        ImGui::RadioButton(targetName(m_exportTargets[i]).c_str(), &m_exportTarget, i);
        if (!lacks.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(theme::warning(), "%s", lacks.c_str());
        }
        ImGui::PopID();
    }
    ImGui::Spacing();
    if (m_exportTargets.empty()) {
        ImGui::EndPopup();
        return;
    }
    const BuildTarget& target = m_exportTargets[static_cast<size_t>(std::clamp(m_exportTarget, 0, static_cast<int>(m_exportTargets.size()) - 1))];
    const std::string lacks = missing(target);
    bool close = false;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    const bool installable = !lacks.empty() && target.blocked.empty() && (m_toolchain.compiler || !m_toolchain.checked);
    const auto install = [&](const char* what, bool accepted) {
        ImGui::BeginDisabled(m_job.running() || !accepted);
        if (actionButton(kIconDownload, trf("Install %s", target.platform == "web" ? "Emscripten" : tr("the Android tools")), true)) {
            startSetup(what, accepted);
            close = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
    };
    if (target.kind == BuildTarget::Kind::Editor) ImGui::TextDisabled("%s", tr("Compiles the game code, so the project opens in the editor without waiting."));
    else if (installable && target.platform == "web") ImGui::TextDisabled("%s", tr("Browser games are built with Emscripten (about 1 GB, from its own site)."));
    else if (installable && target.platform == "android") {
        ImGui::TextDisabled("%s", tr("Android games are built with Google's NDK and SDK packages and a JDK (about 3 GB)."));
        checkbox(tr("I accept the Android SDK license"), &m_acceptAndroidLicense);
        ImGui::SameLine();
        if (iconButton(kIconLaunch, tr("Read the License"), true)) SDL_OpenURL("https://developer.android.com/studio/terms");
    } else if (installable) ImGui::TextDisabled("%s", tr("Building for Windows on Linux needs LLVM's Windows tools and Microsoft's SDK. The manual's \"Building and shipping\" page says how to get them."));
    else if (lacks.empty()) ImGui::TextDisabled("%s", tr("Goes to the project's export folder. The first one takes a few minutes; it can be stopped and goes on the next time."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    if (installable && target.platform == "web") install("web", true);
    else if (installable && target.platform == "android") install("android", m_acceptAndroidLicense);
    else {
        ImGui::BeginDisabled(!lacks.empty() || m_job.running());
        if (actionButton(kIconBuild, target.kind == BuildTarget::Kind::Editor ? tr("Build") : tr("Export"), true)) {
            startBuild(m_exportProject, target.config);
            close = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
    }
    if (actionButton(kIconCancel, tr("Cancel")) || mkkit::cancelPressed()) close = true;
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace mkmanager
