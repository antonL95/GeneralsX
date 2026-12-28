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

// AIUpdate.cpp //
// Implementation of generic AI mechanisms
// Author: Michael S. Booth, 2001-2002
// Subsequently : John Ahlquist 2002 and a cast of thousands.

#include "PreRTS.h"

#include <optional>
#include <utility>

#define DEFINE_LOCOMOTORSET_NAMES					// for TheLocomotorSetNames[]
#define DEFINE_AUTOACQUIRE_NAMES

#include "Common/ActionManager.h"
#include "Common/GameState.h"
#include "Common/CRCDebug.h"
#include "Common/GlobalData.h"
#include "Common/ModuleFactory.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/RotwkDuration.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/RetailFileLayers.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/PerfTimer.h"
#include "Common/UnitTimings.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"

#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"  // useful for printing quick debug strings when we need to

#include "Common/RetailAIKindOf.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/AttackRetaliationRules.h"
#include "GameLogic/BuildingReachRules.h"
#include "GameLogic/RetailProbeWorldFormat.h"
#include "GameLogic/RetailSkirmishProbe.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RotwkAbilityModules.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RetailDetectionModules.h"
#include "GameLogic/Module/RetailGate.h"
#include "GameLogic/HordeMelee.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Module/RotwkModifierModules.h"
#include "Common/AttributeModifierRules.h"
#include "GameLogic/Module/RotwkParseOnlyModules.h"
#include "GameLogic/Module/RunOffMapBehavior.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/GuardExitRequests.h"
#include "GameLogic/PatrolExitYieldRules.h"
#include "GameLogic/Module/SpawnBehavior.h"

#include "GameLogic/PartitionManager.h"
#include "GameLogic/LuaScriptEngine.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TurretAI.h"
#include "GameLogic/Weapon.h"
#include "Common/Radar.h"									// For TheRadar
#include "GameLogic/GameLogic.h"
#include "GameLogic/GoalReservationRules.h"

#define SLEEPY_AI


//-------------------------------------------------------------------------------------------------
AIUpdateModuleData::AIUpdateModuleData()
{
	//m_locomotorTemplates	-- nothing to do
	for (int i = 0; i < MAX_TURRETS; i++)
		m_turretData[i] = nullptr;
	m_autoAcquireEnemiesWhenIdle = 0;
	m_moodAttackCheckRate = LOGICFRAMES_PER_SECOND * 2;

  m_forbidPlayerCommands = FALSE;
	m_turretsLinked = FALSE;
}

//-------------------------------------------------------------------------------------------------
AIUpdateModuleData::~AIUpdateModuleData()
{
	for (int i = 0; i < MAX_TURRETS; i++)
	{
		if (m_turretData[i])
		{
			TurretAIData* td = const_cast<TurretAIData*>(m_turretData[i]);
			deleteInstance(td);
		}
	}
}

//-------------------------------------------------------------------------------------------------
const LocomotorTemplateVector* AIUpdateModuleData::findLocomotorTemplateVector(LocomotorSetType t) const
{
	if (m_locomotorTemplates.empty())
		return nullptr;

  LocomotorTemplateMap::const_iterator it = m_locomotorTemplates.find(t);
  if (it == m_locomotorTemplates.end())
	{
		return nullptr;
	}
	else
	{
		return &(*it).second;
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  ModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "Turret",											AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[0]) },
		{ "AltTurret",									AIUpdateModuleData::parseTurret,	nullptr, offsetof(AIUpdateModuleData, m_turretData[1]) },
		{ "AutoAcquireEnemiesWhenIdle", INI::parseBitString32, TheAutoAcquireEnemiesNames, offsetof(AIUpdateModuleData, m_autoAcquireEnemiesWhenIdle) },
		{ "MoodAttackCheckRate",				INI::parseDurationUnsignedInt,		nullptr, offsetof(AIUpdateModuleData, m_moodAttackCheckRate) },
    { "ForbidPlayerCommands",				INI::parseBool,										nullptr, offsetof(AIUpdateModuleData, m_forbidPlayerCommands) },
    { "TurretsLinked",							INI::parseBool,										nullptr, offsetof( AIUpdateModuleData, m_turretsLinked ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
	{
		static const FieldParse rotwkFields[] =
		{
			{ "AILuaEventsList", INI::parseAsciiString, nullptr, offsetof(AIUpdateModuleData, m_luaEventsList) },
			{ "AttackPriority", INI::parseAsciiString, nullptr, offsetof(AIUpdateModuleData, m_attackPriority) },
			{ "MinCowerTime", INI::parseDurationUnsignedInt, nullptr, offsetof(AIUpdateModuleData, m_minCowerTime) },
			{ "MaxCowerTime", INI::parseDurationUnsignedInt, nullptr, offsetof(AIUpdateModuleData, m_maxCowerTime) },
			{ "BurningDeathTime", INI::parseDurationUnsignedInt, nullptr, offsetof(AIUpdateModuleData, m_burningDeathTime) },
			{ "RampageTime", INI::parseDurationUnsignedInt, nullptr, offsetof(AIUpdateModuleData, m_rampageTime) },
			{ "RampageRequiresAflame", INI::parseBool, nullptr, offsetof(AIUpdateModuleData, m_rampageRequiresAflame) },
			{ "TimeToEjectPassengersOnRampage", INI::parseDurationUnsignedInt, nullptr, offsetof(AIUpdateModuleData, m_timeToEjectPassengersOnRampage) },
			{ "HoldGroundCloseRangeDistance", INI::parseReal, nullptr, offsetof(AIUpdateModuleData, m_holdGroundCloseRangeDistance) },
			{ "StopChaseDistance", INI::parseReal, nullptr, offsetof(AIUpdateModuleData, m_stopChaseDistance) },
			{ "StandGround", INI::parseBool, nullptr, offsetof(AIUpdateModuleData, m_standGround) },
			{ "FadeOnPortals", INI::parseBool, nullptr, offsetof(AIUpdateModuleData, m_fadeOnPortals) },
			{ "CanAttackWhileContained", INI::parseBool, nullptr, offsetof(AIUpdateModuleData, m_canAttackWhileContained) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add(rotwkFields);
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::parseTurret(INI* ini, void *instance, void * store, const void* /*userData*/)
{
	if (*(TurretAIData**)store)
	{
		DEBUG_CRASH(("Only one turret to a customer, for now"));
		throw INI_INVALID_DATA;
	}

	TurretAIData* td = newInstance(TurretAIData);
	ini->initFromINIMultiProc(td, td->buildFieldParse);
	*(TurretAIData**)store = td;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AIUpdateModuleData::parseLocomotorSet(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	ThingTemplate *tt = (ThingTemplate *)instance;
	AIUpdateModuleData *self = tt->friend_getAIModuleInfo();
	if (!self)
	{
		DEBUG_CRASH( ("Attempted to specify a locomotor for object %s without an AIUpdate block.", tt->getName().str() ) );
		throw INI_INVALID_DATA;
	}

	LocomotorSetType set = (LocomotorSetType)INI::scanIndexList(ini->getNextToken(), TheLocomotorSetNames);
	if (!self->m_locomotorTemplates[set].empty())
	{
		if (ini->getLoadType() != INI_LOAD_CREATE_OVERRIDES)
		{
			DEBUG_CRASH(("re-specifying a LocomotorSet is no longer allowed"));
			throw INI_INVALID_DATA;
		}
	}

	self->m_locomotorTemplates[set].clear();
	for (const char* token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
	{
		if (!*token || stricmp(token, "None") == 0)
			continue;

		NameKeyType locoKey = NAMEKEY(token);
		const LocomotorTemplate* lt = TheLocomotorStore->findLocomotorTemplate(locoKey);
		if (!lt)
		{
			DEBUG_CRASH(("Locomotor %s not found!",token));
			throw INI_INVALID_DATA;
		}
		self->m_locomotorTemplates[set].push_back(lt);
	}
}

Int AIUpdateModuleData::findLocomotorSetType(const AsciiString& name)
{
	for (Int i = 0; TheLocomotorSetNames[i]; ++i)
	{
		if (name.compareNoCase(TheLocomotorSetNames[i]) == 0)
			return i;
	}
	if (name.compareNoCase("SET_MOUNTED") == 0)
		return LOCOMOTORSET_MOUNTED;
	if (name.compareNoCase("SET_ENRAGED") == 0)
		return LOCOMOTORSET_ENRAGED;
	if (name.compareNoCase("SET_BURNINGDEATH") == 0)
		return LOCOMOTORSET_BURNINGDEATH;
	if (name.compareNoCase("SET_COMBO") == 0)
		return LOCOMOTORSET_COMBO;
	if (name.compareNoCase("SET_CONTAINED") == 0)
		return LOCOMOTORSET_CONTAINED;
	if (name.compareNoCase("SET_SCARED") == 0)
		return LOCOMOTORSET_SCARED;
	return -1;
}

//-------------------------------------------------------------------------------------------------
// subclasses may want to override this, to use a subclass of AIStateMachine.
AIStateMachine* AIUpdateInterface::makeStateMachine()
{
	return newInstance(AIStateMachine)( getObject(), "AIUpdateInterfaceMachine");
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
AIUpdateInterface::AIUpdateInterface( Thing *thing, const ModuleData* moduleData ) :
	UpdateModule( thing, moduleData )
{
	int i;

	m_priorWaypointID = 0xfacade;
	m_currentWaypointID	= 0xfacade;
	m_stateMachine = nullptr;
	m_nextEnemyScanTime = 0;
	m_currentVictimID = INVALID_ID;
	m_desiredSpeed = FAST_AS_POSSIBLE;
	m_lastCommandSource = CMD_FROM_AI;
	m_guardMode = GUARDMODE_NORMAL;
	m_guardTargetType[0] = m_guardTargetType[1] = GUARDTARGET_NONE;
	m_locationToGuard.zero();
	m_objectToGuard = INVALID_ID;
	m_areaToGuard = nullptr;
	m_attackInfo = nullptr;
	m_waypointCount = 0;
	m_waypointIndex = 0;
	m_completedWaypoint = nullptr;
	m_path = nullptr;
	m_requestedVictimID = INVALID_ID;
	m_requestedDestination.zero();
	m_requestedDestination2.zero();
	m_pathTimestamp = 0;
	m_ignoreObstacleID = INVALID_ID;
	m_pathExtraDistance = 0;
	m_pathfindGoalCell.x = m_pathfindGoalCell.y = -1;
	m_pathfindCurCell.x = m_pathfindCurCell.y = -1;
	m_blockedFrames = 0;
	m_curMaxBlockedSpeed = 0;
	m_bumpSpeedLimit = FAST_AS_POSSIBLE;
	m_ignoreCollisionsUntil = 0;
	m_queueForPathFrame = 0;
	m_finalPosition.zero();
	m_repulsor1 = INVALID_ID;
	m_repulsor2 = INVALID_ID;
	m_nextGoalPathIndex = -1;
	m_moveOutOfWay1 = INVALID_ID;
	m_moveOutOfWay2 = INVALID_ID;
	m_locomotorSet.clear();
	m_curLocomotor = nullptr;
	m_curLocomotorSet = LOCOMOTORSET_INVALID;
	m_locomotorGoalType = NONE;
	m_locomotorGoalData.zero();
	for (i = 0; i < MAX_TURRETS; i++)
		m_turretAI[i] = nullptr;
	m_turretSyncFlag = TURRET_INVALID;
	m_attitude = ATTITUDE_NORMAL;
	m_nextMoodCheckTime = 0;
	m_crateCreated = INVALID_ID;
	m_tmpInt = 0;
	m_doFinalPosition = FALSE;
	m_waitingForPath = FALSE;
	m_isAttackPath = FALSE;
	m_isFinalGoal = FALSE;
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	m_movementComplete = FALSE;
	m_isMoving = FALSE;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	m_upgradedLocomotors = FALSE;
	m_canPathThroughUnits = FALSE;
	m_randomlyOffsetMoodCheck = FALSE;
	m_isAiDead = FALSE;
	m_isRecruitable = TRUE; // Things default to being recruitable.
	m_executingWaypointQueue = FALSE;
	m_retryPath = FALSE;
	m_isInUpdate = FALSE;
	m_fixLocoInPostProcess = FALSE;

	// ---------------------------------------------

	for (i = 0; i < MAX_TURRETS; i++)
	{
		if (getAIUpdateModuleData()->m_turretData[i])
		{
			m_turretAI[i] = newInstance(TurretAI)(getObject(), getAIUpdateModuleData()->m_turretData[i], (WhichTurretType)i);
		}
	}

	chooseLocomotorSet(LOCOMOTORSET_NORMAL);

#ifdef SLEEPY_AI
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
#endif
}

//=============================================================================
void AIUpdateInterface::setGoalPositionClipped(const Coord3D* in, CommandSourceType cmdSource)
{
	if (in)
	{
		Coord3D tmp  = *in;
		if (cmdSource == CMD_FROM_PLAYER)
		{
			Real fudge = TheGlobalData->m_partitionCellSize * 0.5f;
			if (getObject()->isKindOf(KINDOF_AIRCRAFT) && getObject()->isSignificantlyAboveTerrain() && m_curLocomotor != nullptr)
			{
				// aircraft must stay further away from the map edges, to prevent getting "lost"
				fudge = max(fudge, m_curLocomotor->getPreferredHeight());
			}
			Region3D mapRegion;
			TheTerrainLogic->getExtent( &mapRegion );
			if (tmp.x < mapRegion.lo.x + fudge)
			{
				tmp.x = mapRegion.lo.x + fudge;
			}
			if (tmp.x > mapRegion.hi.x - fudge)
			{
				tmp.x = mapRegion.hi.x - fudge;
			}
			if (tmp.y < mapRegion.lo.y + fudge)
			{
				tmp.y = mapRegion.lo.y + fudge;
			}
			if (tmp.y > mapRegion.hi.y - fudge)
			{
				tmp.y = mapRegion.hi.y - fudge;
			}
		}
		getStateMachine()->setGoalPosition(&tmp);
	}
	else
	{
		getStateMachine()->setGoalPosition(nullptr);
	}
}

void AIUpdateInterface::doPathfind( PathfindServicesInterface *pathfinder )
{
	if (!m_waitingForPath) {
		return;
	}
	//CRCDEBUG_LOG(("AIUpdateInterface::doPathfind() for object %d", getObject()->getID()));
	m_waitingForPath = FALSE;
	if (m_retailPlannerOrderActive && isDoingGroundMovement())
		m_retailPlannerPathRevision = TheAI->pathfinder()->getRetailRouteRevision();
	if (m_isSafePath) {
		destroyPath();
		Coord3D pos1, pos2;
		pos1.set(-1000,-1000,0);
		Object *repulsor = TheGameLogic->findObjectByID(m_repulsor1);
		if (repulsor) {
			pos1 = *repulsor->getPosition();
		}
		pos2 = pos1;
		repulsor = TheGameLogic->findObjectByID(m_repulsor2);
		if (repulsor) {
			pos2 = *repulsor->getPosition();
		}
		m_path = pathfinder->findSafePath(getObject(), m_locomotorSet,
			getObject()->getPosition(),
			&pos1, 	&pos2,
			getObject()->getVisionRange() + TheAI->getAiData()->m_repulsedDistance);
		return;
	}
	if (m_isApproachPath & !isDoingGroundMovement()) {
		m_isApproachPath = false;
	}
	if (m_isApproachPath) {
		destroyPath();
		m_path = pathfinder->findClosestPath(getObject(), m_locomotorSet, getObject()->getPosition(),
			&m_requestedDestination, m_isBlockedAndStuck, 0.2f, FALSE );
		if (isDoingGroundMovement() && getPath()) {
			TheAI->pathfinder()->updateGoal(getObject(), getPath()->getLastNode()->getPosition(),
				getPath()->getLastNode()->getLayer());
		}
		return;
	}
	if (m_isAttackPath) {
		Object *victim = nullptr;
		if (m_requestedVictimID != INVALID_ID) {
			victim = TheGameLogic->findObjectByID(m_requestedVictimID);
		}
		if (computeAttackPath(pathfinder, victim, &m_requestedDestination))	{
			if (getPath()) {
				TheAI->pathfinder()->updateGoal(getObject(), getPath()->getLastNode()->getPosition(),
					getPath()->getLastNode()->getLayer());
			}
			//CRCDEBUG_LOG(("AIUpdateInterface::doPathfind() - m_isAttackPath = TRUE after computeAttackPath"));
			m_isAttackPath = TRUE;
			return;
		}
		//CRCDEBUG_LOG(("AIUpdateInterface::doPathfind() - m_isAttackPath = FALSE after computeAttackPath()"));
		m_isAttackPath = FALSE;
		if (victim) {
			m_requestedDestination = *victim->getPosition();
			TheAI->pathfinder()->adjustToPossibleDestination(getObject(), getLocomotorSet(), &m_requestedDestination);
			ignoreObstacle(victim);
		}
	}
	computePath(pathfinder, &m_requestedDestination);
	if (m_isFinalGoal && isDoingGroundMovement() && getPath()) {
		Coord3D claim = *getPath()->getLastNode()->getPosition();
		if (const auto* hordeAI = dynamic_cast<const HordeAIUpdate*>(this))
			hordeAI->claimCellOfRestEnd(claim);
		TheAI->pathfinder()->updateGoal(getObject(), &claim, getPath()->getLastNode()->getLayer());
	}
	if (m_queueForPathFrame > TheGameLogic->getFrame()) {
		m_waitingForPath = TRUE;
	}
#ifdef SLEEPY_AI
	// if we're no longer waiting for a path, make sure we wake up right away!
	if (!m_waitingForPath)
	{
		wakeUpNow();
	}
#endif
}

/* Requests a path to be found.  Note that if it is possible to do it without having to use the
pathfinder (air units just move point to point) it generates the path immediately.  Otherwise the path
will be processed when we get to the front of the pathfind queue. jba */
//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::requestPath( Coord3D *destination, Bool isFinalGoal )
{

	if (m_locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
	}

	//DEBUG_LOG(("Request Frame %d, obj %s %x", TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(), getObject()));
	m_requestedDestination = *destination;
	m_isFinalGoal = isFinalGoal;
	CRCDEBUG_LOG(("AIUpdateInterface::requestPath() - m_isAttackPath = FALSE for object %d", getObject()->getID()));
	m_isAttackPath = FALSE;
	m_requestedVictimID = INVALID_ID;
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	if (isFollowingRetailGroupRoute() && getStateMachine()->getTemporaryState() == INVALID_STATE_ID &&
		!m_isBlockedAndStuck && getObject()->getLayer() == LAYER_GROUND &&
		TheAI->pathfinder()->isMovementSegmentPassable(getObject(), m_locomotorSet.getValidSurfaces(),
			LAYER_GROUND, *getObject()->getPosition(), *destination, FALSE))
	{
		m_waitingForPath = FALSE;
		m_retryPath = FALSE;
		computeQuickPath(destination);
		return;
	}
	if (canComputeQuickPath()) {
		computeQuickPath(destination);
		return;
	}
	m_waitingForPath = TRUE;
	const UnsignedInt repathGuard = std::max(1u, static_cast<UnsignedInt>(LOGICFRAMES_PER_SECOND / 10));
	if (m_pathTimestamp > TheGameLogic->getFrame() - repathGuard) {
		/* Requesting path very quickly.  Can cause a spin. */
		//DEBUG_LOG(("%d Pathfind - repathing in less than 3 frames.  Waiting 1 second",
			//TheGameLogic->getFrame()));
		setQueueForPathTime(LOGICFRAMES_PER_SECOND);
		// See if it has been too soon.
		// jba intense debug
		//DEBUG_LOG(("Info - RePathing very quickly %d, %d.", m_pathTimestamp, TheGameLogic->getFrame()));
		if (m_path && m_isBlockedAndStuck) {
			setIgnoreCollisionTime(2*LOGICFRAMES_PER_SECOND);
			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
		}
		return;
	}
	m_waitingForPath = TheAI->pathfinder()->queueForPath(getObject()->getID());

}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::requestAttackPath( ObjectID victimID, const Coord3D* victimPos )
{
	if (m_locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
	}
	CRCDEBUG_LOG(("AIUpdateInterface::requestAttackPath() - m_isAttackPath = TRUE for object %d", getObject()->getID()));
	m_requestedDestination = *victimPos;
	m_requestedVictimID = victimID;
	m_isAttackPath = TRUE;
	m_isApproachPath = FALSE;
	m_isSafePath = FALSE;
	m_waitingForPath = TRUE;
	const Bool usesRetailFlightPath = getObject()->isAboveTerrain() && canComputeQuickPath();
	if (usesRetailFlightPath && m_queueForPathFrame != 0)
		setQueueForPathTime(0);
	const UnsignedInt repathGuard = std::max(1u, static_cast<UnsignedInt>(LOGICFRAMES_PER_SECOND / 10));
	if (!usesRetailFlightPath && m_pathTimestamp > TheGameLogic->getFrame() - repathGuard) {
		/* Requesting path very quickly.  Can cause a spin. */
		//DEBUG_LOG(("%d Pathfind - repathing in less than 3 frames.  Waiting 2 second",TheGameLogic->getFrame()));
		setQueueForPathTime(2*LOGICFRAMES_PER_SECOND);
		setLocomotorGoalNone();
		return;
	}
	m_waitingForPath = TheAI->pathfinder()->queueForPath(getObject()->getID());
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::requestApproachPath( Coord3D *destination )
{
	if (m_locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
	}
	m_requestedDestination = *destination;
	m_isFinalGoal = TRUE;
	CRCDEBUG_LOG(("AIUpdateInterface::requestApproachPath() - m_isAttackPath = FALSE for object %d", getObject()->getID()));
	m_isAttackPath = FALSE;
	m_requestedVictimID = INVALID_ID;
	m_isApproachPath = TRUE;
	m_isSafePath = FALSE;
	m_waitingForPath = TRUE;
	const UnsignedInt repathGuard = std::max(1u, static_cast<UnsignedInt>(LOGICFRAMES_PER_SECOND / 10));
	if (m_pathTimestamp > TheGameLogic->getFrame() - repathGuard) {
		/* Requesting path very quickly.  Can cause a spin. */
		//DEBUG_LOG(("%d Pathfind - repathing in less than 3 frames.  Waiting 2 second",TheGameLogic->getFrame()));
		setQueueForPathTime(2*LOGICFRAMES_PER_SECOND);
		return;
	}
	m_waitingForPath = TheAI->pathfinder()->queueForPath(getObject()->getID());
}

//-------------------------------------------------------------------------------------------------
// Requests a safe path away from the repulsor.
void AIUpdateInterface::requestSafePath( ObjectID repulsor )
{
	if (repulsor != m_repulsor1) {
		m_repulsor2 = m_repulsor1; // save the prior repulsor.
	}
	m_repulsor1 = repulsor;
	m_isFinalGoal = FALSE;
	CRCDEBUG_LOG(("AIUpdateInterface::requestSafePath() - m_isAttackPath = FALSE for object %d", getObject()->getID()));
	m_isAttackPath = FALSE;
	m_requestedVictimID = INVALID_ID;
	m_isApproachPath = FALSE;
	m_isSafePath = TRUE;
	m_waitingForPath = TRUE;
	const UnsignedInt repathGuard = std::max(1u, static_cast<UnsignedInt>(LOGICFRAMES_PER_SECOND / 10));
	if (m_pathTimestamp > TheGameLogic->getFrame() - repathGuard) {
		/* Requesting path very quickly.  Can cause a spin. */
		//DEBUG_LOG(("%d Pathfind - repathing in less than 3 frames.  Waiting 2 second",TheGameLogic->getFrame()));
		setQueueForPathTime(2*LOGICFRAMES_PER_SECOND);
		return;
	}
	m_waitingForPath = TheAI->pathfinder()->queueForPath(getObject()->getID());
}

enum {WAYPOINT_PATH_LIMIT=1024};
//-------------------------------------------------------------------------------------------------
//
void AIUpdateInterface::setPathFromWaypoint(const Waypoint *way, const Coord2D *offset)
{
	destroyPath();
	m_path = newInstance(Path);
	Coord3D pos = *getObject()->getPosition();
	m_path->prependNode( &pos, LAYER_GROUND );
	m_path->markOptimized();
	int count = 0;
	while (way) {
		Coord3D wayPos = *way->getLocation();
		wayPos.x += offset->x;
		wayPos.y += offset->y;
		if (way->getLink(0) == nullptr) {
			TheAI->pathfinder()->snapPosition(getObject(), &wayPos);
		}
		m_path->appendNode( &wayPos, LAYER_GROUND );
		way = way->getLink(0);
		count++;
		if (count>WAYPOINT_PATH_LIMIT) break;
	}
	m_waitingForPath = FALSE;
	TheAI->pathfinder()->setDebugPath(m_path);
#ifdef SLEEPY_AI
	// if we're no longer waiting for a path, make sure we wake up right away!
	wakeUpNow();
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::onObjectCreated()
{
	// create the behavior state machine.
	// can't do this in the ctor because makeStateMachine is a protected virtual func,
	// and overrides to virtual funcs don't exist in our ctor. (look it up.)
	if (m_stateMachine == nullptr)
	{
		m_stateMachine = makeStateMachine();
		m_stateMachine->initDefaultState();
	}
}

//-------------------------------------------------------------------------------------------------
AIUpdateInterface::~AIUpdateInterface()
{
	dropMemberRoute();
	m_locomotorSet.clear();
	m_curLocomotor = nullptr;

	if( m_stateMachine ) {
		m_stateMachine->halt();
		deleteInstance(m_stateMachine);
	}

	for (int i = 0; i < MAX_TURRETS; i++)
	{
		deleteInstance(m_turretAI[i]);
		m_turretAI[i] = nullptr;
	}
	m_stateMachine = nullptr;

	// destroy the current path. (destroyPath is nullptr savvy)
	destroyPath();

}

//=============================================================================
void AIUpdateInterface::setTurretTargetObject(WhichTurretType tur, Object* o, Bool forceAttacking)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->setTurretTargetObject(o, forceAttacking);
	}
}

//=============================================================================
Object* AIUpdateInterface::getTurretTargetObject( WhichTurretType tur, Bool clearDeadTargets )
{
	if( m_turretAI[ tur ] )
	{
		Object *obj;
		Coord3D pos;
		if( m_turretAI[ tur ]->friend_getTurretTarget( obj, pos, clearDeadTargets ) == TARGET_OBJECT )
		{
			return obj;
		}
	}
	return nullptr;
}

//=============================================================================
void AIUpdateInterface::setTurretTargetPosition(WhichTurretType tur, const Coord3D* pos)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->setTurretTargetPosition(pos);
	}
}

//=============================================================================
void AIUpdateInterface::setTurretEnabled(WhichTurretType tur, Bool enabled)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->setTurretEnabled( enabled );
	}
}

//=============================================================================
void AIUpdateInterface::recenterTurret(WhichTurretType tur)
{
	if (m_turretAI[tur])
	{
		m_turretAI[tur]->recenterTurret();
	}
}

//=============================================================================
Bool AIUpdateInterface::isTurretEnabled( WhichTurretType tur ) const
{
	if( m_turretAI[ tur ] )
	{
		return m_turretAI[ tur ]->isTurretEnabled();
	}
	return FALSE;
}

//=============================================================================
Bool AIUpdateInterface::isTurretInNaturalPosition(WhichTurretType tur) const
{
	if (m_turretAI[tur])
	{
		return m_turretAI[tur]->isTurretInNaturalPosition();
	}
	return FALSE;
}

//=============================================================================
Bool AIUpdateInterface::isWeaponSlotOnTurretAndAimingAtTarget(WeaponSlotType wslot, const Object* victim) const
{
	for (int i = 0; i < MAX_TURRETS; i++)
	{
		if (m_turretAI[i] && m_turretAI[i]->isWeaponSlotOnTurret(wslot))
		{
			return m_turretAI[i]->isTryingToAimAtTarget(victim);
		}
	}
	return FALSE;
}

//=============================================================================
Bool AIUpdateInterface::getTurretRotAndPitch(WhichTurretType tur, Real* turretAngle, Real* turretPitch) const
{
	if (m_turretAI[tur])
	{
		if (turretAngle)
			*turretAngle = m_turretAI[tur]->getTurretAngle();
		if (turretPitch)
			*turretPitch = m_turretAI[tur]->getTurretPitch();
		return TRUE;
	}
	return FALSE;
}

//=============================================================================
Real AIUpdateInterface::getTurretTurnRate(WhichTurretType tur) const
{
	return (tur != TURRET_INVALID && m_turretAI[tur] != nullptr) ?
					m_turretAI[tur]->getTurnRate() :
					0.0f;
}

//=============================================================================
WhichTurretType AIUpdateInterface::getWhichTurretForCurWeapon() const
{
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (m_turretAI[i] && m_turretAI[i]->isOwnersCurWeaponOnTurret())
			return (WhichTurretType)i;

	return TURRET_INVALID;
}

//=============================================================================
WhichTurretType AIUpdateInterface::getWhichTurretForWeaponSlot(WeaponSlotType wslot, Real* turretAngle, Real* turretPitch) const
{
	for (int i = 0; i < MAX_TURRETS; ++i)
	{
		if (m_turretAI[i] && m_turretAI[i]->isWeaponSlotOnTurret(wslot))
		{
			if (turretAngle)
				*turretAngle = m_turretAI[i]->getTurretAngle();
			if (turretPitch)
				*turretPitch = m_turretAI[i]->getTurretPitch();

			return (WhichTurretType)i;
		}
	}
	return TURRET_INVALID;
}

//=============================================================================
Real AIUpdateInterface::getCurLocomotorSpeed() const
{
	if (m_curLocomotor != nullptr)
		return m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState(), getObject());

	DEBUG_LOG(("no current locomotor!"));
	return 0.0f;
}

//=============================================================================
void AIUpdateInterface::setLocomotorUpgrade(Bool set)
{
	m_upgradedLocomotors = set;
	if (m_curLocomotorSet == LOCOMOTORSET_NORMAL || m_curLocomotorSet == LOCOMOTORSET_NORMAL_UPGRADED)
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
}

//=============================================================================
void AIUpdateInterface::refreshRetailContainedLocomotor()
{
	const Object* container = getObject()->getContainedBy();
	if (m_curLocomotorSet != LOCOMOTORSET_CONTAINED && container && HordeContain::get(container) && !container->getContainedBy())
		return;

	const auto* tmpl = getObject()->getTemplate();
	if ((!tmpl->findRotWKLocomotor(LOCOMOTORSET_CONTAINED) &&
		m_curLocomotorSet != LOCOMOTORSET_COMBO))
		return;

	switch (m_curLocomotorSet)
	{
		case LOCOMOTORSET_NORMAL:
		case LOCOMOTORSET_NORMAL_UPGRADED:
		case LOCOMOTORSET_MOUNTED:
		case LOCOMOTORSET_COMBO:
		case LOCOMOTORSET_CONTAINED:
			getObject()->clearModelConditionState(MODELCONDITION_USING_COMBO_LOCOMOTOR);
			chooseLocomotorSet(LOCOMOTORSET_NORMAL);
			break;
		default:
			break;
	}
}

void AIUpdateInterface::setRetailComboLocomotor(Bool enabled)
{
	if (!getObject()->getTemplate()->findRotWKLocomotor(LOCOMOTORSET_COMBO))
		return;

	if (enabled && (m_curLocomotorSet == LOCOMOTORSET_NORMAL || m_curLocomotorSet == LOCOMOTORSET_NORMAL_UPGRADED ||
		m_curLocomotorSet == LOCOMOTORSET_CONTAINED || m_curLocomotorSet == LOCOMOTORSET_MOUNTED))
		chooseLocomotorSet(LOCOMOTORSET_COMBO);
	else if (!enabled && m_curLocomotorSet == LOCOMOTORSET_COMBO)
	{
		getObject()->clearModelConditionState(MODELCONDITION_USING_COMBO_LOCOMOTOR);
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	}
}

Bool AIUpdateInterface::chooseLocomotorSet(LocomotorSetType wst)
{
	if (wst == LOCOMOTORSET_NORMAL && m_fearUntil)
	{
		if (m_emotionFearAction && m_curLocomotorSet == LOCOMOTORSET_PANIC)
			wst = LOCOMOTORSET_PANIC;
		else if (!m_emotionFearAction && getObject()->getTemplate()->findRotWKLocomotor(LOCOMOTORSET_SCARED))
			wst = LOCOMOTORSET_SCARED;
	}
	if (wst == LOCOMOTORSET_NORMAL && getObject()->testStatus(OBJECT_STATUS_ENRAGED))
	{
		const auto* tmpl = getObject()->getTemplate();
		if (tmpl->findRotWKLocomotor(LOCOMOTORSET_ENRAGED))
			wst = LOCOMOTORSET_ENRAGED;
		else if (tmpl->getDefaultOwningSide().compareNoCase("Civilian") == 0 && tmpl->findRotWKLocomotor(LOCOMOTORSET_PANIC))
			wst = LOCOMOTORSET_PANIC;
	}
	DEBUG_ASSERTCRASH(wst != LOCOMOTORSET_NORMAL_UPGRADED, ("never pass LOCOMOTORSET_NORMAL_UPGRADED here"));
	if (wst == LOCOMOTORSET_NORMAL)
	{
		const Object* object = getObject();
		const Object* container = object->getContainedBy();
		const auto* tmpl = object->getTemplate();
		if (object->getLogicModelConditions().test(MODELCONDITION_USING_COMBO_LOCOMOTOR) &&
			tmpl->findRotWKLocomotor(LOCOMOTORSET_COMBO))
			wst = LOCOMOTORSET_COMBO;
		else if (container && (!HordeContain::get(container) || container->getContainedBy()) &&
			tmpl->findRotWKLocomotor(LOCOMOTORSET_CONTAINED))
			wst = LOCOMOTORSET_CONTAINED;
	}
	if (wst == LOCOMOTORSET_NORMAL && getObject()->testWeaponSetFlag(WEAPONSET_MOUNTED) &&
		getObject()->getTemplate()->findRotWKLocomotor(LOCOMOTORSET_MOUNTED))
		wst = LOCOMOTORSET_MOUNTED;
	if (wst == LOCOMOTORSET_NORMAL && m_upgradedLocomotors)
		wst = LOCOMOTORSET_NORMAL_UPGRADED;

	if (wst == m_curLocomotorSet)
		return TRUE;

	if (chooseLocomotorSetExplicit(wst))
	{
		if (wst == LOCOMOTORSET_COMBO)
			getObject()->setModelConditionState(MODELCONDITION_USING_COMBO_LOCOMOTOR);
		else if (getObject()->getLogicModelConditions().test(MODELCONDITION_USING_COMBO_LOCOMOTOR))
			getObject()->clearModelConditionState(MODELCONDITION_USING_COMBO_LOCOMOTOR);
		chooseGoodLocomotorFromCurrentSet();
		return TRUE;
	}

	return FALSE;
}

//=============================================================================
// this should only be called by load/save, or by chooseLocomotorSet.
// it does no sanity checking; it just jams it in.
Bool AIUpdateInterface::chooseLocomotorSetExplicit(LocomotorSetType wst)
{
	const LocomotorTemplateVector* set = getAIUpdateModuleData()->findLocomotorTemplateVector(wst);
	if (set)
	{
		if (m_curLocomotor)
			m_curLocomotor->clearRetailGait(getObject());
		m_locomotorSet.clear();
		m_curLocomotor = nullptr;
		for (size_t i = 0; i < set->size(); ++i)
		{
			const LocomotorTemplate* lt = set->at(i);
			if (lt)
				m_locomotorSet.addLocomotor(lt);
		}
		m_curLocomotorSet = wst;
		return TRUE;
	}
	const LocomotorTemplate* rotwk = getObject()->getTemplate()->findRotWKLocomotor(wst);
	if (rotwk)
	{
		if (m_curLocomotor)
			m_curLocomotor->clearRetailGait(getObject());
		m_locomotorSet.clear();
		m_curLocomotor = nullptr;
		m_locomotorSet.addLocomotor(rotwk);
		m_curLocomotorSet = wst;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::chooseGoodLocomotorFromCurrentSet()
{
	Locomotor* prevLoco = m_curLocomotor;

	Locomotor* newLoco = TheAI->pathfinder()->chooseBestLocomotorForPosition(getObject()->getLayer(), &m_locomotorSet, getObject()->getPosition());

	if (newLoco == nullptr)
	{
		if (prevLoco != nullptr)
		{
		/* due to physics, we might slight into a cell for which we have no loco
			(eg, cliff) and get stuck. this is bad. as a solution, we do this.
			this may look a little funny, but as a practical matter, it works well,
			since the pathfinder will prevent us from doing any significant "wrong" terrain. */
			newLoco = prevLoco;
		}
		else
		{
			/* this can happen for a newly-created object, which might come into being in
				the middle of an obstacle. for now, we just fake it and choose a ground locomotor. */
			newLoco = m_locomotorSet.findLocomotor(LOCOMOTORSURFACE_GROUND);
		}
	}

	m_curLocomotor = newLoco;

	if (prevLoco != m_curLocomotor)
	{
		if (prevLoco)
			prevLoco->clearRetailGait(getObject());

		// make sure the group's speed will be recalculated
		if (getGroup())
			getGroup()->recomputeGroupSpeed();

		// turn off precision-z-pos anytime the loco changes, just in case,
		// since it should only be enabled in very special cases
		m_curLocomotor->setUsePreciseZPos(FALSE);
		// ditto for no-slow-down.
		m_curLocomotor->setNoSlowDownAsApproachingDest(FALSE);
		// ditto for ultra-accuracy.
		m_curLocomotor->setUltraAccurate(FALSE);
	}
}

//----------------------------------------------------------------------------------------------------------
// TheSuperHackers @bugfix WebbontheWeb 07/10/2026 The function can now return the crate object.
Object* AIUpdateInterface::checkForCrateToPickup()
{
	if (m_crateCreated != INVALID_ID)
	{
		Object* crate = TheGameLogic->findObjectByID(m_crateCreated);
		m_crateCreated = INVALID_ID; // we have processed it, so clear it.
		if (crate)
		{
			for (BehaviorModule** m = crate->getBehaviorModules(); *m; ++m)
			{
				CollideModuleInterface* collide = (*m)->getCollide();
				if (!collide)
					continue;

				if( collide->wouldLikeToCollideWith(getObject()))
				{
					return crate;
				}
			}
		}
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setQueueForPathTime(Int frames)
{
#ifdef SLEEPY_AI
	if (frames >= UPDATE_SLEEP_NONE && getWakeFrame() > UPDATE_SLEEP(frames))
	{
		if (m_isInUpdate)
		{
			// we're changing this while in our own update (probably via a move state).
			// just do nothing, since update will calculate the correct sleep behavior at the end.
		}
		else
		{
			setWakeFrame(getObject(), UPDATE_SLEEP(frames));
		}
	}
#endif
	m_queueForPathFrame = frames ? (TheGameLogic->getFrame() + frames) : 0;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::queueLuaAllegiance(const Team& team)
{
	m_luaPendingTeam = team.getID();
	wakeUpNow();
}

void AIUpdateInterface::checkLuaModelConditions()
{
	if (auto* lua = LuaScriptEngine::active())
		lua->updateModelConditions(*getObject(), m_luaConditionSnapshot);
}

void AIUpdateInterface::wakeForLuaModelConditions()
{
	if (m_isInUpdate)
		m_luaConditionWakeRequested = TRUE;
	else
		wakeUpNow();
}

void AIUpdateInterface::wakeUpNow()
{
#ifdef SLEEPY_AI
	if (getWakeFrame() > UPDATE_SLEEP_NONE)
	{
		if (m_isInUpdate)
		{
			// we're changing this while in our own update (probably via a move state).
			// just do nothing, since update will calculate the correct sleep behavior at the end.
		}
		else
		{
			setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
		}
	}
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::friend_notifyStateMachineChanged()
{
	wakeUpNow();
}

Bool AIUpdateInterface::isRetailAttackingBeyondEngagedDistance()
{
	const Object* object = getObject();
	if (object->isEffectivelyDead())
		return FALSE;
	if (!object->getLogicModelConditions().test(MODELCONDITION_ATTACKING))
	{
		const auto* horde = dynamic_cast<const HordeAIUpdate*>(this);
		if (!horde || !horde->hasActiveAttack())
			return FALSE;
	}

	Real distance = 0.0f;
	if (m_locomotorGoalType == POSITION_EXPLICIT)
	{
		const Coord3D* position = object->getPosition();
		const Real dx = m_locomotorGoalData.x - position->x;
		const Real dy = m_locomotorGoalData.y - position->y;
		const Real dz = m_locomotorGoalData.z - position->z;
		distance = WWMath::SqrtfOrigin(dx * dx + dy * dy + dz * dz);
	}
	else if (m_locomotorGoalType == POSITION_ON_PATH)
	{
		distance = m_path ? getLocomotorDistanceToGoal(FALSE) : 100.0f;
	}
	return distance > object->getTemplate()->getRotWKObjectData().maxDistanceForEngaged;
}

UpdateSleepTime AIUpdateInterface::updateRetailEngaged()
{
	Object* object = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	const auto& flags = object->getLogicModelConditions();
	const Bool engaged = flags.test(MODELCONDITION_ENGAGED);
	if (object->isEffectivelyDead() || m_fearUntil > now)
	{
		if (engaged)
			object->clearModelConditionState(MODELCONDITION_ENGAGED);
		return UPDATE_SLEEP_FOREVER;
	}

	static const auto usingWeapons = MAKE_MODELCONDITION_MASK3(
		MODELCONDITION_USING_WEAPON_A, MODELCONDITION_USING_WEAPON_B, MODELCONDITION_USING_WEAPON_C);
	const Bool usingWeapon = flags.testForAny(usingWeapons);
	if (!engaged)
	{
		if (usingWeapon)
			object->setModelConditionState(MODELCONDITION_ENGAGED);
		return UPDATE_SLEEP_FOREVER;
	}

	const UnsignedInt timeout = object->getTemplate()->getRotWKObjectData().engagedStateTimeout;
	const UnsignedInt poll = timeout / 2 + 1;
	Object* anchor = HordeContain::getAnchor(object);
	AIUpdateInterface* anchorAI = anchor ? anchor->getAI() : nullptr;
	if (usingWeapon || isRetailAttackingBeyondEngagedDistance() ||
		(anchorAI && anchorAI->isRetailAttackingBeyondEngagedDistance()))
	{
		m_retailEngagedUntil = now + timeout;
		return UPDATE_SLEEP(poll);
	}

	if (now < m_retailEngagedUntil)
		return UPDATE_SLEEP(std::min(poll, m_retailEngagedUntil - now));

	object->clearModelConditionState(MODELCONDITION_ENGAGED);
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/**
 * The "main loop" of the AI subsystem
 */
DECLARE_PERF_TIMER(AIUpdateInterface_update)
UpdateSleepTime AIUpdateInterface::update()
{
	//DEBUG_LOG(("AIUpdateInterface frame %d: %08lx",TheGameLogic->getFrame(),getObject()));

	USE_PERF_TIMER(AIUpdateInterface_update)

	m_isInUpdate = TRUE;
	m_luaConditionWakeRequested = FALSE;

	m_completedWaypoint = nullptr; // Reset so state machine update can set it if we just completed the path.

	// assume we can sleep forever, unless the state machine (or turret, etc) demand otherwise
	UpdateSleepTime subMachineSleep = UPDATE_SLEEP_FOREVER;
	checkLuaModelConditions();
	if (getAIUpdateModuleData()->m_fadeOnPortals)
	{
		Object* unit = getObject();
		if (Drawable* draw = unit->getDrawable())
		{
			const PathfindCell* cell = TheAI->pathfinder()->getCell(unit->getLayer(), unit->getPosition());
			const Object* gate = cell && cell->getType() == PathfindCell::CELL_OBSTACLE
				? TheGameLogic->findObjectByID(cell->getObstacleID()) : nullptr;
			const Bool inPortal = gate && (gate->findUpdateModule(NAMEKEY("FakePathfindPortalBehaviour")) ||
				gate->findUpdateModule(NAMEKEY("DynamicPortalBehaviour"))) &&
				GateOpenAndCloseBehavior::canPass(gate, unit, FALSE);
			if (m_fadedInPortal != inPortal)
			{
				const UnsignedInt fadeFrames = LOGICFRAMES_PER_SECOND / 4;
				if (inPortal)
					TheGameLogic->fadeDrawableOut(unit->getID(), fadeFrames);
				else
					TheGameLogic->fadeDrawableIn(unit->getID(), fadeFrames);
				m_fadedInPortal = inPortal;
			}
		}
	}
	if (m_burningDeathUntil)
	{
		if (TheGameLogic->getFrame() >= m_burningDeathUntil)
		{
			m_isInUpdate = FALSE;
			getObject()->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
			return UPDATE_SLEEP_NONE;
		}
		subMachineSleep = UPDATE_SLEEP_NONE;
	}
	if (m_rampageUntil)
	{
		Object* object = getObject();
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Bool dying = m_burningDeathUntil || object->isEffectivelyDead();
		if (!dying && frame <= m_rampageUntil)
		{
			if (const Weapon* weapon = object->getCurrentWeapon())
			{
				const WeaponStatus status = weapon->getStatus();
				const UnsignedInt lastShot = weapon->getLastShotFrame();
				if (status != PRE_ATTACK && lastShot &&
					frame - lastShot < weapon->getTemplate()->getFiringDuration())
					m_rampageWeaponPrimed = FALSE;
				else if (status == READY_TO_FIRE)
				{
					if (m_rampageWeaponPrimed)
						object->fireCurrentWeapon(object->getPosition(), WeaponCadenceRules::FireOrigin::Triggered);
					m_rampageWeaponPrimed = TRUE;
				}
			}
		}
		if (!dying && m_rampageEjectFrame && frame >= m_rampageEjectFrame)
		{
			m_rampageEjectFrame = 0;
			privateEvacuateInstantly(FALSE, CMD_FROM_SCRIPT);
		}
		if (dying || frame >= m_rampageUntil)
		{
			m_rampageUntil = 0;
			m_rampageEjectFrame = 0;
			m_rampageWeaponPrimed = FALSE;
			object->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_RAMPAGING));
			WeaponSetFlags flags;
			flags.set(WEAPONSET_RAMPAGE);
			object->setWeaponSetFlags(flags, FALSE);
			if (!dying)
			{
				if (auto* runOff = RunOffMapBehavior::find(object))
					runOff->trigger();
				else
				{
					const BodyModuleInterface* body = object->getBodyModule();
					DamageInfo damage;
					if (const DamageInfo* lastDamage = body->getLastDamageInfo())
						damage.in.m_sourceID = lastDamage->in.m_sourceID;
					damage.in.m_damageType = DAMAGE_UNRESISTABLE;
					damage.in.m_deathType = DEATH_NORMAL;
					damage.in.m_amount = body->getHealth();
					damage.in.m_kill = TRUE;
					object->attemptDamage(&damage);
				}
			}
		}
		else
			subMachineSleep = UPDATE_SLEEP_NONE;
	}
	if (m_fearUntil || m_crushWarningUntil)
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if (m_fearUntil && now >= m_fearUntil)
			finishFearMovement();
		if (m_crushWarningUntil && now >= m_crushWarningUntil)
			clearCrushBrace();
		if (m_fearUntil || m_crushWarningUntil)
			subMachineSleep = UPDATE_SLEEP_NONE;
	}

	if (m_hasHeldAttack)
	{
		AICommandParms held(AICMD_NO_COMMAND, CMD_FROM_AI);
		m_heldAttack.reconstitute(held);
		if (HeldAttackRules::mayRelease(waitsForFirstReload(), isAllowedToRespondToAiCommands(&held)))
		{
			m_hasHeldAttack = FALSE;
			const UnsignedInt firstHandOver = m_tracedOrderFrame;
			aiDoCommand(&held);
			m_tracedOrderFrame = firstHandOver;
		}
	}

	StateReturnType stRet = getStateMachine()->updateStateMachine();

	if (IS_STATE_SLEEP(stRet))
	{
		Int frames = GET_STATE_SLEEP_FRAMES(stRet);
		if (frames < subMachineSleep)
			subMachineSleep = UPDATE_SLEEP(frames);
	}
	else
	{
		// it's STATE_CONTINUE, STATE_SUCCESS, or STATE_FAILURE,
		// any of which will probably require next frame
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	if (m_hasHeldAttack)
		subMachineSleep = UPDATE_SLEEP_NONE;

	// note that this is all OK with sleepiness, since m_movementComplete can
	// only be set via our statemachine (via friend_startingMove or friend_endMove),
	// which we just called. thus we should
	// never have worry about waking ourselves up when this changes, since
	// if it changes the code will always flow thru here anyway. (srj)
	if (m_movementComplete)
	{
		setQueueForPathTime(0);

		// destroy path
		destroyPath();
		setLocomotorGoalNone();

		getObject()->clearModelConditionState(MODELCONDITION_MOVING);

		Coord3D goalPos;
		if (TheAI->pathfinder()->goalPosition(getObject(), &goalPos))
		{
			// Pop to goal - This shouldn't happen (often), but make sure we got to where we're going.
			Real dx = goalPos.x-getObject()->getPosition()->x;
			Real dy = goalPos.y-getObject()->getPosition()->y;
			if (dx*dx+dy*dy>=PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F)
			{
				// Too far, so just grid current pos.
				goalPos = *getObject()->getPosition();
				TheAI->pathfinder()->snapPosition(getObject(), &goalPos);
			}
			setFinalPosition(&goalPos);
			const Bool keepFlightGoal = m_pathfindGoalShape.aircraft && m_curLocomotor &&
				m_curLocomotor->getAppearance() == LOCO_GIANT_BIRD && !isDoingGroundMovement() &&
				dx*dx+dy*dy < PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F;
			if (!keepFlightGoal)
				TheAI->pathfinder()->updateGoal(getObject(), &goalPos, getObject()->getLayer());
		}
		m_movementComplete = FALSE;
		ignoreObstacle(nullptr);
	}

	UnsignedInt now = TheGameLogic->getFrame();
	if (m_queueForPathFrame != 0)
	{
		if (now >= m_queueForPathFrame)
		{
			m_waitingForPath = TheAI->pathfinder()->queueForPath(getObject()->getID());
			setQueueForPathTime(0);
		}
		else
		{
			UnsignedInt sleepForPathDelta = m_queueForPathFrame - now;
			if (sleepForPathDelta < subMachineSleep)
				subMachineSleep = UPDATE_SLEEP(sleepForPathDelta);
		}
	}

	Object *obj = getObject();

	if (! obj->isEffectivelyDead() &&
			! obj->isDisabledByType( DISABLED_PARALYZED ) &&
			! obj->isDisabledByType( DISABLED_UNMANNED ) &&
			! obj->isDisabledByType( DISABLED_EMP ) &&
			! obj->isDisabledByType( DISABLED_SUBDUED ) &&
			! obj->isDisabledByType( DISABLED_HACKED ) )
	{
		// If we are dead, don't let the turrets do anything anymore, or else they will keep attacking
		for (int i = 0; i < MAX_TURRETS; ++i)
		{
			if (m_turretAI[i])
			{
				UpdateSleepTime tmp = m_turretAI[i]->updateTurretAI();
				if (tmp < subMachineSleep)
					subMachineSleep = tmp;
			}
		}
	}

	// must do death check outside of the state machine update, to avoid corruption
	if (isAiInDeadState() && !(getStateMachine()->getCurrentStateID() == AI_DEAD) )
	{
		/// @todo Yikes! If we are not interruptible, and we die, what do we do? (MSB)
		getStateMachine()->forceEndTemporaryState();
		EmotionTrackerUpdate::interruptScriptedFear(getObject());
		getStateMachine()->clear();
		getStateMachine()->setState( AI_DEAD );
		getStateMachine()->lock("AIUpdateInterface::update");
		// strangely, dead things need to NOT sleep at all. (but they don't stay dead for long,
		// so this is not too bad.)
		subMachineSleep = UPDATE_SLEEP_NONE;
	}

	// do this objects movement
	UpdateSleepTime tmp = doLocomotor();
	if (tmp < subMachineSleep)
		subMachineSleep = tmp;
	subMachineSleep = std::min(subMachineSleep, updateRetailEngaged());
	updateIdlePost();
	if (m_idlePost.phase != IdlePost::Phase::None)
		subMachineSleep = UPDATE_SLEEP_NONE;

	if (const auto pendingTeam = std::exchange(m_luaPendingTeam, TEAM_ID_INVALID); pendingTeam != TEAM_ID_INVALID)
		if (Team* team = TheTeamFactory->findTeamByID(pendingTeam))
			getObject()->defect(team, 0);

	m_isInUpdate = FALSE;

	if (std::exchange(m_luaConditionWakeRequested, FALSE))
		return UPDATE_SLEEP_NONE;

	if (m_luaPendingTeam != TEAM_ID_INVALID)
		return UPDATE_SLEEP_NONE;

	if (m_completedWaypoint != nullptr)
	{
		// sleep NONE here so that it will get reset next frame.
		// this happen infrequently, so it shouldn't be an issue.
		return UPDATE_SLEEP_NONE;
	}
	else
	{
#ifdef SLEEPY_AI
		return subMachineSleep;
#else
		return UPDATE_SLEEP_NONE;
#endif
	}
}



//-------------------------------------------------------------------------------------------------
/**
 * Append waypoint to queue for later movement
 */
Bool AIUpdateInterface::queueWaypoint( const Coord3D *pos )
{
	if (m_waypointCount < MAX_WAYPOINTS)
	{
		m_waypointQueue[ m_waypointCount++ ] = *pos;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Start moving along the waypoint path in the queue
 */
void AIUpdateInterface::executeWaypointQueue()
{
	// the dead don't listen very well
	if (isAiInDeadState())
		return;

//	m_actionStack->clear();

	if (m_waypointCount > 0)
	{
		m_waypointIndex = 0;
		m_executingWaypointQueue = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::clearWaypointQueue()
{
	m_waypointCount = 0;
	m_executingWaypointQueue = FALSE;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::markAsDead()
{
	m_isAiDead = TRUE;
	getObject()->setEffectivelyDead(TRUE);
	wakeUpNow();	// wake us up immediately so that our anim plays promptly!
}

//-------------------------------------------------------------------------------------------------
/* Returns TRUE if this ai has a higher path priority than the other one.
The way to have a higher priority is:
1. If the paths were assigned when both units were in the same ai group, we use the path priority assigned.
2. If not, the unit that is in front has the higher priority.
3. If exactly tied (usually beacause both units got unfortunately snapped to the same location), ObjectID is used
to break the tie.
*/
Bool AIUpdateInterface::hasHigherPathPriority(AIUpdateInterface *otherAI) const
{
	Object *other = otherAI->getObject();

	// Dozers have highest priority.
	if (getObject()->isKindOf(KINDOF_DOZER) && !other->isKindOf(KINDOF_DOZER)) {
		return TRUE;
	}
	if (!getObject()->isKindOf(KINDOF_DOZER) && other->isKindOf(KINDOF_DOZER)) {
		return FALSE;
	}

	// Vehicles always have higher priority than infantry.
	if (getObject()->isKindOf(KINDOF_VEHICLE) && other->isKindOf(KINDOF_INFANTRY)) {
		return TRUE;
	}
	if (getObject()->isKindOf(KINDOF_INFANTRY) && other->isKindOf(KINDOF_VEHICLE)) {
		return FALSE;
	}

	// The paths aren't of the same group, so see which unit is in front.
	Coord3D ourDir = *getObject()->getUnitDirectionVector2D();
	Coord3D otherDir = *other->getUnitDirectionVector2D();
	if (ourDir.x*otherDir.x + ourDir.y*otherDir.y <= 0) {
		return getObject()->getID() < other->getID();
	}
	Coord2D	combinedDir;
	combinedDir.x = ourDir.x + otherDir.x;
	combinedDir.y = ourDir.y + otherDir.y;
	Coord2D vectorToOther;
	vectorToOther.x = other->getPosition()->x - getObject()->getPosition()->x;
	vectorToOther.y = other->getPosition()->y - getObject()->getPosition()->y;
	// Dot product is our directions projected onto each other.
	Real dotProduct = combinedDir.x*vectorToOther.x	+ combinedDir.y*vectorToOther.y;
	if (dotProduct>0) return FALSE;  // other is ahead of us along our directional vector.
	if (dotProduct<0) return TRUE; // We are ahead of other.
	// Exactly equal.  Use object id's to break the tie.
	return getObject()->getID() < other->getID();
}

//-------------------------------------------------------------------------------------------------
/* Returns max speed we can have and not run into unit that is blocking us.
*/
Real AIUpdateInterface::calculateMaxBlockedSpeed(Object *other) const
{
	Coord3D ourDir = *getObject()->getUnitDirectionVector2D();
	Coord3D otherDir = *other->getUnitDirectionVector2D();
	// Dot product is our directions projected onto each other.
	Coord2D vectorToOther;
	vectorToOther.x = other->getPosition()->x - getObject()->getPosition()->x;
	vectorToOther.y = other->getPosition()->y - getObject()->getPosition()->y;
	vectorToOther.normalize();
	Real dotProduct = vectorToOther.x*otherDir.x	+ vectorToOther.y*otherDir.y;
	if (dotProduct<0) return 0; // They are running into us.

	Real speedFactor = dotProduct;
	PhysicsBehavior *otherPhysics = other->getPhysics();
	if (!otherPhysics) {
		return m_curMaxBlockedSpeed;
	}
	Coord3D otherVel = *otherPhysics->getVelocity();
	otherVel.z = 0;
	// Calculate how fast other is moving away from us...
	Real awaySpeed = otherVel.length() * speedFactor;

	// Now calculate the amount we are moving relative to towards them...
	dotProduct = vectorToOther.x*ourDir.x	+ vectorToOther.y*ourDir.y;
	if (dotProduct<=0) {
		// Unexpected - we are moving away.  Shouldn't be blocked...
		return m_curMaxBlockedSpeed;
	}
	Real maxSpeed = awaySpeed / dotProduct;
	if (other->getFormationID()!=NO_FORMATION_ID && getObject()->getFormationID()==other->getFormationID()) {
		maxSpeed *= 0.55f; // don't let formations crowd each other.
	}
	if (maxSpeed>m_curMaxBlockedSpeed) return m_curMaxBlockedSpeed;
	return maxSpeed;
}


//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::blockedBy(Object *other)
/* Returns TRUE if we are blocked from moving by the other object.*/
{
	Coord3D goalPos = *getStateMachine()->getGoalPosition();
	Object *obj = getObject();
	Coord3D pos = *obj->getPosition();
	ICoord2D goalCell = *getPathfindGoalCell();

	// If we are near our final goal, don't get stuck.
	if (goalCell.x>0 && goalCell.y>0) {
		Real dx = fabs(goalPos.x-pos.x);
		Real dy = fabs(goalPos.y-pos.y);
		if (dx<PATHFIND_CELL_SIZE_F && dy<PATHFIND_CELL_SIZE_F) {
			return FALSE; // If we're approaching our goal, ignore obstacles.
		}
	}

	Bool canCrush = obj->canCrushOrSquish(other, TEST_CRUSH_OR_SQUISH);
	if (canCrush) return FALSE; // just run over them.

	AIUpdateInterface* aiOther = other->getAI();

	if (!aiOther->isDoingGroundMovement()) {
		return FALSE; // Can't be blocked if the other is airborne.
	}
	if (!aiOther) return FALSE; // Ignore it.

	if (getCurLocomotor() && getCurLocomotor()->isMovingBackwards()) {
		return false; // don't collide.
	}
	Bool otherMoving = ( aiOther->m_locomotorGoalType != NONE );
	Coord3D otherPos = *other->getPosition();
	Real dx = pos.x-otherPos.x;
	Real dy = pos.y-otherPos.y;
	Real curDSqr = dx*dx+dy*dy;

	if (obj->isKindOf(KINDOF_INFANTRY) && other->isKindOf(KINDOF_INFANTRY)) {
		// Infantry doesn't tend to impede other infantry...
#ifdef INFANTRY_MOVES_THROUGH_INFANTRY
		if (!otherMoving) {
			return FALSE;  // Infantry can run through other infantry.
		}
		return FALSE;
#else
		// If we are crossing, just pass through.
		Coord3D ourDir = *obj->getUnitDirectionVector2D();
		Coord3D theirDir = *other->getUnitDirectionVector2D();
		// Dot product is our directions projected onto each other.
		Real dotProduct = ourDir.x*theirDir.x	+ ourDir.y*theirDir.y;
		if (dotProduct<=0.25) return FALSE;  // we are not moving in the same direction.
#endif
	}

	if (curDSqr < PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F*0.0001f) {
		// Somehow 2 units ended up on the same grid.
		// Lowest path priority wins.
		return (hasHigherPathPriority(aiOther));
	}

	// we've been blocked for a while.  If we're crossing, just move through.
	Coord3D ourDir = *obj->getUnitDirectionVector2D();
	Coord3D theirDir = *other->getUnitDirectionVector2D();
	// Dot product is our directions projected onto each other.
	Real dotProduct = ourDir.x*theirDir.x	+ ourDir.y*theirDir.y;
	if (getNumFramesBlocked()>LOGICFRAMES_PER_SECOND) {
		if (dotProduct<=0.0f) return FALSE;  // we are not moving in the same direction.
	}

	Real collisionAngle = ThePartitionManager->getRelativeAngle2D( obj, &otherPos );
	Real otherAngle = ThePartitionManager->getRelativeAngle2D( other, &pos );
	//DEBUG_LOG(("Collision angle %.2f, %.2f, %s, %x %s", collisionAngle*180/PI, otherAngle*180/PI, obj->getTemplate()->getName().str(), obj, other->getTemplate()->getName().str()));
	Real angleLimit = PI/4; // 45 degrees.
	if (collisionAngle>PI/2 || collisionAngle<-PI/2) {
		return FALSE; // we're moving away.
	}
	if (!otherMoving) angleLimit *= 0.75f;
	if (collisionAngle>angleLimit || collisionAngle<-angleLimit) {
		if (dotProduct<=0.0f) return FALSE;  // we are not moving in the same direction.
		if (otherMoving && (otherAngle>angleLimit || otherAngle<-angleLimit) ) {
			// See if we're running into each other.
			Coord3D ourDir = *obj->getUnitDirectionVector2D();
			Coord3D theirDir = *other->getUnitDirectionVector2D();
			dx += ourDir.x - theirDir.x;
			dy += ourDir.y - theirDir.y;
			if (curDSqr>dx*dx+dy*dy) {
				if (hasHigherPathPriority(aiOther)) {
					// Lowest path priority wins.
					return FALSE;
				}
			}	else {
				//DEBUG_LOG(("Moving Away From EachOther"));
				return FALSE;  // moving away, so no need for corrective action.
			}
		} else {
			return FALSE;	 // Off angle, and they're not moving, so we aren't moving into each other.
		}
	}


	if (!aiOther->isAiInDeadState())
	{
		return TRUE;
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::needToRotate()
/* Returns TRUE if we need to rotate to point in our path's direction.*/
{
	if (isWaitingForPath())
		return TRUE; // new path will probably require rotation.

	if (this->getCurLocomotor() && this->getCurLocomotor()->getWanderWidthFactor()>0.0f)
		return FALSE; // wanderers don't need to rotate.

	Real deltaAngle = 0;
	if (getPath())
	{
		ClosestPointOnPathInfo info;
		CRCDEBUG_LOG(("AIUpdateInterface::needToRotate() - calling computePointOnPath() for object %d", getObject()->getID()));
		getPath()->computePointOnPath(getObject(), m_locomotorSet, *getObject()->getPosition(), info);
		deltaAngle = ThePartitionManager->getRelativeAngle2D( getObject(), &info.posOnPath );
	}

	if (fabs(deltaAngle)>PI/30)
	{
		return TRUE;
	}

	return FALSE;
}


//-------------------------------------------------------------------------------------------------
/* Returns TRUE if the physics collide should apply the force.  Normally not.
Also determines whether objects are blocked, and if so, if they are stuck.  jba.*/
Bool AIUpdateInterface::processCollision(PhysicsBehavior *physics, Object *other)
{

#ifdef DO_UNIT_TIMINGS
	return false;
#endif

	if (m_ignoreCollisionsUntil > TheGameLogic->getFrame())
		return FALSE;

	if (m_canPathThroughUnits)
		return FALSE;

	const Object* self = getObject();
	if (self->getRelationship(other) != ENEMIES)
		return FALSE;

	AIUpdateInterface* aiOther = other->getAI();
	if (aiOther == nullptr)
		return FALSE;
	if (self->isKindOf(KINDOF_SHIP) != other->isKindOf(KINDOF_SHIP) && TheTerrainLogic)
	{
		const Object* ship = self->isKindOf(KINDOF_SHIP) ? self : other;
		const Object* landUnit = self->isKindOf(KINDOF_SHIP) ? other : self;
		if (TheTerrainLogic->isUnderwater(ship->getPosition()->x, ship->getPosition()->y) &&
			!TheTerrainLogic->isUnderwater(landUnit->getPosition()->x, landUnit->getPosition()->y))
			return FALSE;
	}

	Bool selfMoving = isMoving();
	Bool otherMoving = ( aiOther && aiOther->isMoving() );
	if (!isDoingGroundMovement()) return FALSE;
	if (!aiOther->isDoingGroundMovement()) return FALSE;
	if (selfMoving)
	{
		Bool blocked = blockedBy(other);
		if (blocked)
		{
			if (getObject()->isKindOf(KINDOF_INFANTRY))
			{
				// Panic bounces around.
				if (getStateMachine()->getCurrentStateID() == AI_PANIC)
				{
					return TRUE; // just bounce off of other humans.
				}
			}
			m_isBlocked = TRUE; // we are blocked.
 			if (otherMoving && aiOther->isWaitingForPath())
			{
				return FALSE; // let them get their path;
			}

			Real maxSpeed = calculateMaxBlockedSpeed(other);
			if (maxSpeed < m_curMaxBlockedSpeed)
			{
				m_curMaxBlockedSpeed = maxSpeed;
			}

			if (!aiOther->isMovingAwayFrom(getObject())) {

				if (other->isKindOf(KINDOF_INFANTRY) && !getObject()->isKindOf(KINDOF_INFANTRY))
				{
					//Kris: Patch 1.01 -- November 5, 2003
					//Prevent busy units from being told to move out of the way!
					if( other->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) || (other->getAI() && other->getAI()->isBusy()) )
					{
						return FALSE;
					}
					aiOther->aiMoveAwayFromUnit(getObject(), CMD_FROM_AI);
					return FALSE;
				}
#define dont_MOVE_AROUND // It just causes more problems than it fixes. jba.
#ifdef MOVE_AROUND
				if (m_curLocomotor!= nullptr && (other->isKindOf(KINDOF_INFANTRY)==getObject()->isKindOf(KINDOF_INFANTRY))) {
					Real myMaxSpeed = m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState(), getObject());
					Locomotor *hisLoco = aiOther->getCurLocomotor();
					if (hisLoco) {
						Real hisMaxSpeed = hisLoco->getMaxSpeedForCondition(other->getBodyModule()->getDamageState(), other);
						if (hisMaxSpeed > 0.05 && hisMaxSpeed < 0.6f*myMaxSpeed)	{
							aiOther->aiMoveAwayFromUnit(getObject(), CMD_FROM_AI);
							return FALSE;
						}
					}
				}
#endif
			}

			//DEBUG_LOG(("Blocked %s, %x, %s", getObject()->getTemplate()->getName().str(), getObject(), other->getTemplate()->getName().str()));
			if (m_blockedFrames==0) m_blockedFrames = 1;
			if (!needToRotate())
			{
				// If we are already pointing in the right direction, we may be stuck.
				if (!otherMoving)
				{
					// Intense logging jba
					// DEBUG_LOG(("Blocked&Stuck !otherMoving"));
					m_isBlockedAndStuck = TRUE;
					return FALSE;
				}

				// See if other is blocked by us.
				if (aiOther->blockedBy(getObject()))
				{
					if (!aiOther->needToRotate())
					{
						// Deadlocked.
						if (!hasHigherPathPriority(aiOther))
						{
							// get out of his way.
							aiMoveAwayFromUnit(aiOther->getObject(), CMD_FROM_AI);
							//m_isBlockedAndStuck = TRUE;
							// Intense logging jba.
							// DEBUG_LOG(("Blocked&Stuck other is blockedByUs, has higher priority"));
						}
					}
				}
				else
				{
					// Just wait.
				}
			}
			else
			{
				// We are rotating, so don't accumulate blocked frames.
				m_blockedFrames = 1;
			}
		}
	}
	else
	{
		if (isAiInDeadState())
		{
			// Dead infantry get pushed around by crushers.
			if (getObject()->isKindOf(KINDOF_INFANTRY) && other->canCrushOrSquish(getObject(), TEST_SQUISH_ONLY))
			{
				return TRUE;
			}
		}

		Coord3D otherPos = *other->getPosition();
		Real dx = getObject()->getPosition()->x - otherPos.x;
		Real dy = getObject()->getPosition()->y - otherPos.y;
		Real curDSqr = dx*dx+dy*dy;
		if (!otherMoving && curDSqr < PATHFIND_CELL_SIZE_F*PATHFIND_CELL_SIZE_F*0.25f)
		{
			if (isBusy()) {
				return false;
			}
			if (getObject()->testStatus(OBJECT_STATUS_IS_USING_ABILITY)) {
				return false;  // we are doing a special ability.  Shouldn't move at this time.  jba.
			}
			// jba intense debug
			//DEBUG_LOG(("*****Units ended up on top of each other.  Shouldn't happen."));
			if (HeldAttackRules::idleForOthers(isIdle(), m_hasHeldAttack)) {
				Coord3D safePosition = *getObject()->getPosition();

				TheAI->pathfinder()->adjustToPossibleDestination(getObject(), getLocomotorSet(), &safePosition);
				aiMoveToPosition( &safePosition, CMD_FROM_AI );
			}
			if (HeldAttackRules::idleForOthers(aiOther->isIdle(), aiOther->hasHeldAttack())) {
				TheAI->pathfinder()->adjustToPossibleDestination(other, aiOther->getLocomotorSet(),
					&otherPos);
				aiOther->aiMoveToPosition( &otherPos, CMD_FROM_AI);
			}
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * See if we can do a quick path without pathfinding.
 */
Bool AIUpdateInterface::canComputeQuickPath()
{
	/* Basically, if a unit is moving through the air, we can quick path.  jba. */
	Bool landBound = FALSE;
	// Note - if a truck happens to pop into the air and gets a move to command, it still
	// needs to pathfind.  So only skip pathfinding for airborne things that can fly... jba.
	if (!(m_locomotorSet.getValidSurfaces() & LOCOMOTORSURFACE_AIR))
  {
		landBound = TRUE;
	}

	Bool unitIsFlyingThroughTheAir = FALSE;
	if (landBound) {
		unitIsFlyingThroughTheAir = FALSE; // Land bound units never fly.
	}	else {
		if (!isDoingGroundMovement()) {
			// If it can fly, and it isn't moving on the ground, we're flying.
			unitIsFlyingThroughTheAir = TRUE;
		}
	}
	return unitIsFlyingThroughTheAir;
}

//-------------------------------------------------------------------------------------------------
/**
 * Create a quick path.  (Just places the start & end point as the path). jba.
 */
Bool AIUpdateInterface::computeQuickPath( const Coord3D *destination )
{
	// for now, quick path objects don't pathfind, generally airborne units
	// build a trivial one-node path containing destination


	// First, see if our path already goes to the destination.
	if (m_path) {
		PathNode *closeNode = nullptr;
		closeNode = m_path->getLastNode();
		if (closeNode && closeNode->getNextOptimized()==nullptr) {
			Real dxSqr = destination->x - closeNode->getPosition()->x;
			dxSqr *= dxSqr;
			Real dySqr = destination->y - closeNode->getPosition()->y;
			dySqr *= dySqr;
			Real dzSqr = destination->z - closeNode->getPosition()->z;
			dzSqr *= dzSqr;
			if (dxSqr+dySqr+dzSqr<0.25f) {
				return TRUE;
			}
		}
	}
	// destroy previous path
	destroyPath();
	if (getObject()->isKindOf(KINDOF_AIRCRAFT) && !getObject()->isKindOf(KINDOF_PROJECTILE)) {
		m_path = TheAI->pathfinder()->getAircraftPath(getObject(), destination);
		if (m_path)
			m_path->optimize(getObject(), m_locomotorSet.getValidSurfaces(), FALSE);
	} else {
		m_path = newInstance(Path);
		m_path->prependNode( destination, LAYER_GROUND );
		Coord3D pos = *getObject()->getPosition();
		pos.z = destination->z;
		m_path->prependNode( &pos, getObject()->getLayer() );
		m_path->getFirstNode()->setNextOptimized(m_path->getFirstNode()->getNext());
		m_path->optimize(getObject(), m_locomotorSet.getValidSurfaces(), FALSE);

		if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
		{
			TheAI->pathfinder()->setDebugPath(m_path);
		}
	}


	// timestamp when the path was created
	m_pathTimestamp = TheGameLogic->getFrame();

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	return TRUE;
}

static Bool isFootGuardOf(const Object& object, ObjectID producerId)
{
	return producerId != INVALID_ID && object.getProducerID() == producerId && object.isKindOf(KINDOF_INFANTRY) &&
		!object.isKindOf(KINDOF_HORDE) && !HordeContain::isHordeMember(&object) &&
		!object.getContainedBy() && object.getLayer() == LAYER_GROUND;
}

static std::vector<unsigned int> spawnedByTheExit(const SpawnBehaviorInterface& post)
{
	const std::vector<ObjectID> spawned = post.getSpawnsLeavingByTheExit();
	return {spawned.begin(), spawned.end()};
}

static Bool areGuardsOf(const SpawnBehaviorInterface& post, const Object& guard, const Object& newborn)
{
	return GuardExitRequests::areBothListed(spawnedByTheExit(post), guard.getID(), newborn.getID());
}

static const SpawnBehaviorInterface* guardPostOfNewborn(const Object& newborn)
{
	const AIUpdateInterface* ai = newborn.getAIUpdateInterface();
	if (!ai || ai->getCurrentStateID() != AI_FOLLOW_EXITPRODUCTION_PATH || !ai->canPathThroughUnits() ||
		!isFootGuardOf(newborn, newborn.getProducerID()))
		return nullptr;
	const Object* producer = TheGameLogic->findObjectByID(newborn.getProducerID());
	const SpawnBehaviorInterface* post = producer && producer->isKindOf(KINDOF_STRUCTURE) ? producer->getSpawnBehaviorInterface() : nullptr;
	return post && areGuardsOf(*post, newborn, newborn) ? post : nullptr;
}

static GuardExitRequests::Sibling exitSibling(const Object& guard, ObjectID producerId)
{
	const AIUpdateInterface* ai = guard.getAIUpdateInterface();
	GuardExitRequests::Sibling sibling{static_cast<unsigned int>(guard.getID()), {guard.getPosition()->x, guard.getPosition()->y}};
	if (!ai)
		return sibling;
	sibling.mayStepAside = isFootGuardOf(guard, producerId) && guard.isMobile() && ai->isAllowedToMoveAwayFromUnit() &&
		!guard.testStatus(OBJECT_STATUS_IS_USING_ABILITY) && !ai->isBusy() && !ai->isAttacking();
	sibling.isLeaving = ai->getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH;
	sibling.isSteppingAside = ai->getTemporaryStateID() == AI_MOVE_OUT_OF_THE_WAY;
	return sibling;
}

static void askGuardsToStepAside(Object& newborn, const Coord3D& destination, const SpawnBehaviorInterface& guardPost)
{
	std::vector<GuardExitRequests::Sibling> bornBefore;
	for (unsigned int id : GuardExitRequests::bornBefore(spawnedByTheExit(guardPost), newborn.getID()))
	{
		const Object* guard = TheGameLogic->findObjectByID(static_cast<ObjectID>(id));
		if (guard && !guard->isEffectivelyDead())
			bornBefore.push_back(exitSibling(*guard, newborn.getProducerID()));
	}
	std::vector<GuardStepAside::Cell> exitLine;
	for (const ICoord2D& cell : TheAI->pathfinder()->getCellsAhead(*newborn.getPosition(), destination))
		exitLine.push_back({cell.x, cell.y});
	exitLine = GuardExitRequests::exitLineTo(GuardStepAside::cellAt({destination.x, destination.y}), exitLine);
	for (unsigned int id : GuardExitRequests::choose(bornBefore, exitLine))
	{
		Object* guard = TheGameLogic->findObjectByID(static_cast<ObjectID>(id));
		AIUpdateInterface* ai = guard ? guard->getAIUpdateInterface() : nullptr;
		if (ai)
			ai->aiMoveAwayFromUnit(&newborn, CMD_FROM_AI);
	}
}

//-------------------------------------------------------------------------------------------------
/**
 * Invoke the pathfinder to compute a path to the desired location.
 */
Bool AIUpdateInterface::computePath( PathfindServicesInterface *pathServices, Coord3D *destination, const Coord3D* contactTravel )
{

	if (!m_isBlockedAndStuck)	{
		destroyPath();
	}
	auto* cutShortHorde = dynamic_cast<HordeAIUpdate*>(this);
	if (cutShortHorde)
		cutShortHorde->setWayCutShort(FALSE);

	if (canComputeQuickPath())
	{
		return computeQuickPath(destination);
	}
	m_retryPath = false;
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	if (!extent.containsWithin(destination->asCoord2D())) {
		// We're going off the map.
		Coord3D pos = *getObject()->getPosition();
		if (!extent.containsWithin(pos.asCoord2D()))	{
			// We're starting off the map.  Since we're off the map, we can't pathfind so just build a path.
			return computeQuickPath(destination);
		}
	}

	// Special case of exit factory. jba.
	if ((m_stateMachine->getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH) && canPathThroughUnits()) {
		Bool ok = computeQuickPath(destination);
		if (ok) {
			TheAI->pathfinder()->moveAlliesAwayFromDestination(getObject(), *destination);
			Object* self = getObject();
			const ObjectID producerId = self->getProducerID();
			const Object* producer = producerId != INVALID_ID ? TheGameLogic->findObjectByID(producerId) : nullptr;
			const SpawnBehaviorInterface* spawner = producer ? producer->getSpawnBehaviorInterface() : nullptr;
			const SpawnBehaviorInterface* guardPost = guardPostOfNewborn(*self);
			if (guardPost && m_path && m_path->getLastNode())
				askGuardsToStepAside(*self, *m_path->getLastNode()->getPosition(), *guardPost);
			const ObjectID prevId = spawner && !guardPost ? spawner->getPreviousSpawnSiblingForExitYield(self->getID()) : INVALID_ID;
			if (prevId != INVALID_ID && prevId != self->getID())
			{
				Object* prevSibling = TheGameLogic->findObjectByID(prevId);
				AIUpdateInterface* prevAI = prevSibling ? prevSibling->getAI() : nullptr;
				Bool blocking = FALSE;
				if (prevSibling && m_path && m_path->getLastNode())
				{
					const Coord3D* from = self->getPosition();
					const Coord3D* to = m_path->getLastNode()->getPosition();
					const Coord3D* sibPos = prevSibling->getPosition();
					const Real combinedRadius = self->getGeometryInfo().getMajorRadius() +
						prevSibling->getGeometryInfo().getMajorRadius();
					const Real clearance = combinedRadius > PATHFIND_CELL_SIZE_F ? combinedRadius : PATHFIND_CELL_SIZE_F;
					blocking = PatrolExitYieldRules::isSiblingBlockingExitLine(
						from->x, from->y, to->x, to->y, sibPos->x, sibPos->y, clearance);
				}
				if (prevAI && PatrolExitYieldRules::shouldAskPreviousSpawnSibling(
					producer->isKindOf(KINDOF_STRUCTURE),
					false,
					false,
					self->getContainedBy() != nullptr || prevSibling->getContainedBy() != nullptr,
					m_path != nullptr,
					self->isKindOf(KINDOF_HORDE) || HordeContain::isHordeMember(self),
					!prevSibling->isEffectivelyDead() && !prevAI->isAiInDeadState(),
					prevSibling->isMobile() != FALSE,
					prevAI->isAllowedToMoveAwayFromUnit() != FALSE,
					prevSibling->testStatus(OBJECT_STATUS_IS_USING_ABILITY) || prevAI->isBusy(),
					prevSibling->isKindOf(KINDOF_HORDE) || HordeContain::isHordeMember(prevSibling),
					prevAI->getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH,
					prevAI->getTemporaryStateID() == AI_MOVE_OUT_OF_THE_WAY,
					blocking != FALSE))
				{
					prevAI->aiMoveAwayFromUnit(self, CMD_FROM_AI);
				}
			}
			setCanPathThroughUnits(false);
			setGoalPositionClipped(destination, CMD_FROM_AI);
			return ok;
		}
	}

	Path *theNewPath = nullptr;
	Coord3D searchedPastOrdered;
	Bool searchedPast = FALSE;
	TheAI->pathfinder()->setIgnoreObstacleID( getIgnoredObstacleID() );

	Coord3D originalDestination = *destination;
	// sanity check - if destination cell is invalid, don't bother pathing

	LocomotorSurfaceTypeMask surfaces = m_locomotorSet.getValidSurfaces();
	if (!m_isFinalGoal && TheAI->pathfinder()->isLinePassable( getObject(), surfaces,
			getObject()->getLayer(), *getObject()->getPosition(), originalDestination, false, true)) {
		return computeQuickPath(destination);
	}

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(destination);
	if (TheAI->pathfinder()->validMovementPosition( getObject()->getCrusherLevel()>0, destinationLayer, m_locomotorSet, destination ) == FALSE)
	{
		theNewPath = nullptr;
	}
	else
	{
		// compute a ground-based path
		if (m_isBlockedAndStuck) {
			theNewPath = pathServices->patchPath( getObject(), m_locomotorSet,
				getPath(), m_isBlockedAndStuck);
		}	else {
			TheAI->pathfinder()->searchForWalker(TRUE);
			theNewPath = pathServices->findPath( getObject(), m_locomotorSet, getObject()->getPosition(),
				destination, contactTravel);
			TheAI->pathfinder()->searchForWalker(FALSE);
			searchedPast = TheAI->pathfinder()->restEndSearched(searchedPastOrdered);
			if (cutShortHorde)
				cutShortHorde->setWayCutShort(TheAI->pathfinder()->wayCutShort());
		}
	}
	if (theNewPath==nullptr && m_path==nullptr) {
		Real pathCostFactor = 0.0f;
		theNewPath = pathServices->findClosestPath( getObject(), m_locomotorSet, getObject()->getPosition(),
			destination, m_isBlockedAndStuck, pathCostFactor, FALSE );
		m_retryPath = true;
	}
	TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
	if (theNewPath) {
		// destroy previous path
		destroyPath();
		m_path = theNewPath;
		if (getCurLocomotor() && getCurLocomotor()->isUltraAccurate()) {
			// Move exactly to the destination.  Normal ground pathfinding moves to a gridded location.
			theNewPath->updateLastNode(&originalDestination);
		} else if (theNewPath->getLastNode()) {
			if (auto* hordeAI = dynamic_cast<HordeAIUpdate*>(this)) {
				Coord3D endpoint = *theNewPath->getLastNode()->getPosition();
				if (searchedPast)
					hordeAI->adoptRestEnd(searchedPastOrdered, endpoint);
				if (hordeAI->shiftRestEnd(endpoint)) {
					endpoint.z = TheTerrainLogic->getLayerHeight(endpoint.x, endpoint.y, theNewPath->getLastNode()->getLayer());
					theNewPath->updateLastNode(&endpoint);
				}
			}
		}
		setLocomotorGoalPositionOnPath();
		if (!getObject()->isKindOf(KINDOF_SIEGE_LADDER))
			askAlliesToMove(theNewPath);
	} else {
		// Keep using the old path.
 		if (m_path && m_isBlockedAndStuck) {
			destroyPath();
			// Stop and wait one second.

			setQueueForPathTime(LOGICFRAMES_PER_SECOND);
			Coord3D goalPos;
			Object *obj = getObject();
			goalPos = *obj->getPosition();
			TheAI->pathfinder()->snapPosition(obj, &goalPos);
			setFinalPosition(&goalPos);
			setLocomotorGoalNone();

			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
		}
	}
	// timestamp when the path was created
	m_pathTimestamp = TheGameLogic->getFrame();

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	if (m_path)
		return TRUE;

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Invoke the pathfinder to compute a path to attack the current victim.
 */
Bool AIUpdateInterface::computeAttackPath( PathfindServicesInterface *pathServices, const Object *victim, const Coord3D* victimPos )
{
	//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() for object %d", getObject()->getID()));
	// See if it has been too soon.
	const UnsignedInt repathGuard = std::max(1u, static_cast<UnsignedInt>(LOGICFRAMES_PER_SECOND / 15));
	if (m_pathTimestamp >= TheGameLogic->getFrame() - repathGuard)
	{
		// jba intense debug
		//CRCDEBUG_LOG(("Info - RePathing very quickly %d, %d.", m_pathTimestamp, TheGameLogic->getFrame()));
		if (m_path && m_isBlockedAndStuck)
		{
			setIgnoreCollisionTime(2*LOGICFRAMES_PER_SECOND);
			m_blockedFrames = 0;
			m_isBlocked = FALSE;
			m_isBlockedAndStuck = FALSE;
			return TRUE;
		}
	}
	Bool landBound = FALSE;
	// Note - if a truck happens to pop into the air and gets a move to command, it still
	// needs to pathfind.  So only skip pathfinding for airborne things that can fly... jba.
	if (!(m_locomotorSet.getValidSurfaces() & LOCOMOTORSURFACE_AIR))
  {
		landBound = TRUE;
	}

	Object* source = getObject();
	if (!victim && !victimPos)
	{
		//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() - victim is null"));
		return FALSE;
	}

	PathfindLayerEnum victimLayer = LAYER_GROUND;
	if (victim) {
		victimLayer = victim->getLayer();
	}

	Weapon *weapon = source->getCurrentWeapon();
	if (!weapon)
	{
		DEBUG_CRASH(("no weapon in AIUpdateInterface::computeAttackPath"));
		return FALSE;
	}

	// is our weapon within attack range?
	// if so, just return TRUE with no path.
	if (victim != nullptr)
	{
		if (!weapon->continuesCrushApproach(source, victim) && weapon->isWithinAttackRange(source, victim))
		{
			Bool viewBlocked = FALSE;
			if (isDoingGroundMovement() && !victim->isSignificantlyAboveTerrain())
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), victim, *victim->getPosition());
			}
			if (!viewBlocked)
			{
				destroyPath();
				//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() - target is in range and visible"));
				return TRUE;
			}

		}
	}
	else if (victimPos != nullptr)
	{
		if (weapon->isWithinAttackRange(source, victimPos))
		{
			Bool viewBlocked = FALSE;
			if (isDoingGroundMovement())
			{
				viewBlocked = TheAI->pathfinder()->isAttackViewBlockedByObstacle(source, *source->getPosition(), nullptr, *victimPos);
			}
			if (!viewBlocked) {
				destroyPath();
				//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() target pos is in range and visible"));
				return TRUE;
			}
		}
	}

	const Bool needsWallAttackPath = victimLayer == LAYER_WALL && source->getLayer() != LAYER_WALL &&
		weapon->getTemplate()->isMeleeWeapon() && isDoingGroundMovement() &&
		!source->isKindOf(KINDOF_HORDE) && !HordeContain::getAnchor(source) &&
		TheAI->getAiData()->m_castleSiegeStandBackDistance > 0.0f;
	if (weapon->isContactWeapon() && !needsWallAttackPath)
	{
		// Weapon is basically a contact weapon, like a car bomb.  The approach target logic
		// has been modified to let it approach the object, so just approach the target position.	jba.
		Coord3D tmp = *victimPos;
		const Coord3D* contactTravel = canContinueContactTravel(victim) ? source->getPhysics()->getVelocity() : nullptr;
		destroyPath();
		const Bool toContactCell = weapon->walksToContactCell(source, victim) &&
			weapon->findContactGoal(source, victim, tmp);
		if (toContactCell)
		{
			TheAI->pathfinder()->setIgnoreObstacleID(getIgnoredObstacleID());
			TheAI->pathfinder()->adjustDestination(source, m_locomotorSet, &tmp);
			TheAI->pathfinder()->setIgnoreObstacleID(INVALID_ID);
		}
		if (this->getCurLocomotor())
		{
			getCurLocomotor()->setNoSlowDownAsApproachingDest(!toContactCell);
		}
		Bool ok = computePath(pathServices, &tmp, contactTravel);
		if (m_path==nullptr) return false;
		const Coord3D* pathEnd = toContactCell ? &tmp : victimPos;
		Real dx, dy;
		dx = pathEnd->x - m_path->getLastNode()->getPosition()->x;
		dy = pathEnd->y - m_path->getLastNode()->getPosition()->y;
		if (sqr(dx)+sqr(dy) < sqr(PATHFIND_CELL_SIZE_F*3)) {
			if (m_path)
			{
				m_path->updateLastNode(pathEnd); // jam in the coordinates of the target.
			}
		}
		dx = source->getPosition()->x - m_path->getLastNode()->getPosition()->x;
		dy = source->getPosition()->y - m_path->getLastNode()->getPosition()->y;
		if (!toContactCell && sqr(dx)+sqr(dy) < sqr(PATHFIND_CELL_SIZE_F)) {
			// Very short path - we can't get to the goal.
			destroyPath();
			return false;
		}
		//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() is contact weapon"));
		return ok;
	}


	Coord3D localVictimPos;
	if (victim != nullptr)
	{
		if (victim->isKindOf(KINDOF_BRIDGE))
		{
			TBridgeAttackInfo info;
			TheTerrainLogic->getBridgeAttackPoints(victim, &info);
			Real distSqr1 = ThePartitionManager->getDistanceSquared( source, &info.attackPoint1, FROM_BOUNDINGSPHERE_3D );
			Real distSqr2 = ThePartitionManager->getDistanceSquared( source, &info.attackPoint2, FROM_BOUNDINGSPHERE_3D );
			if (distSqr2<distSqr1) {
 				localVictimPos = info.attackPoint2;
			} else {
 				localVictimPos = info.attackPoint1;
			}
		}
		else
		{
			localVictimPos = *victim->getPosition();
		}
	}
	else
	{
		localVictimPos = *victimPos;
	}

	localVictimPos.z = TheTerrainLogic->getLayerHeight( localVictimPos.x, localVictimPos.y, victimLayer );

	if (getObject()->isAboveTerrain() && !landBound)
	{
		// for now, airborne objects don't pathfind
		// build a trivial one-node path containing destination

		weapon->computeApproachTarget(getObject(), victim, &localVictimPos, 0, localVictimPos);
		//DEBUG_ASSERTCRASH(weapon->isGoalPosWithinAttackRange(getObject(), &localVictimPos, victim, victimPos, nullptr),
		//	("position we just calced is not acceptable"));

		// First, see if our path already goes to the destination.
		if (m_path)
		{
			PathNode *startNode, *closeNode = nullptr;
			startNode = m_path->getFirstNode();
			closeNode = startNode->getNextOptimized();
			if (closeNode && closeNode->getNextOptimized()==nullptr) {
				Real dxSqr = localVictimPos.x - closeNode->getPosition()->x;
				dxSqr *= dxSqr;
				Real dySqr = localVictimPos.y - closeNode->getPosition()->y;
				dySqr *= dySqr;
				if (dxSqr+dySqr<0.25f)
				{
					return TRUE;
				}
			}
		}
		// destroy previous path
		destroyPath();
		m_path = newInstance(Path);
		m_path->prependNode( &localVictimPos, LAYER_GROUND );
		Coord3D pos = *getObject()->getPosition();
		pos.z = localVictimPos.z;
		m_path->prependNode( &pos, LAYER_GROUND );
		m_path->getFirstNode()->setNextOptimized(m_path->getFirstNode()->getNext());
		if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
		{
			TheAI->pathfinder()->setDebugPath(m_path);
		}
	}
	else
	{
		// destroy previous path
		destroyPath();

		TheAI->pathfinder()->setIgnoreObstacleID( getIgnoredObstacleID() );

		const auto siegeRetreat = weapon->findSiegeRetreat(source, victim);
		// compute a ground-based path
		m_path = pathServices->findAttackPath( getObject(), m_locomotorSet, getObject()->getPosition(),
			victim, &localVictimPos, weapon);
		if (siegeRetreat && siegeRetreat->fromBuilding && !endsSiegeRetreat(*weapon, *victim, localVictimPos))
		{
			const Coord3D& standing = *source->getPosition();
			m_corneredSiege = {victim->getID(), {standing.x, standing.y}};
			destroyPath();
			TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
			return computeAttackPath(pathServices, victim, victimPos);
		}
		if (m_path) {
			Coord3D goal = *m_path->getLastNode()->getPosition();
			if (!weapon->isGoalPosWithinAttackRange(getObject(), &goal, victim, &localVictimPos)) {
				// We didn't actually find a path we can attack from. [8/14/2003]
				// If the move is a short distance, just do a find closest path to our current
				// position.  This will unstack us if we are on top of another unit. jba.
				Coord3D objPos = *getObject()->getPosition();
				goal.sub(objPos);
				if (goal.length()<3*PATHFIND_CELL_SIZE_F) {
					destroyPath();
					TheAI->pathfinder()->adjustDestination(getObject(), m_locomotorSet, &objPos);
					m_path = pathServices->findClosestPath(getObject(), m_locomotorSet, getObject()->getPosition(),
								&objPos, false, 0.2f, true );
				}
				if (m_path==nullptr) {
					return false;
				}
			}
			goal = *m_path->getLastNode()->getPosition();
			TheAI->pathfinder()->updateGoal(getObject(), &goal, TheTerrainLogic->getLayerForDestination(&goal));
			askAlliesToMove(m_path);
		}
		TheAI->pathfinder()->setIgnoreObstacleID( INVALID_ID );
	}

	// timestamp when the path was created
	m_pathTimestamp = TheGameLogic->getFrame();

	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
	//CRCDEBUG_LOG(("AIUpdateInterface::computeAttackPath() done"));
	if (m_path)
		return TRUE;

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isCorneredBy(const Object& victim) const
{
	const Coord3D& standing = *getObject()->getPosition();
	return m_corneredSiege.holds(victim.getID(), {standing.x, standing.y});
}

Bool AIUpdateInterface::endsSiegeRetreat(const Weapon& weapon, const Object& victim, const Coord3D& victimPos) const
{
	BuildingReachRules::SiegeWayEnd end;
	if (m_path)
	{
		const Coord3D& last = *m_path->getLastNode()->getPosition();
		end = {true, weapon.isGoalPosWithinAttackRange(getObject(), &last, &victim, &victimPos) != FALSE, {last.x, last.y}};
	}
	const Coord3D& standing = *getObject()->getPosition();
	return BuildingReachRules::isSiegeRetreat(end, {standing.x, standing.y});
}

Bool AIUpdateInterface::planMemberRoute(const Coord3D& slot)
{
	if (m_memberRoute && m_memberRoute->getLastNode())
	{
		const Coord3D* end = m_memberRoute->getLastNode()->getPosition();
		const Real dx = end->x - slot.x;
		const Real dy = end->y - slot.y;
		if (dx * dx + dy * dy > PATHFIND_CELL_SIZE_F * PATHFIND_CELL_SIZE_F)
			dropMemberRoute();
	}
	if (!m_memberRoute)
		m_memberRoute = TheAI->pathfinder()->findMemberRoute(getObject(), slot);
	return m_memberRoute != nullptr;
}

void AIUpdateInterface::dropMemberRoute()
{
	deleteInstance(m_memberRoute);
	m_memberRoute = nullptr;
}

/**
 * Destroy the current path, and set it to null
 */
void AIUpdateInterface::destroyPath()
{
	if (m_curLocomotor)
		m_curLocomotor->clearFinalBrakingCoast();

	// destroy previous path
	deleteInstance(m_path);
	m_path = nullptr;

	m_waitingForPath = FALSE; // we no longer need it.
	//CRCDEBUG_LOG(("AIUpdateInterface::destroyPath() - m_isAttackPath = FALSE for object %d", getObject()->getID()));
	m_isAttackPath = FALSE;
	setLocomotorGoalNone();
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the internal move to state to indicate that a move started.
 */
void AIUpdateInterface::friend_startingMove()
{
	m_movementComplete = FALSE; // we aren't finished moving.
	if (!m_isMoving)
		m_moveStartFrame = TheGameLogic->getFrame();
	m_isMoving = TRUE;
	m_blockedFrames = 0;
	m_isBlockedAndStuck = FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the internal move to state to indicate that a move completed.
 */
void AIUpdateInterface::friend_endingMove()
{
	if (m_curLocomotor)
		m_curLocomotor->clearFinalBrakingCoast();
	m_movementComplete = TRUE;
	m_isMoving = FALSE;
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the jetai to set a specific path.
 */
void AIUpdateInterface::friend_setPath(Path *path)
{
	destroyPath();
	m_path = path;
}

//-------------------------------------------------------------------------------------------------
/**
 * This is used by the guard tunnel network state to set a target object.
 */
void AIUpdateInterface::friend_setGoalObject(Object *obj)
{
	Bool locked = getStateMachine()->isLocked();
	getStateMachine()->unlock();
	getStateMachine()->setGoalObject(obj);
	if (locked) {
		getStateMachine()->lock("Friend_setGlobalObject re-locking");
	}
}

//-------------------------------------------------------------------------------------------------
/** Is there a path at all that exists from us to the destination location */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isPathAvailable( const Coord3D *destination ) const
{

	// sanity
	if( destination == nullptr )
		return FALSE;

	const Coord3D *myPos = getObject()->getPosition();

	return TheAI->pathfinder()->clientSafeQuickDoesPathExist(m_locomotorSet, myPos, destination, getObject());

}

//-------------------------------------------------------------------------------------------------
/** Is there a path (computed using the less accurate but quick method )
	* at all that exists from us to the destination location */
//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isQuickPathAvailable( const Coord3D *destination ) const
{

	// sanity
	if( destination == nullptr )
		return FALSE;

	const Coord3D *myPos = getObject()->getPosition();

	return TheAI->pathfinder()->clientSafeQuickDoesPathExistForUI(m_locomotorSet, myPos, destination, getObject());
}




//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isValidLocomotorPosition(const Coord3D* pos) const
{
	return TheAI->pathfinder()->validMovementPosition( getObject()->getCrusherLevel()>0, getObject()->getLayer(), m_locomotorSet, pos );
}

//-------------------------------------------------------------------------------------------------
DECLARE_PERF_TIMER(doLocomotor)
Bool AIUpdateInterface::stepMoveOrientation()
{
	if (!m_hasArrivalFacing)
		return FALSE;
	Object* object = getObject();
	if (m_orientingAfterMove && stdAngleDiff(m_arrivalFacing, object->getOrientation()) < PI / 10.0f)
	{
		object->setOrientation(m_arrivalFacing);
		m_hasArrivalFacing = FALSE;
		m_orientingAfterMove = FALSE;
		return FALSE;
	}
	m_orientingAfterMove = TRUE;
	setLocomotorGoalOrientation(m_arrivalFacing);
	return TRUE;
}

Bool AIUpdateInterface::isUpdateDueThisFrame() const
{
	return friend_getNextCallFrame() == TheGameLogic->getFrame();
}

Bool AIUpdateInterface::isWeaponHoldingMovement() const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	return !m_burningDeathUntil &&
		(now < m_weaponMovementHoldUntil || (getObject()->isHoldingMovementForReload(now) &&
			!(isPanickingAflame() && getObject()->isHoldingForFirstReload(now))));
}

void AIUpdateInterface::takeFormationStep()
{
	const Object* obj = getObject();
	if (m_curLocomotor && m_locomotorGoalType == NONE && !m_doFinalPosition &&
		HordeMelee::maySteerForHorde(getDisabledTypesToProcess().testForAll(obj->getDisabledFlags()),
			obj->isKindOf(KINDOF_IMMOBILE), isWeaponHoldingMovement(), isWaitingForFormationWaypoint()))
		steerInFormation(TRUE);
}

Bool AIUpdateInterface::steerInFormation(Bool calledByHorde)
{
	if (!isIdle())
		return FALSE;
	Object* obj = getObject();
	Object* anchor = obj->getContainedBy();
	const HordeContain* horde = HordeContain::get(anchor);
	HordeContain::FormationGoal goal;
	if (!horde || !horde->getFormationGoal(obj, goal))
	{
		dropMemberRoute();
		return FALSE;
	}
	if (goal.wakeOnly)
		return TRUE;
	if (HordeMelee::leavesOpeningStepToHorde(calledByHorde, goal.openingPause,
		HordeMelee::updatesBeforeHorde(obj->getID(), anchor->getID())) && (goal.error > 0.0f || goal.hordeMoving))
		return TRUE;
	if (HordeContain::canSteerToFormationGoal(obj, goal))
		dropMemberRoute();
	else if (!HordeContain::isFormationLineOpen(obj, goal.turnInPlace ? goal.slot : goal.position) && planMemberRoute(goal.slot))
		return steerAlongMemberRoute(goal.speed);
	else
	{
		dropMemberRoute();
		return FALSE;
	}

	const Real arrivedDistance = HordeLayout::slotArrivalDistance(goal.directStep && !goal.directRider);
	const Real FACING_TOLERANCE = 0.05f;
	const Bool hordeStopped = !goal.hordeMoving || goal.anchorStoppedAtDestination;
	if (goal.directRider && goal.turnInPlace && obj->getPhysics())
		obj->getPhysics()->scrubVelocity2D(0.0f);
	if (goal.turnInPlace || (!goal.directRider && hordeStopped && (goal.error == 0.0f || goal.error < arrivedDistance)))
	{
		obj->clearModelConditionState(MODELCONDITION_MOVING);
		if (goal.turnInPlace || fabs(stdAngleDiff(goal.facing, obj->getOrientation())) > FACING_TOLERANCE)
			m_curLocomotor->locoUpdate_turnInPlace(obj, goal.facing);
		else
			m_curLocomotor->locoUpdate_maintainCurrentPosition(obj);
		return TRUE;
	}

	if (goal.directStep && goal.distance == 0.0f)
	{
		obj->clearModelConditionState(MODELCONDITION_MOVING);
		m_curLocomotor->locoUpdate_maintainCurrentPosition(obj);
		return TRUE;
	}

	if (HordeLayout::quietFootCorrection(hordeStopped && goal.directStep && !goal.directRider, goal.distance))
		obj->clearModelConditionState(MODELCONDITION_MOVING);
	else
		obj->setModelConditionState(MODELCONDITION_MOVING);
	if (goal.backing)
		m_curLocomotor->locoUpdate_moveTowardsFormationSlot(obj, goal.position, goal.distance, goal.speed, TRUE, goal.backingSource);
	else
	{
		HordeLayout::OpeningStep opening;
		opening.openingPause = goal.openingPause;
		if (goal.openingPause)
		{
			const auto appearance = m_curLocomotor->getAppearance();
			opening.stopped = hordeStopped;
			opening.rider = goal.directRider || obj->isKindOf(KINDOF_CAVALRY) || anchor->isKindOf(KINDOF_CAVALRY);
			opening.mixedRanks = anchor->isKindOf(KINDOF_COMBO_HORDE) || horde->hasMixedRanks();
			opening.walksOnTwoLegs = appearance == LOCO_LEGS_TWO || appearance == LOCO_HUGE_TWO_LEGS;
		}
		const Bool tookDirectStep = m_curLocomotor->locoUpdate_moveTowardsFormationSlot(obj, goal.position, goal.distance,
			goal.speed, FALSE, INVALID_ID, hordeStopped && !goal.directRider, goal.directStep, goal.directRider, opening);
		if (goal.openingPause && tookDirectStep)
			HordeAIUpdate::memberTookOpeningStep(obj);
	}
	if (goal.directRider)
	{
		static_cast<HordeAIUpdate*>(anchor->getAI())->markRiderStarted(obj->getID());
		if (hordeStopped && goal.speed >= goal.error)
			obj->setOrientation(goal.facing);
	}
	return TRUE;
}

Bool AIUpdateInterface::steerAlongMemberRoute(Real speed)
{
	Object* obj = getObject();
	ClosestPointOnPathInfo onRoute;
	m_memberRoute->computePointOnPath(obj, m_locomotorSet, *obj->getPosition(), onRoute);
	obj->setModelConditionState(MODELCONDITION_MOVING);
	m_curLocomotor->locoUpdate_moveTowardsFormationSlot(obj, onRoute.posOnPath, onRoute.distAlongPath, speed);
	return TRUE;
}

UpdateSleepTime AIUpdateInterface::doLocomotor()
{
	USE_PERF_TIMER(doLocomotor)

	if (getObject()->isKindOf(KINDOF_IMMOBILE))
		return UPDATE_SLEEP_FOREVER;

	chooseGoodLocomotorFromCurrentSet();

	if (m_isBlocked)
	{
		++m_blockedFrames;
	}
	else
	{
		m_blockedFrames = 0;
	}

	m_isBlocked = FALSE;

	Bool blocked = m_blockedFrames > 0;
	Bool requiresConstantCalling = TRUE;	// assume the worst.

	if (m_curLocomotor)
	{
		m_curLocomotor->setPhysicsOptions(getObject());

		if (isAiInDeadState() && !m_curLocomotor->getLocomotorWorksWhenDead())
		{
			// now it's over, I'm dead, and I haven't done anything that I want,
			// or, I'm still alive, and there's nothing I want to do
		}
		else if (isWeaponHoldingMovement())
		{
			m_curLocomotor->locoUpdate_maintainCurrentPosition(getObject());
			if (m_locomotorGoalType == ANGLE && m_curLocomotor->getMinSpeed() == 0.0f)
			{
				m_curLocomotor->locoUpdate_moveTowardsAngle(getObject(), m_locomotorGoalData.x);
				m_doFinalPosition = FALSE;
			}
		}
		else if (isWaitingForFormationWaypoint())
		{
			m_curLocomotor->locoUpdate_maintainCurrentPosition(getObject());
			if (m_locomotorGoalType == ANGLE && m_curLocomotor->getMinSpeed() == 0.0f)
				m_curLocomotor->locoUpdate_moveTowardsAngle(getObject(), m_locomotorGoalData.x);
			m_doFinalPosition = FALSE;
		}
		else
		{
			switch (m_locomotorGoalType)
			{
				case POSITION_EXPLICIT:
					{
						Real speed = m_desiredSpeed;
						Real myMaxSpeed = m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState(), getObject());
						if( speed == FAST_AS_POSSIBLE || speed > myMaxSpeed )
							speed = myMaxSpeed;
						m_curLocomotor->locoUpdate_moveTowardsPosition(getObject(),
							m_locomotorGoalData, 0.0f, speed, &blocked);
						m_doFinalPosition = FALSE;
					}
					break;

				case POSITION_ON_PATH:
					{
						if (!getPath())
						{
							if (m_waitingForPath)
							{
								return UPDATE_SLEEP_FOREVER;  // Can't move till we get our path.
							}
							DEBUG_LOG(("Dead %d, obj %s %x", isAiInDeadState(), getObject()->getTemplate()->getName().str(), getObject()));
#ifdef STATE_MACHINE_DEBUG
							DEBUG_LOG(("Waiting %d, state %s", m_waitingForPath, getStateMachine()->getCurrentStateName().str()));
							m_stateMachine->setDebugOutput(1);
#endif
							DEBUG_CRASH(("must have a path here (doLocomotor)"));
							break;
						}
						Coord3D goalPos;
						Real onPathDistToGoal;
						Bool shortTurnSegment = FALSE;
						PathfindLayerEnum wallScaleTargetLayer = LAYER_INVALID;
						if (!isDoingGroundMovement())
						{
							// airborne locomotor.  Get the goal and distance direct to the goal, don't consider obstacles.
							onPathDistToGoal = getPath()->computeFlightDistToGoal(getObject()->getPosition(), goalPos);
						}
						else
						{
							// Compute the actual goal position along the path to move towards.  Consider
							// obstacles, and follow the intermediate path points.
							ClosestPointOnPathInfo info;
							CRCDEBUG_LOG(("AIUpdateInterface::doLocomotor() - calling computePointOnPath() for %s",
								DebugDescribeObject(getObject()).str()));
							getPath()->computePointOnPath(getObject(), m_locomotorSet, *getObject()->getPosition(), info);
							onPathDistToGoal = info.distAlongPath;
							goalPos = info.posOnPath;
							shortTurnSegment = info.shortTurnSegment;
							wallScaleTargetLayer = info.wallScaleTargetLayer;
							if (getObject()->isKindOf(KINDOF_HORDE))
							{
								const Coord3D delta = goalPos - *getObject()->getPosition();
								const Real steeringDistanceSquared = sqr(delta.x) + sqr(delta.y);
								if (sqr(onPathDistToGoal) < steeringDistanceSquared)
								{
									const Real steeringDistance = WWMath::SqrtfOrigin(steeringDistanceSquared);
									if (RetailSkirmishProbe::enabled() && TheGameLogic->getFrame() % 60 == 0)
										std::fprintf(stderr, "SKIRMISH_STEER\t%u\t%u\t%a\t%a\n", TheGameLogic->getFrame(),
											static_cast<unsigned>(getObject()->getID()), onPathDistToGoal, steeringDistance);
									onPathDistToGoal = steeringDistance;
								}
							}
							if (wallScaleTargetLayer == LAYER_INVALID && !(m_curLocomotor && m_curLocomotor->isScalingWall()))
								TheAI->pathfinder()->updateLayer(getObject(), info.layer);
						}

						Real speed = m_desiredSpeed;
						Real myMaxSpeed = m_curLocomotor->getMaxSpeedForCondition(getObject()->getBodyModule()->getDamageState(), getObject());
						if( speed == FAST_AS_POSSIBLE || speed > myMaxSpeed )
							speed = myMaxSpeed;

						if (blocked && speed>m_curMaxBlockedSpeed)
						{
							speed = m_curMaxBlockedSpeed;
							if (m_bumpSpeedLimit>speed) {
								m_bumpSpeedLimit = speed;
							}
							m_bumpSpeedLimit *= LogicRate::pow6(0.95f);
							speed = m_bumpSpeedLimit;
						}
						else
						{
							blocked = FALSE;
							if (m_bumpSpeedLimit<FAST_AS_POSSIBLE) {
								if (m_bumpSpeedLimit<speed*0.2f) {
									m_bumpSpeedLimit = speed*0.2f;
								}
								m_bumpSpeedLimit *= LogicRate::pow6(1.05f);
							}
							if (speed>m_bumpSpeedLimit) {
								speed = m_bumpSpeedLimit;
							}
						}

						m_curLocomotor->setRetailShortTurnSegment(shortTurnSegment);
						m_curLocomotor->setRetailWallScaleTarget(wallScaleTargetLayer);
						m_curLocomotor->locoUpdate_moveTowardsPosition(getObject(), goalPos,
							onPathDistToGoal+getPathExtraDistance(), speed, &blocked);
						m_curLocomotor->setRetailWallScaleTarget(LAYER_INVALID);
						m_curLocomotor->setRetailShortTurnSegment(FALSE);

						m_doFinalPosition = FALSE;
					}
					break;

				case ANGLE:
					{
						m_curLocomotor->locoUpdate_moveTowardsAngle(getObject(), m_locomotorGoalData.x);
						m_doFinalPosition = FALSE;
					}
					break;

				case NONE:
					{
						if (m_curLocomotor && m_curLocomotor->isScalingWall())
							m_curLocomotor->stopScalingWall(getObject());
						if (!m_doFinalPosition && steerInFormation(FALSE))
							break;
						if (m_doFinalPosition)
						{
							Coord3D pos = *getObject()->getPosition();
							Bool onGround = !getObject()->isAboveTerrain() && getObject()->getLayer() == LAYER_GROUND;
							Real dx = m_finalPosition.x - pos.x;
							Real dy = m_finalPosition.y - pos.y;
							Real dSqr = dx*dx+dy*dy;
							const Real DARN_CLOSE = 0.25f;
							if (dSqr < DARN_CLOSE)
							{
								m_doFinalPosition = FALSE;
								if (onGround)
									m_finalPosition.z = TheTerrainLogic->getGroundHeight( m_finalPosition.x, m_finalPosition.y );
								else
									m_finalPosition.z = pos.z;
								getObject()->setPosition(&m_finalPosition);
							}
							else
							{
								Real dist = WWMath::SqrtfOrigin(dSqr);
								if (dist<1) dist = 1;
								const Real framesPerSecond = static_cast<Real>(LOGICFRAMES_PER_SECOND);
								pos.x += 2*PATHFIND_CELL_SIZE_F*dx/(dist*framesPerSecond);
								pos.y += 2*PATHFIND_CELL_SIZE_F*dy/(dist*framesPerSecond);
								if (onGround)
									pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y );
								getObject()->setPosition(&pos);
							}
						}
						requiresConstantCalling = m_curLocomotor->locoUpdate_maintainCurrentPosition(getObject());
					}
					break;
			}
		}

		if (!blocked && m_blockedFrames>1)
		{
			m_blockedFrames = 1;
		}

		updateAirborneTargetStatus();

		m_curMaxBlockedSpeed = FAST_AS_POSSIBLE;
	}

	if (m_curLocomotor != nullptr &&
			m_locomotorGoalType == NONE &&
			m_doFinalPosition == FALSE &&
			m_isBlocked == FALSE &&
			requiresConstantCalling == FALSE)
	{
		return UPDATE_SLEEP_FOREVER;
	}
	else
	{
		return UPDATE_SLEEP_NONE;
	}

}

void AIUpdateInterface::updateAirborneTargetStatus()
{
	Object* object = getObject();
	if (object->getHeightAboveTerrain() > m_curLocomotor->getAirborneTargetingHeight())
		object->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_AIRBORNE_TARGET));
	else
		object->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_AIRBORNE_TARGET));
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalPositionOnPath()
{
	m_locomotorGoalType = POSITION_ON_PATH;
	m_locomotorGoalData.zero();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalPositionExplicit(const Coord3D& newPos)
{
	m_locomotorGoalType = POSITION_EXPLICIT;
	m_locomotorGoalData = newPos;
#ifdef RTS_DEBUG
if (_isnan(m_locomotorGoalData.x) || _isnan(m_locomotorGoalData.y) || _isnan(m_locomotorGoalData.z))
{
	DEBUG_CRASH(("NAN in setLocomotorGoalPositionExplicit"));
}
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalOrientation(Real angle)
{
	m_locomotorGoalType = ANGLE;
	m_locomotorGoalData.x = angle;
#ifdef RTS_DEBUG
if (_isnan(m_locomotorGoalData.x) || _isnan(m_locomotorGoalData.y) || _isnan(m_locomotorGoalData.z))
{
	DEBUG_CRASH(("NAN in setLocomotorGoalOrientation"));
}
#endif
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLocomotorGoalNone()
{
	m_locomotorGoalType = NONE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isDoingGroundMovement() const
{

  if (getObject()->isDisabledByType( DISABLED_UNMANNED ) &&
   getObject()->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) )
  {
    return TRUE; // an unmanned helicopter gets grounded, eventually.
  }

	if (m_locomotorSet.getValidSurfaces() == LOCOMOTORSURFACE_AIR)
	{
		return FALSE;  // air only loco.
	}

	if (m_curLocomotor == nullptr)
	{
		return FALSE;	// No loco, so we aren't moving.
	}

	// Cur loco is air, so not ground.
	if (m_curLocomotor->getLegalSurfaces() & LOCOMOTORSURFACE_AIR)
	{
		return FALSE;
	}

	// We are held, so not moving on ground.
	if( getObject()->isDisabledByType( DISABLED_HELD ) )
	{
		return FALSE;
	}

	// if we're airborne and "allowed to fall", we are probably deliberately in midair
	// due to rappel or accident...
	const PhysicsBehavior* physics = getObject()->getPhysics();
	if (getObject()->isAboveTerrain() && physics != nullptr && physics->getAllowToFall())
	{
		return FALSE;
	}

	// After all exceptions, we must be doing ground movement.
	//DEBUG_ASSERTLOG(getObject()->isSignificantlyAboveTerrain(), ("Object %s is significantly airborne but also doing ground movement. What?",getObject()->getTemplate()->getName().str()));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Some aircraft (comanche in particular, which hover) shouldn't stack destinations.
Others, like missles, should stack destinations.  AdjustDestination in pathfinder unstacks
destinations, and this routine identifies non-ground units that should unstack. */

Bool AIUpdateInterface::isAircraftThatAdjustsDestination() const
{
	if (m_curLocomotor == nullptr)
	{
		return FALSE;	// No loco, so we aren't moving.
	}

	if (m_curLocomotor->getAppearance() == LOCO_HOVER)
	{
		return TRUE;	// Hover adjusts.
	}
	if (m_curLocomotor->getAppearance() == LOCO_WINGS)
	{
		return TRUE; // wings adjusts.
	}
	if (m_curLocomotor->getAppearance() == LOCO_THRUST)
	{
		return FALSE; // thrust doesn't adjust.
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::getTreatAsAircraftForLocoDistToGoal() const
{
	Bool treatAsAircraft = !isDoingGroundMovement();
	if (getPathExtraDistance() > PATHFIND_CLOSE_ENOUGH)
	{
		// We are following a waypoint or other multiple point path, so use the "easy" success criteria.
		treatAsAircraft = TRUE;
	}
	if (m_curLocomotor && m_curLocomotor->getAppearance() == LOCO_HOVER)
	{
		// Hovercrafts are very sloppy.  So use aircraft tests for distance to goal.  jba.
		treatAsAircraft = TRUE;
	}
	return treatAsAircraft;
}

//-------------------------------------------------------------------------------------------------
Real AIUpdateInterface::getLocomotorDistanceToGoal(Bool updatePathCache)
{
	switch (m_locomotorGoalType)
	{
		case POSITION_EXPLICIT:
			DEBUG_CRASH(("not yet implemented"));
			return 0.0f;

		case POSITION_ON_PATH:
			if (!getPath())
			{
				DEBUG_CRASH(("must have a path here (getLocomotorDistanceToGoal)"));
				return 0.0f;
			}
			else if (!m_curLocomotor)
			{
				//DEBUG_LOG(("no locomotor here, so no dist. (this is ok.)"));
				return 0.0f;
			}
			else if( m_curLocomotor->isCloseEnoughDist3D() || getObject()->isKindOf(KINDOF_PROJECTILE))
			{
				const Object *me = getObject();
				const Coord3D *dest = getGoalPosition();
				if (m_path->getLastNode()) {
					dest = m_path->getLastNode()->getPosition();
				}
				Real distance = ThePartitionManager->getDistanceSquared( me, dest, FROM_CENTER_3D );
				return WWMath::SqrtOrigin( distance );// Other paths return dots of normalized vectors, so one sqrt ain't so bad
			}
			else
			{
				Coord3D goalPos;
				Bool treatAsAircraft = getTreatAsAircraftForLocoDistToGoal();
				Real dist;
				if (treatAsAircraft)
				{
					// airborne locomotor.  Get the goal and distance direct to the goal, don't consider obstacles.
					dist = getPath()->computeFlightDistToGoal(getObject()->getPosition(), goalPos, updatePathCache);
				}	else {
					// Ground based locomotor.
					ClosestPointOnPathInfo info;
					CRCDEBUG_LOG(("AIUpdateInterface::getLocomotorDistanceToGoal() - calling computePointOnPath() for object %d", getObject()->getID()));
					getPath()->computePointOnPath(getObject(), m_locomotorSet, *getObject()->getPosition(), info, updatePathCache);
					goalPos = info.posOnPath;
					dist = info.distAlongPath;
				}
				if (m_path->getLastNode()) {
					goalPos = *m_path->getLastNode()->getPosition();
				}
				// We are trying to get to goal.  So,
				// If the actual distance is farther, then use the actual distance so we get there.
				Real dx = goalPos.x - getObject()->getPosition()->x;
				Real dy = goalPos.y - getObject()->getPosition()->y;
				Real distSqr = dx*dx + dy*dy;

				if (treatAsAircraft)
				{
					if (sqr(dist) > distSqr)
					{
						return WWMath::SqrtOrigin(distSqr);
					}
					else
					{
						return dist;
					}
				}

				if (dist<PATHFIND_CELL_SIZE_F || sqr(dist) < distSqr)
					return WWMath::SqrtfOrigin(distSqr);
				else
					return dist;

			}

		case ANGLE:
		case NONE:
			// If it isn't a positional goal, we are there already.
			return 0.0f;
	}

	return 0.0f;
}


/**
 * Catch up with the rest of the team.
 */
void AIUpdateInterface::joinTeam()
{
	// the dead don't listen very well
	if (isAiInDeadState())
		return;

	if (getObject()->isMobile() == FALSE)
		return;

	chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint(nullptr);
	Object *obj = getObject();
	Object *other = nullptr;
	Team *team = obj->getTeam();
	for (DLINK_ITERATOR<Object> iter = team->iterate_TeamMemberList(); !iter.done(); iter.advance())
	{
		Object *anObj = iter.cur();
		if (!anObj)
		{
			continue;
		}
		if (obj == anObj)
		{
			// it's us.
			continue;
		}
		else if (anObj->getAI())
		{
			if( !anObj->isDisabledByType( DISABLED_HELD ) )
			{
				other = anObj;
				break;
			}
		}
	}
	if (other) {
		AIUpdateInterface* ai = other->getAI();
		if (ai->isIdle()) {
			aiMoveToPosition(other->getPosition(), CMD_FROM_AI);
			return;
		}
		if (ai->getGoalObject()) {
			getStateMachine()->setGoalObject(ai->getGoalObject());
		} else {
			getStateMachine()->setGoalPosition(ai->getGoalPosition());
		}
		StateID	state = getCurrentStateID();
		setLastCommandSource( CMD_FROM_AI );
		// Match the state.
		getStateMachine()->setState( state );
	}

}

//-------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::isAllowedToRespondToAiCommands(const AICommandParms* parms) const
{
	if (parms->m_cmdSource == CMD_FROM_PLAYER &&
		EmotionTrackerUpdate::blocksPlayerCommands(getObject()))
		return FALSE;
	if ((!m_emotionFearAction && m_fearUntil > TheGameLogic->getFrame()) ||
		EmotionTrackerUpdate::blocksOrders(getObject()))
		return FALSE;
	if (m_rampageUntil)
		return FALSE;
	if (parms->m_cmdSource != CMD_FROM_SCRIPT)
		if (const auto* runOff = RunOffMapBehavior::find(getObject()); runOff && runOff->isRunning())
			return FALSE;

	// the dead don't listen very well
	// (unless they are seeking to feed on the brains of the living)
	// [urrr, need brains]
	if (getObject()->isEffectivelyDead())
		return FALSE;

	// We're catching the sleep mood here. AI Units that are asleep actually ignore all commands.
	// (See the AI Mood matrix for more info)
	UnsignedInt moodParms = getMoodMatrixValue();
	if ((moodParms & MM_Controller_AI) && (moodParms & MM_Mood_Sleep) && (parms->m_cmd != AICMD_MOVE_TO_POSITION_EVEN_IF_SLEEPING))
		return FALSE;

  const AIUpdateModuleData *data = getAIUpdateModuleData();

  const Bool forbidden = m_luaForbidPlayerCommands == SCRIPT_USES_INI
	  ? data->m_forbidPlayerCommands : m_luaForbidPlayerCommands == SCRIPT_FORBID;

  if ( parms->m_cmdSource == CMD_FROM_PLAYER && forbidden )
    return FALSE;
  // THIS IS JUST FOR THE SPECTREGUNSHIP FOR NOW...
  // IT LOCKS OUT USER INPUT,
  // ALLOWING ONLY THE SPECTREUPDATE TO COMMAND IT VIA CMD_FROM_AI
  // AUTHOR, LORENZEN... 5/15/03


	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static Bool isAttackCommand(AICommandType command)
{
	switch (command)
	{
		case AICMD_ATTACK_OBJECT:
		case AICMD_FORCE_ATTACK_OBJECT:
		case AICMD_ATTACK_TEAM:
		case AICMD_ATTACK_POSITION:
		case AICMD_RETAIL_HORDE_ATTACK_OBJECT:
		case AICMD_RETAIL_HORDE_ATTACK_POSITION:
			return TRUE;
		default:
			return FALSE;
	}
}

Bool AIUpdateInterface::isPanickingAflame() const
{
	return m_curLocomotorSet == LOCOMOTORSET_PANIC && getObject()->testStatus(OBJECT_STATUS_AFLAME);
}

Bool AIUpdateInterface::waitsForFirstReload() const
{
	return !isPanickingAflame() && getObject()->isHoldingForFirstReload(TheGameLogic->getFrame());
}

const Weapon* AIUpdateInterface::firstWeaponOfIdleFarThrower() const
{
	const Object* obj = getObject();
	const Weapon* first = obj->getWeaponInWeaponSlot(PRIMARY_WEAPON);
	if (!first)
		return nullptr;
	const auto forComputer = [obj](WeaponSlotType slot) {
		return (obj->getWeaponInWeaponSlotCommandSourceMask(slot) & (1u << CMD_FROM_AI)) != 0;
	};
	AttackRetaliationRules::FarThrower unit{};
	unit.mobileUnit = obj->isMobile() && !obj->isStructure();
	unit.siegeEngine = obj->isKindOf(KINDOF_SIEGEENGINE);
	unit.monster = obj->isKindOf(KINDOF_MONSTER);
	if (!AttackRetaliationRules::isMobileSiegeMonster(unit))
		return nullptr;
	unit.freeIdleScan = !hasOrderInForce() && !obj->isCurWeaponLocked();
	unit.firstWeaponMinimum = first->getTemplate()->getMinimumAttackRange();
	unit.firstWeaponForComputer = forComputer(PRIMARY_WEAPON);
	for (Int number = PRIMARY_WEAPON + 1; number < WEAPONSLOT_COUNT; ++number)
	{
		const WeaponSlotType slot = static_cast<WeaponSlotType>(number);
		Weapon* weapon = obj->getWeaponInWeaponSlot(slot);
		unit.hasCloseThrow |= weapon && AttackRetaliationRules::isCloseThrow({weapon->getTemplate()->getMinimumAttackRange(),
			weapon->estimateWeaponDamage(obj, obj->getPosition()), forComputer(slot)});
	}
	return AttackRetaliationRules::picksPastMinimumRange(unit) ? first : nullptr;
}

namespace
{
Object* idlePostBody(Object* target)
{
	Object* anchor = HordeContain::getAnchor(target);
	return anchor ? anchor : target;
}

Bool beyondIdleLeash(const IdlePost& post, const Object* owner, const Object* target)
{
	return post.beyondLeash(target->getPosition()->x, target->getPosition()->y,
		owner->getGeometryInfo().getBoundingCircleRadius(), target->getGeometryInfo().getBoundingCircleRadius());
}

class BeforeBuildingsFilter final : public PartitionFilter
{
public:
	Bool allow(Object* other) override
	{
		const auto& threats = other->getTemplate()->getRotWKObjectData().threatBreakdowns;
		return AttackRetaliationRules::comesBeforeBuildings(other->isStructure() != FALSE,
			threats.empty() ? -1 : threats.back().aiKindOf);
	}
#if defined(RTS_DEBUG)
	const char* debugGetName() override { return "BeforeBuildingsFilter"; }
#endif
};

class PastMinimumRangeFilter final : public PartitionFilter
{
public:
	PastMinimumRangeFilter(const Weapon& weapon, const Object* owner, PartitionFilter* narrower) :
		m_weapon(weapon), m_owner(owner), m_narrower(narrower) {}
	Bool allow(Object* other) override
	{
		return (!m_narrower || m_narrower->allow(other)) && !m_weapon.isTooClose(m_owner, other);
	}
#if defined(RTS_DEBUG)
	const char* debugGetName() override { return "PastMinimumRangeFilter"; }
#endif

private:
	const Weapon& m_weapon;
	const Object* m_owner;
	PartitionFilter* m_narrower;
};

class IdlePostFilter final : public PartitionFilter
{
public:
	IdlePostFilter(const IdlePost& post, const Object* owner) : m_post(post), m_owner(owner) {}
	Bool allow(Object* candidate) override
	{
		const Object* body = idlePostBody(candidate);
		return !body->isStructure() && !body->isAirborneTarget() && !beyondIdleLeash(m_post, m_owner, body);
	}
#if defined(RTS_DEBUG)
	const char* debugGetName() override { return "IdlePostFilter"; }
#endif

private:
	const IdlePost& m_post;
	const Object* m_owner;
};
}

void AIUpdateInterface::noteIdlePostCommand(const AICommandParms& parms)
{
	const Bool internal = parms.m_cmdSource == CMD_FROM_AI;
	if (internal && (parms.m_cmd == AICMD_IDLE || parms.m_cmd == AICMD_MOVE_AWAY_FROM_UNIT))
		return;
	m_idlePost.command(internal && !parms.m_retailPlannerOrder,
		parms.m_cmd == AICMD_ATTACK_OBJECT || parms.m_cmd == AICMD_FORCE_ATTACK_OBJECT);
}

void AIUpdateInterface::attackFromIdle(Object* enemy, const AICommandParms& attack)
{
	const Bool free = isFreeForIdlePost();
	const Bool returnEnded = m_idlePost.phase == IdlePost::Phase::Returning && isIdle();
	aiDoCommand(&attack);
	if (m_idlePost.acceptTake(free, targetsIdleEnemy(enemy), returnEnded))
		holdIdlePost(enemy);
}

void AIUpdateInterface::holdIdlePost(const Object* enemy)
{
	Object* obj = getObject();
	if (!obj->isKindOf(KINDOF_HORDE) && HordeContain::getAnchor(obj))
		return;
	const Player* owner = obj->getControllingPlayer();
	if (!owner || !owner->isPlayableSide() || obj->getContainedBy() || !obj->isMobile() || obj->isStructure() ||
		obj->isKindOf(KINDOF_SIEGEENGINE) || obj->isKindOf(KINDOF_MONSTER) || !isDoingGroundMovement() ||
		enemy->isStructure() || enemy->isAirborneTarget())
		return;
	const auto* stances = StancesBehavior::findForUnit(obj);
	if (stances && stances->getStance() == AttributeModifierRules::STANCE_AGGRESSIVE)
		return;
	const Coord3D& at = *obj->getPosition();
	m_idlePost.hold(at.x, at.y, at.z, obj->getOrientation(), obj->getVisionRange());
}

void AIUpdateInterface::updateIdlePost()
{
	if (m_idlePost.phase != IdlePost::Phase::None)
		followIdlePost(isAttacking() ? getGoalObject() : nullptr);
}

void AIUpdateInterface::takeFromIdlePost(Object* enemy)
{
	AICommandParms attack(AICMD_ATTACK_OBJECT, CMD_FROM_AI);
	attack.m_obj = enemy;
	attack.m_intValue = NO_MAX_SHOTS_LIMIT;
	aiDoCommand(&attack);
}

void AIUpdateInterface::followIdlePost(Object* target)
{
	Object* obj = getObject();
	if (obj->isEffectivelyDead() || obj->getContainedBy())
	{
		dropIdlePost();
		return;
	}
	const Object* body = target && !target->isEffectivelyDead() ? idlePostBody(target) : nullptr;
	const Coord3D post = {m_idlePost.x, m_idlePost.y, m_idlePost.z};
	const auto seek = [&]() {
		IdlePostFilter filter(m_idlePost, obj);
		return getNextMoodTarget(TRUE, FALSE, TRUE, 0.0f, FALSE, &filter);
	};
	const auto withinPost = [&](Real distance) {
		const Coord3D& at = *obj->getPosition();
		return sqr(at.x - post.x) + sqr(at.y - post.y) <= sqr(distance);
	};
	const auto walkHome = [&]() {
		const IdlePost::Homeward way = IdlePost::homeward(withinPost(PATHFIND_CELL_SIZE_F), isIdle());
		if (!way.walks)
		{
			if (way.endsAttack)
				privateIdle(CMD_FROM_AI);
			dropIdlePost();
			return;
		}
		m_idlePost.startReturn();
		privateIdle(CMD_FROM_AI);
		privateMoveToPosition(&post, CMD_FROM_AI);
	};
	switch (m_idlePost.step(TheGameLogic->getFrame(), body != nullptr,
		body && beyondIdleLeash(m_idlePost, obj, body), isIdle(), withinPost(2.0f * PATHFIND_CELL_SIZE_F)))
	{
		case IdlePost::Step::GiveUp:
			dropIdlePostTarget();
			walkHome();
			break;
		case IdlePost::Step::WalkHome:
			if (Object* enemy = seek())
				takeFromIdlePost(enemy);
			else
				walkHome();
			break;
		case IdlePost::Step::Scan:
			if ((TheGameLogic->getFrame() + obj->getID()) % std::max(1u, LogicRate::HORDE_REFRESH_STEPS) == 0)
				if (Object* enemy = seek())
					takeFromIdlePost(enemy);
			break;
		case IdlePost::Step::Arrive:
			dropIdlePost();
			if (obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN)
			{
				const Coord3D& at = *obj->getPosition();
				const Coord3D ahead = {at.x + 100.0f * WWMath::Cos(m_idlePost.facing),
					at.y + 100.0f * WWMath::Sin(m_idlePost.facing), at.z};
				privateFacePosition(&ahead, CMD_FROM_AI);
			}
			break;
		case IdlePost::Step::Stay:
			break;
	}
}

void AIUpdateInterface::traceOrder(const AICommandParms& parms)
{
	if (parms.m_cmdSource == CMD_FROM_AI || parms.m_cmd == AICMD_IDLE || isIssuingOwnCommand())
		return;
	const Object* anchor = HordeContain::getAnchor(getObject());
	const AIUpdateInterface* horde = anchor ? anchor->getAI() : nullptr;
	m_tracedOrderFrame = RetailProbeWorld::tracedHandOver(m_tracedOrderFrame,
		horde && horde != this ? horde->getTracedOrderFrame() : 0, TheGameLogic->getFrame());
}

void AIUpdateInterface::aiDoCommand(const AICommandParms* parms)
{
	// TheSuperHackers @info The AiCommandParms for m_obj, m_otherObj and m_team should be null tested before use.
	// These variables could relate to a deleted object when a pending command is reconstituted.

	if (!isAllowedToRespondToAiCommands(parms))
		return;
	if (!StrafeAreaUpdate::acceptsCommand(*getObject(), parms->m_cmdSource))
		return;
	if (HeldAttackRules::ignoreReaction(m_hasHeldAttack, parms->m_cmd))
		return;
	traceOrder(*parms);
	EmotionTrackerUpdate::interruptScriptedFear(getObject());
	m_retailPlannerAttackTarget = INVALID_ID;
	m_retailPlannerOrderActive = FALSE;
	m_retailRingReturn = FALSE;
	noteIdlePostCommand(*parms);
	m_hasHeldAttack = isAttackCommand(parms->m_cmd) && waitsForFirstReload();
	if (m_hasHeldAttack)
	{
		m_heldAttack.store(*parms);
		wakeUpNow();
		return;
	}
	if (parms->m_retailPlannerOrder)
	{
		m_retailPlannerOrderActive = TRUE;
		m_retailPlannerIssuedFrame = TheGameLogic->getFrame();
		m_retailPlannerPathRevision = 0;
		m_retailPlannerBlockedRevision = 0;
	}
	if (parms->m_cmdSource != CMD_FROM_AI && !isFollowingRetailGroupRoute())
		clearRetailGroupIdentity();
	m_idleStructureTarget = INVALID_ID;
	if (parms->m_cmdSource != CMD_FROM_AI)
	{
		m_hasArrivalFacing = FALSE;
		m_orientingAfterMove = FALSE;
	}

	if (parms->m_cmdSource != CMD_FROM_AI)
		StancesBehavior::onExplicitOrder(getObject());

	switch (parms->m_cmd)
	{
		case AICMD_MOVE_TO_POSITION:
		case AICMD_MOVE_TO_POSITION_EVEN_IF_SLEEPING:
			privateMoveToPosition(&parms->m_pos, parms->m_cmdSource);
			if (parms->m_obj && getAIStateType() == AI_MOVE_TO)
			{
				m_retailGroupRouteLeader = parms->m_obj->getID();
				m_retailGroupRouteFrame = TheGameLogic->getFrame();
			}
			break;
		case AICMD_MOVE_TO_POSITION_AND_ORIENT:
			privateMoveToPosition(&parms->m_pos, parms->m_cmdSource);
			if (getAIStateType() == AI_MOVE_TO)
			{
				m_arrivalFacing = parms->m_angle;
				m_hasArrivalFacing = TRUE;
			}
			break;
		case AICMD_MOVE_TO_OBJECT:
			privateMoveToObject(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_TIGHTEN_TO_POSITION:
			privateTightenToPosition(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE:
			privateMoveToAndEvacuate(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE_AND_EXIT:
			privateMoveToAndEvacuateAndExit(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_IDLE:
			privateIdle(parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH:
			privateFollowWaypointPath(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_AS_TEAM:
			privateFollowWaypointPathAsTeam(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_EXACT:
			privateFollowWaypointPathExact(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT:
			privateFollowWaypointPathAsTeamExact(parms->m_waypoint, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_PATH:
		{
			std::vector<Coord3D> coords = parms->m_coords;
			if (parms->m_intValue && parms->m_obj)
				startFollowPath(&coords, nullptr, parms->m_cmdSource, FALSE, parms->m_obj->getID());
			else
				privateFollowPath(&coords, parms->m_obj, parms->m_cmdSource, FALSE);
			break;
		}
		case AICMD_FOLLOW_PATH_APPEND:
			privateFollowPathAppend(&parms->m_pos, parms->m_cmdSource);
			break;
		case AICMD_FOLLOW_EXITPRODUCTION_PATH:
		{
			std::vector<Coord3D> coords = parms->m_coords;
			privateFollowPath(&coords, parms->m_obj, parms->m_cmdSource, TRUE);
			break;
		}
		case AICMD_ATTACK_OBJECT:
			if (parms->m_retailPlannerOrder && parms->m_obj)
				m_retailPlannerAttackTarget = parms->m_obj->getID();
			else if (parms->m_idleStructureAttack && parms->m_obj)
				m_idleStructureTarget = parms->m_obj->getID();
			privateAttackObject(parms->m_obj, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_FORCE_ATTACK_OBJECT:
			privateForceAttackObject(parms->m_obj, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_GUARD_RETALIATE:
			privateGuardRetaliate( parms->m_obj, &parms->m_pos, parms->m_intValue, parms->m_cmdSource );
			break;
		case AICMD_ATTACK_TEAM:
			privateAttackTeam(parms->m_team, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACK_POSITION:
			privateAttackPosition(&parms->m_pos, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_RETAIL_HORDE_ATTACK_OBJECT:
		case AICMD_RETAIL_HORDE_ATTACK_POSITION:
			privateRetailHordeAttack(*parms);
			break;
		case AICMD_ATTACKMOVE_TO_POSITION:
			privateAttackMoveToPosition(&parms->m_pos, parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_ATTACKMOVE_TO_POSITION_AND_ORIENT:
			privateAttackMoveToPosition(&parms->m_pos, parms->m_intValue, parms->m_cmdSource);
			if (getAIStateType() == AI_ATTACK_MOVE_TO)
			{
				m_arrivalFacing = parms->m_angle;
				m_hasArrivalFacing = TRUE;
			}
			break;
		case AICMD_ATTACKFOLLOW_WAYPOINT_PATH:
			privateAttackFollowWaypointPath(parms->m_waypoint, parms->m_intValue, FALSE, parms->m_cmdSource);
			break;
		case AICMD_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM:
			privateAttackFollowWaypointPath(parms->m_waypoint, parms->m_intValue, TRUE, parms->m_cmdSource);
			break;
		case AICMD_HUNT:
			privateHunt(parms->m_cmdSource);
			break;
		case AICMD_ATTACK_AREA:
			privateAttackArea(parms->m_polygon, parms->m_cmdSource);
			break;
		case AICMD_REPAIR:
			privateRepair(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_RESUME_CONSTRUCTION:
			privateResumeConstruction(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_GET_HEALED:
			privateGetHealed(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_GET_REPAIRED:
			privateGetRepaired(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_ENTER://///////////////////////////////////////////////////////////////
			privateEnter(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_DOCK:
			privateDock(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_EXIT:////////////////////////////////////////////////////////////////////
			privateExit(parms->m_obj, parms->m_cmdSource);
			break;
		case AICMD_EXIT_INSTANTLY://///////////////////////////////////////////////////////
			privateExitInstantly( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_EVACUATE://///////////////////////////////////////////////////////////
			privateEvacuate(parms->m_intValue, parms->m_cmdSource);
			break;
		case AICMD_EVACUATE_INSTANTLY:////////////////////////////////////////////////////
			privateEvacuateInstantly( parms->m_intValue, parms->m_cmdSource );
			break;
		case AICMD_GO_PRONE:
			privateGoProne(&parms->m_damage, parms->m_cmdSource);
			break;
		case AICMD_GUARD_POSITION:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->getCurrentStateID() == AI_GUARD_RETALIATE )
			{
				state->clear();
			}

			privateGuardPosition(&parms->m_pos, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_OBJECT:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->getCurrentStateID() == AI_GUARD_RETALIATE )
			{
				state->clear();
			}

			privateGuardObject(parms->m_obj, (GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_TEAM:
			privateGuardTeam(static_cast<UnsignedInt>(parms->m_intValue), parms->m_cmdSource);
			break;
		case AICMD_GUARD_TUNNEL_NETWORK:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->getCurrentStateID() == AI_GUARD_RETALIATE )
			{
				state->clear();
			}

			privateGuardTunnelNetwork((GuardMode)parms->m_intValue, parms->m_cmdSource);
			break;
		}
		case AICMD_GUARD_AREA:
		case AICMD_GUARD_AREA_FROM_POSITION:
		{
			//Kris: Aug 18, 2003 -- If you were retaliating and ordered to enter guard mode,
			//the state needs to be cleared before doing so or else we leave the state too
			//late and clear data AFTER we go into the new guard mode causing units to
			//move to zero (bottom left corner).
			AIStateMachine *state = getStateMachine();
			if( state && state->getCurrentStateID() == AI_GUARD_RETALIATE )
			{
				state->clear();
			}

			privateGuardArea(parms->m_polygon, (GuardMode)parms->m_intValue, parms->m_cmdSource,
				parms->m_cmd == AICMD_GUARD_AREA_FROM_POSITION ? &parms->m_pos : nullptr);
			break;
		}
		case AICMD_FACE_OBJECT:
			privateFaceObject( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_FACE_POSITION:
			privateFacePosition( &parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_RAPPEL_INTO:
			privateRappelInto( parms->m_obj, parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON:
			privateCommandButton( parms->m_commandButton, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON_OBJ:
			privateCommandButtonObject( parms->m_commandButton, parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_COMMANDBUTTON_POS:
			privateCommandButtonPosition( parms->m_commandButton, &parms->m_pos, parms->m_cmdSource );
			break;
		case AICMD_WANDER:
			privateWander( parms->m_waypoint, parms->m_cmdSource );
			break;
		case AICMD_WANDER_IN_PLACE:
			privateWanderInPlace(parms->m_cmdSource);
			break;
		case AICMD_PANIC:
			privatePanic( parms->m_waypoint, parms->m_cmdSource );
			break;
		case AICMD_BUSY:
			privateBusy( parms->m_cmdSource );
			break;
		case AICMD_MOVE_AWAY_FROM_UNIT:
			privateMoveAwayFromUnit( parms->m_obj, parms->m_cmdSource );
			break;
		case AICMD_RETAIL_SCRIPTED_FEAR:
			privateRetailScriptedFear( parms->m_obj, parms->m_intValue != 0, parms->m_cmdSource );
			break;
		default:
			DEBUG_CRASH(("unhandled AI command!"));
			break;
	}
}


//-------------------------------------------------------------------------------------------------
// AI Command Interface implementation for AIUpdateInterface
//

/**
 * Move to given position(s)
 */
void AIUpdateInterface::privateMoveToPosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	if (!isIdle() && cmdSource == CMD_FROM_AI) {
		// This is an internally generated move to, and we are in a non-idle state. [8/19/2003]
		// Our state could be the source of this command, so
		// Move for 20 seconds [8/19/2003]
		// Things like attack state don't take kindly to being booted out unceremoniously. jba. [8/19/2003]
		setGoalPositionClipped(pos, cmdSource);
		m_blockedFrames = 0;
		m_isBlocked = FALSE;
		m_isBlockedAndStuck = FALSE;
		getStateMachine()->setTemporaryState(AI_MOVE_TO, LOGICFRAMES_PER_SECOND * 20);
	} else {
		// Normal user or script command, just do it. [8/19/2003]
		getStateMachine()->clear();
		setGoalPositionClipped(pos, cmdSource);
		m_blockedFrames = 0;
		m_isBlocked = FALSE;
		m_isBlockedAndStuck = FALSE;
		setLastCommandSource( cmdSource );
		getStateMachine()->setState( AI_MOVE_TO );
	}

}

//-------------------------------------------------------------------------------------------------
/**
 * Move to given object
 */
void AIUpdateInterface::privateMoveToObject( Object *obj, CommandSourceType cmdSource )
{
	// the dead don't listen very well
	if (m_isAiDead)
		return;

	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( obj );
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_MOVE_TO );

}

//----------------------------------------------------------------------------------------
// Face a specified object -- succeed when facing
//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateFaceObject( Object *obj, CommandSourceType cmdSource )
{
	if( !getObject()->isMobile() )
	{
		return;
	}

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( obj );
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FACE_OBJECT );
}

//----------------------------------------------------------------------------------------
// Face a specified position -- succeed when facing
//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateFacePosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if( !getObject()->isMobile() )
	{
		return;
	}

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FACE_POSITION );
}

//----------------------------------------------------------------------------------------
// Rappel into target and devastate contents (if not empty).
// If target is null, rappel to ground.
//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateRappelInto( Object *target, const Coord3D& pos, CommandSourceType cmdSource )
{

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( target );
	setGoalPositionClipped(&pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_RAPPEL_INTO );
}


//----------------------------------------------------------------------------------------
/**
 * Move to given position(s)
 * If transportExits, transport returns and deletes itself.
 */
void AIUpdateInterface::privateMoveToAndEvacuate( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );

	m_stateMachine->setState( AI_MOVE_AND_EVACUATE );
}

//----------------------------------------------------------------------------------------
/**
 * Move to given position(s)
 * If transportExits, transport returns and deletes itself.
 */
void AIUpdateInterface::privateMoveToAndEvacuateAndExit( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	m_blockedFrames = 0;
	m_isBlocked = FALSE;
	m_isBlockedAndStuck = FALSE;
	setLastCommandSource( cmdSource );

	getStateMachine()->setState( AI_MOVE_AND_EVACUATE_AND_EXIT);

}

//----------------------------------------------------------------------------------------
/**
 * Enter idle state.
 */
void AIUpdateInterface::idleSelf(CommandSourceType cmdSource)
{
	getStateMachine()->clear();
	getStateMachine()->setState(AI_IDLE);
	setLastCommandSource(cmdSource);
}

void AIUpdateInterface::privateIdle(CommandSourceType cmdSource)
{
	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	idleSelf(cmdSource);

	ContainModuleInterface *contain = getObject()->getContain();
	if (contain)
	{
		const ContainedItemsList* items = contain->getContainedItemsList();
		if (items)
		{
			for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
			{
				Object* obj = *it;
				AIUpdateInterface* ai = obj ? obj->getAI() : nullptr;
				if (ai)
					ai->aiIdle(cmdSource);
			}
		}
	}

}

//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isIdle() const
{
	const AIStateMachine *state = getStateMachine();
	if (state->getTemporaryState() == AI_BUSY)
		return FALSE;
	if( state->getCurrentStateID() == AI_IDLE )
	{
		return TRUE;
	}
	return state->isInIdleState();
}

//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isAttacking() const
{
	return getStateMachine()->isInAttackState();
}

//----------------------------------------------------------------------------------------
//Definition of busy -- when explicitly in the busy state. Moving or attacking is not considered busy!
//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isBusy() const
{
	const AIStateMachine *state = getStateMachine();
	return state->isInBusyState() || (state->getTemporaryState() == AI_BUSY);
}

//----------------------------------------------------------------------------------------
Bool AIUpdateInterface::isClearingMines() const
{
	// if we are attacking with an anti-mine weapon, we are clearing mines, regardless
	// of our target.

	if (!getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING))
		return FALSE;

	const Weapon* weapon = getObject()->getCurrentWeapon();
	if (!weapon)
		return FALSE;

	if ((weapon->getAntiMask() & WEAPON_ANTI_MINE) == 0)
		return FALSE;

	return TRUE;
}

//----------------------------------------------------------------------------------------
/**
 * Take the shortest path towards pos in order to tighten up a formation
 */
void AIUpdateInterface::privateTightenToPosition( const Coord3D *pos, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( nullptr );
	setGoalPositionClipped(pos, cmdSource);
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_MOVE_AND_TIGHTEN );
}
//----------------------------------------------------------------------------------------
/**
 * Is this moving out of the way of another unit.
 */
Bool AIUpdateInterface::isMovingAwayFrom(Object *obj)	 const
{
	ObjectID id = obj->getID();
	if (m_stateMachine->getTemporaryState() == AI_MOVE_OUT_OF_THE_WAY) {
		if (m_moveOutOfWay1 == id) return TRUE;
		if (m_moveOutOfWay2 == id) return TRUE;
	}
	return FALSE;
}

Bool AIUpdateInterface::isSteppingAsideForAlly() const
{
	if (m_stateMachine->getTemporaryState() != AI_MOVE_OUT_OF_THE_WAY)
		return FALSE;
	const Object* requester = TheGameLogic->findObjectByID(m_moveOutOfWay1);
	return requester && getObject()->getRelationship(requester) == ALLIES;
}

void AIUpdateInterface::holdForWeaponUntil(UnsignedInt frame)
{
	m_weaponMovementHoldUntil = std::max(m_weaponMovementHoldUntil, frame);
}

//----------------------------------------------------------------------------------------
/**
 * Is this moving out of the way of another unit.
 */
Bool AIUpdateInterface::isMoving() const
{
	if (isIdle()) {
		return false;
	}
	if (m_locomotorGoalType != NONE) {
		return TRUE;
	}
	if (m_isMoving) {
		return TRUE;
	}
	return FALSE;
}

void AIUpdateInterface::askAlliesToMove(Path* path)
{
	if (!path)
		return;
	Object* object = getObject();
	Bool ask = path->getBlockedByAlly() && !object->isKindOf(KINDOF_NO_COLLIDE);
	if (object->isKindOf(KINDOF_HORDE) && !TheAI->getAiData()->m_hordesWaitForHordes)
		ask = FALSE;
	if (object->getTemplate()->getRotWKObjectData().crushAllies || object->isKindOf(KINDOF_PATH_THROUGH_INFANTRY))
		ask = TRUE;
	if (object->testStatus(OBJECT_STATUS_RAMPAGING) || object->testStatus(OBJECT_STATUS_FLEE_OFF_MAP) ||
		object->getLogicModelConditions().test(MODELCONDITION_CHARGING))
		ask = FALSE;
	if (ask)
		TheAI->pathfinder()->moveAllies(object, path);
}

//----------------------------------------------------------------------------------------
/**
 * Move out of the way of another unit.
 */
void AIUpdateInterface::privateMoveAwayFromUnit( Object *unit, CommandSourceType cmdSource )
{
	if (unit && m_retailGroupRouteLeader != INVALID_ID && ignoreRetailGroupAnchorContact(unit))
		return;
	// the dead don't listen very well
	if (isAiInDeadState() || (getObject()->isMobile() == FALSE) || !isAllowedToMoveAwayFromUnit())
	{
		return;
	}
	if (unit && unit->isKindOf(KINDOF_SHIP) && !getObject()->isKindOf(KINDOF_SHIP) &&
		TheTerrainLogic && TheTerrainLogic->isUnderwater(unit->getPosition()->x, unit->getPosition()->y) &&
		!TheTerrainLogic->isUnderwater(getObject()->getPosition()->x, getObject()->getPosition()->y))
	{
		return;
	}

	// TheSuperHacker @bugfix Mauller 26/05/2025 Fix dereferencing a nullptr when a delayed ai command refers to a deleted object.
	// This can occur when a hacker is told to move away from an object when in its hacking state and is transitioning to a movement state.
	if (!unit)
		return;

	ObjectID id = unit->getID();
	if (m_stateMachine->getTemporaryState() == AI_MOVE_OUT_OF_THE_WAY) {
		if (m_moveOutOfWay1 == id) {
			if (m_isBlocked) {
				setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND*2); // cheat for 2 seconds.
			}
			return;
		}
		if (m_moveOutOfWay2 == id) {
			if (m_isBlocked) {
				setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND*2); // cheat for 2 seconds.
			}
			return;
		}
	}
	const SpawnBehaviorInterface* guardPost = guardPostOfNewborn(*unit);
	const Bool stepsAsideAsGuard = guardPost && isFootGuardOf(*getObject(), unit->getProducerID()) &&
		areGuardsOf(*guardPost, *getObject(), *unit);
	const GuardExitRequests::Requesters heldRequesters{static_cast<UnsignedInt>(m_moveOutOfWay1), static_cast<UnsignedInt>(m_moveOutOfWay2)};
	if (!stepsAsideAsGuard)
	{
		m_moveOutOfWay2 = m_moveOutOfWay1;
		m_moveOutOfWay1 = id;
	}
	Object *obj2 = TheGameLogic->findObjectByID(m_moveOutOfWay2);
	Path *path2 = nullptr;
	if (obj2 && obj2->getAI()) {
		path2 = obj2->getAI()->getPath();
	}

	Path* unitPath = nullptr;
	if (unit && unit->getAI()) {
		unitPath = unit->getAI()->getPath();
	}
	if (unitPath == nullptr && (!unit || !unit->isKindOf(KINDOF_HORDE))) return;
	Path *newPath = stepsAsideAsGuard
		? TheAI->pathfinder()->getGuardStepAsidePath(*getObject(), *unit, guardPost->getSpawnsLeavingByTheExit())
		: TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, obj2, path2);
	if (newPath==nullptr && !stepsAsideAsGuard && !canPathThroughUnits())	{
		setCanPathThroughUnits(TRUE);
		newPath = TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, obj2, path2);
	}

	if (newPath) {
		const Object* self = getObject();
		const ObjectID selfProducerId = self->getProducerID();
		const ObjectID reqProducerId = unit->getProducerID();
		const Object* producer = selfProducerId != INVALID_ID ? TheGameLogic->findObjectByID(selfProducerId) : nullptr;
		const Bool dropExit = PatrolExitYieldRules::shouldDropProductionExitOnYield(
			m_stateMachine->getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH,
			static_cast<unsigned int>(selfProducerId),
			static_cast<unsigned int>(reqProducerId),
			producer && producer->getSpawnBehaviorInterface() != nullptr,
			producer && producer->isKindOf(KINDOF_STRUCTURE),
			self->isKindOf(KINDOF_HORDE) || HordeContain::isHordeMember(self),
			unit->isKindOf(KINDOF_HORDE) || HordeContain::isHordeMember(unit));
		if (stepsAsideAsGuard)
		{
			if (m_stateMachine->getTemporaryState() == AI_MOVE_OUT_OF_THE_WAY)
				m_stateMachine->forceEndTemporaryState();
			const auto requesters = GuardExitRequests::requestersAfter(heldRequesters, id, true);
			m_moveOutOfWay1 = static_cast<ObjectID>(requesters.latest);
			m_moveOutOfWay2 = static_cast<ObjectID>(requesters.previous);
		}
		destroyPath();
		m_path = newPath;
		wakeUpNow();
		m_stateMachine->setTemporaryState(AI_MOVE_OUT_OF_THE_WAY, 10*LOGICFRAMES_PER_SECOND);
		if (dropExit)
		{
			if (m_stateMachine->getTemporaryState() == AI_MOVE_OUT_OF_THE_WAY)
				m_stateMachine->setDropExitAfterYield(TRUE);
			else if (m_stateMachine->getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH)
				m_stateMachine->dropExitProductionToIdle();
		}
		askAlliesToMove(m_path);
	}

}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPath( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS );
}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPathExact( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT );
}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPathAsTeam( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM );
}

//----------------------------------------------------------------------------------------
/**
 * Start following the path from the given point
 */
void AIUpdateInterface::privateFollowWaypointPathAsTeamExact( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT );
}

//----------------------------------------------------------------------------------------
void AIUpdateInterface::privateFollowPathAppend( const Coord3D *pos, CommandSourceType cmdSource )
{
	// We're adding a dynamic waypoint!
	Bool effectivelyMoving = isMoving() || isWaitingForPath();

	const AIStateType state = getAIStateType();
	if ((state == AI_FOLLOW_PATH || state == AI_FOLLOW_FORMATION_PATH) &&
		getStateMachine()->getGoalPathSize() > 0 && effectivelyMoving)
	{
		//We already have a path, so simply add the point to the end of it!
		getStateMachine()->addToGoalPath(pos);
	}
	else if (effectivelyMoving)
	{
		//Our unit is moving to a point already so simply add our waypoint after that point
		//and convert it to a waypoint command!
		std::vector<Coord3D> path;
		path.push_back( *getGoalPosition() );
		path.push_back( *pos );
		privateFollowPath( &path, nullptr, cmdSource, false );
	}
	else
	{
		//Hopefully we're idle or doing something that doesn't require movement.
		std::vector<Coord3D> path;
		path.push_back( *pos );
		privateFollowPath( &path, nullptr, cmdSource, false );
	}
}

//----------------------------------------------------------------------------------------
/**
 * Follow the path defined by the given array of points
 */
void AIUpdateInterface::privateFollowPath( std::vector<Coord3D>* path, Object *ignoreObject, CommandSourceType cmdSource, Bool exitProduction )
{
	startFollowPath(path, ignoreObject, cmdSource, exitProduction, INVALID_ID);
}

void AIUpdateInterface::startFollowPath(std::vector<Coord3D>* path, Object* ignoreObject, CommandSourceType cmdSource,
	Bool exitProduction, ObjectID retailGroupLeader)
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	// clear current state machine
	getStateMachine()->clear();
	m_retailGroupRouteLeader = retailGroupLeader;
	m_retailGroupRouteFrame = retailGroupLeader != INVALID_ID ? TheGameLogic->getFrame() : 0;

	if (!path->empty()) {
		const Coord3D goal = (*path)[path->size()-1];
		getStateMachine()->setGoalPosition(&goal);
	}
	// set path info
	getStateMachine()->setGoalPath( path );


	// set the command source
	setLastCommandSource( cmdSource );

	ignoreObstacle(ignoreObject);

	// start us following
	StateID state = AI_FOLLOW_PATH;
	if (exitProduction)
		state = AI_FOLLOW_EXITPRODUCTION_PATH;
	else if (retailGroupLeader != INVALID_ID && TheAI->getAiData()->m_waitForOthers)
		state = AI_FOLLOW_FORMATION_PATH;
	getStateMachine()->setState(state);

}

Bool AIUpdateInterface::isFollowingRetailGroupRoute() const
{
	const StateID state = getStateMachine()->getCurrentStateID();
	return m_retailGroupRouteLeader != INVALID_ID && (state == AI_FOLLOW_PATH || state == AI_FOLLOW_FORMATION_PATH);
}

Bool AIUpdateInterface::isPlainFlightMove() const
{
	return m_curLocomotor && m_curLocomotor->getAppearance() == LOCO_GIANT_BIRD &&
		!isDoingGroundMovement() && !getGoalObject() &&
		GoalReservationRules::plainFlight(getAIStateType() == AI_MOVE_TO, getStateMachine()->getTemporaryState() != INVALID_STATE_ID) &&
		getLastCommandSource() != CMD_FROM_AI && !getObject()->getContainedBy();
}

Bool AIUpdateInterface::isPlainGroundMove() const
{
	if (getAIStateType() != AI_MOVE_TO || getGoalObject() || getLastCommandSource() == CMD_FROM_AI ||
		getObject()->getContainedBy() || !isDoingGroundMovement())
		return FALSE;
	const auto* horde = dynamic_cast<const HordeAIUpdate*>(this);
	return !horde || horde->isMovingToPlainDestination();
}


Bool AIUpdateInterface::isMovingWithRetailGroup() const
{
	return isFollowingRetailGroupRoute() ||
		(m_retailGroupRouteLeader != INVALID_ID && getStateMachine()->getCurrentStateID() == AI_MOVE_TO);
}

Bool AIUpdateInterface::isWaitingForFormationWaypoint() const
{
	return m_waitingForFormationWaypoint && getStateMachine()->getCurrentStateID() == AI_FOLLOW_FORMATION_PATH &&
		getStateMachine()->getTemporaryState() == INVALID_STATE_ID;
}

namespace
{
Bool wasDamagedWithinFormationWait(const Object& object)
{
	UnsignedInt damageFrame;
	if (const HordeContain* horde = HordeContain::get(&object))
	{
		damageFrame = horde->getLastMemberDamageFrame();
		if (damageFrame == 0)
			return FALSE;
	}
	else
	{
		const BodyModuleInterface* body = object.getBodyModule();
		const UnsignedInt* lastDamage = body ? body->getLastDamageTimestamp() : nullptr;
		if (!lastDamage)
			return FALSE;
		damageFrame = *lastDamage;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	return damageFrame <= now && now - damageFrame <= 4 * LOGICFRAMES_PER_SECOND;
}
}

Bool AIUpdateInterface::canAdvanceFormationWaypoint() const
{
	const Object* mover = getObject();
	const Player* player = mover->getControllingPlayer();
	if (!TheAI->getAiData()->m_waitForOthers || !player ||
		(m_curLocomotor && !m_curLocomotor->getWaitForFormation()) || wasDamagedWithinFormationWait(*mover))
		return TRUE;

	struct FormationWait
	{
		const Object* mover;
		Int waypoint;
		Bool waiting = FALSE;
		Bool damaged = FALSE;
	} wait{ mover, m_nextGoalPathIndex };
	player->iterateObjects([](Object* peer, void* data) {
		auto& group = *static_cast<FormationWait*>(data);
		if (group.damaged || peer == group.mover || peer->getFormationID() != group.mover->getFormationID())
			return;
		if (wasDamagedWithinFormationWait(*peer))
		{
			group.damaged = TRUE;
			return;
		}
		const AIUpdateInterface* ai = peer->getAI();
		if (!ai || ai->getStateMachine()->getCurrentStateID() != AI_FOLLOW_FORMATION_PATH)
			return;
		const Locomotor* locomotor = ai->getCurLocomotor();
		if ((!locomotor || locomotor->getWaitForFormation()) && ai->m_nextGoalPathIndex != group.waypoint)
			group.waiting = TRUE;
	}, &wait);
	return wait.damaged || !wait.waiting;
}

void AIUpdateInterface::clearRetailGroupIdentity()
{
	m_retailGroupRouteLeader = INVALID_ID;
	m_retailGroupRouteFrame = 0;
	m_waitingForFormationWaypoint = FALSE;
}

Bool AIUpdateInterface::ignoreRetailGroupAnchorContact(const Object* other) const
{
	const Object* object = getObject();
	const Object* anchor = HordeContain::get(object) ? object : object->getContainedBy();
	const Object* otherAnchor = HordeContain::get(other) ? other : other->getContainedBy();
	if (anchor != object && otherAnchor != other)
		return FALSE;
	const AIUpdateInterface* route = HordeContain::get(anchor) ? anchor->getAI() : nullptr;
	const AIUpdateInterface* otherRoute = HordeContain::get(otherAnchor) ? otherAnchor->getAI() : nullptr;
	const AIUpdateInterface* anchorAI = anchor == object ? route : otherRoute;
	const Object* infantry = anchor == object ? other : object;
	if (anchorAI && anchorAI->isFollowingRetailGroupRoute() && infantry->isMobile() &&
		infantry->isKindOf(KINDOF_INFANTRY) && !HordeContain::get(infantry) && object->getRelationship(other) == ALLIES)
		return TRUE;
	return route && otherRoute && route->m_retailGroupRouteLeader != INVALID_ID &&
		route->m_retailGroupRouteLeader == otherRoute->m_retailGroupRouteLeader &&
		route->m_retailGroupRouteFrame == otherRoute->m_retailGroupRouteFrame &&
		(route->isFollowingRetailGroupRoute() || route->isIdle()) &&
		(otherRoute->isFollowingRetailGroupRoute() || otherRoute->isIdle());
}

void AIUpdateInterface::endRetailGroupRoute(Bool arrived)
{
	if (m_retailGroupRouteLeader == INVALID_ID)
		return;
	if (!arrived)
		clearRetailGroupIdentity();
	m_waitingForPath = FALSE;
	TheAI->pathfinder()->removeGoal(getObject());
}

//----------------------------------------------------------------------------------------
/**
 * Attack given object
 */
void AIUpdateInterface::privateAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	if (!victim)
	{
		return;
	}

	if (!HordeContain::get(getObject()))
	{
		if (const HordeContain* enemy = HordeContain::get(victim))
		{
			victim = enemy->findAttackTarget(getObject(), ATTACK_NEW_TARGET, cmdSource);
			if (!victim)
				return;
		}
	}

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( victim );
	setLastCommandSource( cmdSource );
	if (cmdSource == CMD_FROM_AI)
		m_autoAttackOrigin = *getObject()->getPosition();
	getStateMachine()->setState( AI_ATTACK_OBJECT );

	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

void AIUpdateInterface::privateForceAttackObject( Object *victim, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (!victim) {
		return;
	}

	if (!HordeContain::get(getObject()))
	{
		if (const HordeContain* enemy = HordeContain::get(victim))
		{
			victim = enemy->findAttackTarget(getObject(), ATTACK_NEW_TARGET_FORCED, cmdSource);
			if (!victim)
				return;
		}
	}

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( victim );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_FORCE_ATTACK_OBJECT );

	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

void AIUpdateInterface::aiAttackWithRetailHordeWeapon(Object* victim, const Coord3D* position, WeaponSlotType slot)
{
	if (!victim && !position)
		return;
	AICommandParms parms(victim ? AICMD_RETAIL_HORDE_ATTACK_OBJECT : AICMD_RETAIL_HORDE_ATTACK_POSITION, CMD_FROM_AI);
	parms.m_obj = victim;
	if (position)
		parms.m_pos = *position;
	parms.m_intValue = slot;
	aiDoCommand(&parms);
}

void AIUpdateInterface::privateRetailHordeAttack(const AICommandParms& parms)
{
	AIStateMachine* state = getStateMachine();
	if (state->isLocked() ||
		parms.m_intValue < PRIMARY_WEAPON || parms.m_intValue >= WEAPONSLOT_COUNT)
		return;
	Object* source = getObject();
	WeaponSet& weapons = source->m_weaponSet;
	const auto slot = static_cast<WeaponSlotType>(parms.m_intValue);
	const WeaponSlotType oldSlot = weapons.getCurWeaponSlot();
	const WeaponLockType oldLock = weapons.getCurWeaponLockType();
	if (!weapons.getWeaponInWeaponSlot(slot) || (oldLock == LOCKED_PERMANENTLY && slot != oldSlot))
		return;

	const Bool attackObject = parms.m_cmd == AICMD_RETAIL_HORDE_ATTACK_OBJECT;
	Object* victim = parms.m_obj;
	if (attackObject)
	{
		if (const HordeContain* enemy = HordeContain::get(victim))
			victim = enemy->findAttackTarget(source, ATTACK_NEW_TARGET_FORCED, parms.m_cmdSource, slot);
		if (!victim || victim->isEffectivelyDead())
			return;
	}

	state->clear();
	state->setGoalObject(victim);
	if (!attackObject)
	{
		destroyPath();
		setGoalPositionClipped(&parms.m_pos, parms.m_cmdSource);
	}
	setLastCommandSource(parms.m_cmdSource);
	weapons.setWeaponLock(slot, LOCKED_TEMPORARILY);
	const StateID attackState = attackObject ? AI_FORCE_ATTACK_OBJECT : AI_ATTACK_POSITION;
	state->setState(attackState);
	if (state->getCurrentStateID() == attackState)
	{
		if (Weapon* weapon = weapons.getCurWeapon())
			weapon->setMaxShotCount(1);
	}
	else
	{
		weapons.restoreWeaponSelection(oldSlot, oldLock);
		source->adjustModelConditionForWeaponStatus();
	}
}

void AIUpdateInterface::privateGuardRetaliate( Object *victim, const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (!victim) {
		return;
	}

	if (!HordeContain::get(getObject()))
	{
		if (const HordeContain* enemy = HordeContain::get(victim))
		{
			victim = enemy->findAttackTarget(getObject(), ATTACK_NEW_TARGET, cmdSource);
			if (!victim)
				return;
		}
	}

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( victim );
	setGoalPositionClipped( pos, cmdSource );
	setLastCommandSource( cmdSource );
	if (cmdSource == CMD_FROM_AI)
		m_autoAttackOrigin = *getGoalPosition();
	getStateMachine()->setState( AI_GUARD_RETALIATE );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack the given team
 */
void AIUpdateInterface::privateAttackTeam( const Team *team, Int maxShotsToFire, CommandSourceType cmdSource )
{
	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalTeam( team );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_SQUAD );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack given spot
 */
void AIUpdateInterface::privateAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	Coord3D localPos = *pos;
	pos = nullptr;

	// ick... rather grody hack for disarming stuff. if we attack a position,
	// but have a "continue range" for the weapon, try to find a suitable object
	// to attack first.
	Weapon* weapon = getObject()->getCurrentWeapon();
	Real continueRange = weapon ? weapon->getContinueAttackRange() : 0.0f;
	if (continueRange > 0.0f)
	{
		// ick. set this bit so we can find the mine to go target, even if stealthed. (srj)
		getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IGNORING_STEALTH ) );
		PartitionFilterPossibleToAttack filterAttack(ATTACK_NEW_TARGET, getObject(), cmdSource);
		PartitionFilterSameMapStatus filterMapStatus(getObject());
		PartitionFilter *filters[] = { &filterAttack, &filterMapStatus, nullptr };
		Object* victim = ThePartitionManager->getClosestObject(&localPos, continueRange, FROM_CENTER_2D, filters);
		getObject()->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_IGNORING_STEALTH ) );

		if (victim)
		{
 			aiAttackObject(victim, maxShotsToFire, cmdSource);
			return;
		}
		else
		{
			// limit 'em to one shot, and fall thru.
			maxShotsToFire = 1;
		}
	}

	// if it's a contact weapon, we must be able to path to the target pos. if not, find a spot close by.
	// this fixes an obscure bug with mine-clearing: if you tell someone to clear mines and put the centerpoint
	// inside a building, the dozer/worker will just go thru the building to that spot. ick. so if you find that
	// this clause (below) is problematic, you'll probably have to find another way to fix this mine-clearing bug. (srj)
  // TheSuperHackers @bugfix Stubbjax 23/08/2026 Only find a new position if the target is not within the attack range of the weapon.
	// This allows contact weapons such as suicide bombs to immediately detonate without first pathing to a nearby position.
	if (weapon && weapon->isContactWeapon() && !weapon->isWithinAttackRange(getObject(), &localPos) && !isPathAvailable(&localPos))
	{
		FindPositionOptions fpOptions;
		fpOptions.minRadius = 0.0f;
		fpOptions.maxRadius = 100.0f;
		fpOptions.sourceToPathToDest = getObject();// This makes it find a place forWhom can get to.
		Coord3D tmp;
		if (ThePartitionManager->findPositionAround(&localPos, &fpOptions, &tmp))
			localPos = tmp;
	}

	getStateMachine()->clear();
	destroyPath();
	setGoalPositionClipped(&localPos, cmdSource);
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_POSITION );


	//Set the goal object to nullptr because if we are attacking a location, we need to be able to move up to it properly.
	//When this isn't set, the move aborts before getting into firing range, thus deadlocks.
	getStateMachine()->setGoalObject( nullptr );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack move to the given location
 */
void AIUpdateInterface::privateAttackMoveToPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	if (m_isAiDead || getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setGoalPositionClipped(pos, cmdSource);
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_MOVE_TO );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}

//----------------------------------------------------------------------------------------
/**
 * Attack move down a given waypoint path. If asTeam is TRUE, do so as a team.
 */
void AIUpdateInterface::privateAttackFollowWaypointPath( const Waypoint *way, Int maxShotsToFire, Bool asTeam, CommandSourceType cmdSource )
{
	if (m_isAiDead || getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	getStateMachine()->setGoalWaypoint( way );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( (asTeam ? AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM : AI_ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS) );

	// do this after setting it as the current state, as the max-shots-to-fire is reset in AttackState::onEnter()
	Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon)
		weapon->setMaxShotCount(maxShotsToFire);
}


//----------------------------------------------------------------------------------------
/**
 * Begin "seek and destroy"
 */
void AIUpdateInterface::privateHunt( CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_HUNT );
}

//----------------------------------------------------------------------------------------
/**
 * Begin "seek and destroy"
 */
void AIUpdateInterface::privateAttackArea( const PolygonTrigger *areaToGuard, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	m_areaToGuard = areaToGuard;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_ATTACK_AREA);
}

//----------------------------------------------------------------------------------------
/**
 * Repair the given object
 */
void AIUpdateInterface::privateRepair( Object *obj, CommandSourceType cmdSource )
{

	// there is no "default" way for generic objects to repair each other

}

//----------------------------------------------------------------------------------------
/**
	* Resume construction of object
	*/
void AIUpdateInterface::privateResumeConstruction( Object *obj, CommandSourceType cmdSource )
{

	// there is no "default" way for generic objects to resume construction

}

//----------------------------------------------------------------------------------------
/**
 * Get healed at the heal depot
 */
void AIUpdateInterface::privateGetHealed( Object *healDepot, CommandSourceType cmdSource )
{

  // sanity, if we can't get healed from here get outta here
	if( TheActionManager->canGetHealedAt( getObject(), healDepot, cmdSource ) == FALSE )
		return;

	// enter the heal dest for healing
	aiEnter( healDepot, cmdSource );

}

//----------------------------------------------------------------------------------------
/**
 * Get repaired at the repair depot
 */
void AIUpdateInterface::privateGetRepaired( Object *repairDepot, CommandSourceType cmdSource )
{

	// sanity, if we can't get repaired from here get out of here
	if( TheActionManager->canGetRepairedAt( getObject(), repairDepot, cmdSource ) == FALSE )
		return;

	// dock with the repair depot
	aiDock( repairDepot, cmdSource );

}

//----------------------------------------------------------------------------------------
/**
 * Enter the given object
 */
void AIUpdateInterface::privateEnter( Object *obj, CommandSourceType cmdSource )
{
	Object *me = getObject();
	if( me->isMobile() == FALSE )
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_NORMAL);

	if( TheActionManager->canEnterObject( me, obj, cmdSource, DONT_CHECK_CAPACITY ) )
	{
		ContainModuleInterface* contain = obj->getContain();
		OpenContain* open = contain && HordeContain::get(me) ? contain->asOpenContain() : nullptr;
		if (open && open->isHordePlaceTaken(me))
		{
			aiMoveToPosition(obj->getPosition(), cmdSource);
			return;
		}
		getStateMachine()->clear();
		getStateMachine()->setGoalObject( obj );
		setLastCommandSource( cmdSource );
		getStateMachine()->setState( AI_ENTER );
		if (open)
			open->reserveHordePlace(me);
	}
}

//----------------------------------------------------------------------------------------
/**
 * Dock with the given object
 */
void AIUpdateInterface::privateDock( Object *obj, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	getStateMachine()->clear();
	getStateMachine()->setGoalObject( obj );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_DOCK );
}


//----------------------------------------------------------------------------------------
/**
 * Get out of whatever it is inside of
 */
void AIUpdateInterface::privateExit( Object *objectToExit, CommandSourceType cmdSource )
{
	Object *us = getObject();
	if (!objectToExit)
	{
		objectToExit = us->getContainedBy();

		if (!objectToExit)
			return;
	}
	else
	{
		// TheSuperHackers @bugfix Caball009 / Okladnoj 10/08/2026 Don't process invalid exit commands,
		// because an object should not attempt to exit something it's not contained by.
		const ContainModuleInterface *contain = objectToExit->getContain();
		if (contain == nullptr || !contain->isContained(us))
			return;
	}

  if ( objectToExit->isDisabledByType( DISABLED_SUBDUED ) )
    return;

	// we must go thru this state (rather than calling exitObjectViaDoor directly!),
	// because a few containers might need to delay to allow
	// us to exit (eg, Chinooks must land), meaning we might have to wait a bit, and coordinate
	// with the container by actually NOTIFYING it that we want to exit...
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( objectToExit );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_EXIT );
}

//----------------------------------------------------------------------------------------
/**
 * Get out of whatever it is inside of this frame
 */
void AIUpdateInterface::privateExitInstantly( Object *objectToExit, CommandSourceType cmdSource )
{
	Object *us = getObject();
	if (!objectToExit)
	{
		objectToExit = us->getContainedBy();

		if (!objectToExit)
			return;
	}
	else
	{
		// TheSuperHackers @bugfix Caball009 / Okladnoj 10/08/2026 Don't process invalid exit commands,
		// because an object should not attempt to exit something it's not contained by.
		const ContainModuleInterface *contain = objectToExit->getContain();
		if (contain == nullptr || !contain->isContained(us))
			return;
	}

  if ( objectToExit->isDisabledByType( DISABLED_SUBDUED ) )
    return;

	// we must go thru this state (rather than calling exitObjectViaDoor directly!),
	// because a few containers might need to delay to allow
	// us to exit (eg, Chinooks must land), meaning we might have to wait a bit, and coordinate
	// with the container by actually NOTIFYING it that we want to exit...
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( objectToExit );
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_EXIT_INSTANTLY );
}


//----------------------------------------------------------------------------------------
/**
 * Get out of whatever it is inside of
 */
void AIUpdateInterface::doQuickExit( std::vector<Coord3D>* path )
{

	Bool locked = getStateMachine()->isLocked();
	getStateMachine()->unlock();

	// set path info
	getStateMachine()->setGoalPath( path );

	getStateMachine()->setTemporaryState( AI_FOLLOW_EXITPRODUCTION_PATH, 10*LOGICFRAMES_PER_SECOND);
	if (locked) {
		getStateMachine()->lock("Relocking in doQuickExit.");
	}
}

//----------------------------------------------------------------------------------------
/**
 * Empty its contents
 */
void AIUpdateInterface::privateEvacuate( Int exposeStealthUnits, CommandSourceType cmdSource )
{

  if ( getObject()->isDisabledByType( DISABLED_SUBDUED ) )
    return;


	ContainModuleInterface *contain = getObject()->getContain();
	if( contain )
	{
		if( exposeStealthUnits )
		{
			contain->markAllPassengersDetected();
		}
		contain->orderAllPassengersToExit( cmdSource, FALSE );
	}
}

//----------------------------------------------------------------------------------------
/**
 * Empty its contents this frame
 */
void AIUpdateInterface::privateEvacuateInstantly( Int exposeStealthUnits, CommandSourceType cmdSource )
{

  if ( getObject()->isDisabledByType( DISABLED_SUBDUED ) )
    return;


	ContainModuleInterface *contain = getObject()->getContain();
	if( contain )
	{
		if( exposeStealthUnits )
		{
			contain->markAllPassengersDetected();
		}
		contain->orderAllPassengersToExit( cmdSource, TRUE );
	}
}


//----------------------------------------------------------------------------------------
///< life altering state change, if this AI can do it
void AIUpdateInterface::privateGoProne( const DamageInfo *, CommandSourceType )
{
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Wander around
 */
void AIUpdateInterface::privateWander( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_WANDER);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setGoalWaypoint( way );
	getStateMachine()->setState( AI_WANDER );

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Wander around
 */
void AIUpdateInterface::privateWanderInPlace( CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_WANDER);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_WANDER_IN_PLACE );

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Panic
 */
void AIUpdateInterface::privatePanic( const Waypoint *way, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	//Resetting the locomotor here was initially added for scripting purposes. It has been moved
	//to the responsibility of the script to reset the locomotor before moving. This is needed because
	//other systems (like the battle drone) change the locomotor based on what it's trying to do, and
	//doesn't want to get reset when ordered to move.
	//chooseLocomotorSet(LOCOMOTORSET_PANIC);

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setGoalWaypoint( way );
	getStateMachine()->setState( AI_PANIC );

}

void AIUpdateInterface::privateRetailScriptedFear( Object *source, Bool quickRecovery, CommandSourceType cmdSource )
{
	if (!source || !getObject()->isMobile())
		return;

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setGoalObject( source );
	getStateMachine()->setState( AI_RETAIL_SCRIPTED_FEAR );
	m_scriptedFearQuickRecovery = quickRecovery;
	wakeUpNow();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Busy
 */
void AIUpdateInterface::privateBusy( CommandSourceType cmdSource )
{
	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_BUSY );
}

void AIUpdateInterface::setRetailSpawnBusyTime(UnsignedInt frames)
{
	getStateMachine()->setTemporaryState(AI_BUSY, static_cast<Int>(std::min<UnsignedInt>(frames, 60 * LOGICFRAMES_PER_SECOND)));
	wakeUpNow();
}

void AIUpdateInterface::setRetailThrownStuckTime(UnsignedInt frames)
{
	getStateMachine()->setTemporaryState(AI_BUSY, static_cast<Int>(std::min<UnsignedInt>(frames, 60 * LOGICFRAMES_PER_SECOND)), TRUE);
	wakeUpNow();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardPosition( const Coord3D *pos, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	if (m_guardTargetType[1] == GUARDTARGET_NONE) {
		m_guardTargetType[1] = GUARDTARGET_LOCATION;
	} else {
		m_guardTargetType[0] = GUARDTARGET_LOCATION;
	}
	Coord3D adjPos = *pos;
	if (cmdSource==CMD_FROM_PLAYER) {
		// Clip to playable area.
		Region3D r;
		TheTerrainLogic->getExtent(&r);
		if (!r.containsWithin(adjPos.asCoord2D()))
			adjPos = TheTerrainLogic->findClosestEdgePoint(&adjPos);
	}
	m_locationToGuard = adjPos;
	m_guardMode = guardMode;

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardTunnelNetwork( GuardMode guardMode, CommandSourceType cmdSource )
{
	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	m_guardMode = guardMode;

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD_TUNNEL_NETWORK );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardObject( Object *objectToGuard, GuardMode guardMode, CommandSourceType cmdSource )
{
	if (!objectToGuard)
		return;

	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	if (m_guardTargetType[1] == GUARDTARGET_NONE) {
		m_guardTargetType[1] = GUARDTARGET_OBJECT;
	} else {
		m_guardTargetType[0] = GUARDTARGET_OBJECT;
	}
	m_guardMode = guardMode;
	m_objectToGuard = objectToGuard->getID();

	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD );
}

void AIUpdateInterface::privateGuardTeam(UnsignedInt teamID, CommandSourceType cmdSource)
{
	if (!TheTeamFactory->findTeamByID(teamID) || !getObject()->isMobile() || getObject()->isKindOf(KINDOF_PROJECTILE))
		return;
	getStateMachine()->clear();
	m_guardTargetType[0] = GUARDTARGET_NONE;
	m_guardTargetType[1] = GUARDTARGET_TEAM;
	m_guardMode = GUARDMODE_NORMAL;
	m_teamToGuard = teamID;
	setLastCommandSource(cmdSource);
	getStateMachine()->setState(AI_GUARD);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/**
 * Guard the given spot
 */
void AIUpdateInterface::privateGuardArea( const PolygonTrigger *areaToGuard, GuardMode guardMode, CommandSourceType cmdSource,
	const Coord3D *origin )
{
	if (!areaToGuard || areaToGuard->isRetired())
		return;

	if (getObject()->isMobile() == FALSE)
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	if (m_guardTargetType[1] == GUARDTARGET_NONE) {
		m_guardTargetType[1] = GUARDTARGET_AREA;
	} else {
		m_guardTargetType[0] = GUARDTARGET_AREA;
	}
	m_areaToGuard = areaToGuard;
	m_guardMode = guardMode;

	if (origin)
		m_locationToGuard = *origin;
	else
		m_areaToGuard->getCenterPoint(&m_locationToGuard);
	m_objectToGuard = INVALID_ID; //just in case.
	getStateMachine()->clear();
	setLastCommandSource( cmdSource );
	getStateMachine()->setState( AI_GUARD );
}


/// if we are attacking "fromID", stop that and attack "toID" instead
void AIUpdateInterface::transferAttack(ObjectID fromID, ObjectID toID)
{
	Object *newTarget = TheGameLogic->findObjectByID( toID );

	if (m_currentVictimID == fromID)
		m_currentVictimID = toID;

	Object* goalObj = getStateMachine()->getGoalObject();
	if (goalObj && goalObj->getID() == fromID)
		getStateMachine()->setGoalObject( newTarget );

	//Transfer the turrets too this frame.
	for( Int i = 0; i < MAX_TURRETS; i++ )
	{
		goalObj = getTurretTargetObject( (WhichTurretType)i, FALSE );
		if( goalObj && goalObj->getID() == fromID )
		{
			setTurretTargetObject( (WhichTurretType)i, newTarget, TRUE );
		}
	}

}

//----------------------------------------------------------------------------------------------------------
/**
 * Indicate who we are attacking.
 */
void AIUpdateInterface::setCurrentVictim( const Object *victim )
{
	if (victim == nullptr)
	{
		// be paranoid, in case we are called from dtors, etc.
		if (m_currentVictimID != INVALID_ID)
		{
			Object* self = getObject();
			Object* target = TheGameLogic->findObjectByID(m_currentVictimID);
			if (self != nullptr && target != nullptr)
			{
				AIUpdateInterface* targetAI = target->getAI();
				if (targetAI)
				{
					targetAI->addTargeter(self->getID(), FALSE);
				}
			}
		}

		m_currentVictimID = INVALID_ID;
	}
	else
	{
		// we don't add a targeter here, since we usually want to defer
		// that until we are actually aiming (as opposed to, say, approaching)
		// the victim.
		m_currentVictimID = victim->getID();
	}
}

/**
 * Who is our current victim?
 */
Object *AIUpdateInterface::getCurrentVictim() const
{
	if (m_currentVictimID != INVALID_ID)
		return TheGameLogic->findObjectByID( m_currentVictimID );

	return nullptr;
}

// if we are attacking a position (and NOT an object), return it. otherwise return null.
const Coord3D *AIUpdateInterface::getCurrentVictimPos() const
{
	if (getObject()->testStatus(OBJECT_STATUS_IS_ATTACKING))
	{
		if (m_currentVictimID == INVALID_ID)
		{
			return getStateMachine()->getGoalPosition();
		}
	}

	return nullptr;
}


/**
 * Set the behavior modifier for this agent
 */
void AIUpdateInterface::setAttitude( AttitudeType tude )
{
	m_attitude = tude;
}

/**
 * Get the current behavior modifier state
 */
AttitudeType AIUpdateInterface::getAttitude() const
{
	return m_attitude;
}

/**
 * Return the current state the AI is in.
 */
AIStateType AIUpdateInterface::getAIStateType() const
{
	return (AIStateType)getStateMachine()->getCurrentStateID();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ignoreObstacle( const Object *obj )
{
	m_ignoreObstacleID = obj ? obj->getID() : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::ignoreObstacleID( ObjectID id )
{
	m_ignoreObstacleID = id;
}

//-------------------------------------------------------------------------------------------------
ObjectID AIUpdateInterface::getIgnoredObstacleID() const
{
	return m_ignoreObstacleID;
}

//-------------------------------------------------------------------------------------------------
Object* AIUpdateInterface::getEnterTarget()
{
	AIStateType stateType = getAIStateType();

	if( stateType != AI_ENTER &&
			stateType != AI_GUARD_TUNNEL_NETWORK &&
			stateType != AI_GET_REPAIRED )
		return nullptr;

	return getStateMachine()->getGoalObject();
}

//-------------------------------------------------------------------------------------------------
void AIUpdateInterface::setLastCommandSource( CommandSourceType source )
{
	m_lastCommandSource = source;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt AIUpdateInterface::getMoodMatrixValue() const
{
	UnsignedInt returnVal = 0;
	// seems like a weird way to get my controlling object, but I don't see another
	if (!getStateMachine())
	{
		return returnVal;
	}

	const Object *owner = getObject();
	Player *player = owner->getControllingPlayer();

	if (!player)
	{
		return returnVal;
	}

	if (player->getPlayerType() == PLAYER_HUMAN)
	{
		returnVal |= MM_Controller_Player;
		// Human units don't have a mood.

	}
	else
	{
		returnVal |= MM_Controller_AI;
		switch (getAttitude())
		{
			case ATTITUDE_SLEEP:			returnVal |= MM_Mood_Sleep; break;
			case ATTITUDE_PASSIVE:		returnVal |= MM_Mood_Passive; break;
			case ATTITUDE_NORMAL:			returnVal |= MM_Mood_Normal; break;
			case ATTITUDE_ALERT:			returnVal |= MM_Mood_Alert; break;
			case ATTITUDE_AGGRESSIVE:	returnVal |= MM_Mood_Aggressive; break;
			default:
				DEBUG_CRASH(("Unknown mood '%d' in getMoodMatrixValue. (Team '%s'). Using normal. (jkmcd)", getAttitude(), getObject()->getTeam()->getName().str() ));
				returnVal |= MM_Mood_Normal;
				break;
		}
	}

	if (getLocomotorSet().getValidSurfaces() & LOCOMOTORSURFACE_AIR)
	{
		returnVal |= MM_UnitType_Air;
	}
	else
	{
		if (m_turretAI[0] != nullptr)
		{
			returnVal |= MM_UnitType_Turreted;
		}
		else
		{
			returnVal |= MM_UnitType_NonTurreted;
		}
	}

	return returnVal;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt AIUpdateInterface::getMoodMatrixActionAdjustment( MoodMatrixAction action ) const
{
	// Angry Mob Members (but not Nexi) are never subject to moods. In particular,
	// they must never, ever, ever convert a move into an attack move, or Bad Things
	// will happen, since MobMemberSlavedUpdate expects a moveto to remain a moveto.
	// Mark L sez that members do not, in fact, need any mood adjustment whatsoever,
	// since the mood of the nexus wants to control all this anyway. Unfortunately, there
	// is no KINDOF_MOB_MEMBER, and we don't want to add one at the eleventh hour...
	// this, however, is a unique and safe combination that applies only to mob members. (srj)
	if (getObject()->isKindOf(KINDOF_INFANTRY) && getObject()->isKindOf(KINDOF_IGNORED_IN_GUI))
	{
		return MAA_Action_Ok;
	}

	UnsignedInt moodMatrix = getMoodMatrixValue();
	UnsignedInt returnVal = 0;

	if (moodMatrix & MM_Controller_Player)
	{
		// Player-controlled units can always do actions (from a mood perspective, at any rate)
		returnVal = MAA_Action_Ok;
		return returnVal;
	}

	returnVal = MAA_Action_Ok;
	switch (action)
	{
		case MM_Action_Idle:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_Ok | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok | MAA_Affect_Range_WaitForAttack; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_Ok | MAA_Affect_Range_Alert; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_Ok | MAA_Affect_Range_Aggressive; break;
			}
			break;
		}
		case MM_Action_Move:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_To_Idle | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok | MAA_Affect_Range_WaitForAttack; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_To_AttackMove | MAA_Affect_Range_Alert; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_To_AttackMove | MAA_Affect_Range_Aggressive; break;
			}
			break;
		}
		case MM_Action_Attack:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_To_Idle | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_Ok; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_Ok; break;
			}
			break;
		}
		case MM_Action_AttackMove:
		{
			switch( moodMatrix & MM_Mood_Bitmask )
			{
				case MM_Mood_Sleep:				returnVal = MAA_Action_To_Idle | MAA_Affect_Range_IgnoreAll; break;
				case MM_Mood_Passive:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Normal:			returnVal = MAA_Action_Ok; break;
				case MM_Mood_Alert:				returnVal = MAA_Action_Ok | MAA_Affect_Range_Alert; break;
				case MM_Mood_Aggressive:	returnVal = MAA_Action_Ok | MAA_Affect_Range_Aggressive; break;
			}
			break;
		}
	};

	return returnVal;
}

//----------------------------------------------------------------------------------------------
void AIUpdateInterface::wakeUpAndAttemptToTarget()
{
	if (!isIdle()) {
		return;
	}

	UnsignedInt now = TheGameLogic->getFrame();
	m_nextMoodCheckTime = now;
	m_randomlyOffsetMoodCheck = TRUE;
}

//----------------------------------------------------------------------------------------------
/**
 * Reset when we should next look for a target. Usually called by *Idle::onEnter
 */
void AIUpdateInterface::resetNextMoodCheckTime()
{
	UnsignedInt now = TheGameLogic->getFrame();
	m_nextMoodCheckTime = now + TheAI->getAiData()->m_forceIdleFramesCount;
	m_randomlyOffsetMoodCheck = TRUE;
}

//----------------------------------------------------------------------------------------------
void AIUpdateInterface::setNextMoodCheckTime( UnsignedInt frame )
{
	m_nextMoodCheckTime = frame;
	m_randomlyOffsetMoodCheck = false;
}

void AIUpdateInterface::lookForTargetEarly(UnsignedInt frame)
{
	const auto check = AttackRetaliationRules::lookEarly({m_nextMoodCheckTime, m_randomlyOffsetMoodCheck != FALSE}, frame);
	m_nextMoodCheckTime = check.nextFrame;
	m_randomlyOffsetMoodCheck = check.drawPending;
}



Bool AIUpdateInterface::canAutoAcquireWhileStealthed() const
{
  if ( getObject() && getObject()->getStealth() && getObject()->getStealth()->isGrantedBySpecialPower() )
    return TRUE;
  return getAIUpdateModuleData()->m_autoAcquireEnemiesWhenIdle & AAS_Idle_Stealthed;
}


//----------------------------------------------------------------------------------------------
static Bool looksAroundFromOwnCloak(const Object* obj, Bool idleFlag, Bool stances)
{
	auto cloak = InvisibilityUpdate::describeCloak(obj);
	const auto& threats = obj->getTemplate()->getRotWKObjectData().threatBreakdowns;
	if (!threats.empty())
		cloak.aiKind = threats.back().aiKindOf;
	cloak.idleFlag = idleFlag != FALSE;
	cloak.stances = stances != FALSE;
	cloak.stealthModule = obj->getStealth() != nullptr;
	return AttackRetaliationRules::looksAroundWhileCloaked(cloak);
}

/**
 * Return the next object that our mood suggests we should attack.
 */
Object* AIUpdateInterface::getNextMoodTarget( Bool calledByAI, Bool calledDuringIdle, Bool pursueBeyondWeaponRange,
	Real attackMoveRadius, Bool afterAttack, PartitionFilter* groundUnitReach, Bool independentTurret )
{
	if (m_rampageUntil || m_fearUntil > TheGameLogic->getFrame() || waitsForFirstReload())
		return nullptr;

	Object *obj = getObject();
	if (const auto* runOff = RunOffMapBehavior::find(obj); runOff && runOff->isRunning())
		return nullptr;
	const Object* horde = obj->getContainedBy();
	if (horde && horde->getContain()->isHordeContain())
		return nullptr;

	if (obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_NO_AUTO_ACQUIRE))
		return nullptr;

	if (calledDuringIdle && !allowsIdleScan())
		return nullptr;

	if (obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY)) {
		return nullptr;  // we are doing a special ability.  Shouldn't auto-acquire a target at this time.  jba.
	}

	const AIUpdateModuleData* d = getAIUpdateModuleData();
	const auto* stances = StancesBehavior::findForUnit(obj);

	if (calledDuringIdle)
	{
		if (!AttackRetaliationRules::allowsIdleAutoAcquire(
			(d->m_autoAcquireEnemiesWhenIdle & AAS_Idle) != 0, stances != nullptr))
		{
			return nullptr;
		}
	}

// srj sez: this should ignore calledDuringIdle, despite what the name of the bit implies.
	if (isAttacking() && BitIsSet(d->m_autoAcquireEnemiesWhenIdle, AAS_Idle_Not_While_Attacking))
	{
		return nullptr;
	}

	//Check if unit is stealthed... is so we won't acquire targets unless he has
	//AutoAcquireWhenIdle = Yes Stealthed.
	if ( calledDuringIdle )
	{
		if( obj->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
		{
			if( !canAutoAcquireWhileStealthed() )
			{
  			const Object *container = obj->getContainedBy();
				if( ! (container && container->getContain()->isPassengerAllowedToFire()) &&
				!looksAroundFromOwnCloak(obj, (d->m_autoAcquireEnemiesWhenIdle & AAS_Idle) != 0, stances != nullptr) )
  			{
					// Sorry, stealthed and not allowed to idle fire when stealthed.
					// Being in a firing container is an exception to this veto.
  				return nullptr;
  			}
			}
		}
	}

	UnsignedInt now = TheGameLogic->getFrame();

	const bool guardScan = calledByAI && calledDuringIdle && stances && isIdle();
	if (guardScan)
	{
		if (now < m_nextMoodCheckTime)
			return nullptr;
		setNextMoodCheckTime(BuildingReachRules::nextGuardScan(now, TheAI->getAiData()->m_guardEnemyScanRate));
	}

	// Check if team auto targets same victim.
	Object *teamVictim = nullptr;
	if (calledByAI && attackMoveRadius == 0.0f && obj->getTeam()->getPrototype()->getTemplateInfo()->m_attackCommonTarget)
	{
		teamVictim = obj->getTeam()->getTeamTargetObject();
		if (teamVictim) {
			// Make sure we can attack the team victim.  Mixed teams can acquire aircraft, and units
			// like toxin tractors shouldn't acquire aircraft. jba. [8/27/2003]
			CanAttackResult result = obj->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, teamVictim, CMD_FROM_AI, (WeaponSlotType)-1,
				KnockbackRules::TargetSearch::Acquire);
			if( result != ATTACKRESULT_POSSIBLE && result != ATTACKRESULT_POSSIBLE_AFTER_MOVING ) {
				teamVictim = nullptr; // Can't attack him. jba [8/27/2003]
			}
		}

		if (teamVictim && groundUnitReach && !groundUnitReach->allow(teamVictim))
			teamVictim = nullptr;

		if (teamVictim && getAttitude()>=ATTITUDE_NORMAL)
			return teamVictim;
	}

	DEBUG_ASSERTCRASH(m_nextMoodCheckTime != 0, ("m_nextMoodCheckTime should never be zero here."));

	if (calledByAI && !guardScan)
	{
		// make sure it's time to check again.
		if (now < m_nextMoodCheckTime)
			return nullptr;

		Int checkRate = d->m_moodAttackCheckRate;
		m_nextMoodCheckTime = now + checkRate;
		if (m_randomlyOffsetMoodCheck)
		{
			Int halfRate = checkRate >> 1;
			m_nextMoodCheckTime = (UnsignedInt)((Int)m_nextMoodCheckTime + GameLogicRandomValue(-halfRate, halfRate));
			m_randomlyOffsetMoodCheck = FALSE;
		}
	}

	Real rangeToFindWithin = TheAI->getAdjustedVisionRangeForObject(obj, AI_VISIONFACTOR_MOOD);

	if (rangeToFindWithin <= 0.0f)
		return nullptr;

	//If we are contained by an object, add it's bounding radius so that large buildings can auto acquire everything in
	//outer ranges. Calculating this from the center is bad... although this code makes it possible to acquire a target
	//outside of range, but in that case, it'll just fail and continue.
	const Object *container = obj->getContainedBy();
	if( container )
	{
		rangeToFindWithin += container->getGeometryInfo().getBoundingCircleRadius();
	}

	std::optional<PartitionFilterLastAttackedBy> retaliation;
	UnsignedInt moodMatrixVal = getMoodMatrixValue();
	if ((moodMatrixVal & MM_Controller_AI) && (moodMatrixVal & MM_Mood_Passive))
	{
		BodyModuleInterface *bmi = obj->getBodyModule();
		if (!bmi)
			return nullptr;

		//Kris: August 26, 2003
		//Do not allow units that healed me to get acquired! They are our friends!!!
		if( bmi->getLastDamageInfo()->in.m_damageType != DAMAGE_HEALING )
		{
			if (attackMoveRadius > 0.0f)
				retaliation.emplace(obj);
			else
			{
				Object* attacker = TheGameLogic->findObjectByID(bmi->getLastDamageInfo()->in.m_sourceID);
				if (!attacker)
					return attacker;
				CanAttackResult result = obj->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, attacker, CMD_FROM_AI, (WeaponSlotType)-1,
					KnockbackRules::TargetSearch::Acquire);
				if ((result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING) &&
					(!groundUnitReach || groundUnitReach->allow(attacker)))
					return attacker;
				return nullptr;
			}
		}
	}
	UnsignedInt flags = AI::CAN_ATTACK;
	if (!scansAllRound())
		flags |= AI::USE_HORDE_VISION;
	if (calledDuringIdle)
		flags |= AI::IDLE_SCAN;
	if (hasOrderInForce())
		flags |= AI::ORDER_IN_FORCE;
	if (TheAI->getAiData()->m_attackUsesLineOfSight) {
		if (obj->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT)) {
			flags |= AI::CAN_SEE;
		}
	}

	if (TheAI->getAiData()->m_attackIgnoreInsignificantBuildings) {
		flags |= AI::IGNORE_INSIGNIFICANT_BUILDINGS;
	}

	const auto& threats = obj->getTemplate()->getRotWKObjectData().threatBreakdowns;
	const Bool isArcherAIKind = !threats.empty() && threats.back().aiKindOf == RetailAIKindOf::ARCHER;
	if (AttackRetaliationRules::allowsBuildingAcquire({
		calledDuringIdle && !hasOrderInForce(),
		(d->m_autoAcquireEnemiesWhenIdle & AAS_Idle_Attack_Buildings) != 0,
		stances != nullptr,
		obj->isKindOf(KINDOF_HORDE) != FALSE,
		obj->isKindOf(KINDOF_ARCHER) != FALSE,
		isArcherAIKind != FALSE}))
	{
		flags |= AI::ATTACK_BUILDINGS;
	}

	// if we're called by AI, and are human controlled, then our AI will not
	// allow us to pursue the target. therefore, we should ensure that we only
	// look for targets that are already within attack range (as opposed to vision range).
	const Bool holdsGround = stances && StancesBehavior::holdsGround(stances->getStance());
	if (guardScan && afterAttack && !holdsGround)
		flags |= AI::FULL_STRUCTURE_VISION;
	if (holdsGround ||
		(!stances && calledByAI && !pursueBeyondWeaponRange && obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN))
	{
		flags |= AI::WITHIN_ATTACK_RANGE;
	}

	// Instead of shroud affecting the ability to attack, it affects the ability to target.
	// The same checks apply as the old WeaponSet check (now commented out, search for getShroudedStatus)
	if( calledByAI &&
			obj->getControllingPlayer() &&
			obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN
		)
	{
		flags |= AI::UNFOGGED;
	}

	if (holdsGround)
		flags |= AI::HOLD_GROUND_CLOSE_RANGE;
	const Bool freeHero = obj->isKindOf(KINDOF_HERO) && !retaliation;
	const Bool weighsByCircle = AttackRetaliationRules::weighsWholeCircles({calledDuringIdle != FALSE,
		obj->isKindOf(KINDOF_HERO) != FALSE, retaliation.has_value(), attackMoveRadius > 0.0f, independentTurret != FALSE});
	if (weighsByCircle)
		flags |= AI::IDLE_HERO;
	BeforeBuildingsFilter beforeBuildings;
	const Weapon* farThrow = calledDuringIdle && !retaliation && attackMoveRadius <= 0.0f ? firstWeaponOfIdleFarThrower() : nullptr;
	Object *newVictim = AttackRetaliationRules::idleTarget(calledDuringIdle != FALSE,
		freeHero && !weighsByCircle, [&](bool unitsOnly) {
			PartitionFilter* narrowed = retaliation ? static_cast<PartitionFilter*>(&*retaliation) :
				unitsOnly ? &beforeBuildings : nullptr;
			std::optional<PastMinimumRangeFilter> pastMinimumRange;
			if (farThrow)
				narrowed = &pastMinimumRange.emplace(*farThrow, obj, narrowed);
			return TheAI->findClosestEnemy(obj, rangeToFindWithin, flags, getAttackInfo(), narrowed,
				attackMoveRadius, groundUnitReach);
		});
	if (newVictim && newVictim->isStructure() && calledDuringIdle &&
		obj->isMobile() && !obj->isStructure() && obj->isKindOf(KINDOF_SIEGEENGINE))
	{
		Bool hasUsableWeaponNotTooClose = FALSE;
		if (obj->isCurWeaponLocked())
		{
			const Weapon* weapon = obj->getCurrentWeapon();
			hasUsableWeaponNotTooClose = weapon && !weapon->isTooClose(obj, newVictim);
		}
		else
		{
			for (Int slot = PRIMARY_WEAPON; slot < WEAPONSLOT_COUNT; ++slot)
			{
				const WeaponSlotType weaponSlot = static_cast<WeaponSlotType>(slot);
				Weapon* weapon = obj->getWeaponInWeaponSlot(weaponSlot);
				if (!weapon)
					continue;
				if ((obj->getWeaponInWeaponSlotCommandSourceMask(weaponSlot) & (1u << CMD_FROM_AI)) == 0)
					continue;
				if (weapon->estimateWeaponDamage(obj, newVictim) <= 0.0f)
					continue;
				if (!weapon->isTooClose(obj, newVictim))
				{
					hasUsableWeaponNotTooClose = TRUE;
					break;
				}
			}
		}
		if (AttackRetaliationRules::rejectsIdleSiegeBuildingInsideMinRange(
			true, true, false, true, true, hasUsableWeaponNotTooClose != FALSE))
		{
			newVictim = nullptr;
		}
	}

/*
DEBUG_LOG(("GNMT frame %d: %s %08lx (con %s %08lx) uses range %f, flags %08lx, %s finds %s %08lx",
	now,
	obj->getTemplate()->getName().str(),
	obj,
	container ? container->getTemplate()->getName().str() : "",
	container,
	rangeToFindWithin,
	flags,
	getAttackInfo() != nullptr && getAttackInfo() != TheScriptEngine->getDefaultAttackInfo() ? "ATTACKINFO," : "",
	newVictim ? newVictim->getTemplate()->getName().str() : "",
	newVictim
));
*/

	if (newVictim)
	{
		if (obj->isKindOf(KINDOF_CREEP) && std::getenv("GENERALSX_TEST_COMMANDS"))
			fprintf(stderr, "TEST creep acquire frame=%u creep=%u victim=%u distanceSq=%.2f vision=%.2f\n",
				now, static_cast<unsigned>(obj->getID()), static_cast<unsigned>(newVictim->getID()),
				ThePartitionManager->getDistanceSquared(obj, newVictim, FROM_CENTER_2D), rangeToFindWithin);
		CRCDEBUG_LOG(("AIUpdateInterface::getNextMoodTarget() - %d is attacking %d", obj->getID(), newVictim->getID()));
/*
srj debug hack. ignore.
Int ot = getTmpValue();
if (ot!=0&&now>ot&&now-ot<=4)
ot=ot;
setTmpValue(now);
*/
	}

	return newVictim;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::hasNationalism() const
{
	if (const Player *player = getObject()->getControllingPlayer())
	{
		///@todo Find a better way to represent nationalism without hard coding here (CBD)
		static const UpgradeTemplate *nationalismTemplate = TheUpgradeCenter->findUpgrade( "Upgrade_Nationalism" );
		if (nationalismTemplate != nullptr)
		{
			return player->hasUpgradeComplete( nationalismTemplate );
		}
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::hasFanaticism() const
{
	if (const Player *player = getObject()->getControllingPlayer())
	{
		///@todo Find a better way to represent fanaticism without hard coding here (MAL)
		static const UpgradeTemplate *fanaticismTemplate = TheUpgradeCenter->findUpgrade( "Upgrade_Fanaticism" );
		if (fanaticismTemplate != nullptr)
		{
			return player->hasUpgradeComplete( fanaticismTemplate );
		}
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
// TheSuperHackers @info The classic Nationalism Bonus implementation.
// Is not great, because Nationalism and Fanaticism bonuses are not disabled when leaving the horde.
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::evaluateNationalismBonusClassic( Bool inHorde, Bool allowNationalism )
{
	Object *us = getObject();

	if( inHorde )
	{
		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );
	}
	else
	{
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );
	}

	if( allowNationalism && hasNationalism() )
	{
		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );

		if ( hasFanaticism() )
		{
			us->setWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
		}
		else
		{
			us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
		}
	}
	else
	{
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
	}
}

// ------------------------------------------------------------------------------------------------
// TheSuperHackers @bugfix The fixed Nationalism Bonus implementation.
// Nationalism and Fanaticism are now tied to the horde status.
// And Fanaticism is no longer dependent on Nationalism.
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::evaluateNationalismBonus( Bool inHorde, Bool allowNationalism )
{
	Object *us = getObject();

	if( inHorde )
	{
		us->setWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );

		if( allowNationalism && hasNationalism() )
		{
			us->setWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
		}

		if( allowNationalism && hasFanaticism() )
		{
			us->setWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
		}
	}
	else
	{
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_HORDE );
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM );
		us->clearWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM );
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateCommandButton( const CommandButton *commandButton, CommandSourceType cmdSource )
{
	if( !commandButton )
	{
		return;
	}

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//First of all, it's quite possible to get this far with an object incapable of performing such a task. Scripts will have
	//entire teams of multiple unit types and want to order units to do something... if they can, great.. if not, ignore.
	Object *owner = getObject();
	if( owner )
	{
		AIUpdateInterface *ai = owner->getAI();
		if( ai )
		{
			//Make sure the owner has the same command button.
			const CommandSet *commandSet = TheControlBar->findCommandSet( owner->getCommandSetString() );
			if( commandSet )
			{
				for( int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
				{
					const CommandButton *aCommandButton = commandSet->getCommandButton(i);
					if( commandButton == aCommandButton )
					{
						//We found the matching command button so now order the unit to do what the button wants.
						switch( commandButton->getCommandType() )
						{
							//ONLY NO TARGET VIA AI BUTTONS NEED BE IMPLEMENTED HERE!
							case GUI_COMMAND_STOP:
								ai->aiIdle( cmdSource );
								break;
							default:
								if( owner->getName().isNotEmpty() )
								{
									DEBUG_CRASH( ("AIUpdate::privateCommandButton() -- unit %s ('%s'), command %s not implemented.",
										owner->getTemplate()->getName().str(), owner->getName().str(), commandButton->getTextLabel().str() ) );
								}
								else
								{
									DEBUG_CRASH( ("AIUpdate::privateCommandButton() -- unit %s, command %s not implemented.",
										owner->getTemplate()->getName().str(), commandButton->getTextLabel().str() ) );
								}
						}
					}
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateCommandButtonPosition( const CommandButton *commandButton, const Coord3D *pos, CommandSourceType cmdSource )
{
	if( !commandButton )
	{
		return;
	}

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//First of all, it's quite possible to get this far with an object incapable of performing such a task. Scripts will have
	//entire teams of multiple unit types and want to order units to do something... if they can, great.. if not, ignore.
	Object *owner = getObject();
	if( owner )
	{
		AIUpdateInterface *ai = owner->getAI();
		if( ai )
		{
			//Make sure the owner has the same command button.
			const CommandSet *commandSet = TheControlBar->findCommandSet( owner->getCommandSetString() );
			if( commandSet )
			{
				for( int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
				{
					const CommandButton *aCommandButton = commandSet->getCommandButton(i);
					if( commandButton == aCommandButton )
					{
						//We found the matching command button so now order the unit to do what the button wants.
						switch( commandButton->getCommandType() )
						{
							//LOCATION BASED COMMANDS ONLY VIA AI
							case GUI_COMMAND_NONE:
							default:
								if( owner->getName().isNotEmpty() )
								{
									DEBUG_CRASH( ("AIUpdate::privateCommandButtonPosition() -- unit %s ('%s'), command %s not implemented.",
										owner->getTemplate()->getName().str(), owner->getName().str(), commandButton->getTextLabel().str() ) );
								}
								else
								{
									DEBUG_CRASH( ("AIUpdate::privateCommandButtonPosition() -- unit %s, command %s not implemented.",
										owner->getTemplate()->getName().str(), commandButton->getTextLabel().str() ) );
								}
								break;
						}
					}
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::privateCommandButtonObject( const CommandButton *commandButton, Object *obj, CommandSourceType cmdSource )
{
	if( !commandButton || !obj )
		return;

	if (getObject()->isKindOf(KINDOF_PROJECTILE))
		return;

	//First of all, it's quite possible to get this far with an object incapable of performing such a task. Scripts will have
	//entire teams of multiple unit types and want to order units to do something... if they can, great.. if not, ignore.
	Object *owner = getObject();
	if( owner )
	{
		AIUpdateInterface *ai = owner->getAI();
		//Make sure the owner has the same command button.
		const CommandSet *commandSet = TheControlBar->findCommandSet( owner->getCommandSetString() );
		if( commandSet )
		{
			for( int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
			{
				const CommandButton *aCommandButton = commandSet->getCommandButton(i);
				if( commandButton == aCommandButton )
				{
					//We found the matching command button so now order the unit to do what the button wants.
					switch( commandButton->getCommandType() )
					{
						default:
						{
							AsciiString myName = owner->getTemplate()->getName().str();
							AsciiString myNickname;
							AsciiString targetName = obj->getTemplate()->getName().str();
							AsciiString targetNickname;
							if( owner->getName().isNotEmpty() )
							{
								myNickname.format( "('%s')", owner->getName().str() );
							}
							if( obj->getName().isNotEmpty() )
							{
								targetNickname.format( "('%s')", obj->getName().str() );
							}

							DEBUG_CRASH( ("AIUpdate::privateCommandButtonPosition() -- unit %s %s, command %s at unit %s %s not implemented.",
								myName.str(), myNickname.str(), commandButton->getTextLabel().str(), targetName.str(), targetNickname.str() ) );
						}
					}
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
AIGroup *AIUpdateInterface::getGroup()
{
	return getObject()->getGroup();
}


///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::crc( Xfer *x )
{
	CRCGEN_LOG(("AIUpdateInterface::crc() begin - %8.8X", ((XferCRC *)x)->getCRC()));
	// extend base class
	UpdateModule::crc( x );

	xfer(x);

	CRCGEN_LOG(("AIUpdateInterface::crc() end - %8.8X", ((XferCRC *)x)->getCRC()));

}

void AIUpdateInterface::crcRetailAttackState(Xfer* xfer)
{
	xfer->xferObjectID(&m_idleStructureTarget);
	xfer->xferSnapshot(m_stateMachine);
}

void AIUpdateInterface::crcRetailLocomotion(Xfer* xfer)
{
	Int preFear = m_preFearLocomotorSet;
	xfer->xferInt(&preFear);
	xfer->xferBool(&m_emotionFearAction);
	Int set = m_curLocomotorSet;
	xfer->xferInt(&set);
	AsciiString name = m_curLocomotor ? m_curLocomotor->getTemplateName() : AsciiString();
	xfer->xferAsciiString(&name);
	xfer->xferSnapshot(m_curLocomotor);
}

void AIUpdateInterface::xfer( Xfer *xfer )
{
  // version
	const XferVersion currentVersion = 18;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

 // extend base class
  UpdateModule::xfer( xfer );

	xfer->xferUnsignedInt(&m_priorWaypointID);
	xfer->xferUnsignedInt(&m_currentWaypointID);
	xfer->xferSnapshot(m_stateMachine);
	xfer->xferBool(&m_isAiDead);
	xfer->xferBool(&m_isRecruitable);

	xfer->xferUnsignedInt(&m_nextEnemyScanTime);
	xfer->xferObjectID(&m_currentVictimID);
	xfer->xferReal(&m_desiredSpeed);
	xfer->xferUser(&m_lastCommandSource, sizeof(m_lastCommandSource));

	if (version < 5)
	{
		// TheSuperHackers @fix The original code effectively accessed m_guardTargetType[0], [1], [1], [2].
		// The last one is out-of-bounds and points to m_locationToGuard.
		static_assert(sizeof(m_locationToGuard) >= sizeof(m_guardTargetType[2]), "Xfer size must not exceed variable size");

		xfer->xferUser(&m_guardTargetType[0], sizeof(m_guardTargetType));
		xfer->xferUser(&m_guardTargetType[1], sizeof(m_guardTargetType[1]));
		xfer->xferUser(&m_locationToGuard, sizeof(m_guardTargetType[2]));
	}
	else
	{
		xfer->xferUser(m_guardTargetType, sizeof(m_guardTargetType));
	}

	xfer->xferCoord3D(&m_locationToGuard);

	xfer->xferObjectID(&m_objectToGuard);

	AsciiString triggerName;
	if (m_areaToGuard) triggerName = m_areaToGuard->getTriggerName();
	xfer->xferAsciiString(&triggerName);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		if (triggerName.isNotEmpty()) {
			m_areaToGuard = PolygonTrigger::findByName(triggerName, TRUE);
		}
	}

	AsciiString attackName;
	if (m_attackInfo)
		attackName = m_attackInfo->getName();
	xfer->xferAsciiString(&attackName);
	Bool hasAttackOverride = m_attackInfo != nullptr;
	if (version >= 11)
		xfer->xferBool(&hasAttackOverride);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		if (attackName.isNotEmpty() || (version >= 11 && hasAttackOverride))
			m_attackInfo = TheScriptEngine->getAttackInfo(attackName);
		else if (version >= 11)
			m_attackInfo = nullptr;
	}

	xfer->xferInt(&m_waypointCount);
	if (m_waypointCount<0 || m_waypointCount>MAX_WAYPOINTS) {
		DEBUG_CRASH(("Invalid waypoint count %d, max = %d", m_waypointCount, MAX_WAYPOINTS));
		throw SC_INVALID_DATA;
	}
	Int i;
	for (i=0; i<m_waypointCount; i++) {
		xfer->xferCoord3D(&m_waypointQueue[i]);
	}
	xfer->xferInt(&m_waypointIndex);
	xfer->xferBool(&m_executingWaypointQueue);

	UnsignedInt id = INVALID_WAYPOINT_ID;
	if (m_completedWaypoint) {
		id = m_completedWaypoint->getID();
	}
	xfer->xferUnsignedInt(&id);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_completedWaypoint = TheTerrainLogic->getWaypointByID(id);
	}

	xfer->xferBool(&m_waitingForPath);
	Bool gotPath = (m_path != nullptr);
	xfer->xferBool(&gotPath);
	if (xfer->getXferMode() == XFER_LOAD)	{
		if (gotPath) {
			m_path = newInstance(Path);
		}
	}
	if (gotPath) {
		xfer->xferSnapshot(m_path);
	}
	xfer->xferObjectID(&m_requestedVictimID);
	xfer->xferCoord3D(&m_requestedDestination);
	xfer->xferCoord3D(&m_requestedDestination2);

	// Not needed - we will recompute paths on load.
	//xfer->xferUnsignedInt(&m_pathTimestamp);

	xfer->xferObjectID(&m_ignoreObstacleID);
	xfer->xferReal(&m_pathExtraDistance);
	xfer->xferICoord2D(&m_pathfindGoalCell);
	m_pathfindGoalShape.transfer([&](auto& field) { xfer->xferUser(&field, sizeof(field)); });
	xfer->xferICoord2D(&m_pathfindCurCell);

	// Not needed - jba.
	//Int					m_blockedFrames;						///< Number of frames we've been blocked.
	//Real				m_curMaxBlockedSpeed;				///< Max speed we can have and not run into blocking things.
	//Bool				m_isBlocked;
	//Bool				m_isBlockedAndStuck;				///< True if we are stuck & need to recompute path.
	//Bool				m_isInUpdate;
	//Bool				m_fixLocoInPostProcess;

	xfer->xferUnsignedInt(&m_ignoreCollisionsUntil);
	xfer->xferUnsignedInt(&m_queueForPathFrame);
	xfer->xferCoord3D(&m_finalPosition);
	xfer->xferBool(&m_doFinalPosition);
	xfer->xferBool(&m_isAttackPath);
	xfer->xferBool(&m_isFinalGoal);
	xfer->xferBool(&m_isApproachPath);
	xfer->xferBool(&m_isSafePath);
	xfer->xferBool(&m_movementComplete);
	xfer->xferBool(&m_isSafePath);
	xfer->xferBool(&m_upgradedLocomotors);
	xfer->xferBool(&m_canPathThroughUnits);
	xfer->xferBool(&m_randomlyOffsetMoodCheck);
	xfer->xferObjectID(&m_repulsor1);
	xfer->xferObjectID(&m_repulsor2);

	if (version < 3)
	{
		Int lastFrameMoved = 0;
		xfer->xferInt(&lastFrameMoved);
	}

	xfer->xferObjectID(&m_moveOutOfWay1);
	xfer->xferObjectID(&m_moveOutOfWay2);

	if (xfer->getXferMode() == XFER_LOAD && version < 4)
	{
		// Read in from .ini
		//LocomotorSet			m_locomotorSet;
		AsciiString setName;
		if (m_curLocomotorSet > LOCOMOTORSET_INVALID && m_curLocomotorSet < LOCOMOTORSET_COUNT)
			setName = TheLocomotorSetNames[m_curLocomotorSet];

		xfer->xferAsciiString(&setName);

		if (setName.isNotEmpty())
			m_curLocomotorSet = (LocomotorSetType)INI::scanIndexList(setName.str(), TheLocomotorSetNames);

		m_fixLocoInPostProcess = TRUE;
	}
	else
	{
		if (xfer->getXferMode() == XFER_LOAD)
		{
			// our ctor choose a NORMAL set for us. it's simpler
			// to simply clear out whatever we have here and allow
			// xferSelfAndCurLocoPtr() to continue to require a pristine,
			// empty set. (srj)
			m_locomotorSet.clear();
			m_curLocomotor = nullptr;
		}
		m_locomotorSet.xferSelfAndCurLocoPtr(xfer, &m_curLocomotor);
		xfer->xferUser(&m_curLocomotorSet, sizeof(m_curLocomotorSet));
	}

	xfer->xferUser(&m_locomotorGoalType, sizeof(m_locomotorGoalType));
	xfer->xferCoord3D(&m_locomotorGoalData);

	for (i=0; i<MAX_TURRETS; i++) {
		if (m_turretAI[i]) {
			xfer->xferSnapshot(m_turretAI[i]);
		}
	}
	xfer->xferUser(&m_turretSyncFlag, sizeof(m_turretSyncFlag));
	xfer->xferUser(&m_attitude, sizeof(m_attitude));

	xfer->xferUnsignedInt(&m_nextMoodCheckTime);
	if (version == 1)
	{
		// surrender + demoralize
		UnsignedInt demoralizedFramesLeft = 0;
		xfer->xferUnsignedInt(&demoralizedFramesLeft);
		UnsignedInt surrenderedFramesLeft = 0;
		Int surrenderedPlayerIndex = 0;
		xfer->xferUnsignedInt(&surrenderedFramesLeft);
		xfer->xferInt(&surrenderedPlayerIndex);
	}
	else if (version == 2)
	{
		// demoralize only
		UnsignedInt tmp0 = 0;
		xfer->xferUnsignedInt(&tmp0);
	}
	else
	{
		// else no surrender or demoralize
	}

	xfer->xferObjectID(&m_crateCreated);
	if (version >= 6)
	{
		xfer->xferUnsignedInt(&m_fearUntil);
		xfer->xferUnsignedInt(&m_crushWarningUntil);
		xfer->xferCoord3D(&m_autoAttackOrigin);
		xfer->xferObjectID(&m_idleStructureTarget);
	}
	if (version < 3)
	{
		Int repulsorCountdown = 0;
		xfer->xferInt(&repulsorCountdown);
	}
	if (version >= 7)
	{
		xfer->xferUnsignedInt(&m_pathTimestamp);
		xfer->xferInt(&m_blockedFrames);
		xfer->xferReal(&m_curMaxBlockedSpeed);
		xfer->xferReal(&m_bumpSpeedLimit);
		xfer->xferBool(&m_isMoving);
		xfer->xferUnsignedInt(&m_moveStartFrame);
		xfer->xferBool(&m_isBlocked);
		xfer->xferBool(&m_isBlockedAndStuck);
		xfer->xferBool(&m_retryPath);
	}
	if (version >= 8)
		xfer->xferObjectID(&m_retailPlannerAttackTarget);
	if (version >= 9)
	{
		xfer->xferBool(&m_retailPlannerOrderActive);
		xfer->xferUnsignedInt(&m_retailPlannerIssuedFrame);
		xfer->xferUnsignedInt(&m_retailPlannerPathRevision);
		xfer->xferUnsignedInt(&m_retailPlannerBlockedRevision);
	}
	if (version >= 10)
		xfer->xferUnsignedInt(&m_burningDeathUntil);
	else if (xfer->getXferMode() == XFER_LOAD)
		m_burningDeathUntil = 0;
	if (version >= 12)
		xfer->xferUnsignedInt(&m_weaponMovementHoldUntil);
	else if (xfer->getXferMode() == XFER_LOAD)
		m_weaponMovementHoldUntil = 0;
	xfer->xferBool(&m_hasHeldAttack);
	if (m_hasHeldAttack)
		m_heldAttack.doXfer(xfer);
	if (version >= 13 && xfer->getXferMode() != XFER_CRC)
		xfer->xferBool(&m_fadedInPortal);
	else if (xfer->getXferMode() == XFER_LOAD)
		m_fadedInPortal = FALSE;
	if (version >= 14)
		xfer->xferUnsignedInt(&m_rampageUntil);
	else if (xfer->getXferMode() == XFER_LOAD)
		m_rampageUntil = 0;
	if (version >= 15)
		xfer->xferUser(&m_preFearLocomotorSet, sizeof(m_preFearLocomotorSet));
	else if (xfer->getXferMode() == XFER_LOAD)
		m_preFearLocomotorSet = LOCOMOTORSET_INVALID;
	xfer->xferUnsignedInt(&m_scriptIdleUntilFrame);
	if (version >= 18)
	{
		xfer->xferUser(&m_idlePost.phase, sizeof(m_idlePost.phase));
		xfer->xferUser(&m_idlePost.waiting, sizeof(m_idlePost.waiting));
		xfer->xferUnsignedByte(&m_idlePost.walks);
		xfer->xferUnsignedInt(&m_idlePost.waitingSince);
		xfer->xferReal(&m_idlePost.x);
		xfer->xferReal(&m_idlePost.y);
		xfer->xferReal(&m_idlePost.z);
		xfer->xferReal(&m_idlePost.facing);
		xfer->xferReal(&m_idlePost.vision);
	}
	else if (xfer->getXferMode() == XFER_LOAD)
		m_idlePost = {};


	xferRetailBlocks(xfer, version >= 16);
}

void AIUpdateInterface::xferRetailBlocks(Xfer* xfer, Bool present)
{
	RetailSaveBlocks::transferSection<Xfer>(xfer, xfer->getXferMode() == XFER_LOAD, present, {
		{ "member-route", [this](Xfer* x) {
			Bool hasRoute = m_memberRoute != nullptr;
			x->xferBool(&hasRoute);
			if (x->getXferMode() == XFER_LOAD)
			{
				dropMemberRoute();
				if (hasRoute)
					m_memberRoute = newInstance(Path);
			}
			if (hasRoute)
				x->xferSnapshot(m_memberRoute);
		}, [this] {
			dropMemberRoute();
		} },
		{ "approach-wait", [this](Xfer* x) {
			x->xferUnsignedInt(&m_approachWaitUntil);
		}, [this] {
			m_approachWaitUntil = 0;
		} },
		{ "enter-stand-back", [this](Xfer* x) {
			x->xferBool(&m_enterStandBack);
		}, [this] {
			m_enterStandBack = FALSE;
		} },
		{ "approach-start", [this](Xfer* x) {
			x->xferCoord3D(&m_approachStart);
		}, [this] {
			m_approachStart.zero();
		} },
		{ "contact-walk", [this](Xfer* x) {
			x->xferObjectID(&m_contactWalkVictim);
		}, [this] {
			m_contactWalkVictim = INVALID_ID;
		} },
		{ "cornered-siege", [this](Xfer* x) {
			x->xferObjectID(&m_corneredSiege.victim);
			x->xferReal(&m_corneredSiege.place.x);
			x->xferReal(&m_corneredSiege.place.y);
		}, [this] {
			m_corneredSiege = {};
		} },
		{ "guard-team", [this](Xfer* x) {
			x->xferUnsignedInt(&m_teamToGuard);
		}, [this] {
			m_teamToGuard = TEAM_ID_INVALID;
		} },
		{ "group-route", [this](Xfer* x) {
			x->xferObjectID(&m_retailGroupRouteLeader);
			x->xferUnsignedInt(&m_retailGroupRouteFrame);
		}, [this] {
			m_retailGroupRouteLeader = INVALID_ID;
			m_retailGroupRouteFrame = 0;
		} },
		{ "group-formation-handoff", [this](Xfer* x) {
			x->xferBool(&m_waitingForFormationWaypoint);
		}, [this] {
			m_waitingForFormationWaypoint = FALSE;
		} },
		{ "rampage-weapon", [this](Xfer* x) {
			x->xferBool(&m_rampageWeaponPrimed);
		}, [this] {
			m_rampageWeaponPrimed = FALSE;
		} },
		{ "engaged-deadline", [this](Xfer* x) {
			x->xferUnsignedInt(&m_retailEngagedUntil);
		}, [this] {
			m_retailEngagedUntil = 0;
		} },
		{ "script-forbid-player-commands", [this](Xfer* x) {
			x->xferInt(&m_luaForbidPlayerCommands);
		}, [this] {
			m_luaForbidPlayerCommands = SCRIPT_USES_INI;
		} },
		{ "script-allegiance", [this](Xfer* x) {
			x->xferUnsignedInt(&m_luaPendingTeam);
		}, [this] {
			m_luaPendingTeam = TEAM_ID_INVALID;
		} },
		{ "skirmish-ring-return", [this](Xfer* x) {
			x->xferBool(&m_retailRingReturn);
		}, [this] {
			m_retailRingReturn = FALSE;
		} },
		{ "rampage-passenger-ejection", [this](Xfer* x) {
			x->xferUnsignedInt(&m_rampageEjectFrame);
		}, [this] {
			m_rampageEjectFrame = 0;
		} },
		{ "arrival-facing", [this](Xfer* x) {
			x->xferBool(&m_hasArrivalFacing);
			x->xferReal(&m_arrivalFacing);
		}, [this] {
			m_hasArrivalFacing = FALSE;
			m_arrivalFacing = 0.0f;
		} },
		{ "arrival-orienting", [this](Xfer* x) {
			x->xferBool(&m_orientingAfterMove);
		}, [this] {
			m_orientingAfterMove = FALSE;
		} },
		{ "emotion-fear-action", [this](Xfer* x) {
			x->xferBool(&m_emotionFearAction);
		}, [this] {
			m_emotionFearAction = FALSE;
		} },
		{ "emotion-fear-hold", [this](Xfer* x) {
			x->xferInt(&m_emotionHold);
		}, [this] {
			m_emotionHold = EMOTION_HOLD_NONE;
		} },
		{ "scripted-fear-quick-recovery", [this](Xfer* x) {
			x->xferBool(&m_scriptedFearQuickRecovery);
		}, [this] {
			m_scriptedFearQuickRecovery = FALSE;
		} },
		{ "scripted-fear-wait", [this](Xfer* x) {
			x->xferUnsignedInt(&m_scriptedFearWaitEnd);
		}, [this] {
			m_scriptedFearWaitEnd = 0;
		} },
		{ "goal-path-index", [this](Xfer* x) {
			x->xferInt(&m_nextGoalPathIndex);
		}, [this] {
			m_nextGoalPathIndex = -1;
		} },
		{ "lua-condition-snapshot", [this](Xfer* x) {
			m_luaConditionSnapshot.xfer(x);
			m_luaConditionSnapshotLoaded = TRUE;
		}, [this] {
			m_luaConditionSnapshotLoaded = FALSE;
		} }
	});
}

const AttackPriorityInfo* AIUpdateInterface::getAttackInfo()
{
	if (m_attackInfo || getAIUpdateModuleData()->m_attackPriority.isEmpty())
		return m_attackInfo;
	return TheScriptEngine->getAttackInfo(getAIUpdateModuleData()->m_attackPriority);
}

static void applyBurningDeathStatus(Object* object)
{
	object->setStatus(MAKE_OBJECT_STATUS_MASK4(OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_ATTACK,
		OBJECT_STATUS_NO_AUTO_ACQUIRE, OBJECT_STATUS_UNATTACKABLE));
}

Bool AIUpdateInterface::enterRetailBurningDeath()
{
	Object* object = getObject();
	const UnsignedInt duration = getRetailBurningDeathDuration();
	if (!duration || m_burningDeathUntil || !object->isMobile() || object->getEnclosingContainedBy())
		return FALSE;

	BodyModuleInterface* body = object->getBodyModule();
	if (body->getHealth() != 1.0f)
		body->internalChangeHealth(1.0f - body->getHealth());
	m_burningDeathUntil = TheGameLogic->getFrame() + duration;
	object->setModelConditionState(MODELCONDITION_BURNINGDEATH);
	applyBurningDeathStatus(object);
	TheGameLogic->deselectObject(object, PLAYERMASK_ALL, TRUE);
	privateWanderInPlace(CMD_FROM_AI);
	wakeUpNow();
	return TRUE;
}

void AIUpdateInterface::finishRetailBurningDeath()
{
	m_burningDeathUntil = 0;
	getObject()->clearModelConditionState(MODELCONDITION_BURNINGDEATH);
}

void AIUpdateInterface::enterRetailRampage()
{
	Object* object = getObject();
	const auto* data = getAIUpdateModuleData();
	const UnsignedInt duration = data->m_rampageTime;
	if (!duration || m_rampageUntil ||
		object->isEffectivelyDead() || object->getBodyModule()->getHealth() <= 0.0f ||
		object->getEnclosingContainedBy())
		return;

	if (data->m_rampageRequiresAflame && !object->testStatus(OBJECT_STATUS_AFLAME))
	{
		if (data->m_timeToEjectPassengersOnRampage)
			privateEvacuateInstantly(FALSE, CMD_FROM_SCRIPT);
		if (auto* runOff = RunOffMapBehavior::find(object))
			runOff->trigger();
		return;
	}

	WeaponSetFlags flags;
	flags.set(WEAPONSET_RAMPAGE);
	const auto* weapons = object->getTemplate()->findWeaponTemplateSet(flags);
	if (!weapons || !weapons->friend_getWeaponSetFlags().test(WEAPONSET_RAMPAGE))
		return;

	privateIdle(CMD_FROM_AI);
	chooseLocomotorSet(LOCOMOTORSET_ENRAGED);
	TheGameLogic->deselectObject(object, PLAYERMASK_ALL, TRUE);
	const UnsignedInt now = TheGameLogic->getFrame();
	m_rampageUntil = now + duration;
	const UnsignedInt ejectDelay = data->m_timeToEjectPassengersOnRampage;
	m_rampageEjectFrame = ejectDelay ? now + ejectDelay : 0;
	m_rampageWeaponPrimed = FALSE;
	object->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_RAMPAGING));
	object->setWeaponSetFlags(flags, TRUE);
	wakeUpNow();
}

void AIUpdateInterface::finishFearMovement()
{
	const Bool emotionOwned = std::exchange(m_emotionFearAction, FALSE);
	m_fearUntil = 0;
	m_emotionHold = EMOTION_HOLD_NONE;
	if (emotionOwned)
	{
		if (!getObject()->isEffectivelyDead())
			getStateMachine()->endTemporaryState();
		if (auto* horde = const_cast<HordeContain*>(HordeContain::get(getObject())))
			horde->endBacking();
	}
	if (m_curLocomotorSet == LOCOMOTORSET_SCARED || (m_curLocomotorSet == LOCOMOTORSET_PANIC &&
		(emotionOwned || m_preFearLocomotorSet != LOCOMOTORSET_INVALID)))
	{
		const auto previous = m_preFearLocomotorSet;
		if (previous == LOCOMOTORSET_INVALID || previous == LOCOMOTORSET_NORMAL_UPGRADED ||
			!chooseLocomotorSet(previous))
			chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	}
	m_preFearLocomotorSet = LOCOMOTORSET_INVALID;
	if (!emotionOwned)
	{
		getObject()->clearModelConditionState(MODELCONDITION_EMOTION_AFRAID);
		getObject()->clearModelConditionState(MODELCONDITION_EMOTION_TERROR);
		getObject()->clearModelConditionState(MODELCONDITION_EMOTION_UNCONTROLLABLY_AFRAID);
	}
}

void AIUpdateInterface::endEmotionFear()
{
	if (m_emotionFearAction)
		finishFearMovement();
}

void AIUpdateInterface::faceOrBackFromEmotionSource()
{
	Object* self = getObject();
	const Object* source = getStateMachine()->getGoalObject();
	if (!source)
		return;
	if (auto* horde = const_cast<HordeContain*>(HordeContain::get(self)))
	{
		horde->endBacking();
		horde->beginBacking(source, m_emotionHold == EMOTION_HOLD_UNCONTROLLABLE_COWER);
		return;
	}
	const Real dx = source->getPosition()->x - self->getPosition()->x;
	const Real dy = source->getPosition()->y - self->getPosition()->y;
	if (dx != 0.0f || dy != 0.0f)
		self->setOrientation(WWMath::Atan2Origin(dy, dx));
}

void AIUpdateInterface::reenterEmotionHold()
{
	if (m_emotionHold == EMOTION_HOLD_COWER || m_emotionHold == EMOTION_HOLD_UNCONTROLLABLE_COWER)
		faceOrBackFromEmotionSource();
}

void AIUpdateInterface::startEmotionFear(const Object& source, UnsignedInt duration, UnsignedInt lock, EmotionHold hold)
{
	Object* self = getObject();
	if (!duration || self->isEffectivelyDead() || (hold != EMOTION_HOLD_IDLE && !self->isMobile()))
		return;
	if (m_fearUntil)
		finishFearMovement();

	m_preFearLocomotorSet = m_curLocomotorSet;
	m_emotionFearAction = TRUE;
	m_fearUntil = TheGameLogic->getFrame() + duration;
	self->clearModelConditionState(MODELCONDITION_ENGAGED);
	getStateMachine()->savePrimaryGoal();
	getStateMachine()->setGoalObject(TheGameLogic->findObjectByID(source.getID()));
	m_emotionHold = hold;
	destroyPath();
	getStateMachine()->setTemporaryStateOverPrimary(hold == EMOTION_HOLD_PANIC ? AI_MOVE_AWAY_FROM_REPULSORS : AI_BUSY,
		static_cast<Int>(duration), lock);
	if (hold == EMOTION_HOLD_COWER || hold == EMOTION_HOLD_UNCONTROLLABLE_COWER)
		faceOrBackFromEmotionSource();
	wakeUpNow();
}

Bool AIUpdateInterface::fleeFromFear(const Object* source, UnsignedInt duration, ModelConditionFlagType condition,
	Real durationScale, Bool backAway)
{
	Object* self = getObject();
	if (!source || !self->isMobile() || self->isEffectivelyDead() || duration == 0 || durationScale <= 0.0f)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_fearUntil > now)
		return FALSE;

	if (condition == MODELCONDITION_EMOTION_AFRAID)
	{
		const auto* data = getAIUpdateModuleData();
		const UnsignedInt low = data->m_minCowerTime;
		const UnsignedInt high = data->m_maxCowerTime;
		if (low && high > low)
			duration = GameLogicRandomValue(low, high);
		else if (low || high)
			duration = std::max(low, high);
	}
	duration = static_cast<UnsignedInt>(duration * durationScale);
	if (!duration)
		return FALSE;

	const auto previous = m_curLocomotorSet == LOCOMOTORSET_SCARED ? m_preFearLocomotorSet : m_curLocomotorSet;
	const auto beginFear = [&]() {
		m_fearUntil = now + duration;
		self->clearModelConditionState(MODELCONDITION_ENGAGED);
		if (chooseLocomotorSet(LOCOMOTORSET_SCARED))
			m_preFearLocomotorSet = previous;
		self->setModelConditionState(condition);
		wakeUpNow();
	};

	if (backAway)
	{
		auto* horde = const_cast<HordeContain*>(HordeContain::get(self));
		if (horde && horde->beginBacking(source, condition == MODELCONDITION_EMOTION_UNCONTROLLABLY_AFRAID))
		{
			idleSelf(CMD_FROM_SCRIPT);
			beginFear();
			return TRUE;
		}
	}

	if (HordeContain::get(self))
	{
		beginFear();
		getStateMachine()->savePrimaryGoal();
		getStateMachine()->setGoalObject(TheGameLogic->findObjectByID(source->getID()));
		getStateMachine()->setTemporaryStateOverPrimary(AI_MOVE_AWAY_FROM_REPULSORS, static_cast<Int>(duration));
		if (m_curLocomotorSet == LOCOMOTORSET_PANIC)
			m_preFearLocomotorSet = previous;
		return TRUE;
	}

	Coord3D goal = *self->getPosition();
	Real dx = goal.x - source->getPosition()->x;
	Real dy = goal.y - source->getPosition()->y;
	const Real distance = WWMath::SqrtfOrigin(dx * dx + dy * dy);
	if (distance > 0.0f)
	{
		dx /= distance;
		dy /= distance;
	}
	else
	{
		dx = self->getUnitDirectionVector2D()->x;
		dy = self->getUnitDirectionVector2D()->y;
	}
	chooseLocomotorSet(LOCOMOTORSET_SCARED);
	const Real travel = std::max(12.0f, getCurLocomotorSpeed() * duration);
	goal.x += dx * travel;
	goal.y += dy * travel;
	getStateMachine()->savePrimaryGoal();
	setGoalPositionClipped(&goal, CMD_FROM_SCRIPT);
	getStateMachine()->setTemporaryStateOverPrimary(AI_MOVE_TO, static_cast<Int>(duration));
	beginFear();
	return TRUE;
}

void AIUpdateInterface::beginRetailScriptedFearWait()
{
	const auto* data = getAIUpdateModuleData();
	const UnsignedInt wait = m_scriptedFearQuickRecovery ? data->m_minCowerTime / 4 :
		static_cast<UnsignedInt>(GameLogicRandomValue(data->m_minCowerTime, data->m_maxCowerTime));
	m_scriptedFearWaitEnd = TheGameLogic->getFrame() + wait;
}

void AIUpdateInterface::braceForCrush(UnsignedInt deadline)
{
	m_crushWarningUntil = deadline;
	getObject()->setModelConditionState(MODELCONDITION_EMOTION_BRACE_FOR_BEING_CRUSHED);
	wakeUpNow();
}

void AIUpdateInterface::clearCrushBrace()
{
	if (!m_crushWarningUntil)
		return;
	m_crushWarningUntil = 0;
	if (!EmotionTrackerUpdate::ownsCrushBraceCondition(getObject()))
		getObject()->clearModelConditionState(MODELCONDITION_EMOTION_BRACE_FOR_BEING_CRUSHED);
}

Bool AIUpdateInterface::issueRetailPlannerAttack(Object* target)
{
	if (!target || target->isEffectivelyDead() || getObject()->getRelationship(target) != ENEMIES ||
		!canAcceptRetailPlannerOrder(TRUE))
		return FALSE;
	AICommandParms parms(AICMD_ATTACK_OBJECT, CMD_FROM_AI);
	parms.m_obj = target;
	parms.m_intValue = NO_MAX_SHOTS_LIMIT;
	parms.m_retailPlannerOrder = TRUE;
	aiDoCommand(&parms);
	const Bool accepted = hasRetailPlannerAttack(target) && isAttacking() && getGoalObject() == target;
	if (!accepted && hasRetailPlannerAttack(target))
	{
		m_retailPlannerAttackTarget = INVALID_ID;
		m_retailPlannerOrderActive = FALSE;
	}
	return accepted;
}

Bool AIUpdateInterface::issueRetailPlannerAdvance(const Coord3D& position)
{
	if (!canAcceptRetailPlannerOrder(FALSE))
		return FALSE;
	AICommandParms parms(AICMD_ATTACKMOVE_TO_POSITION, CMD_FROM_AI);
	parms.m_pos = position;
	parms.m_intValue = NO_MAX_SHOTS_LIMIT;
	parms.m_retailPlannerOrder = TRUE;
	aiDoCommand(&parms);
	const Bool accepted = hasRetailPlannerAdvance() && getCurrentStateID() == AI_ATTACK_MOVE_TO;
	if (!accepted && hasRetailPlannerAdvance())
		m_retailPlannerOrderActive = FALSE;
	return accepted;
}

Bool AIUpdateInterface::issueRetailRingReturn(Object* citadel)
{
	aiEnter(citadel, CMD_FROM_AI);
	m_retailRingReturn = getEnterTarget() == citadel;
	return m_retailRingReturn;
}

void AIUpdateInterface::noteBlockedRetailPlannerPath()
{
	if (m_retailPlannerOrderActive && m_retailPlannerPathRevision)
	{
		m_retailPlannerBlockedRevision = m_retailPlannerPathRevision;
		m_retailPlannerOrderActive = FALSE;
	}
}

void AIUpdateInterface::setScriptIdleForFrames(UnsignedInt frames)
{
	if (!TheGameLogic)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	m_scriptIdleUntilFrame = frames > 0 ? now + frames : 0;
}

Bool AIUpdateInterface::isScriptIdled() const
{
	return TheGameLogic && m_scriptIdleUntilFrame > 0 && TheGameLogic->getFrame() < m_scriptIdleUntilFrame;
}

Bool AIUpdateInterface::canAcceptRetailPlannerOrder(Bool attackObject) const
{
	if (isScriptIdled() || m_hasHeldAttack ||
		!HeldAttackRules::availableToPlanner(*getObject(), TheGameLogic->getFrame()))
		return FALSE;
	const AICommandParms parms(attackObject ? AICMD_ATTACK_OBJECT : AICMD_ATTACKMOVE_TO_POSITION, CMD_FROM_AI);
	return isAllowedToRespondToAiCommands(&parms);
}

Bool AIUpdateInterface::hasRetailPlannerAttack(const Object* target) const
{
	return m_retailPlannerAttackTarget != INVALID_ID && m_retailPlannerAttackTarget == target->getID();
}

Bool AIUpdateInterface::isWithinHoldGroundCloseRange(const Object* target) const
{
	const Real distance = getAIUpdateModuleData()->m_holdGroundCloseRangeDistance;
	return distance > 0.0f &&
		ThePartitionManager->getDistanceSquared(getObject(), target, FROM_CENTER_3D) <= distance * distance;
}

Bool AIUpdateInterface::stanceAllowsChase(const Object* target) const
{
	if (getLastCommandSource() != CMD_FROM_AI || hasRetailPlannerAttack(target))
		return TRUE;
	const Weapon* weapon = getObject()->getCurrentWeapon();
	if (weapon && weapon->isChaseWeapon())
		return TRUE;
	const auto* stances = StancesBehavior::findForUnit(getObject());
	if (!stances)
		return TRUE;
	if (StancesBehavior::holdsGround(stances->getStance()))
	{
		if (!isWithinHoldGroundCloseRange(target))
			return FALSE;
		const Coord3D& point = *target->getPosition();
		const Real distance = getAIUpdateModuleData()->m_holdGroundCloseRangeDistance;
		const Real dx = point.x - m_autoAttackOrigin.x;
		const Real dy = point.y - m_autoAttackOrigin.y;
		const Real dz = point.z - m_autoAttackOrigin.z;
		return dx * dx + dy * dy + dz * dz <= distance * distance;
	}
	if (stances->getStance() == AttributeModifierRules::STANCE_BATTLE && !HordeContain::get(getObject()->getContainedBy()))
	{
		const Real authored = getAIUpdateModuleData()->m_stopChaseDistance;
		const Real limit = authored > 0.0f ? authored : getObject()->getVisionRange();
		const Object* source = getObject();
		if (authored <= 0.0f && m_idleStructureTarget == target->getID() && getCurrentStateID() == AI_ATTACK_OBJECT &&
			weapon && weapon->getTemplate()->isMeleeWeapon() && isDoingGroundMovement() &&
			!source->getContainedBy() && !source->isAirborneTarget() &&
			!source->testStatus(OBJECT_STATUS_IS_USING_ABILITY) && source->getLayer() == target->getLayer())
		{
			return ThePartitionManager->getGoalDistanceSquared(source, &m_autoAttackOrigin, target, FROM_BOUNDINGSPHERE_2D) <= sqr(limit);
		}
		const Coord3D& point = *target->getPosition();
		const Real dx = point.x - m_autoAttackOrigin.x;
		const Real dy = point.y - m_autoAttackOrigin.y;
		return dx * dx + dy * dy <= limit * limit;
	}
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void AIUpdateInterface::loadPostProcess()
{
	UpdateModule::loadPostProcess();

	if (!m_luaConditionSnapshotLoaded)
	{
		m_luaConditionSnapshot = getObject()->getLogicModelConditions();
		m_luaConditionSnapshotLoaded = TRUE;
	}

	if (m_burningDeathUntil && getObject()->getBodyModule()->getHealth() == 0.0f)
	{
		getObject()->getBodyModule()->internalChangeHealth(1.0f);
		applyBurningDeathStatus(getObject());
	}

	if (m_fixLocoInPostProcess && m_curLocomotorSet!=LOCOMOTORSET_INVALID)
	{
		m_fixLocoInPostProcess = FALSE;

		LocomotorSetType lst = m_curLocomotorSet;
		// Set the current to invalid, because chooseLocomotorSet aborts if it is already set to the desired value.
		m_curLocomotorSet = LOCOMOTORSET_INVALID;
		chooseLocomotorSet(lst);
	}

	if (TheAI->pathfinder()->hasLoadedReservations())
		return;

	if (m_waitingForPath && m_queueForPathFrame == 0)
		TheAI->pathfinder()->queueForPath(getObject()->getID());

	if (!isMoving()) {
		m_pathfindGoalCell.x = -1;
		m_pathfindGoalCell.y = -1;
		TheAI->pathfinder()->updateGoal(getObject(), getObject()->getPosition(), getObject()->getLayer());
		m_pathfindCurCell.x = -1;
		m_pathfindCurCell.y = -1;
		TheAI->pathfinder()->updatePos(getObject(), getObject()->getPosition());
	}	else {
		if (m_pathfindGoalCell.x >= 0 && m_pathfindGoalCell.y >= 0) {
			Coord3D goalPos;
			goalPos.x = m_pathfindGoalCell.x * PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F*0.5f;
			goalPos.y = m_pathfindGoalCell.y * PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F*0.5f;
			m_pathfindGoalCell.x = -1;
			m_pathfindGoalCell.y = -1;
			TheAI->pathfinder()->updateGoal(getObject(), &goalPos, getObject()->getLayer());
		}
	}

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Int AIUpdateInterface::friend_getWaypointGoalPathSize() const
{
			//
			// it is VERY IMPORTANT to check for the current state type as being follow-path,
			// because "getGoalPath" and friends are used for other things (eg, jet takeoff and landing).
			// if you don't do this check, you will end up with really bizarre behavior in obscure jet-related
			// cases, and our users will all laugh at us.
			//
			// the goalpath should really be completely private, but at this point, this ugly scheme
			// has to be lived with. (srj)
			//
	const AIStateType state = getAIStateType();
	if (state != AI_FOLLOW_PATH && state != AI_FOLLOW_FORMATION_PATH)
		return 0;

	return getStateMachine()->getGoalPathSize();
}

// ------------------------------------------------------------------------------------------------
Bool AIUpdateInterface::hasLocomotorForSurface(LocomotorSurfaceType surfaceType)
{
	LocomotorSurfaceTypeMask surfaceMask = (LocomotorSurfaceTypeMask)surfaceType;
	if (m_locomotorSet.findLocomotor(surfaceMask))
		return TRUE;
	else
		return FALSE;
}

// ------------------------------------------------------------------------------------------------
