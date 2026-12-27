#include "GitProgress.h"

#include "Strings.h"

#include <cstdlib>
#include <utility>

namespace mkmanager {

bool readGitProgress(const std::string& line, mkkit::JobProgress& progress) {
    static constexpr std::pair<const char*, const char*> kSteps[] = {
        {"Receiving objects:", trn("Receiving")},
        {"Resolving deltas:", trn("Unpacking")},
        {"Updating files:", trn("Writing files")},
        {"Filtering content:", trn("Receiving big files")}, // LFS files git itself fetches while it writes files
        {"Downloading LFS objects:", trn("Receiving big files")},
        {"Uploading LFS objects:", trn("Sending big files")},
        {"Writing objects:", trn("Sending")},
    };
    for (const auto& [start, what] : kSteps) {
        const std::size_t length = std::char_traits<char>::length(start);
        if (line.compare(0, length, start) != 0) continue;
        char* after = nullptr;
        const long percent = std::strtol(line.c_str() + length, &after, 10);
        if (*after != '%' || percent < 0 || percent > 100) return false;
        progress = {};
        progress.what = what;
        progress.fraction = static_cast<float>(percent) / 100.0f;
        // ", 12.34 MiB | 1.20 MiB/s": the amount so far. git counts in 1024s, git-lfs in 1000s
        const std::size_t comma = line.find("), ");
        if (comma != std::string::npos) {
            const double amount = std::strtod(line.c_str() + comma + 3, &after);
            if (*after == ' ') ++after;
            double unit = 0.0;
            const std::string rest = after;
            for (const auto& [name, size] : {std::pair{"KiB", 1024.0}, {"MiB", 1048576.0}, {"GiB", 1073741824.0}, {"KB", 1e3}, {"MB", 1e6}, {"GB", 1e9}, {"bytes", 1.0}, {"B", 1.0}})
                if (unit == 0.0 && rest.rfind(name, 0) == 0) unit = size;
            if (amount >= 0.0) progress.done = static_cast<std::uint64_t>(amount * unit);
        }
        return true;
    }
    return false;
}

} // namespace mkmanager
