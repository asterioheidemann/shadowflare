// The CONTROLLER BUTTONS screen (Settings Menu): a drawing of a controller
// with what each of its buttons does beside it, and every action in a list
// below. Pick an action and press the button it should be on; with the
// 2ND ACTION button held, it goes on that button's second action. The two
// change places, so nothing is lost. Works with the mouse too: click an
// action, then a button on the drawing.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>

#include "core/log.h"
#include "game/game.h"
#include "render/tiny_font.h"

namespace sf {

namespace {

constexpr SDL_Rect kPanel{10, 6, 620, 468};
// The drawing, in its own units, one a screen pixel.
constexpr int kPictureX = 184, kPictureY = 48, kPictureW = 272, kPictureH = 196;
constexpr int kDetail = 3;  // the picture's pixels per screen pixel

// The list: the actions, then these three.
constexpr int kVibration = static_cast<int>(kPadActions), kDefaults = kVibration + 1, kBack = kDefaults + 1, kChoices = kBack + 1;
constexpr int kColumns = 3, kRows = (kChoices + kColumns - 1) / kColumns;
constexpr int kListX = 24, kListY = 266, kColumnWidth = 200, kRowHeight = 14;

constexpr int kListenTicks = 6 * kTicksPerSecond;

constexpr SDL_Color kTitle{255, 210, 80, 255};
constexpr SDL_Color kLabel{225, 220, 205, 255};
constexpr SDL_Color kFaint{120, 115, 108, 255};
constexpr SDL_Color kLine{150, 130, 90, 255};

// Where each button is on the drawing, how big its light is, and where
// its label goes: on the left or the right, in rows from the top.
struct Place {
    float x, y;
    float w, h;  // half the light's size
    bool left;
    int row;
};
constexpr std::array<Place, kPadButtons> kPlaces{{
    {202, 100, 13, 13, false, 6},  // A
    {220, 82, 13, 13, false, 5},   // B
    {184, 82, 13, 13, false, 4},   // X
    {202, 64, 13, 13, false, 3},   // Y
    {72, 29, 32, 10, true, 1},     // LB
    {200, 29, 32, 10, false, 1},   // RB
    {72, 14, 20, 13, true, 0},     // LT
    {200, 14, 20, 13, false, 0},   // RT
    {116, 76, 10, 10, true, 2},    // View
    {156, 76, 10, 10, false, 2},   // Menu
    {70, 82, 22, 22, true, 3},     // L3
    {168, 122, 22, 22, false, 7},  // R3
    {104, 109, 10, 11, true, 4},   // Up
    {104, 135, 10, 11, true, 7},   // Down
    {91, 122, 11, 10, true, 5},    // Left
    {117, 122, 11, 10, true, 6},   // Right
}};
constexpr int kLabelY = 52, kLabelStep = 25, kLeftX = 20, kRightX = 474, kLabelWidth = 146;

SDL_Rect labelRect(PadButton b) {
    const Place& p = kPlaces[static_cast<std::size_t>(b)];
    return {p.left ? kLeftX : kRightX, kLabelY + p.row * kLabelStep, kLabelWidth, kLabelStep - 2};
}

SDL_Rect choiceRect(int choice) {
    return {kListX + choice / kRows * kColumnWidth, kListY + choice % kRows * kRowHeight, kColumnWidth - 8, kRowHeight};
}

bool inside(const SDL_Rect& r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

// The button on the drawing, or whose label, is at a point on the screen.
std::optional<PadButton> buttonAt(int x, int y) {
    std::optional<PadButton> best;
    float nearest = 1.0f;
    for (std::size_t i = 0; i < kPadButtons; ++i) {
        const auto b = static_cast<PadButton>(i);
        if (inside(labelRect(b), x, y)) return b;
        const Place& p = kPlaces[i];
        const float d = std::hypot((static_cast<float>(x - kPictureX) - p.x) / p.w, (static_cast<float>(y - kPictureY) - p.y) / p.h);
        if (d < nearest) {
            nearest = d;
            best = b;
        }
    }
    return best;
}

// Distances to shapes, less than 0 inside, which the drawing is made of.
float circle(float x, float y, float cx, float cy, float r) { return std::hypot(x - cx, y - cy) - r; }

float roundBox(float x, float y, float cx, float cy, float hw, float hh, float r) {
    const float dx = std::abs(x - cx) - hw + r, dy = std::abs(y - cy) - hh + r;
    return std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - r;
}

// A thick line whose thickness goes from ra to rb.
float limb(float x, float y, float ax, float ay, float bx, float by, float ra, float rb) {
    const float ux = bx - ax, uy = by - ay;
    const float t = std::clamp(((x - ax) * ux + (y - ay) * uy) / (ux * ux + uy * uy), 0.0f, 1.0f);
    return std::hypot(x - ax - ux * t, y - ay - uy * t) - (ra + (rb - ra) * t);
}

// The two joined with a soft corner of about k.
float join(float a, float b, float k) {
    const float h = std::max(k - std::abs(a - b), 0.0f) / k;
    return std::min(a, b) - h * h * k / 4;
}

struct Rgb {
    float r, g, b;
};

// The whole controller, seen from the front: no maker's in particular.
std::vector<std::uint32_t> drawController() {
    constexpr int w = kPictureW * kDetail, h = kPictureH * kDetail;
    std::vector<std::uint32_t> out(static_cast<std::size_t>(w) * h);
    for (int py = 0; py < h; ++py) {
        for (int px = 0; px < w; ++px) {
            const float x = (static_cast<float>(px) + 0.5f) / kDetail, y = (static_cast<float>(py) + 0.5f) / kDetail;
            const float mx = std::min(x, kPictureW - x);  // both halves are alike but for the sticks and buttons
            Rgb c{0, 0, 0};
            float alpha = 0;
            auto paint = [&](float d, Rgb with, float strength = 1.0f) {
                const float a = std::clamp(0.5f - d * kDetail, 0.0f, 1.0f) * strength;
                if (a <= 0) return;
                const float total = a + alpha * (1 - a);
                c = {(with.r * a + c.r * alpha * (1 - a)) / total, (with.g * a + c.g * alpha * (1 - a)) / total,
                     (with.b * a + c.b * alpha * (1 - a)) / total};
                alpha = total;
            };
            auto shade = [](Rgb v, float by) { return Rgb{v.r * by, v.g * by, v.b * by}; };
            // A raised part: a dark edge, and lighter towards its top.
            auto part = [&](float d, Rgb with, float top, float height) {
                paint(d - 1.2f, {14, 14, 18});
                paint(d, shade(with, 1.25f - 0.5f * std::clamp((y - top) / height, 0.0f, 1.0f)));
            };

            part(roundBox(mx, y, 72, 15, 18, 13, 9), {74, 76, 86}, 2, 26);   // triggers
            part(roundBox(mx, y, 72, 33, 32, 10, 8), {104, 106, 118}, 23, 20);  // bumpers

            // The body: a slab with a grip either side.
            float body = roundBox(x, y, kPictureW / 2.0f, 82, 98, 46, 40);
            body = join(body, limb(mx, y, 52, 92, 32, 160, 35, 24), 26);
            paint(body - 1.6f, {12, 12, 16});
            paint(body, shade({66, 68, 78}, 1.18f - 0.5f * std::clamp((y - 36) / 150, 0.0f, 1.0f)));
            // Light along its upper edge.
            paint(std::abs(body + 2.2f) - 0.7f, {190, 194, 208}, 0.35f * std::clamp((90 - y) / 50, 0.0f, 1.0f));

            for (const auto& [sx, sy] : {std::pair{70.0f, 82.0f}, std::pair{168.0f, 122.0f}}) {
                part(circle(x, y, sx, sy, 21), {38, 39, 46}, sy - 21, 42);
                part(circle(x, y, sx, sy, 15), {92, 94, 106}, sy - 15, 30);
                paint(circle(x, y, sx, sy, 10.5f), shade({70, 72, 82}, 0.8f + 0.4f * std::clamp((y - sy + 10) / 20, 0.0f, 1.0f)));
            }

            part(circle(x, y, 104, 122, 23), {50, 51, 60}, 99, 46);
            part(std::min(roundBox(x, y, 104, 122, 7, 19, 2.5f), roundBox(x, y, 104, 122, 19, 7, 2.5f)), {112, 114, 126}, 103, 38);

            constexpr std::pair<PadButton, Rgb> kFaces[] = {
                {PadButton::A, {66, 142, 70}}, {PadButton::B, {176, 58, 52}}, {PadButton::X, {54, 96, 172}}, {PadButton::Y, {190, 148, 44}}};
            for (const auto& [b, colour] : kFaces) {
                const Place& p = kPlaces[static_cast<std::size_t>(b)];
                part(circle(x, y, p.x, p.y, 9.5f), colour, p.y - 9.5f, 19);
            }

            for (const float bx : {116.0f, 156.0f}) part(circle(x, y, bx, 76, 6), {112, 114, 126}, 70, 12);
            // View's two panes and Menu's three lines.
            for (const auto& [ox, oy] : {std::pair{-1.0f, -1.0f}, std::pair{1.0f, 1.0f}}) {
                paint(std::abs(roundBox(x, y, 116 + ox, 76 + oy, 2, 1.7f, 0.2f)) - 0.35f, {20, 20, 24});
            }
            for (const float line : {-2.0f, 0.0f, 2.0f}) paint(roundBox(x, y, 156, 76 + line, 2.8f, 0.5f, 0.1f), {20, 20, 24});
            part(circle(x, y, kPictureW / 2.0f, 54, 9), {84, 86, 98}, 45, 18);

            auto byte = [](float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.0f, 255.0f)); };
            out[static_cast<std::size_t>(py) * w + static_cast<std::size_t>(px)] =
                byte(alpha * 255) << 24 | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
        }
    }
    return out;
}

// A soft light, white, for a button that is chosen or held.
std::vector<std::uint32_t> drawGlow(int size) {
    std::vector<std::uint32_t> out(static_cast<std::size_t>(size) * size);
    const float r = static_cast<float>(size) / 2;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float d = std::hypot(static_cast<float>(x) + 0.5f - r, static_cast<float>(y) + 0.5f - r) / r;
            const float a = d < 0.7f ? 0.5f + 0.5f * d / 0.7f : std::clamp((1 - d) / 0.3f, 0.0f, 1.0f);
            out[static_cast<std::size_t>(y) * size + static_cast<std::size_t>(x)] = static_cast<std::uint32_t>(a * 255) << 24 | 0xffffffu;
        }
    }
    return out;
}

TexturePtr texture(SDL_Renderer* renderer, const std::vector<std::uint32_t>& pixels, int w) {
    const int h = static_cast<int>(pixels.size()) / w;
    TexturePtr t(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h));
    if (!t) {
        log::warn("No controller picture: {}", SDL_GetError());
        return t;
    }
    SDL_UpdateTexture(t.get(), nullptr, pixels.data(), w * 4);
    SDL_SetTextureBlendMode(t.get(), SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t.get(), SDL_ScaleModeLinear);
    return t;
}

std::string slotName(const PadBindings& pad, const std::optional<PadSlot>& slot) {
    if (!slot) return "-";
    const auto button = PadBindings::label(slot->button);
    return slot->shifted ? std::format("{}+{}", PadBindings::label(pad.modifier()), button) : std::string(button);
}

}  // namespace

void Game::openPadRemap() {
    padRemap_ = PadRemap{};
    pad_.arrowWait = true;
}

void Game::padRemapChoose(int choice) {
    auto& r = *padRemap_;
    r.choice = choice;
    r.note.clear();
    if (choice == kBack) {
        playSound(0x39);
        padRemap_.reset();
    } else if (choice == kVibration) {
        playSound(0x37);
        settings_.vibration = !settings_.vibration;
        saveSettings();
        shakePad(0.6f, 0.4f, 250);  // how it feels, when just turned on
    } else if (choice == kDefaults) {
        playSound(0x38);
        settings_.pad = PadBindings();
        saveSettings();
        r.shifted = false;
        r.note = "THE BUTTONS ARE BACK TO WHAT THEY WERE AT FIRST";
    } else {
        playSound(0x37);
        r.listening = kListenTicks;
        r.modifierDown = false;
    }
}

void Game::padRemapAssign(PadSlot slot) {
    auto& r = *padRemap_;
    const auto action = static_cast<PadAction>(r.choice);
    r.listening = 0;
    pad_.arrow = 0;
    pad_.arrowWait = true;  // the d-pad may be what was just pressed
    const PadAction was = settings_.pad.at(slot.button, slot.shifted);
    if (!settings_.pad.assign(action, slot)) {
        playSound(0x39);
        r.note = std::format("{} CANNOT GO ON {}", PadBindings::label(action), slotName(settings_.pad, slot));
        return;
    }
    playSound(0x38);
    saveSettings();
    r.shifted = slot.shifted;
    r.note = std::format("{} IS NOW ON {}", PadBindings::label(action), slotName(settings_.pad, settings_.pad.find(action)));
    if (was != action && was != PadAction::None) {
        const auto to = settings_.pad.find(was);
        r.note += to ? std::format("   {} MOVED TO {}", PadBindings::label(was), slotName(settings_.pad, to))
                     : std::format("   {} HAS NO BUTTON NOW", PadBindings::label(was));
    }
    log::info("Controller: {}", settings_.pad.write());
}

void Game::padRemapButton(PadButton button, bool down) {
    auto& r = *padRemap_;
    const bool modifier = button == settings_.pad.modifier();
    if (r.listening > 0) {
        // Held, the modifier asks for a second action; let go of alone, it
        // is the button wanted.
        if (modifier && static_cast<PadAction>(r.choice) != PadAction::Modifier) {
            if (down) {
                r.modifierDown = true;
                r.shifted = true;
            } else if (r.modifierDown) {
                padRemapAssign({button, false});
            }
        } else if (down) {
            padRemapAssign({button, r.modifierDown});
        }
        return;
    }
    if (modifier) {
        // A look at the second actions; then back to where the choice is.
        const auto slot = r.choice < kVibration ? settings_.pad.find(static_cast<PadAction>(r.choice)) : std::nullopt;
        r.shifted = down || (slot && slot->shifted);
        return;
    }
    if (!down) return;
    switch (button) {
        case PadButton::A: padRemapChoose(r.choice); break;
        case PadButton::B: padRemapChoose(kBack); break;
        case PadButton::Up: padRemapKey(pad_.arrow = SDLK_UP); break;
        case PadButton::Down: padRemapKey(pad_.arrow = SDLK_DOWN); break;
        case PadButton::Left: padRemapKey(pad_.arrow = SDLK_LEFT); break;
        case PadButton::Right: padRemapKey(pad_.arrow = SDLK_RIGHT); break;
        default: break;
    }
    pad_.arrowTicks = 0;
}

void Game::padRemapKey(SDL_Keycode key) {
    auto& r = *padRemap_;
    if (r.listening > 0) {
        if (key == SDLK_ESCAPE) r.listening = 0;
        return;
    }
    int to = r.choice;
    switch (key) {
        case SDLK_UP: to = (to + kChoices - 1) % kChoices; break;
        case SDLK_DOWN: to = (to + 1) % kChoices; break;
        case SDLK_LEFT: to -= kRows; break;
        case SDLK_RIGHT: to += kRows; break;
        case SDLK_TAB: r.shifted = !r.shifted; return;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE: padRemapChoose(r.choice); return;
        case SDLK_ESCAPE: padRemapChoose(kBack); return;
        default: return;
    }
    if (to < 0 || to >= kChoices || to == r.choice) return;
    r.choice = to;
    r.note.clear();
    // The drawing shows where it is.
    if (to < kVibration) {
        if (const auto slot = settings_.pad.find(static_cast<PadAction>(to))) r.shifted = slot->shifted;
    }
}

void Game::padRemapEvent(const SDL_Event& event) {
    auto& r = *padRemap_;
    switch (event.type) {
        case SDL_QUIT: quit_ = true; break;
        case SDL_KEYDOWN: padRemapKey(event.key.keysym.sym); break;
        case SDL_MOUSEBUTTONDOWN: {
            const int x = event.button.x, y = event.button.y;
            if (event.button.button != SDL_BUTTON_LEFT) {
                r.listening = 0;
                break;
            }
            for (int c = 0; c < kChoices; ++c) {
                if (!inside(choiceRect(c), x, y)) continue;
                padRemapChoose(c);
                return;
            }
            const auto button = buttonAt(x, y);
            if (!button) break;
            if (r.listening > 0) {
                padRemapAssign({*button, r.shifted && static_cast<PadAction>(r.choice) != PadAction::Modifier});
            } else if (*button == settings_.pad.modifier()) {
                r.shifted = !r.shifted;
            } else if (const PadAction on = settings_.pad.at(*button, r.shifted); on != PadAction::None) {
                r.choice = static_cast<int>(on);
                r.note.clear();
            }
            break;
        }
        default: break;
    }
}

void Game::tickPadRemap() {
    auto& r = *padRemap_;
    if (r.listening > 0 && --r.listening == 0) r.modifierDown = false;
}

void Game::renderPadRemap() {
    const auto& r = *padRemap_;
    const PadBindings& pad = settings_.pad;
    shadeScreen(150);
    // The list lies in a well of its own.
    StoneWindow window{kPanel.w, kPanel.h, {}};
    window.parts.push_back({StonePart::Kind::Well, {kListX - 4 - kPanel.x, kListY - 6 - kPanel.y, kColumns * kColumnWidth, kRows * kRowHeight + 8}});
    drawStone(window, kPanel.x, kPanel.y);

    auto centred = [&](int y, std::string_view text, SDL_Color color) { uiText((kScreenWidth - uiTextWidth(text)) / 2, y, text, color); };
    centred(14, "CONTROLLER BUTTONS", kTitle);
    centred(30, r.shifted ? std::format("WITH {} HELD", PadBindings::label(pad.modifier())) : std::string("PRESSED ALONE"), r.shifted ? kLabel : kFaint);

    if (!padPicture_) padPicture_ = texture(renderer_, drawController(), kPictureW * kDetail);
    if (!padGlow_) padGlow_ = texture(renderer_, drawGlow(96), 96);
    const SDL_Rect picture{kPictureX, kPictureY, kPictureW, kPictureH};
    if (padPicture_) SDL_RenderCopy(renderer_, padPicture_.get(), nullptr, &picture);

    const auto chosen = r.choice < kVibration ? pad.find(static_cast<PadAction>(r.choice)) : std::nullopt;
    auto light = [&](PadButton b, SDL_Color color) {
        if (!padGlow_) return;
        const Place& p = kPlaces[static_cast<std::size_t>(b)];
        const SDL_FRect at{kPictureX + p.x - p.w * 1.25f, kPictureY + p.y - p.h * 1.25f, p.w * 2.5f, p.h * 2.5f};
        SDL_SetTextureColorMod(padGlow_.get(), color.r, color.g, color.b);
        SDL_SetTextureAlphaMod(padGlow_.get(), color.a);
        SDL_RenderCopyF(renderer_, padGlow_.get(), nullptr, &at);
    };
    const bool blink = ticks_ / 6 % 2 == 0;
    if (chosen && (r.listening == 0 || blink)) {
        light(chosen->button, {255, 200, 60, 200});
        if (chosen->shifted) light(pad.modifier(), {255, 200, 60, 110});
    }
    for (std::size_t i = 0; i < kPadButtons; ++i) {
        const auto b = static_cast<PadButton>(i);
        const Place& p = kPlaces[i];
        if (pad_.down[i]) light(b, {120, 220, 255, 220});
        if (b <= PadButton::RT) {
            const auto letter = PadBindings::label(b);
            const int x = kPictureX + static_cast<int>(p.x) - uiTextWidth(letter) / 2, y = kPictureY + static_cast<int>(p.y) - 5;
            uiText(x + 1, y + 1, letter, {0, 0, 0, 255});
            uiText(x, y, letter, {255, 255, 255, 255});
        }

        const PadAction action = pad.at(b, r.shifted);
        const bool modifier = b == pad.modifier();
        const bool on = chosen && chosen->button == b && chosen->shifted == r.shifted;
        const SDL_Rect label = labelRect(b);
        const SDL_Color line = on ? kTitle : SDL_Color{kLine.r, kLine.g, kLine.b, 70};
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer_, line.r, line.g, line.b, line.a);
        const int from = p.left ? label.x + label.w : label.x - 4, y = label.y + 11;
        SDL_RenderDrawLine(renderer_, from, y, kPictureX + static_cast<int>(p.x + (p.left ? -p.w : p.w) * 0.8f), kPictureY + static_cast<int>(p.y));
        const std::string_view does = r.shifted && modifier ? "HELD" : PadBindings::label(action);
        const std::string_view name = PadBindings::label(b);
        const int nameX = p.left ? label.x + label.w - 4 - uiTextWidth(name) : label.x;
        const int doesX = p.left ? label.x + label.w - 4 - uiTextWidth(does) : label.x;
        drawText(renderer_, p.left ? label.x + label.w - 4 - textWidth(name, 1) : nameX, label.y, name, kFaint, 1);
        uiText(doesX, label.y + 7, does, on ? kTitle : action == PadAction::None && !modifier ? kFaint : kLabel);
    }

    for (int c = 0; c < kChoices; ++c) {
        const SDL_Rect at = choiceRect(c);
        if (c == r.choice) {
            SDL_SetRenderDrawColor(renderer_, 90, 70, 30, 150);
            const SDL_Rect bar{at.x - 4, at.y - 2, at.w + 4, at.h};
            SDL_RenderFillRect(renderer_, &bar);
        }
        if (c == kVibration) {
            const std::string_view is = settings_.vibration ? "ON" : "OFF";
            uiText(at.x, at.y, "VIBRATION", kLabel);
            uiText(at.x + at.w - 8 - uiTextWidth(is), at.y, is, settings_.vibration ? kTitle : kFaint);
            continue;
        }
        if (c >= kDefaults) {
            uiText(at.x, at.y, c == kDefaults ? "RESTORE DEFAULTS" : "BACK", kTitle);
            continue;
        }
        const auto action = static_cast<PadAction>(c);
        const auto slot = pad.find(action);
        uiText(at.x, at.y, PadBindings::label(action), kLabel);
        const std::string on = c == r.choice && r.listening > 0 ? (blink ? "?" : "") : slotName(pad, slot);
        uiText(at.x + at.w - 8 - uiTextWidth(on), at.y, on, slot ? kTitle : kFaint);
    }

    const int y = kPanel.y + kPanel.h - 32;
    if (r.listening > 0) {
        const auto action = static_cast<PadAction>(r.choice);
        centred(y, std::format("PRESS THE BUTTON FOR {}   ({})", PadBindings::label(action), (r.listening + kTicksPerSecond - 1) / kTicksPerSecond), kTitle);
        if (action != PadAction::Modifier) {
            centred(y + 14, std::format("HOLD {} AND PRESS A BUTTON FOR ITS SECOND ACTION", PadBindings::label(pad.modifier())), kFaint);
        }
    } else {
        if (!r.note.empty()) centred(y, r.note, kLabel);
        centred(y + 14, std::format("A OR ENTER: CHANGE   B OR ESC: BACK   {} OR TAB: SECOND ACTIONS", PadBindings::label(pad.modifier())), kFaint);
    }
}

}  // namespace sf
