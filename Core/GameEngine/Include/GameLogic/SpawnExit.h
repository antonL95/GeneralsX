#pragma once

template <class Exit, class Spawn, class Door>
void finishSpawnExit(Exit* exitInterface, Spawn* newSpawn, Door exitDoor, bool reclaimedOrphan)
{
	if (reclaimedOrphan)
		exitInterface->unreserveDoorForExit(exitDoor);
	else
		exitInterface->exitObjectViaDoor(newSpawn, exitDoor);
}
