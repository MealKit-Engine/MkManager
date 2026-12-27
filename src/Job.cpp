#include "Job.h"

#include "GitProgress.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdio>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <io.h>
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif

namespace mkmanager {
namespace {

std::vector<const char*> argv(const std::vector<std::string>& args) {
    std::vector<const char*> out;
    for (const std::string& a : args) out.push_back(a.c_str());
    out.push_back(nullptr);
    return out;
}

} // namespace

int runProcess(const std::vector<std::string>& args, std::string& output) {
    mkkit::RunResult result = mkkit::runProgram(args);
    output = std::move(result.output);
    return result.exitCode;
}

namespace {

std::atomic<bool> g_interrupted{false};
bool g_lineOpen = false; // a progress line on the terminal waits to be overwritten

bool onTerminal() {
#ifdef _WIN32
    static const bool terminal = _isatty(_fileno(stdout)) != 0;
#else
    static const bool terminal = isatty(fileno(stdout)) != 0;
#endif
    return terminal;
}

void showProgress(const mkkit::JobProgress& p) {
    mkkit::reportProgress(p); // nothing unless this process is a job itself
    if (mkkit::insideJob() || !onTerminal()) return;
    std::printf("\r\033[K%s %s", p.what.c_str(), mkkit::progressText(p).c_str());
    std::fflush(stdout);
    g_lineOpen = true;
}

} // namespace

bool stopWanted() { return g_interrupted.load() || mkkit::jobStopRequested(); }

void showStep(const char* what) {
    mkkit::JobProgress p;
    p.what = what;
    showProgress(p);
}

void watchInterrupt() {
#ifdef _WIN32
    SetConsoleCtrlHandler([](DWORD event) -> BOOL { return event == CTRL_C_EVENT && !g_interrupted.exchange(true); }, TRUE);
#else
    struct sigaction action {};
    action.sa_handler = [](int) { g_interrupted = true; };
    action.sa_flags = static_cast<int>(SA_RESETHAND);
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
#endif
}

int runLong(const std::vector<std::string>& args, std::string& output, mkkit::StopMode stop) {
    mkkit::RunOptions options;
    options.stop = stop;
    options.stopRequested = stopWanted;
    options.progress = showProgress;
    options.readProgress = readGitProgress;
    options.environment = {{"GIT_LFS_FORCE_PROGRESS", "1"}}; // git-lfs shows progress only on a terminal
    mkkit::RunResult result = mkkit::runProgram(args, options);
    if (g_lineOpen) std::printf("\r\033[K");
    g_lineOpen = false;
    output = std::move(result.output);
    return result.exitCode;
}

bool launchDetached(const std::vector<std::string>& args, std::string& error) {
    const std::vector<const char*> list = argv(args);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char**>(list.data()));
    // Background: on Linux the program is adopted by init, so it leaves no zombie when it exits while this one still runs
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process) {
        error = SDL_GetError();
        return false;
    }
    SDL_DestroyProcess(process); // the process keeps running
    return true;
}

bool processAlive(unsigned pid) {
    if (pid == 0) return false;
#ifdef _WIN32
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return false;
    DWORD code = 0;
    const bool alive = GetExitCodeProcess(process, &code) && code == STILL_ACTIVE;
    CloseHandle(process);
    return alive;
#else
    return kill(static_cast<pid_t>(pid), 0) == 0;
#endif
}

std::vector<std::string> powershellArgs(const std::string& script, const std::vector<std::string>& args) {
    #ifdef _WIN32
    std::vector<std::string> out = {"powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", script};
#else
    std::vector<std::string> out = {"pwsh", "-NoProfile", "-File", script};
#endif
    out.insert(out.end(), args.begin(), args.end());
    return out;
}

} // namespace mkmanager
