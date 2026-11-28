#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "GameLogic/AI.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include <cmath>
#include <cstdio>

namespace
{
void probe(const RetailTestCommands::Context& ctx)
{
	const Object* obj = ctx.requireObject();
	const auto* ai = obj ? dynamic_cast<const HordeAIUpdate*>(obj->getAI()) : nullptr;
	if (!ai)
		return;

	Real originX = 0.0f;
	Real originY = 0.0f;
	Real distOrigin = 0.0f;
	if (std::sscanf(ctx.argument, "%f,%f", &originX, &originY) == 2)
	{
		const Real dx = obj->getPosition()->x - originX;
		const Real dy = obj->getPosition()->y - originY;
		distOrigin = std::sqrt(dx * dx + dy * dy);
	}

	const Object* target = ai->getAttackTarget();
	const Weapon* weapon = obj->getCurrentWeapon();
	const WeaponTemplate* weaponTemplate = weapon ? weapon->getTemplate() : nullptr;
	const Bool melee = weaponTemplate && weaponTemplate->isMeleeWeapon();
	Real guardRange = TheAI && TheAI->getAiData() ? TheAI->getAiData()->m_maxRetaliateDistance : 0.0f;
	if (melee)
		guardRange *= 1.15f;
	UnsignedInt chaseFrames = TheAI && TheAI->getAiData() ? TheAI->getAiData()->m_guardChaseUnitFrames : 0;
	if (melee)
		chaseFrames += (chaseFrames >> 1);

	std::fprintf(stderr, "TEST battle-chase frame=%u x=%.2f y=%.2f dist=%.2f target=%u tx=%.2f ty=%.2f melee=%d guardRange=%.2f chaseFrames=%u moving=%d\n",
		ctx.frame,
		obj->getPosition()->x,
		obj->getPosition()->y,
		distOrigin,
		target ? static_cast<unsigned>(target->getID()) : 0U,
		target ? target->getPosition()->x : 0.0f,
		target ? target->getPosition()->y : 0.0f,
		melee ? 1 : 0,
		guardRange,
		chaseFrames,
		ai->isMoving() ? 1 : 0);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailBattleChaseTestCommands()
{
#if !RTS_GENERALS
	registerAction("battle-chase-probe", probe);
#endif
}
}
