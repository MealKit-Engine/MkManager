// MkManager tests (without a window): creates a fake user folder/engine/projects/tools and checks what Catalog reads.
//   mkmanager_tests   PASS or FAILED at the end
#include "Catalog.h"
#include "DesktopEntries.h"
#include "DiskUse.h"
#include "Exports.h"
#include "Get.h"
#include "GitProgress.h"
#include "GitState.h"
#include "Job.h"
#include "Strings.h"
#include "History.h"
#include "Share.h"
#include "Lfs.h"
#include "Records.h"
#include "SelfUpdate.h"
#include "Support.h"
#include "Sync.h"

#include <mkkit/StringsTest.h>

#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;
using namespace mkmanager;

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("  FAIL %s (%s:%d)\n", #cond, __FILE__, __LINE__);                                             \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::string str(const fs::path& p) { return p.string(); }

void setUserDirectory(const fs::path& dir) {
#if defined(_WIN32)
    _putenv_s("MEALKIT_USER_DIR", str(dir).c_str());
#else
    setenv("MEALKIT_USER_DIR", str(dir).c_str(), 1);
#endif
}

void testCatalog(const fs::path& root) {
    const fs::path user = root / "user", engine = root / "engine", game = root / "games" / "Game", old = root / "games" / "Old";
    // Engine: VERSION + new_project.ps1 + a built editor. Its sample inside the repo is a project too (no engine line)
    write(engine / "VERSION", "0.5.2\n");
    write(engine / "tools" / "new_project.ps1", "#\n");
    write(engine / "build" / mkmanager::kBuildOs / "Editor" / "bin" / (std::string("MkEditor") + mkmanager::kExeSuffix), "");
    write(engine / "samples" / "sandbox" / "mealkit.project", "# comment\n@format project 1\nname sandbox\n");
    write(game / "mealkit.project", "\xEF\xBB\xBF# MealKit project\n@format project 1\nname Game\nengine " + str(engine) +
                                        "\nengineVersion 0.5.2\ncreated 2026-10-01\n");
    write(old / "mealkit.project", "@format project 1\nname Old\nengine " + str(engine) + "\nengineVersion 0.4.1\n");
    write(user / "recent_projects.txt", str(engine / "samples" / "sandbox") + "\n" + str(game) + "\n" + str(old) + "\n" + str(root / "gone") + "\n");
    write(user / "favorite_projects.txt", str(old) + "\n");
    write(user / "editor_settings.txt", "language en\ntoolPath " + str(root / "devtool") + "\n");
    write(user / "tools" / "audio" / "mealkit-tool.txt", "# MealKit tool manifest\n@format tool 1\nname MealKit Audio\nexe MealKitAudio.exe\nversion 0.2.0\nprotocol 1\nopens .events .wav\n");
    write(root / "devtool" / "mealkit-tool.txt", "@format tool 1\nname Future Tool\nexe future.exe\nprotocol 9\n");
    write(user / "tools" / "broken" / "mealkit-tool.txt", "@format tool 1\nversion 1\n"); // no name/exe → dropped
    write(user / "tools" / "mcp" / "mealkit-tool.txt", "@format tool 1\nname Test-MCP\nexe server.mjs\nprotocol 1\nkind mcp\nruntime node\n");
    setUserDirectory(user);

    Catalog catalog;
    catalog.load();
    CHECK(catalog.projects().size() == 4);
    if (catalog.projects().size() == 4) {
        const Project& first = catalog.projects()[0]; // favorites first
        CHECK(first.name == "Old" && first.favorite);
        CHECK(catalog.needsUpgrade(first));
        const Project& sample = catalog.projects()[1];
        CHECK(sample.name == "sandbox" && sample.engine.empty());
        CHECK(catalog.engineFor(sample) && !catalog.needsUpgrade(sample));
        const Project& g = catalog.projects()[2];
        CHECK(g.name == "Game" && g.engineVersion == "0.5.2" && g.created == "2026-10-01"); // read even with a BOM
        CHECK(catalog.engineFor(g) && !catalog.needsUpgrade(g));
        CHECK(!catalog.projects()[3].valid);
    }
    CHECK(catalog.engines().size() == 1); // one engine even when several projects point to it
    if (!catalog.engines().empty()) {
        CHECK(catalog.engines()[0].version == "0.5.2");
        CHECK(!catalog.engines()[0].editorExe.empty());
    }
    CHECK(catalog.tools().size() == 3);
    if (catalog.tools().size() == 3) {
        CHECK(catalog.tools()[0].name == "Future Tool" && catalog.tools()[0].protocol == 9);
        CHECK(catalog.tools()[1].name == "MealKit Audio" && catalog.tools()[1].opens == (std::vector<std::string>{".events", ".wav"}));
        CHECK(fs::path(catalog.tools()[1].exe).filename() == "MealKitAudio.exe");
        CHECK(catalog.tools()[1].hasWindow() && !catalog.tools()[2].hasWindow());
        const std::string& exe = catalog.tools()[2].exe;
        CHECK(mkmanager::mcpSetupCommand(catalog.tools()[2], "") == "claude mcp add test -- " + mkmanager::terminalCommand({"node", exe}));
        CHECK(mkmanager::mcpSetupCommand(catalog.tools()[2], "p").ends_with(" --project p"));
#ifdef _WIN32
        CHECK(mkmanager::terminalCommand({"a", "C:\\my game", "C:\\x"}) == "a \"C:\\my game\" C:\\x");
#else
        CHECK(mkmanager::terminalCommand({"a", "/my game", "it's", "$x", ""}) == "a '/my game' 'it'\\''s' '$x' ''");
#endif
    }

    // Editing the list: uses the same files as the editor
    catalog.addRecent(str(game));
    catalog.removeRecent(str(old));
    catalog.setFavorite(str(game), true);
    catalog.load();
    CHECK(catalog.projects().size() == 3);
    if (!catalog.projects().empty()) CHECK(catalog.projects()[0].name == "Game" && catalog.projects()[0].favorite);
    CHECK(readList(str(user / "favorite_projects.txt")).size() == 1); // Old was removed from favorites too

    // Moved or found again: the list points at the new folder and keeps the favorite mark
    const fs::path moved = root / "moved" / "Game";
    write(moved / "mealkit.project", "name Game\n");
    catalog.replaceProject(str(game), str(moved));
    catalog.load();
    CHECK(catalog.projects().size() == 3);
    if (!catalog.projects().empty()) CHECK(sameDirectory(catalog.projects()[0].directory, str(moved)) && catalog.projects()[0].favorite);
    CHECK(readList(str(user / "favorite_projects.txt")).size() == 1);
    catalog.replaceProject(str(moved), str(game)); // back, so the rest of the test sees the same list
    catalog.load();

    // Adding another engine (engines.txt); folders that aren't engines don't appear in the list
    const fs::path engine2 = root / "engine2";
    write(engine2 / "VERSION", "0.6.0\n");
    write(engine2 / "tools" / "new_project.ps1", "#\n");
    catalog.addEngine(str(engine2));
    catalog.addEngine(str(root / "games"));
    catalog.addEngine(str(engine2)); // adding twice gives one line
    catalog.load();
    CHECK(catalog.engines().size() == 2);
    CHECK(readList(str(user / "engines.txt")).size() == 2);
    if (catalog.engines().size() == 2) { // engines.txt comes before engines that projects point to
        CHECK(catalog.engines()[0].version == "0.6.0" && catalog.engines()[0].editorExe.empty());
        CHECK(catalog.engines()[1].version == "0.5.2");
    }
    // An engine from before build/<os>/ has its editor in build/Editor/bin
    write(engine2 / "build" / "Editor" / "bin" / (std::string("MkEditor") + mkmanager::kExeSuffix), "");
    catalog.load();
    if (catalog.engines().size() == 2) CHECK(!catalog.engines()[0].editorExe.empty());
}

void testKeys(const fs::path& root) {
    write(root / "keys.txt", "# head\n@format x 1\nname = Spaced Name\nnameless\nscene scenes/a.scene\n");
    CHECK(readKey(str(root / "keys.txt"), "name") == "Spaced Name");
    CHECK(readKey(str(root / "keys.txt"), "scene") == "scenes/a.scene");
    CHECK(readKey(str(root / "keys.txt"), "format").empty());
    CHECK(sameDirectory(str(root / "a" / ".." / "keys.txt"), str(root / "keys.txt")));
}

// Editor language packs: the index lines (a bad code is dropped) and the installed files' header lines
void testLanguages(const fs::path& root) {
    const auto list = parseLanguageReleases("language\tja\t\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\t1.0.0\t55\thttps://x/ja.txt\tabc\n"
                                            "language\t../x\tBad\t1.0.0\t1\thttps://x/b.txt\tabc\n"
                                            "language\ten\tEnglish\t1.0.0\t1\thttps://x/en.txt\tabc\n"
                                            "language\tde\t\t2.1.0\t9\thttps://x/de.txt\tdef\n"
                                            "language\tfr\tFran\xC3\xA7" "ais\t1.0.0\t1\t\tabc\n"
                                            "tool\ttool\t1.0.0\t1\thttps://x/t.zip\tabc\t3\t0.9\n");
    CHECK(list.size() == 2 && list[0].code == "ja" && list[0].size == 55 && list[0].url == "https://x/ja.txt" && list[0].sha256 == "abc");
    CHECK(list[1].code == "de" && list[1].name == "de" && list[1].version == "2.1.0"); // a blank name shows the code
    const fs::path folder = root / "languages";
    write(folder / "ja.txt", "#name = \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\n#version = 1.0.0\nOpen\t\xE9\x96\x8B\xE3\x81\x8F\n");
    write(folder / "de.txt", "# no headers\nOpen\tOeffnen\n");
    write(folder / "bad name.txt", "#name = x\n");
    write(folder / "notes.md", "#name = y\n");
    const auto installed = installedLanguages(str(folder));
    CHECK(installed.size() == 2 && installed[0].code == "de" && installed[0].name == "de" && installed[0].version.empty());
    CHECK(installed[1].code == "ja" && installed[1].name == "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E" && installed[1].version == "1.0.0");
    CHECK(installedLanguages(str(root / "none")).empty());
}

// Mods of a game: install a pack (and its manifest), list by order, switch off through disabled.txt, update by id, remove
void testMods(const fs::path& root) {
    const std::string folder = modsFolderOf("coop", str(root / "data"));
    CHECK(folder == str(root / "data" / "coop" / "mods"));
    CHECK(modsFolderOf("", str(root)).empty() && installedMods(folder).empty());
    const fs::path src = root / "src-mods";
    write(src / "pirate.pak", std::string("MKPAK\0\0\0", 8) + "data");
    write(src / "pirate.pak.info", "# made by --make-mod\nid = pirate\nversion = 1.0\ntitle = Pirate English\norder = 10\n");
    write(src / "plain.pak", std::string("MKPAK\0\0\0", 8) + "data2");
    write(src / "junk.pak", "not a pack");
    write(src / "notes.txt", "x");
    InstalledMod m;
    std::string error;
    CHECK(installMod(str(src / "pirate.pak"), folder, m, error) && m.id == "pirate" && m.version == "1.0" && m.title == "Pirate English" && m.order == 10 && !m.disabled);
    CHECK(installMod(str(src / "plain.pak"), folder, m, error) && m.id == "plain" && m.order == 0); // no manifest: the file name, and one is written
    CHECK(fs::exists(root / "data" / "coop" / "mods" / "plain.pak.info"));
    CHECK(!installMod(str(src / "junk.pak"), folder, m, error) && error.find("not a MealKit pack") != std::string::npos);
    CHECK(!installMod(str(src / "notes.txt"), folder, m, error) && !installMod(str(src / "missing.pak"), folder, m, error));
    auto list = installedMods(folder);
    CHECK(list.size() == 2 && list[0].id == "plain" && list[1].id == "pirate"); // by order, then id

    CHECK(setModDisabled(folder, "pirate", true, error) && setModDisabled(folder, "pirate", true, error));
    std::string text;
    write(root / "data" / "coop" / "mods" / "disabled.txt", "# my notes\npirate\nother\n");
    CHECK(setModDisabled(folder, "pirate", true, error)); // already there: written once, comments kept
    CHECK(mkcontract::readFile(folder + "/disabled.txt", text) && text == "# my notes\npirate\nother\n");
    list = installedMods(folder);
    CHECK(list[1].id == "pirate" && list[1].disabled && !list[0].disabled);
    CHECK(setModDisabled(folder, "pirate", false, error));
    CHECK(mkcontract::readFile(folder + "/disabled.txt", text) && text == "# my notes\nother\n");

    // An update: a newer pack of the same id replaces the old one
    write(src / "pirate.pak.info", "id = pirate\nversion = 1.1\n");
    CHECK(installMod(str(src / "pirate.pak"), folder, m, error) && m.version == "1.1");
    CHECK(installedMods(folder).size() == 2);
    CHECK(setModDisabled(folder, "plain", true, error) && removeMod(folder, "plain", error));
    CHECK(installedMods(folder).size() == 1 && !fs::exists(root / "data" / "coop" / "mods" / "plain.pak.info"));
    CHECK(mkcontract::readFile(folder + "/disabled.txt", text) && text.find("plain") == std::string::npos);
    CHECK(!removeMod(folder, "plain", error));
    CHECK(installMod(str(src / "plain.pak"), folder, m, error)); // back, for the needs checks below
    // needs: the manifest line is kept, and the installed mods are checked against each other (off, too old); an id not found may be a game pack
    write(src / "ui.pak", std::string("MKPAK\0\0\0", 8) + "u");
    write(src / "ui.pak.info", "id = ui\nversion = 1.0\nneeds = pirate >= 1.5, dlc-pack, plain\n");
    CHECK(installMod(str(src / "ui.pak"), folder, m, error) && m.needs == "pirate >= 1.5, dlc-pack, plain" && m.scripts.empty());
    write(src / "hud.pak", std::string("MKPAK\0\0\0", 8) + "h");
    write(src / "hud.pak.info", "id = hud\nscripts = a.wasm, b.wasm\n");
    CHECK(installMod(str(src / "hud.pak"), folder, m, error) && m.scripts == "a.wasm, b.wasm");
    CHECK(removeMod(folder, "hud", error));
    CHECK(setModDisabled(folder, "plain", true, error));
    list = installedMods(folder);
    const auto problems = modNeedProblems(list);
    CHECK(problems.size() == 2 && problems[0].mod == "ui" && problems[0].need == "pirate" && problems[0].minVersion == "1.5" && problems[0].installed == "1.1" && !problems[0].off);
    CHECK(problems[1].mod == "ui" && problems[1].need == "plain" && problems[1].off);
    CHECK(setModDisabled(folder, "ui", true, error) && modNeedProblems(installedMods(folder)).empty()); // a mod that is off has none

    // The engine's cook tool: found in a build folder, blank when none is built
    Engine engine;
    engine.directory = str(root / "eng");
    CHECK(modCookTool(engine).empty());
    write(root / "eng" / "build" / kBuildOs / "Editor" / "bin" / (std::string("mealkit_modcook") + kExeSuffix), "x");
    CHECK(modCookTool(engine).find("Editor") != std::string::npos);
}

// Every tr()/trf()/trn() text of the app has its line in every strings/<code>.txt (mkkit/StringsTest.h)
void testTranslations() {
    CHECK(mkkit::checkStrings(MKMANAGER_SOURCE_DIR "/src", MKMANAGER_SOURCE_DIR "/strings") == 0);
}

} // namespace

// A project from another PC (its engine line points nowhere here) gets an installed engine of the same MINOR (engine ROADMAP R2)
void testEngineMatching(const fs::path& root) {
    const fs::path user = root / "user2", e92 = root / "engines" / "0.9.2", e95 = root / "engines" / "0.9.5";
    for (const auto& [dir, v] : {std::pair{e92, "0.9.2"}, std::pair{e95, "0.9.5"}}) {
        write(dir / "VERSION", std::string(v) + "\n");
        write(dir / "tools" / "new_project.ps1", "#\n");
    }
    auto project = [&](const char* name, const char* version) {
        const fs::path dir = root / "shared" / name;
        write(dir / "mealkit.project", std::string("@format project 1\r\nname ") + name + "\r\nengine D:\\Other\\PC\\MealKit\r\nengineVersion " +
                                           version + "\r\n");
        return dir;
    };
    const fs::path exact = project("Exact", "0.9.2"), newer = project("Newer", "0.9.1"), none = project("None", "0.8.3");
    write(user / "recent_projects.txt", str(exact) + "\n" + str(newer) + "\n" + str(none) + "\n");
    write(user / "engines.txt", str(e92) + "\n" + str(e95) + "\n");
    setUserDirectory(user);
    Catalog catalog;
    catalog.load();
    CHECK(catalog.engines().size() == 2 && catalog.projects().size() == 3);
    if (catalog.projects().size() != 3) return;
    bool byVersion = false;
    const Engine* a = catalog.engineFor(catalog.projects()[0], &byVersion);
    CHECK(a && a->version == "0.9.2" && byVersion); // exact version wins over the newer patch
    const Engine* b = catalog.engineFor(catalog.projects()[1], &byVersion);
    CHECK(b && b->version == "0.9.5" && byVersion); // else the newest patch
    CHECK(!catalog.engineFor(catalog.projects()[2], &byVersion) && !byVersion);
    const std::vector<Release> releases = {{"0.9.6", "u", "s", 1}, {"0.8.4", "u", "s", 1}};
    const Release* r = Catalog::releaseFor(catalog.projects()[2], releases);
    CHECK(r && r->version == "0.8.4");
    const std::vector<Release> patches = {{"0.9.7", "u", "s", 1}, {"0.10.1", "u", "s", 1}, {"0.9.5", "u", "s", 1}};
    const Release* up = newerEngineRelease("0.9.2", patches);
    CHECK(up && up->version == "0.9.7"); // newest patch of the same MINOR, not the 0.10 one
    CHECK(!newerEngineRelease("0.9.7", patches) && !newerEngineRelease("0.8.1", patches) && !newerEngineRelease("", patches));

    const std::string here = std::string("\t\t\t") + kPlatform; // empty summary and icon, then the platform column
    const std::vector<ToolRelease> tools = parseToolReleases(
        "tool\tMkUI\t0.4.0\t900\thttps://x/t.zip\tab\t1\t0.9,0.10" + here + "\r\ntool\tOld\t0.1.0\t1\tu\ts\t1\t0.7" + here +
        "\ntool\tFuture\t2.0.0\t1\tu\ts\t9\t0.9" + here + "\n");
    CHECK(tools.size() == 3);
    if (tools.size() == 3) {
        CHECK(tools[0].name == "MkUI" && tools[0].version == "0.4.0" && tools[0].size == 900ull && tools[0].protocol == 1u);
        CHECK(tools[0].engines.size() == 2 && tools[0].engines[1] == "0.10");
        CHECK(catalog.toolMatches(tools[0]));  // engine 0.9.x is installed
        CHECK(!catalog.toolMatches(tools[1])); // only for 0.7
        CHECK(!catalog.toolMatches(tools[2])); // another live protocol
    }
    const std::vector<ToolRelease> described = parseToolReleases(std::string("tool\tMkAudio\t0.3.1\t9\tu\ts\t1\t0.9\tGame sound events\taudio\t") + kPlatform + "\n");
    CHECK(described.size() == 1 && described[0].summary == "Game sound events" && described[0].icon == "audio");

    CHECK(minorOf("0.9.12") == "0.9" && minorOf("x").empty() && versionLess("0.9.9", "0.9.10") && !versionLess("0.9.10", "0.9.9"));
    CHECK(setProjectEngine(str(none), str(e95)));
    Project p;
    readProject(str(none), p);
    CHECK(p.engine == str(e95) && p.engineVersion == "0.8.3" && p.name == "None");
    std::string text;
    mkcontract::readFile(str(none / "mealkit.project"), text);
    CHECK(text.find("\r\nengineVersion") != std::string::npos); // line endings kept

    // Icon: copied in as icon.png with an icon line, then back to the default (line and file gone)
    const fs::path png = root / "pick.png";
    mkcontract::writeFile(str(png), std::string("\x89PNG\r\n\x1A\n0000", 12));
    std::string iconError;
    CHECK(setProjectIcon(str(none), str(png), iconError));
    readProject(str(none), p);
    CHECK(p.icon == "icon.png" && fs::exists(none / "icon.png") && p.engine == str(e95));
    CHECK(setProjectIcon(str(none), "", iconError));
    readProject(str(none), p);
    CHECK(p.icon.empty() && !fs::exists(none / "icon.png"));
    mkcontract::writeFile(str(root / "fake.png"), "GIF89a");
    CHECK(!setProjectIcon(str(none), str(root / "fake.png"), iconError) && iconError == "not a PNG file");}

// Projects under %TEMP% are kept out of the way in the list
void testTempFolder(const fs::path& root) {
    fs::path temp = fs::temp_directory_path();
    if (!temp.has_filename()) temp = temp.parent_path(); // "...\Temp\" → "...\Temp", so parent_path() below is its parent
    CHECK(isTempFolder(str(temp / "x" / "Probe")));      // need not exist
    CHECK(isTempFolder(str(root)));                       // the tests' own folder is under %TEMP%
    CHECK(!isTempFolder(str(temp.parent_path() / "TempNot" / "game")));
    CHECK(!isTempFolder("D:\\Games\\FuseTag"));
    CHECK(!isTempFolder(""));
}

// install.ps1 list / engine output (engine ROADMAP R2)
void testReleases() {
    const std::string P = std::string("\t") + kPlatform;
    const std::vector<Release> list = parseReleaseList(
        "[MealKit] noise\r\nengine\t0.9.4\t39366595\thttps://x/mealkit-engine-0.9.4-windows-x64.zip\tabc" + P + "\r\n"
        "engine\t0.8.2\t100\tfile:///C:/e.zip\tdef" + P + "\nengine\t\t1\turl\tsha\ntool\tMkAudio\t1\tu\ts\n");
    CHECK(list.size() == 2);
    CHECK(list[0].version == "0.9.4" && list[0].size == 39366595ull && list[0].sha256 == "abc");
    CHECK(list[0].url == "https://x/mealkit-engine-0.9.4-windows-x64.zip");
    CHECK(list[1].version == "0.8.2" && list[1].url == "file:///C:/e.zip");
    CHECK(installedFolder("[MealKit] Downloading\r\ninstalled\tC:\\Users\\a\\engines\\0.9.4\r\n") == "C:\\Users\\a\\engines\\0.9.4");
    CHECK(installedFolder("[MealKit] failed\n").empty());
    const Release mgr = parseManagerRelease("manager\t0.2.0\t1484438\thttps://x/m.zip\tff" + P + "\r\nengine\t0.9.4\t1\tu\ts\n");
    CHECK(mgr.version == "0.2.0" && mgr.size == 1484438ull && mgr.url == "https://x/m.zip" && mgr.sha256 == "ff");
    CHECK(parseManagerRelease("engine\t0.9.4\t1\tu\ts\n").version.empty());
    CHECK(parseReleaseList("manager\t0.2.0\t1\tu\ts\n").empty());

    // The platform column: a line without one is windows-x64, and only this OS's entries are kept
    const std::string other = std::string(kPlatform) == "linux-x64" ? "windows-x64" : "linux-x64";
    const std::vector<Release> mixed = parseReleaseList("engine\t0.9.4\t1\tu1\ts\twindows-x64\nengine\t0.9.4\t2\tu2\ts\tlinux-x64\nengine\t0.8.2\t3\tu3\ts\n");
    const bool onLinux = std::string(kPlatform) == "linux-x64";
    CHECK(mixed.size() == (onLinux ? 1u : 2u));
    CHECK(!mixed.empty() && mixed[0].platform == kPlatform && mixed[0].url == (onLinux ? "u2" : "u1"));
    CHECK(onLinux || (mixed.size() == 2 && mixed[1].version == "0.8.2")); // no column = windows-x64
    CHECK(parseReleaseList("engine\t0.9.4\t1\tu\ts\t" + other + "\n").empty());
    CHECK(parseToolReleases("tool\tMkUI\t0.4.0\t9\tu\ts\t1\t0.9\t\t\t" + other + "\n").empty());
    CHECK(parseManagerRelease("manager\t0.2.0\t1\tu\ts\t" + other + "\n").version.empty());

    const Toolchain have = parseToolchain("compiler\tok\tC:\\VS\r\ndxc\tok\tC:\\dxc.exe\r\n");
    CHECK(have.checked && have.compiler && have.visualStudio == "C:\\VS" && have.dxc && have.dxcPath == "C:\\dxc.exe");
    const Toolchain none = parseToolchain("compiler\tmissing\t\ndxc\tmissing\t\n");
    CHECK(none.checked && !none.compiler && none.visualStudio.empty() && !none.dxc);
    CHECK(!parseToolchain("[MealKit] error\n").checked);
    CHECK(parseToolchain("compiler\tok\tx\ngit\tmissing\t\n").git == false);
    CHECK(parseToolchain("compiler\tok\tx\ngit\tok\t/usr/bin/git\n").git);
    CHECK(parseToolchain("compiler\tok\tx\ngithub\tok\tKingProtea99\n").githubAccount == "KingProtea99");
    CHECK(parseToolchain("compiler\tok\tx\ngithub\tnone\t\n").githubAccount.empty());
    CHECK(parseToolchain("compiler\tok\tx\n").git); // an older script has no git line: don't nag
    CHECK(needsLogin("fatal: Authentication failed for 'https://github.com/a/b.git/'"));
    CHECK(needsLogin("fatal: could not read Username for 'https://github.com': terminal prompts disabled"));
    CHECK(!needsLogin("fatal: unable to access 'https://github.com/a/b.git/': Could not resolve host: github.com"));
    {
        SyncResult r;
        r.state = SyncState::LoginNeeded;
        CHECK(parseSyncResult(formatSyncResult(r)).state == SyncState::LoginNeeded);
        CHECK(syncExitCode(SyncState::LoginNeeded) == 6);
    }
}

void testTemplates(const fs::path& root) {
    const fs::path engine = root / "tpl_engine";
    fs::create_directories(engine / "templates/empty/source/app");
    fs::create_directories(engine / "templates/empty2d/source");
    fs::create_directories(engine / "templates/previews");
    std::ofstream(engine / "templates/empty/source/app/GameSession.cpp") << "x";
    std::ofstream(engine / "templates/previews/arena.png") << "x";
    std::ofstream(engine / "templates/previews/coop.png") << "x";
    // Before samples.lock: arena and empty (no coop, no sample repos), and empty2d where its folder is
    EngineTemplates old = engineTemplates(engine.string());
    CHECK(!old.sampleRepos && old.cards.size() == 3 && old.cards[0].id == "arena" && old.cards[1].id == "empty" && old.cards[2].id == "empty2d");
    CHECK(old.cards[0].tag.empty() && !old.cards[0].preview.empty() && old.cards[1].preview.empty());
    CHECK(!old.modules);
    fs::create_directories(engine / "tools");
    std::ofstream(engine / "tools/new_project.ps1") << "param([string[]]$Modules = @())";
    CHECK(engineTemplates(engine.string()).modules);
    std::ofstream(engine / "samples.lock") << "# c\r\n@format sample-lock 1\r\nsample sandbox https://x/sample-sandbox v0.1.0 abc\r\nsample coop https://x/sample-coop v0.2.0 def\r\n";
    const EngineTemplates now = engineTemplates(engine.string());
    CHECK(now.sampleRepos && now.cards.size() == 4 && now.cards[3].id == "coop" && now.cards[3].sample == "coop");
    CHECK(now.cards[0].sample == "sandbox" && now.cards[0].tag == "v0.1.0" && now.cards[0].commit == "abc" && now.cards[3].tag == "v0.2.0");
    CHECK(now.cards[3].preview.find("coop.png") != std::string::npos && now.cards[1].tag.empty());
    CHECK(now.cards[3].title.empty() && now.cards[3].genre.empty());
    // An engine with templates/templates.txt: the list decides, with texts by language; a sample that isn't locked is left out
    std::ofstream(engine / "templates/templates.txt") << "# c\r\n@format templates 1\r\n\r\ntemplate arena\r\n  sample sandbox\r\n  genre Party\r\n  genre.ko \xED\x8C\x8C\xED\x8B\xB0\r\n"
                                                         "  title Arena versus\r\n  summary Boxes, and: more\r\ntemplate empty\r\n  title Empty\r\n"
                                                         "template racing\r\n  sample racing\r\n  genre Racing\r\ntemplate coop\r\n  sample coop\r\n  title Together\r\n";
    const EngineTemplates listed = engineTemplates(engine.string());
    CHECK(listed.sampleRepos && listed.cards.size() == 3 && listed.cards[0].id == "arena" && listed.cards[1].id == "empty" && listed.cards[2].id == "coop");
    CHECK(listed.cards[0].tag == "v0.1.0" && !listed.cards[0].preview.empty() && listed.cards[1].sample.empty() && listed.cards[2].tag == "v0.2.0");
    CHECK(TemplateCard::in(listed.cards[0].genre, "ko") == "\xED\x8C\x8C\xED\x8B\xB0" && TemplateCard::in(listed.cards[0].genre, "de") == "Party");
    CHECK(TemplateCard::in(listed.cards[0].summary, "") == "Boxes, and: more" && TemplateCard::in(listed.cards[1].genre, "").empty());
}

static void testRepoFolderName() {
    CHECK(repoFolderName("https://github.com/MealKit-Engine/FuseTag.git") == "FuseTag");
    CHECK(repoFolderName("https://github.com/MealKit-Engine/FuseTag/") == "FuseTag");
    CHECK(repoFolderName("git@github.com:MealKit-Engine/Fuse Tag.git") == "Fuse_Tag");
    CHECK(repoFolderName("C:\\Games\\Party") == "Party" && repoFolderName("..").empty() && repoFolderName("").empty());
}

// ---- Sync: real git repositories in the temp folder (skipped when git isn't installed) ----
int runGit(const std::vector<std::string>& args, std::string& output) {
    std::string command;
    for (const std::string& a : args) command += (command.empty() ? "" : " ") + std::string("\"") + a + "\"";
#ifdef _WIN32
    command = "\"" + command + " 2>&1\"";
    FILE* pipe = _popen(command.c_str(), "r");
#else
    command += " 2>&1";
    FILE* pipe = popen(command.c_str(), "r");
#endif
    if (!pipe) return -1;
    output.clear();
    char buffer[512];
    while (size_t n = std::fread(buffer, 1, sizeof(buffer), pipe)) output.append(buffer, n);
#ifdef _WIN32
    return _pclose(pipe);
#else
    const int status = pclose(pipe);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

std::string gitOut(const fs::path& dir, const std::vector<std::string>& args) {
    std::vector<std::string> command = {"git", "-C", str(dir)};
    command.insert(command.end(), args.begin(), args.end());
    std::string out;
    runGit(command, out);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
}

std::string readText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string text(std::istreambuf_iterator<char>(in), {});
    std::erase(text, '\r'); // Git for Windows checks text files out with CRLF (core.autocrlf)
    return text;
}

void testShare(const fs::path& root) {
    CHECK(githubRepoUrl("https://github.com/KingProtea99/FuseTag.git") == "https://github.com/KingProtea99/FuseTag");
    CHECK(githubRepoUrl("git@github.com:a/b.git\n") == "https://github.com/a/b");
    CHECK(githubRepoUrl("/tmp/some/origin.git").empty() && githubRepoUrl("https://gitlab.com/a/b").empty());
    CHECK(branchSlug("Fix the Swamp map!") == "fix-the-swamp-map" && branchSlug("  ").empty());
    ShareResult sample;
    sample.ok = true, sample.branch = "kim/x", sample.url = "https://github.com/a/b/pull/3", sample.opened = true;
    const ShareResult back = parseShare(formatShare(sample));
    CHECK(back.ok && back.branch == "kim/x" && back.opened && back.url == sample.url);
    sample.ok = false, sample.url.clear(), sample.detail = "denied";
    CHECK(!parseShare(formatShare(sample)).ok && parseShare(formatShare(sample)).detail == "denied");
    if (!gitAvailable(runGit)) return;
    const fs::path origin = root / "origin.git", a = root / "A";
    std::string out;
    runGit({"git", "init", "--bare", "--initial-branch=main", str(origin)}, out);
    runGit({"git", "clone", str(origin), str(a)}, out);
    gitOut(a, {"config", "user.name", "Kim Lee"});
    gitOut(a, {"config", "user.email", "k@example.com"});
    gitOut(a, {"checkout", "-b", "main"});
    write(a / "x.txt", "one\n");
    gitOut(a, {"add", "-A"});
    gitOut(a, {"commit", "-m", "seed"});
    gitOut(a, {"push", "-u", "origin", "main"});
    const Runner noGh = [](const std::vector<std::string>& args, std::string& output) {
        if (args[0] == "gh") { // no GitHub here: the link fallback is what runs
            output = "gh: not available in tests";
            return 127;
        }
        return runGit(args, output);
    };
    Share share(str(a), noGh);
    write(a / "x.txt", "two\n");
    const ShareResult r = share.share("Swamp fix");
    CHECK(r.ok && r.branch.rfind("kim-lee/swamp-fix-", 0) == 0);
    CHECK(!r.opened && r.url.empty()); // a local remote isn't GitHub
    CHECK(gitOut(a, {"rev-parse", "--abbrev-ref", "HEAD"}).find(r.branch) != std::string::npos);
    CHECK(gitOut(origin, {"rev-parse", "--verify", "refs/heads/" + r.branch}).size() > 10);   // the branch is on the host
    CHECK(gitOut(origin, {"show", "main:x.txt"}) == "one"); // main there is untouched
    CHECK(gitOut(a, {"status", "--porcelain"}).empty());
    // A second share from the branch pushes to the same branch
    write(a / "x.txt", "three\n");
    const ShareResult again = share.share("");
    CHECK(again.ok && again.branch == r.branch);
    CHECK(gitOut(origin, {"show", r.branch + ":x.txt"}) == "three");
    // Back to main: unsaved work is committed on the branch first
    write(a / "x.txt", "four\n");
    const ShareResult home = share.backToMain();
    CHECK(home.ok && home.branch == "main");
    CHECK(readText(a / "x.txt") == "one\n");
    CHECK(gitOut(a, {"show", r.branch + ":x.txt"}) == "four");
    CHECK(share.backToMain().ok); // already there
}

void testHistory(const fs::path& root) {
    if (!gitAvailable(runGit)) return;
    const fs::path repo = root / "history";
    fs::create_directories(repo);
    gitOut(repo, {"init", "--initial-branch=main"});
    gitOut(repo, {"config", "user.name", "Tester"});
    gitOut(repo, {"config", "user.email", "t@example.com"});
    write(repo / "a.txt", "one\n");
    write(repo / "dir/b.txt", "bee\n");
    gitOut(repo, {"add", "-A"});
    gitOut(repo, {"commit", "-m", "first\tstep"});
    write(repo / "a.txt", "two\n");
    write(repo / "c.txt", "new file\n");
    fs::remove(repo / "dir/b.txt");
    gitOut(repo, {"add", "-A"});
    gitOut(repo, {"commit", "-m", "second"});
    History history(str(repo), runGit);
    std::vector<HistoryEntry> entries;
    std::string error;
    CHECK(history.list(10, "", entries, error));
    CHECK(entries.size() == 2 && entries[0].subject == "second" && entries[1].subject == "first\tstep");
    CHECK(entries[1].author == "Tester" && entries[1].date.size() == 16);
    CHECK(parseHistoryLines(formatHistory(entries)).size() == 2 && parseHistoryLines(formatHistory(entries))[1].subject == "first\tstep");
    CHECK(history.list(10, "c.txt", entries, error) && entries.size() == 1);
    history.list(10, "", entries, error);
    std::vector<HistoryChange> files;
    CHECK(history.changes(entries[0].hash, files, error));
    CHECK(files.size() == 3);
    const std::vector<HistoryChange> again = parseChangeLines(formatChanges(files));
    CHECK(again.size() == 3 && again[0].path == files[0].path);
    CHECK(!history.changes("zzzz;rm", files, error)); // not a hash: never reaches git
    // An unsaved change is kept, then the whole project goes back to the first step
    write(repo / "a.txt", "unsaved\n");
    CHECK(history.restore(entries[1].hash, "", error));
    CHECK(readText(repo / "a.txt") == "one\n");
    CHECK(readText(repo / "dir/b.txt") == "bee\n");
    CHECK(!fs::exists(repo / "c.txt")); // made after that step
    CHECK(gitOut(repo, {"status", "--porcelain"}).empty());
    history.list(10, "", entries, error);
    CHECK(entries.size() == 4 && entries[1].subject == "Before going back to " + entries[3].hash);
    // Going back again to the "unsaved" entry brings the unsaved text back: nothing was lost
    CHECK(history.restore(entries[1].hash, "", error));
    CHECK(readText(repo / "a.txt") == "unsaved\n");
    // One file only
    history.list(10, "", entries, error);
    CHECK(history.restore(entries[entries.size() - 1].hash, "a.txt", error));
    CHECK(readText(repo / "a.txt") == "one\n" && fs::exists(repo / "c.txt") == true);
    CHECK(!history.restore(entries[entries.size() - 1].hash, "a.txt", error) && !error.empty()); // already like that
}

void testSync(const fs::path& root) {
    if (!gitAvailable(runGit)) {
        std::printf("  (git isn't installed: Sync tests skipped)\n");
        return;
    }
    const fs::path origin = root / "origin.git", a = root / "A", b = root / "B";
    std::string out;
    runGit({"git", "init", "--bare", "--initial-branch=main", str(origin)}, out);
    runGit({"git", "clone", str(origin), str(a)}, out);
    for (const fs::path& dir : {a}) {
        gitOut(dir, {"config", "user.name", "Tester"});
        gitOut(dir, {"config", "user.email", "t@example.com"});
        gitOut(dir, {"checkout", "-b", "main"});
    }
    write(a / "mealkit.project", "@format project 1\nname G\nengineVersion 0.9.48\n");
    write(a / "data/a.txt", "one\n");
    write(a / "code.txt", "good\n");
    gitOut(a, {"add", "-A"});
    gitOut(a, {"commit", "-m", "seed"});
    gitOut(a, {"push", "-u", "origin", "main"});
    runGit({"git", "clone", str(origin), str(b)}, out);
    gitOut(b, {"config", "user.name", "Tester B"});
    gitOut(b, {"config", "user.email", "b@example.com"});

    int builds = 0;
    std::vector<std::string> engines;
    // The "game code" is code.txt: a build fails while it says bad
    auto hooksFor = [&](const fs::path& dir) {
        SyncHooks hooks;
        hooks.ensureEngine = [&](const std::string& version, std::string&) {
            engines.push_back(version);
            return true;
        };
        hooks.build = [&builds, dir](std::string& log) {
            ++builds;
            if (readText(dir / "code.txt").find("bad") != std::string::npos) {
                log = "error: code.txt is bad\n";
                return false;
            }
            return true;
        };
        return hooks;
    };
    auto sync = [&](const fs::path& dir) { return Sync(str(dir), runGit, hooksFor(dir)); };

    // 1. A changes data and syncs: committed, built, pushed
    write(a / "data/a.txt", "A1\n");
    SyncResult r = sync(a).start();
    CHECK(r.state == SyncState::Done && r.sent == 1 && r.received == 0);
    CHECK(builds == 1 && engines.size() == 1 && engines[0] == "0.9.48");
    CHECK(gitOut(origin, {"rev-parse", "main"}) == gitOut(a, {"rev-parse", "HEAD"}));

    // 2. B has nothing of its own and receives it
    r = sync(b).start();
    CHECK(r.state == SyncState::Done && r.received == 1 && r.sent == 0);
    CHECK(readText(b / "data/a.txt") == "A1\n");

    // 3. Both change a.txt: A goes first, B gets the file list and keeps its own
    write(a / "data/a.txt", "from A\n");
    CHECK(sync(a).start().state == SyncState::Done);
    write(b / "data/a.txt", "from B\n");
    write(b / "data/only_b.txt", "b\n");
    Sync syncB = sync(b);
    r = syncB.start();
    CHECK(r.state == SyncState::Conflicts && r.conflicts.size() == 1 && r.conflicts[0] == "data/a.txt");
    r = syncB.resolve({});
    CHECK(r.state == SyncState::Conflicts); // no choice yet: the merge stays open
    // The window was closed on the conflicts and the sync is started again: the same conflicts, not their markers committed as my work
    r = sync(b).start();
    CHECK(r.state == SyncState::Conflicts && r.conflicts.size() == 1 && r.conflicts[0] == "data/a.txt");
    CHECK(readText(b / "data/a.txt").find("<<<<<<<") != std::string::npos);
    r = syncB.resolve({{"data/a.txt", true}});
    CHECK(r.state == SyncState::Done && r.sent >= 1);
    CHECK(readText(b / "data/a.txt") == "from B\n" && readText(b / "data/only_b.txt") == "b\n");
    CHECK(gitOut(origin, {"rev-parse", "main"}) == gitOut(b, {"rev-parse", "HEAD"}));

    // 4. The same again, taking the received file
    CHECK(sync(a).start().state == SyncState::Done);
    write(a / "data/a.txt", "A again\n");
    CHECK(sync(a).start().state == SyncState::Done);
    write(b / "data/a.txt", "B again\n");
    Sync syncB2 = sync(b);
    CHECK(syncB2.start().state == SyncState::Conflicts);
    r = sync(b).resolve({{"data/a.txt", false}}); // a new object: what another process does
    CHECK(r.state == SyncState::Done && readText(b / "data/a.txt") == "A again\n");

    // 5. Received code that doesn't build: back to my last commit, my data stays, nothing is pushed
    CHECK(sync(a).start().state == SyncState::Done);
    write(a / "code.txt", "bad\n");
    CHECK(sync(a).start().state == SyncState::BuildFailed); // A's own new code doesn't build either: nothing pushed
    const std::string remoteBefore = gitOut(origin, {"rev-parse", "main"});
    gitOut(a, {"reset", "--hard", "origin/main"});
    write(a / "code.txt", "good2\n");
    CHECK(sync(a).start().state == SyncState::Done);
    write(a / "code.txt", "bad\n");
    gitOut(a, {"add", "-A"});
    gitOut(a, {"commit", "-m", "code that breaks"});
    gitOut(a, {"push", "origin", "main"}); // pushed by a programmer who didn't build
    write(b / "data/mine.txt", "mine\n");
    const int buildsBefore = builds;
    r = sync(b).start();
    CHECK(r.state == SyncState::BuildFailed && r.received >= 1);
    CHECK(r.log.find("code.txt is bad") != std::string::npos);
    CHECK(readText(b / "data/mine.txt") == "mine\n");          // my change survived the way back
    CHECK(readText(b / "code.txt").find("bad") == std::string::npos);
    CHECK(builds == buildsBefore + 2);                         // the failed build and the one that restores the binaries
    CHECK(gitOut(origin, {"rev-parse", "main"}) != gitOut(b, {"rev-parse", "HEAD"})); // not pushed
    (void)remoteBefore;

    // 6. Stopped while the received code is built: this PC keeps the version that works, and the next sync goes on with the merge as it was resolved
    gitOut(a, {"reset", "--hard", "origin/main"});
    write(a / "code.txt", "good3\n");
    write(a / "data/a.txt", "stop A\n");
    CHECK(sync(a).start().state == SyncState::Done);
    write(b / "data/a.txt", "stop B\n");
    CHECK(sync(b).start().state == SyncState::Conflicts);
    bool asked = false;
    SyncHooks stopping = hooksFor(b);
    stopping.stopped = [&] { return asked; };
    stopping.build = [&](std::string&) {
        asked = true;
        return false;
    };
    r = Sync(str(b), runGit, stopping).resolve({{"data/a.txt", true}});
    CHECK(r.state == SyncState::Stopped && parseSyncResult(formatSyncResult(r)).state == SyncState::Stopped && syncExitCode(r.state) == 7);
    CHECK(readText(b / "code.txt") != "good3\n" && readText(b / "data/a.txt") == "stop B\n" && gitOut(b, {"status", "--porcelain"}).empty());
    r = sync(b).start();
    CHECK(r.state == SyncState::Done && readText(b / "data/a.txt") == "stop B\n" && readText(b / "code.txt") == "good3\n"); // not asked again
    CHECK(gitOut(b, {"for-each-ref", "refs/mealkit"}).empty());

    // Stopped the same way, but I went on working: my new change is merged too
    CHECK(sync(a).start().state == SyncState::Done);
    write(a / "data/c.txt", "c\n");
    CHECK(sync(a).start().state == SyncState::Done);
    asked = false;
    CHECK(Sync(str(b), runGit, stopping).start().state == SyncState::Stopped && !fs::exists(b / "data/c.txt"));
    write(b / "data/later.txt", "later\n");
    r = sync(b).start();
    CHECK(r.state == SyncState::Done && fs::exists(b / "data/c.txt") && readText(b / "data/later.txt") == "later\n");

    // Stopped while git fetches: my change is committed, nothing else happened
    write(b / "data/early.txt", "e\n");
    SyncHooks early = hooksFor(b);
    asked = false;
    early.stopped = [&] { return asked; };
    early.runLong = [&](const std::vector<std::string>&, std::string&) {
        asked = true;
        return 130;
    };
    CHECK(Sync(str(b), runGit, early).start().state == SyncState::Stopped && gitOut(b, {"status", "--porcelain"}).empty());

    // 7. No connection: my changes are committed here and the sync says so
    gitOut(b, {"remote", "set-url", "origin", str(root / "missing.git")});
    write(b / "data/offline.txt", "o\n");
    r = sync(b).start();
    CHECK(r.state == SyncState::Offline);
    CHECK(gitOut(b, {"status", "--porcelain"}).empty() && gitOut(b, {"log", "-1", "--format=%s"}).find("Sync") == 0);
}

// ---- What git prints while it works ----
void testGitProgress() {
    mkkit::JobProgress p;
    CHECK(readGitProgress("Receiving objects:  45% (450/1000), 12.50 MiB | 1.20 MiB/s", p));
    CHECK(p.what == "Receiving" && p.fraction > 0.44f && p.fraction < 0.46f && p.done == 13107200u);
    CHECK(readGitProgress("Downloading LFS objects:  50% (1/2), 3.5 MB | 1.2 MB/s", p) && p.done == 3500000u && p.what == "Receiving big files");
    CHECK(readGitProgress("Receiving objects: 100% (3/3), 262 bytes | 262.00 KiB/s, done.", p) && p.done == 262u);
    CHECK(readGitProgress("Updating files:  10% (1/10)", p) && p.done == 0u && p.what == "Writing files");
    CHECK(!readGitProgress("remote: Counting objects: 100% (3/3), done.", p) && !readGitProgress("Receiving objects: some", p) && !readGitProgress("", p));
}

// ---- Get Game: stopped after each step and asked again ----
void testGet(const fs::path& root) {
    std::string out;
    if (!gitAvailable(runGit)) return;
    const bool lfs = runGit({"git", "lfs", "version"}, out) == 0;
    const fs::path origin = root / "origin.git", seed = root / "seed";
    runGit({"git", "init", "--bare", "--initial-branch=main", str(origin)}, out);
    runGit({"git", "clone", str(origin), str(seed)}, out);
    gitOut(seed, {"config", "user.name", "Tester"});
    gitOut(seed, {"config", "user.email", "t@example.com"});
    gitOut(seed, {"checkout", "-b", "main"});
    write(seed / "mealkit.project", "@format project 1\nname G\n");
    if (lfs) {
        gitOut(seed, {"lfs", "install", "--local"});
        write(seed / ".gitattributes", "*.big filter=lfs diff=lfs merge=lfs -text\n");
        write(seed / "data/a.big", "a big file\n");
    }
    gitOut(seed, {"add", "-A"});
    gitOut(seed, {"commit", "-m", "one"});
    write(seed / "data/b.txt", "b\n");
    gitOut(seed, {"add", "-A"});
    gitOut(seed, {"commit", "-m", "two"});
    gitOut(seed, {"tag", "v1"});
    gitOut(seed, {"push", "origin", "main", "v1"});
    const std::string path = origin.generic_string();
    const std::string address = (path[0] == '/' ? "file://" : "file:///") + path;

    // Long steps: ls-remote, fetch, (lfs pull), fetch. stopAt n: the n-th is ended by a stop
    int steps = 0, stopAt = 0;
    bool asked = false;
    GetHooks hooks;
    hooks.run = runGit;
    hooks.runLong = [&](const std::vector<std::string>& args, std::string& output) {
        if (++steps == stopAt) {
            asked = true;
            return 130;
        }
        return runGit(args, output);
    };
    hooks.stopped = [&] { return asked; };
    const auto get = [&](const fs::path& to, int stop) {
        steps = 0;
        stopAt = stop;
        asked = false;
        return getGame(address, str(to), hooks).state;
    };

    const fs::path game = root / "game";
    CHECK(get(game, 1) == GetState::Stopped && !fs::exists(game)); // nothing came in yet: no folder left behind
    CHECK(get(game, 2) == GetState::Stopped && !fs::exists(game));
    const int last = lfs ? 4 : 3;
    CHECK(get(game, 3) == GetState::Stopped && fs::exists(game / "data/b.txt") && unfinishedGet(str(game)) == address);
    CHECK(getGame("https://example.com/other.git", str(game), hooks).state == GetState::Failed); // another game's folder
    if (lfs) {
        CHECK(readText(game / "data/a.big").rfind("version https://git-lfs", 0) == 0); // still the pointer
        CHECK(get(game, 2) == GetState::Stopped && readText(game / "data/a.big") == "a big file\n"); // the first steps aren't done again
    }
    CHECK(gitOut(game, {"rev-parse", "--is-shallow-repository"}).find("true") == 0);
    write(game / ".git/shallow.lock", ""); // what git leaves on Windows when it is ended
    CHECK(get(game, 0) == GetState::Done && steps <= 2 && last >= 3);
    CHECK(gitOut(game, {"rev-parse", "--is-shallow-repository"}).find("false") == 0 && gitOut(game, {"rev-list", "--count", "HEAD"}).find("2") == 0);
    CHECK(gitOut(game, {"tag"}).find("v1") == 0 && gitOut(game, {"status", "--porcelain", "--branch"}).find("## main...origin/main") == 0);
    CHECK(gitOut(game, {"status", "--porcelain"}).empty());
    CHECK(get(game, 0) == GetState::Done && steps == 0); // only the engine was missing
    finishGet(str(game));
    CHECK(unfinishedGet(str(game)).empty() && get(game, 0) == GetState::Failed); // an ordinary folder now: never written over

    // A wrong address leaves nothing, and a folder that was there (empty) stays
    const fs::path empty = root / "empty";
    fs::create_directories(empty);
    CHECK(getGame("file://" + str(root / "missing.git"), str(empty), hooks).state == GetState::Failed && fs::exists(empty) && fs::is_empty(empty));
    CHECK(getGame("--upload-pack=x", str(root / "x"), hooks).state == GetState::Failed && !fs::exists(root / "x"));
}

// ---- The engine list and dropped folders ----
void testEngineList(const fs::path& root) {
    const fs::path user = root / "user", used = root / "0.9.2", spare = root / "0.9.5", game = root / "game";
    for (const auto& [dir, v] : {std::pair{used, "0.9.2"}, std::pair{spare, "0.9.5"}}) {
        write(dir / "VERSION", std::string(v) + "\n");
        write(dir / "tools" / "new_project.ps1", "#\n");
    }
    write(game / "mealkit.project", "@format project 1\nname Game\nengine " + str(used) + "\nengineVersion 0.9.2\n");
    write(user / "recent_projects.txt", str(game) + "\n");
    write(user / "engines.txt", str(used) + "\n" + str(spare) + "\n");
    setUserDirectory(user);
    Catalog catalog;
    catalog.load();
    CHECK(catalog.engines().size() == 2);
    for (const Engine& e : catalog.engines()) CHECK(catalog.projectsUsing(e).size() == (e.version == "0.9.2" ? 1u : 0u));
    catalog.removeEngine(str(spare));
    catalog.load();
    CHECK(catalog.engines().size() == 1 && catalog.engines()[0].version == "0.9.2" && fs::exists(spare / "VERSION"));
    CHECK(droppedProject(str(game / "mealkit.project")) == str(game) && droppedProject(str(game)) == str(game));
}

void testLfs() {
    const std::vector<LfsLock> parsed = parseLfsLocks("O art/a.blend\talice\tID:1\n  assets/b.glb\tbob\tID:2\nwarning: something\n");
    CHECK(parsed.size() == 2);
    CHECK(parsed[0].mine && parsed[0].path == "art/a.blend" && parsed[0].owner == "alice");
    CHECK(!parsed[1].mine && parsed[1].path == "assets/b.glb" && parsed[1].owner == "bob");
    CHECK(parsed[0].path == parseLockLines(formatLocks(parsed))[0].path && parseLockLines(formatLocks(parsed))[1].owner == "bob");
    CHECK(lfsQuota("batch response: This repository is over its data quota. Account responsible for LFS bandwidth should purchase more data packs"));
    CHECK(!lfsQuota("fatal: unable to access: Could not resolve host"));
    CHECK(needsLogin("batch response: Authorization error: https://github.com/a/b.git/info/lfs/objects/batch"));
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "mkmanager_lfs_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    CHECK(!repoUsesLfs(dir.string()));
    std::ofstream(dir / ".gitattributes") << "# *.png filter=lfs diff=lfs merge=lfs -text\n*.txt text\n";
    CHECK(!repoUsesLfs(dir.string())); // a commented-out rule is not a rule
    std::ofstream(dir / ".gitattributes", std::ios::app) << "*.blend filter=lfs diff=lfs merge=lfs -text\n";
    CHECK(repoUsesLfs(dir.string()));
    std::filesystem::remove_all(dir);
}

void testDesktopEntries(const fs::path& root) {
#if defined(__linux__)
    const fs::path userDir = root / "user";
    const fs::path mgrDir = root / "manager";
    const fs::path mgrExe = mgrDir / "MkManager";
    const fs::path engDir = root / "engine";
    const fs::path editorExe = engDir / "build/linux/Editor/bin/MkEditor";
    const fs::path toolDir = userDir / "tools/MkAudio";
    const fs::path appsDir = root / "applications";
    write(mgrExe, "");
    write(mgrDir / "MkManager.png", "png");
    write(engDir / "VERSION", "0.9.0\n");
    write(engDir / "tools/new_project.ps1", "");
    write(engDir / "editor/res/MkEditor.png", "png");
    write(editorExe, "");
    write(toolDir / "mealkit-tool.txt", "@format tool 1\nname MkAudio\nversion 0.1.0\nexe MkAudio\nprotocol 1\nsummary Audio tool\n");
    write(toolDir / "MkAudio", "");
    write(toolDir / "MkAudio.png", "png");
    const fs::path oldToolDir = userDir / "tools/MkUI";
    write(oldToolDir / "mealkit-tool.txt", "@format tool 1\nname MkUI\nversion 0.1.0\nexe MkUI\nprotocol 1\n");
    write(oldToolDir / "MkUI", ""); // older tool release without MkUI.png beside the exe

    setenv("MEALKIT_USER_DIR", str(userDir).c_str(), 1);
    Catalog c;
    c.load(str(engDir));
    CHECK(syncLinuxDesktopEntries(c, str(mgrExe), str(appsDir)));
    CHECK(!syncLinuxDesktopEntries(c, str(mgrExe), str(appsDir))); // second call is a no-op when unchanged

    const std::string mgrDesktop = readText(appsDir / "mealkit-mkmanager.desktop");
    CHECK(mgrDesktop.find("StartupWMClass=MkManager") != std::string::npos);
    CHECK(mgrDesktop.find("Icon=" + str(mgrDir / "MkManager.png")) != std::string::npos);

    const std::string edDesktop = readText(appsDir / "mealkit-mkeditor.desktop");
    CHECK(edDesktop.find("StartupWMClass=MkEditor") != std::string::npos);
    CHECK(edDesktop.find("Icon=" + str(engDir / "editor/res/MkEditor.png")) != std::string::npos);

    const std::string toolDesktop = readText(appsDir / "mealkit-mkaudio.desktop");
    CHECK(toolDesktop.find("StartupWMClass=MkAudio") != std::string::npos);
    CHECK(toolDesktop.find("NoDisplay=true") == std::string::npos);
    CHECK(toolDesktop.find("Icon=" + str(toolDir / "MkAudio.png")) != std::string::npos);

    const std::string fallbackDesktop = readText(appsDir / "mealkit-mkui.desktop");
    CHECK(fallbackDesktop.find("StartupWMClass=MkUI") != std::string::npos);
    CHECK(fallbackDesktop.find("Icon=" + str(userDir / "icons/MkUI.png")) != std::string::npos);
    CHECK(fs::exists(userDir / "icons/MkUI.png"));

    // Preserves an existing valid editor.sh entry
    const std::string customEditor = "[Desktop Entry]\nExec=\"" + str(engDir / "editor.sh") + "\"\nPath=" + str(engDir) + "\n";
    write(appsDir / "mealkit-mkeditor.desktop", customEditor);
    CHECK(!syncLinuxDesktopEntries(c, str(mgrExe), str(appsDir)));
    CHECK(readText(appsDir / "mealkit-mkeditor.desktop") == customEditor);
#else
    (void)root;
#endif
}

void testSelfUpdate(const fs::path& root) {
    fs::create_directories(root / ".update");
    CHECK(stagedUpdate(root.string()).version.empty()); // cut short: no ready.txt
    std::ofstream(root / ".update" / "ready.txt", std::ios::binary) << "version 0.14.0\npreview 1\n";
    const StagedUpdate staged = stagedUpdate(root.string());
    CHECK(staged.version == "0.14.0" && staged.preview);

    UpdateChoice choice;
    CHECK(!shouldApply(staged, "0.13.0", choice)); // a preview nobody asked for
    choice.previews = true;
    CHECK(shouldApply(staged, "0.13.0", choice) && shouldApply(staged, "0.9.0", choice));
    CHECK(!shouldApply(staged, "0.14.0", choice) && !shouldApply(staged, "0.15.0", choice) && !shouldApply({}, "0.13.0", choice));
    CHECK(shouldStage("0.14.1", staged, "0.13.0", choice) && !shouldStage("0.14.0", staged, "0.13.0", choice)); // the second is there already
    CHECK(!shouldStage("0.13.0", {}, "0.13.0", choice) && !shouldStage("", {}, "0.13.0", choice));
    choice.failed = "0.14.0";
    CHECK(!shouldApply(staged, "0.13.0", choice) && !shouldStage("0.14.0", {}, "0.13.0", choice) && shouldStage("0.14.1", {}, "0.13.0", choice));
    choice = {false, true, {}};
    CHECK(!shouldApply(staged, "0.13.0", choice) && !shouldStage("0.14.0", {}, "0.13.0", choice));
}

// A failed script has to be seen as failed
void testRunProcess() {
#ifdef _WIN32
    const std::vector<std::string> shell = {"cmd.exe", "/c"};
#else
    const std::vector<std::string> shell = {"sh", "-c"};
#endif
    const auto run = [&](const char* command, std::string& output) { return runProcess({shell[0], shell[1], command}, output); };
    std::string output;
    CHECK(run("echo hello", output) == 0 && output.find("hello") != std::string::npos);
    CHECK(run("exit 3", output) == 3);
    CHECK(runProcess({"no-such-program-here"}, output) != 0 && output.find("Cannot start") != std::string::npos);
}

void testReleaseChannels(const fs::path& root) {
    const std::string p = kPlatform;
    const std::string list = "manager\t0.12.0\t1\thttps://x/a.zip\tab\t" + p + "\t\t\n"
                             "manager\t0.13.0\t1\thttps://x/b.zip\tab\t" + p + "\thttps://x/v0.9.72/release-notes.md\tpreview\n"
                             "tool\tMkUI\t0.30.0\t1\thttps://x/c.zip\tab\t1\t0.9\tScreens\tui\t" + p + "\thttps://x/n.md\tpreview\n"
                             "engine\t0.9.72\t1\thttps://x/d.zip\tab\t" + p + "\thttps://x/n.md\tpreview\n"
                             "engine\t0.9.9\t1\thttps://x/e.zip\tab\t" + p + "\nengine\t0.10.1\t1\thttps://x/f.zip\tab\t" + p + "\n"
                             "engine\t0.9.70\t1\thttps://x/g.zip\tab\t" + p + "\n";
    CHECK(parseManagerRelease(list).version == "0.12.0");
    CHECK(parseManagerRelease(list, true).version == "0.13.0" && parseManagerRelease(list, true).preview);
    CHECK(parseManagerRelease(list, true).notes == "https://x/v0.9.72/release-notes.md");
    const std::vector<ToolRelease> tools = parseToolReleases(list);
    CHECK(tools.size() == 1 && tools[0].preview && tools[0].notes == "https://x/n.md" && tools[0].icon == "ui");
    const std::vector<Release> engines = parseReleaseList(list);
    CHECK(engines.size() == 4 && engines[0].preview && !engines[1].preview && engines[1].notes.empty());
    const auto groups = releasesByMinor(engines);
    CHECK(groups.size() == 2 && groups[0].size() == 1 && groups[0][0]->version == "0.10.1");
    CHECK(groups.size() == 2 && groups[1].size() == 3 && groups[1][0]->version == "0.9.72" && groups[1][2]->version == "0.9.9");

    CHECK(previousToolVersion("MkUI", str(root)).empty());
    write(root / ".previous/MkUI/mealkit-tool.txt", "@format tool 1\nname MkUI\nversion 0.28.0\n");
    CHECK(previousToolVersion("MkUI", str(root)) == "0.28.0");
    Engine e;
    e.directory = str(root / "0.9.9");
    CHECK(!installedByManager(e));
    write(root / "0.9.9/INSTALLED", "");
    CHECK(installedByManager(e));

    const Toolchain t = parseToolchain("compiler\tok\tclang++\npackages\tok\tapt-get install -y clang\nweb\tmissing\tEmscripten\nandroid\tok\t\n");
    CHECK(t.installCommand == "apt-get install -y clang" && t.web.checked && !t.web.ready() && t.web.missing == "Emscripten" && t.android.ready() && !t.windows.checked);
}

void testNotes() {
    const std::vector<NoteLine> n = parseNotes("# MealKit 0.9.72\r\n\r\n\r\n## Faster `builds`\n- **Export** is at [the manual](https://x/y) (new)\n  - inner 2 * 3\nplain\n#hash\n");
    using Kind = NoteLine::Kind;
    CHECK(n.size() == 7);
    if (n.size() != 7) return;
    CHECK(n[0].kind == Kind::Title && n[0].text == "MealKit 0.9.72");
    CHECK(n[1].kind == Kind::Space && n[2].kind == Kind::Heading && n[2].text == "Faster builds");
    CHECK(n[3].kind == Kind::Bullet && n[3].text == "Export is at the manual (new)" && n[3].indent == 0);
    CHECK(n[4].kind == Kind::Bullet && n[4].text == "inner 2 * 3" && n[4].indent == 1);
    CHECK(n[5].kind == Kind::Text && n[6].text == "#hash");
    const std::string file = notesFile("https://x/download/v0.9.72/release-notes.md?a=1");
    CHECK(file.find("v0.9.72-release-notes.md-a-1") != std::string::npos);
    CHECK(notesFile("nothing").empty() && notesFile("https://x/").empty());
    CHECK(notesFile("https://x/../../y").find("..-y") != std::string::npos); // never out of its folder
}

void testRecords(const fs::path& root) {
    CHECK((parseTags(" 2D, prototype ,,2d, a\tb") == std::vector<std::string>{"2D", "prototype", "ab"}));
    CHECK(parseTags("1,2,3,4,5,6,7,8,9,10").size() == ProjectRecords::kMostTags);
    CHECK(parseTags("\xEA\xB0\x80\xEA\xB0\x80\xEA\xB0\x80\xEA\xB0\x80\xEA\xB0\x80\xEA\xB0\x80\xEA\xB0\x80\xEA\xB0\x80\xEA\xB0\x80")[0].size() == 24); // whole characters
    CHECK(joinTags({"a", "b"}) == "a, b" && joinTags({}).empty());
    fs::create_directories(root);
    const std::string file = str(root / "projects.txt"), one = str(root / "One"), two = str(root / "Two");
    ProjectRecords a(file), b(file);
    CHECK(a.setTags(one, {"2D"}) && b.setOpened(one, 1000) && b.setTags(two, {"old", "2D"})); // the second window keeps what the first wrote
    a.load();
    CHECK(a.find(one) && a.find(one)->opened == 1000 && a.find(one)->tags == std::vector<std::string>{"2D"});
    CHECK((a.allTags() == std::vector<std::string>{"2D", "old"}));
    CHECK(a.moved(one, str(root / "Three")) && !a.find(one) && a.find(str(root / "Three"))->opened == 1000);
    CHECK(a.setTags(two, {}) && (b.load(), !b.find(two))); // nothing left to say about it
    CHECK(lastLive(one) == 0);
    fs::create_directories(root / "One/build/live");
    CHECK(std::llabs(lastLive(one) - static_cast<long long>(std::time(nullptr))) < 60);
}

void testGitState(const fs::path& root) {
    const GitState s = parseGitState("# branch.oid abc\n# branch.head main\n# branch.upstream origin/main\n# branch.ab +2 -1\n1 .M N... 100644 100644 100644 a a x.txt\n"
                                     "2 R. N... 100644 100644 100644 a a R100 y\tz\n? new.txt\nu UU N... 1 1 1 1 a a a c.txt\n! ignored\n");
    CHECK(s.known && s.upstream && s.ahead == 2 && s.changed == 4 && !s.quiet() && s.branch == "main");
    CHECK(parseGitState("# branch.oid abc\n# branch.head (detached)\n").branch.empty());
    CHECK(!parseGitState("fatal: not a git repository\n").known);
    // On a real repository, read by the thread
    fs::create_directories(root);
    std::string output;
    if (runProcess({"git", "-C", str(root), "init", "-q"}, output) != 0) return;
    write(root / "a.txt", "a");
    GitWatch watch([](const std::vector<std::string>& args, std::string& out) { return runProcess(args, out); }, {});
    watch.read({str(root), str(root / "none")});
    for (int i = 0; i < 200 && !watch.state(str(root)).known; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK(watch.state(str(root)).changed == 1 && !watch.state(str(root)).upstream);
    CHECK(!watch.state(str(root / "none")).known);
}

void testDiskUse(const fs::path& root) {
    const fs::path game = root / "Game";
    write(game / "mealkit.project", std::string(10, 'x'));
    write(game / "assets/a.png", std::string(100, 'x'));
    write(game / "assets/build/keep.txt", std::string(1, 'x')); // only the top build folder is left out
    write(game / "build/linux/Editor/x.o", std::string(1000, 'x'));
    write(game / "build/Release/CMakeCache.txt", std::string(200, 'x'));
    write(game / "build/live/editor.txt", std::string(3, 'x'));
    write(game / "build/qa/report.txt", std::string(4, 'x'));
    write(game / "export/linux/Game/Game", std::string(5000, 'x'));
    write(game / ".git/objects/1", std::string(30, 'x'));
    std::atomic<bool> stop{false};
    DiskUse use = measureProject(str(game), stop);
    CHECK(use.total == 6348 && use.build == 1207 && use.exported == 5000 && use.git == 30 && use.clearable == 1200);

    std::uint64_t done = 0, total = 0;
    std::string error;
    const auto progress = [&](std::uint64_t d, std::uint64_t t) { done = d, total = t; };
    CHECK(copyProject(str(game), str(root / "Copy"), [] { return false; }, progress, error));
    CHECK(done == 111 && total == 111 && fs::exists(root / "Copy/assets/build/keep.txt"));
    CHECK(!fs::exists(root / "Copy/build") && !fs::exists(root / "Copy/export") && !fs::exists(root / "Copy/.git"));
    CHECK(!copyProject(str(game), str(root / "Copy"), [] { return false; }, progress, error) && fs::exists(root / "Copy/mealkit.project"));
    error.clear();
    CHECK(copyProject(str(game), str(game / "Inside"), [] { return false; }, progress, error) && !fs::exists(game / "Inside/Inside"));
    error.clear();
    CHECK(!copyProject(str(game), str(root / "Stopped"), [] { return true; }, progress, error) && error == "stopped" && !fs::exists(root / "Stopped"));

    CHECK(clearBuildFolders(str(game), error));
    CHECK(!fs::exists(game / "build/linux") && !fs::exists(game / "build/Release") && fs::exists(game / "build/live/editor.txt") && fs::exists(game / "build/qa/report.txt"));
    CHECK(fs::exists(game / "export/linux/Game/Game") && buildFolders(str(game)).empty());
}

void testExports(const fs::path& root) {
    write(root / "profiles/steam.profile", "@format profile 1\nlabel Steam demo\nconfig = Export\noutput export/demo\n");
    write(root / "profiles/win.profile", "config Export\nplatform windows\n");
    write(root / "profiles/broken.profile", "label Nothing\n");
    const std::vector<BuildTarget> t = buildTargets(str(root), "linux");
    CHECK(t.size() == 7);
    if (t.size() == 7) {
        CHECK(t[0].config == "profile:steam" && t[0].label == "Steam demo" && t[0].blocked.empty() && t[0].platform == "linux");
        CHECK(t[1].config == "profile:win" && t[1].label == "win" && t[1].blocked == "windows");
        CHECK(t[2].config == "Export" && t[3].config == "WindowsExport" && t[3].platform == "windows" && t[5].platform == "android" && t[6].config == "Editor");
    }
    CHECK(buildTargets(str(root / "none"), "windows").size() == 2);

    mkkit::JobProgress p;
    CHECK(readBuildProgress("[85/340] Building CXX object a.o", p) && p.fraction == 0.25f && !p.what.empty());
    CHECK(!readBuildProgress("[MealKit] Export OK: /x", p) && !readBuildProgress("[1/0] x", p) && !readBuildProgress("", p));
    CHECK(exportedFolder("[MealKit] Export OK: /a\nx\n[MealKit] Export OK: /b c/linux\r\n") == "/b c/linux" && exportedFolder("nothing").empty());

    const std::vector<UpgradeChange> c = parseUpgradePreview("Upgrading 'G' (/g): engine 0.9.1 -> 0.9.2  [dry run]\n  same      a.txt\n  updated   CMakeLists.txt\r\n"
                                                             "  modified  build.ps1  (kept; new template in build.ps1.new, 3 line(s) differ. -Force to replace)\nDone: 1 change(s)\n");
    CHECK(c.size() == 2 && c[0].what == "updated" && c[0].file == "CMakeLists.txt" && c[1].what == "modified" && c[1].file == "build.ps1");
}

void testSupport(const fs::path& root) {
    CHECK(withoutProxyCredentials("http://me:secret@proxy:8080") == "http://proxy:8080");
    CHECK(withoutProxyCredentials("me:secret@proxy:8080") == "proxy:8080");
    CHECK(withoutProxyCredentials("http://proxy:8080") == "http://proxy:8080");

    const SettingsRoots from{(root / "support/a").string(), (root / "support/a").string()};
    const SettingsRoots to{(root / "support/b").string(), (root / "support/b").string()};
    write(root / "support/a/editor_settings.txt", "theme light\n");
    write(root / "support/a/manager_settings.txt", "proxy http://me:secret@proxy:8080\nnewProjectPath /home/me/games\npreviewReleases on\n");
    write(root / "support/a/MkFx/shortcuts.txt", "Save = Ctrl+S\n");
    write(root / "support/a/MkFx/layouts/Wide.ini", "[Window]\n");
    write(root / "support/a/recent_projects.txt", "/home/me/games/One\n");
    write(root / "support/a/MkFx/crash/2026-01-01_10-00.zip", "zip");
    write(root / "support/b/manager_settings.txt", "newProjectPath /other\nproxy http://you:pw@proxy:8080\n");

    const std::string file = (root / "support/settings.mealkit-settings").string();
    std::string problem;
    CHECK(exportSettings(from, file, problem));
    std::string text;
    mkcontract::readFile(file, text);
    CHECK(text.find("secret") == std::string::npos && text.find("/home/me/games") == std::string::npos);
    CHECK(importSettings(to, file, problem) == 4);
    mkcontract::readFile((root / "support/b/manager_settings.txt").string(), text);
    CHECK(text.find("newProjectPath /other") != std::string::npos);
    CHECK(text.find("proxy http://you:pw@proxy:8080") != std::string::npos); // the same address: this PC's password stays
    CHECK(text.find("previewReleases on") != std::string::npos);
    CHECK(fs::exists(root / "support/b/MkFx/layouts/Wide.ini"));
    CHECK(!fs::exists(root / "support/b/recent_projects.txt"));

    // A settings file can't write anywhere else
    write(root / "support/bad", "MealKit settings 1\n@file 2 ../outside.txt\nxx@file 2 apps/../shortcuts.txt\nxx@file 2 apps/MkFx/run.exe\nxx");
    CHECK(importSettings(to, (root / "support/bad").string(), problem) == 0);
    CHECK(!fs::exists(root / "support/outside.txt") && !fs::exists(root / "support/b/MkFx/run.exe"));
    write(root / "support/cut", "MealKit settings 1\n@file 99 editor_settings.txt\nshort");
    CHECK(importSettings(to, (root / "support/cut").string(), problem) == -1);
    CHECK(importSettings(to, (root / "support/a/editor_settings.txt").string(), problem) == -1);

    const fs::path staged = root / "support/staged";
    CHECK(stageDiagnostics(from, staged.string(), {{"info.txt", "see https://me:token@github.com/x\n"}}, problem));
    mkcontract::readFile((staged / "info.txt").string(), text);
    CHECK(text.find("token") == std::string::npos);
    mkcontract::readFile((staged / "settings/manager_settings.txt").string(), text);
    CHECK(text.find("secret") == std::string::npos);
    CHECK(fs::exists(staged / "crash/MkFx/2026-01-01_10-00.zip"));
}

// A folder of games, the user's templates and the game a Release build makes
void testFindProjects(const fs::path& root) {
    write(root / "disk" / "games" / "One" / "mealkit.project", "@format project 1\nname One\n");
    write(root / "disk" / "games" / "One" / "inner" / "mealkit.project", "@format project 1\nname Inner\n"); // a project's own folders aren't searched
    write(root / "disk" / "Two" / "mealkit.project", "@format project 1\nname Two\n");
    write(root / "disk" / ".hidden" / "H" / "mealkit.project", "name H\n");
    write(root / "disk" / "games" / "build" / "B" / "mealkit.project", "name B\n");
    write(root / "disk" / "engine" / "VERSION", "0.9.0\n");
    write(root / "disk" / "engine" / "tools" / "new_project.ps1", "#\n");
    write(root / "disk" / "engine" / "samples" / "s" / "mealkit.project", "name s\n"); // an engine's samples aren't the user's games
    write(root / "disk" / "a" / "b" / "c" / "d" / "e" / "mealkit.project", "name Deep\n");
    const std::vector<std::string> found = findProjects(str(root / "disk"));
    CHECK(found.size() == 2);
    if (found.size() == 2) CHECK(sameDirectory(found[0], str(root / "disk" / "Two")) && sameDirectory(found[1], str(root / "disk" / "games" / "One")));
    CHECK(findProjects(str(root / "disk" / "Two")).size() == 1);
    CHECK(findProjects(str(root / "nothing")).empty());

    write(root / "templates" / "Mine" / "mealkit.project", "@format project 1\nname Old\nengineVersion 0.9.0\n");
    write(root / "templates" / "NotOne" / "readme.txt", "x");
    const std::vector<UserTemplate> mine = userTemplates(str(root / "templates"));
    CHECK(mine.size() == 1 && mine[0].name == "Mine" && mine[0].engineVersion == "0.9.0");

    const std::string exe = gameExecutable(str(root / "disk" / "Two"), "Two");
    CHECK(exe.find("Release") != std::string::npos && exe.find(std::string("Two") + mkmanager::kExeSuffix) != std::string::npos);
    CHECK(findOnPath("mkmanager-no-such-program").empty());
    CHECK(!findOnPath("cmake").empty() || !findOnPath("git").empty());
}

int main() {
    const fs::path root = fs::temp_directory_path() / "mkmanager_tests";
    std::error_code ec;
    fs::remove_all(root, ec);
    testCatalog(root);
    testKeys(root);
    testLanguages(root);
    testMods(root / "mods");
    testTranslations();
    testReleases();
    testTempFolder(root);
    testEngineMatching(root);
    testTemplates(root);
    testRepoFolderName();
    testGitProgress();
    testGet(root / "get");
    testEngineList(root / "enginelist");
    testSync(root / "sync");
    testHistory(root / "history");
    testShare(root / "share");
    testLfs();
    testDesktopEntries(root / "desktop");
    testRunProcess();
    testReleaseChannels(root / "channels");
    testNotes();
    testRecords(root / "records");
    testGitState(root / "gitstate");
    testDiskUse(root / "diskuse");
    testExports(root / "exports");
    testSupport(root);
    testSelfUpdate(root / "selfupdate");
    testFindProjects(root / "find");
    fs::remove_all(root, ec);
    std::printf(g_failures ? "FAILED (%d)\n" : "PASS\n", g_failures);
    return g_failures ? 1 : 0;
}
