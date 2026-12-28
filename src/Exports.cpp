#include "Exports.h"

#include "Strings.h"

#include <mkcontract/Files.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <sstream>

namespace mkmanager {
namespace {

// "key value" or "key = value", as the engine's build.ps1 reads a profile
std::string profileKey(const std::string& text, const std::string& key) {
    std::istringstream in(text);
    std::string value;
    for (std::string line; std::getline(in, line);) {
        size_t at = line.find_first_not_of(" \t");
        if (at == std::string::npos || line.compare(at, key.size(), key) != 0) continue;
        at += key.size();
        if (at >= line.size() || (line[at] != ' ' && line[at] != '\t' && line[at] != '=')) continue;
        at = line.find_first_not_of(" \t", at);
        if (at != std::string::npos && line[at] == '=') at = line.find_first_not_of(" \t", at + 1);
        if (at == std::string::npos) continue;
        value = line.substr(at, line.find_last_not_of(" \t\r") + 1 - at);
    }
    return value;
}

std::string platformOf(const std::string& config, const std::string& hostOs) {
    if (config == "WebExport") return "web";
    if (config == "AndroidExport") return "android";
    if (config == "WindowsExport") return "windows";
    return hostOs;
}

} // namespace

std::vector<BuildTarget> buildTargets(const std::string& projectDirectory, const std::string& hostOs) {
    std::vector<BuildTarget> out;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(mkcontract::pathOf(projectDirectory) / "profiles", ec)) {
        std::string text;
        if (entry.path().extension() != ".profile" || !mkcontract::readFile(mkcontract::utf8Of(entry.path()), text)) continue;
        const std::string id = mkcontract::utf8Of(entry.path().stem()), config = profileKey(text, "config"), label = profileKey(text, "label");
        if (config.empty()) continue;
        BuildTarget t{BuildTarget::Kind::Profile, "profile:" + id, label.empty() ? id : label, platformOf(config, hostOs), {}};
        if (const std::string platform = profileKey(text, "platform"); !platform.empty() && platform != hostOs) t.blocked = t.platform = platform;
        out.push_back(std::move(t));
    }
    std::sort(out.begin(), out.end(), [](const BuildTarget& a, const BuildTarget& b) { return a.label < b.label; });
    out.push_back({BuildTarget::Kind::Export, "Export", {}, hostOs, {}});
    if (hostOs == "linux") // the engine cross-compiles from Linux only
        for (const char* config : {"WindowsExport", "WebExport", "AndroidExport"}) out.push_back({BuildTarget::Kind::Export, config, {}, platformOf(config, hostOs), {}});
    if (hostOs != "macos") out.push_back({BuildTarget::Kind::Editor, "Editor", {}, hostOs, {}});
    return out;
}

bool readBuildProgress(const std::string& line, mkkit::JobProgress& progress) {
    unsigned done = 0, total = 0;
    int length = 0;
    if (std::sscanf(line.c_str(), "[%u/%u]%n", &done, &total, &length) != 2 || length == 0 || total == 0 || done > total) return false;
    progress = {};
    progress.what = trn("Building");
    progress.fraction = static_cast<float>(done) / static_cast<float>(total);
    return true;
}

std::string exportedFolder(const std::string& output) {
    static const std::string kMark = "[MealKit] Export OK: ";
    const size_t at = output.rfind(kMark);
    if (at == std::string::npos) return {};
    const size_t from = at + kMark.size();
    return output.substr(from, output.find_first_of("\r\n", from) - from);
}

std::vector<UpgradeChange> parseUpgradePreview(const std::string& output) {
    static constexpr std::array kShown = {"added", "updated", "modified", "removed", "converted"};
    std::vector<UpgradeChange> out;
    std::istringstream in(output);
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("  ", 0) != 0) continue;
        std::istringstream words(line);
        UpgradeChange c;
        words >> c.what >> std::ws;
        if (std::find(kShown.begin(), kShown.end(), c.what) == kShown.end()) continue;
        std::getline(words, c.file);
        while (!c.file.empty() && (c.file.back() == '\r' || c.file.back() == ' ')) c.file.pop_back();
        if (const size_t note = c.file.find("  ("); c.what == "modified" && note != std::string::npos) c.file.resize(note);
        if (!c.file.empty()) out.push_back(std::move(c));
    }
    return out;
}

} // namespace mkmanager
