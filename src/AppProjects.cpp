// Manager window: the project list and the Engines page.
#include "AppShared.h"

namespace mkmanager {
namespace {
bool lessNoCase(const std::string& a, const std::string& b) {
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) < std::tolower(static_cast<unsigned char>(y));
    });
}
// The created line of mealkit.project, "2026-12-28": noon of that day, 0 when it says something else
long long createdTime(const std::string& text) {
    std::tm t{};
    if (std::sscanf(text.c_str(), "%d-%d-%d", &t.tm_year, &t.tm_mon, &t.tm_mday) != 3) return 0;
    t.tm_year -= 1900;
    t.tm_mon -= 1;
    t.tm_hour = 12;
    t.tm_isdst = -1;
    return std::max<long long>(0, static_cast<long long>(std::mktime(&t)));
}
} // namespace

// "3 hours ago" for the last week, the date after that
std::string modifiedText(long long when) {
    if (when <= 0) return {};
    const long long now = static_cast<long long>(std::time(nullptr));
    const long long ago = std::max(0LL, now - when);
    if (ago < 60) return tr("just now");
    if (ago < 3600) return trf("%d min ago", static_cast<int>(ago / 60));
    if (ago < 86400) return trf("%d h ago", static_cast<int>(ago / 3600));
    if (ago < 2 * 86400) return tr("yesterday");
    if (ago < 7 * 86400) return trf("%d days ago", static_cast<int>(ago / 86400));
    const std::time_t t = static_cast<std::time_t>(when);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char text[32];
    std::strftime(text, sizeof(text), "%Y-%m-%d", &local);
    return text;
}

void App::projectList(bool busy) {
    // Rows that match the search, in recent order or the picked sort (favorites stay on top either way)
    std::vector<const Project*> rows;
    // A search looks through everything; otherwise gone and %TEMP% projects wait behind [Show] (projectsTab)
    for (const Project& p : m_catalog.projects()) {
        if (!m_search[0] && m_tagFilter.empty() && !m_showHidden && !p.favorite && (!p.valid || p.temp)) continue;
        if (matchesList(p)) rows.push_back(&p);
    }
    if (m_sortColumn > 0) {
        auto less = [&](const Project* a, const Project* b) {
            if (m_sortColumn == 1) return lessNoCase(a->name, b->name);
            if (m_sortColumn == 4) return a->modified < b->modified;
            return a->created < b->created;
        };
        std::stable_sort(rows.begin(), rows.end(), [&](const Project* a, const Project* b) {
            if (a->favorite != b->favorite) return a->favorite;
            return m_sortAscending ? less(a, b) : less(b, a);
        });
    } else {
        std::stable_partition(rows.begin(), rows.end(), [](const Project* p) { return p->favorite; });
    }

    // Two-line rows (TOOL_DESIGN 3.2: only what identifies a project): icon, name, "engine · created"; a state only when it needs attention.
    // The folder is in the row's tooltip and the More menu
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    const bool open = ImGui::BeginChild("##projects", ImVec2(0, 0));
    ImGui::PopStyleColor();
    if (!open) {
        ImGui::EndChild();
        return;
    }
    if (rows.empty()) {
        ImGui::Dummy(ImVec2(0, 24.0f));
        theme::FontScope font(theme::kBodyLarge);
        ImGui::TextDisabled("%s", m_search[0] || !m_tagFilter.empty() ? tr("No projects match the search.") : tr("Every project here is hidden: [Show] above lists them."));
    }

    const float dpi = ImGui::GetStyle().FontScaleDpi;
    // Launcher rows with an icon, short enough that a usual list fits without scrolling: the name, the folder under it
    const float rowHeight = 60.0f * dpi;
    const float tile = 44.0f * dpi;
    const float pad = 14.0f * dpi;
    const float nameSize = theme::kBodyLarge;
    const float pathSize = theme::kBody;
    const bool typing = ImGui::GetIO().WantTextInput;
    for (const Project* pp : rows) {
        const Project& p = *pp;
        ImGui::PushID(p.directory.c_str());
        const bool isSelected = sameDirectory(m_selected, p.directory);
        const ImVec2 rowPos = ImGui::GetCursorScreenPos();
        const float rowWidth = ImGui::GetContentRegionAvail().x;
        const Engine* engine = p.valid ? m_catalog.engineFor(p) : nullptr;

        // What the row says on its right: a state that needs attention, else nothing
        std::string state;
        ImVec4 stateColor = theme::warning();
        if (!p.valid) {
            std::error_code ec;
            const bool folder = std::filesystem::is_directory(std::filesystem::path(std::u8string(p.directory.begin(), p.directory.end())), ec);
            state = folder ? tr("no mealkit.project") : tr("folder missing");
            stateColor = theme::danger();
        } else if (!engine) {
            const Release* release = releaseFor(p);
            state = release ? trf("Engine %s not installed", release->version.c_str()) : std::string(tr("engine not found"));
            if (!release) stateColor = theme::danger();
        }

        // The whole row: click selects, double-click / Enter opens (no Open button: docs/UX_REVIEW.md 3.2)
        ImGui::PushStyleColor(ImGuiCol_Header, theme::gray(5));
        const bool clicked = ImGui::Selectable("##row", isSelected, ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_AllowOverlap,
                                               ImVec2(rowWidth, rowHeight));
        ImGui::PopStyleColor();
        if (clicked) {
            m_selected = p.directory;
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && p.valid && !busy) requestRow(p.directory, RowAction::Open);
        }
        if (p.valid) ImGui::SetItemTooltip("%s", tr("Double-click or Enter to open in the editor"));
        // Keyboard: the selection follows the arrow keys, Enter opens, Delete takes it off the list
        if (ImGui::IsItemFocused() && !typing) {
            if (ImGui::GetIO().NavVisible && !isSelected) m_selected = p.directory;
            m_listFocused = true; // Enter, Delete and F2 (buildCommands)
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) m_selected = p.directory;
        if (ImGui::BeginPopupContextItem("##menu")) {
            projectMenu(p, busy);
            ImGui::EndPopup();
        }
        const ImVec2 after = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();

        // Favorite star first, always shown (off = gray outline, on = orange fill)
        // The star sits in the middle of the space before the icon (same gap on both sides), its glyph centered by its ink, not its advance
        const float button = ImGui::GetFrameHeight();
        const float starBox = 32.0f * dpi;
        const float starGap = 10.0f * dpi;
        const ImVec2 starMin(rowPos.x + starGap, rowPos.y + (rowHeight - starBox) * 0.5f);
        ImGui::SetCursorScreenPos(starMin);
        const bool starPressed = ImGui::InvisibleButton("##fav", ImVec2(starBox, starBox));
        if (ImGui::IsItemHovered())
            draw->AddRectFilled(starMin, ImVec2(starMin.x + starBox, starMin.y + starBox), ImGui::GetColorU32(theme::gray(4)), starBox * 0.5f);
        {
            // Drawn, not a glyph: the icon font has no filled star. Off = gray outline, on = the same star filled orange
            const ImVec2 c(starMin.x + starBox * 0.5f, starMin.y + starBox * 0.53f);
            const float outer = starBox * 0.30f, inner = outer * 0.45f;
            ImVec2 points[10];
            for (int i = 0; i < 10; ++i) {
                const float angle = -1.5707963f + static_cast<float>(i) * 0.6283185f;
                const float r = (i % 2 == 0) ? outer : inner;
                points[i] = ImVec2(c.x + std::cos(angle) * r, c.y + std::sin(angle) * r);
            }
            if (p.favorite) {
                const ImU32 fill = ImGui::GetColorU32(theme::warning());
                for (int i = 0; i < 10; ++i) draw->AddTriangleFilled(c, points[i], points[(i + 1) % 10], fill);
            } else {
                draw->AddPolyline(points, 10, ImGui::GetColorU32(theme::gray(9)), ImDrawFlags_Closed, 1.4f * dpi);
            }
        }
        if (starPressed) {
            m_pendingFavorite = p.directory;
            m_pendingFavoriteOn = !p.favorite;
        }
        ImGui::SetItemTooltip("%s", tr("Favorite"));

        const float tileX = starMin.x + starBox + starGap;
        ImGui::SetCursorScreenPos(ImVec2(tileX, rowPos.y + (rowHeight - tile) * 0.5f));
        projectTile(p, tile);
        if (p.valid && isSelected && !busy) {
            const ImVec2 tileMin = ImGui::GetItemRectMin(), tileMax = ImGui::GetItemRectMax();
            ImGui::SetCursorScreenPos(tileMin);
            if (ImGui::InvisibleButton("##icon", ImVec2(tile, tile))) pickIcon(p.directory);
            if (ImGui::IsItemHovered()) {
                draw->AddRectFilled(tileMin, tileMax, IM_COL32(0, 0, 0, 120), tile * 0.22f);
                if (iconFont) {
                    const ImVec2 g = ImGui::CalcTextSize(kIconEdit);
                    draw->AddText(ImVec2((tileMin.x + tileMax.x - g.x) * 0.5f, (tileMin.y + tileMax.y - g.y) * 0.5f), IM_COL32_WHITE, kIconEdit);
                }
                ImGui::SetTooltip("%s", tr("Change Icon..."));
            }
        }

        // Right side: More, then the action that fixes a state ([Install Engine 0.9], [Upgrade]) or the state text, then the engine tag
        float right = rowPos.x + rowWidth - pad - button;
        ImGui::SetCursorScreenPos(ImVec2(right, rowPos.y + (rowHeight - button) * 0.5f));
        if (iconButton(kIconMore, tr("More"))) {
            m_selected = p.directory;
            ImGui::OpenPopup("##more");
        }
        if (ImGui::BeginPopup("##more")) {
            projectMenu(p, busy);
            ImGui::EndPopup();
        }

        // Sync for a game that lives in a git repository (a game received with [Get Game], or one a programmer set up)
        if (p.valid && isGitProject(p.directory)) {
            right -= button + 4.0f * dpi;
            ImGui::SetCursorScreenPos(ImVec2(right, rowPos.y + (rowHeight - button) * 0.5f));
            ImGui::BeginDisabled(busy);
            if (iconButton(kIconSync, tr("Sync"), false, tr("Commit my changes, receive the others', build and upload."))) {
                m_selected = p.directory;
                requestRow(p.directory, RowAction::Sync);
            }
            ImGui::EndDisabled();
            // What only this PC has, left of the button that sends it; a branch other than the main one is named too
            const GitState git = m_git.state(p.directory);
            const bool sideBranch = !git.branch.empty() && git.branch != "main" && git.branch != "master";
            if (!git.quiet() || sideBranch) {
                std::string text = sideBranch ? ellipsize(git.branch, 160.0f * dpi) : std::string();
                if (git.changed > 0) text += (text.empty() ? "" : ", ") + trf("%d changed", git.changed);
                if (git.ahead > 0) text += (text.empty() ? "" : ", ") + trf("%d to send", git.ahead);
                theme::FontScope font(theme::kBody);
                const ImVec2 size = ImGui::CalcTextSize(text.c_str());
                right -= size.x + 6.0f * dpi;
                const ImVec2 at(right, rowPos.y + (rowHeight - size.y) * 0.5f);
                draw->AddText(at, ImGui::GetColorU32(theme::accent()), text.c_str());
                if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(at, ImVec2(at.x + size.x, at.y + size.y)))
                    ImGui::SetTooltip("%s", tr("Files changed since the last commit, and commits the others don't have yet. [Sync] sends both."));
                right -= 6.0f * dpi;
            }
        }
        // The selected row opens in a tool without going through a menu (only there, so the list stays quiet)
        if (p.valid && isSelected && canOpenWith()) {
            right -= button + 4.0f * dpi;
            ImGui::SetCursorScreenPos(ImVec2(right, rowPos.y + (rowHeight - button) * 0.5f));
            if (iconButton(kIconTools, tr("Open with Tool"))) ImGui::OpenPopup("##openwith");
            if (ImGui::BeginPopup("##openwith")) {
                openWithItems(p);
                ImGui::EndPopup();
            }
        }
        const char* actionGlyph = nullptr;
        std::string actionLabel;
        RowAction action = RowAction::Open;
        const char* actionTip = nullptr;
        if (!p.valid) {
            actionGlyph = kIconSearch;
            actionLabel = tr("Find...");
            action = RowAction::Locate;
            actionTip = tr("Moved it? Pick where the folder is now.");
        } else if (p.valid && !engine) {
            if (const Release* release = releaseFor(p)) {
                actionGlyph = kIconDownload;
                actionLabel = trf("Install Engine %s", release->version.c_str());
                action = RowAction::InstallEngine;
                state.clear();
            } else { // nothing to download: the engine may be on this computer, only not in the list
                actionGlyph = kIconFolder;
                actionLabel = tr("Find Engine...");
                action = RowAction::FindEngine;
                actionTip = tr("Pick the engine's folder. The project's mealkit.project then points to it.");
            }
        } else if (engine && m_catalog.needsUpgrade(p)) {
            actionGlyph = kIconUp;
            actionLabel = trf("Upgrade %s -> %s", p.engineVersion.c_str(), engine->version.c_str());
            action = RowAction::ChangeEngine;
            actionTip = tr("Made with another engine version. Shows what changes before it does anything.");
        }
        if (!actionGlyph && p.valid && engine && engine->editorExe.empty()) {
            if (const JobState job = jobState(jobKey({"build", engine->directory})); job != JobState::None) {
                state = job == JobState::Waiting ? tr("Waiting") : tr("Building the editor...");
                stateColor = theme::gray(11);
            } else {
                actionGlyph = kIconBuild;
                actionLabel = tr("Build Editor and Open");
                action = RowAction::BuildAndOpen;
                actionTip = tr("This engine's editor is not built yet. The first build takes a while; the project opens when it is done.");
            }
        }
        const bool installs = actionGlyph && action == RowAction::InstallEngine; // waits its turn behind another job
        if (installs) {
            const Release* release = releaseFor(p);
            if (const JobState job = jobState(jobKey({"engine", release->version})); job != JobState::None) {
                actionGlyph = nullptr;
                state = jobStateText(job);
                stateColor = theme::gray(11);
            }
        }
        if (actionGlyph) {
            const float w = actionWidth(actionGlyph, actionLabel);
            right -= w + 8.0f * dpi;
            ImGui::SetCursorScreenPos(ImVec2(right, rowPos.y + (rowHeight - button) * 0.5f));
            ImGui::BeginDisabled(busy && !installs);
            if (actionButton(actionGlyph, actionLabel, false, actionTip)) {
                m_selected = p.directory;
                requestRow(p.directory, action);
            }
            ImGui::EndDisabled();
        }
        if (!state.empty()) {
            right -= ImGui::CalcTextSize(state.c_str()).x + 12.0f * dpi;
            draw->AddText(ImVec2(right, rowPos.y + (rowHeight - ImGui::GetTextLineHeight()) * 0.5f), ImGui::GetColorU32(stateColor), state.c_str());
        }
        // Engine tag (like Godot's version tag), only when nothing on the row already names the engine
        const std::string version = engine ? engine->version : p.engineVersion;
        if (!actionGlyph && state.empty() && !version.empty()) {
            theme::FontScope font(theme::kBody);
            const ImVec2 text = ImGui::CalcTextSize(version.c_str());
            const float tagPad = 8.0f * dpi;
            const float tagV = 4.0f * dpi;
            right -= text.x + tagPad * 2 + 12.0f * dpi;
            const float y = rowPos.y + (rowHeight - text.y - tagV * 2) * 0.5f;
            draw->AddRectFilled(ImVec2(right, y), ImVec2(right + text.x + tagPad * 2, y + text.y + tagV * 2), ImGui::GetColorU32(theme::gray(6)),
                                6.0f * dpi);
            draw->AddText(ImVec2(right + tagPad, y + tagV), ImGui::GetColorU32(theme::gray(11)), version.c_str());
        }
        // One date, in the secondary text color: the one the list is sorted by, else when it was last opened. The tooltip has all three
        const long long opened = lastOpened(p);
        const long long created = m_sortColumn == 3 ? createdTime(p.created) : 0;
        const long long shownTime = m_sortColumn == 4 || (created == 0 && opened == 0) ? p.modified : created != 0 ? created : opened;
        if (p.valid && shownTime > 0) {
            const std::string when = modifiedText(shownTime);
            theme::FontScope font(theme::kBody);
            const ImVec2 text = ImGui::CalcTextSize(when.c_str());
            right -= text.x + 20.0f * dpi;
            draw->AddText(ImVec2(right, rowPos.y + (rowHeight - text.y) * 0.5f), ImGui::GetColorU32(theme::gray(11)), when.c_str());
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            if (ImGui::IsWindowHovered() && mouse.x >= right && mouse.x < right + text.x && mouse.y >= rowPos.y && mouse.y < rowPos.y + rowHeight)
                ImGui::SetTooltip("%s\n%s%s%s", trf("Last opened: %s", opened > 0 ? modifiedText(opened).c_str() : tr("not known")).c_str(),
                                  trf("Last modified: %s", modifiedText(p.modified).c_str()).c_str(), p.created.empty() ? "" : "\n",
                                  p.created.empty() ? "" : trf("Created: %s", p.created.c_str()).c_str());
        }

        // Name and path, clipped before the right side so nothing there is pushed out
        const float textX = tileX + tile + pad;
        const float textRight = std::max(textX, right - 12.0f * dpi);
        std::string name = p.name;
        if (!p.valid) {
            const size_t slash = p.directory.find_last_of("\\/");
            name = slash == std::string::npos ? p.directory : p.directory.substr(slash + 1);
        }
        const bool renaming = sameDirectory(m_renaming, p.directory);
        if (renaming) {
            // In place: Enter asks to rename, Esc or clicking elsewhere cancels; the name rules show while typing
            theme::FontScope font(nameSize, true);
            const bool ok = validGameName(m_renameText);
            ImGui::SetCursorScreenPos(ImVec2(textX - ImGui::GetStyle().FramePadding.x,
                                             rowPos.y + rowHeight * 0.5f - ImGui::GetTextLineHeight() - 2.0f * dpi - ImGui::GetStyle().FramePadding.y));
            ImGui::SetNextItemWidth(std::min(textRight - textX, 320.0f * dpi));
            if (m_renameFocus) {
                ImGui::SetKeyboardFocusHere();
                m_renameFocus = false;
            }
            if (!ok) ImGui::PushStyleColor(ImGuiCol_Border, theme::danger());
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, ok ? 0.0f : 1.0f);
            const bool enter = ImGui::InputText("##name", m_renameText, sizeof(m_renameText), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
            const bool wasActive = m_renameActive; // focus lands a frame later, so "not active" only cancels after it was active
            m_renameActive = ImGui::IsItemActive();
            ImGui::PopStyleVar();
            if (!ok) {
                ImGui::PopStyleColor();
                ImGui::SetItemTooltip("%s", tr("Start with a letter; letters, digits and _ only (it becomes the exe name)."));
            }
            if (enter && ok) {
                if (p.name != m_renameText) {
                    m_confirmRenameFor = p.directory;
                    m_confirmRenameTo = m_renameText;
                }
                m_renaming.clear();
            } else if (mkkit::cancelPressed() || (wasActive && !m_renameActive)) {
                m_renaming.clear();
            }
        } else if (isSelected && canRename(p) && !busy) {
            // Clicking the selected row's name starts renaming (a first click only selects, like Explorer)
            theme::FontScope font(nameSize, true);
            const ImVec2 size(std::min(ImGui::CalcTextSize(name.c_str()).x, textRight - textX), ImGui::GetTextLineHeight());
            ImGui::SetCursorScreenPos(ImVec2(textX, rowPos.y + rowHeight * 0.5f - size.y - 2.0f * dpi));
            if (size.x > 0 && ImGui::InvisibleButton("##rename", size)) startRename(p);
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
                ImGui::SetTooltip("%s", tr("Rename  (F2)"));
            }
        }
        if (isSelected && !busy && (canMove(p) || !p.valid)) {
            // Clicking the selected row's folder moves the project (or, when the folder is gone, finds it)
            theme::FontScope font(pathSize);
            const ImVec2 size(std::min(ImGui::CalcTextSize(p.directory.c_str()).x, textRight - textX), ImGui::GetTextLineHeight());
            const ImVec2 at(textX, rowPos.y + rowHeight * 0.5f + 4.0f * dpi);
            ImGui::SetCursorScreenPos(at);
            if (size.x > 0 && ImGui::InvisibleButton("##path", size)) pickFolder(p.valid ? 5 : 4, p.directory);
            if (ImGui::IsItemHovered()) {
                draw->AddRectFilled(ImVec2(at.x - 3.0f * dpi, at.y - 1.0f), ImVec2(at.x + size.x + 3.0f * dpi, at.y + size.y + 1.0f),
                                    ImGui::GetColorU32(theme::gray(6)), 4.0f * dpi);
                ImGui::SetTooltip("%s", p.valid ? tr("Move Folder...") : tr("Find Folder..."));
            }
        }
        // Tags right of the name, as many as fit
        if (const ProjectRecord* record = m_records.find(p.directory); record && !renaming) {
            float x = textX;
            {
                theme::FontScope font(nameSize, true);
                x += ImGui::CalcTextSize(name.c_str()).x + 10.0f * dpi;
            }
            theme::FontScope font(theme::kCaption);
            const float tagPad = 6.0f * dpi, height = ImGui::GetTextLineHeight() + 4.0f * dpi, y = rowPos.y + rowHeight * 0.5f - height - 1.0f * dpi;
            for (const std::string& tag : record->tags) {
                const float w = ImGui::CalcTextSize(tag.c_str()).x + tagPad * 2;
                if (x + w > textRight) break;
                draw->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + height), ImGui::GetColorU32(theme::gray(6)), 4.0f * dpi);
                draw->AddText(ImVec2(x + tagPad, y + 2.0f * dpi), ImGui::GetColorU32(theme::gray(11)), tag.c_str());
                x += w + 4.0f * dpi;
            }
        }
        mkkit::rowText(*draw, ImVec2(textX, rowPos.y), ImVec2(textRight, rowPos.y + rowHeight),
                       {.name = renaming ? std::string() : name, .detail = p.directory, .large = true, .dim = !p.valid});

        ImGui::SetCursorScreenPos(after);
        ImGui::Dummy(ImVec2(0, 2.0f * dpi));
        ImGui::PopID();
    }
    ImGui::EndChild();
}

bool App::importProject(const std::string& folder) {
    Project p;
    if (!readProject(folder, p)) {
        // A folder that holds games: all of them (the list keeps the last ones added first, so from the end)
        std::vector<std::string> found = findProjects(folder);
        if (found.empty()) {
            setStatus(trf("%s has no mealkit.project", folder.c_str()), true);
            return false;
        }
        if (found.size() > mkcontract::kMaxRecent) found.resize(mkcontract::kMaxRecent);
        for (auto it = found.rbegin(); it != found.rend(); ++it) m_catalog.addRecent(*it);
        m_selected = found.front();
        setStatus(trf("Imported %d projects", static_cast<int>(found.size())), false);
        return true;
    }
    m_catalog.addRecent(p.directory);
    m_selected = p.directory;
    setStatus(trf("Imported %s", p.name.c_str()), false);
    return true;
}

// Folders dragged into the window (or their mealkit.project files): the same as [Import...]
void App::takeDrops() {
    if (m_drops.empty()) return;
    int imported = 0;
    std::string wrong;
    for (const std::string& path : std::exchange(m_drops, {})) {
        if (importProject(droppedProject(path))) ++imported;
        else wrong = path;
    }
    if (imported > 0) m_page = Page::Projects;
    if (imported > 1) setStatus(trf("Imported %d projects", imported), false);
    if (!wrong.empty()) setStatus(trf("%s has no mealkit.project", wrong.c_str()), true); // over the others' success: this one needs a look
    reload();
}

void App::buildEditor(const std::string& engine, const std::string& project) {
    // No console, so it runs in the system code page (matches ninja's /showIncludes prefix)
#ifdef _WIN32
    std::vector<std::string> args = {"cmd.exe", "/d", "/c", pathJoin(engine, "build.bat"), "Editor"};
#else
    std::vector<std::string> args = powershellArgs(pathJoin(engine, "build.ps1"), {"Editor"});
#endif
    // What is compiled stays, the next build goes on. The project is part of the key, so [Try Again] opens it too
    startJob(jobSpec(tr("Editor build"), std::move(args), mkkit::StopMode::Kill, project.empty() ? jobKey({"build", engine}) : jobKey({"build", engine, project})));
}

// Off the list; projects bring back the engine they name, so one in use stays
void App::engineMenu(const Engine& e, const std::vector<std::string>& users) {
    if (ImGui::MenuItem(iconLabel(kIconFolderOpen, tr("Show Folder")).c_str())) SDL_OpenURL(("file:///" + e.directory).c_str());
    if (ImGui::MenuItem(iconLabel(kIconCopy, tr("Copy Path")).c_str())) SDL_SetClipboardText(e.directory.c_str());
    ImGui::Separator();
    ImGui::BeginDisabled(!users.empty());
    if (ImGui::MenuItem(iconLabel(kIconRemove, tr("Remove from List")).c_str())) m_pendingEngineRemove = e.directory;
    ImGui::EndDisabled();
    const std::string inUse = users.empty() ? std::string() : trf("Projects in your list use it: %s", users.size() == 1 ? users[0].c_str() : (users[0] + ", ...").c_str());
    const auto tip = [](const std::string& text) {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", text.c_str());
    };
    tip(users.empty() ? std::string(tr("The engine's folder stays where it is.")) : inUse);
    // Only what the Manager put there itself: a source checkout is the user's own
    if (!installedByManager(e) || !sameDirectory(e.directory, pathJoin(enginesRoot(), e.version))) return;
    ImGui::BeginDisabled(!users.empty() || m_job.running());
    if (ImGui::MenuItem(iconLabel(kIconCancel, tr("Remove from this PC...")).c_str())) m_confirmEngineRemove = e.directory;
    ImGui::EndDisabled();
    ImGui::BeginDisabled(m_job.running());
    if (ImGui::MenuItem(iconLabel(kIconSearch, tr("Check Files")).c_str()))
        startJob(jobSpec(trf("Check engine %s", e.version.c_str()), powershellArgs(installerScript(), {"verifyengine", "-Version", e.version, "-Root", enginesRoot()}),
                         mkkit::StopMode::Ask, jobKey({"verifyengine", e.version})));
    if (!releaseIndex().empty() && ImGui::MenuItem(iconLabel(kIconSync, tr("Repair")).c_str())) repairEngine(e.version);
    ImGui::EndDisabled();
    if (!users.empty()) tip(inUse);
}

void App::repairEngine(const std::string& version) {
    startJob(jobSpec(trf("Repair engine %s", version.c_str()),
                     powershellArgs(installerScript(), withPreview({"repairengine", "-Index", releaseIndex(), "-Version", version, "-Root", enginesRoot()})),
                     mkkit::StopMode::Ask, jobKey({"repairengine", version})));
}

void App::enginesTab() {
    pageTitle(tr("Engines"));
    ImGui::SameLine(ImGui::GetContentRegionMax().x - actionWidth(kIconFolder, tr("Add Engine Folder...")));
    ImGui::BeginDisabled(m_job.running());
    if (actionButton(kIconFolder, tr("Add Engine Folder..."), false, tr("Engines used by your projects are found automatically."))) pickFolder(1);
    ImGui::EndDisabled();
    toolchainBanner(); // only when something is missing; the compiler is in the row tooltip
    ImGui::Dummy(ImVec2(0, 4.0f));
    // Version + folder (two lines, like the project rows), how many projects use it, and [Build Editor] only while the editor isn't built
    if (ImGui::BeginTable("##engines", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn(tr("Engine"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(tr("Used by"), ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize(tr("Used by")).x * 2.2f);
        ImGui::TableSetupColumn("##build", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Update to 0.00.000").x * 1.8f);
        ImGui::TableSetupColumn("##more", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        ImGui::TableHeadersRow();
        for (const Engine& e : m_catalog.engines()) {
            const std::vector<std::string> users = m_catalog.projectsUsing(e);
            ImGui::PushID(e.directory.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const ImVec2 cell = ImGui::GetCursorPos();
            ImGui::Selectable("##row", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap,
                              ImVec2(0, ImGui::GetTextLineHeight() * 2 + 2.0f));
            if (m_toolchain.checked && m_toolchain.compiler)
                ImGui::SetItemTooltip("%s\n%s", e.directory.c_str(), trf("C++ compiler: %s", m_toolchain.visualStudio.c_str()).c_str());
            else ImGui::SetItemTooltip("%s", e.directory.c_str());
            if (ImGui::BeginPopupContextItem("##menu")) {
                engineMenu(e, users);
                ImGui::EndPopup();
            }
            ImGui::SetCursorPos(cell);
            ImGui::BeginGroup();
            {
                theme::FontScope font(theme::kBody, true);
                ImGui::TextUnformatted(trf("Engine %s", e.version.c_str()).c_str());
            }
            ImGui::TextDisabled("%s", e.directory.c_str());
            ImGui::EndGroup();
            ImGui::TableNextColumn();
            if (users.empty()) ImGui::TextDisabled("-");
            else {
                ImGui::TextUnformatted(trf("%d project(s)", static_cast<int>(users.size())).c_str());
                std::string names;
                for (const std::string& n : users) names += (names.empty() ? "" : "\n") + n;
                ImGui::SetItemTooltip("%s", names.c_str());
            }
            ImGui::TableNextColumn();
            if (e.editorExe.empty()) {
                ImGui::BeginDisabled(m_job.running());
                if (actionButton(kIconBuild, tr("Build Editor"), false, tr("Projects open in the editor once it is built."))) buildEditor(e.directory);
                ImGui::EndDisabled();
            } else if (const Release* newer = newerEngineRelease(e.version, m_releases)) {
                // A newer patch of this MINOR is in the release index: installs next to this one (the editor comes with the package)
                ImGui::BeginDisabled(jobState(jobKey({"engine", newer->version})) != JobState::None);
                if (actionButton(kIconSync, trf("Update to %s", newer->version.c_str()), true, tr("Installs the new engine and its editor next to this one.")))
                    requestEngineInstall(*newer);
                ImGui::EndDisabled();
            }
            ImGui::TableNextColumn();
            if (iconButton(kIconMore, tr("More"))) ImGui::OpenPopup("##more");
            if (ImGui::BeginPopup("##more")) {
                engineMenu(e, users);
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (m_catalog.engines().empty()) ImGui::TextDisabled("%s", tr("No engine yet. Install one below, or add a folder you have."));
    if (!m_pendingEngineRemove.empty()) {
        const std::string folder = std::exchange(m_pendingEngineRemove, {});
        m_catalog.removeEngine(folder);
        if (sameDirectory(m_extraEngine, folder)) m_extraEngine.clear(); // the editor that opened the Manager had named it
        setStatus(trf("Removed %s from the list (the folder is kept)", folder.c_str()), false);
        reload();
    }

    // Engines to install from the release index (the newest patch of each MINOR, older ones on request: engine docs/DECISIONS.md "How the Manager installs")
    ImGui::Spacing();
    ImGui::SeparatorText(tr("Install"));
    const std::string index = releaseIndex();
    if (index.empty()) {
        ImGui::TextDisabled("%s", tr("No release index yet (MEALKIT_RELEASE_INDEX)."));
        return;
    }
    if (m_jobListsReleases || !m_releasesFetched) {
        ImGui::TextDisabled("%s", tr("Reading..."));
        return;
    }
    if (!m_releasesError.empty()) {
        ImGui::TextColored(theme::danger(), "%s", tr("Could not read the release index."));
        ImGui::SameLine();
        if (iconButton(kIconRefresh, tr("Retry"), true)) m_releasesFetched = false;
        ImGui::TextDisabled("%s", m_releasesError.c_str());
        return;
    }
    releaseTable();
}

} // namespace mkmanager
