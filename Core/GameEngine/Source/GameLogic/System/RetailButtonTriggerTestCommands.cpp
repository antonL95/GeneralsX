#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <cstdlib>

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RotwkAbilityModules.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"

namespace
{
Int countMessages(GameMessage::Type type)
{
	Int count = 0;
	for (const GameMessage* msg = TheMessageStream->getFirstMessage(); msg; msg = msg->next())
		count += msg->getType() == type;
	return count;
}

Int findSlot(const CommandSet* set, const CommandButton* button)
{
	for (Int slot = 0; set && button && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
		if (set->getCommandButton(slot) == button)
			return slot;
	return -1;
}

void addPoints(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	if (!player)
		return;
	player->addSciencePurchasePoints(std::atoi(ctx.argument) - player->getSciencePurchasePoints());
	std::fprintf(stderr, "BUTTONTRIGGER points frame=%u points=%d\n", ctx.frame, player->getSciencePurchasePoints());
}

void buyFromStore(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	const CommandButton* button = TheControlBar->findCommandButton(AsciiString(ctx.argument));
	const Int slot = findSlot(player ? player->getRetailSpellStore() : nullptr, button);
	if (slot < 0 || button->getScienceVec().empty())
	{
		std::fprintf(stderr, "BUTTONTRIGGER buy frame=%u button=%s slot=-1\n", ctx.frame, ctx.argument);
		return;
	}
	const Int purchases = countMessages(GameMessage::MSG_PURCHASE_SCIENCE);
	const Int casts = countMessages(GameMessage::MSG_DO_SPECIAL_POWER);
	TheControlBar->issueRetailPurchase(button, button->getScienceVec().front());
	std::fprintf(stderr, "BUTTONTRIGGER buy frame=%u button=%s slot=%d purchases=%d casts=%d\n", ctx.frame, ctx.argument, slot,
		countMessages(GameMessage::MSG_PURCHASE_SCIENCE) - purchases, countMessages(GameMessage::MSG_DO_SPECIAL_POWER) - casts);
}

void reportBookPower(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(ctx.argument));
	const SpecialPowerModuleInterface* module = book && power ? book->getSpecialPowerModule(power) : nullptr;
	const auto* granting = module && static_cast<const SpecialPowerModule*>(module)->getModuleNameKey() == NAMEKEY("PlayerUpgradeSpecialPower")
		? static_cast<const PlayerUpgradeSpecialPower*>(module) : nullptr;
	Int granted = 0;
	for (const AsciiString& name : granting ? granting->getGrantedUpgradeNames() : std::vector<AsciiString>())
	{
		const UpgradeTemplate* upgrade = TheUpgradeCenter->findUpgrade(name);
		granted += upgrade && player->hasUpgradeComplete(upgrade);
	}
	std::fprintf(stderr, "BUTTONTRIGGER book frame=%u power=%s module=%d unlocked=%d accepted=%d granted=%d points=%d\n", ctx.frame,
		ctx.argument, granting != nullptr, power && power->isUnlockedFor(player),
		module && module->wasLastCastAccepted(), granted, player ? player->getSciencePurchasePoints() : -1);
}

void queueUpgradeButton(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject(true);
	const CommandButton* button = TheControlBar->findCommandButton(AsciiString(ctx.argument));
	const UpgradeTemplate* upgrade = button ? button->getUpgradeTemplate() : nullptr;
	const Int slot = source ? findSlot(TheControlBar->findCommandSet(source->getCommandSetString()), button) : -1;
	std::fprintf(stderr, "BUTTONTRIGGER upgrade frame=%u button=%s slot=%d triggers=%d\n", ctx.frame, ctx.argument, slot,
		button ? static_cast<Int>(button->getCommandTriggers().size()) : 0);
	if (slot < 0 || !upgrade)
		return;
	ctx.selectObject(source);
	GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_QUEUE_UPGRADE);
	msg->appendObjectIDArgument(source->getID());
	msg->appendIntegerArgument(upgrade->getUpgradeNameKey());
}

void reportObjectPower(const RetailTestCommands::Context& ctx)
{
	const Object* source = ctx.requireObject(true);
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(ctx.argument));
	const SpecialPowerModuleInterface* module = source && power ? source->getSpecialPowerModule(power) : nullptr;
	std::fprintf(stderr, "BUTTONTRIGGER power frame=%u power=%s module=%d ready=%d accepted=%d\n", ctx.frame, ctx.argument,
		module != nullptr, module && module->isReady(), module && module->wasLastCastAccepted());
}

void reportPlayerUpgrade(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	const UpgradeTemplate* upgrade = TheUpgradeCenter->findUpgrade(AsciiString(ctx.argument));
	std::fprintf(stderr, "BUTTONTRIGGER player-upgrade frame=%u upgrade=%s complete=%d\n", ctx.frame, ctx.argument,
		player && upgrade && player->hasUpgradeComplete(upgrade));
}
}
#endif

namespace RetailTestCommands
{
void registerRetailButtonTriggerTestCommands()
{
#if !RTS_GENERALS
	registerAction("buttontrigger-points", addPoints);
	registerAction("buttontrigger-buy", buyFromStore);
	registerAction("buttontrigger-book", reportBookPower);
	registerAction("buttontrigger-upgrade", queueUpgradeButton);
	registerAction("buttontrigger-power", reportObjectPower);
	registerAction("buttontrigger-player-upgrade", reportPlayerUpgrade);
#endif
}
}
