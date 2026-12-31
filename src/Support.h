#pragma once

// Settings > Support, without a window: the settings in one file (to move them to another PC), the folder the diagnostics zip is made of,
// and the proxy every download goes through.
#include <string>
#include <utility>
#include <vector>

namespace mkmanager {

// user: the MealKit user folder (userDirectory()). apps: where each program of the suite has its own folder for shortcuts, layouts and
// crash reports (SDL's pref path; the same folder as user on Linux)
struct SettingsRoots {
    std::string user, apps;
};
SettingsRoots settingsRoots();

// "proxy http://name:password@host:8080" without the name and password, also without "http://"
std::string withoutProxyCredentials(const std::string& address);
// manager_settings.txt "proxy": HTTPS_PROXY and HTTP_PROXY of this program and what it starts; blank: what they were before
void applyProxy(const std::string& address);

// The settings, keyboard shortcuts and saved layouts as (relative path, text), without passwords and without what belongs to this PC alone
std::vector<std::pair<std::string, std::string>> settingsFiles(const SettingsRoots& roots);
bool exportSettings(const SettingsRoots& roots, const std::string& file, std::string& problem);
// Writes what the file holds over these settings (other files stay). The number of files written; -1 with problem: not a settings file, or
// one that could not be written
int importSettings(const SettingsRoots& roots, const std::string& file, std::string& problem);

// Fills folder (emptied first) with what a bug report needs: info.txt, the given texts, the settings, the job history and the newest crash
// reports. Passwords inside addresses are left out
bool stageDiagnostics(const SettingsRoots& roots, const std::string& folder, const std::vector<std::pair<std::string, std::string>>& texts,
                      std::string& problem);

} // namespace mkmanager
