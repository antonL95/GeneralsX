#include "PreRTS.h"

#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicEvents.h"
#include "GameLogic/Object.h"

ParticleSpawn& ParticleSpawn::at(const Coord3D& where)
{
	position = where;
	return *this;
}

ParticleSpawn& ParticleSpawn::attachTo(const Object& object)
{
	objectID = object.getID();
	return *this;
}

ParticleSpawn& ParticleSpawn::attachTo(const Drawable& drawable)
{
	drawableID = drawable.getID();
	return *this;
}

ParticleSpawn& ParticleSpawn::withLifetime(Real low, Real high)
{
	lifetime = RealRange{low, high};
	return *this;
}

ParticleSpawn& ParticleSpawn::stoppedIfHidden()
{
	stopIfHidden = TRUE;
	return *this;
}

void LogicEventBuffer::drain()
{
	if (m_draining)
		return;
	m_draining = TRUE;
	m_drained.swap(m_events);
	for (const LogicEvent& event : m_drained)
		LogicEventPlayer::play(event);
	m_drained.clear();
	m_draining = FALSE;
}

void GameLogic::destroyAttachedParticles(ObjectID id)
{
	const ParticleDestroyAttached destroy{id};
	if (buffersClientEvents())
		m_clientEvents->append(destroy);
	else
		LogicEventPlayer::play(destroy);
}

void GameLogic::setEvaShouldPlay(EvaMessage message)
{
	const EvaSetShouldPlay eva{message};
	if (buffersClientEvents())
		m_clientEvents->append(eva);
	else
		LogicEventPlayer::play(eva);
}

void GameLogic::setEvaEnabled(Bool enabled)
{
	const EvaSetEnabled eva{enabled};
	if (buffersClientEvents())
		m_clientEvents->append(eva);
	else
		LogicEventPlayer::play(eva);
}

void GameLogic::playRetailEva(const RetailEvaEvent& event)
{
	if (buffersClientEvents())
		m_clientEvents->append(event);
	else
		LogicEventPlayer::play(event);
}

void GameLogic::setDrawableTintStatus(ObjectID id, TintStatus statusBits)
{
	const DrawableTintChange change{id, statusBits, TRUE};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::clearDrawableTintStatus(ObjectID id, TintStatus statusBits)
{
	const DrawableTintChange change{id, statusBits, FALSE};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::fadeDrawableIn(ObjectID id, UnsignedInt frames)
{
	const DrawableFade fade{id, frames, FALSE};
	if (buffersClientEvents())
		m_clientEvents->append(fade);
	else
		LogicEventPlayer::play(fade);
}

void GameLogic::fadeDrawableOut(ObjectID id, UnsignedInt frames)
{
	const DrawableFade fade{id, frames, TRUE};
	if (buffersClientEvents())
		m_clientEvents->append(fade);
	else
		LogicEventPlayer::play(fade);
}

void GameLogic::setDrawableTerrainDecal(ObjectID id, TerrainDecalType type)
{
	const DrawableTerrainDecal decal{id, type};
	if (buffersClientEvents())
		m_clientEvents->append(decal);
	else
		LogicEventPlayer::play(decal);
}

void GameLogic::setDrawableTerrainDecalSize(ObjectID id, Real x, Real y)
{
	const DrawableTerrainDecalSize size{id, x, y};
	if (buffersClientEvents())
		m_clientEvents->append(size);
	else
		LogicEventPlayer::play(size);
}

void GameLogic::setDrawableTerrainDecalFadeTarget(ObjectID id, Real target, Real rate)
{
	const DrawableTerrainDecalFade fade{id, target, rate};
	if (buffersClientEvents())
		m_clientEvents->append(fade);
	else
		LogicEventPlayer::play(fade);
}

void GameLogic::flashDrawableAsSelected(ObjectID id, const RGBColor* color)
{
	DrawableFlashAsSelected flash{id, std::nullopt};
	if (color)
		flash.color = *color;
	if (buffersClientEvents())
		m_clientEvents->append(flash);
	else
		LogicEventPlayer::play(flash);
}

void GameLogic::setDrawableOpacity(ObjectID id, Real opacity)
{
	const DrawableOpacity change{id, opacity};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::setDrawableHidden(ObjectID id, Bool hidden)
{
	const DrawableHidden change{id, hidden};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::hideDrawableIfHidden(ObjectID id, ObjectID sourceID)
{
	const DrawableHideIfHidden hide{id, sourceID};
	if (buffersClientEvents())
		m_clientEvents->append(hide);
	else
		LogicEventPlayer::play(hide);
}
