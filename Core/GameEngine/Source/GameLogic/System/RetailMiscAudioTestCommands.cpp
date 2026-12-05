#include "PreRTS.h"

#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/MiscAudio.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameClient/RetailMatchScreens.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameNetwork/ConnectionManager.h"

#include <cstdio>
#include <string_view>
#include <utility>

namespace
{
void traceMiscAudioFields()
{
	const MiscAudio* misc = TheAudio ? TheAudio->getMiscAudio() : nullptr;
	if (!misc)
		return;
	const struct
	{
		const char* field;
		const AudioEventRTS* event;
	} fields[] = {
		{"RallyPointSet", &misc->m_rallyPointSet},
		{"UnableToSetRallyPoint", &misc->m_unableToSetRallyPoint},
		{"BuildingPlacementSound", &misc->m_buildingPlacementSound},
		{"BadBuildingPlacementSound", &misc->m_badBuildingPlacementSound},
		{"WallPlacementSound", &misc->m_wallPlacementSound},
		{"EnabledHotKeyPressed", &misc->m_enabledHotKeyPressed},
		{"DisabledHotKeyPressed", &misc->m_disabledHotKeyPressed},
		{"DisabledButtonClicked", &misc->m_disabledButtonClicked},
		{"ComboBoxClick", &misc->m_comboBoxClick},
		{"BeaconPlacementFailed", &misc->m_beaconPlacementFailed},
		{"TargetObjectWithSpecialPowerSound", &misc->m_targetObjectWithSpecialPowerSound},
		{"ScoreScreenMusic", &misc->m_scoreScreenMusic},
	};
	for (const auto& entry : fields)
		std::fprintf(stderr, "AUDIO MISC field=%s event=%s\n", entry.field, entry.event->getEventName().str());
}

void construct(const RetailTestCommands::Context& ctx, GameMessage::Type type)
{
	Object* builder = ctx.requireObject(true);
	const ThingTemplate* building = TheThingFactory->findTemplate(ctx.argument, FALSE);
	if (!builder || !building || !TheMessageStream || !ctx.hasPosition)
		return;
	GameMessage* selection = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
	selection->appendBooleanArgument(TRUE);
	selection->appendObjectIDArgument(builder->getID());
	const Coord3D start = ctx.groundLocation();
	GameMessage* order = TheMessageStream->appendMessage(type);
	order->appendIntegerArgument(building->getTemplateID());
	order->appendLocationArgument(start);
	order->appendRealArgument(0.0f);
	if (type == GameMessage::MSG_DOZER_CONSTRUCT_LINE)
	{
		Coord3D end = start;
		end.x += building->getTemplateGeometryInfo().getMajorRadius() * 4.0f;
		order->appendLocationArgument(end);
	}
}

class IdleKeyboard final : public Keyboard
{
	Bool getCapsState() override { return FALSE; }
	void getKey(KeyboardIO* key) override { key->key = KEY_NONE; }
};

Object* nearestEnemy(const Object& source)
{
	Object* best = nullptr;
	Real bestDistance = 0.0f;
	for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (object->isEffectivelyDead() || !object->getDrawable() || source.getRelationship(object) != ENEMIES)
			continue;
		const Real dx = object->getPosition()->x - source.getPosition()->x;
		const Real dy = object->getPosition()->y - source.getPosition()->y;
		const Real distance = dx * dx + dy * dy;
		if (!best || distance < bestDistance)
		{
			best = object;
			bestDistance = distance;
		}
	}
	return best;
}

void targetWithSpecialPower(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject(true);
	const CommandButton* button = TheControlBar ? TheControlBar->findCommandButton(ctx.argument) : nullptr;
	Object* target = source ? nearestEnemy(*source) : nullptr;
	GameMessage::Type result = GameMessage::MSG_INVALID;
	if (source && source->getDrawable() && button && target)
	{
		TheInGameUI->deselectAllDrawables();
		ctx.selectObject(source);
		TheInGameUI->setGUICommand(button);
		IdleKeyboard idleKeyboard;
		Keyboard* keyboard = std::exchange(TheKeyboard, TheKeyboard ? TheKeyboard : &idleKeyboard);
		CommandTranslator translator;
		result = translator.evaluateContextCommand(target->getDrawable(), target->getPosition(), CommandTranslator::DO_COMMAND);
		TheKeyboard = keyboard;
		TheInGameUI->setGUICommand(nullptr);
	}
	std::fprintf(stderr, "AUDIO MISC frame=%u target-power sent=%d\n", ctx.frame,
		result == GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT);
}

void constructWithoutMoney(const RetailTestCommands::Context& ctx)
{
	Object* builder = ctx.requireObject(true);
	if (!builder)
		return;
	Money* money = builder->getControllingPlayer()->getMoney();
	money->withdraw(money->countMoney(), FALSE);
	std::fprintf(stderr, "AUDIO MISC frame=%u broke money=%u\n", ctx.frame, money->countMoney());
	construct(ctx, GameMessage::MSG_DOZER_CONSTRUCT);
}

void traceBuildReplacement(const RetailTestCommands::Context& ctx, Bool setBudget)
{
	const Object* builder = ctx.requireObject(true);
	const ThingTemplate* type = TheThingFactory->findTemplate(ctx.argument, FALSE);
	if (!builder || !type)
		return;
	Player* owner = builder->getControllingPlayer();
	Money* money = owner->getMoney();
	if (setBudget)
	{
		money->withdraw(money->countMoney(), FALSE);
		money->deposit(type->calcCostToBuild(owner), FALSE, FALSE);
		return;
	}
	Int oldSites = 0;
	Int newSites = 0;
	for (const Object* site = TheGameLogic->getFirstObject(); site; site = site->getNextObject())
	{
		if (site->isEffectivelyDead() || site->getTemplate() != type || site->getProducerID() != builder->getID())
			continue;
		if (site->getPosition()->x == ctx.position.x && site->getPosition()->y == ctx.position.y)
			++newSites;
		else
			++oldSites;
	}
	std::fprintf(stderr, "BUILD REPLACE frame=%u money=%u old=%d new=%d\n",
		ctx.frame, money->countMoney(), oldSites, newSites);
}

void clickDisabledButton(const RetailTestCommands::Context& ctx)
{
	if (!TheWindowManager)
		return;
	GameWindow* parent = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED, 0, 0, 64, 64, nullptr);
	if (!parent)
		return;
	GameWindow* child = TheWindowManager->winCreate(parent, 0, 8, 8, 16, 16, nullptr);
	const GameWindow* hit = child ? parent->winPointInChild(12, 12, FALSE, TRUE) : nullptr;
	std::fprintf(stderr, "AUDIO MISC frame=%u disabled-click hit-parent=%d\n", ctx.frame, hit == parent);
	TheWindowManager->winDestroy(parent);
}

void testShellMusic(const RetailTestCommands::Context& ctx)
{
	if (!TheAudio || !TheWindowManager)
		return;
	WindowLayout* layout = newInstance(WindowLayout);
	const Bool shown = createRetailReturnMenu(*layout);
	std::fprintf(stderr, "AUDIO MISC frame=%u shell shown=%d\n", ctx.frame, shown);
	if (!shown)
	{
		deleteInstance(layout);
		return;
	}
	auto& misc = *TheAudio->friend_getMiscAudio();
	const AudioEventRTS low = misc.m_lowLODShellMusic;
	const AudioEventRTS high = misc.m_highLODShellMusic;
	misc.m_lowLODShellMusic.setEventName("ShellLowLOD01");
	misc.m_highLODShellMusic.setEventName("ShellLowLODNew2");
	const Bool shellMapOn = std::exchange(TheWritableGlobalData->m_shellMapOn, std::string_view(ctx.argument) == "high");
	layout->runInit();
	layout->runUpdate();
	GameWindow* window = layout->getFirstWindow();
	TheWindowManager->winSendInputMsg(window, GWM_CHAR, KEY_DOWN, KEY_STATE_UP);
	TheWindowManager->winSendInputMsg(window, GWM_CHAR, KEY_ENTER, KEY_STATE_UP);
	TheWindowManager->winSendInputMsg(window, GWM_CHAR, KEY_ESC, KEY_STATE_DOWN);
	layout->runUpdate();
	layout->runUpdate();
	layout->destroyWindows();
	deleteInstance(layout);
	TheWritableGlobalData->m_shellMapOn = shellMapOn;
	misc.m_lowLODShellMusic = low;
	misc.m_highLODShellMusic = high;
}

void handleMiscAudio(const RetailTestCommands::Context& ctx)
{
	const std::string_view cmd = ctx.action.substr(std::string_view("audio-misc-").size());
	if (cmd == "fields")
		traceMiscAudioFields();
	else if (cmd == "build")
		construct(ctx, GameMessage::MSG_DOZER_CONSTRUCT);
	else if (cmd == "wall")
		construct(ctx, GameMessage::MSG_DOZER_CONSTRUCT_LINE);
	else if (cmd == "rally")
	{
		Object* building = ctx.requireObject(true);
		if (!building || !TheMessageStream || !ctx.hasPosition)
			return;
		GameMessage* rally = TheMessageStream->appendMessage(GameMessage::MSG_SET_RALLY_POINT);
		rally->appendObjectIDArgument(building->getID());
		rally->appendLocationArgument(ctx.groundLocation());
	}
	else if (cmd == "disabled-click")
		clickDisabledButton(ctx);
	else if (cmd == "target")
		targetWithSpecialPower(ctx);
	else if (cmd == "broke")
		constructWithoutMoney(ctx);
	else if (cmd == "build-budget" || cmd == "build-state")
		traceBuildReplacement(ctx, cmd == "build-budget");
	else if (cmd == "score")
	{
		RetailMatchResults results = collectRetailMatchResults(FALSE);
		results.returnToSkirmishLobby = TRUE;
		std::fprintf(stderr, "AUDIO MISC frame=%u score-screen shown=%d\n", ctx.frame,
			showRetailMatchResults(std::move(results)));
	}
	else if (cmd == "lobby" && TheWindowManager)
	{
		TheWritableGlobalData->m_initialFile.clear();
		std::fprintf(stderr, "AUDIO MISC frame=%u score-screen continue=%d\n", ctx.frame,
			TheWindowManager->winSendInputMsg(TheWindowManager->winGetWindowList(), GWM_CHAR, KEY_ENTER, KEY_STATE_UP) == MSG_HANDLED);
	}
	else if (cmd == "chat")
		ConnectionManager::playIncomingChatNotification();
	else if (cmd == "shell")
		testShellMusic(ctx);
	else if (cmd == "transition-start" && TheTransitionHandler)
		TheTransitionHandler->setGroup(ctx.argument, TRUE);
	else if (cmd == "transition-stop" && TheTransitionHandler)
		TheTransitionHandler->remove(ctx.argument, TRUE);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailMiscAudioTestCommands()
{
#if !RTS_GENERALS
	registerPrefix("audio-misc-", handleMiscAudio);
#endif
}
}
