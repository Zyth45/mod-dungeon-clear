/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#include "gtest/gtest.h"
#include "Ai/Dungeon/DungeonClear/Util/DcStatueBreath.h"

#include <cmath>
#include <cstddef>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace DcStatueBreath;

namespace
{
    // Two statues of the second flight, home positions from the core's spawn rows as
    // they stand after rev_20261105_13 (at the mouths, facings set in game): they face
    // each other across the stairs.
    constexpr float kEastX = 377.34f, kEastY = -64.94f, kEastZ = 302.31f, kEastO = 2.7055f;
    constexpr float kWestX = 365.00f, kWestY = -59.19f, kWestZ = 302.31f, kWestO = 5.8471f;

    // A point `ahead` yards out of the east mouth and `side` yards off its axis.
    void EastPoint(float ahead, float side, float& x, float& y)
    {
        x = kEastX + ahead * std::cos(kEastO) - side * std::sin(kEastO);
        y = kEastY + ahead * std::sin(kEastO) + side * std::cos(kEastO);
    }
}

TEST(DcStatueBreathTest, TheLiveWipeSpotIsInTheBreathOfBothStatues)
{
    // Where the first two of the party died, standing still on the second flight.
    // Its z is not in the death record; two yards below the mouths is the stairs.
    float const x = 374.83f, y = -62.14f, z = kEastZ - 2.0f;
    EXPECT_TRUE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, z));
    EXPECT_TRUE(InBreath(kWestX, kWestY, kWestZ, kWestO, x, y, z));
    EXPECT_EQ(StopHere(true), StopVerdict::KeepGoing);
}

TEST(DcStatueBreathTest, TheBoxIsTheScriptsBoxNotACone)
{
    float x, y;
    float const z = kEastZ - 2.0f;
    // Straight out to the reach, and no further.
    EastPoint(kReach - 0.1f, 0.0f, x, y);
    EXPECT_TRUE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, z));
    EastPoint(kReach + 0.5f, 0.0f, x, y);
    EXPECT_FALSE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, z));
    // As wide at the far end as at the mouth: a cone would have widened.
    EastPoint(kReach - 0.5f, kHalfWidth - 0.1f, x, y);
    EXPECT_TRUE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, z));
    EastPoint(kReach - 0.5f, kHalfWidth + 0.5f, x, y);
    EXPECT_FALSE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, z));
    // Nothing behind the mouth.
    EastPoint(-1.0f, 0.0f, x, y);
    EXPECT_FALSE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, z));
}

TEST(DcStatueBreathTest, TheBreathOnlyReachesItsOwnFlight)
{
    float x, y;
    EastPoint(5.0f, 0.0f, x, y);
    // Up to 8yd below the mouth, up to 3yd above it: the flight below and the one
    // above are out of reach.
    EXPECT_TRUE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, kEastZ - 7.5f));
    EXPECT_FALSE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, kEastZ - 8.5f));
    EXPECT_TRUE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, kEastZ + 2.5f));
    EXPECT_FALSE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, kEastZ + 3.5f));
}

TEST(DcStatueBreathTest, TheStopMarginKeepsAWaitingBotOffTheRim)
{
    float x, y;
    float const z = kEastZ - 2.0f;
    // Half a yard outside the side of the box: a walker crossing there is not hit,
    // but a bot that stopped there is one shuffle from being in it.
    EastPoint(5.0f, kHalfWidth + 0.5f, x, y);
    EXPECT_FALSE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, z));
    EXPECT_TRUE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, z, kStopMargin));
    // Past the margin it is safe ground for a stop.
    EastPoint(5.0f, kHalfWidth + kStopMargin + 0.5f, x, y);
    EXPECT_FALSE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, z, kStopMargin));
    EXPECT_EQ(StopHere(false), StopVerdict::Stop);
}

TEST(DcStatueBreathTest, SafeGroundIsAFewStepsUpTheStairs)
{
    // The statues breathe ACROSS the stairs, so a tank that must wait inside a breath
    // walks on along the stairs: from the middle of the flight, safe ground for a
    // stop is no more than the half width plus the margin away.
    float const z = kEastZ - 2.0f;
    float const midX = (kEastX + kWestX) / 2.0f, midY = (kEastY + kWestY) / 2.0f;
    EXPECT_TRUE(InBreath(kEastX, kEastY, kEastZ, kEastO, midX, midY, z, kStopMargin));
    float const upX = -std::sin(kEastO), upY = std::cos(kEastO);  // along the stairs
    float const step = kHalfWidth + kStopMargin + 0.5f;
    for (float const dir : {1.0f, -1.0f})
    {
        float const x = midX + dir * step * upX, y = midY + dir * step * upY;
        EXPECT_FALSE(InBreath(kEastX, kEastY, kEastZ, kEastO, x, y, z, kStopMargin));
        EXPECT_FALSE(InBreath(kWestX, kWestY, kWestZ, kWestO, x, y, z, kStopMargin));
    }
}

namespace
{
    // The first two flights, as rev_20261105_13 leaves them: pairs facing each other
    // across the stairs, a pair every ~9.7yd up the flight.
    Mouth const kFlight1[] = {
        {417.06f, 53.74f, 272.15f, 5.8469f}, {430.38f, 47.53f, 272.15f, 2.7053f},
        {413.21f, 44.79f, 277.58f, 5.8470f}, {426.04f, 38.81f, 277.58f, 2.7054f},
        {408.69f, 35.13f, 284.91f, 5.8467f}, {421.51f, 29.15f, 284.91f, 2.7051f},
    };
    constexpr std::size_t kFlight1N = sizeof(kFlight1) / sizeof(kFlight1[0]);
    Mouth const kFlight2[] = {
        {368.77f, -51.44f, 297.65f, 5.8464f}, {380.85f, -57.08f, 297.65f, 2.7048f},
        {365.00f, -59.19f, 302.31f, 5.8471f}, {377.34f, -64.94f, 302.31f, 2.7055f},
        {360.88f, -67.25f, 307.22f, 5.8462f}, {373.81f, -73.29f, 307.22f, 2.7046f},
    };
    constexpr std::size_t kFlight2N = sizeof(kFlight2) / sizeof(kFlight2[0]);

    // A flat floor at the height asked for.
    auto const kFlat = [](float, float, float zHint, float& z) { z = zHint; return true; };
    auto const kSeeAll = [](float, float, float) { return true; };

    // The first flight as a ramp: the bench's stuck follower stood on it at
    // (421.7, 53.3, 266.7), and the floor climbs ~5.5yd per pair of statues, along
    // the line from the first pair's mouths to the second's.
    bool Flight1Floor(float x, float y, float, float& z)
    {
        float const ux = -0.395f, uy = -0.919f;  // up the flight
        z = 266.7f + 0.557f * ((x - 421.7f) * ux + (y - 53.3f) * uy);
        return true;
    }

    float AheadOf(Mouth const& m, float x, float y)
    {
        return (x - m.x) * std::cos(m.o) + (y - m.y) * std::sin(m.o);
    }
}

TEST(DcStatueBreathTest, AFollowerJoinsALiveTankOnSafeGroundOnly)
{
    using M = FollowerMove;
    // Fighting, or not in a breath: the statue rule has nothing to say.
    EXPECT_EQ(FollowerInBreath(true, true, true, false), M::None);
    EXPECT_EQ(FollowerInBreath(false, false, true, false), M::None);
    // The tank is up and clear: join it.
    EXPECT_EQ(FollowerInBreath(false, true, true, false), M::CloseOnTank);
    // The tank died on the stairs, or stopped in a breath itself: joining it would
    // pile the party into the breath on its body. Leave by the short way instead.
    EXPECT_EQ(FollowerInBreath(false, true, false, false), M::StepOut);
    EXPECT_EQ(FollowerInBreath(false, true, false, true), M::StepOut);
    EXPECT_EQ(FollowerInBreath(false, true, true, true), M::StepOut);
}

TEST(DcStatueBreathTest, APartyCrossingTheStairsKeepsFollowing)
{
    // The tank walking up through a breath is the crossing the fix allows: the
    // follower behind it must not step off the flight.
    EXPECT_EQ(FollowerInBreath(false, true, true, true, /*tankMoving*/ true), FollowerMove::None);
    // A dead tank does not walk: step out.
    EXPECT_EQ(FollowerInBreath(false, true, false, true, true), FollowerMove::StepOut);
}

TEST(DcStatueBreathTest, NoRestNoTopOffInTheBreath)
{
    // The review's blocker: the drink/eat triggers outrank follow-tank, so the rest
    // itself must refuse the breath, as it refuses water.
    EXPECT_TRUE(MayRestHere(false, false));
    EXPECT_FALSE(MayRestHere(false, true));
    EXPECT_FALSE(MayRestHere(true, false));
}

TEST(DcStatueBreathTest, TheShortWayOutLeavesEveryBreathOfTheFlight)
{
    // From the live wipe spot, the ways out of all six breaths, nearest first.
    float const px = 374.83f, py = -62.14f, pz = 300.3f;
    ASSERT_TRUE(InAnyBreath(kFlight2, kFlight2N, px, py, pz, 0.0f));
    std::vector<SafePoint> const out = SafePointsFrom(kFlight2, kFlight2N, px, py, pz, kFlat);
    ASSERT_FALSE(out.empty());
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        EXPECT_FALSE(InAnyBreath(kFlight2, kFlight2N, out[i].x, out[i].y, out[i].z, kStopMargin));
        EXPECT_LE(out[i].d, kReach + 2.0f * kStopMargin);
        if (i)
            EXPECT_LE(out[i - 1].d, out[i].d);
    }
}

TEST(DcStatueBreathTest, NeverOutBehindTheStatue)
{
    // Two yards straight out of the east mouth: backwards is the shortest way out of
    // the box, and it is into the statue. Every way offered is in front of it.
    Mouth const& east = kFlight2[3];
    float const px = east.x + 2.0f * std::cos(east.o), py = east.y + 2.0f * std::sin(east.o);
    float const pz = east.z - 2.0f;
    std::vector<SafePoint> const out = SafePointsFrom(kFlight2, kFlight2N, px, py, pz, kFlat);
    ASSERT_FALSE(out.empty());
    for (SafePoint const& p : out)
        EXPECT_GE(AheadOf(east, p.x, p.y), 0.0f);
}

TEST(DcStatueBreathTest, TheStuckFollowerOnTheFirstFlightGetsAFloorLevelWayOut)
{
    // The bench's real block: (421.7, 53.3, 266.7), 1.6yd off the axis of the first
    // flight's west mouth and 5.4yd under it, refused four times when the way out
    // was aimed at the bot's own height on a ramp.
    float const px = 421.7f, py = 53.3f, pz = 266.7f;
    ASSERT_TRUE(InBreath(kFlight1[0].x, kFlight1[0].y, kFlight1[0].z, kFlight1[0].o, px, py, pz));
    std::vector<SafePoint> const out = SafePointsFrom(kFlight1, kFlight1N, px, py, pz, Flight1Floor);
    ASSERT_FALSE(out.empty());
    for (SafePoint const& p : out)
    {
        float floor = 0.0f;
        Flight1Floor(p.x, p.y, pz, floor);
        EXPECT_FLOAT_EQ(p.z, floor);  // aimed at the floor, not at the bot's height
        EXPECT_FALSE(InAnyBreath(kFlight1, kFlight1N, p.x, p.y, p.z, kStopMargin));
        EXPECT_GE(AheadOf(kFlight1[0], p.x, p.y), 0.0f);
    }
    // No floor anywhere (a ledge): nothing is offered, and the caller logs the block.
    auto const noFloor = [](float, float, float, float&) { return false; };
    EXPECT_TRUE(SafePointsFrom(kFlight1, kFlight1N, px, py, pz, noFloor).empty());
}

TEST(DcStatueBreathTest, OffTheFlightsNothingIsHot)
{
    // The Embryo's floor and the stairs' foot are not in any breath.
    EXPECT_FALSE(InAnyBreath(kFlight2, kFlight2N, 480.61f, -232.17f, 173.47f, kStopMargin));
    EXPECT_FALSE(InAnyBreath(kFlight2, kFlight2N, 374.83f, -62.14f, 285.0f, kStopMargin));
    // Not in a breath: no ways out are searched at all.
    EXPECT_TRUE(SafePointsFrom(kFlight2, kFlight2N, 330.0f, -10.0f, 300.0f, kFlat).empty());
}

TEST(DcStatueBreathTest, ARezzerCastsFromClearGroundInRangeOrWaits)
{
    // A body where the party died, on the second flight; the rezzer coming up.
    float const cx = 374.83f, cy = -62.14f, cz = 300.3f;
    float const bx = 369.0f, by = -55.0f;
    SafePoint p{};
    ASSERT_TRUE(SafeCastPoint(kFlight2, kFlight2N, bx, by, cx, cy, cz, 20.0f, kFlat, kSeeAll, p));
    EXPECT_FALSE(InAnyBreath(kFlight2, kFlight2N, p.x, p.y, p.z, kStopMargin));
    EXPECT_LE(std::hypot(std::hypot(p.x - cx, p.y - cy), p.z - cz), 20.0f);
    // Too short a reach to get out of the flight's breaths: no point, it waits.
    EXPECT_FALSE(SafeCastPoint(kFlight2, kFlight2N, bx, by, cx, cy, cz, 2.0f, kFlat, kSeeAll, p));
    // No sight of the body from anywhere clear: no point either.
    auto const blind = [](float, float, float) { return false; };
    EXPECT_FALSE(SafeCastPoint(kFlight2, kFlight2N, bx, by, cx, cy, cz, 20.0f, kFlat, blind, p));
}

TEST(DcStatueBreathTest, ARezzersRangeIsCountedAtTheFloorsHeight)
{
    // On the ramp of the first flight a point 19yd off in 2D can be 21yd off in 3D:
    // that one is out of a 20yd resurrect's reach and must not be chosen.
    float const cx = 421.7f, cy = 53.3f, cz = 266.7f;
    SafePoint p{};
    ASSERT_TRUE(SafeCastPoint(kFlight1, kFlight1N, 440.0f, 70.0f, cx, cy, cz, 20.0f, Flight1Floor, kSeeAll, p));
    float floor = 0.0f;
    Flight1Floor(p.x, p.y, cz, floor);
    EXPECT_FLOAT_EQ(p.z, floor);
    EXPECT_LE(std::hypot(std::hypot(p.x - cx, p.y - cy), p.z - cz), 20.0f);
    EXPECT_FALSE(InAnyBreath(kFlight1, kFlight1N, p.x, p.y, p.z, kStopMargin));
}

TEST(DcStatueBreathTest, NoLootingInTheBreathNorOfACorpseInIt)
{
    using V = LootVerdict;
    // Neither in a breath: loot as before.
    EXPECT_EQ(LootHere(false, false), V::Take);
    // A pack killed on the stairs: its corpse lies in the breath, its loot is given up.
    EXPECT_EQ(LootHere(false, true), V::Abandon);
    EXPECT_EQ(LootHere(true, true), V::Abandon);
    // The bot stands in a breath beside a corpse that is clear: not from here, later.
    EXPECT_EQ(LootHere(true, false), V::SkipForNow);
    // The live corpse spot of the wipe is in the breath; a step up the flight is not.
    EXPECT_TRUE(InAnyBreath(kFlight2, kFlight2N, 374.83f, -62.14f, 300.3f, 0.0f));
    EXPECT_FALSE(InAnyBreath(kFlight2, kFlight2N, 330.0f, -10.0f, 300.3f, 0.0f));
}

TEST(DcStatueBreathTest, TheTankNeverHoldsInTheBreath)
{
    using T = TankInBreath;
    // A move already in flight (its step out, or an escort leg) is left to run: not
    // re-aimed every tick, and no fresh glide launched on top of it.
    EXPECT_EQ(TankStep(/*moving*/ true, /*accepted*/ false), T::KeepGoing);
    // Standing in the breath with a way out accepted: it waits on arrival.
    EXPECT_EQ(TankStep(false, true), T::WaitThere);
    // Standing with no way off at all: walking on is the only other way off the stairs.
    EXPECT_EQ(TankStep(false, false), T::WalkOn);
}

TEST(DcStatueBreathTest, TheRezzerWalksToItsCastPointCastsThereOrWaits)
{
    using R = RezByStatues;
    EXPECT_EQ(RezStep(true, 12.0f), R::WalkToPoint);
    EXPECT_EQ(RezStep(true, 1.0f), R::Cast);
    // No clear point in range: wait clear of the breath, never the old walk-in.
    EXPECT_EQ(RezStep(false, 0.0f), R::WaitSafe);
}

TEST(DcStatueBreathTest, ACampSlotInTheBreathMovesToSafeFloor)
{
    using C = CampSlot;
    EXPECT_EQ(CampSlotChoice(false, false), C::Slot);
    EXPECT_EQ(CampSlotChoice(true, true), C::SafePoint);
    EXPECT_EQ(CampSlotChoice(true, false), C::NoHold);
}

TEST(DcStatueBreathTest, TheFlightAboveIsNotTheSameFloor)
{
    // The first flight climbs 5.4yd over the 9.7yd between two pairs: same floor.
    EXPECT_TRUE(SameFloor(266.7f, 272.1f, 9.7f));
    // 6yd up at 2yd off is the flight above (or a ledge), not a step along this one.
    EXPECT_FALSE(SameFloor(266.7f, 272.7f, 2.0f));
    // A ramp floor offered as a way out never fails the test it was built for.
    float const px = 421.7f, py = 53.3f, pz = 266.7f;
    // A floor that jumps 7yd up a yard off (the next flight over the bot's head) is
    // never offered as a way out.
    auto const upstairs = [](float, float, float zHint, float& z) { z = zHint + 7.0f; return true; };
    for (SafePoint const& p : SafePointsFrom(kFlight1, kFlight1N, px, py, pz, upstairs))
        EXPECT_TRUE(SameFloor(pz, p.z, p.d));
}

TEST(DcStatueBreathTest, InAFightEveryBotStepsOutOfTheBreath)
{
    // The bench's death: a healer casting in the breath, in a fight, three hits in
    // a second. In a fight every bot in a breath steps out, tank included.
    EXPECT_TRUE(VacateInFight(true, true, true, true));
    // Out of a fight the follow/advance guards own it; out of a breath, nothing.
    EXPECT_FALSE(VacateInFight(true, false, true, true));
    EXPECT_FALSE(VacateInFight(true, true, false, true));
    // Rooted or stunned: do not claim the tick from what might free it.
    EXPECT_FALSE(VacateInFight(true, true, true, false));
    EXPECT_FALSE(VacateInFight(false, true, true, true));
}

TEST(DcStatueBreathTest, AHealerStandingStillBetweenTwoStatuesStepsOut)
{
    // The bench's second death, on the third flight: a healer out of combat,
    // standing still at (321.3, -167.7) between the statues at (314.0, -161.0)
    // and (332.1, -169.4), hit three times in two seconds: inside both boxes
    // (2.81yd and 2.86yd off the axes, of 3.0), so the guards saw her; nothing
    // that runs while a bot stands still out of a fight acted on it.
    EXPECT_TRUE(InBreath(314.017f, -161.015f, 337.24f, 5.847f, 321.434f, -167.569f, 333.0f, 0.0f));
    EXPECT_TRUE(InBreath(332.126f, -169.393f, 337.24f, 2.734f, 321.276f, -167.824f, 333.0f, 0.0f));
    // Standing still out of a fight: steps out. Crossing with the party: left to
    // the follow guard. In a fight: steps out, moving or not.
    EXPECT_TRUE(VacateBreath(true, false, /*moving*/ false, true, true));
    EXPECT_FALSE(VacateBreath(true, false, /*moving*/ true, true, true));
    EXPECT_TRUE(VacateBreath(true, true, /*moving*/ true, true, true));
    EXPECT_FALSE(VacateBreath(true, false, false, /*inBreath*/ false, true));
    EXPECT_FALSE(VacateBreath(true, false, false, true, /*canMove*/ false));
    EXPECT_FALSE(VacateBreath(false, false, false, true, true));
}

// Road on the bench, after the exit landed: the big volleys hit the four followers
// at once, standing on ONE point (run 081431-2: three of them at (417.0, 33.3)
// on the first flight; run 083418-3: all four at (373.6, -51.8) on the second).
// One point for all is the scout-lag crumb behind the stopped tank. A hold point in
// a breath is moved to safe floor, clear of every box; a clear one is kept.
TEST(DcStatueBreathTest, TheFollowersHoldPointBehindAStoppedTankIsNeverInABreath)
{
    struct Case { Mouth const* m; std::size_t n; float x, y, z; };
    for (Case const& c : {Case{kFlight1, kFlight1N, 417.0f, 33.3f, 277.3f},
                          Case{kFlight2, kFlight2N, 373.6f, -51.8f, 291.1f}})
    {
        ASSERT_TRUE(InAnyBreath(c.m, c.n, c.x, c.y, c.z, 0.0f)) << c.x << "," << c.y;
        float x = c.x, y = c.y, z = c.z;
        EXPECT_EQ(SafeHoldFrom(c.m, c.n, x, y, z, kFlat), HoldPoint::Moved) << c.x << "," << c.y;
        EXPECT_FALSE(InAnyBreath(c.m, c.n, x, y, z, 0.0f)) << "moved to " << x << "," << y;
        EXPECT_LT(std::hypot(x - c.x, y - c.y), 15.0f) << "a short step, not across the stairs";
    }
    // Clear ground is kept as it is.
    float x = 400.0f, y = 80.0f, z = 266.0f;
    ASSERT_FALSE(InAnyBreath(kFlight1, kFlight1N, x, y, z, 0.0f));
    EXPECT_EQ(SafeHoldFrom(kFlight1, kFlight1N, x, y, z, kFlat), HoldPoint::Keep);
    EXPECT_EQ(x, 400.0f);
    // No safe floor anywhere near: not held there.
    auto const noFloor = [](float, float, float, float&) { return false; };
    x = 373.6f; y = -51.8f; z = 291.1f;
    EXPECT_EQ(SafeHoldFrom(kFlight2, kFlight2N, x, y, z, noFloor), HoldPoint::NoHold);
}

// The way out of a breath must run whoever owns the generic ground hazards: CoA
// Combat's guard (A5) has no entry for Road's statues, and with it built in every
// node under `#if !DC_MODULE_OWNS_GROUND_HAZARDS` is compiled out. Read the
// strategy source and require the Road node in BOTH engines, outside every #if,
// and its trigger and action creators outside every #if too.
namespace
{
    std::string ReadSource(std::string const& rel)
    {
        std::string here = __FILE__;
        for (char& c : here)
            if (c == '\\')
                c = '/';
        std::string const root = here.substr(0, here.rfind("/t/"));
        std::ifstream in(root + "/" + rel, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    // For each line containing `needle`, the #if depth there (0 = unconditional),
    // and which of the two InitTriggers bodies it sits in (by the last one seen).
    struct Hit { int depth; std::string fn; };
    std::vector<Hit> Hits(std::string const& src, std::string const& needle)
    {
        std::vector<Hit> out;
        std::istringstream in(src);
        std::string line, fn;
        int depth = 0;
        while (std::getline(in, line))
        {
            std::size_t const b = line.find_first_not_of(" \t");
            std::string const t = b == std::string::npos ? "" : line.substr(b);
            if (t.rfind("#if", 0) == 0)
                ++depth;
            else if (t.rfind("#endif", 0) == 0)
                --depth;
            if (t.rfind("void ", 0) == 0 && t.find("::InitTriggers(") != std::string::npos)
                fn = t.substr(5, t.find("::") - 5);
            if (line.find(needle) != std::string::npos)
                out.push_back({depth, fn});
        }
        return out;
    }
}

TEST(DcStatueBreathTest, TheRoadVacateIsRegisteredInBothEnginesWhateverTheModuleOwns)
{
    std::string const strat = ReadSource("src/Ai/Dungeon/DungeonClear/Strategy/DungeonClearStrategy.cpp");
    ASSERT_FALSE(strat.empty()) << "strategy source not found next to " << __FILE__;
    std::set<std::string> engines;
    for (Hit const& h : Hits(strat, "NextAction(\"dungeon clear road breath vacate\""))
    {
        EXPECT_EQ(h.depth, 0) << "the Road node sits under an #if in " << h.fn;
        if (h.depth == 0)
            engines.insert(h.fn);
    }
    EXPECT_EQ(engines, (std::set<std::string>{"DungeonClearStrategy", "DungeonClearCombatStrategy"}));

    for (char const* ctx : {"src/Ai/Dungeon/DungeonClear/DungeonClearTriggerContext.h",
                            "src/Ai/Dungeon/DungeonClear/DungeonClearActionContext.h"})
    {
        std::vector<Hit> const hits = Hits(ReadSource(ctx), "creators[\"dungeon clear road breath vacate\"]");
        ASSERT_EQ(hits.size(), 1u) << ctx;
        // The context headers carry an include guard: one level is the file itself.
        EXPECT_LE(hits[0].depth, 1) << ctx << ": the creator sits under an #if";
    }
}
