#include "Support.h"

#include <mkcontract/Files.h>
#include <mkcontract/User.h>
#include <mkkit/Jobs.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <sstream>

namespace fs = std::filesystem;

namespace mkmanager {
namespace {

constexpr const char* kHeader = "MealKit settings 1\n";
constexpr int kMostCrashReports = 5;
constexpr std::uintmax_t kMostCrashBytes = 20 * 1024 * 1024;

std::string variable(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&value, &size, name) != 0 || !value) return {};
    std::string out(value);
    std::free(value);
    return out;
#else
    const char* value = std::getenv(name);
    return value ? value : "";
#endif
}

void setVariable(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str()); // an empty value removes it
#else
    if (value.empty()) ::unsetenv(name);
    else ::setenv(name, value.c_str(), 1);
#endif
}

std::vector<std::string> linesOf(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
    }
    return out;
}

bool startsWith(const std::string& text, const char* prefix) { return text.rfind(prefix, 0) == 0; }

// What stays on this PC: folders of it, and a failed update of this copy
bool localLine(const std::string& line) { return startsWith(line, "newProjectPath ") || startsWith(line, "updateFailed "); }

std::string cleaned(const std::string& name, const std::string& text) {
    std::string out;
    for (std::string line : linesOf(text)) {
        if (name == "manager_settings.txt") {
            if (localLine(line)) continue;
            if (startsWith(line, "proxy ")) line = "proxy " + withoutProxyCredentials(line.substr(6));
        }
        out += mkkit::withoutCredentials(line) + "\n";
    }
    return out;
}

// One part of a path the settings file may name: no way out of the folder
bool safeName(const std::string& name) {
    return !name.empty() && name.front() != '.' && name.find_first_of("/\\:") == std::string::npos;
}

std::vector<std::string> parts(const std::string& path) {
    std::vector<std::string> out(1);
    for (const char c : path)
        if (c == '/') out.emplace_back();
        else out.back() += c;
    return out;
}

bool layoutName(const std::string& name) { return safeName(name) && name.size() > 4 && name.compare(name.size() - 4, 4, ".ini") == 0; }

// Where a path of the settings file goes; blank: not one the Manager moves
std::string targetOf(const SettingsRoots& roots, const std::string& path) {
    const std::vector<std::string> p = parts(path);
    if (p.size() == 1 && (p[0] == "editor_settings.txt" || p[0] == "manager_settings.txt" || p[0] == "editor_shortcuts.txt"))
        return mkcontract::joinPath(roots.user, p[0]);
    if (p.size() == 2 && p[0] == "layouts" && layoutName(p[1])) return mkcontract::joinPath(mkcontract::joinPath(roots.user, "layouts"), p[1]);
    if (p.size() < 3 || p[0] != "apps" || !safeName(p[1])) return {};
    const std::string app = mkcontract::joinPath(roots.apps, p[1]);
    if (p.size() == 3 && p[2] == "shortcuts.txt") return mkcontract::joinPath(app, p[2]);
    if (p.size() == 4 && p[2] == "layouts" && layoutName(p[3])) return mkcontract::joinPath(mkcontract::joinPath(app, "layouts"), p[3]);
    return {};
}

// The files of a folder, by name (none: no folder, or it can't be read)
std::vector<fs::path> entries(const std::string& folder) {
    std::vector<fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator it(mkcontract::pathOf(folder), ec), end; !ec && it != end; it.increment(ec)) out.push_back(it->path());
    std::sort(out.begin(), out.end());
    return out;
}

void add(std::vector<std::pair<std::string, std::string>>& out, const std::string& name, const std::string& file) {
    std::string text;
    if (mkcontract::readFile(file, text) && !text.empty()) out.emplace_back(name, cleaned(parts(name).back(), text));
}

void addLayouts(std::vector<std::pair<std::string, std::string>>& out, const std::string& prefix, const std::string& folder) {
    for (const fs::path& layout : entries(folder))
        if (const std::string name = mkcontract::utf8Of(layout.filename()); layoutName(name)) add(out, prefix + name, mkcontract::utf8Of(layout));
}

// The folders of the suite's programs inside apps (never the user folder's own engines or tools: they have none of these files)
std::vector<std::string> appFolders(const SettingsRoots& roots) {
    std::vector<std::string> out;
    std::error_code ec;
    for (const fs::path& p : entries(roots.apps))
        if (const std::string name = mkcontract::utf8Of(p.filename()); safeName(name) && name != "layouts" && fs::is_directory(p, ec)) out.push_back(name);
    return out;
}

} // namespace

SettingsRoots settingsRoots() {
    SettingsRoots roots{mkcontract::userDirectory(), mkcontract::userDirectory()};
#ifdef _WIN32
    // SDL's pref path is under the roaming folder there, the MealKit user folder under the local one
    if (variable("MEALKIT_USER_DIR").empty())
        if (const std::string roaming = variable("APPDATA"); !roaming.empty()) roots.apps = mkcontract::joinPath(roaming, "MealKit");
#endif
    return roots;
}

std::string withoutProxyCredentials(const std::string& address) {
    const std::size_t scheme = address.find("://");
    const std::size_t start = scheme == std::string::npos ? 0 : scheme + 3;
    const std::size_t at = address.rfind('@');
    return at == std::string::npos || at < start ? address : address.substr(0, start) + address.substr(at + 1);
}

void applyProxy(const std::string& address) {
    static constexpr const char* kNames[] = {"HTTPS_PROXY", "HTTP_PROXY", "https_proxy", "http_proxy"};
    static std::optional<std::vector<std::string>> before; // what this program was started with
    if (!before) {
        if (address.empty()) return;
        before.emplace();
        for (const char* name : kNames) before->push_back(variable(name));
    }
    for (std::size_t i = 0; i < std::size(kNames); ++i) setVariable(kNames[i], address.empty() ? (*before)[i] : address);
}

std::vector<std::pair<std::string, std::string>> settingsFiles(const SettingsRoots& roots) {
    std::vector<std::pair<std::string, std::string>> out;
    if (roots.user.empty()) return out;
    for (const char* name : {"editor_settings.txt", "manager_settings.txt", "editor_shortcuts.txt"}) add(out, name, mkcontract::joinPath(roots.user, name));
    addLayouts(out, "layouts/", mkcontract::joinPath(roots.user, "layouts"));
    if (roots.apps.empty()) return out;
    for (const std::string& app : appFolders(roots)) {
        const std::string folder = mkcontract::joinPath(roots.apps, app), prefix = "apps/" + app + "/";
        add(out, prefix + "shortcuts.txt", mkcontract::joinPath(folder, "shortcuts.txt"));
        addLayouts(out, prefix + "layouts/", mkcontract::joinPath(folder, "layouts"));
    }
    return out;
}

bool exportSettings(const SettingsRoots& roots, const std::string& file, std::string& problem) {
    std::string out = kHeader;
    for (const auto& [name, text] : settingsFiles(roots)) out += "@file " + std::to_string(text.size()) + " " + name + "\n" + text;
    if (mkcontract::writeFile(file, out)) return true;
    problem = file;
    return false;
}

int importSettings(const SettingsRoots& roots, const std::string& file, std::string& problem) {
    std::string text;
    if (!mkcontract::readFile(file, text) || !startsWith(text, kHeader)) {
        problem = file;
        return -1;
    }
    // All of it is read before anything is written: half a file changes nothing
    std::vector<std::pair<std::string, std::string>> files;
    for (std::size_t at = std::string(kHeader).size(); at < text.size();) {
        const std::size_t end = text.find('\n', at);
        std::istringstream head(end == std::string::npos ? std::string() : text.substr(at, end - at));
        std::string word, name;
        std::size_t size = 0;
        if (!(head >> word >> size) || word != "@file" || !std::getline(head >> std::ws, name) || size > text.size() - end - 1) {
            problem = file;
            return -1;
        }
        files.emplace_back(name, text.substr(end + 1, size));
        at = end + 1 + size;
    }
    int written = 0;
    for (auto& [name, content] : files) {
        const std::string target = targetOf(roots, name);
        if (target.empty()) continue;
        if (name == "manager_settings.txt") { // this PC's own lines stay, and a proxy's password when the address is the same
            std::string now, proxy, out;
            mkcontract::readFile(target, now);
            for (const std::string& line : linesOf(now)) {
                if (localLine(line)) out += line + "\n";
                if (startsWith(line, "proxy ")) proxy = line.substr(6);
            }
            for (const std::string& line : linesOf(content)) {
                if (localLine(line)) continue;
                const bool same = startsWith(line, "proxy ") && line.substr(6) == withoutProxyCredentials(proxy);
                out += (same ? "proxy " + proxy : line) + "\n";
            }
            content = out;
        }
        std::error_code ec;
        fs::create_directories(mkcontract::pathOf(target).parent_path(), ec);
        if (!mkcontract::writeFile(target, content)) {
            problem = target;
            return -1;
        }
        ++written;
    }
    return written;
}

bool stageDiagnostics(const SettingsRoots& roots, const std::string& folder, const std::vector<std::pair<std::string, std::string>>& texts,
                      std::string& problem) {
    std::error_code ec;
    fs::remove_all(mkcontract::pathOf(folder), ec);
    const auto write = [&](const std::string& name, const std::string& text) {
        const std::string target = mkcontract::joinPath(folder, name);
        std::error_code made;
        fs::create_directories(mkcontract::pathOf(target).parent_path(), made);
        if (mkcontract::writeFile(target, text)) return true;
        problem = target;
        return false;
    };
    for (const auto& [name, text] : texts)
        if (!write(name, mkkit::withoutCredentials(text))) return false;
    for (const auto& [name, text] : settingsFiles(roots))
        if (!write("settings/" + name, text)) return false;
    std::string jobs;
    if (mkcontract::readFile(mkcontract::joinPath(roots.user, "manager_jobs.txt"), jobs) && !write("jobs.txt", mkkit::withoutCredentials(jobs))) return false;
    // The newest crash reports of every program, the editor's in the user folder itself
    std::vector<std::pair<std::string, std::string>> crashFolders = {{"", mkcontract::joinPath(roots.user, "crash")}};
    for (const std::string& app : appFolders(roots)) crashFolders.emplace_back(app, mkcontract::joinPath(mkcontract::joinPath(roots.apps, app), "crash"));
    for (const auto& [app, crashes] : crashFolders) {
        std::vector<fs::path> reports = entries(crashes); // named by date and time
        std::reverse(reports.begin(), reports.end());
        int taken = 0;
        for (const fs::path& report : reports) {
            if (taken >= kMostCrashReports || report.extension() != ".zip" || fs::file_size(report, ec) > kMostCrashBytes || ec) continue;
            const fs::path target = mkcontract::pathOf(mkcontract::joinPath(folder, "crash")) / mkcontract::pathOf(app.empty() ? "editor" : app);
            fs::create_directories(target, ec);
            fs::copy_file(report, target / report.filename(), fs::copy_options::overwrite_existing, ec);
            ++taken;
        }
    }
    return true;
}

} // namespace mkmanager
