#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <cmath>
#include <cstdlib>

#include "Common/Player.h"
#include "Common/DrawModule.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/StealthDetectorUpdate.h"
#include "GameLogic/Object.h"

namespace
{
void printLook(const char* tag, UnsignedInt frame, const Object* object)
{
	const auto& conditions = object->getLogicModelConditions();
	const Drawable* draw = object->getDrawable();
	const Coord3D* position = object->getPosition();
	const Player* owner = object->getControllingPlayer();
	Int drawModules = 0;
	Int unhiddenModules = 0;
	if (draw)
	{
		for (const DrawModule* const* module = draw->getDrawModules(); *module; ++module)
		{
			++drawModules;
			if (!draw->isDrawModuleHidden(**module))
				++unhiddenModules;
		}
	}
	std::fprintf(stderr,
		"TEST %s %u %s id=%u owner=%d x=%.1f y=%.1f stealthed=%d detected=%d camo-model=%d stealth-model=%d draw=%d hidden=%d look=%d opacity=%.3f second-pass=%.3f render-hidden=%d unhidden-modules=%d/%d\n",
		tag, frame, object->getTemplate()->getName().str(), object->getID(),
		owner ? static_cast<Int>(owner->getPlayerIndex()) : -1,
		position->x, position->y, object->testStatus(OBJECT_STATUS_STEALTHED), object->testStatus(OBJECT_STATUS_DETECTED),
		conditions.test(MODELCONDITION_INVISIBLE_CAMOUFLAGE), conditions.test(MODELCONDITION_INVISIBLE_STEALTH),
		draw != nullptr, draw ? draw->isDrawableEffectivelyHidden() : 1, draw ? static_cast<Int>(draw->getStealthLook()) : -1,
		draw ? draw->getEffectiveOpacity() : 0.0f, draw ? draw->getSecondMaterialPassOpacity() : 0.0f,
		draw ? draw->isRenderHidden() : 1, unhiddenModules, drawModules);
}

void concealForPower(const RetailTestCommands::Context& ctx)
{
	if (Object* object = ctx.requireObject())
		object->grantPowerInvisibility(static_cast<UnsignedInt>(std::atoi(ctx.argument)), 0.0f, ModelConditionFlags());
}

void probeStealthLook(const RetailTestCommands::Context& ctx)
{
	if (const Object* object = ctx.requireObject())
		printLook("stealth-look", ctx.frame, object);
}

void scanStealthDetectors(const RetailTestCommands::Context& ctx)
{
	const Object* source = ctx.requireObject();
	if (!source)
		return;
	const Real radius = static_cast<Real>(std::atof(ctx.argument));
	const Coord3D* origin = source->getPosition();
	Int scanned = 0;
	Int found = 0;
	for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (object->isDestroyed() || !object->getBehaviorModules())
			continue;
		const Coord3D* position = object->getPosition();
		const Real dx = position->x - origin->x;
		const Real dy = position->y - origin->y;
		const Real distance = std::sqrt(dx * dx + dy * dy);
		if (distance > radius)
			continue;
		++scanned;
		if (source->getRelationship(object) == ENEMIES && !object->isEffectivelyDead() && object->isKindOf(KINDOF_SELECTABLE))
			std::fprintf(stderr, "TEST stealth-observer %u %s id=%u owner=%d distance=%.1f camo-multiplier=%.2f\n", ctx.frame,
				object->getTemplate()->getName().str(), object->getID(),
				object->getControllingPlayer() ? static_cast<Int>(object->getControllingPlayer()->getPlayerIndex()) : -1,
				distance, object->getTemplate()->getRotWKObjectData().camouflageDetectionMultiplier);
		for (BehaviorModule** module = object->getBehaviorModules(); *module; ++module)
		{
			const StealthDetectorUpdate* detector = dynamic_cast<const StealthDetectorUpdate*>(*module);
			if (!detector)
				continue;
			++found;
			std::fprintf(stderr, "TEST stealth-detectors %u %s id=%u owner=%d range=%.1f distance=%.1f enabled=%d\n",
				ctx.frame, object->getTemplate()->getName().str(), object->getID(),
				object->getControllingPlayer() ? static_cast<Int>(object->getControllingPlayer()->getPlayerIndex()) : -1,
				detector->getDetectionRange(), distance, detector->isSDEnabled() ? 1 : 0);
		}
	}
	std::fprintf(stderr, "TEST stealth-detectors-summary %u scanned=%d detectors=%d\n", ctx.frame, scanned, found);
}

void scanStealthLook(const RetailTestCommands::Context& ctx)
{
	const Real radius = static_cast<Real>(std::atof(ctx.argument));
	const Real radiusSquared = radius * radius;
	for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (object->isDestroyed() || !object->getDrawable())
			continue;
		const Coord3D* position = object->getPosition();
		const Real dx = position->x - ctx.position.x;
		const Real dy = position->y - ctx.position.y;
		if (dx * dx + dy * dy <= radiusSquared)
			printLook("stealth-look-scan", ctx.frame, object);
	}
}
}
#endif

namespace RetailTestCommands
{
void registerRetailStealthLookTestCommands()
{
#if !RTS_GENERALS
	registerAction("stealth-look", probeStealthLook);
	registerAction("stealth-look-scan", scanStealthLook);
	registerAction("stealth-detectors", scanStealthDetectors);
	registerAction("stealth-conceal", concealForPower);
#endif
}
}
