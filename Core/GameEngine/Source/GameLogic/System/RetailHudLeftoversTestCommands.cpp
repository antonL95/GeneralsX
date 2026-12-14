#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Common/GameEngine.h"
#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameWindow.h"
#include "GameClient/InGameUI.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/View.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/Squad.h"

namespace
{
void rankHeroCommand(const RetailTestCommands::Context& ctx)
{
	Object* hero = ctx.requireObject();
	if (hero)
		hero->getExperienceTracker()->addRetailExperience(std::strtof(ctx.argument, nullptr), FALSE);
}

void setRankCommand(const RetailTestCommands::Context& ctx)
{
	Object* hero = ctx.requireObject();
	if (hero)
		hero->getExperienceTracker()->setMinRetailRank(std::atoi(ctx.argument));
}

void probeHudCommand(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	if (!object)
		return;

	GameWindow* window = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("ControlBar.wnd:CameoWindow"));
	const Image* portrait = window && !window->winIsHidden() ? window->winGetEnabledImage(0) : nullptr;
	const Drawable* drawable = object->getDrawable();
	const Coord3D& camera = TheTacticalView->getPosition();
	Int sideColumn = 0;
	for (Int slot = 0; TheControlBar && slot < MAX_COMMANDS_PER_SET; ++slot)
	{
		GameWindow* side = TheControlBar->getRetailSideWindow(slot);
		if (side && !side->winIsHidden())
			++sideColumn;
	}
	const CommandButton* pending = TheInGameUI->getGUICommand();
	std::fprintf(stderr, "TEST hud-state %u %s portrait=%s rank=%d selectable=%d hidden=%d selected=%d camera=%.2f,%.2f powers=%s column=%d pending=%s\n",
		ctx.frame, object->getTemplate()->getName().str(), portrait ? portrait->getName().str() : "none",
		object->getExperienceTracker()->getRank(), object->isSelectable(), drawable && drawable->isDrawableEffectivelyHidden(),
		drawable && drawable->isSelected(), camera.x, camera.y,
		TheControlBar ? TheControlBar->getRetailPowersState() : "none", sideColumn,
		pending ? pending->getName().str() : "none");
}

void probeBuilderCommand(const RetailTestCommands::Context& ctx)
{
	const Object* builder = ctx.requireObject();
	if (!builder)
		return;
	const Drawable* drawable = builder->getDrawable();
	std::fprintf(stderr, "TEST hud-builder %u selectable=%d masked=%d hidden=%d\n", ctx.frame,
		builder->isSelectable(), builder->testStatus(OBJECT_STATUS_MASKED), drawable && drawable->isDrawableEffectivelyHidden());
}

void probeCameraCommand(const RetailTestCommands::Context& ctx)
{
	const Coord3D& position = TheTacticalView->getPosition();
	std::fprintf(stderr, "TEST hud-camera %u %.2f %.2f %.3f %.3f\n",
		ctx.frame, position.x, position.y, TheTacticalView->getFXPitch(), TheTacticalView->getZoom());
}

void showNotificationCommand(const RetailTestCommands::Context& ctx)
{
	const Bool overrideIcon = std::strcmp(ctx.targetName, "-") != 0;
	ScriptAction *action = newInstance(ScriptAction)(overrideIcon ?
		ScriptAction::DISPLAY_NOTIFICATION_BOX_WITH_OBJECT_TYPE_IMAGE_OVERRIDE : ScriptAction::DISPLAY_NOTIFICATION_BOX);
	action->getParameter(0)->friend_setString(ctx.argument);
	action->getParameter(1)->friend_setString("GUI:Victory");
	action->getParameter(2)->friend_setInt(ctx.ordinal);
	if (overrideIcon)
		action->getParameter(3)->friend_setString(ctx.targetName);
	TheScriptActions->executeAction(action);
	deleteInstance(action);
}

void probeNotificationCommand(const RetailTestCommands::Context& ctx)
{
	GameWindow *window = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("ControlBar.wnd:Notification"));
	std::fprintf(stderr, "TEST hud-notification %u visible=%d\n", ctx.frame, window && !window->winIsHidden());
}

void sendClick(ICoord2D point, GameMessage::Type down)
{
	TheMouse->setPosition(point.x, point.y);
	for (GameMessage::Type type : {down, GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP})
	{
		GameMessage* event = TheMessageStream->appendMessage(type);
		event->appendPixelArgument(point);
		event->appendIntegerArgument(0);
		event->appendIntegerArgument(timeGetTime());
	}
}

void clickHudCommand(const RetailTestCommands::Context& ctx)
{
	const ICoord2D point{ static_cast<Int>(ctx.position.x), static_cast<Int>(ctx.position.y) };
	sendClick(point, std::strcmp(ctx.argument, "double") == 0 ? GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK :
		GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN);
}

void clientClickCommand(const RetailTestCommands::Context& ctx)
{
	const ICoord2D point{ static_cast<Int>(ctx.position.x), static_cast<Int>(ctx.position.y) };
	RetailTestCommands::watchClientFrames([point, left = std::atoi(ctx.argument)]() mutable {
		if (left-- > 0)
			return true;
		sendClick(point, GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN);
		std::fprintf(stderr, "TEST client-click %d,%d\n", point.x, point.y);
		return false;
	});
}

void clientQuitCommand(const RetailTestCommands::Context& ctx)
{
	RetailTestCommands::watchClientFrames([left = std::atoi(ctx.argument)]() mutable {
		if (left-- > 0)
			return true;
		std::fprintf(stderr, "TEST client-quit\n");
		TheGameEngine->setQuitting(TRUE);
		return false;
	});
}

void keyCommand(const RetailTestCommands::Context& ctx)
{
	const Bool assign = std::strcmp(ctx.argument, "assign") == 0;
	const Int modifiers = assign ? KEY_STATE_LCONTROL : 0;
	const auto send = [](Int key, Int state)
	{
		const GameMessage::Type type = (state & KEY_STATE_DOWN) ? GameMessage::MSG_RAW_KEY_DOWN : GameMessage::MSG_RAW_KEY_UP;
		GameMessage* event = TheMessageStream->appendMessage(type);
		event->appendIntegerArgument(key);
		event->appendIntegerArgument(state);
	};
	if (assign)
		send(KEY_LCTRL, KEY_STATE_DOWN | modifiers);
	const Int key = std::strcmp(ctx.argument, "builder") == 0 ? KEY_B : KEY_1;
	send(key, KEY_STATE_DOWN | modifiers);
	send(key, KEY_STATE_UP | modifiers);
	if (assign)
		send(KEY_LCTRL, KEY_STATE_UP);
}

void groupStateCommand(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	Squad* group = player ? player->getHotkeySquad(1) : nullptr;
	std::fprintf(stderr, "TEST hud-group %u size=%zu\n", ctx.frame, group ? group->getLiveObjects().size() : 0);
}
}

namespace RetailTestCommands
{
void registerRetailHudLeftoversTestCommands()
{
	registerAction("hud-xp", rankHeroCommand);
	registerAction("hud-rank", setRankCommand);
	registerAction("hud-state", probeHudCommand);
	registerAction("hud-builder", probeBuilderCommand);
	registerAction("hud-camera", probeCameraCommand);
	registerAction("hud-note", showNotificationCommand);
	registerAction("hud-note-state", probeNotificationCommand);
	registerAction("hud-click", clickHudCommand);
	registerAction("client-click", clientClickCommand);
	registerAction("client-quit", clientQuitCommand);
	registerAction("hud-key", keyCommand);
	registerAction("hud-group-state", groupStateCommand);
}
}
