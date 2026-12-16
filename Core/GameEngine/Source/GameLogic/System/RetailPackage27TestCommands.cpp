#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <algorithm>
#include <cstdio>

#include "Common/BuildAssistant.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/MessageStream.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RetailGate.h"
#include "GameLogic/Module/RetailSiegeDocking.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

namespace
{
void settleAtDock(const RetailTestCommands::Context& ctx)
{
	Object* carrier = ctx.requireObject();
	auto* siege = SiegeAIUpdate::find(carrier);
	const auto* wall = SiegeDockingBehavior::find(ctx.target);
	if (!siege || !siege->isApproaching() || !wall)
		return;

	SiegeDockingBehavior::Socket sockets[10];
	const Int count = wall->getSockets(carrier, sockets);
	if (count <= 0)
		return;
	const Coord3D goal = siege->getDockPosition();
	const auto* socket = std::min_element(sockets, sockets + count, [&goal](const auto& a, const auto& b) {
		return (a.position - goal).lengthSqr() < (b.position - goal).lengthSqr();
	});

	siege->destroyPath();
	siege->setLocomotorGoalNone();
	siege->aiIdle(CMD_FROM_AI);
	carrier->setPosition(&goal);
	carrier->setOrientation(socket->facing);

	Int freeAlternatives = 0;
	for (Int slot = 0; slot < count; ++slot)
		if (sockets + slot != socket && wall->available(carrier, slot))
			++freeAlternatives;
	const auto* portal = DynamicPortalBehaviour::find(carrier);
	std::fprintf(stderr, "TEST dock settled frame=%u slot=%td sockets=%d alternatives=%d above=%d idle=%d\n",
		ctx.frame, socket - sockets, count, freeAlternatives, portal && portal->canDockOnWall(), siege->isIdle());
}

void reportSiegeState(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.requireObject();
	if (!object)
		return;
	const auto* power = TheSpecialPowerStore->findSpecialPowerTemplate(ctx.argument);
	const auto* module = power ? object->getSpecialPowerModule(power) : nullptr;
	const auto* contain = object->getContain();
	const Coord3D& point = *object->getPosition();
	const auto& conditions = object->getLogicModelConditions();
	const auto* siege = SiegeAIUpdate::find(object);
	const auto* ai = object->getAI();
	const Coord3D goal = siege ? siege->getDockPosition() : Coord3D{};
	if (siege && siege->isDocked())
	{
		const auto* portal = DynamicPortalBehaviour::find(object);
		Coord3D landing{};
		const Bool hasBone = portal && portal->getAboveWallPosition(landing);
		const Coord3D authored = landing;
		const Bool legal = siege->getReleasePosition(landing);
		std::fprintf(stderr, "TEST pkg27 landing frame=%u bone=%d raw=%.2f,%.2f,%.2f legal=%d pos=%.2f,%.2f,%.2f\n",
			ctx.frame, hasBone, authored.x, authored.y, authored.z, legal, landing.x, landing.y, landing.z);
	}
	std::fprintf(stderr, "TEST pkg27 frame=%u object=%s occupants=%d deployed=%d packing=%d unpacking=%d power=%d ready=%d layer=%d pos=%.2f,%.2f,%.2f facing=%.4f approaching=%d idle=%d moving=%d siege=%d cooldown=%d accepted=%d goal=%.2f,%.2f,%.2f deployedFlag=%d constructing=%d wall=%d\n",
		ctx.frame, object->getTemplate()->getName().str(), contain ? static_cast<Int>(contain->getContainCount()) : -1,
		conditions.test(MODELCONDITION_DEPLOYED), conditions.test(MODELCONDITION_PACKING), conditions.test(MODELCONDITION_UNPACKING),
		module != nullptr, module && module->isReady() && module->isRetailCastAllowed(),
		object->getLayer(), point.x, point.y, point.z, object->getOrientation(),
		siege && siege->isApproaching(), ai && ai->isIdle(), ai && ai->isMoving(), siege != nullptr,
		module && module->isReady(), module && module->wasLastCastAccepted(),
		goal.x, goal.y, goal.z, object->testStatus(OBJECT_STATUS_DEPLOYED),
		object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION), object->getLayer() == LAYER_WALL);
}

class ClickKeyboard final : public Keyboard
{
	Bool getCapsState() override { return FALSE; }
	void getKey(KeyboardIO* key) override { key->key = KEY_NONE; }
};

void issueOrder(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	if (!object || !ctx.target)
		return;
	const std::string_view action(ctx.action);
	if (action == "pkg27-enter")
	{
		auto* selection = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
		selection->appendBooleanArgument(TRUE);
		selection->appendObjectIDArgument(object->getID());
		auto* message = TheMessageStream->appendMessage(GameMessage::MSG_ENTER);
		message->appendObjectIDArgument(object->getID());
		message->appendObjectIDArgument(ctx.target->getID());
	}
	else if (action == "pkg27-select")
	{
		if (!TheInGameUI || !object->getDrawable())
			return;
		RetailTestCommands::keepSelection();
		TheInGameUI->deselectAllDrawables();
		TheInGameUI->selectDrawable(object->getDrawable());
		auto* selection = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
		selection->appendBooleanArgument(TRUE);
		selection->appendObjectIDArgument(object->getID());
	}
	else if (action == "pkg27-click")
	{
		if (!TheInGameUI || !TheGameClient || !ctx.target->getDrawable())
			return;
		RetailTestCommands::keepSelection();
		TheInGameUI->setGUICommand(nullptr);
		ClickKeyboard clickKeyboard;
		Keyboard* keyboard = std::exchange(TheKeyboard, TheKeyboard ? TheKeyboard : &clickKeyboard);
		const auto order = TheGameClient->evaluateContextCommand(ctx.target->getDrawable(),
			ctx.target->getPosition(), CommandTranslator::DO_COMMAND);
		TheKeyboard = keyboard;
		const std::string chosen = order == GameMessage::MSG_ENTER ? std::string("enter") :
			order == GameMessage::MSG_DO_MOVETO ? std::string("move") :
			order == GameMessage::MSG_DO_REPAIR ? std::string("repair") :
			std::to_string(static_cast<int>(order));
		std::fprintf(stderr, "TEST pkg27 click frame=%u object=%u order=%s\n", ctx.frame,
			static_cast<unsigned>(object->getID()), chosen.c_str());
	}
	else if (action == "pkg27-sell")
	{
		TheBuildAssistant->sellObject(ctx.target);
	}
	else if (action == "pkg27-script-horde" || action == "pkg27-script-man")
	{
		const SpecialPowerType type = action == "pkg27-script-horde" ? SPECIAL_SIEGEDEPLOY : SPECIAL_MAN_THE_WALLS;
		if (auto* power = object->findSpecialPowerModuleInterface(type))
			power->doSpecialPowerAtObject(ctx.target, COMMAND_FIRED_BY_SCRIPT);
	}
	else if (auto* ai = object->getAI())
	{
		const CommandSourceType source = action == "pkg27-ai-dock" ? CMD_FROM_AI : CMD_FROM_SCRIPT;
		ai->aiAttackObject(ctx.target, NO_MAX_SHOTS_LIMIT, source);
	}
}
}

namespace RetailTestCommands
{
void registerRetailPackage27TestCommands()
{
	registerAction("pkg27-state", reportSiegeState);
	registerAction("pkg27-dock-settle", settleAtDock);
	registerAction("pkg27-enter", issueOrder);
	registerAction("pkg27-ai-dock", issueOrder);
	registerAction("pkg27-select", issueOrder);
	registerAction("pkg27-click", issueOrder);
	registerAction("pkg27-sell", issueOrder);
	registerAction("pkg27-script-dock", issueOrder);
	registerAction("pkg27-script-horde", issueOrder);
	registerAction("pkg27-script-man", issueOrder);
}
}
