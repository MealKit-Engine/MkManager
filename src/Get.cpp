#include "Get.h"

#include "Lfs.h"

#include <mkcontract/Files.h>

#include <filesystem>
#include <sstream>

namespace mkmanager {
namespace {

namespace fs = std::filesystem;

// "<address>\n" and, once steps 1 to 4 are through, "complete\n"
std::string markerFile(const std::string& destination) { return mkcontract::joinPath(destination, ".git/mealkit-get"); }

struct Marker {
    std::string address;
    bool complete = false;
};
Marker readMarker(const std::string& destination) {
    Marker m;
    std::string text, line;
    if (!mkcontract::readFile(markerFile(destination), text)) return m;
    std::istringstream in(text);
    std::getline(in, m.address);
    while (std::getline(in, line)) m.complete |= line == "complete";
    return m;
}

std::string firstLine(const std::string& text) {
    std::string line = text.substr(0, text.find('\n'));
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    return line;
}

std::string lastLines(const std::string& text) {
    std::string out = text;
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    return out;
}

// git's files are read-only, which Windows doesn't delete
void removeFolder(const fs::path& folder) {
    std::error_code ec;
    for (fs::recursive_directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
        fs::permissions(it->path(), fs::perms::owner_write, fs::perm_options::add | fs::perm_options::nofollow, ec);
    fs::remove_all(folder, ec);
}

} // namespace

std::string unfinishedGet(const std::string& destination) { return readMarker(destination).address; }

void finishGet(const std::string& destination) {
    std::error_code ec;
    fs::remove(mkcontract::pathOf(markerFile(destination)), ec);
}

GetResult getGame(const std::string& givenAddress, const std::string& destination, const GetHooks& hooks) {
    const Runner& run = hooks.run;
    const Runner& runLong = hooks.runLong ? hooks.runLong : hooks.run;
    const auto stopped = [&] { return hooks.stopped && hooks.stopped(); };
    if (givenAddress.empty() || givenAddress[0] == '-') return {GetState::Failed, "not a git address: " + givenAddress};
    const fs::path folder = mkcontract::pathOf(destination);
    std::error_code ec;
    // A repository on this PC by a relative path: git would look from inside the new folder
    std::string address = givenAddress;
    if (address.find("://") == std::string::npos && fs::is_directory(mkcontract::pathOf(address), ec)) address = mkcontract::utf8Of(fs::absolute(mkcontract::pathOf(address), ec));

    const bool existed = fs::exists(folder, ec);
    const Marker marker = readMarker(destination);
    if (existed && !fs::is_empty(folder, ec) && marker.address != address) return {GetState::Failed, destination + " already exists and isn't empty"};
    if (marker.complete) return {GetState::Done, {}};

    std::string output;
    const auto git = [&](const Runner& with, std::vector<std::string> args) {
        args.insert(args.begin(), {"git", "-C", destination});
        output.clear();
        return with(args, output) == 0;
    };
    // Before anything came in there is nothing to go on with: leave no folder behind
    const auto undo = [&] {
        removeFolder(existed ? folder / ".git" : folder);
    };
    const auto failed = [&](const char* step) {
        if (stopped()) return GetResult{GetState::Stopped, {}};
        if (needsLogin(output)) return GetResult{GetState::LoginNeeded, lastLines(output)};
        return GetResult{GetState::Failed, lastLines(output) + "\n" + step};
    };

    // A git that was ended (Windows gives it no time to tidy up) leaves its lock files; nobody else works in an unfinished folder
    if (!marker.address.empty())
        for (const char* lock : {"shallow.lock", "index.lock", "config.lock"}) fs::remove(folder / ".git" / lock, ec);

    // 1. The newest version of the main branch (unpackLimit=1: git unpacks fewer than 100 objects one by one, without a word on how far it is)
    std::string branch;
    if (git(run, {"config", "mealkit.getbranch"})) branch = firstLine(output);
    if (marker.address.empty() || branch.empty()) {
        if (run({"git", "init", "--quiet", destination}, output) != 0) return failed("git init failed. Is git installed?");
        if (!mkcontract::writeFile(markerFile(destination), address + "\n")) return {GetState::Failed, "cannot write in " + destination};
        git(run, {"remote", "add", "origin", address});
        if (!git(runLong, {"ls-remote", "--symref", "origin", "HEAD"})) {
            const GetResult r = failed("The repository can't be read. Is the address right, and can this account read it?");
            undo();
            return r;
        }
        std::istringstream in(output);
        for (std::string line; std::getline(in, line);) { // "ref: refs/heads/main<TAB>HEAD"
            const std::string start = "ref: refs/heads/";
            if (line.rfind(start, 0) == 0) branch = line.substr(start.size(), line.find('\t') - start.size());
        }
        const std::string remote = "refs/remotes/origin/" + branch;
        if (branch.empty() || !git(runLong, {"-c", "fetch.unpackLimit=1", "fetch", "--progress", "--no-tags", "--depth=1", "origin", "+refs/heads/" + branch + ":" + remote})) {
            GetResult r = branch.empty() ? GetResult{GetState::Failed, "the repository is empty"} : failed("git fetch failed");
            undo();
            return r;
        }
        git(run, {"remote", "set-head", "origin", branch});
        if (!git(run, {"config", "mealkit.getbranch", branch})) return failed("git config failed");
    }
    if (stopped()) return {GetState::Stopped, {}};

    // 2. Its files; the big ones as pointers, step 3 fetches them with their progress
    if (!git(run, {"rev-parse", "-q", "--verify", "HEAD"}) &&
        !git(run, {"-c", "filter.lfs.smudge=git-lfs smudge --skip -- %f", "-c", "filter.lfs.process=git-lfs filter-process --skip", "-c", "filter.lfs.required=true",
                   "-c", "filter.lfs.clean=git-lfs clean -- %f", "checkout", "--progress", "--force", "-B", branch, "--track", "origin/" + branch}))
        return failed("git checkout failed");
    if (stopped()) return {GetState::Stopped, {}};

    // 3. The big files
    if (repoUsesLfs(destination)) {
        output.clear();
        if (!lfsInstall(destination, run, output)) return failed("git lfs install failed");
        if (!git(runLong, {"lfs", "pull"}))
            return failed(lfsQuota(output) ? "The big files (Git LFS) couldn't be downloaded: the repository's LFS data quota is used up" : "The big files (Git LFS) couldn't be downloaded");
    }
    if (stopped()) return {GetState::Stopped, {}};

    // 4. The history and the other branches
    const bool shallow = git(run, {"rev-parse", "--is-shallow-repository"}) && firstLine(output) == "true";
    std::vector<std::string> fetch = {"-c", "fetch.unpackLimit=1", "fetch", "--progress", "--tags"};
    if (shallow) fetch.push_back("--unshallow");
    fetch.push_back("origin");
    if (!git(runLong, fetch)) return failed("git fetch failed");
    git(run, {"config", "--unset", "mealkit.getbranch"});
    mkcontract::writeFile(markerFile(destination), address + "\ncomplete\n");
    return {GetState::Done, {}};
}

} // namespace mkmanager
