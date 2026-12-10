#include "PreRTS.h"

#include "Common/DynamicAudioEventInfo.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/RetailScriptAudio.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/LookAtXlat.h"
#include "GameClient/Mouse.h"
#include "Common/GlobalData.h"
#include "GameClient/Eva.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/WindowLayout.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/RetailEva.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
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
	if (spawn.systemLifetime)
		system->setSystemLifetime(*spawn.systemLifetime);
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
	Object* object = TheGameLogic->findObjectByID(destroy.objectID);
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

void LogicEventPlayer::play(const DrawableTerrainDecal& decal)
{
	Object* object = TheGameLogic->findObjectByID(decal.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setTerrainDecal(decal.type);
}

void LogicEventPlayer::play(const DrawableTerrainDecalSize& size)
{
	Object* object = TheGameLogic->findObjectByID(size.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setTerrainDecalSize(size.x, size.y);
}

void LogicEventPlayer::play(const DrawableTerrainDecalFade& fade)
{
	Object* object = TheGameLogic->findObjectByID(fade.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setTerrainDecalFadeTarget(fade.target, fade.rate);
}

void LogicEventPlayer::play(const DrawableFlashAsSelected& flash)
{
	Object* object = TheGameLogic->findObjectByID(flash.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->flashAsSelected(flash.color ? &*flash.color : nullptr);
}

void LogicEventPlayer::play(const DrawableOpacity& opacity)
{
	Object* object = TheGameLogic->findObjectByID(opacity.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setDrawableOpacity(opacity.opacity);
}

void LogicEventPlayer::play(const DrawableHidden& hidden)
{
	Object* object = TheGameLogic->findObjectByID(hidden.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setDrawableHidden(hidden.hidden);
}

void LogicEventPlayer::play(const DrawableHideIfHidden& hide)
{
	Object* object = TheGameLogic->findObjectByID(hide.objectID);
	const Object* source = TheGameLogic->findObjectByID(hide.sourceID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable && source)
		drawable->hideIfHidden(source->getDrawable());
}

void LogicEventPlayer::play(const DrawableShowSubObject& subObject)
{
	Object* object = TheGameLogic->findObjectByID(subObject.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (!drawable)
		return;
	if (subObject.currentModelOnly)
		drawable->showSubObjectForCurrentModel(subObject.name, subObject.show);
	else
		drawable->showSubObject(subObject.name, subObject.show, subObject.fadeFrames, subObject.waitFrames);
}

void LogicEventPlayer::play(const DrawableUpdateSubObjects& update)
{
	Object* object = TheGameLogic->findObjectByID(update.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->updateSubObjects();
}

void LogicEventPlayer::play(const DrawableInstanceTranslation& translation)
{
	Object* object = TheGameLogic->findObjectByID(translation.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setInstanceTranslation(Vector3(translation.translation.x, translation.translation.y, translation.translation.z));
}

void LogicEventPlayer::play(const DrawableInstanceYawPitch& yawPitch)
{
	Object* object = TheGameLogic->findObjectByID(yawPitch.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setInstanceYawPitch(yawPitch.yaw, yawPitch.pitch);
}

void LogicEventPlayer::play(const DrawableShadowsEnabled& shadows)
{
	Object* object = TheGameLogic->findObjectByID(shadows.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setShadowsEnabled(shadows.enable);
}

void LogicEventPlayer::play(const DrawableIndicatorColor& indicator)
{
	Object* object = TheGameLogic->findObjectByID(indicator.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setIndicatorColor(indicator.color);
}

void LogicEventPlayer::play(const DrawableBodyDamageStateChange& damageState)
{
	Object* object = TheGameLogic->findObjectByID(damageState.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->reactToBodyDamageStateChange(damageState.newState);
}

void LogicEventPlayer::play(const DrawableGeometryChange& geometry)
{
	Object* object = TheGameLogic->findObjectByID(geometry.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->reactToGeometryChange();
}

void LogicEventPlayer::play(const DrawableAnimationLoopDuration& anim)
{
	Object* object = TheGameLogic->findObjectByID(anim.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setAnimationLoopDuration(anim.numFrames);
}

void LogicEventPlayer::play(const DrawableAnimationCompletionTime& anim)
{
	Object* object = TheGameLogic->findObjectByID(anim.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setAnimationCompletionTime(anim.numFrames);
}

void LogicEventPlayer::play(const DrawableAnimationFrame& anim)
{
	Object* object = TheGameLogic->findObjectByID(anim.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setAnimationFrame(anim.frame);
}

void LogicEventPlayer::play(const FloatingTextEvent& text)
{
	if (TheInGameUI)
		TheInGameUI->addFloatingText(text.text, &text.position, text.color);
}

void LogicEventPlayer::play(const DrawableAmbientSoundEnabled& ambient)
{
	Object* object = TheGameLogic->findObjectByID(ambient.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->enableAmbientSoundFromScript(ambient.enable);
}

void LogicEventPlayer::play(const AudioPauseAmbient& pause)
{
	if (TheAudio)
		TheAudio->pauseAmbient(pause.pausing);
}

void LogicEventPlayer::play(const AudioStopHandle& stop)
{
	if (TheAudio)
		TheAudio->removeAudioEvent(TheAudio->resolveLogicHandle(stop.handle));
}

void LogicEventPlayer::play(const AudioLoopStart& loop)
{
	if (TheAudio)
		TheAudio->startLogicLoop(loop.token, loop.sound);
}

void LogicEventPlayer::play(const AudioLoopStop& loop)
{
	if (TheAudio)
		TheAudio->stopLogicLoop(loop.token);
}

void LogicEventPlayer::play(const AudioStopNamed& stop)
{
	if (TheAudio)
		TheAudio->removeAudioEvent(stop.eventName);
}

void LogicEventPlayer::play(const AudioVolumeOverride& volume)
{
	if (TheAudio)
		TheAudio->setAudioEventVolumeOverride(volume.eventName, volume.volume);
}

void LogicEventPlayer::play(const ControlBarMarkUIDirty& dirty)
{
	if (!TheControlBar)
		return;
	if (dirty.onlyIfSelected == INVALID_ID)
	{
		TheControlBar->markUIDirty();
		return;
	}
	const Object* object = TheGameLogic->findObjectByID(dirty.onlyIfSelected);
	if (object)
		TheControlBar->markUIDirtyIfSelected(object->getDrawable());
}

void LogicEventPlayer::play(const InGameUIMessage& message)
{
	if (!TheInGameUI)
		return;
	if (message.label.isNotEmpty())
		TheInGameUI->message(message.label);
	else
		TheInGameUI->messageNoFormat(message.text);
}

void LogicEventPlayer::play(const RadarCreateEvent& radar)
{
	if (!TheRadar)
		return;
	if (radar.tryOnly)
		TheRadar->tryEvent(radar.type, &radar.position);
	else
		TheRadar->createEvent(&radar.position, radar.type);
}

void LogicEventPlayer::play(const StealthDetectionFeedback& feedback)
{
	if (rts::getObservedOrLocalPlayer()->getPlayerIndex() != feedback.observingPlayerIndex)
		return;
	if (feedback.throttleRadar)
	{
		if (!TheRadar->tryEvent(feedback.radarType, &feedback.position))
			return;
	}
	else
		TheRadar->createEvent(&feedback.position, feedback.radarType);
	TheAudio->addAudioEvent(&feedback.sound);
	TheInGameUI->messageNoFormat(feedback.text);
	if (feedback.hasEva && TheEva)
		TheEva->setShouldPlay(feedback.eva);
}

void LogicEventPlayer::play(const ScriptUiCommand& command)
{
	using Kind = ScriptUiCommand::Kind;
	switch (command.kind)
	{
	case Kind::PopupMessage:
		TheInGameUI->popupMessage(command.name, command.x, command.y, command.width, command.flag, FALSE);
		break;
	case Kind::PlayMovieFullScreen:
		TheDisplay->playMovie(command.name);
		break;
	case Kind::PlayMovieFullScreenCancelable:
		if (TheDisplay)
			TheDisplay->playMovie(command.name, command.flag);
		break;
	case Kind::PlayMovieRadar:
		TheInGameUI->playMovie(command.name);
		break;
	case Kind::MilitarySubtitle:
		TheInGameUI->militarySubtitle(command.name, command.x);
		break;
	case Kind::SetScriptUiHidden:
		if (TheInGameUI)
			TheInGameUI->setScriptUiHidden(command.flag);
		break;
	case Kind::DeselectAll:
		if (TheInGameUI)
			TheInGameUI->deselectAllDrawables();
		break;
	case Kind::SetBorderShroud:
		TheDisplay->setBorderShroudLevel(command.flag ? TheGlobalData->m_shroudAlpha : TheGlobalData->m_clearAlpha);
		break;
	case Kind::SetSuperweaponDisplayEnabled:
		TheInGameUI->setSuperweaponDisplayEnabledByScript(command.flag);
		break;
	case Kind::HideObjectSuperweaponDisplay:
		if (Object* object = TheGameLogic->findObjectByID(command.objectID))
			TheInGameUI->hideObjectSuperweaponDisplayByScript(object);
		break;
	case Kind::ShowObjectSuperweaponDisplay:
		if (Object* object = TheGameLogic->findObjectByID(command.objectID))
			TheInGameUI->showObjectSuperweaponDisplayByScript(object);
		break;
	case Kind::AddNamedTimer:
		TheInGameUI->addNamedTimer(command.name, command.label, command.flag);
		break;
	case Kind::RemoveNamedTimer:
		TheInGameUI->removeNamedTimer(command.name);
		break;
	case Kind::ShowNamedTimerDisplay:
		TheInGameUI->showNamedTimerDisplay(command.flag);
		break;
	case Kind::DisableInput:
		TheInGameUI->setInputEnabled(false);
		TheMouse->setVisibility(false);
		TheInGameUI->deselectAllDrawables();
		TheInGameUI->clearAttackMoveToMode();
		TheInGameUI->setWaypointMode(FALSE);
		TheControlBar->deleteBuildTooltipLayout();
		TheLookAtTranslator->resetModes();
		break;
	case Kind::EnableInput:
		TheInGameUI->setInputEnabled(true);
		TheMouse->setVisibility(true);
		break;
	case Kind::SetCinematicText:
		TheDisplay->setCinematicText(command.name);
		break;
	case Kind::SetCinematicFont:
		TheDisplay->setCinematicFont(TheFontLibrary->getFont(command.name, TheGlobalLanguageData->adjustFontSize(command.x), command.flag));
		break;
	case Kind::SetCinematicFrames:
		TheDisplay->setCinematicTextFrames(command.x);
		break;
	case Kind::SelectOnly:
		if (Object* object = TheGameLogic->findObjectByID(command.objectID))
		{
			TheInGameUI->deselectAllDrawables();
			TheInGameUI->selectDrawable(object->getDrawable());
		}
		break;
	case Kind::SetWorldLight:
		if (TheGameClient)
			TheGameClient->setScriptWorldLight(command.color, command.amount);
		break;
	case Kind::RestoreWorldLight:
		if (TheGameClient)
			TheGameClient->setScriptWorldLight(GameClient::defaultWorldLight, command.amount);
		break;
	case Kind::CameoFlash:
		if (TheControlBar)
		{
			const CommandButton* button = TheControlBar->findCommandButton(command.name);
			if (button)
			{
				button->setFlashCount(command.x);
				TheControlBar->setFlash(TRUE);
			}
			else
			{
				DEBUG_CRASH(("ScriptActions::doCameoFlash can't find AsciiString cameoflash"));
			}
		}
		break;
	}
}

void LogicEventPlayer::play(const ScriptCameraCommand& camera)
{
	using Kind = ScriptCameraCommand::Kind;
	View* view = TheTacticalView;
	if (!view)
		return;
	Coord3D position = camera.position;
	switch (camera.kind)
	{
	case Kind::Follow:
		view->setCameraLock(camera.objectID);
		if (camera.flag)
			view->snapToCameraLock();
		view->setSnapMode(View::LOCK_FOLLOW, 0.0f);
		break;
	case Kind::Unfollow:
		view->setCameraLock(INVALID_ID);
		break;
	case Kind::MoveTo:
		view->moveCameraTo(&position, camera.duration, camera.stutter, camera.flag, camera.easeIn, camera.easeOut);
		break;
	case Kind::Zoom:
		view->zoomCamera(camera.amount, camera.duration, camera.easeIn, camera.easeOut);
		break;
	case Kind::Pitch:
		view->pitchCamera(camera.amount, camera.duration, camera.easeIn, camera.easeOut);
		break;
	case Kind::LookToward:
		view->cameraModLookToward(&position);
		break;
	case Kind::FinalLookToward:
		view->cameraModFinalLookToward(&position);
		break;
	case Kind::MoveToSelection:
	{
		Int count = 0;
		Coord3D destination{};
		for (Drawable* d = TheGameClient->firstDrawable(); d; d = d->getNextDrawable())
		{
			if (d->isSelected())
			{
				const Coord3D pos = *d->getPosition();
				destination.x += pos.x;
				destination.y += pos.y;
				destination.z += pos.z;
				count++;
			}
		}
		if (count)
		{
			destination.z /= count;
			destination.x /= count;
			destination.y /= count;
			view->cameraModFinalMoveTo(&destination);
		}
		break;
	}
	case Kind::Reset:
		view->resetCamera(&position, camera.duration, camera.easeIn, camera.easeOut);
		break;
	case Kind::Rotate:
		view->rotateCamera(camera.amount, camera.duration, camera.easeIn, camera.easeOut);
		break;
	case Kind::RotateTowardObject:
		view->rotateCameraTowardObject(camera.objectID, camera.duration, camera.hold, camera.easeIn, camera.easeOut);
		break;
	case Kind::RotateTowardPosition:
		view->rotateCameraTowardPosition(&position, camera.duration, camera.easeIn, camera.easeOut, camera.flag);
		break;
	case Kind::MoveAlongWaypointPath:
		for (Waypoint* way = TheTerrainLogic->getFirstWaypoint(); way; way = way->getNext())
		{
			if (way->getName() == camera.waypointName)
			{
				view->moveCameraAlongWaypointPath(way, camera.duration, camera.stutter, camera.flag, camera.easeIn, camera.easeOut);
				break;
			}
		}
		break;
	case Kind::FreezeTime:
		view->cameraModFreezeTime();
		break;
	case Kind::FreezeAngle:
		view->cameraModFreezeAngle();
		break;
	case Kind::FinalZoom:
		view->cameraModFinalZoom(camera.amount, camera.easeIn, camera.easeOut);
		break;
	case Kind::FinalPitch:
		view->cameraModFinalPitch(camera.amount, camera.easeIn, camera.easeOut);
		break;
	case Kind::FinalTimeMultiplier:
		view->cameraModFinalTimeMultiplier(camera.count);
		break;
	case Kind::RollingAverage:
		view->cameraModRollingAverage(camera.count);
		break;
	case Kind::TimeMultiplier:
		view->setTimeMultiplier(camera.count);
		break;
	case Kind::Tether:
		view->setCameraLock(camera.objectID);
		if (camera.flag)
			view->snapToCameraLock();
		view->setSnapMode(View::LOCK_TETHER, camera.amount);
		break;
	case Kind::SetDefaultView:
		view->setCameraHeightAboveGroundLimitsToDefault(camera.easeIn);
		view->setPitch(camera.amount);
		view->setAngle(camera.hold);
		break;
	case Kind::EnableSlaveMode:
		view->cameraEnableSlaveMode(camera.waypointName, camera.secondName);
		break;
	case Kind::DisableSlaveMode:
		view->cameraDisableSlaveMode();
		break;
	case Kind::Shake:
		view->Add_Camera_Shake(position, camera.amount, camera.duration, camera.hold);
		break;
	case Kind::GuardBandBias:
	{
		Coord2D bias = { camera.amount, camera.hold };
		view->setGuardBandBias(&bias);
		break;
	}
	case Kind::ClipDepthMultiplier:
		view->setClipDepthMultiplier(camera.amount);
		break;
	case Kind::RestrictToArea:
		view->setScriptCameraArea(camera.waypointName, camera.areaPoints);
		break;
	case Kind::ForceRedraw:
		view->forceRedraw();
		break;
	case Kind::MotionBlurJump:
	{
		Bool passed = FALSE;
		if (view->setViewFilter(FT_VIEW_MOTION_BLUR_FILTER))
		{
			passed = TRUE;
			const FilterModes mode = camera.flag ? FM_VIEW_MB_IN_AND_OUT_SATURATE : FM_VIEW_MB_IN_AND_OUT_ALPHA;
			if (!view->setViewFilterMode(mode))
			{
				view->setViewFilter(FT_NULL_FILTER);
				passed = FALSE;
			}
			if (passed)
			{
				view->setUserControlled(false);
				view->setViewFilterPos(&position);
			}
		}
		if (!passed)
		{
			view->setUserControlled(false);
			view->lookAt(&position);
		}
		break;
	}
	case Kind::MotionBlur:
		if (view->setViewFilter(FT_VIEW_MOTION_BLUR_FILTER))
		{
			const Bool zoomIn = camera.count != 0;
			const FilterModes mode = camera.flag
				? (zoomIn ? FM_VIEW_MB_IN_SATURATE : FM_VIEW_MB_OUT_SATURATE)
				: (zoomIn ? FM_VIEW_MB_IN_ALPHA : FM_VIEW_MB_OUT_ALPHA);
			if (!view->setViewFilterMode(mode))
				view->setViewFilter(FT_NULL_FILTER);
		}
		break;
	case Kind::MotionBlurFollow:
		view->setViewFilterMode(static_cast<FilterModes>(FM_VIEW_MB_PAN_ALPHA + camera.count));
		view->setViewFilter(FT_VIEW_MOTION_BLUR_FILTER);
		break;
	case Kind::MotionBlurEndFollow:
		view->setViewFilterMode(FM_VIEW_MB_END_PAN_ALPHA);
		view->setViewFilter(FT_VIEW_MOTION_BLUR_FILTER);
		break;
	case Kind::BlackWhiteMode:
		if (camera.flag)
		{
			view->setViewFilterMode(FM_VIEW_BW_BLACK_AND_WHITE);
			view->setViewFilter(FT_VIEW_BW_FILTER);
			view->setFadeParameters(camera.count, 1);
		}
		else if (view->getViewFilterType() == FT_VIEW_BW_FILTER)
		{
			view->setFadeParameters(camera.count, -1);
		}
		break;
	case Kind::UserSetPosition:
		view->userSetPosition(position);
		break;
	case Kind::UserSetAngle:
		view->userSetAngle(camera.amount);
		break;
	case Kind::UserSetPitch:
		view->userSetPitch(camera.amount);
		break;
	case Kind::UserSetZoom:
		view->userSetZoom(camera.amount);
		break;
	case Kind::UserStopScroll:
	{
		const Coord2D scroll = {0, 0};
		view->userScrollBy(&scroll);
		break;
	}
	case Kind::SetUserControlled:
		view->setUserControlled(camera.flag);
		break;
	case Kind::Set3DCameraLookAt:
		view->set3DCameraLookAt(position, camera.direction, camera.amount);
		break;
	case Kind::LockUserControlUntilFrame:
		view->lockUserControlUntilFrame(static_cast<UnsignedInt>(camera.count));
		break;
	case Kind::HeightLimitsToDefault:
		view->setCameraHeightAboveGroundLimitsToDefault();
		break;
	case Kind::AngleToDefault:
		view->setAngleToDefault();
		break;
	case Kind::PitchToDefault:
		view->setPitchToDefault();
		break;
	case Kind::ZoomToDefault:
		view->setZoomToDefault();
		break;
	case Kind::ZoomToMax:
		view->setZoomToMax();
		break;
	case Kind::LookAt:
		view->lookAt(&position);
		break;
	case Kind::InitHeightForMap:
		view->initHeightForMap();
		break;
	case Kind::SetOkToAdjustHeight:
		view->setOkToAdjustHeight(camera.flag);
		break;
	}
}

void LogicEventPlayer::play(const RadarObjectEvent& radar)
{
	if (!TheRadar)
		return;
	const Object* object = TheGameLogic->findObjectByID(radar.objectID);
	if (!object)
		return;
	if (radar.infiltration)
		TheRadar->tryInfiltrationEvent(object);
	else
		TheRadar->tryUnderAttackEvent(object);
}

void LogicEventPlayer::play(const RadarObjectLifecycle& radar)
{
	if (!TheRadar)
		return;
	using Kind = RadarObjectLifecycle::Kind;
	switch (radar.kind)
	{
	case Kind::Add:
		if (Object* object = TheGameLogic->findObjectByID(radar.objectID))
			TheRadar->addObject(object);
		break;
	case Kind::Remove:
		TheRadar->removeObjectByID(radar.objectID);
		break;
	case Kind::Refresh:
		if (Object* object = TheGameLogic->findObjectByID(radar.objectID))
		{
			TheRadar->removeObjectByID(radar.objectID);
			TheRadar->addObject(object);
		}
		break;
	}
}

void LogicEventPlayer::play(const UIObjectChangedTeam& teamChange)
{
	if (!TheInGameUI)
		return;
	if (Object* object = TheGameLogic->findObjectByID(teamChange.objectID))
		TheInGameUI->objectChangedTeam(object, teamChange.oldPlayerIndex, teamChange.newPlayerIndex);
}

void LogicEventPlayer::play(const ShroudDeltaBatch& batch)
{
	if (batch.clearFirst)
	{
		if (TheDisplay)
			TheDisplay->clearShroud();
		if (TheRadar)
			TheRadar->clearShroud();
	}
	if (batch.deltas.empty())
		return;
	const Player* observed = rts::getObservedOrLocalPlayer();
	if (!observed)
		return;
	const Int localIndex = observed->getPlayerIndex();
	if (TheRadar)
		TheRadar->beginSetShroudLevel();
	for (const ShroudCellDelta& delta : batch.deltas)
	{
		if (delta.playerIndex != localIndex)
			continue;
		if (TheDisplay)
			TheDisplay->setShroudLevel(delta.cellX, delta.cellY, delta.level);
		if (TheRadar)
			TheRadar->setShroudLevel(delta.cellX, delta.cellY, delta.level);
	}
	if (TheRadar)
		TheRadar->endSetShroudLevel();
}

void LogicEventPlayer::play(const BridgeChangedEvent&)
{
	if (TheTacticalView)
		TheTacticalView->onBridgeChanged();
}

void LogicEventPlayer::play(const CameraAreaConstraintRecalcEvent&)
{
	if (TheTacticalView)
		TheTacticalView->forceCameraAreaConstraintRecalc();
}

void LogicEventPlayer::play(const DrawableStealthLook& stealth)
{
	Object* object = TheGameLogic->findObjectByID(stealth.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (!drawable)
		return;
	if (stealth.hasWave)
		drawable->setStealthLook(stealth.look, stealth.waveMinimum, stealth.waveMaximum, stealth.waveFrames);
	else
		drawable->setStealthLook(stealth.look);
}

void LogicEventPlayer::play(const DrawableEffectiveOpacity& opacity)
{
	Object* object = TheGameLogic->findObjectByID(opacity.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setEffectiveOpacity(opacity.pulseFactor, opacity.explicitOpacity);
}

void LogicEventPlayer::play(const DrawableSecondMaterialPassOpacity& opacity)
{
	Object* object = TheGameLogic->findObjectByID(opacity.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setSecondMaterialPassOpacity(opacity.opacity);
}

void LogicEventPlayer::play(const UIDeselectObject& deselect)
{
	if (!TheInGameUI)
		return;
	Object* object = TheGameLogic->findObjectByID(deselect.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		TheInGameUI->deselectDrawable(drawable);
}

void LogicEventPlayer::play(const UITransferSelection& transfer)
{
	if (!TheInGameUI)
		return;
	Object* from = TheGameLogic->findObjectByID(transfer.fromID);
	Object* to = TheGameLogic->findObjectByID(transfer.toID);
	Drawable* fromDraw = from ? from->getDrawable() : nullptr;
	Drawable* toDraw = to ? to->getDrawable() : nullptr;
	if (!fromDraw || !toDraw)
		return;
	switch (transfer.kind)
	{
		case UISelectionTransferKind::First:
			TheInGameUI->transferFirstSelection(fromDraw, toDraw);
			break;
		case UISelectionTransferKind::ToContainer:
			TheInGameUI->transferSelectionToContainer(fromDraw, toDraw);
			break;
		case UISelectionTransferKind::FromContainer:
			TheInGameUI->transferSelectionFromContainer(fromDraw, toDraw);
			break;
	}
}

void LogicEventPlayer::play(const UISyncGroupSelection& sync)
{
	if (!TheInGameUI)
		return;
	Object* owner = TheGameLogic->findObjectByID(sync.ownerID);
	Drawable* ownerDraw = owner ? owner->getDrawable() : nullptr;
	if (!ownerDraw)
		return;
	std::vector<Drawable*> memberDraws;
	memberDraws.reserve(sync.memberIDs.size());
	for (ObjectID id : sync.memberIDs)
	{
		Object* member = TheGameLogic->findObjectByID(id);
		if (member && member->getDrawable())
			memberDraws.push_back(member->getDrawable());
	}
	TheInGameUI->syncGroupSelection(ownerDraw, memberDraws);
}

void LogicEventPlayer::play(const CameraShakeEvent& shake)
{
	if (!TheTacticalView)
		return;
	Coord3D pos = TheTacticalView->getPosition();
	TheTacticalView->shake(&pos, static_cast<View::CameraShakeType>(shake.intensity));
}

void LogicEventPlayer::play(const DrawableCopyShroudStatus& shroud)
{
	if (!TheGameClient)
		return;
	Drawable* target = TheGameClient->findDrawableByID(shroud.targetDrawableID);
	const Object* source = TheGameLogic->findObjectByID(shroud.sourceObjectID);
	if (target && source)
		target->copyShroudStatusFrom(source->getDrawable());
}

void LogicEventPlayer::play(const DrawableModelConditions& change)
{
	Object* object = TheGameLogic->findObjectByID(change.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (!drawable)
		return;
	switch (change.kind)
	{
	case DrawableModelConditions::Kind::SetState:
		drawable->setModelConditionState(change.setState);
		break;
	case DrawableModelConditions::Kind::ClearState:
		drawable->clearModelConditionState(change.clearState);
		break;
	case DrawableModelConditions::Kind::ClearAndSetState:
		drawable->clearAndSetModelConditionState(change.clearState, change.setState);
		break;
	case DrawableModelConditions::Kind::SetFlags:
		drawable->setModelConditionFlags(change.set);
		break;
	case DrawableModelConditions::Kind::ClearFlags:
		drawable->clearModelConditionFlags(change.clear);
		break;
	case DrawableModelConditions::Kind::ClearAndSetFlags:
		drawable->clearAndSetModelConditionFlags(change.clear, change.set);
		break;
	}
}

void LogicEventPlayer::play(const DrawableApplyPendingModelConditions& apply)
{
	Object* object = TheGameLogic->findObjectByID(apply.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->applyPendingModelConditions();
}

void LogicEventPlayer::play(const DrawableWeaponTiming& timing)
{
	Object* object = TheGameLogic->findObjectByID(timing.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setWeaponTimingDuration(timing.frames);
}

void LogicEventPlayer::play(const DrawableSupplyStatus& supply)
{
	Object* object = TheGameLogic->findObjectByID(supply.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->updateDrawableSupplyStatus(supply.maxSupply, supply.currentSupply);
}

void LogicEventPlayer::play(const DrawableSelectable& selectable)
{
	Object* object = TheGameLogic->findObjectByID(selectable.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setSelectable(selectable.selectable);
}

void LogicEventPlayer::play(const DrawableInstanceScale& scale)
{
	Object* object = TheGameLogic->findObjectByID(scale.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setInstanceScale(scale.scale);
}

void LogicEventPlayer::play(const DrawableChangedTeam& team)
{
	Object* object = TheGameLogic->findObjectByID(team.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->changedTeam();
}

void LogicEventPlayer::play(const DrawableEmoticon& emoticon)
{
	Object* object = TheGameLogic->findObjectByID(emoticon.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setEmoticon(emoticon.name, emoticon.frames);
}

void LogicEventPlayer::play(const DrawableFlash& flash)
{
	Object* object = TheGameLogic->findObjectByID(flash.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
	{
		drawable->setFlashColor(flash.color);
		drawable->setFlashCount(flash.count);
	}
}

void LogicEventPlayer::play(const DrawableOclFade& fade)
{
	Object* object = TheGameLogic->findObjectByID(fade.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->startRetailOclFade(fade.frames, fade.fadeIn, fade.fadeOut, fade.horde);
}

void LogicEventPlayer::play(const DrawableOclFadeInherit& inherit)
{
	Object* object = TheGameLogic->findObjectByID(inherit.objectID);
	Object* parent = TheGameLogic->findObjectByID(inherit.parentID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	const Drawable* parentDrawable = parent ? parent->getDrawable() : nullptr;
	if (drawable && parentDrawable)
		drawable->inheritRetailOclFadeIn(*parentDrawable);
}

void LogicEventPlayer::play(const DrawableImpactFXTrigger& impact)
{
	Object* object = TheGameLogic->findObjectByID(impact.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->setRetailImpactFXTrigger(impact.trigger);
}

void LogicEventPlayer::play(const DrawableAmbientSound& sound)
{
	Object* object = TheGameLogic->findObjectByID(sound.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (!drawable)
		return;
	switch (sound.kind)
	{
	case DrawableAmbientSound::Kind::CustomOff:
		drawable->setCustomSoundAmbientOff();
		break;
	case DrawableAmbientSound::Kind::EnableFromScriptIfDisabled:
		if (!drawable->getAmbientSoundEnabledFromScript())
			drawable->enableAmbientSoundFromScript(true);
		break;
	case DrawableAmbientSound::Kind::DisableFromScript:
		drawable->enableAmbientSoundFromScript(false);
		break;
	case DrawableAmbientSound::Kind::CustomInfo:
		drawable->setCustomSoundAmbientInfo(sound.custom);
		break;
	}
}

void LogicEventPlayer::play(const DrawableCaption& caption)
{
	Drawable* drawable = TheGameClient->findDrawableByID(caption.drawableID);
	if (!drawable)
		return;
	if (caption.text.isEmpty())
		drawable->clearCaptionText();
	else
		drawable->setCaptionText(caption.text);
}

void LogicEventPlayer::play(const DrawablePassengerRelease& release)
{
	Object* passenger = TheGameLogic->findObjectByID(release.passenger);
	const Object* carrier = TheGameLogic->findObjectByID(release.carrier);
	Drawable* drawable = passenger ? passenger->getDrawable() : nullptr;
	if (drawable && carrier)
		drawable->releaseRetailPassenger(release.start, *carrier, release.bone, release.forceOrientation, release.snappyness);
}

void LogicEventPlayer::play(const DrawablePositionSpan& span)
{
	Object* object = TheGameLogic->findObjectByID(span.objectID);
	Drawable* drawable = object ? object->getDrawable() : nullptr;
	if (drawable)
		drawable->interpolateRetailPosition(span.previous, span.destination, span.duration);
}

void LogicEventPlayer::play(const AudioStart& start)
{
	if (TheAudio)
		TheAudio->startLogicSound(start.handle, start.sound);
}

void LogicEventPlayer::play(const AudioSetVolume& change)
{
	if (!TheAudio)
		return;
	TheAudio->setVolume(change.volume, change.affect);
}

void LogicEventPlayer::play(const AudioEventEnabled& enabled)
{
	if (!TheAudio)
		return;
	TheAudio->setAudioEventEnabled(enabled.name, enabled.enable);
}

void LogicEventPlayer::play(const AudioRemoveDisabled& removal)
{
	if (!TheAudio)
		return;
	TheAudio->removeDisabledEvents();
}

void LogicEventPlayer::play(const AudioPause& change)
{
	if (!TheAudio)
		return;
	if (change.pause)
		TheAudio->pauseAudio(change.affect);
	else
		TheAudio->resumeAudio(change.affect);
}

void LogicEventPlayer::play(const AudioScriptMusic& command)
{
	if (!TheAudio)
		return;
	RetailScriptAudio& script = TheAudio->getScriptAudio();
	switch (command.kind)
	{
	case AudioScriptMusic::Kind::SetRoom:
		script.setRoom(command.name);
		break;
	case AudioScriptMusic::Kind::SetSuppression:
		script.setSuppression(command.name, command.value);
		break;
	case AudioScriptMusic::Kind::MakeFadeImmune:
		script.makeFadeImmune(command.name);
		break;
	case AudioScriptMusic::Kind::MakeFadeSubject:
		script.makeFadeSubject(command.name);
		break;
	case AudioScriptMusic::Kind::ClearFadeImmunity:
		script.clearFadeImmunity();
		break;
	case AudioScriptMusic::Kind::Fade:
		script.fade(command.start, command.target, command.attack, command.hold, command.release, command.frame);
		break;
	}
}

void LogicEventPlayer::play(const AudioUpdate&)
{
	if (TheAudio)
		TheAudio->update();
}

void LogicEventPlayer::play(const AudioEventInfoAdd& add)
{
	if (TheAudio)
		TheAudio->addAudioEventInfo(add.info);
	else
		deleteInstance(add.info);
}

void LogicEventPlayer::play(const RadarCommand& command)
{
	if (!TheRadar)
		return;
	switch (command.kind)
	{
	case RadarCommand::Kind::NewMap:
		TheRadar->newMap(TheTerrainLogic);
		break;
	case RadarCommand::Kind::RefreshTerrain:
		TheRadar->refreshTerrain(TheTerrainLogic);
		break;
	case RadarCommand::Kind::QueueTerrainRefresh:
		TheRadar->queueTerrainRefresh();
		break;
	case RadarCommand::Kind::ForceOn:
		TheRadar->forceOn(command.playerIndex, command.flag);
		break;
	case RadarCommand::Kind::Hide:
		TheRadar->hide(command.playerIndex, command.flag);
		break;
	case RadarCommand::Kind::ScriptEvent:
		TheRadar->createScriptEvent(&command.position, command.type);
		break;
	case RadarCommand::Kind::PlayerEvent:
		if (Player* player = ThePlayerList ? ThePlayerList->getNthPlayer(command.playerIndex) : nullptr)
			TheRadar->createPlayerEvent(player, &command.position, static_cast<RadarEventType>(command.type));
		break;
	}
}

static GameWindow* s_scriptMessageWindow = nullptr;
static WindowLayout* s_loadBackground = nullptr;

static void closeGameWindows()
{
	HideDiplomacy();
	ResetDiplomacy();
	HideInGameChat();
	ResetInGameChat();
	if (TheControlBar)
	{
		TheControlBar->hidePurchaseScience();
		TheControlBar->hideSpecialPowerShortcut();
	}
	HideQuitMenu();
	if (!TheWindowManager)
		return;
	const NameKeyType buttonID = TheNameKeyGenerator->nameToKey("OptionsMenu.wnd:ButtonBack");
	GameWindow* button = TheWindowManager->winGetWindowFromId(nullptr, buttonID);
	GameWindow* window = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey("OptionsMenu.wnd:OptionsMenuParent"));
	if (window)
		TheWindowManager->winSendSystemMsg(window, GBM_SELECTED, (WindowMsgData)button, buttonID);
}

void LogicEventPlayer::play(const GameWindowCommand& command)
{
	switch (command.kind)
	{
	case GameWindowCommand::Kind::CloseGameWindows:
		closeGameWindows();
		break;
	case GameWindowCommand::Kind::ShowScriptMessage:
		if (TheWindowManager)
			s_scriptMessageWindow = TheWindowManager->winCreateFromScript(command.name);
		break;
	case GameWindowCommand::Kind::CloseScriptMessage:
		if (s_scriptMessageWindow && TheWindowManager)
			TheWindowManager->winDestroy(s_scriptMessageWindow);
		s_scriptMessageWindow = nullptr;
		break;
	case GameWindowCommand::Kind::ShowLoadBackground:
		if (!s_loadBackground && TheWindowManager)
			s_loadBackground = TheWindowManager->winCreateLayout(command.name);
		if (s_loadBackground && s_loadBackground->getFirstWindow())
		{
			s_loadBackground->hide(FALSE);
			s_loadBackground->bringForward();
			s_loadBackground->getFirstWindow()->winClearStatus(WIN_STATUS_IMAGE);
		}
		break;
	case GameWindowCommand::Kind::DestroyLoadBackground:
		if (s_loadBackground)
		{
			s_loadBackground->destroyWindows();
			deleteInstance(s_loadBackground);
			s_loadBackground = nullptr;
		}
		break;
	case GameWindowCommand::Kind::UpdateWindows:
		if (TheWindowManager)
			TheWindowManager->update();
		break;
	}
}

void LogicEventPlayer::play(const SharedSoundPlay& play)
{
	AudioEventRTS sound = play.sound;
	sound.setPlayingAudioIndex(play.shared->getPlayingAudioIndex());
	TheAudio->addAudioEvent(&sound);
	play.shared->setPlayingAudioIndex(sound.getPlayingAudioIndex());
}

void LogicEventPlayer::play(const ControlBarCommand& command)
{
	if (!TheControlBar)
		return;
	Player* player = ThePlayerList ? ThePlayerList->getNthPlayer(command.playerIndex) : nullptr;
	switch (command.kind)
	{
	case ControlBarCommand::Kind::SchemeByPlayer:
		if (player)
			TheControlBar->setControlBarSchemeByPlayer(player);
		break;
	case ControlBarCommand::Kind::SchemeByPlayerTemplate:
		TheControlBar->setControlBarSchemeByPlayerTemplate(ThePlayerTemplateStore->findPlayerTemplate(NAMEKEY(command.name)));
		break;
	case ControlBarCommand::Kind::SciencePurchasePointsChanged:
		if (player)
			TheControlBar->onPlayerSciencePurchasePointsChanged(player);
		break;
	case ControlBarCommand::Kind::RankChanged:
		if (player)
			TheControlBar->onPlayerRankChanged(player);
		break;
	case ControlBarCommand::Kind::HideCommunicator:
		TheControlBar->hideCommunicator(command.flag);
		break;
	case ControlBarCommand::Kind::InitSpecialPowerShortcutBar:
		if (player)
			TheControlBar->initSpecialPowershortcutBar(player);
		break;
	}
}

void LogicEventPlayer::play(const InGameUIFeedback& feedback)
{
	if (!TheInGameUI)
		return;
	Object* object = feedback.objectID != INVALID_ID ? TheGameLogic->findObjectByID(feedback.objectID) : nullptr;
	switch (feedback.kind)
	{
	case InGameUIFeedback::Kind::DeselectAll:
		TheInGameUI->deselectAllDrawables();
		break;
	case InGameUIFeedback::Kind::SelectObject:
		if (Drawable* drawable = object ? object->getDrawable() : nullptr)
			TheInGameUI->selectDrawable(drawable);
		break;
	case InGameUIFeedback::Kind::ClearPopupMessage:
		TheInGameUI->clearPopupMessageData();
		break;
	case InGameUIFeedback::Kind::AddIdleWorker:
		if (object)
			TheInGameUI->addIdleWorker(object);
		break;
	case InGameUIFeedback::Kind::RemoveIdleWorker:
		if (object)
			TheInGameUI->removeIdleWorker(object, feedback.value);
		break;
	case InGameUIFeedback::Kind::AddSuperweapon:
		TheInGameUI->addSuperweapon(feedback.value, feedback.name, feedback.objectID, feedback.power);
		break;
	case InGameUIFeedback::Kind::RemoveSuperweapon:
		TheInGameUI->removeSuperweapon(feedback.value, feedback.name, feedback.objectID, feedback.power);
		break;
	case InGameUIFeedback::Kind::AddWorldAnimation:
		TheInGameUI->addWorldAnimation(feedback.animation, &feedback.position, static_cast<WorldAnimationOptions>(feedback.value), feedback.duration, feedback.rise);
		break;
	case InGameUIFeedback::Kind::PreserveSelection:
		TheInGameUI->preserveSelection(feedback.objectID);
		break;
	case InGameUIFeedback::Kind::RestoreSelection:
	{
		const Object* owner = TheGameLogic->findObjectByID(feedback.objectID);
		Drawable* current = owner ? owner->getDrawable() : nullptr;
		TheInGameUI->restorePreservedSelection(feedback.objectID, current ? current : TheGameClient->findDrawableByID(feedback.drawableID));
		break;
	}
	case InGameUIFeedback::Kind::SetClientQuiet:
		TheInGameUI->setClientQuiet(feedback.value != 0);
		break;
	case InGameUIFeedback::Kind::SetInputEnabled:
		TheInGameUI->setInputEnabled(feedback.value != 0);
		break;
	}
}

void LogicEventPlayer::play(const GameClientCommand& command)
{
	if (!TheGameClient)
		return;
	switch (command.kind)
	{
	case GameClientCommand::Kind::PreloadAssets:
		TheGameClient->preloadAssets(static_cast<TimeOfDay>(command.value));
		break;
	case GameClientCommand::Kind::PreloadFactionAssets:
		TheGameClient->preloadFactionAssets();
		break;
	case GameClientCommand::Kind::SetTeamColor:
		TheGameClient->setTeamColor(command.red, command.green, command.blue);
		break;
	case GameClientCommand::Kind::TerrainObjectMoved:
		if (Object* object = TheGameLogic->findObjectByID(command.objectID))
			TheGameClient->notifyTerrainObjectMoved(object);
		break;
	case GameClientCommand::Kind::UpdateFakeDrawables:
		TheGameClient->updateFakeDrawables();
		break;
	}
}

void LogicEventPlayer::play(const DisplayCommand& command)
{
	if (!TheDisplay)
		return;
	switch (command.kind)
	{
	case DisplayCommand::Kind::DrawNow:
		TheDisplay->drawNow();
		break;
	case DisplayCommand::Kind::SmartAssetPurgeAndPreload:
		TheDisplay->doSmartAssetPurgeAndPreload(command.name.str());
		break;
	case DisplayCommand::Kind::DumpAssetUsage:
#if defined(RTS_DEBUG)
		TheDisplay->dumpAssetUsage(command.name.str());
#endif
		break;
	}
}

void LogicEventPlayer::play(const TerrainVisualCommand& command)
{
	if (!TheTerrainVisual)
		return;
	using Kind = TerrainVisualCommand::Kind;
	switch (command.kind)
	{
	case Kind::SetRawMapHeight:
		TheTerrainVisual->setRawMapHeight(&command.gridPos, command.value);
		break;
	case Kind::RemoveAllBibs:
		TheTerrainVisual->removeAllBibs();
		break;
	case Kind::RemoveMapTree:
		TheTerrainVisual->removeMapTree(command.position);
		break;
	case Kind::FellMapTree:
		TheTerrainVisual->fellMapTree(command.position, command.target);
		break;
	case Kind::SinkMapTree:
		TheTerrainVisual->sinkMapTree(command.position);
		break;
	case Kind::EnableWaterGrid:
		TheTerrainVisual->enableWaterGrid(command.flag);
		break;
	case Kind::SetWaterGridHeightClamps:
		TheTerrainVisual->setWaterGridHeightClamps(nullptr, command.a, command.b);
		break;
	case Kind::SetWaterAttenuationFactors:
		TheTerrainVisual->setWaterAttenuationFactors(nullptr, command.a, command.b, command.c, command.d);
		break;
	case Kind::SetWaterTransformAngle:
		TheTerrainVisual->setWaterTransform(nullptr, command.a, command.b, command.c, command.d);
		break;
	case Kind::SetWaterTransformMatrix:
		TheTerrainVisual->setWaterTransform(&command.transform);
		break;
	case Kind::SetWaterGridResolution:
		TheTerrainVisual->setWaterGridResolution(nullptr, command.a, command.b, command.c);
		break;
	case Kind::PlaceMapVegetation:
		if (command.thing && command.properties)
			TheTerrainVisual->placeMapVegetation(*command.thing, *command.properties, command.position, command.a);
		break;
	case Kind::AddProp:
		TheTerrainVisual->addProp(command.thing, &command.position, command.a);
		break;
	case Kind::Load:
		TheTerrainVisual->load(command.name);
		break;
	}
}

void LogicEventPlayer::play(const LogicEvent& event)
{
	std::visit([](const auto& record) { play(record); }, event);
}
