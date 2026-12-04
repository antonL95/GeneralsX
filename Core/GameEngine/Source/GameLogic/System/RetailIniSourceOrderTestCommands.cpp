#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "GameLogic/Weapon.h"

namespace
{
void probeWeaponValues(const RetailTestCommands::Context& ctx)
{
	const WeaponTemplate* weapon = TheWeaponStore->findWeaponTemplate(ctx.argument);
	if (!weapon)
	{
		std::fprintf(stderr, "TEST ini-source-weapon frame=%u weapon=%s missing\n", ctx.frame, ctx.argument);
		return;
	}
	std::fprintf(stderr, "TEST ini-source-weapon frame=%u weapon=%s range=%g preattack=%d firing=%u fps=%d\n",
		ctx.frame, ctx.argument, weapon->getUnmodifiedAttackRange(),
		weapon->getPreAttackDelay(WeaponBonus()), weapon->getFiringDuration(), (Int)LOGICFRAMES_PER_SECOND);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailIniSourceOrderTestCommands()
{
#if !RTS_GENERALS
	registerAction("ini-source-weapon", probeWeaponValues);
#endif
}
}
