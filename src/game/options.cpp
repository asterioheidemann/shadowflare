// The Settings Menu (Esc in the game, Options on the title menu) and the
// Help window (H), laid out after the original's: each row names a setting
// with its choices to the right, the chosen one bright. Rows the engine
// cannot do yet are shown dimmed. They are carved stone, iron and bronze
// (render/stone.h) like the game's other windows. A second tab, ours, holds
// debug options and cheats; original mode turns the cheats off.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>

#include "core/log.h"
#include "game/game.h"
#include "render/tiny_font.h"

namespace sf {

namespace {

// The menu, laid out by optionsLayout: a stone window in the middle of the
// screen, as high as its rows need.
constexpr int kPanelX = 80, kPanelWidth = 480, kPanelMost = 464;
constexpr int kHeaderHeight = 40;
constexpr int kWellX = kPanelX + 60, kWellWidth = kPanelWidth - 74;  // the groups' names are left of the wells
constexpr int kWellPad = 2, kWellGap = 7;
constexpr int kRowMost = 18, kRowLeast = 14;
constexpr int kPlateHeight = 16, kPlateStep = 23, kPlateGap = 10;
constexpr int kNoteHeight = 22;
constexpr int kChoicesX = kWellX + 158;
constexpr int kChoiceGap = 12;
constexpr int kSliderWidth = 180;
constexpr int kTextHeight = 12;

// The colours of the game's own windows: bronze names and pale values.
const SDL_Color kTitle{255, 214, 120, 255};
const SDL_Color kLabel{206, 176, 120, 255};
const SDL_Color kGroup{184, 146, 84, 255};
const SDL_Color kOn{255, 255, 255, 255};
const SDL_Color kOff{118, 102, 78, 255};
const SDL_Color kDimmed{74, 68, 62, 255};

void fill(SDL_Renderer* renderer, const SDL_Rect& r, SDL_Color c) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(renderer, &r);
}

// Torchlight on what is chosen.
void light(SDL_Renderer* renderer, const SDL_Rect& r) { fill(renderer, r, {255, 176, 72, 56}); }

bool on(const SDL_Rect& r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

constexpr int kTabGap = 14, kTabPad = 16;

const char* optionsTabName(int tab, bool inGame) { return tab == 1 ? "DEBUG" : inGame ? "SETTINGS MENU" : "OPTIONS"; }

constexpr const char* kTargetLabels[Settings::kTargetCount] = {"ENEM", "ITEM", "OBJ.", "PEOP", "COMP"};

}  // namespace

std::vector<Game::OptionRow> Game::optionRows() const {
    using R = OptionRow;
    // A new debug option or cheat is a row here, with its label, its
    // choices or stepper text, what setOption or stepOption does with it,
    // and a field in Settings. A cheat must do nothing in original mode.
    if (optionsTab_ == OptionsTab::Debug) return {R::XpRate, R::Luck, R::GoldRate, R::UnlockGates, R::UnlockStorage, R::UnlockMagic, R::NoClip, R::InvincibleCompanion, R::ShowFps};
    // Rows of a group (optionGroup) go together. First the picture's, with
    // the screen's own at the top.
    std::vector<R> rows{R::ScreenMode, R::Widescreen};
    // Only with the original files and our art to draw them with.
    if (canSwapArt()) rows.push_back(R::Art);
    rows.insert(rows.end(), {R::SeeThroughPlayer, R::SeeThroughShadows, R::Darkness, R::MiniMap, R::SaveImage,  //
                             R::ClickRange, R::ClickSize, R::ClickPriority,                         //
                             R::EffectVolume, R::MusicVolume,                                       //
                             R::OriginalMode, R::Autosave, R::DamageNumbers, R::Controller});
    if (optionsInGame_) {
        rows.insert(rows.end(), {R::MissionList, R::Map, R::Help, R::SaveAndTitle, R::SaveAndExit});
        // Ours: quits without saving. The original's menu has no such row,
        // so original mode leaves it out.
        if (!originalMode()) rows.push_back(R::Exit);
    } else {
        rows.insert(rows.end(), {R::Help, R::Back});
    }
    return rows;
}

bool Game::optionEnabled(OptionRow row) const {
    switch (row) {
        // Not in the engine yet.
        case OptionRow::SaveImage: return false;
        case OptionRow::MissionList:
        case OptionRow::Map: return world_.map && player_;
        case OptionRow::SaveAndTitle:
        case OptionRow::SaveAndExit: return world_.map && player_;
        case OptionRow::ClickSize: return settings_.clickRange;
        // Ours, so original mode turns it off.
        case OptionRow::Autosave:
        case OptionRow::DamageNumbers:
        case OptionRow::MiniMap:
        case OptionRow::Widescreen: return !originalMode();
        // Cheats are ours, so original mode turns them off.
        case OptionRow::XpRate:
        case OptionRow::Luck:
        case OptionRow::GoldRate:
        case OptionRow::NoClip:
        case OptionRow::InvincibleCompanion: return !originalMode();
        // Only in a game, and dimmed once every gate is found.
        case OptionRow::UnlockGates: {
            if (originalMode() || !world_.map || !player_) return false;
            const auto named = std::count_if(warpGates_.list.begin(), warpGates_.list.end(),
                                             [](const WarpGates::Gate& g) { return !g.name.empty(); });
            return static_cast<std::size_t>(named) > warpGatesFound().size();
        }
        // Only in a game, and dimmed once every page is open.
        case OptionRow::UnlockStorage: {
            if (originalMode() || !world_.map || !player_) return false;
            for (int page = 0; page < kGiantStoragePages; ++page)
                if (!giantPageOpen(page)) return true;
            return false;
        }
        // Only in a game, and dimmed once the hero knows them all.
        case OptionRow::UnlockMagic:
            return !originalMode() && world_.map && player_ && !spells_.unlearned(magic_, career_.history, career_.current).empty();
        default: return true;
    }
}

const char* Game::optionLabel(OptionRow row) {
    switch (row) {
        case OptionRow::ScreenMode: return "Screen Mode at Start";
        case OptionRow::SeeThroughPlayer: return "Semi-transparent Player";
        case OptionRow::SeeThroughShadows: return "Semi-transparent Shadow";
        case OptionRow::Darkness: return "Display Darkness";
        case OptionRow::SaveImage: return "Save Image at Game End";
        case OptionRow::ClickRange: return "Click Range";
        case OptionRow::ClickSize: return "Click Range Size";
        case OptionRow::ClickPriority: return "Click Priority";
        case OptionRow::EffectVolume: return "Eff. Volume";
        case OptionRow::MusicVolume: return "BGM Volume";
        case OptionRow::OriginalMode: return "Original Mode";
        case OptionRow::Autosave: return "Autosave in Town";
        case OptionRow::DamageNumbers: return "Damage Numbers";
        case OptionRow::Widescreen: return "Widescreen";
        case OptionRow::MiniMap: return "Minimap";
        case OptionRow::Controller: return "Controller Buttons";
        case OptionRow::Art: return "Art";
        case OptionRow::MissionList: return "Mission List";
        case OptionRow::Map: return "Map";
        case OptionRow::Help: return "Help";
        case OptionRow::SaveAndTitle: return "Save and Return to Title";
        case OptionRow::SaveAndExit: return "Save and Exit";
        case OptionRow::Exit: return "Exit";
        case OptionRow::Back: return "Back";
        case OptionRow::XpRate: return "Experience Rate";
        case OptionRow::Luck: return "Luck";
        case OptionRow::GoldRate: return "Gold Rate";
        case OptionRow::UnlockGates: return "Unlock All Gates";
        case OptionRow::UnlockStorage: return "Unlock All Storage";
        case OptionRow::UnlockMagic: return "Unlock All Magic";
        case OptionRow::NoClip: return "No Clip";
        case OptionRow::InvincibleCompanion: return "Invincible Companion";
        case OptionRow::ShowFps: return "Show FPS";
    }
    return "";
}

const char* Game::optionGroup(OptionRow row) {
    switch (row) {
        case OptionRow::ScreenMode:
        case OptionRow::Widescreen:
        case OptionRow::Art:
        case OptionRow::SeeThroughPlayer:
        case OptionRow::SeeThroughShadows:
        case OptionRow::Darkness:
        case OptionRow::MiniMap:
        case OptionRow::SaveImage: return "Image";
        case OptionRow::ClickRange:
        case OptionRow::ClickSize:
        case OptionRow::ClickPriority: return "Mouse";
        case OptionRow::EffectVolume:
        case OptionRow::MusicVolume: return "Sound";
        case OptionRow::OriginalMode:
        case OptionRow::Autosave:
        case OptionRow::DamageNumbers:
        case OptionRow::Controller: return "Game";
        case OptionRow::XpRate:
        case OptionRow::Luck:
        case OptionRow::GoldRate: return "Rates";
        case OptionRow::UnlockGates:
        case OptionRow::UnlockStorage:
        case OptionRow::UnlockMagic: return "Unlock";
        case OptionRow::NoClip:
        case OptionRow::InvincibleCompanion:
        case OptionRow::ShowFps: return "Other";
        case OptionRow::MissionList:
        case OptionRow::Map:
        case OptionRow::Help:
        case OptionRow::SaveAndTitle:
        case OptionRow::SaveAndExit:
        case OptionRow::Exit:
        case OptionRow::Back: return nullptr;
    }
    return nullptr;
}

// The words to pick from on a row, and which one is chosen; none for the
// volume sliders and the rows that do something when chosen.
std::vector<std::string> Game::optionChoices(OptionRow row, int& chosen) const {
    auto onOff = [&](bool on) {
        chosen = on ? 0 : 1;
        return std::vector<std::string>{"ON", "OFF"};
    };
    switch (row) {
        case OptionRow::ScreenMode:
            chosen = settings_.fullScreen ? 1 : 0;
            return {"WINDOW", "FULL"};
        case OptionRow::SeeThroughPlayer: return onOff(settings_.seeThroughPlayer);
        case OptionRow::SeeThroughShadows: return onOff(settings_.seeThroughShadows);
        case OptionRow::Darkness: return onOff(settings_.darkness);
        case OptionRow::SaveImage: return onOff(settings_.saveImageAtEnd);
        case OptionRow::ClickRange: return onOff(settings_.clickRange);
        case OptionRow::OriginalMode: return onOff(originalMode());
        case OptionRow::NoClip: return onOff(noClip());
        case OptionRow::InvincibleCompanion: return onOff(invincibleCompanion());
        case OptionRow::ShowFps: return onOff(settings_.showFps);
        case OptionRow::Autosave: return onOff(settings_.autosave && !originalMode());
        case OptionRow::DamageNumbers: return onOff(settings_.damageNumbers && !originalMode());
        case OptionRow::MiniMap: return onOff(settings_.miniMap && !originalMode());
        case OptionRow::Widescreen: return onOff(settings_.widescreen && !originalMode());
        case OptionRow::Art:
            chosen = ourArt() ? 1 : 0;
            return {"ORIGINAL", "OURS"};
        case OptionRow::ClickSize:
            chosen = settings_.clickSize;
            return {"MINI", "SMAL", "NORM", "LARG", "MAX."};
        case OptionRow::ClickPriority: {
            // In priority order; the first is the one that wins.
            std::vector<std::string> names;
            for (const int t : settings_.clickPriority) names.emplace_back(kTargetLabels[t]);
            chosen = 0;
            return names;
        }
        default: chosen = -1; return {};
    }
}

bool Game::optionIsSlider(OptionRow row) { return row == OptionRow::EffectVolume || row == OptionRow::MusicVolume; }

bool Game::optionIsStepper(OptionRow row) {
    return row == OptionRow::XpRate || row == OptionRow::Luck || row == OptionRow::GoldRate;
}

std::string Game::optionStepperText(OptionRow row) const {
    switch (row) {
        case OptionRow::XpRate: {
            const int rate = xpRate();
            std::string text = std::format("{}X", rate / 100);
            if (originalMode()) text += "  (ORIGINAL MODE)";
            return text;
        }
        case OptionRow::Luck: {
            std::string text = std::format("{}X UNIQUE ITEMS", luck() / 100);
            if (originalMode()) text += "  (ORIGINAL MODE)";
            return text;
        }
        case OptionRow::GoldRate: {
            std::string text = std::format("{}X", goldRate() / 100);
            if (originalMode()) text += "  (ORIGINAL MODE)";
            return text;
        }
        default: return {};
    }
}

// Moves a stepper row `by` steps; with `wrap`, past the end goes back to
// the start (Enter), else it stops there (the arrows).
void Game::stepOption(OptionRow row, int by, bool wrap) {
    if (!optionEnabled(row)) return;
    switch (row) {
        case OptionRow::XpRate: {
            const auto& rates = Settings::kXpRates;
            const int count = static_cast<int>(rates.size());
            const int at = static_cast<int>(std::ranges::find(rates, Settings::clampXpRate(settings_.xpRate)) - rates.begin());
            const int next = wrap ? (at + by + count) % count : std::clamp(at + by, 0, count - 1);
            const int rate = rates[static_cast<std::size_t>(next)];
            if (rate == settings_.xpRate) return;
            settings_.xpRate = rate;
            log::info("Experience rate {}%", rate);
            break;
        }
        case OptionRow::Luck: {
            const auto& rates = Settings::kLuckRates;
            const int count = static_cast<int>(rates.size());
            const int at = static_cast<int>(std::ranges::find(rates, Settings::clampLuck(settings_.luck)) - rates.begin());
            const int next = wrap ? (at + by + count) % count : std::clamp(at + by, 0, count - 1);
            const int luck = rates[static_cast<std::size_t>(next)];
            if (luck == settings_.luck) return;
            settings_.luck = luck;
            log::info("Luck {}%", luck);
            break;
        }
        case OptionRow::GoldRate: {
            const auto& rates = Settings::kGoldRates;
            const int count = static_cast<int>(rates.size());
            const int at = static_cast<int>(std::ranges::find(rates, Settings::clampGoldRate(settings_.goldRate)) - rates.begin());
            const int next = wrap ? (at + by + count) % count : std::clamp(at + by, 0, count - 1);
            const int rate = rates[static_cast<std::size_t>(next)];
            if (rate == settings_.goldRate) return;
            settings_.goldRate = rate;
            log::info("Gold rate {}%", rate);
            break;
        }
        default: return;
    }
    playSound(0x37);
    saveSettings();
}

void Game::switchOptionsTab(int by) {
    const int count = static_cast<int>(OptionsTab::Count);
    optionsTab_ = static_cast<OptionsTab>((static_cast<int>(optionsTab_) + by + count) % count);
    optionsChoice_ = 0;
    optionsDrag_ = -1;
    playSound(0x37);
}

// The tabs are two plates side by side, centred at the top.
std::array<SDL_Rect, 2> Game::optionsTabRects(const SDL_Rect& panel) {
    const int first = uiTextWidth(optionsTabName(0, optionsInGame_)) + 2 * kTabPad;
    const int second = uiTextWidth(optionsTabName(1, optionsInGame_)) + 2 * kTabPad;
    const int x = panel.x + (panel.w - first - kTabGap - second) / 2, y = panel.y + 13;
    return {SDL_Rect{x, y, first, kPlateHeight}, SDL_Rect{x + first + kTabGap, y, second, kPlateHeight}};
}

Game::OptionsLayout Game::optionsLayout() {
    const auto rows = optionRows();
    const auto groupOf = [&](std::size_t i) { return i < rows.size() ? optionGroup(rows[i]) : nullptr; };
    // The plates' lines: what opens a window, then what leaves the game.
    std::array<std::vector<std::size_t>, 2> lines;
    int settings = 0, wells = 0;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (!groupOf(i)) {
            const auto row = rows[i];
            lines[row == OptionRow::SaveAndTitle || row == OptionRow::SaveAndExit || row == OptionRow::Exit].push_back(i);
            continue;
        }
        ++settings;
        if (i == 0 || groupOf(i - 1) != groupOf(i)) ++wells;
    }
    const auto plateLines = static_cast<int>(std::ranges::count_if(lines, [](const auto& l) { return !l.empty(); }));
    const int around = kHeaderHeight + wells * (2 * kWellPad + kWellGap) + plateLines * kPlateStep + kNoteHeight;
    const int rowHeight = std::clamp((kPanelMost - around) / std::max(1, settings), kRowLeast, kRowMost);

    OptionsLayout out;
    out.rows.resize(rows.size());
    out.plate.resize(rows.size());
    const int height = around + settings * rowHeight;
    out.panel = {kPanelX, (kScreenHeight - height) / 2, kPanelWidth, height};
    out.stone.width = kPanelWidth;
    out.stone.height = height;
    const auto carve = [&](StonePart::Kind kind, SDL_Rect at) {
        at.x -= out.panel.x;
        at.y -= out.panel.y;
        out.stone.parts.push_back({kind, at});
    };
    for (const SDL_Rect& tab : optionsTabRects(out.panel)) carve(StonePart::Kind::Plate, tab);

    int y = out.panel.y + kHeaderHeight;
    for (std::size_t i = 0; groupOf(i);) {
        SDL_Rect well{kWellX, y, kWellWidth, 2 * kWellPad};
        const char* group = groupOf(i);
        for (; groupOf(i) == group; ++i) {
            out.rows[i] = {well.x + kWellPad, well.y + well.h - kWellPad, well.w - 2 * kWellPad, rowHeight};
            well.h += rowHeight;
        }
        carve(StonePart::Kind::Well, well);
        out.titles.push_back({group, kPanelX + 34, well.y + (well.h - kTextHeight) / 2});
        y += well.h + kWellGap;
    }
    y += 2;
    for (const auto& line : lines) {
        if (line.empty()) continue;
        // As wide as the wells and the names beside them, shared out by
        // how long the words are.
        const int across = kPanelWidth - 32, gaps = static_cast<int>(line.size() - 1) * kPlateGap;
        int words = 0;
        for (const auto i : line) words += uiTextWidth(optionLabel(rows[i]));
        const int spare = (across - gaps - words) / static_cast<int>(line.size());
        int x = kPanelX + 16;
        for (const auto i : line) {
            const int w = i == line.back() ? kPanelX + 16 + across - x : uiTextWidth(optionLabel(rows[i])) + spare;
            out.rows[i] = {x, y, w, kPlateHeight};
            out.plate[i] = true;
            carve(StonePart::Kind::Plate, out.rows[i]);
            x += w + kPlateGap;
        }
        y += kPlateStep;
    }
    out.noteY = out.panel.y + height - kNoteHeight;
    return out;
}

void Game::drawStone(const StoneWindow& window, int x, int y) {
    auto it = std::ranges::find_if(stones_, [&](const auto& s) { return sameStone(s.first, window); });
    if (it == stones_.end()) {
        // Few are ever open: the menu's two tabs, its question and the
        // screens it leads to.
        if (stones_.size() >= 8) stones_.erase(stones_.begin());
        stones_.emplace_back(window, TexturePtr(makeTexture(renderer_, carveStone(window))));
        it = stones_.end() - 1;
    }
    const SDL_Rect at{x, y, window.width, window.height};
    if (it->second) SDL_RenderCopy(renderer_, it->second.get(), nullptr, &at);
    else fill(renderer_, at, {42, 40, 47, 255});
}

void Game::carvedText(int x, int y, std::string_view text, SDL_Color color) {
    uiText(x + 1, y + 1, text, {0, 0, 0, 255});
    uiText(x, y, text, color);
}

void Game::carvedTextCentred(int x, int y, std::string_view text, SDL_Color color) {
    carvedText(x - uiTextWidth(text) / 2, y, text, color);
}

void Game::openOptions(bool inGame) {
    optionsOpen_ = true;
    optionsInGame_ = inGame;
    optionsChoice_ = 0;
    optionsTab_ = OptionsTab::Settings;
    optionsDrag_ = -1;
    mouseHeld_ = false;
    walkTarget_.reset();
    attackTarget_.reset();
}

void Game::closeOptions() {
    optionsOpen_ = false;
    padRemap_.reset();
    saveQuestion_.reset();
}

void Game::setSettingsFile(std::string path) {
    settingsFile_ = std::move(path);
    std::ifstream in(settingsFile_, std::ios::binary);
    if (!in) return;
    std::stringstream text;
    text << in.rdbuf();
    settings_ = Settings::parse(text.str());
    setOriginalMode(settings_.originalMode);
    setOurArt(settings_.ourArt);
    if (settings_.widescreen) applyWindowShape();
    applyScreenMode();
    log::info("Options from {}", settingsFile_);
}

void Game::saveSettings() {
    if (settingsFile_.empty()) return;
    std::ofstream out(settingsFile_, std::ios::binary | std::ios::trunc);
    out << settings_.write();
    if (!out) log::warn("Could not write {}", settingsFile_);
}

void Game::applyScreenMode() {
    if (SDL_Window* window = SDL_RenderGetWindow(renderer_)) {
        SDL_SetWindowFullscreen(window, settings_.fullScreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    }
}

// Turned on, the window becomes 16:9, and turned off 4:3, as high as it was
// or as big as fits the screen. A full-screen or maximized one is left alone:
// the view takes its shape.
void Game::applyWindowShape() {
#ifndef __EMSCRIPTEN__  // the page decides there
    SDL_Window* window = SDL_RenderGetWindow(renderer_);
    if (!window || (SDL_GetWindowFlags(window) & (SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_MAXIMIZED))) return;
    const int across = settings_.widescreen ? 16 : 4, down = settings_.widescreen ? 9 : 3;
    int w = 0, h = 0;
    SDL_GetWindowSize(window, &w, &h);
    w = h * across / down;
    SDL_Rect room{};
    if (const int display = SDL_GetWindowDisplayIndex(window); display >= 0 && SDL_GetDisplayUsableBounds(display, &room) == 0 && w > room.w) {
        w = room.w;
        h = w * down / across;
    }
    SDL_SetWindowSize(window, w, h);
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
#endif
}

// Picks choice `index` on a row (or the slider value).
void Game::setOption(OptionRow row, int index) {
    if (!optionEnabled(row)) return;
    // Every choice clicks, even one already set; the sliders are silent (0x4103c0).
    if (!optionIsSlider(row)) playSound(0x37);
    switch (row) {
        case OptionRow::ScreenMode:
            settings_.fullScreen = index == 1;
            applyScreenMode();
            break;
        case OptionRow::SeeThroughPlayer: settings_.seeThroughPlayer = index == 0; break;
        case OptionRow::SeeThroughShadows: settings_.seeThroughShadows = index == 0; break;
        case OptionRow::Darkness: settings_.darkness = index == 0; break;
        case OptionRow::SaveImage: settings_.saveImageAtEnd = index == 0; break;
        case OptionRow::ClickRange: settings_.clickRange = index == 0; break;
        case OptionRow::ClickSize: settings_.clickSize = std::clamp(index, 0, Settings::kClickSizes - 1); break;
        case OptionRow::ClickPriority:
            if (index >= 0 && index < Settings::kTargetCount) {
                settings_.putFirst(settings_.clickPriority[static_cast<std::size_t>(index)]);
            }
            break;
        case OptionRow::EffectVolume:
        case OptionRow::MusicVolume: {
            // Music follows its slider as it plays (tickMusic); effects take
            // theirs when they start. Dragging only saves when it moves a step.
            int& volume = row == OptionRow::EffectVolume ? settings_.effectVolume : settings_.musicVolume;
            const int to = std::clamp(index, 0, Settings::kMaxVolume);
            if (to == volume) return;
            volume = to;
            break;
        }
        case OptionRow::OriginalMode:
            settings_.originalMode = index == 0;
            setOriginalMode(settings_.originalMode);
            log::info("Original mode {}", originalMode() ? "on" : "off");
            break;
        case OptionRow::NoClip: settings_.noClip = index == 0; break;
        case OptionRow::InvincibleCompanion: settings_.invincibleCompanion = index == 0; break;
        case OptionRow::ShowFps: settings_.showFps = index == 0; break;
        case OptionRow::Autosave: settings_.autosave = index == 0; break;
        case OptionRow::DamageNumbers: settings_.damageNumbers = index == 0; break;
        case OptionRow::MiniMap: settings_.miniMap = index == 0; break;
        case OptionRow::Widescreen:
            if (settings_.widescreen == (index == 0)) break;
            settings_.widescreen = index == 0;
            applyWindowShape();
            break;
        case OptionRow::Art:
            settings_.ourArt = index == 1;
            setOurArt(settings_.ourArt);
            break;
        default: return;
    }
    saveSettings();
}

void Game::chooseOption(OptionRow row) {
    if (!optionEnabled(row)) return;
    // Going ahead plays 0x38 (0x4103c0). Saving asks YES or NO first, and
    // plays it again on YES.
    switch (row) {
        case OptionRow::Controller:
        case OptionRow::Help:
        case OptionRow::MissionList:
        case OptionRow::Map:
        case OptionRow::SaveAndTitle:
        case OptionRow::SaveAndExit:
        case OptionRow::Exit:
        case OptionRow::UnlockGates:
        case OptionRow::UnlockStorage:
        case OptionRow::UnlockMagic: playSound(0x38); break;
        case OptionRow::Back: playSound(0x39); break;
        default: break;
    }
    switch (row) {
        case OptionRow::Controller: openPadRemap(); break;
        case OptionRow::Help:
            closeOptions();
            helpOpen_ = true;
            break;
        case OptionRow::MissionList:
            closeOptions();
            if (!missionsOpen_) toggleMissions();
            break;
        case OptionRow::Map:
            closeOptions();
            if (!mapOpen_) toggleAreaMap();
            break;
        case OptionRow::SaveAndTitle:
        case OptionRow::SaveAndExit: saveQuestion_ = row; break;
        case OptionRow::Exit: quit_ = true; break;
        case OptionRow::Back: closeOptions(); break;
        case OptionRow::UnlockGates: unlockAllWarpGates(); break;
        case OptionRow::UnlockStorage: unlockAllGiantPages(); break;
        case OptionRow::UnlockMagic: unlockAllSpells(); break;
        case OptionRow::ClickPriority:
            // Enter brings the next one to the front.
            setOption(row, 1);
            break;
        default: {
            if (optionIsStepper(row)) {
                stepOption(row, 1, true);
                break;
            }
            // Enter steps through a row's choices.
            int chosen = 0;
            const auto choices = optionChoices(row, chosen);
            if (!choices.empty()) setOption(row, (chosen + 1) % static_cast<int>(choices.size()));
            break;
        }
    }
}

namespace {

// The question asked over the menu, as the original asks it (0x4103c0).
constexpr SDL_Rect kQuestion{190, 184, 260, 88};
constexpr SDL_Rect kYes{244, 234, 64, kPlateHeight};
constexpr SDL_Rect kNo{332, 234, 64, kPlateHeight};

}  // namespace

void Game::answerSaveQuestion(bool yes) {
    if (!saveQuestion_) return;
    const OptionRow row = *saveQuestion_;
    saveQuestion_.reset();
    if (!yes) {
        playSound(0x37);
        return;
    }
    playSound(0x38);
    if (!saveGame()) return;
    if (row == OptionRow::SaveAndExit) {
        quit_ = true;
    } else {
        closeOptions();
        openMenu();
    }
}

SDL_Rect Game::optionChoiceRect(const OptionsLayout& layout, int row, int choice) {
    int chosen = 0;
    const auto choices = optionChoices(optionRows()[static_cast<std::size_t>(row)], chosen);
    int x = kChoicesX;
    for (int i = 0; i < choice; ++i) x += uiTextWidth(choices[static_cast<std::size_t>(i)]) + kChoiceGap;
    const int w = choice < static_cast<int>(choices.size()) ? uiTextWidth(choices[static_cast<std::size_t>(choice)]) : 0;
    const SDL_Rect& at = layout.rows[static_cast<std::size_t>(row)];
    return {x - 3, at.y, w + 6, at.h};
}

void Game::optionsEvent(const SDL_Event& event) {
    if (padRemap_) {
        padRemapEvent(event);
        return;
    }
    if (saveQuestion_) {
        if (event.type == SDL_QUIT) quit_ = true;
        if (event.type == SDL_KEYDOWN) {
            const auto key = event.key.keysym.sym;
            if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_y) answerSaveQuestion(true);
            if (key == SDLK_ESCAPE || key == SDLK_n) answerSaveQuestion(false);
        }
        if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
            if (on(kYes, event.button.x, event.button.y)) answerSaveQuestion(true);
            else if (on(kNo, event.button.x, event.button.y)) answerSaveQuestion(false);
        }
        return;
    }
    const auto rows = optionRows();
    const int count = static_cast<int>(rows.size());
    const OptionsLayout layout = optionsLayout();
    const auto rect = [&](int i) { return layout.rows[static_cast<std::size_t>(i)]; };
    const auto open = [&](int i) { return optionEnabled(rows[static_cast<std::size_t>(i)]); };
    // Up and down: on to the next line with a row to choose, round from the
    // last to the first. From one line of plates to another, the plate
    // nearest; from a setting, the first.
    auto step = [&](int by) {
        const SDL_Rect from = rect(optionsChoice_);
        const bool plate = layout.plate[static_cast<std::size_t>(optionsChoice_)];
        const auto aside = [&](int i) { return plate ? std::abs(rect(i).x + rect(i).w / 2 - from.x - from.w / 2) : rect(i).x; };
        int line = from.y, best = -1;
        for (int i = (optionsChoice_ + by + count) % count; i != optionsChoice_; i = (i + by + count) % count) {
            if (rect(i).y == from.y || !open(i)) continue;
            if (best >= 0 && rect(i).y != line) break;
            line = rect(i).y;
            if (best < 0 || aside(i) < aside(best)) best = i;
        }
        if (best >= 0) optionsChoice_ = best;
    };
    // Left and right among the plates of a line.
    auto sidestep = [&](int by) {
        for (int i = optionsChoice_ + by; i >= 0 && i < count && rect(i).y == rect(optionsChoice_).y; i += by) {
            if (!open(i)) continue;
            optionsChoice_ = i;
            break;
        }
    };
    auto rowAt = [&](int x, int y) {
        for (int i = 0; i < count; ++i) {
            if (on(rect(i), x, y)) return i;
        }
        return -1;
    };
    // Mouse x on a slider, as a volume: the nearest step to it.
    auto sliderValue = [&](int x) {
        return std::clamp(((x - kChoicesX) * Settings::kMaxVolume + kSliderWidth / 2) / kSliderWidth, 0, Settings::kMaxVolume);
    };
    auto onSlider = [&](int x) { return x >= kChoicesX - 6 && x <= kChoicesX + kSliderWidth + 6; };

    switch (event.type) {
        case SDL_QUIT: quit_ = true; break;
        case SDL_KEYDOWN: {
            const OptionRow row = rows[static_cast<std::size_t>(optionsChoice_)];
            int chosen = 0;
            const auto choices = optionChoices(row, chosen);
            switch (event.key.keysym.sym) {
                case SDLK_UP: step(-1); break;
                case SDLK_DOWN: step(1); break;
                case SDLK_LEFT:
                case SDLK_RIGHT: {
                    const int by = event.key.keysym.sym == SDLK_LEFT ? -1 : 1;
                    if (layout.plate[static_cast<std::size_t>(optionsChoice_)]) {
                        sidestep(by);
                    } else if (row == OptionRow::ClickPriority) {
                        // Left and right turn the order round.
                        setOption(row, by > 0 ? 1 : Settings::kTargetCount - 1);
                    } else if (optionIsSlider(row)) {
                        setOption(row, (row == OptionRow::EffectVolume ? settings_.effectVolume : settings_.musicVolume) + by);
                    } else if (optionIsStepper(row)) {
                        stepOption(row, by);
                    } else if (!choices.empty()) {
                        setOption(row, std::clamp(chosen + by, 0, static_cast<int>(choices.size()) - 1));
                    }
                    break;
                }
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                case SDLK_SPACE: chooseOption(row); break;
                case SDLK_TAB: switchOptionsTab((event.key.keysym.mod & KMOD_SHIFT) ? -1 : 1); break;
                case SDLK_PAGEUP: switchOptionsTab(-1); break;
                case SDLK_PAGEDOWN: switchOptionsTab(1); break;
                case SDLK_ESCAPE: closeOptions(); break;
                default: break;
            }
            break;
        }
        case SDL_MOUSEMOTION:
            if (optionsDrag_ >= 0 && optionsDrag_ < count && (event.motion.state & SDL_BUTTON_LMASK)) {
                // Dragging a slider keeps hold of it wherever the mouse goes.
                optionsChoice_ = optionsDrag_;
                setOption(rows[static_cast<std::size_t>(optionsDrag_)], sliderValue(event.motion.x));
                break;
            }
            optionsDrag_ = -1;
            if (const int i = rowAt(event.motion.x, event.motion.y); i >= 0 && open(i)) optionsChoice_ = i;
            break;
        case SDL_MOUSEBUTTONDOWN: {
            if (event.button.button != SDL_BUTTON_LEFT) break;
            // The panel's MENU button closes the menu again (0x4458c0).
            if (optionsInGame_ && event.button.x >= 589 && event.button.x <= 639 && event.button.y >= 402 &&
                event.button.y <= 413) {
                playSound(0x39);
                closeOptions();
                break;
            }
            for (int t = 0; t < static_cast<int>(OptionsTab::Count); ++t) {
                if (on(optionsTabRects(layout.panel)[static_cast<std::size_t>(t)], event.button.x, event.button.y)) {
                    if (t != static_cast<int>(optionsTab_)) switchOptionsTab(t - static_cast<int>(optionsTab_));
                    return;
                }
            }
            const int i = rowAt(event.button.x, event.button.y);
            if (i < 0) break;
            const OptionRow row = rows[static_cast<std::size_t>(i)];
            int chosen = 0;
            const auto choices = optionChoices(row, chosen);
            if (optionIsSlider(row)) {
                if (optionEnabled(row) && onSlider(event.button.x)) {
                    optionsChoice_ = i;
                    optionsDrag_ = i;
                    setOption(row, sliderValue(event.button.x));
                }
            } else if (optionIsStepper(row)) {
                // The arrows either side of the value step it.
                const int w = uiTextWidth(optionStepperText(row));
                if (event.button.x >= kChoicesX - 4 && event.button.x < kChoicesX + 10) stepOption(row, -1);
                else if (event.button.x >= kChoicesX + 18 + w && event.button.x < kChoicesX + 32 + w) stepOption(row, 1);
                else if (event.button.x >= kChoicesX + 10) stepOption(row, 1, true);
            } else if (choices.empty()) {
                chooseOption(row);
            } else {
                for (int c = 0; c < static_cast<int>(choices.size()); ++c) {
                    const SDL_Rect r = optionChoiceRect(layout, i, c);
                    if (event.button.x >= r.x && event.button.x < r.x + r.w) setOption(row, c);
                }
            }
            break;
        }
        case SDL_MOUSEBUTTONUP:
            if (event.button.button == SDL_BUTTON_LEFT) optionsDrag_ = -1;
            break;
        default: break;
    }
}

void Game::renderOptions() {
    if (padRemap_) {
        renderPadRemap();
        return;
    }
    shadeScreen(150);
    const OptionsLayout layout = optionsLayout();
    drawStone(layout.stone, layout.panel.x, layout.panel.y);
    const auto tabs = optionsTabRects(layout.panel);
    for (int t = 0; t < static_cast<int>(OptionsTab::Count); ++t) {
        const SDL_Rect& r = tabs[static_cast<std::size_t>(t)];
        const bool active = t == static_cast<int>(optionsTab_);
        if (active) light(renderer_, r);
        else fill(renderer_, r, {0, 0, 0, 90});
        carvedTextCentred(r.x + r.w / 2, r.y + 2, optionsTabName(t, optionsInGame_), active ? kTitle : kOff);
    }
    for (const auto& title : layout.titles) carvedTextCentred(title.x, title.y, title.text, kGroup);
    renderOptionRows(layout);
    const char* note = optionsTab_ == OptionsTab::Debug ? "Tab: settings    Original mode turns the cheats off"
                       : optionsInGame_                 ? "Esc: back to the game    Tab: debug    Dim rows are not in yet"
                                                        : "Esc: back    Tab: debug    Dim rows are not in yet";
    carvedTextCentred(kScreenWidth / 2, layout.noteY, note, kOff);

    if (saveQuestion_) {
        shadeScreen(120);
        StoneWindow box{kQuestion.w, kQuestion.h, {}};
        for (const SDL_Rect& r : {kYes, kNo}) box.parts.push_back({StonePart::Kind::Plate, {r.x - kQuestion.x, r.y - kQuestion.y, r.w, r.h}});
        drawStone(box, kQuestion.x, kQuestion.y);
        const char* question = *saveQuestion_ == OptionRow::SaveAndExit ? "Is it O.K. to exit the game?" : "Return to the Title Screen?";
        carvedTextCentred(kScreenWidth / 2, kQuestion.y + 22, question, kOn);
        const auto at = pointerPosition();
        for (const auto& [r, answer] : {std::pair{kYes, "YES"}, std::pair{kNo, "NO"}}) {
            const bool lit = at && on(r, static_cast<int>(at->x), static_cast<int>(at->y));
            if (lit) light(renderer_, r);
            carvedTextCentred(r.x + r.w / 2, r.y + 2, answer, lit ? kOn : kTitle);
        }
    }
}

void Game::renderOptionRows(const OptionsLayout& layout) {
    const auto rows = optionRows();
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const OptionRow row = rows[static_cast<std::size_t>(i)];
        const SDL_Rect& at = layout.rows[static_cast<std::size_t>(i)];
        const bool enabled = optionEnabled(row), here = i == optionsChoice_;
        const int y = at.y + (at.h - kTextHeight) / 2;
        if (here) light(renderer_, at);
        const char* label = optionLabel(row);
        if (layout.plate[static_cast<std::size_t>(i)]) {
            carvedTextCentred(at.x + at.w / 2, y, label, !enabled ? kDimmed : here ? kOn : kTitle);
            continue;
        }
        if (here) fill(renderer_, {at.x, at.y, 2, at.h}, {255, 214, 120, 255});
        carvedText(at.x + 8, y, label, !enabled ? kDimmed : here ? kTitle : kLabel);

        int chosen = 0;
        const auto choices = optionChoices(row, chosen);
        if (optionIsSlider(row)) {
            // Filled with marks like the item window's weight, and a knob.
            const int value = row == OptionRow::EffectVolume ? settings_.effectVolume : settings_.musicVolume;
            const int middle = at.y + at.h / 2;
            const int full = value * kSliderWidth / Settings::kMaxVolume;
            fill(renderer_, {kChoicesX - 2, middle - 4, kSliderWidth + 4, 8}, {104, 80, 44, 255});
            fill(renderer_, {kChoicesX - 1, middle - 3, kSliderWidth + 2, 6}, {14, 11, 13, 255});
            for (int x = 0; x < kSliderWidth; x += 4) {
                fill(renderer_, {kChoicesX + x, middle - 2, 3, 4}, x < full ? SDL_Color{214, 150, 62, 255} : SDL_Color{44, 37, 34, 255});
            }
            fill(renderer_, {kChoicesX + full - 4, middle - 6, 8, 12}, {20, 14, 8, 255});
            fill(renderer_, {kChoicesX + full - 3, middle - 5, 6, 10}, {186, 146, 80, 255});
            fill(renderer_, {kChoicesX + full - 3, middle - 5, 5, 1}, {255, 226, 150, 255});
            fill(renderer_, {kChoicesX + full - 3, middle - 5, 1, 9}, {255, 226, 150, 255});
        } else if (optionIsStepper(row)) {
            const std::string value = optionStepperText(row);
            const int w = uiTextWidth(value);
            carvedText(kChoicesX, y, "<", enabled ? kLabel : kDimmed);
            carvedText(kChoicesX + 14, y, value, enabled ? kOn : kDimmed);
            carvedText(kChoicesX + 22 + w, y, ">", enabled ? kLabel : kDimmed);
        } else if (choices.empty()) {
            // Something to do, or a screen to open.
            carvedText(kChoicesX, y, row == OptionRow::Controller ? "CHANGE" : "UNLOCK", !enabled ? kDimmed : here ? kOn : kTitle);
        }
        for (int c = 0; c < static_cast<int>(choices.size()); ++c) {
            const SDL_Color color = !enabled ? kDimmed : c == chosen ? kOn : kOff;
            carvedText(optionChoiceRect(layout, i, c).x + 3, y, choices[static_cast<std::size_t>(c)], color);
        }
    }
}

// The Debug tab's SHOW FPS: frames drawn in the last second, in the top
// left corner over everything but the pointer.
void Game::renderFps() {
    const Uint64 now = SDL_GetTicks64();
    if (!fpsSince_) fpsSince_ = now;
    ++fpsFrames_;
    if (now - fpsSince_ >= 1000) {
        fps_ = static_cast<int>(fpsFrames_ * 1000 / (now - fpsSince_));
        fpsSince_ = now;
        fpsFrames_ = 0;
    }
    if (!settings_.showFps) return;
    // Until the first second is counted there is nothing to show.
    const std::string text = fps_ ? std::format("FPS {}", fps_) : std::string("FPS --");
    const SDL_Rect back{2, 2, textWidth(text, 1) + 6, 12};
    fill(renderer_, back, {0, 0, 0, 170});
    drawText(renderer_, 5, 4, text, kOn, 1);
}

// The Help window: the keys, as the manual's Shortcut Keys page lists
// them. Keys for things the engine does not have yet are dimmed.
void Game::renderHelp() {
    if (!helpOpen_) return;
    struct Key {
        const char* key;
        const char* what;
        bool works;
    };
    static constexpr Key kKeys[] = {
        {"F1-F8", "SPELL ON RIGHT BUTTON", true},
        {"F9", "ATTACK ON RIGHT BUTTON", true},
        {"1-8", "USE BELT POCKET ITEM", true},
        {"B", "LAY A MINE", true},
        {"P", "INCREASED-POWER MODE", true},
        {"CTRL", "RUN WHILE HELD", true},
        {"SHIFT", "STOP; ATTACK IN PLACE", true},
        {"CAPS LOCK", "SWAP EQUIPMENT", true},
        {"TAB+CLICK", "COMPANION", false},
        {"SPACE", "COMPANION ACTIVE/INACTIVE", true},
        {"S", "STATUS WINDOW", true},
        {"I", "ITEMS WINDOW", true},
        {"X", "SPECIAL ITEMS WINDOW", true},
        {"M", "MAGIC WINDOW", true},
        {"Q", "MISSION LIST", true},
        {"N / V", "MAP (ARROWS SCROLL, ENTER CENTERS) / MINIMAP (OURS)", true},
        {"R", "SWITCH WALK/RUN", true},
        {"H", "HELP", true},
        {"PRINT SCREEN", "SCREEN SHOT", true},
        {"ESC", "SETTINGS MENU, CLOSE WINDOWS", true},
        {"F10 / F11", "QUICK SAVE / LOAD (OURS)", true},
        {"ARROWS", "WALK (OURS)", true},
        {"ALT / L", "ITEM NAMES: WHILE HELD / ON-OFF (OURS)", true},
    };
    constexpr SDL_Rect kPanel{54, 10, 532, 398}, kTitlePlate{250, 22, 140, kPlateHeight}, kWell{68, 46, 504, 326};
    StoneWindow window{kPanel.w, kPanel.h, {}};
    window.parts.push_back({StonePart::Kind::Plate, {kTitlePlate.x - kPanel.x, kTitlePlate.y - kPanel.y, kTitlePlate.w, kTitlePlate.h}});
    window.parts.push_back({StonePart::Kind::Well, {kWell.x - kPanel.x, kWell.y - kPanel.y, kWell.w, kWell.h}});
    drawStone(window, kPanel.x, kPanel.y);
    carvedTextCentred(kScreenWidth / 2, kTitlePlate.y + 2, "KEYBOARD HELP", kTitle);
    int y = kWell.y + 3;
    for (const auto& k : kKeys) {
        // Original mode has no item names (Rules::groundItemNames).
        const bool works = k.works && (k.key != std::string_view("ALT / L") || world_.rules.groundItemNames);
        carvedText(kWell.x + 14, y, k.key, works ? kTitle : kDimmed);
        carvedText(kWell.x + 134, y, k.what, works ? kLabel : kDimmed);
        y += 14;
    }
    carvedTextCentred(kScreenWidth / 2, kWell.y + kWell.h + 5, "Left click: walk, attack, talk, pick up    Right click: cast or attack", kLabel);
    carvedTextCentred(kScreenWidth / 2, kWell.y + kWell.h + 18, "H or Esc to close", kOff);
}

// Print Screen: the screen as a bitmap in a ScreenShot folder next to the
// saved game, as the original keeps them in its ScreenShot folder.
void Game::takeScreenshot() {
    screenshotPending_ = false;
    std::error_code ec;
    const auto dir = std::filesystem::path(saveFolder()) / "ScreenShot";
    std::filesystem::create_directories(dir, ec);
    std::filesystem::path path;
    for (int n = 0; n < 10000; ++n) {
        char name[32];
        std::snprintf(name, sizeof name, "SF%04d.bmp", n);
        path = dir / name;
        if (!std::filesystem::exists(path, ec)) break;
    }
    int w = 0, h = 0;
    if (SDL_GetRendererOutputSize(renderer_, &w, &h) != 0) return;
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return;
    if (SDL_RenderReadPixels(renderer_, nullptr, SDL_PIXELFORMAT_ARGB8888, surface->pixels, surface->pitch) == 0 &&
        SDL_SaveBMP(surface, path.string().c_str()) == 0) {
        showMessage("Screen shot saved");
        log::info("Saved screen shot to {}", path.string());
    } else {
        log::warn("Screen shot failed: {}", SDL_GetError());
    }
    SDL_FreeSurface(surface);
}

}  // namespace sf
