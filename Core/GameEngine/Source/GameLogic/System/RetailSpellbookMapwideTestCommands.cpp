#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
Int findButtonSlot(const Object* book, const char* name, const CommandButton** button)
{
	const CommandSet* set = book ? TheControlBar->findCommandSet(book->getCommandSetString()) : nullptr;
	for (Int slot = 0; set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
	{
		const CommandButton* candidate = set->getCommandButton(slot);
		if (candidate && candidate->getName().compare(name) == 0)
		{
			*button = candidate;
			return slot;
		}
	}
	*button = nullptr;
	return -1;
}

void castFromBook(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	const CommandButton* button = nullptr;
	const Int slot = findButtonSlot(book, ctx.argument, &button);
	const Coord3D location = ctx.hasPosition ? ctx.groundLocation() : Coord3D{};
	const Bool valid = button && button->canCastRetailSpell(book, nullptr, ctx.hasPosition ? &location : nullptr);
	std::fprintf(stderr, "MAPWIDE cast frame=%u player=%.*s button=%s slot=%d valid=%d\n", ctx.frame,
		static_cast<Int>(ctx.playerName.size()), ctx.playerName.data(), ctx.argument, slot, valid);
	if (!valid)
		return;
	GameMessage* message = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPELLBOOK_SPECIAL_POWER);
	message->friend_setPlayerIndex(player->getPlayerIndex());
	message->appendIntegerArgument(slot);
	message->appendLocationArgument(location);
	message->appendObjectIDArgument(INVALID_ID);
}

void reportPower(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	const CommandButton* button = nullptr;
	findButtonSlot(book, ctx.argument, &button);
	const SpecialPowerTemplate* power = button ? button->getSpecialPowerTemplate() : nullptr;
	const SpecialPowerModuleInterface* module = power ? book->getSpecialPowerModule(power) : nullptr;
	std::fprintf(stderr, "MAPWIDE power frame=%u button=%s unlocked=%d ready=%d percent=%.4f readyIn=%d\n", ctx.frame,
		ctx.argument, power && power->isUnlockedFor(player), module && module->isReady(),
		module ? module->getPercentReady() : -1.0f,
		module ? static_cast<Int>(module->getReadyFrame()) - static_cast<Int>(ctx.frame) : -1);
}

void reportObject(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.findObject(true);
	if (!object)
	{
		std::fprintf(stderr, "MAPWIDE object frame=%u template=%s alive=0\n", ctx.frame, ctx.targetName);
		return;
	}
	const auto* lifetime = static_cast<const LifetimeUpdate*>(object->findUpdateModule(NAMEKEY("LifetimeUpdate")));
	std::fprintf(stderr, "MAPWIDE object frame=%u template=%s alive=1 pos=%.0f,%.0f lifeLeft=%d\n", ctx.frame,
		ctx.targetName, object->getPosition()->x, object->getPosition()->y,
		lifetime ? static_cast<Int>(lifetime->getDieFrame()) - static_cast<Int>(ctx.frame) : -1);
}

void reportCount(const RetailTestCommands::Context& ctx)
{
	Int count = 0;
	Int minLife = -1;
	Int maxLife = -1;
	for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (object->isEffectivelyDead() || object->getTemplate()->getName().compare(ctx.argument) != 0)
			continue;
		++count;
		const auto* lifetime = static_cast<const LifetimeUpdate*>(object->findUpdateModule(NAMEKEY("LifetimeUpdate")));
		const Int left = lifetime ? static_cast<Int>(lifetime->getDieFrame()) - static_cast<Int>(ctx.frame) : -1;
		minLife = minLife < 0 || left < minLife ? left : minLife;
		maxLife = left > maxLife ? left : maxLife;
	}
	Region3D bounds;
	TheTerrainLogic->getExtent(&bounds);
	std::fprintf(stderr, "MAPWIDE count frame=%u template=%s count=%d minLife=%d maxLife=%d extent=%.0f,%.0f,%.0f,%.0f\n",
		ctx.frame, ctx.argument, count, minLife, maxLife, bounds.lo.x, bounds.lo.y, bounds.hi.x, bounds.hi.y);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailSpellbookMapwideTestCommands()
{
#if !RTS_GENERALS
	registerAction("mapwide-cast", castFromBook);
	registerAction("mapwide-power", reportPower);
	registerAction("mapwide-object", reportObject);
	registerAction("mapwide-count", reportCount);
#endif
}
}
