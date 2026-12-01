#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cmath>
#include <cstdio>
#include <vector>

#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/FoundationAIUpdate.h"
#include "GameLogic/Module/GeometryUpgrade.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

namespace
{
Bool countsAsStructure(const Object* object)
{
	return object->isKindOf(KINDOF_STRUCTURE) && !object->isKindOf(KINDOF_INERT) && !object->isKindOf(KINDOF_NO_COLLIDE) &&
		!object->isEffectivelyDead() && !object->isDestroyed() && !FoundationAIUpdate::findPlotFor(*object);
}

Bool sharesCenter(const Object* a, const Object* b)
{
	const Coord3D& first = *a->getPosition();
	const Coord3D& second = *b->getPosition();
	return std::fabs(first.x - second.x) < 1.0f && std::fabs(first.y - second.y) < 1.0f;
}

Bool footprintsOverlap(const Object* a, const Object* b)
{
	if (ThePartitionManager->geomCollidesWithGeom(a->getPosition(), a->getGeometryInfo(), a->getOrientation(),
			b->getPosition(), b->getGeometryInfo(), b->getOrientation()))
		return TRUE;
	return GeometryUpgrade::constructionFootprintsOverlap(*a->getTemplate(), *a->getPosition(), a->getOrientation(), *b);
}

void probeFootprintOverlap(const RetailTestCommands::Context& ctx)
{
	std::vector<const Object*> structures;
	for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
		if (countsAsStructure(object) && (!ctx.player || object->getControllingPlayer() == ctx.player))
			structures.push_back(object);

	UnsignedInt pairs = 0;
	for (size_t i = 0; i < structures.size(); ++i)
		for (size_t j = i + 1; j < structures.size(); ++j)
		{
			if (sharesCenter(structures[i], structures[j]))
				continue;
			if (!footprintsOverlap(structures[i], structures[j]) && !footprintsOverlap(structures[j], structures[i]))
				continue;
			++pairs;
			if (pairs > 8)
				continue;
			const Object* a = structures[i];
			const Object* b = structures[j];
			std::fprintf(stderr, "TEST footprint-pair frame=%u %u:%s@%.1f,%.1f%s %u:%s@%.1f,%.1f%s\n", ctx.frame,
				static_cast<unsigned>(a->getID()), a->getTemplate()->getName().str(), a->getPosition()->x, a->getPosition()->y,
				a->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ? "(constructing)" : "",
				static_cast<unsigned>(b->getID()), b->getTemplate()->getName().str(), b->getPosition()->x, b->getPosition()->y,
				b->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ? "(constructing)" : "");
		}
	std::fprintf(stderr, "TEST footprint-overlap frame=%u structures=%u pairs=%u\n", ctx.frame,
		static_cast<unsigned>(structures.size()), pairs);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailAiBuildOverlapTestCommands()
{
#if !RTS_GENERALS
	registerAction("footprint-overlap", probeFootprintOverlap);
#endif
}
}
