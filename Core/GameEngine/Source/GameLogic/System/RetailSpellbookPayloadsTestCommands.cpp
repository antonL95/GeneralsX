#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Object.h"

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
}
#endif

namespace RetailTestCommands
{
void registerRetailSpellbookPayloadsTestCommands()
{
#if !RTS_GENERALS
	registerAction("spellbook-payloads-summon", reportSummon);
#endif
}
}
