#pragma once

// What a game's git repository holds that others don't have yet, for its row in the project list. Read without the network: a commit counts as sent when the
// branch's upstream as last fetched has it
#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace mkmanager {

struct GitState {
    bool known = false;    // git could tell
    std::string branch;    // the one checked out, blank when none (a commit checked out)
    int changed = 0;       // files changed, new or deleted since the last commit
    int ahead = 0;         // commits the upstream doesn't have
    bool upstream = false; // the branch has one: without it nothing can be sent
    bool quiet() const { return changed == 0 && ahead == 0; }
};
// Reads "git status --porcelain=v2 --branch"
GitState parseGitState(const std::string& output);
// The command, without taking git's lock (a commit of the user's at the same moment goes through)
std::vector<std::string> gitStateCommand(const std::string& directory);

// Reads the state of many projects one after another on a thread of its own
class GitWatch {
public:
    using Run = std::function<int(const std::vector<std::string>&, std::string&)>;
    GitWatch(Run run, std::function<void()> wake) : m_run(std::move(run)), m_wake(std::move(wake)) {}
    ~GitWatch();
    void read(std::vector<std::string> directories); // again, from the start; what was known stays until its new state is there
    GitState state(const std::string& directory) const;

private:
    void work();
    Run m_run;
    std::function<void()> m_wake;
    std::thread m_thread;
    std::atomic<bool> m_quit{false};
    mutable std::mutex m_mutex;
    bool m_working = false;
    std::vector<std::string> m_todo; // last one first
    std::map<std::string, GitState> m_states;
};

} // namespace mkmanager
