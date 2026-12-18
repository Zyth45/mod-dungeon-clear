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
