#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <cstdlib>

#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
void reportSummon(const RetailTestCommands::Context& ctx)
{
	Object* summon = ctx.findObject(true);
	if (!summon)
	{
		std::fprintf(stderr, "SPELLPAYLOADS summon frame=%u object=%.*s:%s:%d missing=1\n", ctx.frame,
			static_cast<Int>(ctx.playerName.size()), ctx.playerName.data(), ctx.targetName, ctx.ordinal);
		return;
	}
	const BodyModuleInterface* body = summon->getBodyModule();
	const Drawable* drawable = summon->getDrawable();
	const ContainModuleInterface* contain = summon->getContain();
	const auto* lifetime = static_cast<const LifetimeUpdate*>(summon->findUpdateModule(NAMEKEY("LifetimeUpdate")));
	const Int justBuilt = drawable ? drawable->getModelConditionFlags().test(MODELCONDITION_JUST_BUILT) : -1;
	const Int lifeLeft = lifetime ? static_cast<Int>(lifetime->getDieFrame() - ctx.frame) : -1;
	std::fprintf(stderr, "SPELLPAYLOADS summon frame=%u object=%.*s:%s:%d pos=%.0f,%.0f health=%.1f max=%.1f justBuilt=%d contained=%d lifeLeft=%d\n",
		ctx.frame, static_cast<Int>(ctx.playerName.size()), ctx.playerName.data(), ctx.targetName, ctx.ordinal,
		summon->getPosition()->x, summon->getPosition()->y, body ? body->getHealth() : 0.0f, body ? body->getMaxHealth() : 0.0f,
		justBuilt, contain ? static_cast<Int>(contain->getContainCount()) : -1, lifeLeft);
}

void reportBuff(const RetailTestCommands::Context& ctx)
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
	std::fprintf(stderr, "SPELLPAYLOADS buff frame=%u object=%.*s:%s:%d health=%.1f list=%s remaining=%d dealt=%.3f taken=%.3f speed=%.3f\n",
		ctx.frame, static_cast<Int>(ctx.playerName.size()), ctx.playerName.data(), ctx.targetName, ctx.ordinal,
		body ? body->getHealth() : 0.0f, ctx.argument, remaining, AttributeModifiers::damageDealtFactor(target),
		AttributeModifiers::damageTakenFactor(target, DAMAGE_SLASH), AttributeModifiers::speedFactor(target));
}

Int disabledFramesLeft(const Object* target, DisabledType type, UnsignedInt frame)
{
	if (!target->isDisabledByType(type))
		return -1;
	const UnsignedInt until = target->getDisabledUntil(type);
	return until > frame ? static_cast<Int>(until - frame) : 0;
}

void reportDisabled(const RetailTestCommands::Context& ctx)
{
	Object* target = ctx.requireObject(false);
	if (!target)
		return;
	std::fprintf(stderr, "SPELLPAYLOADS disabled frame=%u object=%.*s:%s:%d frozen=%d paralyzed=%d\n",
		ctx.frame, static_cast<Int>(ctx.playerName.size()), ctx.playerName.data(), ctx.targetName, ctx.ordinal,
		disabledFramesLeft(target, DISABLED_USER_FROZEN, ctx.frame), disabledFramesLeft(target, DISABLED_USER_PARALYZED, ctx.frame));
}

void liftTarget(const RetailTestCommands::Context& ctx)
{
	Object* target = ctx.requireObject(true);
	if (!target)
		return;
	Coord3D position = *target->getPosition();
	position.z = TheTerrainLogic->getGroundHeight(position.x, position.y) + static_cast<Real>(std::atof(ctx.argument));
	target->setPosition(&position);
}

void reportHeight(const RetailTestCommands::Context& ctx)
{
	Object* target = ctx.findObject(true);
	if (!target)
	{
		std::fprintf(stderr, "SPELLPAYLOADS height frame=%u object=%.*s:%s:%d missing=1\n", ctx.frame,
			static_cast<Int>(ctx.playerName.size()), ctx.playerName.data(), ctx.targetName, ctx.ordinal);
		return;
	}
	const BodyModuleInterface* body = target->getBodyModule();
	std::fprintf(stderr, "SPELLPAYLOADS height frame=%u object=%.*s:%s:%d height=%.1f health=%.1f\n",
		ctx.frame, static_cast<Int>(ctx.playerName.size()), ctx.playerName.data(), ctx.targetName, ctx.ordinal,
		target->getHeightAboveTerrain(), body ? body->getHealth() : 0.0f);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailSpellbookPayloadsTestCommands()
{
#if !RTS_GENERALS
	registerAction("spellbook-payloads-summon", reportSummon);
	registerAction("spellbook-payloads-buff", reportBuff);
	registerAction("spellbook-payloads-disabled", reportDisabled);
	registerAction("spellbook-payloads-lift", liftTarget);
	registerAction("spellbook-payloads-height", reportHeight);
#endif
}
}
