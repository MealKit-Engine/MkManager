#pragma once

// How far git and git-lfs are, read from the lines they rewrite on the terminal (git --progress, GIT_LFS_FORCE_PROGRESS)
#include <mkkit/Jobs.h>

#include <string>

namespace mkmanager {

// "Receiving objects:  45% (450/1000), 12.34 MiB | 1.20 MiB/s", "Downloading LFS objects:  50% (1/2), 3.4 MB | 1.2 MB/s", ...
// true when the line is such a line; bytes are only there while something goes over the network
bool readGitProgress(const std::string& line, mkkit::JobProgress& progress);

} // namespace mkmanager
