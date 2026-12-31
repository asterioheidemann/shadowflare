#pragma once

#include <unordered_map>
#include <vector>

#include "world/world.h"

namespace sf {

// Smooth motion: the world moves kTicksPerSecond times a second and is
// drawn more often than that, so a frame between two ticks shows everyone
// part of the way from where they stood before the last tick to where they
// stand now. Only drawing sees those spots. The rules always work from the
// real ones, so speeds, reach and rolls are the same whatever the frame rate.
class InBetween {
public:
    // How far something can go in one tick, in world units along any axis;
    // anything further was put there (a gate, a companion called back, a
    // script) and shows where it is at once. A companion's dash reaches
    // 260 a tick and a volley's arrow falls 800.
    static constexpr double kCharacterJump = 400, kEffectJump = 1000;

    struct Spot {
        double x = 0, y = 0, height = 0;
        bool operator==(const Spot&) const = default;
    };
    // `part` (0-1) of the way from one spot to another, or `to` itself when
    // they are more than `jump` apart.
    static Spot between(const Spot& from, const Spot& to, double part, double jump);

    // Notes where everyone is, before a tick moves them. Either may be null.
    void remember(const World& world, const Character* hero, const Character* partner);
    // Another map, or a loaded game: nothing noted is of any use.
    void forget();

    // While it lives, the hero, the companion, the world's people, monsters
    // and effects stand where a frame `part` of the way through the tick
    // shows them. They go back exactly where they were after it; nothing may
    // be added to the world or taken from it, or move, in the meantime.
    class Shown {
    public:
        Shown(const InBetween& before, World& world, Character* hero, Character* partner, double part);
        ~Shown();
        Shown(const Shown&) = delete;
        Shown& operator=(const Shown&) = delete;

    private:
        void put(Character& who, const Spot& from, double part);
        World& world_;
        std::vector<std::pair<Character*, Spot>> characters_;
        std::vector<Spot> effects_;  // by place in World::effects
    };

private:
    bool noted_ = false;
    std::optional<Spot> hero_, partner_;
    std::vector<Spot> actors_;                // by place in World::actors
    std::unordered_map<int, Spot> effects_;  // by Effect::id
};

}  // namespace sf
