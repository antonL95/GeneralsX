#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/ThingTemplate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
void probeFriendlyContact(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	AIUpdateInterface* ai = object ? object->getAI() : nullptr;
	if (!ai)
		return;

	const Coord3D& position = *object->getPosition();
	const PhysicsBehavior* physics = object->getPhysics();
	Object* requester = ctx.findTarget(FALSE);
	std::fprintf(stderr, "TEST friendly-contact %u %s %d x=%.3f y=%.3f angle=%.4f speed=%.4f blocked=%d stuck=%d state=%d yield=%d health=%.2f\n",
		ctx.frame, object->getTemplate()->getName().str(), ctx.ordinal, position.x, position.y, object->getOrientation(),
		physics ? physics->getVelocityMagnitude() : 0.0f, ai->getNumFramesBlocked(),
		static_cast<int>(ai->isBlockedAndStuck()), static_cast<int>(ai->getCurrentStateID()),
		static_cast<int>(requester && ai->isMovingAwayFrom(requester)),
		object->getBodyModule() ? object->getBodyModule()->getHealth() : 0.0f);
}

void probeEnemyContactForce(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject(true);
	Object* target = ctx.findTarget();
	if (!source || !target || !source->getAI() || !target->getAI() ||
		!source->getPhysics() || !target->getPhysics() || source->getRelationship(target) != ENEMIES ||
		source->isKindOf(KINDOF_HORDE) || target->isKindOf(KINDOF_HORDE) ||
		source->isKindOf(KINDOF_IMMOBILE) || target->isKindOf(KINDOF_IMMOBILE))
		return;

	AIUpdateInterface* ai = source->getAI();
	PhysicsBehavior* physics = source->getPhysics();
	Coord3D destination = *source->getPosition();
	destination.x += 120.0f;
	destination.z = TheTerrainLogic->getGroundHeight(destination.x, destination.y);
	auto* waypoint = newInstance(Waypoint)(INVALID_WAYPOINT_ID, AsciiString::TheEmptyString,
		&destination, AsciiString::TheEmptyString, AsciiString::TheEmptyString, AsciiString::TheEmptyString, FALSE);
	ai->aiPanic(waypoint, CMD_FROM_SCRIPT);
	ai->setLocomotorGoalPositionExplicit(destination);
	source->setOrientation(0.0f);
	Coord3D contact = *source->getPosition();
	contact.x += 12.0f;
	contact.y += 4.0f;
	contact.z = TheTerrainLogic->getGroundHeight(contact.x, contact.y);
	target->setPosition(&contact);

	const Bool ground = !source->isAboveTerrain() && !target->isAboveTerrain() &&
		ai->isDoingGroundMovement() && target->getAI()->isDoingGroundMovement();
	const Bool eligible = ground && ai->getCurrentStateID() == AI_PANIC &&
		ai->processCollision(physics, target);
	const Coord3D before = physics->getPendingAcceleration();
	physics->onCollide(target, nullptr, nullptr);
	const Coord3D after = physics->getPendingAcceleration();
	std::fprintf(stderr, "TEST enemy-contact-force %u ground=%d eligible=%d contact=%d force=%d lateral=%d\n",
		ctx.frame, ground, eligible, physics->getLastCollidee() == target->getID(),
		physics->getAllowCollideForce(), after.y != before.y);

	ai->aiIdle(CMD_FROM_SCRIPT);
	deleteInstance(waypoint);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailFriendlyContactTestCommands()
{
#if !RTS_GENERALS
	registerAction("friendly-contact-probe", probeFriendlyContact);
	registerAction("enemy-contact-force-probe", probeEnemyContactForce);
#endif
}
}
