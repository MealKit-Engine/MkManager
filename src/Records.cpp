#include "Records.h"

#include <mkcontract/Files.h>
#include <mkcontract/User.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>

namespace mkmanager {
namespace {

bool sameTag(const std::string& a, const std::string& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

} // namespace

std::vector<std::string> parseTags(const std::string& text) {
    std::vector<std::string> out;
    for (size_t from = 0; from <= text.size() && out.size() < ProjectRecords::kMostTags;) {
        const size_t comma = std::min(text.find(',', from), text.size());
        std::string tag = text.substr(from, comma - from);
        from = comma + 1;
        std::erase_if(tag, [](char c) { return static_cast<unsigned char>(c) < ' '; });
        const size_t a = tag.find_first_not_of(' '), b = tag.find_last_not_of(' ');
        if (a == std::string::npos) continue;
        tag = tag.substr(a, b - a + 1);
        if (tag.size() > ProjectRecords::kLongestTag) {
            size_t end = ProjectRecords::kLongestTag;
            while (end > 0 && (static_cast<unsigned char>(tag[end]) & 0xC0) == 0x80) --end; // not in the middle of a UTF-8 character
            tag.resize(end);
        }
        if (std::none_of(out.begin(), out.end(), [&](const std::string& t) { return sameTag(t, tag); })) out.push_back(tag);
    }
    return out;
}

std::string joinTags(const std::vector<std::string>& tags) {
    std::string out;
    for (const std::string& t : tags) out += (out.empty() ? "" : ", ") + t;
    return out;
}

long long lastLive(const std::string& directory) {
    std::error_code ec;
    const auto time = std::filesystem::last_write_time(mkcontract::pathOf(directory) / "build" / "live", ec);
    if (ec) return 0;
    // No clock_cast in every standard library we build with: the distance from now is the same on both clocks
    const auto ago = std::chrono::duration_cast<std::chrono::seconds>(std::filesystem::file_time_type::clock::now() - time);
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch() - ago).count();
}

ProjectRecords::ProjectRecords(std::string file) : m_file(file.empty() ? mkcontract::userPath("manager_projects.txt") : std::move(file)) {}

void ProjectRecords::load() {
    m_records.clear();
    for (const std::string& line : mkcontract::readList(m_file)) {
        const size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
        if (b == std::string::npos || b + 1 >= line.size()) continue;
        ProjectRecord r;
        r.opened = std::strtoll(line.c_str(), nullptr, 10);
        r.tags = parseTags(line.substr(a + 1, b - a - 1));
        r.directory = line.substr(b + 1);
        if (!find(r.directory)) m_records.push_back(std::move(r));
    }
}

bool ProjectRecords::save() const {
    std::vector<std::string> out;
    for (const ProjectRecord& r : m_records) {
        if (r.opened == 0 && r.tags.empty()) continue;
        std::string tags;
        for (const std::string& t : r.tags) tags += (tags.empty() ? "" : ",") + t;
        out.push_back(std::to_string(r.opened) + "\t" + tags + "\t" + r.directory);
    }
    return mkcontract::writeList(m_file, out);
}

const ProjectRecord* ProjectRecords::find(const std::string& directory) const {
    for (const ProjectRecord& r : m_records)
        if (mkcontract::sameDirectory(r.directory, directory)) return &r;
    return nullptr;
}

ProjectRecord& ProjectRecords::record(const std::string& directory) {
    for (ProjectRecord& r : m_records)
        if (mkcontract::sameDirectory(r.directory, directory)) return r;
    m_records.push_back({directory, 0, {}});
    return m_records.back();
}

std::vector<std::string> ProjectRecords::allTags() const {
    std::vector<std::string> out;
    for (const ProjectRecord& r : m_records)
        for (const std::string& tag : r.tags)
            if (std::none_of(out.begin(), out.end(), [&](const std::string& t) { return sameTag(t, tag); })) out.push_back(tag);
    std::sort(out.begin(), out.end());
    return out;
}

bool ProjectRecords::setTags(const std::string& directory, const std::vector<std::string>& tags) {
    load();
    record(directory).tags = tags;
    return save();
}

bool ProjectRecords::setOpened(const std::string& directory, long long when) {
    load();
    record(directory).opened = when;
    return save();
}

bool ProjectRecords::moved(const std::string& from, const std::string& to) {
    load();
    const ProjectRecord* old = find(from);
    if (!old || mkcontract::sameDirectory(from, to)) return true;
    ProjectRecord r = *old;
    std::erase_if(m_records, [&](const ProjectRecord& x) { return mkcontract::sameDirectory(x.directory, from) || mkcontract::sameDirectory(x.directory, to); });
    r.directory = to;
    m_records.push_back(std::move(r));
    return save();
}

} // namespace mkmanager
