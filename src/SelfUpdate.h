#pragma once

// The Manager's own update. It is downloaded while the window is open (install.ps1 stage) into <manager folder>/.update, and the next start puts it in
// place before it shows a window (install.ps1 apply). Only the installed copy does this: a build folder or a system package has another owner
#include <string>

namespace mkmanager {

// <user folder>/manager, where the Manager installs itself
std::string managerFolder();

// What stage left there, complete and tried out: ready.txt is written last. Blank version: nothing waits
struct StagedUpdate {
    std::string version;
    bool preview = false;
};
StagedUpdate stagedUpdate(const std::string& folder = managerFolder());

// manager_settings.txt "autoUpdate off", "previewReleases on" and "updateFailed <version>": a version that could not be put in place or doesn't run here
// isn't tried again by itself
struct UpdateChoice {
    bool automatic = true, previews = false;
    std::string failed;
};
bool shouldApply(const StagedUpdate& staged, const std::string& current, const UpdateChoice& choice);
bool shouldStage(const std::string& offered, const StagedUpdate& staged, const std::string& current, const UpdateChoice& choice);

// Exit codes of install.ps1
inline constexpr int kUpdateWaits = 3;       // apply: another Manager is open
inline constexpr int kUpdateDoesNotRun = 4;  // stage: this version doesn't start on this PC

} // namespace mkmanager
