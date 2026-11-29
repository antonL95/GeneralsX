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


#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/MiscAudio.h"
#include "Common/INI.h"

const FieldParse MiscAudio::m_fieldParseTable[] =
{
	{ "RadarNotifyUnitUnderAttackSound",			INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_radarUnitUnderAttackSound ) },
	{ "RadarNotifyHarvesterUnderAttackSound",	INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_radarHarvesterUnderAttackSound ) },
	{ "RadarNotifyStructureUnderAttackSound", INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_radarStructureUnderAttackSound ) },
	{ "RadarNotifyUnderAttackSound",					INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_radarUnderAttackSound ) },
	{ "RadarNotifyInfiltrationSound",					INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_radarInfiltrationSound ) },
	{ "RadarNotifyOnlineSound",								INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_radarOnlineSound ) },
	{ "RadarNotifyOfflineSound",							INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_radarOfflineSound ) },
	{ "DefectorTimerTickSound",			  				INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_defectorTimerTickSound ) },
	{ "DefectorTimerDingSound",			  				INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_defectorTimerDingSound ) },
	{ "LockonTickSound",			  							INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_lockonTickSound ) },
	{ "AllCheerSound",												INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_allCheerSound )	},
	{ "BattleCrySound",												INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_battleCrySound )	},
	{ "GUIClickSound",												INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_guiClickSound )	},
	{ "NoCanDoSound",													INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_noCanDoSound )	},
	{ "StealthDiscoveredSound",								INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_stealthDiscoveredSound ) },
	{ "StealthNeutralizedSound",							INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_stealthNeutralizedSound ) },
	{ "MoneyDepositSound",										INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_moneyDepositSound ) },
	{ "MoneyWithdrawSound",										INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_moneyWithdrawSound ) },
	{ "BuildingDisabled",											INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_buildingDisabled ) },
	{ "BuildingReenabled",										INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_buildingReenabled ) },
	{ "VehicleDisabled",											INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_vehicleDisabled ) },
	{ "VehicleReenabled",											INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_vehicleReenabled ) },
	{ "SplatterVehiclePilotsBrain",						INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_splatterVehiclePilotsBrain ) },
	{ "TerroristInCarMoveVoice",							INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_terroristInCarMoveVoice ) },
	{ "TerroristInCarAttackVoice",						INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_terroristInCarAttackVoice ) },
	{ "TerroristInCarSelectVoice",						INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_terroristInCarSelectVoice ) },
	{ "CrateHeal",														INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_crateHeal ) },
	{ "CrateShroud",													INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_crateShroud ) },
	{ "CrateSalvage",													INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_crateSalvage ) },
	{ "CrateFreeUnit",												INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_crateFreeUnit ) },
	{ "CrateMoney",														INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_crateMoney ) },
	{ "UnitPromoted",													INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_unitPromoted ) },
	{ "RepairSparks",													INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_repairSparks ) },
	{ "SabotageShutDownBuilding",							INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_sabotageShutDownBuilding ) },
	{ "SabotageResetTimeBuilding",						INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_sabotageResetTimerBuilding ) },
  { "AircraftWheelScreech",									INI::parseAudioEventRTS, nullptr, offsetof( MiscAudio, m_aircraftWheelScreech ) },

	{ "BeaconPlacedSound", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_beaconPlacedSound) },
	{ "GenericRadarEvent", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_genericRadarEvent) },
	{ "BeaconPlacementFailed", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_beaconPlacementFailed) },
	{ "EnterCloseCombat", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_enterCloseCombat) },
	{ "ExitCloseCombat", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_exitCloseCombat) },
	{ "IncomingChatNotification", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_incomingChatNotification) },
	{ "PrivateMessageNotification", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_privateMessageNotification) },
	{ "BuddyMessageNotification", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_buddyMessageNotification) },
	{ "GameSpyCommunicatorOpen", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_gameSpyCommunicatorOpen) },
	{ "EnabledHotKeyPressed", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_enabledHotKeyPressed) },
	{ "DisabledHotKeyPressed", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_disabledHotKeyPressed) },
	{ "DisabledButtonClicked", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_disabledButtonClicked) },
	{ "LowLODShellMusic", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_lowLODShellMusic) },
	{ "HighLODShellMusic", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_highLODShellMusic) },
	{ "ScoreScreenMusic", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_scoreScreenMusic) },
	{ "ShellMapLoadMusic", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_shellMapLoadMusic) },
	{ "FullScreenSubMenuMusic", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_fullScreenSubMenuMusic) },
	{ "SaveFileLoadMusic", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_saveFileLoadMusic) },
	{ "CreditsMusic", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_creditsMusic) },
	{ "VolumeSampleMusic", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_volumeSampleMusic) },
	{ "VolumeSampleSoundFX", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_volumeSampleSoundFX) },
	{ "VolumeSampleVoice", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_volumeSampleVoice) },
	{ "VolumeSampleAmbient", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_volumeSampleAmbient) },
	{ "VolumeSampleMovie", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_volumeSampleMovie) },
	{ "MissionBriefingCharacterClick", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_missionBriefingCharacterClick) },
	{ "ComboBoxClick", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_comboBoxClick) },
	{ "RIFThingTemplateReloadedSound", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_rifThingTemplateReloadedSound) },
	{ "RIFObjectsRefreshedSound", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_rifObjectsRefreshedSound) },
	{ "FastForwardModeOn", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_fastForwardModeOn) },
	{ "FastForwardModeOff", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_fastForwardModeOff) },
	{ "RallyPointSet", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_rallyPointSet) },
	{ "UnableToSetRallyPoint", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_unableToSetRallyPoint) },
	{ "PlanningModeOrderGiven", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_planningModeOrderGiven) },
	{ "BuildingPlacementSound", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_buildingPlacementSound) },
	{ "BadBuildingPlacementSound", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_badBuildingPlacementSound) },
	{ "WallPlacementSound", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_wallPlacementSound) },
	{ "TargetObjectWithSpecialPowerSound", INI::parseAudioEventRTS, nullptr, offsetof(MiscAudio, m_targetObjectWithSpecialPowerSound) },
	{ nullptr, nullptr, nullptr, 0 }
};


//-------------------------------------------------------------------------------------------------
void INI::parseMiscAudio( INI *ini )
{
	ini->initFromINI(TheAudio->friend_getMiscAudio(), MiscAudio::m_fieldParseTable);
}
