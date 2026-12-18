/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#include "Ai/Dungeon/DungeonClear/Util/DcStatueBreath.h"

#include "CreatureData.h"
#include "CreatureSpawnEntry.h"
#include "Log.h"
#include "ObjectMgr.h"
#include "Player.h"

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

    bool IsInBreath(Player* bot, float x, float y, float z)
    {
        if (!bot || bot->GetMapId() != kMapRoad)
            return false;
        std::vector<Mouth> const& m = Mouths();
        return InAnyBreath(m.data(), m.size(), x, y, z, kStopMargin);
    }

    bool IsInBreath(Player* bot)
    {
        return bot && IsInBreath(bot, bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
    }

    bool NearestSafePoint(Player* bot, float& outX, float& outY)
    {
        if (!bot || bot->GetMapId() != kMapRoad)
            return false;
        std::vector<Mouth> const& m = Mouths();
        return NearestSafePoint(m.data(), m.size(), bot->GetPositionX(), bot->GetPositionY(),
                                bot->GetPositionZ(), outX, outY);
    }

    bool SafeCastPoint(Player* bot, float cx, float cy, float cz, float range, float& outX, float& outY)
    {
        if (!bot || bot->GetMapId() != kMapRoad)
            return false;
        std::vector<Mouth> const& m = Mouths();
        return SafeCastPoint(m.data(), m.size(), bot->GetPositionX(), bot->GetPositionY(), cx, cy, cz,
                             range, outX, outY);
    }
}
