#include "PreRTS.h"
#include "Common/GlobalData.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/GameClient.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/Object.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>

namespace
{
void runRetailParticleTestCommand(std::string_view action, const Object* source, const Object* target, const Coord3D* location,
	const char* argument, UnsignedInt frame)
{
	if (action == "particle-weather")
	{
		TheWritableGlobalData->m_weather = std::string_view(argument) == "snow" ? WEATHER_SNOWY : WEATHER_NORMAL;
		std::fprintf(stderr, "TEST particle-weather frame=%u weather=%d\n", frame, TheGlobalData->m_weather);
		return;
	}

	if (action == "particle-bone-sample")
	{
		for (ParticleSystem* system : TheParticleSystemManager->getAllParticleSystems())
		{
			const auto* definition = system->getTemplate();
			if (!definition || definition->getName() != argument)
				continue;
			Particle* particle = system->getFirstParticle();
			if (!particle)
				continue;
			while (particle->m_systemNext)
				particle = particle->m_systemNext;
			const Coord3D& position = particle->usesGpuDraw() ? particle->getGpuSpawnPosition() : *particle->getPosition();
			std::fprintf(stderr, "TEST particle-bone frame=%u name=%s attached=%u x=%.3f y=%.3f z=%.3f\n",
				frame, argument, static_cast<UnsignedInt>(system->getAttachedObject()), position.x, position.y, position.z);
		}
		return;
	}

	if (action == "particle-water-fx")
	{
		Region3D bounds;
		TheTerrainLogic->getExtent(&bounds);
		for (Real y = bounds.lo.y + 5.0f; y < bounds.hi.y; y += 10.0f)
		{
			for (Real x = bounds.lo.x + 5.0f; x < bounds.hi.x; x += 10.0f)
			{
				if (!TheTerrainLogic->isUnderwater(x, y))
					continue;
				const Coord3D water = {x, y, TheTerrainLogic->getGroundHeight(x, y)};
				FXList::doFXPos(TheFXListStore->findFXList(argument), &water);
				std::fprintf(stderr, "TEST particle-water-fx frame=%u x=%.1f y=%.1f\n", frame, x, y);
				return;
			}
		}
		return;
	}

	if (action == "particle-fx")
	{
		const FXList* fx = TheFXListStore->findFXList(argument);
		if (location)
			FXList::doFXPos(fx, location, source ? source->getTransformMatrix() : nullptr, 0.0f,
				target ? target->getPosition() : nullptr, 0.0f, source, target);
		else if (source)
			FXList::doFXObj(fx, source, target);
		std::fprintf(stderr, "TEST particle-fx frame=%u name=%s found=%d\n", frame, argument, fx != nullptr);
		return;
	}

	if (action == "physics-xform")
	{
		for (Drawable* draw = TheGameClient->firstDrawable(); draw; draw = draw->getNextDrawable())
		{
			const Object* object = draw->getObject();
			if (!object || (std::string_view(argument) != "-" && object->getTemplate()->getName() != argument))
				continue;
			Real pitch = 0.0f;
			Real roll = 0.0f;
			Real yaw = 0.0f;
			Real z = 0.0f;
			if (!draw->getPhysicsXformTotals(pitch, roll, yaw, z))
				continue;
			std::fprintf(stderr, "TEST physics-xform frame=%u object=%u template=%s pitch=%.6f roll=%.6f yaw=%.6f z=%.6f x=%.3f y=%.3f\n",
				frame, object->getID(), object->getTemplate()->getName().str(), pitch, roll, yaw, z,
				object->getPosition()->x, object->getPosition()->y);
		}
		return;
	}

	if (action == "particle-ages")
	{
		UnsignedInt systems = 0;
		UnsignedInt particles = 0;
		UnsignedInt minAge = 0;
		UnsignedInt maxAge = 0;
		unsigned long long ageSum = 0;
		Real sumX = 0.0f;
		Real sumY = 0.0f;
		Real sumZ = 0.0f;
		Real sumAlpha = 0.0f;
		for (ParticleSystem* system : TheParticleSystemManager->getAllParticleSystems())
		{
			const auto* definition = system->getTemplate();
			if (!definition || definition->getName() != argument)
				continue;
			++systems;
			for (Particle* particle = system->getFirstParticle(); particle; particle = particle->m_systemNext)
			{
				const UnsignedInt age = particle->getElapsedFrames();
				minAge = particles == 0 ? age : std::min(minAge, age);
				maxAge = particles == 0 ? age : std::max(maxAge, age);
				ageSum += age;
				sumX += particle->getPosition()->x;
				sumY += particle->getPosition()->y;
				sumZ += particle->getPosition()->z;
				sumAlpha += particle->getAlpha();
				++particles;
			}
		}
		const Real count = particles ? static_cast<Real>(particles) : 1.0f;
		std::fprintf(stderr,
			"TEST particle-ages frame=%u client=%u name=%s systems=%u particles=%u age-min=%u age-max=%u age-sum=%llu x=%.3f y=%.3f z=%.3f alpha=%.4f\n",
			frame, TheParticleSystemManager->getClientFrame(), argument, systems, particles, minAge, maxAge, ageSum,
			sumX / count, sumY / count, sumZ / count, sumAlpha / count);
		return;
	}

	if (action == "particle-systems")
	{
		UnsignedInt systems = 0;
		UnsignedInt particles = 0;
		UnsignedInt targeted = 0;
		std::string ids;
		for (ParticleSystem* system : TheParticleSystemManager->getAllParticleSystems())
		{
			const auto* definition = system->getTemplate();
			if (definition && definition->getName() == argument)
			{
				++systems;
				ids += (ids.empty() ? "" : ",") + std::to_string(system->getSystemID());
				particles += system->getParticleCount();
				targeted += system->getRetailTargetMatrix() != nullptr;
				if (const Coord3D* endpoint = system->getRetailTargetEndpoint())
					std::fprintf(stderr, "TEST particle-endpoint frame=%u name=%s x=%.3f y=%.3f z=%.3f\n",
						frame, argument, endpoint->x, endpoint->y, endpoint->z);
			}
		}
		std::fprintf(stderr, "TEST particle-systems frame=%u name=%s systems=%u particles=%u targeted=%u gpu-total=%u ids=%s\n",
			frame, argument, systems, particles, targeted, TheParticleSystemManager->getGpuParticleCount(), ids.c_str());
	}
}

void dispatchParticleCommand(const RetailTestCommands::Context& ctx)
{
	const Coord3D location = ctx.hasPosition ? ctx.groundLocation() : Coord3D{};
	const std::string_view argument(ctx.argument);
	const auto separator = argument.find(',');
	const Object* target = separator != std::string_view::npos ? ctx.findTarget(argument.substr(separator + 1), false) : nullptr;
	const std::string name(argument.substr(0, separator));
	const Object* source = std::string_view(ctx.targetName) != "-" ? ctx.source : nullptr;
	runRetailParticleTestCommand(ctx.action, source, target, ctx.hasPosition ? &location : nullptr, name.c_str(), ctx.frame);
}
}

namespace RetailTestCommands
{
void registerRetailParticleTestCommands()
{
	registerAction("particle-fx", dispatchParticleCommand);
	registerAction("particle-systems", dispatchParticleCommand);
	registerAction("particle-ages", dispatchParticleCommand);
	registerAction("physics-xform", dispatchParticleCommand);
	registerAction("particle-water-fx", dispatchParticleCommand);
	registerAction("particle-weather", dispatchParticleCommand);
	registerAction("particle-bone-sample", dispatchParticleCommand);
#if !RTS_GENERALS
	registerAction("particle-condition", [](const Context& ctx) {
		if (Object* object = ctx.source)
		{
			if (std::string_view(ctx.argument) == "ring")
				object->setModelConditionState(MODELCONDITION_ONE_RING);
			else if (std::string_view(ctx.argument) == "hero")
				object->setModelConditionState(MODELCONDITION_CREATE_A_HERO_02);
		}
	});
#endif
}
}
