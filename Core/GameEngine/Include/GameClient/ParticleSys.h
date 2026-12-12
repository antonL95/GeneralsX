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

// ParticleSys.h //////////////////////////////////////////////////////////////////////////////////
// Particle System type definitions
// Author: Michael S. Booth, November 2001
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <unordered_map>
#include "Common/AsciiString.h"
#include "Common/GameMemory.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"
#include "GameClient/ParticleMotion.h"
#include "Common/SubsystemInterface.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/ClientTime.h"

#include "WWMath/matrix3d.h"		///< @todo Replace with our own matrix library
#include "Common/STLTypedefs.h"

#include <array>
#include <span>
#include <utility>
#include <vector>


/// @todo Once the client framerate is decoupled, the frame counters within will have to become time-based

class Particle;
class ParticleSystem;
class ParticleSystemTemplate;
class ParticleSystemManager;
class Drawable;
class Object;
struct FieldParse;
class INI;
class DebugWindowDialog;		// really ParticleEditorDialog
class RenderInfoClass;			// ick

enum ParticleSystemID CPP_11(: Int)
{
	INVALID_PARTICLE_SYSTEM_ID = 0
};

constexpr UnsignedInt PARTICLE_HANDLE_BIT = 0x80000000u;

inline Bool isParticleHandle(ParticleSystemID id) { return (static_cast<UnsignedInt>(id) & PARTICLE_HANDLE_BIT) != 0; }

constexpr const UnsignedInt INVALID_VOLUME_PARTICLE_DEPTH = 0; //The volume depth is not initialized
constexpr const UnsignedInt DEFAULT_VOLUME_PARTICLE_DEPTH = 1; //The Default is not to do the volume thing!
constexpr const UnsignedInt MIN_VOLUME_PARTICLE_DEPTH = 2;
constexpr const UnsignedInt OPTIMUM_VOLUME_PARTICLE_DEPTH = 6;
constexpr const UnsignedInt MAX_VOLUME_PARTICLE_DEPTH = 16;

constexpr const Real DEFAULT_WIND_STRENGTH = 2.0f;
constexpr const Real DEFAULT_WIND_FULL_STRENGTH_DISTANCE = 75.0f;
constexpr const Real DEFAULT_WIND_ZERO_STRENGTH_DISTANCE = 200.0f;

// TheSuperHackers @info The X and Y angles are not necessary for particles because there are only 2 placement modes:
// Billboard (always facing camera) and Ground Aligned, which overwrite any rotations on the X and Y axis by design.
// Therefore particles can only be rotated on the Z axis. Zero Hour never had X and Y angles, but Generals did.
#define PARTICLE_USE_XY_ROTATION (0)

//--------------------------------------------------------------------------------------------------------------

enum { MAX_KEYFRAMES=8 };

struct Keyframe
{
	Real value;
	UnsignedInt frame;
};

struct RGBColorKeyframe
{
	RGBColor color;
	UnsignedInt frame;
};

enum ParticlePriorityType CPP_11(: Int)
{
	INVALID_PRIORITY = 0,
	PARTICLE_PRIORITY_LOWEST = 1,
//	FLUFF = PARTICLE_PRIORITY_LOWEST,		///< total and absolute fluff
//	DEBRIS,		///< debris related particles
//	NATURE,	///< neato effects we just might see in the world
//	WEAPON,		///< Weapons firing and flying in the air
//	DAMAGE,		///< taking damage/dying explosions
//	SPECIAL,	///< super special top priority like a superweapon

	WEAPON_EXPLOSION = PARTICLE_PRIORITY_LOWEST,
	SCORCHMARK,
	DUST_TRAIL,
	BUILDUP,
	DEBRIS_TRAIL,
	UNIT_DAMAGE_FX,
	DEATH_EXPLOSION,
	SEMI_CONSTANT,
	CONSTANT,
	WEAPON_TRAIL,
	AREA_EFFECT,
	CRITICAL,				///< super special top priority like a superweapon
	ALWAYS_RENDER,	///< used for logically important display (not just fluff), so must never be culled, regardless of particle cap, lod, etc
	// !!! *Noting* goes here ... special is the top priority !!!
	NUM_PARTICLE_PRIORITIES,
	PARTICLE_PRIORITY_HIGHEST = NUM_PARTICLE_PRIORITIES - 1,
};

/**
 * This structure is filled out and passed to the constructor of a Particle to initialize it
 */
class ParticleInfo : public Snapshot
{

public:

	ParticleInfo();

	Coord3D m_vel;															///< initial velocity
	Coord3D m_pos;															///< initial position
	Coord3D m_emitterPos;												///< position of the emitter
	Real m_velDamping;													///< velocity damping coefficient

#if PARTICLE_USE_XY_ROTATION
	Real m_angleX;															///< initial angle around X axis
	Real m_angleY;															///< initial angle around Y axis
#endif
	Real m_angleZ;															///< initial angle around Z axis
#if PARTICLE_USE_XY_ROTATION
	Real m_angularRateX;												///< initial angle around X axis
	Real m_angularRateY;												///< initial angle around Y axis
#endif
	Real m_angularRateZ;												///< initial angle around Z axis
	Real m_angularDamping;											///< angular velocity damping coefficient

	UnsignedInt m_lifetime;											///< lifetime of this particle

	Real m_size;																///< size of the particle
	Real m_sizeRate;														///< rate of change of size
	Real m_sizeRateDamping;											///< damping of size change rate
	Coord3D m_modelSize = {1.0f, 1.0f, 1.0f};
	Coord3D m_modelSizeRate = {};
	Coord3D m_modelSizeDamping = {1.0f, 1.0f, 1.0f};

	Keyframe m_alphaKey[ MAX_KEYFRAMES ];
	RGBColorKeyframe m_colorKey[ MAX_KEYFRAMES ];

	Real m_colorScale;													///< color "scaling" coefficient

	Real m_windRandomness;											///< multiplier for wind randomness per particle

	Bool m_particleUpTowardsEmitter;						///< if this is true, then the 0.0 Z rotation should actually
																							///< correspond to the direction of the emitter.

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

};


/**
 * An individual particle created by a ParticleSystem.
 * NOTE: Particles cannot exist without a parent particle system.
 */
class Particle : public MemoryPoolObject,
								 public ParticleInfo
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( Particle, "ParticlePool" )

public:

	Particle( ParticleSystem *system, const ParticleInfo *data );

	Bool update(); ///< update this particle's behavior - return false if dead

	void draw( Real timeScale, const ParticleWindPass *wind );
	void doWindMotion( Real timeScale, const ParticleWindPass &wind );

	void applyForce( const Coord3D *force );		///< add the given acceleration

	const Coord3D *getPosition() { return &m_pos; }
	Real getSize() { return m_size; }
	const Coord3D& getModelSize() const { return m_modelSize; }
	Real getAngle() { return m_angleZ; }
	Real getModelAngleX() const { return m_modelAngleX; }
	Real getModelAngleY() const { return m_modelAngleY; }
	void initializeFXRotation(const ParticleSystemTemplate &definition);
	Real getAlpha() { return m_alpha; }
	const RGBColor *getColor() { return &m_color; }
	void setColor( RGBColor *color ) { m_color = *color; }

	Bool isInvisible();										///< return true if this particle is invisible
	Bool isCulled () {return m_isCulled;}				///< return true if the particle falls off the edge of the screen
	void setIsCulled (Bool enable) { m_isCulled = enable;}		///< set particle to not visible because it's outside view frustum

	void controlParticleSystem( ParticleSystem *sys ) { m_systemUnderControl = sys; }
	void detachControlledParticleSystem() { m_systemUnderControl = nullptr; }

	// get priority of this particle ... which is the priority of the system it belongs to
	ParticlePriorityType getPriority();

	UnsignedInt getPersonality() { return m_personality; };
	void setPersonality(UnsignedInt p) { m_personality = p; };

	UnsignedInt getElapsedFrames() const;
	UnsignedInt getCreateTimestamp() const { return m_createTimestamp; }
	const Coord3D &getGpuSpawnPosition() const { return m_gpuSpawnPosition; }
	const Coord3D &getGpuSpawnVelocity() const { return m_gpuSpawnVelocity; }
	Real getGpuSeed() const { return m_gpuSeed; }
	void setGpuSeed(Real seed) { m_gpuSeed = seed; }
	Bool usesGpuDraw() const;
	std::uint32_t motionSlot() const { return m_motionSlot; }
	std::uint64_t motionBirth() const { return m_motionBirth; }
	const ParticleMotion::State &motionSeed() const { return m_motionSeed; }
	void startGpuMotion(std::uint32_t slot, std::uint32_t generation, std::uint64_t birth);
	bool integratesMotion() const;
	UnsignedInt motionSeedFrame() const { return m_motionSeedFrame; }

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	void computeAlphaRate();							///< compute alpha rate to get to next key
	void computeColorRate();							///< compute color change to get to next key

public:
	Particle *				m_systemNext;
	Particle *				m_systemPrev;
	Particle *				m_overallNext;
	Particle *				m_overallPrev;

protected:
	ParticleSystem *	m_system;										///< the particle system this particle belongs to
	UnsignedInt				m_personality;							    ///< each new particle assigned a number one higher than the previous

	// most of the particle data is derived from ParticleInfo

	Coord3D						m_accel;														///< current acceleration
	UnsignedInt				m_lifetimeLeft;									///< lifetime remaining, if zero -> destroy
	UnsignedInt				m_createTimestamp;							///< frame this particle was created

	Real							m_alpha;																///< current alpha of this particle
	Real							m_alphaRate;														///< current rate of alpha change
	Int								m_alphaTargetKey;												///< next index into key array

	RGBColor					m_color;														///< current color of this particle
	RGBColor					m_colorRate;												///< current rate of color change
	Int								m_colorTargetKey;												///< next index into key array


	Bool							m_isCulled;														///< status of particle relative to screen bounds
	Coord3D m_gpuSpawnPosition{};
	Coord3D m_gpuSpawnVelocity{};
	ParticleMotion::State m_motionSeed;
	std::uint64_t m_motionBirth = 0;
	UnsignedInt m_motionSeedFrame = 0;
	std::uint32_t m_motionSlot = ParticleMotion::noSlot;
	Real m_gpuSeed = 0.0f;
	Real m_angleXY = 0.0f;
	Real m_angularRateXY = 0.0f;
	Real m_angularDampingXY = 1.0f;
	Real m_modelAngleX = 0.0f;
	Real m_modelAngleY = 0.0f;
	Real m_modelAngularRateX = 0.0f;
	Real m_modelAngularRateY = 0.0f;
public:
	Bool							m_inSystemList;
	Bool							m_inOverallList;

	union
	{
		ParticleSystem *	m_systemUnderControl;			///< the particle system attached to this particle (not the system that created us)
		ParticleSystemID	m_systemUnderControlID;	///< id of system attached to this particle (not the system that created us);
	};

};

/**
 * All of the properties of a particle system, used by both ParticleSystemTemplates
 * and ParticleSystem classes.
 */
class ParticleSystemInfo : public Snapshot
{

public:

	ParticleSystemInfo();												///< to set defaults.

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	void validate();

	Bool m_isOneShot;														///< if true, destroy system after one burst has occurred

	enum ParticleShaderType
	{
		INVALID_SHADER=0, ADDITIVE, ALPHA, ALPHA_TEST, MULTIPLY,
		PARTICLE_SHADER_TYPE_COUNT
	}
	m_shaderType;																///< how this particle is rendered

	enum ParticleType
	{
		INVALID_TYPE=0, PARTICLE, DRAWABLE, STREAK, VOLUME_PARTICLE, SMUDGE, ///< is a particle a 2D-screen-facing particle, or a Drawable, or a Segment in a streak?
		PARTICLE_TYPE_COUNT
	}
	m_particleType;

	AsciiString m_particleTypeName;							///< if PARTICLE, texture filename, if DRAWABLE, Drawable name

#if PARTICLE_USE_XY_ROTATION
	GameClientRandomVariable m_angleX;										///< initial angle around X axis
	GameClientRandomVariable m_angleY;										///< initial angle around Y axis
#endif
	GameClientRandomVariable m_angleZ;										///< initial angle around Z axis
#if PARTICLE_USE_XY_ROTATION
	GameClientRandomVariable m_angularRateX;							///< initial angle around X axis
	GameClientRandomVariable m_angularRateY;							///< initial angle around Y axis
#endif
	GameClientRandomVariable m_angularRateZ;							///< initial angle around Z axis
	GameClientRandomVariable m_angularDamping;						///< angular velocity damping coefficient

	GameClientRandomVariable m_velDamping;								///< velocity damping factor

	GameClientRandomVariable m_lifetime;									///< lifetime of emitted particles
	UnsignedInt m_systemLifetime;								///< lifetime of the particle system

	GameClientRandomVariable m_startSize;									///< initial size of emitted particles
	GameClientRandomVariable m_startSizeRate;							///< change in start size of emitted particles
	GameClientRandomVariable m_sizeRate;									///< rate of change of size
	GameClientRandomVariable m_sizeRateDamping;						///< damping of size change


	UnsignedInt m_volumeParticleDepth;								///< how many layers deep to draw the particle, if >1

	struct RandomKeyframe
	{
		GameClientRandomVariable var;												///< the range of values at this keyframe
		UnsignedInt frame;												///< the frame number
	};


	RandomKeyframe m_alphaKey[ MAX_KEYFRAMES ];	///< alpha of particle
	RGBColorKeyframe m_colorKey[ MAX_KEYFRAMES ];	///< color of particle

	typedef Int Color;

	void tintAllColors( Color tintColor );

	GameClientRandomVariable m_colorScale;								///< color coefficient

	GameClientRandomVariable m_burstDelay;								///< time between particle emissions
	GameClientRandomVariable m_burstCount;								///< number of particles emitted per burst

	GameClientRandomVariable m_initialDelay;							///< delay before particles begin emitting

	Coord3D m_driftVelocity;										///< additional velocity added to all particles
	Real m_gravity;															///< gravity acceleration (global Z) for particles in this system

	AsciiString m_slaveSystemName;							///< if non-empty, create a system whose particles track this system's
	Coord3D m_slavePosOffset;										///< positional offset of slave particles relative to master's

	AsciiString m_attachedSystemName;						///< if non-empty, create a system attached to each particle of this system

	//-------------------------------------------------------
	// The direction and speed at which particles are emitted
	enum EmissionVelocityType
	{
		INVALID_VELOCITY=0, ORTHO, SPHERICAL, HEMISPHERICAL, CYLINDRICAL, OUTWARD,
		EMISSION_VELOCITY_TYPE_COUNT
	}
	m_emissionVelocityType;

	ParticlePriorityType m_priority;

	union
	{
		struct
		{
			GameClientRandomVariable x;												///< initial speed of particle along X axis
			GameClientRandomVariable y;												///< initial speed of particle along Y axis
			GameClientRandomVariable z;												///< initial speed of particle along Z axis
		}
		ortho;

		struct
		{
			GameClientRandomVariable speed;										///< initial speed of particle along random radial direction
		}
		spherical, hemispherical;

		struct
		{
			GameClientRandomVariable radial;									///< initial speed of particle in the disk
			GameClientRandomVariable normal;									///< initial speed of particle perpendicular to disk
		}
		cylindrical;

		struct
		{
			GameClientRandomVariable speed;										///< speed outward from emission volume
			GameClientRandomVariable otherSpeed;							///< speed along "other" axis, such as cylinder length
		}
		outward;
	}
	m_emissionVelocity;

	//----------------------------------------------------------
	// The volume of space where particles are initially created
	// Note that the volume is relative to the system's position and orientation
	enum EmissionVolumeType
	{
		INVALID_VOLUME=0, POINT, LINE, BOX, SPHERE, CYLINDER,
		EMISSION_VOLUME_TYPE_COUNT
	}
	m_emissionVolumeType;												///< the type of volume where particles are created

	union emissionVolumeUnion
	{
		// point just uses system's position

		// line
		struct
		{
			Coord3D start, end;
		}
		line;

		// box
		struct
		{
			Coord3D halfSize;
		}
		box;

		// sphere
		struct
		{
			Real radius;
		}
		sphere;

		// cylinder
		struct
		{
			Real radius;
			Real length;
		}
		cylinder;
	}
	m_emissionVolume;														///< the dimensions of the emission volume

	Bool m_isEmissionVolumeHollow;							///< if true, only create particles at boundary of volume

	enum ParticleAlignmentType CPP_11(: Int)
	{
		PARTICLE_ALIGNMENT_BILLBOARD = 0,		///< Align the particle toward the camera.
		PARTICLE_ALIGNMENT_XYPLANAR,		///< Align the particle on a flat horizontal surface.
		PARTICLE_ALIGNMENT_CONFORMING,		///< Align the particle as projected on the terrain.
		PARTICLE_ALIGNMENT_TYPE_COUNT
	};
	ParticleAlignmentType m_particleAlignment;		///< align particles toward the camera or with the XY plane.
	Bool m_isEmitAboveGroundOnly;								///< if true, only emit particles when the system is above ground.
	Bool m_isParticleUpTowardsEmitter;					///< if true, align the up direction to be towards the emitter.

	enum WindMotion
	{
		WIND_MOTION_INVALID = 0,
		WIND_MOTION_NOT_USED,
		WIND_MOTION_PING_PONG,
		WIND_MOTION_CIRCULAR,

		WIND_MOTION_COUNT
	};
	WindMotion m_windMotion;				///< motion of the wind angle updating
	Real m_windAngle;								///< angle of the "wind" associated with this system
	Real m_windAngleChange;					///< current how fast the angle changes (higher=faster change)
	Real m_windAngleChangeMin;			///< min for angle change
	Real m_windAngleChangeMax;			///< max for angle change
	Real m_windMotionStartAngle;						///< (for ping pong) angle 1 of the ping pong
	Real m_windMotionStartAngleMin;					///< (for ping pong) min angle for angle 1
	Real m_windMotionStartAngleMax;					///< (for ping pong) max angle for angle 1
	Real m_windMotionEndAngle;							///< (for ping pong) angle 2 of the ping pong
	Real m_windMotionEndAngleMin;						///< (for ping pong) min angle for angle 2
	Real m_windMotionEndAngleMax;						///< (for ping pong) max angel for angle 2
	Byte m_windMotionMovingToEndAngle;			///< (for ping pong) TRUE if we're moving "towards" the end angle

};

//--------------------------------------------------------------------------------------------------------------

#ifdef DEFINE_PARTICLE_SYSTEM_NAMES

/**** NOTE: These MUST be kept in sync with the enumerations above *****/

static const char *const ParticleShaderTypeNames[] =
{
	"NONE",
	"ADDITIVE",
	"ALPHA",
	"ALPHA_TEST",
	"MULTIPLY",
	nullptr
};
static_assert(ARRAY_SIZE(ParticleShaderTypeNames) == ParticleSystemInfo::PARTICLE_SHADER_TYPE_COUNT + 1, "Incorrect array size");

static const char *const ParticleTypeNames[] =
{
	"NONE",
	"PARTICLE",
	"DRAWABLE",
	"STREAK",
	"VOLUME_PARTICLE",
	"SMUDGE",
	nullptr
};
static_assert(ARRAY_SIZE(ParticleTypeNames) == ParticleSystemInfo::PARTICLE_TYPE_COUNT + 1, "Incorrect array size");

static const char *const EmissionVelocityTypeNames[] =
{
	"NONE",
	"ORTHO",
	"SPHERICAL",
	"HEMISPHERICAL",
	"CYLINDRICAL",
	"OUTWARD",
	nullptr
};
static_assert(ARRAY_SIZE(EmissionVelocityTypeNames) == ParticleSystemInfo::EMISSION_VELOCITY_TYPE_COUNT + 1, "Incorrect array size");

static const char *const EmissionVolumeTypeNames[] =
{
	"NONE",
	"POINT",
	"LINE",
	"BOX",
	"SPHERE",
	"CYLINDER",
	nullptr
};
static_assert(ARRAY_SIZE(EmissionVolumeTypeNames) == ParticleSystemInfo::EMISSION_VOLUME_TYPE_COUNT + 1, "Incorrect array size");

static const char *const ParticlePriorityNames[] =
{
	"NONE",
	"WEAPON_EXPLOSION",
	"SCORCHMARK",
	"DUST_TRAIL",
	"BUILDUP",
	"DEBRIS_TRAIL",
	"UNIT_DAMAGE_FX",
	"DEATH_EXPLOSION",
	"SEMI_CONSTANT",
	"CONSTANT",
	"WEAPON_TRAIL",
	"AREA_EFFECT",
	"CRITICAL",
	"ALWAYS_RENDER",
	nullptr
};
static_assert(ARRAY_SIZE(ParticlePriorityNames) == NUM_PARTICLE_PRIORITIES + 1, "Incorrect array size");

static const char *const GroundAlignmentTypeNames[] =
{
	"No",
	"Yes",
	"Conforming",
	nullptr
};
static_assert(ARRAY_SIZE(GroundAlignmentTypeNames) == ParticleSystemInfo::PARTICLE_ALIGNMENT_TYPE_COUNT + 1, "Incorrect array size");

static const char *const WindMotionNames[] =
{
	"NONE",
	"Unused",
	"PingPong",
	"Circular",
	nullptr
};
static_assert(ARRAY_SIZE(WindMotionNames) == ParticleSystemInfo::WIND_MOTION_COUNT + 1, "Incorrect array size");

#endif

/**
 * A ParticleSystemTemplate, used by the ParticleSystemManager to instantiate ParticleSystems.
 */
class ParticleSystemTemplate : public MemoryPoolObject, protected ParticleSystemInfo
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ParticleSystemTemplate, "ParticleSystemTemplatePool" )

public:
	ParticleSystemTemplate( const AsciiString &name );
	static void parseFXPriority( INI* ini, void *instance, void *store, const void* userData );

	void validate();

	const AsciiString& getName() const { return m_name; }
	const AsciiString& getParticleTypeName() const { return m_particleTypeName; }
	Bool isUsingDrawables() const { return m_particleType == DRAWABLE; }

	// This function was made const because of update modules' module data being all const.
	ParticleSystem *createSlaveSystem( Bool createSlaves = TRUE ) const ;					///< if returns non-null, it is a slave system for use

	const FieldParse *getFieldParse() const { return m_fieldParseTable; }	///< Parsing from INI access
	static void parseRGBColorKeyframe( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRandomKeyframe( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRandomRGBColor( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRandomRGBColorRate( INI* ini, void *instance, void *store, const void* /*userData*/ );

	static const FieldParse *getFXFieldParse() { return m_fxFieldParseTable; }
	void resetForFXDefinition();
	Bool isRenderable() const { return m_isRenderable; }
	enum class ModelMaterialMode { Authored, Diffuse, Opacity, Emissive };
	enum FXRotation { ROTATION_NONE, ROTATION_OFF, ROTATION_X, ROTATION_Y, ROTATION_Z, ROTATION_VIEW };
	ModelMaterialMode getModelMaterialMode() const { return m_modelMaterialMode; }
	Bool usesGpuDraw() const { return m_hasGpuDraw || m_isGpuParticle; }
	Bool usesTerrainFire() const { return m_isTerrainFire && m_hasTerrainFireEmission; }
	Bool canDrawGpuParticles() const;
	bool movesOnGpu() const;
	UnsignedInt getGpuFramesPerRow() const { return m_gpuFramesPerRow; }
	UnsignedInt getGpuTotalFrames() const { return m_gpuTotalFrames; }
	Real getGpuSpeedMultiplier() const { return m_gpuSpeedMultiplier; }
	Bool hasGpuAlphaKeys() const { return m_modelHasAlpha; }
	struct GpuDrawSettings
	{
		std::array<std::array<Real, 4>, 9> draw{};
		std::array<std::array<Real, 4>, 9> update{};
		std::array<std::array<Real, 4>, 3> physics{};
	};
	GpuDrawSettings getGpuDrawSettings(const Particle &particle, Real sizeScale) const;
	Real getWindStrength() const { return m_windStrength; }
	Real getTurbulenceAmplitude() const { return m_turbulenceAmplitude; }
	Real getTurbulenceFrequency() const { return m_turbulenceFrequency; }
	Real getCylinderRadiusRate() const { return m_cylinderRadiusRate; }
	Bool isSwirly() const { return m_swirly; }
	Int getFXRotation() const { return m_fxRotation; }
	Bool hasFXUpdate() const { return m_hasFXUpdate; }
	Real sampleAngleXY() const { return m_gpuAngleXY.getValue(); }
	Real sampleAngularRateXY() const { return m_gpuAngularRateXY.getValue(); }
	Real sampleAngularDampingXY() const { return m_gpuAngularDampingXY.getValue(); }
	Real sampleModelAngleX() const { return m_modelAngleX.getValue(); }
	Real sampleModelAngleY() const { return m_modelAngleY.getValue(); }
	Real sampleModelAngularRateX() const { return m_modelAngularRateX.getValue(); }
	Real sampleModelAngularRateY() const { return m_modelAngularRateY.getValue(); }
	Real getWindFullStrengthDistance() const { return m_windFullStrengthDistance; }
	Real getWindZeroStrengthDistance() const { return m_windZeroStrengthDistance; }
	const Coord3D *getCylinderOffset() const { return &m_cylinderOffset; }

protected:
	friend class ParticleSystemManager;					///< @todo remove this friendship
	friend class ParticleSystem;								///< @todo remove this friendship

	// These friendships are naughty but necessary for particle editing.
	friend class DebugWindowDialog;							///< @todo remove this friendship when no longer editing particles

	static const FieldParse m_fieldParseTable[];			///< the parse table for INI definition
	static const FieldParse m_fxFieldParseTable[];
	static const FieldParse m_fxSystemFieldParseTable[];
	static const FieldParse m_fxColorFieldParseTable[];
	static const FieldParse m_fxAlphaFieldParseTable[];
	static const FieldParse m_fxDefaultUpdateFieldParseTable[];
	static const FieldParse m_fxRenderObjectUpdateFieldParseTable[];
	static const FieldParse m_fxPhysicsFieldParseTable[];
	static const FieldParse m_fxWindFieldParseTable[];
	static const FieldParse m_fxEventFieldParseTable[];
	static const FieldParse m_fxOrthoVelocityFieldParseTable[];
	static const FieldParse m_fxSphericalVelocityFieldParseTable[];
	static const FieldParse m_fxHemisphericalVelocityFieldParseTable[];
	static const FieldParse m_fxCylindricalVelocityFieldParseTable[];
	static const FieldParse m_fxOutwardVelocityFieldParseTable[];
	static const FieldParse m_fxPointVolumeFieldParseTable[];
	static const FieldParse m_fxLineVolumeFieldParseTable[];
	static const FieldParse m_fxBoxVolumeFieldParseTable[];
	static const FieldParse m_fxSphereVolumeFieldParseTable[];
	static const FieldParse m_fxCylinderVolumeFieldParseTable[];
	static const FieldParse m_fxLightningVolumeFieldParseTable[];
	static const FieldParse m_fxTerrainFireVolumeFieldParseTable[];
	static const FieldParse m_fxDefaultDrawFieldParseTable[];
	static const FieldParse m_fxGpuDrawFieldParseTable[];
	static const FieldParse m_fxLightningDrawFieldParseTable[];
	static const FieldParse m_fxRenderObjectDrawFieldParseTable[];

	static void parseFXSystem( INI* ini, void *instance, void *store, const void* userData );
	static void parseFXModule( INI* ini, void *instance, void *store, const void* userData );
	static void parseFXShader( INI* ini, void *instance, void *store, const void* userData );
	static void parseFXType( INI* ini, void *instance, void *store, const void* userData );
	static void parseFXUnrendered( INI* ini, void *instance, void *store, const void* userData );

protected:
	AsciiString								m_name;													///< the name of this template

	// This has to be mutable because of the delayed initialization thing in createSlaveSystem
	mutable const ParticleSystemTemplate *m_slaveTemplate;		///< if non-null, use this to create a slave system

	Bool m_isRenderable;
	Real m_windStrength;
	Real m_turbulenceAmplitude = 0.0f;
	Real m_turbulenceFrequency = 0.0f;
	Real m_cylinderRadiusRate = 0.0f;
	Bool m_swirly = FALSE;
	Int m_fxRotation = ROTATION_Z;
	Bool m_hasFXUpdate = FALSE;
	struct LightningWave
	{
		GameClientRandomVariable amplitude;
		GameClientRandomVariable frequency;
		GameClientRandomVariable phase;
	};
	Bool m_hasLightningEmission = FALSE;
	Coord3D m_lightningStart{};
	Coord3D m_lightningEnd{};
	LightningWave m_lightningWaves[3];
	GameClientRandomVariable m_lightningOffsets[3];
	GameClientRandomVariable m_modelStartSize[3];
	GameClientRandomVariable m_modelSizeRate[3];
	GameClientRandomVariable m_modelSizeDamping[3];
	GameClientRandomVariable m_modelAngleX;
	GameClientRandomVariable m_modelAngleY;
	GameClientRandomVariable m_modelAngularRateX;
	GameClientRandomVariable m_modelAngularRateY;
	Bool m_modelHasAlpha = FALSE;
	ModelMaterialMode m_modelMaterialMode = ModelMaterialMode::Authored;
	Bool m_isGpuParticle = FALSE;
	Bool m_hasGpuDraw = FALSE;
	Bool m_isTerrainFire = FALSE;
	Bool m_hasTerrainFireEmission = FALSE;
	GameClientRandomVariable m_terrainFireOffsets[3];
	Real m_terrainFireChance = 0.0f;
	UnsignedInt m_gpuFramesPerRow = 1;
	UnsignedInt m_gpuTotalFrames = 1;
	Real m_gpuSpeedMultiplier = 1.0f;
	GameClientRandomVariable m_gpuAngleXY;
	GameClientRandomVariable m_gpuAngularRateXY;
	GameClientRandomVariable m_gpuAngularDampingXY;
	AsciiString m_gpuDetailTexture;
	Real m_windFullStrengthDistance;
	Real m_windZeroStrengthDistance;
	Coord3D m_cylinderOffset;

	// template attribute data inherited from ParticleSystemInfo class
};

/**
 * A particle system, responsible for creating Particles.
 * If a particle system has finished, but still has particles "in the air", it must wait
 * before destroying itself in order to ensure everything can be cleaned up if the system
 * is reset.
 */
class ParticleSystem : public MemoryPoolObject,
											 public ParticleSystemInfo
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ParticleSystem, "ParticleSystemPool" )

public:

	ParticleSystem( const ParticleSystemTemplate *sysTemplate,
									ParticleSystemID id,
									Bool createSlaves );			///< create a particle system from a template and assign it this ID

	ParticleSystemID getSystemID() const { return m_systemID; }	///< get unique system ID

	void setPosition( const Coord3D *pos );			///< set the position of the particle system
	void getPosition( Coord3D *pos );				///< get the position of the particle system
	void setLocalTransform( const Matrix3D *matrix );	///< set the system's local transform
	void rotateLocalTransformX( Real x );				///< rotate local transform matrix
	void rotateLocalTransformY( Real y );				///< rotate local transform matrix
	void rotateLocalTransformZ( Real z );				///< rotate local transform matrix
	void setSkipParentXfrm(Bool enable) { m_skipParentXfrm = enable; } ///<disable transforming particle system with parent matrix.

	const Coord3D *getDriftVelocity() { return &m_driftVelocity; }	///< get the drift velocity of the system

	void attachToDrawable( const Drawable *draw );							///< attach this particle system to a Drawable
	void attachToObject(ObjectID id);
	void attachToObject( const Object *obj );									///< attach this particle system to an Object
	void attachToObjectBone(ObjectID id, const AsciiString& bone);
	void attachToObjectBone(const Object* object, const AsciiString& bone);
	void attachToDrawable(DrawableID id);
	void setRetailTargetMatrix(const Matrix3D* matrix) { setLocalTransform(matrix); m_retailHasTargetMatrix = TRUE; }
	const Matrix3D* getRetailTargetMatrix() const { return m_retailHasTargetMatrix ? &m_localTransform : nullptr; }
	const Matrix3D* getNonIdentityLocalTransform() const { return m_isLocalIdentity ? nullptr : &m_localTransform; }
	void setRetailTargetEndpoint(const Coord3D& endpoint) { m_retailTargetEndpoint = endpoint; m_retailHasTargetEndpoint = TRUE; }
	const Coord3D* getRetailTargetEndpoint() const { return m_retailHasTargetEndpoint ? &m_retailTargetEndpoint : nullptr; }

	virtual Bool update( Int localPlayerIndex );								///< update this particle system, return false if dead
	void updateWindMotion();							///< update wind motion

	void emitRetailTerrainFire(Int passes, Int localPlayerIndex);

	void draw( Real timeScale ); ///< render update

	void setControlParticle( Particle *p );			///< set control particle

	void start();													///< (re)start a stopped particle system
	void stop();													///< stop a particle system from emitting
	void destroy();												///< stop emitting, and wait for particles to die, then destroy self

	void setVelocityMultiplier( const Coord3D *value ) { m_velCoeff = *value; }	///< set the velocity multiplier coefficient
	const Coord3D *getVelocityMultiplier() { return &m_velCoeff; }					///< get the velocity multiplier coefficient

	void setBurstCountMultiplier( Real value ) { m_countCoeff = value; }
	Real getBurstCountMultiplier() { return m_countCoeff; }

	void setBurstDelayMultiplier( Real value ) { m_delayCoeff = value; }
	Real getBurstDelayMultiplier() { return m_delayCoeff; }

	void setSizeMultiplier( Real value ) { m_sizeCoeff = value; }
	Real getSizeMultiplier() { return m_sizeCoeff; }

	/// Force a burst of particles to be emitted immediately.
	void trigger () { m_burstDelayLeft = 0; m_delayLeft = 0;}

	void setInitialDelay( UnsignedInt delay ) { m_delayLeft = delay; }

	const AsciiString& getParticleTypeName() const { return m_particleTypeName; }	///< return the name of the particles
	Bool isUsingParticles() const { return m_particleType == PARTICLE; }
	Bool isUsingDrawables() const { return m_particleType == DRAWABLE; }
	Bool isUsingStreak() const { return m_particleType == STREAK; }
	Bool isUsingSmudge() const { return m_particleType == SMUDGE; }
	Bool isUsingVolumeParticles() const { return m_particleType == VOLUME_PARTICLE; }
	UnsignedInt getVolumeParticleDepth() const { return m_volumeParticleDepth; }

	ParticleAlignmentType getParticleAlignment() const { return m_particleAlignment; }
	Bool isFieldParticle() const { return m_particleAlignment != PARTICLE_ALIGNMENT_BILLBOARD; }

	ParticleShaderType getShaderType() const { return m_shaderType; }

	void setSlave( ParticleSystem *slave );			///< set a slave system for us
	ParticleSystem *getSlave() { return m_slaveSystem; }
	void setMaster( ParticleSystem *master );  ///< make this a slave with a master
	ParticleSystem *getMaster() { return m_masterSystem; }

	void setRetailSystemLifetime(UnsignedInt frames)
	{
		m_systemLifetimeLeft = frames;
		m_isForever = FALSE;
	}
	void setLifetimeRange( Real min, Real max );
	Bool isSystemForever() const {return m_isForever;}

	UnsignedInt getStartFrame() { return m_startTimestamp; }	///< return frame when this system was created
	Bool isDestroyed() const { return m_isDestroyed; }

	void setSaveable( Bool b );
	Bool isSaveable() const { return m_isSaveable; }

	/// called when the particle this system is controlled by dies
	void detachControlParticle( Particle *p ) { m_controlParticle = nullptr; }

	/// @todo Const this (MSB)
	const ParticleSystemTemplate *getTemplate() { return m_template; }	///< get the template used to create this system

	// @todo Const this jkmcd
	Particle *getFirstParticle() { return m_systemParticlesHead; }

	void addParticle( Particle *particleToAdd );
	/// when a particle dies, it calls this method - ONLY FOR USE BY PARTICLE
	void removeParticle( Particle *p );
	UnsignedInt getParticleCount() const { return m_particleCount; }
	bool usesGpuMotion() const { return m_motionDecided && m_motionRefusal == ParticleMotion::Refusal::None; }
	ParticleMotion::Refusal motionRefusal() const { return m_motionRefusal; }
	std::uint64_t motionCursor() const { return m_motionFirst + m_motionSteps.size(); }
	std::uint64_t motionFirst() const { return m_motionFirst; }
	std::span<const ParticleMotion::Step> motionSteps() const { return m_motionSteps; }
	void discardMotionSteps(std::uint64_t cursor);
	ParticleMotion::Estimate estimateMotion(Particle &particle) const;

	ObjectID getAttachedObject() { return m_attachedToObjectID; }
	DrawableID getAttachedDrawable() { return m_attachedToDrawableID; }

	// Access to dynamically changing part of a particle system.
	void setEmissionVolumeSphereRadius( Real newRadius ) { if (m_emissionVolumeType == SPHERE) m_emissionVolume.sphere.radius = newRadius; }
	void setEmissionVolumeCylinderRadius( Real newRadius ) { if (m_emissionVolumeType == CYLINDER) m_emissionVolume.cylinder.radius = newRadius; }
	EmissionVolumeType getEmisionVolumeType() const { return m_emissionVolumeType; }
	ParticlePriorityType getPriority() const { return m_priority; }

	// Access to wind motion
	Real getWindAngle() { return m_windAngle; }
	WindMotion getWindMotion() { return m_windMotion; }

protected:

	struct VisibilityState
	{
		Bool blocksEmission = FALSE;
	};

	std::vector<ParticleMotion::Step> m_motionSteps;
	ParticleMotion::Step m_motionDraw;
	std::uint64_t m_motionFirst = 0;
	ParticleMotion::Refusal m_motionRefusal = ParticleMotion::Refusal::Backend;
	bool m_motionDecided = false;
	bool m_motionWasAttached = false;

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	virtual Particle *createParticle( const ParticleInfo *data,
																		ParticlePriorityType priority,
																		Bool forceCreate = FALSE );	///< factory method for particles

	void updateTransform();
	void updateEmission(Int localPlayerIndex, ParticlePriorityType priority);
	void updateRetailSlaveEmission(Int localPlayerIndex, ParticlePriorityType priority);
	void applyParentTransform(const Matrix3D &parentXfrm);
	void applyLocalTransform();

	VisibilityState updateVisibility( Int localPlayerIndex );

	const ParticleInfo *generateParticleInfo(Int particleNum, Int particleCount, const Coord3D* lightningPoint = nullptr);
	void generateRetailLightningBurst(std::span<Coord3D> points) const;
	const Coord3D *computeParticlePosition();		///< compute a position based on emission properties
	const Coord3D *computeParticleVelocity( const Coord3D *pos );	///< compute a velocity vector based on emission properties
	const Coord3D *computePointOnUnitSphere();	///< compute a random point on a unit sphere

protected:
	Particle *				m_systemParticlesHead;
	Particle *				m_systemParticlesTail;

	UnsignedInt				m_particleCount;								///< current count of particles for this system
	ParticleSystemID	m_systemID;											///< unique id given to this system from the particle system manager

	DrawableID				m_attachedToDrawableID;					///< if non-zero, system is parented to this Drawable
	ObjectID					m_attachedToObjectID;						///< if non-zero, system is parented to this Object

	Matrix3D					m_localTransform;								///< local orientation & position of system
	Matrix3D					m_transform;										///< composite transform of parent Drawable and local

	UnsignedInt				m_burstDelayLeft;								///< when zero, emit a particle burst
	UnsignedInt				m_delayLeft;										///< decremented until zero

	UnsignedInt				m_startTimestamp;								///< timestamp when this particle system was (re)started
	UnsignedInt				m_systemLifetimeLeft;						///< lifetime remaining for entire particle system
	UnsignedInt				m_personalityStore;							///< increments each time it is assigned to each new particle
																										///< so that each particle gets an ever greater number

	Real							m_accumulatedSizeBonus;					///< For a system that wants to make particles start bigger and bigger.  StartSizeRate

	Coord3D						m_velCoeff;											///< scalar value multiplied by all velocity parameters
	Real							m_countCoeff;										///< scalar value multiplied by burst count
	Real							m_delayCoeff;										///< scalar value multiplied by burst delay
	Real							m_sizeCoeff;										///< scalar value multiplied by initial size

	Coord3D						m_pos;													///< this is the position to emit at.
	Coord3D						m_lastPos;											///< this is the previous position we emitted at.

	ParticleSystem *	m_slaveSystem;									///< if non-null, another system this one has control of
	ParticleSystemID	m_slaveSystemID;								///< id of slave system (if present)

	ParticleSystem *	m_masterSystem;									///< if non-null, the system that controls this one
	ParticleSystemID	m_masterSystemID;								///< master system id (if present);

	AsciiString m_retailAttachmentBone;
	UnsignedInt m_retailParticleGenerations = 0;
	Bool m_retailHasTargetMatrix = FALSE;
	Bool m_retailHasTargetEndpoint = FALSE;
	Coord3D m_retailTargetEndpoint{};
	const ParticleSystemTemplate *	m_template;						///< the template this system was constructed from
	Particle *											m_controlParticle;		///< if non-null, this system is controlled by this particle

	Bool							m_isLocalIdentity;										///< if true, the matrix can be ignored
	Bool							m_isIdentity;													///< if true, the matrix can be ignored
	Bool							m_isForever;													///< System has infinite lifetime
	Bool							m_isStopped;													///< if stopped, do not emit particles
	Bool							m_isDestroyed;												///< are we destroyed and waiting for particles to die
	Bool							m_isFirstPos;													///< true if this system hasn't been drawn before.
	Bool							m_isSaveable;													///< true if this system should be saved/loaded
	Bool							m_skipParentXfrm;											///< true if this system is already in world space.


	// the actual particle system data is inherited from ParticleSystemInfo

};


//--------------------------------------------------------------------------------------------------------------
/**
 * The particle system manager, responsible for maintaining all ParticleSystems
 */
// TheSuperHackers @tweak The particle render update is now decoupled from the logic step.
// The lifetime management and the velocity and rate changes remain coupled to the logic step.
// The render updates integrate exactly one logic time step per logic frame, regardless of how many render updates
// fall into it, so the particles follow the same course as in the original update.
//
class ParticleSystemManager : public SubsystemInterface,
															public Snapshot
{

public:

	typedef std::list<ParticleSystem*> ParticleSystemList;
	typedef ParticleSystemList::iterator ParticleSystemListIt;
	typedef std::hash_map<ParticleSystemID, ParticleSystem *, rts::hash<ParticleSystemID>, rts::equal_to<ParticleSystemID>/**/> ParticleSystemIDMap;
	typedef std::hash_map<AsciiString, ParticleSystemTemplate *, rts::hash<AsciiString>, rts::equal_to<AsciiString>/**/> TemplateMap;

	ParticleSystemManager();
	virtual ~ParticleSystemManager() override;

	virtual void init() override;									///< initialize the manager
	virtual void reset() override;									///< reset the manager and all particle systems
	virtual void update() override;								///< logic update for all particle systems
	virtual void draw() override;									///< render update for all particle systems

	virtual Bool isDummy() const { return false; }
	virtual bool supportsGpuMotion() const { return false; }
	std::uint32_t allocateMotionSlot();
	void releaseMotionSlot(std::uint32_t slot) { m_freeMotionSlots.push_back(slot); }
	std::uint32_t nextMotionGeneration() { return ++m_motionGeneration; }
	const ParticleMotion::State &savedMotion(std::uint32_t slot) const { return m_savedMotion.at(slot); }

	virtual Int getOnScreenParticleCount() = 0;   ///< returns the number of particles on screen
  virtual void setOnScreenParticleCount(int count);

	ParticleSystemTemplate *findTemplate( const AsciiString &name ) const;
	ParticleSystemTemplate *findParentTemplate( const AsciiString &name, int parentNum ) const;
	ParticleSystemTemplate *newTemplate( const AsciiString &name );
	void saveMapTemplate(const AsciiString& name);
	void restoreMapTemplates();

	/// given a template, instantiate a particle system
	ParticleSystem* createParticleSystem(const ParticleSystemTemplate* sysTemplate, Bool createSlaves = TRUE);

	/** given a template, instantiate a particle system.
		if attachTo is not null, attach the particle system to the given object.
		return the particle system's ID, NOT its pointer.
	*/
	ParticleSystemID createAttachedParticleSystemID( const ParticleSystemTemplate *sysTemplate,
																				Object* attachTo,
																				Bool createSlaves = TRUE );

	/// find a particle system given a unique system identifier
	ParticleSystem *findParticleSystem( ParticleSystemID id );

	/// destroy the particle system with the given id (if it still exists)
	void destroyParticleSystemByID(ParticleSystemID id);

	void bindHandle(ParticleSystemID handle, ParticleSystemID id);
	void releaseHandle(ParticleSystemID handle);
	ParticleSystemID resolveHandle(ParticleSystemID id) const;

	/// return iterators to the particle system template
	TemplateMap::iterator beginParticleSystemTemplate() { return m_templateMap.begin(); }
	TemplateMap::iterator endParticleSystemTemplate() { return m_templateMap.end(); }
	TemplateMap::const_iterator beginParticleSystemTemplate() const { return m_templateMap.begin(); }
	TemplateMap::const_iterator endParticleSystemTemplate() const { return m_templateMap.end(); }

	/// destroy attached systems to object
	void destroyAttachedSystems( Object *obj );

	void setLocalPlayerIndex(Int index)	{m_localPlayerIndex=index;}
	void addParticle( Particle *particleToAdd, ParticlePriorityType priority );
	void removeParticle( Particle *particleToRemove );
	Int removeOldestParticles( UnsignedInt count, ParticlePriorityType priorityCap );
	UnsignedInt getParticleCount() const { return m_particleCount; }

	UnsignedInt getFieldParticleCount()     const { return m_fieldParticleCount; }
	UnsignedInt getGpuParticleCount() const { return m_gpuParticleCount; }

	UnsignedInt getParticleSystemCount() const;
	UnsignedInt getClientFrame() const;
	void finishLogicFrame(UnsignedInt nextLogicFrame);

	// @todo const this jkmcd
	ParticleSystemList &getAllParticleSystems();

	virtual void doParticles(RenderInfoClass &rinfo) = 0;
	virtual void queueParticleRender() = 0;

	virtual void preloadAssets( TimeOfDay timeOfDay );

	// these are only for use by particle systems to link and unlink themselves
	void friend_addParticleSystem( ParticleSystem *particleSystemToAdd );
	void friend_removeParticleSystem( ParticleSystem *particleSystemToRemove );

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	void completeLogicFrameDrawUpdate(); ///< render update for the rest of the current logic frame
	void ensureRetailTerrainFireSystems();
	void drawSystems( Real timeScale ); ///< render update for all particle systems
	void tickSystems();
	void tickClientFrame(Int subFrame);

	Particle *m_allParticlesHead[ NUM_PARTICLE_PRIORITIES ];
	Particle *m_allParticlesTail[ NUM_PARTICLE_PRIORITIES ];

	ParticleSystemID m_uniqueSystemID;					///< unique system ID to assign to each system created
	std::array<ParticleSystemID, 2> m_terrainFireSystems{};

	ParticleSystemList m_allParticleSystemList;

	UnsignedInt m_particleCount;
	UnsignedInt m_gpuParticleCount = 0;
	UnsignedInt m_fieldParticleCount; ///< this does not need to be xfered, since it is evaluated every frame
	UnsignedInt m_particleSystemCount;
	Int m_onScreenParticleCount;                ///< number of particles displayed on screen per frame
	Int m_localPlayerIndex;	///<used to tell particle systems which particles can be skipped due to player shroud status
	ClientTime::FrameSplitter m_frameSplitter;
	virtual bool captureMotion(std::span<ParticleMotion::State> states) { return states.empty(); }
	void printMotionState(const char *label, std::span<const ParticleMotion::State> states);
	std::vector<ParticleMotion::State> m_savedMotion;
	std::vector<std::uint32_t> m_freeMotionSlots;
	std::uint32_t m_nextMotionSlot = 0;
	std::uint32_t m_motionGeneration = 0;
	bool m_resumeMotionCursor = false;
	UnsignedInt m_clientFrame = 0;
	UnsignedInt m_stepClientFrame = 0;

private:
	std::vector<std::pair<AsciiString, ParticleSystemTemplate*>> m_mapBaseTemplates;
	TemplateMap m_templateMap;		///< a hash map of all particle system templates
	ParticleSystemIDMap m_systemMap; ///< a hash map of all particle systems
	std::unordered_map<UnsignedInt, ParticleSystemID> m_handles;
};

// TheSuperHackers @feature bobtista 31/01/2026
// ParticleSystemManager that does nothing. Used for Headless Mode.
// GeneralsX @bugfix fbraz 04/05/2026 Prevent headless replay from entering full particle update path.
// Does not load particle system templates and does not create particle systems.
class ParticleSystemManagerDummy : public ParticleSystemManager
{
public:
	virtual void init() override;
	virtual void update() override {}
	virtual void draw() override {}

	virtual Bool isDummy() const override { return true; }

	virtual Bool isXferEnabled() const override { return FALSE; }

	virtual Int getOnScreenParticleCount() override { return 0; }
	virtual void doParticles(RenderInfoClass &rinfo) override {}
	virtual void queueParticleRender() override {}

protected:
	virtual void crc( Xfer *xfer ) override {}
	virtual void xfer( Xfer *xfer ) override {}
	virtual void loadPostProcess() override {}
};

/// The particle system manager singleton
extern ParticleSystemManager *TheParticleSystemManager;

class DebugDisplayInterface;
extern void ParticleSystemDebugDisplay( DebugDisplayInterface *dd, void *, FILE *fp = nullptr );
