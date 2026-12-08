/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

//----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: GameAudio.cpp
//
// Created:   5/01/01
//
//----------------------------------------------------------------------------
//----------------------------------------------------------------------------
//         Includes
//----------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/GameAudio.h"
#include "Common/RetailScriptAudio.h"
#include "GameClient/RetailClientAudio.h"

#include "Common/AudioAffect.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/AudioRequest.h"
#include "Common/AudioRandomValue.h"
#include "Common/AudioSettings.h"
#include "Common/INIAudit.h"
#include "Common/RetailFileLayers.h"
#include "Common/FileSystem.h"
#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/GameMusic.h"
#include "Common/GameSounds.h"
#include "Common/MiscAudio.h"
#include "Common/OSDisplay.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/OptionPreferences.h"

#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/RetailLargeGroupAudio.h"
#include "GameClient/View.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/RetailTestSwitches.h"
#include "GameLogic/TerrainLogic.h"

#include "WWMath/matrix3d.h"
#include <cmath>

///////////////////////////////////////////////////////////////////////////////////////////////////

static const char* TheSpeakerTypes[] =
{
	"2 Speakers",
	"Headphones",
	"Surround Sound",
	"4 Speaker",
	"5.1 Surround",
	"7.1 Surround",
	nullptr
};

static const Int TheSpeakerTypesCount = sizeof(TheSpeakerTypes) / sizeof(TheSpeakerTypes[0]);

static void parseSpeakerType( INI *ini, void *instance, void *store, const void *userData );

// Field Parse table for Audio Settings ///////////////////////////////////////////////////////////
static const FieldParse audioSettingsFieldParseTable[] =
{
	{ "MusicScriptLibraryName", INI::parseQuotedAsciiString, nullptr, offsetof(AudioSettings, m_musicScriptLibraryName) },
	{ "AudioRoot",						INI::parseAsciiString,							nullptr,							offsetof( AudioSettings, m_audioRoot) },
	{ "SoundsFolder",					INI::parseAsciiString,							nullptr,							offsetof( AudioSettings, m_soundsFolder) },
	{ "MusicFolder",					INI::parseAsciiString,							nullptr,							offsetof( AudioSettings, m_musicFolder) },
	{ "StreamingFolder",			INI::parseAsciiString,							nullptr,							offsetof( AudioSettings, m_streamingFolder) },
	{ "AmbientStreamFolder", INI::parseAsciiString, nullptr, offsetof(AudioSettings, m_ambientStreamFolder) },
	{ "SoundsExtension",			INI::parseAsciiString,							nullptr,							offsetof( AudioSettings, m_soundsExtension) },

	{ "UseDigital",						INI::parseBool,											nullptr,							offsetof( AudioSettings, m_useDigital) },
	{ "UseMidi",							INI::parseBool,											nullptr,							offsetof( AudioSettings, m_useMidi) },
	{ "OutputRate",						INI::parseInt,											nullptr,							offsetof( AudioSettings, m_outputRate) },
	{ "OutputBits",						INI::parseInt,											nullptr,							offsetof( AudioSettings, m_outputBits) },
	{ "OutputChannels",				INI::parseInt,											nullptr,							offsetof( AudioSettings, m_outputChannels) },
	{ "SampleCount2D",				INI::parseInt,											nullptr,							offsetof( AudioSettings, m_sampleCount2D) },
	{ "SampleCount3D",				INI::parseInt,											nullptr,							offsetof( AudioSettings, m_sampleCount3D) },
	{ "StreamCount",					INI::parseInt,											nullptr,							offsetof( AudioSettings, m_streamCount) },

	{ "Preferred3DHW1",				INI::parseAsciiString,							nullptr,							offsetof( AudioSettings, m_preferred3DProvider[0]) },
	{ "Preferred3DHW2",				INI::parseAsciiString,							nullptr,							offsetof( AudioSettings, m_preferred3DProvider[1]) },
	{ "Preferred3DHW3",				INI::parseAsciiString,							nullptr,							offsetof( AudioSettings, m_preferred3DProvider[2]) },
	{ "Preferred3DHW4",				INI::parseAsciiString,							nullptr,							offsetof( AudioSettings, m_preferred3DProvider[3]) },

	{ "Preferred3DSW",				INI::parseAsciiString,							nullptr,							offsetof( AudioSettings, m_preferred3DProvider[4]) },

	{ "Default2DSpeakerType",		 parseSpeakerType,							nullptr,							offsetof( AudioSettings, m_defaultSpeakerType2D) },
	{ "Default3DSpeakerType",		 parseSpeakerType,							nullptr,							offsetof( AudioSettings, m_defaultSpeakerType3D) },

	{ "MinSampleVolume",			INI::parsePercentToReal,						nullptr,							offsetof( AudioSettings, m_minVolume) },
	{ "Use3DSoundRangeVolumeFade", INI::parseBool,								nullptr,							offsetof( AudioSettings, m_use3DSoundRangeVolumeFade) },
	{ "3DSoundRangeVolumeFadeExponent", INI::parseReal,						nullptr,							offsetof( AudioSettings, m_3DSoundRangeVolumeFadeExponent) },
	{ "GlobalMinRange",				INI::parseInt,											nullptr,							offsetof( AudioSettings, m_globalMinRange) },
	{ "GlobalMaxRange",				INI::parseInt,											nullptr,							offsetof( AudioSettings, m_globalMaxRange) },
	{ "TimeBetweenDrawableSounds", INI::parseDurationUnsignedInt, nullptr,							offsetof( AudioSettings, m_drawableAmbientFrames) },
	{ "TimeToFadeAudio",			INI::parseEngineDurationUnsignedInt,	nullptr,							offsetof( AudioSettings, m_fadeAudioFrames) },
	{ "AudioFootprintInBytes",INI::parseUnsignedInt,							nullptr,							offsetof( AudioSettings, m_maxCacheSize) },
	{ "Relative2DVolume",			INI::parsePercentToReal,						nullptr,							offsetof( AudioSettings, m_relative2DVolume ) },
	{ "DefaultSoundVolume",		INI::parsePercentToReal,						nullptr,							offsetof( AudioSettings, m_defaultSoundVolume) },
	{ "GlobalPaddedCellReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::PaddedCell },
	{ "GlobalRoomReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::SmallRoom },
	{ "GlobalBathroomReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Bathroom },
	{ "GlobalLivingRoomReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::LivingRoom },
	{ "GlobalStoneRoomReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::StoneRoom },
	{ "GlobalAuditoriumReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Auditorium },
	{ "GlobalConcertHallReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::ConcertHall },
	{ "GlobalCaveReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Cave },
	{ "GlobalArenaReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Arena },
	{ "GlobalHangarReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Hangar },
	{ "GlobalCarpetedHallwayReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::CarpetedHallway },
	{ "GlobalHallwayReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Hallway },
	{ "GlobalStoneCorridorReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::StoneCorridor },
	{ "GlobalAlleyReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Alley },
	{ "GlobalForestReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Forest },
	{ "GlobalCityReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::City },
	{ "GlobalMountainsReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Mountains },
	{ "GlobalQuarryReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Quarry },
	{ "GlobalPlainReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Plain },
	{ "GlobalParkingLotReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::ParkingLot },
	{ "GlobalSewerPipeReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::SewerPipe },
	{ "GlobalUnderwaterReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Underwater },
	{ "GlobalDruggedReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Drugged },
	{ "GlobalDizzyReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Dizzy },
	{ "GlobalPsychoticReverbMultiplier", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_roomReverbGain) + sizeof(Real) * RetailScriptAudio::Psychotic },
	{ "Default3DSoundVolume",	INI::parsePercentToReal,						nullptr,							offsetof( AudioSettings, m_default3DSoundVolume) },
	{ "DefaultSpeechVolume",	INI::parsePercentToReal,						nullptr,							offsetof( AudioSettings, m_defaultSpeechVolume) },
	{ "DefaultVoiceVolume", INI::parsePercentToReal, nullptr, offsetof(AudioSettings, m_defaultSpeechVolume) },
	{ "DefaultAmbientVolume", INI::parsePercentToReal, nullptr, offsetof(AudioSettings, m_defaultAmbientVolume) },
	{ "DefaultMovieVolume", INI::parsePercentToReal, nullptr, offsetof(AudioSettings, m_defaultMovieVolume) },
	{ "DefaultMusicVolume",		INI::parsePercentToReal,						nullptr,							offsetof( AudioSettings, m_defaultMusicVolume) },
	{ "DefaultMoneyTransactionVolume", INI::parsePercentToReal,		nullptr,							offsetof( AudioSettings, m_defaultMoneyTransactionVolume) },
	{ "MicrophoneDesiredHeightAboveTerrain",	INI::parseReal,			nullptr,							offsetof( AudioSettings, m_microphoneDesiredHeightAboveTerrain ) },
	{ "MicrophoneMaxPercentageBetweenGroundAndCamera", INI::parsePercentToReal,	nullptr,	offsetof( AudioSettings, m_microphoneMaxPercentageBetweenGroundAndCamera ) },
  { "ZoomMinDistance",		INI::parseReal,									nullptr,							offsetof( AudioSettings, m_zoomMinDistance ) },
  { "ZoomMaxDistance",		INI::parseReal,									nullptr,							offsetof( AudioSettings, m_zoomMaxDistance ) },
  { "ZoomSoundVolumePercentageAmount",		INI::parsePercentToReal,	nullptr,		offsetof( AudioSettings, m_zoomSoundVolumePercentageAmount ) },
	{ "ZoomFadeDistanceForMaxEffect", INI::parseReal, nullptr, offsetof(AudioSettings, m_zoomFadeDistanceForMaxEffect) },
	{ "ZoomFadeZeroEffectEdgeLength", INI::parseReal, nullptr, offsetof(AudioSettings, m_zoomFadeZeroEffectEdgeLength) },
	{ "ZoomFadeFullEffectEdgeLength", INI::parseReal, nullptr, offsetof(AudioSettings, m_zoomFadeFullEffectEdgeLength) },
	{ "MicrophonePreferredFractionCameraToGround", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_microphone) + offsetof(AudioSettings::MicrophonePlacement, preferredFractionCameraToGround) },
	{ "MicrophoneMinDistanceToCamera", INI::parseReal, nullptr,
		offsetof(AudioSettings, m_microphone) + offsetof(AudioSettings::MicrophonePlacement, minDistanceToCamera) },
	{ "MicrophoneMaxDistanceToCamera", INI::parseReal, nullptr,
		offsetof(AudioSettings, m_microphone) + offsetof(AudioSettings::MicrophonePlacement, maxDistanceToCamera) },
	{ "MicrophonePullTowardsTerrainLookAtPointPercent", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_microphone) + offsetof(AudioSettings::MicrophonePlacement, pullTowardsTerrainLookAtPoint) },
	{ "LivingWorldMicrophonePreferredFractionCameraToGround", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_livingWorld) + offsetof(AudioSettings::LivingWorldView, microphone) + offsetof(AudioSettings::MicrophonePlacement, preferredFractionCameraToGround) },
	{ "LivingWorldMicrophoneMinDistanceToCamera", INI::parseReal, nullptr,
		offsetof(AudioSettings, m_livingWorld) + offsetof(AudioSettings::LivingWorldView, microphone) + offsetof(AudioSettings::MicrophonePlacement, minDistanceToCamera) },
	{ "LivingWorldMicrophoneMaxDistanceToCamera", INI::parseReal, nullptr,
		offsetof(AudioSettings, m_livingWorld) + offsetof(AudioSettings::LivingWorldView, microphone) + offsetof(AudioSettings::MicrophonePlacement, maxDistanceToCamera) },
	{ "LivingWorldMicrophonePullTowardsTerrainLookAtPointPercent", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_livingWorld) + offsetof(AudioSettings::LivingWorldView, microphone) + offsetof(AudioSettings::MicrophonePlacement, pullTowardsTerrainLookAtPoint) },
	{ "LivingWorldZoomMinDistance", INI::parseReal, nullptr,
		offsetof(AudioSettings, m_livingWorld) + offsetof(AudioSettings::LivingWorldView, zoomMinDistance) },
	{ "LivingWorldZoomMaxDistance", INI::parseReal, nullptr,
		offsetof(AudioSettings, m_livingWorld) + offsetof(AudioSettings::LivingWorldView, zoomMaxDistance) },
	{ "LivingWorldZoomSoundVolumePercentageAmount", INI::parsePercentToReal, nullptr,
		offsetof(AudioSettings, m_livingWorld) + offsetof(AudioSettings::LivingWorldView, zoomSoundVolumePercentageAmount) },
	{ "LivingWorldZoomFadeDistanceForMaxEffect", INI::parseReal, nullptr,
		offsetof(AudioSettings, m_livingWorld) + offsetof(AudioSettings::LivingWorldView, zoomFadeDistanceForMaxEffect) },
	{ "LivingWorldZoomFadeZeroEffectEdgeLength", INI::parseReal, nullptr,
		offsetof(AudioSettings, m_livingWorld) + offsetof(AudioSettings::LivingWorldView, zoomFadeZeroEffectEdgeLength) },
	{ "LivingWorldZoomFadeFullEffectEdgeLength", INI::parseReal, nullptr,
		offsetof(AudioSettings, m_livingWorld) + offsetof(AudioSettings::LivingWorldView, zoomFadeFullEffectEdgeLength) },
	{ "AutomaticSubtitleDurationMS", INI::parseInt, nullptr, offsetof(AudioSettings, m_automaticSubtitleDurationMS) },
	{ "AutomaticSubtitleWindowWidth", INI::parseInt, nullptr, offsetof(AudioSettings, m_automaticSubtitleWindowWidth) },
	{ "AutomaticSubtitleLines", INI::parseInt, nullptr, offsetof(AudioSettings, m_automaticSubtitleLines) },
	{ "AutomaticSubtitleWindowColor", INI::parseRGBAColorInt, nullptr, offsetof(AudioSettings, m_automaticSubtitleWindowColor) },
	{ "AutomaticSubtitleTextColor", INI::parseRGBAColorInt, nullptr, offsetof(AudioSettings, m_automaticSubtitleTextColor) },
	{ "PositionDeltaForReverbRecheck", INI::parseReal, nullptr, offsetof(AudioSettings, m_positionDeltaForReverbRecheck) },

	{ nullptr, nullptr, nullptr, 0 }
};

// Singleton TheAudio /////////////////////////////////////////////////////////////////////////////
AudioManager *TheAudio = nullptr;

const char *const AudioManager::MuteAudioReasonNames[] =
{
	"MuteAudioReason_WindowFocus",
};

// AudioManager Device Independent functions //////////////////////////////////////////////////////
AudioManager::AudioManager() :
	m_soundOn(TRUE),
	m_sound3DOn(TRUE),
	m_musicOn(TRUE),
	m_speechOn(TRUE),
	m_music(nullptr),
	m_sound(nullptr),
	m_surroundSpeakers(FALSE),
	m_hardwareAccel(FALSE),
	m_scriptAudio(std::make_unique<RetailScriptAudio>())
{
	static_assert(ARRAY_SIZE(AudioManager::MuteAudioReasonNames) == MuteAudioReason_Count, "Incorrect array size");

	m_adjustedVolumes.clear();
	m_audioRequests.clear();
	m_listenerPosition.zero();
	m_musicTracks.clear();
	m_musicVolume = 0.0f;
	m_sound3DVolume = 0.0f;
	m_soundVolume   = 0.0f;
	m_speechVolume  = 0.0f;
	m_systemMusicVolume   = 0.0f;
	m_systemSound3DVolume = 0.0f;
	m_systemSoundVolume   = 0.0f;
	m_systemSpeechVolume  = 0.0f;
	m_volumeHasChanged			= FALSE;
	m_listenerOrientation.set(0.0, 1.0, 0.0);
	theAudioHandlePool = AHSV_FirstHandle;
	m_audioSettings = NEW AudioSettings;
	m_miscAudio = NEW MiscAudio;
	m_silentAudioEvent = NEW AudioEventRTS;
	m_savedValues = nullptr;
	m_muteReasonBits = 0;
	m_disallowSpeech = FALSE;
}

//-------------------------------------------------------------------------------------------------
AudioManager::~AudioManager()
{
	// cleanup all of the loaded AudioEventInfos
	AudioEventInfoHashIt it;
	for (it = m_allAudioEventInfo.begin(); it != m_allAudioEventInfo.end(); ++it) {
		AudioEventInfo *eventInfo = (*it).second;
		deleteInstance(eventInfo);
	}
	m_allAudioEventInfo.clear();

	delete m_silentAudioEvent;
	m_silentAudioEvent = nullptr;

	delete m_music;
	m_music = nullptr;

	delete m_sound;
	m_sound = nullptr;

	delete m_miscAudio;
	m_miscAudio = nullptr;

	delete m_audioSettings;
	m_audioSettings = nullptr;

	delete [] m_savedValues;
}

//-------------------------------------------------------------------------------------------------
void AudioManager::playPendingLogicSounds()
{
	if (TheGameLogic)
		TheGameLogic->drainClientEvents();
}

void AudioManager::init()
{
	INI ini;
	ini.loadFileDirectory( "Data\\INI\\AudioSettings", INI_LOAD_OVERWRITE, nullptr);

	ini.loadFileDirectory( "Data\\INI\\Default\\Music", INI_LOAD_OVERWRITE, nullptr );
	ini.loadFileDirectory( "Data\\INI\\Music", INI_LOAD_OVERWRITE, nullptr );

	ini.loadFileDirectory( "Data\\INI\\Default\\SoundEffects", INI_LOAD_OVERWRITE, nullptr );
	ini.loadFileDirectory( "Data\\INI\\SoundEffects", INI_LOAD_OVERWRITE, nullptr );

	ini.loadFileDirectory( "Data\\INI\\Default\\Speech", INI_LOAD_OVERWRITE, nullptr );
	ini.loadFileDirectory( "Data\\INI\\Speech", INI_LOAD_OVERWRITE, nullptr );

	ini.loadFileDirectory("Data\\INI\\Default\\AmbientStream", INI_LOAD_OVERWRITE, nullptr);
	ini.loadFileDirectory("Data\\INI\\AmbientStream", INI_LOAD_OVERWRITE, nullptr);

	ini.loadFileDirectory( "Data\\INI\\Default\\Voice", INI_LOAD_OVERWRITE, nullptr );
	ini.loadFileDirectory( "Data\\INI\\Voice", INI_LOAD_OVERWRITE, nullptr );

	// do the miscellaneous sound files last so that we find the AudioEventRTS associated with the events.
	ini.loadFileDirectory( "Data\\INI\\MiscAudio", INI_LOAD_OVERWRITE, nullptr);

	m_music = NEW MusicManager;
	m_sound = NEW SoundManager;

	// Set our system volumes from the user's preferred settings, not the defaults.
	m_systemMusicVolume = m_audioSettings->m_preferredMusicVolume;
	m_systemSoundVolume = m_audioSettings->m_preferredSoundVolume;
	m_systemSound3DVolume = m_audioSettings->m_preferred3DSoundVolume;
	m_systemSpeechVolume = m_audioSettings->m_preferredSpeechVolume;
	const OptionPreferences preferences;
	const Int ambient = preferences.getInt("AmbientVolume", Int(m_audioSettings->m_defaultAmbientVolume * 100.0f));
	m_ambientVolume = ambient < 0 ? -1.0f : std::min(ambient, 100) * 0.01f;
	m_movieVolume = std::clamp(preferences.getInt("MovieVolume", Int(m_audioSettings->m_defaultMovieVolume * 100.0f)), 0, 100) * 0.01f;

	m_scriptMusicVolume = 1.0f;
	m_scriptSoundVolume = 1.0f;
	m_scriptSound3DVolume = 1.0f;
	m_scriptSpeechVolume = 1.0f;

	m_musicVolume = m_systemMusicVolume;
	m_soundVolume = m_systemSoundVolume;
	m_sound3DVolume = m_systemSound3DVolume;
	m_speechVolume = m_systemSpeechVolume;
}

//-------------------------------------------------------------------------------------------------
void AudioManager::postProcessLoad()
{

}

//-------------------------------------------------------------------------------------------------
void AudioManager::reset()
{
	playPendingLogicSounds();
	m_scriptAudio->reset();
	RetailClientAudio::resetCrowdVoiceCooldowns();
	RetailClientAudio::resetAnimationCulling();
	m_multiAudioHandles.clear();
	m_logicLoops.clear();
	m_logicHandles.clear();
	// clear out any adjusted volumes we might have set.
	m_adjustedVolumes.clear();

	// adjust the scripted volumes, and reset the
	m_scriptMusicVolume = 1.0f;
	m_scriptSoundVolume = 1.0f;
	m_scriptSound3DVolume = 1.0f;
	m_scriptSpeechVolume = 1.0f;

	// restore the final values to the
	m_musicVolume = m_systemMusicVolume;
	m_soundVolume = m_systemSoundVolume;
	m_sound3DVolume = m_systemSound3DVolume;
	m_speechVolume = m_systemSpeechVolume;

	m_disallowSpeech = FALSE;
}

std::vector<AudioHandle> AudioManager::startMultiAudioChildren(const AudioEventRTS *source, const std::vector<AsciiString>& names, Bool loop, AudioHandle group)
{
	std::vector<AudioHandle> handles;
	for (const AsciiString& name : names) {
		AudioEventRTS child(*source);
		child.setEventName(name);
		child.setMultiSoundGroup(group);
		if (loop && isValidAudioEvent(&child) && child.getAudioEventInfo()->m_soundType == AT_Music)
			child.setPlayMusicOnce();
		const AudioHandle handle = addAudioEvent(&child);
		if (handle >= AHSV_FirstHandle)
			handles.push_back(handle);
	}
	return handles;
}

static Bool microphonePlacementAuthored(const AudioSettings::MicrophonePlacement& placement)
{
	return std::isfinite(placement.preferredFractionCameraToGround) && std::isfinite(placement.minDistanceToCamera)
		&& std::isfinite(placement.maxDistanceToCamera) && std::isfinite(placement.pullTowardsTerrainLookAtPoint);
}

static void placeMicrophone(const AudioSettings::MicrophonePlacement& placement, const Coord3D& cameraPos,
	const Coord3D& lookAt, Bool lookAtValid, const Coord3D& previousOrientation, Coord3D& microphonePos, Coord3D& orientation)
{
	const Real dx = cameraPos.x - lookAt.x;
	const Real dy = cameraPos.y - lookAt.y;
	const Real dz = cameraPos.z - lookAt.z;
	const Real distanceSq = dx * dx + dy * dy + dz * dz;
	Real scale = 1.0f;
	if (microphonePlacementAuthored(placement) && distanceSq > 0.0f)
	{
		const Real fraction = placement.preferredFractionCameraToGround;
		const Real minDistance = placement.minDistanceToCamera;
		const Real maxDistance = placement.maxDistanceToCamera;
		const Real preferredSq = fraction * fraction * distanceSq;
		if (preferredSq >= maxDistance * maxDistance)
			scale = maxDistance / WWMath::Sqrt(distanceSq);
		else if (distanceSq <= minDistance * minDistance)
			scale = 1.0f;
		else if (preferredSq <= minDistance * minDistance)
			scale = minDistance / WWMath::Sqrt(distanceSq);
		else
			scale = fraction;
	}
	microphonePos.set(cameraPos.x - dx * scale, cameraPos.y - dy * scale, cameraPos.z - dz * scale);
	if (lookAtValid && microphonePlacementAuthored(placement))
	{
		const Real pull = placement.pullTowardsTerrainLookAtPoint;
		microphonePos.x += (lookAt.x - microphonePos.x) * pull;
		microphonePos.y += (lookAt.y - microphonePos.y) * pull;
	}
	orientation = previousOrientation;
	if (dx != 0.0f || dy != 0.0f)
	{
		orientation.set(-dx, -dy, 0.0f);
		orientation.normalize();
	}
}

//-------------------------------------------------------------------------------------------------
void AudioManager::update()
{
	const Bool clientFrameOnly = TheGameLogic && TheFramePacer && TheFramePacer->isTimeFrozen() && !TheGameLogic->isGamePaused();
	if (m_scriptAudio->updateFade(TheGameLogic ? TheGameLogic->getFrame() : 0, clientFrameOnly))
		m_volumeHasChanged = TRUE;
	for (auto it = m_multiAudioHandles.begin(); it != m_multiAudioHandles.end();) {
		MultiAudioGroup& group = it->second;
		Bool playing = FALSE;
		for (const AudioHandle child : group.children)
			playing = playing || isCurrentlyPlaying(child);
		if (playing) {
			++it;
			continue;
		}
		std::vector<AsciiString> names;
		Bool loop = FALSE;
		if (group.loop && RetailLargeGroupAudio::expandMultiSound(group.event->getEventName(), names, loop))
			group.children = startMultiAudioChildren(group.event.get(), names, loop, it->first);
		else
			group.children.clear();
		if (group.children.empty())
			it = m_multiAudioHandles.erase(it);
		else
			++it;
	}
	for (auto& [token, loop] : m_logicLoops)
	{
		if (loop.handle >= AHSV_FirstHandle && isCurrentlyPlaying(loop.handle))
			continue;
		if (!loop.event)
			continue;
		AudioEventRTS copy(*loop.event);
		loop.handle = addAudioEvent(&copy);
	}
	if (!TheTacticalView)
		return;
	Coord3D cameraPivot = TheTacticalView->getPosition();
	Coord3D cameraPos = TheTacticalView->get3DCameraPosition();
	Coord3D microphonePos;
	Coord3D lookTo;
	placeMicrophone(m_audioSettings->m_microphone, cameraPos, cameraPivot, TRUE, m_listenerOrientation, microphonePos, lookTo);
	setListenerPosition( &microphonePos, &lookTo );
	RetailClientAudio::stepAnimationCulling(microphonePos);


	//Now determine if we would like to boost the volume based on the camera being close to the microphone!
	Real maxBoostScalar = m_audioSettings->m_zoomSoundVolumePercentageAmount;
	Real minDist = m_audioSettings->m_zoomMinDistance;
	Real maxDist = m_audioSettings->m_zoomMaxDistance;

	//We can't boost a sound above 100%, instead reduce the normal sound level.
	m_zoomVolume = 1.0f - maxBoostScalar;

	//Are we even using a boost?
	if( maxBoostScalar > 0.0f )
	{
		//How far away is the camera from the microphone?
		Coord3D vector = cameraPos;
		vector.sub( microphonePos );
		Real dist = vector.length();

		if( dist < minDist )
		{
			//Max volume!
			m_zoomVolume = 1.0f;
		}
		else if( dist < maxDist )
		{
			//Determine what the boost amount will be.
			Real scalar = (dist - minDist) / (maxDist - minDist);
			m_zoomVolume = 1.0f - scalar * maxBoostScalar;
		}
	}

	set3DVolumeAdjustment( m_zoomVolume );

	m_viewFootprintValid = TheTacticalView->getScreenCornerWorldPointsAtZ(&m_viewFootprint[0], &m_viewFootprint[1],
		&m_viewFootprint[2], &m_viewFootprint[3], cameraPivot.z) != PlaneClass::NO_INTERSECTION;
	m_offscreenZoomAmount = 0.0f;
	if (m_viewFootprintValid)
	{
		Real shortestEdgeSq = FLT_MAX;
		for (Int corner = 0; corner < 4; ++corner)
		{
			const Coord3D& a = m_viewFootprint[corner];
			const Coord3D& b = m_viewFootprint[(corner + 1) % 4];
			shortestEdgeSq = MIN(shortestEdgeSq, (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
		}
		const Real zeroEdge = m_audioSettings->m_zoomFadeZeroEffectEdgeLength;
		const Real fullEdge = m_audioSettings->m_zoomFadeFullEffectEdgeLength;
		if (shortestEdgeSq <= fullEdge * fullEdge)
			m_offscreenZoomAmount = 1.0f;
		else if (shortestEdgeSq < zeroEdge * zeroEdge)
			m_offscreenZoomAmount = (zeroEdge - WWMath::Sqrt(shortestEdgeSq)) / (zeroEdge - fullEdge);
	}
}

Real AudioManager::getOffscreenZoomGain(const AudioEventInfo* info, const Coord3D* position) const
{
	return info ? getOffscreenZoomGain(info->m_zoomedInOffscreenVolume, position) : 1.0f;
}

Real AudioManager::getOffscreenZoomGain(Real zoomedInPercent, const Coord3D* position) const
{
	if (!position || !TheTacticalView || !m_viewFootprintValid || m_offscreenZoomAmount <= 0.0f
		|| zoomedInPercent == 1.0f)
		return 1.0f;
	ICoord2D screen;
	if (TheTacticalView->worldToScreen(position, &screen))
		return 1.0f;
	Real distanceSq = FLT_MAX;
	for (Int corner = 0; corner < 4; ++corner)
	{
		const Coord3D& a = m_viewFootprint[corner];
		const Coord3D& b = m_viewFootprint[(corner + 1) % 4];
		const Real edgeX = b.x - a.x;
		const Real edgeY = b.y - a.y;
		const Real lengthSq = edgeX * edgeX + edgeY * edgeY;
		Real along = lengthSq > 0.0f ? ((position->x - a.x) * edgeX + (position->y - a.y) * edgeY) / lengthSq : 0.0f;
		along = MAX(0.0f, MIN(1.0f, along));
		const Real dx = a.x + edgeX * along - position->x;
		const Real dy = a.y + edgeY * along - position->y;
		distanceSq = MIN(distanceSq, dx * dx + dy * dy);
	}
	const Real fade = m_audioSettings->m_zoomFadeDistanceForMaxEffect;
	const Real fraction = distanceSq < fade * fade ? WWMath::Sqrt(distanceSq) / fade : 1.0f;
	return 1.0f - fraction * m_offscreenZoomAmount * (1.0f - zoomedInPercent);
}

//-------------------------------------------------------------------------------------------------
void AudioManager::getInfoForAudioEvent( const AudioEventRTS *eventToFindAndFill ) const
{
	if (!eventToFindAndFill) {
		return;
	}

	if (eventToFindAndFill->getAudioEventInfo()) {
		// already done
		return;
	}

	eventToFindAndFill->setAudioEventInfo(findAudioEventInfo(eventToFindAndFill->getEventName()));
}

//-------------------------------------------------------------------------------------------------
AudioHandle AudioManager::addAudioEvent(const AudioEventRTS *eventToAdd)
{
	playPendingLogicSounds();
	if (eventToAdd)
		RetailTestSwitches::traceAudioEvent(*eventToAdd);
	if (eventToAdd->getEventName().isEmpty() || eventToAdd->getEventName() == "NoSound") {
		return AHSV_NoSound;
	}
	std::vector<AsciiString> children;
	Bool loopPlaylist = FALSE;
	if (RetailLargeGroupAudio::expandMultiSound(eventToAdd->getEventName(), children, loopPlaylist)) {
		const AudioHandle group = allocateNewHandle();
		std::vector<AudioHandle> handles = startMultiAudioChildren(eventToAdd, children, loopPlaylist, group);
		if (handles.empty())
			return AHSV_NoSound;
		m_multiAudioHandles.emplace(group, MultiAudioGroup{std::move(handles), std::make_shared<AudioEventRTS>(*eventToAdd), loopPlaylist});
		return group;
	}

#ifdef INTENSIVE_AUDIO_DEBUG
	DEBUG_LOG(("AUDIO (%d): Received addAudioEvent('%s')", TheGameLogic->getFrame(), eventToAdd->getEventName().str()));
#endif
	if (!eventToAdd->getAudioEventInfo()) {
		getInfoForAudioEvent(eventToAdd);
		if (!eventToAdd->getAudioEventInfo()) {
			if (!RetailFileLayers::enabled())
				DEBUG_CRASH(("No info for requested audio event '%s'", eventToAdd->getEventName().str()));
			return AHSV_Error;
		}
	}

	const AudioType soundType = eventToAdd->getAudioEventInfo()->m_soundType;
	if (soundType == AT_AmbientStream &&
		(eventToAdd->getAudioEventInfo()->m_filename.isEmpty() || (eventToAdd->getAudioEventInfo()->m_type & ST_DEFAULT)))
		return AHSV_NoSound;

	if (!m_headlessVirtualPlayback)
	{
		switch (soundType)
		{
			case AT_Music:
				if (!isOn(AudioAffect_Music))
					return AHSV_NoSound;
				break;
			case AT_AmbientStream:
			case AT_SoundEffect:
				if (!isOn(AudioAffect_Sound) || !isOn(AudioAffect_Sound3D))
					return AHSV_NoSound;
				break;
			case AT_Streaming:
				if (getDisallowSpeech())
					return AHSV_NoSound;
				if (!isOn(AudioAffect_Speech))
					return AHSV_NoSound;
				break;
		}
	}

	// TheSuperHackers @info Scripted audio events are logical, i.e. synchronized across clients.
	// In retail mode this early return cannot be taken for such audio events as it skips code that changes the logical game seed values.
	// In non-retail mode logical audio events are decoupled from the CRC computation, so this early return is allowed.
#if RETAIL_COMPATIBLE_CRC
	const Bool logicalAudio = eventToAdd->getIsLogicalAudio();
#else
	const Bool logicalAudio = FALSE;
#endif
	const Bool notForLocal = !eventToAdd->getUninterruptible() && !shouldPlayLocally(eventToAdd);

	if (!logicalAudio && notForLocal)
	{
		return AHSV_NotForLocal;
	}

	RefCountPtr<DynamicAudioEventRTS> audioEvent;
	audioEvent.Assign_No_Add_Ref(newInstance(DynamicAudioEventRTS)(*eventToAdd));
	audioEvent->setPlayingHandle( allocateNewHandle() );
	audioEvent->generateFilename();	// which file are we actually going to play?
	eventToAdd->setPlayingAudioIndex( audioEvent->getPlayingAudioIndex() );
	audioEvent->generatePlayInfo();	// generate pitch shift and volume shift now as well
	const Real probability = audioEvent->getAudioEventInfo()->m_playFraction;
	if (probability <= 0.0f ||
		(probability < 1.0f && GameAudioRandomValueReal(0.0f, 1.0f) >= probability))
		return AHSV_NoSound;

	std::list<std::pair<AsciiString, Real>/**/>::iterator it;
	for (it = m_adjustedVolumes.begin(); it != m_adjustedVolumes.end(); ++it) {
		if (it->first == audioEvent->getEventName()) {
			audioEvent->setVolume(it->second);
			break;
		}
	}

#if RETAIL_COMPATIBLE_CRC
	if (notForLocal)
	{
		return AHSV_NotForLocal;
	}
#endif

	// cull muted audio
	if (audioEvent->getVolume() < m_audioSettings->m_minVolume) {
#ifdef INTENSIVE_AUDIO_DEBUG
		DEBUG_LOG((" - culled due to muting (%d).", audioEvent->getVolume()));
#endif
		return AHSV_Muted;
	}

	if (soundType == AT_Music)
	{
		m_music->addAudioEvent(audioEvent.Peek());
	}
	else
	{
		if (!m_sound->addAudioEvent(audioEvent.Peek()))
		{
			audioEvent.Clear();
		}
	}

	if( audioEvent != nullptr )
	{
		if (m_traceEnabled)
		{
			const ObjectID owner = audioEvent->getOwnerType() == OT_Object ? audioEvent->getObjectID() : INVALID_ID;
			const char* kind = (soundType == AT_Music) ? "music-queue" :
				((audioEvent->getAudioEventInfo()->m_type & ST_VOICE) ? "voice-queue" : "sound-queue");
			traceEvent(kind, owner, audioEvent->getPlayingHandle(), audioEvent->getEventName(),
				audioEvent->getLogicalTrackName().isNotEmpty() ? audioEvent->getLogicalTrackName().str() : nullptr);
		}
		return audioEvent->getPlayingHandle();
	}
	return AHSV_NoSound;
}

void AudioManager::traceEvent(const char *kind, ObjectID owner, AudioHandle handle, const AsciiString& eventName, const char *detail) const
{
	if (!m_traceEnabled)
		return;
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	if (detail && *detail)
		std::fprintf(stderr, "AUDIO TRACE frame=%u kind=%s owner=%u handle=%u event=%s detail=%s\n",
			frame, kind, static_cast<UnsignedInt>(owner), static_cast<UnsignedInt>(handle), eventName.str(), detail);
	else
		std::fprintf(stderr, "AUDIO TRACE frame=%u kind=%s owner=%u handle=%u event=%s\n",
			frame, kind, static_cast<UnsignedInt>(owner), static_cast<UnsignedInt>(handle), eventName.str());
	std::fflush(stderr);
}

//-------------------------------------------------------------------------------------------------
Bool AudioManager::isValidAudioEvent(const AudioEventRTS *eventToCheck) const
{
	if (eventToCheck->getEventName().isEmpty()) {
		return false;
	}

	if (RetailLargeGroupAudio::isMultiSound(eventToCheck->getEventName()))
		return TRUE;
	getInfoForAudioEvent(eventToCheck);

	return (eventToCheck->getAudioEventInfo() != nullptr);
}

//-------------------------------------------------------------------------------------------------
Bool AudioManager::isValidAudioEvent( AudioEventRTS *eventToCheck ) const
{
	if( eventToCheck->getEventName().isEmpty() )
	{
		return false;
	}

	if (RetailLargeGroupAudio::isMultiSound(eventToCheck->getEventName()))
		return TRUE;
	getInfoForAudioEvent( eventToCheck );

	return( eventToCheck->getAudioEventInfo() );
}

//-------------------------------------------------------------------------------------------------
void AudioManager::addTrackName( const AsciiString& trackName )
{
	m_musicTracks.push_back(trackName);
}

//-------------------------------------------------------------------------------------------------
AsciiString AudioManager::nextTrackName(const AsciiString& currentTrack )
{
	std::vector<AsciiString>::iterator it;
	for (it = m_musicTracks.begin(); it != m_musicTracks.end(); ++it) {
		if (*it == currentTrack) {
			break;
		}
	}

	if (it != m_musicTracks.end()) {
		++it;
	}

	if (it == m_musicTracks.end()) {
		it = m_musicTracks.begin();
		if (it == m_musicTracks.end()) {
			return AsciiString::TheEmptyString;
		}
	}

	return *it;
}

//-------------------------------------------------------------------------------------------------
AsciiString AudioManager::prevTrackName(const AsciiString& currentTrack )
{
	std::vector<AsciiString>::reverse_iterator rit;
	for (rit = m_musicTracks.rbegin(); rit != m_musicTracks.rend(); ++rit) {
		if (*rit == currentTrack) {
			break;
		}
	}

	if (rit != m_musicTracks.rend()) {
		++rit;
	}

	if (rit == m_musicTracks.rend()) {
		rit = m_musicTracks.rbegin();
		if (rit == m_musicTracks.rend()) {
			return AsciiString::TheEmptyString;
		}
	}

	return *rit;
}

//-------------------------------------------------------------------------------------------------
void AudioManager::startLogicLoop(AudioHandle token, const AudioEventRTS& sound)
{
	stopLogicLoop(token);
	auto copy = std::make_shared<AudioEventRTS>(sound);
	const AudioHandle handle = addAudioEvent(copy.get());
	if (handle >= AHSV_FirstHandle)
		m_logicLoops[token] = {handle, std::move(copy)};
}

void AudioManager::stopLogicLoop(AudioHandle token)
{
	const auto found = m_logicLoops.find(token);
	if (found == m_logicLoops.end())
		return;
	const AudioHandle handle = found->second.handle;
	m_logicLoops.erase(found);
	if (handle >= AHSV_FirstHandle)
		removeAudioEvent(handle);
}

void AudioManager::startLogicSound(AudioHandle logicHandle, const AudioEventRTS& sound)
{
	AudioEventRTS copy(sound);
	m_logicHandles[logicHandle] = addAudioEvent(&copy);
}

AudioHandle AudioManager::resolveLogicHandle(AudioHandle handle) const
{
	if (!isLogicAudioHandle(handle))
		return handle;
	const auto found = m_logicHandles.find(handle);
	return found == m_logicHandles.end() ? AHSV_NoSound : found->second;
}

void AudioManager::removeAudioEvent(AudioHandle audioEvent)
{
	playPendingLogicSounds();
	if (const auto found = m_multiAudioHandles.find(audioEvent); found != m_multiAudioHandles.end()) {
		const std::vector<AudioHandle> children = found->second.children;
		m_multiAudioHandles.erase(found);
		for (const AudioHandle child : children)
			removeAudioEvent(child);
		return;
	}
	if (audioEvent == AHSV_StopTheMusic || audioEvent == AHSV_StopTheMusicFade) {
		m_music->removeAudioEvent(audioEvent);
		return;
	}

	if (audioEvent < AHSV_FirstHandle) {
		return;
	}

	AudioRequest *req = allocateAudioRequest();
	req->m_handleToInteractOn = audioEvent;
	req->m_request = AR_Stop;
	appendAudioRequest( req );
}

//-------------------------------------------------------------------------------------------------
void AudioManager::setAudioEventEnabled( AsciiString eventToAffect, Bool enable )
{
	setAudioEventVolumeOverride(eventToAffect, (enable ? -1.0f : 0.0f) );
}

//-------------------------------------------------------------------------------------------------
void AudioManager::setAudioEventVolumeOverride( AsciiString eventToAffect, Real newVolume )
{
	playPendingLogicSounds();
	if (eventToAffect == AsciiString::TheEmptyString) {
		m_adjustedVolumes.clear();
		return;
	}

	// Find any playing audio events and adjust their volume accordingly.
	if (newVolume != -1.0f) {
		adjustVolumeOfPlayingAudio(eventToAffect, newVolume);
	}

	std::list<std::pair<AsciiString, Real>/**/>::iterator it;
	for (it = m_adjustedVolumes.begin(); it != m_adjustedVolumes.end(); ++it) {
		if (it->first == eventToAffect) {
			if (newVolume == -1.0f) {
				m_adjustedVolumes.erase(it);
				return;
			} else {
				it->second = newVolume;
				return;
			}
		}
	}

	if (newVolume != -1.0f) {
		std::pair<AsciiString, Real> newPair;
		newPair.first = eventToAffect;
		newPair.second = newVolume;
		m_adjustedVolumes.push_front(newPair);
	}
}

//-------------------------------------------------------------------------------------------------
void AudioManager::removeAudioEvent( AsciiString eventToRemove )
{
	playPendingLogicSounds();
	removePlayingAudio( eventToRemove );
}

//-------------------------------------------------------------------------------------------------
void AudioManager::removeDisabledEvents()
{
	playPendingLogicSounds();
	removeAllDisabledAudio();
}

//-------------------------------------------------------------------------------------------------
Bool AudioManager::isCurrentlyPlaying( AudioHandle audioEvent )
{
	return true;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt AudioManager::translateSpeakerTypeToUnsignedInt( const AsciiString& speakerType )
{
	for (UnsignedInt i = 0; TheSpeakerTypes[i]; ++i) {
		if (TheSpeakerTypes[i] == speakerType) {
			return i;
		}
	}

	return 0;
}

//-------------------------------------------------------------------------------------------------
AsciiString AudioManager::translateUnsignedIntToSpeakerType( UnsignedInt speakerType )
{
	if (speakerType >= TheSpeakerTypesCount) {
		return TheSpeakerTypes[0];
	}

	return TheSpeakerTypes[speakerType];
}

//-------------------------------------------------------------------------------------------------
Bool AudioManager::isOn( AudioAffect whichToGet ) const
{
	if (whichToGet & AudioAffect_Music) {
		return m_musicOn;
	} else if (whichToGet & AudioAffect_Sound) {
		return m_soundOn;
	} else if (whichToGet & AudioAffect_Sound3D) {
		return m_sound3DOn;
	}

	// Speech
	return m_speechOn;
}

//-------------------------------------------------------------------------------------------------
void AudioManager::setOn( Bool turnOn, AudioAffect whichToAffect )
{
	playPendingLogicSounds();
	if (whichToAffect & AudioAffect_Music) {
		m_musicOn = turnOn;
	}

	if (whichToAffect & AudioAffect_Sound) {
		m_soundOn = turnOn;
	}

	if (whichToAffect & AudioAffect_Sound3D) {
		m_sound3DOn = turnOn;
	}

	if (whichToAffect & AudioAffect_Speech) {
		m_speechOn = turnOn;
	}
}

//-------------------------------------------------------------------------------------------------
void AudioManager::setVolume( Real volume, AudioAffect whichToAffect )
{
	playPendingLogicSounds();
	if (whichToAffect & AudioAffect_Music) {
		if (whichToAffect & AudioAffect_SystemSetting) {
			m_systemMusicVolume = volume;
		} else {
			m_scriptMusicVolume = volume;
		}

		const Real newVolume = m_scriptMusicVolume * m_systemMusicVolume;
		if (m_musicVolume != newVolume)
		{
			m_musicVolume = newVolume;
			m_volumeHasChanged = true;
		}
	}

	if (whichToAffect & AudioAffect_Sound) {
		if (whichToAffect & AudioAffect_SystemSetting) {
			m_systemSoundVolume = volume;
		} else {
			m_scriptSoundVolume = volume;
		}

		const Real newVolume = m_scriptSoundVolume * m_systemSoundVolume;
		if (m_soundVolume != newVolume)
		{
			m_soundVolume = newVolume;
			m_volumeHasChanged = true;
		}
	}

	if (whichToAffect & AudioAffect_Sound3D) {
		if (whichToAffect & AudioAffect_SystemSetting) {
			m_systemSound3DVolume = volume;
		} else {
			m_scriptSound3DVolume = volume;
		}

		const Real newVolume = m_scriptSound3DVolume * m_systemSound3DVolume;
		if (m_sound3DVolume != newVolume)
		{
			m_sound3DVolume = newVolume;
			m_volumeHasChanged = true;
		}
	}

	if (whichToAffect & AudioAffect_Speech) {
		if (whichToAffect & AudioAffect_SystemSetting) {
			m_systemSpeechVolume = volume;
		} else {
			m_scriptSpeechVolume = volume;
		}

		const Real newVolume = m_scriptSpeechVolume * m_systemSpeechVolume;
		if (m_speechVolume != newVolume)
		{
			m_speechVolume = newVolume;
			m_volumeHasChanged = true;
		}
	}
}

//-------------------------------------------------------------------------------------------------
Real AudioManager::getVolume( AudioAffect whichToGet )
{
	const Bool system = (whichToGet & AudioAffect_SystemSetting) != 0;
	if (whichToGet & AudioAffect_Music) {
		return system ? m_systemMusicVolume : m_musicVolume;
	} else if (whichToGet & AudioAffect_Sound) {
		return system ? m_systemSoundVolume : m_soundVolume;
	} else if (whichToGet & AudioAffect_Sound3D) {
		return system ? m_systemSound3DVolume : m_sound3DVolume;
	}

	// Speech
	return system ? m_systemSpeechVolume : m_speechVolume;
}

void AudioManager::setAmbientVolume(Real volume)
{
	m_volumeHasChanged |= m_ambientVolume != volume;
	m_ambientVolume = volume;
}

void AudioManager::setMovieVolume(Real volume)
{
	m_volumeHasChanged |= m_movieVolume != volume;
	m_movieVolume = volume;
}

Real AudioManager::getScriptVolume( AudioAffect whichToGet ) const
{
	switch (whichToGet)
	{
	case AudioAffect_Music: return m_scriptMusicVolume;
	case AudioAffect_Sound: return m_scriptSoundVolume;
	case AudioAffect_Sound3D: return m_scriptSound3DVolume;
	case AudioAffect_Speech: return m_scriptSpeechVolume;
	default: return 1.0f;
	}
}

//-------------------------------------------------------------------------------------------------
void AudioManager::set3DVolumeAdjustment( Real volumeAdjustment )
{
	const Real newVolume = clamp(0.0f, volumeAdjustment * m_scriptSound3DVolume * m_systemSound3DVolume, 1.0f);

	if (m_sound3DVolume != newVolume)
	{
		m_sound3DVolume = newVolume;
		m_volumeHasChanged = true;
	}
}

//-------------------------------------------------------------------------------------------------
void AudioManager::setListenerPosition( const Coord3D *newListenerPos, const Coord3D *newListenerOrientation )
{
	m_listenerPosition = *newListenerPos;
	m_listenerOrientation = *newListenerOrientation;
}

//-------------------------------------------------------------------------------------------------
const Coord3D *AudioManager::getListenerPosition() const
{
	return &m_listenerPosition;
}

//-------------------------------------------------------------------------------------------------
AudioRequest *AudioManager::allocateAudioRequest()
{
	AudioRequest *audioReq = newInstance(AudioRequest);
	audioReq->m_requiresCheckForSample = false;
	return audioReq;
}

//-------------------------------------------------------------------------------------------------
void AudioManager::releaseAudioRequest( AudioRequest *requestToRelease )
{
	deleteInstance(requestToRelease);
}

//-------------------------------------------------------------------------------------------------
void AudioManager::appendAudioRequest( AudioRequest *request )
{
	m_audioRequests.push_back(request);
}

//-------------------------------------------------------------------------------------------------
// Remove all pending audio requests
void AudioManager::removeAllAudioRequests()
{
	std::list<AudioRequest*>::iterator it;
	for ( it = m_audioRequests.begin(); it != m_audioRequests.end(); ++it ) {
		releaseAudioRequest( *it );
	}
	m_audioRequests.clear();
}

//-------------------------------------------------------------------------------------------------
void AudioManager::processRequestList()
{

}

//-------------------------------------------------------------------------------------------------
AudioEventInfo *AudioManager::newAudioEventInfo( AsciiString audioName )
{
	AudioEventInfo *eventInfo = findAudioEventInfo(audioName);
	if (eventInfo) {
		DEBUG_CRASH(("Requested add of '%s' multiple times. Is this intentional? - jkmcd", audioName.str()));
		return eventInfo;
	}

	m_allAudioEventInfo[audioName] = newInstance(AudioEventInfo);
	return m_allAudioEventInfo[audioName];
}

//-------------------------------------------------------------------------------------------------
// Add an AudioEventInfo structure allocated elsewhere to the audio event list
void AudioManager::addAudioEventInfo( AudioEventInfo * newEvent )
{
  // Warning: Don't try to copy the structure. It may be a derived class
  AudioEventInfo *eventInfo = findAudioEventInfo( newEvent->m_audioName );
  if (eventInfo)
  {
    DEBUG_CRASH(("Requested add of '%s' multiple times. Is this intentional? - jkmcd", newEvent->m_audioName.str()));
    *eventInfo = *newEvent;
  }
  else
  {
    m_allAudioEventInfo[newEvent->m_audioName] = newEvent;
  }
}

//-------------------------------------------------------------------------------------------------
AudioEventInfo *AudioManager::findAudioEventInfo( AsciiString eventName ) const
{
	AudioEventInfoHash::const_iterator it;
	it = m_allAudioEventInfo.find(eventName);
	if (it == m_allAudioEventInfo.end()) {
		return nullptr;
	}

	return (*it).second;
}

//-------------------------------------------------------------------------------------------------
// Remove all AudioEventInfo's with the m_isLevelSpecific flag
void AudioManager::removeLevelSpecificAudioEventInfos()
{
  AudioEventInfoHash::iterator it = m_allAudioEventInfo.begin();

  while ( it != m_allAudioEventInfo.end() )
  {
    AudioEventInfoHash::iterator next = it; // Make sure erase doesn't cause problems
    next++;

    if ( it->second->isLevelSpecific() )
    {
      deleteInstance(it->second);
      m_allAudioEventInfo.erase( it );
    }

    it = next;
  }

}

//-------------------------------------------------------------------------------------------------
const AudioSettings *AudioManager::getAudioSettings() const
{
	return m_audioSettings;
}

//-------------------------------------------------------------------------------------------------
AudioSettings *AudioManager::friend_getAudioSettings()
{
	return m_audioSettings;
}

//-------------------------------------------------------------------------------------------------
const MiscAudio *AudioManager::getMiscAudio() const
{
	return m_miscAudio;
}

//-------------------------------------------------------------------------------------------------
MiscAudio *AudioManager::friend_getMiscAudio()
{
	return m_miscAudio;
}

//-------------------------------------------------------------------------------------------------
const FieldParse *AudioManager::getFieldParseTable() const
{
	return audioSettingsFieldParseTable + (RetailFileLayers::enabled() && !INIAudit::isEnabled() ? 0 : 1);
}

//-------------------------------------------------------------------------------------------------
void AudioManager::refreshCachedVariables()
{
	m_hardwareAccel = isCurrentProviderHardwareAccelerated();
	m_surroundSpeakers = isCurrentSpeakerTypeSurroundSound();
}

//-------------------------------------------------------------------------------------------------
Real AudioManager::getAudioLengthMS( const AudioEventRTS *event )
{
	if (!event->getAudioEventInfo()) {
		getInfoForAudioEvent(event);
		if (!event->getAudioEventInfo()) {
			return 0.0f;
		}
	}

	if (event->getAudioEventInfo()->m_soundType == AT_AmbientStream)
		return 0.0f;

	AudioEventRTS tmpEvent = *event;

	tmpEvent.generateFilename(FALSE, TRUE);
	tmpEvent.generatePlayInfo(TRUE);
	return getFileLengthMS(tmpEvent.getAttackFilename()) +
				 getFileLengthMS(tmpEvent.getFilename()) +
				 getFileLengthMS(tmpEvent.getDecayFilename());
}

//-------------------------------------------------------------------------------------------------
Bool AudioManager::isMusicAlreadyLoaded() const
{
	// GeneralsX @bugfix felipebraz 10/07/2026 Fix game crash on Linux when some music files are missing by checking until a valid one is found
	AudioEventInfoHash::const_iterator it;
	for (it = m_allAudioEventInfo.begin(); it != m_allAudioEventInfo.end(); ++it) {
		if (it->second) {
			const AudioEventInfo *aet = it->second;
			if (aet->m_soundType == AT_Music) {
				AudioEventRTS aud;
				aud.setAudioEventInfo(aet);
				aud.generateFilename();
				
				AsciiString astr = aud.getFilename();
				if (TheFileSystem->doesFileExist(astr.str())) {
					return TRUE;
				}
			}
		}
	}
	
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void AudioManager::findAllAudioEventsOfType( AudioType audioType, std::vector<AudioEventInfo*>& allEvents )
{
	AudioEventInfoHashIt it;
	for (it = m_allAudioEventInfo.begin(); it != m_allAudioEventInfo.end(); ++it) {
		AudioEventInfo *aud = (*it).second;
		if (aud->m_soundType == audioType) {
			allEvents.push_back(aud);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool AudioManager::isCurrentProviderHardwareAccelerated()
{
	for (Int i = 0; i < MAX_HW_PROVIDERS; ++i) {
		if (getProviderName(getSelectedProvider()) == m_audioSettings->m_preferred3DProvider[i]) {
			return TRUE;
		}
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool AudioManager::isCurrentSpeakerTypeSurroundSound()
{
	return (getSpeakerType() == m_audioSettings->m_defaultSpeakerType3D);
}

//-------------------------------------------------------------------------------------------------
Bool AudioManager::shouldPlayLocally(const AudioEventRTS *audioEvent)
{
	Player *localPlayer = ThePlayerList->getLocalPlayer();
	if( !localPlayer->isPlayerActive() )
	{
		//We are dead, thus are observing. Get the player we are observing. It's
		//possible that we're not looking at any player, therefore it can be null.
		localPlayer = TheControlBar->getObserverLookAtPlayer();
	}

	const AudioEventInfo *ei = audioEvent->getAudioEventInfo();

	// Music should always play locally.
	if (ei->m_soundType == AT_Music) {
		return TRUE;
	}

	if (!BitIsSet(ei->m_type, (ST_PLAYER | ST_ALLIES | ST_ENEMIES | ST_EVERYONE))) {
		DEBUG_CRASH(("No player restrictions specified for '%s'. Using Everyone.", ei->m_audioName.str()));
		return TRUE;
	}

	if (BitIsSet(ei->m_type, ST_EVERYONE)) {
		return TRUE;
	}

	Player *owningPlayer = ThePlayerList->getNthPlayer(audioEvent->getPlayerIndex());

	if (BitIsSet(ei->m_type, ST_PLAYER) && BitIsSet(ei->m_type, ST_UI) && owningPlayer == nullptr) {
		DEBUG_ASSERTCRASH(!TheGameLogic->isInGameLogicUpdate(), ("Playing %s sound -- player-based UI sound without specifying a player.", ei->m_audioName.str()));
		return TRUE;
	}

	if (owningPlayer == nullptr) {
		DEBUG_CRASH(("Sound '%s' expects an owning player, but the audio event that created it didn't specify one.", ei->m_audioName.str()));
		return FALSE;
	}

	if( !localPlayer )
	{
		return FALSE;
	}

	const Team *localTeam = localPlayer->getDefaultTeam();
	if (localTeam == nullptr) {
		return FALSE;
	}

	if (BitIsSet(ei->m_type, ST_PLAYER))  {
		return owningPlayer == localPlayer;
	}

	if (BitIsSet(ei->m_type, ST_ALLIES)) {
		// We have to also check that the owning player isn't the local player, because PLAYER
		// wasn't specified, or we wouldn't have gotten here.
		return (owningPlayer != localPlayer) && owningPlayer->getRelationship(localTeam) == ALLIES;
	}

	if (BitIsSet(ei->m_type, ST_ENEMIES)) {
		return owningPlayer->getRelationship(localTeam) == ENEMIES;
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
AudioHandle AudioManager::allocateNewHandle()
{
	// note, intentionally a post increment rather than a pre increment.
	return theAudioHandlePool++;
}

//-------------------------------------------------------------------------------------------------
void AudioManager::muteAudio( MuteAudioReason reason )
{
	m_muteReasonBits |= 1u << reason;

	DEBUG_LOG(("AudioManager::muteAudio(%s): m_muteReason=%u muted=%d",
		MuteAudioReasonNames[reason], m_muteReasonBits, (int)(m_muteReasonBits != 0)));

	if (m_muteReasonBits == 0 || m_savedValues)
		return;

	// Make all the audio go silent.
	m_savedValues = NEW Real[NUM_VOLUME_TYPES];
	m_savedValues[VOLUME_TYPE_MUSIC] = m_systemMusicVolume;
	m_savedValues[VOLUME_TYPE_SOUND] = m_systemSoundVolume;
	m_savedValues[VOLUME_TYPE_SOUND3D] = m_systemSound3DVolume;
	m_savedValues[VOLUME_TYPE_SPEECH] = m_systemSpeechVolume;

	// Now, set them all to 0.
	setVolume(0.0f, (AudioAffect) (AudioAffect_All | AudioAffect_SystemSetting));
	m_volumeHasChanged = TRUE;
}

//-------------------------------------------------------------------------------------------------
void AudioManager::unmuteAudio( MuteAudioReason reason )
{
	m_muteReasonBits &= ~(1u << reason);

	DEBUG_LOG(("AudioManager::unmuteAudio(%s): m_muteReason=%u muted=%d",
		MuteAudioReasonNames[reason], m_muteReasonBits, (int)(m_muteReasonBits != 0)));

	if (m_muteReasonBits != 0 || !m_savedValues)
		return;

	// Restore the previous audio values.
	setVolume(m_savedValues[VOLUME_TYPE_MUSIC], (AudioAffect) (AudioAffect_Music | AudioAffect_SystemSetting));
	setVolume(m_savedValues[VOLUME_TYPE_SOUND], (AudioAffect) (AudioAffect_Sound | AudioAffect_SystemSetting));
	setVolume(m_savedValues[VOLUME_TYPE_SOUND3D], (AudioAffect) (AudioAffect_Sound3D | AudioAffect_SystemSetting));
	setVolume(m_savedValues[VOLUME_TYPE_SPEECH], (AudioAffect) (AudioAffect_Speech | AudioAffect_SystemSetting));
	m_volumeHasChanged = TRUE;

	// Now, blow away the old volumes.
	delete [] m_savedValues;
	m_savedValues = nullptr;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void INI::parseAudioSettingsDefinition( INI *ini )
{
	ini->initFromINI(TheAudio->friend_getAudioSettings(), TheAudio->getFieldParseTable());

	// time to override the volume settings, default 3-D provider, and speaker setup with the
	// ones stored from the prefs
	OptionPreferences prefs;

	TheAudio->setPreferredProvider(prefs.getPreferred3DProvider());
	TheAudio->setPreferredSpeaker(prefs.getSpeakerType());

	Real relative2DVolume = TheAudio->getAudioSettings()->m_relative2DVolume;
	relative2DVolume = MIN( 1.0f, MAX( -1.0f, relative2DVolume ) );

	TheAudio->friend_getAudioSettings()->m_preferredSoundVolume		= prefs.getSoundVolume() / 100.0f;
	TheAudio->friend_getAudioSettings()->m_preferred3DSoundVolume	= prefs.get3DSoundVolume() / 100.0f;
	TheAudio->friend_getAudioSettings()->m_preferredSpeechVolume	= prefs.getSpeechVolume() / 100.0f;
	TheAudio->friend_getAudioSettings()->m_preferredMusicVolume		= prefs.getMusicVolume() / 100.0f;
	TheAudio->friend_getAudioSettings()->m_preferredMoneyTransactionVolume = prefs.getMoneyTransactionVolume() / 100.0f;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
void parseSpeakerType( INI *ini, void *instance, void *store, const void* userData )
{
	AsciiString str;
	ini->parseAsciiString( ini, instance, &str, userData );

	(*(UnsignedInt*)store) = TheAudio->translateSpeakerTypeToUnsignedInt(str);
}

