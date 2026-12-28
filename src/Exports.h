#pragma once

// What a project can be built into, through the engine's scripts (tools/build.ps1): its build profiles (profiles/*.profile, made in the editor's Build
// Profiles window), an export for each system this PC can export for, and the game code the editor opens with
#include <mkkit/Jobs.h>

#include <string>
#include <vector>

namespace mkmanager {

struct BuildTarget {
    enum class Kind { Profile, Export, Editor } kind = Kind::Export;
    std::string config;   // what build.ps1 takes: "Export", "WebExport", "profile:steam", "Editor"
    std::string label;    // a profile's own name, else blank (the window names the others)
    std::string platform; // "windows", "linux", "macos", "web", "android"
    std::string blocked;  // a profile for another system: it is built there
};
std::vector<BuildTarget> buildTargets(const std::string& projectDirectory, const std::string& hostOs);

// Ninja's "[12/340] Building CXX object ..." and CMake's lines before it
bool readBuildProgress(const std::string& line, mkkit::JobProgress& progress);
// The folder of the last "[MealKit] Export OK: <folder>" line, blank if there is none
std::string exportedFolder(const std::string& output);

// One line of what "upgrade_project.ps1 -DryRun" would do to a project
struct UpgradeChange {
    std::string what; // "added", "updated", "modified" (edited by the user, so it stays and the new one lands beside it), "removed", "converted"
    std::string file;
};
std::vector<UpgradeChange> parseUpgradePreview(const std::string& output); // unchanged files are left out

} // namespace mkmanager
