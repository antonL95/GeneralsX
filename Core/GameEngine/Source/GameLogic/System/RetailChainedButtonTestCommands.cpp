#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/ActionManager.h"
#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "Common/Player.h"
#include "GameLogic/Module/RetailTransportTeleportModules.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Object.h"

namespace
{
UnsignedInt chainRequestFrame(const Object* obj)
{
	UnsignedInt latest = 0;
	for (BehaviorModule** module = obj->getBehaviorModules(); *module; ++module)
	{
		const SpecialAbilityUpdate* ability = dynamic_cast<const SpecialAbilityUpdate*>(*module);
		if (ability && ability->getChainTargetRequestFrame() > latest)
			latest = ability->getChainTargetRequestFrame();
	}
	return latest;
}

void cmdChainProbe(const RetailTestCommands::Context& ctx)
{
	Object* obj = ctx.requireObject(true);
	if (!obj)
		return;
	const Player* owner = obj->getControllingPlayer();
	std::fprintf(stderr, "TEST chained-button-probe frame=%u template=%s pos=%.0f,%.0f request=%u human=%d",
		ctx.frame, obj->getTemplate()->getName().str(), obj->getPosition()->x, obj->getPosition()->y, chainRequestFrame(obj),
		owner && owner->getPlayerType() == PLAYER_HUMAN ? 1 : 0);
	for (BehaviorModule** module = obj->getBehaviorModules(); *module; ++module)
	{
		const SpecialAbilityUpdate* ability = dynamic_cast<const SpecialAbilityUpdate*>(*module);
		if (!ability)
			continue;
		const StoreObjectsSpecialPower* store = dynamic_cast<const StoreObjectsSpecialPower*>(ability);
		std::fprintf(stderr, " %s:active=%d", ability->getModuleTagNameKey() ? TheNameKeyGenerator->keyToName(ability->getModuleTagNameKey()).str() : "-", ability->isActive() ? 1 : 0);
		if (store)
			std::fprintf(stderr, ",stored=%u", static_cast<UnsignedInt>(store->getStoredObjects().size()));
	}
	std::fputc('\n', stderr);
}

const CommandButton* chainedButtonOf(const Object* obj)
{
	for (BehaviorModule** module = obj->getBehaviorModules(); *module; ++module)
	{
		const SpecialAbilityUpdate* ability = dynamic_cast<const SpecialAbilityUpdate*>(*module);
		if (const CommandButton* button = ability ? ability->findChainedButton() : nullptr)
			return button;
	}
	return nullptr;
}

void cmdChainTarget(const RetailTestCommands::Context& ctx)
{
	Object* caster = ctx.requireObject(true);
	if (!caster || !TheControlBar || !TheInGameUI)
		return;
	ctx.selectObject(caster);
	const std::string_view selection = ctx.argument;
	if (selection == "none")
		TheInGameUI->deselectAllDrawables();
	else if (selection != "-")
		if (Object* other = ctx.findTarget(selection, true))
			if (Drawable* draw = other->getDrawable())
				TheInGameUI->selectDrawable(draw);
	TheInGameUI->setGUICommand(nullptr);
	TheControlBar->startChainedTargeting();
	const CommandButton* pending = TheInGameUI->getGUICommand();
	std::fprintf(stderr, "TEST chained-button-target frame=%u template=%s request=%u gui=%s selected=%d\n",
		ctx.frame, caster->getTemplate()->getName().str(), chainRequestFrame(caster),
		pending ? pending->getName().str() : "-", TheInGameUI->getSelectCount());
}

void cmdChainClick(const RetailTestCommands::Context& ctx)
{
	Object* caster = ctx.requireObject(true);
	if (!caster || !TheInGameUI || !ctx.hasPosition)
		return;
	const CommandButton* pending = chainedButtonOf(caster);
	const SpecialPowerTemplate* power = pending ? pending->getSpecialPowerTemplate() : nullptr;
	if (!power)
	{
		std::fprintf(stderr, "TEST chained-button-click frame=%u template=%s accepted=0\n",
			ctx.frame, caster->getTemplate()->getName().str());
		return;
	}
	ctx.selectObject(caster);
	const Coord3D pos = ctx.groundLocation();
	const Bool canDo = TheActionManager->canDoSpecialPowerAtLocation(caster, &pos, CMD_FROM_PLAYER, power, nullptr, pending->getOptions());
	GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION);
	msg->appendIntegerArgument(power->getID());
	msg->appendLocationArgument(pos);
	msg->appendRealArgument(INVALID_ANGLE);
	msg->appendObjectIDArgument(INVALID_ID);
	msg->appendIntegerArgument(pending->getOptions());
	msg->appendObjectIDArgument(caster->getID());
	TheInGameUI->setGUICommand(nullptr);
	std::fprintf(stderr, "TEST chained-button-click frame=%u template=%s button=%s accepted=1 canDo=%d\n",
		ctx.frame, caster->getTemplate()->getName().str(), pending->getName().str(), canDo ? 1 : 0);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailChainedButtonTestCommands()
{
#if !RTS_GENERALS
	registerAction("chained-button-probe", cmdChainProbe);
	registerAction("chained-button-target", cmdChainTarget);
	registerAction("chained-button-click", cmdChainClick);
#endif
}
}
