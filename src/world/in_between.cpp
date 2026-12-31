#include "world/in_between.h"

#include <cmath>

namespace sf {

namespace {

InBetween::Spot spotOf(const Character& c) { return {c.x, c.y, 0}; }
InBetween::Spot spotOf(const Effect& e) { return {e.x, e.y, e.height}; }

}  // namespace

InBetween::Spot InBetween::between(const Spot& from, const Spot& to, double part, double jump) {
    if (part >= 1 || std::abs(to.x - from.x) > jump || std::abs(to.y - from.y) > jump || std::abs(to.height - from.height) > jump) return to;
    return {std::lerp(from.x, to.x, part), std::lerp(from.y, to.y, part), std::lerp(from.height, to.height, part)};
}

void InBetween::remember(const World& world, const Character* hero, const Character* partner) {
    forget();
    noted_ = true;
    if (hero) hero_ = spotOf(*hero);
    if (partner) partner_ = spotOf(*partner);
    actors_.reserve(world.actors.size());
    for (const Actor& a : world.actors) actors_.push_back(spotOf(a.character));
    for (const Effect& e : world.effects) effects_.emplace(e.id, spotOf(e));
}

void InBetween::forget() {
    noted_ = false;
    hero_.reset();
    partner_.reset();
    actors_.clear();
    effects_.clear();
}

InBetween::Shown::Shown(const InBetween& before, World& world, Character* hero, Character* partner, double part) : world_(world) {
    if (!before.noted_ || part >= 1) return;
    if (hero && before.hero_) put(*hero, *before.hero_, part);
    if (partner && before.partner_) put(*partner, *before.partner_, part);
    if (before.actors_.size() == world.actors.size()) {
        for (std::size_t i = 0; i < world.actors.size(); ++i) put(world.actors[i].character, before.actors_[i], part);
    }
    effects_.reserve(world.effects.size());
    for (Effect& e : world.effects) {
        effects_.push_back(spotOf(e));
        // One that stays on someone goes with them, even as it appears.
        const Character* on = nullptr;
        if (e.followsPlayer || e.follows == 0) on = hero;
        if (e.followsPartner) on = partner;
        if (e.followsActor >= 0 && static_cast<std::size_t>(e.followsActor) < world.actors.size()) {
            on = &world.actors[static_cast<std::size_t>(e.followsActor)].character;
        }
        if (on) {
            for (const auto& [who, real] : characters_) {
                if (who != on) continue;
                e.x += who->x - real.x;
                e.y += who->y - real.y;
                break;
            }
            continue;
        }
        const auto was = before.effects_.find(e.id);
        if (was == before.effects_.end()) continue;
        const Spot at = between(was->second, effects_.back(), part, kEffectJump);
        e.x = at.x;
        e.y = at.y;
        e.height = at.height;
    }
}

InBetween::Shown::~Shown() {
    for (const auto& [who, real] : characters_) {
        who->x = real.x;
        who->y = real.y;
    }
    for (std::size_t i = 0; i < effects_.size() && i < world_.effects.size(); ++i) {
        world_.effects[i].x = effects_[i].x;
        world_.effects[i].y = effects_[i].y;
        world_.effects[i].height = effects_[i].height;
    }
}

void InBetween::Shown::put(Character& who, const Spot& from, double part) {
    const Spot real = spotOf(who);
    if (from == real) return;
    characters_.emplace_back(&who, real);
    const Spot at = between(from, real, part, kCharacterJump);
    who.x = at.x;
    who.y = at.y;
}

}  // namespace sf
