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

// FILE: Locomotor.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, Feb 2002
// Desc:   Locomotor descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////


// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <climits>	// For INT_MAX on Linux
#include <cstdlib>
#include <limits>
#include <optional>
#include <algorithm>
#define DEFINE_SURFACECATEGORY_NAMES
#define DEFINE_LOCO_Z_NAMES
#define DEFINE_LOCO_APPEARANCE_NAMES

#include "Common/INI.h"
#include "Common/INIAudit.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/RotwkDuration.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/MeleeApproachRules.h"
#include "GameLogic/WeaponNuggetRules.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/GeometryUpgrade.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Module/RotwkAbilityModules.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Module/RetailSiegeContain.h"
#include "Common/RetailRegistryDump.h"


static const Real DONUT_TIME_DELAY_SECONDS=2.5f;
static const Real DONUT_DISTANCE=4.0*PATHFIND_CELL_SIZE_F;


#define MAX_BRAKING_FACTOR 5.0f
///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
LocomotorStore *TheLocomotorStore = nullptr;					///< the Locomotor store definition

const Real BIGNUM = 99999.0f;

static const char *const TheLocomotorPriorityNames[] =
{
	"MOVES_BACK",
	"MOVES_MIDDLE",
	"MOVES_FRONT",

	nullptr
};
static_assert(ARRAY_SIZE(TheLocomotorPriorityNames) == LOCOMOTOR_PRIORITY_COUNT + 1, "Array size");

static const char *const TheFormationPriorityNames[] =
{
	"NO_FORMATION",
	"CAVALRY1",
	"CAVALRY2",
	"CAVALRY3",
	"MELEE1",
	"MELEE2",
	"MELEE3",
	"RANGED1",
	"RANGED2",
	"RANGED3",
	"ARTILLERY1",
	"ARTILLERY2",
	"ARTILLERY3",
	"UNUSED",
	nullptr
};

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
static Real calcSlowDownDist(Real curSpeed, Real desiredSpeed, Real maxBraking)
{
	Real delta = curSpeed - desiredSpeed;
	if (delta <= 0)
		return 0.0f;

	Real dist = (sqr(delta) / fabs(maxBraking)) * 0.5f;

	// use a little fudge so that things can stop "on a dime" more easily...
	return dist * RotwkLocomotorRules::SLOW_DOWN_FACTOR;
}

static Real slowDownTestDistance(Real onPathDistToGoal, Real speed)
{
	const Real after = LogicRate::distanceAfterStep(onPathDistToGoal, speed);
	return after > 0.0f ? after : std::numeric_limits<Real>::max();
}

static Real clampStepToGoal(Real goalSpeed, Real onPathDistToGoal)
{
	return RotwkLocomotorRules::goalStepSpeed(goalSpeed, onPathDistToGoal);
}

//-----------------------------------------------------------------------------
inline Bool isNearlyZero(Real a)
{
	const Real TINY_EPSILON = 0.001f;
	return fabs(a) < TINY_EPSILON;
}

//-----------------------------------------------------------------------------
inline Bool isNearly(Real a, Real val)
{
	const Real TINY_EPSILON = 0.001f;
	return fabs(a - val) < TINY_EPSILON;
}

//-----------------------------------------------------------------------------
// return the angle delta (in 3-space) we turned.
static Real tryToRotateVector3D(
	Real maxAngle,						// if negative, it's a percent (0...1) of the dist to rotate 'em
	const Vector3& inCurDir,
	const Vector3& inGoalDir,
	Vector3& actualDir
)
{
	if (isNearlyZero(maxAngle))
	{
		actualDir = inCurDir;
		return 0.0f;
	}

	Vector3 curDir = inCurDir;
	curDir.Normalize();

	Vector3 goalDir = inGoalDir;
	goalDir.Normalize();

	// dot of two unit vectors is cos of angle between them.
	Real cosine = Vector3::Dot_Product(curDir, goalDir);
	// bound it in case of numerical error
	Real angleBetween = (Real)ACos(clamp(-1.0f, cosine, 1.0f));

	if (maxAngle < 0)
	{
		maxAngle = -maxAngle * angleBetween;
		if (isNearlyZero(maxAngle))
		{
			actualDir = inCurDir;
			return 0.0f;
		}
	}

	if (fabs(angleBetween) <= maxAngle)
	{
		// close enough
		actualDir = goalDir;
	}
	else
	{
		// nah, try as much as we can in the right dir.
		// we need to rotate around the axis perpendicular to these two vecs.
		// but: cross of two vectors is the perpendicular axis!
#ifdef ALLOW_TEMPORARIES
		Vector3 objCrossGoal = Vector3::Cross_Product(curDir, goalDir);
		objCrossGoal.Normalize();
#else
		Vector3 objCrossGoal;
		Vector3::Normalized_Cross_Product(curDir, goalDir, &objCrossGoal);
#endif

		angleBetween = maxAngle;
		Matrix3D rotMtx(objCrossGoal, angleBetween);
		actualDir = rotMtx.Rotate_Vector(curDir);
	}

	return angleBetween;
}

//-------------------------------------------------------------------------------------------------
static Real tryToOrientInThisDirection3D(Object* obj, Real maxTurnRate, const Vector3& desiredDir)
{
	Vector3 actualDir;
	Real relAngle = tryToRotateVector3D(maxTurnRate, obj->getTransformMatrix()->Get_X_Vector(), desiredDir, actualDir);
	if (relAngle != 0.0f)
	{
		Vector3 objPos(obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z);

		Matrix3D newXform;
		newXform.buildTransformMatrix( objPos, actualDir );

		obj->setTransformMatrix( &newXform );
	}
	return relAngle;
}

//-------------------------------------------------------------------------------------------------
inline Real tryToOrientInThisDirection3D(Object* obj, Real maxTurnRate, const Coord3D* dir)
{
	return tryToOrientInThisDirection3D(obj, maxTurnRate, Vector3(dir->x, dir->y, dir->z));
}

//-----------------------------------------------------------------------------
static void calcDirectionToApplyThrust(
	const Object* obj,
	const PhysicsBehavior* physics,
	const Coord3D& ingoalPos,
	Real maxAccel,
	Vector3& goalDir
)
{
	/*
		our meta-goal here is to calculate the direction we should apply our motive force
		in order to minimize the angle between (our velocity) and (direction towards goalpos).

		this is complicated by the fact that we generally have an intrinsic velocity already,
		that must be accounted for, and by the fact that we can only apply force in our
		forward-x-direction (with a thrust-angle-range), and (due to limited range) might not
		be able to apply the force in the optimal direction!
	*/

	// convert to Vector3, to use all its handy stuff
	Vector3 objPos(obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z);
	Vector3 goalPos(ingoalPos.x, ingoalPos.y, ingoalPos.z);

	Vector3 vecToGoal = goalPos - objPos;
	if (isNearlyZero(vecToGoal.Length2()))
	{
		// goal pos is essentially same as current pos, so just stay the same & return
		goalDir = obj->getTransformMatrix()->Get_X_Vector();
		return;
	}

	/*
		get our cur vel into a useful Vector3 form
	*/
	Vector3 curVel(physics->getVelocity()->x, physics->getVelocity()->y, physics->getVelocity()->z);

	// add gravity to our vel so that we account for it in our calcs
	curVel.Z += TheGlobalData->m_gravity;

	Bool foundSolution = false;
	Real distToGoalSqr = vecToGoal.Length2();
	Real distToGoal = WWMath::SqrtOrigin(distToGoalSqr);
	Real curVelMagSqr = curVel.Length2();
	Real curVelMag = WWMath::SqrtOrigin(curVelMagSqr);
	Real maxAccelSqr = sqr(maxAccel);

	Real denom = curVelMagSqr - maxAccelSqr;
	if (!isNearlyZero(denom))
	{
		// solve the (greatly simplified) quadratic...
		Real t = (distToGoal * (curVelMag + maxAccel)) / denom;
		Real t2 = (distToGoal * (curVelMag - maxAccel)) / denom;
		if (t >= 0 || t2 >= 0)
		{
			// choose the smallest positive t.
			if (t < 0 || (t2 >= 0 && t2 < t))
				t = t2;

			// plug it in.
			if (!isNearlyZero(t))
			{
				goalDir.X = (vecToGoal.X / t) - curVel.X;
				goalDir.Y = (vecToGoal.Y / t) - curVel.Y;
				goalDir.Z = (vecToGoal.Z / t) - curVel.Z;
				goalDir.Normalize();
				foundSolution = true;
			}
		}
	}
	if (!foundSolution)
	{
		// Doh... no (useful) solution. revert to dumb.
		goalDir = vecToGoal;
		goalDir.Normalize();
	}

}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
LocomotorTemplate::LocomotorTemplate()
{
	// these values mean "make the same as undamaged if not explicitly specified"
	m_maxSpeedDamaged = -1.0f;
	m_maxTurnRateDamaged = -1.0f;
	m_accelerationDamaged = -1.0f;
	m_liftDamaged = -1.0f;

	m_surfaces = 0;
	m_maxSpeed = 0.0f;
	m_maxTurnRate = 0.0f;
	m_acceleration = 0.0f;
	m_lift = 0.0f;
	m_braking = BIGNUM;
	m_minSpeed = 0.0f;
	m_minTurnSpeed = BIGNUM;
	m_behaviorZ = Z_NO_Z_MOTIVE_FORCE;
	m_appearance = LOCO_WHEELS_FOUR;
	m_movePriority = LOCO_MOVES_MIDDLE;
	m_preferredHeight = 0;
	m_preferredHeightDamping = 1.0f;
	m_circlingRadius = 0;

	m_maxThrustAngle = 0;
	m_speedLimitZ = 999999.0f;
	m_extra2DFriction = 0.0f;

	m_accelPitchLimit = 0;
	m_decelPitchLimit = 0;
	m_bounceKick = 0;

//	m_pitchStiffness = 0;
//	m_rollStiffness = 0;
//	m_pitchDamping = 0;
//	m_rollDamping = 0;
// it's highly unlikely you want zero for the defaults for stiffness and damping... (srj)
// for stiffness: stiffness of the "springs" in the suspension 0 = no stiffness, 1 = totally stiff (huh huh, he said "stiff")
// for damping: 0=perfect spring, bounces forever.  1=glued to terrain.
	m_pitchStiffness = 0.1f;
	m_rollStiffness = 0.1f;
	m_pitchDamping = 0.9f;
	m_rollDamping = 0.9f;
	m_forwardVelCoef = 0;
	m_pitchByZVelCoef = 0;
	m_thrustRoll = 0.0f;
	m_wobbleRate = 0.0f;
	m_minWobble = 0.0f;
	m_maxWobble = 0.0f;
	m_lateralVelCoef = 0;
	m_forwardAccelCoef = 0;
	m_lateralAccelCoef = 0;
	m_uniformAxialDamping = 1.0f;
	m_turnPivotOffset = 0;
	m_apply2DFrictionWhenAirborne = false;
	m_downhillOnly = false;
	m_allowMotiveForceWhileAirborne = false;
	m_locomotorWorksWhenDead = false;
	m_airborneTargetingHeight = INT_MAX;
	m_stickToGround = false;
	m_canMoveBackward = 0;
	m_hasSuspension = false;
	m_wheelTurnAngle = 0;
	m_maximumWheelExtension = 0;
	m_maximumWheelCompression = 0;
	m_closeEnoughDist = 1.0f;
	m_isCloseEnoughDist3D = FALSE;
	m_ultraAccurateSlideIntoPlaceFactor = 0.0f;

	m_wanderWidthFactor = 0.0f;
	m_wanderLengthFactor = 1.0f;
	m_wanderAboutPointRadius = 0.0f;

	m_rudderCorrectionDegree    = 0.0f;
	m_rudderCorrectionRate      = 0.0f;
	m_elevatorCorrectionDegree  = 0.0f;
	m_elevatorCorrectionRate    = 0.0f;

	m_rotwk = RotwkLocomotorRules::Authored();
	const UnsignedInt defaultDurationFrames = static_cast<UnsignedInt>(LOGICFRAMES_PER_SECOND);
	m_rotwk.accelerationFrames = defaultDurationFrames;
	m_rotwk.brakingFrames = defaultDurationFrames;
	m_rotwk.turnFrames = defaultDurationFrames;
	m_waitForFormation = FALSE;
	m_maxTurnWithoutReform = 2.0f * PI;
	m_turnWhileMoving = TRUE;

}

//-------------------------------------------------------------------------------------------------
LocomotorTemplate::~LocomotorTemplate()
{

}

//-------------------------------------------------------------------------------------------------
void LocomotorTemplate::validate()
{
	// this is ok; parachutes need it!
	//DEBUG_ASSERTCRASH(m_lift == 0.0f || m_lift > fabs(TheGlobalData->m_gravity), ("Lift is too low to counteract gravity!"));
	//DEBUG_ASSERTCRASH(m_liftDamaged == 0.0f || m_liftDamaged > fabs(TheGlobalData->m_gravity), ("LiftDamaged is too low to counteract gravity!"));
	//DEBUG_ASSERTCRASH(m_preferredHeight == 0.0f || (m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT || m_behaviorZ == Z_ABSOLUTE_HEIGHT || m_appearance == LOCO_THRUST),
	//	("You must use Z_SURFACE_RELATIVE_HEIGHT or Z_ABSOLUTE_HEIGHT (or THRUST) to use preferredHeight"));

	// for 'damaged' stuff that was omitted, set 'em to be the same as 'undamaged'...
	if (m_maxSpeedDamaged < 0.0f)
		m_maxSpeedDamaged = m_maxSpeed;

	if (m_maxTurnRateDamaged < 0.0f)
		m_maxTurnRateDamaged = m_maxTurnRate;

	if (m_accelerationDamaged < 0.0f)
		m_accelerationDamaged = m_acceleration;

	if (m_liftDamaged < 0.0f)
		m_liftDamaged = m_lift;

	if (m_appearance == LOCO_WINGS)
	{
		if (m_minSpeed <= 0.0f)
		{
			DEBUG_CRASH(("WINGS should always have positive minSpeeds (otherwise, they hover)"));
			m_minSpeed = 0.01f;
		}
		if (m_minTurnSpeed <= 0.0f)
		{
			DEBUG_CRASH(("WINGS should always have positive minTurnSpeed"));
			m_minTurnSpeed = 0.01f;
		}
	}

	if (m_appearance == LOCO_THRUST)
	{
		if (m_behaviorZ != Z_NO_Z_MOTIVE_FORCE ||
				m_lift != 0.0f ||
				m_liftDamaged != 0.0f)
		{
			DEBUG_CRASH(("THRUST locos may not use ZAxisBehavior or lift!"));
			throw INI_INVALID_DATA;
		}
		if (m_maxSpeed <= 0.0f)
		{
			// if one of these was omitted, it defaults to zero... just quietly heal it here, rather than crashing
			DEBUG_LOG(("THRUST locos may not have zero m_maxSpeed; healing..."));
			m_maxSpeed = 0.01f;
		}
		if (m_maxSpeedDamaged <= 0.0f)
		{
			// if one of these was omitted, it defaults to zero... just quietly heal it here, rather than crashing
			DEBUG_LOG(("THRUST locos may not have zero m_maxSpeedDamaged; healing..."));
			m_maxSpeedDamaged = 0.01f;
		}
		if (m_minSpeed <= 0.0f)
		{
			// if one of these was omitted, it defaults to zero... just quietly heal it here, rather than crashing
			DEBUG_LOG(("THRUST locos may not have zero m_minSpeed; healing..."));
			m_minSpeed = 0.01f;
		}
	}
}

//-------------------------------------------------------------------------------------------------
Real LocomotorTemplate::getActualMaxSpeed() const
{
	return m_maxSpeed;
}

//-------------------------------------------------------------------------------------------------
Real LocomotorTemplate::getActualMaxSpeedDamaged() const
{
	return m_maxSpeedDamaged;
}

//-------------------------------------------------------------------------------------------------
Real LocomotorTemplate::getActualMinSpeed() const
{
	return m_minSpeed;
}

//-------------------------------------------------------------------------------------------------
Real LocomotorTemplate::getActualMinTurnSpeed() const
{
	return m_minTurnSpeed;
}

//-------------------------------------------------------------------------------------------------
static void parseFrictionPerSec( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	Real fricPerSec = INI::scanReal(ini->getNextToken());
	Real fricPerFrame = (fricPerSec > 0.0f)
		? LogicRate::expDecayFactor(fricPerSec)
		: (fricPerSec * SECONDS_PER_LOGICFRAME_REAL);
	*(Real *)store = fricPerFrame;
}

template <INIFieldParseProc parse>
static void parseRotwkField(INI* ini, void* instance, void* store, const void* userData)
{
	parse(ini, instance, store, userData);
}

static UnsignedInt scanRotwkDurationFrames(INI* ini)
{
	UnsignedInt frames;
	INI::parseDurationUnsignedInt(ini, nullptr, &frames, nullptr);
	return frames;
}

void LocomotorTemplate::parseRotwkSpeedDamaged(INI* ini, void* instance, void* store, const void* userData)
{
	static_cast<LocomotorTemplate*>(instance)->m_rotwk.speedDamagedFraction = INI::scanPercentToReal(ini->getNextToken());
}

void LocomotorTemplate::parseRotwkMinSpeed(INI* ini, void* instance, void* store, const void* userData)
{
	static_cast<LocomotorTemplate*>(instance)->m_rotwk.minSpeedFraction = INI::scanPercentToReal(ini->getNextToken());
}

void LocomotorTemplate::parseRotwkMinTurnSpeed(INI* ini, void* instance, void* store, const void* userData)
{
	static_cast<LocomotorTemplate*>(instance)->m_rotwk.minTurnSpeedFraction = INI::scanPercentToReal(ini->getNextToken());
}

void LocomotorTemplate::parseRotwkLift(INI* ini, void* instance, void* store, const void* userData)
{
	static_cast<LocomotorTemplate*>(instance)->m_rotwk.liftFraction = INI::scanPercentToReal(ini->getNextToken());
}

void LocomotorTemplate::parseRotwkLiftDamaged(INI* ini, void* instance, void* store, const void* userData)
{
	static_cast<LocomotorTemplate*>(instance)->m_rotwk.liftDamagedFraction = INI::scanPercentToReal(ini->getNextToken());
}

void LocomotorTemplate::parseRotwkAcceleration(INI* ini, void* instance, void* store, const void* userData)
{
	static_cast<LocomotorTemplate*>(instance)->m_rotwk.accelerationFrames = scanRotwkDurationFrames(ini);
}

void LocomotorTemplate::parseRotwkBraking(INI* ini, void* instance, void* store, const void* userData)
{
	static_cast<LocomotorTemplate*>(instance)->m_rotwk.brakingFrames = scanRotwkDurationFrames(ini);
}

void LocomotorTemplate::parseRotwkTurnTime(INI* ini, void* instance, void* store, const void* userData)
{
	static_cast<LocomotorTemplate*>(instance)->m_rotwk.turnFrames = scanRotwkDurationFrames(ini);
}

void LocomotorTemplate::parseRotwkTurnTimeDamaged(INI* ini, void* instance, void* store, const void* userData)
{
	static_cast<LocomotorTemplate*>(instance)->m_rotwk.turnFramesDamaged = scanRotwkDurationFrames(ini);
}

void LocomotorTemplate::parseCanMoveBackwards(INI* ini, void*, void* store, const void*)
{
	const char* token = ini->getNextToken();
	{
		char* end = nullptr;
		const long value = std::strtol(token, &end, 10);
		if (end != token && *end == '\0' && value >= 1 && value <= 4)
		{
			*static_cast<Int*>(store) = static_cast<Int>(value);
			return;
		}
	}
	*static_cast<Int*>(store) = INI::scanBool(token) ? 1 : 0;
}

void LocomotorTemplate::applyRotwkSetSpeed(Real speedPerSecond)
{
	const Real speed = speedPerSecond > 0.0f ? speedPerSecond * SECONDS_PER_LOGICFRAME_REAL : m_maxSpeed;
	RotwkLocomotorRules::Resolved current;
	current.maxSpeed = m_maxSpeed;
	current.maxSpeedDamaged = m_maxSpeedDamaged;
	current.minSpeed = m_minSpeed;
	current.minTurnSpeed = m_minTurnSpeed;
	current.acceleration = m_acceleration;
	current.accelerationDamaged = m_accelerationDamaged;
	current.braking = m_braking;
	current.lift = m_lift;
	current.liftDamaged = m_liftDamaged;
	current.turnRate = m_maxTurnRate;
	current.turnRateDamaged = m_maxTurnRateDamaged;

	const RotwkLocomotorRules::Resolved resolved = RotwkLocomotorRules::resolve(m_rotwk, speed, current);
	m_maxSpeed = resolved.maxSpeed;
	m_maxSpeedDamaged = resolved.maxSpeedDamaged;
	m_minSpeed = resolved.minSpeed;
	m_minTurnSpeed = resolved.minTurnSpeed;
	m_acceleration = resolved.acceleration;
	m_accelerationDamaged = resolved.accelerationDamaged;
	m_braking = resolved.braking;
	m_lift = resolved.lift;
	m_liftDamaged = resolved.liftDamaged;
	m_maxTurnRate = resolved.turnRate;
	m_maxTurnRateDamaged = resolved.turnRateDamaged;

	validate();
}

//-------------------------------------------------------------------------------------------------
const FieldParse* LocomotorTemplate::getFieldParse() const
{
	static const FieldParse TheFieldParse[] =
	{
		{ "Surfaces", INI::parseBitString32, TheLocomotorSurfaceTypeNames, offsetof(LocomotorTemplate, m_surfaces) },
		{ "Speed", INI::parseVelocityReal, nullptr, offsetof(LocomotorTemplate, m_maxSpeed) },
		{ "SpeedDamaged", parseRotwkSpeedDamaged, nullptr, offsetof( LocomotorTemplate, m_maxSpeedDamaged ) },
		{ "TurnRate", INI::parseAngularVelocityReal, nullptr, offsetof(LocomotorTemplate, m_maxTurnRate) },
		{ "TurnRateDamaged", INI::parseAngularVelocityReal, nullptr, offsetof( LocomotorTemplate, m_maxTurnRateDamaged ) },
		{ "Acceleration", parseRotwkAcceleration, nullptr, offsetof(LocomotorTemplate, m_acceleration) },
		{ "AccelerationDamaged", INI::parseAccelerationReal, nullptr, offsetof( LocomotorTemplate, m_accelerationDamaged ) },
		{ "Lift", parseRotwkLift, nullptr, offsetof(LocomotorTemplate, m_lift) },
		{ "LiftDamaged", parseRotwkLiftDamaged, nullptr, offsetof( LocomotorTemplate, m_liftDamaged ) },
		{ "Braking", parseRotwkBraking, nullptr, offsetof(LocomotorTemplate, m_braking) },
		{ "MinSpeed", parseRotwkMinSpeed, nullptr, offsetof(LocomotorTemplate, m_minSpeed) },
		{ "MinTurnSpeed", parseRotwkMinTurnSpeed, nullptr, offsetof(LocomotorTemplate, m_minTurnSpeed) },
		{ "TurnTime", parseRotwkTurnTime, nullptr, offsetof(LocomotorTemplate, m_rotwk) },
		{ "TurnTimeDamaged", parseRotwkTurnTimeDamaged, nullptr, offsetof(LocomotorTemplate, m_rotwk) },
		{ "PreferredHeight", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_preferredHeight) },
		{ "PreferredAttackHeight", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_preferredAttackHeight) },
		{ "PreferredHeightDamping", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_preferredHeightDamping) },
		{ "AeleronCorrectionDegree", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_aeleronCorrectionDegree) },
		{ "AeleronCorrectionRate", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_aeleronCorrectionRate) },
		{ "SwoopStandoffRadius", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_swoopStandoffRadius) },
		{ "SwoopStandoffHeight", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_swoopStandoffHeight) },
		{ "SwoopTerminalVelocity", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_swoopTerminalVelocity) },
		{ "SwoopAccelerationRate", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_swoopAccelerationRate) },
		{ "LookAheadMult", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_lookAheadMult) },
		{ "NonDirtyTransform", parseRotwkField<INI::parseBool>, nullptr, offsetof(LocomotorTemplate, m_nonDirtyTransform) },
		{ "CirclingRadius", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_circlingRadius) },
		{ "Extra2DFriction", parseFrictionPerSec, nullptr, offsetof(LocomotorTemplate, m_extra2DFriction) },
		{ "SpeedLimitZ", INI::parseVelocityReal, nullptr, offsetof(LocomotorTemplate, m_speedLimitZ) },
		{ "MaxThrustAngle", INI::parseAngleReal, nullptr, offsetof(LocomotorTemplate, m_maxThrustAngle) },		// yes, angle, not angular-vel
		{ "ZAxisBehavior", INI::parseIndexList, TheLocomotorBehaviorZNames, offsetof(LocomotorTemplate, m_behaviorZ) },
		{ "Appearance", INI::parseIndexList, TheLocomotorAppearanceNames, offsetof(LocomotorTemplate, m_appearance) },		\
		{ "GroupMovementPriority", INI::parseIndexList, TheLocomotorPriorityNames, offsetof(LocomotorTemplate, m_movePriority) },		\

		{ "AccelerationPitchLimit", INI::parseAngleReal, nullptr, offsetof(LocomotorTemplate, m_accelPitchLimit) },
		{ "DecelerationPitchLimit", INI::parseAngleReal, nullptr, offsetof(LocomotorTemplate, m_decelPitchLimit) }, // Added in Zero Hour
		{ "BounceAmount", INI::parseAngularVelocityReal, nullptr, offsetof(LocomotorTemplate, m_bounceKick) },
		{ "PitchStiffness", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_pitchStiffness) },
		{ "RollStiffness", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_rollStiffness) },
		{ "PitchDamping", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_pitchDamping) },
		{ "RollDamping", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_rollDamping) },
		{ "ThrustRoll", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_thrustRoll) },
		{ "ThrustWobbleRate",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_wobbleRate) },
		{ "ThrustMinWobble",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_minWobble) },
		{ "ThrustMaxWobble",	INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_maxWobble) },
		{ "PitchInDirectionOfZVelFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_pitchByZVelCoef) },
		{ "ForwardVelocityPitchFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_forwardVelCoef) },
		{ "LateralVelocityRollFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_lateralVelCoef) },
		{ "ForwardAccelerationPitchFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_forwardAccelCoef) },
		{ "LateralAccelerationRollFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_lateralAccelCoef) },
		{ "UniformAxialDamping", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_uniformAxialDamping) },
		{ "TurnPivotOffset", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_turnPivotOffset) },
		{ "Apply2DFrictionWhenAirborne", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_apply2DFrictionWhenAirborne) },
		{ "DownhillOnly", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_downhillOnly) },
		{ "AllowAirborneMotiveForce", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_allowMotiveForceWhileAirborne) },
		{ "LocomotorWorksWhenDead", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_locomotorWorksWhenDead) },
		{ "AirborneTargetingHeight", INI::parseInt, nullptr, offsetof( LocomotorTemplate, m_airborneTargetingHeight ) },
		{ "StickToGround",				INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_stickToGround) },
		{ "CanMoveBackwards",				parseCanMoveBackwards,			nullptr,	offsetof(LocomotorTemplate, m_canMoveBackward) },
		{ "HasSuspension",				INI::parseBool,			nullptr,	offsetof(LocomotorTemplate, m_hasSuspension) },
		{ "FrontWheelTurnAngle", INI::parseAngleReal, nullptr, offsetof(LocomotorTemplate, m_wheelTurnAngle) },
		{ "MaximumWheelExtension", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_maximumWheelExtension) },
		{ "MaximumWheelCompression", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_maximumWheelCompression) },
		{ "CloseEnoughDist",				 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_closeEnoughDist) },
		{ "CloseEnoughDist3D",			 INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_isCloseEnoughDist3D) },
		{ "SlideIntoPlaceTime",		INI::parseDurationReal, nullptr, offsetof(LocomotorTemplate, m_ultraAccurateSlideIntoPlaceFactor) },

		{ "WanderWidthFactor", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_wanderWidthFactor) },
		{ "WanderLengthFactor",				 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_wanderLengthFactor) },
		{ "WanderAboutPointRadius",				 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_wanderAboutPointRadius) },
		{ "BurningDeathRadius", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_rotwk.burningDeathRadius) },
		{ "BurningDeathIsCavalry", parseRotwkField<INI::parseBool>, nullptr, offsetof(LocomotorTemplate, m_rotwk.burningDeathIsCavalry) },
		{ "ChargeAvailable", parseRotwkField<INI::parseBool>, nullptr, offsetof(LocomotorTemplate, m_rotwk.chargeAvailable) },
		{ "ChargeIgnoresCondition", parseRotwkField<INI::parseBool>, nullptr, offsetof(LocomotorTemplate, m_rotwk.chargeIgnoresCondition) },
		{ "ChargeSpeed", parseRotwkField<INI::parsePercentToReal>, nullptr, offsetof(LocomotorTemplate, m_rotwk.chargeSpeedFraction) },
		{ "BackingUpSpeed", parseRotwkField<INI::parsePercentToReal>, nullptr, offsetof(LocomotorTemplate, m_rotwk.backingUpSpeedFraction) },
		{ "BackingUpStopWhenTurning", parseRotwkField<INI::parseBool>, nullptr, offsetof(LocomotorTemplate, m_rotwk.backingUpStopWhenTurning) },
		{ "BackingUpDistanceMin", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_rotwk.backingUpDistanceMin) },
		{ "BackingUpDistanceMax", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_rotwk.backingUpDistanceMax) },
		{ "BackingUpAngle", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_rotwk.backingUpAngle) },
		{ "CrewPowered", parseRotwkField<INI::parseBool>, nullptr, offsetof(LocomotorTemplate, m_rotwk.crewPowered) },
		{ "FormationPriority", parseRotwkField<INI::parseIndexList>, TheFormationPriorityNames, offsetof(LocomotorTemplate, m_rotwk.formationPriority) },
		{ "WalkDistance", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_rotwk.walkDistance) },
		{ "AccDecTrigger", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_rotwk.accelDecelTrigger) },
		{ "TurnThreshold", parseRotwkField<INI::parseAngleReal>, nullptr, offsetof(LocomotorTemplate, m_rotwk.turnThreshold) },
		{ "EnableHighSpeedTurnModelconditions", parseRotwkField<INI::parseBool>, nullptr, offsetof(LocomotorTemplate, m_rotwk.enableHighSpeedTurnModelConditions) },
		{ "TurnThresholdHS", INI::parseAngleReal, nullptr, offsetof(LocomotorTemplate, m_rotwk.turnThresholdHighSpeed) },
		{ "MaxOverlappedHeight", INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_rotwk.maxOverlappedHeight) },
		{ "RiverModifier", INI::parsePercentToReal, nullptr, offsetof(LocomotorTemplate, m_rotwk.riverModifier) },
		{ "ScalesWalls", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_rotwk.scalesWalls) },
		{ "UseTerrainSmoothing", INI::parseBool, nullptr, offsetof(LocomotorTemplate, m_rotwk.useTerrainSmoothing) },

		{ "RudderCorrectionDegree",		 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_rudderCorrectionDegree) }, // Added in Zero Hour
		{ "RudderCorrectionRate",			 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_rudderCorrectionRate) }, // Added in Zero Hour
		{ "ElevatorCorrectionDegree",	 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_elevatorCorrectionDegree) }, // Added in Zero Hour
		{ "ElevatorCorrectionRate",		 INI::parseReal, nullptr, offsetof(LocomotorTemplate, m_elevatorCorrectionRate) }, // Added in Zero Hour
		{ "WaitForFormation", parseRotwkField<INI::parseBool>, nullptr, offsetof(LocomotorTemplate, m_waitForFormation) },
		{ "SlowTurnRadius", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_slowTurnRadius) },
		{ "FastTurnRadius", parseRotwkField<INI::parseReal>, nullptr, offsetof(LocomotorTemplate, m_fastTurnRadius) },
		{ "MaxTurnWithoutReform", parseRotwkField<INI::parseAngleReal>, nullptr, offsetof(LocomotorTemplate, m_maxTurnWithoutReform) },
		{ "TurnWhileMoving", parseRotwkField<INI::parseBool>, nullptr, offsetof(LocomotorTemplate, m_turnWhileMoving) },
		{ nullptr, nullptr, nullptr, 0 }

	};
	return TheFieldParse;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
LocomotorStore::LocomotorStore()
{
}

//-------------------------------------------------------------------------------------------------
LocomotorStore::~LocomotorStore()
{
	// delete all the templates, then clear out the table.
	LocomotorTemplateMap::iterator it;
	for (it = m_locomotorTemplates.begin(); it != m_locomotorTemplates.end(); ++it) {
		deleteInstance(it->second);
	}

	m_locomotorTemplates.clear();
}

//-------------------------------------------------------------------------------------------------
LocomotorTemplate* LocomotorStore::findLocomotorTemplate(NameKeyType namekey)
{
	if (namekey == NAMEKEY_INVALID)
		return nullptr;

  LocomotorTemplateMap::iterator it = m_locomotorTemplates.find(namekey);
  if (it == m_locomotorTemplates.end())
		return nullptr;
	else
		return (*it).second;
}

//-------------------------------------------------------------------------------------------------
const LocomotorTemplate* LocomotorStore::findLocomotorTemplate(NameKeyType namekey) const
{
	if (namekey == NAMEKEY_INVALID)
		return nullptr;

  LocomotorTemplateMap::const_iterator it = m_locomotorTemplates.find(namekey);
  if (it == m_locomotorTemplates.end())
	{
		return nullptr;
	}
	else
	{
		return (*it).second;
	}
}

const LocomotorTemplate* LocomotorStore::findOrCreateRotwkVariant(const AsciiString& locomotorName, Real speedPerSecond)
{
	AsciiString variantName;
	variantName.format("%s:%.3f", locomotorName.str(), speedPerSecond);
	const NameKeyType variantKey = NAMEKEY(variantName);
	if (const LocomotorTemplate* existing = findLocomotorTemplate(variantKey))
		return existing;

	const LocomotorTemplate* base = findLocomotorTemplate(NAMEKEY(locomotorName));
	if (base == nullptr)
		return nullptr;

	LocomotorTemplate* variant = newInstance(LocomotorTemplate);
	variant->friend_setName(variantName);
	variant->m_rotwkVariantBase = base;
	variant->m_rotwkVariantSpeed = speedPerSecond;
	applyRotwkVariantSource(variant, base);
	if (const auto* effective = static_cast<const LocomotorTemplate*>(base->getFinalOverride()); effective != base)
		applyRotwkVariantSource(newOverride(variant), effective);
	m_locomotorTemplates[variantKey] = variant;
	return variant;
}

void LocomotorStore::applyRotwkVariantSource(LocomotorTemplate* variant, const LocomotorTemplate* source)
{
	const AsciiString name = variant->m_name;
	const LocomotorTemplate* base = variant->m_rotwkVariantBase;
	const Real speed = variant->m_rotwkVariantSpeed;
	Overridable* next = variant->friend_getNextOverride();
	*variant = *source;
	variant->setNextOverride(next);
	variant->friend_setName(name);
	variant->m_rotwkVariantBase = base;
	variant->m_rotwkVariantSpeed = speed;
	variant->applyRotwkSetSpeed(speed);
}

void LocomotorStore::refreshRotwkVariants(const LocomotorTemplate* base, const LocomotorTemplate* effective)
{
	for (const auto& entry : m_locomotorTemplates)
	{
		LocomotorTemplate* variant = entry.second;
		if (variant->m_rotwkVariantBase != base)
			continue;
		if (effective != base)
			variant = newOverride(static_cast<LocomotorTemplate*>(variant->friend_getFinalOverride()));
		applyRotwkVariantSource(variant, effective);
	}
}

//-------------------------------------------------------------------------------------------------
void LocomotorStore::update()
{
}

//-------------------------------------------------------------------------------------------------
void LocomotorStore::reset()
{
	// cleanup overrides.
	LocomotorTemplateMap::iterator it;
	for (it = m_locomotorTemplates.begin(); it != m_locomotorTemplates.end(); ) {
		Overridable *locoTemp = it->second->deleteOverrides();
		if (!locoTemp)
		{
			it = m_locomotorTemplates.erase(it);
		}
		else
		{
			++it;
		}
	}
}

//-------------------------------------------------------------------------------------------------
LocomotorTemplate *LocomotorStore::newOverride( LocomotorTemplate *locoTemplate )
{
	if (locoTemplate == nullptr)
		return nullptr;

	// allocate new template
	LocomotorTemplate *newTemplate = newInstance(LocomotorTemplate);

	// copy data from final override to 'newTemplate' as a set of initial default values
	*newTemplate = *locoTemplate;
	locoTemplate->setNextOverride(newTemplate);

	newTemplate->markAsOverride();

	// return the newly created override for us to set values with etc
	return newTemplate;

}

//-------------------------------------------------------------------------------------------------
/*static*/ void LocomotorStore::parseLocomotorTemplateDefinition(INI* ini)
{
	if (!TheLocomotorStore)
		throw INI_INVALID_DATA;

	Bool isOverride = false;
	// read the Locomotor name
	const char* token = ini->getNextToken();
	NameKeyType namekey = NAMEKEY(token);

	LocomotorTemplate *base = TheLocomotorStore->findLocomotorTemplate(namekey);
	LocomotorTemplate *loco = base;
	if (loco) {
		if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES) {
			loco = TheLocomotorStore->newOverride((LocomotorTemplate*) loco->friend_getFinalOverride());
		}
		isOverride = true;
	} else {
		loco = newInstance(LocomotorTemplate);
		if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES) {
			loco->markAsOverride();
		}
	}

	loco->friend_setName(token);
	ini->initFromINI(loco, loco->getFieldParse());
	loco->validate();

	// if this is an override, then we want the pointer on the existing named locomotor to point us
	// to the override, so don't add it to the map.
	if (!isOverride)
		TheLocomotorStore->m_locomotorTemplates[namekey] = loco;
	else
		TheLocomotorStore->refreshRotwkVariants(base, loco);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void INI::parseLocomotorTemplateDefinition( INI* ini )
{
	LocomotorStore::parseLocomotorTemplateDefinition(ini);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
Locomotor::Locomotor(const LocomotorTemplate* tmpl)
{
	m_template = tmpl;
	m_maintainPos.zero();
	m_retailStartMovePos.zero();
	m_brakingFactor = 1.0f;
	m_maxLift = BIGNUM;
	m_maxSpeed = BIGNUM;
	m_maxAccel = BIGNUM;
	m_maxBraking = BIGNUM;
	m_maxTurnRate = BIGNUM;
	m_flags = 0;
	m_closeEnoughDist = m_template->m_closeEnoughDist;
	setFlag(IS_CLOSE_ENOUGH_DIST_3D, m_template->m_isCloseEnoughDist3D);
#ifdef CIRCLE_FOR_LANDING
	m_circleThresh = 0.0f;
#endif
	m_preferredHeight = m_template->m_preferredHeight;
	m_preferredHeightDamping = m_template->m_preferredHeightDamping;

	m_angleOffset = GameLogicRandomValueReal(-PI/6, PI/6);
	m_offsetIncrement = (PI/40) * (GameLogicRandomValueReal(0.8f, 1.2f)/m_template->m_wanderLengthFactor);
	setFlag(OFFSET_INCREASING, GameLogicRandomValue(0,1));
	m_donutTimer = TheGameLogic->getFrame()+DONUT_TIME_DELAY_SECONDS*static_cast<float>(LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
Locomotor::Locomotor(const Locomotor& that)
{
	m_angleOffset = 0.0f;
	m_maintainPos.zero();
	m_retailStartMovePos = that.m_retailStartMovePos;
	m_template = that.m_template;
	m_brakingFactor = that.m_brakingFactor;
	m_maxLift = that.m_maxLift;
	m_maxSpeed = that.m_maxSpeed;
	m_maxAccel = that.m_maxAccel;
	m_maxBraking = that.m_maxBraking;
	m_maxTurnRate = that.m_maxTurnRate;
	m_flags = that.m_flags;
	m_closeEnoughDist = that.m_closeEnoughDist;
#ifdef CIRCLE_FOR_LANDING
	m_circleThresh = that.m_circleThresh;
#endif
	m_preferredHeight = that.m_preferredHeight;
	m_preferredHeightDamping = that.m_preferredHeightDamping;
	m_angleOffset = that.m_angleOffset;
	m_offsetIncrement = that.m_offsetIncrement;
	m_retailScalarSpeed = that.m_retailScalarSpeed;
	m_freeArrivalSpeed = that.m_freeArrivalSpeed;
	m_rearApproachTarget = that.m_rearApproachTarget;
	m_crushApproachTarget = that.m_crushApproachTarget;
	m_retailScalingWall = that.m_retailScalingWall;
}

//-------------------------------------------------------------------------------------------------
Locomotor& Locomotor::operator=(const Locomotor& that)
{
	if (this != &that)
	{
		m_template = that.m_template;
		m_retailStartMovePos = that.m_retailStartMovePos;
		m_brakingFactor = that.m_brakingFactor;
		m_maxLift = that.m_maxLift;
		m_maxSpeed = that.m_maxSpeed;
		m_maxAccel = that.m_maxAccel;
		m_maxBraking = that.m_maxBraking;
		m_maxTurnRate = that.m_maxTurnRate;
		m_flags = that.m_flags;
		m_closeEnoughDist = that.m_closeEnoughDist;
#ifdef CIRCLE_FOR_LANDING
		m_circleThresh = that.m_circleThresh;
#endif
		m_preferredHeight = that.m_preferredHeight;
		m_preferredHeightDamping = that.m_preferredHeightDamping;
		m_retailScalarSpeed = that.m_retailScalarSpeed;
		m_freeArrivalSpeed = that.m_freeArrivalSpeed;
		m_rearApproachTarget = that.m_rearApproachTarget;
		m_crushApproachTarget = that.m_crushApproachTarget;
		m_retailScalingWall = that.m_retailScalingWall;
	}
	return *this;
}

//-------------------------------------------------------------------------------------------------
Locomotor::~Locomotor()
{
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void Locomotor::xferRetailBlocks(Xfer* xfer, Bool present)
{
	RetailSaveBlocks::transferSection(xfer, xfer->getXferMode() == XFER_LOAD, present, {
		{ "start-move-pos",
			[this](Xfer* x) { x->xferCoord3D(&m_retailStartMovePos); },
			[this] { m_retailStartMovePos.zero(); } },
		{ "locomotor-scalar-speed",
			[this](Xfer* x) { x->xferReal(&m_retailScalarSpeed); },
			[this] { m_retailScalarSpeed = 0.0f; } },
		{ "locomotor-free-arrival-speed",
			[this](Xfer* x) { x->xferReal(&m_freeArrivalSpeed); },
			[this] { m_freeArrivalSpeed = 0.0f; } },
		{ "locomotor-scaling-wall",
			[this](Xfer* x) { x->xferBool(&m_retailScalingWall); },
			[this] { m_retailScalingWall = FALSE; } },
		{ "rear-approach-target",
			[this](Xfer* x) { x->xferObjectID(&m_rearApproachTarget); },
			[this] { m_rearApproachTarget = INVALID_ID; } },
		{ "crush-approach-target",
			[this](Xfer* x) { x->xferObjectID(&m_crushApproachTarget); },
			[this] { m_crushApproachTarget = INVALID_ID; } },
	});
}

void Locomotor::crc( Xfer *xfer )
{
	UnsignedInt stage = m_flags & ((1u << MONSTER_STAGE) | (1u << MONSTER_REQUEST) |
		(1u << MONSTER_CONTACT) | (1u << MONSTER_ARRIVED) | (1u << MONSTER_SWING));
	if (stage)
		xfer->xferUnsignedInt(&stage);
	UnsignedInt brakingMemory = RotwkLocomotorRules::brakingMemory(getFlag(FINAL_BRAKING_COAST), getFlag(CARRIED_THROUGH_CORNER));
	if (brakingMemory)
		xfer->xferUnsignedInt(&brakingMemory);
	xfer->xferBool(&m_retailWasRunning);
	xferRetailBlocks(xfer, TRUE);
}

void Locomotor::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	if (version>=2) {
		xfer->xferUnsignedInt(&m_donutTimer);
	}

	xfer->xferCoord3D(&m_maintainPos);
	xfer->xferReal(&m_brakingFactor);
	xfer->xferReal(&m_maxLift);
	xfer->xferReal(&m_maxSpeed);
	xfer->xferReal(&m_maxAccel);
	xfer->xferReal(&m_maxBraking);
	xfer->xferReal(&m_maxTurnRate);
	xfer->xferReal(&m_closeEnoughDist);
#ifdef CIRCLE_FOR_LANDING
	DEBUG_CRASH(("not supported, must fix me"));
#endif
	xfer->xferUnsignedInt(&m_flags);
	xfer->xferReal(&m_preferredHeight);
	xfer->xferReal(&m_preferredHeightDamping);
	xfer->xferReal(&m_angleOffset);
	xfer->xferReal(&m_offsetIncrement);
	if (version >= 3)
		xfer->xferBool(&m_retailWasRunning);
	else if (xfer->getXferMode() == XFER_LOAD)
		m_retailWasRunning = FALSE;
	xferRetailBlocks(xfer, version >= 4);
}

void Locomotor::loadPostProcess()
{

}

void Locomotor::startMove(const Object* obj)
{
	clearFinalBrakingCoast();
	m_crushApproachTarget = INVALID_ID;
	m_donutTimer = TheGameLogic->getFrame()+DONUT_TIME_DELAY_SECONDS*static_cast<float>(LOGICFRAMES_PER_SECOND);
	if (obj)
		m_retailStartMovePos = *obj->getPosition();
}

//-------------------------------------------------------------------------------------------------
Bool Locomotor::canChargeOnFoot(BodyDamageType condition) const
{
	const auto& rules = m_template->m_rotwk;
	return getAppearance() == LOCO_LEGS_TWO && rules.chargeAvailable && rules.chargeSpeedFraction > 1.0f &&
		rules.accelerationFrames > 0 && rules.brakingFrames > 0 &&
		IS_CONDITION_BETTER(condition, TheGlobalData->m_movementPenaltyDamageState);
}

void Locomotor::setChargeApproach(Bool active)
{
	if (active || isChargeApproach())
	{
		setFlag(IS_BRAKING, FALSE);
		setFlag(CHARGE_COAST, FALSE);
		setFlag(CHARGE_CARRY, FALSE);
		if (active)
		{
			setNoSlowDownAsApproachingDest(FALSE);
			m_retailScalarSpeed = 0.0f;
			m_freeArrivalSpeed = 0.0f;
		}
	}
	setFlag(CHARGE_APPROACH, active);
}

void Locomotor::beginChargeContactLeg()
{
	setFlag(CHARGE_COAST, FALSE);
	setFlag(CHARGE_CARRY, TRUE);
}

Bool Locomotor::hasRetailChargeSpeed(BodyDamageType condition, const Object* object, const LocomotorTemplate* source) const
{
	const LocomotorTemplate& tmpl = source ? *source : *getTemplate();
	if (!object || tmpl.m_rotwk.chargeSpeedFraction <= 0.0f ||
		(!tmpl.m_rotwk.chargeIgnoresCondition &&
			!IS_CONDITION_BETTER(condition, TheGlobalData->m_movementPenaltyDamageState)))
		return FALSE;

	if (tmpl.m_rotwk.chargeAvailable)
	{
		if (object->testStatus(OBJECT_STATUS_IS_ATTACKING) || object->testStatus(OBJECT_STATUS_LEASHED_RETURNING))
			return TRUE;

		const AIUpdateInterface* ai = object->getAI();
		if (ai && ai->getModuleNameKey() == NAMEKEY("HordeAIUpdate") &&
			static_cast<const HordeAIUpdate*>(ai)->isApproachingAttackTarget())
			return TRUE;
	}

	if (!object->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
		return FALSE;
	if (object->getLogicModelConditions().test(MODELCONDITION_CHARGING))
		return TRUE;

	for (BehaviorModule** module = object->getBehaviorModules(); *module; ++module)
	{
		auto* special = (*module)->getSpecialPowerUpdateInterface();
		if (special && special->isSpecialAbility() && static_cast<SpecialAbilityUpdate*>(special)->isChargeAttack())
			return TRUE;
	}
	return FALSE;
}

Real Locomotor::getMaxSpeedForCondition(BodyDamageType condition, const Object* obj) const
{
	return getMaxSpeedForConditionFrom(*getTemplate(), condition, obj);
}

Real Locomotor::crewScale(const LocomotorTemplate& source, const Object* obj)
{
	const auto* siege = source.m_rotwk.crewPowered && obj ? SiegeEngineContain::find(obj) : nullptr;
	return siege ? siege->crewSpeedScale() : 1.0f;
}

Real Locomotor::getMaxSpeedForConditionFrom(const LocomotorTemplate& source, BodyDamageType condition, const Object* obj) const
{
	Real speed;

	if (IS_CONDITION_BETTER(condition, TheGlobalData->m_movementPenaltyDamageState) ||
		(source.m_rotwk.chargeIgnoresCondition))
		speed = source.getActualMaxSpeed();
	else
		speed = source.getActualMaxSpeedDamaged();

	if (hasRetailChargeSpeed(condition, obj, &source))
		speed *= source.m_rotwk.chargeSpeedFraction;

	if (obj && obj->getAttributeModifierHelper())
		speed *= AttributeModifiers::speedFactor(obj);

	speed *= crewScale(source, obj);

	const Real riverModifier = source.m_rotwk.riverModifier;
	if (obj && riverModifier != 1.0f)
	{
		const Coord3D& pos = *obj->getPosition();
		const WaterHandle* water = TheTerrainLogic->getWaterHandle(pos.x, pos.y);
		if (water && water->m_polygon && water->m_polygon->isRiver() &&
			TheTerrainLogic->getGroundHeight(pos.x, pos.y) < TheTerrainLogic->getWaterHeight(water))
			speed *= riverModifier;
	}

	Real maxSpeed = getMaxSpeedOverride();
	if (speed > maxSpeed)
		speed = maxSpeed;

	return speed;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMaxSpeedOverride() const
{
	return m_maxSpeed;
}

Real Locomotor::getBackingUpSpeed() const
{
	return std::max(0.0f, m_template->getActualMaxSpeed() * m_template->m_rotwk.backingUpSpeedFraction);
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMinSpeed() const
{
	return m_template->getActualMinSpeed();
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMinTurnSpeed() const
{
	return m_template->getActualMinTurnSpeed();
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMaxTurnRate(BodyDamageType condition) const
{
	Real turn;

	if( IS_CONDITION_BETTER( condition, TheGlobalData->m_movementPenaltyDamageState ) )
		turn = m_template->m_maxTurnRate;
	else
		turn = m_template->m_maxTurnRateDamaged;

	if (turn > m_maxTurnRate)
		turn = m_maxTurnRate;

	const Real TURN_FACTOR = 2;
	if (getFlag(ULTRA_ACCURATE))
		turn *= TURN_FACTOR;	// monster turning ability

	return turn;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMaxAcceleration(BodyDamageType condition, const Object* obj) const
{
	Real accel;

	if( IS_CONDITION_BETTER( condition, TheGlobalData->m_movementPenaltyDamageState ) )
		accel = m_template->m_acceleration;
	else
		accel = m_template->m_accelerationDamaged;

	accel *= crewScale(*getTemplate(), obj);
	if (accel > m_maxAccel)
		accel = m_maxAccel;

	return accel;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getBraking(const Object* obj) const
{
	Real braking = RotwkLocomotorRules::crewBraking(m_template->m_braking, crewScale(*getTemplate(), obj));

	if (braking > m_maxBraking)
		braking = m_maxBraking;

	return braking;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getMaxLift(BodyDamageType condition) const
{
	Real lift;

	if( IS_CONDITION_BETTER( condition, TheGlobalData->m_movementPenaltyDamageState ) )
		lift = m_template->m_lift;
	else
		lift = m_template->m_liftDamaged;

	if (lift > m_maxLift)
		lift = m_maxLift;

	return lift;
}

//-------------------------------------------------------------------------------------------------
void Locomotor::updateRetailTurnConditions(Object* obj, Real requestedTurn) const
{
	static const ModelConditionFlags turnMask = MAKE_MODELCONDITION_MASK4(MODELCONDITION_TURN_LEFT,
		MODELCONDITION_TURN_RIGHT, MODELCONDITION_TURN_LEFT_HIGH_SPEED, MODELCONDITION_TURN_RIGHT_HIGH_SPEED);

	Real threshold = m_template->m_rotwk.turnThreshold;
	if (m_retailShortTurnSegment && getAppearance() != LOCO_GIANT_BIRD)
		threshold /= 16.0f;

	ModelConditionFlags cleared = m_retailShortTurnSegment ? ModelConditionFlags{} : turnMask;
	ModelConditionFlags conditions;
	if (requestedTurn != 0.0f && fabs(requestedTurn) > threshold)
	{
		const Real halfSpeed = 0.5f * getMaxSpeedForCondition(obj->getBodyModule()->getDamageState(), obj);
		const Bool highSpeed = m_retailScalarSpeed > halfSpeed;
		const Bool left = requestedTurn > 0.0f;
		if (highSpeed && m_template->m_rotwk.enableHighSpeedTurnModelConditions)
		{
			cleared.set(left ? MODELCONDITION_TURN_RIGHT : MODELCONDITION_TURN_LEFT);
			cleared.set(left ? MODELCONDITION_TURN_RIGHT_HIGH_SPEED : MODELCONDITION_TURN_LEFT_HIGH_SPEED);
			conditions.set(left ? MODELCONDITION_TURN_LEFT_HIGH_SPEED : MODELCONDITION_TURN_RIGHT_HIGH_SPEED);
		}
		else if (!highSpeed)
		{
			cleared.set(left ? MODELCONDITION_TURN_RIGHT : MODELCONDITION_TURN_LEFT);
			conditions.set(left ? MODELCONDITION_TURN_LEFT : MODELCONDITION_TURN_RIGHT);
		}
	}
	if (cleared.any())
		obj->clearAndSetModelConditionFlags(cleared, conditions);
}

Real Locomotor::getRetailTurnRadius(Real speed, Real maxSpeed) const
{
	const Real fraction = maxSpeed > 0.0f ? std::min(speed / maxSpeed, 1.0f) : 0.0f;
	return m_template->m_slowTurnRadius + (m_template->m_fastTurnRadius - m_template->m_slowTurnRadius) * fraction;
}

Bool Locomotor::turnsAboutCenterToStrike(const Object* source) const
{
	const AIUpdateInterface* ai = source->getAI();
	const Weapon* weapon = source->getCurrentWeapon();
	if (!ai || !weapon || !weapon->isContactWeapon() || !weapon->getTemplate()->isMeleeWeapon() || source->isKindOf(KINDOF_HORDE))
		return FALSE;
	RotwkLocomotorRules::ContactTurner turner;
	turner.fourWheels = getAppearance() == LOCO_WHEELS_FOUR;
	turner.normalSet = ai->getCurLocomotorSetType() == LOCOMOTORSET_NORMAL;
	turner.groundLayer = source->getLayer() == LAYER_GROUND;
	turner.airborne = source->isAirborneTarget();
	turner.canStand = getMinSpeed() == 0.0f;
	turner.contained = source->getContainedBy() != nullptr;
	return RotwkLocomotorRules::turnsAboutCenterToStrike(turner);
}

void Locomotor::locoUpdate_moveTowardsAngle(Object* obj, Real goalAngle)
{
	m_rearApproachTarget = INVALID_ID;
	m_crushApproachTarget = INVALID_ID;
	setFlag(FINISH_REAR_STEP, FALSE);
	setFlag(MAINTAIN_POS_IS_VALID, false);

	if (obj == nullptr || m_template == nullptr)
		return;

	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		DEBUG_CRASH(("you can only apply Locomotors to objects with Physics"));
		return;
	}

	// Skip moveTowardsAngle if physics say you're stunned
	if(physics->getIsStunned())
	{
		updateRetailTurnConditions(obj, 0.0f);
		return;
	}

#ifdef DEBUG_OBJECT_ID_EXISTS
//	DEBUG_ASSERTLOG(obj->getID() != TheObjectIDToDebug, ("locoUpdate_moveTowardsAngle %f (%f deg), spd %f (%f)",goalAngle,goalAngle*180/PI,physics->getSpeed(),physics->getForwardSpeed2D()));
#endif

	Real minSpeed = getMinSpeed();
	if (minSpeed > 0)
	{
		// can't stay in one place; move in the desired direction at min speed.
		Coord3D desiredPos = *obj->getPosition();
		desiredPos.x += Cos(goalAngle) * minSpeed * 2;
		desiredPos.y += Sin(goalAngle) * minSpeed * 2;
		// pass a huge num for "dist to goal", so that we don't think we're nearing
		// our destination and thus slow down...
		const Real onPathDistToGoal = 99999.0f;
		Bool blocked = false;
		locoUpdate_moveTowardsPosition(obj, desiredPos, onPathDistToGoal, minSpeed, &blocked);

		// don't need to call handleBehaviorZ() here, since locoUpdate_moveTowardsPosition() will do so
		return;
	}
	else
	{
		DEBUG_ASSERTCRASH(m_template->m_appearance != LOCO_THRUST, ("THRUST should always have minspeeds!"));
		const AIUpdateInterface* ai = obj->getAI();
		if (getTurnPivotOffset() != 0.0f && ai && ai->getCurrentStateID() == AI_FACE_POSITION &&
			ai->getGoalPosition() && RotwkLocomotorRules::facesFromCenter(
				ai->getLastCommandSource() == CMD_FROM_SCRIPT,
				obj->isKindOf(KINDOF_HERO) && obj->isKindOf(KINDOF_MONSTER) && !obj->getContainedBy() &&
					!obj->isKindOf(KINDOF_HORDE) && !obj->testStatus(OBJECT_STATUS_HORDE_MEMBER),
				getAppearance() == LOCO_WHEELS_FOUR && ai->getCurLocomotorSetType() == LOCOMOTORSET_NORMAL &&
					obj->getLayer() == LAYER_GROUND && !obj->isAirborneTarget(),
				canMoveBackwards(), physics->getVelocityMagnitude()))
		{
			const Real rate = getMaxTurnRate(obj->getBodyModule()->getDamageState());
			physics->setTurning(rotateAroundCenter(obj, *ai->getGoalPosition(), rate, nullptr));
		}
		else
		{
			Coord3D desiredPos = *obj->getPosition();
			desiredPos.x += Cos(goalAngle) * 1000.0f;
			desiredPos.y += Sin(goalAngle) * 1000.0f;
			const Bool retailIndependent = !obj->getContainedBy();
			const Bool retailHero = retailIndependent && obj->isKindOf(KINDOF_HERO);
			const Bool mountedHero = retailHero && ai &&
				ai->getCurLocomotorSetType() == LOCOMOTORSET_MOUNTED;
			const Bool independentCavalry = retailIndependent && !retailHero && obj->isKindOf(KINDOF_CAVALRY);
			const Bool forwardOnlyFourWheels = RotwkLocomotorRules::usesForwardOnlyFourWheelsCenterTurn(
				getAppearance() == LOCO_WHEELS_FOUR, canMoveBackwards(), mountedHero, independentCavalry);
			const Bool aimsStrike = obj->testStatus(OBJECT_STATUS_IS_AIMING_WEAPON) && turnsAboutCenterToStrike(obj);
			if (forwardOnlyFourWheels || aimsStrike)
			{
				const Real rate = getMaxTurnRate(obj->getBodyModule()->getDamageState());
				physics->setTurning(rotateAroundCenter(obj, desiredPos, rate, nullptr));
			}
			else
			{
				physics->setTurning(rotateTowardsPosition(obj, desiredPos));
			}
		}
		handleBehaviorZ(obj, physics, *obj->getPosition());
	}

}

//-------------------------------------------------------------------------------------------------
PhysicsTurningType Locomotor::rotateTowardsPosition(Object* obj, const Coord3D& goalPos, Real *relAngle)
{
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real turnRate = getMaxTurnRate(bdt);

	PhysicsTurningType rotating = rotateObjAroundLocoPivot(obj, goalPos, turnRate, relAngle);
	return rotating;
}

//-------------------------------------------------------------------------------------------------
void Locomotor::setPhysicsOptions(Object* obj)
{
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		DEBUG_CRASH(("you can only apply Locomotors to objects with Physics"));
		return;
	}

	// crank up the friction in ultra-accurate mode to increase movement precision.
	const Real EXTRA_FRIC = 0.5f;
	Real extraExtraFriction = getFlag(ULTRA_ACCURATE) ? EXTRA_FRIC : 0.0f;
	physics->setExtraFriction(m_template->m_extra2DFriction + extraExtraFriction);
	physics->setAllowAirborneFriction(getApply2DFrictionWhenAirborne());	// you'd think we wouldn't want friction in the air, but it's needed for realistic behavior.
	physics->setStickToGround(getStickToGround()); // walking guys aren't allowed to catch huge (or even small) air.
}

//-------------------------------------------------------------------------------------------------
static constexpr Real MIN_GAIT_SPEED = 0.001f;

void Locomotor::advanceRetailScalarSpeed(Object* object, Real goalSpeed)
{
	const Real acceleration = getMaxAcceleration(object->getBodyModule()->getDamageState(), object);
	const Real braking = getBraking(object);
	goalSpeed = std::max(0.0f, goalSpeed);
	const Real lowerSpeed = m_retailScalarSpeed - braking;
	if (goalSpeed < lowerSpeed)
		goalSpeed = std::max(lowerSpeed, braking);
	if (m_retailScalarSpeed < goalSpeed && !getFlag(IS_BRAKING))
		m_retailScalarSpeed += acceleration;
	if (goalSpeed < m_retailScalarSpeed)
		m_retailScalarSpeed = std::max(goalSpeed, m_retailScalarSpeed - braking);
}

void Locomotor::clearRetailGait(Object* object)
{
	clearFinalBrakingCoast();
	m_retailWasRunning = FALSE;
	object->clearModelConditionState(MODELCONDITION_WALKING);
	object->clearModelConditionState(MODELCONDITION_ACCELERATE);
	object->clearModelConditionState(MODELCONDITION_DECELERATE);
}

void Locomotor::updateRetailGait(Object* object, Real distance, Bool braking, Real scalarBefore)
{
	const auto& data = m_template->m_rotwk;

	const auto damage = object->getBodyModule()->getDamageState();
	const Real threshold = getMaxSpeedForCondition(damage, object) * std::max(0.0f, data.accelDecelTrigger);
	const Bool decelerating = m_retailWasRunning && braking && m_retailScalarSpeed < threshold;
	const Bool walking = !m_retailWasRunning && data.walkDistance > 0.0f && distance < data.walkDistance && !braking;
	const Real minimumAccelerationFraction = 0.4f;
	const Bool accelerating = !walking && !braking && scalarBefore < threshold &&
		m_retailScalarSpeed - scalarBefore > minimumAccelerationFraction * getMaxAcceleration(damage, object);
	if (!walking && !braking && scalarBefore >= threshold)
		m_retailWasRunning = TRUE;

	if (walking)
		object->setModelConditionState(MODELCONDITION_WALKING);
	else
		object->clearModelConditionState(MODELCONDITION_WALKING);
	if (accelerating)
		object->setModelConditionState(MODELCONDITION_ACCELERATE);
	else
		object->clearModelConditionState(MODELCONDITION_ACCELERATE);
	if (decelerating)
		object->setModelConditionState(MODELCONDITION_DECELERATE);
	else
		object->clearModelConditionState(MODELCONDITION_DECELERATE);
}

static Bool hasRangedAttackPath(const AIUpdateInterface* ai, const Object* victim, const Weapon* weapon)
{
	return victim && !victim->isEffectivelyDead() && weapon && !weapon->isContactWeapon() &&
		ai->hasAttackPathFor(victim->getID()) && ai->getGoalObject() == victim && !ai->isWaitingForPath() &&
		!ai->isBlockedAndStuck() && ai->getPath();
}

static Bool usesMountedPauseSpeed(Object* obj, const Locomotor& loco)
{
	const AIUpdateInterface* ai = obj->getAI();
	if (!ai || !RotwkLocomotorRules::usesMountedPause(loco.getAppearance() == LOCO_WHEELS_FOUR,
		loco.canMoveBackwards(), obj->getContainedBy() != nullptr,
		ai->getCurLocomotorSetType() == LOCOMOTORSET_MOUNTED || obj->isKindOf(KINDOF_CAVALRY)))
		return FALSE;
	return !obj->isKindOf(KINDOF_HORDE) && !obj->isKindOf(KINDOF_SIEGEENGINE) && !HordeContain::getAnchor(obj);
}

static Bool usesRetailFootSteering(Object* obj)
{
	AIUpdateInterface* ai = obj->getAI();
	const StateID stateId = ai ? ai->getCurrentStateID() : INVALID_STATE_ID;
	const Object* victim = ai ? ai->getCurrentVictim() : nullptr;
	const Weapon* weapon = victim ? obj->getCurrentWeapon() : nullptr;
	RotwkLocomotorRules::RetailFootSteeringState state;
	state.contained = obj->getContainedBy() != nullptr;
	state.isHero = obj->isKindOf(KINDOF_HERO) != FALSE;
	state.isInfantry = obj->isKindOf(KINDOF_INFANTRY) != FALSE;
	state.isHorde = obj->isKindOf(KINDOF_HORDE) != FALSE;
	state.hasHordeAnchor = HordeContain::getAnchor(obj) != nullptr;
	state.inFormation = obj->getFormationID() != NO_FORMATION_ID;
	state.hasGoalObject = ai && ai->getGoalObject() != nullptr;
	state.plainMoveState = stateId == AI_MOVE_TO || stateId == AI_FOLLOW_EXITPRODUCTION_PATH;
	state.attackObjectState = stateId == AI_ATTACK_OBJECT || stateId == AI_FORCE_ATTACK_OBJECT;
	state.groundLayer = obj->getLayer() == LAYER_GROUND;
	state.groundMovement = ai && ai->isDoingGroundMovement();
	state.liveMeleeVictim = victim && !victim->isEffectivelyDead() && weapon && weapon->getTemplate()->isMeleeWeapon();
	state.rangedAttackApproach = state.attackObjectState && hasRangedAttackPath(ai, victim, weapon) &&
		(ai->getCurLocomotorSetType() == LOCOMOTORSET_NORMAL || ai->getCurLocomotorSetType() == LOCOMOTORSET_NORMAL_UPGRADED);
	return RotwkLocomotorRules::usesRetailFootSteering(state);
}

static Bool followsPathToContactCell(const Object* obj)
{
	const AIUpdateInterface* ai = obj->getAI();
	const Object* victim = ai ? ai->getCurrentVictim() : nullptr;
	const Weapon* weapon = victim && (ai->isAttackPath() || ai->getGoalObject() == victim)
		? obj->getCurrentWeapon() : nullptr;
	return weapon && weapon->walksToContactCell(obj, victim);
}

void Locomotor::locoUpdate_moveTowardsPosition(Object* obj, const Coord3D& goalPos,
	Real onPathDistToGoal, Real desiredSpeed, Bool *blocked)
{
	const ObjectID previousTarget = m_rearApproachTarget;
	m_rearApproachTarget = INVALID_ID;
	const Real scalarBefore = m_retailScalarSpeed;
	setFlag(MAINTAIN_POS_IS_VALID, false);

	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxSpeed = getMaxSpeedForCondition(bdt, obj);

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	Real distToStopAtMaxSpeed = (maxSpeed/getBraking(obj)) * (maxSpeed)/2.0f;
	if (onPathDistToGoal>PATHFIND_CELL_SIZE_F && onPathDistToGoal > distToStopAtMaxSpeed)
	{
		setFlag(IS_BRAKING, false);
		m_brakingFactor = 1.0f;
	}
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		DEBUG_CRASH(("you can only apply Locomotors to objects with Physics"));
		return;
	}

	const Bool leavesCorner = getFlag(CARRIED_THROUGH_CORNER);
	setFlag(CARRIED_THROUGH_CORNER, FALSE);

	// Skip moveTowardsPosition if physics say you're stunned
	if(physics->getIsStunned())
	{
		advanceRetailScalarSpeed(obj, 0.0f);
		updateRetailTurnConditions(obj, 0.0f);
		return;
	}

#ifdef DEBUG_OBJECT_ID_EXISTS
//	DEBUG_ASSERTLOG(obj->getID() != TheObjectIDToDebug, ("locoUpdate_moveTowardsPosition %f %f %f (dtg %f, spd %f), speed %f (%f)",goalPos.x,goalPos.y,goalPos.z,onPathDistToGoal,desiredSpeed,physics->getSpeed(),physics->getForwardSpeed2D()));
#endif

	if (canScaleWalls(obj) && stepRetailWallScale(obj, physics, goalPos, desiredSpeed))
		return;

	if( BitIsSet( m_template->m_surfaces, LOCOMOTORSURFACE_AIR ) == false &&
			!TheAI->pathfinder()->validMovementTerrain(obj->getLayer(), this, obj->getPosition()) &&
			!getFlag(ALLOW_INVALID_POSITION))
	{
		// Somehow, we have gotten to an invalid location.
		if (fixInvalidPosition(obj, physics))
		{
			// the we adjusted us toward a legal position, so just return.
			return;
		}
	}

	// If the actual distance is farther, then use the actual distance so we get there.
	Real dx = goalPos.x - obj->getPosition()->x;
	Real dy = goalPos.y - obj->getPosition()->y;
	Real dz = goalPos.z - obj->getPosition()->z;
	Real dist = WWMath::SqrtOrigin(dx*dx+dy*dy);
	if (dist>onPathDistToGoal)
	{
		if (!obj->isKindOf(KINDOF_PROJECTILE) && dist>2*onPathDistToGoal)
		{
			setFlag(IS_BRAKING, true);
		}
		onPathDistToGoal = dist;
	}

	Coord3D nullAccel;

	Bool treatAsAirborne = false;
	Coord3D pos = *obj->getPosition();
	Real surfaceHeight = TheTerrainLogic->getLayerHeight(pos.x, pos.y, obj->getLayer());
	if (m_template->m_behaviorZ == Z_SEA_LEVEL)
	{
		Real waterZ = 0.0f;
		if (getSeaLevelHeight(pos.x, pos.y, waterZ))
			surfaceHeight = waterZ;
		else
			surfaceHeight += m_preferredHeight;
	}
	Real heightAboveSurface = pos.z - surfaceHeight;

	if( obj->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
	{
		heightAboveSurface -= obj->getCarrierDeckHeight();
	}

	if (heightAboveSurface > -(3*3)*TheGlobalData->m_gravity)
	{
		// If we get high enough to stay up for 3 frames, then we left the ground.
		treatAsAirborne = true;
	}
	// We apply a zero acceleration to all units, as the call to
	// applyMotiveForce flags an object as being "driven" by a locomotor, rather
	// than being pushed around by objects bumping it.
	nullAccel.x = nullAccel.y = nullAccel.z = 0;
	physics->applyMotiveForce(&nullAccel);

	const auto authoredAppearance = m_template->m_appearance;
	const Bool usesRetailWheelTurn = m_template->m_canMoveBackward &&
		(authoredAppearance == LOCO_WHEELS_FOUR || authoredAppearance == LOCO_TREADS || authoredAppearance == LOCO_SHIP);
	const Bool retailIndependent = !obj->getContainedBy();
	const Bool retailHero = retailIndependent && obj->isKindOf(KINDOF_HERO);
	const Bool mountedHero = retailHero && obj->getAI() &&
		obj->getAI()->getCurLocomotorSetType() == LOCOMOTORSET_MOUNTED;
	const Bool independentCavalry = retailIndependent && !retailHero && obj->isKindOf(KINDOF_CAVALRY);
	const Bool forwardOnlyFourWheels = RotwkLocomotorRules::usesForwardOnlyFourWheelsCenterTurn(
		authoredAppearance == LOCO_WHEELS_FOUR, m_template->m_canMoveBackward, mountedHero, independentCavalry);

	if (*blocked)
	{
		if (desiredSpeed > physics->getVelocityMagnitude())
		{
			*blocked = false;
		}
		if (treatAsAirborne && BitIsSet( m_template->m_surfaces, LOCOMOTORSURFACE_AIR ) )
		{
			// Airborne flying objects don't collide for now.  jba.
			*blocked = false;
		}
	}

	if (*blocked)
	{
		clearFinalBrakingCoast();
		if (desiredSpeed > 0.0f || !usesMountedPauseSpeed(obj, *this))
			advanceRetailScalarSpeed(obj, 0.0f);
		updateRetailGait(obj, onPathDistToGoal, TRUE, scalarBefore);
		physics->scrubVelocity2D(desiredSpeed); // stop if we are about to run into the blocking object.
		Real turnRate = getMaxTurnRate(obj->getBodyModule()->getDamageState());
		if (m_template->m_wanderWidthFactor == 0.0f)
		{
			if (forwardOnlyFourWheels)
				*blocked = (TURN_NONE != rotateAroundCenter(obj, goalPos, turnRate, nullptr));
			else
				*blocked = (TURN_NONE != rotateObjAroundLocoPivot(obj, goalPos, turnRate, nullptr, !usesRetailWheelTurn));
		}

		// it is very important to be sure to call this in all situations, even if not moving in 2d space.
		handleBehaviorZ(obj, physics, goalPos);
		return;
	}

	if (
// srj sez: I don't know why we didn't want HOVERs to allow to "brake".
// we actually really want them to, because it allows much more precise destination positioning.
//			m_template->m_appearance == LOCO_HOVER ||
				m_template->m_appearance == LOCO_WINGS)
	{
		setFlag(IS_BRAKING, false);
	}

	Bool wasBraking = obj->getStatusBits().test( OBJECT_STATUS_BRAKING );
	Bool usedRetailGroundSteering = FALSE;

	physics->setTurning(TURN_NONE);
	if (getAllowMotiveForceWhileAirborne() || !treatAsAirborne ||
		(getAppearance() == LOCO_HOVER &&
			getLegalSurfaces() == LOCOMOTORSURFACE_AIR && StrafeAreaUpdate::controlsAttackFlight(*obj)))
	{
		LocomotorAppearance appearance = authoredAppearance;
		const Bool retailFoot = usesRetailFootSteering(obj);
		switch (appearance)
		{
			case LOCO_LEGS_TWO:
				if (retailFoot && m_template->m_wanderWidthFactor == 0.0f)
				{
					moveRetailGroundTowardsPosition(obj, physics, goalPos, onPathDistToGoal, desiredSpeed, FALSE);
					usedRetailGroundSteering = TRUE;
					break;
				}
				[[fallthrough]];
			case LOCO_FOUR_LEGS_HUGE:
			case LOCO_HUGE_TWO_LEGS:
				if (appearance == LOCO_HUGE_TWO_LEGS && !treatAsAirborne &&
					moveStagedMonster(obj, physics, desiredSpeed, previousTarget))
					usedRetailGroundSteering = TRUE;
				else if (appearance == LOCO_HUGE_TWO_LEGS && !treatAsAirborne &&
					RotwkLocomotorRules::hasGradualRearApproach(m_template->m_rotwk) &&
					moveFromRestToAttack(obj, physics, desiredSpeed, previousTarget))
					usedRetailGroundSteering = TRUE;
				else if (appearance == LOCO_HUGE_TWO_LEGS && !treatAsAirborne &&
					m_template->m_rotwk.brakingFrames > 1 && retailFoot)
				{
					moveRetailGroundTowardsPosition(obj, physics, goalPos, onPathDistToGoal, desiredSpeed, FALSE);
					usedRetailGroundSteering = TRUE;
				}
				else
					moveTowardsPositionLegs(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
				break;
			case LOCO_CLIMBER:
					moveTowardsPositionClimb(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_WHEELS_FOUR:
			{
				if (usesRetailWheelTurn)
				{
					moveRetailBackwardsCapableWheels(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					usedRetailGroundSteering = TRUE;
					break;
				}
				if (retailHero && !treatAsAirborne && !m_template->m_canMoveBackward && obj->isKindOf(KINDOF_MONSTER) &&
					!followsPathToContactCell(obj) &&
					moveFromRestToAttack(obj, physics, desiredSpeed, previousTarget))
				{
					usedRetailGroundSteering = TRUE;
					break;
				}
				if (!m_template->m_canMoveBackward && (mountedHero || independentCavalry))
				{
					moveRetailGroundTowardsPosition(obj, physics, goalPos, onPathDistToGoal, desiredSpeed, independentCavalry);
					usedRetailGroundSteering = TRUE;
					break;
				}
				if (!m_template->m_canMoveBackward)
				{
					RotwkLocomotorRules::WheelDriver driver;
					driver.contained = !retailIndependent;
					driver.cavalry = obj->isKindOf(KINDOF_CAVALRY);
					driver.siegeEngine = obj->isKindOf(KINDOF_SIEGEENGINE);
					driver.hero = retailHero;
					driver.monster = obj->isKindOf(KINDOF_MONSTER);
					driver.pivotOffset = getTurnPivotOffset();
					driver.minTurnSpeedFraction = m_template->getRotwkAuthored().minTurnSpeedFraction;
					const Bool aimWheelsFromPivot = RotwkLocomotorRules::aimsWheelsFromPivot(driver);
					moveRetailGroundTowardsPosition(obj, physics, goalPos, onPathDistToGoal, desiredSpeed, TRUE, retailIndependent,
						aimWheelsFromPivot);
					usedRetailGroundSteering = TRUE;
					break;
				}
				[[fallthrough]];
			}
			case LOCO_MOTORCYCLE:
					moveTowardsPositionWheels(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_TREADS:
					if (usesRetailWheelTurn)
					{
						moveRetailBackwardsCapableWheels(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
						usedRetailGroundSteering = TRUE;
					}
					else
						moveTowardsPositionTreads(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_HOVER:
					moveTowardsPositionHover(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_WINGS:
					moveTowardsPositionWings(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_THRUST:
					moveTowardsPositionThrust(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
			case LOCO_HORDE:
					moveTowardsPositionHorde(obj, physics, goalPos, onPathDistToGoal, desiredSpeed, leavesCorner);
					break;
			case LOCO_SHIP:
					if (usesRetailWheelTurn)
					{
						moveRetailBackwardsCapableWheels(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
						usedRetailGroundSteering = TRUE;
						break;
					}
					[[fallthrough]];
			case LOCO_OTHER:
			default:
					moveTowardsPositionOther(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
					break;
		}
	}

	if (!usedRetailGroundSteering && m_template->m_appearance != LOCO_HORDE && m_template->m_appearance != LOCO_WHEELS_FOUR &&
		m_template->m_appearance != LOCO_MOTORCYCLE)
		updateRetailGait(obj, onPathDistToGoal, getFlag(IS_BRAKING), scalarBefore);
	handleBehaviorZ(obj, physics, goalPos);
	obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_BRAKING ), getFlag(IS_BRAKING) );

	const bool brakesWithExtraStep = RotwkLocomotorRules::brakesWithExtraStep(getAppearance() == LOCO_HORDE,
		HordeContain::get(obj) != nullptr, HordeContain::isHordeMember(obj));
	if (wasBraking && !usedRetailGroundSteering && brakesWithExtraStep && maxSpeed > 0.0f &&
		(obj->isKindOf(KINDOF_PROJECTILE) || fabs(physics->getForwardSpeed2D()) < PATHFIND_CELL_SIZE_F / static_cast<float>(LOGICFRAMES_PER_SECOND)))
	{
	#define MIN_VEL (PATHFIND_CELL_SIZE_F/(static_cast<float>(LOGICFRAMES_PER_SECOND)))

		Coord3D pos = *obj->getPosition();
		if (obj->isKindOf(KINDOF_PROJECTILE))
		{
			// Projectiles never stop braking once they start.  jba.
			obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_BRAKING ) );
			// Projectiles cheat in 3 dimensions.
			dist = WWMath::SqrtOrigin(dx*dx+dy*dy+dz*dz);
			Real vel = physics->getVelocityMagnitude();
			if (vel < MIN_VEL)
				vel = MIN_VEL;
			if (vel > dist)
				vel = dist;	// do not overcompensate!
			// Normalize.
			if (dist > 0.001f)
			{
				dist = 1.0f / dist;
				dx *= dist;
				dy *= dist;
				dz *= dist;
				pos.x += dx * vel;
				pos.y += dy * vel;
				pos.z += dz * vel;
			}
		}
		else
		{
			// not projectiles only cheat in x & y.
			// Normalize.
			if (dist > 0.001f)
			{
				Real vel = fabs(physics->getForwardSpeed2D());
				if (vel < MIN_VEL)
					vel = MIN_VEL;
				if (vel > dist)
					vel = dist;	// do not overcompensate!
				dist = 1.0f / dist;
				dx *= dist;
				dy *= dist;
				Coord3D movement = {dx * vel, dy * vel, 0.0f};
				HordeContain::constrainGroundMovement(obj, movement);
				pos.x += movement.x;
				pos.y += movement.y;
			}
		}
		obj->setPosition(&pos);
	}

}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionTreads(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxSpeed = getMaxSpeedForCondition(bdt, obj);
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	Real maxAcceleration = getMaxAcceleration(bdt);

	// Locomotion for treaded vehicles, ie tanks.

	//
	// Orient toward goal position
	//
//	Real angle = obj->getOrientation();
//	Real relAngle = ThePartitionManager->getRelativeAngle2D( obj, &goalPos );
//	Real desiredAngle = angle + relAngle;
	Real relAngle ;
	PhysicsTurningType rotating = rotateTowardsPosition(obj, goalPos, &relAngle);
	physics->setTurning(rotating);

	//
	// Modulate speed according to turning. The more we have to turn, the slower we go
	//
	const Real QUAETERPI = PI / 4.0f;
	Real angleCoeff = (Real)fabs( relAngle ) / QUAETERPI;
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0;


	Real dx = obj->getPosition()->x - goalPos.x;
	Real dy = obj->getPosition()->y - goalPos.y;


	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;


//	if (speed < m_minTurnSpeed)
//		speed = m_minTurnSpeed;

	Real actualSpeed = physics->getForwardSpeed2D();
	Real slowDownTime = actualSpeed / getBraking();
	Real slowDownDist = (actualSpeed/1.50f) * slowDownTime;

	if (sqr(dx)+sqr(dy)<sqr(2*PATHFIND_CELL_SIZE_F) && angleCoeff > 0.05) {
		goalSpeed = actualSpeed * LogicRate::pow6(0.6f);
	}

 	if (slowDownTestDistance(onPathDistToGoal, actualSpeed) < slowDownDist && !getFlag(IS_BRAKING) && !getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
	{
		setFlag(IS_BRAKING, true);
		m_brakingFactor = 1.1f;
	}

	if (onPathDistToGoal>PATHFIND_CELL_SIZE_F && onPathDistToGoal > 2.0*slowDownDist)
	{
		setFlag(IS_BRAKING, false);
	}

	if (getFlag(IS_BRAKING))
	{
		m_brakingFactor = slowDownDist/onPathDistToGoal;
		m_brakingFactor *= m_brakingFactor;
		if (m_brakingFactor>MAX_BRAKING_FACTOR) {
			m_brakingFactor = MAX_BRAKING_FACTOR;
		}
		if (slowDownDist>onPathDistToGoal) {
			goalSpeed = actualSpeed-getBraking();
			if (goalSpeed<0.0f) goalSpeed= 0.0f;
		} else if (slowDownDist>onPathDistToGoal*0.75f) {
			goalSpeed = actualSpeed-getBraking()/2.0f;
			if (goalSpeed<0.0f) goalSpeed = 0.0f;
		} else {
			goalSpeed = actualSpeed;
		}
	}


	//DEBUG_LOG(("Actual speed %f, Braking factor %f, slowDownDist %f, Pathdist %f, goalSpeed %f",
	//	actualSpeed, m_brakingFactor, slowDownDist, onPathDistToGoal, goalSpeed));

	//
	// Maintain goal speed
	//
	advanceRetailScalarSpeed(obj, goalSpeed);
	Real speedDelta = goalSpeed - actualSpeed;
	if (speedDelta != 0.0f)
	{
		Real mass = physics->getMass();
		Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -m_brakingFactor*getBraking();
		Real accelForce = mass * acceleration;

		/*
			don't accelerate/brake more than necessary. do a quick calc to
			see how much force we really need to achieve our goal speed...
		*/
		Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;

		const Coord3D *dir = obj->getUnitDirectionVector2D();

		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;

		// apply forces to object
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionWheels(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxSpeed = getMaxSpeedForCondition(bdt, obj);
	Real maxTurnRate = getMaxTurnRate(bdt);
	Real maxAcceleration = getMaxAcceleration(bdt);

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	// Locomotion for wheeled vehicles, ie trucks.
	//
	// See if we are turning.  If so, use the min turn speed.
	//
	Real turnSpeed = getMinTurnSpeed();
	Real angle = obj->getOrientation();
//	Real relAngle = ThePartitionManager->getRelativeAngle2D( obj, &goalPos );
//	Real desiredAngle = angle + relAngle;
	Real desiredAngle = WWMath::Atan2Origin(goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x);
	Real relAngle = stdAngleDiff(desiredAngle, angle);

	Bool moveBackwards = false;

	// Wheeled vehicles can only turn while moving, so make sure the turn speed is reasonable.
	if (turnSpeed < maxSpeed/4.0f)
	{
		turnSpeed = maxSpeed/4.0f;
	}


	Real actualSpeed = physics->getForwardSpeed2D();
	Bool do3pointTurn = false;
#if 1
	if (actualSpeed==0.0f) {
		setFlag(MOVING_BACKWARDS, false);
		if (m_template->m_canMoveBackward && fabs(relAngle) > PI/2) {
			setFlag(MOVING_BACKWARDS, true );
			setFlag(DOING_THREE_POINT_TURN, onPathDistToGoal>5*obj->getGeometryInfo().getMajorRadius());
		}

	}
	if (getFlag(MOVING_BACKWARDS)) {
		if (fabs(relAngle) < PI/2) {
			moveBackwards = false;
			setFlag(MOVING_BACKWARDS, false);
		} else {
			moveBackwards = true;
			setFlag(DOING_THREE_POINT_TURN, onPathDistToGoal>5*obj->getGeometryInfo().getMajorRadius());
			do3pointTurn = getFlag(DOING_THREE_POINT_TURN);
			if (!do3pointTurn) {
				desiredAngle = stdAngleDiff(desiredAngle, PI);
				relAngle = stdAngleDiff(desiredAngle, angle);
			}
		}
	}
#endif

	const Real SMALL_TURN = PI / 20.0f;
	if ((Real)fabs( relAngle ) > SMALL_TURN)
	{
		if (desiredSpeed>turnSpeed)
		{
			desiredSpeed = turnSpeed;
		}
	}

	Real goalSpeed = desiredSpeed;
	if (moveBackwards) {
		actualSpeed = -actualSpeed;
	}



	Real slowDownTime = actualSpeed / getBraking() + 1.0f;
	Real slowDownDist = (actualSpeed/1.5f) * slowDownTime + actualSpeed;
	Real effectiveSlowDownDist = slowDownDist;
	if (effectiveSlowDownDist < 1*PATHFIND_CELL_SIZE) {
		effectiveSlowDownDist = 1*PATHFIND_CELL_SIZE;
	}


	const Real FIFTEEN_DEGREES = PI / 12.0f;
	const Real PROJECT_FRAMES = LOGICFRAMES_PER_SECOND/2; // Project out 1/2 second.
	if (fabs( relAngle ) > FIFTEEN_DEGREES)
	{
		// If we're turning more than 10 degrees, check & see if we're moving into "impassable territory"
		Real distance = PROJECT_FRAMES * (goalSpeed+actualSpeed)/2.0f;
		Real targetAngle = obj->getOrientation();
		Real turnFactor = ((goalSpeed+actualSpeed)/2.0f)/turnSpeed;
		if (turnFactor > 1.0f)
			turnFactor = 1.0f;
		Real turnAmount = PROJECT_FRAMES*turnFactor*maxTurnRate/4.0f;
		if (relAngle < 0)
		{
			targetAngle -= turnAmount;
		}
		else
		{
			targetAngle += turnAmount;
		}
		Coord3D offset;
		offset.x = Cos(targetAngle)*distance;
		offset.y = Sin(targetAngle)*distance;
		offset.z = 0;

		const Coord3D* pos = obj->getPosition();

		Coord3D nextPos;
		nextPos.x = pos->x+offset.x;
		nextPos.y = pos->y+offset.y;
		nextPos.z = pos->z;

		pos = obj->getPosition();

		Coord3D halfPos;
		halfPos.x = pos->x+offset.x/2;
		halfPos.y = pos->y+offset.y/2;
		halfPos.z = pos->z;

		if (!TheAI->pathfinder()->validMovementTerrain(obj->getLayer(), this, &halfPos) ||
			!TheAI->pathfinder()->validMovementTerrain(obj->getLayer(), this, &nextPos))
		{
			PhysicsTurningType rotating = rotateTowardsPosition(obj, goalPos);
			physics->setTurning(rotating);

			// apply a zero force to object so that it acts "driven"
			Coord3D force;
			force.zero();
			physics->applyMotiveForce( &force );
			return;
		}

	}

	if (slowDownTestDistance(onPathDistToGoal, actualSpeed) < effectiveSlowDownDist && !getFlag(IS_BRAKING) && !getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
	{
		setFlag(IS_BRAKING, true);
		m_brakingFactor = 1.1f;
	}


	if (onPathDistToGoal>PATHFIND_CELL_SIZE_F && onPathDistToGoal > 2.0*slowDownDist)
	{
		setFlag(IS_BRAKING, false);
	}

 	if (onPathDistToGoal > DONUT_DISTANCE) {
		m_donutTimer = TheGameLogic->getFrame()+DONUT_TIME_DELAY_SECONDS*static_cast<float>(LOGICFRAMES_PER_SECOND);
	} else {
		if (m_donutTimer < TheGameLogic->getFrame()) {
			setFlag(IS_BRAKING, true);
		}
	}

	if (getFlag(IS_BRAKING))
	{
		m_brakingFactor = slowDownDist/onPathDistToGoal;
		m_brakingFactor *= m_brakingFactor;
		if (m_brakingFactor>MAX_BRAKING_FACTOR) {
			m_brakingFactor = MAX_BRAKING_FACTOR;
		}
		m_brakingFactor = 1.0f;
		if (slowDownDist>onPathDistToGoal) {
			goalSpeed = actualSpeed-getBraking();
			if (goalSpeed<0.0f) goalSpeed= 0.0f;
		} else if (slowDownDist>onPathDistToGoal*0.75f) {
			goalSpeed = actualSpeed-getBraking()/2.0f;
			if (goalSpeed<0.0f) goalSpeed = 0.0f;
		} else {
			goalSpeed = actualSpeed;
		}
	}


	//DEBUG_LOG(("Actual speed %f, Braking factor %f, slowDownDist %f, Pathdist %f, goalSpeed %f",
	//	actualSpeed, m_brakingFactor, slowDownDist, onPathDistToGoal, goalSpeed));


	// Wheeled can only turn while moving.
	Real turnFactor = actualSpeed/turnSpeed;
	if (turnFactor<0) {
		turnFactor = -turnFactor; // in case we're sliding backwards in a 3 pt turn.
	}
	if (turnFactor > 1.0f)
		turnFactor = 1.0f;
	Real turnAmount = turnFactor*maxTurnRate;

	PhysicsTurningType rotating;
	if (moveBackwards && !do3pointTurn) {
		Coord3D backwardPos = *obj->getPosition();
		backwardPos.x += -(goalPos.x - obj->getPosition()->x);
		backwardPos.y += -(goalPos.y - obj->getPosition()->y);
		rotating = rotateObjAroundLocoPivot(obj, backwardPos, turnAmount);
	} else {
		rotating = rotateObjAroundLocoPivot(obj, goalPos, turnAmount);
	}

	physics->setTurning(rotating);

	//
	// Maintain goal speed
	//
	const Real scalarBefore = m_retailScalarSpeed;
	advanceRetailScalarSpeed(obj, goalSpeed);
	updateRetailGait(obj, onPathDistToGoal, getFlag(IS_BRAKING) || goalSpeed + MIN_GAIT_SPEED < scalarBefore, scalarBefore);
	Real speedDelta = goalSpeed - actualSpeed;
	if (moveBackwards) {
		speedDelta = -goalSpeed+actualSpeed;
	}
	if (speedDelta != 0.0f)
	{
		Real mass = physics->getMass();
		Real acceleration;
		if (moveBackwards) {
			acceleration = (speedDelta < 0.0f) ? -maxAcceleration : m_brakingFactor*getBraking();
		}	else {
			acceleration = (speedDelta > 0.0f) ? maxAcceleration : -m_brakingFactor*getBraking();
		}
		Real accelForce = mass * acceleration;

		/*
			don't accelerate/brake more than necessary. do a quick calc to
			see how much force we really need to achieve our goal speed...
		*/
		Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;

		//DEBUG_LOG(("Braking %d, actualSpeed %f, goalSpeed %f, delta %f, accel %f", getFlag(IS_BRAKING),
			//actualSpeed, goalSpeed, speedDelta, accelForce));

		const Coord3D *dir = obj->getUnitDirectionVector2D();

		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;

		// apply forces to object
		physics->applyMotiveForce( &force );
	}

}
//-------------------------------------------------------------------------------------------------
Bool Locomotor::fixInvalidPosition(Object* obj, PhysicsBehavior *physics)
{
	if (obj->isKindOf(KINDOF_DOZER)) {
		// don't fix him.
		return false;
	}
#define no_IGNORE_INVALID
#ifdef IGNORE_INVALID
	// Right now we ignore invalid positions, so when units clip the edge of a building or cliff
	// they don't get stuck.  jba. 12SEPT02
	return false;
#else
	Int dx = 0;
	Int dy = 0;
	Int i, j;
	for (j=-1; j<2; j++) {
		for (i=-1; i<2; i++) {
			Coord3D thePos = *obj->getPosition();
			thePos.x += i*PATHFIND_CELL_SIZE_F;
			thePos.y += j*PATHFIND_CELL_SIZE_F;
			if (!TheAI->pathfinder()->validMovementTerrain(obj->getLayer(), this, &thePos)) {
				if (i<0) dx += 1;
				if (i>0) dx -= 1;
				if (j<0) dy += 1;
				if (j>0) dy -= 1;
			}
		}
	}
	if (dx || dy) {

		Coord3D correction;
		correction.x = dx*physics->getMass()/5;
		correction.y = dy*physics->getMass()/5;
		correction.z = 0;

		Coord3D correctionNormalized = correction;
		correctionNormalized.normalize();

		Coord3D velocity;
		// Kill current velocity	in the direction of the correction.
		velocity = *physics->getVelocity();
		Real dot = (velocity.x*correctionNormalized.x) + (velocity.y*correctionNormalized.y);
		if (dot>.25f) {
			// It was already leaving.
			return false;
		}


		// Kill current accel
		//physics->clearAcceleration();

		if (dot<0) {
			dot = WWMath::SqrtOrigin(-dot);
			correctionNormalized.x *= dot*physics->getMass();
			correctionNormalized.y *= dot*physics->getMass();
			physics->applyMotiveForce(&correctionNormalized);
		}

		// apply correction.
		physics->applyMotiveForce(&correction);
		return true;
	}
	return false;
#endif
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::calcMinTurnRadius(BodyDamageType condition, Real* timeToTravelThatDist) const
{
	Real minSpeed = getMinSpeed();								// in dist/frame
	Real maxTurnRate = getMaxTurnRate(condition);	// in rads/frame

	/*
		our minimum circumference will be like so:

		Real minTurnCircum = maxSpeed * (2*PI / maxTurnRate);

		so therefore our minimum turn radius is:

		Real minTurnRadius = minTurnCircum / 2*PI;

		so we just eliminate the middleman:
	*/
	// if we can't turn, return a huge-but-finite radius rather than NAN...
	Real minTurnRadius = (maxTurnRate > 0.0f) ? minSpeed / maxTurnRate : BIGNUM;

	if (timeToTravelThatDist)
		*timeToTravelThatDist = (minSpeed > 0.0f) ? (minTurnRadius / minSpeed) : 0.0f;

	return minTurnRadius;
}


static constexpr Real HUGE_LEGS_MAX_SLOWDOWN = 0.9f;

Real Locomotor::rotwkLegsTurnSlowdown(const Object* obj, const Coord3D& goalPos, Real angleCoeff, Real maxSpeed) const
{
	if (m_template->m_appearance == LOCO_FOUR_LEGS_HUGE || m_template->m_appearance == LOCO_HUGE_TWO_LEGS)
		return angleCoeff < HUGE_LEGS_MAX_SLOWDOWN ? angleCoeff : HUGE_LEGS_MAX_SLOWDOWN;

	const Real turnRate = getMaxTurnRate(obj->getBodyModule()->getDamageState());
	if (turnRate <= 0.0f)
		return angleCoeff;
	const Real turnRadius = maxSpeed / turnRate;
	const Real dx = goalPos.x - obj->getPosition()->x;
	const Real dy = goalPos.y - obj->getPosition()->y;
	const Real orbitDistance = 2.0f * turnRadius;
	return dx * dx + dy * dy < orbitDistance * orbitDistance ? angleCoeff : 0.0f;
}

void Locomotor::endRearMonsterApproach()
{
	if (getAppearance() == LOCO_HUGE_TWO_LEGS)
	{
		setFlag(MONSTER_STAGE, FALSE);
		setFlag(MONSTER_REQUEST, FALSE);
		setFlag(MONSTER_CONTACT, FALSE);
		setFlag(MONSTER_ARRIVED, FALSE);
		setFlag(MONSTER_SWING, FALSE);
		m_rearApproachTarget = INVALID_ID;
		setFlag(FINISH_REAR_STEP, FALSE);
	}
}

static Bool canApproachInfantryFromRear(const Object* source, const Object* victim)
{
	const AIUpdateInterface* ai = source->getAI();
	if (!ai || !victim || ai->getLastCommandSource() != CMD_FROM_SCRIPT ||
		ai->getCurrentStateID() != AI_FORCE_ATTACK_OBJECT || ai->getCurLocomotorSetType() != LOCOMOTORSET_NORMAL ||
		ai->getCurrentVictim() != victim || source->getLayer() != LAYER_GROUND || source->isAirborneTarget() ||
		!source->isKindOf(KINDOF_MONSTER) || source->getContainedBy() ||
		(source->getContain() && source->getContain()->getContainCount()) ||
		victim->isDestroyed() || victim->isEffectivelyDead() || victim->getLayer() != LAYER_GROUND || victim->isAirborneTarget() ||
		!victim->isKindOf(KINDOF_INFANTRY) || victim->isKindOf(KINDOF_HERO) || victim->isKindOf(KINDOF_HORDE) ||
		victim->testStatus(OBJECT_STATUS_HORDE_MEMBER) || victim->getContainedBy() ||
		!victim->getPhysics() || victim->getPhysics()->getVelocityMagnitude() > 0.0f)
		return FALSE;
	const Weapon* weapon = source->getCurrentWeapon();
	if (!weapon || !weapon->isContactWeapon() || !weapon->getTemplate()->isMeleeWeapon())
		return FALSE;
	const Real range = weapon->getAttackRange(source);
	if (range <= 0.0f || range > PATHFIND_CELL_SIZE_F)
		return FALSE;
	Pathfinder* path = TheAI->pathfinder();
	const auto from = path->getCellFootprint(source);
	const auto to = path->getCellFootprint(victim);
	const ObjectID ignored = ai->getIgnoredObstacleID();
	return from.radius == 1 && from.centered && to.radius == 1 && !to.centered &&
		(ignored == INVALID_ID || ignored == victim->getID());
}

static Bool clearMonsterApproach(Object* source, Object* victim, const Locomotor& loco)
{
	return canApproachInfantryFromRear(source, victim) && !source->isEffectivelyDead() &&
		source->getFormationID() == NO_FORMATION_ID && !HordeContain::getAnchor(source) &&
		!source->isKindOf(KINDOF_HORDE) && !HordeContain::getAnchor(victim) && source->getPhysics() &&
		!source->getPhysics()->getIsStunned() && !source->getAI()->isBlockedAndStuck() &&
		TheAI->pathfinder()->isLinePassable(source, loco.getLegalSurfaces(), source->getLayer(),
			*source->getPosition(), *victim->getPosition(), TRUE, TRUE, nullptr, victim);
}

void Locomotor::beginMonsterStage(Object* source, Object* victim)
{
	if (getAppearance() != LOCO_HUGE_TWO_LEGS || !clearMonsterApproach(source, victim, *this))
		return;
	const Real angle = WWMath::Fabs(ThePartitionManager->getRelativeAngle2D(source, victim));
	if (!MeleeApproachRules::canOpenMonsterStage(m_template->m_rotwk.accelerationFrames, m_template->m_rotwk.brakingFrames,
		source->getPhysics()->getVelocityMagnitude(), angle, PI - angle, source->getCurrentWeapon()->getAimDelta()))
		return;
	m_rearApproachTarget = victim->getID();
	setFlag(MONSTER_STAGE, TRUE);
}

Bool Locomotor::moveStagedMonster(Object* source, PhysicsBehavior* physics, Real speed, ObjectID previous)
{
	const Bool opening = getFlag(MONSTER_STAGE);
	const Bool carry = requestsMonsterContact();
	if (!opening && !carry && !getFlag(MONSTER_CONTACT))
		return FALSE;
	AIUpdateInterface* ai = source->getAI();
	Object* victim = ai ? ai->getCurrentVictim() : nullptr;
	endRearMonsterApproach();
	if (!victim || victim->getID() != previous || !clearMonsterApproach(source, victim, *this) ||
		!ai->getPath() || speed <= 0.0f)
		return FALSE;
	const Coord3D& origin = *source->getPosition();
	Pathfinder* finder = TheAI->pathfinder();
	Coord3D goal = *victim->getPosition();
	if (opening)
	{
		if (ai->isAttackPath() || ai->isWaitingForPath())
			return FALSE;
		Coord3D first = goal - origin;
		const Real length = WWMath::SqrtfOrigin(sqr(first.x) + sqr(first.y));
		if (length <= speed)
			return FALSE;
		first.scale(speed / length);
		Coord3D carryStep = *source->getUnitDirectionVector2D();
		carryStep.scale(speed);
		const Coord3D next = origin + first;
		if (!finder->isLinePassable(source, getLegalSurfaces(), source->getLayer(), next, next + carryStep,
			TRUE, TRUE, nullptr, victim))
			return FALSE;
	}
	else if (carry)
	{
		if (!ai->isAttackPath())
			return FALSE;
		Coord3D stride = *source->getUnitDirectionVector2D();
		stride.scale(speed);
		goal = origin + stride;
	}
	else
	{
		if (!ai->isAttackPath() || ai->isWaitingForPath())
			return FALSE;
		auto step = finder->getCellFootprint(source);
		const auto target = finder->getCellFootprint(victim);
		const Coord3D forward = goal - origin;
		PathNode* node = ai->getPath()->getFirstNode();
		for (; node; node = node->getNext())
		{
			goal = *node->getPosition();
			const Coord3D delta = goal - origin;
			step.x = REAL_TO_INT_FLOOR(goal.x / PATHFIND_CELL_SIZE_F);
			step.y = REAL_TO_INT_FLOOR(goal.y / PATHFIND_CELL_SIZE_F);
			if (delta.x * forward.x + delta.y * forward.y > 0 && step.within(target, 0))
				break;
		}
		if (!node)
			return FALSE;
	}
	if (!finder->isLinePassable(source, getLegalSurfaces(), source->getLayer(), origin, goal, TRUE, TRUE, nullptr, victim))
		return FALSE;
	Coord3D direction = goal - origin;
	direction.z = 0.0f;
	const Real distance = WWMath::SqrtfOrigin(sqr(direction.x) + sqr(direction.y));
	if (distance <= 0.0f)
		return FALSE;
	if (!opening && !carry)
	{
		const Real heading = WWMath::Atan2Origin(direction.y, direction.x);
		const Real error = stdAngleDiff(heading, source->getOrientation());
		const Real rate = getMaxTurnRate(source->getBodyModule()->getDamageState());
		source->setOrientation(normalizeAngle(source->getOrientation() + std::clamp(error, -rate, rate)));
		speed *= 1.0f - rotwkLegsTurnSlowdown(source, goal, WWMath::Fabs(error) / (PI / 4.0f), speed);
	}
	m_rearApproachTarget = previous;
	setFlag(MONSTER_REQUEST, opening);
	setFlag(MONSTER_CONTACT, carry || (!opening && distance - speed > getCloseEnoughDist()));
	setFlag(MONSTER_ARRIVED, !opening && !carry && !getFlag(MONSTER_CONTACT));
	m_retailScalarSpeed = speed;
	direction.scale(physics->getMass() * std::min(distance, speed) / distance);
	physics->scrubVelocity2D(0.0f);
	physics->applyMotiveForce(&direction);
	return TRUE;
}

Bool Locomotor::beginMonsterSwing(Object* source, Object* victim, Real error)
{
	if (!getFlag(MONSTER_ARRIVED))
		return FALSE;
	setFlag(MONSTER_ARRIVED, FALSE);
	if (!victim || victim->getID() != m_rearApproachTarget || !clearMonsterApproach(source, victim, *this))
		return FALSE;
	Weapon* weapon = source->getCurrentWeapon();
	if (weapon->getStatus() != READY_TO_FIRE || !weapon->isWithinAttackRange(source, victim) ||
		!weapon->canFireInCurrentMovement(source))
		return FALSE;
	const Coord3D& facing = *source->getUnitDirectionVector2D();
	const Coord3D delta = *victim->getPosition() - *source->getPosition();
	const auto& nuggets = weapon->getTemplate()->getNuggets();
	const Bool withinArcs = std::all_of(nuggets.begin(), nuggets.end(), [&](const WeaponNugget& nugget) {
		return !nugget.dealsDamage() || WeaponNuggetRules::withinArc(facing.x, facing.y, delta.x, delta.y,
			nugget.m_cosHalfDamageArc, WeaponNuggetRules::isFullArc(nugget.m_damageArc), nugget.m_damageArcInverted);
	});
	if (!MeleeApproachRules::canTurnDuringSwing(error, getMaxTurnRate(source->getBodyModule()->getDamageState()),
		withinArcs, weapon->getPreAttackDelay(source, victim, 0)))
		return FALSE;
	if (AIUpdateInterface* ai = victim->getAI())
	{
		ai->addTargeter(source->getID(), true);
		if (ai->isTemporarilyPreventingAimSuccess())
			return FALSE;
	}
	setFlag(MONSTER_SWING, TRUE);
	return TRUE;
}

Bool Locomotor::faceMonsterSwingTarget(Object* source, Object* victim)
{
	if (!getFlag(MONSTER_SWING))
		return TRUE;
	setFlag(MONSTER_SWING, FALSE);
	if (!victim || victim->getID() != m_rearApproachTarget || !clearMonsterApproach(source, victim, *this) ||
		!source->getCurrentWeapon()->isWithinAttackRange(source, victim))
		return FALSE;
	const Real error = ThePartitionManager->getRelativeAngle2D(source, victim);
	if (WWMath::Fabs(error) > getMaxTurnRate(source->getBodyModule()->getDamageState()))
		return FALSE;
	source->getAI()->setLocomotorGoalOrientation(source->getOrientation() + error);
	return TRUE;
}

Bool Locomotor::hasRearMonsterReach(const Object* source, const Object* victim) const
{
	if (getAppearance() != LOCO_HUGE_TWO_LEGS || getFlag(FINISH_REAR_STEP) || getFlag(MONSTER_CONTACT) ||
		requestsMonsterContact() || getFlag(MONSTER_STAGE) || m_rearApproachTarget == INVALID_ID ||
		!victim || m_rearApproachTarget != victim->getID() || !canApproachInfantryFromRear(source, victim))
		return FALSE;
	Pathfinder* path = TheAI->pathfinder();
	return path->getCellFootprint(source).within(path->getCellFootprint(victim), 1) &&
		!MeleeApproachRules::needsContactTurn(ThePartitionManager->getRelativeAngle2D(source, victim),
			source->getCurrentWeapon()->getAimDelta()) &&
		path->isLinePassable(source, getLegalSurfaces(), source->getLayer(), *source->getPosition(),
			*victim->getPosition(), TRUE, TRUE, nullptr, victim);
}

static const Coord3D* rearContactNode(Object* source, const Object* victim, const Coord3D& projected,
	Real remainingSpeed, const Locomotor& loco)
{
	AIUpdateInterface* ai = source->getAI();
	Path* path = ai->getPath();
	if (!path || ai->isBlockedAndStuck() || remainingSpeed <= 0.0f)
		return nullptr;
	Pathfinder* finder = TheAI->pathfinder();
	auto step = finder->getCellFootprint(source);
	const auto target = finder->getCellFootprint(victim);
	const Coord3D& origin = *source->getPosition();
	const Coord3D forward = *victim->getPosition() - origin;
	for (PathNode* node = path->getFirstNode(); node; node = node->getNext())
	{
		const Coord3D& pos = *node->getPosition();
		const Coord3D delta = pos - origin;
		if (delta.x * forward.x + delta.y * forward.y <= 0.0f)
			continue;
		step.x = REAL_TO_INT_FLOOR(pos.x / PATHFIND_CELL_SIZE_F);
		step.y = REAL_TO_INT_FLOOR(pos.y / PATHFIND_CELL_SIZE_F);
		if (!step.within(target, 0))
			continue;
		if (step.x != REAL_TO_INT_FLOOR(projected.x / PATHFIND_CELL_SIZE_F) ||
			step.y != REAL_TO_INT_FLOOR(projected.y / PATHFIND_CELL_SIZE_F) ||
			sqr(pos.x - projected.x) + sqr(pos.y - projected.y) > sqr(remainingSpeed))
			return nullptr;
		const Bool clear = finder->isLinePassable(source, loco.getLegalSurfaces(), source->getLayer(),
			projected, pos, TRUE, TRUE, nullptr, victim);
		return clear ? &pos : nullptr;
	}
	return nullptr;
}

Bool Locomotor::finishRearMonsterStep(Object* source, Object* victim)
{
	if ((requestsMonsterContact() || hasStagedMonsterArrival()) &&
		(!victim || victim->getID() != m_rearApproachTarget || !clearMonsterApproach(source, victim, *this)))
		endRearMonsterApproach();
	if (getFlag(MONSTER_CONTACT))
	{
		AIUpdateInterface* ai = source->getAI();
		if (victim && victim->getID() == m_rearApproachTarget && clearMonsterApproach(source, victim, *this) &&
			ai->isAttackPath() && !ai->isWaitingForPath() && ai->getPath() && !ai->isBlockedAndStuck())
		{
			ai->setLocomotorGoalPositionExplicit(*victim->getPosition());
			return TRUE;
		}
		endRearMonsterApproach();
	}
	if (!getFlag(FINISH_REAR_STEP))
		return FALSE;
	if (victim && victim->getID() == m_rearApproachTarget && canApproachInfantryFromRear(source, victim))
	{
		const Coord3D* node = rearContactNode(source, victim, *source->getPosition(), m_retailScalarSpeed - getBraking(), *this);
		if (node)
		{
			source->getAI()->setLocomotorGoalPositionExplicit(*node);
			return TRUE;
		}
	}
	endRearMonsterApproach();
	return FALSE;
}

Bool Locomotor::moveFromRestToAttack(Object* obj, PhysicsBehavior* physics, Real desiredSpeed, ObjectID previousTarget)
{
	const Bool finishing = getFlag(FINISH_REAR_STEP);
	setFlag(FINISH_REAR_STEP, FALSE);
	AIUpdateInterface* ai = obj->getAI();
	if (!ai || ai->getCurLocomotorSetType() != LOCOMOTORSET_NORMAL ||
		(ai->getCurrentStateID() != AI_ATTACK_OBJECT && ai->getCurrentStateID() != AI_FORCE_ATTACK_OBJECT))
		return FALSE;
	const Object* victim = ai->getCurrentVictim();
	if (!victim || victim->isEffectivelyDead() || victim->isAirborneTarget() || victim->getLayer() != obj->getLayer())
		return FALSE;
	const Coord3D& origin = *obj->getPosition();
	const Coord3D& target = *victim->getPosition();
	Coord3D direction = target - origin;
	if (finishing)
	{
		if (previousTarget != victim->getID() || !canApproachInfantryFromRear(obj, victim))
			return FALSE;
		const Coord3D* node = rearContactNode(obj, victim, origin, m_retailScalarSpeed - getBraking(), *this);
		if (!node)
			return FALSE;
		direction = *node - origin;
	}
	direction.z = 0.0f;
	const Real distance = WWMath::SqrtfOrigin(sqr(direction.x) + sqr(direction.y));
	if (distance <= 0.0f)
		return FALSE;
	const Real facing = obj->getOrientation();
	const Real error = stdAngleDiff(WWMath::Atan2Origin(direction.y, direction.x), facing);
	const Real angle = WWMath::Fabs(error);
	const Bool starting = previousTarget != victim->getID();
	if (starting && !RotwkLocomotorRules::startsRearApproach(physics->getVelocityMagnitude(), angle))
		return FALSE;
	const Bool huge = getAppearance() == LOCO_HUGE_TWO_LEGS;
	if (huge)
	{
		if (!canApproachInfantryFromRear(obj, victim) || ai->isBlockedAndStuck() ||
			(starting && MeleeApproachRules::needsContactTurn(PI - angle, obj->getCurrentWeapon()->getAimDelta())))
			return FALSE;
		const Real contact = obj->getGeometryInfo().getBoundingCircleRadius() +
			victim->getGeometryInfo().getBoundingCircleRadius() + obj->getCurrentWeapon()->getAttackRange(obj);
		if (!TheAI->pathfinder()->isLinePassable(obj, getLegalSurfaces(), obj->getLayer(), origin, target,
			TRUE, TRUE, nullptr, victim))
			return FALSE;
		if (!finishing && distance <= contact + m_retailScalarSpeed)
		{
			Coord3D stride = direction;
			stride.scale(m_retailScalarSpeed / distance);
			if (starting || !rearContactNode(obj, victim, origin + stride, m_retailScalarSpeed - getBraking(), *this))
				return FALSE;
			setFlag(FINISH_REAR_STEP, TRUE);
		}
	}
	else if (!TheAI->pathfinder()->isLinePassable(obj, getLegalSurfaces(), obj->getLayer(), origin, target, false, true))
		return FALSE;

	m_rearApproachTarget = finishing ? INVALID_ID : victim->getID();
	setFlag(IS_BRAKING, false);
	const Real rate = getMaxTurnRate(obj->getBodyModule()->getDamageState());
	const Real delta = std::clamp(error, -rate, rate);
	updateRetailTurnConditions(obj, error);
	obj->setOrientation(normalizeAngle(facing + delta));
	physics->setTurning(delta > 0.0f ? TURN_POSITIVE : delta < 0.0f ? TURN_NEGATIVE : TURN_NONE);
	if (starting)
		m_retailScalarSpeed = 0.0f;
	const Real before = m_retailScalarSpeed;
	if (huge)
	{
		if (finishing)
			m_retailScalarSpeed -= getBraking();
		else if (angle > rate)
			m_retailScalarSpeed = 0.0f;
		else if (!getFlag(FINISH_REAR_STEP))
			advanceRetailScalarSpeed(obj, desiredSpeed);
	}
	else
		advanceRetailScalarSpeed(obj, RotwkLocomotorRules::rearApproachSpeed(desiredSpeed, angle));
	const Real floorSpeed = huge ? desiredSpeed * (1.0f - HUGE_LEGS_MAX_SLOWDOWN) :
		std::min(desiredSpeed, LogicRate::RETAIL_TRAVEL_FLOOR_PER_STEP);
	const Real step = std::min(distance, std::max(floorSpeed, m_retailScalarSpeed));
	direction.scale(physics->getMass() * step / distance);
	physics->scrubVelocity2D(0.0f);
	physics->applyMotiveForce(&direction);
	updateRetailGait(obj, distance, m_retailScalarSpeed < before, before);
	return TRUE;
}

static Bool isDiscreteFinalBrakingMove(Object* obj, const Locomotor& loco, const Coord3D& goalPos, Bool noSlowDown, Real braking)
{
	AIUpdateInterface* ai = obj->getAI();
	const LocomotorSetType set = ai ? ai->getCurLocomotorSetType() : LOCOMOTORSET_WANDER;
	const PathNode* last = ai && ai->getPath() ? ai->getPath()->getLastNode() : nullptr;
	RotwkLocomotorRules::DiscreteFinalBrakingState state;
	state.isTwoLegs = loco.getAppearance() == LOCO_LEGS_TWO ||
		(loco.getAppearance() == LOCO_HUGE_TWO_LEGS && loco.getTemplate()->getRotwkAuthored().brakingFrames > 1);
	state.isFourWheels = loco.getAppearance() == LOCO_WHEELS_FOUR;
	state.canMoveBackward = loco.canMoveBackwards();
	state.normalSet = set == LOCOMOTORSET_NORMAL || set == LOCOMOTORSET_NORMAL_UPGRADED;
	state.mountedSet = set == LOCOMOTORSET_MOUNTED;
	state.chargeApproach = loco.isChargeApproach();
	state.noSlowDown = noSlowDown;
	state.minSpeed = loco.getMinSpeed();
	state.braking = braking;
	state.contained = obj->getContainedBy() != nullptr;
	state.moveToState = ai && ai->getCurrentStateID() == AI_MOVE_TO;
	state.exitProductionPathState = ai && ai->getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH;
	state.hasGoalObject = ai && ai->getGoalObject() != nullptr;
	state.hasPath = ai && ai->getPath() != nullptr;
	state.waitingForPath = ai && ai->isWaitingForPath();
	state.blockedAndStuck = ai && ai->isBlockedAndStuck();
	state.groundMovement = ai && ai->isDoingGroundMovement();
	state.groundLayer = obj->getLayer() == LAYER_GROUND;
	state.inFormation = obj->getFormationID() != NO_FORMATION_ID;
	state.isHorde = obj->isKindOf(KINDOF_HORDE);
	state.hasHordeAnchor = HordeContain::getAnchor(obj) != nullptr;
	state.finalNodeMatchesGoal = last && last->getLayer() == LAYER_GROUND &&
		last->getPosition()->x == goalPos.x && last->getPosition()->y == goalPos.y;
	const Object* victim = ai ? ai->getCurrentVictim() : nullptr;
	const Weapon* weapon = victim && (ai->isAttackPath() || ai->getGoalObject() == victim)
		? obj->getCurrentWeapon() : nullptr;
	state.meleeAttackApproach = weapon && weapon->brakesIntoContact(obj, victim);
	state.rangedAttackApproach = hasRangedAttackPath(ai, victim, weapon);
	state.linePassable = true;
	if (!RotwkLocomotorRules::usesDiscreteFinalBraking(state))
		return FALSE;
	state.linePassable = TheAI->pathfinder()->isLinePassable(obj, loco.getLegalSurfaces(),
		obj->getLayer(), *obj->getPosition(), goalPos, TRUE, TRUE);
	return RotwkLocomotorRules::usesDiscreteFinalBraking(state);
}

static const PathNode* nextOptimizedNodeAfter(Path* path, const Coord3D& target)
{
	if (!path)
		return nullptr;
	constexpr Real matchTolerance = 0.01f;
	for (const PathNode* node = path->getFirstNode(); node; node = node->getNextOptimized())
	{
		const Coord3D& pos = *node->getPosition();
		if (fabs(pos.x - target.x) <= matchTolerance && fabs(pos.y - target.y) <= matchTolerance)
			return node->getNextOptimized();
		const PathNode* next = node->getNextOptimized();
		if (next)
		{
			const Coord3D& nextPos = *next->getPosition();
			const Real midX = (pos.x + nextPos.x) * 0.5f;
			const Real midY = (pos.y + nextPos.y) * 0.5f;
			if (fabs(midX - target.x) <= matchTolerance && fabs(midY - target.y) <= matchTolerance)
				return next;
		}
	}
	return nullptr;
}

static Bool isOnRoundedCorner(Path* path, const Coord3D& target)
{
	const PathNode* next = nextOptimizedNodeAfter(path, target);
	if (!next)
		return FALSE;
	const PathNode* node = path->getFirstNode();
	while (node && node->getNextOptimized() != next)
		node = node->getNextOptimized();
	constexpr Real matchTolerance = 0.01f;
	const Bool atNode = node && fabs(node->getPosition()->x - target.x) <= matchTolerance &&
		fabs(node->getPosition()->y - target.y) <= matchTolerance;
	return node && (node->isGeneratedArc() || (!atNode && next->isGeneratedArc()));
}

static Bool advanceRetailStepAlongPath(Object* obj, const Locomotor& loco, const Coord3D& position,
	const Coord3D& firstTarget, Real firstDistance, Real stepLength, Coord3D& outEnd, Real& outHeading)
{
	AIUpdateInterface* ai = obj->getAI();
	Path* path = ai ? ai->getPath() : nullptr;
	const PathNode* node = nextOptimizedNodeAfter(path, firstTarget);
	if (!node)
		return FALSE;

	const PathfindLayerEnum layer = obj->getLayer();
	Coord3D cur = firstTarget;
	Real remaining = stepLength - firstDistance;
	Real heading = 0.0f;
	Bool advanced = FALSE;
	while (node && remaining > 0.0f)
	{
		if (node->getLayer() != layer)
			break;
		const Coord3D& nextPos = *node->getPosition();
		const Real segDx = nextPos.x - cur.x;
		const Real segDy = nextPos.y - cur.y;
		const Real segLen = WWMath::SqrtfOrigin(sqr(segDx) + sqr(segDy));
		if (segLen <= 0.0f)
		{
			node = node->getNextOptimized();
			continue;
		}
		const auto stepped = RotwkLocomotorRules::advancePolylineSegment(
			cur.x, cur.y, nextPos.x, nextPos.y, segLen, remaining);
		Coord3D candidate{stepped.x, stepped.y, nextPos.z};
		if (!TheAI->pathfinder()->isLinePassable(obj, loco.getLegalSurfaces(), layer, position, candidate, FALSE, TRUE))
			break;
		cur = candidate;
		heading = WWMath::Atan2Origin(segDy, segDx);
		remaining = stepped.remaining;
		advanced = TRUE;
		if (stepped.reachedEnd)
			break;
		node = node->getNextOptimized();
	}
	if (!advanced)
		return FALSE;
	outEnd = cur;
	outHeading = heading;
	return TRUE;
}

static std::optional<RotwkLocomotorRules::PathPoint> hordeStepThroughCorner(Object* obj, const Locomotor& loco,
	const Coord3D& corner, Real stepLength)
{
	using RotwkLocomotorRules::PathPoint;
	AIUpdateInterface* ai = obj->getAI();
	const PathNode* node = nextOptimizedNodeAfter(ai ? ai->getPath() : nullptr, corner);
	const PathfindLayerEnum layer = obj->getLayer();
	const Coord3D& position = *obj->getPosition();
	const auto nextPoint = [&]() -> std::optional<PathPoint> {
		if (!node || node->getLayer() != layer)
			return std::nullopt;
		const Coord3D& place = *node->getPosition();
		node = node->getNextOptimized();
		return PathPoint{place.x, place.y};
	};
	const auto distance = [](PathPoint from, PathPoint to) {
		return WWMath::SqrtfOrigin(sqr(to.x - from.x) + sqr(to.y - from.y));
	};
	const auto passable = [&](PathPoint from, PathPoint to) {
		const Coord3D start{from.x, from.y, position.z};
		const Coord3D end{to.x, to.y, position.z};
		return TheAI->pathfinder()->isLinePassable(obj, loco.getLegalSurfaces(), layer, start, end, FALSE, TRUE) != FALSE;
	};
	return RotwkLocomotorRules::stepThroughCorner({position.x, position.y}, {corner.x, corner.y}, stepLength,
		nextPoint, distance, passable);
}

static Bool continuesCrushApproachForVictim(const Object* obj, const Object* victim)
{
	const AIUpdateInterface* ai = obj->getAI();
	const Weapon* weapon = ai && victim && (ai->isAttackPath() || ai->getGoalObject() == victim)
		? obj->getCurrentWeapon() : nullptr;
	return weapon && weapon->continuesCrushApproach(obj, victim);
}

static Bool riderStepsIntoContact(const Object* obj, Real stepLength)
{
	const AIUpdateInterface* ai = obj->getAI();
	const Object* victim = ai ? ai->getCurrentVictim() : nullptr;
	const Weapon* weapon = victim && (ai->isAttackPath() || ai->getGoalObject() == victim)
		? obj->getCurrentWeapon() : nullptr;
	return weapon && weapon->riderStepEndsInContact(obj, victim, stepLength);
}

Bool Locomotor::holdFirstStepHeading(Object* obj, PhysicsBehavior* physics, const Coord3D& goalPos, Bool holdsOnSlant)
{
	const Coord3D& velocity = *physics->getVelocity();
	const Real speed = WWMath::SqrtfOrigin(sqr(velocity.x) + sqr(velocity.y));
	const Coord3D& pos = *obj->getPosition();
	const Real dx = goalPos.x - pos.x;
	const Real dy = goalPos.y - pos.y;
	const Bool hold = RotwkLocomotorRules::holdFirstStepHeading(speed, pos.x, pos.y, dx, dy) ||
		(holdsOnSlant && RotwkLocomotorRules::holdSlantedFirstStepHeading(speed, dx, dy));
	if (hold)
	{
		physics->setTurning(TURN_NONE);
		updateRetailTurnConditions(obj, 0.0f);
	}
	return hold;
}

static Real circleAroundAllShapes(const Object& object)
{
	std::vector<GeometryUpgrade::LocalShape> shapes;
	GeometryUpgrade::collectLocalShapes(object, shapes);
	Real radius = 0.0f;
	for (const auto& [shape, offset] : shapes)
		radius = std::max(radius, WWMath::SqrtfOrigin(sqr(offset.x) + sqr(offset.y)) + shape->getBoundingCircleRadius());
	return radius;
}

static Bool walksFreely(const Object* obj, const Locomotor& loco)
{
	const AIUpdateInterface* ai = obj->getAI();
	const PhysicsBehavior* physics = obj->getPhysics();
	if (!ai || !physics)
		return FALSE;
	static const NameKeyType defaultPhysicsTag = NAMEKEY("ModuleTag_DefaultPhysics");
	RotwkLocomotorRules::FreeWalk walk;
	walk.defaultPhysics = physics->getModuleTagNameKey() == defaultPhysicsTag;
	walk.hero = obj->isKindOf(KINDOF_HERO) != FALSE;
	walk.contained = obj->getContainedBy() != nullptr;
	walk.twoLegs = loco.getAppearance() == LOCO_LEGS_TWO;
	walk.plainMove = ai->getCurrentStateID() == AI_MOVE_TO;
	walk.hasTarget = ai->getGoalObject() != nullptr || ai->getCurrentVictim() != nullptr;
	walk.onGround = obj->getLayer() == LAYER_GROUND && ai->isDoingGroundMovement();
	walk.charging = loco.isChargeApproach() != FALSE;
	return RotwkLocomotorRules::keepsTravelSpeedAtRest(walk);
}

Real Locomotor::getFreeRestartSpeed(const Object* obj) const
{
	if (m_freeArrivalSpeed <= 0.0f)
		return 0.0f;
	return RotwkLocomotorRules::freeRestartSpeed(walksFreely(obj, *this),
		obj->getPhysics()->getVelocityMagnitude(), m_freeArrivalSpeed);
}

static Real headingAlongPath(Object* obj, const Locomotor& loco, const Coord3D& goalPos, Real distance,
	Real reach, Real goalHeading)
{
	const Coord3D& position = *obj->getPosition();
	Coord3D wayEnd;
	Real lastSegmentHeading = goalHeading;
	const Bool throughCorner = reach > distance &&
		advanceRetailStepAlongPath(obj, loco, position, goalPos, distance, reach, wayEnd, lastSegmentHeading);
	return throughCorner ? WWMath::Atan2Origin(wayEnd.y - position.y, wayEnd.x - position.x) : goalHeading;
}

void Locomotor::moveRetailGroundTowardsPosition(Object* obj, PhysicsBehavior* physics, const Coord3D& goalPos,
	Real onPathDistToGoal, Real desiredSpeed, Bool travelTowardGoal, Bool useMountedTravelFloor, Bool aimWheelsFromPivot)
{
	const Coord3D& position = *obj->getPosition();
	if (getIsDownhillOnly() && position.z < goalPos.z)
		return;

	setFlag(IS_BRAKING, false);
	const Real dx = goalPos.x - position.x;
	const Real dy = goalPos.y - position.y;
	const Real distance = WWMath::SqrtfOrigin(sqr(dx) + sqr(dy));
	const Coord3D& velocity = *physics->getVelocity();
	const Real speed = WWMath::SqrtfOrigin(sqr(velocity.x) + sqr(velocity.y));
	const BodyDamageType damage = obj->getBodyModule()->getDamageState();
	const Bool charging = isChargeApproach() && hasRetailChargeSpeed(damage, obj);
	const Real charge = m_template->m_rotwk.chargeSpeedFraction;
	const Real acceleration = charging ? std::min(m_maxAccel, m_template->m_acceleration * charge) : getMaxAcceleration(damage);
	const Bool mounted = m_template->m_appearance == LOCO_WHEELS_FOUR;
	const Real retailTravelFloor = LogicRate::RETAIL_TRAVEL_FLOOR_PER_STEP;
	const Real minimumTravelSpeed = mounted && useMountedTravelFloor ? std::min(desiredSpeed, retailTravelFloor) : 0.0f;
	const Bool freeWalk = walksFreely(obj, *this);
	const Real restartSpeed = getFreeRestartSpeed(obj);
	if (restartSpeed > 0.0f)
		m_retailScalarSpeed = restartSpeed;
	const Real steeringSpeed = restartSpeed > 0.0f ? restartSpeed :
		RotwkLocomotorRules::steeringSpeed(speed, m_retailScalarSpeed, mounted && useMountedTravelFloor);
	const Bool aimAlongPath = freeWalk && steeringSpeed > 0.0f;
	const Bool startingMountedTurn = mounted && steeringSpeed <= acceleration;
	const Real facing = obj->getOrientation();
	const Real goalHeading = distance > 0.0f ? WWMath::Atan2Origin(dy, dx) : facing;
	const Real headingError = stdAngleDiff(goalHeading, facing);
	const Real angle = fabs(headingError);
	const Real maxSpeed = getMaxSpeedForCondition(damage, obj);
	const Real radius = mounted && !travelTowardGoal ? getRetailTurnRadius(speed, maxSpeed) : 0.0f;
	Real turnRate = getMaxTurnRate(damage);
	if (radius > 0.0f && speed > 0.0f && !startingMountedTurn)
		turnRate = std::min(turnRate, speed / radius);
	if (distance > 0.0f)
	{
		if (aimWheelsFromPivot)
		{
			const Real wayHeading = headingAlongPath(obj, *this, goalPos, distance, speed, goalHeading);
			const Coord3D turnTarget{position.x + Cos(wayHeading) * 1000.0f, position.y + Sin(wayHeading) * 1000.0f, position.z};
			physics->setTurning(rotateObjAroundLocoPivot(obj, turnTarget, turnRate, nullptr, FALSE, circleAroundAllShapes(*obj)));
		}
		else if (aimAlongPath)
		{
			const Real wayHeading = headingAlongPath(obj, *this, goalPos, distance, steeringSpeed, goalHeading);
			const Coord3D turnTarget{position.x + Cos(wayHeading) * 1000.0f, position.y + Sin(wayHeading) * 1000.0f, position.z};
			physics->setTurning(rotateAroundCenter(obj, turnTarget, turnRate, nullptr));
		}
		else if (mounted || !holdFirstStepHeading(obj, physics, goalPos))
		{
			physics->setTurning(rotateAroundCenter(obj, goalPos, turnRate, nullptr));
			if (getAppearance() == LOCO_HUGE_TWO_LEGS)
				desiredSpeed *= 1.0f - rotwkLegsTurnSlowdown(obj, goalPos, angle / (PI / 4.0f), maxSpeed);
		}

		if (mounted)
		{
			if (steeringSpeed <= 0.25f * maxSpeed)
			{
				const Real remaining = fabs(stdAngleDiff(goalHeading, obj->getOrientation()));
				desiredSpeed = RotwkLocomotorRules::mountedTurnSpeed(desiredSpeed, angle, startingMountedTurn,
					obj->getContainedBy() != nullptr, remaining);
			}
			const Real lateral = fabs(Sin(angle));
			if (!travelTowardGoal && m_template->m_fastTurnRadius > 0.0f && lateral > 0.0f)
				desiredSpeed = std::min(desiredSpeed, maxSpeed * distance / (2.0f * m_template->m_fastTurnRadius * lateral));
		}
	}
	else
		updateRetailTurnConditions(obj, 0.0f);

	const Real braking = charging ? std::min(m_maxBraking, m_template->m_braking * charge) : getBraking();
	const Bool discreteBrakingMove = isDiscreteFinalBrakingMove(obj, *this, goalPos, getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST), braking);
	if (!discreteBrakingMove)
		clearFinalBrakingCoast();
	const AIUpdateInterface* ai = obj->getAI();
	const Object* victim = ai ? ai->getCurrentVictim() : nullptr;
	const ObjectID currentVictimId = victim ? victim->getID() : INVALID_ID;
	const Bool crushActive = mounted && !charging && !discreteBrakingMove &&
		continuesCrushApproachForVictim(obj, victim);
	const Bool holdCrushEntry = MeleeApproachRules::advanceCrushApproachHold(
		crushActive != FALSE, currentVictimId, INVALID_ID, m_crushApproachTarget);
	if (charging)
	{
		if (getFlag(CHARGE_CARRY))
		{
			desiredSpeed = std::min(desiredSpeed, m_retailScalarSpeed);
			setFlag(CHARGE_CARRY, FALSE);
		}
		else
		{
			const Bool slow = braking > 0.0f &&
				RotwkLocomotorRules::shouldBrakeFootMove(distance, speed, braking, WWMath::Ceil(speed / braking));
			desiredSpeed = MeleeApproachRules::chargeStepSpeed(speed, desiredSpeed, braking, slow, getFlag(CHARGE_COAST));
			if (slow)
				setFlag(CHARGE_COAST, TRUE);
		}
	}
	else if (discreteBrakingMove)
	{
		const Real steps = WWMath::Ceil(speed / braking);
		const Bool slow = RotwkLocomotorRules::shouldBrakeFootMove(onPathDistToGoal, speed, braking, steps);
		desiredSpeed = MeleeApproachRules::chargeStepSpeed(speed, desiredSpeed, braking, slow, getFlag(FINAL_BRAKING_COAST));
		if (slow)
			setFlag(FINAL_BRAKING_COAST, TRUE);
	}
	else if (holdCrushEntry)
		desiredSpeed = std::min(desiredSpeed, speed);
	else if (riderStepsIntoContact(obj, std::min(desiredSpeed, speed + acceleration)))
		desiredSpeed = std::max(braking, speed - braking);
	else if (!getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST) &&
		onPathDistToGoal < calcSlowDownDist(speed, getMinSpeed(), braking))
		desiredSpeed = getMinSpeed();

	const Real baseSpeed = desiredSpeed < speed ? speed : steeringSpeed;
	const Real steeredSpeed = baseSpeed + std::clamp(desiredSpeed - baseSpeed, -braking, acceleration);
	const Real scalarBefore = m_retailScalarSpeed;
	if (charging || discreteBrakingMove || holdCrushEntry)
		m_retailScalarSpeed = steeredSpeed;
	else
		advanceRetailScalarSpeed(obj, desiredSpeed);
	const Real stepLength = std::max(minimumTravelSpeed, steeredSpeed);
	m_freeArrivalSpeed = freeWalk ? RotwkLocomotorRules::speedKeptOnArrival(onPathDistToGoal, stepLength,
		m_closeEnoughDist, m_retailScalarSpeed) : 0.0f;
	Coord3D stepEnd;
	Real stepHeading = goalHeading;
	physics->scrubVelocity2D(0.0f);
	if (distance > 0.0f && stepLength > distance &&
		advanceRetailStepAlongPath(obj, *this, position, goalPos, distance, stepLength, stepEnd, stepHeading))
	{
		if (!aimWheelsFromPivot && !aimAlongPath)
		{
			const Real amount = stdAngleDiff(stepHeading, facing);
			updateRetailTurnConditions(obj, amount);
			obj->setOrientation(normalizeAngle(facing + RotwkLocomotorRules::centerTurnDelta(amount, turnRate)));
			physics->setTurning(amount > turnRate ? TURN_POSITIVE : amount < -turnRate ? TURN_NEGATIVE : TURN_NONE);
		}
		Coord3D direction{stepEnd.x - position.x, stepEnd.y - position.y, 0.0f};
		direction.scale(physics->getMass());
		physics->applyMotiveForce(&direction);
	}
	else
	{
		const Real nextSpeed = std::min(distance, stepLength);
		Coord3D direction{Cos(goalHeading), Sin(goalHeading), 0.0f};
		direction.scale(physics->getMass() * nextSpeed);
		physics->applyMotiveForce(&direction);
	}
	updateRetailGait(obj, onPathDistToGoal, desiredSpeed + MIN_GAIT_SPEED < scalarBefore, scalarBefore);
}

void Locomotor::moveRetailBackwardsCapableWheels(Object* obj, PhysicsBehavior* physics, const Coord3D& goalPos,
	Real onPathDistToGoal, Real desiredSpeed)
{
	const Coord3D& pos = *obj->getPosition();
	if (getIsDownhillOnly() && pos.z < goalPos.z)
		return;

	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Real maxSpeed = getMaxSpeedForCondition(bdt, obj);
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;

	const Real dx = goalPos.x - pos.x;
	const Real dy = goalPos.y - pos.y;
	const Real dist = WWMath::SqrtfOrigin(sqr(dx) + sqr(dy));
	const Real facing = obj->getOrientation();
	const Real goalHeading = dist > 0.001f ? WWMath::Atan2Origin(dy, dx) : facing;
	const Real relAngle = stdAngleDiff(goalHeading, facing);

	const auto& rules = m_template->m_rotwk;
	const Real startDx = std::abs(m_retailStartMovePos.x - pos.x);
	const Real startDy = std::abs(m_retailStartMovePos.y - pos.y);
	const Real distFromStart = std::max(startDx, startDy) + 0.25f * std::min(startDx, startDy);
	const Bool insideDistanceWindow =
		(rules.backingUpDistanceMin > 0.0f && distFromStart <= rules.backingUpDistanceMin) ||
		(rules.backingUpDistanceMax > 0.0f && onPathDistToGoal <= rules.backingUpDistanceMax);
	const Bool moveBackwards = insideDistanceWindow && rules.backingUpSpeedFraction > 0.0f &&
		rules.backingUpAngle < 1.0f && std::abs(relAngle) > rules.backingUpAngle * PI;
	setFlag(MOVING_BACKWARDS, moveBackwards);
	if (moveBackwards)
		obj->setModelConditionState(MODELCONDITION_BACKING_UP);
	else
		obj->clearModelConditionState(MODELCONDITION_BACKING_UP);

	setFlag(IS_BRAKING, FALSE);
	const Real turnHeading = moveBackwards ? normalizeAngle(goalHeading + PI) : goalHeading;
	const Coord3D turnTarget{pos.x + Cos(turnHeading) * 1000.0f, pos.y + Sin(turnHeading) * 1000.0f, pos.z};
	physics->setTurning(rotateObjAroundLocoPivot(obj, turnTarget, getMaxTurnRate(bdt), nullptr, FALSE));

	if (maxSpeed <= 0.0f)
	{
		physics->scrubVelocity2D(0.0f);
		obj->clearModelConditionState(MODELCONDITION_MOVING);
		const Real scalarBefore = m_retailScalarSpeed;
		advanceRetailScalarSpeed(obj, 0.0f);
		updateRetailGait(obj, onPathDistToGoal, FALSE, scalarBefore);
		return;
	}

	const Coord3D& velocity = *physics->getVelocity();
	const Real curSpeed = WWMath::SqrtfOrigin(sqr(velocity.x) + sqr(velocity.y));
	const Real accel = getMaxAcceleration(bdt, obj);
	const Real braking = getBraking(obj);
	Real targetSpeed = desiredSpeed;

	if (!moveBackwards)
	{
		Real angleForSlowdown = relAngle;
		if (curSpeed <= accel)
			angleForSlowdown = relAngle * 2.0f;
		else if (curSpeed > maxSpeed * 0.25f)
			angleForSlowdown = 0.0f;
		const Real slowdown = std::min(1.0f, static_cast<Real>(fabs(angleForSlowdown)) * (4.0f / PI));
		targetSpeed = (1.0f - slowdown) * desiredSpeed;
	}

	if (!getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST) &&
		onPathDistToGoal < calcSlowDownDist(curSpeed, getMinSpeed(), braking))
		targetSpeed = getMinSpeed();

	if (moveBackwards && rules.backingUpStopWhenTurning)
	{
		const ModelConditionFlags& conds = obj->getLogicModelConditions();
		if (conds.test(MODELCONDITION_TURN_LEFT) || conds.test(MODELCONDITION_TURN_RIGHT))
			targetSpeed = 0.0f;
	}

	Real nextSpeed = curSpeed + std::clamp(targetSpeed - curSpeed, -braking, accel);
	nextSpeed = std::max(0.0f, std::min(nextSpeed, dist));

	physics->scrubVelocity2D(0.0f);
	if (nextSpeed > 0.0f && dist > 0.001f)
	{
		Coord3D force{(dx / dist) * physics->getMass() * nextSpeed, (dy / dist) * physics->getMass() * nextSpeed, 0.0f};
		physics->applyMotiveForce(&force);
	}
	const Real scalarBefore = m_retailScalarSpeed;
	advanceRetailScalarSpeed(obj, targetSpeed);
	updateRetailGait(obj, onPathDistToGoal, targetSpeed + MIN_GAIT_SPEED < scalarBefore, scalarBefore);
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::footApproachSpeed(Real goalSpeed, Real actualSpeed, Real distance)
{
	if (getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST) || actualSpeed <= 0.0f)
		clearFinalBrakingCoast();
	else
	{
		const Real braking = getBraking();
		if (actualSpeed > braking && slowDownTestDistance(distance, actualSpeed) < calcSlowDownDist(actualSpeed, getMinSpeed(), braking))
		{
			setFlag(FINAL_BRAKING_COAST, true);
			goalSpeed = std::min(goalSpeed, std::max(getMinSpeed(), braking));
		}
		else if (getFlag(FINAL_BRAKING_COAST))
			goalSpeed = std::min(goalSpeed, actualSpeed);
	}
	return clampStepToGoal(goalSpeed, distance);
}

void Locomotor::moveTowardsPositionLegs(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	if (getIsDownhillOnly() && obj->getPosition()->z < goalPos.z)
	{
		return;
	}

	Real maxAcceleration = getMaxAcceleration( obj->getBodyModule()->getDamageState() );

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	Real maxSpeed = getMaxSpeedForCondition( obj->getBodyModule()->getDamageState(), obj );
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	// Locomotion for infantry.
	//
	// Orient toward goal position
	//
	const Bool hugeWalker = m_template->m_appearance == LOCO_HUGE_TWO_LEGS;
	const Coord3D& velocity = *physics->getVelocity();
	const Coord3D& heading = *obj->getUnitDirectionVector2D();
	const Real actualSpeed = hugeWalker ? WWMath::SqrtfOrigin(sqr(velocity.x) + sqr(velocity.y)) :
		obj->getContainedBy() ? physics->getForwardSpeed2D() :
		RotwkLocomotorRules::forwardLegSpeed(velocity.x, velocity.y, heading.x, heading.y);
	Real angle = obj->getOrientation();
//	Real relAngle = ThePartitionManager->getRelativeAngle2D( obj, &goalPos );
//	Real desiredAngle = angle + relAngle;
	Real desiredAngle = WWMath::Atan2Origin(goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x);

	if (m_template->m_wanderWidthFactor != 0.0f) {
		Real angleLimit = PI/8 * m_template->m_wanderWidthFactor;
		// This is the wander offline code - it forces the desired angle away from the goal, so we wander back & forth.  jba.
		if (getFlag(OFFSET_INCREASING)) {
			m_angleOffset += m_offsetIncrement*actualSpeed;
			if (m_angleOffset > angleLimit) {
				setFlag(OFFSET_INCREASING, false);
			}
		} else {
			m_angleOffset -= m_offsetIncrement*actualSpeed;
			if (m_angleOffset<-angleLimit) {
				setFlag(OFFSET_INCREASING, true);
			}
		}
		desiredAngle = normalizeAngle(desiredAngle+m_angleOffset);
	}

	Real relAngle = stdAngleDiff(desiredAngle, angle);
	const Bool holdHeading = hugeWalker && holdFirstStepHeading(obj, physics, goalPos);
	if (!holdHeading)
		locoUpdate_moveTowardsAngle(obj, desiredAngle);

	//
	// Modulate speed according to turning. The more we have to turn, the slower we go
	//
	const Real QUARTERPI = PI / 4.0f;
	Real angleCoeff = (Real)fabs( relAngle ) / (QUARTERPI);
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0;
	angleCoeff = holdHeading ? 0.0f : rotwkLegsTurnSlowdown(obj, goalPos, angleCoeff, maxSpeed);

	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;

	goalSpeed = footApproachSpeed(goalSpeed, actualSpeed, onPathDistToGoal);



	//
	// Maintain goal speed
	//
	advanceRetailScalarSpeed(obj, goalSpeed);
	if (hugeWalker)
	{
		const Real dx = goalPos.x - obj->getPosition()->x;
		const Real dy = goalPos.y - obj->getPosition()->y;
		const Real distance = WWMath::SqrtfOrigin(sqr(dx) + sqr(dy));
		auto step = RotwkLocomotorRules::hugeWalkerStep(dx, dy, distance, actualSpeed, goalSpeed, maxAcceleration, getBraking());
		const Real stepLength = RotwkLocomotorRules::walkerStepLength(actualSpeed, goalSpeed, maxAcceleration, getBraking());
		const Coord3D& position = *obj->getPosition();
		AIUpdateInterface* ai = obj->getAI();
		Coord3D stepEnd;
		Real stepHeading = desiredAngle;
		if (RotwkLocomotorRules::carriesStepThroughCorner(ai && isOnRoundedCorner(ai->getPath(), goalPos), stepLength, distance) &&
			advanceRetailStepAlongPath(obj, *this, position, goalPos, distance, stepLength, stepEnd, stepHeading))
			step = {stepEnd.x - position.x, stepEnd.y - position.y};
		physics->scrubVelocity2D(0.0f);
		Coord3D force{step.x * physics->getMass(), step.y * physics->getMass(), 0.0f};
		physics->applyMotiveForce(&force);
		return;
	}
	Real speedDelta = goalSpeed - actualSpeed;
	if (speedDelta != 0.0f)
	{
		Real mass = physics->getMass();
		Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
		Real accelForce = mass * acceleration;

		/*
			don't accelerate/brake more than necessary. do a quick calc to
			see how much force we really need to achieve our goal speed...
		*/
		Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;

		const Coord3D *dir = obj->getUnitDirectionVector2D();

		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;



		// apply forces to object
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionClimb(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	Real maxAcceleration = getMaxAcceleration( obj->getBodyModule()->getDamageState() );

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	Real maxSpeed = getMaxSpeedForCondition( obj->getBodyModule()->getDamageState(), obj );
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	// Locomotion for climbing infantry.


	Bool moveBackwards = false;

	Real dx, dy, dz;

	Coord3D pos = *obj->getPosition();

	dx = pos.x - goalPos.x;
	dy = pos.y - goalPos.y;
	dz = pos.z - goalPos.z;
	if (dz*dz > sqr(PATHFIND_CELL_SIZE_F)) {
		setFlag(CLIMBING, true);
	}
	if (fabs(dz)<1) {
		setFlag(CLIMBING, false);
	}


	//setFlag(CLIMBING, true);

	if (getFlag(CLIMBING)) {
		Coord3D delta = goalPos;
		delta.x -= pos.x;
		delta.y -= pos.y;
		delta.z = 0;
		delta.normalize();
		delta.x += pos.x;
		delta.y += pos.y;
		delta.z = TheTerrainLogic->getGroundHeight(delta.x, delta.y);
		if (delta.z < pos.z-0.1) {
			moveBackwards = true;
		}

		Real groundSlope = fabs(delta.z - pos.z);
		if (groundSlope<1.0f) groundSlope = 1.0f;

		if (groundSlope>1.0f) {
			desiredSpeed /= groundSlope*4;
		}
	}
	setFlag(MOVING_BACKWARDS, moveBackwards);

	//
	// Orient toward goal position
	//
	Real angle = obj->getOrientation();
//	Real relAngle = ThePartitionManager->getRelativeAngle2D( obj, &goalPos );
//	Real desiredAngle = angle + relAngle;
	Real desiredAngle = WWMath::Atan2Origin(goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x);
	Real relAngle = stdAngleDiff(desiredAngle, angle);

	if (moveBackwards) {
		desiredAngle = stdAngleDiff(desiredAngle, PI);
		relAngle = stdAngleDiff(desiredAngle, angle);
	}

	locoUpdate_moveTowardsAngle(obj, desiredAngle);

	//
	// Modulate speed according to turning. The more we have to turn, the slower we go
	//
	const Real QUARTERPI = PI / 4.0f;
	Real angleCoeff = (Real)fabs( relAngle ) / (QUARTERPI);
	if (angleCoeff > 1.0f)
		angleCoeff = 1.0;

	Real goalSpeed = (1.0f - angleCoeff) * desiredSpeed;

	Real actualSpeed = physics->getForwardSpeed2D();

	if (moveBackwards) {
		actualSpeed = -actualSpeed;
	}

	goalSpeed = footApproachSpeed(goalSpeed, actualSpeed, onPathDistToGoal);

	//
	// Maintain goal speed
	//
	advanceRetailScalarSpeed(obj, goalSpeed);
	Real speedDelta = goalSpeed - actualSpeed;
	if (moveBackwards) {
		speedDelta = -goalSpeed+actualSpeed;
	}
	if (speedDelta != 0.0f)
	{
		Real mass = physics->getMass();
		Real acceleration;
		if (moveBackwards) {
			acceleration = (speedDelta < 0.0f) ? -maxAcceleration : getBraking();
		}	else {
			acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
		}
		Real accelForce = mass * acceleration;

		/*
			don't accelerate/brake more than necessary. do a quick calc to
			see how much force we really need to achieve our goal speed...
		*/
		Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;

		const Coord3D *dir = obj->getUnitDirectionVector2D();

		Coord3D force;
		force.x = accelForce * dir->x;
		force.y = accelForce * dir->y;
		force.z = 0.0f;

		// apply forces to object
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionWings(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
#ifdef CIRCLE_FOR_LANDING
	if (m_circleThresh > 0.0f)
	{
		// if we are going a mostly-vertical maneuver, circle in order to
		// gain/lose altitude, then resume course...
		const Coord3D* pos = obj->getPosition();
		Real dx = goalPos.x - pos->x;
		Real dy = goalPos.y - pos->y;
		Real dz = goalPos.z - pos->z;
		if (fabs(dz) > m_circleThresh)
		{
			// aim for the spot on the opposite side of the circle.

			// find the direction towards our goal pos
			Real angleTowardPos =
					(isNearlyZero(dx) && isNearlyZero(dy)) ?
					obj->getOrientation() :
					WWMath::Atan2Origin(dy, dx);

			Real aimDir = (PI - PI/8);
			angleTowardPos += aimDir;

			BodyDamageType bdt = obj->getBodyModule()->getDamageState();
			Real turnRadius = calcMinTurnRadius(bdt, nullptr) * 4;

			// project a spot "radius" dist away from it, in that dir
			Coord3D desiredPos = goalPos;
			desiredPos.x += Cos(angleTowardPos) * turnRadius;
			desiredPos.y += Sin(angleTowardPos) * turnRadius;
			moveTowardsPositionOther(obj, physics, desiredPos, 0, desiredSpeed);
			return;
		}
	}
#endif

	// handle the 2D component.
	moveTowardsPositionOther(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionHover(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	// handle the 2D component.
	moveTowardsPositionOther(obj, physics, goalPos, onPathDistToGoal, desiredSpeed);

	// Only hover locomotors care about their OverWater special effects.  (OverWater also affects speed, so this is not a client thing)
	Coord3D newPosition = *obj->getPosition();
	if( TheTerrainLogic->isUnderwater( newPosition.x, newPosition.y ) )
	{
		if( ! getFlag( OVER_WATER ) )
		{
			// Change my model condition because I used to not be over water, but now I am
			setFlag( OVER_WATER, TRUE );
			obj->setModelConditionState( MODELCONDITION_OVER_WATER );
		}
	}
	else
	{
		if( getFlag( OVER_WATER ) )
		{
			// Here, I was, but now I'm not
			setFlag( OVER_WATER, FALSE );
			obj->clearModelConditionState( MODELCONDITION_OVER_WATER );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionThrust(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();

	Real maxForwardSpeed = getMaxSpeedForCondition(bdt, obj);
	desiredSpeed = clamp(getMinSpeed(), desiredSpeed, maxForwardSpeed);
	Real actualForwardSpeed = physics->getForwardSpeed3D();

	if (getBraking() > 0)
	{
		//Real slowDownDist = (actualForwardSpeed - m_template->m_minSpeed) / getBraking();
		Real slowDownDist = calcSlowDownDist(actualForwardSpeed, getMinSpeed(), getBraking());
		if (slowDownTestDistance(onPathDistToGoal, actualForwardSpeed) < slowDownDist && !getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
			desiredSpeed = getMinSpeed();
		desiredSpeed = clampStepToGoal(desiredSpeed, onPathDistToGoal);
	}

	advanceRetailScalarSpeed(obj, desiredSpeed);
	Coord3D localGoalPos = goalPos;
#ifdef USE_ZDIR_DAMPING
	Real zDirDamping = 0.0f;
#endif

	//out of the handleBehaviorZ() function
	Coord3D pos = *obj->getPosition();
	if( m_preferredHeight != 0.0f && !getFlag(PRECISE_Z_POS) )
	{
		// If we have a preferred flight height, and we haven't been told explicitly to ignore it...
		Real surfaceHt =  getSurfaceHtAtPt(pos.x, pos.y);
		localGoalPos.z = m_preferredHeight + surfaceHt;
//		localGoalPos.z = goalPos.z;
		Real delta = localGoalPos.z - pos.z;
		delta *= getPreferredHeightDamping();
		localGoalPos.z = pos.z + delta;

#ifdef USE_ZDIR_DAMPING
		// closer we get to the preferred height, less we adjust z-thrust,
		// so we tend to "level out" at that height. we don't use this till
		// below, but go ahead and calc it now...
		Real MAX_VERTICAL_DAMP_RANGE = m_preferredHeight * 0.5;
		delta = fabs(delta);
		if (delta > MAX_VERTICAL_DAMP_RANGE)
			delta = MAX_VERTICAL_DAMP_RANGE;
		zDirDamping = 1.0f - (delta / MAX_VERTICAL_DAMP_RANGE);
#endif
	}

	Vector3 forwardDir = obj->getTransformMatrix()->Get_X_Vector();

	// Maintain goal speed
	Real forwardSpeedDelta = desiredSpeed - actualForwardSpeed;
	Real maxAccel = (forwardSpeedDelta > 0.0f || getBraking() == 0) ? getMaxAcceleration(bdt) : -getBraking();
	Real maxTurnRate = getMaxTurnRate(bdt);

	// what direction do we need to thrust in, in order to reach the goalpos?
	Vector3 desiredThrustDir;
	calcDirectionToApplyThrust(obj, physics, localGoalPos, maxAccel, desiredThrustDir);

	// we might not be able to thrust in that dir, so thrust as closely as we can
	Real maxThrustAngle =	(maxTurnRate > 0) ? (m_template->m_maxThrustAngle) : 0;
	Vector3 thrustDir;
	Real thrustAngle = tryToRotateVector3D(maxThrustAngle, forwardDir, desiredThrustDir, thrustDir);

	// note that we are trying to orient in the direction of our vel, not the dir of our thrust.
	if (!isNearlyZero(physics->getVelocityMagnitude()))
	{
		const Coord3D* veltmp = physics->getVelocity();
		Vector3 vel(veltmp->x, veltmp->y, veltmp->z);
		Bool adjust = true;
		if( obj->getStatusBits().test( OBJECT_STATUS_BRAKING ) )
		{
			// align to target, cause that's where we're going anyway.

			vel.Set(goalPos.x - pos.x, goalPos.y-pos.y, goalPos.z-pos.z);
			if (isNearlyZero(sqr(vel.X)+sqr(vel.Y)+sqr(vel.Z))) {
				// we are at target.
				adjust = false;
			}
			maxTurnRate = 3*maxTurnRate;
		}
#ifdef USE_ZDIR_DAMPING
		if (zDirDamping != 0.0f)
		{
			Vector3 vel2D(veltmp->x, veltmp->y, 0);
			// no need to normalize -- this call does that internally
			tryToRotateVector3D(-zDirDamping, vel, vel2D, vel);
		}
#endif
		if (adjust) {
			/*Real orient =*/ tryToOrientInThisDirection3D(obj, maxTurnRate, vel);
		}
	}

	if (forwardSpeedDelta != 0.0f || thrustAngle != 0.0f)
	{
		if (maxForwardSpeed <= 0.0f)
		{
			maxForwardSpeed = 0.01f; // In some cases, this is 0, hack for now.  jba.
		}
		Real damping = 1.0f - LogicRate::expNeg(maxAccel / maxForwardSpeed);
		Vector3 curVel(physics->getVelocity()->x, physics->getVelocity()->y, physics->getVelocity()->z);

		Real effectiveThrust = maxForwardSpeed * damping;
		Vector3 accelVec = thrustDir * effectiveThrust - curVel * damping;
		//DEBUG_LOG(("accel %f (max %f) vel %f (max %f) damping %f",accelVec.Length(),maxAccel,curVel.Length(),maxForwardSpeed,damping));

		Real mass = physics->getMass();

		Coord3D force;
		force.x = mass * accelVec.X;
		force.y = mass * accelVec.Y;
		force.z = mass * accelVec.Z;

		// apply forces to object
		physics->applyMotiveForce( &force );
	}
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::getSurfaceHtAtPt(Real x, Real y)
{
	Real ht = 0;

	Real z,waterZ;
	if (TheTerrainLogic->isUnderwater(x, y, &waterZ, &z)) {
		ht += waterZ;
	} else {
		ht += z;
	}

	return ht;
}

//-------------------------------------------------------------------------------------------------
Real Locomotor::calcLiftToUseAtPt(Object* obj, PhysicsBehavior *physics, Real curZ, Real surfaceAtPt, Real preferredHeight)
{
	/*
		take the classic equation:

			x = x0 + v*t + 0.5*a*t^2

		and solve for acceleration.
	*/
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxGrossLift = getMaxLift(bdt);
	if ((getAppearance() == LOCO_WINGS || getAppearance() == LOCO_GIANT_BIRD) &&
		maxGrossLift > 0.0f && !obj->isEffectivelyDead())
	{
		const Real maxVerticalSpeed = min(m_template->m_speedLimitZ, maxGrossLift);
		const Coord3D& velocity = *physics->getVelocity();
		const Real desiredVerticalSpeed = clamp(-maxVerticalSpeed, (preferredHeight - curZ) * 0.25f, maxVerticalSpeed);
		const Real correction = clamp(-maxGrossLift, desiredVerticalSpeed - velocity.z, maxGrossLift);
		return correction - TheGlobalData->m_gravity;
	}
	Real maxNetLift = maxGrossLift + TheGlobalData->m_gravity;	// note that gravity is always negative.
	if (maxNetLift < 0)
		maxNetLift = 0;
	Real curVelZ = physics->getVelocity()->z;
	// going down, braking is limited by net lift; going up, braking is limited by gravity
	Real maxAccel;
	if (getFlag(ULTRA_ACCURATE))
		maxAccel = (curVelZ < 0) ? 2*maxNetLift : -2*maxNetLift;
	else
		maxAccel = (curVelZ < 0) ? maxNetLift : TheGlobalData->m_gravity;
	// see how far we need to slow to dead stop, given max braking
	Real desiredAccel;
	const Real TINY_ACCEL = 0.001f;
	if (fabs(maxAccel) > TINY_ACCEL)
	{
		Real deltaZ = preferredHeight - curZ;
		// calc how far it will take for us to go from cur speed to zero speed, at max accel.
		// Real brakeDist = calcSlowDownDist(curVelZ, 0, maxAccel);
		// in theory, the above is the correct calculation, but in practice,
		// doesn't work in some situations (eg, opening of USA01 map). Why, I dunno.
		// But for now I have gone back to the old, looks-incorrect-to-me-but-works calc. (srj)
		Real brakeDist = (sqr(curVelZ) / fabs(maxAccel));
		if (fabs(brakeDist) > fabs(deltaZ))
		{
			// if the dist-to-accel (or dist-to-brake) is further than the dist-to-go,
			// use the max accel.
			desiredAccel = maxAccel;
		}
		else if (fabs(curVelZ) > m_template->m_speedLimitZ)
		{
			// or, if we're going too fast, limit it here.
			desiredAccel = m_template->m_speedLimitZ - curVelZ;
		}
		else
		{
			// ok, figure out the correct accel to use to get us there at zero.
			//
			// dz = v t + 0.5 a t^2
			//	thus
			// a = 2(dz - v t)/t^2
			//	and
			// t = (-v +- WWMath::SqrtOrigin(v*v + 2*a*dz))/a
			//
			// but if we assume t=1, then
			//	a=2(dz-v)
			// then, plug it back in and see if t is really 1...
			desiredAccel = 2.0f * (deltaZ - curVelZ);
		}
	}
	else
	{
		desiredAccel = 0.0f;
	}
	Real liftToUse = desiredAccel - TheGlobalData->m_gravity;
	if (getFlag(ULTRA_ACCURATE))
	{
		// in ultra-accurate mode, we allow cheating.
		const Real UP_FACTOR = 3.0f;
		if (liftToUse > UP_FACTOR*maxGrossLift)
			liftToUse = UP_FACTOR*maxGrossLift;
		// srj sez: we used to clip lift to zero here (not allowing neg lift).
		// however, I now think that allowing neg lift in ultra-accurate mode is
		// a good and desirable thing; in particular, it enables jets to complete
		// "short" landings more accurately (previously they sometimes would "float"
		// down, which sucked.) if you need to bump this back to zero, check it carefully...
		else if (liftToUse < -maxGrossLift)
			liftToUse = -maxGrossLift;
	}
	else
	{
		if (liftToUse > maxGrossLift)
			liftToUse = maxGrossLift;
		else if (liftToUse < 0.0f)
			liftToUse = 0.0f;
	}

	return liftToUse;
}

//-------------------------------------------------------------------------------------------------
PhysicsTurningType Locomotor::rotateObjAroundLocoPivot(Object* obj, const Coord3D& goalPos,
	Real maxTurnRate, Real* relAngle, Bool translateAroundPivot, std::optional<Real> bodyRadius)
{
	Real angle = obj->getOrientation();
	Real offset = getTurnPivotOffset();

	PhysicsTurningType turn = TURN_NONE;

	if (translateAroundPivot && getFlag(IS_BRAKING)) offset = 0.0f;
	//Rotating about pivot moves the object, and can make us miss our goal, so it is disabled.  jba.
	if (offset != 0.0f)
	{
		Real radius = bodyRadius.value_or(obj->getGeometryInfo().getBoundingCircleRadius());
		Real turnPointOffset = offset * radius;

		Coord3D turnPos = *obj->getPosition();
		const Coord3D* dir = obj->getUnitDirectionVector2D();
		turnPos.x += dir->x * turnPointOffset;
		turnPos.y += dir->y * turnPointOffset;
		Real dx =goalPos.x - turnPos.x;
		Real dy = goalPos.y - turnPos.y;
		// If we are very close to the goal, we twitch due to rounding error.  So just return. jba.
		if (fabs(dx)<0.1f && fabs(dy)<0.1f)
		{
			updateRetailTurnConditions(obj, 0.0f);
			return TURN_NONE;
		}
		Real desiredAngle = WWMath::Atan2Origin(dy, dx);
		Real amount = stdAngleDiff(desiredAngle, angle);
		updateRetailTurnConditions(obj, amount);
		if (relAngle) *relAngle = amount;
		if (amount>maxTurnRate) {
			amount = maxTurnRate;
			turn = TURN_POSITIVE;
		} else if (amount < -maxTurnRate) {
			amount = -maxTurnRate;
			turn = TURN_NEGATIVE;
		} else {
			turn = TURN_NONE;
		}

		if (!translateAroundPivot)
		{
			obj->setOrientation(normalizeAngle(angle + amount));
			return turn;
		}

#if 0
		Coord3D desiredPos = *obj->getPosition();	// well, desired Dir, anyway
		desiredPos.x += Cos(angle + amount) * radius;
		desiredPos.y += Sin(angle + amount) * radius;


		// so, the thing is, we want to rotate ourselves so that our *center* is rotated
		// by the given amount, but the rotation must be around turnPos. so do a little
		// back-calculation.
		Real angleDesiredForTurnPos = WWMath::Atan2Origin(desiredPos.y - turnPos.y, desiredPos.x - turnPos.x);
		amount = angleDesiredForTurnPos - angle;
#endif
		/// @todo srj -- there's probably a more efficient & more direct way to do this. find it.
		Matrix3D mtx;
		Matrix3D tmp(1);
		tmp.Translate(turnPos.x, turnPos.y, 0);
		tmp.In_Place_Pre_Rotate_Z(amount);
		tmp.Translate(-turnPos.x, -turnPos.y, 0);

		mtx.mul(tmp, *obj->getTransformMatrix());

		obj->setTransformMatrix(&mtx);
	}
	else
		return rotateAroundCenter(obj, goalPos, maxTurnRate, relAngle);
	return turn;
}

PhysicsTurningType Locomotor::rotateAroundCenter(Object* obj, const Coord3D& goalPos, Real maxTurnRate, Real* relAngle)
{
	const Real angle = obj->getOrientation();
	const Real desired = WWMath::Atan2Origin(goalPos.y - obj->getPosition()->y, goalPos.x - obj->getPosition()->x);
	const Real amount = stdAngleDiff(desired, angle);
	updateRetailTurnConditions(obj, amount);
	if (relAngle)
		*relAngle = amount;
	obj->setOrientation(normalizeAngle(angle + RotwkLocomotorRules::centerTurnDelta(amount, maxTurnRate)));
	return amount > maxTurnRate ? TURN_POSITIVE : amount < -maxTurnRate ? TURN_NEGATIVE : TURN_NONE;
}

Bool Locomotor::getSeaLevelHeight(Real x, Real y, Real& height) const
{
	if (m_template->m_behaviorZ != Z_SEA_LEVEL || !TheTerrainLogic->isUnderwater(x, y, &height))
		return FALSE;
	height += m_preferredHeight;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*
	return true if we can maintain the position without being called every frame (eg, we are
	resting on the ground), false if not (eg, we are hovering or circling)
*/
Bool Locomotor::handleBehaviorZ(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos)
{
	Bool requiresConstantCalling = TRUE;

	// keep the agent aligned on the terrain
	switch(m_template->m_behaviorZ)
	{
		case Z_FLOATING_Z:
			m_floatingGoalHeight = goalPos.z;
			m_floatingGoalFrame = TheGameLogic->getFrame();
			requiresConstantCalling = FALSE;
			break;

		case Z_SCALING_WALLS:
			requiresConstantCalling = FALSE;
			break;

		case Z_NO_Z_MOTIVE_FORCE:
			// nothing to do.
			requiresConstantCalling = FALSE;
			break;

		case Z_SEA_LEVEL:
			requiresConstantCalling = TRUE;
			if( !obj->isDisabledByType( DISABLED_HELD ) )
			{
				Coord3D pos = *obj->getPosition();
				if (!getSeaLevelHeight(pos.x, pos.y, pos.z))
					pos.z = TheTerrainLogic->getLayerHeight(pos.x, pos.y, obj->getLayer()) + m_preferredHeight;
				obj->setPosition(&pos);
			}
			break;

		case Z_FIXED_SURFACE_RELATIVE_HEIGHT:
		case Z_FIXED_ABSOLUTE_HEIGHT:
			requiresConstantCalling = TRUE;
			{
				Coord3D pos = *obj->getPosition();
				Bool surfaceRel = (m_template->m_behaviorZ == Z_FIXED_SURFACE_RELATIVE_HEIGHT);
				Real surfaceHt = surfaceRel ? getSurfaceHtAtPt(pos.x, pos.y) : 0.0f;
				pos.z = m_preferredHeight + (surfaceRel ? surfaceHt : 0);
				obj->setPosition(&pos);
			}
			break;

		case Z_RELATIVE_TO_GROUND_AND_BUILDINGS:
			requiresConstantCalling = TRUE;
			{
				// srj sez: use getGroundOrStructureHeight(), because someday it will cache building heights...
				Coord3D pos = *obj->getPosition();
				Real surfaceHt = ThePartitionManager->getGroundOrStructureHeight(pos.x, pos.y);

					pos.z = m_preferredHeight + surfaceHt;

					obj->setPosition(&pos);

			}
			break;
		case Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER:
			requiresConstantCalling = TRUE;
			{
				if (m_preferredHeight != 0.0f || getFlag(PRECISE_Z_POS))
				{
					Coord3D pos = *obj->getPosition();

					// srj sez: if we aren't on the ground, never find the ground layer
					PathfindLayerEnum layerAtDest = obj->getLayer();
					if (layerAtDest == LAYER_GROUND)
						layerAtDest = TheTerrainLogic->getHighestLayerForDestination( &pos );

					Real surfaceHt;
					Coord3D normal;
					const Bool clip = false;	// return the height, even if off the edge of the bridge proper.
					surfaceHt = TheTerrainLogic->getLayerHeight( pos.x, pos.y, layerAtDest, &normal, clip );

					Real preferredHeight = m_preferredHeight + surfaceHt;
					if (getFlag(PRECISE_Z_POS))
						preferredHeight = goalPos.z;

					Real delta = preferredHeight - pos.z;
					delta *= getPreferredHeightDamping();
					preferredHeight = pos.z + delta;

					Real liftToUse = calcLiftToUseAtPt(obj, physics, pos.z, surfaceHt, preferredHeight);

					//DEBUG_LOG(("HandleBZ %d LiftToUse %f",TheGameLogic->getFrame(),liftToUse));
					if (liftToUse != 0.0f)
					{
						Coord3D force;
						force.x = 0.0f;
						force.y = 0.0f;
						force.z = liftToUse * physics->getMass();
						physics->applyMotiveForce(&force);
					}
				}
			}
			break;

		case Z_SURFACE_RELATIVE_HEIGHT:
		case Z_ABSOLUTE_HEIGHT:
			requiresConstantCalling = TRUE;
			{
				if (m_preferredHeight != 0.0f || getFlag(PRECISE_Z_POS))
				{
					Coord3D pos = *obj->getPosition();

					Bool surfaceRel = (m_template->m_behaviorZ == Z_SURFACE_RELATIVE_HEIGHT);
					Real surfaceHt = surfaceRel ? getSurfaceHtAtPt(pos.x, pos.y) : 0.0f;
					Real preferredHeight = m_preferredHeight + (surfaceRel ? surfaceHt : 0);
					if (getFlag(PRECISE_Z_POS))
						preferredHeight = goalPos.z;

					Real delta = preferredHeight - pos.z;
					delta *= getPreferredHeightDamping();
					preferredHeight = pos.z + delta;

					Real liftToUse = calcLiftToUseAtPt(obj, physics, pos.z, surfaceHt, preferredHeight);

					//DEBUG_LOG(("HandleBZ %d LiftToUse %f",TheGameLogic->getFrame(),liftToUse));
					if (liftToUse != 0.0f)
					{
						Coord3D force;
						force.x = 0.0f;
						force.y = 0.0f;
						force.z = liftToUse * physics->getMass();
						physics->applyMotiveForce(&force);
					}
				}
			}
			break;
	}

	return requiresConstantCalling;
}

//-------------------------------------------------------------------------------------------------
void Locomotor::moveTowardsPositionOther(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed)
{
	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxAcceleration = getMaxAcceleration(bdt);

	// sanity, we cannot use desired speed that is greater than our max speed we are capable of moving at
	Real maxSpeed = getMaxSpeedForCondition(bdt, obj);
	if( desiredSpeed > maxSpeed )
		desiredSpeed = maxSpeed;

	Real goalSpeed = desiredSpeed;
	Real actualSpeed = physics->getForwardSpeed2D();

	// Locomotion for other things, ie don't know what it is jba :)
	//
	// Orient toward goal position
	// exception: if very close (ie, we could get there in 2 frames or less),\
	// and ULTRA_ACCURATE, just slide into place
	//
	const Coord3D* pos =  obj->getPosition();
	Coord3D dirToApplyForce = *obj->getUnitDirectionVector2D();

//DEBUG_ASSERTLOG(!getFlag(ULTRA_ACCURATE),("thresh %f %f (%f %f)",
//fabs(goalPos.y - pos->y),fabs(goalPos.x - pos->x),
//fabs(goalPos.y - pos->y)/goalSpeed,fabs(goalPos.x - pos->x)/goalSpeed));
	if (getFlag(ULTRA_ACCURATE) &&
				fabs(goalPos.y - pos->y) <= goalSpeed * m_template->m_ultraAccurateSlideIntoPlaceFactor &&
				fabs(goalPos.x - pos->x) <= goalSpeed * m_template->m_ultraAccurateSlideIntoPlaceFactor)
	{
		// don't turn, just slide in the right direction
		physics->setTurning(TURN_NONE);
		dirToApplyForce.x = goalPos.x - pos->x;
		dirToApplyForce.y = goalPos.y - pos->y;
		dirToApplyForce.z = 0.0f;
		dirToApplyForce.normalize();
	}
	else
	{
		PhysicsTurningType rotating = rotateTowardsPosition(obj, goalPos);
		physics->setTurning(rotating);
		if ((getAppearance() == LOCO_WINGS || getAppearance() == LOCO_GIANT_BIRD))
			dirToApplyForce = *obj->getUnitDirectionVector2D();
	}

	if (!getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
	{
		Real slowDownDist = calcSlowDownDist(actualSpeed, getMinSpeed(), getBraking());
		if (slowDownTestDistance(onPathDistToGoal, actualSpeed) < slowDownDist)
		{
			goalSpeed = getMinSpeed();
		}
		goalSpeed = clampStepToGoal(goalSpeed, onPathDistToGoal);
	}

	//
	// Maintain goal speed
	//
	advanceRetailScalarSpeed(obj, goalSpeed);
	Real speedDelta = goalSpeed - actualSpeed;
	if (speedDelta != 0.0f)
	{
		Real mass = physics->getMass();
		Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
		Real accelForce = mass * acceleration;

		/*
			don't accelerate/brake more than necessary. do a quick calc to
			see how much force we really need to achieve our goal speed...
		*/
		Real maxForceNeeded = mass * speedDelta;
		if (fabs(accelForce) > fabs(maxForceNeeded))
			accelForce = maxForceNeeded;

		Coord3D force;
		force.x = accelForce * dirToApplyForce.x;
		force.y = accelForce * dirToApplyForce.y;
		force.z = 0.0f;

		// apply forces to object
		physics->applyMotiveForce( &force );
	}

}


Bool Locomotor::carryCavalryThroughCorner(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real distToGoal,
	Real onPathDistToGoal, RotwkLocomotorRules::CavalryBend bend)
{
	if (!bend.cavalryAnchor || !bend.plainDestination || bend.commandedSpeed <= distToGoal)
		return FALSE;
	const std::optional<RotwkLocomotorRules::PathPoint> end =
		hordeStepThroughCorner(obj, *this, goalPos, bend.commandedSpeed);
	if (!end)
		return FALSE;
	const Coord3D& position = *obj->getPosition();
	const Coord3D stepEnd{end->x, end->y, position.z};
	Coord3D step{end->x - position.x, end->y - position.y, 0.0f};
	const Real chord = WWMath::SqrtfOrigin(sqr(step.x) + sqr(step.y));
	const Coord3D& velocity = *physics->getVelocity();
	bend.turn = stdAngleDiff(WWMath::Atan2Origin(step.y, step.x), obj->getOrientation());
	bend.holdsHeading = RotwkLocomotorRules::holdFirstStepHeading(WWMath::SqrtfOrigin(sqr(velocity.x) + sqr(velocity.y)),
		position.x, position.y, goalPos.x - position.x, goalPos.y - position.y);
	const Real goalSpeed = getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST) ? bend.commandedSpeed
		: std::min(bend.commandedSpeed, LogicRate::hordeAnchorBrakeSpeed(onPathDistToGoal, getBraking()));
	if (!RotwkLocomotorRules::carriesThroughBend(bend, goalSpeed, chord))
		return FALSE;

	const Real scalarBefore = m_retailScalarSpeed;
	physics->setTurning(rotateTowardsPosition(obj, stepEnd));
	m_retailScalarSpeed = bend.commandedSpeed;
	clearFinalBrakingCoast();
	setFlag(CARRIED_THROUGH_CORNER, TRUE);
	physics->scrubVelocity2D(0.0f);
	step.scale(physics->getMass());
	physics->applyMotiveForce(&step);
	updateRetailGait(obj, onPathDistToGoal, FALSE, scalarBefore);
	return TRUE;
}

void Locomotor::moveTowardsPositionHorde(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed,
	Bool leavesCorner)
{
	const Real SLIDE_IN_PLACE_DISTANCE = 0.1f;

	BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	Real maxSpeed = getMaxSpeedForCondition(bdt, obj);
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;

	const Coord3D* pos = obj->getPosition();
	Coord3D dirToApplyForce;
	dirToApplyForce.x = goalPos.x - pos->x;
	dirToApplyForce.y = goalPos.y - pos->y;
	dirToApplyForce.z = 0.0f;
	const Real distToGoal = dirToApplyForce.length();
	const Real desiredAngle = distToGoal >= SLIDE_IN_PLACE_DISTANCE
		? WWMath::Atan2Origin(dirToApplyForce.y, dirToApplyForce.x) : obj->getOrientation();
	const Real relAngle = stdAngleDiff(desiredAngle, obj->getOrientation());
	const HordeContain* horde = HordeContain::get(obj);
	const Bool cavalryHorde = horde && horde->usesCavalryStart();
	AIUpdateInterface* ai = obj->getAI();
	HordeAIUpdate* cavalryAI = cavalryHorde && ai && ai->getModuleNameKey() == NAMEKEY("HordeAIUpdate")
		? static_cast<HordeAIUpdate*>(ai) : nullptr;
	RotwkLocomotorRules::CavalryBend bend;
	const LocomotorSetType locomotorSet = ai ? ai->getCurLocomotorSetType() : LOCOMOTORSET_WANDER;
	bend.cavalryAnchor = cavalryAI && m_template->m_turnWhileMoving && horde->riderRanks().onlyRiders();
	bend.normalSet = locomotorSet == LOCOMOTORSET_NORMAL || locomotorSet == LOCOMOTORSET_NORMAL_UPGRADED;
	bend.plainDestination = cavalryAI && cavalryAI->isMovingToPlainDestination();
	bend.charging = isChargeApproach() || (cavalryAI && cavalryAI->isCharging());
	bend.reforming = cavalryAI && cavalryAI->isCavalryReforming();
	bend.combined = obj->isKindOf(KINDOF_COMBO_HORDE);
	bend.turn = relAngle;
	bend.turnRate = getMaxTurnRate(bdt);
	bend.maxTurnWithoutReform = m_template->m_maxTurnWithoutReform;
	bend.speed = m_retailScalarSpeed;
	bend.commandedSpeed = desiredSpeed;
	bend.leavesCorner = leavesCorner;
	const Bool firstStepOfMarch = cavalryAI && cavalryAI->takeMarchStep();
	if (carryCavalryThroughCorner(obj, physics, goalPos, distToGoal, onPathDistToGoal, bend))
		return;
	if (m_retailScalarSpeed <= 0.25f * maxSpeed && cavalryHorde)
	{
		const Bool pacingReform = cavalryAI && cavalryAI->isCavalryReforming();
		const Bool charging = cavalryAI && cavalryAI->isCharging();
		const Bool headingAligned = HordeLayout::isRiderHeadingAligned(relAngle);
		const Coord3D& velocity = *physics->getVelocity();
		const Bool fromRest = m_retailScalarSpeed == 0.0f && velocity.x == 0.0f && velocity.y == 0.0f;
		if (pacingReform || !headingAligned || (!charging && !horde->isHeadingAligned(desiredAngle)))
			desiredSpeed *= RotwkLocomotorRules::cavalryCreepShare(bend.plainDestination && !bend.charging, fromRest, headingAligned);
	}

	if (distToGoal < SLIDE_IN_PLACE_DISTANCE)
	{
		dirToApplyForce = *obj->getUnitDirectionVector2D();
		updateRetailTurnConditions(obj, 0.0f);
	}
	else
	{
		dirToApplyForce.x /= distToGoal;
		dirToApplyForce.y /= distToGoal;
		const Coord3D& velocity = *physics->getVelocity();
		const Bool startingTurn = cavalryAI &&
			sqr(velocity.x) + sqr(velocity.y) < sqr(0.01f);
		Bool heldHeading = FALSE;
		if (RotwkLocomotorRules::hordeReformsForTurn(relAngle, m_template->m_maxTurnWithoutReform, onPathDistToGoal))
		{
			clearFinalBrakingCoast();
			obj->setOrientation(desiredAngle);
			physics->setTurning(TURN_NONE);
			updateRetailTurnConditions(obj, 0.0f);
			if (cavalryHorde)
			{
				if (m_retailScalarSpeed > 0.0f)
					m_retailScalarSpeed = 0.0f;
				physics->scrubVelocity2D(0.0f);
			}
			else
			{
				const Coord3D* vel = physics->getVelocity();
				const Real speed2D = WWMath::SqrtfOrigin(vel->x * vel->x + vel->y * vel->y);
				if (speed2D > 0.0f)
				{
					physics->scrubVelocity2D(0.0f);
					Coord3D alignedVel{dirToApplyForce.x * speed2D, dirToApplyForce.y * speed2D, 0.0f};
					physics->addVelocityTo(&alignedVel);
				}
			}
		}
		else if (m_template->m_turnWhileMoving)
		{
			const Bool plainCavalryMarch = cavalryAI && bend.plainDestination && !bend.charging;
			const Bool holdsOnSlant = RotwkLocomotorRules::mayHoldOnSlant(plainCavalryMarch, firstStepOfMarch);
			heldHeading = fabs(relAngle) <= m_template->m_maxTurnWithoutReform &&
				holdFirstStepHeading(obj, physics, goalPos, holdsOnSlant);
			bend.holdsHeading = heldHeading;
			if (!heldHeading)
				physics->setTurning(rotateTowardsPosition(obj, goalPos));
		}
		else
			updateRetailTurnConditions(obj, 0.0f);
		if (startingTurn)
			cavalryAI->delayCavalryRiders(relAngle, heldHeading);
	}

	const PathNode* last = ai && ai->getPath() ? ai->getPath()->getLastNode() : nullptr;
	const Bool finalPathSegment = ai && ai->getGoalObject() == nullptr &&
		ai->isDoingGroundMovement() && obj->getLayer() == LAYER_GROUND &&
		ai->getPathExtraDistance() == 0.0f &&
		last && last->getLayer() == LAYER_GROUND &&
		last->getPosition()->x == goalPos.x && last->getPosition()->y == goalPos.y;
	steerVelocity(obj, physics, dirToApplyForce, onPathDistToGoal, desiredSpeed, FALSE, FALSE, finalPathSegment, bend);
}

void Locomotor::locoUpdate_turnInPlace(Object* obj, Real goalAngle)
{
	if (!obj || !m_template)
		return;
	PhysicsBehavior* physics = obj->getPhysics();
	if (!physics)
		return;
	locoUpdate_maintainCurrentPosition(obj);
	if (physics->getIsStunned())
		return;
	const Real relAngle = stdAngleDiff(goalAngle, obj->getOrientation());
	const Real maxTurnRate = getMaxTurnRate(obj->getBodyModule()->getDamageState());
	updateRetailTurnConditions(obj, relAngle);
	Real amount = relAngle;
	PhysicsTurningType turn = TURN_NONE;
	if (amount > maxTurnRate)
	{
		amount = maxTurnRate;
		turn = TURN_POSITIVE;
	}
	else if (amount < -maxTurnRate)
	{
		amount = -maxTurnRate;
		turn = TURN_NEGATIVE;
	}
	physics->setTurning(turn);
	obj->setOrientation(normalizeAngle(obj->getOrientation() + amount));
}

Bool Locomotor::locoUpdate_moveTowardsFormationSlot(Object* obj, const Coord3D& goalPos, Real onPathDistToGoal,
	Real desiredSpeed, Bool backing, ObjectID backingSource, Bool settling, Bool directStep, Bool directRider,
	const HordeLayout::OpeningStep& opening)
{
	const Bool exactArrival = settling && directStep && !directRider;
	const Real SLIDE_IN_PLACE_DISTANCE = directRider ? 0.00001f : 0.1f;
	PhysicsBehavior* physics = obj->getPhysics();
	if (!physics)
		return FALSE;
	if (backing)
		physics->setTurning(TURN_NONE);
	setFlag(IS_BRAKING, false);
	obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_BRAKING));
	const Real maxSpeed = backing ? getBackingUpSpeed() : getMaxSpeedForCondition(
		obj->getBodyModule()->getDamageState(), obj);
	if (desiredSpeed > maxSpeed)
		desiredSpeed = maxSpeed;
	Coord3D dir;
	dir.x = goalPos.x - obj->getPosition()->x;
	dir.y = goalPos.y - obj->getPosition()->y;
	dir.z = 0.0f;
	const Real distToGoal = backing ? WWMath::SqrtfOrigin(dir.x * dir.x + dir.y * dir.y) : dir.length();
	const Bool inPlace = exactArrival ? distToGoal == 0.0f : distToGoal < SLIDE_IN_PLACE_DISTANCE;
	const Bool quietCorrection = HordeLayout::quietFootCorrection(exactArrival, distToGoal);
	if (inPlace)
	{
		dir = *obj->getUnitDirectionVector2D();
		physics->setTurning(TURN_NONE);
		updateRetailTurnConditions(obj, 0.0f);
	}
	else
	{
		dir.x /= distToGoal;
		dir.y /= distToGoal;
		if (backing)
		{
			const Object* source = backingSource != INVALID_ID ? TheGameLogic->findObjectByID(backingSource) : nullptr;
			const Coord3D& origin = *obj->getPosition();
			const Real facingDistance = 1000.0f;
			Coord3D face{origin.x - dir.x * facingDistance, origin.y - dir.y * facingDistance, origin.z};
			if (source && !source->isEffectivelyDead() && !source->isDestroyed())
			{
				const Coord3D& position = *source->getPosition();
				if (position.x != origin.x || position.y != origin.y)
					face = position;
			}
			if (!physics->getIsStunned())
				physics->setTurning(rotateTowardsPosition(obj, face));
			else
				updateRetailTurnConditions(obj, 0.0f);
		}
		else if (HordeLayout::facesOpeningStep(opening, HordeLayout::footDirectSlotStep(distToGoal, desiredSpeed)))
		{
			physics->setTurning(TURN_NONE);
			updateRetailTurnConditions(obj, 0.0f);
			obj->setOrientation(WWMath::Atan2Origin(dir.y, dir.x));
		}
		else if (!quietCorrection && RotwkLocomotorRules::shouldRotateTowardsFormationSlot(
			distToGoal, getMaxAcceleration(obj->getBodyModule()->getDamageState())))
		{
			const Real desiredAngle = WWMath::Atan2Origin(dir.y, dir.x);
			const Real relAngle = stdAngleDiff(desiredAngle, obj->getOrientation());
			const Real maxTurnRate = getMaxTurnRate(obj->getBodyModule()->getDamageState());
			updateRetailTurnConditions(obj, relAngle);
			Real amount = relAngle;
			PhysicsTurningType turn = TURN_NONE;
			if (amount > maxTurnRate)
			{
				amount = maxTurnRate;
				turn = TURN_POSITIVE;
			}
			else if (amount < -maxTurnRate)
			{
				amount = -maxTurnRate;
				turn = TURN_NEGATIVE;
			}
			physics->setTurning(turn);
			obj->setOrientation(normalizeAngle(obj->getOrientation() + amount));
			if (HordeLayout::waitsForFacing(settling, HordeLayout::isRiderHeadingAligned(relAngle), opening.openingPause))
				desiredSpeed = 0.0f;
		}
		else
		{
			physics->setTurning(TURN_NONE);
			updateRetailTurnConditions(obj, 0.0f);
		}
	}
	if (directStep)
	{
		const Real stepSpeed = inPlace ? 0.0f : HordeLayout::footDirectSlotStep(distToGoal, desiredSpeed);
		const Real scalarBefore = m_retailScalarSpeed;
		advanceRetailScalarSpeed(obj, stepSpeed);
		physics->scrubVelocity2D(0.0f);
		if (HordeLayout::placeFootOnSlot(exactArrival, distToGoal, stepSpeed))
		{
			Coord3D position{goalPos.x, goalPos.y, obj->getPosition()->z};
			obj->setPosition(&position);
		}
		else if (stepSpeed > 0.0f)
		{
			const Real scale = physics->getMass() * stepSpeed;
			Coord3D force{dir.x * scale, dir.y * scale, 0.0f};
			physics->applyMotiveForce(&force);
		}
		if (quietCorrection || (stepSpeed <= MIN_GAIT_SPEED && m_retailScalarSpeed <= MIN_GAIT_SPEED))
			clearRetailGait(obj);
		else
			updateRetailGait(obj, distToGoal, stepSpeed + MIN_GAIT_SPEED < scalarBefore, scalarBefore);
		return stepSpeed > 0.0f;
	}
	steerVelocity(obj, physics, dir, onPathDistToGoal, desiredSpeed, backing, TRUE);
	return FALSE;
}

void Locomotor::steerVelocity(Object* obj, PhysicsBehavior *physics, const Coord3D& dirToApplyForce, Real onPathDistToGoal,
	Real goalSpeed, Bool backing, Bool formationSlot, Bool finalPathSegment, const RotwkLocomotorRules::CavalryBend& bend)
{
	const BodyDamageType bdt = obj->getBodyModule()->getDamageState();
	const Coord3D* velocity = physics->getVelocity();
	const Real speedSquared = velocity->x * velocity->x + velocity->y * velocity->y;
	const Real actualSpeed = RotwkLocomotorRules::steeringSpeedAfterBend(bend,
		backing ? WWMath::SqrtfOrigin(speedSquared) : sqrtf(speedSquared));

	Bool hordeAnchorPlainBrake = FALSE;
	Bool hordeAnchorDiscreteBrake = FALSE;
	Bool hordeEntersAtPoint = FALSE;
	if (!getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST) && !backing && m_template->m_appearance == LOCO_HORDE)
	{
		const AIUpdateInterface* anchorAI = obj->getAI();
		const auto* hordeAI = anchorAI && anchorAI->getModuleNameKey() == NAMEKEY("HordeAIUpdate")
			? static_cast<const HordeAIUpdate*>(anchorAI) : nullptr;
		hordeAnchorPlainBrake = hordeAI && hordeAI->isMovingToPlainDestination();
		hordeEntersAtPoint = hordeAI && hordeAI->isEnteringAtPoint();
		const LocomotorSetType set = anchorAI ? anchorAI->getCurLocomotorSetType() : LOCOMOTORSET_WANDER;
		RotwkLocomotorRules::HordeAnchorDiscreteBrakingState brakeState;
		brakeState.isHordeAppearance = true;
		brakeState.noSlowDown = false;
		brakeState.backing = false;
		brakeState.formationSlot = formationSlot != FALSE;
		brakeState.plainDestination = hordeAnchorPlainBrake != FALSE;
		brakeState.bowApproach = hordeAI && hordeAI->isWalkingToBowRange();
		brakeState.finalPathSegment = finalPathSegment != FALSE;
		brakeState.normalSet = set == LOCOMOTORSET_NORMAL || set == LOCOMOTORSET_NORMAL_UPGRADED;
		brakeState.charging = hordeAI && hordeAI->isCharging();
		brakeState.chargeApproach = isChargeApproach() != FALSE;
		brakeState.braking = getBraking();
		hordeAnchorDiscreteBrake = RotwkLocomotorRules::usesHordeAnchorDiscreteBraking(brakeState);
	}
	if (!hordeAnchorDiscreteBrake && m_template->m_appearance == LOCO_HORDE)
		clearFinalBrakingCoast();
	if (hordeAnchorDiscreteBrake)
	{
		const Real braking = getBraking();
		const Real steps = WWMath::Ceil(actualSpeed / braking);
		const Bool slow = RotwkLocomotorRules::shouldBrakeFootMove(onPathDistToGoal, actualSpeed, braking, steps);
		goalSpeed = MeleeApproachRules::chargeStepSpeed(actualSpeed, goalSpeed, braking, slow,
			getFlag(FINAL_BRAKING_COAST));
		if (slow)
			setFlag(FINAL_BRAKING_COAST, TRUE);
		goalSpeed = std::min(goalSpeed, std::max(0.0f, onPathDistToGoal));
	}
	else if (hordeAnchorPlainBrake)
	{
		goalSpeed = std::min(goalSpeed, LogicRate::hordeAnchorBrakeSpeed(onPathDistToGoal, getBraking()));
		goalSpeed = std::min(goalSpeed, std::max(0.0f, onPathDistToGoal));
	}
	else if (!getFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST))
	{
		const Real minSpeed = (backing || formationSlot) ? 0.0f : getMinSpeed();
		const Real brakingFromSpeed = hordeEntersAtPoint ? getMaxSpeedForCondition(bdt, obj) : actualSpeed;
		const Real slowDownDist = calcSlowDownDist(brakingFromSpeed, minSpeed, getBraking());
		const Real brakingTestDistance = hordeEntersAtPoint
			? LogicRate::distanceAfterStep(onPathDistToGoal, brakingFromSpeed)
			: slowDownTestDistance(onPathDistToGoal, actualSpeed);
		if (brakingTestDistance < slowDownDist)
			goalSpeed = hordeEntersAtPoint ? std::max(minSpeed, getBraking()) : minSpeed;
		const Real arrivalSpeedSquared = 2.0f * getBraking() * onPathDistToGoal;
		const Real arrivalSpeed = backing ? WWMath::SqrtfOrigin(arrivalSpeedSquared) : sqrtf(arrivalSpeedSquared);
		if (goalSpeed > arrivalSpeed)
			goalSpeed = std::max(arrivalSpeed, minSpeed);
		goalSpeed = clampStepToGoal(goalSpeed, onPathDistToGoal);
	}

	if (RotwkLocomotorRules::keepsSpeedThroughBend(bend, goalSpeed))
	{
		Coord3D turned{dirToApplyForce.x * actualSpeed - velocity->x, dirToApplyForce.y * actualSpeed - velocity->y, 0.0f};
		physics->addVelocityTo(&turned);
	}

	Coord3D velocityDelta;
	const Real scalarBefore = m_retailScalarSpeed;
	advanceRetailScalarSpeed(obj, goalSpeed);
	velocityDelta.x = dirToApplyForce.x * goalSpeed - velocity->x;
	velocityDelta.y = dirToApplyForce.y * goalSpeed - velocity->y;
	velocityDelta.z = 0.0f;
	const Real deltaLength = backing ? WWMath::SqrtfOrigin(sqr(velocityDelta.x) + sqr(velocityDelta.y))
		: velocityDelta.length();
	if (RotwkLocomotorRules::shouldApplyMotiveForce(deltaLength, goalSpeed, formationSlot))
	{
		Coord3D force{0.0f, 0.0f, 0.0f};
		if (deltaLength > 0.0f)
		{
			const Real limit = goalSpeed > actualSpeed ? getMaxAcceleration(bdt) : getBraking();
			RotwkLocomotorRules::FinalAnchorStep finalStep;
			finalStep.plainFinalBrake = hordeAnchorDiscreteBrake && hordeAnchorPlainBrake;
			finalStep.distance = onPathDistToGoal;
			finalStep.speed = actualSpeed;
			finalStep.braking = getBraking();
			finalStep.speedAlongWay = velocity->x * dirToApplyForce.x + velocity->y * dirToApplyForce.y;
			const Real impulseScale = RotwkLocomotorRules::steeringImpulseScale(deltaLength, limit, finalStep);
			const Real scale = physics->getMass() * impulseScale;
			force.x = velocityDelta.x * scale;
			force.y = velocityDelta.y * scale;
		}
		physics->applyMotiveForce(&force);
	}
	if (goalSpeed <= MIN_GAIT_SPEED && m_retailScalarSpeed <= MIN_GAIT_SPEED)
		clearRetailGait(obj);
	else
		updateRetailGait(obj, onPathDistToGoal, backing || goalSpeed + MIN_GAIT_SPEED < scalarBefore, scalarBefore);
}

//-------------------------------------------------------------------------------------------------
/*
	return true if we can maintain the position without being called every frame (eg, we are
	resting on the ground), false if not (eg, we are hovering or circling)
*/
Bool Locomotor::locoUpdate_maintainCurrentPosition(Object* obj)
{
	if (getAppearance() != LOCO_HUGE_TWO_LEGS)
		m_rearApproachTarget = INVALID_ID;
	m_crushApproachTarget = INVALID_ID;
	setFlag(CARRIED_THROUGH_CORNER, FALSE);
	const Real scalarBefore = m_retailScalarSpeed;
	if (!getFlag(MAINTAIN_POS_IS_VALID))
	{
		m_maintainPos = *obj->getPosition();
		setFlag(MAINTAIN_POS_IS_VALID, true);
	}

	m_donutTimer = TheGameLogic->getFrame()+DONUT_TIME_DELAY_SECONDS*static_cast<float>(LOGICFRAMES_PER_SECOND);
	setFlag(IS_BRAKING, false);
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
	{
		DEBUG_CRASH(("you can only apply Locomotors to objects with Physics"));
		return TRUE;
	}
	if (obj->testStatus(OBJECT_STATUS_IS_ATTACKING))
		m_freeArrivalSpeed = 0.0f;
	const Bool maintainingFlight = m_template->m_appearance == LOCO_WINGS &&
		((obj->isKindOf(KINDOF_INERT) && !obj->isEffectivelyDead() &&
			getMinSpeed() > 0.0f && getPreferredHeight() > 0.0f) || (physics->isMotive() && obj->isAboveTerrain()));
	if (usesMountedPauseSpeed(obj, *this))
	{
		const AIUpdateInterface* ai = obj->getAI();
		m_retailScalarSpeed = RotwkLocomotorRules::mountedPauseSpeed(m_retailScalarSpeed,
			ai->hasLocomotorGoalPosition(), ai->isWaitingForPath());
	}
	else if (m_template->m_appearance != LOCO_THRUST && !maintainingFlight)
		m_retailScalarSpeed = std::max(0.0f, m_retailScalarSpeed - getBraking(obj));

#ifdef DEBUG_OBJECT_ID_EXISTS
//	DEBUG_ASSERTLOG(obj->getID() != TheObjectIDToDebug, ("locoUpdate_maintainCurrentPosition %f %f %f, speed %f (%f)",m_maintainPos.x,m_maintainPos.y,m_maintainPos.z,physics->getSpeed(),physics->getForwardSpeed2D()));
#endif

	if (m_template->m_appearance == LOCO_HORDE)
		physics->setTurning(TURN_NONE);
	if (getFlag(MOVING_BACKWARDS))
	{
		setFlag(MOVING_BACKWARDS, FALSE);
		obj->clearModelConditionState(MODELCONDITION_BACKING_UP);
	}
	updateRetailTurnConditions(obj, 0.0f);

	Bool requiresConstantCalling = TRUE;	// assume the worst.
	switch (m_template->m_appearance)
	{
		case LOCO_THRUST:
			maintainCurrentPositionThrust(obj, physics);
			requiresConstantCalling = TRUE;
			break;
		case LOCO_LEGS_TWO:
			maintainCurrentPositionLegs(obj, physics);
			requiresConstantCalling = FALSE;
			break;
		case LOCO_CLIMBER:
			maintainCurrentPositionLegs(obj, physics);
			requiresConstantCalling = FALSE;
			break;
		case LOCO_WHEELS_FOUR:
		case LOCO_MOTORCYCLE:
			maintainCurrentPositionWheels(obj, physics);
			requiresConstantCalling = FALSE;
			break;
		case LOCO_TREADS:
			maintainCurrentPositionTreads(obj, physics);
			requiresConstantCalling = FALSE;
			break;
		case LOCO_HOVER:
			maintainCurrentPositionHover(obj, physics);
			requiresConstantCalling = TRUE;
			break;
		case LOCO_WINGS:
			maintainCurrentPositionWings(obj, physics);
			requiresConstantCalling = TRUE;
			break;
		case LOCO_OTHER:
		default:
			maintainCurrentPositionOther(obj, physics);
			requiresConstantCalling = TRUE;
			break;
	}

	if (m_retailWasRunning && m_retailScalarSpeed > MIN_GAIT_SPEED &&
		(m_template->m_appearance == LOCO_WHEELS_FOUR ||
			m_template->m_appearance == LOCO_MOTORCYCLE ||
			m_template->m_appearance == LOCO_HORDE))
	{
		updateRetailGait(obj, 0.0f, TRUE, scalarBefore);
		obj->setModelConditionState(MODELCONDITION_MOVING);
		requiresConstantCalling = TRUE;
	}
	else
	{
		const AIUpdateInterface* ai = obj->getAI();
		if (m_retailWasRunning && (!ai || !ai->isMoving() || obj->getLogicModelConditions().test(MODELCONDITION_DECELERATE)))
			obj->clearModelConditionState(MODELCONDITION_MOVING);
		clearRetailGait(obj);
	}
	if (m_retailScalarSpeed > 0.0f)
		requiresConstantCalling = TRUE;

	// but we do need to do this even if not moving, for hovering/Thrusting things.
	if (handleBehaviorZ(obj, physics, m_maintainPos))
		requiresConstantCalling = TRUE;

	return requiresConstantCalling;
}

//-------------------------------------------------------------------------------------------------
void Locomotor::maintainCurrentPositionThrust(Object* obj, PhysicsBehavior *physics)
{
	DEBUG_ASSERTCRASH(getFlag(MAINTAIN_POS_IS_VALID), ("invalid maintain pos"));
	/// @todo srj -- should these also use the "circling radius" stuff, like wings?
	moveTowardsPositionThrust(obj, physics, m_maintainPos, 0, getMinSpeed());
}

//-------------------------------------------------------------------------------------------------
void Locomotor::maintainCurrentPositionWings(Object* obj, PhysicsBehavior *physics)
{
	DEBUG_ASSERTCRASH(getFlag(MAINTAIN_POS_IS_VALID), ("invalid maintain pos"));
	physics->setTurning(TURN_NONE);
	const Bool ambientFlight = obj->isKindOf(KINDOF_INERT) &&
		!obj->isEffectivelyDead() && getMinSpeed() > 0.0f && getPreferredHeight() > 0.0f;
	if (ambientFlight || (physics->isMotive() && obj->isAboveTerrain()))
	{

			// aim for the spot on the opposite side of the circle.
		BodyDamageType bdt = obj->getBodyModule()->getDamageState();
		Real turnRadius = m_template->m_circlingRadius;
		if (turnRadius == 0.0f)
			turnRadius = calcMinTurnRadius(bdt, nullptr);

		// find the direction towards our "maintain pos"
		const Coord3D* pos = obj->getPosition();
		Real dx = m_maintainPos.x - pos->x;
		Real dy = m_maintainPos.y - pos->y;
		Real angleTowardMaintainPos =
				(isNearlyZero(dx) && isNearlyZero(dy)) ?
				obj->getOrientation() :
				WWMath::Atan2Origin(dy, dx);

		Real aimDir = (PI - PI/8);
		if (turnRadius < 0)
		{
			turnRadius = -turnRadius;
			aimDir = -aimDir;
		}
		angleTowardMaintainPos += aimDir;

		// project a spot "radius" dist away from it, in that dir
		Coord3D desiredPos = m_maintainPos;
		desiredPos.x += Cos(angleTowardMaintainPos) * turnRadius;
		desiredPos.y += Sin(angleTowardMaintainPos) * turnRadius;
		moveTowardsPositionWings(obj, physics, desiredPos, RotwkLocomotorRules::NO_GOAL_DISTANCE, getMinSpeed());
	}
}

//-------------------------------------------------------------------------------------------------
void Locomotor::maintainCurrentPositionHover(Object* obj, PhysicsBehavior *physics)
{
	physics->setTurning(TURN_NONE);
	if (physics->isMotive())	// no need to stop something that isn't moving.
	{
		DEBUG_ASSERTCRASH(m_template->m_minSpeed == 0.0f, ("HOVER should always have zero minSpeeds (otherwise, they WING)"));

		BodyDamageType bdt = obj->getBodyModule()->getDamageState();
		Real maxAcceleration = getMaxAcceleration(bdt);
		Real actualSpeed = physics->getForwardSpeed2D();
		//
		// Stop
		//
		Real minSpeed = max( 1.0E-10f, getMinSpeed() );
		Real speedDelta = minSpeed - actualSpeed;
		if (fabs(speedDelta) > minSpeed)
		{
			Real mass = physics->getMass();
			Real acceleration = (speedDelta > 0.0f) ? maxAcceleration : -getBraking();
			Real accelForce = mass * acceleration;

			/*
				don't accelerate/brake more than necessary. do a quick calc to
				see how much force we really need to achieve our goal speed...
			*/
			Real maxForceNeeded = mass * speedDelta;
			if (fabs(accelForce) > fabs(maxForceNeeded))
				accelForce = maxForceNeeded;

			const Coord3D *dir = obj->getUnitDirectionVector2D();

			Coord3D force;
			force.x = accelForce * dir->x;
			force.y = accelForce * dir->y;
			force.z = 0.0f;

			// apply forces to object
			physics->applyMotiveForce( &force );
		}
	}

}

//-------------------------------------------------------------------------------------------------
void Locomotor::maintainCurrentPositionOther(Object* obj, PhysicsBehavior *physics)
{

	physics->setTurning(TURN_NONE);
	if (physics->isMotive())	// no need to stop something that isn't moving.
	{
		physics->scrubVelocity2D(0); // stop.
	}

}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
LocomotorSet::LocomotorSet()
{
	m_locomotors.clear();
	m_validLocomotorSurfaces = 0;
	m_downhillOnly = FALSE;

}

//-------------------------------------------------------------------------------------------------
LocomotorSet::LocomotorSet(const LocomotorSet& that)
{
	DEBUG_CRASH(("unimplemented"));
}

//-------------------------------------------------------------------------------------------------
LocomotorSet& LocomotorSet::operator=(const LocomotorSet& that)
{
	if (this != &that)
	{
		DEBUG_CRASH(("unimplemented"));
	}
	return *this;
}

//-------------------------------------------------------------------------------------------------
LocomotorSet::~LocomotorSet()
{
	clear();
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void LocomotorSet::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void LocomotorSet::xfer( Xfer *xfer )
{
	// version
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// count of vector
	UnsignedShort count = m_locomotors.size();
	xfer->xferUnsignedShort( &count );

	// data
	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (LocomotorVector::iterator it = m_locomotors.begin(); it != m_locomotors.end(); ++it)
		{
			Locomotor* loco = *it;
			AsciiString name = loco->getTemplateName();
			xfer->xferAsciiString(&name);
			xfer->xferSnapshot(loco);
		}
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		// vector should be empty at this point
		if (m_locomotors.empty() == FALSE)
		{
			DEBUG_CRASH(( "LocomotorSet::xfer - vector is not empty, but should be" ));
			throw XFER_LIST_NOT_EMPTY;
		}

		for (UnsignedShort i = 0; i < count; ++i)
		{
			AsciiString name;
			xfer->xferAsciiString(&name);

			const LocomotorTemplate* lt = TheLocomotorStore->findLocomotorTemplate(NAMEKEY(name));
			if (lt == nullptr)
			{
				DEBUG_CRASH(( "LocomotorSet::xfer - template %s not found", name.str() ));
				throw XFER_UNKNOWN_STRING;
			}

			Locomotor* loco = TheLocomotorStore->newLocomotor(lt);
			xfer->xferSnapshot(loco);
			m_locomotors.push_back(loco);
		}
	}

	xfer->xferInt(&m_validLocomotorSurfaces);
	xfer->xferBool(&m_downhillOnly);

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void LocomotorSet::loadPostProcess()
{

}

//-------------------------------------------------------------------------------------------------
void LocomotorSet::xferSelfAndCurLocoPtr(Xfer *xfer, Locomotor** loco)
{
	xfer->xferSnapshot(this);

	if (xfer->getXferMode() == XFER_SAVE)
	{
		AsciiString name;
		if (*loco)
			name = (*loco)->getTemplateName();
		xfer->xferAsciiString(&name);
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		AsciiString name;
		xfer->xferAsciiString(&name);

		if (name.isEmpty())
		{
			*loco = nullptr;
		}
		else
		{
			for (size_t i = 0; i < m_locomotors.size(); ++i)
			{
				if (m_locomotors[i]->getTemplateName() == name)
				{
					*loco = m_locomotors[i];
					return;
				}
			}

			DEBUG_CRASH(( "LocomotorSet::xfer - template %s not found", name.str() ));
			throw XFER_UNKNOWN_STRING;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void LocomotorSet::clear()
{
	for (size_t i = 0; i < m_locomotors.size(); ++i)
	{
		deleteInstance(m_locomotors[i]);
	}
	m_locomotors.clear();
	m_validLocomotorSurfaces = 0;
	m_downhillOnly = FALSE;
}

//-------------------------------------------------------------------------------------------------
void LocomotorSet::addLocomotor(const LocomotorTemplate* lt)
{
	Locomotor* loco = TheLocomotorStore->newLocomotor(lt);
	if (loco)
	{
		m_locomotors.push_back(loco);
		m_validLocomotorSurfaces |= loco->getLegalSurfaces();
		if (loco->getIsDownhillOnly())
		{
			m_downhillOnly = TRUE;
		}
		else // Previous locos were gravity only, but this one isn't!
		{
			DEBUG_ASSERTCRASH(!m_downhillOnly,("LocomotorSet, YOU CAN NOT MIX DOWNHILL-ONLY LOCOMOTORS WITH NON-DOWNHILL-ONLY ONES."));
		}

	}
}

//-------------------------------------------------------------------------------------------------
Locomotor* LocomotorSet::findLocomotor(LocomotorSurfaceTypeMask t)
{
	for (LocomotorVector::iterator it = m_locomotors.begin(); it != m_locomotors.end(); ++it)
	{
		Locomotor* curLocomotor = *it;
		if (curLocomotor && (curLocomotor->getLegalSurfaces() & t))
			return curLocomotor;
	}
	return nullptr;
}

void Locomotor::stopScalingWall(Object* obj)
{
	if (!m_retailScalingWall)
		return;
	m_retailScalingWall = FALSE;
	if (obj)
		obj->clearModelConditionState(MODELCONDITION_CLIMBING);
}

Bool Locomotor::canScaleWalls(const Object* obj) const
{
	return scalesWalls() && obj && obj->isKindOf(KINDOF_CAN_CLIMB_WALLS) &&
		!obj->isKindOf(KINDOF_HORDE);
}

Bool Locomotor::stepRetailWallScale(Object* obj, PhysicsBehavior* physics, const Coord3D& goalPos, Real desiredSpeed)
{
	const PathfindLayerEnum layer = obj->getLayer();
	const Bool leavingWall = layer == LAYER_WALL && m_retailWallScaleTarget == LAYER_GROUND;
	if (desiredSpeed <= 0.0f || (layer != LAYER_GROUND && !leavingWall) ||
		obj->getContainedBy() || obj->isDisabledByType(DISABLED_HELD))
	{
		stopScalingWall(obj);
		return FALSE;
	}

	Coord3D pos = *obj->getPosition();
	const Coord3D& facing = *obj->getUnitDirectionVector2D();
	const Real probeDistance = std::min(desiredSpeed, 7.0f);
	const Coord3D probe = {pos.x + facing.x * probeDistance, pos.y + facing.y * probeDistance, pos.z};
	const Real verticalStep = 0.6f * desiredSpeed;
	auto* pathfinder = TheAI->pathfinder();

	Real wallTop;
	const Bool hasWall = pathfinder->getScalableWallHeightAt(probe, wallTop);
	const Bool enteringWallLayer = hasWall && layer == LAYER_GROUND && pathfinder->isPointOnWall(&probe);
	Bool vertical = FALSE;
	Bool arrived = FALSE;
	if (hasWall)
	{
		if (enteringWallLayer)
			wallTop = std::max(wallTop, pathfinder->getWallHeightAt(probe));
		if (pos.z < wallTop)
		{
			pos.z = std::min(pos.z + verticalStep, wallTop);
			vertical = TRUE;
		}
		else
		{
			pos.x = probe.x;
			pos.y = probe.y;
			if (enteringWallLayer)
			{
				pos.z = pathfinder->getWallHeightAt(probe);
				arrived = TRUE;
			}
		}
	}
	else
	{
		if (!m_retailScalingWall && !leavingWall)
			return FALSE;
		if (leavingWall && pathfinder->isPointOnWall(&probe))
		{
			stopScalingWall(obj);
			return FALSE;
		}

		const Real currentSurface = TheTerrainLogic->getLayerHeight(pos.x, pos.y, LAYER_GROUND);
		const Real sampledSurface = TheTerrainLogic->getLayerHeight(probe.x, probe.y, LAYER_GROUND);
		const Real descentAllowance = std::max(0.0f, currentSurface - sampledSurface + 0.1f);
		if (pos.z <= sampledSurface + descentAllowance)
		{
			if (leavingWall)
				obj->setLayer(LAYER_GROUND);
			stopScalingWall(obj);
			return FALSE;
		}

		pos.z -= verticalStep;
		if (pos.z <= sampledSurface + 1.0f)
		{
			pos.z = sampledSurface;
			arrived = TRUE;
		}
		vertical = TRUE;
	}

	m_retailScalingWall = TRUE;
	if (vertical)
		obj->setModelConditionState(MODELCONDITION_CLIMBING);
	else
		obj->clearModelConditionState(MODELCONDITION_CLIMBING);
	const Real dx = goalPos.x - pos.x;
	const Real dy = goalPos.y - pos.y;
	if (dx != 0.0f || dy != 0.0f)
		locoUpdate_moveTowardsAngle(obj, WWMath::Atan2Origin(dy, dx));
	physics->scrubVelocity2D(0.0f);
	physics->scrubVelocityZ(0.0f);
	Coord3D nullAccel;
	nullAccel.zero();
	physics->applyMotiveForce(&nullAccel);
	obj->setPosition(&pos);
	if (arrived)
	{
		obj->setLayer(hasWall ? LAYER_WALL : LAYER_GROUND);
		stopScalingWall(obj);
	}
	advanceRetailScalarSpeed(obj, vertical ? verticalStep : probeDistance);
	return TRUE;
}

Bool LocomotorSet::scalesWalls() const
{
	for (const Locomotor* locomotor : m_locomotors)
		if (locomotor && locomotor->scalesWalls())
			return TRUE;
	return FALSE;
}

Bool LocomotorSet::canScaleWalls(const Object* obj) const
{
	for (const Locomotor* locomotor : m_locomotors)
		if (locomotor && (locomotor->getLegalSurfaces() & LOCOMOTORSURFACE_OBSTACLE) && locomotor->canScaleWalls(obj))
			return TRUE;
	return FALSE;
}

namespace
{
using RetailRegistryDump::DecodedField;
using RetailRegistryDump::parserAddress;
using RetailRegistryDump::stored;

const RetailRegistryDump::Registration kDumpRotwk0(parserAddress(parseRotwkField<&INI::parseReal>), "custom:rotwk",
	[](const unsigned char* field, const void* userData, const unsigned char* object) { return RetailRegistryDump::decodeWith(parserAddress(INI::parseReal), field, userData, object); });
const RetailRegistryDump::Registration kDumpRotwk1(parserAddress(parseRotwkField<&INI::parseBool>), "custom:rotwk",
	[](const unsigned char* field, const void* userData, const unsigned char* object) { return RetailRegistryDump::decodeWith(parserAddress(INI::parseBool), field, userData, object); });
const RetailRegistryDump::Registration kDumpRotwk2(parserAddress(parseRotwkField<&INI::parseAngleReal>), "custom:rotwk",
	[](const unsigned char* field, const void* userData, const unsigned char* object) { return RetailRegistryDump::decodeWith(parserAddress(INI::parseAngleReal), field, userData, object); });
const RetailRegistryDump::Registration kDumpRotwk3(parserAddress(parseRotwkField<&INI::parsePercentToReal>), "custom:rotwk",
	[](const unsigned char* field, const void* userData, const unsigned char* object) { return RetailRegistryDump::decodeWith(parserAddress(INI::parsePercentToReal), field, userData, object); });
const RetailRegistryDump::Registration kDumpRotwk4(parserAddress(parseRotwkField<&INI::parseIndexList>), "custom:rotwk",
	[](const unsigned char* field, const void* userData, const unsigned char* object) { return RetailRegistryDump::decodeWith(parserAddress(INI::parseIndexList), field, userData, object); });
}
