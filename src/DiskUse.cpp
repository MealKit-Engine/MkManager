#include "DiskUse.h"

#include <mkcontract/Files.h>

#include <array>
#include <algorithm>
#include <filesystem>
#include <string_view>

namespace mkmanager {
namespace fs = std::filesystem;
namespace {

std::uint64_t sizeOf(const fs::path& folder, const std::atomic<bool>& stop) {
    std::uint64_t bytes = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (stop) break;
        std::error_code one;
        if (it->is_regular_file(one) && !it->is_symlink(one)) {
            const std::uintmax_t size = it->file_size(one);
            if (!one) bytes += size;
        }
    }
    return bytes;
}

// Folders at the top of a project that a copy leaves out
bool leftOut(const fs::path& name) {
    static const std::array<fs::path, 4> kNames = {".git", "build", "export", ".upgrade_backup"};
    return std::find(kNames.begin(), kNames.end(), name) != kNames.end();
}

} // namespace

std::vector<std::string> buildFolders(const std::string& directory) {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(mkcontract::pathOf(directory) / "build", ec)) {
        std::error_code one;
        if (!entry.is_directory(one)) continue;
        const std::string name = mkcontract::utf8Of(entry.path().filename());
        if (name == "windows" || name == "linux" || name == "macos" || name == "cache" || fs::exists(entry.path() / "CMakeCache.txt", one))
            out.push_back(mkcontract::utf8Of(entry.path()));
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool clearBuildFolders(const std::string& directory, std::string& error) {
    for (const std::string& folder : buildFolders(directory)) {
        std::error_code ec;
        fs::remove_all(mkcontract::pathOf(folder), ec);
        if (ec) return error = folder + ": " + ec.message(), false;
    }
    return true;
}

DiskUse measureProject(const std::string& directory, const std::atomic<bool>& stop) {
    DiskUse use;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(mkcontract::pathOf(directory), ec)) {
        if (stop) break;
        std::error_code one;
        if (entry.is_symlink(one)) continue;
        std::uint64_t size = 0;
        if (entry.is_directory(one)) size = sizeOf(entry.path(), stop);
        else if (const std::uintmax_t file = entry.file_size(one); !one) size = file;
        use.total += size;
        const fs::path name = entry.path().filename();
        if (name == "build") use.build = size;
        else if (name == "export") use.exported = size;
        else if (name == ".git") use.git = size;
    }
    for (const std::string& folder : buildFolders(directory))
        if (!stop) use.clearable += sizeOf(mkcontract::pathOf(folder), stop);
    return use;
}

bool copyProject(const std::string& from, const std::string& to, const std::function<bool()>& stopped,
                 const std::function<void(std::uint64_t, std::uint64_t)>& progress, std::string& error) {
    const fs::path source = mkcontract::pathOf(from), target = mkcontract::pathOf(to);
    std::error_code ec;
    if (fs::exists(target, ec)) return error = to + " already exists", false;
    // What to copy first: the copy could be inside the project's own folder
    std::vector<fs::path> paths;
    std::uint64_t total = 0, done = 0;
    for (fs::recursive_directory_iterator it(source, ec), end; !ec && it != end; it.increment(ec)) {
        if (it.depth() == 0 && leftOut(it->path().filename())) {
            it.disable_recursion_pending();
            continue;
        }
        paths.push_back(it->path());
        std::error_code one;
        if (it->is_regular_file(one) && !it->is_symlink(one)) total += it->file_size(one);
    }
    if (ec) return error = from + ": " + ec.message(), false;
    fs::create_directories(target, ec);
    for (const fs::path& path : paths) {
        if (ec) break;
        if (stopped()) {
            error = "stopped";
            break;
        }
        const fs::path into = target / path.lexically_relative(source);
        if (fs::is_symlink(path, ec)) fs::copy_symlink(path, into, ec);
        else if (fs::is_directory(path, ec)) fs::create_directory(into, ec);
        else {
            fs::copy_file(path, into, ec);
            std::error_code one;
            done += fs::file_size(path, one);
            progress(done, total);
        }
        if (ec) error = mkcontract::utf8Of(path) + ": " + ec.message();
    }
    if (ec && error.empty()) error = to + ": " + ec.message();
    if (error.empty()) return true;
    fs::remove_all(target, ec); // made by this call
    return false;
}

} // namespace mkmanager
