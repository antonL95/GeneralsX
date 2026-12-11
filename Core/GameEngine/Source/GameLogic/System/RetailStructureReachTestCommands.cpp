#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <algorithm>
#include <cstdio>

#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/GeometryUpgrade.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "WWMath/wwmath.h"

namespace
{
Real planarDistance(const Coord3D& a, const Coord3D& b)
{
	const Real dx = a.x - b.x;
	const Real dy = a.y - b.y;
	return WWMath::SqrtfOrigin(dx * dx + dy * dy);
}

const Object* nearestEnemyNamed(const Object& source, const char* name)
{
	const Object* best = nullptr;
	Real bestDistance = 0.0f;
	for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() == source.getControllingPlayer() ||
			obj->getTemplate()->getName().compareNoCase(name) != 0)
			continue;
		const Real distance = planarDistance(*obj->getPosition(), *source.getPosition());
		if (!best || distance < bestDistance)
		{
			best = obj;
			bestDistance = distance;
		}
	}
	return best;
}

void probeStructureReach(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !ctx.argument || !*ctx.argument)
		return;
	for (const Object* source = TheGameLogic->getFirstObject(); source; source = source->getNextObject())
	{
		if (source->isEffectivelyDead() || source->getControllingPlayer() != ctx.player ||
			source->getTemplate()->getName().compareNoCase(ctx.targetName) != 0)
			continue;
		const Object* target = nearestEnemyNamed(*source, ctx.argument);
		const Weapon* weapon = source->getCurrentWeapon();
		if (!target || !weapon)
			continue;
		const Real centre = planarDistance(*source->getPosition(), *target->getPosition());
		Coord3D nearest;
		Real part = 0.0f;
		const Bool parts = GeometryUpgrade::nearestActivePart2D(*target, *source->getPosition(), nearest, part,
			weapon->isContactWeapon());
		if (!parts)
			part = std::max(centre - target->getGeometryInfo().getBoundingCircleRadius(), 0.0f);
		const Real radius = source->getGeometryInfo().getBoundingCircleRadius();
		const Real range = weapon->getAttackRange(source, target->getPosition());
		std::fprintf(stderr,
			"TEST structure-reach frame=%u source=%s id=%u target=%s y=%.1f weapon=%s parts=%d centre=%.2f part=%.2f radius=%.2f range=%.2f reach=%.2f\n",
			ctx.frame, ctx.targetName, static_cast<unsigned>(source->getID()), ctx.argument, source->getPosition()->y,
			weapon->getName().str(), parts ? 1 : 0, centre, part, radius, range, centre - part + radius + range);
	}
}
}

namespace RetailTestCommands
{
void registerRetailStructureReachTestCommands()
{
	registerAction("structure-reach", probeStructureReach);
}
}
