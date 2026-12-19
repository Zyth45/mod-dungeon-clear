/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#ifndef _PLAYERBOT_DCSTATUEBREATH_H
#define _PLAYERBOT_DCSTATUEBREATH_H

#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

class Player;
class Position;
class Unit;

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

    // Wall-clock ms since the epoch, the clock of the combat logs' "t": Road's log
    // lines carry it so a volley can be matched to them.
    inline long long WallMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
    }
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

    // Is a floor at height z, `dist` yards (2D) from a point at height z0, the same
    // walkable floor as that point's — the same flight of stairs — rather than the
    // flight above or below? The stairs climb ~0.56yd per yard (5.4yd over the 9.7yd
    // between two pairs of statues on the first flight); anything steeper than 0.75,
    // with a yard of slack, is another floor, which only a long detour reaches.
    inline constexpr float kMaxFloorSlope = 0.75f;
    inline bool SameFloor(float z0, float z, float dist)
    {
        return std::fabs(z - z0) <= 1.0f + kMaxFloorSlope * dist;
    }

    // A point a bot may stop on: clear of every breath (with the stop margin) at the
    // height of the ground there.
    struct SafePoint
    {
        float x, y, z, d;  // d: how far it is from where the search started
    };

    // Statues whose breath (with `margin`) contains the point: the only ones whose
    // axes the short way out runs along.
    inline std::vector<std::size_t> MouthsOver(Mouth const* mouths, std::size_t n, float px, float py,
                                               float pz, float margin)
    {
        std::vector<std::size_t> out;
        for (std::size_t i = 0; i < n; ++i)
            if (InBreath(mouths[i].x, mouths[i].y, mouths[i].z, mouths[i].o, px, py, pz, margin))
                out.push_back(i);
        return out;
    }

    // Safe points from (px,py,pz), nearest first, at most one per direction tried.
    // For each statue whose breath holds the bot it walks three ways out of the box:
    // either way along its sideways axis (up or down the flight, the short way: the
    // box is 6yd wide) and forward along its facing, out of the far end. Never
    // backwards: behind the mouth is the statue itself, the wall or the drop.
    //
    // `ground(x, y, zHint, zOut)` gives the floor's height near zHint (false: no floor
    // there). Each step is judged and returned at THAT height, not the bot's: on the
    // stairs the floor a few yards on is yards higher or lower, and a point judged at
    // the wrong height is either in another statue's breath or off the walkable floor.
    // A floor steeper off the bot's height than the stairs climb is another flight
    // and is skipped (SameFloor).
    template <typename Ground>
    std::vector<SafePoint> SafePointsFrom(Mouth const* mouths, std::size_t n, float px, float py, float pz,
                                          Ground&& ground)
    {
        std::vector<SafePoint> out;
        std::vector<std::size_t> const over = MouthsOver(mouths, n, px, py, pz, kStopMargin);
        // Never behind a statue that breathes on the bot: the forward ray of one
        // statue runs into the one facing it across the stairs, and past it.
        auto const behindAStatue = [&](float x, float y)
        {
            for (std::size_t const j : over)
                if ((x - mouths[j].x) * std::cos(mouths[j].o) + (y - mouths[j].y) * std::sin(mouths[j].o) < 0.0f)
                    return true;
            return false;
        };
        for (std::size_t const i : over)
        {
            float const c = std::cos(mouths[i].o), s = std::sin(mouths[i].o);
            float const rays[3][2] = {{-s, c}, {s, -c}, {c, s}};
            for (auto const& ray : rays)
                for (float d = 0.5f; d <= kReach + 2.0f * kStopMargin; d += 0.5f)
                {
                    float const x = px + d * ray[0], y = py + d * ray[1];
                    if (behindAStatue(x, y))
                        break;
                    float z = pz;
                    if (!ground(x, y, pz, z))
                        continue;
                    if (!SameFloor(pz, z, d))
                        continue;
                    if (!InAnyBreath(mouths, n, x, y, z, kStopMargin))
                    {
                        out.push_back({x, y, z, d});
                        break;
                    }
                }
        }
        std::sort(out.begin(), out.end(), [](SafePoint const& a, SafePoint const& b) { return a.d < b.d; });
        return out;
    }

    // Where a rezzer casts from when the body lies near the statues: a point clear of
    // every breath, within `range` of the body in 3D at the ground's height there,
    // on the body's own flight (SameFloor), and (live) in sight of it. Candidates are rings round
    // the body from the edge of the range inwards; the one nearest the rezzer wins.
    // False when none qualifies: the rezzer then waits on safe ground rather than
    // casting in a breath or shuttling in and out of one.
    template <typename Ground, typename Sight>
    bool SafeCastPoint(Mouth const* mouths, std::size_t n, float bx, float by, float cx, float cy, float cz,
                       float range, Ground&& ground, Sight&& sight, SafePoint& out)
    {
        // Cheap pass first: clear at the body's height, nearest the rezzer first.
        std::vector<SafePoint> cands;
        for (float r = range - 0.5f; r >= 1.0f; r -= 1.0f)
            for (int k = 0; k < 32; ++k)
            {
                float const a = float(k) * 6.2831853f / 32.0f;
                float const x = cx + r * std::cos(a), y = cy + r * std::sin(a);
                if (!InAnyBreath(mouths, n, x, y, cz, kStopMargin))
                    cands.push_back({x, y, cz, std::hypot(x - bx, y - by)});
            }
        std::sort(cands.begin(), cands.end(), [](SafePoint const& a, SafePoint const& b) { return a.d < b.d; });
        // Then the real tests, in that order, stopping at the first that passes.
        for (SafePoint c : cands)
        {
            if (!ground(c.x, c.y, cz, c.z))
                continue;
            if (!SameFloor(cz, c.z, std::hypot(c.x - cx, c.y - cy)))
                continue;
            float const dx = c.x - cx, dy = c.y - cy, dz = c.z - cz;
            if (dx * dx + dy * dy + dz * dz > range * range)
                continue;
            if (InAnyBreath(mouths, n, c.x, c.y, c.z, kStopMargin))
                continue;
            if (!sight(c.x, c.y, c.z))
                continue;
            out = c;
            return true;
        }
        return false;
    }

    // May a bot sit down to eat or drink, or stand and cast a top-off, here? Not
    // under water (how a party drowned) and not in a statue's breath (how one wiped:
    // a rest taken in Venom Trap never ends).
    inline bool MayRestHere(bool underWater, bool inBreath) { return !underWater && !inBreath; }

    // Loot by the statues. Looting is a stop, and a pack killed on the stairs drops
    // its corpses in the breath: walking onto one and opening it is the rest the
    // party wiped to, by another name.
    enum class LootVerdict
    {
        Take,       // neither the bot nor the corpse is in a breath: loot as usual
        SkipForNow, // the bot stands in a breath, the corpse does not: not from here,
                    // the corpse is left for when the bot is clear (timed skip)
        Abandon     // the corpse lies in a breath: its loot is given up for the run
    };

    inline LootVerdict LootHere(bool botInBreath, bool corpseInBreath)
    {
        if (corpseInBreath)
            return LootVerdict::Abandon;
        return botInBreath ? LootVerdict::SkipForNow : LootVerdict::Take;
    }

    // What an out-of-combat follower standing in a breath does.
    enum class FollowerMove
    {
        None,         // not in a breath, or fighting: nothing to do here
        CloseOnTank,  // the tank is alive and on safe ground: join it
        StepOut       // the tank is dead, or stopped in a breath itself: leave by the short way
    };

    // A live tank walking through a breath is the party crossing the stairs, which is
    // allowed: the follower keeps following (None) rather than stepping off the flight.
    inline FollowerMove FollowerInBreath(bool inCombat, bool inBreath, bool tankAlive, bool tankInBreath,
                                         bool tankMoving = false)
    {
        if (inCombat || !inBreath)
            return FollowerMove::None;
        if (tankAlive && !tankInBreath)
            return FollowerMove::CloseOnTank;
        if (tankAlive && tankMoving)
            return FollowerMove::None;
        return FollowerMove::StepOut;
    }

    // The tank, party not ready, standing in a breath (TryBetweenPullsRest, and
    // TryLootYield when someone is looting): it never waits there.
    // In a fight the follow/advance guards are off (they wait for combat to drop),
    // and a healer standing still to cast in a breath took three hits in a second
    // and died. Every bot in a fight, tank included, steps out: the box is a few
    // yards wide, so the mobs follow and the fight goes on clear of it.
    inline bool VacateInFight(bool onRoad, bool inCombat, bool inBreath, bool canMove)
    {
        return onRoad && inCombat && inBreath && canMove;
    }

    // Out of a fight as well, for a bot that is NOT moving: a healer topping a
    // member off, standing still between two statues, died that way on the bench
    // with no guard (the follow guard runs only in the follow action, and the
    // heal outranks it). A bot on the move is crossing with the party and is left
    // to the follow guard, so a crossing is never turned into a sidestep.
    inline bool VacateBreath(bool onRoad, bool inCombat, bool isMoving, bool inBreath, bool canMove)
    {
        return onRoad && inBreath && canMove && (inCombat || !isMoving);
    }

    enum class TankInBreath
    {
        KeepGoing,  // already moving (to its safe point, or an escort leg in flight):
                    // let the move run, do not re-aim it or launch another
        WaitThere,  // a step to safe floor was accepted: wait on arrival
        WalkOn      // no way out found or every one refused: carry on along the route
    };

    inline TankInBreath TankStep(bool isMoving, bool stepAccepted)
    {
        if (isMoving)
            return TankInBreath::KeepGoing;
        return stepAccepted ? TankInBreath::WaitThere : TankInBreath::WalkOn;
    }

    // The rezzer, the body near the statues.
    enum class RezByStatues
    {
        WalkToPoint,  // a clear cast point exists and the rezzer is not on it yet
        Cast,         // on the point: cast from there, the walk-in is skipped
        WaitSafe      // no clear cast point: wait clear of the breath, never walk in
    };

    inline RezByStatues RezStep(bool havePoint, float distToPoint)
    {
        if (!havePoint)
            return RezByStatues::WaitSafe;
        return distToPoint > 1.5f ? RezByStatues::WalkToPoint : RezByStatues::Cast;
    }

    // A follower's camp slot during a pull.
    // A point a follower is told to hold on (the scout-lag crumb behind a stopped
    // tank, the same for every follower): kept when clear of every breath, else
    // moved to the nearest safe floor from it, else not held at all. The bench's
    // volleys hit the four followers standing on ONE point of the stairs.
    enum class HoldPoint
    {
        Keep,
        Moved,
        NoHold,
    };
    template <typename Ground>
    HoldPoint SafeHoldFrom(Mouth const* mouths, std::size_t n, float& x, float& y, float& z, Ground&& ground)
    {
        if (!InAnyBreath(mouths, n, x, y, z, 0.0f))
            return HoldPoint::Keep;
        std::vector<SafePoint> const safe = SafePointsFrom(mouths, n, x, y, z, ground);
        if (safe.empty())
            return HoldPoint::NoHold;
        x = safe.front().x;
        y = safe.front().y;
        z = safe.front().z;
        return HoldPoint::Moved;
    }

    enum class CampSlot
    {
        Slot,       // clear: hold on it as usual
        SafePoint,  // in a breath: hold on the nearest safe floor from it instead
        NoHold      // in a breath with no safe floor near: do not hold at all
    };

    inline CampSlot CampSlotChoice(bool slotInBreath, bool haveSafePoint)
    {
        if (!slotInBreath)
            return CampSlot::Slot;
        return haveSafePoint ? CampSlot::SafePoint : CampSlot::NoHold;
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

    // Live: is `bot` (or the point x,y,z on its map) in a statue's breath? With the
    // stop margin by default (where to stop); margin 0 is the box the script hits.
    // False off map 937 at the cost of one compare.
    bool IsInBreath(Player* bot, float margin = kStopMargin);
    bool IsInBreath(Player* bot, float x, float y, float z, float margin = kStopMargin);

    // Live: safe points from the bot (or from x,y,z on its map), nearest first, at
    // the navmesh floor's height (see SafePointsFrom).
    std::vector<SafePoint> SafePoints(Player* bot);
    std::vector<SafePoint> SafePoints(Player* bot, float x, float y, float z);

    // Live SafeHoldFrom on the bot's map: `p` is kept, moved, or not to be held.
    HoldPoint SafeHold(Player* bot, Position& p);

    // Live: is a body at (cx,cy,cz) near enough the statues for the rezzer to care?
    bool NearTheStatues(Player* bot, float cx, float cy, float cz, float range);

    // Live: where to cast a resurrect on `target`'s body from (see SafeCastPoint),
    // sight to the body included.
    bool SafeCastPoint(Player* bot, Unit* target, float range, SafePoint& out);
}

#endif
