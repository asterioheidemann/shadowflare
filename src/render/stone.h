#pragma once

#include <SDL.h>

#include <vector>

#include "formats/sprite_bank.h"

namespace sf {

// A window of dark carved stone in a studded iron frame with bronze trim,
// as the game's own windows look, made while the game runs so that it can
// be any size and needs no picture file. The open pack's windows are made
// the same way by tools/art/ui.py: a height map lit from the top left.
struct StonePart {
    enum class Kind {
        Well,   // sunken, with a bronze lip
        Plate,  // raised, with a bronze edge: something to press
    };
    Kind kind = Kind::Well;
    SDL_Rect at{};  // from the window's top left corner
};

struct StoneWindow {
    int width = 0, height = 0;
    std::vector<StonePart> parts;
};

bool sameStone(const StoneWindow& a, const StoneWindow& b);
SpriteBank::Picture carveStone(const StoneWindow& window);

}  // namespace sf
