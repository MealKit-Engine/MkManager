// Manager window: Settings > Support (diagnostics file, settings export and import, proxy).
#include "AppShared.h"

#include "Support.h"

namespace mkmanager {
namespace {

std::string diagnosticsStaging() {
    std::error_code ec;
    const std::filesystem::path temp = std::filesystem::temp_directory_path(ec);
    return ec ? std::string() : mkcontract::joinPath(mkcontract::utf8Of(temp), "mealkit-diagnostics");
}

} // namespace

std::vector<std::pair<std::string, std::string>> App::diagnosticsTexts() const {
    std::string info = std::string("MkManager ") + MKMANAGER_VERSION + "\nOS: " + SDL_GetPlatform() + "\nSDL: " + std::to_string(SDL_VERSIONNUM_MAJOR(SDL_GetVersion())) +
                       "." + std::to_string(SDL_VERSIONNUM_MINOR(SDL_GetVersion())) + "." + std::to_string(SDL_VERSIONNUM_MICRO(SDL_GetVersion())) +
                       "\nCPU threads: " + std::to_string(SDL_GetNumLogicalCPUCores()) + "\nRAM: " + std::to_string(SDL_GetSystemRAM()) + " MB\n";
    if (m_toolchain.checked)
        info += std::string("C++ compiler: ") + (m_toolchain.compiler ? m_toolchain.visualStudio : "not found") + "\nDXC: " + (m_toolchain.dxc ? m_toolchain.dxcPath : "not found") +
                "\ngit: " + (m_toolchain.git ? "found" : "not found") + "\ngit-lfs: " + (m_toolchain.lfs ? "found" : "not found") + "\n";
    std::string engines, projects, tools;
    for (const Engine& e : m_catalog.engines()) engines += e.version + "\t" + e.directory + "\t" + (e.editorExe.empty() ? "editor not built" : "editor built") + "\n";
    for (const Project& p : m_catalog.projects()) projects += p.name + "\t" + p.engineVersion + "\t" + p.directory + (p.valid ? "" : "\tnot found") + "\n";
    for (const Tool& t : m_catalog.tools()) tools += t.name + "\t" + t.version + "\n";
    return {{"info.txt", info}, {"engines.txt", engines}, {"projects.txt", projects}, {"tools.txt", tools}};
}

// The file the diagnostics go into was picked: fill the staging folder and let install.ps1 pack it
void App::saveDiagnostics(const std::string& file) {
    const std::string staging = diagnosticsStaging();
    std::string problem;
    if (staging.empty() || !stageDiagnostics(settingsRoots(), staging, diagnosticsTexts(), problem)) {
        setStatus(trf("Cannot write %s", problem.c_str()), true);
        return;
    }
    startJob(jobSpec(tr("Diagnostics"), powershellArgs(installerScript(), {"pack", "-From", staging, "-Out", file}), mkkit::StopMode::None, jobKey({"diagnostics", file, staging})));
}

void App::takeSupportFiles() {
    if (std::string problem = m_supportFile.takeProblem(); !problem.empty()) setStatus(trf("Cannot open the file dialog: %s", problem.c_str()), true);
    std::string file;
    if (!m_supportFile.take(file)) return;
    if (m_supportPick == SupportPick::Diagnostics) {
        saveDiagnostics(file);
    } else if (m_supportPick == SupportPick::Export) {
        std::string problem;
        if (!exportSettings(settingsRoots(), file, problem)) setStatus(trf("Cannot write %s", problem.c_str()), true);
        else setStatus(trf("Saved to %s", file.c_str()), false);
    } else {
        std::string problem;
        const int count = importSettings(settingsRoots(), file, problem);
        if (count < 0) {
            setStatus(trf("Cannot import the settings: %s", problem.c_str()), true);
            return;
        }
        std::snprintf(m_proxy, sizeof(m_proxy), "%s", readSetting("proxy").c_str());
        applyProxy(m_proxy);
        std::snprintf(m_buildCache, sizeof(m_buildCache), "%s", buildCache().c_str());
        m_previewReleases = readSetting("previewReleases") == "on";
        readReleases();
        setStatus(tr("Settings imported. Restart MkManager to use all of them."), false);
    }
}

void App::supportSettings() {
    pageTitle(tr("Support"));
    ImGui::Spacing();
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const auto hint = [](const char* text) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", text);
        ImGui::PopTextWrapPos();
    };
    const auto name = []() {
        const std::time_t now = std::time(nullptr);
        char day[16] = {};
        std::strftime(day, sizeof(day), "%Y-%m-%d", std::localtime(&now));
        return std::string(day);
    };

    ImGui::SeparatorText(tr("Diagnostics"));
    hint(tr("One zip file for a bug report: versions, your engines and projects with their folders, settings, job output and crash reports. Passwords in addresses are left out. Nothing is sent: you choose what to do with the file."));
    ImGui::BeginDisabled(m_supportFile.isOpen() || m_job.running());
    if (actionButton(kIconOutput, tr("Save Diagnostics..."))) {
        m_supportPick = SupportPick::Diagnostics;
        m_supportFile.saveFile(window, {{"ZIP", "zip"}}, "mealkit-diagnostics-" + name() + ".zip");
    }
    ImGui::EndDisabled();

    ImGui::Spacing();
    ImGui::SeparatorText(tr("Settings"));
    hint(tr("Language, theme, sizes, keyboard shortcuts and saved panel layouts of MkManager, the editor and the tools, in one file to move them to another PC. Folders of this PC and passwords are left out."));
    ImGui::BeginDisabled(m_supportFile.isOpen());
    if (actionButton(kIconCopy, tr("Export Settings..."))) {
        m_supportPick = SupportPick::Export;
        m_supportFile.saveFile(window, {{tr("MealKit settings"), "mealkit-settings"}}, "mealkit-" + name() + ".mealkit-settings");
    }
    ImGui::SameLine();
    if (actionButton(kIconFolder, tr("Import Settings..."))) {
        m_supportPick = SupportPick::Import;
        m_supportFile.openFiles(window, {{tr("MealKit settings"), "mealkit-settings"}});
    }
    ImGui::EndDisabled();

    ImGui::Spacing();
    ImGui::SeparatorText(tr("Proxy"));
    hint(tr("For a network that reaches the internet through a proxy: downloads, sync and builds use it. Empty: the system's own settings."));
    ImGui::SetNextItemWidth(420.0f * dpi);
    if (ImGui::InputTextWithHint("##proxy", "http://host:8080", m_proxy, sizeof(m_proxy), ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit()) {
        const std::string value = trimmedCopy(m_proxy);
        std::snprintf(m_proxy, sizeof(m_proxy), "%s", value.c_str());
        writeSetting("proxy", value);
        applyProxy(value);
        m_releasesFetched = false; // the list is read through it now
    }
}

} // namespace mkmanager
