#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"

namespace
{
void setBookCommandSet(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	if (book)
		book->setCommandSetStringOverride(AsciiString(ctx.argument));
	std::fprintf(stderr, "CMDTRIGGER book frame=%u set=%s ok=%d\n", ctx.frame, ctx.argument, book != nullptr);
}

void castFromBook(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	const CommandSet* set = book ? TheControlBar->findCommandSet(book->getCommandSetString()) : nullptr;
	Int slot = -1;
	const CommandButton* button = nullptr;
	for (Int i = 0; set && !button && i < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++i)
	{
		const CommandButton* candidate = set->getCommandButton(i);
		if (candidate && candidate->getName().compare(ctx.argument) == 0)
		{
			button = candidate;
			slot = i;
		}
	}
	const Coord3D location = ctx.hasPosition ? ctx.groundLocation() : Coord3D{};
	const Bool valid = button && button->canCastRetailSpell(book, nullptr, ctx.hasPosition ? &location : nullptr);
	std::fprintf(stderr, "CMDTRIGGER cast frame=%u player=%.*s button=%s slot=%d valid=%d\n", ctx.frame,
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
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(ctx.argument));
	const SpecialPowerModuleInterface* module = book && power ? book->getSpecialPowerModule(power) : nullptr;
	std::fprintf(stderr, "CMDTRIGGER power frame=%u power=%s module=%d ready=%d readyIn=%d requirements=%d allowed=%d accepted=%d\n", ctx.frame,
		ctx.argument, module != nullptr, module && module->isReady(),
		module ? static_cast<Int>(module->getReadyFrame()) - static_cast<Int>(ctx.frame) : -1,
		module && module->meetsRequirementsFilter(), module && module->isRetailCastAllowed(), module && module->wasLastCastAccepted());
}
}
#endif

namespace RetailTestCommands
{
void registerRetailSpellbookCommandTriggerTestCommands()
{
#if !RTS_GENERALS
	registerAction("cmdtrigger-book-set", setBookCommandSet);
	registerAction("cmdtrigger-cast", castFromBook);
	registerAction("cmdtrigger-power", reportPower);
#endif
}
}
