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

// FILE: Weapon.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, November 2001
// Desc:   Weapon descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_DEATH_NAMES
#define DEFINE_WEAPONBONUSCONDITION_NAMES
#define DEFINE_WEAPONBONUSFIELD_NAMES
#define DEFINE_WEAPONCOLLIDEMASK_NAMES
#define DEFINE_WEAPONAFFECTSMASK_NAMES
#define DEFINE_WEAPONRELOAD_NAMES
#define DEFINE_WEAPONPREFIRE_NAMES

#include "Common/crc.h"
#include "Common/CRCDebug.h"
#include "Common/GameAudio.h"
#include "Common/GameState.h"
#include "Common/HordeFormation.h"
#include "Common/INI.h"
#include "Common/INIAudit.h"
#include "Common/PerfTimer.h"
#include "Common/RandomValue.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/RotwkDuration.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"

#include "GameLogic/BuildingReachRules.h"
#include "GameLogic/Module/GeometryUpgrade.h"
#include "GameLogic/Damage.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RetailLogicBenchmark.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/MeleeApproachRules.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/LaserUpdate.h"
#include "GameLogic/Module/RetailGate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/WeaponNuggetRules.h"
#include "GameLogic/WeaponCadenceRules.h"
#include "GameLogic/Module/ActiveBody.h"

#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/GiantBirdAIUpdate.h"
#include "GameLogic/Module/ProjectileStreamUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/RetailRegistryDump.h"

#define RATIONALIZE_ATTACK_RANGE
#define ATTACK_RANGE_IS_2D

#ifdef ATTACK_RANGE_IS_2D
	const DistanceCalculationType ATTACK_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_2D;
#else
	const DistanceCalculationType ATTACK_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_3D;
#endif


// damage is ALWAYS 3d
const DistanceCalculationType DAMAGE_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_3D;

static Bool isWithinRunningDownRange(const WeaponTemplate& weapon, const Object* source, const Object* target)
{
	if (!target || !weapon.isMeleeWeapon() || !source->testStatus(OBJECT_STATUS_RUNNING_DOWN_FROM_BEHIND) ||
		source->getLayer() != target->getLayer() || !target->isMobile() || target->isAirborneTarget())
		return FALSE;

	const AIUpdateInterface* ai = source->getAI();
	if (!ai || ai->getCurrentVictim() != target)
		return FALSE;

	const Real limit = TheAI->getAiData()->m_chaseFromBehindLimit;
	return limit > 0.0f && ThePartitionManager->getDistanceSquared(source, target, FROM_BOUNDINGSPHERE_2D) < sqr(limit);
}

//-------------------------------------------------------------------------------------------------
static void parsePerVetLevelAsciiString( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	AsciiString* s = (AsciiString*)store;
	VeterancyLevel v = (VeterancyLevel)INI::scanIndexList(ini->getNextToken(), TheVeterancyNames);
	s[v] = ini->getNextAsciiString();
}

//-------------------------------------------------------------------------------------------------
static void parseAllVetLevelsAsciiString( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	AsciiString* s = (AsciiString*)store;
	AsciiString a = ini->getNextAsciiString();
	for (Int i = LEVEL_FIRST; i <= LEVEL_LAST; ++i)
		s[i] = a;
}

//-------------------------------------------------------------------------------------------------
static void parsePerVetLevelFXList( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	typedef const FXList* ConstFXListPtr;
	ConstFXListPtr* s = (ConstFXListPtr*)store;
	VeterancyLevel v = (VeterancyLevel)INI::scanIndexList(ini->getNextToken(), TheVeterancyNames);
	const FXList* fx = nullptr;
	INI::parseFXList(ini, nullptr, &fx, nullptr);
	s[v] = fx;
}

//-------------------------------------------------------------------------------------------------
static void parseAllVetLevelsFXList( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	typedef const FXList* ConstFXListPtr;
	ConstFXListPtr* s = (ConstFXListPtr*)store;
	const FXList* fx = nullptr;
	INI::parseFXList(ini, nullptr, &fx, nullptr);
	for (Int i = LEVEL_FIRST; i <= LEVEL_LAST; ++i)
		s[i] = fx;
}

//-------------------------------------------------------------------------------------------------
static void parsePerVetLevelPSys( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	typedef const ParticleSystemTemplate* ConstParticleSystemTemplatePtr;
	ConstParticleSystemTemplatePtr* s = (ConstParticleSystemTemplatePtr*)store;
	VeterancyLevel v = (VeterancyLevel)INI::scanIndexList(ini->getNextToken(), TheVeterancyNames);
	ConstParticleSystemTemplatePtr pst = nullptr;
	INI::parseParticleSystemTemplate(ini, nullptr, &pst, nullptr);
	s[v] = pst;
}

//-------------------------------------------------------------------------------------------------
static void parseAllVetLevelsPSys( INI* ini, void* /*instance*/, void * store, const void* /*userData*/ )
{
	typedef const ParticleSystemTemplate* ConstParticleSystemTemplatePtr;
	ConstParticleSystemTemplatePtr* s = (ConstParticleSystemTemplatePtr*)store;
	ConstParticleSystemTemplatePtr pst = nullptr;
	INI::parseParticleSystemTemplate(ini, nullptr, &pst, nullptr);
	for (Int i = LEVEL_FIRST; i <= LEVEL_LAST; ++i)
		s[i] = pst;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
WeaponStore *TheWeaponStore = nullptr;					///< the weapon store definition


///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
const FieldParse WeaponTemplate::TheWeaponTemplateFieldParseTable[] =
{

	{ "PrimaryDamage",						INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_primaryDamage) },
	{ "PrimaryDamageRadius",			INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_primaryDamageRadius) },
	{ "SecondaryDamage",					INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_secondaryDamage) },
	{ "SecondaryDamageRadius",		INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_secondaryDamageRadius) },
	{ "ShockWaveAmount",					INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_shockWaveAmount) },
	{ "ShockWaveRadius",					INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_shockWaveRadius) },
	{ "ShockWaveTaperOff",				INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_shockWaveTaperOff) },
	{ "AttackRange",							INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_attackRange) },
	{ "MinimumAttackRange",				INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_minimumAttackRange) },
	{ "RequestAssistRange",				INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_requestAssistRange) },
	{ "AcceptableAimDelta",				INI::parseAngleReal,										nullptr,							offsetof(WeaponTemplate, m_aimDelta) },
	{ "ScatterRadius",						INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_scatterRadius) },
	{ "ScatterTargetScalar",			INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_scatterTargetScalar) },
	{ "ScatterRadiusVsInfantry",	INI::parseReal,													nullptr,							offsetof( WeaponTemplate, m_infantryInaccuracyDist ) },
	{ "DamageType",								DamageTypeFlags::parseSingleBitFromINI,	nullptr,							offsetof(WeaponTemplate, m_damageType) },
	{ "DamageStatusType",					ObjectStatusMaskType::parseSingleBitFromINI,	nullptr,				offsetof(WeaponTemplate, m_damageStatusType) },
	{ "DeathType",								INI::parseIndexList,										TheDeathNames,		offsetof(WeaponTemplate, m_deathType) },
	{ "WeaponSpeed",							INI::parseVelocityReal,									nullptr,							offsetof(WeaponTemplate, m_weaponSpeed) },
	{ "MinWeaponSpeed",						INI::parseVelocityReal,									nullptr,							offsetof(WeaponTemplate, m_minWeaponSpeed) },
	{ "ScaleWeaponSpeed",					INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_isScaleWeaponSpeed) },
	{ "WeaponRecoil",							INI::parseAngleReal,										nullptr,							offsetof(WeaponTemplate, m_weaponRecoil) },
	{ "MinTargetPitch",						INI::parseAngleReal,										nullptr,							offsetof(WeaponTemplate, m_minTargetPitch) },
	{ "MaxTargetPitch",						INI::parseAngleReal,										nullptr,							offsetof(WeaponTemplate, m_maxTargetPitch) },
	{ "RadiusDamageAngle",				INI::parseAngleReal,										nullptr,							offsetof(WeaponTemplate, m_radiusDamageAngle) },
	{ "ProjectileObject",					INI::parseAsciiString,									nullptr,							offsetof(WeaponTemplate, m_projectileName) },
	{ "FireSound",								INI::parseAudioEventRTS,								nullptr,							offsetof(WeaponTemplate, m_fireSound) },
	{ "FireSoundLoopTime",				INI::parseDurationUnsignedInt,					nullptr,							offsetof(WeaponTemplate, m_fireSoundLoopTime) },
	{ "FireFX",											parseAllVetLevelsFXList,							nullptr,							offsetof(WeaponTemplate, m_fireFXs) },
	{ "ProjectileDetonationFX",			parseAllVetLevelsFXList,							nullptr,							offsetof(WeaponTemplate, m_projectileDetonateFXs) },
	{ "FireOCL",										parseAllVetLevelsAsciiString,					nullptr,							offsetof(WeaponTemplate, m_fireOCLNames) },
	{ "ProjectileDetonationOCL",		parseAllVetLevelsAsciiString,					nullptr,							offsetof(WeaponTemplate, m_projectileDetonationOCLNames) },
	{ "ProjectileExhaust",					parseAllVetLevelsPSys,								nullptr,							offsetof(WeaponTemplate, m_projectileExhausts) },
	{ "VeterancyFireFX",										parsePerVetLevelFXList,				nullptr,							offsetof(WeaponTemplate, m_fireFXs) },
	{ "VeterancyProjectileDetonationFX",		parsePerVetLevelFXList,				nullptr,							offsetof(WeaponTemplate, m_projectileDetonateFXs) },
	{ "VeterancyFireOCL",										parsePerVetLevelAsciiString,	nullptr,							offsetof(WeaponTemplate, m_fireOCLNames) },
	{ "VeterancyProjectileDetonationOCL",		parsePerVetLevelAsciiString,	nullptr,							offsetof(WeaponTemplate, m_projectileDetonationOCLNames) },
	{ "VeterancyProjectileExhaust",					parsePerVetLevelPSys,					nullptr,							offsetof(WeaponTemplate, m_projectileExhausts) },
	{ "ClipSize",									INI::parseInt,													nullptr,							offsetof(WeaponTemplate, m_clipSize) },
	{ "ContinuousFireOne",				INI::parseInt,													nullptr,							offsetof(WeaponTemplate, m_continuousFireOneShotsNeeded) },
	{ "ContinuousFireTwo",				INI::parseInt,													nullptr,							offsetof(WeaponTemplate, m_continuousFireTwoShotsNeeded) },
	{ "ContinuousFireCoast",			INI::parseDurationUnsignedInt,					nullptr,							offsetof(WeaponTemplate, m_continuousFireCoastFrames) },
 	{ "AutoReloadWhenIdle",				INI::parseDurationUnsignedInt,					nullptr,							offsetof(WeaponTemplate, m_autoReloadWhenIdleFrames) },
	{ "ClipReloadTime",						WeaponTemplate::parseClipReloadTime,			nullptr,							offsetof(WeaponTemplate, m_clipReloadTime) },
	{ "DelayBetweenShots",				WeaponTemplate::parseShotDelay,					nullptr,							0 },
	{ "ShotsPerBarrel",						INI::parseInt,													nullptr,							offsetof(WeaponTemplate, m_shotsPerBarrel) },
	{ "DamageDealtAtSelfPosition",INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_damageDealtAtSelfPosition) },
	{ "RadiusDamageAffects",			INI::parseBitString32,	TheWeaponAffectsMaskNames,				offsetof(WeaponTemplate, m_affectsMask) },
	{ "ProjectileCollidesWith",		INI::parseBitString32,	TheWeaponCollideMaskNames,				offsetof(WeaponTemplate, m_collideMask) },
	{ "AntiAirborneVehicle",			INI::parseBitInInt32,										(void*)WEAPON_ANTI_AIRBORNE_VEHICLE,	offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiGround",								INI::parseBitInInt32,										(void*)WEAPON_ANTI_GROUND,						offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiProjectile",						INI::parseBitInInt32,										(void*)WEAPON_ANTI_PROJECTILE,				offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiSmallMissile",					INI::parseBitInInt32,										(void*)WEAPON_ANTI_SMALL_MISSILE,			offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiMine",									INI::parseBitInInt32,										(void*)WEAPON_ANTI_MINE,							offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiParachute",						INI::parseBitInInt32,										(void*)WEAPON_ANTI_PARACHUTE,					offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiAirborneInfantry",			INI::parseBitInInt32,										(void*)WEAPON_ANTI_AIRBORNE_INFANTRY, offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiBallisticMissile",			INI::parseBitInInt32,										(void*)WEAPON_ANTI_BALLISTIC_MISSILE, offsetof(WeaponTemplate, m_antiMask) },
	{ "AutoReloadsClip",					INI::parseIndexList,										TheWeaponReloadNames,							offsetof(WeaponTemplate, m_reloadType) },
	{ "ProjectileStreamName",			INI::parseAsciiString,									nullptr,							offsetof(WeaponTemplate, m_projectileStreamName) },
	{ "LaserName",								INI::parseAsciiString,									nullptr,							offsetof(WeaponTemplate, m_laserName) },
	{ "LaserBoneName",						INI::parseAsciiString,									nullptr,							offsetof(WeaponTemplate, m_laserBoneName) },
	{ "WeaponBonus",							WeaponTemplate::parseWeaponBonusSet,		nullptr,							0 },
	{ "HistoricBonusTime",				INI::parseDurationUnsignedInt,					nullptr,							offsetof(WeaponTemplate, m_historicBonusTime) },
	{ "HistoricBonusRadius",			INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_historicBonusRadius) },
	{ "HistoricBonusCount",				INI::parseInt,													nullptr,							offsetof(WeaponTemplate, m_historicBonusCount) },
	{ "HistoricBonusWeapon",			INI::parseWeaponTemplate,								nullptr,							offsetof(WeaponTemplate, m_historicBonusWeapon) },
	{ "LeechRangeWeapon",					INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_leechRangeWeapon) },
	{ "ScatterTarget",						WeaponTemplate::parseScatterTarget,			nullptr,							0 },
	{ "CapableOfFollowingWaypoints", INI::parseBool,											nullptr,							offsetof(WeaponTemplate, m_capableOfFollowingWaypoint) },
	{ "ShowsAmmoPips",						INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_isShowsAmmoPips) },
	{ "AllowAttackGarrisonedBldgs", INI::parseBool,												nullptr,							offsetof(WeaponTemplate, m_allowAttackGarrisonedBldgs) },
	{ "PlayFXWhenStealthed",			INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_playFXWhenStealthed) },
	{ "PreAttackDelay",						INI::parseDurationUnsignedInt,					nullptr,							offsetof( WeaponTemplate, m_preAttackDelay ) },
	{ "PreAttackType",						INI::parseIndexList,										TheWeaponPrefireNames, offsetof(WeaponTemplate, m_prefireType) },
	{ "ContinueAttackRange",			INI::parseReal,													nullptr,							offsetof(WeaponTemplate, m_continueAttackRange) },
	{ "SuspendFXDelay",						INI::parseDurationUnsignedInt,					nullptr,							offsetof(WeaponTemplate, m_suspendFXDelay) },
	{ "MissileCallsOnDie",			INI::parseBool,													nullptr,							offsetof(WeaponTemplate, m_dieOnDetonate) },
	{ nullptr,												nullptr,																		nullptr,							0 }

};

const FieldParse WeaponTemplate::TheRotwkWeaponFieldParseTable[] =
{
	{ "PreAttackFX", INI::parseFXList, nullptr, offsetof(WeaponTemplate, m_preAttackFX) },
	{ "PreAttackRandomAmount", INI::parseDurationUnsignedInt, nullptr, offsetof(WeaponTemplate, m_preAttackRandomAmount) },
	{ "ShareTimers", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_shareTimers) },
	{ "RequireFollowThru", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_requireFollowThru) },
	{ "LockWhenUsing", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_lockWhenUsing) },
	{ "OverrideVoiceAttackSound", INI::parseAudioEventRTS, nullptr, offsetof(WeaponTemplate, m_overrideVoiceAttackSound) },
	{ "OverrideVoiceEnterStateAttackSound", INI::parseAudioEventRTS, nullptr, offsetof(WeaponTemplate, m_overrideVoiceEnterStateAttackSound) },
	{ "ProjectileFilterInContainer", [](INI* ini, void* instance, void* store, const void* userData) {
		static_cast<WeaponTemplate*>(instance)->m_hasProjectileFilterInContainer = TRUE;
		SpecialPowerObjectFilter::parse(ini, instance, store, userData);
	}, nullptr, offsetof(WeaponTemplate, m_projectileFilterInContainer) },
	{ "MaxAttackPassengers", INI::parseInt, nullptr, offsetof(WeaponTemplate, m_maxAttackPassengers) },
	{ "PassengerProportionalAttack", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_passengerProportionalAttack) },
	{ "ShouldPlayUnderAttackEvaEvent", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_shouldPlayUnderAttackEvaEvent) },
	{ "ProjectileSelf", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_projectileSelf) },
	{ "RotatingTurret", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_rotatingTurret) },
	{ "CanBeDodged", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_canBeDodged) },
	{ "CanSwoop", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_canSwoop) },
	{ "DisableScatterForTargetsOnWall", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_disableScatterForTargetsOnWall) },
	{ "IgnoreLinearFirstTarget", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_ignoreLinearFirstTarget) },
	{ "LinearTarget", WeaponTemplate::parseLinearTarget, nullptr, offsetof(WeaponTemplate, m_linearTargets) },
	{ "PreferredTargetBone", INI::parseAsciiString, nullptr, offsetof(WeaponTemplate, m_preferredTargetBone) },
	{ "RangeBonus", INI::parseReal, nullptr, offsetof(WeaponTemplate, m_rangeBonus) },
	{ "RangeBonusMinHeight", INI::parseReal, nullptr, offsetof(WeaponTemplate, m_rangeBonusMinHeight) },
	{ "RangeBonusPerFoot", INI::parseReal, nullptr, offsetof(WeaponTemplate, m_rangeBonusPerFoot) },
	{ "ScatterIndependently", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_scatterIndependently) },
	{ "DamageNugget", WeaponNugget::parseDamageNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "DamageContainedNugget", WeaponNugget::parseDamageContainedNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "DOTNugget", WeaponNugget::parseDOTNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "ProjectileNugget", WeaponNugget::parseProjectileNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "MetaImpactNugget", WeaponNugget::parseMetaImpactNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "WeaponOCLNugget", WeaponNugget::parseWeaponOCLNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "AttributeModifierNugget", WeaponNugget::parseAttributeModifierNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "SlaveAttackNugget", WeaponNugget::parseSlaveAttackNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "HordeAttackNugget", WeaponNugget::parseHordeAttackNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "DamageFieldNugget", WeaponNugget::parseDamageFieldNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "GrabNugget", WeaponNugget::parseGrabNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "FireLogicNugget", WeaponNugget::parseFireLogicNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "SpawnAndFadeNugget", WeaponNugget::parseSpawnAndFadeNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "EmotionWeaponNugget", WeaponNugget::parseEmotionWeaponNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "LuaEventNugget", WeaponNugget::parseLuaEventNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "OpenGateNugget", WeaponNugget::parseOpenGateNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "ParalyzeNugget", WeaponNugget::parseParalyzeNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "SpecialModelConditionNugget", WeaponNugget::parseSpecialModelConditionNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "StealMoneyNugget", WeaponNugget::parseStealMoneyNugget, nullptr, offsetof(WeaponTemplate, m_nuggets) },
	{ "FiringDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(WeaponTemplate, m_firingDuration) },
	{ "IdleAfterFiringDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(WeaponTemplate, m_idleAfterFiringDelay) },
	{ "HoldAfterFiringDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(WeaponTemplate, m_holdAfterFiringDelay) },
	{ "HoldDuringReload", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_holdDuringReload) },
	{ "CanFireWhileMoving", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_canFireWhileMoving) },
	{ "CanFireWhileCharging", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_canFireWhileCharging) },
	{ "FinishAttackOnceStarted", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_finishAttackOnceStarted) },
	{ "ForceDisplayPercentReady", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_forceDisplayPercentReady) },
	{ "InstantLoadClipOnActivate", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_instantLoadClipOnActivate) },
	{ "IsAimingWeapon", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_isAimingWeapon) },
	{ "ChaseWeapon", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_chaseWeapon) },
	{ "HitPassengerPercentage", INI::parsePercentToReal, nullptr, offsetof(WeaponTemplate, m_hitPassengerPercentage) },
	{ "FireFlankFX", INI::parseFXList, nullptr, offsetof(WeaponTemplate, m_fireFlankFX) },
	{ "FXTrigger", INI::parseAsciiString, nullptr, offsetof(WeaponTemplate, m_fxTrigger) },
	{ "HitPercentage", WeaponTemplate::parseHitPercentage, nullptr, offsetof(WeaponTemplate, m_hitPercentage) },
	{ "MaxWeaponSpeed", INI::parseVelocityReal, nullptr, offsetof(WeaponTemplate, m_maxWeaponSpeed) },
	{ "MeleeWeapon", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_meleeWeapon) },
	{ "HitStoredTarget", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_hitStoredTarget) },
	{ "BombardType", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_bombardType) },
	{ "NoVictimNeeded", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_noVictimNeeded) },
	{ "UseInnateAttributes", INI::parseBool, nullptr, offsetof(WeaponTemplate, m_useInnateAttributes) },
	{ "AntiAirborneMonster", INI::parseBitInInt32, (void*)WEAPON_ANTI_AIRBORNE_MONSTER, offsetof(WeaponTemplate, m_antiMask) },
	{ "AntiStructure", [](INI* ini, void*, void* store, const void*) {
		*static_cast<Int*>(store) = INI::scanBool(ini->getNextToken());
	}, nullptr, offsetof(WeaponTemplate, m_antiStructure) },
	{ nullptr, nullptr, nullptr, 0 }
};

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
WeaponTemplate::WeaponTemplate() : m_nextTemplate(nullptr)
{

	m_name													= "NoNameWeapon";
	m_nameKey												= NAMEKEY_INVALID;
	m_primaryDamage									= 0.0f;
	m_primaryDamageRadius						= 0.0f;
	m_secondaryDamage								= 0.0f;
	m_secondaryDamageRadius					= 0.0f;
	m_attackRange										= 0.0f;
	m_minimumAttackRange						= 0.0f;
	m_requestAssistRange						= 0.0f;
	m_aimDelta											= 0.0f;
	m_scatterRadius									= 0.0f;
	m_scatterTargetScalar						= 0.0f;
	m_shockWaveAmount								= 0.0f;
	m_shockWaveRadius								= 0.0f;
	m_shockWaveTaperOff							= 0.0f;
	m_damageType										= DAMAGE_EXPLOSION;
	m_deathType											= DEATH_NORMAL;
	m_weaponSpeed										= 999999.0f;	// effectively instant
	m_minWeaponSpeed								= 999999.0f;	// effectively instant
	m_isScaleWeaponSpeed						= FALSE;
	m_weaponRecoil									= 0.0f;		// no recoil
	m_minTargetPitch								= -PI;
	m_maxTargetPitch								= PI;
	m_radiusDamageAngle							= PI;	// PI each way, so full circle
	m_projectileName.clear();					// no projectile
	m_projectileTmpl								= nullptr;
	for (Int i = LEVEL_FIRST; i <= LEVEL_LAST; ++i)
	{
		m_fireOCLNames[i].clear();
		m_projectileDetonationOCLNames[i].clear();
		m_projectileExhausts[i]					= nullptr;
		m_fireOCLs[i]										= nullptr;
		m_projectileDetonationOCLs[i]		= nullptr;
		m_fireFXs[i]										= nullptr;
		m_projectileDetonateFXs[i]			= nullptr;
	}
	m_damageDealtAtSelfPosition			= false;
	m_affectsMask										= (WEAPON_AFFECTS_ALLIES | WEAPON_AFFECTS_ENEMIES | WEAPON_AFFECTS_NEUTRALS);
	// most projectile weapons don't want to collide with nontargeted enemies/allies or trees...
	m_collideMask										= (WEAPON_COLLIDE_STRUCTURES);
	m_reloadType										= AUTO_RELOAD;
	m_prefireType										= PREFIRE_PER_SHOT;
	m_clipSize											= 0;
	m_continuousFireOneShotsNeeded	= INT_MAX;
	m_continuousFireTwoShotsNeeded	= INT_MAX;
	m_continuousFireCoastFrames			= 0;
 	m_autoReloadWhenIdleFrames			= 0;
	m_clipReloadTime								= 0;
	m_maxClipReloadTime								= 0;
	m_minDelayBetweenShots					= 0;
	m_delayBetweenShotsMsecs				= 0;
	m_maxDelayBetweenShots					= 0;
	m_fireSoundLoopTime							= 0;
	m_extraBonus										= nullptr;
	m_shotsPerBarrel								= 1;
	m_antiMask											= WEAPON_ANTI_GROUND;	// but not air or projectile.
	m_projectileStreamName.clear();
	m_laserName.clear();
	m_laserBoneName.clear();
	m_historicBonusTime							= 0;
	m_historicBonusCount						= 0;
	m_historicBonusRadius						= 0;
	m_historicBonusWeapon						= nullptr;
	m_leechRangeWeapon							= FALSE;
	m_capableOfFollowingWaypoint		= FALSE;
	m_isShowsAmmoPips								= FALSE;
	m_allowAttackGarrisonedBldgs		= FALSE;
	m_playFXWhenStealthed						= FALSE;
	m_preAttackDelay								= 0;
	m_continueAttackRange						= 0.0f;
	m_infantryInaccuracyDist				= 0.0f;
	m_damageStatusType							= OBJECT_STATUS_NONE;
	m_suspendFXDelay								= 0;
	m_dieOnDetonate						= FALSE;
	m_hitPercentage = 100.0f;
	m_firingDuration = 0;
	m_maxWeaponSpeed = 999999.0f;
	m_meleeWeapon = FALSE;
	m_hitStoredTarget = FALSE;
	m_bombardType = FALSE;
	m_noVictimNeeded = FALSE;
	m_useInnateAttributes = FALSE;

	m_historicDamageTriggerId = 0;
}

//-------------------------------------------------------------------------------------------------
WeaponTemplate::~WeaponTemplate()
{
	deleteInstance(m_nextTemplate);

	// delete any extra-bonus that's present
	deleteInstance(m_extraBonus);
}

// ------------------------------------------------------------------------------------------------
void WeaponTemplate::reset()
{
	m_historicDamage.clear();
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseWeaponBonusSet( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	WeaponTemplate* self = (WeaponTemplate*)instance;

	if (!self->m_extraBonus)
		self->m_extraBonus = newInstance(WeaponBonusSet);

	self->m_extraBonus->parseWeaponBonusSet(ini);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponTemplate::parseScatterTarget( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	// Accept multiple listings of Coord2D's.
	WeaponTemplate* self = (WeaponTemplate*)instance;

	Coord2D target;
	target.x = 0;
	target.y = 0;
	INI::parseCoord2D( ini, nullptr, &target, nullptr );

	self->m_scatterTargets.push_back(target);
}

void WeaponTemplate::parseLinearTarget(INI* ini, void*, void* store, const void*)
{
	LinearTarget target{};
	INI::parseCoord2D(ini, nullptr, &target.offset, nullptr);
	target.delay = INI::scanInt(ini->getNextSubToken("T"));
	static_cast<std::vector<LinearTarget>*>(store)->push_back(target);
}

//-------------------------------------------------------------------------------------------------
static void parseRetailWeaponDelay(INI* ini, Int& minFrames, Int& maxFrames, UnsignedInt* fixedMsecs = nullptr)
{
	const char* token = ini->getNextToken(ini->getSepsColon());
	const Bool isRange = stricmp(token, "Min") == 0;
	const Int minMsecs = INI::scanInt(isRange ? ini->getNextToken(ini->getSepsColon()) : token);
	Int maxMsecs = minMsecs;
	if (isRange)
	{
		const char* maxLabel = ini->getNextTokenOrNull(ini->getSepsColon());
		if (maxLabel && stricmp(maxLabel, "Max") == 0)
			maxMsecs = INI::scanInt(ini->getNextToken(ini->getSepsColon()));
	}
	if (minMsecs < 0 || maxMsecs < minMsecs)
		throw INI_INVALID_DATA;

	minFrames = RotwkDuration::retailFrames(minMsecs);
	maxFrames = RotwkDuration::retailFrames(maxMsecs);
	if (fixedMsecs)
		*fixedMsecs = minMsecs == maxMsecs ? static_cast<UnsignedInt>(minMsecs) : 0;
}

void WeaponTemplate::parseClipReloadTime(INI* ini, void* instance, void* store, const void* userData)
{
	WeaponTemplate* self = static_cast<WeaponTemplate*>(instance);
	parseRetailWeaponDelay(ini, self->m_clipReloadTime, self->m_maxClipReloadTime);
}

/*static*/ void WeaponTemplate::parseShotDelay( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	// This smart parser allows both a single number for traditional delay, and a labeled pair of numbers for a delay range
	WeaponTemplate* self = (WeaponTemplate*)instance;
	parseRetailWeaponDelay(ini, self->m_minDelayBetweenShots, self->m_maxDelayBetweenShots, &self->m_delayBetweenShotsMsecs);
	return;

}

void WeaponTemplate::parseHitPercentage(INI* ini, void*, void* store, const void*)
{
	*static_cast<Real*>(store) = INI::scanReal(ini->getNextToken(ini->getSepsPercent()));
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::postProcessLoad()
{
	if (!TheThingFactory)
	{
		DEBUG_CRASH(("you must call this after TheThingFactory is inited"));
		return;
	}

	if (m_projectileName.isEmpty())
	{
		m_projectileTmpl = nullptr;
	}
	else
	{
		m_projectileTmpl = TheThingFactory->findTemplate(m_projectileName);
		DEBUG_ASSERTCRASH(m_projectileTmpl, ("projectile %s not found!",m_projectileName.str()));

#ifdef DEBUG_LOGGING
		if (m_projectileTmpl && m_primaryDamage > 0.0)
		{
			const Real projectileRadius = m_projectileTmpl->getTemplateGeometryInfo().getMajorRadius();
			if (m_primaryDamageRadius < projectileRadius)
				DEBUG_LOG(("Weapon template %s has a PrimaryDamageRadius (%f) smaller than its projectile object's GeometryMajorRadius (%f)! This may lead to inconsistent damage application.", getName().str(), m_primaryDamageRadius, projectileRadius));
		}
#endif
	}

	for (Int i = LEVEL_FIRST; i <= LEVEL_LAST; ++i)
	{
		// And the OCL if there is one
		if (m_fireOCLNames[i].isEmpty())
		{
			m_fireOCLs[i] = nullptr;
		}
		else
		{
			m_fireOCLs[i] = TheObjectCreationListStore->findObjectCreationList(m_fireOCLNames[i].str() );
			DEBUG_ASSERTCRASH(m_fireOCLs[i], ("OCL %s not found in a weapon!",m_fireOCLNames[i].str()));
		}
		m_fireOCLNames[i].clear();

		// And the other OCL if there is one
		if (m_projectileDetonationOCLNames[i].isEmpty() )
		{
			m_projectileDetonationOCLs[i] = nullptr;
		}
		else
		{
			m_projectileDetonationOCLs[i] = TheObjectCreationListStore->findObjectCreationList(m_projectileDetonationOCLNames[i].str() );
			DEBUG_ASSERTCRASH(m_projectileDetonationOCLs[i], ("OCL %s not found in a weapon!",m_projectileDetonationOCLNames[i].str()));
		}
		m_projectileDetonationOCLNames[i].clear();
	}

	for (WeaponNugget& nugget : m_nuggets)
		nugget.postProcessLoad();
}

//-------------------------------------------------------------------------------------------------
static Bool isInsideGarrison(const Object* source)
{
	const Object* container = source->getContainedBy();
	const ContainModuleInterface* containerModule = container ? container->getContain() : nullptr;
	const Object* garrison = containerModule && containerModule->isHordeContain() ? container->getContainedBy() : container;
	const ContainModuleInterface* garrisonModule = garrison ? garrison->getContain() : nullptr;
	return source->testStatus(OBJECT_STATUS_INSIDE_GARRISON) || (garrisonModule && garrisonModule->isGarrisonable());
}

static Real rangeMultiplierForSource(const Object* source, Bool& garrisoned)
{
	const AttributeModifierRules::Totals* modifiers = AttributeModifiers::totalsOf(source);
	Real multiplier = modifiers ? modifiers->rangeFactor() : 1.0f;
	const Real garrisonedRange = TheGlobalData->m_garrisonedRangeMultiplier;
	garrisoned = garrisonedRange >= 0.0f && isInsideGarrison(source);
	if (garrisoned)
		multiplier *= garrisonedRange;
	return multiplier;
}

Real WeaponTemplate::getBonusAttackRange(const WeaponBonus& bonus, const Object* source) const
{
	Bool garrisoned = FALSE;
	const Real multiplier = source ? rangeMultiplierForSource(source, garrisoned) : 1.0f;
	Real range = HordeLayout::scaledRange(m_attackRange, bonus.getField(WeaponBonus::RANGE), multiplier);
	if (source && garrisoned && multiplier > 1.0f)
	{
		const Real vision = source->getAI()
			? AI::getAdjustedVisionRangeForObject(source, AI_VISIONFACTOR_MOOD | AI_VISIONFACTOR_OWNVISION)
			: source->getVisionRange();
		if (range > vision)
			range = vision;
	}
	return range;
}

Real WeaponTemplate::getAttackRange(const WeaponBonus& bonus, Real heightAdvantage, const Object* source) const
{
	Real range = m_attackRange * bonus.getField(WeaponBonus::RANGE);
	if (heightAdvantage >= m_rangeBonusMinHeight && hasHeightRangeBonus())
		range += m_rangeBonus + (heightAdvantage - m_rangeBonusMinHeight) * m_rangeBonusPerFoot;
	Bool garrisoned = FALSE;
	const Real multiplier = source ? rangeMultiplierForSource(source, garrisoned) : 1.0f;
	range *= multiplier;
#ifdef RATIONALIZE_ATTACK_RANGE
	const Real UNDERSIZE = PATHFIND_CELL_SIZE_F*0.25f;
	range -= UNDERSIZE;
	if (range < 0.0f)
		range = 0.0f;
#else
	const Real ATTACK_RANGE_FUDGE = 1.05f;
	range *= ATTACK_RANGE_FUDGE;
#endif
	if (source && garrisoned && multiplier > 1.0f)
	{
		const Real vision = source->getAI()
			? AI::getAdjustedVisionRangeForObject(source, AI_VISIONFACTOR_MOOD | AI_VISIONFACTOR_OWNVISION)
			: source->getVisionRange();
		if (range > vision)
			range = vision;
	}
	return range;
}

Bool WeaponTemplate::getPreferredTargetPosition(const Object* target, Coord3D& position) const
{
	Coord3D bone;
	if (!target || m_preferredTargetBone.isEmpty() ||
		!target->getSingleLogicalBonePosition(m_preferredTargetBone.str(), &bone, nullptr))
		return FALSE;
	position = bone;
	return TRUE;
}

WeaponTemplate::TargetReach WeaponTemplate::getTargetReach(const Object* source, const Object* target)
{
	TargetReach reach{*target->getPosition(), 0.0f, FALSE};
	Coord3D offset;
	if (const auto* ai = target->getAI(); ai && ai->getSneakyTargetingOffset(&offset))
	{
		reach.position.x += offset.x;
		reach.position.y += offset.y;
		reach.position.z += offset.z;
		reach.distanceSquared = ThePartitionManager->getDistanceSquared(source, &reach.position, ATTACK_RANGE_CALC_TYPE);
		reach.targetsPosition = TRUE;
	}
	else if (target->isKindOf(KINDOF_BRIDGE))
	{
		TBridgeAttackInfo info;
		TheTerrainLogic->getBridgeAttackPoints(target, &info);
		const Real first = ThePartitionManager->getDistanceSquared(source, &info.attackPoint1, ATTACK_RANGE_CALC_TYPE);
		const Real second = ThePartitionManager->getDistanceSquared(source, &info.attackPoint2, ATTACK_RANGE_CALC_TYPE);
		reach.position = second < first ? info.attackPoint2 : info.attackPoint1;
		reach.distanceSquared = second < first ? second : first;
	}
	else
	{
		reach.distanceSquared = ThePartitionManager->getDistanceSquared(source, target, ATTACK_RANGE_CALC_TYPE);
	}
	return reach;
}

static Bool isWallPiece(const Object& target)
{
	return target.getLayer() == LAYER_WALL || target.isKindOf(KINDOF_WALL_UPGRADE) || target.isKindOf(KINDOF_WALL_HUB) ||
		target.isKindOf(KINDOF_WALL_SEGMENT) || target.isKindOf(KINDOF_WALL_GATE) || target.isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) ||
		target.isKindOf(KINDOF_DEFENSIVE_WALL);
}

std::optional<Real> WeaponTemplate::shotDistanceSqrToBuilding(const Object* source, const Coord3D& from, const Object* target) const
{
	if (!source || !target || !target->isKindOf(KINDOF_STRUCTURE) || target->isKindOf(KINDOF_BRIDGE))
		return std::nullopt;
	BuildingReachRules::PartSpec parts[16];
	const UnsignedInt count = GeometryUpgrade::collectStructureReachParts(*target, parts, 16u);
	BuildingReachRules::BuildingShot shot;
	shot.structure = true;
	shot.wall = isWallPiece(*target);
	shot.contactWeapon = isContactWeapon();
	shot.hordeAnchor = source->isKindOf(KINDOF_HORDE);
	const Coord3D& to = *target->getPosition();
	shot.unmeasuredSingleShape = (count == 0u && target->getGeometryInfo().getGeomType() == GEOMETRY_SPHERE) ||
		BuildingReachRules::isUnmeasuredSingleShape(to.x, to.y, parts, count);
	shot.minimumRange = m_minimumAttackRange;
	if (!BuildingReachRules::measuresWholeBuilding(shot))
		return std::nullopt;
	static constexpr BuildingReachRules::MathOps math{&WWMath::SqrtfOrigin};
	const Real sourceRadius = source->getGeometryInfo().getBoundingCircleRadius();
	if (count == 0u)
		return BuildingReachRules::circleGapSquared2D(from.x - to.x, from.y - to.y, sourceRadius,
			target->getGeometryInfo().getBoundingCircleRadius(), math);
	return sqr(std::max(BuildingReachRules::shotGapToBuilding(from.x, from.y, sourceRadius, to.x, to.y, parts, count, math), 0.0f));
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getMinimumAttackRange() const
{
#ifdef RATIONALIZE_ATTACK_RANGE
	// Note - undersize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	const Real UNDERSIZE = PATHFIND_CELL_SIZE_F*0.25f;
	Real r = m_minimumAttackRange - UNDERSIZE;
	if (r < 0.0f) r = 0.0f;
	return r;
#else
	return m_minimumAttackRange;
#endif
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getUnmodifiedAttackRange() const
{
	return m_attackRange;
}

static Int retailWeaponDelayInEngineFrames(Int frames, Real rateOfFire)
{
	const Int adjustedFrames = rateOfFire > 0.0f ? REAL_TO_INT_FLOOR(frames / rateOfFire) : frames;
	return adjustedFrames;
}

Bool WeaponTemplate::usesPerShotCooldown() const
{
	return WeaponCadenceRules::appliesTo(m_prefireType == PREFIRE_PER_SHOT, m_clipSize, m_delayBetweenShotsMsecs);
}

//-------------------------------------------------------------------------------------------------
Int WeaponTemplate::getDelayBetweenShots(const WeaponBonus& bonus) const
{
	// yes, divide, not multiply; the larger the rate-of-fire bonus, the shorter
	// we want the delay time to be.
	Int delayToUse;
	if (usesPerShotCooldown())
		delayToUse = WeaponCadenceRules::shotCooldownFrames(m_delayBetweenShotsMsecs, m_firingDuration * WeaponCadenceRules::MSECS_PER_FRAME);
	else if( m_minDelayBetweenShots == m_maxDelayBetweenShots )
		delayToUse = m_minDelayBetweenShots; // Random number thing doesn't like this case
	else
		delayToUse = GameLogicRandomValue( m_minDelayBetweenShots, m_maxDelayBetweenShots );

	Real bonusROF = bonus.getField(WeaponBonus::RATE_OF_FIRE);
	//CRCDEBUG_LOG(("WeaponTemplate::getDelayBetweenShots() - min:%d max:%d val:%d, bonusROF=%g/%8.8X",
		//m_minDelayBetweenShots, m_maxDelayBetweenShots, delayToUse, bonusROF, AS_INT(bonusROF)));

	return retailWeaponDelayInEngineFrames(delayToUse, bonusROF);
}

//-------------------------------------------------------------------------------------------------
Int WeaponTemplate::getMemberDelayBetweenShots(const WeaponBonus& bonus) const
{
	const Int frames = WeaponCadenceRules::memberShotCooldownFrames(isMeleeWeapon(), m_delayBetweenShotsMsecs,
		m_firingDuration * WeaponCadenceRules::MSECS_PER_FRAME);
	return retailWeaponDelayInEngineFrames(frames, bonus.getField(WeaponBonus::RATE_OF_FIRE));
}

//-------------------------------------------------------------------------------------------------
Int WeaponTemplate::getSingleMeleeDelayBetweenShots(const WeaponBonus& bonus) const
{
	const Int frames = WeaponCadenceRules::singleMeleeCooldownFrames(m_delayBetweenShotsMsecs,
		m_firingDuration * WeaponCadenceRules::MSECS_PER_FRAME);
	return retailWeaponDelayInEngineFrames(frames, bonus.getField(WeaponBonus::RATE_OF_FIRE));
}

//-------------------------------------------------------------------------------------------------
static Bool isHordeMemberObject(const Object* source)
{
	if (!source)
		return FALSE;
	if (HordeContain::isHordeMember(source))
		return TRUE;
	const Object* container = source->getContainedBy();
	return container && container->isKindOf(KINDOF_HORDE);
}

Bool WeaponTemplate::usesFixedPerPositionReloadCadence(const Object* source) const
{
	return WeaponCadenceRules::usesFixedPerPositionReloadCadence(
		m_prefireType == PREFIRE_PER_POSITION,
		m_clipSize,
		m_maxDelayBetweenShots > 0 ? static_cast<unsigned>(m_maxDelayBetweenShots) : 0u,
		m_firingDuration,
		m_preAttackRandomAmount,
		isHordeMemberObject(source));
}

Bool Weapon::usesSiegeRepeat(const Object* source) const
{
	if (!source || !source->isKindOf(KINDOF_SIEGEENGINE))
		return FALSE;
	return WeaponCadenceRules::usesSiegeRepeat(source->isKindOf(KINDOF_MONSTER), source->isKindOf(KINDOF_HERO),
		source->isKindOf(KINDOF_HORDE) || isHordeMemberObject(source), m_template->usesPerShotCooldown(), m_lastFireFrame);
}

static Bool usesMemberCadence(const Object* source)
{
	return source && WeaponCadenceRules::usesMemberCadence(source->isKindOf(KINDOF_HORDE),
		source->isKindOf(KINDOF_HERO), HordeContain::get(source->getContainedBy()) != nullptr);
}

Bool Weapon::usesMemberRepeat(const Object* source) const
{
	return m_template->usesPerShotCooldown() && usesMemberCadence(source);
}

static WeaponCadenceRules::RepeatingUnit repeatingUnit(const Object& source, Bool siegeRepeat)
{
	return {.horde = source.isKindOf(KINDOF_HORDE), .member = isHordeMemberObject(&source) != FALSE,
		.structure = source.isKindOf(KINDOF_STRUCTURE), .monster = source.isKindOf(KINDOF_MONSTER),
		.siegeRepeat = siegeRepeat != FALSE};
}

WeaponCadenceRules::RepeatingBlow Weapon::repeatingBlow() const
{
	return {.ordered = m_lastFireOrigin == WeaponCadenceRules::FireOrigin::Attack,
		.melee = m_template->isMeleeWeapon() != FALSE, .perShot = m_template->usesPerShotCooldown() != FALSE,
		.fixedDelay = m_template->getMinDelayBetweenShots() == m_template->getMaxDelayBetweenShots(),
		.randomWindUp = m_template->m_preAttackRandomAmount != 0};
}

Bool Weapon::usesSingleMeleeRepeat(const Object* source) const
{
	return source && WeaponCadenceRules::repeatsSingleMelee(repeatingUnit(*source, usesSiegeRepeat(source)), repeatingBlow());
}

Bool Weapon::holdsAimBetweenShots(const Object& source) const
{
	return WeaponCadenceRules::holdsBetweenShots(repeatingUnit(source, usesSiegeRepeat(&source)), repeatingBlow());
}

Bool Weapon::usesMemberClipReload(const Object* source) const
{
	return !m_template->isMeleeWeapon() && WeaponCadenceRules::appliesToMemberClip(
		m_template->getPrefireType() == PREFIRE_PER_SHOT, m_template->getClipSize(),
		m_template->getAutoReloadsClip()) && usesMemberCadence(source);
}

Int Weapon::repeatDelay(const Object* source, const WeaponBonus& bonus) const
{
	if (m_lastFireOrigin == WeaponCadenceRules::FireOrigin::Timed &&
		m_template->getPrefireType() == PREFIRE_PER_SHOT && m_template->getClipSize() == 0 &&
		m_template->getMinDelayBetweenShots() == m_template->getMaxDelayBetweenShots())
		return WeaponCadenceRules::timedRepeatFrames(m_template->m_delayBetweenShotsMsecs);
	if (WeaponCadenceRules::usesMemberTimers(m_lastFireOrigin, usesMemberRepeat(source)))
		return m_template->getMemberDelayBetweenShots(bonus);
	if (usesSingleMeleeRepeat(source))
		return m_template->getSingleMeleeDelayBetweenShots(bonus);
	if (!usesSiegeRepeat(source))
		return m_template->getDelayBetweenShots(bonus);
	return WeaponCadenceRules::siegeRepeatDelay(m_template->m_delayBetweenShotsMsecs,
		m_template->getPreAttackDelay(bonus), bonus.getField(WeaponBonus::RATE_OF_FIRE));
}

Bool Weapon::usesMemberReloadTimer(const Object* source) const
{
	return m_lastFireFrame != 0 && WeaponCadenceRules::usesMemberTimers(m_lastFireOrigin, usesMemberClipReload(source));
}

Bool Weapon::requiresCurrentFrameReloadDeadline(const Object* source) const
{
	if (usesSiegeRepeat(source) || usesMemberReloadTimer(source))
		return TRUE;
	const Bool mobileSiegeLauncher = source && source->isMobile() && !source->isStructure() &&
		source->isKindOf(KINDOF_SIEGEENGINE) && !source->isKindOf(KINDOF_MONSTER);
	return WeaponCadenceRules::waitsForReloadBeforeRepeatPreAttack(
		mobileSiegeLauncher,
		m_template->hasProjectileNuggets(),
		m_template->getClipSize(),
		m_template->getAutoReloadsClip(),
		m_template->getPrefireType() == PREFIRE_PER_SHOT,
		m_template->getRawPreAttackDelay() > 0 ? static_cast<unsigned>(m_template->getRawPreAttackDelay()) : 0u,
		m_lastFireFrame);
}

Int WeaponTemplate::getClipReloadTime(const WeaponBonus& bonus, Bool rollRange, Bool applyFixedPerPositionCadence, Bool initial) const
{
	Int delay = m_clipReloadTime;
	if (rollRange && m_clipReloadTime < m_maxClipReloadTime)
		delay = GameLogicRandomValue(m_clipReloadTime, m_maxClipReloadTime);
	const Real bonusROF = bonus.getField(WeaponBonus::RATE_OF_FIRE);
	UnsignedInt frames = RotwkDuration::clipReloadFrames(delay, initial);
	if (applyFixedPerPositionCadence)
		frames = WeaponCadenceRules::reloadReadyFrames(frames);
	return retailWeaponDelayInEngineFrames(frames, bonusROF);
}

//-------------------------------------------------------------------------------------------------
Int WeaponTemplate::getPreAttackDelay( const WeaponBonus& bonus ) const
{
	return m_preAttackDelay * bonus.getField( WeaponBonus::PRE_ATTACK );
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getPrimaryDamage(const WeaponBonus& bonus) const
{
	return m_primaryDamage * bonus.getField(WeaponBonus::DAMAGE);
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getPrimaryDamageRadius(const WeaponBonus& bonus) const
{
	return m_primaryDamageRadius * bonus.getField(WeaponBonus::RADIUS);
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getSecondaryDamage(const WeaponBonus& bonus) const
{
	return m_secondaryDamage * bonus.getField(WeaponBonus::DAMAGE);
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::getSecondaryDamageRadius(const WeaponBonus& bonus) const
{
	return m_secondaryDamageRadius * bonus.getField(WeaponBonus::RADIUS);
}

//-------------------------------------------------------------------------------------------------
Bool WeaponTemplate::isContactWeapon() const
{
	if (m_meleeWeapon)
		return TRUE;
#ifdef RATIONALIZE_ATTACK_RANGE
	// Note - undersize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	const Real UNDERSIZE = PATHFIND_CELL_SIZE_F*0.25f;
	return (m_attackRange - UNDERSIZE) < PATHFIND_CELL_SIZE_F;
#else
// fudge this a little to account for pathfinding roundoff & such
	const Real ATTACK_RANGE_FUDGE = 1.05f;
	return m_attackRange * ATTACK_RANGE_FUDGE < PATHFIND_CELL_SIZE_F;
#endif
}

//-------------------------------------------------------------------------------------------------
Real WeaponTemplate::estimateWeaponTemplateDamage(
	const Object *sourceObj,
	const Object *victimObj,
	const Coord3D* victimPos,
	const WeaponBonus& bonus
) const
{
	if (sourceObj == nullptr || (victimObj == nullptr && victimPos == nullptr))
	{
		DEBUG_CRASH(("bad args to estimate"));
		return 0.0f;
	}

	if (hasNuggets())
		return estimateNuggetDamage(sourceObj, victimObj, bonus, 0);

	const Real damageAmount = getPrimaryDamage(bonus);
	if ( victimObj == nullptr )
	{
		return damageAmount;
	}

	DamageType damageType = getDamageType();
	DeathType deathType = getDeathType();

	if ( victimObj->isKindOf(KINDOF_SHRUBBERY) )
	{
		if (deathType == DEATH_BURNED)
		{
			// this is just a nonzero value, to ensure we can target shrubbery with flame weapons, regardless...
			return 1.0f;
		}
		else
		{
			return 0.0f;
		}
	}


  // hmm.. must be shooting a firebase or such, if there is noone home to take the bullet, return 0!
  if ( victimObj->isKindOf( KINDOF_STRUCTURE) && damageType == DAMAGE_SNIPER )
  {
		// TheSuperHackers @bugfix Stubbjax 22/06/2026 Only allow targeting Stinger Sites when they contain Soldiers.
		const Bool hasOccupants = victimObj->getContain() && victimObj->getContain()->getContainCount() > 0;
		const Bool hasSlaves = victimObj->getSpawnBehaviorInterface() && victimObj->getSpawnBehaviorInterface()->getSlaveCount() > 0;

		if (!hasOccupants && !hasSlaves)
			return 0.0f;
  }




	if ( damageType == DAMAGE_SURRENDER || m_allowAttackGarrisonedBldgs )
	{
		ContainModuleInterface* contain = victimObj->getContain();
		if( contain && contain->getContainCount() > 0 && contain->isGarrisonable() && !contain->isImmuneToClearBuildingAttacks() )
		{
			// this is just a nonzero value, to ensure we can target garrisoned things with surrender weapons, regardless...
			return 1.0f;
		}
	}

	if( damageType == DAMAGE_DISARM )
	{
		if( victimObj->isKindOf( KINDOF_MINE ) || victimObj->isKindOf( KINDOF_BOOBY_TRAP ) || victimObj->isKindOf( KINDOF_DEMOTRAP ) )
		{
			// this is just a nonzero value, to ensure we can target mines with disarm weapons, regardless...
			return 1.0f;
		}
		return 0.0f;
	}
	if( damageType == DAMAGE_DEPLOY && !victimObj->isAirborneTarget() )
	{
		return 1.0f;
	}

	//@todo Kris need to examine the DAMAGE_HACK type for damage estimation purposes.
	//Likely this damage type will have threat implications that won't properly be dealt with until resolved.

	DamageInfoInput damageInfo;
	damageInfo.m_damageType = damageType;
	damageInfo.m_deathType = deathType;
	damageInfo.m_sourceID = sourceObj->getID();
	damageInfo.m_amount = damageAmount;
	return victimObj->estimateDamage(damageInfo);
}

//-------------------------------------------------------------------------------------------------
Bool WeaponTemplate::shouldProjectileCollideWith(
	const Object* projectileLauncher,
	const Object* projectile,
	const Object* thingWeCollidedWith,
	ObjectID intendedVictimID	// could be INVALID_ID for a position-shot
) const
{
 	if (!projectile || !thingWeCollidedWith)
 		return false;

	if (HordeContain::get(thingWeCollidedWith))
		return false;

	// if it's our intended victim, we want to collide with it, regardless of any other considerations.
	if (intendedVictimID == thingWeCollidedWith->getID())
		return true;

 	if (projectileLauncher != nullptr)
 	{

 		// Don't hit your own launcher, ever.
 		if (projectileLauncher == thingWeCollidedWith)
 			return false;

 		// If our launcher is inside something, and that something is 'thingWeCollidedWith' we won't collide
 		const Object *launcherContainedBy = projectileLauncher->getContainedBy();
 		if( launcherContainedBy == thingWeCollidedWith )
 			return false;

 	}

	// never bother burning already-burned things. (srj)
	if (getDamageType() == DAMAGE_FLAME || getDamageType() == DAMAGE_PARTICLE_BEAM)
	{
		if (thingWeCollidedWith->testStatus(OBJECT_STATUS_BURNED))
		{
			return false;
		}
	}

	// if something has a Sneaky Target offset, it is momentarily immune to being hit...
	// normally this shouldn't happen, but occasionally can by accident. so avoid it. (srj)
	const AIUpdateInterface* ai = thingWeCollidedWith->getAI();
	if (ai != nullptr && ai->getSneakyTargetingOffset(nullptr))
	{
		return false;
	}

	Int requiredMask = 0;

	Relationship r = projectile->getRelationship(thingWeCollidedWith);
	if (r == ALLIES) requiredMask = WEAPON_COLLIDE_ALLIES;
	else if (r == ENEMIES) requiredMask = WEAPON_COLLIDE_ENEMIES;

	if (thingWeCollidedWith->isKindOf(KINDOF_STRUCTURE))
	{
		if (thingWeCollidedWith->getControllingPlayer() == projectile->getControllingPlayer())
			requiredMask |= WEAPON_COLLIDE_CONTROLLED_STRUCTURES;
		else
			requiredMask |= WEAPON_COLLIDE_STRUCTURES;
	}
	if (thingWeCollidedWith->isKindOf(KINDOF_SHRUBBERY))					requiredMask |= WEAPON_COLLIDE_SHRUBBERY;
	if (thingWeCollidedWith->isKindOf(KINDOF_PROJECTILE))					requiredMask |= WEAPON_COLLIDE_PROJECTILE;
	if (thingWeCollidedWith->getTemplate()->getFenceWidth() > 0)	requiredMask |= WEAPON_COLLIDE_WALLS;
	if (thingWeCollidedWith->isKindOf(KINDOF_SMALL_MISSILE))			requiredMask |= WEAPON_COLLIDE_SMALL_MISSILES;			//All missiles are also projectiles!
	if (thingWeCollidedWith->isKindOf(KINDOF_BALLISTIC_MISSILE))	requiredMask |= WEAPON_COLLIDE_BALLISTIC_MISSILES;	//All missiles are also projectiles!

	// if any in requiredMask are present in collidemask, do the collision. (srj)
	if ((getProjectileCollideMask() & requiredMask) != 0)
		return true;

	//DEBUG_LOG(("Rejecting projectile collision between %s and %s!",projectile->getTemplate()->getName().str(),thingWeCollidedWith->getTemplate()->getName().str()));
	return false;
}

//-------------------------------------------------------------------------------------------------
static Object* selectWeaponPassenger(Object* victim, Real chance)
{
	const auto* contain = victim->getContain();
	if (!contain || !contain->getContainCount() || !contain->isEnclosingContainerFor(nullptr))
		return nullptr;

	const auto* passengers = contain->getContainedItemsList();
	const auto isLiving = [](const Object* object) { return !object->isEffectivelyDead(); };
	const Int count = std::count_if(passengers->begin(), passengers->end(), isLiving);
	if (!count || (chance < 1.0f && GameLogicRandomValueReal(0.0f, 1.0f) >= chance))
		return nullptr;

	Int index = count == 1 ? 0 : GameLogicRandomValue(0, count - 1);
	for (Object* passenger : *passengers)
		if (isLiving(passenger) && index-- == 0)
			return passenger;
	return nullptr;
}

UnsignedInt WeaponTemplate::fireWeaponTemplate
(
	const Object *sourceObj,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	Object *victimObj,
	const Coord3D* victimPos,
	const WeaponBonus& bonus,
	Bool isProjectileDetonation,
	Bool ignoreRanges,
	Weapon *firingWeapon,
	ObjectID* projectileID,
	Bool inflictDamage,
	ObjectID detonationVictimID,
	Bool playFireFX,
	const Coord3D* preFireAimPos
) const
{

	//-extraLogging
	#if defined(RTS_DEBUG)
		AsciiString targetStr;
		if( TheGlobalData->m_extraLogging )
		{
			if( victimObj )
				targetStr.format( "%s", victimObj->getTemplate()->getName().str() );
			else if( victimPos )
				targetStr.format( "%d,%d,%d", victimPos->x, victimPos->y, victimPos->z );
			else
				targetStr.format( "SELF." );

			DEBUG_LOG( ("%d - WeaponTemplate::fireWeaponTemplate() begin - %s attacking %s",
				TheGameLogic->getFrame(), sourceObj->getTemplate()->getName().str(), targetStr.str() ) );
		}
	#endif
	//end -extraLogging

	const WeaponFiringScope firing(sourceObj, firingWeapon);

	//CRCDEBUG_LOG(("WeaponTemplate::fireWeaponTemplate() from %s", DescribeObject(sourceObj).str()));
	DEBUG_ASSERTCRASH(specificBarrelToUse >= 0, ("specificBarrelToUse should no longer be -1"));

	if (sourceObj == nullptr || (victimObj == nullptr && victimPos == nullptr))
	{
		return 0;
	}

	if (victimObj)
	{
		if (const HordeContain* enemy = HordeContain::get(victimObj))
		{
			victimObj = enemy->findAttackTarget(sourceObj, ATTACK_NEW_TARGET, CMD_FROM_AI, wslot);
			if (!victimObj)
				victimObj = enemy->findNearestLivingMember(*sourceObj->getPosition());
			if (!victimObj)
				return 0;
		}
	}

	DEBUG_ASSERTCRASH((m_primaryDamage > 0) || hasNuggets() || (victimObj == nullptr), ("You can't really shoot a zero damage weapon at an Object.") );

	ObjectID sourceID = sourceObj->getID();
	const Coord3D* sourcePos = sourceObj->getPosition();
	const Bool aimedAtUnit = victimObj != nullptr;

	Real distSqr;
	ObjectID victimID;
	Coord3D victimPosStorage;
	if (victimObj)
	{
		DEBUG_ASSERTLOG(sourceObj != victimObj, ("*** firing weapon at self -- is this really what you want?"));
		victimPos = victimObj->getPosition();
		victimID = victimObj->getID();

		const TargetReach reach = getTargetReach(sourceObj, victimObj);
		distSqr = reach.distanceSquared;
		if (!reach.targetsPosition)
			distSqr = shotDistanceSqrToBuilding(sourceObj, *sourcePos, victimObj).value_or(distSqr);
		if (reach.targetsPosition || victimObj->isKindOf(KINDOF_BRIDGE))
		{
			victimPosStorage = reach.position;
			victimPos = &victimPosStorage;
		}
		if (reach.targetsPosition)
		{
			victimObj = nullptr;
			victimID = INVALID_ID;
		}
	}
	else
	{
		victimID = INVALID_ID;
		distSqr = ThePartitionManager->getDistanceSquared(sourceObj, victimPos, ATTACK_RANGE_CALC_TYPE);
	}

//	DEBUG_LOG(("WeaponTemplate::fireWeaponTemplate: firing weapon %s (source=%s, victim=%s)",
//		m_name.str(),sourceObj->getTemplate()->getName().str(),victimObj?victimObj->getTemplate()->getName().str():"null"));

	//Only perform this check if the weapon isn't a leech range weapon (which can have unlimited range!)
	if( !ignoreRanges && !isLeechRangeWeapon() )
	{
		Real attackRangeSqr = sqr(getAttackRange(bonus, sourcePos->z - victimPos->z, sourceObj));
		if (distSqr > attackRangeSqr && !isWithinRunningDownRange(*this, sourceObj, victimObj) &&
			!(GiantBirdAIUpdate::attacksInPasses(*this) && GiantBirdAIUpdate::isWithinSwoopRange(sourceObj, victimObj)))
		{
			//DEBUG_ASSERTCRASH(distSqr < 5*5 || distSqr < attackRangeSqr*1.2f, ("*** victim is out of range (%f vs %f) of this weapon -- why did we attempt to fire?",WWMath::SqrtfOrigin(distSqr),WWMath::SqrtfOrigin(attackRangeSqr)));

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("FAIL 2 (distSqr %.2f > attackRangeSqr %.2f)", distSqr, attackRangeSqr ) );
			#endif
			//end -extraLogging

			return 0;
		}
	}

	if (!ignoreRanges)
	{
		Real minAttackRangeSqr = sqr(getMinimumAttackRange());
#ifdef RATIONALIZE_ATTACK_RANGE
		if (distSqr < minAttackRangeSqr && !isProjectileDetonation)
#else
		if (distSqr < minAttackRangeSqr-0.5f && !isProjectileDetonation)
#endif
		{
			DEBUG_ASSERTCRASH(distSqr > minAttackRangeSqr*0.8f, ("*** victim is closer than min attack range (%f vs %f) of this weapon -- why did we attempt to fire?",WWMath::SqrtfOrigin(distSqr),WWMath::SqrtfOrigin(minAttackRangeSqr)));

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("FAIL 3 (distSqr %.2f< minAttackRangeSqr %.2f - 0.5f && !isProjectileDetonation %d)", distSqr, minAttackRangeSqr, isProjectileDetonation ) );
			#endif
			//end -extraLogging

			return 0;
		}
	}

	if (!isProjectileDetonation && m_holdAfterFiringDelay)
		sourceObj->holdForWeaponUntil(TheGameLogic->getFrame() + m_holdAfterFiringDelay);

	const Bool flank = playFireFX && !isProjectileDetonation && m_fireFlankFX && HordeContain::isFlanked(victimObj, sourceObj, FALSE);
	// call this even if FXList is null, because this also handles stuff like Gun Barrel Recoil
	if (playFireFX && sourceObj && sourceObj->getDrawable())
	{
		Coord3D targetPos;
		if( victimObj )
		{
			if (!getPreferredTargetPosition(victimObj, targetPos))
				victimObj->getGeometryInfo().getCenterPosition(*victimObj->getPosition(), targetPos);
			else if (RetailTestCommands::tracesCombat())
				std::fprintf(stderr, "TEST weapon-aim frame=%u weapon=%s target=%.2f,%.2f,%.2f\n",
					TheGameLogic->getFrame(), m_name.str(), targetPos.x, targetPos.y, targetPos.z);
		}
		else
		{
			targetPos.set( *victimPos );
		}
		Real reAngle = getWeaponRecoilAmount();
		Real reDir = reAngle != 0.0f ? (WWMath::Atan2Origin(victimPos->y - sourcePos->y, victimPos->x - sourcePos->x)) : 0.0f;
		VeterancyLevel v = sourceObj->getVeterancyLevel();
		const FXList* fx = isProjectileDetonation ? getProjectileDetonateFX(v) : getFireFX(v);

		if (flank)
			fx = m_fireFlankFX;
		const Bool suspended = TheGameLogic->getFrame() < firingWeapon->getSuspendFXFrame();
		if (suspended)
			fx = nullptr;

		Bool handled;

		// TheSuperHackers @todo: Remove hardcoded KINDOF_MINE check and apply PlayFXWhenStealthed = Yes to the mine weapons instead.

		if (!sourceObj->isLogicallyVisible() &&									// if user watching cannot see us
			!sourceObj->isKindOf(KINDOF_MINE) &&								// and not a mine (which always do the FX, even if hidden)...
			!isPlayFXWhenStealthed()													// and not a weapon marked to playwhenstealthed
			)
		{
			handled = TRUE;		// then let's just pretend like we did the fx by returning true
		}
		else
		{
			const AIUpdateInterface* ai = sourceObj->getAIUpdateInterface();
			const Bool rotatingFX = m_rotatingTurret && fx && !isProjectileDetonation &&
				ai && ai->getWhichTurretForWeaponSlot(wslot, nullptr, nullptr) != TURRET_INVALID;
			if (rotatingFX)
			{
				Matrix3D muzzleTransform(true);
				Coord3D muzzle;
				Weapon::calcProjectileLaunchPosition(sourceObj, wslot, specificBarrelToUse, muzzleTransform, muzzle, FALSE);
				TheGameLogic->playFXPos(fx, &muzzle, &muzzleTransform, getWeaponSpeed(), &targetPos, getPrimaryDamageRadius(bonus),
					sourceObj, victimObj);
			}
			handled = sourceObj->getDrawable()->handleWeaponFireFX(wslot,
																															specificBarrelToUse,
																															rotatingFX ? nullptr : fx,
																															getWeaponSpeed(),
																															reAngle,
																															reDir,
																															&targetPos,
																															getPrimaryDamageRadius(bonus),
																															victimObj
																															);
			handled = handled || rotatingFX;
		}

		if (handled == false && fx != nullptr)
		{
			// bah. just play it at the drawable's pos.
			//DEBUG_LOG(("*** WeaponFireFX not fully handled by the client"));
			const Coord3D* where = isContactWeapon() ? &targetPos : sourceObj->getDrawable()->getPosition();
			TheGameLogic->playFXPos(fx, where, sourceObj->getDrawable()->getTransformMatrix(), getWeaponSpeed(), &targetPos, getPrimaryDamageRadius(bonus),
				sourceObj, victimObj);
		}
	}

	if (playFireFX && !isProjectileDetonation && RetailTestCommands::tracesCombat() &&
		(m_fxTrigger.isNotEmpty() || m_fireFlankFX))
	{
		std::fprintf(stderr, "TEST weapon-fx frame=%u weapon=%s trigger=%s flank=%d\n",
			TheGameLogic->getFrame(), m_name.str(), m_fxTrigger.str(), flank);
	}

	// Now do the FireOCL if there is one
	if( sourceObj )
	{
		VeterancyLevel v = sourceObj->getVeterancyLevel();
		const ObjectCreationList *oclToUse = isProjectileDetonation ? getProjectileDetonationOCL(v) : getFireOCL(v);
		if( oclToUse )
			ObjectCreationList::create( oclToUse, sourceObj, nullptr );
	}

	if (!isProjectileDetonation && inflictDamage && hasNuggets())
	{
		orderNuggetSlaves(sourceObj, victimObj, victimPos);
		orderNuggetHorde(sourceObj, victimObj, victimPos);
	}

	Bool nuggetHit = hasNuggets() && (isProjectileDetonation || !WeaponNuggetRules::needsHitRoll(m_hitPercentage) ||
		WeaponNuggetRules::rollHits(GameLogicRandomValue(0, 99), m_hitPercentage));
	if (hasNuggets() && !isProjectileDetonation && m_canBeDodged && victimObj)
	{
		const auto* body = dynamic_cast<const ActiveBody*>(victimObj->getBodyModule());
		const Real dodge = body ? body->getRetailBodyData()->m_dodgePercent : 0.0f;
		if (dodge > 0.0f && GameLogicRandomValueReal(0.0f, 1.0f) <= dodge)
			nuggetHit = FALSE;
	}
	const Bool infantryScatter = !preFireAimPos && m_infantryInaccuracyDist > 0.0f && victimObj && victimObj->isKindOf(KINDOF_INFANTRY);
	const Bool forceScatter = hasNuggets() && !isProjectileDetonation && infantryScatter &&
		(!m_disableScatterForTargetsOnWall || victimObj->getLayer() != LAYER_WALL);
	if (!isProjectileDetonation && inflictDamage && victimObj && m_hitPassengerPercentage > 0.0f &&
		(!hasNuggets() || (nuggetHit && !forceScatter)))
	{
		if (Object* passenger = selectWeaponPassenger(victimObj, m_hitPassengerPercentage))
		{
			victimObj = passenger;
			victimID = passenger->getID();
			victimPos = passenger->getPosition();
		}
	}
	Coord3D projectileDestination = preFireAimPos ? *preFireAimPos : *victimPos;
	if (!preFireAimPos)
		getPreferredTargetPosition(victimObj, projectileDestination);
	const Bool scatter = (!nuggetHit || forceScatter) && (m_scatterRadius > 0.0f || infantryScatter);
	const Real scatterLimit = scatter ? m_scatterRadius + (infantryScatter ? m_infantryInaccuracyDist : 0.0f) : 0.0f;
	if (scatter && victimObj && victimObj->isKindOf(KINDOF_STRUCTURE))
		victimObj->getGeometryInfo().getCenterPosition(*victimObj->getPosition(), projectileDestination);

	const Coord3D* missedFrom = hasNuggets() && !nuggetHit && !infantryScatter && !preFireAimPos && victimObj &&
		!victimObj->isKindOf(KINDOF_STRUCTURE) ? sourcePos : nullptr;

	const Bool independent = m_scatterIndependently && scatter && !isProjectileDetonation && hasProjectileNuggets();
	Real scatterRadius = scatter && !independent ? scatterProjectile(projectileDestination, scatterLimit, victimObj, missedFrom) : 0.0f;

	if (hasNuggets() && !isProjectileDetonation && hasProjectileNuggets())
	{
		Object* projectileVictim = !preFireAimPos && nuggetHit && !forceScatter ? victimObj : nullptr;
		launchNuggetProjectiles(sourceObj, wslot, specificBarrelToUse, projectileVictim,
			projectileDestination, firingWeapon, projectileID, independent ? scatterLimit : 0.0f, victimObj,
			preFireAimPos != nullptr, scatter && victimObj && !preFireAimPos, missedFrom);
		if (!hasImpactNuggets())
			return 0;
		if (independent)
			scatterRadius = scatterProjectile(projectileDestination, scatterLimit, victimObj, missedFrom);
	}

	if (getProjectileTemplate() == nullptr || isProjectileDetonation)
	{
		// see if we need to be called back at a later point to deal the damage.
		Coord3D v;
		v.x = victimPos->x - sourcePos->x;
		v.y = victimPos->y - sourcePos->y;
		v.z = victimPos->z - sourcePos->z;
		// don't round the result; we WANT a fractional-frame-delay in this case.
		Real delayInFrames = WWMath::Div_FixNaN(v.length(), getWeaponSpeed());

		ObjectID damageID = getDamageDealtAtSelfPosition() ? INVALID_ID : victimID;
		const Bool nuggetMissed = hasNuggets() && (!nuggetHit || forceScatter);
		if (nuggetMissed)
			damageID = INVALID_ID;
		else if (damageID == INVALID_ID)
			damageID = detonationVictimID;

		if( firing.current()->isLaser() )
		{
			if( scatterRadius <= getPrimaryDamageRadius( bonus ) || scatterRadius <= getSecondaryDamageRadius( bonus ) )
			{
				//The laser is close enough to damage the object, so just hit it directly. Some victim objects
				//adjust the laser's position to prevent it from hitting the ground.
				if( victimObj )
				{
					projectileDestination.set( *victimObj->getPosition() );
				}
				firing.current()->createLaser( sourceObj, victimObj, &projectileDestination );
			}
			else
			{
				//We are missing our intended target, so now we want to aim at the ground at the projectile offset.
				damageID = INVALID_ID;
				firing.current()->createLaser( sourceObj, nullptr, &projectileDestination );
			}
			if( inflictDamage )
			{
				dealDamageInternal( sourceID, damageID, &projectileDestination, bonus, isProjectileDetonation );
			}
			return TheGameLogic->getFrame();
		}

		const Coord3D* damagePos = getDamageDealtAtSelfPosition() ? sourcePos : (nuggetMissed ? &projectileDestination : victimPos);
		if (delayInFrames < 1.0f)
		{
			// go ahead and do it now
			//DEBUG_LOG(("WeaponTemplate::fireWeaponTemplate: firing weapon immediately!"));
			if( inflictDamage )
			{
				dealDamageInternal(sourceID, damageID, damagePos, bonus, isProjectileDetonation,
					WeaponNuggetRules::strikesUnitAtOnce(delayInFrames, aimedAtUnit));
			}

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("EARLY 4 (delayed damage applied now)") );
			#endif
			//end -extraLogging


			return TheGameLogic->getFrame();
		}
		else
		{
			UnsignedInt when = 0;
			if( TheWeaponStore && inflictDamage )
			{
				UnsignedInt delayInWholeFrames = REAL_TO_INT_CEIL(delayInFrames);
				when = TheGameLogic->getFrame() + delayInWholeFrames;
				//DEBUG_LOG(("WeaponTemplate::fireWeaponTemplate: firing weapon in %d frames (= %d)!", delayInWholeFrames,when));
				TheWeaponStore->setDelayedDamage(this, damagePos, when, sourceID, damageID, bonus);
			}

			//-extraLogging
			#if defined(RTS_DEBUG)
				if( TheGlobalData->m_extraLogging )
					DEBUG_LOG( ("EARLY 5 (delaying damage applied until frame %d)", when ) );
			#endif
			//end -extraLogging


			return when;
		}
	}
	else	// must be a projectile
	{
		Player *owningPlayer = sourceObj->getControllingPlayer(); //Need to know so missiles don't collide with firer
		Object *projectile = TheThingFactory->newObject( getProjectileTemplate(), owningPlayer->getDefaultTeam() );
		projectile->setProducer(sourceObj);


		//Store the project ID in the object as the last projectile fired!
		if (projectileID)
			*projectileID = projectile->getID();

		firingWeapon->newProjectileFired( sourceObj, projectile, victimObj, victimPos );//The actual logic weapon needs to know this was created.

		ProjectileUpdateInterface* pui = nullptr;
		for (BehaviorModule** u = projectile->getBehaviorModules(); *u; ++u)
		{
			if ((pui = (*u)->getProjectileUpdateInterface()) != nullptr)
				break;
		}
		if (pui)
		{
			VeterancyLevel v = sourceObj->getVeterancyLevel();
			if( scatterRadius > 0.0f )
			{
				//With a scatter radius, don't follow the victim (overriding the intent).
				pui->projectileLaunchAtObjectOrPosition( nullptr, &projectileDestination, sourceObj, wslot, specificBarrelToUse, this, m_projectileExhausts[v] );
			}
			else
			{
				pui->projectileLaunchAtObjectOrPosition(victimObj, &projectileDestination, sourceObj, wslot, specificBarrelToUse, this, m_projectileExhausts[v]);
			}
		}
		else
		{
			//DEBUG_CRASH(("Projectiles should implement ProjectileUpdateInterface!"));
			// actually, this is ok, for things like Firestorm.... (srj)
			projectile->setPosition(&projectileDestination);
		}

		//-extraLogging
		#if defined(RTS_DEBUG)
			if( TheGlobalData->m_extraLogging )
				DEBUG_LOG( ("DONE") );
		#endif
		//end -extraLogging

		return 0;
	}
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::trimOldHistoricDamage() const
{
	if (m_historicDamage.empty())
		return;

	const UnsignedInt currentFrame = TheGameLogic->getFrame();
	const UnsignedInt expirationFrame = currentFrame - m_historicBonusTime;

	HistoricWeaponDamageList::iterator it = m_historicDamage.begin();

	while (it != m_historicDamage.end())
	{
		if (it->frame <= expirationFrame)
			it = m_historicDamage.erase(it);
		else
			break;
	}
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::trimTriggeredHistoricDamage() const
{
	HistoricWeaponDamageList::iterator it = m_historicDamage.begin();

	while (it != m_historicDamage.end())
	{
		if (it->triggerId == m_historicDamageTriggerId)
			it = m_historicDamage.erase(it);
		else
			++it;
	}
}

//-------------------------------------------------------------------------------------------------
static Bool is2DDistSquaredLessThan(const Coord3D& a, const Coord3D& b, Real distSqr)
{
	Real da = sqr(a.x - b.x) + sqr(a.y - b.y);
	return da <= distSqr;
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::processHistoricDamage(const Object* source, const Coord3D* pos) const
{
	if (m_historicBonusCount > 0 && m_historicBonusWeapon != this)
	{
		trimOldHistoricDamage();

		++m_historicDamageTriggerId;

		const Int requiredCount = m_historicBonusCount - 1; // minus 1 since we include ourselves implicitly
		if (m_historicDamage.size() >= requiredCount)
		{
			const Real radSqr = m_historicBonusRadius * m_historicBonusRadius;
			Int count = 0;

			for (HistoricWeaponDamageList::iterator it = m_historicDamage.begin(); it != m_historicDamage.end(); ++it)
			{
				if (is2DDistSquaredLessThan(*pos, it->location, radSqr))
				{
					// This one is close enough in time and distance, so count it. This is tracked by template since it applies
					// across units, so don't try to clear historicDamage on success in here.
					it->triggerId = m_historicDamageTriggerId;

					if (++count == requiredCount)
					{
						TheWeaponStore->createAndFireTempWeapon(m_historicBonusWeapon, source, pos);
						trimTriggeredHistoricDamage();
						return;
					}
				}
			}
		}

		// add AFTER checking for historic stuff
		m_historicDamage.push_back(HistoricWeaponDamageInfo(TheGameLogic->getFrame(), *pos));
	}
}

WeaponTemplate::RadiusDamageVerdict WeaponTemplate::judgeRadiusDamageVictim(const Object* source, const Object* victim,
	const Object* primaryVictim, Int affects)
{
	if (source == nullptr || victim == primaryVictim)
		return RADIUS_DAMAGE_AFFECT;

	if ((affects & WEAPON_KILLS_SELF) && source == victim)
		return RADIUS_DAMAGE_KILL_SELF;

	if ((affects & WEAPON_AFFECTS_SELF) == 0 && (source == victim || source->getProducerID() == victim->getID()))
		return RADIUS_DAMAGE_SKIP;

	if ((affects & WEAPON_DOESNT_AFFECT_SIMILAR) && source->getTemplate()->isEquivalentTo(victim->getTemplate()) &&
		source->getRelationship(victim) == ALLIES)
		return RADIUS_DAMAGE_SKIP;

	if ((affects & WEAPON_DOESNT_AFFECT_AIRBORNE) != 0 && victim->isSignificantlyAboveTerrain())
		return RADIUS_DAMAGE_SKIP;

	const Relationship r = victim->getRelationship(source);
	Int requiredMask;
	if (r == ALLIES)
		requiredMask = WEAPON_AFFECTS_ALLIES;
	else if (r == ENEMIES)
		requiredMask = WEAPON_AFFECTS_ENEMIES;
	else
		requiredMask = WEAPON_AFFECTS_NEUTRALS;

	return (affects & requiredMask) ? RADIUS_DAMAGE_AFFECT : RADIUS_DAMAGE_SKIP;
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::dealDamageInternal(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation, Bool strikesUnit) const
{
	if (sourceID == 0)	// must have a source
		return;

	if (victimID == 0 && pos == nullptr)	// must have some sort of destination
		return;

	Object *source = TheGameLogic->findObjectByID(sourceID);	// might be null...

	processHistoricDamage(source, pos);

//DEBUG_LOG(("WeaponTemplate::dealDamageInternal: dealing damage %s at frame %d",m_name.str(),TheGameLogic->getFrame()));

	Object *primaryVictim = victimID ? TheGameLogic->findObjectByID(victimID) : nullptr;
	if (primaryVictim)
	{
		if (const HordeContain* enemy = HordeContain::get(primaryVictim))
		{
			const Coord3D* fromPos = source ? source->getPosition() : pos;
			primaryVictim = fromPos ? enemy->findNearestLivingMember(*fromPos) : nullptr;
			victimID = primaryVictim ? primaryVictim->getID() : INVALID_ID;
		}
	}
	if (primaryVictim)
	{
		pos = primaryVictim->getPosition();
	}

	if (hasNuggets())
	{
		dealNuggetsAtImpact(sourceID, victimID, pos, bonus, !isProjectileDetonation && isContactWeapon(), strikesUnit && !isProjectileDetonation);
		return;
	}

	DamageType damageType = getDamageType();
	DeathType deathType = getDeathType();
	ObjectStatusTypes damageStatusType = getDamageStatusType();
	const PhysicsBehavior* impactPhysics = source ? source->getPhysics() : nullptr;
	const Coord3D impactVelocity = impactPhysics ? *impactPhysics->getVelocity() : Coord3D{};
	if (getProjectileTemplate() == nullptr || isProjectileDetonation)
	{
		SimpleObjectIterator *iter;
		Object *curVictim;
		Real curVictimDistSqr;

		Real primaryRadius = getPrimaryDamageRadius(bonus);
		Real secondaryRadius = getSecondaryDamageRadius(bonus);
		Real primaryDamage = getPrimaryDamage(bonus);
		Real secondaryDamage = getSecondaryDamage(bonus);
		Int affects = getAffectsMask();

		DEBUG_ASSERTCRASH(secondaryRadius >= primaryRadius || secondaryRadius == 0.0f, ("secondary radius should be >= primary radius (or zero)"));

		Real primaryRadiusSqr = sqr(primaryRadius);
		Real radius = max(primaryRadius, secondaryRadius);
		if (radius > 0.0f)
		{
			if (BuildingReachRules::usesSelfOriginSplash(getDamageDealtAtSelfPosition() != FALSE, source != nullptr))
				iter = ThePartitionManager->iterateObjectsInRange(source, radius, DAMAGE_RANGE_CALC_TYPE, nullptr, ITER_SORTED_BY_ID);
			else
				iter = ThePartitionManager->iterateObjectsInRange(pos, radius, DAMAGE_RANGE_CALC_TYPE, nullptr, ITER_SORTED_BY_ID);
			curVictim = iter->firstWithNumeric(&curVictimDistSqr);
		}
		else
		{
			//DEBUG_ASSERTCRASH(primaryVictim != nullptr, ("weapons without radii should always pass in specific victims"));
			// check against victimID rather than primaryVictim, since we may have targeted a legitimate victim
			// that got killed before the damage was dealt... (srj)
			//DEBUG_ASSERTCRASH(victimID != 0, ("weapons without radii should always pass in specific victims"));
			iter = nullptr;
			curVictim = primaryVictim;
			curVictimDistSqr = 0.0f;

			if( affects & WEAPON_KILLS_SELF )
			{
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = damageType;
				damageInfo.in.m_deathType = deathType;
				damageInfo.in.m_sourceID = sourceID;
				damageInfo.in.m_sourcePlayerMask = 0;
				damageInfo.in.m_damageStatusType = damageStatusType;
				damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
				source->attemptDamage( &damageInfo );
				return;
			}
		}
		MemoryPoolObjectHolder hold(iter);

		for (; curVictim != nullptr; curVictim = iter ? iter->nextWithNumeric(&curVictimDistSqr) : nullptr)
		{
			if (HordeContain::get(curVictim))
				continue;
			const RadiusDamageVerdict verdict = judgeRadiusDamageVictim(source, curVictim, primaryVictim, affects);
			if (verdict == RADIUS_DAMAGE_SKIP)
				continue;
			const Bool killSelf = verdict == RADIUS_DAMAGE_KILL_SELF;

			DamageInfo damageInfo;
			damageInfo.shouldPlayUnderAttackEvaEvent = m_shouldPlayUnderAttackEvaEvent;
			damageInfo.retailWeaponName = m_name;
			damageInfo.ignoreFlanking = TheWeaponStore->isFiringCrushRevenge();
			damageInfo.in.m_damageType = damageType;
			damageInfo.in.m_deathType = deathType;
			damageInfo.in.m_sourceID = sourceID;
			damageInfo.in.m_sourcePlayerMask = 0;
			damageInfo.in.m_damageStatusType = damageStatusType;

			Coord3D damageDirection;
			damageDirection.zero();
			if( curVictim && source )
			{
				damageDirection.set( *curVictim->getPosition() );
				damageDirection.sub( *source->getPosition() );
			}

			Real allowedAngle = getRadiusDamageAngle();
			if( allowedAngle < PI )
			{
				if( curVictim == nullptr  ||  source == nullptr )
					continue; // We are directional damage, but can't figure out our direction.  Just bail.

				// People can only be hit in a cone oriented as the firer is oriented
				Vector3 sourceVector = source->getTransformMatrix()->Get_X_Vector();
				Vector3 damageVector(damageDirection.x, damageDirection.y, damageDirection.z);
				sourceVector.Normalize();
				damageVector.Normalize();

				// These are now normalized, so the dot productis actually the Cos of the angle they form
				// A smaller Cos would mean a more obtuse angle
				if( Vector3::Dot_Product(sourceVector, damageVector) < Cos(allowedAngle) )
					continue;// Too far to the side, can't hurt them.
			}

			// Grab the vector between the source object causing the damage and the victim in order that we can
			// simulate a shockwave pushing objects around
			damageInfo.in.m_shockWaveAmount = m_shockWaveAmount;
			if (damageInfo.in.m_shockWaveAmount > 0.0f)
			{
				// Calculate the vector of the shockwave
				Coord3D shockWaveVector = damageDirection;

				// Guard against zero vector. Make vector straight up if that is the case
				if (fabs(shockWaveVector.x) < WWMATH_EPSILON &&
						fabs(shockWaveVector.y) < WWMATH_EPSILON &&
						fabs(shockWaveVector.z) < WWMATH_EPSILON)
				{
					shockWaveVector.z = 1.0f;
				}

				// Populate the damage information with the shockwave information
				damageInfo.in.m_shockWaveVector = shockWaveVector;
				damageInfo.in.m_shockWaveRadius = m_shockWaveRadius;
				damageInfo.in.m_shockWaveTaperOff = m_shockWaveTaperOff;
			}

      if (source && source->getControllingPlayer()) {
				damageInfo.in.m_sourcePlayerMask = source->getControllingPlayer()->getPlayerMask();
			}
			// note, don't bother with damage multipliers here...
			// that's handled internally by the attemptDamage() method.
			damageInfo.in.m_amount = (curVictimDistSqr <= primaryRadiusSqr) ? primaryDamage : secondaryDamage;

			if( killSelf )
			{
				//Deal enough damage to kill yourself. I thought about getting the current health and applying
				//enough unresistable damage to die... however it's possible that we have different types of
				//deaths based on damage type and/or the possibility to resist certain damage types and
				//surviving -- so instead, I'm blindly inflicting a very high value of the intended damage type.
				damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
				//BodyModuleInterface* body = curVictim->getBodyModule();
				//if( body )
				//{
				//	Real curVictimHealth = curVictim->getBodyModule()->getHealth();
				//	damageInfo.in.m_amount = __max( damageInfo.in.m_amount, curVictimHealth );
				//}
			}

			damageInfo.impactVelocity = impactVelocity;

			// if the damage-dealer is a projectile, designate the damage as done by its launcher, not the projectile.
			// this is much more useful for the AI...
			if (source)
			{
				for (BehaviorModule** u = source->getBehaviorModules(); *u; ++u)
				{
					ProjectileUpdateInterface* pui = (*u)->getProjectileUpdateInterface();
					if (pui != nullptr)
					{
						if (WeaponNuggetRules::creditsLauncher(source->isKindOf(KINDOF_PROJECTILE), pui->projectileIsFlying()))
							damageInfo.in.m_sourceID = pui->projectileGetLauncherID();
						break;
					}
				}
			}

			HordeContain::applyWeaponDamage(curVictim, damageInfo, !isProjectileDetonation && isContactWeapon());
			//DEBUG_ASSERTLOG(damageInfo.out.m_noEffect, ("WeaponTemplate::dealDamageInternal: dealt to %s %08lx: attempted %f, actual %f (%f)",
			//	curVictim->getTemplate()->getName().str(),curVictim,
			//	damageInfo.in.m_amount, damageInfo.out.m_actualDamageDealt, damageInfo.out.m_actualDamageClipped));
		}
	}
	else
	{
		DEBUG_CRASH(("projectile weapons should never get dealDamage called directly"));
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
WeaponStore::WeaponStore()
{
}

//-------------------------------------------------------------------------------------------------
WeaponStore::~WeaponStore()
{
	deleteAllDelayedDamage();

	for (size_t i = 0; i < m_weaponTemplateVector.size(); i++)
	{
		WeaponTemplate* wt = m_weaponTemplateVector[i];
		deleteInstance(wt);
	}
	m_weaponTemplateVector.clear();
	m_weaponTemplateHashMap.clear();
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::handleProjectileDetonation(const WeaponTemplate* wt, const Object *source, const Coord3D* pos, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage, ObjectID detonationVictimID )
{
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	w->loadAmmoNow(source);
	w->fireProjectileDetonationWeapon( source, pos, extraBonusFlags, inflictDamage, detonationVictimID );
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::createAndFireTempWeapon(const WeaponTemplate* wt, const Object *source, const Coord3D* pos, Bool ignoreRanges)
{
	if (wt == nullptr)
		return;
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	w->loadAmmoNow(source);
	if (ignoreRanges)
		w->privateFireWeapon(source, nullptr, pos, FALSE, TRUE, 0, nullptr, TRUE);
	else
		w->fireWeapon(source, pos);
	deleteInstance(w);
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::createAndFireTempWeapon(const WeaponTemplate* wt, const Object *source, Object *target, Bool ignoreRanges)
{
	if (wt == nullptr)
		return;
	Weapon* w = allocateNewWeapon(wt, PRIMARY_WEAPON);
	w->loadAmmoNow(source);
	w->privateFireWeapon(source, target, nullptr, FALSE, ignoreRanges, 0, nullptr, TRUE);
	deleteInstance(w);
}

void WeaponStore::createAndFireCrushRevengeWeapon(const WeaponTemplate* wt, const Object *victim, Object *crusher)
{
	m_firingCrushRevenge = TRUE;
	createAndFireTempWeapon(wt, victim, crusher, TRUE);
	m_firingCrushRevenge = FALSE;
}

//-------------------------------------------------------------------------------------------------
const WeaponTemplate *WeaponStore::findWeaponTemplate( const AsciiString& name ) const
{
	if (name.compareNoCase("None") == 0)
		return nullptr;
	const WeaponTemplate * wt = findWeaponTemplatePrivate( TheNameKeyGenerator->nameToKey( name ) );
	DEBUG_ASSERTCRASH(wt != nullptr, ("Weapon %s not found!", name.str()));
	return wt;
}

//-------------------------------------------------------------------------------------------------
const WeaponTemplate *WeaponStore::findWeaponTemplate( const char* name ) const
{
	if (stricmp(name, "None") == 0)
		return nullptr;
	const WeaponTemplate * wt = findWeaponTemplatePrivate( TheNameKeyGenerator->nameToKey( name ) );
	DEBUG_ASSERTCRASH(wt != nullptr, ("Weapon %s not found!",name));
	return wt;
}

//-------------------------------------------------------------------------------------------------
WeaponTemplate *WeaponStore::findWeaponTemplatePrivate( NameKeyType key ) const
{
	// search weapon list for name
	WeaponTemplateMap::const_iterator it = m_weaponTemplateHashMap.find(key);
	if(it != m_weaponTemplateHashMap.end())
		return it->second;

	return nullptr;

}

//-------------------------------------------------------------------------------------------------
WeaponTemplate *WeaponStore::newWeaponTemplate(AsciiString name)
{

	// sanity
	if(name.isEmpty())
		return nullptr;

	// allocate a new weapon
	WeaponTemplate *wt = newInstance(WeaponTemplate);
	wt->m_name = name;
	wt->m_nameKey = TheNameKeyGenerator->nameToKey( name );
	m_weaponTemplateVector.push_back(wt);
	m_weaponTemplateHashMap[wt->m_nameKey] = wt;

	return wt;
}

//-------------------------------------------------------------------------------------------------
WeaponTemplate *WeaponStore::newOverride(WeaponTemplate *weaponTemplate)
{
	if (!weaponTemplate || weaponTemplate->isOverride())
		return weaponTemplate;

	WeaponTemplate* original = newInstance(WeaponTemplate);
	*original = *weaponTemplate;
	if (original->m_extraBonus)
	{
		weaponTemplate->m_extraBonus = newInstance(WeaponBonusSet);
		*weaponTemplate->m_extraBonus = *original->m_extraBonus;
	}
	weaponTemplate->friend_setNextTemplate(original);
	return weaponTemplate;
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::update()
{
	for (std::list<WeaponDelayedDamageInfo>::iterator ddi = m_weaponDDI.begin(); ddi != m_weaponDDI.end(); )
	{
		UnsignedInt curFrame = TheGameLogic->getFrame();
		if (curFrame >= ddi->m_delayDamageFrame)
		{
			// we never do projectile-detonation-damage via this code path.
			const Bool isProjectileDetonation = false;
			if (ddi->m_metaImpactAmount > 0.0f)
			{
				const WeaponNugget& nugget = ddi->m_delayedWeapon->m_nuggets[ddi->m_nuggetIndex];
				Object* victim = TheGameLogic->findObjectByID(ddi->m_delayIntendedVictimID);
				if (victim && !victim->isDestroyed())
					if (PhysicsBehavior* physics = victim->getPhysics())
						physics->launchFromWeaponImpact(ddi->m_metaImpactDirection, ddi->m_metaImpactAmount,
							nugget.m_shockWaveZMult, ddi->m_launchTrigger);
			}
			else if (ddi->m_nuggetIndex >= 0)
				ddi->m_delayedWeapon->dealNuggetDamage(ddi->m_nuggetIndex, ddi->m_delaySourceID, ddi->m_delayIntendedVictimID,
					&ddi->m_delayDamagePos, ddi->m_bonus, ddi->m_dotTick, ddi->m_contactHit,
					ddi->m_hasImpactVelocity ? &ddi->m_impactVelocity : nullptr, ddi->m_launchTrigger, ddi->m_launchWeapon,
					ddi->m_capturedDamage ? &*ddi->m_capturedDamage : nullptr, TRUE);
			else
				ddi->m_delayedWeapon->dealDamageInternal(ddi->m_delaySourceID, ddi->m_delayIntendedVictimID, &ddi->m_delayDamagePos, ddi->m_bonus, isProjectileDetonation);
			ddi = m_weaponDDI.erase(ddi);
		}
		else
		{
			++ddi;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::deleteAllDelayedDamage()
{
	m_weaponDDI.clear();
}

// ------------------------------------------------------------------------------------------------
void WeaponStore::resetWeaponTemplates()
{

	for (size_t i = 0; i < m_weaponTemplateVector.size(); i++)
	{
		WeaponTemplate* wt = m_weaponTemplateVector[i];
		wt->reset();
	}

}

//-------------------------------------------------------------------------------------------------
void WeaponStore::reset()
{
	// clean up any overrides.
	for (size_t i = 0; i < m_weaponTemplateVector.size(); )
	{
		WeaponTemplate *wt = m_weaponTemplateVector[i];
		if (wt->isMapOverride())
		{
			m_weaponTemplateHashMap.erase(wt->getNameKey());
			m_weaponTemplateVector.erase(m_weaponTemplateVector.begin() + static_cast<std::ptrdiff_t>(i));
			deleteInstance(wt);
			continue;
		}
		if (wt->isOverride())
		{
			WeaponTemplate* original = wt->friend_clearNextTemplate();
			deleteInstance(wt->m_extraBonus);
			*wt = *original;
			original->m_extraBonus = nullptr;
			deleteInstance(original);
		}
		++i;
	}

	deleteAllDelayedDamage();
	resetWeaponTemplates();
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::setDelayedDamage(const WeaponTemplate *weapon, const Coord3D* pos, UnsignedInt whichFrame, ObjectID sourceID, ObjectID victimID,
	const WeaponBonus& bonus, Int nuggetIndex, Bool dotTick, Bool contactHit, RetailDamageFXTrigger launchTrigger,
	const Coord3D* impactVelocity, const WeaponTemplate* launchWeapon, const WeaponNuggetDamage* capturedDamage)
{
	WeaponDelayedDamageInfo wi;
	wi.m_delayedWeapon = weapon;
	wi.m_delayDamagePos = *pos;
	wi.m_delayDamageFrame = whichFrame;
	wi.m_delaySourceID = sourceID;
	wi.m_delayIntendedVictimID = victimID;
	wi.m_bonus = bonus;
	wi.m_nuggetIndex = nuggetIndex;
	wi.m_dotTick = dotTick;
	wi.m_contactHit = contactHit;
	wi.m_launchTrigger = launchTrigger;
	wi.m_launchWeapon = launchWeapon;
	if (capturedDamage)
		wi.m_capturedDamage = *capturedDamage;
	if (impactVelocity)
	{
		wi.m_hasImpactVelocity = TRUE;
		wi.m_impactVelocity = *impactVelocity;
	}
	m_weaponDDI.push_back(wi);
}

Bool WeaponStore::claimDotRecord(ObjectID victimID, UnsignedInt frame, UnsignedInt endFrame, Real amount)
{
	Bool found = FALSE;
	UnsignedInt oldEnd = frame;
	Real oldAmount = 0.0f;
	for (const WeaponDelayedDamageInfo& queued : m_weaponDDI)
	{
		if (!queued.m_dotTick || queued.m_delayIntendedVictimID != victimID)
			continue;
		found = TRUE;
		if (queued.m_delayDamageFrame > oldEnd)
			oldEnd = queued.m_delayDamageFrame;
		if (queued.m_capturedDamage)
			oldAmount = queued.m_capturedDamage->amount;
	}
	if (found && !WeaponNuggetRules::dotReplaces(static_cast<Real>(endFrame - frame), amount,
		static_cast<Real>(oldEnd - frame), oldAmount))
		return FALSE;
	m_weaponDDI.remove_if([victimID](const WeaponDelayedDamageInfo& queued) {
		return queued.m_dotTick && queued.m_delayIntendedVictimID == victimID;
	});
	return TRUE;
}

void WeaponStore::setDelayedMetaImpact(const WeaponTemplate* weapon, Int index, UnsignedInt frame, ObjectID victimID,
	const Coord3D& direction, Real amount, RetailDamageFXTrigger trigger)
{
	WeaponDelayedDamageInfo& hit = m_weaponDDI.emplace_back();
	hit.m_delayedWeapon = weapon;
	hit.m_delayDamagePos = {};
	hit.m_delayDamageFrame = frame;
	hit.m_delaySourceID = INVALID_ID;
	hit.m_delayIntendedVictimID = victimID;
	hit.m_nuggetIndex = index;
	hit.m_launchTrigger = trigger;
	hit.m_metaImpactDirection = direction;
	hit.m_metaImpactAmount = amount;
}

void WeaponStore::xferRetailDelayedDamage(Xfer* xfer)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	UnsignedInt count = loading ? 0 : static_cast<UnsignedInt>(m_weaponDDI.size());
	xfer->xferUnsignedInt(&count);

	const auto xferHit = [&](WeaponDelayedDamageInfo& hit) {
		AsciiString weapon = loading ? AsciiString() : hit.m_delayedWeapon->getName();
		xfer->xferAsciiString(&weapon);
		xfer->xferCoord3D(&hit.m_delayDamagePos);
		xfer->xferUnsignedInt(&hit.m_delayDamageFrame);
		xfer->xferObjectID(&hit.m_delaySourceID);
		xfer->xferObjectID(&hit.m_delayIntendedVictimID);
		hit.m_bonus.xfer(xfer);
		xfer->xferInt(&hit.m_nuggetIndex);
		xfer->xferBool(&hit.m_dotTick);
		xfer->xferBool(&hit.m_contactHit);
		Int trigger = hit.m_launchTrigger;
		xfer->xferInt(&trigger);
		xfer->xferBool(&hit.m_hasImpactVelocity);
		if (hit.m_hasImpactVelocity)
			xfer->xferCoord3D(&hit.m_impactVelocity);

		if (loading)
		{
			hit.m_delayedWeapon = findWeaponTemplatePrivate(TheNameKeyGenerator->nameToKey(weapon));
			if (!hit.m_delayedWeapon || hit.m_nuggetIndex < -1 ||
				(hit.m_nuggetIndex >= 0 && static_cast<size_t>(hit.m_nuggetIndex) >= hit.m_delayedWeapon->m_nuggets.size()) ||
				trigger < RETAIL_DAMAGE_FX_NONE || trigger > RETAIL_DAMAGE_FX_TREBUCHET_ROCK)
				throw SC_INVALID_DATA;
			hit.m_launchTrigger = static_cast<RetailDamageFXTrigger>(trigger);
		}
	};

	if (loading)
	{
		std::list<WeaponDelayedDamageInfo> restored;
		for (UnsignedInt i = 0; i < count; ++i)
			xferHit(restored.emplace_back());
		m_weaponDDI.swap(restored);
	}
	else
	{
		for (WeaponDelayedDamageInfo& hit : m_weaponDDI)
			xferHit(hit);
	}
}

void WeaponStore::xferRetailBlocks(Xfer* xfer, Bool present)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	RetailSaveBlocks::transferSection(xfer, loading, present, {
		{ "delayed-launch-weapons", [this, loading](Xfer* x) {
			for (WeaponDelayedDamageInfo& hit : m_weaponDDI)
			{
				AsciiString name = hit.m_launchWeapon ? hit.m_launchWeapon->getName() : AsciiString();
				x->xferAsciiString(&name);
				if (loading && !name.isEmpty())
				{
					hit.m_launchWeapon = findWeaponTemplate(name);
					if (!hit.m_launchWeapon)
						throw SC_INVALID_DATA;
				}
			}
		}, [this] {
			for (WeaponDelayedDamageInfo& hit : m_weaponDDI)
				hit.m_launchWeapon = nullptr;
		}},
		{ "delayed-meta-impact", [this, loading](Xfer* x) {
			for (WeaponDelayedDamageInfo& hit : m_weaponDDI)
			{
				x->xferReal(&hit.m_metaImpactAmount);
				if (hit.m_metaImpactAmount <= 0.0f)
					continue;
				if (loading && (hit.m_nuggetIndex < 0 ||
					hit.m_delayedWeapon->m_nuggets[hit.m_nuggetIndex].m_type != WEAPON_NUGGET_META_IMPACT))
					throw SC_INVALID_DATA;
				x->xferCoord3D(&hit.m_metaImpactDirection);
			}
		}, [this] {
			for (WeaponDelayedDamageInfo& hit : m_weaponDDI)
				hit.m_metaImpactAmount = 0.0f;
		}},
		{ "delayed-nugget-damage", [this, loading](Xfer* x) {
			for (WeaponDelayedDamageInfo& hit : m_weaponDDI)
			{
				Bool hasDamage = hit.m_capturedDamage.has_value();
				x->xferBool(&hasDamage);
				if (!hasDamage)
				{
					if (loading)
						hit.m_capturedDamage.reset();
					continue;
				}
				if (loading)
				{
					if (hit.m_nuggetIndex < 0 || !hit.m_delayedWeapon->m_nuggets[hit.m_nuggetIndex].dealsDamage())
						throw SC_INVALID_DATA;
					hit.m_capturedDamage.emplace();
				}
				auto& damage = *hit.m_capturedDamage;
				x->xferReal(&damage.scalar);
				x->xferReal(&damage.amount);
				x->xferUnsignedInt(&damage.sourcePlayerMask);
				x->xferBool(&damage.forceKill);
				x->xferBool(&damage.enemiesOnly);
			}
		}, [this] {
			for (WeaponDelayedDamageInfo& hit : m_weaponDDI)
				hit.m_capturedDamage.reset();
		}}
	});
}

//-------------------------------------------------------------------------------------------------
void WeaponStore::postProcessLoad()
{
	if (!TheThingFactory)
	{
		DEBUG_CRASH(("you must call this after TheThingFactory is inited"));
		return;
	}

	for (size_t i = 0; i < m_weaponTemplateVector.size(); i++)
	{
		WeaponTemplate* wt = m_weaponTemplateVector[i];
		if (wt)
			wt->postProcessLoad();
	}

}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponStore::parseWeaponTemplateDefinition(INI* ini)
{
	AsciiString name;

	// read the weapon name
	const char* c = ini->getNextToken();
	name.set(c);

	// find existing item if present
	WeaponTemplate *weapon = TheWeaponStore->findWeaponTemplatePrivate( TheNameKeyGenerator->nameToKey( name ) );
	if (weapon)
	{
		if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES)
			weapon = TheWeaponStore->newOverride(weapon);
		else
		{
			DEBUG_CRASH(("Weapon '%s' already exists, but OVERRIDE not specified", c));
			return;
		}

	}
	else
	{
		weapon = TheWeaponStore->newWeaponTemplate(name);
		if (weapon && ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES)
			weapon->markAsMapOverride();
	}

	{
		MultiIniFieldParse fields;
		fields.add(weapon->getFieldParse());
		fields.add(WeaponTemplate::TheRotwkWeaponFieldParseTable);
		ini->initFromINIMulti(weapon, fields);
	}

	{
		const Bool antiStructure = weapon->m_antiStructure < 0
			? (weapon->m_antiMask & WEAPON_ANTI_GROUND) != 0 : weapon->m_antiStructure;
		weapon->m_antiMask &= ~WEAPON_ANTI_STRUCTURE;
		if (antiStructure)
			weapon->m_antiMask |= WEAPON_ANTI_STRUCTURE;
	}

	if (weapon->m_projectileName.isNone())
		weapon->m_projectileName.clear();

#if defined(RTS_DEBUG)
	if (!weapon->getFireSound().getEventName().isEmpty() && weapon->getFireSound().getEventName().compareNoCase("NoSound") != 0)
	{
		DEBUG_ASSERTCRASH(TheAudio->isValidAudioEvent(&weapon->getFireSound()), ("Invalid FireSound %s in Weapon '%s'.", weapon->getFireSound().getEventName().str(), weapon->getName().str()));
	}
#endif

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
Weapon::Weapon(const WeaponTemplate* tmpl, WeaponSlotType wslot)
{
	// Weapons start empty; you must reload before use.
	// (however, there is no delay for reloading the first time.)
	m_template = tmpl;
	m_wslot = wslot;
	m_status = OUT_OF_AMMO;
	m_ammoInClip = 0;
	m_whenWeCanFireAgain = 0;
	m_whenPreAttackFinished = 0;
	m_whenLastReloadStarted = 0;
	m_projectileStreamID = INVALID_ID;
	m_leechWeaponRangeActive = false;
	m_pitchLimited = (m_template->getMinTargetPitch() > -PI || m_template->getMaxTargetPitch() < PI);
	m_maxShotCount = NO_MAX_SHOTS_LIMIT;
	m_curBarrel = 0;
	m_numShotsForCurBarrel = 	m_template->getShotsPerBarrel();
	m_lastFireFrame = 0;
	m_suspendFXFrame = TheGameLogic->getFrame() + m_template->getSuspendFXDelay();
}

//-------------------------------------------------------------------------------------------------
Weapon::Weapon(const Weapon& that)
{
	// Weapons lose all ammo when copied.
	this->m_template = that.m_template;
	this->m_wslot = that.m_wslot;
	this->m_status = OUT_OF_AMMO;
	this->m_ammoInClip = 0;
	this->m_whenPreAttackFinished = 0;
	this->m_whenLastReloadStarted = 0;
	this->m_whenWeCanFireAgain = 0;
	this->m_projectileStreamID = INVALID_ID;
	this->m_leechWeaponRangeActive = false;
	this->m_pitchLimited = (m_template->getMinTargetPitch() > -PI || m_template->getMaxTargetPitch() < PI);
	this->m_maxShotCount = NO_MAX_SHOTS_LIMIT;
	this->m_curBarrel = 0;
	this->m_numShotsForCurBarrel = m_template->getShotsPerBarrel();
	this->m_lastFireFrame = 0;
	this->m_hasLastFirePosition = FALSE;
	this->m_lastFireSourcePos.zero();
	this->m_lastFireTargetPos.zero();
	this->clearPreFireAimPosition();
	this->m_suspendFXFrame = that.getSuspendFXFrame();
}

//-------------------------------------------------------------------------------------------------
Weapon& Weapon::operator=(const Weapon& that)
{
	if (this != &that)
	{
		// Weapons lose all ammo when copied.
		this->m_template = that.m_template;
		this->m_wslot = that.m_wslot;
		this->m_status = OUT_OF_AMMO;
		this->m_ammoInClip = 0;
		this->m_whenPreAttackFinished = 0;
		this->m_tracedWindUpFrame = 0;
		this->m_whenFollowThroughFinished = 0;
		this->m_whenLastReloadStarted = 0;
		this->m_whenWeCanFireAgain = 0;
		this->m_leechWeaponRangeActive = false;
		this->m_pitchLimited = (m_template->getMinTargetPitch() > -PI || m_template->getMaxTargetPitch() < PI);
		this->m_maxShotCount = NO_MAX_SHOTS_LIMIT;
		this->m_curBarrel = 0;
		this->m_lastFireFrame = 0;
		m_lastFireOrigin = WeaponCadenceRules::FireOrigin::Triggered;
		this->m_lastShotTarget = INVALID_ID;
		this->m_setChangeFrame = 0;
		this->m_hasLastFirePosition = FALSE;
		this->m_lastFireSourcePos.zero();
		this->m_lastFireTargetPos.zero();
		this->clearPreFireAimPosition();
		this->m_suspendFXFrame = that.getSuspendFXFrame();
		this->m_numShotsForCurBarrel = m_template->getShotsPerBarrel();
		this->m_projectileStreamID = INVALID_ID;
		this->m_linearTargetIndex = 0;
	}
	return *this;
}

//-------------------------------------------------------------------------------------------------
Weapon::~Weapon()
{
}

void Weapon::retire()
{
	if (m_firingScopes)
		m_retired = TRUE;
	else
		deleteInstance(this);
}

WeaponFiringScope::WeaponFiringScope(const Object* source, Weapon* weapon) :
	m_source(source),
	m_weapon(weapon),
	m_inWeaponSet(source && source->getWeaponInWeaponSlot(weapon->getWeaponSlot()) == weapon)
{
	++m_weapon->m_firingScopes;
}

WeaponFiringScope::~WeaponFiringScope()
{
	if (--m_weapon->m_firingScopes == 0 && m_weapon->m_retired)
		deleteInstance(m_weapon);
}

Weapon* WeaponFiringScope::current() const
{
	if (!m_inWeaponSet || !m_weapon->m_retired)
		return m_weapon;
	Weapon* replacement = m_source->getWeaponInWeaponSlot(m_weapon->getWeaponSlot());
	return replacement ? replacement : m_weapon;
}

//-------------------------------------------------------------------------------------------------
void Weapon::computeBonus(const Object *source, WeaponBonusConditionFlags extraBonusFlags, WeaponBonus& bonus) const
{
	bonus.clear();
	WeaponBonusConditionFlags flags = source->getWeaponBonusCondition();
	//CRCDEBUG_LOG(("Weapon::computeBonus() - flags are %X for %s", flags, DescribeObject(source).str()));
	flags |= extraBonusFlags;

	const Object* container = source->getContainedBy();
	const ContainModuleInterface* containerModule = container ? container->getContain() : nullptr;
	if (containerModule && containerModule->isWeaponBonusPassedToPassengers())
		flags |= containerModule->getWeaponBonusPassedToPassengers();

	if (TheGlobalData->m_weaponBonusSet)
		TheGlobalData->m_weaponBonusSet->appendBonuses(flags, bonus);
	const WeaponBonusSet* extra = m_template->getExtraBonus();
	if (extra)
		extra->appendBonuses(flags, bonus);

	if (m_template->m_passengerProportionalAttack)
	{
		const ContainModuleInterface* contain = source->getContain();
		const ContainedItemsList* passengers = contain ? contain->getContainedItemsList() : nullptr;
		const Int count = passengers ? std::count_if(passengers->begin(), passengers->end(), [&](const Object* passenger)
		{
			return !passenger->isEffectivelyDead() && m_template->m_projectileFilterInContainer.matchesObject(source, passenger);
		}) : 0;
		const Int cap = m_template->m_maxAttackPassengers > 0 ? m_template->m_maxAttackPassengers : contain ? contain->getContainMax() : 0;
		const Real fraction = cap > 0 ? static_cast<Real>(std::min(count, cap)) / cap : static_cast<Real>(count > 0);
		bonus.setField(WeaponBonus::DAMAGE, bonus.getField(WeaponBonus::DAMAGE) * fraction);
	}

	const Bool hasNuggets = m_template->hasNuggets();
	const Bool useInnate = m_template->usesInnateAttributes();
	const AttributeModifierRules::Totals* modifiers = AttributeModifiers::totalsOf(source);
	if (modifiers)
	{
		if (!hasNuggets)
			bonus.setField(WeaponBonus::DAMAGE, bonus.getField(WeaponBonus::DAMAGE) * modifiers->damageDealtFactor(useInnate));
		bonus.setField(WeaponBonus::RATE_OF_FIRE, bonus.getField(WeaponBonus::RATE_OF_FIRE) * modifiers->value[AttributeModifierRules::RATE_OF_FIRE]);
	}
	if (hasNuggets)
	{
		const Object* attacker = WeaponTemplate::getNuggetAttacker(source);
		const AttributeModifierRules::Totals* damageModifiers = attacker == source ? modifiers : AttributeModifiers::totalsOf(attacker);
		if (damageModifiers)
		{
			bonus.setNuggetDamageModifiers(damageModifiers->value[AttributeModifierRules::DAMAGE_ADD],
				damageModifiers->damageDealtFactor(useInnate), damageModifiers->value[AttributeModifierRules::SPELL_DAMAGE]);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void Weapon::activate(const Object* source)
{
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	reloadWithBonus(source, bonus, m_template->instantLoadClipOnActivate(), FALSE);
}

Bool Weapon::remembersShotOf(const Weapon& replaced, const Object& source, Bool sharedAfter) const
{
	return WeaponCadenceRules::remembersShot({replaced.m_template == m_template, replaced.m_lastFireFrame,
		rankBow(source).reloadsEveryClip(), m_template->instantLoadClipOnActivate() != FALSE,
		source.isReloadTimeShared() != FALSE, sharedAfter != FALSE});
}

void Weapon::rememberShotOf(const Weapon& replaced)
{
	m_lastFireFrame = replaced.m_lastFireFrame;
	m_lastFireOrigin = replaced.m_lastFireOrigin;
	m_lastShotTarget = replaced.m_lastShotTarget;
	m_hasLastFirePosition = replaced.m_hasLastFirePosition;
	m_lastFireSourcePos = replaced.m_lastFireSourcePos;
	m_lastFireTargetPos = replaced.m_lastFireTargetPos;
	m_setChangeFrame = TheGameLogic->getFrame();
}

void Weapon::loadAmmoNow(const Object *sourceObj)
{
	WeaponBonus bonus;
	computeBonus(sourceObj, 0, bonus);
	reloadWithBonus(sourceObj, bonus, true);
}

//-------------------------------------------------------------------------------------------------
void Weapon::reloadAmmo(const Object *sourceObj, Bool restart)
{

	WeaponBonus bonus;
	computeBonus(sourceObj, 0, bonus);
	reloadWithBonus(sourceObj, bonus, false, TRUE, restart);
}

//-------------------------------------------------------------------------------------------------
Int Weapon::getClipReloadTime(const Object *source) const
{
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	const Bool applyCadence = m_lastFireFrame != 0 && m_template->usesFixedPerPositionReloadCadence(source);
	return m_template->getClipReloadTime(bonus, FALSE, applyCadence, usesInitialReloadLength());
}

//-------------------------------------------------------------------------------------------------
void Weapon::setClipPercentFull(Real percent, Bool allowReduction)
{
	if (m_template->getClipSize() == 0)
		return;

	Int ammo = REAL_TO_INT_FLOOR(m_template->getClipSize() * percent);
	if (ammo > m_ammoInClip || (allowReduction && ammo < m_ammoInClip))
	{
		m_ammoInClip = ammo;
		m_status = m_ammoInClip ? OUT_OF_AMMO : READY_TO_FIRE;
		//CRCDEBUG_LOG(("Weapon::setClipPercentFull() just set m_status to %d (ammo in clip is %d)", m_status, m_ammoInClip));
		m_whenLastReloadStarted = TheGameLogic->getFrame();
		m_whenWeCanFireAgain = m_whenLastReloadStarted;
		//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::setClipPercentFull", m_whenWeCanFireAgain));
		rebuildScatterTargets();
	}
}

//-------------------------------------------------------------------------------------------------
void Weapon::rebuildScatterTargets()
{
	m_scatterTargetsUnused.clear();
	Int scatterTargetsCount = m_template->getScatterTargetsVector().size();
	if (scatterTargetsCount)
	{
		// When I reload, I need to rebuild the list of ScatterTargets to shoot at.
		for (Int targetIndex = 0; targetIndex < scatterTargetsCount; targetIndex++)
			m_scatterTargetsUnused.push_back( targetIndex );
	}
}

//-------------------------------------------------------------------------------------------------
void Weapon::reloadWithBonus(const Object *sourceObj, const WeaponBonus& bonus, Bool loadInstantly, Bool shareReload, Bool restart)
{
	if (!restart && m_template->getClipSize() > 0 &&
			m_ammoInClip == m_template->getClipSize() &&
			!sourceObj->isReloadTimeShared())
		return;	// don't restart our reload delay.

	m_ammoInClip = m_template->getClipSize();
	if (m_ammoInClip <= 0)
		m_ammoInClip = 0x7fffffff;	// 0 == unlimited (or effectively so)

	m_status = RELOADING_CLIP;
	const Bool applyCadence = m_lastFireFrame != 0 && m_template->usesFixedPerPositionReloadCadence(sourceObj);
	Real reloadTime = loadInstantly ? 0 : m_template->getClipReloadTime(bonus, TRUE, applyCadence, usesInitialReloadLength());
	if (!loadInstantly && usesMemberReloadTimer(sourceObj))
		reloadTime = WeaponCadenceRules::memberClipReloadFrames(static_cast<unsigned>(reloadTime));
	m_whenLastReloadStarted = TheGameLogic->getFrame();
	m_whenWeCanFireAgain = m_whenLastReloadStarted + reloadTime;
	if (!loadInstantly && RetailTestCommands::tracesCombat())
		std::fprintf(stderr, "TEST cooldown frame=%u weapon=%s source=%u phase=reload frames=%u\n",
			m_whenLastReloadStarted, getName().str(), static_cast<UnsignedInt>(sourceObj->getID()),
			m_whenWeCanFireAgain - m_whenLastReloadStarted);
	//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::reloadWithBonus 1", m_whenWeCanFireAgain));

			// if we are sharing reload times
			// go through other weapons in weapon set
			// set their m_whenWeCanFireAgain to this guy's delay
			// set their m_status to this guy's status
	if (shareReload && sourceObj->isReloadTimeShared())
	{
		for (Int wt = 0; wt<WEAPONSLOT_COUNT; wt++)
		{
			Weapon *weapon = sourceObj->getWeaponInWeaponSlot((WeaponSlotType)wt);
			if (weapon)
			{
				weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
				//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::reloadWithBonus 2", m_whenWeCanFireAgain));
				weapon->setStatus(RELOADING_CLIP);
			}
		}
	}

	rebuildScatterTargets();
}

//-------------------------------------------------------------------------------------------------
static void clipToTerrainExtent(Coord3D& approachTargetPos)
{
	Region3D bounds;
	TheTerrainLogic->getExtent(&bounds);
	if (approachTargetPos.x < bounds.lo.x+PATHFIND_CELL_SIZE_F) {
		approachTargetPos.x = bounds.lo.x+PATHFIND_CELL_SIZE_F;
	}
	if (approachTargetPos.y < bounds.lo.y+PATHFIND_CELL_SIZE_F) {
		approachTargetPos.y = bounds.lo.y+PATHFIND_CELL_SIZE_F;
	}
	if (approachTargetPos.x > bounds.hi.x-PATHFIND_CELL_SIZE_F) {
		approachTargetPos.x = bounds.hi.x-PATHFIND_CELL_SIZE_F;
	}
	if (approachTargetPos.y > bounds.hi.y-PATHFIND_CELL_SIZE_F) {
		approachTargetPos.y = bounds.hi.y-PATHFIND_CELL_SIZE_F;
	}
}

//-------------------------------------------------------------------------------------------------
static Bool usesSwoopCooldown(const WeaponTemplate& weapon, const Object* source)
{
	return weapon.canSwoop() && source && source->findUpdateModule(NAMEKEY("GiantBirdAIUpdate"));
}

void Weapon::onWeaponBonusChange(const Object *source)
{
	// We are concerned with our reload times being off if our ROF just changed.

	WeaponBonus bonus;
	computeBonus(source, 0, bonus); // The middle arg is for projectiles to inherit damage bonus from launcher

	Int newDelay;
	UnsignedInt start = TheGameLogic->getFrame();
	Bool needUpdate = FALSE;

	if( getStatus() == RELOADING_CLIP )
	{
		const Bool applyCadence = m_lastFireFrame != 0 && m_template->usesFixedPerPositionReloadCadence(source);
		newDelay = m_template->getClipReloadTime(bonus, TRUE, applyCadence, usesInitialReloadLength());
		if (usesMemberReloadTimer(source))
			newDelay = WeaponCadenceRules::memberClipReloadFrames(newDelay);
		needUpdate = TRUE;
	}
	else if( getStatus() == BETWEEN_FIRING_SHOTS )
	{
		if (usesSwoopCooldown(*m_template, source))
			return;
		newDelay = repeatDelay(source, bonus);
		if (usesSiegeRepeat(source))
			start = m_lastFireFrame;
		needUpdate = TRUE;
	}

	if( needUpdate )
	{
		m_whenLastReloadStarted = start;
		m_whenWeCanFireAgain = m_whenLastReloadStarted + newDelay;

		if (source->isReloadTimeShared())
		{
			for (Int wt = 0; wt<WEAPONSLOT_COUNT; wt++)
			{
				Weapon *weapon = source->getWeaponInWeaponSlot((WeaponSlotType)wt);
				if (weapon)
				{
					weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
					weapon->setStatus(RELOADING_CLIP);
				}
			}
		}
	}
}

static Real minimumRangeRadius(const Object* target)
{
	if (target->isKindOf(KINDOF_STRUCTURE))
	{
		BuildingReachRules::PartSpec parts[16];
		const UnsignedInt count = GeometryUpgrade::collectStructureReachParts(*target, parts, 16u);
		if (count)
		{
			const Coord3D& pos = *target->getPosition();
			return BuildingReachRules::compoundBoundingCircleRadius2D(pos.x, pos.y, parts, count, {&WWMath::SqrtfOrigin});
		}
	}
	return target->getGeometryInfo().getBoundingCircleRadius();
}

static Real minimumRangeDistanceSqr(const Object* source, const Coord3D* from, const Object* target, Real minimum, Real fallback)
{
	if (minimum <= 0.0f || !source || !target)
		return fallback;
	const Bool siege = source->isKindOf(KINDOF_SIEGEENGINE);
	if (!siege && !target->isKindOf(KINDOF_STRUCTURE))
		return fallback;
	const Real dx = from->x - target->getPosition()->x;
	const Real dy = from->y - target->getPosition()->y;
	const GeometryInfo& geometry = source->getGeometryInfo();
	const Real radius = BuildingReachRules::minimumRangeSourceRadius(siege, geometry.getMajorRadius(), geometry.getBoundingCircleRadius());
	return BuildingReachRules::circleGapSquared2D(dx, dy, radius,
		minimumRangeRadius(target), {&WWMath::SqrtfOrigin});
}

static std::optional<BuildingReachRules::SiegeBox> siegeBoxOf(const Object* source, const Object* target, Real minimum)
{
	if (minimum <= 0.0f || !source || !target || !source->isKindOf(KINDOF_SIEGEENGINE) || source->isKindOf(KINDOF_IMMOBILE))
		return std::nullopt;
	const GeometryInfo& geometry = source->getGeometryInfo();
	const auto& data = source->getTemplate()->getRotWKObjectData();
	if (geometry.getGeomType() != GEOMETRY_BOX || !data.additionalGeometries.empty())
		return std::nullopt;
	return BuildingReachRules::SiegeBox{geometry.getMajorRadius(), geometry.getMinorRadius(), data.primaryGeometry.offset.x};
}

static Real siegeGapAt(const Object* source, const BuildingReachRules::SiegeBox& box, const Coord3D* from, const Object* target)
{
	const Coord3D& to = *target->getPosition();
	const Real facing = source->getOrientation();
	return BuildingReachRules::siegeBoxGap(to.x - from->x, to.y - from->y, WWMath::CosTrig(facing), WWMath::SinTrig(facing),
		box, minimumRangeRadius(target), {&WWMath::SqrtfOrigin});
}

Real Weapon::standingMinimumDistanceSqr(const Object& source, const Object& target, Real fallback) const
{
	const Real minimum = m_template->getMinimumAttackRange();
	if (const auto box = siegeBoxOf(&source, &target, minimum))
	{
		BuildingReachRules::StandingSiege stand;
		stand.againstOwnTarget = source.getAI() && source.getAI()->getGoalObject() == &target;
		stand.againstWall = target.isKindOf(KINDOF_STRUCTURE) && isWallPiece(target);
		stand.reloadsAfterShot = m_lastFireFrame != 0 && TheGameLogic->getFrame() < getPossibleNextShotFrame();
		if (stand.isMeasuredByTurnedBox())
			return sqr(std::max(siegeGapAt(&source, *box, source.getPosition(), &target), 0.0f));
	}
	return minimumRangeDistanceSqr(&source, source.getPosition(), &target, minimum, fallback);
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::computeApproachTarget(const Object *source, const Object *target, const Coord3D *pos, Real angleOffset, Coord3D& approachTargetPos) const
{
	// compute unit direction vector from us to our victim
	const Coord3D *targetPos;
	Coord3D dir;
	if (target)
	{
		targetPos = target->getPosition();
		ThePartitionManager->getVectorTo( source, target, ATTACK_RANGE_CALC_TYPE, dir );
		dir.x = -dir.x;
		dir.y = -dir.y;
		dir.z = -dir.z;
	}
	else if (pos)
	{
		targetPos = pos;
		ThePartitionManager->getVectorTo( source, pos, ATTACK_RANGE_CALC_TYPE, dir );
		// Flip the vector to get from source to pos.
		dir.x = -dir.x;
		dir.y = -dir.y;
		dir.z = -dir.z;
	}
	else
	{
		DEBUG_CRASH(("error"));
		approachTargetPos.zero();
		return false;
	}

	Real dist = dir.length();
	Real minAttackRange = m_template->getMinimumAttackRange();
	if (minAttackRange > PATHFIND_CELL_SIZE_F && minimumRangeDistanceSqr(source, source->getPosition(), target, minAttackRange, sqr(dist)) < sqr(minAttackRange))
	{
		// We aret too close, so move away from the target.
		DEBUG_ASSERTCRASH((minAttackRange<0.9f*getAttackRange(source, targetPos)), ("Min attack range is too near attack range."));
		// Recompute dir, cause if the bounding spheres touch, it will be 0.
		Coord3D srcPos = *source->getPosition();
		dir.x = srcPos.x-targetPos->x;
		dir.y = srcPos.y-targetPos->y;
#ifdef ATTACK_RANGE_IS_2D
		dir.z = 0.0f;
#else
		dir.z = srcPos.z-targetPos->z;
#endif
		dir.normalize();

		// if we're airborne and too close, just head for the opposite side.
		if (source->isAboveTerrain())
		{
			// Don't do a 180 degree turn.
			Real angle = WWMath::Atan2Origin(-dir.y, -dir.x);
			Real relAngle = source->getOrientation()- angle;
			if (relAngle>2*PI) relAngle -= 2*PI;
			if (relAngle<-2*PI) relAngle += 2*PI;
			if (fabs(relAngle)<PI/2) {
				dir.x = -dir.x;
				dir.y = -dir.y;
				dir.z = -dir.z;
			}
		}

		if (angleOffset != 0.0f)
		{
			Real angle = WWMath::Atan2Origin(dir.y, dir.x);
			dir.x = (Real)Cos(angle + angleOffset);
			dir.y = (Real)Sin(angle + angleOffset);
		}

		// select a spot along the line between us, halfway between the min & max range.
		Real attackRange = (getAttackRange(source, targetPos) + minAttackRange)/2.0f;
#ifdef ATTACK_RANGE_IS_2D
		if (target)
			attackRange += minimumRangeRadius(target);
		attackRange += source->getGeometryInfo().getBoundingCircleRadius();
#else
		if (target)
			attackRange += target->getGeometryInfo().getBoundingSphereRadius();
		attackRange += source->getGeometryInfo().getBoundingSphereRadius();
#endif
		approachTargetPos.x = attackRange * dir.x + targetPos->x;
		approachTargetPos.y = attackRange * dir.y + targetPos->y;
		approachTargetPos.z = attackRange * dir.z + targetPos->z;
		///@todo - make sure we can get to the approach position.
		clipToTerrainExtent(approachTargetPos);
		return false;
	}

	const Real FUDGE = 0.001f;
	if (dist < FUDGE)
	{
		// we're close enough!
		approachTargetPos = *source->getPosition();
		return true;
	}
	else
	{
		if (BuildingReachRules::usesCenterApproach(isContactWeapon(), m_template->isMeleeWeapon(),
			target && target->isKindOf(KINDOF_STRUCTURE)))
		{
			approachTargetPos = *targetPos;
			return false;
		}

		dir.x /= dist;
		dir.y /= dist;
		dir.z /= dist;

		if (angleOffset != 0.0f)
		{
			Real angle = WWMath::Atan2Origin(dir.y, dir.x);
			dir.x = (Real)Cos(angle + angleOffset);
			dir.y = (Real)Sin(angle + angleOffset);
		}

		// select a spot along the line between us, in range of our weapon
		const Real ATTACK_RANGE_APPROACH_FUDGE = 0.9f;
		Real attackRange = BuildingReachRules::approachAttackRange(
			getAttackRange(source, targetPos),
			m_template->isMeleeWeapon() != FALSE,
			source && source->isKindOf(KINDOF_INFANTRY),
			target && target->isKindOf(KINDOF_STRUCTURE),
			source && HordeContain::isHordeMember(source)) * ATTACK_RANGE_APPROACH_FUDGE;
		approachTargetPos.x = attackRange * dir.x + targetPos->x;
		approachTargetPos.y = attackRange * dir.y + targetPos->y;
		approachTargetPos.z = attackRange * dir.z + targetPos->z;

		if (source->getAI() && source->getAI()->isAircraftThatAdjustsDestination()) {
			// Adjust the target so that we are not stacked atop another aircraft.
			TheAI->pathfinder()->adjustTargetDestination(source, target, pos, this, &approachTargetPos);
		}

		return false;
	}
}

//-------------------------------------------------------------------------------------------------
//Special case attack range calculate that fakes moving the object (to a garrisoned point) without
//actually moving the object. This is used to help determine if a garrisoned unit not yet
//positioned can attack someone.
//-------------------------------------------------------------------------------------------------
Bool Weapon::isSourceObjectWithGoalPositionWithinAttackRange( const Object *source, const Coord3D *goalPos, const Object *target, const Coord3D *targetPos ) const
{

	Real distSqr;
	if( target )
		distSqr = m_template->shotDistanceSqrToBuilding(source, *goalPos, target).value_or(
			ThePartitionManager->getGoalDistanceSquared( source, goalPos, target, ATTACK_RANGE_CALC_TYPE ));
	else if( targetPos )
		distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, targetPos, ATTACK_RANGE_CALC_TYPE );
	else
		return false;

	Real attackRangeSqr = sqr(getAttackRange(source, target ? target->getPosition() : targetPos, goalPos));
	Real minAttackRangeSqr = sqr(m_template->getMinimumAttackRange());
	const Real minDistanceSqr = minimumRangeDistanceSqr(source, goalPos, target, m_template->getMinimumAttackRange(), distSqr);
#ifdef RATIONALIZE_ATTACK_RANGE
	if (minDistanceSqr < minAttackRangeSqr)
#else
	if (minDistanceSqr < minAttackRangeSqr-0.5f)
#endif
	{
		return false;
	}
	return (distSqr <= attackRangeSqr);
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isWithinAttackRange(const Object *source, const Coord3D* pos) const
{
	Real distSqr = ThePartitionManager->getDistanceSquared( source, pos, ATTACK_RANGE_CALC_TYPE );
	Real attackRangeSqr = sqr(getAttackRange(source, pos));
	Real minAttackRangeSqr = sqr(m_template->getMinimumAttackRange());
#ifdef RATIONALIZE_ATTACK_RANGE
	if (distSqr < minAttackRangeSqr)
#else
	if (distSqr < minAttackRangeSqr-0.5f)
#endif
	{
		return false;
	}
	return (distSqr <= attackRangeSqr);
}

//-------------------------------------------------------------------------------------------------
static Bool meleeCannotReachWallLayer(const WeaponTemplate* weapon, const Object* source,
	const Object* target, PathfindLayerEnum attackLayer)
{
	return weapon->isMeleeWeapon() && target && attackLayer == LAYER_GROUND &&
		target->getLayer() == LAYER_WALL && !target->isKindOf(KINDOF_WALL_UPGRADE) &&
		!source->isKindOf(KINDOF_HORDE) && !source->testStatus(OBJECT_STATUS_HORDE_MEMBER);
}

static Bool hasDirectMonsterReach(const Object* source, const Object* target, const Weapon& weapon)
{
	if (source->isKindOf(KINDOF_MONSTER) && source->getAI())
	{
		const Locomotor* current = source->getAI()->getCurLocomotor();
		if (current && current->hasRearMonsterReach(source, target))
			return TRUE;
	}
	if (!source->isKindOf(KINDOF_MONSTER) || !source->canCrushOrSquish(const_cast<Object*>(target)) ||
		source->getContainedBy() || source->isAirborneTarget() || source->getLayer() != LAYER_GROUND ||
		target->getLayer() != LAYER_GROUND || !target->isMobile() || target->isAirborneTarget() ||
		target->isKindOf(KINDOF_STRUCTURE) || target->isKindOf(KINDOF_HORDE) ||
		target->getContainedBy() || target->testStatus(OBJECT_STATUS_HORDE_MEMBER))
		return FALSE;
	const AIUpdateInterface* ai = source->getAI();
	if (!ai || ai->getCurLocomotorSetType() != LOCOMOTORSET_NORMAL ||
		(ai->getCurrentStateID() != AI_ATTACK_OBJECT && ai->getCurrentStateID() != AI_FORCE_ATTACK_OBJECT) ||
		ai->getGoalObject() != target)
		return FALSE;
	const Locomotor* loco = ai->getCurLocomotor();
	if (!loco || loco->getAppearance() != LOCO_WHEELS_FOUR || loco->canMoveBackwards())
		return FALSE;
	Pathfinder* pathfinder = TheAI->pathfinder();
	if (!source->getPhysics() || !pathfinder->isWithinCellReach(source, target, weapon.getAttackRange(source)))
		return FALSE;
	const Coord3D& velocity = *source->getPhysics()->getVelocity();
	const Coord3D delta = *target->getPosition() - *source->getPosition();
	const Real bearing = WWMath::Atan2Origin(delta.y, delta.x);
	const Real travelError = velocity.x == 0.0f && velocity.y == 0.0f ? 0.0f :
		stdAngleDiff(bearing, WWMath::Atan2Origin(velocity.y, velocity.x));
	return MeleeApproachRules::isDirectApproach(stdAngleDiff(bearing, source->getOrientation()), travelError, weapon.getAimDelta()) &&
		pathfinder->isLinePassable(source, loco->getLegalSurfaces(), source->getLayer(),
			*source->getPosition(), *target->getPosition(), FALSE, TRUE);
}

static MeleeApproachRules::Gait gaitOf(const Locomotor& loco)
{
	if (loco.getAppearance() == LOCO_LEGS_TWO)
		return MeleeApproachRules::Gait::TwoLegs;
	if (loco.getAppearance() == LOCO_WHEELS_FOUR && !loco.canMoveBackwards())
		return MeleeApproachRules::Gait::ForwardWheels;
	return MeleeApproachRules::Gait::Other;
}

static Bool isMountedHero(const Object* object)
{
	const AIUpdateInterface* ai = object->getAI();
	const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
	return MeleeApproachRules::isMountedHero({object->isKindOf(KINDOF_HERO) != FALSE,
		object->isKindOf(KINDOF_CAVALRY) != FALSE, object->isKindOf(KINDOF_INFANTRY) != FALSE,
		object->isKindOf(KINDOF_MONSTER) != FALSE, loco ? gaitOf(*loco) : MeleeApproachRules::Gait::Other});
}

static Real speedOf(const Object* object)
{
	return object->getPhysics() ? object->getPhysics()->getVelocityMagnitude() : 0.0f;
}

static MeleeApproachRules::CrushApproach crushApproachOf(const Object& source, const Object& target,
	const PhysicsBehavior& physics, const WeaponTemplate& weapon)
{
	MeleeApproachRules::CrushApproach approach;
	approach.useCrushAttack = source.getTemplate()->getRotWKObjectData().useCrushAttack != FALSE;
	approach.hordeOrMember = source.isKindOf(KINDOF_HORDE) || HordeContain::isHordeMember(&source);
	approach.canCrush = source.canCrushOrSquish(const_cast<Object*>(&target)) != FALSE;
	approach.victimIsStructure = target.isKindOf(KINDOF_STRUCTURE) != FALSE;
	approach.meleeWeapon = weapon.isMeleeWeapon() != FALSE;
	approach.hasCrushContact = physics.hasCrushContact(target.getID()) != FALSE;
	approach.reachesCrushSpeed = physics.hasCrushSpeed() != FALSE;
	return approach;
}

Bool Weapon::ridesVictimDown(const Object* source, const Object* target) const
{
	const PhysicsBehavior* physics = source && target ? source->getPhysics() : nullptr;
	return physics && MeleeApproachRules::ridesVictimDown(crushApproachOf(*source, *target, *physics, *m_template));
}

Bool Weapon::continuesCrushApproach(const Object* source, const Object* target) const
{
	const PhysicsBehavior* physics = source && target ? source->getPhysics() : nullptr;
	return physics && MeleeApproachRules::continuesCrushApproach(crushApproachOf(*source, *target, *physics, *m_template));
}

static Bool footprintsTouch(const CellReach::Footprint& attacker, const Object* target,
	CellReach::StructureCells cells = CellReach::StructureCells::Covered)
{
	Pathfinder* pathfinder = TheAI->pathfinder();
	if (target->isKindOf(KINDOF_STRUCTURE))
		return pathfinder->isCellFootprintAtStructure(attacker, target, 0, cells);
	return attacker.within(pathfinder->getCellFootprint(target), 0);
}

static CellReach::StructureCells structureContactCells(const Object& source)
{
	const AIUpdateInterface* ai = source.getAI();
	const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
	const Bool wheeledRam = loco && source.isKindOf(KINDOF_SIEGEENGINE) && !source.isKindOf(KINDOF_MONSTER) &&
		gaitOf(*loco) == MeleeApproachRules::Gait::ForwardWheels;
	return wheeledRam ? CellReach::StructureCells::CoveredAlongside : CellReach::StructureCells::Covered;
}

static Bool ridesToTrample(const Object* source, const Object* target)
{
	const PhysicsBehavior* physics = source->getPhysics();
	return physics && physics->hasCrushSpeed() && source->canCrushOrSquish(const_cast<Object*>(target));
}

static Bool singlesOnGround(const Object& source, const Object& target)
{
	return !source.isKindOf(KINDOF_HORDE) && !HordeContain::isHordeMember(&source) &&
		!HordeContain::getAnchor(const_cast<Object*>(&source)) &&
		!source.getContainedBy() && !source.isAirborneTarget() && source.getLayer() == LAYER_GROUND &&
		!target.getContainedBy() && !target.isAirborneTarget() && target.getLayer() == LAYER_GROUND;
}

static Bool isMobileSingleCell(const Object& target)
{
	return !target.isKindOf(KINDOF_HORDE) && target.isMobile() &&
		TheAI->pathfinder()->getCellFootprint(&target).isSingleCell();
}

Bool Weapon::isWideContactWalker(const Object& source, const Object& target) const
{
	const AIUpdateInterface* ai = source.getAI();
	const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
	if (!loco || !m_template->isMeleeWeapon() || m_template->hasHeightRangeBonus() ||
		source.getCurrentWeapon() != this || !singlesOnGround(source, target))
		return FALSE;
	MeleeApproachRules::WideWalker walker{};
	walker.monster = source.isKindOf(KINDOF_MONSTER);
	walker.siegeEngine = source.isKindOf(KINDOF_SIEGEENGINE);
	walker.gait = gaitOf(*loco);
	walker.uncappedRadius = CellReach::uncappedFootprintRadius(source.getGeometryInfo().getBoundingCircleRadius(),
		PATHFIND_CELL_SIZE_F, &WWMath::Floor);
	walker.singleCellVictim = !target.isKindOf(KINDOF_STRUCTURE) && isMobileSingleCell(target);
	walker.ridesVictimDown = ridesVictimDown(&source, &target);
	return MeleeApproachRules::walksWideToContact(walker);
}

Bool Weapon::isOnWideContactWalk(const Object* source, const Object* target) const
{
	const AIUpdateInterface* ai = source && target ? source->getAI() : nullptr;
	return ai && ai->getContactWalkVictim() == target->getID() && isWideContactWalker(*source, *target);
}

ObjectID Weapon::chooseContactWalkVictim(const Object& source, const Object& target) const
{
	const Bool wide = isWideContactWalker(source, target);
	const ObjectID victim = MeleeApproachRules::contactWalkVictim(wide != FALSE,
		wide && isWithinAttackRange(&source, &target), target.getID(), INVALID_ID);
	if (source.isKindOf(KINDOF_MONSTER) && RetailTestCommands::tracesCombat())
	{
		const AIUpdateInterface* ai = source.getAI();
		const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
		fprintf(stderr, "TEST monster-attack frame=%u source=%u(%s) victim=%u order=%d appearance=%d backs=%d wide=%d walks=%d speed=%.3f at=%.2f,%.2f victim-at=%.2f,%.2f\n",
			TheGameLogic->getFrame(), static_cast<unsigned>(source.getID()), source.getTemplate()->getName().str(),
			static_cast<unsigned>(target.getID()), ai ? static_cast<int>(ai->getLastCommandSource()) : -1,
			loco ? static_cast<int>(loco->getAppearance()) : -1, loco && loco->canMoveBackwards(), wide != FALSE,
			victim != INVALID_ID, speedOf(&source), source.getPosition()->x, source.getPosition()->y,
			target.getPosition()->x, target.getPosition()->y);
	}
	return victim;
}

Bool Weapon::finishesWideContactWalk(const Object& source, const Object& target) const
{
	return isOnWideContactWalk(&source, &target) && MeleeApproachRules::finishesWideWalk(
		source.canCrushOrSquish(const_cast<Object*>(&target)) != FALSE, speedOf(&target) == 0.0f, speedOf(&source) > 0.0f);
}

Bool Weapon::isSingleMeleeCellApproach(const Object* source, const Object* target) const
{
	if (!source || !target || !m_template->isMeleeWeapon() || m_template->hasHeightRangeBonus() ||
		source->getCurrentWeapon() != this)
		return FALSE;
	const Bool structure = target->isKindOf(KINDOF_STRUCTURE);
	const Bool mountedHero = isMountedHero(source);
	const Bool onFoot = (source->isKindOf(KINDOF_INFANTRY) || source->isKindOf(KINDOF_HERO)) &&
		!source->isKindOf(KINDOF_CAVALRY) && !mountedHero;
	if (!singlesOnGround(*source, *target))
		return FALSE;
	if (isOnWideContactWalk(source, target))
		return TRUE;
	const AIUpdateInterface* ai = source->getAI();
	const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
	if (!loco || loco->isChargeApproach() || loco->requestsMonsterContact() ||
		ridesToTrample(source, target))
		return FALSE;
	Pathfinder* pathfinder = TheAI->pathfinder();
	MeleeApproachRules::ContactWalker walker;
	walker.onFoot = onFoot;
	walker.mountedHero = mountedHero;
	walker.monster = source->isKindOf(KINDOF_MONSTER);
	walker.infantry = source->isKindOf(KINDOF_INFANTRY);
	walker.siegeEngine = source->isKindOf(KINDOF_SIEGEENGINE);
	walker.singleCell = pathfinder->getCellFootprint(source).isSingleCell();
	walker.withinCap = !CellReach::exceedsFootprintCap(source->getGeometryInfo().getBoundingCircleRadius(),
		PATHFIND_CELL_SIZE_F, &WWMath::Floor, CellReach::kUnitFootprintCap);
	walker.crushes = source->canCrushOrSquish(const_cast<Object*>(target));
	walker.gait = gaitOf(*loco);
	const MeleeApproachRules::ContactWalk walk = MeleeApproachRules::contactWalk(walker, structure);
	if (walk != MeleeApproachRules::ContactWalk::IfTargetFits)
		return walk == MeleeApproachRules::ContactWalk::Always;
	return structure || isMobileSingleCell(*target);
}

Bool Weapon::isMemberMeleeCellApproach(const Object* source, const Object* target) const
{
	if (!source || !target || !m_template->isMeleeWeapon() || m_template->hasHeightRangeBonus() ||
		source->getCurrentWeapon() != this || !HordeContain::isHordeMember(source))
		return FALSE;
	if (source->isKindOf(KINDOF_HORDE) || source->isAirborneTarget() || source->getLayer() != LAYER_GROUND ||
		target->isKindOf(KINDOF_STRUCTURE) || target->isKindOf(KINDOF_BRIDGE) || target->isKindOf(KINDOF_HORDE) ||
		target->isKindOf(KINDOF_IMMOBILE) || target->isAirborneTarget() || target->getLayer() != LAYER_GROUND ||
		(target->getContainedBy() && !HordeContain::isHordeMember(target)))
		return FALSE;
	const AIUpdateInterface* ai = source->getAI();
	const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
	return loco && !loco->isChargeApproach() && !loco->requestsMonsterContact();
}

Bool Weapon::isWithinStationaryMeleeRange(const Object* source, const Object* target) const
{
	if (isMemberMeleeCellApproach(source, target))
	{
		Pathfinder* pathfinder = TheAI->pathfinder();
		return CellReach::memberStationaryMeleeContact(pathfinder->getCellFootprint(source),
			pathfinder->getMemberVictimFootprint(target));
	}
	return isWithinAttackRange(source, target);
}

Bool Weapon::brakesIntoContact(const Object* source, const Object* target) const
{
	return source && isSingleMeleeCellApproach(source, target) &&
		!source->canCrushOrSquish(const_cast<Object*>(target));
}

MeleeApproachRules::HugeWalk Weapon::hugeWalkOf(const Object& source, const Object& victim)
{
	MeleeApproachRules::HugeWalk walk{};
	const AIUpdateInterface* ai = source.getAI();
	const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
	walk.hugeWalker = loco && loco->getAppearance() == LOCO_HUGE_TWO_LEGS;
	if (!walk.hugeWalker)
		return walk;
	walk.monster = source.isKindOf(KINDOF_MONSTER);
	walk.siegeEngine = source.isKindOf(KINDOF_SIEGEENGINE);
	walk.hero = source.isKindOf(KINDOF_HERO);
	walk.ordered = ai->getLastCommandSource() != CMD_FROM_AI;
	walk.standingSingleVictim = victim.isMobile() && !victim.isKindOf(KINDOF_STRUCTURE) &&
		!victim.isKindOf(KINDOF_HORDE) && !HordeContain::isHordeMember(&victim) && !victim.isAirborneTarget() &&
		source.getLayer() == LAYER_GROUND && victim.getLayer() == LAYER_GROUND &&
		(!victim.getPhysics() || victim.getPhysics()->getVelocityMagnitude() == 0.0f);
	return walk;
}

Bool Weapon::standsOnContactCell(const Object& source, const Object& victim)
{
	CellReach::Footprint probe = TheAI->pathfinder()->getCellFootprint(&source);
	probe.x = REAL_TO_INT_FLOOR(source.getPosition()->x / PATHFIND_CELL_SIZE_F + 0.5f);
	probe.y = REAL_TO_INT_FLOOR(source.getPosition()->y / PATHFIND_CELL_SIZE_F + 0.5f);
	return footprintsTouch(probe, &victim);
}

Bool Weapon::walksToContactCell(const Object* source, const Object* target) const
{
	return brakesIntoContact(source, target) || isOnWideContactWalk(source, target) ||
		(source && target && MeleeApproachRules::endsAtContactCell(hugeWalkOf(*source, *target)));
}

Bool Weapon::riderStepEndsInContact(const Object* source, const Object* target, Real stepLength) const
{
	if (!source || !target || target->isKindOf(KINDOF_STRUCTURE) ||
		!source->canCrushOrSquish(const_cast<Object*>(target)) || !isSingleMeleeCellApproach(source, target))
		return FALSE;
	const Coord3D& from = *source->getPosition();
	const Real dx = target->getPosition()->x - from.x;
	const Real dy = target->getPosition()->y - from.y;
	const Real length = WWMath::SqrtfOrigin(dx * dx + dy * dy);
	if (length <= 0.0f)
		return FALSE;
	CellReach::Footprint probe = TheAI->pathfinder()->getCellFootprint(source);
	probe.x = REAL_TO_INT_FLOOR((from.x + dx / length * stepLength) / PATHFIND_CELL_SIZE_F + 0.5f);
	probe.y = REAL_TO_INT_FLOOR((from.y + dy / length * stepLength) / PATHFIND_CELL_SIZE_F + 0.5f);
	return footprintsTouch(probe, target);
}

Bool Weapon::findContactGoal(const Object* source, const Object* target, Coord3D& goal) const
{
	CellReach::Footprint probe = TheAI->pathfinder()->getCellFootprint(source,
		isOnWideContactWalk(source, target) ? MeleeApproachRules::kWideWalkerRadius : CellReach::kUnitFootprintCap);
	const Coord3D& from = *source->getPosition();
	const Coord3D& to = *target->getPosition();
	const CellReach::ContactGoal contact = CellReach::firstContactCell(from.x, from.y, to.x, to.y,
		PATHFIND_CELL_SIZE_F, &WWMath::Floor, &WWMath::SqrtfOrigin, [&](Int x, Int y)
		{
			probe.x = x;
			probe.y = y;
			return footprintsTouch(probe, target, structureContactCells(*source));
		});
	if (!contact.found)
		return FALSE;
	goal.x = contact.x;
	goal.y = contact.y;
	return TRUE;
}

Bool Weapon::isWithinAttackRange(const Object *source, const Object *target, Bool memberStep) const
{
	if (isContactWeapon() && source && target)
	{
		const PathfindLayerEnum sourceLayer = source->getLayer();
		const PathfindLayerEnum targetLayer = target->getLayer();
		if (sourceLayer == LAYER_GROUND && targetLayer == LAYER_WALL)
			return FALSE;
		if (sourceLayer == LAYER_WALL && targetLayer == LAYER_GROUND)
		{
			const auto* portal = DynamicPortalBehaviour::find(target);
			return portal && portal->isWithinTopAttackRange(*source);
		}
	}

	if (isWithinRunningDownRange(*m_template, source, target) ||
		(GiantBirdAIUpdate::attacksInPasses(*m_template) && GiantBirdAIUpdate::isWithinSwoopRange(source, target)))
		return TRUE;

	Real distSqr;
	Real attackRangeSqr;

	if (m_template->hasHeightRangeBonus())
	{
		const auto reach = WeaponTemplate::getTargetReach(source, target);
		distSqr = reach.distanceSquared;
		if (!reach.targetsPosition)
			distSqr = m_template->shotDistanceSqrToBuilding(source, *source->getPosition(), target).value_or(distSqr);
		attackRangeSqr = sqr(getAttackRange(source, &reach.position));
	}
	else
	{
		attackRangeSqr = sqr(getAttackRange(source));
		if (!target->isKindOf(KINDOF_BRIDGE))
		{
			distSqr = ThePartitionManager->getDistanceSquared(source, target, ATTACK_RANGE_CALC_TYPE);
			distSqr = m_template->shotDistanceSqrToBuilding(source, *source->getPosition(), target).value_or(distSqr);
		}
		else
		{
			TBridgeAttackInfo info;
			TheTerrainLogic->getBridgeAttackPoints(target, &info);
			distSqr = ThePartitionManager->getDistanceSquared(source, &info.attackPoint1, ATTACK_RANGE_CALC_TYPE);
			if (distSqr > attackRangeSqr)
				distSqr = ThePartitionManager->getDistanceSquared(source, &info.attackPoint2, ATTACK_RANGE_CALC_TYPE);
		}
	}

	Real minAttackRangeSqr = sqr(m_template->getMinimumAttackRange());
	const Real minDistanceSqr = target->isKindOf(KINDOF_BRIDGE) ? distSqr :
		standingMinimumDistanceSqr(*source, *target, distSqr);
#ifdef RATIONALIZE_ATTACK_RANGE
	if (minDistanceSqr < minAttackRangeSqr)
#else
	if (minDistanceSqr < minAttackRangeSqr-0.5f)
#endif
	{
		// too close. can't attack.
		return false;
	}

	if (isOnWideContactWalk(source, target))
	{
		Pathfinder* pathfinder = TheAI->pathfinder();
		return CellReach::wideContact(pathfinder->getCellFootprint(source, MeleeApproachRules::kWideWalkerRadius),
			pathfinder->getCellFootprint(target), speedOf(source), CellReach::meleeCellReach(
				BuildingReachRules::kInfantryMeleeApproachRange, PATHFIND_CELL_SIZE_F, &WWMath::Ceil),
			distSqr <= attackRangeSqr);
	}

	if (isSingleMeleeCellApproach(source, target))
	{
		if (!target->isKindOf(KINDOF_STRUCTURE))
		{
			Pathfinder* pathfinder = TheAI->pathfinder();
			const CellReach::Footprint attacker = pathfinder->getCellFootprint(source);
			const CellReach::Footprint victim = pathfinder->getCellFootprint(target);
			if (!source->canCrushOrSquish(const_cast<Object*>(target)))
				return CellReach::meleeUnitContact(attacker, victim, speedOf(source), CellReach::meleeCellReach(
					BuildingReachRules::kInfantryMeleeApproachRange, PATHFIND_CELL_SIZE_F, &WWMath::Ceil));
			if (CellReach::slowRiderContact(attacker, victim))
				return TRUE;
		}
		else if (speedOf(source) > 0.0f)
			return footprintsTouch(TheAI->pathfinder()->getCellFootprint(source), target, structureContactCells(*source));
	}

	if (isMemberMeleeCellApproach(source, target))
	{
		Pathfinder* pathfinder = TheAI->pathfinder();
		const Bool contact = CellReach::memberMeleeContact(pathfinder->getCellFootprint(source), pathfinder->getMemberVictimFootprint(target),
			m_template->getUnmodifiedAttackRange(), PATHFIND_CELL_SIZE_F, &WWMath::Ceil);
		if (contact || memberStep || !CellReach::exceedsFootprintCap(target->getGeometryInfo().getBoundingCircleRadius(),
			PATHFIND_CELL_SIZE_F, &WWMath::Floor, CellReach::kUnitFootprintCap))
			return contact;
	}

	if (distSqr > attackRangeSqr && isContactWeapon() && m_template->isMeleeWeapon() &&
		!m_template->hasHeightRangeBonus() && source->getCurrentWeapon() == this)
	{
		const Bool member = HordeContain::isHordeMember(source);
		if (target->isKindOf(KINDOF_STRUCTURE) && CellReach::structureReachApplies(member, speedOf(source)) &&
			TheAI && TheAI->pathfinder() &&
			TheAI->pathfinder()->isWithinStructureCellReach(source, target, m_template->getUnmodifiedAttackRange(), !member))
			return true;
		return hasDirectMonsterReach(source, target, *this);
	}

	if( distSqr <= attackRangeSqr )
	{
		// Note - only compare contact weapons with structures.  If you do the collision check
		// against vehicles, the attacker may get close enough to the vehicle to get crushed
		// before it fires its weapon.  jba.
		if (BuildingReachRules::usesStructureCollisionGate(isContactWeapon(), m_template->isMeleeWeapon(),
			target->isKindOf(KINDOF_STRUCTURE)))
		{
			//We're close enough to fire off ranged weapons -- but in the case of contact weapons
			//we want to do a more detailed check to see if we're actually colliding with the target.
			ObjectIterator *iter = ThePartitionManager->iteratePotentialCollisions( source->getPosition(), source->getGeometryInfo(), 0.0f );
			MemoryPoolObjectHolder hold( iter );
			for( Object *them = iter->first(); them; them = iter->next() )
			{
				if( target == them )
				{
					return true;
				}
			}
			return false;
		}
		return true;
	}
	return false;
}

Bool Weapon::isWithinApproachAttackRange(const Object *source, const Object *target) const
{
	if (!source || !target)
		return false;
	if (target->isKindOf(KINDOF_STRUCTURE) && speedOf(source) > 0.0f && isSingleMeleeCellApproach(source, target))
		return footprintsTouch(TheAI->pathfinder()->getCellFootprint(source), target, structureContactCells(*source));
	const Real fullRange = getAttackRange(source);
	const Real cappedRange = BuildingReachRules::approachAttackRange(
		fullRange, m_template->isMeleeWeapon() != FALSE, source->isKindOf(KINDOF_INFANTRY),
		target->isKindOf(KINDOF_STRUCTURE), HordeContain::isHordeMember(source), isMountedHero(source));
	if (cappedRange >= fullRange)
		return isWithinAttackRange(source, target);
	if (!isWithinAttackRange(source, target))
		return false;
	const Real distSqr = ThePartitionManager->getDistanceSquared(source, target, ATTACK_RANGE_CALC_TYPE);
	return distSqr <= sqr(cappedRange);
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isTooClose(const Object *source, const Object *target) const
{
	Real minAttackRange = m_template->getMinimumAttackRange();
	if (minAttackRange == 0.0f)
		return false;

	Real distSqr = ThePartitionManager->getDistanceSquared( source, target, ATTACK_RANGE_CALC_TYPE );
	if (standingMinimumDistanceSqr(*source, *target, distSqr) < sqr(minAttackRange))
	{
		return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isTooClose( const Object *source, const Coord3D *pos ) const
{
	Real minAttackRange = m_template->getMinimumAttackRange();
	if (minAttackRange == 0.0f)
		return false;

	Real distSqr = ThePartitionManager->getDistanceSquared( source, pos, ATTACK_RANGE_CALC_TYPE );
	if (distSqr < sqr(minAttackRange))
	{
		return true;
	}
	return false;
}

std::optional<Weapon::SiegeRetreat> Weapon::findSiegeRetreat(const Object* source, const Object* target) const
{
	if (!siegeBoxOf(source, target, m_template->getMinimumAttackRange()) || !isTooClose(source, target))
		return std::nullopt;
	const Coord3D& from = *source->getPosition();
	const Coord3D& to = *target->getPosition();
	const auto point = BuildingReachRules::siegeRouteEntry({from.x, from.y}, {to.x, to.y}, minimumRangeRadius(target),
		{&WWMath::SqrtfOrigin});
	return SiegeRetreat{{point.x, point.y, to.z}, target->isKindOf(KINDOF_STRUCTURE) && !isWallPiece(*target)};
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isGoalPosWithinAttackRange(const Object *source, const Coord3D* goalPos, const Object *target, const Coord3D* targetPos)	const
{
	if (target && target->getLayer() == LAYER_WALL && m_template->isMeleeWeapon() &&
		meleeCannotReachWallLayer(m_template, source, target, TheTerrainLogic->getLayerForDestination(goalPos)))
		return FALSE;

	const auto siegeBox = siegeBoxOf(source, target, m_template->getMinimumAttackRange());
	const Real siegeGap = siegeBox ? siegeGapAt(source, *siegeBox, goalPos, target) : 0.0f;
	if (siegeBox && !BuildingReachRules::siegeGoalFarEnough(siegeGap, m_template->getMinimumAttackRange()))
		return FALSE;
	if (siegeBox && !target->isKindOf(KINDOF_STRUCTURE))
		return BuildingReachRules::siegeGoalNearEnough(siegeGap, goalPos->z - target->getPosition()->z,
			getAttackRange(source, target->getPosition(), goalPos));

	const Bool independentHero = source->isKindOf(KINDOF_HERO) && !source->getContainedBy();
	if (!independentHero)
	{
		if (const auto distance = m_template->shotDistanceSqrToBuilding(source, *goalPos, target))
			return *distance <= sqr(getAttackRange(source, target->getPosition(), goalPos));
	}

	Real distSqr;
	// Note - undersize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	// Note 2 - even with RATIONALIZE_ATTACK_RANGE, we still need to subtract 1/4 of a pathfind cell,
	// otherwise if it teters on the edge, attacks can fail.  jba.
	Real attackRangeSqr = sqr(getAttackRange(source, target ? target->getPosition() : targetPos, goalPos) - (PATHFIND_CELL_SIZE_F*0.25f));

	if (target != nullptr)
	{
		if (target->isKindOf(KINDOF_BRIDGE))
		{
			// Special case - bridges have two attackable points at either end.
			TBridgeAttackInfo info;
			TheTerrainLogic->getBridgeAttackPoints(target, &info);
			distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, &info.attackPoint1, ATTACK_RANGE_CALC_TYPE );
			if (distSqr>attackRangeSqr)
			{
				// Try the other one.
				distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, &info.attackPoint2, ATTACK_RANGE_CALC_TYPE );
			}
		}
		else
		{
			distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, target, ATTACK_RANGE_CALC_TYPE );
		}
	}
	else
	{
		distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, targetPos, ATTACK_RANGE_CALC_TYPE );
	}

	// Note - oversize by 1/4 of a pathfind cell, so that the goal is not teetering on the edge
	// of firing range.  jba.
	// Note 2 - even with RATIONALIZE_ATTACK_RANGE, we still need to add 1/4 of a pathfind cell,
	// otherwise if it teters on the edge, attacks can fail.  jba.
	Real minAttackRangeSqr = sqr(m_template->getMinimumAttackRange()+(PATHFIND_CELL_SIZE_F*0.25f));
	const Real minDistanceSqr = minimumRangeDistanceSqr(source, goalPos, target, m_template->getMinimumAttackRange(), distSqr);
#ifdef RATIONALIZE_ATTACK_RANGE
	if (!siegeBox && minDistanceSqr < minAttackRangeSqr)
#else
	if (!siegeBox && minDistanceSqr < minAttackRangeSqr-0.5f)
#endif
	{
		return false;
	}
	return (distSqr <= attackRangeSqr);
}

//-------------------------------------------------------------------------------------------------
Real Weapon::getPercentReadyToFire() const
{
	switch (getStatus())
	{
		case OUT_OF_AMMO:
		case PRE_ATTACK:
			return 0.0f;

		case READY_TO_FIRE:
			return 1.0f;

		case BETWEEN_FIRING_SHOTS:
		case RELOADING_CLIP:
		{
			UnsignedInt now = TheGameLogic->getFrame();
			UnsignedInt nextShot = getPossibleNextShotFrame();
			DEBUG_ASSERTCRASH(now >= m_whenLastReloadStarted, ("now >= m_whenLastReloadStarted"));
			if (now >= nextShot)
				return 1.0f;

			DEBUG_ASSERTCRASH(nextShot >= m_whenLastReloadStarted, ("nextShot >= m_whenLastReloadStarted"));
			UnsignedInt totalTime = nextShot - m_whenLastReloadStarted;
			if (totalTime == 0)
			{
				return 1.0f;
			}

			UnsignedInt timeLeft = nextShot - now;
			DEBUG_ASSERTCRASH(timeLeft <= totalTime, ("timeLeft <= totalTime"));
			UnsignedInt timeSoFar = totalTime - timeLeft;
			if (timeSoFar >= totalTime)
			{
				return 1.0f;
			}
			else
			{
				return (Real)timeSoFar / (Real)totalTime;
			}
		}
	}
	DEBUG_CRASH(("should not get here"));
	return 0.0f;
}

//-------------------------------------------------------------------------------------------------
Real Weapon::getBonusAttackRange(const Object* source) const
{
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	return m_template->getBonusAttackRange(bonus, source);
}

Real Weapon::getAttackRange(const Object* source, const Coord3D* target, const Coord3D* origin) const
{
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	const Real heightAdvantage = target ? (origin ? origin : source->getPosition())->z - target->z : 0.0f;
	return m_template->getAttackRange(bonus, heightAdvantage, source);

	//Contained objects have longer ranges.
	//const Object *container = source->getContainedBy();
	//if( container )
	//{
	//	attackRange += container->getGeometryInfo().getBoundingCircleRadius();
	//}
	//return attackRange;
}

//-------------------------------------------------------------------------------------------------
Real Weapon::getAttackDistance(const Object *source, const Object *victimObj, const Coord3D* victimPos) const
{
	Real range = getAttackRange(source, victimObj ? victimObj->getPosition() : victimPos);

	if (victimObj != nullptr)
	{
	#ifdef ATTACK_RANGE_IS_2D
		range += source->getGeometryInfo().getBoundingCircleRadius();
		range += victimObj->getGeometryInfo().getBoundingCircleRadius();
	#else
		range += source->getGeometryInfo().getBoundingSphereRadius();
		range += victimObj->getGeometryInfo().getBoundingSphereRadius();
	#endif
	}

	return range;
}

//-------------------------------------------------------------------------------------------------
Real Weapon::estimateWeaponDamage(const Object *sourceObj, const Object *victimObj, const Coord3D* victimPos)
{
	if (!m_template)
		return 0.0f;

	// if the weapon is just reloading, it's ok. if it's out of ammo
	// (and won't autoreload), then we aren't gonna do any damage.
	if (getStatus() == OUT_OF_AMMO && !m_template->getAutoReloadsClip())
		return 0.0f;

	WeaponBonus bonus;
	computeBonus(sourceObj, 0, bonus);

	return m_template->estimateWeaponTemplateDamage(sourceObj, victimObj, victimPos, bonus);
}

//-------------------------------------------------------------------------------------------------
void Weapon::newProjectileFired(const Object *sourceObj, const Object *projectile, const Object *victimObj, const Coord3D *victimPos )
{
	// If I have a stream, I need to tell it about this new guy
	if( m_template->getProjectileStreamName().isEmpty() )
		return; // nope, no streak logic to do

	Object* projectileStream = TheGameLogic->findObjectByID(m_projectileStreamID);
	if( projectileStream == nullptr )
	{
		m_projectileStreamID = INVALID_ID;	// reset, since it might have been "valid" but deleted out from under us
		const ThingTemplate* pst = TheThingFactory->findTemplate(m_template->getProjectileStreamName());
		projectileStream = TheThingFactory->newObject( pst, sourceObj->getControllingPlayer()->getDefaultTeam() );
		if( projectileStream == nullptr )
			return;
		m_projectileStreamID = projectileStream->getID();
	}

	//Check for projectile stream update
	static NameKeyType key_ProjectileStreamUpdate = NAMEKEY("ProjectileStreamUpdate");
	ProjectileStreamUpdate* update = (ProjectileStreamUpdate*)projectileStream->findUpdateModule(key_ProjectileStreamUpdate);
	if( update )
	{
		update->setPosition( sourceObj->getPosition() );
		update->addProjectile( sourceObj->getID(), projectile->getID(), victimObj ? victimObj->getID() : INVALID_ID, victimPos );
		return;
	}

}

//-------------------------------------------------------------------------------------------------
void Weapon::createLaser( const Object *sourceObj, const Object *victimObj, const Coord3D *victimPos )
{
	const ThingTemplate* pst = TheThingFactory->findTemplate(m_template->getLaserName());
	if( !pst )
	{
		DEBUG_CRASH( ("Weapon::createLaser(). %s could not find template for its laser %s.",
			sourceObj->getTemplate()->getName().str(), m_template->getLaserName().str() ) );
		return;
	}
	Object* laser = TheThingFactory->newObject( pst, sourceObj->getControllingPlayer()->getDefaultTeam() );
	if( laser == nullptr )
		return;

	// Give it a good basis in reality to ensure it can draw when on screen.
	laser->setPosition(sourceObj->getPosition());

	//Check for laser update
	Drawable *draw = laser->getDrawable();
	if( draw )
	{
		static NameKeyType key_LaserUpdate = NAMEKEY( "LaserUpdate" );
		LaserUpdate *update = (LaserUpdate*)draw->findClientUpdateModule( key_LaserUpdate );
		if( update )
		{
			Coord3D pos = *victimPos;
			if( victimObj && !victimObj->isKindOf( KINDOF_PROJECTILE ) && !victimObj->isAirborneTarget() )
			{
				//Targets are positioned on the ground, so raise the beam up so we're not shooting their feet.
				//Projectiles are a different story, target their exact position.
				pos.z += 10.0f;
			}
			update->initLaser( sourceObj, victimObj, sourceObj->getPosition(), &pos, m_template->getLaserBoneName() );
		}
	}
}

//-------------------------------------------------------------------------------------------------
// return true if we auto-reloaded our clip after firing.
//DECLARE_PERF_TIMER(fireWeapon)
Bool Weapon::privateFireWeapon(
	const Object *sourceObj,
	Object *victimObj,
	const Coord3D* victimPos,
	Bool isProjectileDetonation,
	Bool ignoreRanges,
	WeaponBonusConditionFlags extraBonusFlags,
	ObjectID* projectileID,
	Bool inflictDamage,
	ObjectID detonationVictimID,
	Bool playFireFX,
	const Coord3D* preFireAimPos,
	WeaponCadenceRules::FireOrigin origin
)
{
	RetailLogicBenchmark::Scope benchmarkScope(RetailLogicBenchmark::Subsystem::Weapons);
	if (projectileID)
		*projectileID = INVALID_ID;

	if (!m_template)
		return false;

	//For weapon templates that have the leech range weapon flag set, it essentially grants
	//the weapon unlimited range for the remainder of the attack. While it's triggered here
	//it's the AIAttackState machine that actually uses and resets this value.
	//This makes the ASSUMPTION that it is IMPOSSIBLE TO FIRE A WEAPON WITHOUT BEING IN AN AIATTACKSTATE
	//
	// @todo srj -- this isn't a universally true assertion! eg, FireWeaponDie lets you do this easily.
	//
	if( m_template->isLeechRangeWeapon() )
	{
		setLeechRangeActive( TRUE );
	}

	//Special case damage type overrides requiring special handling.
	switch( m_template->getDamageType() )
	{
		case DAMAGE_DISARM:
		{
			if (sourceObj && victimObj)
			{
				Bool found = false;
				for (BehaviorModule** bmi = victimObj->getBehaviorModules(); *bmi; ++bmi)
				{
					LandMineInterface* lmi = (*bmi)->getLandMineInterface();
					if (lmi)
					{
						VeterancyLevel v = sourceObj->getVeterancyLevel();
						TheGameLogic->playFXPos(m_template->getFireFX(v), victimObj->getPosition(), victimObj->getTransformMatrix(), 0, victimObj->getPosition(), 0);
						lmi->disarm();
						found = true;
						break;
					}
				}

				// it's a mine, but doesn't have LandMineInterface...
				if( (!found && victimObj->isKindOf( KINDOF_MINE )) || victimObj->isKindOf( KINDOF_BOOBY_TRAP ) || victimObj->isKindOf( KINDOF_DEMOTRAP ) )
				{
					VeterancyLevel v = sourceObj->getVeterancyLevel();
					TheGameLogic->playFXPos(m_template->getFireFX(v), victimObj->getPosition(), victimObj->getTransformMatrix(), 0, victimObj->getPosition(), 0);
					TheGameLogic->destroyObject( victimObj );// douse this thing before somebody gets hurt!
					found = true;
				}
			}

			--m_maxShotCount;
			--m_ammoInClip;	// so we can use the delay between shots on the mine clearing weapon
			if (m_ammoInClip <= 0 && m_template->getAutoReloadsClip())
			{
				m_lastFireOrigin = origin;
				reloadAmmo(sourceObj);
				return TRUE;	// reloaded
			}
			else
			{
				return FALSE;	// did not reload
			}
		}

		case DAMAGE_HACK:
		{
			//We're using a hacker unit to hack a target. Hacking has various effects and
			//instead of inflicting damage, we are waiting for a period of time until the hack takes effect.
			//return FALSE;
		}
	}

	const WeaponFiringScope firing(sourceObj, this);
	WeaponBonus bonus;
	computeBonus(sourceObj, extraBonusFlags, bonus);
	if (((!isProjectileDetonation && !m_template->hasRequiredProjectile(sourceObj)) ||
			(m_template->m_passengerProportionalAttack && bonus.getField(WeaponBonus::DAMAGE) <= 0.0f)))
		return FALSE;

	DEBUG_ASSERTCRASH(getStatus() != OUT_OF_AMMO, ("Hmm, firing weapon that is OUT_OF_AMMO"));
	DEBUG_ASSERTCRASH(getStatus() == READY_TO_FIRE, ("Hmm, Weapon is firing more often than should be possible"));
	DEBUG_ASSERTCRASH(m_ammoInClip > 0, ("Hmm, firing an empty weapon"));

	if (getStatus() != READY_TO_FIRE)
		return false;

	if (RetailTestCommands::shotObserver && !isProjectileDetonation)
		RetailTestCommands::shotObserver(sourceObj, victimObj);

	UnsignedInt now = TheGameLogic->getFrame();
	Bool reloaded = false;
	if (m_ammoInClip > 0)
	{
		const ObjectID shotTarget = victimObj ? victimObj->getID() : INVALID_ID;
		Int linearDelay = -1;
		Int barrelCount = sourceObj->getBarrelCount(m_wslot);
		if (m_curBarrel >= barrelCount)
		{
			m_curBarrel = 0;
			m_numShotsForCurBarrel = m_template->getShotsPerBarrel();
		}

		if (!isProjectileDetonation && !m_template->m_linearTargets.empty())
		{
			const auto& targets = m_template->m_linearTargets;
			const Coord3D& origin = *sourceObj->getPosition();
			const Real facing = sourceObj->getOrientation();
			const Real sine = Sin(facing);
			const Real cosine = Cos(facing);
			m_template->getDelayBetweenShots(bonus);
			for (size_t step = 0; step < targets.size(); ++step)
			{
				Weapon* current = firing.current();
				const auto& target = targets[current->m_linearTargetIndex];
				const Bool skip = m_template->m_ignoreLinearFirstTarget && current->m_linearTargetIndex == 0;
				current->m_linearTargetIndex = (current->m_linearTargetIndex + 1) % targets.size();
				linearDelay = std::max(0, target.delay);
				if (!skip)
				{
					Coord3D pos;
					pos.x = origin.x + cosine * target.offset.x - sine * target.offset.y;
					pos.y = origin.y + sine * target.offset.x + cosine * target.offset.y;
					pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					m_template->fireWeaponTemplate(sourceObj, m_wslot, current->m_curBarrel, nullptr, &pos, bonus,
						FALSE, ignoreRanges, current, projectileID, inflictDamage, INVALID_ID, playFireFX);
				}
				if (linearDelay > 0)
					break;
			}
		}
		else if( !m_scatterTargetsUnused.empty() )
		{
			// If I have a set scatter pattern, I need to offset the target by a random pick from that pattern
			if( victimObj )
			{
				victimPos = victimObj->getPosition();
				victimObj = nullptr;
			}
			Coord3D targetPos = *victimPos; // need to copy, as this pointer is actually inside somebody potentially
			Int randomPick = GameLogicRandomValue( 0, m_scatterTargetsUnused.size() - 1 );
			Int targetIndex = m_scatterTargetsUnused[randomPick];

			Real scatterTargetScalar = getScatterTargetScalar();// essentially a radius, but operates only on this scatterTarget table
			Coord2D scatterOffset = m_template->getScatterTargetsVector().at( targetIndex );

			scatterOffset.x *= scatterTargetScalar;
			scatterOffset.y *= scatterTargetScalar;

			targetPos.x += scatterOffset.x;
			targetPos.y += scatterOffset.y;

			targetPos.z = TheTerrainLogic->getGroundHeight(targetPos.x, targetPos.y);

			// To erase from a vector, put the last on the one you used and pop the back.
			m_scatterTargetsUnused[randomPick] = m_scatterTargetsUnused.back();
			m_scatterTargetsUnused.pop_back();
			m_template->fireWeaponTemplate(sourceObj, m_wslot, m_curBarrel, victimObj, &targetPos, bonus,
				isProjectileDetonation, ignoreRanges, this, projectileID, inflictDamage, INVALID_ID, playFireFX);
		}
		else
		{
			m_template->fireWeaponTemplate(sourceObj, m_wslot, m_curBarrel, victimObj, victimPos, bonus,
				isProjectileDetonation, ignoreRanges, this, projectileID, inflictDamage, detonationVictimID, playFireFX,
				preFireAimPos);
		}

		if (sourceObj && sourceObj->getPosition())
		{
			firing.current()->recordLastFirePosition(
				*sourceObj->getPosition(),
				victimObj && victimObj->getPosition() ? victimObj->getPosition() : victimPos);
		}
		firing.current()->m_lastShotTarget = shotTarget;
		firing.current()->m_lastFireOrigin = origin;
		reloaded = firing.current()->finishShot(sourceObj, bonus, now, linearDelay);
	}

	return reloaded;
}

void Weapon::recordLastFirePosition(const Coord3D& sourcePos, const Coord3D* targetPos)
{
	m_hasLastFirePosition = TRUE;
	m_lastFireSourcePos = sourcePos;
	if (targetPos)
		m_lastFireTargetPos = *targetPos;
	else
		m_lastFireTargetPos.zero();
}

Bool Weapon::finishShot(const Object* sourceObj, const WeaponBonus& bonus, UnsignedInt now, Int linearDelay)
{
	Bool reloaded = false;
	m_lastFireFrame = now;
	m_setChangeFrame = 0;
	--m_ammoInClip;
	--m_maxShotCount;
	--m_numShotsForCurBarrel;
	if (m_numShotsForCurBarrel <= 0)
	{
		++m_curBarrel;
		m_numShotsForCurBarrel = m_template->getShotsPerBarrel();
	}

	if (m_ammoInClip <= 0)
	{
		if (m_template->getAutoReloadsClip())
		{
			reloadAmmo(sourceObj);
			reloaded = true;
		}
		else
		{
			m_status = OUT_OF_AMMO;
			m_whenWeCanFireAgain = 0x7fffffff;
		}
	}
	else
	{
		m_status = BETWEEN_FIRING_SHOTS;
		const Int delay = usesSwoopCooldown(*m_template, sourceObj) ? static_cast<Int>(m_template->getFiringDuration()) :
			linearDelay >= 0 ? linearDelay : repeatDelay(sourceObj, bonus);
		m_whenLastReloadStarted = now;
		m_whenWeCanFireAgain = now + delay;
		if (RetailTestCommands::tracesCombat())
			std::fprintf(stderr, "TEST cooldown frame=%u weapon=%s source=%u phase=between frames=%d\n",
				now, getName().str(), static_cast<UnsignedInt>(sourceObj->getID()), delay);

		if ( sourceObj->isReloadTimeShared() )
		{
			for (Int wt = 0; wt<WEAPONSLOT_COUNT; wt++)
			{
				Weapon *weapon = sourceObj->getWeaponInWeaponSlot((WeaponSlotType)wt);
				if (weapon)
				{
					weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
					weapon->setStatus(BETWEEN_FIRING_SHOTS);
				}
			}
		}
	}

	return reloaded;
}

void Weapon::inheritSharedTimer(const Weapon& previous)
{
	if (!previous.m_template->m_shareTimers || previous.m_status == OUT_OF_AMMO || !m_ammoInClip ||
		previous.m_whenWeCanFireAgain <= TheGameLogic->getFrame() ||
		m_whenWeCanFireAgain >= previous.m_whenWeCanFireAgain)
		return;

	m_whenLastReloadStarted = previous.m_whenLastReloadStarted;
	m_whenWeCanFireAgain = previous.m_whenWeCanFireAgain;
	m_lastFireOrigin = previous.m_lastFireOrigin;
	m_status = BETWEEN_FIRING_SHOTS;
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplate::playPreAttackFX(const Object& source, const Object* target, const Coord3D* targetPosition) const
{
	if (!m_preAttackFX)
		return;
	const ScopedVisualRandom random;
	if (targetPosition && !target)
		TheGameLogic->playFXPos(m_preAttackFX, source.getPosition(), source.getTransformMatrix(), 0.0f,
			targetPosition, 0.0f, &source);
	else
		TheGameLogic->playFXObj(m_preAttackFX, &source, target);
}

void Weapon::preFireWeapon( const Object *source, const Object *victim )
{
	clearPreFireAimPosition();
	Int randomDelay = 0;
	if (m_template->m_preAttackRandomAmount)
	{
		randomDelay = GameLogicRandomValue(0, m_template->m_preAttackRandomAmount);
	}
	const Int delay = getPreAttackDelay(source, victim, randomDelay) + rollLongRankWindUp(source, victim);
	const UnsignedInt preAttackWait = delay > 0
		? static_cast<UnsignedInt>(delay)
		: (m_template->usesFixedPerPositionReloadCadence(source) && m_lastFireFrame != 0
			? WeaponCadenceRules::reloadFireDelayFrames()
			: 0u);
	if (preAttackWait > 0)
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (!isHoldingMovementForReload(frame))
			setStatus(PRE_ATTACK);
		m_tracedWindUpFrame = frame;
		setPreAttackFinishedFrame(frame + preAttackWait);
		if (delay > 0 && m_template->m_requireFollowThru && m_template->getFiringDuration())
			m_whenFollowThroughFinished = m_whenPreAttackFinished + m_template->getFiringDuration();
		if (delay > 0)
			m_template->playPreAttackFX(*source, victim);
		if (m_template->isLeechRangeWeapon())
		{
			setLeechRangeActive(TRUE);
		}
		if (WeaponNuggetRules::usesPreFireAimPosition(
			m_template->hasProjectileNuggets() != FALSE,
			m_template->m_noVictimNeeded != FALSE,
			m_template->m_canBeDodged != FALSE,
			m_template->m_hitPassengerPercentage,
			delay > 0 ? static_cast<UnsignedInt>(delay) : 0u,
			victim != nullptr,
			victim && victim->isKindOf(KINDOF_STRUCTURE)))
		{
			const Object* aimTarget = victim;
			if (const HordeContain* enemy = HordeContain::get(aimTarget))
			{
				aimTarget = enemy->findAttackTarget(source, ATTACK_NEW_TARGET, CMD_FROM_AI, m_wslot);
				if (!aimTarget && source)
					aimTarget = enemy->findNearestLivingMember(*source->getPosition());
			}
			if (aimTarget)
			{
				m_hasPreFireAimPos = TRUE;
				m_preFireAimTarget = victim->getID();
				m_preFireAimPos = *aimTarget->getPosition();
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::fireWeapon(const Object *source, Object *target, ObjectID* projectileID, WeaponCadenceRules::FireOrigin origin)
{
	//CRCDEBUG_LOG(("Weapon::fireWeapon() for %s at %s", DescribeObject(source).str(), DescribeObject(target).str()));
	const Bool useStoredAim = target && WeaponNuggetRules::matchesPreFireAimTarget(
		m_hasPreFireAimPos != FALSE, static_cast<unsigned int>(m_preFireAimTarget),
		static_cast<unsigned int>(target->getID()));
	const Coord3D storedAimPos = m_preFireAimPos;
	clearPreFireAimPosition();
	return privateFireWeapon(source, target, nullptr, false, hasCommittedAttack(), 0, projectileID, TRUE,
		INVALID_ID, TRUE, useStoredAim ? &storedAimPos : nullptr, origin);
}

//-------------------------------------------------------------------------------------------------
// return true if we auto-reloaded our clip after firing.
Bool Weapon::fireWeapon(const Object *source, const Coord3D* pos, ObjectID* projectileID, WeaponCadenceRules::FireOrigin origin)
{
	//CRCDEBUG_LOG(("Weapon::fireWeapon() for %s", DescribeObject(source).str()));
	return privateFireWeapon(source, nullptr, pos, false, hasCommittedAttack(), 0, projectileID, TRUE,
		INVALID_ID, TRUE, nullptr, origin);
}

//-------------------------------------------------------------------------------------------------
void Weapon::fireProjectileDetonationWeapon(const Object *source, Object *target, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage )
{
	//CRCDEBUG_LOG(("Weapon::fireProjectileDetonationWeapon() for %sat %s", DescribeObject(source).str(), DescribeObject(target).str()));
	privateFireWeapon( source, target, nullptr, true, false, extraBonusFlags, nullptr, inflictDamage );
}

//-------------------------------------------------------------------------------------------------
void Weapon::fireProjectileDetonationWeapon(const Object *source, const Coord3D* pos, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage, ObjectID detonationVictimID )
{
	//CRCDEBUG_LOG(("Weapon::fireProjectileDetonationWeapon() for %s", DescribeObject(source).str()));
	privateFireWeapon( source, nullptr, pos, true, false, extraBonusFlags, nullptr, inflictDamage, detonationVictimID );
}

//-------------------------------------------------------------------------------------------------
//Currently, this function was added to allow a script to force fire a weapon,
//and immediately gain control of the weapon that was fired to give it special orders...
Object* Weapon::forceFireWeapon( const Object *source, const Coord3D *pos, WeaponCadenceRules::FireOrigin origin )
{
	//CRCDEBUG_LOG(("Weapon::forceFireWeapon() for %s", DescribeObject(source).str()));
	//Force the ammo to load instantly.
	//loadAmmoNow( source );
	//Fire the weapon at the position. Internally, it'll store the weapon projectile ID if so created.
	ObjectID projectileID = INVALID_ID;
	const Bool ignoreRange = true;
	const Bool playFireFX = origin != WeaponCadenceRules::FireOrigin::Timed || !m_lastFireFrame ||
		m_lastFireFrame != TheGameLogic->getFrame();
	privateFireWeapon(source, nullptr, pos, false, ignoreRange, 0, &projectileID, TRUE, INVALID_ID, playFireFX, nullptr, origin);
	return TheGameLogic->findObjectByID( projectileID );
}

//-------------------------------------------------------------------------------------------------
void Weapon::fireRetailFieldWeapon(const Object* source, Object* target)
{
	privateFireWeapon(source, target, nullptr, FALSE, TRUE, 0, nullptr, TRUE);
}

UnsignedInt Weapon::getPossibleNextShotFrame() const
{
	if (m_lastFireFrame && m_template->getIdleAfterFiringDelay())
		return std::max(m_whenWeCanFireAgain, m_lastFireFrame + m_template->getIdleAfterFiringDelay());
	return m_whenWeCanFireAgain;
}

Bool Weapon::canFireInCurrentMovement(const Object* source) const
{
	if (source->isKindOf(KINDOF_PROJECTILE))
		return TRUE;

	const auto& conditions = source->getLogicModelConditions();
	if (conditions.test(MODELCONDITION_CHARGING))
		return m_template->canFireWhileCharging();
	if (GiantBirdAIUpdate::attacksInPasses(*m_template) && conditions.test(MODELCONDITION_SWOOPING))
		return TRUE;

	const auto* physics = source->getPhysics();
	if (!physics || m_template->canFireWhileMoving() || source->getEnclosingContainedBy())
		return TRUE;

	const auto* velocity = physics->getVelocity();
	return velocity->x * velocity->x + velocity->y * velocity->y < 0.01f;
}

Bool Weapon::isWaitingToIdle() const
{
	return m_lastFireFrame &&
		TheGameLogic->getFrame() < m_lastFireFrame + m_template->getIdleAfterFiringDelay();
}

Bool Weapon::isInFollowThrough(UnsignedInt frame) const
{
	return m_template->m_requireFollowThru &&
		frame < m_whenFollowThroughFinished && frame > m_whenFollowThroughFinished - m_template->getFiringDuration();
}

Bool Weapon::isHoldingMovementForReload(UnsignedInt frame) const
{
	if (WeaponCadenceRules::holdsForIdleReload(m_template->holdsDuringReload(), m_lastFireFrame, getAutoReloadWhenIdleFrames(), frame))
		return TRUE;
	return WeaponCadenceRules::holdsForReload(m_template->holdsDuringReload(), m_status == RELOADING_CLIP,
		frame, m_whenWeCanFireAgain);
}

Bool Weapon::isHoldingForFirstReload(UnsignedInt frame) const
{
	return m_lastFireFrame == 0 && isHoldingMovementForReload(frame);
}

bool Weapon::usesInitialReloadLength() const
{
	return WeaponCadenceRules::usesInitialReloadLength(m_template->holdsDuringReload(), m_lastFireFrame);
}

Bool Weapon::hasCommittedAttack() const
{
	return m_template->finishesAttackOnceStarted() &&
		m_whenPreAttackFinished > m_lastFireFrame;
}

WeaponStatus Weapon::getStatus() const
{
	UnsignedInt now = TheGameLogic->getFrame();
	if( now < m_whenPreAttackFinished )
	{
		return PRE_ATTACK;
	}
	if( now >= getPossibleNextShotFrame() )
	{
		if (m_ammoInClip > 0)
			m_status = READY_TO_FIRE;
		else
			m_status = OUT_OF_AMMO;
		//CRCDEBUG_LOG(("Weapon::getStatus() just set m_status to %d (ammo in clip is %d)", m_status, m_ammoInClip));
	}
	return m_status;
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isWithinTargetPitch(const Object *source, const Object *victim) const
{
	if (isContactWeapon() || !isPitchLimited())
		return true;

	const Coord3D* src = source->getPosition();
	const Coord3D* dst = victim->getPosition();

	const Real ACCEPTABLE_DZ = 10.0f;
	if (fabs(dst->z - src->z) < ACCEPTABLE_DZ)
		return true;	// always good enough if dz is small, regardless of pitch

	Real minPitch, maxPitch;
	source->getGeometryInfo().calcPitches(*src, victim->getGeometryInfo(), *dst, minPitch, maxPitch);

	// if there's any intersection between the the two pitch ranges, we're good to go.
	if ((minPitch >= m_template->getMinTargetPitch() && minPitch <= m_template->getMaxTargetPitch()) ||
			(maxPitch >= m_template->getMinTargetPitch() && maxPitch <= m_template->getMaxTargetPitch()) ||
			(minPitch <= m_template->getMinTargetPitch() && maxPitch >= m_template->getMaxTargetPitch()))
		return true;

	//DEBUG_LOG(("pitch %f-%f is out of range",rad2deg(minPitch),rad2deg(maxPitch),rad2deg(m_template->getMinTargetPitch()),rad2deg(m_template->getMaxTargetPitch())));
	return false;
}

//-------------------------------------------------------------------------------------------------
Real Weapon::getPrimaryDamageRadius(const Object *source) const
{
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	return m_template->getPrimaryDamageRadius(bonus);
}

//-------------------------------------------------------------------------------------------------
Bool Weapon::isDamageWeapon() const
{
	//These damage types are special attacks that don't do damage directly, even
	//if they can indirectly. These are here to prevent the UI from allowing the
	//user to mouseover a target and think it can attack it using these types.
	switch( m_template->getDamageType() )
	{
		case DAMAGE_DEPLOY:
			//Kris @todo
			//Evaluate a better way to handle this weapon type... doesn't fit being a damage weapon.
			//May want to check if cargo can attack!
			return TRUE;

		case DAMAGE_DISARM:
			return TRUE;	// hmm, can only "damage" mines, but still...

		case DAMAGE_HACK:
			return FALSE;
	}

	if (m_template->hasNuggets())
		return m_template->nuggetsCanDamage();

	//Use no bonus
	WeaponBonus whoCares;
	if( m_template->getPrimaryDamage( whoCares ) > 0.0f || m_template->getSecondaryDamage( whoCares ) > 0.0f )
	{
		return TRUE;
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
WeaponCadenceRules::RankRepeat Weapon::rankBow(const Object& source) const
{
	WeaponCadenceRules::RankRepeat repeat;
	repeat.rangedMember = !m_template->isMeleeWeapon() && HordeContain::get(source.getContainedBy());
	repeat.hero = source.isKindOf(KINDOF_HERO);
	repeat.perPosition = m_template->getPrefireType() == PREFIRE_PER_POSITION;
	repeat.autoReload = m_template->getAutoReloadsClip();
	repeat.clipSize = m_template->getClipSize();
	repeat.variableReload = m_template->m_maxClipReloadTime > m_template->m_clipReloadTime;
	repeat.idleReload = m_template->getAutoReloadWhenIdleFrames();
	repeat.sharedReload = source.isReloadTimeShared();
	return repeat;
}

WeaponCadenceRules::RankRepeat Weapon::rankRepeat(const Object& source, const Object& victim, const WeaponBonus& bonus) const
{
	WeaponCadenceRules::RankRepeat repeat = rankBow(source);
	repeat.hasPrevious = m_lastFireFrame != 0 && m_hasLastFirePosition;
	repeat.sameTarget = victim.getID() == m_lastShotTarget;
	const PhysicsBehavior* physics = source.getPhysics();
	const Coord3D* velocity = physics ? physics->getVelocity() : nullptr;
	repeat.moving = velocity && (velocity->x != 0.0f || velocity->y != 0.0f);
	repeat.dx = source.getPosition()->x - m_lastFireSourcePos.x;
	repeat.dy = source.getPosition()->y - m_lastFireSourcePos.y;
	repeat.rate = bonus.getField(WeaponBonus::RATE_OF_FIRE);
	return repeat;
}

std::optional<WeaponCadenceRules::RankBowTurn> Weapon::rankBowTurn(const Object& source, const Object& victim) const
{
	if (m_lastFireFrame == 0 || !rankBow(source).reloadsEveryClip())
		return std::nullopt;
	WeaponBonus bonus;
	computeBonus(&source, 0, bonus);
	if (!rankRepeat(source, victim, bonus).repeatsByLook())
		return std::nullopt;
	const UnsignedInt reload = m_whenWeCanFireAgain - m_whenLastReloadStarted;
	UnsignedInt shortest = reload;
	Bool anotherLoaded = FALSE;
	Bool onlyClip = TRUE;
	for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
	{
		const Weapon* other = source.getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot));
		if (!other || other == this)
			continue;
		if (WeaponCadenceRules::isAlwaysLoaded(other->getClipSize(), other->m_template->getLongestClipReloadFrames()))
		{
			anotherLoaded = TRUE;
			continue;
		}
		onlyClip = FALSE;
		shortest = std::min(shortest, other->m_whenWeCanFireAgain - other->m_whenLastReloadStarted);
	}
	const UnsignedInt look = WeaponCadenceRules::rankBowLook(reload, shortest, anotherLoaded);
	return WeaponCadenceRules::RankBowTurn{m_setChangeFrame == 0 ? look : m_setChangeFrame - m_lastFireFrame +
			WeaponCadenceRules::changedRankBowWait(reload, m_setChangeFrame - m_lastFireFrame, anotherLoaded),
		anotherLoaded ? 0 : WeaponCadenceRules::longRankWindUpPercent(look, onlyClip)};
}

Bool Weapon::holdsRankBowAim(const Object& source, const Object& victim, UnsignedInt frame) const
{
	const auto turn = rankBowTurn(source, victim);
	return turn && WeaponCadenceRules::holdsRankBow(frame, m_lastFireFrame, turn->look);
}

Int Weapon::rollLongRankWindUp(const Object* source, const Object* victim) const
{
	if (!source || !victim || source->getCurrentWeapon() != this)
		return 0;
	const auto turn = rankBowTurn(*source, *victim);
	return turn && turn->longWindUpPercent > 0 && GameLogicRandomValue(1, 100) <= turn->longWindUpPercent ? 1 : 0;
}

Bool Weapon::holdsFirstClipAim(const Object& source, UnsignedInt frame) const
{
	if (m_lastFireFrame == 0 && rankBow(source).isRankBow())
	{
		for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
		{
			const Weapon* other = source.getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot));
			if (other && other != this && WeaponCadenceRules::isLoadedAtBirth(other->getClipSize(),
				other->m_template->getLongestClipReloadFrames(), other->m_template->instantLoadClipOnActivate()))
				return WeaponCadenceRules::holdsNewbornRankBow(frame, m_whenLastReloadStarted,
					m_whenWeCanFireAgain - m_whenLastReloadStarted);
		}
	}
	return BuildingReachRules::waitingForInitialClipAim(frame, getPossibleNextShotFrame());
}

//-------------------------------------------------------------------------------------------------
Int Weapon::getPreAttackDelay(const Object* source, const Object* victim, Int randomDelay) const
{
	// Look for a reason to return zero and have no delay.
	WeaponPrefireType type = m_template->getPrefireType();
	if( type == PREFIRE_PER_CLIP )
	{
		if( m_template->getClipSize() > 0  &&  m_ammoInClip < m_template->getClipSize() )
			return 0;// I only delay once a clip, and this is not the first shot
	}
	else if( type == PREFIRE_PER_ATTACK )
	{
		if( source->getNumConsecutiveShotsFiredAtTarget( victim ) > 0 )
			return 0;// I only delay once an attack, and I have already shot this guy
	}
	else if (type == PREFIRE_PER_POSITION && m_template->usesFixedPerPositionReloadCadence(source))
	{
		const Coord3D* srcPos = source ? source->getPosition() : nullptr;
		const Coord3D* dstPos = victim ? victim->getPosition() : nullptr;
		if (srcPos && WeaponCadenceRules::sameAttackPosition(
			m_hasLastFirePosition, m_lastFireSourcePos.x, m_lastFireSourcePos.y, srcPos->x, srcPos->y,
			dstPos != nullptr, m_lastFireTargetPos.x, m_lastFireTargetPos.y,
			dstPos ? dstPos->x : 0.0f, dstPos ? dstPos->y : 0.0f))
			return 0;
	}
	//else it is per shot, so it always applies

	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	if (source && victim && source->getCurrentWeapon() == this)
	{
		const WeaponCadenceRules::RankRepeat repeat = rankRepeat(*source, *victim, bonus);
		if (repeat.applies())
			return WeaponCadenceRules::rankRepeatWait(TheGameLogic->getFrame(), getPossibleNextShotFrame(), m_lastFireFrame);
		if (repeat.repeatsByLook())
			return WeaponCadenceRules::STATE_CHANGE_FRAMES;
	}
	return m_template->getPreAttackDelay(bonus) + randomDelay;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void Weapon::calcProjectileLaunchPosition(
	const Object* launcher,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	Matrix3D& worldTransform,
	Coord3D& worldPos,
	Bool requireLaunchBone
)
{
	if( launcher->getContainedBy() )
	{
		// If we are in an enclosing container, our launch position is our actual position.  Yes, I am putting
		// a minor case and an oft used function, but the major case is huge and full of math.
		if(launcher->getContainedBy()->getContain()->isEnclosingContainerFor(launcher))
		{
			worldTransform = *launcher->getTransformMatrix();
			Vector3 tmp = worldTransform.Get_Translation();
			worldPos.x = tmp.X;
			worldPos.y = tmp.Y;
			worldPos.z = tmp.Z;
			return;
		}
	}

	Real turretAngle = 0.0f;
	Real turretPitch = 0.0f;
	const AIUpdateInterface* ai = launcher->getAIUpdateInterface();
	WhichTurretType tur = ai ? ai->getWhichTurretForWeaponSlot(wslot, &turretAngle, &turretPitch) : TURRET_INVALID;
	//CRCDEBUG_LOG(("calcProjectileLaunchPosition(): Turret %d, slot %d, barrel %d for %s", tur, wslot, specificBarrelToUse, DescribeObject(launcher).str()));

	Matrix3D attachTransform(true);
	Coord3D turretRotPos = {0.0f, 0.0f, 0.0f};
	Coord3D turretPitchPos = {0.0f, 0.0f, 0.0f};
	if (!launcher->getProjectileLaunchOffset(wslot, specificBarrelToUse, &attachTransform, tur, &turretRotPos, &turretPitchPos))
	{
		//CRCDEBUG_LOG(("ProjectileLaunchPos %d %d not found!",wslot, specificBarrelToUse));
		if (requireLaunchBone)
			DEBUG_CRASH(("ProjectileLaunchPos %d %d not found!",wslot, specificBarrelToUse));
		attachTransform.Make_Identity();
		turretRotPos.zero();
		turretPitchPos.zero();
	}
	if (tur != TURRET_INVALID)
	{
		// The attach transform is the pristine front and center position of the fire point
		// We can't read from the client, so we need to reproduce the actual point that
		// takes turn and pitch into account.
		Matrix3D turnAdjustment(1);
		Matrix3D pitchAdjustment(1);

		// To rotate about a point, move that point to 0,0, rotate, then move it back.
		// Pre rotate will keep the first twist from screwing the angle of the second pitch
		pitchAdjustment.Translate( turretPitchPos.x, turretPitchPos.y, turretPitchPos.z );
		pitchAdjustment.In_Place_Pre_Rotate_Y(-turretPitch);
		pitchAdjustment.Translate( -turretPitchPos.x, -turretPitchPos.y, -turretPitchPos.z );

		turnAdjustment.Translate( turretRotPos.x, turretRotPos.y, turretRotPos.z );
		turnAdjustment.In_Place_Pre_Rotate_Z(turretAngle);
		turnAdjustment.Translate( -turretRotPos.x, -turretRotPos.y, -turretRotPos.z );

#ifdef ALLOW_TEMPORARIES
		attachTransform = turnAdjustment * pitchAdjustment * attachTransform;
#else
		Matrix3D tmp = attachTransform;
		attachTransform.mul(turnAdjustment, pitchAdjustment);
		attachTransform.postMul(tmp);
#endif
	}

//#if defined(RTS_DEBUG)
//  Real muzzleHeight = attachTransform.Get_Z_Translation();
//  DEBUG_ASSERTCRASH( muzzleHeight > 0.001f, ("YOUR TURRET HAS A VERY LOW PROJECTILE LAUNCH POSITION, BUT FOUND A VALID BONE. DID YOU PICK THE WRONG ONE? %s", launcher->getTemplate()->getName().str()));
//#endif

  launcher->convertBonePosToWorldPos(nullptr, &attachTransform, nullptr, &worldTransform);

	Vector3 tmp = worldTransform.Get_Translation();
	worldPos.x = tmp.X;
	worldPos.y = tmp.Y;
	worldPos.z = tmp.Z;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void Weapon::positionProjectileForLaunch(
	Object* projectile,
	const Object* launcher,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	Bool redirectExperience
)
{
	//CRCDEBUG_LOG(("Weapon::positionProjectileForLaunch() for %s from %s",
		//DescribeObject(projectile).str(), DescribeObject(launcher).str()));

	// if our launch vehicle is gone, destroy ourselves
	if (launcher == nullptr)
	{
		TheGameLogic->destroyObject( projectile );
		return;
	}

	Matrix3D worldTransform(true);
	Coord3D worldPos;

	Weapon::calcProjectileLaunchPosition(launcher, wslot, specificBarrelToUse, worldTransform, worldPos);

	TheGameLogic->setDrawableHidden(projectile->getID(), FALSE);
	projectile->setTransformMatrix(&worldTransform);
	projectile->setPosition(&worldPos);
	if (redirectExperience)
		projectile->getExperienceTracker()->setExperienceSink(launcher->getID());

	const PhysicsBehavior* launcherPhys = launcher->getPhysics();
	PhysicsBehavior* missilePhys = projectile->getPhysics();
	if (launcherPhys && missilePhys)
	{
		launcherPhys->transferVelocityTo(missilePhys);
		missilePhys->setIgnoreCollisionsWith(launcher);
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Weapon::getFiringLineOfSightOrigin(const Object* source, Coord3D& origin) const
{
	//GS 1-6-03
	// Sorry, but we have to simplify this.  If we take the actual projectile launch pos, then
	// that point can change. Take a Ranger with his gun on his shoulder.  His point is very high so
	// he clears this check and transitions to attacking.  This puts his gun at waist level and
	// now he fails this check so he transitions back.  Our height won't change.
	origin.z += source->getGeometryInfo().getMaxHeightAbovePosition();

/*
	if (m_template->getProjectileTemplate() == nullptr)
	{
		// note that we want to measure from the top of the collision
		// shape, not the bottom! (most objects have eyes a lot closer
		// to their head than their feet. if we have really odd critters
		// with eye-feet, we'll need to change this assumption.)
		origin.z += source->getGeometryInfo().getMaxHeightAbovePosition();
	}
	else
	{
		Matrix3D tmp(true);
		Coord3D launchPos = {0.0f, 0.0f, 0.0f};
		calcProjectileLaunchPosition(source, m_wslot, m_curBarrel, tmp, launchPos);
		origin.x += launchPos.x - source->getPosition()->x;
		origin.y += launchPos.y - source->getPosition()->y;
		origin.z += launchPos.z - source->getPosition()->z;
	}
*/
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool Weapon::isClearFiringLineOfSightTerrain(const Object* source, const Object* victim) const
{
	Coord3D origin;
	origin = *source->getPosition();
	//CRCDEBUG_LOG(("Weapon::isClearFiringLineOfSightTerrain(Object) for %s", DescribeObject(source).str()));
	//DUMPCOORD3D(&origin);
	getFiringLineOfSightOrigin(source, origin);
	Coord3D victimPos;
	victim->getGeometryInfo().getCenterPosition( *victim->getPosition(), victimPos );
	//CRCDEBUG_LOG(("Weapon::isClearFiringLineOfSightTerrain() - victimPos is (%g,%g,%g) (%X,%X,%X)",
	//	victimPos.x, victimPos.y, victimPos.z,
	//	AS_INT(victimPos.x),AS_INT(victimPos.y),AS_INT(victimPos.z)));
	return ThePartitionManager->isClearLineOfSightTerrain(nullptr, origin, nullptr, victimPos);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool Weapon::isClearFiringLineOfSightTerrain(const Object* source, const Coord3D& victimPos) const
{
	Coord3D origin;
	origin = *source->getPosition();
	//CRCDEBUG_LOG(("Weapon::isClearFiringLineOfSightTerrain(Coord3D) for %s", DescribeObject(source).str()));
	//DUMPCOORD3D(&origin);
	getFiringLineOfSightOrigin(source, origin);
	return ThePartitionManager->isClearLineOfSightTerrain(nullptr, origin, nullptr, victimPos);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** Determine whether if source was at goalPos whether it would have clear line of sight. */
Bool Weapon::isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Object* victim) const
{
	Coord3D origin=goalPos;
	//CRCDEBUG_LOG(("Weapon::isClearGoalFiringLineOfSightTerrain(Object) for %s", DescribeObject(source).str()));
	//DUMPCOORD3D(&origin);
	getFiringLineOfSightOrigin(source, origin);
	Coord3D victimPos;
	victim->getGeometryInfo().getCenterPosition( *victim->getPosition(), victimPos );
	return ThePartitionManager->isClearLineOfSightTerrain(nullptr, origin, nullptr, victimPos);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** Determine whether if source was at goalPos whether it would have clear line of sight. */
Bool Weapon::isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Coord3D& victimPos) const
{
	Coord3D origin=goalPos;
	//CRCDEBUG_LOG(("Weapon::isClearGoalFiringLineOfSightTerrain(Coord3D) for %s", DescribeObject(source).str()));
	//DUMPCOORD3D(&origin);
	getFiringLineOfSightOrigin(source, origin);
	//CRCDEBUG_LOG(("Weapon::isClearFiringLineOfSightTerrain() - victimPos is (%g,%g,%g) (%X,%X,%X)",
	//	victimPos.x, victimPos.y, victimPos.z,
	//	AS_INT(victimPos.x),AS_INT(victimPos.y),AS_INT(victimPos.z)));
	return ThePartitionManager->isClearLineOfSightTerrain(nullptr, origin, nullptr, victimPos);
}

//-------------------------------------------------------------------------------------------------
//Kris: Patch 1.01 - November 10, 2003
//This function was added to transfer key weapon stats for Jarmen Kell to and from the bike for
//the sniper attack, so he can share the stats.
//-------------------------------------------------------------------------------------------------
void Weapon::transferNextShotStatsFrom( const Weapon &weapon )
{
	m_whenWeCanFireAgain = weapon.getPossibleNextShotFrame();
	m_whenLastReloadStarted = weapon.getLastReloadStartedFrame();
	m_status = weapon.getStatus();
	m_lastFireOrigin = weapon.m_lastFireOrigin;
}


// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Weapon::crc( Xfer *xfer )
{
	crcLinearTarget(xfer);
	xferRetailBlocks(xfer, TRUE);
#ifdef DEBUG_CRC
	AsciiString logString;
	AsciiString tmp;
	Bool doLogging = g_logObjectCRCs;
	if (doLogging)
	{
		tmp.format("CRC of weapon %s: ", m_template->getName().str());
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	AsciiString tmplName = m_template->getName();
	xfer->xferAsciiString(&tmplName);

	// slot
	xfer->xferUser( &m_wslot, sizeof( WeaponSlotType ) );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_wslot %d ", m_wslot);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// status
	/*
	xfer->xferUser( &m_status, sizeof( WeaponStatus ) );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_status %d ", m_status);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC
	*/

	// ammo
	xfer->xferUnsignedInt( &m_ammoInClip );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_ammoInClip %d ", m_ammoInClip);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// when can fire again
	xfer->xferUnsignedInt( &m_whenWeCanFireAgain );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_whenWeCanFireAgain %d ", m_whenWeCanFireAgain);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// when pre attack finished
	xfer->xferUnsignedInt( &m_whenPreAttackFinished );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_whenPreAttackFinished %d ", m_whenPreAttackFinished);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// when last reload started
	xfer->xferUnsignedInt( &m_whenLastReloadStarted );
	xfer->xferBool(&m_hasLastFirePosition);
	xfer->xferObjectID(&m_lastShotTarget);
	xfer->xferCoord3D(&m_lastFireSourcePos);
	xfer->xferCoord3D(&m_lastFireTargetPos);
	xfer->xferBool(&m_hasPreFireAimPos);
	xfer->xferObjectID(&m_preFireAimTarget);
	xfer->xferCoord3D(&m_preFireAimPos);
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_whenLastReloadStarted %d ", m_whenLastReloadStarted);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// last fire frame
	xfer->xferUnsignedInt( &m_lastFireFrame );
	xfer->xferUser(&m_lastFireOrigin, sizeof(m_lastFireOrigin));
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_lastFireFrame %d ", m_lastFireFrame);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// projectile stream object
	xfer->xferObjectID( &m_projectileStreamID );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("projectileStreamID %d ", m_projectileStreamID);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// laser object (defunct)
	ObjectID laserIDUnused = INVALID_ID;
	xfer->xferObjectID( &laserIDUnused );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("laserID %d ", laserIDUnused);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// max shot count
	xfer->xferInt( &m_maxShotCount );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_maxShotCount %d ", m_maxShotCount);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// current barrel
	xfer->xferInt( &m_curBarrel );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_curBarrel %d ", m_curBarrel);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// num shots for current barrel
	xfer->xferInt( &m_numShotsForCurBarrel );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_numShotsForCurBarrel %d ", m_numShotsForCurBarrel);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// scatter targets unused
	UnsignedShort scatterCount = m_scatterTargetsUnused.size();
	xfer->xferUnsignedShort( &scatterCount );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("scatterCount %d ", scatterCount);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	Int intData;

	std::vector< Int >::const_iterator it;

	for( it = m_scatterTargetsUnused.begin(); it != m_scatterTargetsUnused.end(); ++it )
	{

		intData = *it;
		xfer->xferInt( &intData );
#ifdef DEBUG_CRC
		if (doLogging)
		{
			tmp.format("%d ", intData);
			logString.concat(tmp);
		}
#endif // DEBUG_CRC

	}

	// pitch limited
	xfer->xferBool( &m_pitchLimited );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_pitchLimited %d ", m_pitchLimited);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC

	// leech weapon range active
	xfer->xferBool( &m_leechWeaponRangeActive );
#ifdef DEBUG_CRC
	if (doLogging)
	{
		tmp.format("m_leechWeaponRangeActive %d ", m_leechWeaponRangeActive);
		logString.concat(tmp);
	}
#endif // DEBUG_CRC


#ifdef DEBUG_CRC
	if (doLogging)
	{
		CRCDEBUG_LOG(("%s", logString.str()));
	}
#endif // DEBUG_CRC

}

// ------------------------------------------------------------------------------------------------
/** Xfer
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void Weapon::crcLinearTarget(Xfer* xfer) const
{
	if (!m_template->m_linearTargets.empty())
	{
		UnsignedInt index = m_linearTargetIndex;
		xfer->xferUnsignedInt(&index);
	}
}

void Weapon::xfer( Xfer *xfer )
{
	// version
	const XferVersion currentVersion = 5;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	if (version >= 2)
	{
		AsciiString tmplName = m_template->getName();
		xfer->xferAsciiString(&tmplName);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_template = TheWeaponStore->findWeaponTemplate(tmplName);
			if (m_template == nullptr)
				throw INI_INVALID_DATA;
		}
	}

	// slot
	xfer->xferUser( &m_wslot, sizeof( WeaponSlotType ) );

	// status
	xfer->xferUser( &m_status, sizeof( WeaponStatus ) );

	// ammo
	xfer->xferUnsignedInt( &m_ammoInClip );

	// when can fire again
	xfer->xferUnsignedInt( &m_whenWeCanFireAgain );

	// when pre attack finished
	xfer->xferUnsignedInt( &m_whenPreAttackFinished );

	// when last reload started
	xfer->xferUnsignedInt( &m_whenLastReloadStarted );

	// last fire frame
	xfer->xferUnsignedInt( &m_lastFireFrame );
	xfer->xferUser(&m_lastFireOrigin, sizeof(m_lastFireOrigin));

	// suspendFXFrame, this affects client only
	if ( version >= 3 )
		xfer->xferUnsignedInt( &m_suspendFXFrame );
	else
		m_suspendFXFrame = 0;

	// projectile stream object
	xfer->xferObjectID( &m_projectileStreamID );

	// laser object
	ObjectID laserIDUnused = INVALID_ID;
	xfer->xferObjectID( &laserIDUnused );

	// max shot count
	xfer->xferInt( &m_maxShotCount );

	// current barrel
	xfer->xferInt( &m_curBarrel );

	// num shots for current barrel
	xfer->xferInt( &m_numShotsForCurBarrel );

	// scatter targets unused
	UnsignedShort scatterCount = m_scatterTargetsUnused.size();
	xfer->xferUnsignedShort( &scatterCount );
	Int intData;
	if( xfer->getXferMode() == XFER_SAVE )
	{
		std::vector< Int >::const_iterator it;

		for( it = m_scatterTargetsUnused.begin(); it != m_scatterTargetsUnused.end(); ++it )
		{

			intData = *it;
			xfer->xferInt( &intData );

		}

	}
	else
	{

		// sanity, the scatter targets must be empty
		m_scatterTargetsUnused.clear();

		for( UnsignedShort i = 0; i < scatterCount; ++i )
		{

			xfer->xferInt( &intData );
			m_scatterTargetsUnused.push_back( intData );

		}

	}

	// pitch limited
	xfer->xferBool( &m_pitchLimited );

	// leech weapon range active
	xfer->xferBool( &m_leechWeaponRangeActive );

	if (version >= 4)
		xfer->xferUnsignedInt(&m_linearTargetIndex);
	if (version < 4 || m_linearTargetIndex >= m_template->m_linearTargets.size())
		m_linearTargetIndex = 0;
	xferRetailBlocks(xfer, version >= 5);
}

void Weapon::xferRetailBlocks(Xfer* xfer, Bool present)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	if (!loading && !m_whenFollowThroughFinished && !m_hasLastFirePosition && m_lastShotTarget == INVALID_ID &&
		!m_hasPreFireAimPos)
	{
		RetailSaveBlocks::transferSection<Xfer>(xfer, FALSE, present, {});
		return;
	}
	RetailSaveBlocks::transferSection<Xfer>(xfer, loading, present, {
		{"last-shot-target", [this](Xfer* x) { x->xferObjectID(&m_lastShotTarget); },
			[this] { m_lastShotTarget = INVALID_ID; }},
		{"set-change", [this](Xfer* x) { x->xferUnsignedInt(&m_setChangeFrame); },
			[this] { m_setChangeFrame = 0; }},
		{"follow-through", [this](Xfer* x) { x->xferUnsignedInt(&m_whenFollowThroughFinished); },
			[this] { m_whenFollowThroughFinished = 0; }},
		{"last-fire-position", [this](Xfer* x) {
			x->xferBool(&m_hasLastFirePosition);
			x->xferCoord3D(&m_lastFireSourcePos);
			x->xferCoord3D(&m_lastFireTargetPos);
		}, [this] {
			m_hasLastFirePosition = FALSE;
			m_lastFireSourcePos.zero();
			m_lastFireTargetPos.zero();
		}},
		{"pre-fire-aim", [this](Xfer* x) {
			x->xferBool(&m_hasPreFireAimPos);
			x->xferObjectID(&m_preFireAimTarget);
			x->xferCoord3D(&m_preFireAimPos);
		}, [this] {
			clearPreFireAimPosition();
		}}
	});
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void Weapon::loadPostProcess()
{
	if( m_projectileStreamID != INVALID_ID )
	{
		Object* projectileStream = TheGameLogic->findObjectByID( m_projectileStreamID );
		if( projectileStream == nullptr )
		{
			m_projectileStreamID = INVALID_ID;
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
void WeaponBonus::xfer(Xfer* xfer)
{
	for (Real& field : m_field)
		xfer->xferReal(&field);
	xfer->xferReal(&m_nuggetDamageAdd);
	xfer->xferReal(&m_nuggetDamageMultiplier);
	xfer->xferReal(&m_nuggetSpellMultiplier);
}

void WeaponBonus::appendBonuses(WeaponBonus& bonus) const
{
	for (int f = 0; f < WeaponBonus::FIELD_COUNT; ++f)
	{
		bonus.m_field[f] += this->m_field[f] - 1.0f;
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponBonusSet::parseWeaponBonusSet(INI* ini, void* /*instance*/, void* store, const void* /*userData*/)
{
	WeaponBonusSet* self = (WeaponBonusSet*)store;
	self->parseWeaponBonusSet(ini);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void WeaponBonusSet::parseWeaponBonusSetPtr(INI* ini, void* /*instance*/, void* store, const void* /*userData*/)
{
	WeaponBonusSet** selfPtr = (WeaponBonusSet**)store;
	(*selfPtr)->parseWeaponBonusSet(ini);
}

//-------------------------------------------------------------------------------------------------
void WeaponBonusSet::parseWeaponBonusSet(INI* ini)
{
	WeaponBonusConditionType wb = (WeaponBonusConditionType)INI::scanIndexList(ini->getNextToken(), TheWeaponBonusNames);
	WeaponBonus::Field wf = (WeaponBonus::Field)INI::scanIndexList(ini->getNextToken(), TheWeaponBonusFieldNames);
	m_bonus[wb].setField(wf, INI::scanPercentToReal(ini->getNextToken()));
}

//-------------------------------------------------------------------------------------------------
void WeaponBonusSet::appendBonuses(WeaponBonusConditionFlags flags, WeaponBonus& bonus) const
{
	if (flags == 0)
		return;	// my, that was easy

	for (int i = 0; i < WEAPONBONUSCONDITION_COUNT; ++i)
	{
		if ((flags & (1 << i)) == 0)
			continue;

		this->m_bonus[i].appendBonuses(bonus);
	}
}

namespace
{
using RetailRegistryDump::DecodedField;
using RetailRegistryDump::parserAddress;
using RetailRegistryDump::stored;

template <class Source, class Text>
DecodedField dumpVeterancyNames(const unsigned char* field, Text text)
{
	std::vector<std::string> names;
	bool any = false;
	for (Int level = LEVEL_FIRST; level <= LEVEL_LAST; ++level)
	{
		names.push_back(text(reinterpret_cast<const Source*>(field)[level]));
		any = any || !names.back().empty();
	}
	return { any ? RetailRegistryDump::listText(names, ';') : std::string() };
}

DecodedField dumpVeterancyParticles(const unsigned char* field, const void*, const unsigned char*)
{
	return dumpVeterancyNames<const ParticleSystemTemplate*>(field, [](const ParticleSystemTemplate* system) { return system ? std::string(system->getName().str()) : std::string(); });
}

DecodedField dumpVeterancyEffects(const unsigned char* field, const void*, const unsigned char*)
{
	return dumpVeterancyNames<const FXList*>(field, [](const FXList* effect) {
		if (!effect)
			return std::string();
		return RetailRegistryDump::decodeWith(parserAddress(INI::parseFXList), reinterpret_cast<const unsigned char*>(&effect), nullptr, nullptr).value;
	});
}

DecodedField dumpVeterancyStrings(const unsigned char* field, const void*, const unsigned char*)
{
	return dumpVeterancyNames<AsciiString>(field, [](const AsciiString& name) { return std::string(name.str()); });
}

const RetailRegistryDump::Registration kDumpAllVetPSys(parserAddress(parseAllVetLevelsPSys), "name_ref:PSys", dumpVeterancyParticles);
const RetailRegistryDump::Registration kDumpPerVetPSys(parserAddress(parsePerVetLevelPSys), "name_ref:PSys", dumpVeterancyParticles);
const RetailRegistryDump::Registration kDumpAllVetFXList(parserAddress(parseAllVetLevelsFXList), "name_ref:FXList", dumpVeterancyEffects);
const RetailRegistryDump::Registration kDumpPerVetFXList(parserAddress(parsePerVetLevelFXList), "name_ref:FXList", dumpVeterancyEffects);
const RetailRegistryDump::Registration kDumpAllVetAsciiString(parserAddress(parseAllVetLevelsAsciiString), "name_ref:AsciiString", dumpVeterancyStrings);
const RetailRegistryDump::Registration kDumpPerVetAsciiString(parserAddress(parsePerVetLevelAsciiString), "name_ref:AsciiString", dumpVeterancyStrings);
}
