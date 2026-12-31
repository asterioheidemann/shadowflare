#include "logic/pad_bindings.h"

#include <algorithm>
#include <format>
#include <utility>

namespace sf {

namespace {

struct Name {
    std::string_view key, label;
};

constexpr std::array<Name, kPadButtons> kButtons{{
    {"a", "A"}, {"b", "B"}, {"x", "X"}, {"y", "Y"}, {"lb", "LB"}, {"rb", "RB"}, {"lt", "LT"}, {"rt", "RT"},
    {"view", "VIEW"}, {"menu", "MENU"}, {"l3", "L3"}, {"r3", "R3"}, {"up", "UP"}, {"down", "DOWN"}, {"left", "LEFT"}, {"right", "RIGHT"},
}};

constexpr std::array<Name, kPadActions> kActions{{
    {"use", "TALK/USE/PICK UP"},
    {"attack", "ATTACK"},
    {"cast", "CAST SPELL"},
    {"previous_spell", "PREVIOUS SPELL"},
    {"next_spell", "NEXT SPELL"},
    {"run", "RUN (HOLD)"},
    {"run_mode", "SWITCH WALK/RUN"},
    {"companion", "COMPANION"},
    {"companion_jump", "COMPANION JUMP"},
    {"companion_dash", "COMPANION DASH"},
    {"power", "POWER MODE"},
    {"mine", "LAY A MINE"},
    {"weapon_set", "SWAP WEAPONS"},
    {"belt1", "BELT ITEM 1"},
    {"belt2", "BELT ITEM 2"},
    {"belt3", "BELT ITEM 3"},
    {"belt4", "BELT ITEM 4"},
    {"belt5", "BELT ITEM 5"},
    {"belt6", "BELT ITEM 6"},
    {"belt7", "BELT ITEM 7"},
    {"belt8", "BELT ITEM 8"},
    {"inventory", "ITEMS"},
    {"special_items", "SPECIAL ITEMS"},
    {"status", "STATUS"},
    {"magic", "MAGIC"},
    {"missions", "MISSION LIST"},
    {"map", "MAP"},
    {"mini_map", "MINIMAP ON/OFF"},
    {"menu", "SETTINGS MENU"},
    {"save", "SAVE GAME"},
    {"zoom_in", "ZOOM IN"},
    {"zoom_out", "ZOOM OUT"},
    {"modifier", "2ND ACTION (HOLD)"},
}};

constexpr std::string_view kShiftedPrefix = "mod+";
constexpr std::string_view kNoButton = "-";

template <typename Table>
std::optional<std::size_t> indexOf(const Table& table, std::string_view key) {
    const auto it = std::ranges::find(table, key, &Name::key);
    if (it == table.end()) return std::nullopt;
    return static_cast<std::size_t>(it - table.begin());
}

}  // namespace

PadBindings::PadBindings() {
    using A = PadAction;
    using B = PadButton;
    clear();
    constexpr std::pair<B, A> plain[] = {
        {B::A, A::Use}, {B::X, A::Attack}, {B::RT, A::Cast}, {B::LB, A::PreviousSpell}, {B::RB, A::NextSpell},
        {B::B, A::Run}, {B::L3, A::RunMode}, {B::Y, A::Companion}, {B::R3, A::Power}, {B::Up, A::Belt1},
        {B::Right, A::Belt2}, {B::Down, A::Belt3}, {B::Left, A::Belt4}, {B::View, A::Inventory}, {B::Menu, A::Menu},
        {B::LT, A::Modifier},
    };
    constexpr std::pair<B, A> shifted[] = {
        {B::Up, A::Belt5}, {B::Right, A::Belt6}, {B::Down, A::Belt7}, {B::Left, A::Belt8}, {B::A, A::Mine},
        {B::X, A::WeaponSet}, {B::Y, A::CompanionJump}, {B::B, A::CompanionDash}, {B::View, A::Map}, {B::Menu, A::Save},
        {B::RB, A::ZoomIn}, {B::LB, A::ZoomOut}, {B::R3, A::MiniMap},
    };
    for (const auto& [button, action] : plain) slot({button, false}) = action;
    for (const auto& [button, action] : shifted) slot({button, true}) = action;
}

void PadBindings::clear() {
    for (auto& layer : slots_) layer.fill(PadAction::None);
}

std::optional<PadSlot> PadBindings::find(PadAction action) const {
    if (action == PadAction::None) return std::nullopt;
    for (const bool shifted : {false, true}) {
        const auto& layer = slots_[shifted ? 1 : 0];
        const auto it = std::ranges::find(layer, action);
        if (it != layer.end()) return PadSlot{static_cast<PadButton>(it - layer.begin()), shifted};
    }
    return std::nullopt;
}

bool PadBindings::assign(PadAction action, PadSlot to) {
    if (action == PadAction::None || to.button == PadButton::Count) return false;
    const PadButton mod = modifier();
    if (to.shifted && (to.button == mod || action == PadAction::Modifier)) return false;
    const auto from = find(action);
    if (from == to) return true;
    const PadAction displaced = slot(to);
    if (displaced == PadAction::Modifier && (!from || from->shifted)) return false;
    if (displaced == PadAction::Menu && !from) return false;
    slot(to) = action;
    if (from) slot(*from) = displaced;
    // The button that is now the modifier has no second action of its own;
    // the one it had goes to the button that was the modifier.
    if (const PadButton now = modifier(); now != mod) std::swap(slot({now, true}), slot({mod, true}));
    return true;
}

std::string PadBindings::write() const {
    std::string out;
    for (std::size_t a = 0; a < kPadActions; ++a) {
        const auto at = find(static_cast<PadAction>(a));
        out += std::format("{}{}:{}{}", out.empty() ? "" : ",", kActions[a].key, at && at->shifted ? kShiftedPrefix : "",
                           at ? key(at->button) : kNoButton);
    }
    return out;
}

PadBindings PadBindings::parse(std::string_view text) {
    PadBindings b;
    b.clear();
    std::array<bool, kPadActions> named{};
    while (!text.empty()) {
        const auto comma = text.find(',');
        const auto item = text.substr(0, comma);
        text.remove_prefix(comma == std::string_view::npos ? text.size() : comma + 1);
        const auto colon = item.find(':');
        if (colon == std::string_view::npos) return {};
        const auto action = indexOf(kActions, item.substr(0, colon));
        if (!action || named[*action]) return {};
        named[*action] = true;
        auto name = item.substr(colon + 1);
        if (name == kNoButton) continue;
        const bool shifted = name.starts_with(kShiftedPrefix);
        if (shifted) name.remove_prefix(kShiftedPrefix.size());
        const auto on = button(name);
        if (!on || b.at(*on, shifted) != PadAction::None) return {};
        b.slot({*on, shifted}) = static_cast<PadAction>(*action);
    }
    const auto mod = b.find(PadAction::Modifier);
    if (!mod || mod->shifted || b.at(mod->button, true) != PadAction::None || !b.find(PadAction::Menu)) return {};
    for (const PadAction added : {PadAction::ZoomIn, PadAction::ZoomOut, PadAction::MiniMap}) {
        if (named[static_cast<std::size_t>(added)]) continue;
        const PadSlot home = *PadBindings().find(added);
        if (home.button != mod->button && b.at(home.button, home.shifted) == PadAction::None) b.slot(home) = added;
    }
    return b;
}

std::string_view PadBindings::key(PadButton button) { return button == PadButton::Count ? "" : kButtons[static_cast<std::size_t>(button)].key; }
std::string_view PadBindings::key(PadAction action) { return action == PadAction::None ? "" : kActions[static_cast<std::size_t>(action)].key; }
std::string_view PadBindings::label(PadButton button) { return button == PadButton::Count ? "" : kButtons[static_cast<std::size_t>(button)].label; }
std::string_view PadBindings::label(PadAction action) { return action == PadAction::None ? "-" : kActions[static_cast<std::size_t>(action)].label; }

std::optional<PadButton> PadBindings::button(std::string_view key) {
    const auto i = indexOf(kButtons, key);
    if (!i) return std::nullopt;
    return static_cast<PadButton>(*i);
}

}  // namespace sf
