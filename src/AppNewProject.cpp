// Manager window: templates and the New Project dialog.
#include "AppShared.h"

#include <mkkit/Form.h>
#include <mkkit/Shell.h>

#include <functional>
#include <iterator>

namespace mkmanager {
SDL_Texture* App::templateTexture(const std::string& file) {
    auto found = m_icons.find(file);
    if (found != m_icons.end()) return found->second;
    SDL_Texture* texture = nullptr;
    if (renderer && !file.empty()) {
        if (SDL_Surface* surface = SDL_LoadPNG(file.c_str())) {
            texture = SDL_CreateTextureFromSurface(renderer, surface);
            if (texture) SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
            SDL_DestroySurface(surface);
        }
    }
    m_icons[file] = texture;
    return texture;
}

// Name and description of a template of an engine without templates/templates.txt (before 0.9.74)
static void templateTexts(const std::string& id, const char*& title, const char*& description) {
    if (id == "empty") {
        title = tr("Empty");
        description = tr("One character per player on a floor, with the title, lobby and results screens.");
    } else if (id == "empty2d") {
        title = tr("Empty 2D");
        description = tr("A 2D side view on the XY plane with a fixed orthographic camera and one character per player on a floor.");
    } else if (id == "coop") {
        title = tr("Co-op third person (sample game)");
        description = tr("A copy of the co-op sample: third person characters, a camera rig and the match flow on hills.");
    } else {
        title = tr("Arena versus (sample game)");
        description = tr("A copy of the sample game: physics party versus with AI, boxes, jump pads and cutscenes.");
    }
}

// What a template card shows: name, description, version and preview picture (repo = the "another sample repo" card)
struct TemplateView {
    const char* title = "";
    const char* description = "";
    std::string version;
    std::string preview;
    bool repo = false;
};
static TemplateView templateView(const EngineTemplates& templates, int index) {
    TemplateView view;
    if (index >= static_cast<int>(templates.cards.size())) {
        view.repo = true;
        view.title = tr("Sample repo");
        view.description = tr("A copy of another sample repo: give its git address or folder.");
        return view;
    }
    const TemplateCard& card = templates.cards[index];
    if (card.title.empty()) templateTexts(card.id, view.title, view.description);
    else { // the engine's own list; the strings live as long as the templates
        view.title = TemplateCard::in(card.title, language()).c_str();
        view.description = TemplateCard::in(card.summary, language()).c_str();
    }
    view.version = card.tag;
    view.preview = card.preview;
    return view;
}

// The Learn page: tutorials in the manual, the engine's sample games and what is new in the releases
void App::learnTab() {
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const auto hint = [](const char* text) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", text);
        ImGui::PopTextWrapPos();
    };
    pageTitle(tr("Tutorials"));
    struct Lesson {
        const char* title;
        const char* summary;
        const char* page;
    };
    const Lesson lessons[] = {
        {trn("Your first project"), trn("What a project folder holds and how to make one."), "getting_started/first_project.html"},
        {trn("Editor quick start"), trn("Edit a scene, play it and change a value, step by step."), "getting_started/editor_quick_start.html"},
        {trn("Your first gameplay change"), trn("Add a double jump to the sample game, from the tuning value to the tests."), "getting_started/first_gameplay.html"},
        {trn("Cookbook"), trn("Short recipes for common tasks."), "cookbook/index.html"},
    };
    for (const Lesson& lesson : lessons) {
        ImGui::PushID(lesson.page);
        if (actionButton(kIconLaunch, tr("Read"))) {
            const std::string url = mkkit::manualUrl(lesson.page);
            if (!SDL_OpenURL(url.c_str())) setStatus(trf("No browser opened. The address: %s", url.c_str()), true);
        }
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::TextUnformatted(tr(lesson.title));
        ImGui::TextDisabled("%s", tr(lesson.summary));
        ImGui::EndGroup();
        ImGui::PopID();
    }

    ImGui::Dummy(ImVec2(0, 8.0f * dpi));
    pageTitle(tr("Sample games"));
    const std::vector<Engine>& engines = m_catalog.engines();
    if (engines.empty()) {
        hint(tr("Sample games come with an engine. Install one first."));
        if (actionButton(kIconSettings, tr("Open Engines"))) showEngines();
    } else {
        const EngineTemplates templates = engineTemplates(engines[0].directory);
        const float width = 240.0f * dpi;
        const ImVec2 picture(width, width * 9.0f / 16.0f);
        float used = 0.0f;
        const float room = ImGui::GetContentRegionAvail().x;
        bool any = false;
        for (int i = 0; i < static_cast<int>(templates.cards.size()); ++i) {
            if (templates.cards[static_cast<size_t>(i)].sample.empty()) continue;
            const TemplateView view = templateView(templates, i);
            if (any && used + width + ImGui::GetStyle().ItemSpacing.x * 2 <= room) ImGui::SameLine(0, ImGui::GetStyle().ItemSpacing.x * 2);
            else used = 0.0f;
            used += width + ImGui::GetStyle().ItemSpacing.x * 2;
            any = true;
            ImGui::PushID(i);
            ImGui::BeginGroup();
            const ImVec2 top = ImGui::GetCursorScreenPos();
            ImDrawList* draw = ImGui::GetWindowDrawList();
            if (SDL_Texture* texture = templateTexture(view.preview))
                draw->AddImageRounded(ImTextureRef(reinterpret_cast<ImTextureID>(texture)), top, ImVec2(top.x + picture.x, top.y + picture.y), ImVec2(0, 0), ImVec2(1, 1),
                                      IM_COL32_WHITE, 8.0f * dpi);
            else draw->AddRectFilled(top, ImVec2(top.x + picture.x, top.y + picture.y), ImGui::GetColorU32(theme::gray(3)), 8.0f * dpi);
            ImGui::Dummy(picture);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
            ImGui::TextUnformatted(view.title);
            ImGui::TextDisabled("%s", view.description);
            ImGui::PopTextWrapPos();
            if (actionButton(kIconAdd, tr("New Project..."))) {
                m_newEngine = 0;
                m_newTemplate = i;
                m_newGenre.clear();
                m_openNew = true;
            }
            ImGui::EndGroup();
            ImGui::PopID();
        }
        if (!any) ImGui::TextDisabled("%s", tr("This engine has no sample games."));
    }

    ImGui::Dummy(ImVec2(0, 8.0f * dpi));
    pageTitle(tr("News"));
    if (releaseIndex().empty()) return hint(tr("No release index yet (MEALKIT_RELEASE_INDEX)."));
    if (m_jobListsReleases || !m_releasesFetched) return hint(tr("Reading..."));
    if (!m_releasesError.empty()) {
        hint(tr("Could not read the release index."));
        if (actionButton(kIconRefresh, tr("Try Again"))) m_releasesFetched = false;
        return;
    }
    // What the releases say they changed: the newest engines, the Manager, then the tools
    int shown = 0;
    const auto item = [&](const std::string& title, const std::string& notes) {
        if (notes.empty()) return;
        ImGui::PushID(title.c_str());
        if (actionButton(kIconOutput, tr("What's New"))) showNotes(title, notes);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(title.c_str());
        ImGui::PopID();
        ++shown;
    };
    int engineCount = 0;
    for (const auto& group : releasesByMinor(m_releases))
        if (engineCount++ < 3) item(trf("Engine %s", group.front()->version.c_str()), group.front()->notes);
    item("MkManager " + m_managerRelease.version, m_managerRelease.notes);
    for (const ToolRowView& row : toolRows())
        if (row.release) item(row.name + " " + row.release->version, row.release->notes);
    if (!shown) hint(tr("Nothing new to show."));
}

static constexpr int kUserTemplate = 1000; // m_newTemplate from here up: m_userTemplates[m_newTemplate - kUserTemplate]

// The gallery (left side of New Project, like the Unity Hub and Unreal project browsers): starting templates first, then sample games.
// Cards fill the width in even columns; a click picks the template, its details and settings are on the right
void App::templateCards(const EngineTemplates& templates) {
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const ImGuiStyle& style = ImGui::GetStyle();
    const float pad = 8.0f * dpi;
    const float width = ImGui::GetContentRegionAvail().x;
    const int columns = std::max(1, static_cast<int>((width + style.ItemSpacing.x) / (ImGui::GetFontSize() * 11.0f + style.ItemSpacing.x)));
    const float cardWidth = (width - style.ItemSpacing.x * (columns - 1)) / columns;
    const ImVec2 picture(cardWidth - pad * 2, (cardWidth - pad * 2) * 9.0f / 16.0f); // the previews are 16:9
    const ImVec2 size(cardWidth, picture.y + pad * 3 + ImGui::GetTextLineHeight());
    ImDrawList* draw = ImGui::GetWindowDrawList();

    std::vector<int> starters, samples;
    for (int i = 0; i < static_cast<int>(templates.cards.size()); ++i) (templates.cards[i].sample.empty() ? starters : samples).push_back(i);
    if (templates.sampleRepos) samples.push_back(static_cast<int>(templates.cards.size()));
    std::vector<const TemplateCard::Text*> genres; // each once, in the order of the engine's list
    for (const TemplateCard& card : templates.cards) {
        const std::string& name = TemplateCard::in(card.genre, "");
        if (!name.empty() && std::none_of(genres.begin(), genres.end(), [&](const auto* g) { return TemplateCard::in(*g, "") == name; })) genres.push_back(&card.genre);
    }
    const auto hasGenre = [&](int i, const std::string& genre) {
        return i < static_cast<int>(templates.cards.size()) && TemplateCard::in(templates.cards[i].genre, "") == genre;
    };
    if (std::none_of(samples.begin(), samples.end(), [&](int i) { return hasGenre(i, m_newGenre); })) m_newGenre.clear(); // another engine was picked

    const auto group = [&](const char* heading, const std::vector<int>& cards, const std::function<void()>& filter) {
        if (cards.empty()) return;
        {
            theme::FontScope font(theme::kBody, true);
            ImGui::TextColored(theme::gray(11), "%s", heading);
        }
        if (filter) filter();
        for (size_t k = 0; k < cards.size(); ++k) {
            const int i = cards[k];
            const TemplateView view = templateView(templates, i);
            if (k % columns != 0) ImGui::SameLine();
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##card", size)) m_newTemplate = i;
            const bool hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const bool selected = m_newTemplate == i;
            const ImVec2 end(pos.x + size.x, pos.y + size.y);
            const ImU32 fill = ImGui::GetColorU32(selected ? theme::gray(5) : hovered ? theme::gray(4) : theme::gray(3));
            draw->AddRectFilled(pos, end, fill, theme::kCardRounding * dpi);
            if (selected) draw->AddRect(pos, end, ImGui::GetColorU32(theme::accent()), theme::kCardRounding * dpi, 0, 2.0f * dpi);
            const ImVec2 top(pos.x + pad, pos.y + pad);
            const ImVec2 bottom(top.x + picture.x, top.y + picture.y);
            if (SDL_Texture* texture = templateTexture(view.preview)) {
                draw->AddImageRounded(ImTextureRef(reinterpret_cast<ImTextureID>(texture)), top, bottom, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE,
                                      6.0f * dpi);
            } else {
                draw->AddRectFilled(top, bottom, ImGui::GetColorU32(theme::gray(2)), 6.0f * dpi);
                const char* mark = view.repo ? (iconFont ? kIconAdd : "+") : (iconFont ? kIconFolder : "");
                theme::FontScope font(theme::kTitle);
                const ImVec2 markSize = ImGui::CalcTextSize(mark);
                draw->AddText(ImVec2(top.x + (picture.x - markSize.x) * 0.5f, top.y + (picture.y - markSize.y) * 0.5f),
                              ImGui::GetColorU32(theme::gray(9)), mark);
            }
            // Name on the left, the sample's locked version on the right of the same line
            const float textY = bottom.y + pad;
            float versionWidth = 0;
            if (!view.version.empty()) {
                versionWidth = ImGui::CalcTextSize(view.version.c_str()).x;
                draw->AddText(ImVec2(bottom.x - versionWidth, textY), ImGui::GetColorU32(theme::gray(10)), view.version.c_str());
                versionWidth += pad;
            }
            const std::string title = ellipsize(view.title, picture.x - versionWidth);
            {
                theme::FontScope font(theme::kBody, true);
                draw->AddText(ImVec2(top.x, textY), ImGui::GetColorU32(selected ? theme::gray(12) : theme::gray(11)), title.c_str());
            }
            if (hovered && title != view.title) ImGui::SetTooltip("%s", view.title);
        }
        ImGui::Dummy(ImVec2(0, pad));
    };
    // The user's own templates (a project kept with [Save as Template...]) come first
    if (!m_userTemplates.empty()) {
    {
        theme::FontScope font(theme::kBody, true);
        ImGui::TextColored(theme::gray(11), "%s", tr("My templates"));
    }
    for (size_t k = 0; k < m_userTemplates.size(); ++k) {
        const UserTemplate& t = m_userTemplates[k];
        const int i = kUserTemplate + static_cast<int>(k);
        if (k % columns != 0) ImGui::SameLine();
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##mine", size)) m_newTemplate = i;
        const bool hovered = ImGui::IsItemHovered();
        if (ImGui::BeginPopupContextItem("##minemenu")) {
            if (ImGui::MenuItem(tr("Show Folder"))) SDL_OpenURL(("file:///" + t.directory).c_str());
            if (ImGui::BeginMenu(tr("Delete Template"))) { // a second step: it can't be brought back
                if (ImGui::MenuItem(trf("Delete %s", t.name.c_str()).c_str())) m_deleteTemplate = t.name;
                ImGui::EndMenu();
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
        const bool selected = m_newTemplate == i;
        const ImVec2 end(pos.x + size.x, pos.y + size.y);
        draw->AddRectFilled(pos, end, ImGui::GetColorU32(selected ? theme::gray(5) : hovered ? theme::gray(4) : theme::gray(3)), theme::kCardRounding * dpi);
        if (selected) draw->AddRect(pos, end, ImGui::GetColorU32(theme::accent()), theme::kCardRounding * dpi, 0, 2.0f * dpi);
        const ImVec2 top(pos.x + pad, pos.y + pad);
        const ImVec2 bottom(top.x + picture.x, top.y + picture.y);
        draw->AddRectFilled(top, bottom, ImGui::GetColorU32(theme::gray(2)), 6.0f * dpi);
        if (SDL_Texture* texture = templateTexture(pathJoin(t.directory, "icon.png"))) { // square: in the middle
            const float left = top.x + (picture.x - picture.y) * 0.5f;
            draw->AddImage(ImTextureRef(reinterpret_cast<ImTextureID>(texture)), ImVec2(left, top.y), ImVec2(left + picture.y, bottom.y));
        } else {
            const char* mark = iconFont ? kIconFolder : "";
            theme::FontScope font(theme::kTitle);
            const ImVec2 markSize = ImGui::CalcTextSize(mark);
            draw->AddText(ImVec2(top.x + (picture.x - markSize.x) * 0.5f, top.y + (picture.y - markSize.y) * 0.5f), ImGui::GetColorU32(theme::gray(9)), mark);
        }
        theme::FontScope font(theme::kBody, true);
        draw->AddText(ImVec2(top.x, bottom.y + pad), ImGui::GetColorU32(selected ? theme::gray(12) : theme::gray(11)), ellipsize(t.name, picture.x).c_str());
    }
    ImGui::Dummy(ImVec2(0, pad));
    }
    group(tr("Templates"), starters, {});
    // The genres of the sample games, as filters: a click shows only that genre and picks its first game
    const auto genreChips = [&] {
        const auto pick = [&](const std::string& label, const std::string& genre) {
            const float width = ImGui::CalcTextSize(label.c_str()).x + ImGui::GetFrameHeight();
            if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + width < ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x && !genre.empty()) ImGui::SameLine();
            bool on = m_newGenre == genre;
            if (!mktool::form::chip((label + "##genre" + genre).c_str(), &on)) return;
            m_newGenre = genre;
            if (genre.empty() || hasGenre(m_newTemplate, genre)) return;
            const auto first = std::find_if(samples.begin(), samples.end(), [&](int i) { return hasGenre(i, genre); });
            if (first != samples.end()) m_newTemplate = *first;
        };
        pick(tr("All"), "");
        for (const TemplateCard::Text* genre : genres) pick(TemplateCard::in(*genre, language()), TemplateCard::in(*genre, ""));
    };
    std::vector<int> shown;
    std::copy_if(samples.begin(), samples.end(), std::back_inserter(shown), [&](int i) { return m_newGenre.empty() || hasGenre(i, m_newGenre); });
    group(tr("Sample games"), shown, genres.size() > 1 ? std::function<void()>(genreChips) : std::function<void()>());
}

// A field label above its field (S2: labels on top, so the fields line up and the names aren't cut)
static void fieldLabel(const char* label) {
    ImGui::Spacing();
    ImGui::TextColored(theme::gray(11), "%s", label);
}

// Source modules to start with, from the registry list of the chosen engine. The engine's own modules aren't here: every project starts with the standard
// ones. sample: the sample game the project is a copy of, whose modules come with it
void App::modulePicker(const Engine& engine, const std::string& sample, float width) {
    fieldLabel(tr("Modules"));
    const auto found = m_moduleLists.find(engine.directory);
    if (found == m_moduleLists.end()) {
        if (!m_job.running())
            m_job.start(quietJob(tr("Module list"), powershellArgs(pathJoin(engine.directory, "tools/module.ps1"), {"search", "-Tsv"}), jobKey({"modules", engine.directory})));
        ImGui::TextDisabled("%s", tr("Reading..."));
        return;
    }
    const mkcontract::ModuleList& list = found->second;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    if (!list.error.empty()) {
        ImGui::TextColored(theme::warning(), "%s", tr("The module list could not be read. Modules can be added later in the editor."));
        ImGui::PopTextWrapPos();
        ImGui::SetItemTooltip("%s", list.error.c_str());
        if (actionButton(kIconRefresh, tr("Try Again"))) m_moduleLists.erase(found);
        return;
    }
    bool any = false;
    for (const mkcontract::RegistryModule& m : list.registry) {
        if (m.version.empty() || mkcontract::hasTag(m.tags, "engine")) continue;
        any = true;
        const bool comes = !sample.empty() && mkcontract::pathExists(pathJoin(engine.directory, "samples/" + sample + "/modules/" + m.name));
        bool on = comes || m_newModules.count(m.name) > 0;
        ImGui::BeginDisabled(comes);
        if (checkbox(((m.title.empty() ? m.name : m.title) + "##" + m.name).c_str(), &on)) {
            if (on) m_newModules.insert(m.name);
            else m_newModules.erase(m.name);
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s %s\n%s", m.name.c_str(), m.version.c_str(), comes ? tr("Comes with this template") : tr("Its page in modules/ says how to connect it to the game"));
        ImGui::Indent(ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::PushTextWrapPos(ImGui::GetWindowContentRegionMax().x);
        ImGui::TextDisabled("%s", m.summary.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Unindent(ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x);
    }
    if (!any) ImGui::TextDisabled("%s", tr("No modules for this engine yet."));
    ImGui::PopTextWrapPos();
}

// A PC with no engine yet: the newest release installs from here, so New Project isn't a dead end
void App::noEngineYet() {
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(tr("A project needs the MealKit engine, and this PC has none yet."));
    ImGui::PopTextWrapPos();
    const Release* newest = m_releases.empty() ? nullptr : &m_releases.front();
    for (const Release& r : m_releases)
        if (versionLess(newest->version, r.version)) newest = &r;
    if (newest) {
        const JobState state = jobState(jobKey({"engine", newest->version}));
        if (state != JobState::None) ImGui::TextDisabled("%s", jobStateText(state).c_str());
        else if (actionButton(kIconDownload, trf("Install Engine %s", newest->version.c_str()), true)) {
            ImGui::CloseCurrentPopup(); // the install runs in the strip below; New Project has the engine when it is done
            requestEngineInstall(*newest);
        }
    } else if (!releaseIndex().empty() && (m_jobListsReleases || !m_releasesFetched)) {
        ImGui::TextDisabled("%s", tr("Reading..."));
    }
    if (actionButton(kIconSettings, tr("Open Engines"))) {
        ImGui::CloseCurrentPopup();
        showEngines(); // install another version, or add an engine folder of your own
    }
}

// New Project, laid out like the Unity Hub / Unreal project browser: the template gallery on the left, the chosen template's
// preview with the project settings on the right, and [Create Project] always visible at the bottom right
void App::newProjectPopup() {
    if (m_openNew) {
        ImGui::OpenPopup("##new");
        m_openNew = false;
    }
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 popupSize(std::min(viewport->WorkSize.x * 0.92f, 1280.0f * dpi), std::min(viewport->WorkSize.y * 0.9f, 820.0f * dpi));
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(popupSize, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f * dpi, 16.0f * dpi));
    const bool open = ImGui::BeginPopupModal("##new", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (!open) return;
    const bool appearing = ImGui::IsWindowAppearing();
    if (appearing) m_userTemplates = userTemplates();
    if (!m_deleteTemplate.empty()) {
        std::error_code ec;
        std::filesystem::remove_all(mkcontract::pathOf(pathJoin(templatesRoot(), std::exchange(m_deleteTemplate, {}))), ec);
        m_userTemplates = userTemplates();
        if (m_newTemplate >= kUserTemplate) m_newTemplate = 0;
    }

    // Title line with the close button on the right
    {
        theme::FontScope font(theme::kSubtitle, true);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr("New Project"));
    }
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - ImGui::GetFrameHeight());
    bool close = iconButton(kIconCancel, tr("Close"));
    ImGui::Spacing();

    const std::vector<Engine>& engines = m_catalog.engines();
    if (m_newEngine >= static_cast<int>(engines.size())) m_newEngine = 0;
    const EngineTemplates templates = engines.empty() ? EngineTemplates{} : engineTemplates(engines[m_newEngine].directory);
    const int cardCount = static_cast<int>(templates.cards.size());
    const int repoCard = templates.sampleRepos ? cardCount : -1;
    const UserTemplate* mine = m_newTemplate >= kUserTemplate && m_newTemplate - kUserTemplate < static_cast<int>(m_userTemplates.size())
                                   ? &m_userTemplates[static_cast<size_t>(m_newTemplate - kUserTemplate)] : nullptr;
    if (!mine && (m_newTemplate < 0 || m_newTemplate > (repoCard >= 0 ? repoCard : cardCount - 1))) m_newTemplate = 0;
    const bool repoMode = m_newTemplate == repoCard;

    const float footer = ImGui::GetFrameHeight() + style.ItemSpacing.y * 2 + 12.0f * dpi;
    const float bodyHeight = ImGui::GetContentRegionAvail().y - footer;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float detailWidth = std::clamp(avail * 0.36f, 320.0f * dpi, 440.0f * dpi);

    // Left: the gallery
    ImGui::BeginChild("##gallery", ImVec2(avail - detailWidth - style.ItemSpacing.x * 2, bodyHeight));
    if (engines.empty()) noEngineYet();
    else if (templates.cards.empty() && !templates.sampleRepos) ImGui::TextDisabled("%s", tr("This engine has no project templates."));
    else templateCards(templates);
    ImGui::EndChild();
    ImGui::SameLine(0, style.ItemSpacing.x * 2);

    // Right: the chosen template, then the project settings
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::gray(2));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, theme::kCardRounding * dpi);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * dpi, 16.0f * dpi));
    ImGui::BeginChild("##details", ImVec2(detailWidth, bodyHeight), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    const float fieldWidth = ImGui::GetContentRegionAvail().x;
    if (mine) {
        {
            theme::FontScope font(theme::kBodyLarge, true);
            ImGui::TextWrapped("%s", mine->name.c_str());
        }
        ImGui::PushStyleColor(ImGuiCol_Text, theme::gray(11));
        ImGui::TextWrapped("%s", trf("Your template, made with engine %s. Right-click its card to delete it.", mine->engineVersion.c_str()).c_str());
        ImGui::PopStyleColor();
        ImGui::Spacing();
        ImGui::Separator();
    } else if (!engines.empty() && (cardCount > 0 || repoCard >= 0)) {
        const TemplateView view = templateView(templates, m_newTemplate);
        // The preview keeps 16:9 but takes at most a third of the panel height, so the settings stay in view without scrolling
        const float pictureHeight = std::min(fieldWidth * 9.0f / 16.0f, bodyHeight * 0.2f);
        const ImVec2 picture(pictureHeight * 16.0f / 9.0f, pictureHeight);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (fieldWidth - picture.x) * 0.5f);
        const ImVec2 top = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        if (SDL_Texture* texture = templateTexture(view.preview))
            draw->AddImageRounded(ImTextureRef(reinterpret_cast<ImTextureID>(texture)), top, ImVec2(top.x + picture.x, top.y + picture.y), ImVec2(0, 0),
                                  ImVec2(1, 1), IM_COL32_WHITE, 8.0f * dpi);
        else draw->AddRectFilled(top, ImVec2(top.x + picture.x, top.y + picture.y), ImGui::GetColorU32(theme::gray(3)), 8.0f * dpi);
        ImGui::Dummy(picture);
        ImGui::Spacing();
        {
            theme::FontScope font(theme::kBodyLarge, true);
            ImGui::TextWrapped("%s", view.title);
        }
        if (!view.version.empty()) ImGui::TextColored(theme::gray(10), "%s", view.version.c_str());
        ImGui::PushStyleColor(ImGuiCol_Text, theme::gray(11));
        ImGui::TextWrapped("%s", view.description);
        ImGui::PopStyleColor();
        ImGui::Spacing();
        ImGui::Separator();
    }

    fieldLabel(tr("Name"));
    if (appearing) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(fieldWidth);
    ImGui::InputText("##name", m_newName, sizeof(m_newName));
    const bool nameOk = validGameName(m_newName);
    if (!nameOk) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::danger());
        ImGui::TextWrapped("%s", tr("Start with a letter; letters, digits and _ only (it becomes the exe name)."));
        ImGui::PopStyleColor();
    }

    fieldLabel(tr("Location"));
    ImGui::SetNextItemWidth(fieldWidth - ImGui::GetFrameHeight() - style.ItemSpacing.x);
    ImGui::InputText("##location", m_newLocation, sizeof(m_newLocation));
    ImGui::SameLine();
    if (iconButton(kIconFolder, tr("Location"))) pickFolder(2);

    if (!engines.empty() && !mine) {
        fieldLabel(tr("Engine"));
        ImGui::SetNextItemWidth(fieldWidth);
        if (ImGui::BeginCombo("##engine", engines[m_newEngine].version.c_str())) {
            for (int i = 0; i < static_cast<int>(engines.size()); ++i) {
                ImGui::PushID(i);
                if (ImGui::Selectable(engines[i].version.c_str(), i == m_newEngine)) m_newEngine = i;
                ImGui::SameLine();
                ImGui::TextDisabled("%s", engines[i].directory.c_str());
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("%s", engines[m_newEngine].directory.c_str());
    }

    if (repoMode) {
        fieldLabel(tr("Sample repo"));
        ImGui::SetNextItemWidth(fieldWidth);
        ImGui::InputTextWithHint("##repo", tr("git address or folder of a sample repo"), m_newSampleRepo, sizeof(m_newSampleRepo));
    }

    const std::string sample = m_newTemplate < cardCount ? templates.cards[static_cast<size_t>(m_newTemplate)].sample : std::string();
    if (!engines.empty() && !mine && templates.modules) modulePicker(engines[m_newEngine], sample, fieldWidth);

    // Focusing the name field scrolls the panel to it; keep the preview in view for the first frames instead
    static int topFrames = 0;
    if (appearing) topFrames = 3;
    if (topFrames > 0) {
        ImGui::SetScrollY(0);
        --topFrames;
    }
    ImGui::EndChild();

    // Footer: where the project goes (or why it can't be made) on the left, the buttons on the right
    ImGui::Dummy(ImVec2(0, 4.0f * dpi));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, 4.0f * dpi));
    const std::string target = pathJoin(m_newLocation, m_newName);
    const bool exists = m_newName[0] && m_newLocation[0] && mkcontract::pathExists(target);
    const bool canCreate = nameOk && !exists && !engines.empty() && m_newLocation[0] && (!repoMode || m_newSampleRepo[0]);

    const float buttons = actionWidth(kIconAdd, tr("Create Project")) + ImGui::CalcTextSize("  ").x;
    // Only a problem is worth a line here: the folder is the Location field above, and [x] / Esc already close the dialog
    const float lineWidth = ImGui::GetContentRegionAvail().x - buttons - style.ItemSpacing.x * 2;
    ImGui::AlignTextToFramePadding();
    if (exists) ImGui::TextColored(theme::warning(), "%s", ellipsize(trf("%s already exists. Choose another name or location.", target.c_str()), lineWidth).c_str());
    else if (!m_newLocation[0]) ImGui::TextColored(theme::warning(), "%s", tr("Choose a location."));
    else ImGui::NewLine();
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - buttons);
    ImGui::BeginDisabled(!canCreate);
    const bool enter = mkkit::confirmPressed();
    const bool create = (actionButton(kIconAdd, tr("Create Project"), true) || enter) && canCreate;
    if (create && mine) { // a copy under the new name
        saveProjectLocation(m_newLocation);
        if (startJob(jobSpec(tr("New project"), {managerExe(), "--duplicate", mine->directory, "--name", m_newName, "--path", m_newLocation}, mkkit::StopMode::Ask,
                             jobKey({"duplicate", target}))))
            m_jobAdd = target;
        close = true;
    } else if (create) {
        saveProjectLocation(m_newLocation);
        const Engine& engine = engines[m_newEngine];
        std::vector<std::string> args = {"-Name", m_newName, "-Path", m_newLocation};
        if (repoMode) args.insert(args.end(), {"-Template", m_newSampleRepo});
        else if (m_newTemplate < cardCount && templates.cards[m_newTemplate].id != "arena") args.insert(args.end(), {"-Template", templates.cards[m_newTemplate].id});
        std::string modules;
        const auto list = m_moduleLists.find(engine.directory);
        if (templates.modules && list != m_moduleLists.end())
            for (const mkcontract::RegistryModule& m : list->second.registry) // in the list's order, only what this engine has
                if (!m.version.empty() && m_newModules.count(m.name) > 0 &&
                    (sample.empty() || !mkcontract::pathExists(pathJoin(engine.directory, "samples/" + sample + "/modules/" + m.name))))
                    modules += (modules.empty() ? "" : ",") + m.name;
        if (!modules.empty()) args.insert(args.end(), {"-Modules", modules});
        // Ask: the script then says which step it is at (MKKIT_JOB). Engines before 0.9.75 don't, so their last line stands for it
        mkkit::JobSpec spec = jobSpec(tr("New project"), powershellArgs(pathJoin(engine.directory, "tools/new_project.ps1"), args), mkkit::StopMode::Ask, "newproject");
        if (versionLess(engine.version, "0.9.75"))
            spec.readProgress = [](const std::string& line, mkkit::JobProgress& progress) {
                progress.what = trimmedCopy(line.c_str());
                return !progress.what.empty();
            };
        if (startJob(std::move(spec))) m_jobAdd = target;
        m_newModules.clear();
        close = true;
    }
    ImGui::EndDisabled();
    if (close || mkkit::cancelPressed()) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace mkmanager
