#pragma once

// Running other programs. What takes a while (engine scripts, installs, git) runs as a job of mkkit::Jobs (mkkit/Jobs.h): in the background, with its
// progress and output, one after another. The editor/tools are launched and let go.
#include <mkkit/Jobs.h>

#include <string>
#include <vector>

namespace mkmanager {

// Runs a program to completion on this thread and returns its exit code; stdout and stderr go to output (no console window on Windows)
int runProcess(const std::vector<std::string>& args, std::string& output);

// The same for the long steps of a command (--get, --sync, --install-engine ...). It can be stopped: by whoever runs this command as a job, or with Ctrl+C.
// Progress goes to that job, or to the terminal
//   Kill: git, a build     Ask: install.ps1, which ends at a safe point
int runLong(const std::vector<std::string>& args, std::string& output, mkkit::StopMode stop = mkkit::StopMode::Kill);
void watchInterrupt(); // from now on Ctrl+C asks for a stop (a second one ends this process)
bool stopWanted();
void showStep(const char* what); // "Building the game code": a step without a progress of its own

// Launches a program without waiting (editor, tools). A reason on failure
bool launchDetached(const std::vector<std::string>& args, std::string& error);

// true while a process with this id runs (live info files can outlive their editor)
bool processAlive(unsigned pid);

// Arguments for running PowerShell scripts (Windows PowerShell 5.1, bypassing the execution policy)
std::vector<std::string> powershellArgs(const std::string& script, const std::vector<std::string>& args);

} // namespace mkmanager
