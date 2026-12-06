#include "PreRTS.h"

#include "Common/GameAudio.h"
#include "GameClient/Eva.h"
#include "GameClient/FXList.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Drawable.h"
#include "GameClient/RetailEva.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/LogicEvents.h"

void LogicEventPlayer::play(const AudioEventRTS& sound)
{
	TheAudio->addAudioEvent(&sound);
}

void LogicEventPlayer::play(const FXPlayback& fx)
{
	fx.list->playRecorded(fx);
}

void LogicEventPlayer::play(const ParticleSpawn& spawn)
{
	ParticleSystem* system = TheParticleSystemManager->createParticleSystem(spawn.particleTemplate);
	if (!system)
		return;
	TheParticleSystemManager->bindHandle(spawn.handle, system->getSystemID());
	if (spawn.position)
		system->setPosition(&*spawn.position);
	if (spawn.objectID != INVALID_ID)
		system->attachToObject(spawn.objectID);
	if (spawn.drawableID != INVALID_DRAWABLE_ID)
		system->attachToDrawable(spawn.drawableID);
	if (spawn.lifetime)
		system->setLifetimeRange(spawn.lifetime->lo, spawn.lifetime->hi);
	if (spawn.stopIfHidden)
	{
		const Object* object = TheGameLogic->findObjectByID(spawn.objectID);
		const Drawable* drawable = object ? object->getDrawable() : nullptr;
		if (drawable && drawable->isDrawableEffectivelyHidden())
			system->stop();
	}
}

void LogicEventPlayer::play(const ParticleStop& stop)
{
	TheParticleSystemManager->destroyParticleSystemByID(TheParticleSystemManager->resolveHandle(stop.id));
	TheParticleSystemManager->releaseHandle(stop.id);
}

void LogicEventPlayer::play(const ParticleDestroyAttached& destroy)
{
	const Object* object = TheGameLogic->findObjectByID(destroy.objectID);
	if (object)
		TheParticleSystemManager->destroyAttachedSystems(object);
}

void LogicEventPlayer::play(const EvaSetShouldPlay& eva)
{
	if (TheEva)
		TheEva->setShouldPlay(eva.message);
}

void LogicEventPlayer::play(const EvaSetEnabled& eva)
{
	if (TheEva)
		TheEva->setEvaEnabled(eva.enabled);
}

void LogicEventPlayer::play(const RetailEvaEvent& eva)
{
	RetailEva::playRecorded(eva);
}

void LogicEventPlayer::play(const DrawableTintChange& tint)
{
	Object* object = TheGameLogic->findObjectByID(tint.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (!drawable)
		return;
	if (tint.set)
		drawable->setTintStatus(tint.statusBits);
	else
		drawable->clearTintStatus(tint.statusBits);
}

void LogicEventPlayer::play(const DrawableFade& fade)
{
	Object* object = TheGameLogic->findObjectByID(fade.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (!drawable)
		return;
	if (fade.fadeOut)
		drawable->fadeOut(fade.frames);
	else
		drawable->fadeIn(fade.frames);
}

void LogicEventPlayer::play(const LogicEvent& event)
{
	std::visit([](const auto& record) { play(record); }, event);
}
