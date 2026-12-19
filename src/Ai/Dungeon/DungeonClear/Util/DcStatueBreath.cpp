/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#include "Ai/Dungeon/DungeonClear/Util/DcStatueBreath.h"

#include "CreatureData.h"
#include "CreatureSpawnEntry.h"
#include "Log.h"
#include "ObjectMgr.h"
#include "Map.h"
#include "Player.h"
#include "Ai/Dungeon/DungeonClear/Util/NavmeshSnap.h"

#include <cmath>
#include <unordered_map>

#include "Timer.h"

namespace DcStatueBreath
{
    std::vector<Mouth> const& Mouths()
    {
        // Function-local static: built once, thread-safe, after the world has loaded
        // its spawns (the first caller is a bot already in the instance). The script
        // measures from the trap's HOME position, which is its spawn row.
        static std::vector<Mouth> const mouths = []
        {
            std::vector<Mouth> out;
            for (auto const& kv : sObjectMgr->GetAllCreatureData())
            {
                CreatureData const& data = kv.second;
                if (data.mapid == kMapRoad && DungeonClear::SpawnEntry(data) == kTrapEntry)
                    out.push_back({data.posX, data.posY, data.posZ, data.orientation});
            }
            LOG_INFO("playerbots.dungeonclear",
                     "[dungeon-clear] Road snake statues: {} Venom Trap mouths loaded", out.size());
            return out;
        }();
        return mouths;
    }

    namespace
    {
        // The walkable floor near (x, y) at about zHint, from the navmesh. A snap that
        // slid more than a yard sideways is another bit of floor: no floor here.
        bool NavFloor(Map const* map, float x, float y, float zHint, float& zOut)
        {
            NavmeshSnap::Result const r = NavmeshSnap::Snap(map, x, y, zHint, 1.5f);
            if (!r.ok || std::fabs(r.x - x) > 1.0f || std::fabs(r.y - y) > 1.0f)
                return false;
            zOut = r.z;
            return true;
        }
    }

    bool IsInBreath(Player* bot, float x, float y, float z, float margin)
    {
        if (!bot || bot->GetMapId() != kMapRoad)
            return false;
        std::vector<Mouth> const& m = Mouths();
        return InAnyBreath(m.data(), m.size(), x, y, z, margin);
    }

    bool IsInBreath(Player* bot, float margin)
    {
        return bot && IsInBreath(bot, bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ(), margin);
    }

    namespace
    {
        // Short-lived caches. The statues never move and neither does the navmesh, so
        // an answer for a spot stays good; the TTL only bounds memory and covers an
        // instance reset. thread_local: each map updates on one thread, so no lock.
        constexpr uint32 kCacheTtlMs = 2000;
        constexpr std::size_t kCacheMax = 256;

        struct PointsEntry
        {
            uint32 at;
            std::vector<SafePoint> points;
        };

        uint64 SpotKey(uint32 instanceId, float x, float y, float z)
        {
            // Half-yard cells: a bot standing still, or creeping, reuses its answer.
            auto q = [](float v) { return static_cast<uint64>(static_cast<int64>(std::floor(v * 2.0f)) & 0xFFFF); };
            return (static_cast<uint64>(instanceId & 0xFFFF) << 48) | (q(x) << 32) | (q(y) << 16) | q(z);
        }

        struct CastEntry
        {
            uint32 at;
            bool found;
            SafePoint point;
        };
    }

    HoldPoint SafeHold(Player* bot, Position& p)
    {
        if (!IsInBreath(bot, p.GetPositionX(), p.GetPositionY(), p.GetPositionZ(), 0.0f))
            return HoldPoint::Keep;
        std::vector<SafePoint> const safe = SafePoints(bot, p.GetPositionX(), p.GetPositionY(), p.GetPositionZ());
        if (safe.empty())
            return HoldPoint::NoHold;
        p.Relocate(safe.front().x, safe.front().y, safe.front().z);
        return HoldPoint::Moved;
    }

    std::vector<SafePoint> SafePoints(Player* bot, float x, float y, float z)
    {
        if (!bot || bot->GetMapId() != kMapRoad)
            return {};
        thread_local std::unordered_map<uint64, PointsEntry> cache;
        uint32 const now = getMSTime();
        uint64 const key = SpotKey(bot->GetInstanceId(), x, y, z);
        if (auto it = cache.find(key); it != cache.end() && getMSTimeDiff(it->second.at, now) < kCacheTtlMs)
            return it->second.points;
        std::vector<Mouth> const& m = Mouths();
        Map const* map = bot->GetMap();
        std::vector<SafePoint> pts = SafePointsFrom(m.data(), m.size(), x, y, z,
                                                    [map](float px, float py, float zHint, float& zOut)
                                                    { return NavFloor(map, px, py, zHint, zOut); });
        if (cache.size() >= kCacheMax)
            cache.clear();
        cache[key] = {now, pts};
        return pts;
    }

    std::vector<SafePoint> SafePoints(Player* bot)
    {
        if (!bot)
            return {};
        return SafePoints(bot, bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
    }

    bool NearTheStatues(Player* bot, float cx, float cy, float cz, float range)
    {
        if (!bot || bot->GetMapId() != kMapRoad)
            return false;
        std::vector<Mouth> const& m = Mouths();
        // The body is in, or within `range` of, some statue's breath.
        return InAnyBreath(m.data(), m.size(), cx, cy, cz, kStopMargin + range);
    }

    bool SafeCastPoint(Player* bot, Unit* target, float range, SafePoint& out)
    {
        if (!bot || !target || bot->GetMapId() != kMapRoad)
            return false;
        // One search per rezzer and body every couple of seconds, found or not: the
        // search is up to ~600 candidates, each a navmesh query and a sight ray.
        thread_local std::unordered_map<uint64, CastEntry> cache;
        uint32 const now = getMSTime();
        uint64 const key = (static_cast<uint64>(bot->GetGUID().GetCounter()) << 32) ^ target->GetGUID().GetRawValue();
        if (auto it = cache.find(key); it != cache.end() && getMSTimeDiff(it->second.at, now) < kCacheTtlMs)
        {
            out = it->second.point;
            return it->second.found;
        }
        std::vector<Mouth> const& m = Mouths();
        Map const* map = bot->GetMap();
        float const cx = target->GetPositionX(), cy = target->GetPositionY(), cz = target->GetPositionZ();
        SafePoint found{};
        bool const ok = SafeCastPoint(
            m.data(), m.size(), bot->GetPositionX(), bot->GetPositionY(), cx, cy, cz, range,
            [map](float px, float py, float zHint, float& zOut) { return NavFloor(map, px, py, zHint, zOut); },
            [map, bot, cx, cy, cz](float px, float py, float pz)
            {
                return map->isInLineOfSight(px, py, pz + 2.0f, cx, cy, cz + 2.0f, bot->GetPhaseMask(),
                                            LINEOFSIGHT_ALL_CHECKS, VMAP::ModelIgnoreFlags::Nothing);
            },
            found);
        if (cache.size() >= kCacheMax)
            cache.clear();
        cache[key] = {now, ok, found};
        out = found;
        return ok;
    }
}
