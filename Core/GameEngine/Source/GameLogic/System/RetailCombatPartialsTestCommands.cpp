#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"

namespace
{
void castFromBook(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	const CommandButton* button = TheControlBar ? TheControlBar->findCommandButton(ctx.argument) : nullptr;
	if (!book || !button)
	{
		std::fprintf(stderr, "COMBATPARTIALS cast frame=%u button=%s missing=1\n", ctx.frame, ctx.argument);
		return;
	}
	const Coord3D position = ctx.groundLocation();
	TheControlBar->clickRetailSpellButton(button);
	Bool valid = TRUE;
	if (BitIsSet(button->getOptions(), COMMAND_OPTION_NEED_TARGET))
	{
		valid = TheControlBar->targetRetailSpell(button, nullptr, ctx.hasPosition ? &position : nullptr, TRUE);
		TheInGameUI->setGUICommand(nullptr);
	}
	std::fprintf(stderr, "COMBATPARTIALS cast frame=%u button=%s valid=%d\n", ctx.frame, ctx.argument, valid);
}

void castFromModule(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(ctx.argument);
	if (!source || !power || !source->getSpecialPowerModule(power))
		return;
	const Coord3D position = ctx.groundLocation();
	source->doSpecialPowerAtLocation(power, &position, 0, COMMAND_OPTION_INTERNAL_AUTO, TRUE);
	std::fprintf(stderr, "COMBATPARTIALS module frame=%u power=%s\n", ctx.frame, ctx.argument);
}

void reportState(const RetailTestCommands::Context& ctx)
{
	Object* target = ctx.requireObject(false);
	if (!target)
		return;
	const BodyModuleInterface* body = target->getBodyModule();
	const AttributeModifierHelper* helper = target->getAttributeModifierHelper();
	const Int list = AttributeModifiers::findList(AsciiString(ctx.argument));
	Int remaining = -1;
	if (helper && list >= 0)
		for (const auto& entry : helper->getStack().active())
			if (entry.list == list)
				remaining = entry.endFrame == 0 ? 0 : static_cast<Int>(entry.endFrame - ctx.frame);
	std::fprintf(stderr, "COMBATPARTIALS state frame=%u object=%.*s:%s:%d health=%.1f max=%.1f list=%s remaining=%d dealt=%.3f taken=%.3f\n",
		ctx.frame, static_cast<Int>(ctx.playerName.size()), ctx.playerName.data(), ctx.targetName, ctx.ordinal, body ? body->getHealth() : 0.0f, body ? body->getMaxHealth() : 0.0f,
		ctx.argument, remaining, AttributeModifiers::damageDealtFactor(target),
		AttributeModifiers::damageTakenFactor(target, DAMAGE_SLASH));
}

void reportReady(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	const CommandButton* button = TheControlBar ? TheControlBar->findCommandButton(ctx.argument) : nullptr;
	const SpecialPowerTemplate* power = button ? button->getSpecialPowerTemplate() : nullptr;
	const SpecialPowerModuleInterface* module = book && power ? book->getSpecialPowerModule(power) : nullptr;
	std::fprintf(stderr, "COMBATPARTIALS ready frame=%u button=%s ready=%d readyFrame=%u\n", ctx.frame, ctx.argument,
		module && module->isReady(), module ? module->getReadyFrame() : 0);
}

void reportFilter(const RetailTestCommands::Context& ctx)
{
	Object* target = ctx.requireObject(true);
	Player* player = target ? target->getControllingPlayer() : nullptr;
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(ctx.argument);
	const auto* module = book && power ? static_cast<const SpecialPowerModule*>(book->getSpecialPowerModule(power)) : nullptr;
	if (!module)
	{
		std::fprintf(stderr, "COMBATPARTIALS filter frame=%u power=%s module=0\n", ctx.frame, ctx.argument);
		return;
	}
	const SpecialPowerModuleData* data = module->getPowerModuleData();
	std::fprintf(stderr, "COMBATPARTIALS filter frame=%u power=%s object=%s:%d book=%s filter=%d sides=%d relation=%d list=%d range=%.1f\n",
		ctx.frame, ctx.argument, ctx.targetName, ctx.ordinal, book->getTemplate()->getName().str(),
		data->m_attributeModifierAffects.matchesObject(book, target),
		AttributeModifiers::sidesMatch(book, target, &data->m_attributeModifierAffects, AttributeModifiers::SIDES_ALLIES),
		static_cast<Int>(book->getRelationship(target)), AttributeModifiers::findList(data->m_attributeModifier),
		data->m_attributeModifierRange);
}

void combatPartials(const RetailTestCommands::Context& ctx)
{
	if (ctx.action == "combat-partials-filter")
		reportFilter(ctx);
	else
	if (ctx.action == "combat-partials-cast")
		castFromBook(ctx);
	else if (ctx.action == "combat-partials-module")
		castFromModule(ctx);
	else if (ctx.action == "combat-partials-state")
		reportState(ctx);
	else if (ctx.action == "combat-partials-ready")
		reportReady(ctx);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailCombatPartialsTestCommands()
{
#if !RTS_GENERALS
	registerPrefix("combat-partials-", combatPartials);
#endif
}
}
