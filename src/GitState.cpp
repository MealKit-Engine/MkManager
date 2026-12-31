#include "GitState.h"

#include <algorithm>
#include <cstdio>
#include <sstream>

namespace mkmanager {

GitState parseGitState(const std::string& output) {
    GitState s;
    std::istringstream in(output);
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("# branch.oid", 0) == 0) s.known = true;
        else if (line.rfind("# branch.head ", 0) == 0) {
            s.branch = line.substr(14);
            if (!s.branch.empty() && s.branch.back() == '\r') s.branch.pop_back();
            if (s.branch == "(detached)") s.branch.clear();
        }
        else if (line.rfind("# branch.ab", 0) == 0) { // "# branch.ab +2 -1": only with an upstream that was fetched
            s.upstream = std::sscanf(line.c_str(), "# branch.ab +%d", &s.ahead) == 1;
        } else if (line.size() > 1 && line[1] == ' ' && std::string("12u?").find(line[0]) != std::string::npos) {
            ++s.changed;
        }
    }
    return s;
}

std::vector<std::string> gitStateCommand(const std::string& directory) {
    return {"git", "--no-optional-locks", "-C", directory, "status", "--porcelain=v2", "--branch"};
}

GitWatch::~GitWatch() {
    m_quit = true;
    if (m_thread.joinable()) m_thread.join();
}

void GitWatch::read(std::vector<std::string> directories) {
    std::reverse(directories.begin(), directories.end());
    std::lock_guard<std::mutex> lock(m_mutex);
    m_todo = std::move(directories);
    if (m_working || m_todo.empty()) return;
    if (m_thread.joinable()) m_thread.join(); // it is done: work() clears m_working as its last step under the lock
    m_working = true;
    m_thread = std::thread([this] { work(); });
}

GitState GitWatch::state(const std::string& directory) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto it = m_states.find(directory);
    return it == m_states.end() ? GitState{} : it->second;
}

void GitWatch::work() {
    for (;;) {
        std::string directory;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_quit || m_todo.empty()) {
                m_working = false;
                return;
            }
            directory = std::move(m_todo.back());
            m_todo.pop_back();
        }
        std::string output;
        const GitState state = m_run(gitStateCommand(directory), output) == 0 ? parseGitState(output) : GitState{};
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_states[directory] = state;
        }
        if (m_wake && !m_quit) m_wake();
    }
}

} // namespace mkmanager
