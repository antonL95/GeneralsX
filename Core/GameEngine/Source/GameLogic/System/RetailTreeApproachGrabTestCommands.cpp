#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/MessageStream.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandButtonRules.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Drawable.h"
#include "GameClient/ControlBar.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/Module/AutoPickUpUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "../../../../GameEngineDevice/Include/W3DDevice/GameClient/Module/W3DModelDraw.h"

namespace
{
void probeTreeGrabApproach(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	if (!source)
		return;
	const Coord3D tree = ctx.groundLocation();
	const ContainModuleInterface* contain = source->getContain();
	const ContainedItemsList* items = contain ? contain->getContainedItemsList() : nullptr;
	const Object* held = items && !items->empty() ? items->front() : nullptr;
	Int trunk = -1;
	if (const Drawable* drawable = source->getDrawable())
		for (auto module = drawable->getDrawModules(); *module && trunk < 0; ++module)
		{
			const auto* model = dynamic_cast<const W3DModelDraw*>(*module);
			Bool hidden = FALSE;
			if (model && model->getSubObjectHidden("Trunk01", hidden))
				trunk = hidden ? 0 : 1;
		}
	Coord3D beside;
	const Bool besideToppled = TheTerrainLogic->findNearestHarvestTree(*source->getPosition(), 30.0f, {}, beside) &&
		TheTerrainLogic->isMapTreeToppled(beside);
	std::fprintf(stderr, "TEST tree-grab-approach frame=%u object=%s held_tree=%d weaponset=%d weaponstate=%d trunk_shown=%d standing=%d toppled=%d pos=%.1f,%.1f beside_toppled=%d\n",
		ctx.frame, source->getTemplate()->getName().str(),
		held && held->isKindOf(KINDOF_TREE) ? 1 : 0,
		source->testWeaponSetFlag(WEAPONSET_PASSENGER_TYPE_ONE) ? 1 : 0,
		source->getDrawable() && source->getDrawable()->getModelConditionFlags().test(MODELCONDITION_WEAPONSTATE_ONE) ? 1 : 0,
		trunk,
		TheTerrainLogic->isNearMapTree(tree, 1.0f) ? 1 : 0,
		TheTerrainLogic->isMapTreeToppled(tree) ? 1 : 0,
		source->getPosition()->x, source->getPosition()->y, besideToppled ? 1 : 0);
}

void orderTreeFind(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	const CommandButton* button = TheRetailCommandCatalog->findCommandButton(ctx.argument);
	if (!source || !button)
		return;
	ctx.selectObject(source);
	const CommandSet* set = TheRetailCommandCatalog->findCommandSet(source->getCommandSetString());
	Int sent = 0;
	for (Int slot = 0; set && !sent && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
		if (set->getCommandButton(slot) == button && AutoPickUpUpdate::canUseButton(source, button))
		{
			GameMessage* message = TheMessageStream->appendMessage(GameMessage::MSG_RETAIL_HORDE_COMMAND);
			message->appendObjectIDArgument(source->getID());
			message->appendIntegerArgument(slot);
			message->appendIntegerArgument(-1);
			sent = 1;
		}
	std::fprintf(stderr, "TEST tree-grab-approach-find frame=%u sent=%d\n", ctx.frame, sent);
}

void orderTreeGrab(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	const CommandButton* button = TheRetailCommandCatalog->findCommandButton(ctx.argument);
	if (!source || !button)
		return;
	Coord3D tree = ctx.groundLocation();
	ctx.selectObject(source);
	TheInGameUI->setGUICommand(button);
	CommandTranslator translator;
	const auto result = translator.evaluateContextCommand(nullptr, &tree, CommandTranslator::DO_COMMAND);
	std::fprintf(stderr, "TEST tree-grab-approach-order frame=%u sent=%d\n", ctx.frame,
		result == GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT ? 1 : 0);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailTreeApproachGrabTestCommands()
{
#if !RTS_GENERALS
	registerAction("tree-grab-approach-probe", probeTreeGrabApproach);
	registerAction("tree-grab-approach-order", orderTreeGrab);
	registerAction("tree-grab-approach-find", orderTreeFind);
#endif
}
}
