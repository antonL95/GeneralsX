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

// FILE: Locomotor.h /////////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, Feb 2002
// Desc: Locomotor Descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/HordeFormation.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Override.h"
#include "Common/Snapshot.h"
#include "GameLogic/Damage.h"
#include "GameLogic/LocomotorSet.h"
#include "GameLogic/RotwkLocomotorRules.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class Locomotor;
class LocomotorTemplate;
class INI;
class PhysicsBehavior;
enum BodyDamageType CPP_11(: Int);
enum PhysicsTurningType CPP_11(: Int);

// if we ever re-enable jets circling for landing, we need this. so keep in around just in case. (srj)
#define NO_CIRCLE_FOR_LANDING

//-------------------------------------------------------------------------------------------------
enum LocomotorAppearance CPP_11(: Int)
{
	LOCO_LEGS_TWO,
	LOCO_WHEELS_FOUR,
	LOCO_TREADS,
	LOCO_HOVER,
	LOCO_THRUST,
	LOCO_WINGS,
	LOCO_CLIMBER,			// human climber - backs down cliffs.
	LOCO_OTHER,
	LOCO_MOTORCYCLE, // Added in Zero Hour

	LOCO_FOUR_LEGS_HUGE,
	LOCO_GIANT_BIRD,
	LOCO_HORDE,
	LOCO_HUGE_TWO_LEGS,
	LOCO_SHIP,

	LOCOMOTOR_APPEARANCE_COUNT
};

enum LocomotorPriority CPP_11(: Int)
{
	LOCO_MOVES_BACK,				// In a group, this one moves toward the back
	LOCO_MOVES_MIDDLE,			// In a group, this one stays in the middle
	LOCO_MOVES_FRONT,				// In a group, this one moves toward the front of the group

	LOCOMOTOR_PRIORITY_COUNT
};

#ifdef DEFINE_LOCO_APPEARANCE_NAMES
static const char *const TheLocomotorAppearanceNames[] =
{
	"TWO_LEGS",
	"FOUR_WHEELS",
	"TREADS",
	"HOVER",
	"THRUST",
	"WINGS",
	"CLIMBER",
	"OTHER",
	"MOTORCYCLE",

	"FOUR_LEGS_HUGE",
	"GIANT_BIRD",
	"HORDE",
	"HUGE_TWO_LEGS",
	"SHIP",
	nullptr
};
static_assert(ARRAY_SIZE(TheLocomotorAppearanceNames) == LOCOMOTOR_APPEARANCE_COUNT + 1, "Array size");
#endif

//-------------------------------------------------------------------------------------------------
enum LocomotorBehaviorZ CPP_11(: Int)
{
	Z_NO_Z_MOTIVE_FORCE,							// does whatever physics tells it, but has no z-force of its own.
	Z_SEA_LEVEL,											// keep at surface-of-water level
	Z_SURFACE_RELATIVE_HEIGHT,				// try to follow a specific height relative to terrain/water height
	Z_ABSOLUTE_HEIGHT,								// try follow a specific height regardless of terrain/water height
	Z_FIXED_SURFACE_RELATIVE_HEIGHT,		// stays fixed at surface-rel height, regardless of physics
	Z_FIXED_ABSOLUTE_HEIGHT,						// stays fixed at absolute height, regardless of physics
	Z_RELATIVE_TO_GROUND_AND_BUILDINGS,	// stays fixed at surface-rel height including buildings, regardless of physics
	Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER,	// try to follow a height relative to the highest layer.

	Z_FLOATING_Z,
	Z_SCALING_WALLS,

	LOCOMOTOR_BEHAVIOR_Z_COUNT
};

#ifdef DEFINE_LOCO_Z_NAMES
static const char *const TheLocomotorBehaviorZNames[] =
{
	"NO_Z_MOTIVE_FORCE",
	"SEA_LEVEL",
	"SURFACE_RELATIVE_HEIGHT",
	"ABSOLUTE_HEIGHT",
	"FIXED_SURFACE_RELATIVE_HEIGHT",
	"FIXED_ABSOLUTE_HEIGHT",
	"FIXED_RELATIVE_TO_GROUND_AND_BUILDINGS",
	"RELATIVE_TO_HIGHEST_LAYER",

	"FLOATING_Z",
	"SCALING_WALLS",
	nullptr
};
static_assert(ARRAY_SIZE(TheLocomotorBehaviorZNames) == LOCOMOTOR_BEHAVIOR_Z_COUNT + 1, "Array size");
#endif

//-------------------------------------------------------------------------------------------------
class LocomotorTemplate : public Overridable
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( LocomotorTemplate, "LocomotorTemplate"  )
	friend class Locomotor;
	friend class LocomotorStore;

public:

	LocomotorTemplate();

	/// field table for loading the values from an INI
	const FieldParse* getFieldParse() const;

	void friend_setName(const AsciiString& n) { m_name = n; }

	void validate();
	void applyRotwkSetSpeed(Real speedPerSecond);

	const AsciiString& getName() const { return m_name; }
	const LocomotorTemplate* getRotwkVariantBase() const { return m_rotwkVariantBase; }
	const RotwkLocomotorRules::Authored& getRotwkAuthored() const { return m_rotwk; }
	LocomotorSurfaceTypeMask getSurfaces() const { return m_surfaces; }
	Real getMaxSpeed() const { return m_maxSpeed; }
	Real getMinSpeed() const { return m_minSpeed; }
	Real getAcceleration() const { return m_acceleration; }
	Real getLift() const { return m_lift; }
	Real getLiftDamaged() const { return m_liftDamaged; }
	Real getBraking() const { return m_braking; }
	Real getMinTurnSpeed() const { return m_minTurnSpeed; }
	Real getPreferredHeight() const { return m_preferredHeight; }
	Real getPreferredAttackHeight() const { return m_preferredAttackHeight; }
	Real getPreferredHeightDamping() const { return m_preferredHeightDamping; }
	Real getCirclingRadius() const { return m_circlingRadius; }
	Real getSpeedLimitZ() const { return m_speedLimitZ; }
	Real getMaxThrustAngle() const { return m_maxThrustAngle; }
	LocomotorBehaviorZ getBehaviorZ() const { return m_behaviorZ; }
	LocomotorAppearance getAppearance() const { return m_appearance; }
	Real getAccelPitchLimit() const { return m_accelPitchLimit; }
	Real getBounceKick() const { return m_bounceKick; }
	Real getPitchStiffness() const { return m_pitchStiffness; }
	Real getRollStiffness() const { return m_rollStiffness; }
	Real getPitchDamping() const { return m_pitchDamping; }
	Real getRollDamping() const { return m_rollDamping; }
	Real getPitchByZVelCoef() const { return m_pitchByZVelCoef; }
	Real getForwardVelCoef() const { return m_forwardVelCoef; }
	Real getLateralVelCoef() const { return m_lateralVelCoef; }
	Real getForwardAccelCoef() const { return m_forwardAccelCoef; }
	Real getLateralAccelCoef() const { return m_lateralAccelCoef; }
	Real getUniformAxialDamping() const { return m_uniformAxialDamping; }
	Real getTurnPivotOffset() const { return m_turnPivotOffset; }
	Int getAirborneTargetingHeight() const { return m_airborneTargetingHeight; }
	Real getCloseEnoughDist() const { return m_closeEnoughDist; }
	Bool isCloseEnoughDist3D() const { return m_isCloseEnoughDist3D; }
	Real getSlideIntoPlaceTime() const { return m_ultraAccurateSlideIntoPlaceFactor; }
	Bool getLocomotorWorksWhenDead() const { return m_locomotorWorksWhenDead; }
	Bool getAllowMotiveForceWhileAirborne() const { return m_allowMotiveForceWhileAirborne; }
	Bool getApply2DFrictionWhenAirborne() const { return m_apply2DFrictionWhenAirborne; }
	Bool getDownhillOnly() const { return m_downhillOnly; }
	Bool getStickToGround() const { return m_stickToGround; }
	Int getCanMoveBackward() const { return m_canMoveBackward; }
	Bool hasSuspension() const { return m_hasSuspension; }
	Real getMaximumWheelExtension() const { return m_maximumWheelExtension; }
	Real getMaximumWheelCompression() const { return m_maximumWheelCompression; }
	Real getWheelTurnAngle() const { return m_wheelTurnAngle; }
	Real getWanderWidthFactor() const { return m_wanderWidthFactor; }
	Real getWanderLengthFactor() const { return m_wanderLengthFactor; }
	Real getWanderAboutPointRadius() const { return m_wanderAboutPointRadius; }
	Real getRudderCorrectionDegree() const { return m_rudderCorrectionDegree; }
	Real getRudderCorrectionRate() const { return m_rudderCorrectionRate; }
	Real getElevatorCorrectionDegree() const { return m_elevatorCorrectionDegree; }
	Real getElevatorCorrectionRate() const { return m_elevatorCorrectionRate; }
	Real getAeleronCorrectionDegree() const { return m_aeleronCorrectionDegree; }
	Real getAeleronCorrectionRate() const { return m_aeleronCorrectionRate; }
	Real getSwoopStandoffRadius() const { return m_swoopStandoffRadius; }
	Real getSwoopStandoffHeight() const { return m_swoopStandoffHeight; }
	Real getSwoopTerminalVelocity() const { return m_swoopTerminalVelocity; }
	Real getSwoopAccelerationRate() const { return m_swoopAccelerationRate; }
	Real getLookAheadMult() const { return m_lookAheadMult; }
	Bool getNonDirtyTransform() const { return m_nonDirtyTransform; }
	Real getSlowTurnRadius() const { return m_slowTurnRadius; }
	Real getFastTurnRadius() const { return m_fastTurnRadius; }
	Bool getWaitForFormation() const { return m_waitForFormation; }
	Real getMaxTurnWithoutReform() const { return m_maxTurnWithoutReform; }
	Bool getTurnWhileMoving() const { return m_turnWhileMoving; }

	static void parseRotwkSpeedDamaged(INI* ini, void* instance, void* store, const void* userData);
	static void parseRotwkMinSpeed(INI* ini, void* instance, void* store, const void* userData);
	static void parseRotwkMinTurnSpeed(INI* ini, void* instance, void* store, const void* userData);
	static void parseRotwkAcceleration(INI* ini, void* instance, void* store, const void* userData);
	static void parseRotwkBraking(INI* ini, void* instance, void* store, const void* userData);
	static void parseRotwkTurnTime(INI* ini, void* instance, void* store, const void* userData);
	static void parseRotwkTurnTimeDamaged(INI* ini, void* instance, void* store, const void* userData);
	static void parseRotwkLift(INI* ini, void* instance, void* store, const void* userData);
	static void parseRotwkLiftDamaged(INI* ini, void* instance, void* store, const void* userData);
	static void parseCanMoveBackwards(INI* ini, void* instance, void* store, const void* userData);

private:

	/// TheSuperHackers @info Speeds authored in INI are understated by the forward speed the Locomotor measures
	/// itself with, which is what made objects move faster on diagonal headings than on axis aligned ones.
	/// These accessors hand out the authored speed compensated for that, in world distance per logic frame.
	Real getActualMaxSpeed() const;
	Real getActualMaxSpeedDamaged() const;
	Real getActualMinSpeed() const;
	Real getActualMinTurnSpeed() const;

	/**
		Units check:

		-- Velocity:			dist/frame
		-- Acceleration:	dist/(frame*frame)
		-- Forces:				(mass*dist)/(frame*frame)
	*/
	AsciiString								m_name;
	LocomotorSurfaceTypeMask	m_surfaces;							///< flags indicating the kinds of surfaces we can use
	Real											m_maxSpeed;							///< max speed
	Real											m_maxSpeedDamaged;			///< max speed when "damaged"
	Real											m_minSpeed;							///< we should never brake past this
	Real											m_maxTurnRate;					///< max rate at which we can turn, in rads/frame
	Real											m_maxTurnRateDamaged;		///< max turn rate when "damaged"
	Real											m_acceleration;					///< max acceleration
	Real											m_accelerationDamaged;	///< max acceleration when damaged
	Real											m_lift;									///< max lifting acceleration (flying objects only)
	Real											m_liftDamaged;					///< max lift when damaged
	Real											m_braking;							///< max braking (deceleration)
	Real											m_minTurnSpeed;					///< we must be going >= this speed in order to turn
	Real											m_preferredHeight;			///< our preferred height (if flying)
	Real m_preferredAttackHeight = 0.0f;
	Real											m_preferredHeightDamping;		///< how aggressively to adjust to preferred height: 1.0 = very much so, 0.1 = gradually, etc
	Real											m_circlingRadius;				///< for flying things, the radius at which they circle their "maintain" destination. (pos = cw, neg = ccw, 0 = smallest possible)
	Real											m_speedLimitZ;					///< try to avoid going up or down at more than this speed, if possible
	Real											m_extra2DFriction;			///< extra 2dfriction to apply (via Physics)
	Real											m_maxThrustAngle;				///< THRUST locos only: how much we deflect our thrust angle
	LocomotorBehaviorZ				m_behaviorZ;						///< z-axis behavior
	LocomotorAppearance				m_appearance;						///< how we should diddle the Drawable to imitate this motion
	LocomotorPriority					m_movePriority;					///< Where we move - front, middle, back.

	Real											m_accelPitchLimit;			///< Maximum amount we will pitch up  under acceleration (including recoil.)
	Real											m_decelPitchLimit;			///< Maximum amount we will pitch down under deceleration (including recoil.)
	Real											m_bounceKick;						///< How much simulating rough terrain "bounces" a wheel up.
	Real											m_pitchStiffness;				///< How stiff the springs are forward & back.
	Real											m_rollStiffness;				///< How stiff the springs are side to side.
	Real											m_pitchDamping;					///< How good the shock absorbers are.
	Real											m_rollDamping;					///< How good the shock absorbers are.
	Real											m_pitchByZVelCoef;			///< How much we pitch in response to z-speed.
	Real											m_thrustRoll;						///< Thrust roll around X axis
	Real											m_wobbleRate;						///< how fast thrust things "wobble"
	Real											m_minWobble;						///< how much thrust things "wobble"
	Real											m_maxWobble;						///< how much thrust things "wobble"
	Real											m_forwardVelCoef;				///< How much we pitch in response to speed.
	Real											m_lateralVelCoef;				///< How much we roll in response to speed.
	Real											m_forwardAccelCoef;			///< How much we pitch in response to acceleration.
	Real											m_lateralAccelCoef;			///< How much we roll in response to acceleration.
	Real											m_uniformAxialDamping;	///< For Attenuating the pitch and roll rates
	Real											m_turnPivotOffset;			///< should we pivot around noncenter? (-1.0 = rear, 0.0 = center, 1.0 = front)
	Int												m_airborneTargetingHeight;	///< The height transition at witch I should mark myself as a AA target.

	Real											m_closeEnoughDist;			///< How close we have to approach the end of a path before stopping
	Bool											m_isCloseEnoughDist3D;	///< And is that calculation 3D, for very rare cases that need to move straight down.
	Real											m_ultraAccurateSlideIntoPlaceFactor;			///< how much we can fudge turning when ultra-accurate

	Bool											m_locomotorWorksWhenDead;	///< should locomotor continue working even when object is "dead"?
	Bool											m_allowMotiveForceWhileAirborne;	///< can we apply motive when airborne?
	Bool											m_apply2DFrictionWhenAirborne;	// apply "2d friction" even when airborne... useful for realistic-looking movement
	Bool											m_downhillOnly;	// pinewood derby, moves only by gravity pulling downhill
	Bool											m_stickToGround;				// if true, can't leave ground
	Int											m_canMoveBackward;
	Bool											m_hasSuspension;				///< If true, calculate 4 wheel independent suspension values.
	Real											m_maximumWheelExtension; ///< Maximum distance wheels can move down.  (negative value)
	Real											m_maximumWheelCompression; ///< Maximum distance wheels can move up.  (positive value)
	Real											m_wheelTurnAngle;				///< How far the front wheels can turn.

	// Fields for wander locomotor
	Real											m_wanderWidthFactor;
	Real											m_wanderLengthFactor;
	Real											m_wanderAboutPointRadius;


	Real											m_rudderCorrectionDegree;
	Real											m_rudderCorrectionRate;
	Real											m_elevatorCorrectionDegree;
	Real											m_elevatorCorrectionRate;
	Real m_aeleronCorrectionDegree = 0.0f;
	Real m_aeleronCorrectionRate = 0.0f;

	RotwkLocomotorRules::Authored	m_rotwk;
	const LocomotorTemplate* m_rotwkVariantBase = nullptr;
	Real m_rotwkVariantSpeed = 0.0f;
	Real m_swoopStandoffRadius = 0.0f;
	Real m_swoopStandoffHeight = 0.0f;
	Real m_swoopTerminalVelocity = 0.0f;
	Real m_swoopAccelerationRate = 0.0f;
	Real m_lookAheadMult = 1.0f;
	Bool m_nonDirtyTransform = FALSE;
	Real m_slowTurnRadius = 0.0f;
	Real m_fastTurnRadius = 20.0f;
	Bool											m_waitForFormation;
	Real											m_maxTurnWithoutReform;
	Bool											m_turnWhileMoving;
};

typedef OVERRIDE<LocomotorTemplate> LocomotorTemplateOverride;

// ---------------------------------------------------------
class Locomotor : public MemoryPoolObject, public Snapshot
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(Locomotor, "Locomotor" )

	friend class LocomotorStore;

public:

	void setPhysicsOptions(Object* obj);

	Bool locoUpdate_moveTowardsFormationSlot(Object* obj, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed,
		Bool backing = FALSE, ObjectID backingSource = INVALID_ID, Bool settling = FALSE, Bool directStep = FALSE,
		Bool directRider = FALSE, const HordeLayout::OpeningStep& opening = {});
	void locoUpdate_turnInPlace(Object* obj, Real goalAngle);
	void locoUpdate_moveTowardsPosition(Object* obj, const Coord3D& goalPos,
		Real onPathDistToGoal, Real desiredSpeed, Bool *blocked);
	void locoUpdate_moveTowardsAngle(Object* obj, Real angle);
	/**
		Kill any current (2D) velocity (but stay at current position, or as close as possible)

		return true if we can maintain the position without being called every frame (eg, we are
		resting on the ground), false if not (eg, we are hovering or circling)
	*/
	Bool locoUpdate_maintainCurrentPosition(Object* obj);

	Real getMaxSpeedForCondition(BodyDamageType condition, const Object* obj = nullptr) const;
	Real getMaxSpeedForConditionFrom(const LocomotorTemplate& source, BodyDamageType condition, const Object* obj) const;
	static Real crewScale(const LocomotorTemplate& source, const Object* obj);
	Real getBackingUpSpeed() const;
	Bool participatesInGroupFormation() const { return m_template->m_rotwk.formationPriority != RotwkLocomotorRules::NO_FORMATION_PRIORITY; }
	Int getFormationPriority() const { return m_template->m_rotwk.formationPriority; }
	Real getTurnThresholdHighSpeed() const { return m_template->m_rotwk.turnThresholdHighSpeed; }
	Real getSlowTurnRadius() const { return m_template->m_slowTurnRadius; }
	Real getFastTurnRadius() const { return m_template->m_fastTurnRadius; }
	Real getRetailScalarSpeed() const { return m_retailScalarSpeed; }
	Real getFreeRestartSpeed(const Object* obj) const;
	void setRetailShortTurnSegment(Bool shortTurnSegment) { m_retailShortTurnSegment = shortTurnSegment; }
	Bool usesFloatingZ() const { return m_template->m_behaviorZ == Z_FLOATING_Z; }
	Bool getFloatingGoalHeight(UnsignedInt movedFrame, Real& height) const
	{
		if (m_floatingGoalFrame != movedFrame)
			return FALSE;
		height = m_floatingGoalHeight;
		return TRUE;
	}
	Real getMaxOverlappedHeight() const { return m_template->m_rotwk.maxOverlappedHeight; }
	Bool scalesWalls() const { return m_template->m_rotwk.scalesWalls; }
	Bool canScaleWalls(const Object* obj) const;
	Bool isScalingWall() const { return m_retailScalingWall; }
	void setRetailWallScaleTarget(PathfindLayerEnum layer) { m_retailWallScaleTarget = layer; }
	void stopScalingWall(Object* obj);
	Bool usesTerrainSmoothing() const { return m_template->m_rotwk.useTerrainSmoothing; }
	Real getMaxTurnRate(BodyDamageType condition) const;  ///< get max turning rate given condition
	Real getMaxAcceleration(BodyDamageType condition, const Object* obj = nullptr) const;  ///< get acceleration given condition
	Real getMaxLift(BodyDamageType condition) const;  ///< get acceleration given condition
	Real getBraking(const Object* obj = nullptr) const;  ///< get braking given condition

	Real getPreferredAttackHeight() const { return m_template->m_preferredAttackHeight; }
	Real getLookAheadMult() const { return m_template->m_lookAheadMult; }
	Bool getNonDirtyTransform() const { return m_template->m_nonDirtyTransform; }
	Real getPreferredHeight() const { return m_preferredHeight;} ///< Just return preferredheight, no damage consideration
	void restorePreferredHeightFromTemplate() { m_preferredHeight = m_template->m_preferredHeight; };
	Real getPreferredHeightDamping() const { return m_preferredHeightDamping;}
	LocomotorAppearance getAppearance() const { return m_template->m_appearance; }
	const LocomotorTemplate* getTemplate() const { return m_template; }
	LocomotorPriority getMovePriority() const { return m_template->m_movePriority; }
	LocomotorSurfaceTypeMask getLegalSurfaces() const { return m_template->m_surfaces; }

	AsciiString getTemplateName() const { return m_template->m_name;}
	Real getMinSpeed() const;
	Real getMinTurnSpeed() const;
	Real getAccelPitchLimit() const { return m_template->m_accelPitchLimit;}	///< Maximum amount we will pitch up or down under acceleration (including recoil.)
	Real getDecelPitchLimit() const { return m_template->m_decelPitchLimit;}	///< Maximum amount we will pitch down under deceleration (including recoil.)
	Real getBounceKick() const { return m_template->m_bounceKick;}						///< How much simulating rough terrain "bounces" a wheel up.
	Real getPitchStiffness() const { return m_template->m_pitchStiffness;}			///< How stiff the springs are forward & back.
	Real getRollStiffness() const { return m_template->m_rollStiffness;}				///< How stiff the springs are side to side.
	Real getPitchDamping() const { return m_template->m_pitchDamping;}	///< How good the shock absorbers are.
	Real getRollDamping() const { return m_template->m_rollDamping;}	///< How good the shock absorbers are.
	Real getPitchByZVelCoef() const { return m_template->m_pitchByZVelCoef;}		///< How much we pitch in response to speed.
	Real getThrustRoll() const { return m_template->m_thrustRoll; }  ///< Thrust roll
	Real getWobbleRate() const { return m_template->m_wobbleRate; }  ///< how fast thrust things "wobble"
	Real getMaxWobble() const { return m_template->m_maxWobble; }  ///< how much thrust things "wobble"
	Real getMinWobble() const { return m_template->m_minWobble; }  ///< how much thrust things "wobble"

	Real getForwardVelCoef() const { return m_template->m_forwardVelCoef;}		///< How much we pitch in response to speed.
	Real getLateralVelCoef() const { return m_template->m_lateralVelCoef;}			///< How much we roll in response to speed.
	Real getForwardAccelCoef() const { return m_template->m_forwardAccelCoef;}		///< How much we pitch in response to acceleration.
	Real getLateralAccelCoef() const { return m_template->m_lateralAccelCoef;}			///< How much we roll in response to acceleration.
	Real getUniformAxialDamping() const { return m_template->m_uniformAxialDamping;}			///< How much we roll in response to acceleration.
	Real getTurnPivotOffset() const { return m_template->m_turnPivotOffset;}
	Bool getApply2DFrictionWhenAirborne() const { return m_template->m_apply2DFrictionWhenAirborne; }
	Bool getSeaLevelHeight(Real x, Real y, Real& height) const;
	Bool getIsDownhillOnly() const { return m_template->m_downhillOnly; }
	Bool getAllowMotiveForceWhileAirborne() const { return m_template->m_allowMotiveForceWhileAirborne; }
	Int getAirborneTargetingHeight() const { return m_template->m_airborneTargetingHeight; }
	Bool getLocomotorWorksWhenDead() const { return m_template->m_locomotorWorksWhenDead; }
	Bool getStickToGround() const { return m_template->m_stickToGround; }
	Real getCloseEnoughDist() const { return m_closeEnoughDist; }
	Bool isCloseEnoughDist3D() const { return getFlag(IS_CLOSE_ENOUGH_DIST_3D); }
	Bool hasSuspension() const {return m_template->m_hasSuspension;}
	Bool canMoveBackwards() const { return m_template->m_canMoveBackward != 0; }
	Bool getWaitForFormation() const { return m_template->m_waitForFormation; }
	Real getMaxTurnWithoutReform() const { return m_template->m_maxTurnWithoutReform; }
	Real getMaxWheelExtension() const {return m_template->m_maximumWheelExtension;}
	Real getMaxWheelCompression() const {return m_template->m_maximumWheelCompression;}
	Real getWheelTurnAngle() const {return m_template->m_wheelTurnAngle;}


	Real getRudderCorrectionDegree()	  const { return m_template->m_rudderCorrectionDegree;}			///< How much we roll in response to acceleration.
	Real getRudderCorrectionRate()	    const { return m_template->m_rudderCorrectionRate;}			///< How much we roll in response to acceleration.
	Real getElevatorCorrectionDegree() const { return m_template->m_elevatorCorrectionDegree;}			///< How much we roll in response to acceleration.
	Real getElevatorCorrectionRate()	  const { return m_template->m_elevatorCorrectionRate;}			///< How much we roll in response to acceleration.


	Real getWanderWidthFactor() const {return m_template->m_wanderWidthFactor;}
	Real getWanderAboutPointRadius() const {return m_template->m_wanderAboutPointRadius;}
	Bool hasRetailChargeSpeed(BodyDamageType condition, const Object* object, const LocomotorTemplate* source = nullptr) const;
	Bool canChargeOnFoot(BodyDamageType condition) const;
	Bool isChargeApproach() const { return getFlag(CHARGE_APPROACH); }
	void setChargeApproach(Bool active);
	void beginChargeContactLeg();
	void clearFinalBrakingCoast() { setFlag(FINAL_BRAKING_COAST, FALSE); }
	Bool turnsAboutCenterToStrike(const Object* source) const;
	Bool hasRearMonsterReach(const Object* source, const Object* victim) const;
	Bool finishRearMonsterStep(Object* source, Object* victim);
	void endRearMonsterApproach();
	void beginMonsterStage(Object* source, Object* victim);
	Bool requestsMonsterContact() const { return getFlag(MONSTER_REQUEST); }
	Bool beginMonsterSwing(Object* source, Object* victim, Real error);
	Bool faceMonsterSwingTarget(Object* source, Object* victim);
	Bool isStagedMonsterMoving() const { return getFlag(MONSTER_STAGE) || requestsMonsterContact() || getFlag(MONSTER_CONTACT); }
	Bool hasStagedMonsterArrival() const { return getFlag(MONSTER_ARRIVED); }
	void clearRetailGait(Object* object);
	Real getBurningDeathRadius() const { return m_template->m_rotwk.burningDeathRadius; }
	Bool isBurningDeathCavalry() const { return m_template->m_rotwk.burningDeathIsCavalry; }

	Real calcMinTurnRadius(BodyDamageType condition, Real* timeToTravelThatDist) const;

	/// this is handy for doing things like forcing helicopters to crash realistically: cut their lift.
	void setMaxLift(Real lift) { m_maxLift = lift; }
	void setMaxSpeed(Real speed)
	{
		DEBUG_ASSERTCRASH(!(speed <= 0.0f && m_template->m_appearance == LOCO_THRUST), ("THRUST locos may not have zero speeds!"));
		m_maxSpeed = speed;
	}
	void setMaxSpeedToMinSpeed() { setMaxSpeed(m_template->m_minSpeed); }
	void setMaxAcceleration(Real accel) { m_maxAccel = accel; }
	void setMaxBraking(Real braking) { m_maxBraking = braking; }
	void setMaxTurnRate(Real turn) { m_maxTurnRate = turn; }
	void setAllowInvalidPosition(Bool allow) { setFlag(ALLOW_INVALID_POSITION, allow); }
	void setCloseEnoughDist( Real dist ) { m_closeEnoughDist = dist; }
	void setCloseEnoughDist3D( Bool setting ) { setFlag(IS_CLOSE_ENOUGH_DIST_3D, setting); }
	Bool isInvalidPositionAllowed() const { return getFlag( ALLOW_INVALID_POSITION ); }

	void setPreferredHeight( Real height ) { m_preferredHeight = height; }

#ifdef CIRCLE_FOR_LANDING
	/**
		if we are climbing/diving more than this, circle as needed rather
		than just diving or climbing directly. (only useful for Winged things)
	*/
	inline void setAltitudeChangeThresholdForCircling(Real a) { m_circleThresh = a; }
#endif

	/**
		when off (the default), things get to adjust their z-pos as their
		loco says (in particular, airborne things tend to try to fly at a preferred height).

		when on, they do their best to reach the specified zpos, even if it's not at their preferred height.
		this is used mainly for force missiles to swoop in on their target, and to force airplane takeoff/landing
		to go smoothly.
	*/
	void setUsePreciseZPos(Bool u) { setFlag(PRECISE_Z_POS, u); }

	/**
    when off (the default), units slow down as they approach their target.

    when on, units go full speed till the end, and may overshoot their target.
    this is useful mainly in some weird, temporary situations where we know we are
    going to follow this move with another one...	or for carbombs.
	*/
	void setNoSlowDownAsApproachingDest(Bool u) { setFlag(NO_SLOW_DOWN_AS_APPROACHING_DEST, u); }

	/**
    when off (the default), units do their normal stuff.

    when on, we cheat and make very precise motion, regardless of loco settings.
    this is accomplished by cranking up the unit's turning rate, friction, lift (for airborne things),
    and possibly other things. This is useful mainly when doing maneuvers where precision
    is VITAL, such as airplane takeoff/landing.

		For ground units, it also allows units to have a destination off of a pathfing grid.

	*/
	void setUltraAccurate(Bool u) { setFlag(ULTRA_ACCURATE, u); }
	Bool isUltraAccurate() const { return getFlag(ULTRA_ACCURATE); }

	Bool isMovingBackwards() const {return getFlag(MOVING_BACKWARDS);}

	void startMove(const Object* obj = nullptr);

protected:
	Real getMaxSpeedOverride() const;

	Real footApproachSpeed(Real goalSpeed, Real actualSpeed, Real distance);
	void moveTowardsPositionLegs(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	Bool moveFromRestToAttack(Object* obj, PhysicsBehavior* physics, Real desiredSpeed, ObjectID previousTarget);
	void moveRetailGroundTowardsPosition(Object* obj, PhysicsBehavior* physics, const Coord3D& goalPos, Real onPathDistToGoal,
		Real desiredSpeed, Bool travelTowardGoal, Bool useMountedTravelFloor = TRUE, Bool aimWheelsFromPivot = FALSE);
	void moveRetailBackwardsCapableWheels(Object* obj, PhysicsBehavior* physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionClimb(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionWheels(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionTreads(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionOther(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionHorde(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed,
		Bool leavesCorner);
	Bool carryCavalryThroughCorner(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real distToGoal,
		Real onPathDistToGoal, RotwkLocomotorRules::CavalryBend bend);
	Real getRetailTurnRadius(Real speed, Real maxSpeed) const;
	void steerVelocity(Object* obj, PhysicsBehavior *physics, const Coord3D& dirToApplyForce, Real onPathDistToGoal,
		Real goalSpeed, Bool backing = FALSE, Bool formationSlot = FALSE, Bool finalPathSegment = FALSE,
		const RotwkLocomotorRules::CavalryBend& bend = {});
	Real rotwkLegsTurnSlowdown(const Object* obj, const Coord3D& goalPos, Real angleCoeff, Real maxSpeed) const;
	void moveTowardsPositionHover(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionThrust(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);
	void moveTowardsPositionWings(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos, Real onPathDistToGoal, Real desiredSpeed);

	void maintainCurrentPositionThrust(Object* obj, PhysicsBehavior *physics);
	void maintainCurrentPositionOther(Object* obj, PhysicsBehavior *physics);
	void maintainCurrentPositionLegs(Object* obj, PhysicsBehavior *physics) { maintainCurrentPositionOther(obj, physics); }
	void maintainCurrentPositionWheels(Object* obj, PhysicsBehavior *physics) { maintainCurrentPositionOther(obj, physics); }
	void maintainCurrentPositionTreads(Object* obj, PhysicsBehavior *physics) { maintainCurrentPositionOther(obj, physics); }
	void maintainCurrentPositionHover(Object* obj, PhysicsBehavior *physics);
	void maintainCurrentPositionWings(Object* obj, PhysicsBehavior *physics);

	PhysicsTurningType rotateTowardsPosition(Object* obj, const Coord3D& goalPos, Real *relAngle=nullptr);
	PhysicsTurningType rotateAroundCenter(Object* obj, const Coord3D& goalPos, Real maxTurnRate, Real* relAngle);
	void updateRetailTurnConditions(Object* obj, Real requestedTurn) const;
	Bool holdFirstStepHeading(Object* obj, PhysicsBehavior* physics, const Coord3D& goalPos, Bool holdsOnSlant = FALSE);

	/*
		return true if we can maintain the position without being called every frame (eg, we are
		resting on the ground), false if not (eg, we are hovering or circling)
	*/
	Bool handleBehaviorZ(Object* obj, PhysicsBehavior *physics, const Coord3D& goalPos);
	PhysicsTurningType rotateObjAroundLocoPivot(Object* obj, const Coord3D& goalPos, Real maxTurnRate,
		Real* relAngle = nullptr, Bool translateAroundPivot = TRUE, std::optional<Real> bodyRadius = std::nullopt);

	Real getSurfaceHtAtPt(Real x, Real y);
	Real calcLiftToUseAtPt(Object* obj, PhysicsBehavior *physics, Real curZ, Real surfaceAtPt, Real preferredHeight);

	Bool fixInvalidPosition(Object* obj, PhysicsBehavior *physics);

protected:
	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
	void xferRetailBlocks(Xfer* xfer, Bool present);

protected:

	Locomotor(const LocomotorTemplate* tmpl);

	// Note, "Law of the Big Three" applies here
	//Locomotor(); -- nope, we don't have a default ctor. (srj)
	Locomotor(const Locomotor& that);
	Locomotor& operator=(const Locomotor& that);
	//~Locomotor();

private:

	//
	// Note: these values are saved in save files, so you MUST NOT REMOVE OR CHANGE
	// existing values!
	//
	enum LocoFlag
	{
		IS_BRAKING = 0,
		ALLOW_INVALID_POSITION,
		MAINTAIN_POS_IS_VALID,
		PRECISE_Z_POS,
		NO_SLOW_DOWN_AS_APPROACHING_DEST,
		OVER_WATER,					// To allow things to move slower/faster over water and do special effects
		ULTRA_ACCURATE,
		MOVING_BACKWARDS,				// If we are moving backwards.
		DOING_THREE_POINT_TURN,	// If we are doing a 3 pt turn.
		CLIMBING,								// If we are in the process of climbing.
		IS_CLOSE_ENOUGH_DIST_3D,
		OFFSET_INCREASING,
		CHARGE_APPROACH,
		CHARGE_COAST,
		CHARGE_CARRY,
		FINISH_REAR_STEP,
		FINAL_BRAKING_COAST,
		MONSTER_STAGE,
		MONSTER_REQUEST,
		MONSTER_CONTACT,
		MONSTER_ARRIVED,
		MONSTER_SWING,
		CARRIED_THROUGH_CORNER
	};

	Bool getFlag(LocoFlag f) const { return (m_flags & (1 << f)) != 0; }
	void setFlag(LocoFlag f, Bool b) { if (b) m_flags |= (1<<f); else m_flags &= ~(1<<f); }

	Bool moveStagedMonster(Object* source, PhysicsBehavior* physics, Real speed, ObjectID previous);
	void updateRetailGait(Object* object, Real distance, Bool braking, Real scalarBefore);
	void advanceRetailScalarSpeed(Object* object, Real goalSpeed);

	LocomotorTemplateOverride m_template;
	Coord3D			m_maintainPos;
	Coord3D			m_retailStartMovePos;
	Real				m_brakingFactor;
	Real				m_maxLift;
	Real				m_maxSpeed;
	Real				m_maxAccel;
	Real				m_maxBraking;
	Real				m_maxTurnRate;
	Real				m_closeEnoughDist;
#ifdef CIRCLE_FOR_LANDING
	Real				m_circleThresh;
#endif
	UnsignedInt	m_flags;
	Real				m_preferredHeight;
	Real				m_preferredHeightDamping;

	Real				m_angleOffset;
	Real				m_offsetIncrement;
	UnsignedInt m_donutTimer;				///< Frame time to keep units from doing the donut. jba.
	Bool m_retailWasRunning = FALSE;
	Real m_retailScalarSpeed = 0.0f;
	Real m_freeArrivalSpeed = 0.0f;
	ObjectID m_rearApproachTarget = INVALID_ID;
	ObjectID m_crushApproachTarget = INVALID_ID;
	Bool m_retailShortTurnSegment = FALSE;
	Bool m_retailScalingWall = FALSE;
	PathfindLayerEnum m_retailWallScaleTarget = LAYER_INVALID;
	Real m_floatingGoalHeight = 0.0f;
	UnsignedInt m_floatingGoalFrame = ~0u;

	Bool stepRetailWallScale(Object* obj, PhysicsBehavior* physics, const Coord3D& goalPos, Real desiredSpeed);
};

//-------------------------------------------------------------------------------------------------
/**
	The "store" used to hold all the LocomotorTemplates in existence. This is usually used when creating
	an Object, but can be used at any time after that. (It is explicitly
	OK to swap an Object's Locomotor out at any given time.)
*/
//-------------------------------------------------------------------------------------------------
class LocomotorStore : public SubsystemInterface
{
public:

	LocomotorStore();
	virtual ~LocomotorStore() override;

	virtual void init() override { };
	virtual void reset() override;
	virtual void update() override;

	/**
		Find the LocomotorTemplate with the given name. If no such LocomotorTemplate exists, return null.
	*/
	const LocomotorTemplate* findLocomotorTemplate(NameKeyType namekey) const;
	LocomotorTemplate* findLocomotorTemplate(NameKeyType namekey);

	const LocomotorTemplate* findOrCreateRotwkVariant(const AsciiString& locomotorName, Real speedPerSecond);

	Locomotor* newLocomotor(const LocomotorTemplate *tmpl) const
	{
		return newInstance(Locomotor)(tmpl);	// my, that was easy
	}

	// locoTemplate is who we're overriding
	LocomotorTemplate *newOverride(LocomotorTemplate *locoTemplate);


	typedef std::map< NameKeyType, LocomotorTemplate*, std::less<NameKeyType> > LocomotorTemplateMap;
	const LocomotorTemplateMap& getLocomotorTemplates() const { return m_locomotorTemplates; }

	static void parseLocomotorTemplateDefinition(INI* ini);

protected:

private:

	static void applyRotwkVariantSource(LocomotorTemplate* variant, const LocomotorTemplate* source);
	void refreshRotwkVariants(const LocomotorTemplate* base, const LocomotorTemplate* effective);

	LocomotorTemplateMap m_locomotorTemplates;

};

// EXTERNALS //////////////////////////////////////////////////////////////////////////////////////
extern LocomotorStore *TheLocomotorStore;
