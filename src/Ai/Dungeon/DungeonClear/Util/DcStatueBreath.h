/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#ifndef _PLAYERBOT_DCSTATUEBREATH_H
#define _PLAYERBOT_DCSTATUEBREATH_H

#include <cmath>
#include <cstdint>

class Player;
class Position;

// Road to De Other Side (map 937): the snake head statues on the three flights of
// stairs up to the Chimeric Embryo breathe Venom Trap (256923) — 15% of max health
// every half second to every player in front of a statue's mouth. A flight fires
// every few seconds, so walking up the stairs costs a hit or two; STOPPING on them
// is what kills. Live: a party that waited for a straggler and then rested for its
// health on the second flight took 95 hits and wiped, with its healer alive on 80%
// mana, while three parties that walked straight up took 12, 20 and 1.
//
// The breath is not a cone. The core script (CoAOtherSideTrash.cpp, CheckTrapBreath)
// tests a box in front of the trap's home position, along its orientation: from the
// mouth out to TrapReach, TrapHalfWidth either side, and between TrapMaxRise above
// and TrapMaxDrop below the mouth, with line of sight to the mouth. The trap is
// creature 162975, one per statue, spawned at the mouth facing across the stairs.
// The numbers below mirror that script; line of sight is left out, which only
// makes the box a little larger than the real one on the far side of a wall.
namespace DcStatueBreath
{
    inline constexpr uint32_t kMapRoad = 937;
    inline constexpr uint32_t kTrapEntry = 162975;
    inline constexpr float kReach = 11.0f;     // TrapReach
    inline constexpr float kHalfWidth = 3.0f;  // TrapHalfWidth
    inline constexpr float kMaxDrop = 8.0f;    // TrapMaxDrop: player up to 8yd below the mouth
    inline constexpr float kMaxRise = 3.0f;    // TrapMaxRise: player up to 3yd above it
    // Margin added to the box when deciding where to STOP, so a bot does not settle
    // on the rim and drift back in. Crossing is judged on the bare box.
    inline constexpr float kStopMargin = 1.5f;
    // Statues within this range of a point are the only ones that can breathe on it.
    inline constexpr float kScanRange = kReach + kHalfWidth + kStopMargin + 2.0f;

    // Pure geometry, the core's CheckTrapBreath without the sight test: is (px,py,pz)
    // in the breath of a trap at (mx,my,mz) facing `o`? `margin` widens the box on
    // every side (0 = the box the script tests).
    inline bool InBreath(float mx, float my, float mz, float o,
                         float px, float py, float pz, float margin = 0.0f)
    {
        float const dirX = std::cos(o);
        float const dirY = std::sin(o);
        float const dx = px - mx;
        float const dy = py - my;
        float const ahead = dx * dirX + dy * dirY;
        float const side = std::fabs(dy * dirX - dx * dirY);
        float const drop = mz - pz;
        return ahead >= -margin && ahead <= kReach + margin && side <= kHalfWidth + margin &&
               drop <= kMaxDrop + margin && drop >= -(kMaxRise + margin);
    }

    // What a resting or waiting bot should do where it stands.
    enum class StopVerdict
    {
        Stop,      // safe ground: stopping here is fine
        KeepGoing  // in a statue's breath: do not stop here, carry on to safe ground
    };

    inline StopVerdict StopHere(bool inBreath) { return inBreath ? StopVerdict::KeepGoing : StopVerdict::Stop; }

    // Live: is `bot` (or the point x,y,z on its map) in the breath of a statue that is
    // spawned there, with the stop margin? False off map 937 at the cost of one compare.
    bool IsInBreath(Player* bot);
    bool IsInBreath(Player* bot, float x, float y, float z);
}

#endif
