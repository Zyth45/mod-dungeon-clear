/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#include "gtest/gtest.h"
#include "Ai/Dungeon/DungeonClear/Util/DcStatueBreath.h"

#include <cmath>

using namespace DcStatueBreath;

namespace
{
    // Two statues of the second flight, home positions from the core's spawn rows
    // (rev_20261103_31, moved into the heads by rev_20261105_10, one yard lower by
    // rev_20261105_11): they face each other across the stairs.
    constexpr float kEastX = 377.34f, kEastY = -64.94f, kEastZ = 304.31f, kEastO = 2.7055f;
    constexpr float kWestX = 365.00f, kWestY = -59.19f, kWestZ = 304.31f, kWestO = 5.8471f;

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
    // The whole second flight, three pairs (same sources as above).
    Mouth const kFlight2[] = {
        {368.77f, -51.44f, 299.65f, 5.8464f}, {380.85f, -57.08f, 299.65f, 2.7048f},
        {365.00f, -59.19f, 304.31f, 5.8471f}, {377.34f, -64.94f, 304.31f, 2.7055f},
        {360.88f, -67.25f, 309.22f, 5.8462f}, {373.81f, -73.29f, 309.22f, 2.7046f},
    };
    constexpr std::size_t kFlight2N = sizeof(kFlight2) / sizeof(kFlight2[0]);
}

TEST(DcStatueBreathTest, AFollowerJoinsALiveTankOnSafeGroundOnly)
{
    using M = FollowerMove;
    // Fighting, or not in a breath: the statue rule has nothing to say.
    EXPECT_EQ(FollowerInBreath(true, true, true, false), M::None);
    EXPECT_EQ(FollowerInBreath(false, false, true, false), M::None);
    // The tank is up and clear: join it.
    EXPECT_EQ(FollowerInBreath(false, true, true, false), M::CloseOnTank);
    // The tank died on the stairs, or stands in a breath itself: joining it would
    // pile the party into the breath on its body. Leave by the short way instead.
    EXPECT_EQ(FollowerInBreath(false, true, false, false), M::StepOut);
    EXPECT_EQ(FollowerInBreath(false, true, false, true), M::StepOut);
    EXPECT_EQ(FollowerInBreath(false, true, true, true), M::StepOut);
}

TEST(DcStatueBreathTest, TheShortWayOutLeavesEveryBreathOfTheFlight)
{
    // From the live wipe spot, the nearest point out of all six breaths.
    float const px = 374.83f, py = -62.14f, pz = 302.3f;
    ASSERT_TRUE(InAnyBreath(kFlight2, kFlight2N, px, py, pz, kStopMargin));
    float sx = 0.0f, sy = 0.0f;
    ASSERT_TRUE(NearestSafePoint(kFlight2, kFlight2N, px, py, pz, sx, sy));
    EXPECT_FALSE(InAnyBreath(kFlight2, kFlight2N, sx, sy, pz, kStopMargin));
    // And it is the short way, not across the far side of the flight.
    EXPECT_LE(std::hypot(sx - px, sy - py), kReach + 2.0f * kStopMargin);
    // A point already clear needs no step at all: the nearest candidate is close.
    float cx = 0.0f, cy = 0.0f;
    float const qx = 330.0f, qy = -10.0f;
    ASSERT_FALSE(InAnyBreath(kFlight2, kFlight2N, qx, qy, pz, kStopMargin));
    ASSERT_TRUE(NearestSafePoint(kFlight2, kFlight2N, qx, qy, pz, cx, cy));
    EXPECT_LE(std::hypot(cx - qx, cy - qy), 0.5f + 1e-3f);
}

TEST(DcStatueBreathTest, OffTheFlightsNothingIsHot)
{
    // The Embryo's floor and the stairs' foot are not in any breath.
    EXPECT_FALSE(InAnyBreath(kFlight2, kFlight2N, 480.61f, -232.17f, 173.47f, kStopMargin));
    EXPECT_FALSE(InAnyBreath(kFlight2, kFlight2N, 374.83f, -62.14f, 285.0f, kStopMargin));
}

TEST(DcStatueBreathTest, ARezzerCastsFromClearGroundInRangeOrWaits)
{
    // A body where the party died, on the second flight; the rezzer stopped 20yd
    // off along the stairs, which is the next pair's breath.
    float const cx = 374.83f, cy = -62.14f, cz = 302.3f;
    float const bx = 369.0f, by = -55.0f;
    float sx = 0.0f, sy = 0.0f;
    ASSERT_TRUE(SafeCastPoint(kFlight2, kFlight2N, bx, by, cx, cy, cz, 20.0f, sx, sy));
    EXPECT_FALSE(InAnyBreath(kFlight2, kFlight2N, sx, sy, cz, kStopMargin));
    EXPECT_LE(std::hypot(sx - cx, sy - cy), 20.0f);
    // A resurrect too short to reach out of the flight's breaths from the body has
    // no clear spot: the rezzer waits on safe ground instead of casting.
    EXPECT_FALSE(SafeCastPoint(kFlight2, kFlight2N, bx, by, cx, cy, cz, 2.0f, sx, sy));
}
