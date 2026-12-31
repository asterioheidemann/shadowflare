#pragma once

namespace sf {

// Where the engine departs from the original game on purpose, mostly to fix
// the original's bugs. Original mode turns every one of them off and plays
// as ShadowFlare.exe does, bugs included. Our fixes are on by default.
// (Data the engine used to misread is not listed: that is corrected in both
// modes.)
struct Rules {
    // The original charges Magic Shield and Counter Burst, each time they
    // soak up a blow, the MP cost of whichever spell is selected, at the
    // shield's level (0x443cb0), rather than the shield's own cost.
    bool shieldsCostTheirOwnMp = true;
    // The partner's status window prints its defence on the "M Evasion
    // Rate" line (0x4319de, 0x450ace).
    bool partnerStatusShowsMagicEvasion = true;
    // The companion's Explosion (the hero's spell 20) reads its stun from
    // the hero's level in spell 21, Elemental Strike (0x461c40 asks
    // 0x451e60 for 0x15), rather than Explosion's own level.
    bool explosionUsesItsOwnLevel = true;
    // A drop list rolled more than once forgets which qualities the last
    // roll allowed: the original never clears them (0x417550), so a roll
    // allowing magic items lets every later roll of that monster give one.
    bool dropQualityPerRoll = true;
    // SETQUESTFLAG clears a mission only once in a game session (0x433f29
    // keeps a second array at 0x48cebc that is never saved). The first
    // clear is spent even on a mission not yet taken, so a mission whose
    // clearing script runs before it is given stays taken for good once
    // it is given, until the game is loaded again. Ours clears a taken
    // mission every time.
    bool missionsClearOnlyWhenTaken = true;
    // A hurt monster shows a small health bar over its head. The original
    // shows a monster's health only in its name under the pointer
    // (0x40ee70).
    bool healthBarsOverMonsters = true;
    // How much each blow or spell takes from a monster rises over it
    // (Settings::damageNumbers). The original only shows its MISS!!.
    bool damageNumbers = true;
    // The scroll wheel zooms the world out, to half size (Settings::zoom).
    // The original always shows it at 640 x 480.
    bool zoomOut = true;
    // On a screen wider than 4:3 the view is wider too, showing more of the
    // map to each side (Settings::widescreen). The original always shows
    // it at 640 x 480.
    bool widescreen = true;
    // The area walked so far shows small in the top right corner while
    // playing (Settings::miniMap). The original only has the map window.
    bool miniMap = true;
    // A chest, lever, door or item under the pointer gets a light outline,
    // so what can be used stands out. The original only draws it a little
    // brighter (0x40ee70), which both modes do.
    bool outlineUnderPointer = true;
    // Right clicking an item in the bag while a shop is open sells it. In
    // the original a right click there only uses a consumable, as it does
    // anywhere (0x44a6f0); to sell, the item is picked up and put on the
    // shop.
    bool rightClickSells = true;
    // Right clicking a weapon, armour or accessory in the bag wears it
    // (what was worn goes back in the bag), and right clicking a worn item
    // takes it off into the bag. In the original a right click in the bag
    // only uses a consumable and one on a worn item does nothing
    // (0x44a6f0); items are worn by picking them up and dropping them on
    // the figure.
    bool rightClickEquips = true;
    // With a warehouse open, right clicking an item in the bag puts it in
    // the warehouse (the page in view of the Giant Warehouse), and right
    // clicking one in the warehouse puts it in the bag, each in its first
    // free place. Gold still opens the box that asks how much. In the
    // original a right click on either only uses a consumable (0x44a6f0,
    // 0x44ab60); items are moved by picking them up and putting them down.
    bool rightClickStores = true;
    // The box of an item in the bag, the warehouse or a shop has the worn
    // one it would replace beside it, and lists what wearing it would
    // change. The original's box only describes the item (0x409160), and
    // without this a shop's gives only the item's name and price.
    bool compareItems = true;
    // Gold put in the Warehouse Transfer Box that exactly fills the
    // warehouse's gold stacks leaves a Gold item of 0 behind, which the
    // original puts down in the warehouse (0x446320). Ours drops it.
    bool noEmptyGoldInWarehouse = true;
    // Holding Alt, or after L turns them on, every item on the ground shows
    // its name over it, and a click on a name goes for that item. The
    // original names only the item under the pointer (0x40ee70); it reads
    // Alt with its other keys but does nothing with it.
    bool groundItemNames = true;
    // Absorption modifiers give the hero back their rate's share of a blow
    // as health when their chance comes up. The original only sends five
    // orbs from the monster to the hero (0x459690); we found no code that
    // gives the hero anything for them.
    bool absorptionHeals = true;
    // A spell cast (or a companion's Explosion ordered) with a monster
    // under the pointer, the Click Range square red, goes for that
    // monster where it stands as the spell leaves the hand. The original
    // aims at the point clicked (0x441c00 keeps no target, 0x1264 = -1),
    // which can be a little off the monster. Bowgun shots go for the
    // monster under the pointer in both (0x4488c0).
    bool spellsAimAtEnemy = true;
    // When the hero falls, a Game Over window offers to carry on from the
    // hero's last save, or to go back to the title. The original takes
    // half the hero's gold and wakes them in the area's town with full
    // health and mana (0x435b60, 0x426200); ours does that too when the
    // hero has no save yet.
    bool gameOverWindow = true;
    // Coming into a town (the area's own, where Transport leads: scenario
    // + 0x60 is the scenario itself) from outside it, by foot, warp gate or
    // Transport, saves the game into the hero's slot, when the Settings
    // Menu's AUTOSAVE IN TOWN is on. The original only saves from its menu
    // (0x4103c0).
    bool autosaveInTown = true;
    // A hero held in a stun cannot start a spell. Cast during the stun, the
    // casting pose is swapped for idle when the stun ends, which never
    // finishes, so the hero stood frozen for good: no walking, no casting.
    // Ours refuses the cast, as the stun does a swing.
    bool noCastWhileStunned = true;

    // Tablets, capsules and other consumables stack, up to 99 in a place, in
    // the bag, the belt and the warehouses, and gold stacks up to 999,999.
    // In the original each consumable takes places of its own and gold
    // stacks only up to 10,000 (0x466e10).
    bool stackItems = true;

    // Frames drawn between two ticks show everyone, and the view, part of
    // the way there (world/in_between.h). The original draws one frame a
    // tick, so everything moves in small jumps.
    bool smoothMotion = true;

    bool originalMode() const {
        return !shieldsCostTheirOwnMp && !partnerStatusShowsMagicEvasion && !explosionUsesItsOwnLevel &&
               !dropQualityPerRoll && !missionsClearOnlyWhenTaken && !healthBarsOverMonsters && !zoomOut && !widescreen &&
               !outlineUnderPointer && !rightClickSells && !rightClickEquips && !rightClickStores &&
               !noEmptyGoldInWarehouse && !groundItemNames && !absorptionHeals && !spellsAimAtEnemy && !gameOverWindow &&
               !autosaveInTown && !noCastWhileStunned && !compareItems && !stackItems && !damageNumbers && !miniMap && !smoothMotion;
    }
    static Rules ours() { return {}; }
    static Rules original() {
        Rules r;
        r.shieldsCostTheirOwnMp = false;
        r.partnerStatusShowsMagicEvasion = false;
        r.explosionUsesItsOwnLevel = false;
        r.dropQualityPerRoll = false;
        r.missionsClearOnlyWhenTaken = false;
        r.healthBarsOverMonsters = false;
        r.zoomOut = false;
        r.widescreen = false;
        r.miniMap = false;
        r.outlineUnderPointer = false;
        r.rightClickSells = false;
        r.rightClickEquips = false;
        r.rightClickStores = false;
        r.noEmptyGoldInWarehouse = false;
        r.groundItemNames = false;
        r.absorptionHeals = false;
        r.spellsAimAtEnemy = false;
        r.gameOverWindow = false;
        r.autosaveInTown = false;
        r.noCastWhileStunned = false;
        r.compareItems = false;
        r.stackItems = false;
        r.damageNumbers = false;
        r.smoothMotion = false;
        return r;
    }
};

}  // namespace sf
