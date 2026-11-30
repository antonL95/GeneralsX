#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Mouse.h"

#include <cstdio>
#include <cstring>

namespace
{
GameWindow *findHudButton(const char *name)
{
	constexpr const char *formats[] = {"ControlBar.wnd:RingButton%d", "ControlBar.wnd:TrayButton%d",
		"ControlBar.wnd:SideButton%02d", "ControlBar.wnd:RadialButton%02d"};
	for (const char *format : formats)
	{
		for (Int index = 1; index <= MAX_COMMANDS_PER_SET; ++index)
		{
			AsciiString windowName;
			windowName.format(format, index);
			GameWindow *window = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(windowName));
			if (!window || window->winIsHidden())
				continue;
			const auto *command = static_cast<const CommandButton *>(GadgetButtonGetData(window));
			if (!command)
				continue;
			const ThingTemplate *hero = TheControlBar->getRetailHero(window);
			if (std::strcmp(command->getName().str(), name) == 0 || (hero && std::strcmp(hero->getName().str(), name) == 0))
				return window;
		}
	}
	return nullptr;
}

void pressHudButton(const RetailTestCommands::Context &ctx)
{
	GameWindow *window = findHudButton(ctx.targetName);
	const Bool enabled = window && BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED) && window->winGetOwner();
	std::fprintf(stderr, "TEST ui-press %u %s found=%d enabled=%d\n", ctx.frame, ctx.targetName, window ? 1 : 0, enabled ? 1 : 0);
	if (!enabled)
		return;
	RetailTestCommands::keepSelection();
	TheWindowManager->winSendSystemMsg(window->winGetOwner(), GBM_SELECTED, (WindowMsgData)window, window->winGetWindowId());
}

void dumpHudTooltip(const RetailTestCommands::Context &ctx)
{
	GameWindow *window = findHudButton(ctx.targetName);
	std::fprintf(stderr, "TEST ui-tooltip %u %s found=%d\n", ctx.frame, ctx.targetName, window ? 1 : 0);
	if (!window)
		return;
	TheControlBar->showRetailCommandTooltip(window);
	TheMouse->dumpTooltip(ctx.frame);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailTooltipTestCommands()
{
#if !RTS_GENERALS
	registerAction("ui-press", pressHudButton);
	registerAction("ui-tooltip", dumpHudTooltip);
#endif
}
}
