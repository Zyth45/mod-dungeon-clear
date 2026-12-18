/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#include "Ai/Dungeon/DungeonClear/Util/DcStatueBreath.h"

#include <list>

#include "Creature.h"
#include "Player.h"

namespace DcStatueBreath
{
    bool IsInBreath(Player* bot, float x, float y, float z)
    {
        if (!bot || bot->GetMapId() != kMapRoad)
            return false;
        std::list<Creature*> traps;
        bot->GetCreatureListWithEntryInGrid(traps, kTrapEntry, kScanRange + bot->GetExactDist(x, y, z));
        for (Creature const* trap : traps)
        {
            // The script measures from the trap's HOME position: the trap itself may
            // ride an invisible carrier that tilts it, a yard or two off its spawn.
            Position const mouth = trap->GetHomePosition();
            if (InBreath(mouth.GetPositionX(), mouth.GetPositionY(), mouth.GetPositionZ(),
                         mouth.GetOrientation(), x, y, z, kStopMargin))
                return true;
        }
        return false;
    }

    bool IsInBreath(Player* bot)
    {
        return bot && IsInBreath(bot, bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
    }
}
