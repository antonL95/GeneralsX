#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>
#include <cstring>

#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/RetailMusicScripts.h"
#include "GameLogic/ExperienceLevelStore.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptConditions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
void perGameState(const RetailTestCommands::Context&)
{
	Int selections = 0;
	Int rosters = 0;
	for (Int i = 0; ThePlayerList && i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player* player = ThePlayerList->getNthPlayer(i);
		if (!player)
			continue;
		selections += player->hasCreateAHeroSelection() ? 1 : 0;
		rosters += player->heroRoster().built ? 1 : 0;
	}
	Int musicFlags = 0;
	Int musicCounters = 0;
	if (TheScriptEngine)
	{
		musicFlags = static_cast<Int>(TheScriptEngine->retailMusic().flags.size());
		musicCounters = static_cast<Int>(TheScriptEngine->retailMusic().counters.size());
	}
	std::fprintf(stderr,
		"TEST per-game-state pending-levels=%d hero-selections=%d rosters-built=%d transport-statuses=%d music-flags=%d music-counters=%d next-trigger-id=%d scalars-overridden=%d\n",
		static_cast<Int>(TheGameLogic->pendingExperienceLevels().size()), selections, rosters,
		TheScriptConditions && TheScriptConditions->hasTransportStatuses() ? 1 : 0, musicFlags, musicCounters,
		TheTerrainLogic ? TheTerrainLogic->nextPolygonTriggerID() : -1, ExperienceLevelStore::scalarsOverridden() ? 1 : 0);
}

void scalarOverride(const RetailTestCommands::Context&)
{
	const char* scene = RetailTestCommands::currentSceneId();
	if (!scene || std::strstr(scene, ".1") == nullptr)
		return;
	static const char text[] = "ExperienceLevel PerGameStateFixtureScalars\n  Scalars = 1.0 2.0\nEnd\n";
	INI ini;
	ini.loadText("per-game-state", text, INI_LOAD_OVERWRITE, "ExperienceLevel", ExperienceLevelStore::parseScalarTable);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailPerGameStateTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("per-game-state", perGameState);
	registerAction("scalar-override", scalarOverride);
#endif
}
}
