#pragma once

// How much room a project takes and what of it a build makes again
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mkmanager {

struct DiskUse {
    std::uint64_t total = 0;
    std::uint64_t build = 0;     // build/
    std::uint64_t exported = 0;  // export/
    std::uint64_t git = 0;       // .git, the game's history
    std::uint64_t clearable = 0; // of build/: what clearBuildFolders deletes
};
// Links are not followed. stop ends it early
DiskUse measureProject(const std::string& directory, const std::atomic<bool>& stop);

// The folders of build/ that only hold what a build makes: build trees (build/<os>, and any with a CMakeCache.txt from before those) and caches.
// Everything else there stays: reports, recordings and settings the editor and the tools keep in it
std::vector<std::string> buildFolders(const std::string& directory);
bool clearBuildFolders(const std::string& directory, std::string& error);

// A copy of a project beside it: without its history, builds, exports and upgrade backups. The new folder must not exist; it is removed again when this
// fails or is stopped. The name inside is still the old one (the engine's rename_project.ps1 changes it)
bool copyProject(const std::string& from, const std::string& to, const std::function<bool()>& stopped,
                 const std::function<void(std::uint64_t done, std::uint64_t total)>& progress, std::string& error);

} // namespace mkmanager
