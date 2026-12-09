#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>

#include "Common/Player.h"
#include "Common/Radar.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"

namespace
{
ObjectID s_radarId = INVALID_ID;

void radarDeadObject(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	if (!object || !TheRadar)
		return;
	s_radarId = object->getID();
	TheRadar->addObject(object);
	TheGameLogic->destroyObject(object);
}

void radarDeadProbe(const RetailTestCommands::Context&)
{
	std::fprintf(stderr, "TEST radar-dead-object listed=%d resolved=%d\n", TheRadar->isListed(s_radarId),
		TheGameLogic->findObjectByID(s_radarId) != nullptr);
}

void namedObjectRenamedDies(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	if (!object)
		return;
	object->setName("PointerLifetimeFixture");
	TheScriptEngine->addObjectToCache(object);
	object->setName(AsciiString::TheEmptyString);
	TheGameLogic->destroyObject(object);
}

void namedObjectProbe(const RetailTestCommands::Context&)
{
	std::fprintf(stderr, "TEST named-object resolved=%d\n",
		TheScriptEngine->getUnitNamed("PointerLifetimeFixture") != nullptr);
}

void skirmishEnemy(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	AIPlayer* ai = player ? player->getAIPlayer() : nullptr;
	Player* enemy = ai ? ai->getAiEnemy() : nullptr;
	std::fprintf(stderr, "TEST skirmish-enemy frame=%u player=%d\n", ctx.frame, enemy ? enemy->getPlayerIndex() : -1);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailPointerLifetimeTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("radar-dead-object", radarDeadObject);
	registerAction("named-object-renamed-dies", namedObjectRenamedDies);
	registerAction("radar-dead-probe", radarDeadProbe);
	registerAction("named-object-probe", namedObjectProbe);
	registerAction("skirmish-enemy", skirmishEnemy);
#endif
}
}
