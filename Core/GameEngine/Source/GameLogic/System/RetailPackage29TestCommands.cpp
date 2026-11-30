#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include "Common/ActionManager.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/SpecialPower.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/CreateAHeroSystem.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/TerrainLogic.h"

#include <cstdio>

namespace
{
void handleStrafe(const RetailTestCommands::Context& ctx)
{
	if (ctx.action == "pkg29-strafe-state")
	{
		const Object* dragon = ctx.findObject(TRUE);
		const auto* ai = dragon ? dragon->getAI() : nullptr;
		std::fprintf(stderr, "TEST pkg29 strafe frame=%u alive=%d attacking=%d idle=%d x=%.1f y=%.1f\n",
			ctx.frame, dragon != nullptr, dragon && dragon->getLogicModelConditions().test(MODELCONDITION_ATTACKING),
			ai && ai->isIdle(), dragon ? dragon->getPosition()->x : 0.0f, dragon ? dragon->getPosition()->y : 0.0f);
		return;
	}

	Player* player = ctx.findPlayer();
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	const CommandButton* button = TheRetailCommandCatalog->findCommandButton("Command_SpellBookDragonStrike");
	if (!book || !button)
		return;
	const auto* power = book->getSpecialPowerModule(button->getSpecialPowerTemplate());
	if (ctx.action == "pkg29-strafe-restore")
	{
		std::fprintf(stderr, "TEST pkg29 strafe reload frame=%u ready=%d\n", ctx.frame, power && power->isReady());
		book->setCommandSetStringOverride(AsciiString::TheEmptyString);
		return;
	}
	book->setCommandSetStringOverride("Pkg29StrafeCommands");
	const Coord3D point = ctx.groundLocation();
	std::fprintf(stderr, "TEST pkg29 strafe cast frame=%u valid=%d ready=%d\n", ctx.frame,
		button->canCastRetailSpell(book, nullptr, &point), power && power->isReady());
	GameMessage* message = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPELLBOOK_SPECIAL_POWER);
	message->friend_setPlayerIndex(player->getPlayerIndex());
	message->appendIntegerArgument(0);
	message->appendLocationArgument(point);
	message->appendObjectIDArgument(INVALID_ID);
}

void handleDisguise(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject(TRUE);
	const auto* power = TheSpecialPowerStore->findSpecialPowerTemplate("SpecialAbilityDisguise");
	if (!source || !power)
		return;
	if (ctx.action == "pkg29-disguise-state")
	{
		const auto* update = source->findSpecialAbilityUpdate(SPECIAL_DISGUISE);
		const Drawable* draw = source->getDrawable();
		std::fprintf(stderr, "TEST pkg29 disguise frame=%u active=%d mounted=%d disguised=%d opacity=%.3f\n",
			ctx.frame, update && update->isActive(), source->testWeaponSetFlag(WEAPONSET_MOUNTED),
			source->getLogicModelConditions().test(MODELCONDITION_DISGUISED), draw ? draw->getEffectiveOpacity() : 1.0f);
	}
	else if (ctx.action == "pkg29-disguise-script")
	{
		const auto* button = TheRetailCommandCatalog->findCommandButton("Command_Disguise");
		if (button)
			source->doCommandButton(button, CMD_FROM_SCRIPT);
	}
	else if (ctx.action == "pkg29-disguise-ai")
	{
		const UnsignedInt options = COMMAND_OPTION_INTERNAL_AUTO;
		if (TheActionManager->canDoSpecialPower(source, power, CMD_FROM_AI, options))
			source->doSpecialPower(power, options);
	}
}

void handleDeflect(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject(TRUE);
	if (source && (ctx.action == "pkg29-deflect-shoot-marked" || ctx.action == "pkg29-deflect-shoot-unmarked"))
	{
		Object* target = ctx.findTarget(TRUE);
		const AsciiString name = ctx.action == "pkg29-deflect-shoot-marked" ? "Pkg29MarkedShot" : "Pkg29PlainShot";
		auto* weapon = const_cast<WeaponTemplate*>(TheWeaponStore->findWeaponTemplate(name));
		if (target && weapon)
		{
			weapon->postProcessLoad();
			TheWeaponStore->createAndFireTempWeapon(weapon, source, target);
		}
		return;
	}
	const auto* power = TheSpecialPowerStore->findSpecialPowerTemplate("SpecialAbilityDeflectProjectiles");
	if (!source || !power)
		return;
	const auto* module = source->getSpecialPowerModule(power);
	if (ctx.action == "pkg29-deflect-state")
	{
		std::fprintf(stderr, "TEST pkg29 deflect frame=%u module=%d active=%d hp=%.1f\n", ctx.frame,
			module != nullptr, source->getLogicModelConditions().test(MODELCONDITION_DEFLECT_SPECIAL_POWER),
			source->getBodyModule()->getHealth());
	}
	else if (ctx.action == "pkg29-deflect-script")
		source->doSpecialPower(power, COMMAND_FIRED_BY_SCRIPT, TRUE);
	else if (ctx.action == "pkg29-deflect-ai")
	{
		const UnsignedInt options = COMMAND_OPTION_INTERNAL_AUTO;
		if (TheActionManager->canDoSpecialPower(source, power, CMD_FROM_AI, options))
			source->doSpecialPower(power, options);
	}
}

void handleCreateAHeroSwap(const RetailTestCommands::Context& ctx)
{
	if (ctx.action == "pkg29-cah-profile")
	{
		Player* player = ctx.findPlayer();
		CreateAHeroRules::SelectionData profile;
		if (!player || !CreateAHeroSystem::buildDefaultSelection("Upgrade_CreateAHero_ClassWraith",
			"Upgrade_CreateAHero_SubClass_0", profile))
			return;
		profile.heroName = "Fixture Wraith";
		profile.powerButtons = {"Command_SpecialAbilityHarrowingStrike1",
			"Command_SpecialAbilityFrigidHands1", "Command_SpecialAbilityDreadPlagueLevel1"};
		const Bool valid = CreateAHeroSystem::setPlayerSelectionEncoded(player->getPlayerIndex(),
			CreateAHeroSystem::encodeSelectionCompact(profile), "Mordor");
		std::fprintf(stderr, "TEST cah profile frame=%u valid=%d\n", ctx.frame, valid);
		return;
	}
	if (ctx.action == "pkg29-cah-reset")
	{
		if (Player* player = ctx.findPlayer())
			CreateAHeroSystem::resetPlayer(player->getPlayerIndex());
		return;
	}
	Object* source = ctx.requireObject(TRUE);
	if (!source)
		return;
	auto* tracker = source->getExperienceTracker();
	if (ctx.action == "pkg29-cah-prepare")
	{
		tracker->setMinRetailRank(7, FALSE);
		tracker->advanceRetailLevel(tracker->getRetailExperience() + 0.5f, FALSE);
		RetailTestCommands::keepSelection();
		ctx.selectObject(source);
	}

	const CommandSet* set = TheRetailCommandCatalog->findCommandSet(source->getCommandSetString());
	const CommandButton* button = nullptr;
	for (Int slot = 0; set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
	{
		const CommandButton* candidate = set->getCommandButton(slot);
		if (candidate && candidate->getName() == "Command_SpecialAbilityDreadPlagueLevel1")
		{
			button = candidate;
			break;
		}
	}
	const SpecialPowerTemplate* power = button ? button->getSpecialPowerTemplate() : nullptr;
	const SpecialPowerModuleInterface* module = power ? source->getSpecialPowerModule(power) : nullptr;
	if (ctx.action == "pkg29-cah-cast")
	{
		if (!module || !module->isReady())
			return;
		const Coord3D position = ctx.groundLocation();
		const Bool valid = TheActionManager->canDoSpecialPowerAtLocation(source, &position, CMD_FROM_PLAYER,
			power, nullptr, button->getOptions());
		std::fprintf(stderr, "TEST cah cast frame=%u valid=%d disabled=%d\n", ctx.frame, valid, source->isDisabled());
		if (!valid)
		{
			Region3D map;
			TheTerrainLogic->getExtent(&map);
			std::fprintf(stderr, "TEST cah targeting x=%.0f y=%.0f onMap=%d water=%d\n",
				position.x, position.y, map.containsWithin(position.asCoord2D()),
				TheTerrainLogic->isUnderwater(position.x, position.y));
			return;
		}
		ctx.selectObject(source);
		GameMessage* message = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION);
		message->appendIntegerArgument(power->getID());
		message->appendLocationArgument(position);
		message->appendRealArgument(INVALID_ANGLE);
		message->appendObjectIDArgument(INVALID_ID);
		message->appendIntegerArgument(button->getOptions());
		message->appendObjectIDArgument(source->getID());
		return;
	}
	const auto* profile = CreateAHeroSystem::getPlayerSelection(source->getControllingPlayer()->getPlayerIndex());
	AsciiString expectedSet(CreateAHeroSystem::COMMAND_SET_PREFIX.data());
	if (profile)
		expectedSet.concat(CreateAHeroSystem::encodeSelectionCompact(*profile));
	UnicodeString expectedName;
	expectedName.translate("Fixture Wraith");
	const Bool appearance = source->getDisplayName() == expectedName && source->getCreateAHeroColors();
	std::fprintf(stderr, "TEST cah state frame=%u template=%s profile=%d appearance=%d button=%d rank=%d xp=%.1f ready=%d selected=%d\n",
		ctx.frame, source->getTemplate()->getName().str(), source->getCommandSetString() == expectedSet,
		appearance, button != nullptr, tracker->getRank(), tracker->getRetailExperience(),
		module && module->isReady(), source->getDrawable() && source->getDrawable()->isSelected());
}

void handleLocationAbility(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	if (!source)
		return;
	if (ctx.action == "pkg29-arrow-click")
	{
		const MouseIO* mouse = TheMouse->getMouseStatus();
		for (const auto type : {GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN, GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP})
		{
			GameMessage* message = TheMessageStream->appendMessage(type);
			message->appendPixelArgument(mouse->pos);
			message->appendIntegerArgument(0);
			message->appendIntegerArgument(mouse->time);
		}
		return;
	}
	if (ctx.action == "pkg29-arrow-health")
	{
		std::fprintf(stderr, "TEST pkg29 arrow health frame=%u owner=%.*s hp=%.3f\n", ctx.frame,
			static_cast<Int>(ctx.playerName.size()), ctx.playerName.data(), source->getBodyModule()->getHealth());
		return;
	}
	if (ctx.action == "pkg29-arrow-bow")
	{
		source->setWeaponSetFlag(WEAPONSET_TOGGLE_1);
		return;
	}
	const CommandButton* button = TheRetailCommandCatalog->findCommandButton(ctx.argument);
	const SpecialPowerTemplate* power = button ? button->getSpecialPowerTemplate() : nullptr;
	if (!power)
		return;
	const Bool poultry = ctx.action.starts_with("pkg29-poultry-");
	const Coord3D position = ctx.hasPosition ? ctx.groundLocation() : *source->getPosition();
	if (ctx.action.ends_with("-probe"))
	{
		RetailTestCommands::keepSelection();
		ctx.selectObject(source);
		TheInGameUI->setGUICommand(button);
		const Bool valid = TheInGameUI->canSelectedObjectsDoSpecialPower(button, nullptr, &position,
			InGameUI::SELECTION_ANY, button->getOptions(), source);
		std::fprintf(stderr, "TEST pkg29 %s cursor frame=%u armed=%d valid=%d cursor=%s\n",
			poultry ? "poultry" : "arrow", ctx.frame, TheInGameUI->getGUICommand() == button, valid,
			(valid ? button->getCursorName() : button->getInvalidCursorName()).str());
	}
	else if (ctx.action.ends_with("-cast"))
	{
		ctx.selectObject(source);
		GameMessage* message = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION);
		message->appendIntegerArgument(power->getID());
		message->appendLocationArgument(position);
		message->appendRealArgument(INVALID_ANGLE);
		message->appendObjectIDArgument(INVALID_ID);
		message->appendIntegerArgument(button->getOptions());
		message->appendObjectIDArgument(source->getID());
	}
	else if (ctx.action.ends_with("-script"))
	{
		source->doCommandButtonAtPosition(button, &position, CMD_FROM_SCRIPT);
	}
	else if (ctx.action == "pkg29-poultry-ai")
	{
		const UnsignedInt options = button->getOptions() | COMMAND_OPTION_INTERNAL_AUTO;
		if (TheActionManager->canDoSpecialPowerAtLocation(source, &position, CMD_FROM_AI, power, nullptr, options))
			source->doSpecialPowerAtLocation(power, &position, INVALID_ANGLE, options);
	}
	else if (ctx.action.ends_with("-state"))
	{
		const SpecialPowerModuleInterface* module = source->getSpecialPowerModule(power);
		const Bool casting = source->getLogicModelConditions().test(MODELCONDITION_PREPARING);
		if (poultry)
		{
			Bool active = FALSE;
			for (BehaviorModule** behavior = source->getBehaviorModules(); *behavior; ++behavior)
			{
				const auto* update = (*behavior)->getSpecialPowerUpdateInterface();
				active = active || (update && update->isActive());
			}
			std::fprintf(stderr, "TEST pkg29 poultry frame=%u ready=%d accepted=%d active=%d\n",
				ctx.frame, module && module->isReady(), module && module->wasLastCastAccepted(), active);
		}
		else
			std::fprintf(stderr, "TEST pkg29 arrow frame=%u ready=%d accepted=%d firing=%d paralyzed=%d\n",
				ctx.frame, module && module->isReady(), module && module->wasLastCastAccepted(), casting,
				source->isDisabledByType(DISABLED_PARALYZED));
	}
}

void handlePoultry(const RetailTestCommands::Context& ctx)
{
	if (ctx.action != "pkg29-poultry-count")
	{
		handleLocationAbility(ctx);
		return;
	}
	Int living = 0;
	for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (object->isEffectivelyDead() || object->isDestroyed())
			continue;
		const std::string_view name = object->getTemplate()->getName().str();
		if (name != ctx.argument && (std::string_view(ctx.argument) != "animals" || !name.ends_with("_Replacement")))
			continue;
		const Player* player = object->getControllingPlayer();
		if (ctx.playerName != "*" && player != ctx.findPlayer())
			continue;
		++living;
		std::fprintf(stderr, "TEST pkg29 poultry object frame=%u name=%s neutral=%d x=%.1f y=%.1f angle=%.3f hp=%.1f/%.1f xp=%.1f upgrades=%d\n",
			ctx.frame, name.data(), player == ThePlayerList->getNeutralPlayer(),
			object->getPosition()->x, object->getPosition()->y, object->getOrientation(), object->getBodyModule()->getHealth(),
			object->getBodyModule()->getMaxHealth(), object->getExperienceTracker()->getRetailExperience(),
			object->getObjectCompletedUpgradeMask().any());
	}
	std::fprintf(stderr, "TEST pkg29 poultry count frame=%u object=%s player=%.*s living=%d\n",
		ctx.frame, ctx.argument, static_cast<Int>(ctx.playerName.size()), ctx.playerName.data(), living);
}

void handleSwoop(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject(TRUE);
	const auto* power = TheSpecialPowerStore->findSpecialPowerTemplate("SpecialAbilityLevelAttack");
	if (!source || !power)
		return;
	const auto* starter = source->getSpecialPowerModule(power);
	Object* target = ctx.findTarget();
	const UnsignedInt options = COMMAND_OPTION_INTERNAL_AUTO;
	if (ctx.action == "pkg29-swoop-object")
	{
		const Bool allowed = target && TheActionManager->canDoSpecialPowerAtObject(source, target, CMD_FROM_AI, power, options);
		if (allowed)
			source->doSpecialPowerAtObject(power, target, options);
		std::fprintf(stderr, "TEST pkg29 swoop object frame=%u valid=%d accepted=%d\n",
			ctx.frame, allowed, allowed && starter && starter->wasLastCastAccepted());
	}
	else if (ctx.action == "pkg29-swoop-location")
	{
		const Coord3D point = ctx.groundLocation();
		const Bool allowed = TheActionManager->canDoSpecialPowerAtLocation(source, &point, CMD_FROM_AI, power, nullptr, options);
		if (allowed)
			source->doSpecialPowerAtLocation(power, &point, INVALID_ANGLE, options);
		std::fprintf(stderr, "TEST pkg29 swoop location frame=%u valid=%d accepted=%d\n",
			ctx.frame, allowed, allowed && starter && starter->wasLastCastAccepted());
	}
	else if (ctx.action == "pkg29-swoop-script" && target)
	{
		source->doSpecialPowerAtObject(power, target, COMMAND_FIRED_BY_SCRIPT, TRUE);
		std::fprintf(stderr, "TEST pkg29 swoop script frame=%u accepted=%d\n",
			ctx.frame, starter && starter->wasLastCastAccepted());
	}
	else if (ctx.action == "pkg29-swoop-state")
	{
		const auto* update = source->findSpecialAbilityUpdate(SPECIAL_LEVEL_ATTACK);
		const auto* ai = source->getAI();
		const Object* victim = ai ? ai->getCurrentVictim() : nullptr;
		std::fprintf(stderr, "TEST pkg29 swoop state frame=%u active=%d attacking=%d victim=%d hp=%.1f\n",
			ctx.frame, update && update->isActive(), ai && ai->isAttacking(), target && victim == target,
			target ? target->getBodyModule()->getHealth() : 0.0f);
	}
}

void handlePackage29(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	if (!source)
		return;

	const CommandButton* button = TheRetailCommandCatalog->findCommandButton("Command_Repair");
	const SpecialPowerTemplate* power = button ? button->getSpecialPowerTemplate() : nullptr;
	if (!power)
		return;

	Object* target = ctx.findTarget(ctx.argument, TRUE);
	const SpecialPowerModuleInterface* module = source->getSpecialPowerModule(power);
	if (ctx.action == "pkg29-state")
	{
		AIUpdateInterface* ai = source->getAI();
		DozerAIInterface* dozer = ai ? ai->getDozerAIInterface() : nullptr;
		const BodyModuleInterface* body = target ? target->getBodyModule() : nullptr;
		const Bool repair = dozer && dozer->isTaskPending(DOZER_TASK_REPAIR);
		std::fprintf(stderr, "TEST pkg29 repair frame=%u module=%d ready=%d accepted=%d task=%d repairing=%d health=%.3f\n",
			ctx.frame, module != nullptr, module && module->isReady(), module && module->wasLastCastAccepted(),
			repair, target && target->getSoleHealingBenefactor() == source->getID(), body ? body->getHealth() : 0.0f);
		return;
	}
	if (!target)
		return;

	if (ctx.action == "pkg29-probe")
	{
		ctx.selectObject(source);
		const Bool valid = TheInGameUI->canSelectedObjectsDoSpecialPower(button, target, target->getPosition(),
			InGameUI::SELECTION_ANY, button->getOptions(), source);
		std::fprintf(stderr, "TEST pkg29 cursor frame=%u valid=%d cursor=%s generic=%d\n", ctx.frame, valid,
			(valid ? button->getCursorName() : button->getInvalidCursorName()).str(),
			TheActionManager->canRepairObject(source, target, CMD_FROM_PLAYER));
	}
	else if (ctx.action == "pkg29-cast")
	{
		std::fprintf(stderr, "TEST pkg29 cast frame=%u armed=%d\n", ctx.frame, TheInGameUI->getGUICommand() == button);
		ctx.selectObject(source);
		GameMessage* message = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT);
		message->appendIntegerArgument(power->getID());
		message->appendObjectIDArgument(target->getID());
		message->appendIntegerArgument(button->getOptions());
		message->appendObjectIDArgument(source->getID());
	}
	else if (ctx.action == "pkg29-script")
	{
		source->doCommandButtonAtObject(button, target, CMD_FROM_SCRIPT);
	}
	else if (ctx.action == "pkg29-ai")
	{
		const UnsignedInt options = button->getOptions() | COMMAND_OPTION_INTERNAL_AUTO;
		if (TheActionManager->canDoSpecialPowerAtObject(source, target, CMD_FROM_AI, power, options))
			source->doSpecialPowerAtObject(power, target, options);
	}
}
}
#endif

namespace RetailTestCommands
{
void registerRetailPackage29TestCommands()
{
#if RTS_ZEROHOUR
	registerPrefix("pkg29-", handlePackage29);
	registerPrefix("pkg29-arrow-", handleLocationAbility);
	registerPrefix("pkg29-poultry-", handlePoultry);
	registerPrefix("pkg29-swoop-", handleSwoop);
	registerPrefix("pkg29-deflect-", handleDeflect);
	registerPrefix("pkg29-disguise-", handleDisguise);
	registerPrefix("pkg29-strafe-", handleStrafe);
	registerPrefix("pkg29-cah-", handleCreateAHeroSwap);
#endif
}
}
