#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>

#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"

namespace
{
void logCheck(UnsignedInt frame)
{
	GameWindow *bar = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("ControlBar.wnd:ControlBarParent"));
	const Bool hidden = TheInGameUI->isScriptUiHidden();
	const Bool matches = TheGlobalData->m_headless || (bar && bar->winIsHidden() == hidden);
	std::fprintf(stderr, "TEST script-hide-ui frame=%u script=%d matches=%d letterbox=%d\n",
		frame, hidden, matches, TheDisplay->isLetterBoxed());
}

void check(const RetailTestCommands::Context &ctx)
{
	RetailTestCommands::deferAfterDrain([frame = ctx.frame]()
	{
		logCheck(frame);
	});
}

void toggle(const RetailTestCommands::Context &ctx)
{
	const auto type = ctx.action == "script-hide-ui" ? ScriptAction::HIDE_UI : ScriptAction::SHOW_UI;
	auto *action = newInstance(ScriptAction)(type);
	TheScriptEngine->friend_executeAction(action);
	deleteInstance(action);
	check(ctx);
}
}

namespace RetailTestCommands
{
void registerRetailScriptHideUiTestCommands()
{
	registerAction("script-hide-ui", toggle);
	registerAction("script-show-ui", toggle);
	registerAction("script-hide-ui-check", check);
}
}
