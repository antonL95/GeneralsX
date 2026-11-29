#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"

namespace
{
void castFromBook(const RetailTestCommands::Context& ctx)
{
	const CommandButton* button = TheControlBar->findCommandButton(AsciiString(ctx.argument));
	const Coord3D point = ctx.groundLocation();
	Player* player = ctx.findPlayer();
	const Object* book = player ? player->getRetailSpellBook() : nullptr;
	const CommandSet* set = book ? TheControlBar->findCommandSet(book->getCommandSetString()) : nullptr;
	Int slot = -1;
	for (Int i = 0; set && button && i < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++i)
		if (set->getCommandButton(i) == button)
			slot = i;
	const Bool usable = button && button->isRetailButtonUsable();
	const Bool target = button && book && button->isValidToUseOn(book, nullptr, &point, CMD_FROM_PLAYER);
	const Bool valid = button && ctx.hasPosition && TheControlBar->targetRetailSpell(button, nullptr, &point, TRUE);
	std::fprintf(stderr, "DOOMKEEP cast frame=%u button=%s book=%s slot=%d usable=%d target=%d valid=%d\n", ctx.frame, ctx.argument,
		book ? book->getTemplate()->getName().str() : "-", slot, usable, target, valid);
}

void reportObject(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.findObject(true);
	const Coord3D* pos = object ? object->getPosition() : nullptr;
	std::fprintf(stderr, "DOOMKEEP object frame=%u template=%s alive=%d pos=%.0f,%.0f\n", ctx.frame, ctx.targetName,
		object != nullptr, pos ? pos->x : 0.0f, pos ? pos->y : 0.0f);
}

void reportPower(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(ctx.argument));
	const SpecialPowerModuleInterface* module = book && power ? book->getSpecialPowerModule(power) : nullptr;
	std::fprintf(stderr, "DOOMKEEP power frame=%u power=%s module=%d unlocked=%d ready=%d\n", ctx.frame, ctx.argument,
		module != nullptr, power && power->isUnlockedFor(player), module && module->isReady());
}
}
#endif

namespace RetailTestCommands
{
void registerRetailCrackOfDoomTestCommands()
{
#if !RTS_GENERALS
	registerAction("doomkeep-cast", castFromBook);
	registerAction("doomkeep-object", reportObject);
	registerAction("doomkeep-power", reportPower);
#endif
}
}
