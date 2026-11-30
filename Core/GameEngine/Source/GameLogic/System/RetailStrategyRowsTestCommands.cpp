#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/Team.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/AISkirmishPlayer.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/TerrainLogic.h"
#include <cstdio>
#include <cstdlib>

namespace
{
void setFunds(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	if (!player)
		return;
	Money* money = player->getMoney();
	money->withdraw(money->countMoney(), FALSE);
	money->deposit(static_cast<UnsignedInt>(std::strtoul(ctx.argument, nullptr, 10)), FALSE, FALSE);
	std::fprintf(stderr, "TEST strategy-rows funds frame=%u player=%d money=%u\n", ctx.frame, player->getPlayerIndex(),
		money->countMoney());
}

void printStrategicEnemy(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	if (!player)
		return;
	const Player* enemy = AISkirmishPlayer::retailTargetBiasEnemy(player);
	std::fprintf(stderr, "TEST strategy-rows enemy frame=%u player=%d enemy=%d\n", ctx.frame, player->getPlayerIndex(),
		enemy ? enemy->getPlayerIndex() : -1);
}

const AISkirmishPlayer* skirmishAI(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	return player ? dynamic_cast<const AISkirmishPlayer*>(player->getAIPlayer()) : nullptr;
}

void printUnitRegistry(const RetailTestCommands::Context& ctx)
{
	const AISkirmishPlayer* ai = skirmishAI(ctx);
	if (!ai)
		return;
	std::fprintf(stderr, "TEST skirmish-rows registry frame=%u ids=", ctx.frame);
	const char* separator = "";
	for (ObjectID id : ai->getRetailUnitRegistry())
	{
		std::fprintf(stderr, "%s%u", separator, static_cast<unsigned>(id));
		separator = ",";
	}
	std::fprintf(stderr, "\n");
}

void printUnit(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.requireObject();
	if (!object)
		return;
	const Team* team = object->getTeam();
	const AIUpdateInterface* ai = object->getAI();
	const Object* victim = ai ? ai->getCurrentVictim() : nullptr;
	std::fprintf(stderr, "TEST skirmish-rows unit frame=%u object=%u team=%s default=%d victim=%u\n", ctx.frame,
		static_cast<unsigned>(object->getID()), team ? team->getName().str() : "-",
		team && object->getControllingPlayer() && team == object->getControllingPlayer()->getDefaultTeam() ? 1 : 0,
		victim ? static_cast<unsigned>(victim->getID()) : 0U);
}

void activateTeam(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	if (Team* team = object ? object->getTeam() : nullptr)
		team->setActive();
}

void printHealRequests(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.requireObject();
	const AISkirmishPlayer* ai = skirmishAI(ctx);
	const Team* team = object ? object->getTeam() : nullptr;
	if (!team || !ai)
		return;
	std::fprintf(stderr, "TEST skirmish-rows heal frame=%u team=", ctx.frame);
	const char* separator = "";
	for (const Team::HealRequest& request : team->getHealRequests())
	{
		std::fprintf(stderr, "%s%x/%d/%u", separator, request.type, request.priority, static_cast<unsigned>(request.object));
		separator = ",";
	}
	const Team::HealRequest* held = ai->getRetailAreaHeal();
	if (held)
		std::fprintf(stderr, " held=%x/%d/%u\n", held->type, held->priority, static_cast<unsigned>(held->object));
	else
		std::fprintf(stderr, " held=-\n");
}

void printBattleSites(const RetailTestCommands::Context& ctx)
{
	const AISkirmishPlayer* ai = skirmishAI(ctx);
	if (!ai)
		return;
	std::fprintf(stderr, "TEST skirmish-rows sites frame=%u count=%zu", ctx.frame, ai->getRetailBattleSites().size());
	for (const RetailBattleSiteRecord& site : ai->getRetailBattleSites())
		std::fprintf(stderr, " %u:%.0f,%.0f", site.created, site.position.x, site.position.y);
	std::fprintf(stderr, "\n");
}

void printStartAndBase(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	if (!player)
		return;
	Coord3D start;
	start.zero();
	AsciiString name;
	name.format("Player_%d_Start", player->getMpStartIndex() + 1);
	if (const Waypoint* waypoint = TheTerrainLogic->getWaypointByName(name))
	{
		start = *waypoint->getLocation();
		start.z = TheTerrainLogic->getGroundHeight(start.x, start.y);
	}
	Coord3D base;
	base.zero();
	if (AIPlayer* ai = player->getAIPlayer())
		ai->getBaseCenter(&base);
	std::fprintf(stderr, "TEST strategy-rows start frame=%u player=%d start=%.1f,%.1f,%.1f base=%.1f,%.1f,%.1f\n", ctx.frame,
		player->getPlayerIndex(), start.x, start.y, start.z, base.x, base.y, base.z);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailStrategyRowsTestCommands()
{
#if !RTS_GENERALS
	registerAction("strategy-rows-funds", setFunds);
	registerAction("strategy-rows-enemy", printStrategicEnemy);
	registerAction("strategy-rows-start", printStartAndBase);
	registerAction("skirmish-rows-registry", printUnitRegistry);
	registerAction("skirmish-rows-sites", printBattleSites);
	registerAction("skirmish-rows-unit", printUnit);
	registerAction("skirmish-rows-heal", printHealRequests);
	registerAction("skirmish-rows-activate", activateTeam);
#endif
}
}
