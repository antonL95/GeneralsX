#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/MessageStream.h"
#include "Common/SpecialPower.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"

namespace
{
void castUnitButton(const RetailTestCommands::Context& ctx)
{
	Object* caster = ctx.requireObject(true);
	const CommandButton* button = TheRetailCommandCatalog->findCommandButton(ctx.argument);
	const SpecialPowerTemplate* power = button ? button->getSpecialPowerTemplate() : nullptr;
	if (!caster || !power)
		return;
	ctx.selectObject(caster);
	Int issued = 0;
	if (ctx.hasPosition)
	{
		TheInGameUI->setGUICommand(button);
		CommandTranslator translator;
		const Coord3D point = ctx.groundLocation();
		issued = translator.evaluateContextCommand(nullptr, &point, CommandTranslator::DO_COMMAND) ==
			GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION;
		TheInGameUI->setGUICommand(nullptr);
	}
	else
	{
		GameMessage* message = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER);
		message->appendIntegerArgument(power->getID());
		message->appendIntegerArgument(button->getOptions());
		message->appendObjectIDArgument(INVALID_ID);
		issued = 1;
	}
	std::fprintf(stderr, "UNITTRIGGER cast frame=%u button=%s issued=%d\n", ctx.frame, ctx.argument, issued);
}

void reportUnitPower(const RetailTestCommands::Context& ctx)
{
	const Object* caster = ctx.requireObject(true);
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(ctx.argument));
	const SpecialPowerModuleInterface* module = caster && power ? caster->getSpecialPowerModule(power) : nullptr;
	std::fprintf(stderr, "UNITTRIGGER power frame=%u power=%s module=%d ready=%d readyIn=%d\n", ctx.frame, ctx.argument,
		module != nullptr, module && module->isReady(),
		module ? static_cast<Int>(module->getReadyFrame()) - static_cast<Int>(ctx.frame) : -1);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailUnitCommandTriggerTestCommands()
{
#if !RTS_GENERALS
	registerAction("unittrigger-cast", castUnitButton);
	registerAction("unittrigger-power", reportUnitPower);
#endif
}
}
