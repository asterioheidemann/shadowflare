#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace sf {

// The buttons of a game controller that can be given something to do,
// named as on an Xbox one. The sticks steer and aim and are not here;
// L3 and R3 are their clicks.
enum class PadButton { A, B, X, Y, LB, RB, LT, RT, View, Menu, L3, R3, Up, Down, Left, Right, Count };
inline constexpr std::size_t kPadButtons = static_cast<std::size_t>(PadButton::Count);

// What a button does while the hero is in the world. In menus and windows
// the buttons are fixed, so no choice here can lock the player out of them.
enum class PadAction {
    Use, Attack, Cast, PreviousSpell, NextSpell, Run, RunMode, Companion, CompanionJump, CompanionDash,
    Power, Mine, WeaponSet,
    Belt1, Belt2, Belt3, Belt4, Belt5, Belt6, Belt7, Belt8,
    Inventory, SpecialItems, Status, Magic, Missions, Map, MiniMap, Menu, Save,
    ZoomIn, ZoomOut,
    Modifier,  // held, the other buttons do their second action
    Count,
    None = Count
};
inline constexpr std::size_t kPadActions = static_cast<std::size_t>(PadAction::Count);

// Where an action sits: a button, alone or with the modifier held.
struct PadSlot {
    PadButton button = PadButton::A;
    bool shifted = false;
    bool operator==(const PadSlot&) const = default;
};

// Which button does what. Every action is on one slot at most, and Menu
// and Modifier always have one.
class PadBindings {
public:
    PadBindings();  // the defaults

    PadAction at(PadButton button, bool shifted) const { return slots_[shifted ? 1 : 0][static_cast<std::size_t>(button)]; }
    std::optional<PadSlot> find(PadAction action) const;
    PadButton modifier() const { return find(PadAction::Modifier)->button; }

    // Puts an action on a slot. What was there takes the action's old slot,
    // or is left without a button if it had none. False, with nothing
    // changed, when the slot cannot take it: the modifier's own second
    // action, the modifier as a second action, or Menu or Modifier left
    // without a button.
    bool assign(PadAction action, PadSlot slot);

    // "use:a,attack:x,mine:mod+a,status:-,...", for options.txt; "-" is an
    // action with no button.
    std::string write() const;
    // The defaults when the text is not a full, sound set of bindings. The
    // zoom and the minimap, which older files do not name, get their default
    // buttons if free.
    static PadBindings parse(std::string_view text);

    // Names for options.txt and scripted runs ("a", "lb", "up"), and for
    // the screen ("LAY A MINE", "LB").
    static std::string_view key(PadButton button);
    static std::string_view key(PadAction action);
    static std::string_view label(PadButton button);
    static std::string_view label(PadAction action);
    static std::optional<PadButton> button(std::string_view key);

    bool operator==(const PadBindings&) const = default;

private:
    void clear();
    PadAction& slot(PadSlot s) { return slots_[s.shifted ? 1 : 0][static_cast<std::size_t>(s.button)]; }
    std::array<std::array<PadAction, kPadButtons>, 2> slots_{};  // [with the modifier held][button]
};

}  // namespace sf
