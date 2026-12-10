#include "PreRTS.h"

#include "Common/DynamicAudioEventInfo.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicEvents.h"
#include "GameLogic/Object.h"

static_assert(!RETAIL_COMPATIBLE_CRC, "logic events assume the non retail CRC");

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

ParticleSpawn& ParticleSpawn::withSystemLifetime(UnsignedInt frames)
{
	systemLifetime = frames;
	return *this;
}

ParticleSpawn& ParticleSpawn::stoppedIfHidden()
{
	stopIfHidden = TRUE;
	return *this;
}

namespace
{
Bool isSelectionEvent(const LogicEvent& event)
{
	if (std::holds_alternative<UIDeselectObject>(event) ||
		std::holds_alternative<UITransferSelection>(event) ||
		std::holds_alternative<UISyncGroupSelection>(event))
		return TRUE;
	if (const auto* ui = std::get_if<ScriptUiCommand>(&event))
	{
		return ui->kind == ScriptUiCommand::Kind::DeselectAll ||
			ui->kind == ScriptUiCommand::Kind::SelectOnly;
	}
	if (const auto* feedback = std::get_if<InGameUIFeedback>(&event))
	{
		return feedback->kind == InGameUIFeedback::Kind::DeselectAll ||
			feedback->kind == InGameUIFeedback::Kind::SelectObject ||
			feedback->kind == InGameUIFeedback::Kind::PreserveSelection ||
			feedback->kind == InGameUIFeedback::Kind::RestoreSelection;
	}
	return FALSE;
}
}

Bool LogicEventBuffer::drainSelectionEvents()
{
	if (m_draining || m_events.empty())
		return FALSE;
	std::vector<LogicEvent> selected;
	std::vector<LogicEvent> remaining;
	remaining.reserve(m_events.size());
	for (LogicEvent& event : m_events)
	{
		if (isSelectionEvent(event))
			selected.push_back(std::move(event));
		else
			remaining.push_back(std::move(event));
	}
	if (selected.empty())
		return FALSE;
	m_events.swap(remaining);
	m_draining = TRUE;
	for (const LogicEvent& event : selected)
		LogicEventPlayer::play(event);
	m_draining = FALSE;
	return TRUE;
}

void LogicEventBuffer::clear()
{
	for (const LogicEvent& event : m_events)
		if (const AudioEventInfoAdd* add = std::get_if<AudioEventInfoAdd>(&event))
			deleteInstance(add->info);
	m_events.clear();
	m_shroudDeltas.clear();
}

void LogicEventBuffer::drain()
{
	if (m_draining)
		return;
	m_draining = TRUE;
	m_drained.swap(m_events);
	m_drainedShroudDeltas.swap(m_shroudDeltas);
	for (const LogicEvent& event : m_drained)
		LogicEventPlayer::play(event);
	m_drained.clear();
	if (!m_drainedShroudDeltas.empty())
	{
		ShroudDeltaBatch batch;
		batch.clearFirst = FALSE;
		batch.deltas.swap(m_drainedShroudDeltas);
		LogicEventPlayer::play(batch);
	}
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

void GameLogic::showDrawableSubObject(ObjectID id, const AsciiString& name, Bool show, Real fadeFrames, Real waitFrames)
{
	const DrawableShowSubObject subObject{id, name, show, fadeFrames, waitFrames, FALSE};
	if (buffersClientEvents())
		m_clientEvents->append(subObject);
	else
		LogicEventPlayer::play(subObject);
}

void GameLogic::showDrawableSubObjectForCurrentModel(ObjectID id, const AsciiString& name, Bool show)
{
	const DrawableShowSubObject subObject{id, name, show, 0.0f, 0.0f, TRUE};
	if (buffersClientEvents())
		m_clientEvents->append(subObject);
	else
		LogicEventPlayer::play(subObject);
}

void GameLogic::updateDrawableSubObjects(ObjectID id)
{
	const DrawableUpdateSubObjects update{id};
	if (buffersClientEvents())
		m_clientEvents->append(update);
	else
		LogicEventPlayer::play(update);
}

void GameLogic::setDrawableInstanceTranslation(ObjectID id, const Coord3D& translation)
{
	const DrawableInstanceTranslation change{id, translation};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::setDrawableInstanceYawPitch(ObjectID id, Real yaw, Real pitch)
{
	const DrawableInstanceYawPitch change{id, yaw, pitch};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::setDrawableShadowsEnabled(ObjectID id, Bool enable)
{
	const DrawableShadowsEnabled shadows{id, enable};
	if (buffersClientEvents())
		m_clientEvents->append(shadows);
	else
		LogicEventPlayer::play(shadows);
}

void GameLogic::setDrawableIndicatorColor(ObjectID id, Int color)
{
	const DrawableIndicatorColor indicator{id, color};
	if (buffersClientEvents())
		m_clientEvents->append(indicator);
	else
		LogicEventPlayer::play(indicator);
}

void GameLogic::reactDrawableToBodyDamageStateChange(ObjectID id, BodyDamageType newState)
{
	const DrawableBodyDamageStateChange damageState{id, newState};
	if (buffersClientEvents())
		m_clientEvents->append(damageState);
	else
		LogicEventPlayer::play(damageState);
}

void GameLogic::reactDrawableToGeometryChange(ObjectID id)
{
	const DrawableGeometryChange geometry{id};
	if (buffersClientEvents())
		m_clientEvents->append(geometry);
	else
		LogicEventPlayer::play(geometry);
}

void GameLogic::setDrawableAnimationLoopDuration(ObjectID id, UnsignedInt numFrames)
{
	const DrawableAnimationLoopDuration anim{id, numFrames};
	if (buffersClientEvents())
		m_clientEvents->append(anim);
	else
		LogicEventPlayer::play(anim);
}

void GameLogic::setDrawableAnimationCompletionTime(ObjectID id, UnsignedInt numFrames)
{
	const DrawableAnimationCompletionTime anim{id, numFrames};
	if (buffersClientEvents())
		m_clientEvents->append(anim);
	else
		LogicEventPlayer::play(anim);
}

void GameLogic::setDrawableAnimationFrame(ObjectID id, Int frame)
{
	const DrawableAnimationFrame anim{id, frame};
	if (buffersClientEvents())
		m_clientEvents->append(anim);
	else
		LogicEventPlayer::play(anim);
}

void GameLogic::addFloatingText(const UnicodeString& text, const Coord3D& position, Int color)
{
	const FloatingTextEvent floating{text, position, color};
	if (buffersClientEvents())
		m_clientEvents->append(floating);
	else
		LogicEventPlayer::play(floating);
}

void GameLogic::enableDrawableAmbientSoundFromScript(ObjectID id, Bool enable)
{
	const DrawableAmbientSoundEnabled ambient{id, enable};
	if (buffersClientEvents())
		m_clientEvents->append(ambient);
	else
		LogicEventPlayer::play(ambient);
}

void GameLogic::pauseAmbientAudio(Bool pausing)
{
	const AudioPauseAmbient pause{pausing};
	if (buffersClientEvents())
		m_clientEvents->append(pause);
	else
		LogicEventPlayer::play(pause);
}

void GameLogic::stopAudioHandle(UnsignedInt handle)
{
	const AudioStopHandle stop{handle};
	if (buffersClientEvents())
		m_clientEvents->append(stop);
	else
		LogicEventPlayer::play(stop);
}

UnsignedInt GameLogic::playLoopingSound(const AudioEventRTS& sound)
{
	const AudioLoopStart loop{m_nextLoopingSoundToken++, sound};
	if (buffersClientEvents())
		m_clientEvents->append(loop);
	else
		LogicEventPlayer::play(loop);
	return loop.token;
}

void GameLogic::stopLoopingSound(UnsignedInt token)
{
	const AudioLoopStop loop{token};
	if (buffersClientEvents())
		m_clientEvents->append(loop);
	else
		LogicEventPlayer::play(loop);
}

void GameLogic::stopAudioNamed(const AsciiString& eventName)
{
	const AudioStopNamed stop{eventName};
	if (buffersClientEvents())
		m_clientEvents->append(stop);
	else
		LogicEventPlayer::play(stop);
}

void GameLogic::setAudioVolumeOverride(const AsciiString& eventName, Real volume)
{
	const AudioVolumeOverride overrideVolume{eventName, volume};
	if (buffersClientEvents())
		m_clientEvents->append(overrideVolume);
	else
		LogicEventPlayer::play(overrideVolume);
}

void GameLogic::markControlBarDirty()
{
	const ControlBarMarkUIDirty dirty{INVALID_ID};
	if (buffersClientEvents())
		m_clientEvents->append(dirty);
	else
		LogicEventPlayer::play(dirty);
}

void GameLogic::markControlBarDirtyIfSelected(ObjectID id)
{
	const ControlBarMarkUIDirty dirty{id};
	if (buffersClientEvents())
		m_clientEvents->append(dirty);
	else
		LogicEventPlayer::play(dirty);
}

void GameLogic::postUIMessage(const UnicodeString& text)
{
	const InGameUIMessage message{text, AsciiString::TheEmptyString};
	if (buffersClientEvents())
		m_clientEvents->append(message);
	else
		LogicEventPlayer::play(message);
}

void GameLogic::postUIMessageLabel(const AsciiString& label)
{
	const InGameUIMessage message{UnicodeString::TheEmptyString, label};
	if (buffersClientEvents())
		m_clientEvents->append(message);
	else
		LogicEventPlayer::play(message);
}

void GameLogic::postScriptUiCommand(const ScriptUiCommand& command)
{
	if (buffersClientEvents())
		m_clientEvents->append(command);
	else
		LogicEventPlayer::play(command);
}

void GameLogic::postScriptCameraCommand(const ScriptCameraCommand& command)
{
	if (buffersClientEvents())
		m_clientEvents->append(command);
	else
		LogicEventPlayer::play(command);
}

void GameLogic::postStealthDetectionFeedback(const StealthDetectionFeedback& feedback)
{
	if (buffersClientEvents())
		m_clientEvents->append(feedback);
	else
		LogicEventPlayer::play(feedback);
}

void GameLogic::createRadarEvent(const Coord3D& position, RadarEventType type)
{
	const RadarCreateEvent radar{position, type, FALSE};
	if (buffersClientEvents())
		m_clientEvents->append(radar);
	else
		LogicEventPlayer::play(radar);
}

void GameLogic::tryRadarEvent(RadarEventType type, const Coord3D& position)
{
	const RadarCreateEvent radar{position, type, TRUE};
	if (buffersClientEvents())
		m_clientEvents->append(radar);
	else
		LogicEventPlayer::play(radar);
}

void GameLogic::tryRadarUnderAttackEvent(ObjectID id)
{
	const RadarObjectEvent radar{id, FALSE};
	if (buffersClientEvents())
		m_clientEvents->append(radar);
	else
		LogicEventPlayer::play(radar);
}

void GameLogic::tryRadarInfiltrationEvent(ObjectID id)
{
	const RadarObjectEvent radar{id, TRUE};
	if (buffersClientEvents())
		m_clientEvents->append(radar);
	else
		LogicEventPlayer::play(radar);
}

void GameLogic::addRadarObject(ObjectID id)
{
	const RadarObjectLifecycle event{RadarObjectLifecycle::Kind::Add, id};
	if (buffersClientEvents())
		m_clientEvents->append(event);
	else
		LogicEventPlayer::play(event);
}

void GameLogic::removeRadarObject(ObjectID id)
{
	const RadarObjectLifecycle event{RadarObjectLifecycle::Kind::Remove, id};
	if (buffersClientEvents())
		m_clientEvents->append(event);
	else
		LogicEventPlayer::play(event);
}

void GameLogic::refreshRadarObject(ObjectID id)
{
	const RadarObjectLifecycle event{RadarObjectLifecycle::Kind::Refresh, id};
	if (buffersClientEvents())
		m_clientEvents->append(event);
	else
		LogicEventPlayer::play(event);
}

void GameLogic::notifyUIObjectChangedTeam(ObjectID id, Int oldPlayerIndex, Int newPlayerIndex)
{
	const UIObjectChangedTeam event{id, oldPlayerIndex, newPlayerIndex};
	if (buffersClientEvents())
		m_clientEvents->append(event);
	else
		LogicEventPlayer::play(event);
}

void GameLogic::recordShroudDelta(Int cellX, Int cellY, Int playerIndex, CellShroudStatus level)
{
	const ShroudCellDelta delta{cellX, cellY, playerIndex, level};
	if (buffersClientEvents())
	{
		m_clientEvents->appendShroudDelta(delta);
	}
	else
	{
		ShroudDeltaBatch batch;
		batch.clearFirst = FALSE;
		batch.deltas.push_back(delta);
		LogicEventPlayer::play(batch);
	}
}

void GameLogic::postShroudDeltaBatch(const ShroudDeltaBatch& batch)
{
	if (buffersClientEvents())
		m_clientEvents->append(batch);
	else
		LogicEventPlayer::play(batch);
}

void GameLogic::notifyBridgeChanged()
{
	const BridgeChangedEvent event{};
	if (buffersClientEvents() || isLoadingMap() || isLoadingSave())
		m_clientEvents->append(event);
	else
		LogicEventPlayer::play(event);
}

void GameLogic::notifyCameraAreaConstraintRecalc()
{
	const CameraAreaConstraintRecalcEvent event{};
	if (buffersClientEvents() || isLoadingMap() || isLoadingSave())
		m_clientEvents->append(event);
	else
		LogicEventPlayer::play(event);
}

void GameLogic::setDrawableStealthLook(ObjectID id, StealthLookType look)
{
	const DrawableStealthLook stealth{id, look, FALSE, 0.0f, 0.0f, 0};
	if (buffersClientEvents())
		m_clientEvents->append(stealth);
	else
		LogicEventPlayer::play(stealth);
}

void GameLogic::setDrawableStealthLook(ObjectID id, StealthLookType look, Real waveMinimum, Real waveMaximum, UnsignedInt waveFrames)
{
	const DrawableStealthLook stealth{id, look, TRUE, waveMinimum, waveMaximum, waveFrames};
	if (buffersClientEvents())
		m_clientEvents->append(stealth);
	else
		LogicEventPlayer::play(stealth);
}

void GameLogic::setDrawableEffectiveOpacity(ObjectID id, Real pulseFactor, Real explicitOpacity)
{
	const DrawableEffectiveOpacity opacity{id, pulseFactor, explicitOpacity};
	if (buffersClientEvents())
		m_clientEvents->append(opacity);
	else
		LogicEventPlayer::play(opacity);
}

void GameLogic::setDrawableSecondMaterialPassOpacity(ObjectID id, Real opacity)
{
	const DrawableSecondMaterialPassOpacity pass{id, opacity};
	if (buffersClientEvents())
		m_clientEvents->append(pass);
	else
		LogicEventPlayer::play(pass);
}

void GameLogic::deselectObjectUI(ObjectID id)
{
	const UIDeselectObject deselect{id};
	if (buffersClientEvents())
		m_clientEvents->append(deselect);
	else
		LogicEventPlayer::play(deselect);
}

void GameLogic::transferFirstSelection(ObjectID fromID, ObjectID toID)
{
	const UITransferSelection transfer{fromID, toID, UISelectionTransferKind::First};
	if (buffersClientEvents())
		m_clientEvents->append(transfer);
	else
		LogicEventPlayer::play(transfer);
}

void GameLogic::transferSelectionToContainer(ObjectID riderID, ObjectID containerID)
{
	const UITransferSelection transfer{riderID, containerID, UISelectionTransferKind::ToContainer};
	if (buffersClientEvents())
		m_clientEvents->append(transfer);
	else
		LogicEventPlayer::play(transfer);
}

void GameLogic::transferSelectionFromContainer(ObjectID containerID, ObjectID riderID)
{
	const UITransferSelection transfer{containerID, riderID, UISelectionTransferKind::FromContainer};
	if (buffersClientEvents())
		m_clientEvents->append(transfer);
	else
		LogicEventPlayer::play(transfer);
}

void GameLogic::syncGroupSelection(ObjectID ownerID, const std::vector<ObjectID>& memberIDs)
{
	const UISyncGroupSelection sync{ownerID, memberIDs};
	if (buffersClientEvents())
		m_clientEvents->append(sync);
	else
		LogicEventPlayer::play(sync);
}

void GameLogic::shakeCamera(UnsignedInt intensity)
{
	const CameraShakeEvent shake{intensity};
	if (buffersClientEvents())
		m_clientEvents->append(shake);
	else
		LogicEventPlayer::play(shake);
}

void GameLogic::copyDrawableShroudStatus(DrawableID targetDrawableID, ObjectID sourceObjectID)
{
	const DrawableCopyShroudStatus shroud{targetDrawableID, sourceObjectID};
	if (buffersClientEvents())
		m_clientEvents->append(shroud);
	else
		LogicEventPlayer::play(shroud);
}

void GameLogic::setDrawableModelConditions(const DrawableModelConditions& change)
{
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::applyDrawablePendingModelConditions(ObjectID id)
{
	const DrawableApplyPendingModelConditions apply{id};
	if (buffersClientEvents())
		m_clientEvents->append(apply);
	else
		LogicEventPlayer::play(apply);
}

void GameLogic::setDrawableWeaponTiming(ObjectID id, UnsignedInt frames)
{
	const DrawableWeaponTiming timing{id, frames};
	if (buffersClientEvents())
		m_clientEvents->append(timing);
	else
		LogicEventPlayer::play(timing);
}

void GameLogic::setDrawableSupplyStatus(ObjectID id, Int maxSupply, Int currentSupply)
{
	const DrawableSupplyStatus supply{id, maxSupply, currentSupply};
	if (buffersClientEvents())
		m_clientEvents->append(supply);
	else
		LogicEventPlayer::play(supply);
}

void GameLogic::setDrawableSelectable(ObjectID id, Bool selectable)
{
	const DrawableSelectable change{id, selectable};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::setDrawableInstanceScale(ObjectID id, Real scale)
{
	const DrawableInstanceScale change{id, scale};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::notifyDrawableChangedTeam(ObjectID id)
{
	const DrawableChangedTeam change{id};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::setDrawableEmoticon(ObjectID id, const AsciiString& name, Int frames)
{
	const DrawableEmoticon emoticon{id, name, frames};
	if (buffersClientEvents())
		m_clientEvents->append(emoticon);
	else
		LogicEventPlayer::play(emoticon);
}

void GameLogic::flashDrawable(ObjectID id, Color color, Int count)
{
	const DrawableFlash flash{id, color, count};
	if (buffersClientEvents())
		m_clientEvents->append(flash);
	else
		LogicEventPlayer::play(flash);
}

void GameLogic::startDrawableOclFade(ObjectID id, UnsignedInt frames, Bool fadeIn, Bool fadeOut, Bool horde)
{
	const DrawableOclFade fade{id, frames, fadeIn, fadeOut, horde};
	if (buffersClientEvents())
		m_clientEvents->append(fade);
	else
		LogicEventPlayer::play(fade);
}

void GameLogic::inheritDrawableOclFadeIn(ObjectID id, ObjectID parentID)
{
	const DrawableOclFadeInherit inherit{id, parentID};
	if (buffersClientEvents())
		m_clientEvents->append(inherit);
	else
		LogicEventPlayer::play(inherit);
}

void GameLogic::setDrawableImpactFXTrigger(ObjectID id, RetailDamageFXTrigger trigger)
{
	const DrawableImpactFXTrigger impact{id, trigger};
	if (buffersClientEvents())
		m_clientEvents->append(impact);
	else
		LogicEventPlayer::play(impact);
}

void GameLogic::controlDrawableAmbientSound(const DrawableAmbientSound& sound)
{
	if (buffersClientEvents())
		m_clientEvents->append(sound);
	else
		LogicEventPlayer::play(sound);
}

void GameLogic::setDrawableCaption(DrawableID id, const UnicodeString& text)
{
	const DrawableCaption caption{id, text};
	if (buffersClientEvents())
		m_clientEvents->append(caption);
	else
		LogicEventPlayer::play(caption);
}

void GameLogic::releaseDrawablePassenger(const DrawablePassengerRelease& release)
{
	if (buffersClientEvents())
		m_clientEvents->append(release);
	else
		LogicEventPlayer::play(release);
}

void GameLogic::interpolateDrawablePosition(ObjectID id, const Coord3D& previous, const Coord3D& destination, UnsignedInt duration)
{
	const DrawablePositionSpan span{id, previous, destination, duration};
	if (buffersClientEvents())
		m_clientEvents->append(span);
	else
		LogicEventPlayer::play(span);
}

void GameLogic::setAudioVolume(Real volume, AudioAffect affect)
{
	const AudioSetVolume change{volume, affect};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::setAudioEventEnabled(const AsciiString& name, Bool enable)
{
	const AudioEventEnabled enabled{name, enable};
	if (buffersClientEvents())
		m_clientEvents->append(enabled);
	else
		LogicEventPlayer::play(enabled);
}

void GameLogic::removeDisabledAudioEvents()
{
	const AudioRemoveDisabled removal{};
	if (buffersClientEvents())
		m_clientEvents->append(removal);
	else
		LogicEventPlayer::play(removal);
}

void GameLogic::pauseAudio(AudioAffect affect, Bool pause)
{
	const AudioPause change{affect, pause};
	if (buffersClientEvents())
		m_clientEvents->append(change);
	else
		LogicEventPlayer::play(change);
}

void GameLogic::controlScriptAudio(const AudioScriptMusic& command)
{
	if (buffersClientEvents())
		m_clientEvents->append(command);
	else
		LogicEventPlayer::play(command);
}

void GameLogic::updateAudio()
{
	const AudioUpdate update;
	if (buffersClientEvents())
		m_clientEvents->append(update);
	else
		LogicEventPlayer::play(update);
}

void GameLogic::addAudioEventInfo(DynamicAudioEventInfo* info)
{
	const AudioEventInfoAdd add{info};
	if (buffersClientEvents())
		m_clientEvents->append(add);
	else
		LogicEventPlayer::play(add);
}

void GameLogic::postRadarCommand(const RadarCommand& command)
{
	if (buffersClientEvents())
		m_clientEvents->append(command);
	else
		LogicEventPlayer::play(command);
}

void GameLogic::postGameWindowCommand(const GameWindowCommand& command)
{
	if (buffersClientEvents())
		m_clientEvents->append(command);
	else
		LogicEventPlayer::play(command);
}

void GameLogic::playSharedSound(const AudioEventRTS& shared)
{
	if (buffersClientEvents())
		m_clientEvents->append(SharedSoundPlay{shared, &shared});
	else
		LogicEventPlayer::play(shared);
}

void GameLogic::postControlBarCommand(const ControlBarCommand& command)
{
	if (buffersClientEvents())
		m_clientEvents->append(command);
	else
		LogicEventPlayer::play(command);
}

void GameLogic::postInGameUIFeedback(const InGameUIFeedback& feedback)
{
	if (buffersClientEvents())
		m_clientEvents->append(feedback);
	else
		LogicEventPlayer::play(feedback);
}

void GameLogic::postGameClientCommand(const GameClientCommand& command)
{
	if (buffersClientEvents())
		m_clientEvents->append(command);
	else
		LogicEventPlayer::play(command);
}

void GameLogic::postDisplayCommand(const DisplayCommand& command)
{
	if (buffersClientEvents())
		m_clientEvents->append(command);
	else
		LogicEventPlayer::play(command);
}

void GameLogic::postTerrainVisualCommand(const TerrainVisualCommand& command)
{
	if (buffersClientEvents())
		m_clientEvents->append(command);
	else
		LogicEventPlayer::play(command);
}
