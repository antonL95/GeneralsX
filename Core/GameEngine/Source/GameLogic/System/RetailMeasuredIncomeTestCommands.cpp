#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AutoDepositUpdate.h"
#include "GameLogic/Module/TerrainResourceBehavior.h"
#include "GameLogic/Object.h"

#if !RTS_GENERALS
namespace
{
std::string s_incomeSceneId;
Int s_incomePlayerIndex = -1;

const char* measuredRowsPath()
{
	const char* path = std::getenv("GENERALSX_MEASURED_ROWS");
	return (path && *path) ? path : nullptr;
}

void clearIncomeState()
{
	s_incomeSceneId.clear();
	s_incomePlayerIndex = -1;
}

void incomeWatchCommand(const RetailTestCommands::Context& ctx)
{
	s_incomeSceneId = (ctx.argument && *ctx.argument) ? ctx.argument : "income";
	s_incomePlayerIndex = ctx.player ? ctx.player->getPlayerIndex() : -1;
}

void incomeReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path || !TheGameLogic)
		return;
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_incomeSceneId;
	Player* player = ctx.player ? ctx.player : (ThePlayerList && s_incomePlayerIndex >= 0 ? ThePlayerList->getNthPlayer(s_incomePlayerIndex) : nullptr);
	if (!player)
		return;

	FILE* out = std::fopen(path, "a");
	if (!out)
		return;

	std::set<std::pair<std::string, std::string>> seen;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->isDestroyed() || obj->getControllingPlayer() != player || !obj->getTemplate())
			continue;
		const std::string tmpl = obj->getTemplate()->getName().str();

		AutoDepositUpdate::MeasuredDepositState adState;
		if (AutoDepositUpdate::getMeasuredState(*obj, adState) && seen.emplace(tmpl, "AutoDepositUpdate").second)
		{
			const std::string key = tmpl + ":AutoDepositUpdate";
			std::fprintf(out, "%s\tincome\t%s\tbase_amount\t%d\n", sid.c_str(), key.c_str(), adState.baseAmount);
			std::fprintf(out, "%s\tincome\t%s\tpayout_amount\t%d\n", sid.c_str(), key.c_str(), adState.payoutAmount);
			std::fprintf(out, "%s\tincome\t%s\tinterval_frames\t%u\n", sid.c_str(), key.c_str(), adState.intervalFrames);
			std::fprintf(out, "%s\tincome\t%s\tproduction_multiplier\t%.4f\n", sid.c_str(), key.c_str(), adState.productionMultiplier);
			std::fprintf(out, "%s\tincome\t%s\tupgrade_multiplier\t%.4f\n", sid.c_str(), key.c_str(), adState.upgradeMultiplier);
			std::fprintf(out, "%s\tincome\t%s\tmatch_multiplier\t%.4f\n", sid.c_str(), key.c_str(), adState.matchMultiplier);
		}

		TerrainResourceBehavior::MeasuredIncomeState trState;
		if (TerrainResourceBehavior::getMeasuredState(*obj, trState) && seen.emplace(tmpl, "TerrainResourceBehavior").second)
		{
			const std::string key = tmpl + ":TerrainResourceBehavior";
			std::fprintf(out, "%s\tincome\t%s\tbase_amount\t%d\n", sid.c_str(), key.c_str(), trState.baseAmount);
			std::fprintf(out, "%s\tincome\t%s\tinterval_frames\t%u\n", sid.c_str(), key.c_str(), trState.intervalFrames);
			std::fprintf(out, "%s\tincome\t%s\tproduction_multiplier\t%.4f\n", sid.c_str(), key.c_str(), trState.productionMultiplier);
			std::fprintf(out, "%s\tincome\t%s\tclaim_fraction\t%.4f\n", sid.c_str(), key.c_str(), trState.claimFraction);
			std::fprintf(out, "%s\tincome\t%s\tupgrade_multiplier\t%.4f\n", sid.c_str(), key.c_str(), trState.upgradeMultiplier);
			if (trState.hasBuildingCount)
			{
				std::fprintf(out, "%s\tincome\t%s\tbuilding_count_multiplier\t%.4f\n", sid.c_str(), key.c_str(), trState.buildingCountMultiplier);
				std::fprintf(out, "%s\tincome\t%s\tbuilding_count\t%d\n", sid.c_str(), key.c_str(), trState.buildingCount);
			}
		}
	}
	std::fclose(out);
}
}
#endif

namespace RetailTestCommands
{
void resetMeasuredIncomeWatch()
{
#if !RTS_GENERALS
	clearIncomeState();
#endif
}

void registerRetailMeasuredIncomeTestCommands()
{
#if !RTS_GENERALS
	registerAction("measured-income-watch", incomeWatchCommand);
	registerAction("measured-income-report", incomeReportCommand);
#endif
}
}
