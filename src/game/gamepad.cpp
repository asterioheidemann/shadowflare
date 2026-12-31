// Game controllers (docs/controls.md), through SDL_GameController. In the
// world each button does what Settings::pad gives it. Menus and message
// boxes get the arrow keys, Enter and Esc, and the windows made for the
// mouse a pointer: the d-pad steps it from thing to thing, the left stick
// moves it freely, A clicks and X right-clicks. So everything goes through
// the same code as the mouse and keyboard, which work alongside.
#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

#include "core/log.h"
#include "game/game.h"

namespace sf {

namespace {

constexpr float kStickDead = 0.25f;          // of the stick's travel
constexpr int kTriggerDown = 12000, kTriggerUp = 8000;  // of 32767
constexpr int kRepeatFirst = 8, kRepeatNext = 2;  // ticks between an arrow's repeats
constexpr int kZoomRepeatFirst = 8, kZoomRepeatNext = 4;  // the same for a held zoom button
constexpr int kTapTicks = 6;                 // a tap of attack waits this long for the hero to be free
constexpr int kUseTicks = kTicksPerSecond;
constexpr double kUseRange = 700.0;          // world units
constexpr double kAttackRange = 1100.0;      // attack walks up to a monster this near
constexpr double kHoldRange = 320.0;         // as near as a switch is worked from (kObjectReach)
constexpr float kAimLength = 170.0f;         // screen pixels, the right stick at its end
constexpr double kPointerSpeed = 420.0;      // screen pixels a second
constexpr int kMouseTravel = 6;              // pixels before the mouse takes over again
constexpr int kWorldBottom = 400;
constexpr int kPanelTop = 416;               // where the windows end

std::optional<PadButton> buttonOf(Uint8 sdl) {
    for (std::size_t i = 0; i < kPadButtons; ++i) {
        const auto b = static_cast<PadButton>(i);
        if (b != PadButton::LT && b != PadButton::RT && Game::controllerButton(b) == sdl) return b;
    }
    return std::nullopt;
}

SDL_Keycode arrowOf(PadButton b) {
    switch (b) {
        case PadButton::Up: return SDLK_UP;
        case PadButton::Down: return SDLK_DOWN;
        case PadButton::Left: return SDLK_LEFT;
        case PadButton::Right: return SDLK_RIGHT;
        default: return 0;
    }
}

}  // namespace

Uint8 Game::controllerButton(PadButton button) {
    switch (button) {
        case PadButton::A: return SDL_CONTROLLER_BUTTON_A;
        case PadButton::B: return SDL_CONTROLLER_BUTTON_B;
        case PadButton::X: return SDL_CONTROLLER_BUTTON_X;
        case PadButton::Y: return SDL_CONTROLLER_BUTTON_Y;
        case PadButton::LB: return SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
        case PadButton::RB: return SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
        case PadButton::View: return SDL_CONTROLLER_BUTTON_BACK;
        case PadButton::Menu: return SDL_CONTROLLER_BUTTON_START;
        case PadButton::L3: return SDL_CONTROLLER_BUTTON_LEFTSTICK;
        case PadButton::R3: return SDL_CONTROLLER_BUTTON_RIGHTSTICK;
        case PadButton::Up: return SDL_CONTROLLER_BUTTON_DPAD_UP;
        case PadButton::Down: return SDL_CONTROLLER_BUTTON_DPAD_DOWN;
        case PadButton::Left: return SDL_CONTROLLER_BUTTON_DPAD_LEFT;
        case PadButton::Right: return SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
        default: return SDL_CONTROLLER_BUTTON_MAX;
    }
}

Game::PadContext Game::padContext() const {
    if (padRemap_) return PadContext::Remap;
    if (goldSplit_ || optionsOpen_ || newCharacter_ || loadData_ || menuOpen_ || gameOverOpen_ || visual_ || dialogue_) return PadContext::Keys;
    const unsigned windows = openWindows();
    if (windows == 0) return PadContext::World;
    return mapOpen_ && windows == 1 ? PadContext::Map : PadContext::Window;
}

// A bit for each window open; the map's is the lowest.
unsigned Game::openWindows() const {
    const bool open[] = {mapOpen_,     showInventory_, specialOpen_,          showStatus_,       magicOpen_, missionsOpen_,
                         warpOpen_,    helpOpen_,      openShop_.has_value(), cardGame_.open(), changeColor_.has_value()};
    unsigned bits = 0;
    for (std::size_t i = 0; i < std::size(open); ++i) bits |= open[i] ? 1u << i : 0u;
    return bits;
}

void Game::sendKey(SDL_Keycode key) {
    SDL_Event e{};
    e.type = SDL_KEYDOWN;
    e.key.state = SDL_PRESSED;
    e.key.keysym.sym = key;
    const bool was = std::exchange(pad_.sending, true);
    handleEvent(e);
    pad_.sending = was;
}

void Game::sendClick(bool down, bool right) {
    SDL_Event e{};
    e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e.button.button = static_cast<Uint8>(right ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT);
    e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.button.x = static_cast<Sint32>(pad_.pointer.x);
    e.button.y = static_cast<Sint32>(pad_.pointer.y);
    const bool was = std::exchange(pad_.sending, true);
    handleEvent(e);
    pad_.sending = was;
}

// The controller did something: it is the one playing now.
void Game::padTouched(SDL_JoystickID which) {
    if (pad_.active != which) {
        releasePad();
        pad_.active = which;
    }
    pad_.mouseTravel = 0;
    if (pad_.inUse) return;
    pad_.inUse = true;
    // What the mouse was doing stops.
    mouseHeld_ = false;
    pad_.walking = false;
}

bool Game::padEvent(const SDL_Event& event) {
    switch (event.type) {
        case SDL_CONTROLLERDEVICEADDED: {
            SDL_GameController* c = SDL_GameControllerOpen(event.cdevice.which);
            if (!c) {
                log::warn("Could not open a controller: {}", SDL_GetError());
                return true;
            }
            const SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
            if (pad_.open.contains(id)) {
                SDL_GameControllerClose(c);  // told of it twice; SDL counts the opens
                return true;
            }
            pad_.open[id] = c;
            const char* name = SDL_GameControllerName(c);
            log::info("Controller connected: {}{}", name ? name : "unnamed", SDL_GameControllerHasRumble(c) ? "" : " (it cannot vibrate)");
            if (ticks_ > 0) showMessage("Controller connected");
            return true;
        }
        case SDL_CONTROLLERDEVICEREMOVED: {
            const SDL_JoystickID id = event.cdevice.which;
            if (const auto it = pad_.open.find(id); it != pad_.open.end()) {
                SDL_GameControllerClose(it->second);
                pad_.open.erase(it);
            }
            log::info("Controller disconnected");
            if (pad_.active == id) padDisconnected();
            return true;
        }
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP: {
            const auto button = buttonOf(event.cbutton.button);
            if (!button) return true;
            const bool down = event.type == SDL_CONTROLLERBUTTONDOWN;
            if (down) padTouched(event.cbutton.which);
            if (pad_.active == event.cbutton.which) padButton(*button, down);
            return true;
        }
        case SDL_CONTROLLERAXISMOTION: {
            const int value = event.caxis.value;
            const auto which = event.caxis.which;
            if (event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
                const PadButton b = event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? PadButton::LT : PadButton::RT;
                const bool was = pad_.active == which && pad_.down[static_cast<std::size_t>(b)];
                if (!was && value > kTriggerDown) {
                    padTouched(which);
                    padButton(b, true);
                } else if (was && value < kTriggerUp) {
                    padButton(b, false);
                }
                return true;
            }
            if (event.caxis.axis > SDL_CONTROLLER_AXIS_RIGHTY) return true;
            const float v = std::clamp(static_cast<float>(value) / 32767.0f, -1.0f, 1.0f);
            if (std::abs(v) > kStickDead * 1.5f) padTouched(which);
            if (pad_.active == which) pad_.sticks[event.caxis.axis] = v;
            return true;
        }
        case SDL_KEYDOWN:
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEWHEEL:
            if (!pad_.sending) pad_.inUse = false;
            break;
        case SDL_MOUSEMOTION:
            // A nudge of the desk is not the player taking the mouse.
            pad_.mouseTravel += std::abs(event.motion.xrel) + std::abs(event.motion.yrel);
            if (pad_.mouseTravel >= kMouseTravel) pad_.inUse = false;
            break;
        default: break;
    }
    if (!pad_.inUse && pad_.walking) {
        pad_.walking = false;
        walkTarget_.reset();
    }
    return false;
}

void Game::closePads() {
    for (const auto& [id, controller] : pad_.open) SDL_GameControllerClose(controller);
    pad_.open.clear();
}

// Lets go of everything, as nobody will tell of the buttons coming up.
void Game::releasePad() {
    if (std::exchange(pad_.walking, false)) walkTarget_.reset();
    if (std::exchange(pad_.clicking, false)) mouseHeld_ = false;
    pad_.sticks.fill(0);
    pad_.down.fill(false);
    pad_.attack = pad_.use = pad_.run = pad_.modifier = false;
    pad_.attackTap = pad_.useTicks = pad_.zoom = 0;
    pad_.useObject.reset();
    pad_.arrow = 0;
}

void Game::shakePad(float heavy, float light, int ms) {
    if (!settings_.vibration || !pad_.inUse || !pad_.active) return;
    const Uint64 now = SDL_GetTicks64();
    const float strength = std::max(heavy, light);
    if (now < pad_.shakingUntil && strength < pad_.shaking) return;
    pad_.shaking = strength;
    pad_.shakingUntil = now + static_cast<Uint64>(ms);
    const auto it = pad_.open.find(*pad_.active);
    if (it == pad_.open.end()) {
        // A scripted run's controller has no motors, so the log tells.
        log::info("Vibration: heavy {:.2f}, light {:.2f}, {} ms", heavy, light, ms);
        return;
    }
    auto motor = [](float v) { return static_cast<Uint16>(std::clamp(v, 0.0f, 1.0f) * 65535.0f); };
    SDL_GameControllerRumble(it->second, motor(heavy), motor(light), static_cast<Uint32>(ms));
}

// Harder and longer the more of the hero's health it takes; one the Energy
// Shield takes is only a light buzz.
void Game::shakeFromBlow(int damage, bool shielded) {
    if (damage <= 0) return;
    const float share = std::min(1.0f, static_cast<float>(damage) / static_cast<float>(std::max(1, playerMaxHp())));
    if (shielded) shakePad(0, 0.35f, 120);
    else shakePad(std::min(1.0f, 0.3f + share * 2.5f), std::min(0.8f, 0.2f + share * 1.5f), 130 + static_cast<int>(std::min(share, 0.4f) * 600.0f));
}

// The one playing went away: its batteries, most likely. The Settings Menu
// opens so the world waits for the player.
void Game::padDisconnected() {
    const bool playing = pad_.inUse;
    releasePad();
    pad_.active.reset();
    pad_.inUse = false;
    if (padRemap_) padRemap_->listening = 0;
    showMessage("Controller disconnected");
    const PadContext at = padContext();
    if (!playing || !world_.map || !player_ || fallTicks_ || at == PadContext::Keys || at == PadContext::Remap) return;
    openOptions(true);
}

void Game::padButton(PadButton button, bool down) {
    const auto i = static_cast<std::size_t>(button);
    if (pad_.down[i] == down) return;
    pad_.down[i] = down;
    if (!down) {
        // Whatever the button was pressed for ends, wherever the game is now.
        if (const auto action = std::exchange(pad_.doing[i], PadAction::None); action != PadAction::None) padAction(action, false);
        if (button == PadButton::A && std::exchange(pad_.clicking, false)) {
            // A spell taken up stays in the hand: the next A puts it down.
            const SDL_Point now{static_cast<int>(pad_.pointer.x), static_cast<int>(pad_.pointer.y)};
            pad_.dragging = magicOpen_ && dragSpell_ >= 0 && now.x == pad_.clickedAt.x && now.y == pad_.clickedAt.y;
            if (!pad_.dragging) sendClick(false, false);
        }
        if (padRemap_) padRemapButton(button, false);
        return;
    }
    pad_.doing[i] = PadAction::None;
    const PadContext context = padContext();
    if (context == PadContext::Remap) {
        padRemapButton(button, true);
        return;
    }
    if (context != PadContext::World) {
        if (const SDL_Keycode arrow = arrowOf(button)) {
            pad_.arrow = arrow;
            pad_.arrowTicks = 0;
            pad_.arrowWait = false;
            padArrow(arrow);
            return;
        }
    }
    switch (context) {
        case PadContext::Keys:
            switch (button) {
                case PadButton::A: sendKey(SDLK_RETURN); break;
                case PadButton::B: sendKey(SDLK_ESCAPE); break;
                case PadButton::X: sendKey(newCharacter_ ? SDLK_BACKSPACE : SDLK_DELETE); break;
                case PadButton::LB: sendKey(SDLK_PAGEUP); break;
                case PadButton::RB: sendKey(SDLK_PAGEDOWN); break;
                // The button that opened the Settings Menu closes it.
                case PadButton::Menu: sendKey(optionsOpen_ ? SDLK_ESCAPE : SDLK_RETURN); break;
                default: break;
            }
            return;
        case PadContext::Window:
            switch (button) {
                case PadButton::A:
                    if (std::exchange(pad_.dragging, false)) {
                        sendClick(false, false);
                        break;
                    }
                    pad_.clicking = true;
                    pad_.clickedAt = {static_cast<int>(pad_.pointer.x), static_cast<int>(pad_.pointer.y)};
                    sendClick(true, false);
                    break;
                case PadButton::X:
                    sendClick(true, true);
                    sendClick(false, true);
                    break;
                case PadButton::B:
                case PadButton::View:
                case PadButton::Menu:
                    if (missionsOpen_ && missionShown_ >= 0) missionShown_ = -1;
                    else sendKey(SDLK_ESCAPE);
                    break;
                case PadButton::LB: padSwitchWindow(-1); break;
                case PadButton::RB: padSwitchWindow(1); break;
                default: break;
            }
            return;
        case PadContext::Map:
            // The hero can walk and fight with the map open.
            if (button == PadButton::B) {
                closeAreaMap();
                return;
            }
            if (const PadAction second = settings_.pad.at(button, true); pad_.modifier && (second == PadAction::ZoomIn || second == PadAction::ZoomOut)) break;
            if (button == PadButton::LB || button == PadButton::RB) {
                padSwitchWindow(button == PadButton::LB ? -1 : 1);
                return;
            }
            break;
        default: break;
    }
    PadAction action = settings_.pad.at(button, pad_.modifier);
    if (action == PadAction::None) action = settings_.pad.at(button, false);
    if (action == PadAction::None) return;
    pad_.doing[i] = action;
    padAction(action, true);
}

void Game::padAction(PadAction action, bool down) {
    using A = PadAction;
    // The held ones, let go of wherever the game is by then.
    switch (action) {
        case A::Modifier: pad_.modifier = down; return;
        case A::Run: pad_.run = down; return;
        case A::ZoomIn:
        case A::ZoomOut: {
            const int way = action == A::ZoomIn ? 1 : -1;
            if (down) {
                pad_.zoom = way;
                pad_.zoomTicks = 0;
                zoomAndTell(way);
            } else if (pad_.zoom == way) {
                pad_.zoom = 0;
            }
            return;
        }
        case A::Attack:
            pad_.attack = down;
            if (down) pad_.attackTap = kTapTicks;
            return;
        case A::Use:
            pad_.use = down;
            if (!down) pad_.useObject.reset();
            break;
        default: break;
    }
    if (!down || !player_ || !world_.map || fallTicks_) return;
    switch (action) {
        case A::Use: padUse(); break;
        case A::Cast: padCast(); break;
        case A::PreviousSpell: padSpell(-1); break;
        case A::NextSpell: padSpell(1); break;
        case A::RunMode: sendKey(SDLK_r); break;
        case A::Companion: sendKey(SDLK_SPACE); break;
        case A::CompanionJump: padPartner(false); break;
        case A::CompanionDash: padPartner(true); break;
        case A::Power: sendKey(SDLK_p); break;
        case A::Mine: sendKey(SDLK_b); break;
        case A::WeaponSet: sendKey(SDLK_CAPSLOCK); break;
        case A::Belt1: case A::Belt2: case A::Belt3: case A::Belt4:
        case A::Belt5: case A::Belt6: case A::Belt7: case A::Belt8:
            sendKey(SDLK_1 + (static_cast<int>(action) - static_cast<int>(A::Belt1)));
            break;
        case A::Inventory: sendKey(SDLK_i); break;
        case A::SpecialItems: sendKey(SDLK_x); break;
        case A::Status: sendKey(SDLK_s); break;
        case A::Magic: sendKey(SDLK_m); break;
        case A::Missions: sendKey(SDLK_q); break;
        case A::Map: sendKey(SDLK_n); break;
        case A::MiniMap: sendKey(SDLK_v); break;
        case A::Menu: openOptions(true); break;
        case A::Save: sendKey(SDLK_F10); break;
        default: break;
    }
}

// An arrow, from the d-pad or a stick, outside the world.
void Game::padArrow(SDL_Keycode key) {
    switch (padContext()) {
        case PadContext::Keys:
            if (goldSplit_) padCountGold(key);
            else if (newCharacter_ && newCharacter_->step == NewCharacter::Step::Name) padTypeName(key);
            else sendKey(key);
            break;
        case PadContext::Map: sendKey(key); break;
        case PadContext::Remap: padRemapKey(key); break;
        case PadContext::Window: stepPadPointer(key); break;
        case PadContext::World: break;
    }
}

// The gold split box without a keyboard: left and right a coin, up and
// down a hundred.
void Game::padCountGold(SDL_Keycode key) {
    auto& box = *goldSplit_;
    const int by = key == SDLK_LEFT ? -1 : key == SDLK_RIGHT ? 1 : key == SDLK_UP ? 100 : -100;
    int amount = 0;
    for (const char c : box.text) amount = amount * 10 + (c - '0');
    box.text = std::to_string(std::clamp(amount + by, 1, 999999));
    box.fresh = false;
}

void Game::tickPad() {
    if (padRemap_) tickPadRemap();
    if (pad_.attackTap > 0) --pad_.attackTap;
    if (pad_.useTicks > 0) --pad_.useTicks;
    if (dragSpell_ < 0) pad_.dragging = false;
    if (!pad_.inUse) return;
    const PadContext context = padContext();
    if (context != std::exchange(pad_.context, context)) {
        // The stick that was walking does not go on to pick an answer.
        pad_.arrow = 0;
        pad_.arrowWait = true;
    }
    if (const unsigned windows = openWindows(); windows != std::exchange(pad_.windows, windows) && context == PadContext::Window) {
        const auto spots = padSpots();
        pad_.pointer = spots.empty() ? SDL_FPoint{rightWindowOpen() ? static_cast<float>(rightX()) + 480.0f : 160.0f, 200} :
                                       SDL_FPoint{static_cast<float>(spots.front().x), static_cast<float>(spots.front().y)};
    }
    const bool world = context == PadContext::World || context == PadContext::Map;
    if (!world) {
        pad_.zoom = 0;
    } else if (pad_.zoom && ++pad_.zoomTicks >= kZoomRepeatFirst && (pad_.zoomTicks - kZoomRepeatFirst) % kZoomRepeatNext == 0) {
        zoomAndTell(pad_.zoom);
    }
    const float x = pad_.sticks[0], y = pad_.sticks[1];
    const float push = std::hypot(x, y);
    if (world && push > kStickDead) {
        pad_.faceX = x / push;
        pad_.faceY = y / push;
    } else if (pad_.walking) {
        // Let go: the hero stops here, not where they were heading.
        pad_.walking = false;
        walkTarget_.reset();
    }

    SDL_Keycode arrow = 0;
    if (context != PadContext::World) {
        for (const PadButton b : {PadButton::Up, PadButton::Down, PadButton::Left, PadButton::Right}) {
            if (pad_.down[static_cast<std::size_t>(b)]) arrow = arrowOf(b);
        }
        if (!arrow && (context == PadContext::Keys || context == PadContext::Remap) && push > 0.6f) {
            arrow = std::abs(x) > std::abs(y) ? (x < 0 ? SDLK_LEFT : SDLK_RIGHT) : (y < 0 ? SDLK_UP : SDLK_DOWN);
        }
    }
    if (!arrow) {
        pad_.arrow = 0;
        if (world || push <= kStickDead) pad_.arrowWait = false;
    } else if (pad_.arrowWait) {
        // Held since before this screen opened.
    } else if (arrow != pad_.arrow) {
        pad_.arrow = arrow;
        pad_.arrowTicks = 0;
        padArrow(arrow);
    } else if (++pad_.arrowTicks >= kRepeatFirst && (pad_.arrowTicks - kRepeatFirst) % kRepeatNext == 0) {
        padArrow(arrow);
    }
}

std::optional<SDL_FPoint> Game::padAim() const {
    if (!player_) return std::nullopt;
    const float x = pad_.sticks[2], y = pad_.sticks[3];
    if (std::hypot(x, y) <= kStickDead) return std::nullopt;
    int sx, sy;
    worldToScreen(static_cast<int>(player_->x), static_cast<int>(player_->y), sx, sy);
    const SDL_FPoint at = onScreen(sx, sy);
    return SDL_FPoint{std::clamp(at.x + x * kAimLength, 4.0f, static_cast<float>(screenWidth()) - 4.0f),
                      std::clamp(at.y + y * kAimLength, 4.0f, static_cast<float>(kWorldBottom))};
}

std::optional<SDL_FPoint> Game::padPointer() const {
    switch (padContext()) {
        case PadContext::Window: return pad_.pointer;
        case PadContext::World:
        case PadContext::Map: return padAim();
        default: return std::nullopt;
    }
}

Game::PadTargets Game::padTargets() const {
    PadTargets out;
    const PadContext context = padContext();
    if (!player_ || !world_.map || (context != PadContext::World && context != PadContext::Map)) return out;
    int heroX, heroY;
    worldToScreen(static_cast<int>(player_->x), static_cast<int>(player_->y), heroX, heroY);
    // How far something is for choosing by: in world units, more to the
    // side of the hero or behind them.
    auto reach = [&](double wx, double wy, double from) -> std::optional<double> {
        int sx, sy;
        worldToScreen(static_cast<int>(wx), static_cast<int>(wy), sx, sy);
        const SDL_FPoint at = onScreen(sx, sy);
        if (at.x < 0 || at.y < 0 || at.x >= screenWidth() || at.y >= kWorldBottom + 40) return std::nullopt;
        const double dx = sx - heroX, dy = sy - heroY, length = std::hypot(dx, dy);
        const double ahead = length > 0 ? (dx * pad_.faceX + dy * pad_.faceY) / length : 1.0;
        return (from + 40) * (1.6 - 0.6 * ahead);
    };
    double nearest = INFINITY, enemyAway = INFINITY;
    for (std::size_t i = 0; i < world_.actors.size(); ++i) {
        const Actor& a = world_.actors[i];
        if (!a.hostile() || !a.alive() || !a.active) continue;
        const double away = std::hypot(a.character.x - player_->x, a.character.y - player_->y);
        auto d = reach(a.character.x, a.character.y, away);
        if (d && attackTarget_ == i) *d *= 0.6;  // stays on the one being fought
        if (d && *d < nearest) {
            nearest = *d;
            enemyAway = away;
            out.enemy = i;
        }
    }
    nearest = INFINITY;
    double useAway = INFINITY;
    auto consider = [&](int kind, std::size_t index, double wx, double wy, double away) {
        if (away > kUseRange) return;
        if (const auto d = reach(wx, wy, away); d && *d < nearest) {
            nearest = *d;
            useAway = away;
            out.use = {kind, index};
        }
    };
    for (std::size_t i = 0; i < world_.actors.size(); ++i) {
        const Actor& a = world_.actors[i];
        if (a.hostile() || !a.active) continue;
        consider(Settings::kPerson, i, a.character.x, a.character.y, std::hypot(a.character.x - player_->x, a.character.y - player_->y));
    }
    for (std::size_t i = 0; i < world_.groundItems.size(); ++i) {
        const GroundItem& g = world_.groundItems[i];
        consider(Settings::kItem, i, g.x, g.y, std::hypot(g.x - player_->x, g.y - player_->y));
    }
    if (world_.script) {
        for (const auto& t : world_.script->triggers) {
            if (t.event != ScenarioScript::kOnTalk) continue;
            for (std::size_t i = 0; i < world_.control.placements.size(); ++i) {
                const auto& p = world_.control.placements[i];
                if (p.group != ScenarioControl::Group::Object) continue;
                const std::int32_t id = ScenarioControl::idBase(p.group) + p.id;
                if (t.character != id) continue;
                const auto* o = world_.sceneObject(id);
                if (o && (!world_.objectState(*o, World::kShown) || !world_.objectState(*o, World::kUsable))) continue;
                const double nx = std::clamp(player_->x, double(p.x + p.rect[0]), double(p.x + p.rect[2]));
                const double ny = std::clamp(player_->y, double(p.y + p.rect[1]), double(p.y + p.rect[3]));
                consider(Settings::kObject, i, nx, ny, std::hypot(nx - player_->x, ny - player_->y));
            }
        }
    }
    if (out.use.kind >= 0 && useAway <= enemyAway) out.shown = out.use;
    else if (out.enemy) out.shown = {Settings::kEnemy, *out.enemy};
    return out;
}

// The left button's part of the use button: the hero goes up to a person,
// a chest or an item and talks, opens or picks up.
void Game::padUse() {
    constexpr unsigned kKinds = (1u << Settings::kPerson) | (1u << Settings::kObject) | (1u << Settings::kItem);
    const auto aim = padAim();
    const ClickTarget target = aim ? clickTarget(aim->x, aim->y, kKinds) : padTargets().use;
    pad_.useHold = false;
    pad_.useObject.reset();
    auto going = [&] {
        pad_.useTicks = kUseTicks;
        pad_.walking = false;
        walkTarget_.reset();
    };
    switch (target.kind) {
        case Settings::kPerson:
            objectTarget_.reset();
            if (applyTalkRequest(TalkRequest::talkTo(target.index))) going();
            return;
        case Settings::kObject:
            talkTarget_.reset();
            if (applyTalkRequest(TalkRequest::useObject(target.index))) going();
            pad_.useObject = target.index;
            return;
        case Settings::kItem: {
            attackTarget_.reset();
            talkTarget_.reset();
            objectTarget_.reset();
            going();
            const auto& g = world_.groundItems[target.index];
            walkTarget_.emplace(g.x, g.y);
            return;
        }
        default: break;
    }
    // A switch that only has to be held has no script to find it by.
    double nearest = kHoldRange;
    for (std::size_t i = 0; i < world_.control.placements.size(); ++i) {
        const auto& p = world_.control.placements[i];
        if (p.group != ScenarioControl::Group::Object) continue;
        const auto* o = world_.sceneObject(ScenarioControl::idBase(p.group) + p.id);
        if (!o || !world_.objectState(*o, World::kShown) || !world_.objectState(*o, World::kUsable)) continue;
        const double nx = std::clamp(player_->x, double(p.x + p.rect[0]), double(p.x + p.rect[2]));
        const double ny = std::clamp(player_->y, double(p.y + p.rect[1]), double(p.y + p.rect[3]));
        const double d = std::hypot(nx - player_->x, ny - player_->y);
        if (d > nearest) continue;
        nearest = d;
        pad_.useObject = i;
        pad_.useHold = true;
    }
}

// The right button's: the chosen spell where the right stick aims, at the
// nearest monster, or straight ahead; with the attack chosen, a strike.
void Game::padCast() {
    std::optional<std::size_t> enemy;
    double wx, wy;
    if (const auto aim = padAim()) {
        screenToWorld(pixelX(aim->x), pixelY(aim->y), wx, wy);
        if (const auto t = clickTarget(aim->x, aim->y, 1u << Settings::kEnemy); t.kind == Settings::kEnemy) enemy = t.index;
    } else {
        double dx, dy;
        screenToWorld(pad_.faceX * kAimLength, pad_.faceY * kAimLength, dx, dy);
        wx = player_->x + dx;
        wy = player_->y + dy;
        enemy = padTargets().enemy;
    }
    if (enemy && (world_.rules.spellsAimAtEnemy || !padAim())) {
        wx = world_.actors[*enemy].character.x;
        wy = world_.actors[*enemy].character.y;
    }
    if (pad_.attack && startCombo(wx, wy)) return;  // both buttons, as with the mouse
    if (spells_.knows(spells_.selected)) {
        startCast(wx, wy, world_.rules.spellsAimAtEnemy ? enemy : std::nullopt);
    } else if (!startCombo(wx, wy) && enemy) {
        attackTarget_ = enemy;
        talkTarget_.reset();
        objectTarget_.reset();
        pad_.attackTap = kTapTicks;
    }
}

// The next spell on the F1-F8 bar, with the attack (F9) before the first.
void Game::padSpell(int by) {
    std::vector<int> slots{-1};
    int at = 0;
    for (int slot = 0; slot < kSpellBarSize; ++slot) {
        const int spell = spells_.bar[static_cast<std::size_t>(slot)];
        if (!spells_.knows(spell)) continue;
        if (spell == spells_.selected) at = static_cast<int>(slots.size());
        slots.push_back(slot);
    }
    const int count = static_cast<int>(slots.size());
    const int slot = slots[static_cast<std::size_t>((at + by + count) % count)];
    sendKey(slot < 0 ? SDLK_F9 : SDLK_F1 + slot);
}

// Tab and a click's: the companion jumps on the target or dashes at it.
void Game::padPartner(bool dash) {
    if (!partner_) {
        notYet("Companions");
        return;
    }
    SDL_FPoint at;
    if (const auto aim = padAim()) {
        at = *aim;
    } else {
        int sx, sy;
        if (const auto enemy = padTargets().enemy) {
            const Character& c = world_.actors[*enemy].character;
            worldToScreen(static_cast<int>(c.x), static_cast<int>(c.y), sx, sy);
            at = onScreen(sx, sy - 40);  // the middle of the body, as enemyAt looks for
        } else {
            worldToScreen(static_cast<int>(player_->x), static_cast<int>(player_->y), sx, sy);
            at = onScreen(sx, sy);
            at.x += pad_.faceX * kAimLength;
            at.y += pad_.faceY * kAimLength;
        }
    }
    partnerOrder(at.x, at.y, dash);
}

HeroInput Game::padHeroInput() const {
    HeroInput in;
    const PadContext context = padContext();
    if (context != PadContext::World && context != PadContext::Map) return in;
    in.running = pad_.run;
    if (pad_.attack || pad_.attackTap > 0) {
        const auto aim = padAim();
        std::optional<std::size_t> enemy;
        if (aim) {
            if (const auto t = clickTarget(aim->x, aim->y, 1u << Settings::kEnemy); t.kind == Settings::kEnemy) enemy = t.index;
        } else {
            enemy = padTargets().enemy;
            if (enemy) {
                const Character& c = world_.actors[*enemy].character;
                if (!bowInHand() && std::hypot(c.x - player_->x, c.y - player_->y) > kAttackRange) enemy.reset();
            }
        }
        in.held = true;
        double wx, wy;
        if (enemy) {
            in.aim = HeroInput::Aim::Enemy;
            in.index = static_cast<std::uint32_t>(*enemy);
            wx = world_.actors[*enemy].character.x;
            wy = world_.actors[*enemy].character.y;
        } else if (aim) {
            in.stayPut = true;
            screenToWorld(pixelX(aim->x), pixelY(aim->y), wx, wy);
        } else {
            in.stayPut = true;
            screenToWorld(pad_.faceX * kAimLength, pad_.faceY * kAimLength, wx, wy);
            wx += player_->x;
            wy += player_->y;
        }
        in.x = static_cast<float>(wx);
        in.y = static_cast<float>(wy);
        return in;
    }
    if (pad_.use && pad_.useHold && pad_.useObject) {
        in.held = true;
        in.object = static_cast<std::int32_t>(*pad_.useObject);
        in.x = static_cast<float>(player_->x);
        in.y = static_cast<float>(player_->y);
        return in;
    }
    // On the way to what use was pressed for, the stick waits a moment.
    if (pad_.useTicks > 0 && (talkTarget_ || objectTarget_ || (walkTarget_ && !pad_.walking))) return in;
    if (std::hypot(pad_.sticks[0], pad_.sticks[1]) > kStickDead) {
        // Any direction on the screen: towards a point well ahead.
        double dx, dy;
        screenToWorld(pad_.sticks[0], pad_.sticks[1], dx, dy);
        const double length = std::hypot(dx, dy);
        in.held = true;
        in.x = static_cast<float>(player_->x + dx / length * 1500);
        in.y = static_cast<float>(player_->y + dy / length * 1500);
    }
    return in;
}

// After the hero's tick: whether the stick is what set them walking, and a
// tap of attack is over once its blow has begun.
void Game::padAfterHero() {
    if (!pad_.inUse || !player_) return;
    const bool stick = std::hypot(pad_.sticks[0], pad_.sticks[1]) > kStickDead;
    if (stick && walkTarget_ && !talkTarget_ && !objectTarget_ && pad_.useTicks == 0) pad_.walking = true;
    if (!walkTarget_) pad_.walking = false;
    const int chart = player_->chart();
    if ((chart == chart::kPlayerPunch || chart == chart::kPlayerShoot) && swingTicks_ == 0) pad_.attackTap = 0;
}

// The next of the windows the hero has keys for, in place of the one open.
void Game::padSwitchWindow(int by) {
    if (openShop_ || warpOpen_ || helpOpen_ || cardGame_.open() || changeColor_) return;
    const std::pair<bool, SDL_Keycode> windows[] = {{showInventory_, SDLK_i}, {specialOpen_, SDLK_x},  {showStatus_, SDLK_s},
                                                    {magicOpen_, SDLK_m},     {missionsOpen_, SDLK_q}, {mapOpen_, SDLK_n}};
    const int count = static_cast<int>(std::size(windows));
    int at = 0;
    while (at < count && !windows[at].first) ++at;
    if (at == count) return;
    const SDL_Keycode next = windows[(at + by + count) % count].second;
    if (rightWindowOpen()) closeInventory();
    showStatus_ = false;
    closeMagicWindow();
    closeMissions();
    closeAreaMap();
    playSound(0x3a);
    sendKey(next);
}

std::vector<SDL_Point> Game::padSpots() const {
    std::vector<SDL_Point> spots;
    // Each window's spots are in its own coordinates; the belt's, which come
    // with the bag's, are the panel's.
    std::size_t done = 0;
    auto place = [&](int x) {
        for (; done < spots.size(); ++done) spots[done].x += spots[done].y >= kPanelTop ? rightX() : x;
    };
    if (cardGame_.open()) {
        cardSpots(spots);
        place(middleX());
        return spots;
    }
    if (changeColor_) {
        colorSpots(spots);
        place(middleX());
        return spots;
    }
    if (helpOpen_) return spots;
    if (missionsOpen_) {
        missionSpots(spots);
        place(middleX());
        return spots;
    }
    if (openShop_) shopSpots(spots);
    if (warpOpen_) warpSpots(spots);
    if (showStatus_ && !openShop_) statusSpots(spots);
    if (magicOpen_ && !openShop_) magicSpots(spots);
    place(leftX());
    if (showInventory_) itemSpots(spots);
    if (specialOpen_) specialSpots(spots);
    place(rightX());
    return spots;
}

// The nearest spot that way, those straight ahead first; with none, a
// cell's width further.
void Game::stepPadPointer(SDL_Keycode key) {
    const float dx = key == SDLK_LEFT ? -1.0f : key == SDLK_RIGHT ? 1.0f : 0.0f;
    const float dy = key == SDLK_UP ? -1.0f : key == SDLK_DOWN ? 1.0f : 0.0f;
    const auto spots = padSpots();
    float best = INFINITY;
    SDL_FPoint to = pad_.pointer;
    for (const SDL_Point& s : spots) {
        const float x = static_cast<float>(s.x) - pad_.pointer.x, y = static_cast<float>(s.y) - pad_.pointer.y;
        const float along = x * dx + y * dy, aside = std::abs(x * dy) + std::abs(y * dx);
        if (along < 3 || aside > along * 4) continue;
        if (const float d = along + aside * 2; d < best) {
            best = d;
            to = {static_cast<float>(s.x), static_cast<float>(s.y)};
        }
    }
    if (spots.empty()) to = {pad_.pointer.x + dx * 32, pad_.pointer.y + dy * 32};
    pad_.pointer = {std::clamp(to.x, 0.0f, static_cast<float>(screenWidth()) - 1.0f), std::clamp(to.y, 0.0f, kScreenHeight - 1.0f)};
}

// The left stick moves the pointer over windows, every frame rather than
// every tick so it runs smoothly.
void Game::movePadPointer() {
    const Uint64 now = SDL_GetTicks64();
    const double seconds = static_cast<double>(std::min<Uint64>(now - std::exchange(pad_.movedAt, now), 50)) / 1000.0;
    if (!pad_.inUse || padContext() != PadContext::Window || pad_.arrowWait) return;
    const float x = pad_.sticks[0], y = pad_.sticks[1];
    const float push = std::hypot(x, y);
    if (push <= kStickDead) return;
    // Gently near the middle, for small things.
    const auto step = static_cast<float>(seconds * kPointerSpeed) * std::min(1.0f, push) * std::min(1.0f, push);
    pad_.pointer.x = std::clamp(pad_.pointer.x + x / push * step, 0.0f, static_cast<float>(screenWidth()) - 1.0f);
    pad_.pointer.y = std::clamp(pad_.pointer.y + y / push * step, 0.0f, kScreenHeight - 1.0f);
}

// What the buttons do where it is not plain to see.
void Game::renderPadHint() {
    if (!pad_.inUse) return;
    const char* hint = nullptr;
    if (goldSplit_) hint = "LEFT/RIGHT: 1   UP/DOWN: 100   A: TAKE   B: CANCEL";
    else if (saveQuestion_) hint = "A: YES   B: NO";
    else if (newCharacter_ && newCharacter_->step == NewCharacter::Step::Name) hint = "UP/DOWN: LETTER   RIGHT: ADD   LEFT: DELETE   A: OK   B: BACK";
    else if (loadData_ && loadData_->step == LoadData::Step::Choose && !optionsOpen_) hint = "A: LOAD   X: DELETE   B: BACK";
    if (!hint) return;
    const int w = uiTextWidth(hint) + 16;
    // Over the name screen's BACK and OK, else at the very bottom.
    const SDL_Rect box{(kScreenWidth - w) / 2, kScreenHeight - (newCharacter_ ? 50 : 22), w, 18};
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 200);
    SDL_RenderFillRect(renderer_, &box);
    uiText(box.x + 8, box.y + 4, hint, {225, 220, 205, 255});
}

}  // namespace sf
