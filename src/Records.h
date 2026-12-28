#pragma once

// What the Manager itself knows about the projects in its list: tags and when one was last opened. In <user folder>/manager_projects.txt, one line per
// project: "<opened, unix seconds><TAB><tag,tag><TAB><folder>". The list of projects stays the suite's own (recent_projects.txt)
#include <string>
#include <vector>

namespace mkmanager {

struct ProjectRecord {
    std::string directory;
    long long opened = 0; // 0: not known
    std::vector<std::string> tags;
};

class ProjectRecords {
public:
    static constexpr size_t kMostTags = 8, kLongestTag = 24;

    explicit ProjectRecords(std::string file = {}); // blank: the user folder's
    void load();
    const ProjectRecord* find(const std::string& directory) const;
    std::vector<std::string> allTags() const; // each once, by name

    // Every change reads the file again first: --open and a second window write it too. false when it can't be written
    bool setTags(const std::string& directory, const std::vector<std::string>& tags);
    bool setOpened(const std::string& directory, long long when);
    bool moved(const std::string& from, const std::string& to);

private:
    ProjectRecord& record(const std::string& directory);
    bool save() const;
    std::string m_file;
    std::vector<ProjectRecord> m_records;
};

// "prototype, 2D" as tags: trimmed, each once, at most kMostTags
std::vector<std::string> parseTags(const std::string& text);
std::string joinTags(const std::vector<std::string>& tags); // "prototype, 2D"
// When the editor, a tool or a development build last ran on the project: the time of its <project>/build/live folder, 0 if there is none
long long lastLive(const std::string& directory);

} // namespace mkmanager
