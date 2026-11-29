#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Common/ThingTemplate.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "WWMath/wwmath.h"

namespace
{
void logReformPhase(const RetailTestCommands::Context& ctx)
{
	const Object* anchor = ctx.requireObject();
	const HordeContain* horde = HordeContain::get(anchor);
	const PhysicsBehavior* physics = anchor ? anchor->getPhysics() : nullptr;
	const AIUpdateInterface* ai = anchor ? anchor->getAI() : nullptr;
	const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
	if (!horde || !physics || !loco)
		return;

	const Coord3D& vel = *physics->getVelocity();
	const Real speed = WWMath::SqrtfOrigin(vel.x * vel.x + vel.y * vel.y);
	const Real facing = anchor->getOrientation();
	const Coord3D& pos = *anchor->getPosition();
	const Coord3D& goal = *ai->getGoalPosition();
	const Real heading = WWMath::Atan2Origin(goal.y - pos.y, goal.x - pos.x);
	unsigned int members = 0;
	unsigned int movingMembers = 0;
	Real maxErrorSq = 0.0f;
	for (const Object* member : *horde->getContainedItemsList())
	{
		if (member->isEffectivelyDead() || horde->getMemberSlot(member->getID()) < 0)
			continue;
		++members;
		const Coord3D slot = horde->getMemberPosition(member->getID(), FALSE);
		const Coord3D& at = *member->getPosition();
		maxErrorSq = std::max(maxErrorSq, (at.x - slot.x) * (at.x - slot.x) + (at.y - slot.y) * (at.y - slot.y));
		const PhysicsBehavior* memberPhysics = member->getPhysics();
		if (memberPhysics)
		{
			const Coord3D& memberVel = *memberPhysics->getVelocity();
			if (memberVel.x * memberVel.x + memberVel.y * memberVel.y > 0.01f)
				++movingMembers;
		}
	}
	static const NameKeyType hordeKey = NAMEKEY("HordeAIUpdate");
	const Bool reforming = ai->getModuleNameKey() == hordeKey && static_cast<const HordeAIUpdate*>(ai)->isCavalryReforming();
	const BodyDamageType damage = anchor->getBodyModule()->getDamageState();

	std::fprintf(stderr, "TEST reform-phase %u %s members=%u moving=%u x=%.3f y=%.3f facing=%.5f heading=%.5f speed=%.4f scalar=%.4f max=%.4f aligned=%d reforming=%d maxErr=%.3f\n",
		ctx.frame, anchor->getTemplate()->getName().str(), members, movingMembers, pos.x, pos.y, facing, heading, speed,
		loco->getRetailScalarSpeed(), loco->getMaxSpeedForCondition(damage, anchor),
		static_cast<Int>(horde->isHeadingAligned(heading, FALSE)), static_cast<Int>(reforming),
		WWMath::SqrtfOrigin(maxErrorSq));
}
}
#endif

namespace RetailTestCommands
{
void registerRetailHordeReformPhasesTestCommands()
{
#if !RTS_GENERALS
	registerAction("reform-phase-probe", logReformPhase);
#endif
}
}
