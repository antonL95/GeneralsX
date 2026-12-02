#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>
#include <cstring>

#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/GameLogic.h"

namespace
{
void setOverride(const RetailTestCommands::Context &ctx)
{
	const ThingTemplate *templ = TheThingFactory->findTemplate(ctx.targetName, FALSE);
	const Int slot = ctx.ordinal - 1;
	const Bool remove = std::strcmp(ctx.argument, "-") == 0;
	const CommandButton *button = remove ? nullptr : TheControlBar->findCommandButton(ctx.argument);
	const Bool valid = templ && slot >= 0 && slot < MAX_COMMANDS_PER_SET && (remove || button);
	if (valid)
		TheGameLogic->setControlBarOverride(templ->friend_getCommandSetString(), slot, button);
	ConstCommandButtonPtr found = nullptr;
	const Bool stored = valid && TheGameLogic->findControlBarOverride(templ->friend_getCommandSetString(), slot, found);
	std::fprintf(stderr, "TEST controlbar-override frame=%u type=%s slot=%d set=%d stored=%d button=%s\n",
		ctx.frame, ctx.targetName, ctx.ordinal, valid, stored, found ? found->getName().str() : "-");
}
}
#endif

namespace RetailTestCommands
{
void registerRetailControlBarOverrideTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("controlbar-override", setOverride);
#endif
}
}
