/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#ifndef _PLAYERBOT_DCSTATUEBREATH_H
#define _PLAYERBOT_DCSTATUEBREATH_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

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

    // A statue's mouth: its trap's home position and facing.
    struct Mouth
    {
        float x, y, z, o;
    };

    inline bool InAnyBreath(Mouth const* mouths, std::size_t n, float px, float py, float pz,
                            float margin)
    {
        for (std::size_t i = 0; i < n; ++i)
            if (InBreath(mouths[i].x, mouths[i].y, mouths[i].z, mouths[i].o, px, py, pz, margin))
                return true;
        return false;
    }

    // The nearest point out of every breath (with the stop margin), searched along
    // each mouth's sideways axis — the short way out of a box 6yd wide, which on the
    // stairs is up or down the flight — then along its facing. Same z: the caller
    // paths to it. False when nothing within kReach + margin clears.
    inline bool NearestSafePoint(Mouth const* mouths, std::size_t n, float px, float py, float pz,
                                 float& outX, float& outY)
    {
        float best = -1.0f;
        for (std::size_t i = 0; i < n; ++i)
        {
            float const axes[2][2] = {{-std::sin(mouths[i].o), std::cos(mouths[i].o)},
                                      {std::cos(mouths[i].o), std::sin(mouths[i].o)}};
            for (auto const& ax : axes)
                for (float d = 0.5f; d <= kReach + 2.0f * kStopMargin; d += 0.5f)
                    for (float const sgn : {1.0f, -1.0f})
                    {
                        float const x = px + sgn * d * ax[0], y = py + sgn * d * ax[1];
                        if (best >= 0.0f && d >= best)
                            break;
                        if (!InAnyBreath(mouths, n, x, y, pz, kStopMargin))
                        {
                            best = d;
                            outX = x;
                            outY = y;
                        }
                    }
        }
        return best >= 0.0f;
    }

    // Where a rezzer casts from when the place it stopped is in a breath: the point
    // nearest to it that is clear of every breath and still within `range` of the
    // body (2D, the cast's reach), searched on rings round the body from the edge of
    // the range inwards. Points more than kMaxRise + kMaxDrop off the body's height
    // are another flight and are skipped. False when no such point exists: the
    // rezzer then waits on safe ground instead of casting in the breath.
    inline bool SafeCastPoint(Mouth const* mouths, std::size_t n, float bx, float by,
                              float cx, float cy, float cz, float range, float& outX, float& outY)
    {
        float best = -1.0f;
        for (float r = range - 0.5f; r >= 1.0f; r -= 1.0f)
            for (int k = 0; k < 32; ++k)
            {
                float const a = float(k) * 6.2831853f / 32.0f;
                float const x = cx + r * std::cos(a), y = cy + r * std::sin(a);
                if (InAnyBreath(mouths, n, x, y, cz, kStopMargin))
                    continue;
                float const d = std::hypot(x - bx, y - by);
                if (best < 0.0f || d < best)
                {
                    best = d;
                    outX = x;
                    outY = y;
                }
            }
        return best >= 0.0f;
    }

    // What an out-of-combat follower standing in a breath does.
    enum class FollowerMove
    {
        None,         // not in a breath, or fighting: nothing to do here
        CloseOnTank,  // the tank is alive and on safe ground: join it
        StepOut       // the tank is dead or in a breath itself: leave by the short way
    };

    inline FollowerMove FollowerInBreath(bool inCombat, bool inBreath, bool tankAlive, bool tankInBreath)
    {
        if (inCombat || !inBreath)
            return FollowerMove::None;
        return tankAlive && !tankInBreath ? FollowerMove::CloseOnTank : FollowerMove::StepOut;
    }

    // What a resting or waiting bot should do where it stands.
    enum class StopVerdict
    {
        Stop,      // safe ground: stopping here is fine
        KeepGoing  // in a statue's breath: do not stop here, carry on to safe ground
    };

    inline StopVerdict StopHere(bool inBreath) { return inBreath ? StopVerdict::KeepGoing : StopVerdict::Stop; }

    // Every statue trap spawned on map 937, from the creature spawn table, read once.
    // The statues never move, so this is all the live state the checks need: no grid
    // search, eighteen box tests per call.
    std::vector<Mouth> const& Mouths();

    // Live: is `bot` (or the point x,y,z on its map) in the breath of a statue, with
    // the stop margin? False off map 937 at the cost of one compare.
    bool IsInBreath(Player* bot);
    bool IsInBreath(Player* bot, float x, float y, float z);

    // Live: the nearest safe point from the bot (see NearestSafePoint).
    bool NearestSafePoint(Player* bot, float& outX, float& outY);

    // Live: where to cast a resurrect on a body at (cx,cy,cz) from (see SafeCastPoint).
    bool SafeCastPoint(Player* bot, float cx, float cy, float cz, float range, float& outX, float& outY);
}

#endif
