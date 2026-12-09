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

// FILE: W3DModelDraw.cpp ///////////////////////////////////////////////////////////////////////
// Author: Colin Day, November 2001
// Desc:   Default w3d draw module
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////

#define DEFINE_W3DANIMMODE_NAMES
#define DEFINE_WEAPONSLOTTYPE_NAMES

#define NO_DEBUG_CRC

#include <windows.h>

#include "Common/crc.h"
#include "Common/CRCDebug.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/PerfTimer.h"
#include "Common/RandomValue.h"
#include "Common/RetailConditionMatch.h"
#include "Common/RetailFileLayers.h"
#include "Common/RetailSaveBlocks.h"

#include <limits>
#include "Common/ThingTemplate.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/GameLOD.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Damage.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/FXList.h"
#include "GameClient/Shadow.h"
#include "GameLogic/GameLogic.h"		// for real-time frame
#include "GameLogic/Object.h"
#include "GameLogic/CreateAHeroSystem.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/FPUControl.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SubObjectsUpgrade.h"
#if !RTS_GENERALS
#include "GameLogic/Module/TransitionDamageFX.h"
#endif
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "GameClient/ClientStateHash.h"
#include <climits>
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "W3DDevice/GameClient/W3DTerrainTracks.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/hanim.h"
#include "WW3D2/hlod.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/matinfo.h"
#include "WW3D2/surfaceclass.h"
#include "WW3D2/texture.h"
#include "WW3D2/textureloader.h"
#include "WW3D2/vertmaterial.h"
#include "Common/BitFlagsIO.h"
#include "GameClient/RetailClientAudio.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <map>
#include <memory>
#include <vector>


//-------------------------------------------------------------------------------------------------
static inline Bool isValidTimeToCalcLogicStuff()
{
	return (TheGameLogic && TheGameLogic->isInGameLogicUpdate()) ||
		(TheGameState && TheGameState->isInLoadGame());
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

#if defined(DEBUG_CRC) && defined(RTS_DEBUG)
#include <cstdarg>
class LogClass
{
public:
	LogClass(const char *fname);
	~LogClass();
	void log(const char *fmt, ...);
	void dumpMatrix3D(const Matrix3D *m, AsciiString name, AsciiString fname, Int line);
	void dumpReal(Real r, AsciiString name, AsciiString fname, Int line);

protected:
	FILE *m_fp;
};

LogClass::LogClass(const char *fname)
{
	char buffer[ _MAX_PATH ];
	GetModuleFileName( nullptr, buffer, sizeof( buffer ) );
	if (char *pEnd = strrchr(buffer, '\\'))
	{
		*pEnd = 0;
	}
	// TheSuperHackers @fix Caball009 03/06/2025 Don't use AsciiString here anymore because its memory allocator may not have been initialized yet.
	const std::string fullPath = std::string(buffer) + "\\" + fname;
	m_fp = fopen(fullPath.c_str(), "wt");
}

LogClass::~LogClass()
{
	if (m_fp)
	{
		fclose(m_fp);
	}
}

void LogClass::log(const char *fmt, ...)
{
	DEBUG_ASSERTCRASH(isValidTimeToCalcLogicStuff(), ("Calc'ing logic bone pos in client!!!"));
	if (!m_fp /*|| !isValidTimeToCalcLogicStuff()*/)
		return;
	static char buf[1024];
	static Int lastFrame = 0;
	static Int lastIndex = 0;
	if (lastFrame != TheGameLogic->getFrame())
	{
		lastFrame = TheGameLogic->getFrame();
		lastIndex = 0;
	}

	va_list va;
	va_start( va, fmt );
	vsnprintf(buf, 1024, fmt, va );
	va_end( va );

	char *tmp = buf;
	while (tmp && *tmp)
	{
		if (*tmp == '\r' || *tmp == '\n')
		{
			*tmp = ' ';
		}
		++tmp;
	}

	fprintf(m_fp, "%d:%d %s\n", lastFrame, lastIndex++, buf);
	fflush(m_fp);
}

void LogClass::dumpMatrix3D(const Matrix3D *m, AsciiString name, AsciiString fname, Int line)
{
	fname.toLower();
	fname = fname.reverseFind('\\') + 1;
	const Real *matrix = (const Real *)m;
	log("dumpMatrix3D() %s:%d %s",
		fname.str(), line, name.str());
	for (Int i=0; i<3; ++i)
		log("      0x%08X 0x%08X 0x%08X 0x%08X",
			AS_INT(matrix[(i<<2)+0]), AS_INT(matrix[(i<<2)+1]), AS_INT(matrix[(i<<2)+2]), AS_INT(matrix[(i<<2)+3]));
}

void LogClass::dumpReal(Real r, AsciiString name, AsciiString fname, Int line)
{
	if (!m_fp || !isValidTimeToCalcLogicStuff())
		return;
	fname.toLower();
	fname = fname.reverseFind('\\') + 1;
	log("dumpReal() %s:%d %s %8.8X (%f)",
		fname.str(), line, name.str(), AS_INT(r), r);
}

LogClass BonePosLog("bonePositions.txt");

#define BONEPOS_LOG(x) BonePosLog.log x
#define BONEPOS_DUMPMATRIX3D(x) BONEPOS_DUMPMATRIX3DNAMED(x, #x)
#define BONEPOS_DUMPMATRIX3DNAMED(x, y) BonePosLog.dumpMatrix3D(x, y, __FILE__, __LINE__)
#define BONEPOS_DUMPREAL(x) BONEPOS_DUMPREALNAMED(x, #x)
#define BONEPOS_DUMPREALNAMED(x, y) BonePosLog.dumpReal(x, y, __FILE__, __LINE__)

#else // DEBUG_CRC

#define BONEPOS_LOG(x)
#define BONEPOS_DUMPMATRIX3D(x)
#define BONEPOS_DUMPMATRIX3DNAMED(x, y)
#define BONEPOS_DUMPREAL(x)
#define BONEPOS_DUMPREALNAMED(x, y)

#endif // DEBUG_CRC

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
extern AsciiString TheThingTemplateBeingParsedName;
#endif

#if defined(RTS_DEBUG)
extern Real TheSkateDistOverride;
#endif

// flags that aren't read directly from INI, but set in response to various other situations
enum INIReadFlagsType CPP_11(: Int)
{
	ANIMS_COPIED_FROM_DEFAULT_STATE = 0,
	GOT_NONIDLE_ANIMS,
	GOT_IDLE_ANIMS,
};

enum ACBits CPP_11(: Int)
{
	RANDOMIZE_START_FRAME = 0,
	START_FRAME_FIRST,
	START_FRAME_LAST,
	ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT,
	PRISTINE_BONE_POS_IN_FINAL_FRAME,
	MAINTAIN_FRAME_ACROSS_STATES,
	RESTART_ANIM_WHEN_COMPLETE,
	MAINTAIN_FRAME_ACROSS_STATES2,
	MAINTAIN_FRAME_ACROSS_STATES3,
	MAINTAIN_FRAME_ACROSS_STATES4,

	AC_BITS_COUNT
};

static const char *const ACBitsNames[] =
{
	"RANDOMSTART",
	"START_FRAME_FIRST",
	"START_FRAME_LAST",
	"ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT",
	"PRISTINE_BONE_POS_IN_FINAL_FRAME",
	"MAINTAIN_FRAME_ACROSS_STATES",
	"RESTART_ANIM_WHEN_COMPLETE",
	"MAINTAIN_FRAME_ACROSS_STATES2",
	"MAINTAIN_FRAME_ACROSS_STATES3",
	"MAINTAIN_FRAME_ACROSS_STATES4",

	nullptr
};
static_assert(ARRAY_SIZE(ACBitsNames) == AC_BITS_COUNT + 1, "Incorrect array size");

static const Int ALL_MAINTAIN_FRAME_FLAGS =
	(1<<MAINTAIN_FRAME_ACROSS_STATES) |
	(1<<MAINTAIN_FRAME_ACROSS_STATES2) |
	(1<<MAINTAIN_FRAME_ACROSS_STATES3) |
	(1<<MAINTAIN_FRAME_ACROSS_STATES4);

inline Bool isAnyMaintainFrameFlagSet(Int flags)
{
	return (flags & ALL_MAINTAIN_FRAME_FLAGS) != 0;
}

inline Bool isCommonMaintainFrameFlagSet(Int a, Int b)
{
	a &= ALL_MAINTAIN_FRAME_FLAGS;
	b &= ALL_MAINTAIN_FRAME_FLAGS;
	return (a & b) != 0;
}


/** @todo: Move this to some kind of INI file*/
//
// Note: these values are saved in save files, so you MUST NOT REMOVE OR CHANGE
// existing values!
//
static const char *TerrainDecalTextureName[TERRAIN_DECAL_MAX]=
{
#ifdef ALLOW_DEMORALIZE
	"DM_RING",//demoralized
#else
	"TERRAIN_DECAL_DEMORALIZED_OBSOLETE",
#endif
	"EXHorde",//enthusiastic
	"EXHorde_UP", //enthusiastic with nationalism
	"EXHordeB",//enthusiastic vehicle
	"EXHordeB_UP", //enthusiastic vehicle with nationalism
	"EXJunkCrate",//Marks a crate as special
#if RTS_GENERALS && RETAIL_COMPATIBLE_XFER_SAVE
	"", //dummy entry for TERRAIN_DECAL_NONE
	"EXHordeC_UP", //enthusiastic with fanaticism
	"EXChemSuit", //Marks a unit as having chemical suit on
#else
	"EXHordeC_UP", //enthusiastic with fanaticism
	"EXChemSuit", //Marks a unit as having chemical suit on
	"", //dummy entry for TERRAIN_DECAL_NONE
#endif
	"" //dummy entry for TERRAIN_DECAL_SHADOW_TEXTURE
};

const UnsignedInt NO_NEXT_DURATION = 0xffffffff;

//-------------------------------------------------------------------------------------------------
W3DAnimationInfo::W3DAnimationInfo(const AsciiString& name, Bool isIdle, Real distanceCovered) :
#ifdef RETAIN_ANIM_HANDLES
	m_handle(nullptr),
	m_naturalDurationInMsec(0),
#else
	m_naturalDurationInMsec(-1),
#endif
	m_name(name),
	m_isIdleAnim(isIdle),
	m_distanceCovered(distanceCovered)
{
}

//-------------------------------------------------------------------------------------------------
W3DAnimationInfo::W3DAnimationInfo( const W3DAnimationInfo &r ) :
	m_name(r.m_name),
#ifdef RETAIN_ANIM_HANDLES
	m_handle(r.m_handle),
#endif
	m_distanceCovered(r.m_distanceCovered),
	m_isIdleAnim(r.m_isIdleAnim),
	m_naturalDurationInMsec(r.m_naturalDurationInMsec),
	m_playbackMode(r.m_playbackMode),
	m_minSpeed(r.m_minSpeed),
	m_maxSpeed(r.m_maxSpeed),
	m_blendFrames(r.m_blendFrames),
	m_mustCompleteBlend(r.m_mustCompleteBlend),
	m_useWeaponTiming(r.m_useWeaponTiming),
	m_priority(r.m_priority)
{
#ifdef RETAIN_ANIM_HANDLES
	if (m_handle)
		m_handle->Add_Ref();
#endif
}

//-------------------------------------------------------------------------------------------------
W3DAnimationInfo& W3DAnimationInfo::operator=(const W3DAnimationInfo &r)
{
	m_name = r.m_name;
	m_distanceCovered = r.m_distanceCovered;
	m_naturalDurationInMsec = r.m_naturalDurationInMsec;
	m_isIdleAnim = r.m_isIdleAnim;
	m_playbackMode = r.m_playbackMode;
	m_minSpeed = r.m_minSpeed;
	m_maxSpeed = r.m_maxSpeed;
	m_blendFrames = r.m_blendFrames;
	m_mustCompleteBlend = r.m_mustCompleteBlend;
	m_useWeaponTiming = r.m_useWeaponTiming;
	m_priority = r.m_priority;

#ifdef RETAIN_ANIM_HANDLES
	REF_PTR_RELEASE(m_handle);
	m_handle = r.m_handle;
	if (m_handle)
		m_handle->Add_Ref();
#endif

	return (*this);
}


void W3DAnimationInfo::setPlayback(RenderObjClass::AnimMode mode, Real minSpeed, Real maxSpeed, Real blendFrames, Bool mustCompleteBlend)
{
	m_playbackMode = mode;
	m_minSpeed = minSpeed;
	m_maxSpeed = maxSpeed;
	m_blendFrames = blendFrames;
	m_mustCompleteBlend = mustCompleteBlend;
}

//-------------------------------------------------------------------------------------------------
// note that this now returns an ADDREFED handle, which must be released by the caller!
HAnimClass* W3DAnimationInfo::getAnimHandle() const
{
#ifdef RETAIN_ANIM_HANDLES
	if (m_handle == nullptr)
	{
		// Get_HAnim addrefs it, so we'll have to release it in our dtor.
		m_handle = W3DDisplay::m_assetManager->Get_HAnim(m_name.str());
		DEBUG_ASSERTCRASH(m_handle, ("*** ASSET ERROR: animation %s not found",m_name.str()));
		if (m_handle)
		{
			m_naturalDurationInMsec = m_handle->Get_Num_Frames() * 1000.0f / m_handle->Get_Frame_Rate();
		}
	}
	// since we have it locally, must addref.
	if (m_handle)
		m_handle->Add_Ref();
	return m_handle;
#else
	HAnimClass* handle = W3DDisplay::m_assetManager->Get_HAnim(m_name.str());
	DEBUG_ASSERTCRASH(handle, ("*** ASSET ERROR: animation %s not found",m_name.str()));
	if (handle != nullptr && m_naturalDurationInMsec < 0)
	{
		m_naturalDurationInMsec = handle->Get_Num_Frames() * 1000.0f / handle->Get_Frame_Rate();
	}
	// since Get_HAnim() returns an addrefed handle, we must NOT addref here.
	//if (handle)
	//	handle->Add_Ref();
	return handle;
#endif
}

//-------------------------------------------------------------------------------------------------
W3DAnimationInfo::~W3DAnimationInfo()
{
#ifdef RETAIN_ANIM_HANDLES
	REF_PTR_RELEASE(m_handle);
	m_handle = nullptr;
#endif
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::preloadAssets( TimeOfDay timeOfDay, Real scale )
{
	// load this asset
	if( m_modelName.isEmpty() == FALSE )
	{
		TheDisplay->preloadModelAssets( m_modelName );
	}

	// this can be called from the client, which is problematic
//	validateStuff(nullptr, getDrawable()->getScale());
	//validateCachedBones(nullptr, scale);
	//validateTurretInfo();
	//validateWeaponBarrelInfo();
}

void ModelConditionInfo::preloadClientAssets( Real scale, std::unordered_set<std::string>& seen ) const
{
	if( W3DDisplay::m_assetManager == nullptr )
		return;

	if( m_modelName.isEmpty() == FALSE && seen.insert( std::string( "m:" ) + m_modelName.str() ).second )
	{
		RenderObjClass* robj = W3DDisplay::m_assetManager->Create_Render_Obj( m_modelName.str(), scale, 0 );
		if( robj && TheDisplay )
			static_cast<W3DDisplay*>( TheDisplay )->preloadRenderObjectGpu( *robj );
		REF_PTR_RELEASE( robj );
	}

	for( W3DAnimationVector::const_iterator it = m_animations.begin(); it != m_animations.end(); ++it )
	{
		if( seen.insert( std::string( "a:" ) + it->getName().str() ).second )
		{
			HAnimClass* h = it->getAnimHandle();
			REF_PTR_RELEASE( h );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::addPublicBone(const AsciiString& boneName) const
{
	if (boneName.isEmpty() || boneName.isNone())
		return;

	AsciiString tmp = boneName;
	tmp.toLower();
	if (std::find(m_publicBones.begin(), m_publicBones.end(), tmp) == m_publicBones.end())
	{
		m_publicBones.push_back(tmp);
	}
}

void ModelConditionInfo::requirePublicBone(const AsciiString& boneName, Real scale) const
{
	AsciiString name = boneName;
	name.toLower();
	if (!isValidTimeToCalcLogicStuff() || std::find(m_publicBones.begin(), m_publicBones.end(), name) != m_publicBones.end())
		return;
	addPublicBone(name);
	if (findPristineBone(NAMEKEY(name), nullptr))
		return;
	m_validStuff &= ~PRISTINE_BONES_VALID;
	validateCachedBones(scale);
}

//-------------------------------------------------------------------------------------------------
Bool ModelConditionInfo::matchesMode(Bool night, Bool snowy) const
{
	for (std::vector<ModelConditionFlags>::const_iterator it = m_conditionsYesVec.begin();
				it != m_conditionsYesVec.end();
				++it)
	{
		if (it->test(MODELCONDITION_NIGHT) == (night) &&
				it->test(MODELCONDITION_SNOW) == (snowy))
		{
			return true;
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
inline Bool testFlagBit(Int flags, Int bit)
{
	return (flags & (1<<bit)) != 0;
}

//-------------------------------------------------------------------------------------------------
static Bool findSingleBone(RenderObjClass* robj, const AsciiString& boneName, Matrix3D& mtx, Int& boneIndex)
{
	if (boneName.isNone() || boneName.isEmpty())
		return false;

	boneIndex = robj->Get_Bone_Index(boneName.str());
	if (boneIndex != 0)
	{
		mtx = robj->Get_Bone_Transform(boneIndex);
		return true;
	}
	else
	{
		return false;
	}
}

//-------------------------------------------------------------------------------------------------
static Bool findSingleSubObj(RenderObjClass* robj, const AsciiString& boneName, Matrix3D& mtx, Int& boneIndex)
{
	if (boneName.isNone() || boneName.isEmpty())
		return false;

	RenderObjClass* childObject = robj->Get_Sub_Object_By_Name(boneName.str());
	if (childObject)
	{
		mtx = childObject->Get_Transform();

		// you'd think this would work, but, it does not. do it the hard way.
		// boneIndex = childObject->Get_Sub_Object_Bone_Index(childObject);

		for (Int subObj = 0; subObj < robj->Get_Num_Sub_Objects(); subObj++)
		{
			RenderObjClass* test = robj->Get_Sub_Object(subObj);
			if (test == childObject)
			{
				boneIndex = robj->Get_Sub_Object_Bone_Index(0, subObj);
#if defined(RTS_DEBUG)
				test->Release_Ref();
				test = robj->Get_Sub_Object_On_Bone(0, boneIndex);
				DEBUG_ASSERTCRASH(test != nullptr && test == childObject, ("*** ASSET ERROR: Hmm, bone problem"));
#endif
			}
			if (test) test->Release_Ref();
		}

		childObject->Release_Ref();

		return true;
	}
	else
	{
		return false;
	}
}

static Bool isPassengerSeatBone(const AsciiString& prefix, const char* boneName)
{
	const size_t length = prefix.getLength();
	if (length == 0 || strnicmp(boneName, prefix.str(), length) != 0)
		return FALSE;
	const char* suffix = boneName + length;
	return suffix[strspn(suffix, "0123456789")] == 0;
}

//-------------------------------------------------------------------------------------------------
static Bool doSingleBoneName(RenderObjClass* robj, const AsciiString& boneName, PristineBoneInfoMap& map)
{
	Bool foundAsBone = false;
	Bool foundAsSubObj = false;

	PristineBoneInfo info;
	AsciiString tmp;

	AsciiString boneNameTmp = boneName;
	boneNameTmp.toLower();	// convert to all-lowercase to avoid case sens issues later

	setFPMode();

	if (findSingleBone(robj, boneNameTmp, info.mtx, info.boneIndex))
	{
//DEBUG_LOG(("added bone %s",boneNameTmp.str()));
		BONEPOS_LOG(("Caching bone %s (index %d)", boneNameTmp.str(), info.boneIndex));
		BONEPOS_DUMPMATRIX3D(&(info.mtx));

		map[NAMEKEY(boneNameTmp)] = info;
		foundAsBone = true;
	}

	for (Int i = 1; i <= 99; ++i)
	{
		tmp.format("%s%02d", boneNameTmp.str(), i);
		if (findSingleBone(robj, tmp, info.mtx, info.boneIndex))
		{
//DEBUG_LOG(("added bone %s",tmp.str()));
			BONEPOS_LOG(("Caching bone %s (index %d)", tmp.str(), info.boneIndex));
			BONEPOS_DUMPMATRIX3D(&(info.mtx));
			map[NAMEKEY(tmp)] = info;
			foundAsBone = true;
		}
		else
		{
			break;
		}
	}

	if (!foundAsBone)
	{
		if (findSingleSubObj(robj, boneNameTmp, info.mtx, info.boneIndex))
		{
//DEBUG_LOG(("added subobj %s",boneNameTmp.str()));
			BONEPOS_LOG(("Caching bone from subobject %s (index %d)", boneNameTmp.str(), info.boneIndex));
			BONEPOS_DUMPMATRIX3D(&(info.mtx));
			map[NAMEKEY(boneNameTmp)] = info;
			foundAsSubObj = true;
		}

		for (Int i = 1; i <= 99; ++i)
		{
			tmp.format("%s%02d", boneNameTmp.str(), i);
			if (findSingleSubObj(robj, tmp, info.mtx, info.boneIndex))
			{
//DEBUG_LOG(("added subobj %s",tmp.str()));
				BONEPOS_LOG(("Caching bone from subobject %s (index %d)", tmp.str(), info.boneIndex));
				BONEPOS_DUMPMATRIX3D(&(info.mtx));
				map[NAMEKEY(tmp)] = info;
				foundAsSubObj = true;
			}
			else
			{
				break;
			}
		}
	}

	return foundAsBone || foundAsSubObj;
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::validateStuff(Real scale, const std::vector<AsciiString>& extraPublicBones) const
{
// srj sez: hm, this doesn't make sense; I think we really do need to validate transition states.
//	if (m_transition != NO_TRANSITION)
//		return;

	loadAnimations();
	if (!(m_validStuff & PUBLIC_BONES_VALID) && isValidTimeToCalcLogicStuff())
	{
		for (std::vector<AsciiString>::const_iterator bone_it = extraPublicBones.begin(); bone_it != extraPublicBones.end(); ++bone_it)
		{
			addPublicBone(*bone_it);
		}
		m_validStuff |= PUBLIC_BONES_VALID;
	}
	validateCachedBones(scale);
	validateTurretInfo();
	validateWeaponBarrelInfo();
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::validateCachedBones(Real scale) const
{
	RT_ACCESS_WRITE("W3DModelDraw.cachedBones");
	//DEBUG_ASSERTCRASH(isValidTimeToCalcLogicStuff(), ("calling validateCachedBones() from in GameClient!"));
	if (m_validStuff & PRISTINE_BONES_VALID)
		return;

	if (!isValidTimeToCalcLogicStuff())
	{
		m_pristineBones.clear();
		m_validStuff &= ~PRISTINE_BONES_VALID;
		return;
	}

	setFPMode();

	BONEPOS_LOG(("Validating bones for %s: %s", m_modelName.str(), getDescription().str()));
	//BONEPOS_LOG(("Passing in valid render obj: %d", (robj != 0)));
	BONEPOS_DUMPREAL(scale);

	m_pristineBones.clear();

	// go ahead and set this here, in case we return early.
	m_validStuff |= PRISTINE_BONES_VALID;

	if (m_modelName.isEmpty())
		return;

	RenderThreadQuiesceScope quiesce(TheDisplay);
	RenderObjClass* robj = W3DDisplay::m_assetManager->Create_Render_Obj(m_modelName.str(), scale, 0);
	DEBUG_ASSERTCRASH(robj, ("*** ASSET ERROR: Model %s not found!",m_modelName.str()));
	if (!robj)
		return;

	HAnimClass* animToUse = m_animations.empty() ? nullptr : m_animations.front().getAnimHandle();
	if (animToUse != nullptr)
	{
		const Int lastFrame = animToUse->Get_Num_Frames() - 1;
		Int whichFrame = testFlagBit(m_flags, PRISTINE_BONE_POS_IN_FINAL_FRAME) ? lastFrame : 0;
		if (m_pristineBoneFrame >= 0)
			whichFrame = min(m_pristineBoneFrame, lastFrame);
		robj->Set_Animation(animToUse, whichFrame, RenderObjClass::ANIM_MODE_MANUAL);
		// must balance the addref, above
		REF_PTR_RELEASE(animToUse);
		animToUse = nullptr;
	}

	robj->Set_Transform(Matrix3D(true));

	if (TheGlobalData)
	{
		for (std::vector<AsciiString>::const_iterator it = TheGlobalData->m_standardPublicBones.begin(); it != TheGlobalData->m_standardPublicBones.end(); ++it)
		{
			if (!doSingleBoneName(robj, *it, m_pristineBones))
			{
				// don't crash here, since these are catch-all global bones and won't be present in most models.
				//DEBUG_CRASH(("public bone %s (and variations thereof) not found in model %s!",it->str(),m_modelName.str()));
			}
			//else
			//{
			//	DEBUG_LOG(("global bone %s (or variations thereof) found in model %s",it->str(),m_modelName.str()));
			//}
		}
	}
	for (std::vector<AsciiString>::const_iterator it = m_publicBones.begin(); it != m_publicBones.end(); ++it)
	{
		if (!doSingleBoneName(robj, *it, m_pristineBones))
		{
			// DO crash here, since we specifically requested this bone for this model
			DEBUG_CRASH(("*** ASSET ERROR: public bone '%s' (and variations thereof) not found in model %s!",it->str(),m_modelName.str()));
		}
		//else
		//{
		//	DEBUG_LOG(("extra bone %s (or variations thereof) found in model %s",it->str(),m_modelName.str()));
		//}
	}

	REF_PTR_RELEASE(robj);
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::validateWeaponBarrelInfo() const
{
	//DEBUG_ASSERTCRASH(isValidTimeToCalcLogicStuff(), ("calling validateWeaponBarrelInfo() from in GameClient!"));
	if (m_validStuff & BARRELS_VALID)
		return;

	if (!isValidTimeToCalcLogicStuff())
	{
		return;
	}

	setFPMode();

	for (int wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
	{
		m_weaponBarrelInfoVec[wslot].clear();
		m_hasRecoilBonesOrMuzzleFlashes[wslot] = false;

		const AsciiString& fxBoneName = m_weaponFireFXBoneName[wslot];
		const AsciiString& recoilBoneName = m_weaponRecoilBoneName[wslot];
		const AsciiString& mfName = m_weaponMuzzleFlashName[wslot];
		const AsciiString& plbName = m_weaponProjectileLaunchBoneName[wslot];

// a useful tool for finding missing INI entries in the weapon-bone block
// since this class has no idea which object it refers to, it must assume that the projectilelaunchbonename
// is required if the fxBoneName is specified
// this is not always true, since some weapons have no launched projectiles, hence the caveat in the assert message
//#if defined(RTS_DEBUG)
//    if (
//          ( m_modelName.startsWith("UV") || m_modelName.startsWith("NV") || m_modelName.startsWith("AV") ||
//            m_modelName.startsWith("uv") || m_modelName.startsWith("nv") || m_modelName.startsWith("av")
//          )
//
//          && fxBoneName.isNotEmpty()
//
//      )
//    DEBUG_ASSERTCRASH( plbName.isNotEmpty(), ("You appear to have a missing projectilelaunchbonename. \n Promptly ignore this assert if this model is used by a non-projectile-weapon-bearing unit\nModel name = %s.", m_modelName.str()) );
//#endif

		if (fxBoneName.isNotEmpty() || recoilBoneName.isNotEmpty() || mfName.isNotEmpty() || plbName.isNotEmpty())
		{
			Int prevFxBone = 0;
			Matrix3D prevFxOffsetMtx(true);
			char buffer[256];
			for (Int i = 1; i <= 99; ++i)
			{
				WeaponBarrelInfo info;
				info.m_projectileOffsetMtx.Make_Identity();

				if (!recoilBoneName.isEmpty())
				{
					snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", recoilBoneName.str(), i);
					findPristineBone(NAMEKEY(buffer), &info.m_recoilBone);
				}
				if (!mfName.isEmpty())
				{
					snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", mfName.str(), i);
					findPristineBone(NAMEKEY(buffer), &info.m_muzzleFlashBone);
#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
					if (info.m_muzzleFlashBone)
						info.m_muzzleFlashBoneName = buffer;
#endif
				}
				if (!fxBoneName.isEmpty())
				{
					snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", fxBoneName.str(), i);
					const Matrix3D* fxMtx = findPristineBone(NAMEKEY(buffer), &info.m_fxBone);
					if (fxMtx != nullptr)
						info.m_fxOffsetMtx = *fxMtx;
					if (info.m_fxBone == 0 && info.m_muzzleFlashBone != 0)
					{
						info.m_fxBone = prevFxBone;
						info.m_fxOffsetMtx = prevFxOffsetMtx;
					}
				}

				Int plbBoneIndex = 0;
				if (!plbName.isEmpty())
				{
					snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", plbName.str(), i);
					const Matrix3D* mtx = findPristineBone(NAMEKEY(buffer), &plbBoneIndex);
					if (mtx != nullptr)
						info.m_projectileOffsetMtx = *mtx;
				}

				if (info.m_fxBone == 0 && info.m_recoilBone == 0 && info.m_muzzleFlashBone == 0 && plbBoneIndex == 0)
					break;

				CRCDEBUG_LOG(("validateWeaponBarrelInfo() - model name %s wslot %d", m_modelName.str(), wslot));
				DUMPMATRIX3D(&(info.m_projectileOffsetMtx));
				BONEPOS_LOG(("validateWeaponBarrelInfo() - model name %s wslot %d", m_modelName.str(), wslot));
				BONEPOS_DUMPMATRIX3D(&(info.m_projectileOffsetMtx));
				m_weaponBarrelInfoVec[wslot].push_back(info);

				if (info.m_recoilBone != 0 || info.m_muzzleFlashBone != 0)
					m_hasRecoilBonesOrMuzzleFlashes[wslot] = true;

				prevFxBone = info.m_fxBone;
				prevFxOffsetMtx = info.m_fxOffsetMtx;
			}

			if (m_weaponBarrelInfoVec[wslot].empty())
			{
				// try the unadorned names
				WeaponBarrelInfo info;
				if (!recoilBoneName.isEmpty())
					findPristineBone(NAMEKEY(recoilBoneName), &info.m_recoilBone);

				if (!mfName.isEmpty())
					findPristineBone(NAMEKEY(mfName), &info.m_muzzleFlashBone);

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
				if (info.m_muzzleFlashBone)
					info.m_muzzleFlashBoneName = mfName;
#endif

				const Matrix3D* plbMtx = plbName.isEmpty() ? nullptr : findPristineBone(NAMEKEY(plbName), nullptr);
				if (plbMtx != nullptr)
					info.m_projectileOffsetMtx = *plbMtx;
				else
					info.m_projectileOffsetMtx.Make_Identity();

				if (!fxBoneName.isEmpty())
				{
					const Matrix3D* fxMtx = findPristineBone(NAMEKEY(fxBoneName), &info.m_fxBone);
					if (fxMtx != nullptr)
						info.m_fxOffsetMtx = *fxMtx;
				}

				if (info.m_fxBone != 0 || info.m_recoilBone != 0 || info.m_muzzleFlashBone != 0 || plbMtx != nullptr)
				{
					CRCDEBUG_LOG(("validateWeaponBarrelInfo() - model name %s (unadorned) wslot %d", m_modelName.str(), wslot));
					DUMPMATRIX3D(&(info.m_projectileOffsetMtx));
					BONEPOS_LOG(("validateWeaponBarrelInfo() - model name %s (unadorned) wslot %d", m_modelName.str(), wslot));
					BONEPOS_DUMPMATRIX3D(&(info.m_projectileOffsetMtx));
					m_weaponBarrelInfoVec[wslot].push_back(info);
					if (info.m_recoilBone != 0 || info.m_muzzleFlashBone != 0)
						m_hasRecoilBonesOrMuzzleFlashes[wslot] = true;
				}
				else
				{
					CRCDEBUG_LOG(("validateWeaponBarrelInfo() - model name %s (unadorned) found nothing", m_modelName.str()));
					BONEPOS_LOG(("validateWeaponBarrelInfo() - model name %s (unadorned) found nothing", m_modelName.str()));
				}
			}

			DEBUG_ASSERTCRASH(!(m_modelName.isNotEmpty() && m_weaponBarrelInfoVec[wslot].empty()), ("*** ASSET ERROR: No fx bone named '%s' found in model %s!",fxBoneName.str(),m_modelName.str()));
		}
	}
	m_validStuff |= BARRELS_VALID;
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::validateTurretInfo() const
{
	//DEBUG_ASSERTCRASH(isValidTimeToCalcLogicStuff(), ("calling validateTurretInfo() from in GameClient!"));
	if (m_validStuff & TURRETS_VALID)
		return;

	setFPMode();

	for (int tslot = 0; tslot < MAX_TURRETS; ++tslot)
	{
		TurretInfo& tur = m_turrets[tslot];
		if (!isValidTimeToCalcLogicStuff() || m_modelName.isEmpty())
		{
			tur.m_turretAngleBone = 0;
			tur.m_turretPitchBone = 0;
			continue;
		}

		if (tur.m_turretAngleNameKey != NAMEKEY_INVALID)
		{
			if (findPristineBone(tur.m_turretAngleNameKey, &tur.m_turretAngleBone) == nullptr)
			{
				DEBUG_CRASH(("*** ASSET ERROR: TurretBone %s not found! (%s)",KEYNAME(tur.m_turretAngleNameKey).str(),m_modelName.str()));
				tur.m_turretAngleBone = 0;
			}
		}
		else
		{
			tur.m_turretAngleBone = 0;
		}

		if (tur.m_turretPitchNameKey != NAMEKEY_INVALID)
		{
			if (findPristineBone(tur.m_turretPitchNameKey, &tur.m_turretPitchBone) == nullptr)
			{
				DEBUG_CRASH(("*** ASSET ERROR: TurretBone %s not found! (%s)",KEYNAME(tur.m_turretPitchNameKey).str(),m_modelName.str()));
				tur.m_turretPitchBone = 0;
			}
		}
		else
		{
			tur.m_turretPitchBone = 0;
		}
	}

	if (isValidTimeToCalcLogicStuff())
	{
		m_validStuff |= TURRETS_VALID;
	}
}

//-------------------------------------------------------------------------------------------------
const Matrix3D* ModelConditionInfo::findPristineBone(NameKeyType boneName, Int* boneIndex) const
{
	DEBUG_ASSERTCRASH((m_validStuff & PRISTINE_BONES_VALID), ("*** ASSET ERROR: bones are not valid"));
	if (!(m_validStuff & PRISTINE_BONES_VALID))
	{
		// set it to zero, some callers rely on this
		if (boneIndex)
			*boneIndex = 0;
		return nullptr;
	}

	if (boneName == NAMEKEY_INVALID)
	{
		// set it to zero, some callers rely on this
		if (boneIndex)
			*boneIndex = 0;
		return nullptr;
	}

	PristineBoneInfoMap::const_iterator it = m_pristineBones.find(boneName);
	if (it != m_pristineBones.end())
	{
		if (boneIndex)
			*boneIndex = it->second.boneIndex;
		return &it->second.mtx;
	}
	else
	{
		// set it to zero -- some callers rely on this!
		if (boneIndex)
			*boneIndex = 0;
		return nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
Bool ModelConditionInfo::findPristineBonePos(NameKeyType boneName, Coord3D& pos) const
{
	const Matrix3D* mtx = findPristineBone(boneName, nullptr);
	if (mtx)
	{
		Vector3 v = mtx->Get_Translation();
		pos.x = v.X;
		pos.y = v.Y;
		pos.z = v.Z;
		return true;
	}
	else
	{
		pos.zero();
		return false;
	}
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::loadAnimations() const
{
#ifdef RETAIN_ANIM_HANDLES
	for (W3DAnimationVector::const_iterator it2 = m_animations.begin(); it2 != m_animations.end(); ++it2)
	{
		HAnimClass* h = it2->getAnimHandle();	// just force it to get loaded
		REF_PTR_RELEASE(h);
		h = nullptr;
	}
#else
	// srj sez: I think there is no real reason to preload these all anymore. things that need the anims
	// (for bones) will force an implicit load anyway, but there's no point in forcibly loading the anims
	// that don't contain interesting logical bones.
#endif
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::clear()
{
	int i;
#if defined(RTS_DEBUG)
	m_description.clear();
#endif
	m_conditionsYesVec.clear();
	m_modelName.clear();
	m_textureSwaps.clear();
	for (i = 0; i < MAX_TURRETS; ++i)
	{
		m_turrets[i].clear();
	}
	m_hideShowVec.clear();
	for (i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		m_weaponFireFXBoneName[i].clear();
		m_weaponRecoilBoneName[i].clear();
		m_weaponMuzzleFlashName[i].clear();
		m_weaponProjectileLaunchBoneName[i].clear();
		m_weaponBarrelInfoVec[i].clear();
		m_hasRecoilBonesOrMuzzleFlashes[i] = false;
	}
	m_particleSysBones.clear();
	m_animations.clear();
	m_flags = 0;
	m_transitionKey = NAMEKEY_INVALID;
	m_allowToFinishKey = NAMEKEY_INVALID;
	m_iniReadFlags = 0;
	m_mode = RenderObjClass::ANIM_MODE_ONCE;
	m_transitionSig = NO_TRANSITION;
	m_animMinSpeedFactor = 1.0f;
	m_animMaxSpeedFactor = 1.0f;
	m_pristineBoneFrame = -1;
	m_enteringStateFX = nullptr;
	m_pristineBones.clear();
	m_validStuff = 0;
}

//-------------------------------------------------------------------------------------------------
W3DModelDrawModuleData::W3DModelDrawModuleData() :
	m_validated(0),
	m_okToChangeModelColor(false),
  m_particlesAttachedToAnimatedBones(false),
	m_animationsRequirePower(true),
#ifdef CACHE_ATTACH_BONE
	m_attachToDrawableBoneOffsetValid(false),
#endif
#if RTS_GENERALS
	m_minLODRequired(STATIC_GAME_LOD_LOW),
#else
	m_minLODRequired(STATIC_GAME_LOD_VERY_LOW),
#endif
	m_defaultState(-1)
{
	const Real MAX_SHIFT = 3.0f;
	const Real INITIAL_RECOIL_RATE = 2.0f;
	const Real RECOIL_DAMPING = 0.4f;
	const Real SETTLE_RATE = 0.065f;

	m_projectileBoneFeedbackEnabledSlots = 0;
	m_initialRecoil = INITIAL_RECOIL_RATE;
	m_maxRecoil = MAX_SHIFT;
	m_recoilDamping = RECOIL_DAMPING;
	m_recoilSettle = SETTLE_RATE;


  m_receivesDynamicLights = TRUE;

	// m_ignoreConditionStates defaults to all zero, which is what we want
}

//-------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::validateStuffForTimeAndWeather(const Drawable* draw, Bool night, Bool snowy) const
{
	if (!isValidTimeToCalcLogicStuff())
		return;

	enum
	{
		NORMAL			= 0x0001,
		NIGHT				= 0x0002,
		SNOWY				= 0x0004,
		NIGHT_SNOWY	= 0x0008
	};

	Int mode;
	if (night)
	{
		mode = (snowy) ? NIGHT_SNOWY : NIGHT;
	}
	else
	{
		mode = (snowy) ? SNOWY : NORMAL;
	}

	if (m_validated & mode)
		return;

	m_validated |= mode;

	ModelConditionVector::iterator c_it = m_conditionStates.begin();
	for (; c_it != m_conditionStates.end(); ++c_it)
	{
		if (!c_it->matchesMode(false, false) && !c_it->matchesMode(night, snowy))
			continue;

		c_it->validateStuff(draw->getScale(), m_extraPublicBones);
	}

	for (TransitionMap::iterator t_it = m_transitionMap.begin(); t_it != m_transitionMap.end(); ++t_it)
	{
		// here's the tricky part: only want to load the anims for this one if there is at least one
		// source AND at least one dest state that matches the current mode
		NameKeyType src = recoverSrcState(t_it->first);
		NameKeyType dst = recoverDstState(t_it->first);

		Bool a = false;
		Bool b = false;
		for (c_it = m_conditionStates.begin(); c_it != m_conditionStates.end(); ++c_it)
		{

			if (!a && c_it->m_transitionKey == src && c_it->matchesMode(night, snowy))
				a = true;

			if (!b && c_it->m_transitionKey == dst && c_it->matchesMode(night, snowy))
				b = true;

		}
		if (a && b)
		{
			t_it->second.loadAnimations();
			// nope -- transition states don't get public bones.
			//it->addPublicBone(m_extraPublicBones);

		// srj sez: hm, this doesn't make sense; I think we really do need to validate transition states.
			t_it->second.validateStuff(draw->getScale(), m_extraPublicBones);
		}
	}
}

//-------------------------------------------------------------------------------------------------
W3DModelDrawModuleData::~W3DModelDrawModuleData()
{
	m_conditionStateMap.clear();
}

//-------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::preloadAssets( TimeOfDay timeOfDay, Real scale ) const
{

	for( ModelConditionVector::iterator it = m_conditionStates.begin();
			 it != m_conditionStates.end();
			 ++it )
	{

		it->preloadAssets( timeOfDay, scale );

	}

}

void W3DModelDrawModuleData::preloadClientAssets( Real scale, std::unordered_set<std::string>& seen ) const
{
	for( ModelConditionVector::const_iterator it = m_conditionStates.begin(); it != m_conditionStates.end(); ++it )
		it->preloadClientAssets( scale, seen );

	for( TransitionMap::const_iterator it = m_transitionMap.begin(); it != m_transitionMap.end(); ++it )
		it->second.preloadClientAssets( scale, seen );
}

//-------------------------------------------------------------------------------------------------
AsciiString W3DModelDrawModuleData::getBestModelNameForWB(const ModelConditionFlags& c) const
{
	const ModelConditionInfo* info = findBestInfo(c);
	if (info)
		return info->m_modelName;
	return AsciiString::TheEmptyString;
}

#ifdef CACHE_ATTACH_BONE
//-------------------------------------------------------------------------------------------------
const Vector3* W3DModelDrawModuleData::getAttachToDrawableBoneOffset(const ModelBoneSource& source) const
{
	if (m_attachToDrawableBone.isEmpty())
	{
		return nullptr;
	}
	else
	{
		if (!m_attachToDrawableBoneOffsetValid)
		{
		// must use pristine bone here since the result is used by logic
			Matrix3D boneMtx;
			if (source.getPristineBonePositions(m_attachToDrawableBone.str(), 0, nullptr, &boneMtx, 1) == 1)
			{
				m_attachToDrawableBoneOffset = boneMtx.Get_Translation();
				m_attachToDrawableBoneOffsetValid = true;
			}
			else
			{
				m_attachToDrawableBoneOffset.X = 0;
				m_attachToDrawableBoneOffset.Y = 0;
				m_attachToDrawableBoneOffset.Z = 0;
			}
		}
		return &m_attachToDrawableBoneOffset;
	}
}
#endif

//-------------------------------------------------------------------------------------------------
enum ParseCondStateType CPP_11(: Int)
{
	PARSE_NORMAL,
	PARSE_DEFAULT,
	PARSE_TRANSITION,
	PARSE_ALIAS
};

//-------------------------------------------------------------------------------------------------
static void parseAsciiStringLC( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	AsciiString* asciiString = (AsciiString *)store;
	*asciiString = ini->getNextAsciiString();
	asciiString->toLower();
}

//-------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  ModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "InitialRecoilSpeed",	INI::parseVelocityReal, nullptr, offsetof(W3DModelDrawModuleData, m_initialRecoil) },
		{ "MaxRecoilDistance",	INI::parseReal, nullptr, offsetof(W3DModelDrawModuleData, m_maxRecoil) },
		{ "RecoilDamping",	INI::parseReal, nullptr, offsetof(W3DModelDrawModuleData, m_recoilDamping) },
		{ "RecoilSettleSpeed",	INI::parseVelocityReal, nullptr, offsetof(W3DModelDrawModuleData, m_recoilSettle) },
		{ "OkToChangeModelColor",	INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_okToChangeModelColor) },
		{ "AnimationsRequirePower",	INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_animationsRequirePower) },
		{ "ParticlesAttachedToAnimatedBones",	INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_particlesAttachedToAnimatedBones) },
		{ "MinLODRequired",		INI::parseStaticGameLODLevel,	nullptr,	offsetof(W3DModelDrawModuleData, m_minLODRequired) },
		{ "ProjectileBoneFeedbackEnabledSlots", INI::parseBitString32, TheWeaponSlotTypeNames, offsetof(W3DModelDrawModuleData, m_projectileBoneFeedbackEnabledSlots) },
		{ "DefaultConditionState", W3DModelDrawModuleData::parseConditionState, (void*)PARSE_DEFAULT, 0 },
		{ "ConditionState", W3DModelDrawModuleData::parseConditionState, (void*)PARSE_NORMAL, 0 },
		{ "AliasConditionState", W3DModelDrawModuleData::parseConditionState, (void*)PARSE_ALIAS, 0 },
		{ "TransitionState", W3DModelDrawModuleData::parseConditionState, (void*)PARSE_TRANSITION, 0 },
		{ "TrackMarks", parseAsciiStringLC, nullptr, offsetof(W3DModelDrawModuleData, m_trackFile) },
		{ "ExtraPublicBone", INI::parseAsciiStringVectorAppend, nullptr, offsetof(W3DModelDrawModuleData, m_extraPublicBones) },
		{ "AttachToBoneInAnotherModule", parseAsciiStringLC, nullptr, offsetof(W3DModelDrawModuleData, m_attachToDrawableBone) },
		{ "IgnoreConditionStates", ModelConditionFlags::parseFromINI, nullptr, offsetof(W3DModelDrawModuleData, m_ignoreConditionStates) },
		{ "ReceivesDynamicLights", INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_receivesDynamicLights) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);

}

//-------------------------------------------------------------------------------------------------
enum AnimParseType CPP_11(: Int)
{
	ANIM_NORMAL,
	ANIM_IDLE
};

//-------------------------------------------------------------------------------------------------
static void parseAnimation(INI* ini, void *instance, void * /*store*/, const void* userData)
{
	// GeneralsX @bugfix BenderAI 13/02/2026 Use uintptr_t for pointer cast (fighter19 64-bit pattern)
	AnimParseType animType = (AnimParseType)(uintptr_t)userData;

	AsciiString animName = ini->getNextAsciiString();
	animName.toLower();

	const char* distanceCoveredToken = ini->getNextTokenOrNull();
	Real distanceCovered = distanceCoveredToken ? INI::scanReal(distanceCoveredToken) : 0;
	DEBUG_ASSERTCRASH(!(animType == ANIM_IDLE && distanceCovered != 0), ("You should not specify nonzero DistanceCovered values for Idle Anims"));

	const char* timesToRepeatToken = ini->getNextTokenOrNull();
	Int timesToRepeat = timesToRepeatToken ? INI::scanInt(timesToRepeatToken) : 1;
	if (timesToRepeat < 1) timesToRepeat = 1;

	W3DAnimationInfo animInfo(animName, (animType == ANIM_IDLE), distanceCovered);

	ModelConditionInfo* self = (ModelConditionInfo*)instance;
	if (self->m_iniReadFlags & (1<<ANIMS_COPIED_FROM_DEFAULT_STATE))
	{
		self->m_iniReadFlags &= ~((1<<ANIMS_COPIED_FROM_DEFAULT_STATE)|(1<<GOT_IDLE_ANIMS)|(1<<GOT_NONIDLE_ANIMS));
		self->m_animations.clear();
	}

	if (animInfo.isIdleAnim())
		self->m_iniReadFlags |= (1<<GOT_IDLE_ANIMS);
	else
		self->m_iniReadFlags |= (1<<GOT_NONIDLE_ANIMS);

	if (!animName.isEmpty() && !animName.isNone())
	{
		while (timesToRepeat--)
			self->m_animations.push_back(animInfo);
	}
}

//-------------------------------------------------------------------------------------------------
static void parseShowHideSubObject(INI* ini, void *instance, void *store, const void* userData)
{
	std::vector<ModelConditionInfo::HideShowSubObjInfo>* vec = (std::vector<ModelConditionInfo::HideShowSubObjInfo>*)store;
	AsciiString subObjName = ini->getNextAsciiString();
	subObjName.toLower();

	// handle "None"
	if (subObjName.isNone())
	{
		vec->clear();
		return;
	}

	while (subObjName.isNotEmpty())
	{
		Bool found = false;
		for (std::vector<ModelConditionInfo::HideShowSubObjInfo>::iterator it = vec->begin(); it != vec->end(); ++it)
		{
			if (stricmp(it->subObjName.str(), subObjName.str()) == 0)
			{
				it->hide = (userData != nullptr);
				found = true;
			}
		}

		if (!found)
		{
			ModelConditionInfo::HideShowSubObjInfo info;
			info.subObjName = subObjName;
			info.hide = (userData != nullptr);
			vec->push_back(info);
		}
		subObjName = ini->getNextAsciiString();
		subObjName.toLower();
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::showSubObject( const AsciiString& name, Bool show )
{
#if !RTS_GENERALS
	std::erase_if(m_clientLuaSubObjects, [&name](const auto& entry) { return entry.subObjName.compareNoCase(name) == 0; });
#endif
	if( name.isNotEmpty() )
	{
		Bool found = false;
		for( std::vector<ModelConditionInfo::HideShowSubObjInfo>::iterator it = m_subObjectVec.begin(); it != m_subObjectVec.end(); ++it )
		{
			if( stricmp( it->subObjName.str(), name.str() ) == 0 )
			{
				it->hide = !show;
				found = true;
			}
		}

		if( !found )
		{
			ModelConditionInfo::HideShowSubObjInfo info;
			info.subObjName = name;
			info.hide = !show;
			m_subObjectVec.push_back( info );
		}
	}
}

#if !RTS_GENERALS
void W3DModelDraw::showSubObjectForCurrentModel(const AsciiString& name, Bool show)
{
	if (name.isEmpty())
		return;
	const Bool hidden = !show;
	const auto entry = std::find_if(m_temporarySubObjects.begin(), m_temporarySubObjects.end(),
		[&](const auto& state) { return state.subObjName.compareNoCase(name) == 0; });
	if (entry == m_temporarySubObjects.end())
		m_temporarySubObjects.push_back({name, hidden});
	else if (entry->hide != hidden)
		entry->hide = hidden;
	else
		return;
	updateSubObjects();
}

Bool W3DModelDraw::getTemporarySubObjectHidden(const AsciiString& name, Bool& hidden) const
{
	const auto entry = std::find_if(m_temporarySubObjects.begin(), m_temporarySubObjects.end(),
		[&](const auto& state) { return state.subObjName.compareNoCase(name) == 0; });
	if (entry == m_temporarySubObjects.end())
		return FALSE;
	hidden = entry->hide;
	return TRUE;
}

void W3DModelDraw::setClientLuaSubObjectHidden(const AsciiString& name, Bool hidden)
{
	const auto found = std::find_if(m_clientLuaSubObjects.begin(), m_clientLuaSubObjects.end(),
		[&name](const auto& entry) { return entry.subObjName.compareNoCase(name) == 0; });
	if (found == m_clientLuaSubObjects.end())
		m_clientLuaSubObjects.push_back({name, hidden});
	else
		found->hide = hidden;
	if (m_renderObject)
		setSubObjectHidden(name, hidden);
}
#endif


//-------------------------------------------------------------------------------------------------
static void parseWeaponBoneName(INI* ini, void *instance, void * store, const void* /*userData*/)
{
	ModelConditionInfo* self = (ModelConditionInfo*)instance;
	AsciiString* arr = (AsciiString*)store;

	WeaponSlotType wslot = (WeaponSlotType)INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames);
	arr[wslot] = ini->getNextAsciiString();
	arr[wslot].toLower();
	if (arr[wslot].isNone())
		arr[wslot].clear();

	if (self)
		self->addPublicBone(arr[wslot]);
}

//-------------------------------------------------------------------------------------------------
static void parseParticleSysBone(INI* ini, void *instance, void * store, const void * /*userData*/)
{
	ParticleSysBoneInfo info;
	info.boneName = ini->getNextAsciiString();
	info.boneName.toLower();
	ini->parseParticleSystemTemplate(ini, instance, &(info.particleSystemTemplate), nullptr);
	ModelConditionInfo *self = (ModelConditionInfo *)instance;
	self->m_particleSysBones.push_back(info);
}

//-------------------------------------------------------------------------------------------------
static void parseRealRange( INI *ini, void *instance, void *store, const void* /*userData*/ )
{
	ModelConditionInfo *self = (ModelConditionInfo *)instance;

	const char *token = ini->getNextToken();
	self->m_animMinSpeedFactor = ini->scanReal( token );
	token = ini->getNextToken();
	self->m_animMaxSpeedFactor = ini->scanReal( token );
}

//-------------------------------------------------------------------------------------------------
static void parseLowercaseNameKey(INI* ini, void *instance, void * store, const void * /*userData*/)
{
	NameKeyType* key = (NameKeyType*)store;

	AsciiString tmp = ini->getNextToken();
	tmp.toLower();

	*key = NAMEKEY(tmp.str());
}

//-------------------------------------------------------------------------------------------------
static void parseBoneNameKey(INI* ini, void *instance, void * store, const void * /*userData*/)
{
	ModelConditionInfo* self = (ModelConditionInfo*)instance;
	NameKeyType* key = (NameKeyType*)store;

	AsciiString tmp = ini->getNextToken();
	tmp.toLower();

	if (self)
		self->addPublicBone(tmp);

	if (tmp.isEmpty() || tmp.isNone())
		*key = NAMEKEY_INVALID;
	else
		*key = NAMEKEY(tmp.str());
}

//-------------------------------------------------------------------------------------------------
static Bool doesStateExist(const ModelConditionVector& v, const ModelConditionFlags& f)
{
	for (ModelConditionVector::const_iterator it = v.begin(); it != v.end(); ++it)
	{
		for (Int i = it->getConditionsYesCount()-1; i >= 0; --i)
		{
			if (f == it->getNthConditionsYes(i))
				return true;
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
const FieldParse* W3DModelDrawModuleData::conditionStateParseTable()
{
	static const FieldParse myFieldParse[] =
	{
		{ "Model",	parseAsciiStringLC, nullptr, offsetof(ModelConditionInfo, m_modelName) },
		{ "Turret",	parseBoneNameKey, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretAngleNameKey) },
		{ "TurretArtAngle", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretArtAngle) },
		{ "TurretPitch",	parseBoneNameKey, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretPitchNameKey) },
		{ "TurretArtPitch", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretArtPitch) },
		{ "AltTurret",	parseBoneNameKey, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretAngleNameKey) },
		{ "AltTurretArtAngle", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretArtAngle) },
		{ "AltTurretPitch",	parseBoneNameKey, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretPitchNameKey) },
		{ "AltTurretArtPitch", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretArtPitch) },
		{ "ShowSubObject", parseShowHideSubObject, (void*)nullptr, offsetof(ModelConditionInfo, m_hideShowVec) },
		{ "HideSubObject", parseShowHideSubObject, (void*)1, offsetof(ModelConditionInfo, m_hideShowVec) },
		{ "WeaponFireFXBone", parseWeaponBoneName, nullptr, offsetof(ModelConditionInfo, m_weaponFireFXBoneName[0]) },
		{ "WeaponRecoilBone", parseWeaponBoneName, nullptr, offsetof(ModelConditionInfo, m_weaponRecoilBoneName[0]) },
		{ "WeaponMuzzleFlash", parseWeaponBoneName, nullptr, offsetof(ModelConditionInfo, m_weaponMuzzleFlashName[0]) },
		{ "WeaponLaunchBone", parseWeaponBoneName, nullptr, offsetof(ModelConditionInfo, m_weaponProjectileLaunchBoneName[0]) },
		{ "WeaponHideShowBone", parseWeaponBoneName, nullptr, offsetof(ModelConditionInfo, m_weaponProjectileHideShowName[0]) },
		{ "Animation", parseAnimation, (void*)ANIM_NORMAL, offsetof(ModelConditionInfo, m_animations), true },
		{ "IdleAnimation", parseAnimation, (void*)ANIM_IDLE, offsetof(ModelConditionInfo, m_animations) },
		{ "AnimationMode", INI::parseIndexList, TheAnimModeNames, offsetof(ModelConditionInfo, m_mode) },
		{ "TransitionKey", parseLowercaseNameKey, nullptr, offsetof(ModelConditionInfo, m_transitionKey) },
		{ "WaitForStateToFinishIfPossible", parseLowercaseNameKey, nullptr, offsetof(ModelConditionInfo, m_allowToFinishKey) },
		{ "Flags", INI::parseBitString32, ACBitsNames, offsetof(ModelConditionInfo, m_flags) },
		{ "ParticleSysBone", parseParticleSysBone, nullptr, 0 },
		{ "AnimationSpeedFactorRange", parseRealRange, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};

	return myFieldParse;
}

const char* const* W3DModelDrawModuleData::animationFlagNames()
{
	return ACBitsNames;
}

void W3DModelDrawModuleData::parseConditionState(INI* ini, void* instance, void*, const void* userData)
{
	ModelConditionInfo info;
	W3DModelDrawModuleData* self = (W3DModelDrawModuleData*)instance;
	// GeneralsX @bugfix BenderAI 13/02/2026 Use uintptr_t for pointer cast (fighter19 64-bit pattern)
	ParseCondStateType cst = (ParseCondStateType)(uintptr_t)userData;
	switch (cst)
	{
		case PARSE_DEFAULT:
		{
			if (self->m_defaultState >= 0)
			{
				DEBUG_CRASH(("*** ASSET ERROR: you may have only one default state!"));
				throw INI_INVALID_DATA;
			}
			else if (ini->getNextTokenOrNull())
			{
				DEBUG_CRASH(("*** ASSET ERROR: unknown keyword"));
				throw INI_INVALID_DATA;
			}
			else
			{
				if (!self->m_conditionStates.empty())
				{
					DEBUG_CRASH(("*** ASSET ERROR: when using DefaultConditionState, it must be the first state listed (%s)",TheThingTemplateBeingParsedName.str()));
					throw INI_INVALID_DATA;
				}

				// note, this is size(), not size()-1, since we haven't actually modified the list yet
				self->m_defaultState = self->m_conditionStates.size();
				//DEBUG_LOG(("set default state to %d",self->m_defaultState));

				// add an empty conditionstateflag set
				ModelConditionFlags blankConditions;
				info.m_conditionsYesVec.clear();
				info.m_conditionsYesVec.push_back(blankConditions);

	#if defined(RTS_DEBUG)
				info.m_description.clear();
				info.m_description.concat(TheThingTemplateBeingParsedName);
				info.m_description.concat(" DEFAULT");
	#endif
			}
		}
		break;

		case PARSE_TRANSITION:
		{
			AsciiString firstNm = ini->getNextToken();
			AsciiString secondNm = ini->getNextToken();
			firstNm.toLower();
			secondNm.toLower();
			NameKeyType firstKey = NAMEKEY(firstNm);
			NameKeyType secondKey = NAMEKEY(secondNm);

			if (firstKey == secondKey)
			{
				DEBUG_CRASH(("*** ASSET ERROR: You may not declare a transition between two identical states"));
				throw INI_INVALID_DATA;
			}

			if (self->m_defaultState >= 0)
			{
				info = self->m_conditionStates.at(self->m_defaultState);
				info.m_iniReadFlags |= (1<<ANIMS_COPIED_FROM_DEFAULT_STATE);
				info.m_transitionKey = NAMEKEY_INVALID;
				info.m_allowToFinishKey = NAMEKEY_INVALID;
			}

			info.m_transitionSig = buildTransitionSig(firstKey, secondKey);
	#if defined(RTS_DEBUG)
			info.m_description.clear();
			info.m_description.concat(TheThingTemplateBeingParsedName);
			info.m_description.concat(" TRANSITION: ");
			info.m_description.concat(firstNm);
			info.m_description.concat(" ");
			info.m_description.concat(secondNm);
	#endif

		}
		break;

		case PARSE_ALIAS:
		{
			if (self->m_conditionStates.empty())
			{
				DEBUG_CRASH(("*** ASSET ERROR: AliasConditionState must refer to the previous state!"));
				throw INI_INVALID_DATA;
			}

			ModelConditionInfo& prevState = self->m_conditionStates.at(self->m_conditionStates.size()-1);

			ModelConditionFlags conditionsYes;

	#if defined(RTS_DEBUG)
			AsciiString description;
			conditionsYes.parse(ini, &description);

			prevState.m_description.concat("\nAKA: ");
			prevState.m_description.concat(description);
	#else
			conditionsYes.parse(ini, nullptr);
	#endif

			if (conditionsYes.anyIntersectionWith(self->m_ignoreConditionStates))
			{
				DEBUG_CRASH(("You should not specify bits in a state once they are used in IgnoreConditionStates (%s)", TheThingTemplateBeingParsedName.str()));
				throw INI_INVALID_DATA;
			}

			if (doesStateExist(self->m_conditionStates, conditionsYes))
			{
				DEBUG_CRASH(("*** ASSET ERROR: duplicate condition states are not currently allowed"));
				throw INI_INVALID_DATA;
			}


			if (!conditionsYes.any() && self->m_defaultState >= 0)
			{
				DEBUG_CRASH(("*** ASSET ERROR: you may not specify both a Default state and a Conditions=None state"));
				throw INI_INVALID_DATA;
			}

			prevState.m_conditionsYesVec.push_back(conditionsYes);

			// yes, return, NOT break!
			return;
		}

		case PARSE_NORMAL:
		{
			if (self->m_defaultState >= 0 && cst != PARSE_ALIAS)
			{
				info = self->m_conditionStates.at(self->m_defaultState);
				info.m_iniReadFlags |= (1<<ANIMS_COPIED_FROM_DEFAULT_STATE);
				info.m_conditionsYesVec.clear();
			}
	// no, we do not currently require a default state, cuz it would break the exiting INI
	// files too badly. maybe someday.
	//	else
	//	{
	//		DEBUG_CRASH(("*** ASSET ERROR: you must specify a default state"));
	//		throw INI_INVALID_DATA;
	//	}

			ModelConditionFlags conditionsYes;
	#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
			AsciiString description;
			conditionsYes.parse(ini, &description);

			info.m_description.clear();
			info.m_description.concat(TheThingTemplateBeingParsedName);
			info.m_description.concat("\n         ");
			info.m_description.concat(description);
	#else
			conditionsYes.parse(ini, nullptr);
	#endif

			if (conditionsYes.anyIntersectionWith(self->m_ignoreConditionStates))
			{
				DEBUG_CRASH(("You should not specify bits in a state once they are used in IgnoreConditionStates (%s)", TheThingTemplateBeingParsedName.str()));
				throw INI_INVALID_DATA;
			}

			if (self->m_defaultState < 0 && self->m_conditionStates.empty() && conditionsYes.any())
			{
				// it doesn't actually NEED to be first, but it does need to be present, and this is the simplest way to enforce...
				DEBUG_CRASH(("*** ASSET ERROR: when not using DefaultConditionState, the first ConditionState must be for NONE (%s)",TheThingTemplateBeingParsedName.str()));
				throw INI_INVALID_DATA;
			}

			if (!conditionsYes.any() && self->m_defaultState >= 0)
			{
				DEBUG_CRASH(("*** ASSET ERROR: you may not specify both a Default state and a Conditions=None state"));
				throw INI_INVALID_DATA;
			}

			if (doesStateExist(self->m_conditionStates, conditionsYes))
			{
				DEBUG_CRASH(("*** ASSET ERROR: duplicate condition states are not currently allowed (%s)",info.m_description.str()));
				throw INI_INVALID_DATA;
			}

			DEBUG_ASSERTCRASH(info.m_conditionsYesVec.empty(), ("*** ASSET ERROR: nonempty m_conditionsYesVec.size(), see srj"));
			info.m_conditionsYesVec.clear();
			info.m_conditionsYesVec.push_back(conditionsYes);
		}
		break;
	}

	ini->initFromINI(&info, conditionStateParseTable());

	if (info.m_modelName.isEmpty())
	{
		DEBUG_CRASH(("*** ASSET ERROR: you must specify a model name"));
		throw INI_INVALID_DATA;
	}
	else if (info.m_modelName.isNone())
	{
		info.m_modelName.clear();
	}

	if ((info.m_iniReadFlags & (1<<GOT_IDLE_ANIMS)) && (info.m_iniReadFlags & (1<<GOT_NONIDLE_ANIMS)))
	{
		DEBUG_CRASH(("*** ASSET ERROR: you should not specify both Animations and IdleAnimations for the same state"));
		throw INI_INVALID_DATA;
	}

	if ((info.m_iniReadFlags & (1<<GOT_IDLE_ANIMS)) && (info.m_mode != RenderObjClass::ANIM_MODE_ONCE && info.m_mode != RenderObjClass::ANIM_MODE_ONCE_BACKWARDS))
	{
		DEBUG_CRASH(("*** ASSET ERROR: Idle Anims should always use ONCE or ONCE_BACKWARDS (%s)",TheThingTemplateBeingParsedName.str()));
		throw INI_INVALID_DATA;
	}

	info.m_validStuff &= ~ModelConditionInfo::HAS_PROJECTILE_BONES;
	for (int wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
	{
		if (info.m_weaponProjectileLaunchBoneName[wslot].isNotEmpty())
		{
			info.m_validStuff |= ModelConditionInfo::HAS_PROJECTILE_BONES;
			break;
		}
	}

	if (cst == PARSE_TRANSITION)
	{
		if (info.m_iniReadFlags & (1<<GOT_IDLE_ANIMS))
		{
			DEBUG_CRASH(("*** ASSET ERROR: Transition States should not specify Idle anims"));
			throw INI_INVALID_DATA;
		}

		if (info.m_mode != RenderObjClass::ANIM_MODE_ONCE && info.m_mode != RenderObjClass::ANIM_MODE_ONCE_BACKWARDS)
		{
			DEBUG_CRASH(("*** ASSET ERROR: Transition States should always use ONCE or ONCE_BACKWARDS"));
			throw INI_INVALID_DATA;
		}

		if (info.m_transitionKey != NAMEKEY_INVALID || info.m_allowToFinishKey != NAMEKEY_INVALID)
		{
			DEBUG_CRASH(("*** ASSET ERROR: Transition States must not have transition keys or m_allowToFinishKey"));
			throw INI_INVALID_DATA;
		}

		self->m_transitionMap[info.m_transitionSig] = info;
	}
	else
	{
		self->m_conditionStates.push_back(info);
	}
}

//-------------------------------------------------------------------------------------------------
static Int countOnBits(UnsignedInt val)
{
	Int count = 0;
	for (Int i = 0; i < 32; ++i)
	{
		if (val & 1)
			++count;
		val >>= 1;
	}
	return count;
}

//-------------------------------------------------------------------------------------------------
const ModelConditionInfo* W3DModelDrawModuleData::findBestInfo(const ModelConditionFlags& c) const
{
	ModelConditionFlags bits = c;
	bits.clear(m_ignoreConditionStates);
	if (RetailFileLayers::enabled())
	{
		const ModelConditionInfo* defaultState =
			static_cast<std::size_t>(m_defaultState) < m_conditionStates.size() ? &m_conditionStates[m_defaultState] : nullptr;
		return findRetailConditionMatch(m_conditionStates, bits, RetailEmptyState::Last, std::identity{}, defaultState);
	}
	return m_conditionStateMap.findBestInfo(m_conditionStates, bits);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DModelDraw::W3DModelDraw(Thing *thing, const ModuleData* moduleData) : DrawModule(thing, moduleData)
{
	int i;
	m_animationMode = RenderObjClass::ANIM_MODE_LOOP;
	m_hideHeadlights = true;
	m_hasHeadlights = false;
	m_headlightDynamicLight = nullptr;
	m_pauseAnimation = false;
	m_curState = nullptr;
	m_hexColor = 0;
	m_renderObject = nullptr;
	m_shadow = nullptr;
	m_shadowEnabled = TRUE;
	m_hasModelShadow = FALSE;
	m_terrainDecal = nullptr;
	m_airGroundIndicator = nullptr;
	m_trackRenderObject = nullptr;
	m_whichAnimInCurState = -1;
	m_nextState = nullptr;
	m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
	for (i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		m_weaponRecoilInfoVec[i].clear();
	}
	m_needRecalcBoneParticleSystems = false;
	m_fullyObscuredByShroud = false;

	// only validate the current time-of-day and weather conditions by default.
	getW3DModelDrawModuleData()->validateStuffForTimeAndWeather(getDrawable(),
											TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT,
											TheGlobalData->m_weather == WEATHER_SNOWY);
	ModelConditionFlags emptyFlags;
	const ModelConditionInfo* info = findBestInfo(emptyFlags);
	if (!info)
	{
		DEBUG_CRASH(("*** ASSET ERROR: all draw modules must have an IDLE state"));
		throw INI_INVALID_DATA;
	}

	Drawable* draw = getDrawable();

  if ( draw )
  {
	  Object* obj = draw->getObject();
	  if (obj)
	  {
		  if (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
			  m_hexColor = obj->getNightIndicatorColor();
		  else
			  m_hexColor = obj->getIndicatorColor();
	  }

    // THE VAST MAJORITY OF THESE SHOULD BE TRUE
    if ( ! getW3DModelDrawModuleData()->m_receivesDynamicLights)
    {
      draw->setReceivesDynamicLights( FALSE );
		  DEBUG_LOG(("setReceivesDynamicLights = FALSE: %s", draw->getTemplate()->getName().str()));
    }
  }

	setModelState(info);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DModelDraw::onDrawableBoundToObject()
{
	getW3DModelDrawModuleData()->validateStuffForTimeAndWeather(getDrawable(),
											TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT,
											TheGlobalData->m_weather == WEATHER_SNOWY);
	if (RetailFileLayers::enabled())
		updateSubObjects();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
namespace
{
std::vector<W3DModelDraw *> g_pendingTransformDraws;

Bool shouldDeferRenderMutation()
{
	if (TheDisplay && TheDisplay->isFrameInFlight())
		return TRUE;
	if (TheGameLogic && TheGameLogic->isInGameLogicUpdate())
		return TRUE;
	return FALSE;
}
}

void W3DModelDraw::registerPendingRenderFlush()
{
	if (!m_inPendingTransformList)
	{
		m_inPendingTransformList = TRUE;
		g_pendingTransformDraws.push_back(this);
	}
}

void W3DModelDraw::unregisterPendingRenderFlush()
{
	if (m_inPendingTransformList)
	{
		g_pendingTransformDraws.erase(
			std::remove(g_pendingTransformDraws.begin(), g_pendingTransformDraws.end(), this),
			g_pendingTransformDraws.end());
		m_inPendingTransformList = FALSE;
	}
	m_pendingRenderTransform = FALSE;
}

void W3DModelDraw::clearPendingRenderAnimation()
{
	REF_PTR_RELEASE(m_pendingRenderAnimation.anim);
	m_pendingRenderAnimation = {};
}

void W3DModelDraw::queuePendingRenderAnimation(HAnimClass *anim, Real startFrame, Int mode, Bool isBlend, Real blendFrames, Bool mustCompleteBlend)
{
	if (anim)
		anim->Add_Ref();
	REF_PTR_RELEASE(m_pendingRenderAnimation.anim);
	m_pendingRenderAnimation.active = TRUE;
	m_pendingRenderAnimation.anim = anim;
	m_pendingRenderAnimation.startFrame = startFrame;
	m_pendingRenderAnimation.mode = mode;
	m_pendingRenderAnimation.isBlend = isBlend;
	m_pendingRenderAnimation.blendFrames = blendFrames;
	m_pendingRenderAnimation.mustCompleteBlend = mustCompleteBlend;
	m_pendingRenderAnimation.hasSpeed = FALSE;
	m_pendingRenderAnimation.speed = 1.0f;
	registerPendingRenderFlush();
}

void W3DModelDraw::applyPendingRenderAnimation()
{
	PendingRenderAnimation pending = m_pendingRenderAnimation;
	m_pendingRenderAnimation = {};
	if (!pending.active)
	{
		REF_PTR_RELEASE(pending.anim);
		return;
	}
	if (m_renderObject && pending.anim)
	{
		HLodClass *hlod = m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD
			? static_cast<HLodClass *>(m_renderObject)
			: nullptr;
		if (pending.isBlend && hlod)
			hlod->Set_Animation_With_Blend(pending.anim, pending.startFrame, pending.mode, pending.blendFrames, pending.mustCompleteBlend);
		else
			m_renderObject->Set_Animation(pending.anim, pending.startFrame, pending.mode);
		if (hlod)
		{
			m_queuedAnimation = hlod->Peek_Queued_Animation();
			if (pending.hasSpeed)
				hlod->Set_Animation_Frame_Rate_Multiplier(pending.speed);
		}
		applyWeaponTiming();
	}
	REF_PTR_RELEASE(pending.anim);
}

W3DModelDraw::~W3DModelDraw()
{
	unregisterPendingRenderFlush();
	clearPendingRenderAnimation();
	stopTimedAnimationParticles();
	if (m_trackRenderObject && TheTerrainTracksRenderObjClassSystem)
	{
		TheTerrainTracksRenderObjClassSystem->unbindTrack(m_trackRenderObject);
		m_trackRenderObject = nullptr;
	}

	nukeCurrentRender(nullptr);
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::doStartOrStopParticleSys()
{
	Bool hidden = isHiddenByScript() || getDrawable()->isDrawModuleHidden(*this) || m_fullyObscuredByShroud;

	for (std::vector<ParticleSysTrackerType>::const_iterator it = m_particleSystemIDs.begin(); it != m_particleSystemIDs.end(); ++it)
	//for (std::vector<ParticleSystemID>::const_iterator it = m_particleSystemIDs.begin(); it != m_particleSystemIDs.end(); ++it)
	{
		ParticleSystem *sys = TheParticleSystemManager->findParticleSystem((*it).id);
		if (sys != nullptr) {
			// this can be null
			if (hidden) {
				sys->stop();
			} else {
				sys->start();
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::applyPendingHidden()
{
	const Bool hidden = m_pendingHiddenValue;
	m_hasPendingHidden = FALSE;
	if (m_renderObject)
		m_renderObject->Set_Hidden(hidden);
	if (m_shadow)
		m_shadow->enableShadowRender(!hidden);
	if (m_terrainDecal)
		m_terrainDecal->enableShadowRender(!hidden);
	if (m_airGroundIndicator)
		m_airGroundIndicator->enableShadowRender(!hidden);
}

void W3DModelDraw::setHidden(Bool hidden)
{
	m_shadowEnabled = !hidden;

	if (shouldDeferRenderMutation())
	{
		m_hasPendingHidden = TRUE;
		m_pendingHiddenValue = hidden;
		registerPendingRenderFlush();
	}
	else
	{
		m_hasPendingHidden = FALSE;
		if (m_renderObject)
			m_renderObject->Set_Hidden(hidden);

		if (m_shadow)
			m_shadow->enableShadowRender(!hidden);

		if (m_terrainDecal)
			m_terrainDecal->enableShadowRender(!hidden);

		if (m_airGroundIndicator)
			m_airGroundIndicator->enableShadowRender(!hidden);
	}

	if (m_trackRenderObject && hidden)
	{	const Coord3D* pos = getDrawable()->getPosition();
		m_trackRenderObject->addCapEdgeToTrack(pos->x,pos->y);
	}

	doStartOrStopParticleSys();
}

/**Free all data used by this model's shadow.  This is used to dynamically enable/disable shadows by the options screen*/
void W3DModelDraw::releaseShadows()	///< frees all shadow resources used by this module - used by Options screen.
{
	unregisterModelShadow();
	if (m_shadow)
		m_shadow->release();
	m_shadow = nullptr;
	if (m_airGroundIndicator)
		m_airGroundIndicator->release();
	m_airGroundIndicator = nullptr;
}

// GeneralsX @feature Olcay Seygan / Ilyas Akin 08/10/2026 Skinned mesh shadow promotion and projectile decal shadows
/** Does this model contain any skinned (bone-deformed) geometry? Infantry and other animated
characters do; vehicles and structures are built from rigid sub-meshes. Only LOD 0 is checked - that
is the LOD the shadow system fetches its live meshes from. */
static Bool hasSkinnedGeometry(RenderObjClass *robj)
{
	if (robj == nullptr || robj->Class_ID() != RenderObjClass::CLASSID_HLOD)
		return FALSE;

	HLodClass *hlod = (HLodClass *)robj;

	for (Int i = 0; i < hlod->Get_Lod_Model_Count(0); i++)
	{
		RenderObjClass *lodModel = hlod->Peek_Lod_Model(0, i);

		if (lodModel && lodModel->Class_ID() == RenderObjClass::CLASSID_MESH &&
				((MeshClass *)lodModel)->Peek_Model()->Get_Flag(MeshGeometryClass::SKIN))
			return TRUE;
	}

	return FALSE;
}

/** Infantry ship with a flat blob decal because the old shadow system refused to build a volume out
of a skinned mesh. It can now, so give them a real cast shadow that follows the pose. Returns TRUE
when the type was changed, so the caller can fall back if no volume geometry could be built. */
static Bool promoteSkinShadowToVolume(RenderObjClass *robj, Shadow::ShadowTypeInfo *shadowInfo)
{
	if (shadowInfo->m_type != SHADOW_DECAL ||
			!TheGlobalData || !TheGlobalData->m_useShadowVolumes || !TheGlobalData->isUseShadowVolumesForSkins() ||
			!hasSkinnedGeometry(robj))
		return FALSE;

	shadowInfo->m_type = SHADOW_VOLUME;
	// m_sizeX is the decal's width for a decal but the sun's elevation angle for a volume -
	// feeding the decal size through would clamp the shadow to a nonsense length.
	shadowInfo->m_sizeX = 0.0f;
	shadowInfo->m_sizeY = 0.0f;
	return TRUE;
}

/** Fill in the shadow this template asks for. A template that asks for nothing still gets one if it
is a projectile: a missile or a bomb with no shadow slides over the ground with nothing tying it to
the terrain. There can be dozens in the air at once, so it is always the cheap projected blob and
never a volume; a zero decal size makes addShadow take the size from the model's own bounding box.
Returns FALSE when this drawable gets no shadow at all. */
// GeneralsX @feature Olcay Seygan / Ilyas Akin 08/10/2026 Object-tree model shadow casting via W3DTreeBuffer
/** Maps place trees in two ways: the map's own terrain data puts thousands of them into the tree
	buffer, batched together and drawn in one go.  A map designer who wanted one tree somewhere by
	itself dropped an object there instead: a palm in the desert, an oak in a town, a shrub in a yard.
	Those are full game objects, and Golden Oasis has 278 palms placed that way.  The code that lays a
	tree's triangles on the ground has nothing of theirs to lay, and all they ever had was the round
	decal their template asks for.  The tree buffer takes their meshes over instead.

	The test is the template's own words: shrubbery, fixed in place, asking for a decal. */
static Bool wantsModelShadow(const ThingTemplate *tmplate)
{
	return tmplate->getShadowType() == SHADOW_DECAL &&
			TheGlobalData &&
			TheGlobalData->isShadowsForProps() &&
			(TheGlobalData->m_useShadowDecals || TheGlobalData->m_useShadowVolumes) &&
			tmplate->isKindOf(KINDOF_SHRUBBERY) &&
			tmplate->isKindOf(KINDOF_IMMOBILE);
}

/** Hand this model's shadow to the tree buffer, and say whether it took it. */
Bool W3DModelDraw::registerModelShadow(void)
{
	unregisterModelShadow();

	Drawable *draw = getDrawable();
	if (draw == nullptr || m_renderObject == nullptr || TheTerrainRenderObject == nullptr)
		return FALSE;

	const ThingTemplate *tmplate = draw->getTemplate();
	if (tmplate == nullptr || !wantsModelShadow(tmplate))
		return FALSE;

	m_hasModelShadow = TheTerrainRenderObject->addModelShadow(draw->getID(), m_renderObject);
	return m_hasModelShadow;
}

/** Take it back: the model is changing, or the drawable is going away. */
void W3DModelDraw::unregisterModelShadow(void)
{
	if (!m_hasModelShadow)
		return;
	m_hasModelShadow = FALSE;
	Drawable *draw = getDrawable();
	if (draw && TheTerrainRenderObject)
		TheTerrainRenderObject->removeModelShadow(draw->getID());
}

static Bool hasNonAdditiveMesh(const RenderObjClass &object)
{
	if (object.Class_ID() == RenderObjClass::CLASSID_MESH)
		return !object.Is_Additive();

	for (Int i = 0; i < object.Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *child = object.Get_Sub_Object(i);
		if (!child)
			continue;
		const Bool found = hasNonAdditiveMesh(*child);
		child->Release_Ref();
		if (found)
			return TRUE;
	}
	return FALSE;
}

/** Fill in the shadow this template asks for. A template that asks for nothing still gets one if it
is a projectile: a missile or a bomb with no shadow slides over the ground with nothing tying it to
the terrain. There can be dozens in the air at once, so it is always the cheap projected blob and
never a volume; a zero decal size makes addShadow take the size from the model's own bounding box.
Props with no shadows (fences, rubbish, shrubbery) get volume shadows (or decal fallback).
Returns FALSE when this drawable gets no shadow at all. */
static Bool fillShadowInfoFromTemplate(const ThingTemplate *tmplate, const RenderObjClass &object,
	Shadow::ShadowTypeInfo *shadowInfo, Bool allowPropVolume = TRUE)
{
	if (tmplate->getShadowType() == SHADOW_NONE)
	{
		const Bool prop = TheGlobalData && TheGlobalData->m_shadowsForProps && tmplate->isKindOf(KINDOF_IMMOBILE) &&
							!tmplate->isKindOf(KINDOF_PROJECTILE) &&
							(!object.Is_Additive() || hasNonAdditiveMesh(object));

		if (prop && allowPropVolume && TheGlobalData->m_useShadowVolumes)
		{
			shadowInfo->m_ShadowName[0] = 0;
			shadowInfo->allowUpdates = FALSE;
			shadowInfo->allowWorldAlign = TRUE;
			shadowInfo->m_type = SHADOW_VOLUME;
			shadowInfo->m_sizeX = 0.0f;
			shadowInfo->m_sizeY = 0.0f;
			shadowInfo->m_offsetX = 0.0f;
			shadowInfo->m_offsetY = 0.0f;
			return TRUE;
		}

		if (!prop && (!TheGlobalData || !TheGlobalData->isShadowsForProjectiles() || !tmplate->isKindOf(KINDOF_PROJECTILE)))
			return FALSE;

		// Most of these name no texture of their own, so ask for the round blob a sphere gets
		strlcpy(shadowInfo->m_ShadowName, tmplate->getShadowTextureName().isEmpty() ? "shadow" : tmplate->getShadowTextureName().str(), ARRAY_SIZE(shadowInfo->m_ShadowName));
		shadowInfo->allowUpdates = FALSE;
		shadowInfo->allowWorldAlign = TRUE;
		shadowInfo->m_type = SHADOW_DECAL;
		shadowInfo->m_sizeX = 0.0f;
		shadowInfo->m_sizeY = 0.0f;
		shadowInfo->m_offsetX = 0.0f;
		shadowInfo->m_offsetY = 0.0f;
		return TRUE;
	}

	strlcpy(shadowInfo->m_ShadowName, tmplate->getShadowTextureName().str(), ARRAY_SIZE(shadowInfo->m_ShadowName));
	DEBUG_ASSERTCRASH(shadowInfo->m_ShadowName[0] != '\0', ("this should be validated in ThingTemplate now"));
	shadowInfo->allowUpdates = FALSE;
	shadowInfo->allowWorldAlign = TRUE;
	shadowInfo->m_type = (ShadowType)tmplate->getShadowType();
	shadowInfo->m_sizeX = tmplate->getShadowSizeX();
	shadowInfo->m_sizeY = tmplate->getShadowSizeY();
	shadowInfo->m_offsetX = tmplate->getShadowOffsetX();
	shadowInfo->m_offsetY = tmplate->getShadowOffsetY();
	return TRUE;
}

/** Create shadow resources if not already present. This is used to dynamically enable/disable shadows by the options screen*/
void W3DModelDraw::allocateShadows()
{
	Drawable *draw = getDrawable();
	const ThingTemplate *tmplate = draw ? draw->getTemplate() : nullptr;
	if (!tmplate)
		return;

	// Check if we don't already have a shadow but need one for this type of model.
	// A tree the buffer casts for us wants no decal of its own under it.
	Shadow::ShadowTypeInfo shadowInfo;
	if (!registerModelShadow() &&
			m_shadow == nullptr && m_renderObject && TheW3DShadowManager && fillShadowInfoFromTemplate(tmplate, *m_renderObject, &shadowInfo))
	{
		// a projectile's decal is ours rather than the template's - never trade it for a volume
		Bool promotedToVolume = tmplate->getShadowType() != SHADOW_NONE &&
								promoteSkinShadowToVolume(m_renderObject, &shadowInfo);
		// a prop we handed a volume the template never asked for falls back the same way
		if (tmplate->getShadowType() == SHADOW_NONE && shadowInfo.m_type == SHADOW_VOLUME)
			promotedToVolume = TRUE;

		m_shadow = TheW3DShadowManager->addShadow(m_renderObject, &shadowInfo, draw);

		if (m_shadow == nullptr && promotedToVolume)
		{	// no usable shadow geometry in this model - fall back to the decal the template asked for
			fillShadowInfoFromTemplate(tmplate, *m_renderObject, &shadowInfo, FALSE);
			m_shadow = TheW3DShadowManager->addShadow(m_renderObject, &shadowInfo, draw);
		}

		if (m_shadow)
		{	m_shadow->enableShadowInvisible(m_fullyObscuredByShroud);
			if (m_renderObject->Is_Hidden() || !m_shadowEnabled)
				m_shadow->enableShadowRender(FALSE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setShadowsEnabled(Bool enable)
{
	if (m_shadow)
		m_shadow->enableShadowRender(enable && !isHiddenByScript());
	m_shadowEnabled = enable;
}

/**collect some stats about the rendering cost of this draw module */
#if defined(RTS_DEBUG)
void W3DModelDraw::getRenderCost(RenderCost & rc) const
{
	getRenderCostRecursive(rc,m_renderObject);
	if (m_shadow)
		m_shadow->getRenderCost(rc);
}
#endif //RTS_DEBUG


/**recurse through sub-objs to collect stats about the rendering cost of this draw module */
#if defined(RTS_DEBUG)
void W3DModelDraw::getRenderCostRecursive(RenderCost & rc,RenderObjClass * robj) const
{
	if (robj == nullptr) return;

	// recurse through sub-objects
	for (int i=0; i<robj->Get_Num_Sub_Objects(); i++) {
		RenderObjClass * sub_obj = robj->Get_Sub_Object(i);
		getRenderCostRecursive(rc,sub_obj);
		REF_PTR_RELEASE(sub_obj);
	}

	// Only consider visible sub-objects.  Some vehicles have hidden headlight cones for example
	// that are not normally rendered.
	if (robj->Is_Not_Hidden_At_All()) {

		// collect stats from meshes
		if (robj->Class_ID() == RenderObjClass::CLASSID_MESH) {
			MeshClass * mesh = (MeshClass*)robj;
			MeshModelClass * model = mesh->Peek_Model();
			if (model != nullptr)
			{	if (model->Get_Flag(MeshGeometryClass::SORT))
					rc.addSortedMeshes(1);
				if (model->Get_Flag(MeshGeometryClass::SKIN))
					rc.addSkinMeshes(1);
			}

			rc.addDrawCalls(mesh->Get_Draw_Call_Count());
		}

		// collect bone stats.
		const HTreeClass * htree = robj->Get_HTree();
		if (htree != nullptr) {
			rc.addBones(htree->Num_Pivots());
		}
	}
}
#endif //RTS_DEBUG

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setFullyObscuredByShroud(Bool fullyObscured)
{
	if (m_fullyObscuredByShroud != fullyObscured)
	{
		m_fullyObscuredByShroud = fullyObscured;

		if (m_shadow)
			m_shadow->enableShadowInvisible(m_fullyObscuredByShroud);
		if (m_terrainDecal)
			m_terrainDecal->enableShadowInvisible(m_fullyObscuredByShroud);
		if (m_airGroundIndicator)
			m_airGroundIndicator->enableShadowInvisible(m_fullyObscuredByShroud);

		doStartOrStopParticleSys();
	}
}

//-------------------------------------------------------------------------------------------------
static Bool isAnimationComplete(RenderObjClass* r)
{
	if (r && r->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		HLodClass *hlod = (HLodClass*)r;
		return hlod->Is_Animation_Complete();
	}

	return true;
}

static Real scriptedAnimationFraction(RenderObjClass* renderObject)
{
	if (!renderObject || renderObject->Class_ID() != RenderObjClass::CLASSID_HLOD)
		return 0.0f;

	Real frame = 0.0f;
	Int frames = 0;
	Int mode = 0;
	Real speed = 0.0f;
	HAnimClass* animation = static_cast<HLodClass*>(renderObject)->Peek_Animation_And_Info(frame, frames, mode, speed);
	if (!animation || frames <= 1)
		return 0.0f;
	return clamp(0.0f, frame / static_cast<Real>(frames - 1), 1.0f);
}

Bool W3DModelDraw::finishCurrentScriptedAnimation()
{
	if (!m_renderObject || m_renderObject->Class_ID() != RenderObjClass::CLASSID_HLOD)
		return FALSE;

	auto* model = static_cast<HLodClass*>(m_renderObject);
	Real frame = 0.0f;
	Int frames = 0;
	Int mode = 0;
	Real speed = 0.0f;
	HAnimClass* animation = model->Peek_Animation_And_Info(frame, frames, mode, speed);
	if (!animation || speed <= 0.0f)
		return FALSE;

	if (mode == RenderObjClass::ANIM_MODE_LOOP || mode == RenderObjClass::ANIM_MODE_LOOP_BACKWARDS)
	{
		mode = mode == RenderObjClass::ANIM_MODE_LOOP ? RenderObjClass::ANIM_MODE_ONCE : RenderObjClass::ANIM_MODE_ONCE_BACKWARDS;
		if (m_renderObject->Is_In_Scene() && shouldDeferRenderMutation())
		{
			queuePendingRenderAnimation(animation, frame, mode, FALSE, 0.0f, FALSE);
			m_pendingRenderAnimation.hasSpeed = TRUE;
			m_pendingRenderAnimation.speed = speed;
		}
		else
		{
			model->Set_Animation(animation, frame, mode);
			model->Set_Animation_Frame_Rate_Multiplier(speed);
		}
	}
	return (mode == RenderObjClass::ANIM_MODE_ONCE || mode == RenderObjClass::ANIM_MODE_ONCE_BACKWARDS) &&
		!model->Is_Animation_Complete();
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::adjustAnimSpeedToMovementSpeed()
{
	// if the cur animation has a "distance covered" number, try to throttle
	// the animation rate to match our actual speed.
	Real dist = getCurAnimDistanceCovered();
	if (RetailFileLayers::enabled())
	{
		if (dist > 0.0f)
			adjustRetailDistanceAnimation(dist);
		return;
	}
	if (dist > 0.0f)
	{
		const Object *obj = getDrawable()->getObject();
		if (obj)
		{
			const PhysicsBehavior* physics = obj->getPhysics();
			if (physics)
			{
				Real speed = physics->getVelocityMagnitude();	// in dist/frame
				if (speed > 0.0f)
				{
					// if distance-covered is specified for this anim, adjust the frame rate
					// so it appears to sync with our unit speed
					Real desiredDurationInMsec = dist / speed * MSEC_PER_LOGICFRAME_REAL;
					setCurAnimDurationInMsec(desiredDurationInMsec);
				}
			}
		}
	}
}

void W3DModelDraw::adjustRetailDistanceAnimation(Real distance)
{
	const Object* object = getDrawable()->getObject();
	const PhysicsBehavior* physics = object ? object->getPhysics() : nullptr;
	if (!physics || !TheGameLogic || !m_renderObject || m_renderObject->Class_ID() != RenderObjClass::CLASSID_HLOD)
		return;

	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame != m_distanceSampleFrame)
	{
		const Coord3D& velocity = *physics->getVelocity();
		const Coord3D& position = *object->getPosition();
		Real distanceSquared = velocity.x * velocity.x + velocity.y * velocity.y;
		if (m_distanceSampleFrame != FOREVER && frame == m_distanceSampleFrame + 1)
		{
			const Real dx = position.x - m_distanceSamplePosition.x;
			const Real dy = position.y - m_distanceSamplePosition.y;
			distanceSquared = dx * dx + dy * dy;
		}
		m_distanceSampleFrame = frame;
		m_distanceSamplePosition = {position.x, position.y};
		m_distancePerFrame = WWMath::SqrtfOrigin(distanceSquared);
	}

	constexpr Real RETAIL_MIN_DISTANCE_SPEED = 0.05f;
	if (m_authoredAnimationSpeed > 0.0f && m_distancePerFrame * static_cast<Real>(LOGICFRAMES_PER_SECOND) > RETAIL_MIN_DISTANCE_SPEED)
		setCurAnimDurationInMsec(distance / m_distancePerFrame * MSEC_PER_LOGICFRAME_REAL / m_authoredAnimationSpeed);
	else
		static_cast<HLodClass*>(m_renderObject)->Set_Animation_Frame_Rate_Multiplier(m_authoredAnimationSpeed);
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::adjustTransformMtx(Matrix3D& mtx) const
{
	const W3DModelDrawModuleData* d = getW3DModelDrawModuleData();

#ifdef CACHE_ATTACH_BONE
	const Vector3* offset = d->getAttachToDrawableBoneOffset(getDrawable()->getModelBoneSource());
	if (offset)
	{
		Vector3 tmp = mtx.Rotate_Vector(*offset);
		mtx.Adjust_X_Translation(tmp.X);
		mtx.Adjust_Y_Translation(tmp.Y);
		mtx.Adjust_Z_Translation(tmp.Z);
	}
#else
	if (d->m_attachToDrawableBone.isNotEmpty())
	{
		// override the mtx in this case. yes, call drawable, since the bone in question is
		// likely to be in another module!
		Matrix3D boneMtx;
		if (getDrawable()->getCurrentWorldspaceClientBonePositions(d->m_attachToDrawableBone.str(), boneMtx))
		{
			mtx = boneMtx;
		}
		else
		{
			DEBUG_LOG(("m_attachToDrawableBone %s not found",getW3DModelDrawModuleData()->m_attachToDrawableBone.str()));
		}
	}
#endif

	if (m_curState->m_flags & (1<<ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT))
	{
		const Object *obj = getDrawable()->getObject();
		if (obj)
		{
			Real pct = obj->getConstructionPercent();
			if (pct >= 0.0f)
			{
				Real height = obj->getGeometryInfo().getMaxHeightAbovePosition();
				mtx.Translate_Z(-height + (height * pct / 100.0f));
			}
		}
	}
}

void W3DModelDraw::driveBuildUpAnimation()
{
	if (!RetailFileLayers::enabled() || m_renderObject == nullptr || m_renderObject->Class_ID() != RenderObjClass::CLASSID_HLOD)
		return;
	const Object* obj = getDrawable()->getObject();
	if (obj == nullptr || !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->getConstructionPercent() < 0.0f)
		return;
	HLodClass* hlod = static_cast<HLodClass*>(m_renderObject);
	float frame = 0.0f;
	int numFrames = 0;
	int mode = 0;
	float mult = 1.0f;
	HAnimClass* anim = hlod->Peek_Animation_And_Info(frame, numFrames, mode, mult);
	if (anim == nullptr || mode != RenderObjClass::ANIM_MODE_MANUAL || numFrames < 2)
		return;
	const Real progress = min(obj->getConstructionPercent(), 100.0f) / 100.0f;
	const Real targetFrame = progress * (Real)(numFrames - 1);
	if (m_renderObject->Is_In_Scene() && shouldDeferRenderMutation())
		queuePendingRenderAnimation(anim, targetFrame, RenderObjClass::ANIM_MODE_MANUAL, FALSE, 0.0f, FALSE);
	else
		hlod->Set_Animation(anim, targetFrame, RenderObjClass::ANIM_MODE_MANUAL);
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::doDrawModule(const Matrix3D* transformMtx)
{
	RT_ACCESS_WRITE("W3DModelDraw.renderObject");
	if (m_curState && RetailFileLayers::enabled())
	{
		const Object* object = getDrawable()->getObject();
		const Color* colors = object ? object->getCreateAHeroColors() : nullptr;
		const Color neutral[3] = {};
		if (!colors)
			colors = neutral;
		if (!std::equal(std::begin(m_createAHeroColors), std::end(m_createAHeroColors), colors))
		{
			const ModelConditionInfo* state = m_curState;
			m_curState = nullptr;
			setModelState(state);
		}
		const UnsignedInt restart = getDrawable()->getRetailHitReactionRestart();
		if (restart != m_lastRetailHitReactionRestart)
		{
			m_lastRetailHitReactionRestart = restart;
			const ModelConditionInfo* animationState = m_curState->m_animationState;
			if (m_whichAnimInCurState >= 0 && animationState && !animationState->m_conditionsYesVec.empty() &&
				animationState->m_conditionsYesVec.front().test(MODELCONDITION_HIT_REACTION) &&
				getDrawable()->getModelConditionFlags().test(MODELCONDITION_HIT_REACTION))
			{
				const ScopedVisualRandom random(VisualRandomStream::ModelAnim, TRUE);
				adjustAnimation(nullptr, -1.0f, TRUE);
			}
		}
	}
#if !RTS_GENERALS
	applyRetailSubObjectFades();
#endif
	traceAnimationState(*transformMtx);

	// update whether or not we should be animating.
	setPauseAnimation( !getDrawable()->getShouldAnimate(getW3DModelDrawModuleData()->m_animationsRequirePower) );

	Matrix3D scaledTransform;
	const Real instanceScale = getDrawable()->getInstanceScale();
	const Real relativeScale = m_renderObjectScale > 0.0f ? instanceScale / m_renderObjectScale : instanceScale;
	if (WWMath::Fabs(relativeScale - 1.0f) > 1e-4f)
	{
		scaledTransform = *transformMtx;
		scaledTransform.Scale(relativeScale);
		transformMtx = &scaledTransform;
	}
	if (m_renderObject)
		m_renderObject->Set_ObjectScale(relativeScale);

	if ((m_curState && m_curState->m_transitionSig != NO_TRANSITION && m_whichAnimInCurState < 0) ||
		isAnimationComplete(m_renderObject))
	{
		if (m_curState != nullptr && m_nextState != nullptr)
		{
			//DEBUG_LOG(("transition %s is complete",m_curState->m_description.str()));
			const ModelConditionInfo* nextState = m_nextState;
			UnsignedInt nextDuration = m_nextStateAnimLoopDuration;
			m_nextState = nullptr;
			m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
			setModelState(nextState);
			if (nextDuration != NO_NEXT_DURATION)
			{
				//DEBUG_LOG(("restoring pending duration of %d frames",nextDuration));
				setAnimationLoopDuration(nextDuration);
			}
		}

		if (m_renderObject &&
					m_curState != nullptr &&
					m_whichAnimInCurState != -1)
		{
			if (m_curState->m_animations[m_whichAnimInCurState].isIdleAnim() ||
				testFlagBit(m_curState->m_flags, RESTART_ANIM_WHEN_COMPLETE))
			{
				reenterCurrentState();
			}
		}
	}

	adjustAnimSpeedToMovementSpeed();
	driveBuildUpAnimation();

	// set our position in the render object to our position of the drawable
	if (m_renderObject)
	{
		Matrix3D mtx = *transformMtx;
		adjustTransformMtx(mtx);
		m_renderObject->Set_Transform(mtx);
	}

	handleClientTurretPositioning();
	dispatchAnimationEvents();
	recalcBonesForClientParticleSystems();

  const W3DModelDrawModuleData *modData = getW3DModelDrawModuleData();
  if (modData->m_particlesAttachedToAnimatedBones || (!m_particleSystemIDs.empty() && RetailFileLayers::enabled()))
    updateBonesForClientParticleSystems();

  handleClientRecoil();

  updateHeadlightDynamicLight();
  updateAirGroundIndicator();

}

//-------------------------------------------------------------------------------------------------
const ModelConditionInfo* W3DModelDraw::findTransitionForSig(TransitionSig sig) const
{
	const TransitionMap& transitionMap = getW3DModelDrawModuleData()->m_transitionMap;
	TransitionMap::const_iterator it = transitionMap.find(sig);
	if (it != transitionMap.end())
	{
		return &(*it).second;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Real W3DModelDraw::getCurrentAnimFraction() const
{
	if (m_curState != nullptr &&
			isAnyMaintainFrameFlagSet(m_curState->m_flags) &&
			m_renderObject != nullptr &&
			m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		float framenum, dummy;
		int mode, numFrames;

		HLodClass* hlod = (HLodClass*)m_renderObject;
		/*HAnimClass* anim =*/ hlod->Peek_Animation_And_Info(framenum, numFrames, mode, dummy);
		if (framenum < 0.0)
			return 0.0;
		else if (framenum >= numFrames)
			return 1.0;
		else
			return (Real)framenum / ((Real)numFrames - 1);
	}
	else
	{
		return -1.0;
	}
}

//-------------------------------------------------------------------------------------------------
static Int pickRetailAnimation(const W3DAnimationVector& animations, Int previous)
{
	const auto weight = [&](Int index)
	{
		const Int priority = animations[index].getPriority();
		return priority > 0 ? priority - (index == previous) : 0;
	};
	long long total = 0;
	const Int count = static_cast<Int>(animations.size());
	for (Int i = 0; i < count; ++i)
		total += weight(i);
	if (total == 0)
		return 0;

	const ScopedVisualRandom random(VisualRandomStream::ModelAnim, TRUE);
	long long roll = total <= INT_MAX ? GameClientRandomValue(0, static_cast<Int>(total - 1)) :
		std::min(total - 1, static_cast<long long>(GameClientRandomValueReal(0.0f, 1.0f) * static_cast<double>(total)));
	for (Int i = 0; i < count; ++i)
	{
		roll -= weight(i);
		if (roll < 0)
			return i;
	}
	return 0;
}

VisualRandomSeed& W3DModelDraw::animationSeed()
{
	const DrawableID id = getDrawable()->getID();
	if (!m_animationSeedReady || m_animationSeedDrawableID != id)
	{
		const std::uint32_t key = static_cast<std::uint32_t>(id) * 0x9E3779B1u ^ static_cast<std::uint32_t>(getModuleTagNameKey());
		m_animationSeed = MakeVisualRandomSeed(VisualRandomStream::ModelAnim, key);
		m_animationSeedDrawableID = id;
		m_animationSeedReady = TRUE;
	}
	return m_animationSeed;
}

void W3DModelDraw::adjustAnimation(const ModelConditionInfo* prevState, Real prevAnimFraction, Bool restartCurrent, Int forcedAnimIndex)
{
	const ScopedVisualRandomSeed seed(animationSeed());
	const ScopedVisualRandom random(VisualRandomStream::ModelAnim, TRUE);
	static const bool disableBlend = std::getenv("GENERALSX_TEST_DISABLE_ANIMATION_BLEND") != nullptr;

	if (!m_curState)
		return;

	Int numAnims = m_curState->m_animations.size();
	if (numAnims > 0)
	{
		if (restartCurrent)
		{
			DEBUG_ASSERTCRASH(m_whichAnimInCurState >= 0 && m_whichAnimInCurState < numAnims,
				("Hit reaction restart requires a selected animation"));
		}
		else if (forcedAnimIndex >= 0 && forcedAnimIndex < numAnims)
		{
			m_whichAnimInCurState = forcedAnimIndex;
		}
		else if (numAnims == 1)
		{
			m_whichAnimInCurState = 0;
		}
		else if (RetailFileLayers::enabled())
		{
			m_whichAnimInCurState = pickRetailAnimation(m_curState->m_animations,
				prevState == m_curState ? m_whichAnimInCurState : -1);
		}
		else if (prevState == m_curState)
		{
			// select an idle anim different than the currently playing one
			Int animToAvoid = m_whichAnimInCurState;
			while (m_whichAnimInCurState == animToAvoid)
				m_whichAnimInCurState = GameClientRandomValue(0, numAnims-1);
		}
		else
		{
			m_whichAnimInCurState = GameClientRandomValue(0, numAnims-1);
		}

		const W3DAnimationInfo& animInfo = m_curState->m_animations[m_whichAnimInCurState];

		if (m_renderObject)
		{
			HAnimClass* animHandle = animInfo.getAnimHandle();	// note that this now returns an ADDREFED handle, which must be released by the caller!
			if (animHandle)
			{
				auto* hlod = m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD
					? static_cast<HLodClass*>(m_renderObject) : nullptr;
				Int startFrame = 0;
				const Int mode = animInfo.getPlaybackMode(m_curState->m_mode);
				if (mode == RenderObjClass::ANIM_MODE_ONCE_BACKWARDS || mode == RenderObjClass::ANIM_MODE_LOOP_BACKWARDS)
				{
					startFrame = animHandle->Get_Num_Frames()-1;
				}

				if (testFlagBit(m_curState->m_flags, RANDOMIZE_START_FRAME))
				{
					startFrame = GameClientRandomValue(0, animHandle->Get_Num_Frames()-1);
				}
				else if (testFlagBit(m_curState->m_flags, START_FRAME_FIRST))
				{
					startFrame = 0;
				}
				else if (testFlagBit(m_curState->m_flags, START_FRAME_LAST))
				{
					startFrame = animHandle->Get_Num_Frames()-1;
				}
				// order is important here: MAINTAIN_FRAME_ACROSS_STATES is overridden by the other bits, above.
				else if (isAnyMaintainFrameFlagSet(m_curState->m_flags) &&
						prevState &&
						prevState != m_curState &&
						isAnyMaintainFrameFlagSet(prevState->m_flags) &&
						isCommonMaintainFrameFlagSet(m_curState->m_flags, prevState->m_flags) &&
						prevAnimFraction >= 0.0)
				{
					startFrame = REAL_TO_INT(prevAnimFraction * animHandle->Get_Num_Frames()-1);
				}

				const Bool deferAnim = m_renderObject->Is_In_Scene() && shouldDeferRenderMutation();
				if (restartCurrent && m_pauseAnimation)
				{
					m_animationMode = mode;
					if (deferAnim)
						queuePendingRenderAnimation(animHandle, static_cast<Real>(startFrame), RenderObjClass::ANIM_MODE_MANUAL, FALSE, 0.0f, FALSE);
					else
						m_renderObject->Set_Animation(animHandle, startFrame, RenderObjClass::ANIM_MODE_MANUAL);
				}
				else if (RetailFileLayers::enabled() && !disableBlend && !restartCurrent && !m_pauseAnimation &&
					animInfo.getBlendFrames() > 0.0f && hlod &&
					!(TheGameState && TheGameState->isInLoadGame()))
				{
					if (deferAnim)
						queuePendingRenderAnimation(animHandle, static_cast<Real>(startFrame), mode, TRUE, animInfo.getBlendFrames(), animInfo.mustCompleteBlend());
					else
						hlod->Set_Animation_With_Blend(animHandle, startFrame, mode,
							animInfo.getBlendFrames(), animInfo.mustCompleteBlend());
				}
				else
				{
					if (deferAnim)
						queuePendingRenderAnimation(animHandle, static_cast<Real>(startFrame), mode, FALSE, 0.0f, FALSE);
					else
						m_renderObject->Set_Animation(animHandle, startFrame, mode);
				}

				m_queuedAnimation = (!deferAnim && hlod) ? hlod->Peek_Queued_Animation() : nullptr;
				if (m_queuedAnimation)
					m_queuedAnimationStartFrame = static_cast<Real>(startFrame);
				else
					startAnimationFX(static_cast<Real>(startFrame));
				REF_PTR_RELEASE(animHandle);
				animHandle = nullptr;

				if (hlod)
				{
					Real factor = GameClientRandomValueReal(animInfo.getMinSpeed(m_curState->m_animMinSpeedFactor),
						animInfo.getMaxSpeed(m_curState->m_animMaxSpeedFactor));
					m_authoredAnimationSpeed = factor;
					if (deferAnim)
					{
						m_pendingRenderAnimation.hasSpeed = TRUE;
						m_pendingRenderAnimation.speed = factor;
					}
					else
					{
						hlod->Set_Animation_Frame_Rate_Multiplier( factor );
					}
				}
				if (!deferAnim)
					applyWeaponTiming();
			}
		}
	}
	else
	{
		m_whichAnimInCurState = -1;
		if (!m_queuedAnimation)
		{
			m_playingAnimationFXEvents = m_curState->m_animationFXEvents;
			m_playingAnimationLuaEvents = nullptr;
		}
	}

}

void W3DModelDraw::startAnimationFX(Real frame)
{
	stopTimedAnimationParticles();
	m_previousAnimationFXFrame = frame;
	m_animationFXFirstSample = TRUE;
	m_playingAnimationFXEvents = m_curState->m_animationFXEvents;
	m_playingAnimationLuaEvents = m_curState->m_animationLuaEvents;
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::dispatchAnimationEvents()
{
	if (TheGameState && TheGameState->isInLoadGame())
		return;

	const auto* events = m_curState ? m_curState->m_animationLuaEvents : nullptr;
	const Bool entered = events != m_lastAnimationLuaEvents;
	m_lastAnimationLuaEvents = events;
	if (!m_curState)
		return;

	if (entered && events)
		for (const auto& event : *events)
			if (event.onStateEnter)
				dispatchDrawScriptEvent(event.data);

	if (!RetailFileLayers::enabled() || !m_renderObject || m_renderObject->Class_ID() != RenderObjClass::CLASSID_HLOD)
		return;

	Real frame = 0.0f;
	Int frameCount = 0;
	Int mode = 0;
	Real rate = 1.0f;
	auto* hlod = static_cast<HLodClass*>(m_renderObject);
	const HAnimClass* animation = hlod->Peek_Animation_And_Info(frame, frameCount, mode, rate);
	if (!animation)
		return;
	if (m_queuedAnimation && !hlod->Peek_Queued_Animation())
	{
		if (animation == m_queuedAnimation)
			startAnimationFX(m_queuedAnimationStartFrame);
		m_queuedAnimation = nullptr;
	}

	const Bool backwards = mode == RenderObjClass::ANIM_MODE_ONCE_BACKWARDS || mode == RenderObjClass::ANIM_MODE_LOOP_BACKWARDS;
	const Bool loop = mode == RenderObjClass::ANIM_MODE_LOOP || mode == RenderObjClass::ANIM_MODE_LOOP_BACKWARDS;
	const Real previous = m_previousAnimationFXFrame;
	const Bool first = m_animationFXFirstSample;
	m_previousAnimationFXFrame = frame;
	m_animationFXFirstSample = FALSE;
	RetailClientAudio::animate(*getDrawable(), animation->Get_Name(), previous, frame, frameCount, first, backwards, loop);
	if (!m_playingAnimationLuaEvents && (!m_playingAnimationFXEvents || !TheFXListStore))
		return;
	const Int sample = static_cast<Int>(frame);
	const Int previousSample = static_cast<Int>(previous);
	const Bool newSample = first || sample != previousSample;
	const Bool trace = TheGameLogic && std::getenv("GENERALSX_TEST_DRAWTRACE");
	if (m_playingAnimationLuaEvents && sample >= 0 && sample < frameCount)
		for (const auto& event : *m_playingAnimationLuaEvents)
			if (!event.onStateEnter && event.frame == sample)
			{
				if (trace)
					std::fprintf(stderr, "TEST lua-frame-event frame=%u id=%u pose=%d repeat=%d data=%s\n",
						TheGameLogic->getFrame(), getDrawable()->getID(), sample, newSample ? 0 : 1, event.data.str());
				dispatchDrawScriptEvent(event.data);
			}

	if (!m_playingAnimationFXEvents || !TheFXListStore)
		return;
	if (newSample && TheParticleSystemManager)
	{
		std::erase_if(m_timedAnimationParticles, [sample, trace](const TimedAnimationParticle& particle) {
			if (sample < particle.stopFrame)
				return false;
			if (auto* system = TheParticleSystemManager->findParticleSystem(particle.id))
			{
				system->destroy();
				if (trace)
					std::fprintf(stderr, "TEST animation-fx-stop frame=%u particle=%s stop=%d clip=%d\n",
						TheGameLogic->getFrame(), system->getTemplate()->getName().str(), particle.stopFrame, sample);
			}
			return true;
		});
	}

	const Bool wrapped = loop && (backwards ? frame > previous : frame < previous);
	for (const auto& event : *m_playingAnimationFXEvents)
	{
		if (event.frame < 0 || event.frame >= frameCount)
			continue;
		const Real marker = static_cast<Real>(event.frame);
		const Bool crossed = backwards ? (wrapped ? marker < previous || frame <= marker
			: frame <= marker && (marker < previous || (first && marker == previous)))
			: (wrapped ? marker > previous || frame >= marker
			: frame >= marker && (marker > previous || (first && marker == previous)));
		if (const FXList* fx = TheFXListStore->findFXList(event.name.str()))
		{
			if (event.frameStop <= 0)
			{
				if (!crossed || (mode != RenderObjClass::ANIM_MODE_ONCE && mode != RenderObjClass::ANIM_MODE_ONCE_BACKWARDS))
					continue;
				FXList::doFXFromDrawable(fx, *getDrawable());
			}
			else if (fx->hasBoneParticles())
			{
				if (!TheParticleSystemManager || !crossed || (sample != event.frame && sample >= event.frameStop))
					continue;
				auto& systems = TheParticleSystemManager->getAllParticleSystems();
				const auto last = systems.empty() ? systems.end() : std::prev(systems.end());
				FXList::doFXFromDrawable(fx, *getDrawable());
				const auto created = last == systems.end() ? systems.begin() : std::next(last);
				for (auto it = created; it != systems.end(); ++it)
				{
					(*it)->setSaveable(FALSE);
					m_timedAnimationParticles.push_back({(*it)->getSystemID(), event.frameStop});
				}
			}
			else
			{
				const Bool withinWindow = sample >= event.frame && sample <= event.frameStop;
				const Bool skipped = event.fireWhenSkipped && previousSample < event.frame && sample > event.frameStop;
				if (!newSample || (!withinWindow && sample != event.frame && !skipped))
					continue;
				FXList::doFXFromDrawable(fx, *getDrawable());
			}
			if (trace)
				std::fprintf(stderr, "TEST animation-fx frame=%u template=%s event=%s marker=%d clip=%.2f\n",
					TheGameLogic->getFrame(), getDrawable()->getTemplate()->getName().str(), event.name.str(),
					event.frame, frame);
		}
	}
}

void W3DModelDraw::stopTimedAnimationParticles()
{
	if (TheParticleSystemManager)
		for (const auto& particle : m_timedAnimationParticles)
			TheParticleSystemManager->destroyParticleSystemByID(particle.id);
	m_timedAnimationParticles.clear();
}

Bool W3DModelDraw::setCurAnimDurationInMsec(Real desiredDurationInMsec)
{
	if (m_renderObject && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		HLodClass* hlod = (HLodClass*)m_renderObject;
		HAnimClass* anim = hlod->Peek_Queued_Animation();
		if (!anim)
			anim = hlod->Peek_Animation();
		if (anim)
		{
			Real naturalDurationInMsec = anim->Get_Num_Frames() * 1000.0f / anim->Get_Frame_Rate();
			if (naturalDurationInMsec > 0.0f && desiredDurationInMsec > 0.0f)
			{
				Real multiplier = naturalDurationInMsec / desiredDurationInMsec;
				hlod->Set_Animation_Frame_Rate_Multiplier(multiplier);
				return true;
			}
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
Real W3DModelDraw::getCurAnimDistanceCovered() const
{
	if (m_curState != nullptr && m_whichAnimInCurState >= 0)
	{
		const W3DAnimationInfo& animInfo = m_curState->m_animations[m_whichAnimInCurState];
	#if defined(RTS_DEBUG)
		if (TheSkateDistOverride != 0.0f)
			return TheSkateDistOverride;
	#endif
		return animInfo.getDistanceCovered();
	}
	return 0.0f;
}

//-------------------------------------------------------------------------------------------------
/**
	Utility function to make it easier to recursively hide all objects connected to a certain bone.
	We will hide all objects connected to bones which are children of boneIdx
*/
static void doHideShowBoneSubObjs(Bool state, Int numSubObjects, Int boneIdx, RenderObjClass *fullObject, const HTreeClass *htree,
	Real opacity = -1.0f)
{
	if (boneIdx == 0 && RetailFileLayers::enabled())
		return;

#if 1	//(gth) fixed and tested this version
	for (Int i=0; i < numSubObjects; i++)
	{
		bool is_child = false;
		Int parentBoneIndex = fullObject->Get_Sub_Object_Bone_Index(0, i);

		while (parentBoneIndex != 0)
		{
			parentBoneIndex = htree->Get_Parent_Index(parentBoneIndex);

			if (parentBoneIndex == boneIdx)
			{
				is_child = true;
				break;
			}
		}

		if (is_child)
		{
			RenderObjClass* childObject = fullObject->Get_Sub_Object(i);
			childObject->Set_Hidden(state);
			if (opacity >= 0.0f)
				childObject->Set_Sub_Object_Opacity(opacity);
			childObject->Release_Ref();
		}
	}
#endif
#if 0	//old slow version

  for (Int i=0; i < numSubObjects; i++)
  {
  	Int childBoneIndex = fullObject->Get_Sub_Object_Bone_Index(0, i);
  	Int parentIndex = htree->Get_Parent_Index(childBoneIndex);
  	if (childBoneIndex == parentIndex)
  		continue;

  	if (parentIndex == boneIdx)	// this object has our subobject as parent so copy hide state
  	{
  		RenderObjClass* childObject = fullObject->Get_Sub_Object(i);
  		// recurse down the hierarchy to hide all sub-children
  		doHideShowBoneSubObjs(state, numSubObjects, childBoneIndex, fullObject, htree);
		childObject->Set_Hidden(state);
  		childObject->Release_Ref();
  	}
  }
#endif
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::WeaponBarrelInfo::setMuzzleFlashHidden(RenderObjClass *fullObject, Bool hide, W3DModelDraw *draw) const
{
	if (fullObject)
	{
		if (draw && draw->deferBoneHideIfNeeded(fullObject, m_muzzleFlashBone, hide))
			return;
		RenderObjClass* childObject = fullObject->Get_Sub_Object_On_Bone(0, m_muzzleFlashBone);
		if (childObject)
		{
			childObject->Set_Hidden(hide);
			childObject->Release_Ref();
		}
		else
		{
			DEBUG_CRASH(("*** ASSET ERROR: childObject %s not found in setMuzzleFlashHidden()",m_muzzleFlashBoneName.str()));
		}
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::doHideShowSubObjs(const std::vector<ModelConditionInfo::HideShowSubObjInfo>* vec)
{
	if (!m_renderObject)
		return;

	if (!vec->empty())
	{
		for (std::vector<ModelConditionInfo::HideShowSubObjInfo>::const_iterator it = vec->begin(); it != vec->end(); ++it)
		{
			if (!setSubObjectHidden(it->subObjName, it->hide) && !RetailFileLayers::enabled())
			{
				DEBUG_CRASH(("*** ASSET ERROR: SubObject %s not found (%s)!",it->subObjName.str(),getDrawable()->getTemplate()->getName().str()));
			}
		}
	}

	//Kris (added Aug 2002)
	//This is really important as it allows a person to override modelcondition show/hide objects. Used by the A10 strike
	//September 2002 -- now used by the UpgradeSubObject system.
	if (RetailFileLayers::enabled() || !m_subObjectVec.empty())
	{
		updateSubObjects();
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::stopClientParticleSystems(Bool keepPersistent)
{
	stopTimedAnimationParticles();
	ParticleSystemIDVec kept;
	for (const ParticleSysTrackerType& tracker : m_particleSystemIDs)
	{
		if (keepPersistent && tracker.persistId != 0)
		{
			kept.push_back(tracker);
			continue;
		}
		if (ParticleSystem* sys = TheParticleSystemManager->findParticleSystem(tracker.id))
			sys->destroy();
	}
	m_particleSystemIDs.swap(kept);
}

//-------------------------------------------------------------------------------------------------
/*
	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME

	This function must not EVER do ANYTHING which can in any way, shape, or form
	affect GameLogic in any way; if it does, net desyncs will occur and we
	will all lose our jobs. This must remain pure-client-only, and ensure
	that nothing it does can be detected, even in read-only form, by GameLogic!

	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME
*/
void W3DModelDraw::handleClientTurretPositioning()
{
	if (!m_curState || !(m_curState->m_validStuff & ModelConditionInfo::TURRETS_VALID))
		return;

	for (int tslot = 0; tslot < MAX_TURRETS; ++tslot)
	{
		const ModelConditionInfo::TurretInfo& tur = m_curState->m_turrets[tslot];
		Real turretAngle = 0;
		Real turretPitch = 0;
		if (tur.m_turretAngleBone || tur.m_turretPitchBone)
		{
			const Object *obj = getDrawable()->getObject();
			if (obj && !getDrawable()->getInterpolatedTurret((WhichTurretType)tslot, turretAngle, turretPitch))
			{
				const AIUpdateInterface* ai = obj->getAIUpdateInterface();
				if (ai)
					ai->getTurretRotAndPitch((WhichTurretType)tslot, &turretAngle, &turretPitch);
			}

			// do turret, if any
			if (tur.m_turretAngleBone != 0)
			{
				if (m_curState)
					turretAngle += tur.m_turretArtAngle;
				Matrix3D turretXfrm(1);
				turretXfrm.Rotate_Z(turretAngle);
				if (m_renderObject)
				{
					m_renderObject->Capture_Bone( tur.m_turretAngleBone );
					m_renderObject->Control_Bone( tur.m_turretAngleBone, turretXfrm );
				}
			}

			// do turret pitch, if any
			if (tur.m_turretPitchBone != 0)
			{
				if (m_curState)
					turretPitch += tur.m_turretArtPitch;
				Matrix3D turretPitchXfrm(1);
				turretPitchXfrm.Rotate_Y(-turretPitch);
				if (m_renderObject)
				{
					m_renderObject->Capture_Bone( tur.m_turretPitchBone );
					m_renderObject->Control_Bone( tur.m_turretPitchBone, turretPitchXfrm );
				}
			}
		}
	}
}


//void W3DModelDraw::handleClientFlagPositioning()
//{
//	const ModelConditionInfo::TurretInfo& tur = m_curState->m_turrets[tslot];
//	Real turretAngle = TheGlobalData->m_downwindAngle;
//	if (tur.m_flagAngleBone )
//	{
//		Matrix3D turretXfrm(1);
//		turretXfrm.Rotate_Z(turretAngle);
//		if (m_renderObject)
//		{
//			m_renderObject->Capture_Bone( tur.m_turretAngleBone );
//			m_renderObject->Control_Bone( tur.m_turretAngleBone, turretXfrm );
//		}
//	}
//}

//-------------------------------------------------------------------------------------------------
/*
	Note that, strictly speaking this code is WRONG, since it assumes it will get called every frame,
	but in fact, will only get called every frame that it is visible. In practice, this isn't a big problem,
	but...

	@todo fix me someday (srj)
*/
void W3DModelDraw::handleClientRecoil()
{
	if (!m_curState || !(m_curState->m_validStuff & ModelConditionInfo::BARRELS_VALID))
	{
		return;
	}

	const W3DModelDrawModuleData* d = getW3DModelDrawModuleData();

	// do recoil, if any
	for (int wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
	{
		if (!m_curState->m_hasRecoilBonesOrMuzzleFlashes[wslot])
			continue;

		const ModelConditionInfo::WeaponBarrelInfoVec& barrels = m_curState->m_weaponBarrelInfoVec[wslot];
		WeaponRecoilInfoVec& recoils = m_weaponRecoilInfoVec[wslot];
		Int count = barrels.size();
		Int recoilCount = recoils.size();
		DEBUG_ASSERTCRASH(count == recoilCount, ("Barrel count != recoil count!"));
		count = (count>recoilCount)?recoilCount:count;
		for (Int i = 0; i < count; ++i)
		{
			if (barrels[i].m_muzzleFlashBone != 0)
			{
				Bool hidden = recoils[i].m_state != WeaponRecoilInfo::RECOIL_START;
				//DEBUG_LOG(("adjust muzzleflash %08lx for Draw %08lx state %s to %d at frame %d",subObjToHide,this,m_curState->m_description.str(),hidden?1:0,TheGameLogic->getFrame()));
				barrels[i].setMuzzleFlashHidden(m_renderObject, hidden, this);
			}

			const Real TINY_RECOIL = 0.01f;
			if (barrels[i].m_recoilBone != 0)
			{
				switch (recoils[i].m_state )
				{
					case WeaponRecoilInfo::IDLE:
						// nothing
						break;

					case WeaponRecoilInfo::RECOIL_START:
					case WeaponRecoilInfo::RECOIL:
						recoils[i].m_shift += recoils[i].m_recoilRate;
						recoils[i].m_recoilRate *= d->m_recoilDamping;			// recoil decelerates
						if (recoils[i].m_shift >= d->m_maxRecoil)
						{
							recoils[i].m_shift = d->m_maxRecoil;
							recoils[i].m_state = WeaponRecoilInfo::SETTLE;
						}
						else if (fabs(recoils[i].m_recoilRate) < TINY_RECOIL)
						{
							recoils[i].m_state = WeaponRecoilInfo::SETTLE;
						}
						break;

					case WeaponRecoilInfo::SETTLE:
						recoils[i].m_shift -= d->m_recoilSettle;
						if (recoils[i].m_shift <= 0.0f)
						{
							recoils[i].m_shift = 0.0f;
							recoils[i].m_state = WeaponRecoilInfo::IDLE;
						}
						break;
				}

				Matrix3D gunXfrm;
				gunXfrm.Make_Identity();
				gunXfrm.Translate_X( -recoils[i].m_shift );
				//DEBUG_ASSERTLOG(recoils[i].m_shift==0.0f,("adjust bone %d by %f",recoils[i].m_recoilBone,recoils[i].m_shift));

				if (m_renderObject)
				{
					m_renderObject->Capture_Bone( barrels[i].m_recoilBone );
					m_renderObject->Control_Bone( barrels[i].m_recoilBone, gunXfrm );
				}
			}
			else
			{
				recoils[i].m_state = WeaponRecoilInfo::IDLE;
				//DEBUG_LOG(("reset Draw %08lx state %08lx",this,m_curState));
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/*
	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME

	This function must not EVER do ANYTHING which can in any way, shape, or form
	affect GameLogic in any way; if it does, net desyncs will occur and we
	will all lose our jobs. This must remain pure-client-only, and ensure
	that nothing it does can be detected, even in read-only form, by GameLogic!

	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME
*/
Bool W3DModelDraw::claimsPersistentSlot(const ParticleSysBoneInfo& attachment)
{
	enum { PERSIST_NONE, PERSIST_HOLD, PERSIST_KILL, PERSIST_SPAWN };
	if (m_particleSystemIDs.empty())
		return attachment.persistMode != PERSIST_HOLD && attachment.persistMode != PERSIST_KILL;
	for (size_t i = 0; i < m_particleSystemIDs.size(); ++i)
	{
		ParticleSysTrackerType& tracker = m_particleSystemIDs[i];
		if (tracker.persistId != attachment.persistId)
			continue;
		if (attachment.persistMode == PERSIST_SPAWN || tracker.killed)
			return FALSE;
		if (attachment.persistMode == PERSIST_HOLD || attachment.persistMode == PERSIST_KILL)
		{
			if (ParticleSystem* sys = TheParticleSystemManager->findParticleSystem(tracker.id))
				sys->destroy();
			if (attachment.persistMode == PERSIST_KILL)
			{
				tracker.killed = TRUE;
				tracker.id = INVALID_PARTICLE_SYSTEM_ID;
			}
			else
				m_particleSystemIDs.erase(m_particleSystemIDs.begin() + i);
			return FALSE;
		}
	}
	return TRUE;
}

void W3DModelDraw::recalcBonesForClientParticleSystems()
{
	if (m_needRecalcBoneParticleSystems)
	{
		const Drawable* drawable = getDrawable();
		if (drawable != nullptr )
		{

			if( m_curState != nullptr && drawable->testDrawableStatus( DRAWABLE_STATUS_NO_STATE_PARTICLES ) == FALSE )
			{
				for (std::vector<ParticleSysBoneInfo>::const_iterator it = m_curState->m_particleSysBones.begin(); it != m_curState->m_particleSysBones.end(); ++it)
				{
#if !RTS_GENERALS
					if (it->fxTrigger.isNotEmpty() && !it->fxTrigger.isNone() &&
						it->fxTrigger.compareNoCase(RetailDamageFXTriggerNames[drawable->getRetailImpactFXTrigger()]) != 0)
						continue;
#endif
					if (it->persistId != 0 && !claimsPersistentSlot(*it))
						continue;
					ParticleSystem *sys = TheParticleSystemManager->createParticleSystem(it->particleSystemTemplate);
					if (sys != nullptr)
					{
						Coord3D pos;
						pos.zero();
						Real rotation = 0.0f;

						Int boneIndex = m_renderObject ? m_renderObject->Get_Bone_Index(it->boneName.str()) : 0;
						if (boneIndex != 0)
						{
							if (m_renderObject->Is_In_Scene() && shouldDeferRenderMutation())
							{
								m_needRecalcBoneParticleSystems = TRUE;
								sys->destroy();
								return;
							}
							Matrix3D originalTransform = m_renderObject->Get_Transform();
							Matrix3D tmp(true);
							tmp.Scale(getDrawable()->getScale());
							m_renderObject->Set_Transform(tmp);

							const Matrix3D& boneTransform = m_renderObject->Get_Bone_Transform(boneIndex);
							Vector3 vpos = boneTransform.Get_Translation();
							rotation = boneTransform.Get_Z_Rotation();

							m_renderObject->Set_Transform(originalTransform);

							pos.x = vpos.X;
							pos.y = vpos.Y;
							pos.z = vpos.Z;
						}

						// got the bone position...
						sys->setPosition(&pos);

						// and the direction, so that the system is oriented like the bone is
						sys->rotateLocalTransformZ(rotation);

						// Attach it to the object...
						sys->attachToDrawable(drawable);

						// important: mark it as do-not-save, since we'll just re-create it when we reload.
						sys->setSaveable(FALSE);

						if (drawable->isDrawModuleHidden(*this) || m_fullyObscuredByShroud)
						{
							sys->stop(); // don't start the systems for drawables that are hidden.
						}

						// store the particle system id so we can kill it later.

						ParticleSysTrackerType tracker;
						tracker.id = sys->getSystemID();
						const Bool followsBone = getW3DModelDrawModuleData()->m_particlesAttachedToAnimatedBones ||
							(RetailFileLayers::enabled() && it->followBone);
						tracker.boneIndex = followsBone ? boneIndex : 0;
						tracker.persistId = it->persistId;

						m_particleSystemIDs.push_back( tracker );
					}
				}
			}
		}
		m_needRecalcBoneParticleSystems = false;
	}
}



//-------------------------------------------------------------------------------------------------
/*
	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME

	This function must not EVER do ANYTHING which can in any way, shape, or form
	affect GameLogic in any way; if it does, net desyncs will occur and we
	will all lose our jobs. This must remain pure-client-only, and ensure
	that nothing it does can be detected, even in read-only form, by GameLogic!

	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME
*/
Bool W3DModelDraw::updateBonesForClientParticleSystems()
{
	const Drawable* drawable = getDrawable();
	if (drawable != nullptr && m_curState != nullptr && m_renderObject != nullptr )
	{
		for (const ParticleSysTrackerType& tracker : m_particleSystemIDs)
		{
			if (tracker.boneIndex == 0)
				continue;

			if (ParticleSystem* sys = TheParticleSystemManager->findParticleSystem(tracker.id))
			{
				const Matrix3D& boneTransform = m_renderObject->Get_Bone_Transform(tracker.boneIndex);
				const Vector3 translation = boneTransform.Get_Translation();
				const Coord3D position = {translation.X, translation.Y, translation.Z};
				sys->setPosition(&position);
				sys->rotateLocalTransformZ(boneTransform.Get_Z_Rotation());
				sys->setLocalTransform(&boneTransform);
				sys->setSkipParentXfrm(true);
			}
		}
	}

	return TRUE;

}




//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setTerrainDecal(TerrainDecalType type)
{
	if (m_terrainDecal)
		m_terrainDecal->release();

	m_terrainDecal = nullptr;

	if (type == TERRAIN_DECAL_NONE || type >= TERRAIN_DECAL_MAX)
		//turning off decals on this object. (or bad value.)
		return;

	const ThingTemplate *tmplate=getDrawable()->getTemplate();

	//create a new terrain decal
	Shadow::ShadowTypeInfo decalInfo;
	decalInfo.allowUpdates = FALSE;	//shadow image will never update
	decalInfo.allowWorldAlign = TRUE;	//shadow image will wrap around world objects
	decalInfo.m_type = SHADOW_ALPHA_DECAL;

	//decalInfo.m_type = SHADOW_ADDITIVE_DECAL;//temporary kluge to test graphics

	if (type == TERRAIN_DECAL_SHADOW_TEXTURE)
		strlcpy(decalInfo.m_ShadowName, tmplate->getShadowTextureName().str(), ARRAY_SIZE(decalInfo.m_ShadowName));
	else
		strlcpy(decalInfo.m_ShadowName, TerrainDecalTextureName[type], ARRAY_SIZE(decalInfo.m_ShadowName));
	decalInfo.m_sizeX = tmplate->getShadowSizeX();
	decalInfo.m_sizeY = tmplate->getShadowSizeY();
	decalInfo.m_offsetX = tmplate->getShadowOffsetX();
	decalInfo.m_offsetY = tmplate->getShadowOffsetY();
	if (TheProjectedShadowManager)
		m_terrainDecal = TheProjectedShadowManager->addDecal(m_renderObject,&decalInfo);
	if (m_terrainDecal)
	{	m_terrainDecal->enableShadowInvisible(m_fullyObscuredByShroud);
		m_terrainDecal->enableShadowRender(m_shadowEnabled && !isHiddenByScript());
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setTerrainDecalSize(Real x, Real y)
{
	if (m_terrainDecal)
	{
		m_terrainDecal->setSize(x,y);
	}
}
//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setTerrainDecalOpacity(Real o)
{
	if (m_terrainDecal)
	{
		m_terrainDecal->setOpacity((Int)(255.0f * o));
	}
}


//-------------------------------------------------------------------------------------------------
void W3DModelDraw::nukeCurrentRender(Matrix3D* xform)
{
	m_pendingSubObjectHides.clear();
	m_pendingBoneHides.clear();
	m_hasPendingHeadlightHide = FALSE;
	m_pauseAnimation = false;

	// changing geometry, so we need to remove shadow if present
	unregisterModelShadow();
	if (m_shadow)
		m_shadow->release();
	m_shadow = nullptr;

	if(m_terrainDecal)
		m_terrainDecal->release();
	m_terrainDecal = nullptr;

	if (m_airGroundIndicator)
		m_airGroundIndicator->release();
	m_airGroundIndicator = nullptr;

	if (m_headlightDynamicLight)
	{
		m_headlightDynamicLight->setEnabled(false);
		m_headlightDynamicLight = nullptr;
	}

	clearPendingRenderAnimation();
	if (m_renderObject)
	{
		// save the transform for the new model
		if (xform)
			*xform = m_renderObject->Get_Transform();
		if (W3DDisplay::m_3DScene != nullptr)
			W3DDisplay::m_3DScene->Remove_Render_Object(m_renderObject);
		REF_PTR_RELEASE(m_renderObject);
		m_renderObject = nullptr;
	}
	else
	{
		if (xform)
		{
			*xform = *getDrawable()->getTransformMatrix();
		}
	}
}

//-------------------------------------------------------------------------------------------------
#if defined(RTS_DEBUG)	//art wants to see buildings without flags as a test.
void W3DModelDraw::hideGarrisonFlags(Bool hide)
{
	if (!m_renderObject)
		return;

	setSubObjectHidden("POLE", hide);
}
#endif

void W3DModelDraw::hideAllHeadlights(Bool hide)
{
	if (m_renderObject && m_renderObject->Is_In_Scene() && shouldDeferRenderMutation())
	{
		m_hasPendingHeadlightHide = TRUE;
		m_pendingHeadlightHideValue = hide;
		registerPendingRenderFlush();
		if (hide && m_headlightDynamicLight)
		{
			m_headlightDynamicLight->setEnabled(false);
			m_headlightDynamicLight = nullptr;
		}
		return;
	}

	m_hasHeadlights = false;
	if (m_renderObject)
	{
		for (Int subObj = 0; subObj < m_renderObject->Get_Num_Sub_Objects(); subObj++)
		{
			RenderObjClass* test = m_renderObject->Get_Sub_Object(subObj);
			if (strstr(test->Get_Name(),"HEADLIGHT"))
			{
				test->Set_Hidden(hide);
				m_hasHeadlights = true;
			}
			test->Release_Ref();
		}
	}
	if (hide && m_headlightDynamicLight)
	{
		m_headlightDynamicLight->setEnabled(false);
		m_headlightDynamicLight = nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
/** Where this model's headlights shine from and which way, out of its visible HEADLIGHT beam meshes:
 * the beam starts at the mesh's pivot and runs along whichever of its own axes reaches furthest
 * from it, +Y on 84 of the 95 beams in W3DZH.big and +X on the Avenger and the train. The origin
 * is the middle of the mesh across that axis, so a mesh holding both lamps puts one light between
 * them. Several meshes are averaged into one light. FALSE when no beam is showing. */
Bool W3DModelDraw::headlightBeam(Vector3& origin, Vector3& direction, Real& reach) const
{
	origin.Set(0.0f, 0.0f, 0.0f);
	direction.Set(0.0f, 0.0f, 0.0f);
	reach = 0.0f;
	if (m_renderObject == nullptr)
		return false;

	Int beams = 0;
	for (Int subObj = 0; subObj < m_renderObject->Get_Num_Sub_Objects(); subObj++)
	{
		RenderObjClass* test = m_renderObject->Get_Sub_Object(subObj);
		if (!test->Is_Hidden() && strstr(test->Get_Name(), "HEADLIGHT"))
		{
			AABoxClass box;
			test->Get_Obj_Space_Bounding_Box(box);
			const Vector3 lo = box.Center - box.Extent;
			const Vector3 hi = box.Center + box.Extent;
			Int axis = 0;
			Real length = 0.0f;
			Real sign = 1.0f;
			for (Int a = 0; a < 3; ++a)
			{
				if (hi[a] > length) { length = hi[a]; axis = a; sign = 1.0f; }
				if (-lo[a] > length) { length = -lo[a]; axis = a; sign = -1.0f; }
			}
			// a lamp lens a unit long lights nothing
			if (length > 5.0f)
			{
				Vector3 start = box.Center;
				start[axis] = (sign > 0.0f) ? lo[axis] : hi[axis];
				Vector3 local(0.0f, 0.0f, 0.0f);
				local[axis] = sign;
				const Matrix3D& tm = test->Get_Transform();
				Vector3 worldStart, worldWay;
				Matrix3D::Transform_Vector(tm, start, &worldStart);
				Matrix3D::Rotate_Vector(tm, local, &worldWay);
				origin += worldStart;
				direction += worldWay;
				if (length > reach)
					reach = length;
				++beams;
			}
		}
		test->Release_Ref();
	}
	if (beams == 0 || direction.Length2() < 1e-6f)
		return false;

	origin /= (Real)beams;
	direction.Normalize();
	return true;
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::updateHeadlightDynamicLight()
{
	if (m_hideHeadlights || !m_hasHeadlights || getDrawable() == nullptr || m_renderObject == nullptr ||
		(TheGlobalData && !TheGlobalData->isVehicleHeadlights()))
	{
		if (m_headlightDynamicLight)
		{
			m_headlightDynamicLight->setEnabled(false);
			m_headlightDynamicLight = nullptr;
		}
		return;
	}

	if (getDrawable()->isDrawModuleHidden(*this) || m_fullyObscuredByShroud)
	{
		if (m_headlightDynamicLight)
		{
			m_headlightDynamicLight->setEnabled(false);
			m_headlightDynamicLight = nullptr;
		}
		return;
	}

	Vector3 origin, direction;
	Real reach = 0.0f;
	if (!headlightBeam(origin, direction, reach))
	{
		if (m_headlightDynamicLight)
		{
			m_headlightDynamicLight->setEnabled(false);
			m_headlightDynamicLight = nullptr;
		}
		return;
	}

	direction.Z = 0.0f;
	if (direction.Length2() < 1e-4f)
	{
		if (m_headlightDynamicLight)
		{
			m_headlightDynamicLight->setEnabled(false);
			m_headlightDynamicLight = nullptr;
		}
		return;
	}
	direction.Normalize();
	direction.Z = -0.2f; // tilt down 11 degrees towards ground
	direction.Normalize();

	Real clampedReach = WWMath::Clamp(reach * 2.5f, 60.0f, 180.0f);
	Vector3 lightPos = origin + direction * (clampedReach * 0.45f);
	lightPos.Z += 6.0f;

	if (m_headlightDynamicLight == nullptr && W3DDisplay::m_3DScene != nullptr)
	{
		m_headlightDynamicLight = W3DDisplay::m_3DScene->getADynamicLight();
	}

	if (m_headlightDynamicLight)
	{
		m_headlightDynamicLight->setEnabled(true);
		m_headlightDynamicLight->Set_Ambient(Vector3(0.35f, 0.33f, 0.28f));
		m_headlightDynamicLight->Set_Diffuse(Vector3(0.95f, 0.90f, 0.75f));
		m_headlightDynamicLight->Set_Far_Attenuation_Range(clampedReach * 0.2f, clampedReach);
		m_headlightDynamicLight->Set_Position(lightPos);
		m_headlightDynamicLight->Set_Flag(LightClass::FAR_ATTENUATION, true);
	}
}

//-------------------------------------------------------------------------------------------------
// GeneralsX @feature felipebraz 17/10/2026 Unified sizing calculation for tactical ground indicator and picking
Real W3DModelDraw::calculateAirGroundIndicatorSize(const ThingTemplate *tmplate)
{
	Real size = tmplate ? tmplate->getShadowSizeX() : 0.0f;
	if (size <= 0.0f && tmplate)
	{
		size = tmplate->getShadowSizeY();
	}
	if (size <= 0.0f)
	{
		size = DEFAULT_AIR_GROUND_INDICATOR_SIZE;
	}
	// GeneralsX @tweak felipebraz 16/10/2026 Reduce indicator size by 20% for cleaner visual footprint
	size *= 0.80f;
	if (size < 20.0f)
	{
		size = 20.0f;
	}
	return size;
}

//-------------------------------------------------------------------------------------------------
// GeneralsX @feature Mr. Meeseeks 16/10/2026 Tactical ground indicator for airborne units (C&C3 style ground ring)
void W3DModelDraw::updateAirGroundIndicator()
{
	Drawable *draw = getDrawable();
	if (draw == nullptr || m_renderObject == nullptr || !draw->isKindOf(KINDOF_AIRCRAFT) ||
		(TheGlobalData && !TheGlobalData->isAirUnitGroundIndicator()))
	{
		if (m_airGroundIndicator)
		{
			m_airGroundIndicator->release();
			m_airGroundIndicator = nullptr;
		}
		return;
	}

	// Tactical ground indicator is exclusive to the local human player's airborne units
	const Object *obj = draw->getObject();
	if (obj && obj->isEffectivelyDead())
	{
		if (m_airGroundIndicator)
		{
			m_airGroundIndicator->release();
			m_airGroundIndicator = nullptr;
		}
		return;
	}

	// GeneralsX @feature felipebraz 16/10/2026 Restrict tactical ground indicator to aircraft controlled by the local player
	if (ThePlayerList && ThePlayerList->getLocalPlayer())
	{
		if (obj == nullptr || obj->getControllingPlayer() != ThePlayerList->getLocalPlayer())
		{
			if (m_airGroundIndicator)
			{
				m_airGroundIndicator->release();
				m_airGroundIndicator = nullptr;
			}
			return;
		}
	}

	// GeneralsX @tweak felipebraz 16/10/2026 Restrict indicator to controllable combat/utility aircraft,
	// excluding automated support planes (e.g. supply cargo planes, carpet bombers, airstrikes)
	if (!draw->isSelectable() || !draw->isKindOf(KINDOF_SELECTABLE) || draw->isKindOf(KINDOF_IGNORED_IN_GUI))
	{
		if (m_airGroundIndicator)
		{
			m_airGroundIndicator->release();
			m_airGroundIndicator = nullptr;
		}
		return;
	}

	// GeneralsX @bugfix felipebraz 17/10/2026 Suppress ground indicator when aircraft is stealthed/cloaked
	if (draw->getStealthLook() != STEALTHLOOK_NONE || draw->isDrawModuleHidden(*this) || m_fullyObscuredByShroud || m_renderObject->Is_Hidden())
	{
		if (m_airGroundIndicator)
			m_airGroundIndicator->enableShadowRender(FALSE);
		return;
	}

	Real heightAboveGround = draw->getHeightAboveTerrain();
	if (!WWMath::Is_Valid_Float(heightAboveGround) || heightAboveGround < MIN_AIR_GROUND_INDICATOR_HEIGHT)
	{
		if (m_airGroundIndicator)
			m_airGroundIndicator->enableShadowRender(FALSE);
		return;
	}

	if (m_airGroundIndicator == nullptr && TheProjectedShadowManager != nullptr)
	{
		Shadow::ShadowTypeInfo indicatorInfo;
		indicatorInfo.allowUpdates = FALSE;
		indicatorInfo.allowWorldAlign = TRUE;
		indicatorInfo.m_type = SHADOW_ALPHA_DECAL;
		strlcpy(indicatorInfo.m_ShadowName, "extargeteralpha", ARRAY_SIZE(indicatorInfo.m_ShadowName));

		Real size = calculateAirGroundIndicatorSize(draw->getTemplate());

		indicatorInfo.m_sizeX = size;
		indicatorInfo.m_sizeY = size;
		indicatorInfo.m_offsetX = 0.0f;
		indicatorInfo.m_offsetY = 0.0f;

		m_airGroundIndicator = TheProjectedShadowManager->addDecal(m_renderObject, &indicatorInfo);
	}

	if (m_airGroundIndicator)
	{
		m_airGroundIndicator->enableShadowRender(TRUE);
		m_airGroundIndicator->enableShadowInvisible(m_fullyObscuredByShroud);

		Real rawLift = (heightAboveGround - MIN_AIR_GROUND_INDICATOR_HEIGHT) / BLEND_AIR_GROUND_INDICATOR_HEIGHT;
		Real liftFactor = WWMath::Is_Valid_Float(rawLift) ? WWMath::Clamp(rawLift, 0.0f, 1.0f) : 0.0f;

		Bool isSelected = draw->isSelected();
		Real baseOpacity = isSelected ? 180.0f : 75.0f; // ~70% when selected, ~30% subtle in normal flight
		Real rawOpacity = baseOpacity * liftFactor;
		Int opacity = WWMath::Is_Valid_Float(rawOpacity) ? (Int)WWMath::Clamp(rawOpacity, 0.0f, 255.0f) : 0;

		Color playerColor = 0x00FFFFFF;
		if (obj)
		{
			Color c = obj->getIndicatorColor();
			if ((c & 0x00FFFFFF) != 0)
				playerColor = c;
		}

		m_airGroundIndicator->setColor(playerColor);
		m_airGroundIndicator->setOpacity(opacity);
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::hideAllMuzzleFlashes(const ModelConditionInfo* state, RenderObjClass* renderObject, W3DModelDraw* draw)
{
	if (!state || !renderObject)
		return;

	if (!(state->m_validStuff & ModelConditionInfo::BARRELS_VALID))
	{
		return;
	}

	for (int wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
	{
		if (!state->m_hasRecoilBonesOrMuzzleFlashes[wslot])
			continue;

		const ModelConditionInfo::WeaponBarrelInfoVec& barrels = state->m_weaponBarrelInfoVec[wslot];
		for (ModelConditionInfo::WeaponBarrelInfoVec::const_iterator it = barrels.begin(); it != barrels.end(); ++it)
		{
			if (it->m_muzzleFlashBone != 0)
			{
				it->setMuzzleFlashHidden(renderObject, true, draw);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
template<class T>
struct ReleaseHeroAsset
{
	void operator()(T* asset) const { asset->Release_Ref(); }
};

template<class T>
using HeroAssetRef = std::unique_ptr<T, ReleaseHeroAsset<T>>;

using HeroTextureCache = std::map<TextureClass*, HeroAssetRef<TextureClass>>;

static HeroAssetRef<TextureClass> makeHeroTexture(
	TextureClass& diffuse, TextureClass& mask, const uint32_t (&palette)[3])
{
	for (TextureClass* texture : { &diffuse, &mask })
	{
		if (!texture->Is_Initialized())
			TextureLoader::Request_Foreground_Loading(texture);
		if (!texture->Is_Initialized() || texture->Is_Missing_Texture())
			return {};
	}

	HeroAssetRef<SurfaceClass> source(diffuse.Get_Surface_Level());
	HeroAssetRef<SurfaceClass> sourceMask(mask.Get_Surface_Level());
	if (!source || !sourceMask)
		return {};
	SurfaceClass::SurfaceDescription desc;
	SurfaceClass::SurfaceDescription maskDesc;
	source->Get_Description(desc);
	sourceMask->Get_Description(maskDesc);
	if (!desc.Width || !desc.Height || !maskDesc.Width || !maskDesc.Height)
		return {};

	HeroAssetRef<SurfaceClass> output(NEW_REF(SurfaceClass, (desc.Width, desc.Height, WW3D_FORMAT_A8R8G8B8)));
	HeroAssetRef<SurfaceClass> weights(NEW_REF(SurfaceClass, (maskDesc.Width, maskDesc.Height, WW3D_FORMAT_A8R8G8B8)));
	output->Copy(0, 0, 0, 0, desc.Width, desc.Height, source.get());
	weights->Copy(0, 0, 0, 0, maskDesc.Width, maskDesc.Height, sourceMask.get());

	int texturePitch;
	int maskPitch;
	auto* pixels = static_cast<unsigned char*>(output->Lock(&texturePitch));
	const auto* masks = static_cast<const unsigned char*>(weights->Lock(&maskPitch));
	if (pixels && masks)
	{
		for (unsigned y = 0; y < desc.Height; ++y)
		{
			auto* row = reinterpret_cast<uint32_t*>(pixels + y * texturePitch);
			const auto* maskRow = reinterpret_cast<const uint32_t*>(masks + (y * maskDesc.Height / desc.Height) * maskPitch);
			for (unsigned x = 0; x < desc.Width; ++x)
				row[x] = CreateAHeroRules::applyColorMask(row[x], maskRow[x * maskDesc.Width / desc.Width], palette);
		}
	}
	if (masks)
		weights->Unlock();
	if (pixels)
		output->Unlock();
	if (!pixels || !masks)
		return {};

	HeroAssetRef<TextureClass> result(NEW_REF(TextureClass, (output.get(), static_cast<MipCountType>(diffuse.Get_Mip_Level_Count()))));
	result->Get_Filter() = diffuse.Get_Filter();
	return result;
}

static void applyHeroColors(RenderObjClass* object, W3DAssetManager& assets,
	const uint32_t (&palette)[3], HeroTextureCache& cache)
{
	if (object->Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		auto* mesh = static_cast<MeshClass*>(object);
		HeroAssetRef<MaterialInfoClass> materials(mesh->Get_Material_Info());
		if (!materials)
			return;
		std::vector<std::pair<TextureClass*, TextureClass*>> replacements;
		for (int i = 0; i < materials->Texture_Count(); ++i)
		{
			TextureClass* diffuse = materials->Peek_Texture(i);
			if (!diffuse)
				continue;
			auto [entry, added] = cache.try_emplace(diffuse);
			if (added)
			{
				const AsciiString maskName = CreateAHeroSystem::findColorMask(diffuse->Get_Texture_Name().str());
				if (!maskName.isEmpty())
				{
					HeroAssetRef<TextureClass> mask(assets.Get_Texture(maskName.str()));
					if (mask)
						entry->second = makeHeroTexture(*diffuse, *mask, palette);
				}
			}
			if (entry->second)
				replacements.emplace_back(diffuse, entry->second.get());
		}
		if (replacements.empty())
			return;
		mesh->Make_Unique();
		materials.reset(mesh->Get_Material_Info());
		HeroAssetRef<MeshModelClass> model(mesh->Get_Model());
		for (const auto& [original, replacement] : replacements)
		{
			model->Replace_Texture(original, replacement);
			for (int i = 0; i < materials->Texture_Count(); ++i)
				if (materials->Peek_Texture(i) == original)
					materials->Replace_Texture(i, replacement);
		}
		return;
	}
	for (int i = 0; i < object->Get_Num_Sub_Objects(); ++i)
	{
		HeroAssetRef<RenderObjClass> child(object->Get_Sub_Object(i));
		if (child)
			applyHeroColors(child.get(), assets, palette, cache);
	}
}

static std::vector<const SubObjectsUpgradeModuleData*> getSubObjectTextureUpgrades(const Drawable& drawable)
{
	std::vector<const SubObjectsUpgradeModuleData*> upgrades;
	const Object* object = drawable.getObject();
	if (!object)
		return upgrades;

	const NameKeyType key = NAMEKEY("SubObjectsUpgrade");
	for (BehaviorModule** module = object->getBehaviorModules(); *module; ++module)
	{
		if ((*module)->getModuleNameKey() != key)
			continue;
		if (const auto* data = static_cast<const SubObjectsUpgrade*>(*module)->getActiveTextureUpgrade())
			upgrades.push_back(data);
	}
	return upgrades;
}

static Bool turretNamesDiffer(const ModelConditionInfo* a, const ModelConditionInfo* b)
{
	if (!(a->m_validStuff & ModelConditionInfo::TURRETS_VALID) || !(b->m_validStuff & ModelConditionInfo::TURRETS_VALID))
	{
		return true;
	}
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (a->m_turrets[i].m_turretAngleNameKey != b->m_turrets[i].m_turretAngleNameKey ||
				a->m_turrets[i].m_turretPitchNameKey != b->m_turrets[i].m_turretPitchNameKey)
			return true;

	return false;
}

//-------------------------------------------------------------------------------------------------
/** Change the model for this drawable. If color is non-zero, it will also apply team color to the
	model */
//-------------------------------------------------------------------------------------------------
void W3DModelDraw::applyScriptSubObjects(const std::vector<ScriptSubObjectAction>& actions)
{
	for (const ScriptSubObjectAction& action : actions)
	{
		if (action.permanent)
			showSubObject(action.subObjName, !action.hide);
		if (m_renderObject)
			setSubObjectHidden(action.subObjName, action.hide);
	}
}

void W3DModelDraw::resolveTransitionChain(ScriptedStateResult& result, const ModelConditionInfo*& newState,
	const ModelConditionInfo*& nextState)
{
	const ModelConditionInfo* previousForTransition = newState;
	nextState = newState->m_transitionSig == NO_TRANSITION ? newState : nullptr;
	newState = result.transition;
	result.transition = nullptr;

	std::vector<const ModelConditionInfo*> visited{previousForTransition};
	for (;;)
	{
		visited.push_back(newState);
		ScriptedStateResult transitionResult = evaluateStateScript(previousForTransition, newState, -1, 0.0f, TRUE);
		result.subObjects.insert(result.subObjects.end(),
			transitionResult.subObjects.begin(), transitionResult.subObjects.end());
		result.animationIndex = transitionResult.animationIndex;
		if (!transitionResult.transition)
			break;
		nextState = nullptr;
		previousForTransition = newState;
		newState = transitionResult.transition;
		if (std::find(visited.begin(), visited.end(), newState) != visited.end())
			break;
	}
}

void W3DModelDraw::reenterCurrentState()
{
	if (!m_curState)
		return;

	Int forcedAnimIndex = -1;
	if (!(TheGameState && TheGameState->isInLoadGame()))
	{
		ScriptedStateResult result = evaluateStateScript(m_curState, m_curState, m_whichAnimInCurState, 0.0f,
			m_curState->m_transitionSig != NO_TRANSITION);
		if (result.transition != nullptr)
		{
			const ModelConditionInfo* targetState = m_curState;
			const ModelConditionInfo* nextState = nullptr;
			resolveTransitionChain(result, targetState, nextState);
			doHideShowSubObjs(&targetState->m_hideShowVec);
			applyScriptSubObjects(result.subObjects);
			const ModelConditionInfo* prevState = m_curState;
			m_curState = targetState;
			m_nextState = nextState;
			m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
			adjustAnimation(prevState, -1.0f, FALSE, result.animationIndex);
			if (targetState->m_animationState != m_enteredAnimationState)
			{
				m_enteredAnimationState = targetState->m_animationState;
				if (targetState->m_enteringStateFX != nullptr)
					FXList::doFXFromDrawable(targetState->m_enteringStateFX, *getDrawable());
			}
			return;
		}
		applyScriptSubObjects(result.subObjects);
		forcedAnimIndex = result.animationIndex;
	}
	adjustAnimation(m_curState, -1.0f, FALSE, forcedAnimIndex);
}

void W3DModelDraw::setModelState(const ModelConditionInfo* newState)
{
	DEBUG_ASSERTCRASH(newState, ("invalid state in W3DModelDraw::setModelState"));

#ifdef DEBUG_OBJECT_ID_EXISTS
	if (getDrawable() && getDrawable()->getObject() && getDrawable()->getObject()->getID() == TheObjectIDToDebug)
	{
		DEBUG_LOG(("REQUEST switching to state %s for obj %s %d",newState->m_description.str(),getDrawable()->getObject()->getTemplate()->getName().str(),getDrawable()->getObject()->getID()));
	}
#endif
	const ModelConditionInfo* nextState = nullptr;
	ScriptedStateResult scriptResult;
	if (m_curState != nullptr && newState != nullptr)
	{
		if ((m_curState == newState && m_nextState == nullptr) ||
				(m_curState != nullptr && m_nextState == newState))
		{
#ifdef DEBUG_OBJECT_ID_EXISTS
			if (getDrawable() && getDrawable()->getObject() && getDrawable()->getObject()->getID() == TheObjectIDToDebug)
			{
				DEBUG_LOG(("IGNORE duplicate state %s for obj %s %d",newState->m_description.str(),getDrawable()->getObject()->getTemplate()->getName().str(),getDrawable()->getObject()->getID()));
			}
#endif
			return;
		}
		else if (newState != m_curState &&
							newState->m_allowToFinishKey != NAMEKEY_INVALID &&
							newState->m_allowToFinishKey == m_curState->m_transitionKey &&
							m_renderObject &&
							!isAnimationComplete(m_renderObject))
		{
#ifdef DEBUG_OBJECT_ID_EXISTS
			if (getDrawable() && getDrawable()->getObject() && getDrawable()->getObject()->getID() == TheObjectIDToDebug)
			{
				DEBUG_LOG(("ALLOW_TO_FINISH state %s for obj %s %d",newState->m_description.str(),getDrawable()->getObject()->getTemplate()->getName().str(),getDrawable()->getObject()->getID()));
			}
#endif
			m_nextState = newState;
			m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
			return;
		}
	}

	const Bool enteringAnimationState = newState != nullptr &&
		(m_curState == nullptr || m_curState->m_animationState != newState->m_animationState);
	if (enteringAnimationState && !(TheGameState && TheGameState->isInLoadGame()))
	{
		scriptResult = evaluateStateScript(m_curState, newState, m_whichAnimInCurState,
			scriptedAnimationFraction(m_renderObject), newState->m_transitionSig != NO_TRANSITION);
		if (scriptResult.transition != nullptr)
		{
			resolveTransitionChain(scriptResult, newState, nextState);
		}
		else if (scriptResult.continuePrevious && m_curState != nullptr && finishCurrentScriptedAnimation())
		{
			applyScriptSubObjects(scriptResult.subObjects);
			m_nextState = newState;
			m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
			return;
		}
	}

	if (nextState == nullptr && m_curState != nullptr && newState != nullptr &&
		newState != m_curState && m_curState->m_transitionSig == NO_TRANSITION &&
		m_curState->m_transitionKey != NAMEKEY_INVALID && newState->m_transitionKey != NAMEKEY_INVALID)
	{
		const ModelConditionInfo* transState = findTransitionForSig(buildTransitionSig(m_curState->m_transitionKey, newState->m_transitionKey));
		if (transState != nullptr)
		{
			nextState = newState;
			newState = transState;
			scriptResult.animationIndex = -1;
		}
	}

	// get this here, before we change anything... we'll need it to pass to adjustAnimation (srj)
	Real prevAnimFraction = getCurrentAnimFraction();

	//
	// Set up any particle effects for the new model.  Also stop the old ones, note that we
	// will never allow the placement of new ones if the status bit is set that tells us
	// we should not automatically create particle systems for the model condition states
	//
	if( getDrawable()->testDrawableStatus( DRAWABLE_STATUS_NO_STATE_PARTICLES ) == FALSE )
		m_needRecalcBoneParticleSystems = true;

	stopClientParticleSystems(TRUE);

	// and always hide muzzle flashes, in case modelstate and model have crossed at the same time
	hideAllMuzzleFlashes(newState, m_renderObject, this);

	Bool keepAnimation = FALSE;
#if !RTS_GENERALS
	if (m_curState && newState->m_modelName != m_curState->m_modelName && !newState->m_retainSubObjects)
		m_temporarySubObjects.clear();
#endif
	// note that different states might use the same model; for these, don't go thru the
	// expense of creating a new render-object. (exception: if color is changing, or subobjs are changing,
	// or a few other things...)
	if (m_curState == nullptr ||
			newState->m_modelName != m_curState->m_modelName ||
			(RetailFileLayers::enabled() && newState->m_textureSwaps != m_curState->m_textureSwaps) ||
			turretNamesDiffer(newState, m_curState)
			// srj sez: I'm not sure why we want to do the "hard stuff" if we have projectile bones; I think
			// it is a holdover from days gone by when bones were handled quite differently, rather than being cached.
			// but doing this hard stuff is a lot more work, and I think it's unnecessary, so let's remove this.
			//|| (newState->m_validStuff & ModelConditionInfo::HAS_PROJECTILE_BONES)
		)
	{
		const auto releaseModel = [](HLodClass* model) { model->Release_Ref(); };
		std::unique_ptr<HLodClass, decltype(releaseModel)> previousModel(nullptr, releaseModel);
		const Bool wasPaused = m_pauseAnimation;
		if (RetailFileLayers::enabled() && !(TheGameState && TheGameState->isInLoadGame()) &&
			!newState->m_animations.empty() &&
			m_renderObject && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
		{
			previousModel.reset(static_cast<HLodClass*>(m_renderObject));
			previousModel->Add_Ref();
		}
		Matrix3D transform;
		nukeCurrentRender(&transform);
		Drawable* draw = getDrawable();

		if (newState->m_modelName.isEmpty())
		{
			m_renderObject = nullptr;
			m_renderObjectScale = 1.0f;
		}
		else
		{
			m_renderObjectScale = draw->getScale();
			m_renderObject = W3DDisplay::m_assetManager->Create_Render_Obj(newState->m_modelName.str(), m_renderObjectScale, m_hexColor);
			if (m_renderObject && RetailFileLayers::enabled())
			{
				auto* assets = W3DDisplay::m_assetManager;
				m_textureUpgrades = getSubObjectTextureUpgrades(*draw);
				if (!newState->m_textureSwaps.empty())
					assets->replaceInstanceTextures(m_renderObject, newState->m_textureSwaps);
				for (const auto* upgrade : m_textureUpgrades)
					assets->replaceInstanceTextures(m_renderObject, upgrade->m_upgradeTextures,
						upgrade->m_recolorHouse ? m_hexColor : 0, &upgrade->m_excludeSubObjects);
				const Object* object = draw->getObject();
				const Color* colors = object ? object->getCreateAHeroColors() : nullptr;
				if (colors)
				{
					std::copy_n(colors, 3, m_createAHeroColors);
					const uint32_t palette[] = { uint32_t(colors[0]), uint32_t(colors[1]), uint32_t(colors[2]) };
					HeroTextureCache cache;
					applyHeroColors(m_renderObject, *assets, palette, cache);
				}
				else
					std::fill_n(m_createAHeroColors, 3, 0);
			}
			DEBUG_ASSERTCRASH(m_renderObject, ("*** ASSET ERROR: Model %s not found!",newState->m_modelName.str()));
		}

		//BONEPOS_LOG(("validateStuff() from within W3DModelDraw::setModelState()"));
		//BONEPOS_DUMPREAL(draw->getScale());

		newState->validateStuff(draw->getScale(), getW3DModelDrawModuleData()->m_extraPublicBones);
		if (previousModel)
		{
			if (m_renderObject && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD &&
				static_cast<HLodClass*>(m_renderObject)->Copy_Animation_State_From(*previousModel))
			{
				const ModelConditionInfo* previousAnimation = m_curState ? m_curState->m_animationState : m_enteredAnimationState;
				keepAnimation = previousAnimation && previousAnimation == newState->m_animationState;
				if (keepAnimation)
					m_pauseAnimation = wasPaused;
			}
			previousModel.reset();
		}
		// ensure that any muzzle flashes from the *new* state, start out hidden...
//		hideAllMuzzleFlashes(newState, m_renderObject);//moved to above
		rebuildWeaponRecoilInfo(newState);
		doHideShowSubObjs(&newState->m_hideShowVec);

#if defined(RTS_DEBUG)	//art wants to see buildings without flags as a test.
		if (TheGlobalData->m_hideGarrisonFlags && draw->isKindOf(KINDOF_STRUCTURE))
			hideGarrisonFlags(TRUE);
#endif

		const ThingTemplate *tmplate = draw->getTemplate();

		// set up tracks, if not already set.
		if (m_renderObject &&
				TheGlobalData->m_makeTrackMarks &&
				!m_trackRenderObject &&
				TheTerrainTracksRenderObjClassSystem != nullptr &&
				!getW3DModelDrawModuleData()->m_trackFile.isEmpty())
		{
			m_trackRenderObject = TheTerrainTracksRenderObjClassSystem->bindTrack(m_renderObject, 1.0f*MAP_XY_FACTOR, getW3DModelDrawModuleData()->m_trackFile.str());
			if (draw && m_trackRenderObject)
				m_trackRenderObject->setOwnerDrawable(draw);
		}

		// set up shadows
		Shadow::ShadowTypeInfo shadowInfo;
		// a tree the buffer casts for us wants no decal of its own under it
		if (!registerModelShadow() &&
				m_renderObject && TheW3DShadowManager && fillShadowInfoFromTemplate(tmplate, *m_renderObject, &shadowInfo))
		{
			// a projectile's decal is ours rather than the template's - never trade it for a volume
			Bool promotedToVolume = tmplate->getShadowType() != SHADOW_NONE &&
									promoteSkinShadowToVolume(m_renderObject, &shadowInfo);
			// a prop we handed a volume the template never asked for falls back the same way
			if (tmplate->getShadowType() == SHADOW_NONE && shadowInfo.m_type == SHADOW_VOLUME)
				promotedToVolume = TRUE;

			DEBUG_ASSERTCRASH(m_shadow == nullptr, ("m_shadow is not null"));
			m_shadow = TheW3DShadowManager->addShadow(m_renderObject, &shadowInfo, draw);

			if (m_shadow == nullptr && promotedToVolume)
			{	// no usable shadow geometry in this model - fall back to the decal the template asked for
				fillShadowInfoFromTemplate(tmplate, *m_renderObject, &shadowInfo, FALSE);
				m_shadow = TheW3DShadowManager->addShadow(m_renderObject, &shadowInfo, draw);
			}

			if (m_shadow)
			{	m_shadow->enableShadowInvisible(m_fullyObscuredByShroud);
				m_shadow->enableShadowRender(m_shadowEnabled);
			}
		}

		if( m_renderObject )
		{
			if (RetailFileLayers::enabled() && getW3DModelDrawModuleData()->isGlowEnabled())
				m_renderObject->Enable_Glow(getW3DModelDrawModuleData()->isGlowEmissive());
			// set collision type for render object.  Used by WW3D2 collision code.
			// @fix Accumulate pick types instead of replacing sequentially,
			// so that objects with multiple KindOf flags (e.g. SELECTABLE + FORCEATTACKABLE)
			// are pickable by any matching pick type query.
			{
				int collType = 0;
				if (tmplate->isKindOf(KINDOF_SELECTABLE))
					collType |= PICK_TYPE_SELECTABLE;
				if (tmplate->isKindOf(KINDOF_SHRUBBERY))
					collType |= PICK_TYPE_SHRUBBERY;
				if (tmplate->isKindOf(KINDOF_MINE))
					collType |= PICK_TYPE_MINES;
				if (tmplate->isKindOf(KINDOF_FORCEATTACKABLE))
					collType |= PICK_TYPE_FORCEATTACKABLE;
				if (tmplate->isKindOf(KINDOF_CLICK_THROUGH))
					collType = 0;
				m_renderObject->Set_Collision_Type( collType );
			}

			Object *obj = draw->getObject();
 			if( obj )
   		{

				// for non bridge objects we adjust some collision types
				if( obj->isKindOf( KINDOF_BRIDGE ) == FALSE &&
						obj->isKindOf( KINDOF_BRIDGE_TOWER ) == FALSE )
				{

					if( obj->isKindOf( KINDOF_STRUCTURE ) && draw->getModelConditionFlags().test( MODELCONDITION_RUBBLE ) )
					{
	 					//A dead building, -- don't allow the user to click on rubble! Treat it as a location instead.
	   				m_renderObject->Set_Collision_Type( 0 );
					}
					else if( obj->isEffectivelyDead() )
					{
 						//A dead object, -- don't allow the user to click on rubble/hulks! Treat it as a location instead.
	   				m_renderObject->Set_Collision_Type( 0 );
					}
				}
   		}

			m_renderObject->Set_User_Data(draw->getDrawableInfo());

			if (isHiddenByScript() || draw->isDrawModuleHidden(*this))
			{
				if (m_renderObject->Is_In_Scene() && shouldDeferRenderMutation())
				{
					m_hasPendingHidden = TRUE;
					m_pendingHiddenValue = TRUE;
					registerPendingRenderFlush();
				}
				else
				{
					m_renderObject->Set_Hidden(TRUE);
				}
				if (m_shadow)
					m_shadow->enableShadowRender(FALSE);
				m_shadowEnabled = FALSE;
			}

			m_renderObject->Set_Transform(transform);
			if (W3DDisplay::m_3DScene != nullptr)
				W3DDisplay::m_3DScene->Add_Render_Object(m_renderObject);
			onRenderObjRecreated();
		}
	}
	else
	{

		//BONEPOS_LOG(("validateStuff() from within W3DModelDraw::setModelState()"));
		//BONEPOS_DUMPREAL(getDrawable()->getScale());

		newState->validateStuff(getDrawable()->getScale(), getW3DModelDrawModuleData()->m_extraPublicBones);
		rebuildWeaponRecoilInfo(newState);

		// ensure that any muzzle flashes from the *previous* state, are hidden...
//		hideAllMuzzleFlashes(m_curState, m_renderObject);// moved to above

		doHideShowSubObjs(&newState->m_hideShowVec);
	}
	applyScriptSubObjects(scriptResult.subObjects);
	hideAllHeadlights(m_hideHeadlights);

	const ModelConditionInfo* prevState = m_curState;
	m_curState = newState;
	m_nextState = nextState;
	m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
	if (!keepAnimation)
		adjustAnimation(prevState, prevAnimFraction, FALSE, scriptResult.animationIndex);

	if (newState->m_animationState == m_enteredAnimationState)
		return;
	m_enteredAnimationState = newState->m_animationState;

	if (newState->m_enteringStateFX != nullptr && !(TheGameState && TheGameState->isInLoadGame()))
		FXList::doFXFromDrawable(newState->m_enteringStateFX, *getDrawable());
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::replaceModelConditionState(const ModelConditionFlags& c)
{
	m_hideHeadlights = c.test(MODELCONDITION_NIGHT) ? false : true;

	const ModelConditionInfo* info = findBestInfo(c);
	if (info)
		setModelState(info);

	hideAllHeadlights(m_hideHeadlights);
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setSelectable(Bool selectable)
{
	// set collision type for render object.  Used by WW3D2 collision code.
	if( m_renderObject )
	{
		int current = m_renderObject->Get_Collision_Type();
		if (selectable) {
			current |= PICK_TYPE_SELECTABLE;
		} else {
			current &= ~PICK_TYPE_SELECTABLE;
		}
		m_renderObject->Set_Collision_Type(current);
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::replaceIndicatorColor(Color color)
{
	if (!getW3DModelDrawModuleData()->m_okToChangeModelColor)
		return;

	if (getRenderObject())
	{
		Int newColor = (color == 0) ? 0 : (color | 0xFF000000);
		if (newColor != m_hexColor)
		{
			m_hexColor = newColor;

			// set these to nullptr to force a regen of everything in setModelState.
			const ModelConditionInfo* tmp = m_curState;
			m_curState = nullptr;
			m_nextState = nullptr;
			m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
			setModelState(tmp);
		}
	}
}

//-------------------------------------------------------------------------------------------------
// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
Bool W3DModelDraw::clientOnly_getRenderObjInfo(Coord3D* pos, Real* boundingSphereRadius, Matrix3D* transform) const
{
	if (!m_renderObject)
		return false;

	Vector3 objPos = m_renderObject->Get_Position();	//get position of object
	pos->x = objPos.X;
	pos->y = objPos.Y;
	pos->z = objPos.Z;

	*transform = m_renderObject->Get_Transform();
	*boundingSphereRadius = m_renderObject->Get_Bounding_Sphere().Radius;

	return true;
}

//-------------------------------------------------------------------------------------------------
Bool W3DModelDrawModuleData::getProjectileLaunchOffset(
	const ModelBoneSource& source,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	Matrix3D* launchPos,
	WhichTurretType tur,
	Coord3D* turretRotPos,
	Coord3D* turretPitchPos
) const
{
	const ModelConditionInfo* stateToUse = findBestInfo(source.conditions);
	if (!stateToUse)
	{
		CRCDEBUG_LOG(("can't find best info"));
		return false;
	}
#if defined(RTS_DEBUG)
	CRCDEBUG_LOG(("getProjectileLaunchOffset() for %s", stateToUse->getDescription().str()));
#endif

	stateToUse->validateStuff(source.scale, m_extraPublicBones);

	DEBUG_ASSERTCRASH(stateToUse->m_transitionSig == NO_TRANSITION, ("getProjectileLaunchOffset called with a transition state"));
	DEBUG_ASSERTCRASH(specificBarrelToUse >= 0, ("specificBarrelToUse should now always be explicit"));

	CRCDEBUG_LOG(("wslot = %d", wslot));
	const ModelConditionInfo::WeaponBarrelInfoVec& wbvec = stateToUse->m_weaponBarrelInfoVec[wslot];
	if( wbvec.empty() )
	{
		// Can't find the launch pos, but they might still want the other info they asked for
		CRCDEBUG_LOG(("empty wbvec"));
		//BONEPOS_LOG(("empty wbvec"));
		launchPos = nullptr;
	}
	else
	{
		if (specificBarrelToUse < 0 || specificBarrelToUse >= wbvec.size())
			specificBarrelToUse = 0;

		if (launchPos)
		{
			CRCDEBUG_LOG(("specificBarrelToUse = %d", specificBarrelToUse));
			*launchPos = wbvec[specificBarrelToUse].m_projectileOffsetMtx;

			if (tur != TURRET_INVALID)
			{
				launchPos->Pre_Rotate_Z(stateToUse->m_turrets[tur].m_turretArtAngle);
				launchPos->Pre_Rotate_Y(-stateToUse->m_turrets[tur].m_turretArtPitch);
			}
			DUMPMATRIX3D(launchPos);
		}
	}

	if (turretRotPos)
		turretRotPos->zero();
	if (turretPitchPos)
		turretPitchPos->zero();

	if (tur != TURRET_INVALID)
	{
#ifdef CACHE_ATTACH_BONE
		const Vector3* offset = getAttachToDrawableBoneOffset(source);
#endif
		const ModelConditionInfo::TurretInfo& turInfo = stateToUse->m_turrets[tur];
		if (turretRotPos)
		{
			if (turInfo.m_turretAngleNameKey != NAMEKEY_INVALID &&
					!stateToUse->findPristineBonePos(turInfo.m_turretAngleNameKey, *turretRotPos))
			{
				DEBUG_CRASH(("*** ASSET ERROR: TurretBone %s not found!",KEYNAME(turInfo.m_turretAngleNameKey).str()));
			}
#ifdef CACHE_ATTACH_BONE
			if (offset)
			{
				turretRotPos->x += offset->X;
				turretRotPos->y += offset->Y;
				turretRotPos->z += offset->Z;
			}
#endif
		}
		if (turretPitchPos)
		{
			if (turInfo.m_turretPitchNameKey != NAMEKEY_INVALID &&
					!stateToUse->findPristineBonePos(turInfo.m_turretPitchNameKey, *turretPitchPos))
			{
				DEBUG_CRASH(("*** ASSET ERROR: TurretBone %s not found!",KEYNAME(turInfo.m_turretPitchNameKey).str()));
			}
#ifdef CACHE_ATTACH_BONE
			if (offset)
			{
				turretPitchPos->x += offset->X;
				turretPitchPos->y += offset->Y;
				turretPitchPos->z += offset->Z;
			}
#endif
		}
	}
	return launchPos != nullptr;// return if LaunchPos is valid or not
}

//-------------------------------------------------------------------------------------------------
Int W3DModelDrawModuleData::getPristineBonePositions(
	const ModelBoneSource& source,
	const char* boneNamePrefix,
	Int startIndex,
	Coord3D* positions,
	Matrix3D* transforms,
	Int maxBones
) const
{
	const ModelConditionInfo* stateToUse = findBestInfo(source.conditions);
	if (!stateToUse)
		return 0;

	stateToUse->validateStuff(source.scale, m_extraPublicBones);

	const ModuleInfo& drawModules = source.thingTemplate->getDrawModuleInfo();
	for (Int module = 0; startIndex == 0 && module < drawModules.getCount(); ++module)
	{
		const ModuleData* data = drawModules.getNthData(module);
		const W3DModelDrawModuleData* sibling = data ? data->getAsW3DModelDrawModuleData() : nullptr;
		if (sibling && sibling != this && sibling->m_attachToDrawableBone.compareNoCase(boneNamePrefix) == 0)
			stateToUse->requirePublicBone(sibling->m_attachToDrawableBone, source.scale);
	}

	const ModuleInfo& behaviors = source.thingTemplate->getBehaviorModuleInfo();
	for (Int module = 0; module < behaviors.getCount(); ++module)
	{
		const auto* contain = dynamic_cast<const OpenContainModuleData*>(behaviors.getNthData(module));
		if (!contain)
			continue;
		for (const auto& passenger : contain->m_passengerBonePrefixes)
			if (isPassengerSeatBone(passenger.bonePrefix, boneNamePrefix))
				stateToUse->requirePublicBone(passenger.bonePrefix, source.scale);
	}

	const int MAX_BONE_GET = 64;
	Matrix3D tmpMtx[MAX_BONE_GET];

	if (maxBones > MAX_BONE_GET)
		maxBones = MAX_BONE_GET;

	if (transforms == nullptr)
		transforms = tmpMtx;

	Int posCount = 0;
	Int endIndex = (startIndex == 0) ? 0 : 99;
	char buffer[256];
	Int i = startIndex;
	for (; i <= endIndex; ++i)
	{
		if (i == 0)
			strlcpy(buffer, boneNamePrefix, ARRAY_SIZE(buffer));
		else
			snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", boneNamePrefix, i);

		for (char *c = buffer; c && *c; ++c)
		{
			// convert to all-lowercase since that's how we filled in the map
			*c = tolower(*c);
		}

		const Matrix3D* mtx = stateToUse->findPristineBone(NAMEKEY(buffer), nullptr);
		if (mtx)
		{
			transforms[posCount] = *mtx;
//			if (isValidTimeToCalcLogicStuff())
//			{
//				DUMPMATRIX3D(mtx);
//			}
		}
		else
		{
			if (source.missingBoneTransform)
				transforms[posCount] = *source.missingBoneTransform;
			else
				transforms[posCount].Make_Identity();
			break;
		}

		++posCount;
		if (posCount >= maxBones)
			break;
	}

#ifdef CACHE_ATTACH_BONE
	if (posCount > 0 && m_attachToDrawableBone.compareNoCase(boneNamePrefix) != 0)
	{
		if (const Vector3* offset = getAttachToDrawableBoneOffset(source))
		{
			for (i = 0; i < posCount; ++i)
				transforms[i].Set_Translation(transforms[i].Get_Translation() + *offset);
		}
	}
#endif

	if (positions && transforms)
	{
		for (i = 0; i < posCount; ++i)
		{
			Vector3 pos = transforms[i].Get_Translation();
			positions[i].x = pos.X;
			positions[i].y = pos.Y;
			positions[i].z = pos.Z;
//			if (isValidTimeToCalcLogicStuff())
//			{
//				DUMPCOORD3D(&(positions[i]));
//			}
		}
	}

//	if (isValidTimeToCalcLogicStuff())
//	{
//		CRCDEBUG_LOG(("end of W3DModelDraw::getPristineBonePositionsForConditionState()"));
//	}

	return posCount;
}


//-------------------------------------------------------------------------------------------------
// (gth) C&C3 Added this accessor for the bounding box of a render object in a W3DModelDraw module
// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
Bool W3DModelDraw::clientOnly_getRenderObjBoundBox(OBBoxClass * boundbox) const
{
	if (!m_renderObject)
		return false;

	AABoxClass aabox;
	m_renderObject->Get_Obj_Space_Bounding_Box(aabox);

	const Matrix3D& tm = m_renderObject->Get_Transform();

	// build an OBB for this AAB,transform
	OBBoxClass box0(aabox.Center,aabox.Extent);
	OBBoxClass::Transform(tm,box0,boundbox);

	return true;
}


//-------------------------------------------------------------------------------------------------
// (gth) C&C3 Added this accessor for a bone transform in the render object
// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
Bool W3DModelDraw::clientOnly_getRenderObjBoneTransform(const AsciiString & boneName,Matrix3D * set_tm) const
{
	if (!m_renderObject) {
		return false;
	}

	int idx = m_renderObject->Get_Bone_Index(boneName.str());
	if (idx == 0) {
		set_tm->Make_Identity();
		return false;
	} else {
		*set_tm = m_renderObject->Get_Bone_Transform(idx);
		return true;
	}
}


//-------------------------------------------------------------------------------------------------
Bool W3DModelDraw::getCurrentWorldspaceClientBonePositions(const char* boneName, Matrix3D& transform) const
{
	RT_ACCESS_READ("W3DModelDraw.renderObject");
	if (!m_renderObject)
		return false;

	Int boneIndex = m_renderObject->Get_Bone_Index(boneName);
	if (boneIndex == 0 && RetailFileLayers::enabled() && stricmp(boneName, "ROOTDUMMY") == 0)
		boneIndex = m_renderObject->Get_Bone_Index("ROOT DUMMY");
	if (boneIndex == 0)
		return false;

	transform = m_renderObject->Get_Bone_Transform(boneIndex);
	return true;
}

//-------------------------------------------------------------------------------------------------
Int W3DModelDraw::getCurrentBonePositions(
	const char* boneNamePrefix,
	Int startIndex,
	Coord3D* positions,
	Matrix3D* transforms,
	Int maxBones
) const
{
	const int MAX_BONE_GET = 64;
	Matrix3D tmpMtx[MAX_BONE_GET];

	if (maxBones > MAX_BONE_GET)
		maxBones = MAX_BONE_GET;

	if (transforms == nullptr)
		transforms = tmpMtx;

	if( !m_renderObject )
		return 0;

	// ugh... kill the mtx so we get it in modelspace, not world space
	Matrix3D originalTransform = m_renderObject->Get_Transform();	// save the transform
// which is faster: slamming the xform (and invalidating the objects xforms)
// or inverting it ourself? gotta profile to see. (srj)
#define DO_INV
#ifdef DO_INV
	Matrix3D inverse;
	originalTransform.Get_Orthogonal_Inverse(inverse);
	inverse.Scale(getDrawable()->getScale());
#else
	Matrix3D tmp(true);
	tmp.Scale(getDrawable()->getScale());
	m_renderObject->Set_Transform(tmp);					// set to identity transform
#endif

	Int posCount = 0;
	Int endIndex = (startIndex == 0) ? 0 : 99;
	char buffer[256];
	Int i = startIndex;
	for (; i <= endIndex; ++i)
	{
		if (i == 0)
			strlcpy(buffer, boneNamePrefix, ARRAY_SIZE(buffer));
		else
			snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", boneNamePrefix, i);

		Int boneIndex = m_renderObject->Get_Bone_Index(buffer);
		if (boneIndex == 0)
			break;

		transforms[posCount] = m_renderObject->Get_Bone_Transform(boneIndex);
#ifdef DO_INV
		transforms[posCount].preMul(inverse);
#endif
		//DEBUG_ASSERTCRASH(!m_renderObject->Is_Bone_Captured(boneIndex), ("bone is captured!"));

		++posCount;
		if (posCount >= maxBones)
			break;
	}

	if (positions && transforms)
	{
		for (i = 0; i < posCount; ++i)
		{
			Vector3 pos = transforms[i].Get_Translation();
			positions[i].x = pos.X;
			positions[i].y = pos.Y;
			positions[i].z = pos.Z;
		}
	}

#ifdef DO_INV
#else
	m_renderObject->Set_Transform(originalTransform);					// restore it
#endif

	return posCount;
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::flushPendingTransforms()
{
	if (g_pendingTransformDraws.empty())
		return;
	std::vector<W3DModelDraw *> pending;
	pending.swap(g_pendingTransformDraws);
	for (W3DModelDraw *draw : pending)
	{
		if (!draw)
			continue;
		draw->m_inPendingTransformList = FALSE;
		if (draw->m_pendingRenderTransform)
			draw->applyPendingRenderTransform();
		if (draw->m_pendingRenderAnimation.active)
			draw->applyPendingRenderAnimation();
		if (draw->m_hasPendingHidden)
			draw->applyPendingHidden();
		if (!draw->m_pendingSubObjectHides.empty())
			draw->applyPendingSubObjectHides();
		if (!draw->m_pendingBoneHides.empty())
			draw->applyPendingBoneHides();
		if (draw->m_hasPendingHeadlightHide)
			draw->applyPendingHeadlightHide();
	}
}

Bool W3DModelDraw::deferBoneHideIfNeeded(RenderObjClass *fullObject, Int boneIndex, Bool hidden)
{
	if (!fullObject || fullObject != m_renderObject || !fullObject->Is_In_Scene() || !shouldDeferRenderMutation())
		return FALSE;
	m_pendingBoneHides.push_back({boneIndex, hidden});
	registerPendingRenderFlush();
	return TRUE;
}

void W3DModelDraw::applyPendingBoneHides()
{
	if (m_pendingBoneHides.empty())
		return;
	std::vector<PendingBoneHide> pending;
	pending.swap(m_pendingBoneHides);
	if (!m_renderObject)
		return;
	for (const auto& entry : pending)
	{
		RenderObjClass* childObject = m_renderObject->Get_Sub_Object_On_Bone(0, entry.boneIndex);
		if (childObject)
		{
			childObject->Set_Hidden(entry.hidden);
			childObject->Release_Ref();
		}
	}
}

void W3DModelDraw::applyPendingHeadlightHide()
{
	const Bool hide = m_pendingHeadlightHideValue;
	m_hasPendingHeadlightHide = FALSE;
	hideAllHeadlights(hide);
}

void W3DModelDraw::applyPendingRenderTransform()
{
	m_pendingRenderTransform = FALSE;
	if (m_renderObject)
	{
		Matrix3D mtx = *getDrawable()->getTransformMatrix();
		adjustTransformMtx(mtx);
		m_renderObject->Set_Transform(mtx);
	}

	if (m_trackRenderObject)
	{
		Object *obj = getDrawable()->getObject();
		const Coord3D *pos = getDrawable()->getPosition();

		if (m_fullyObscuredByShroud || (obj && obj->testStatus(OBJECT_STATUS_STEALTHED) == TRUE))
		{
			m_trackRenderObject->addCapEdgeToTrack(pos->x, pos->y);
		}
		else
		{
			if (obj && obj->isSignificantlyAboveTerrain())
				m_trackRenderObject->setAirborne();
			m_trackRenderObject->addEdgeToTrack(pos->x, pos->y);
		}
	}
}

void W3DModelDraw::reactToTransformChange( const Matrix3D* oldMtx,
																					 const Coord3D* oldPos,
																					 Real oldAngle )
{
	if (m_renderObject && m_renderObject->Is_In_Scene() && shouldDeferRenderMutation())
	{
		m_pendingRenderTransform = TRUE;
		registerPendingRenderFlush();
		return;
	}

	applyPendingRenderTransform();
}

//-------------------------------------------------------------------------------------------------
const ModelConditionInfo* W3DModelDraw::findBestInfo(const ModelConditionFlags& c) const
{
	return getW3DModelDrawModuleData()->findBestInfo(c);
}

//-------------------------------------------------------------------------------------------------
Int W3DModelDrawModuleData::getBarrelCount(const ModelBoneSource& source, WeaponSlotType wslot) const
{
	const ModelConditionInfo* stateToUse = findBestInfo(source.conditions);
	if (!stateToUse)
		return 0;
	stateToUse->validateStuff(source.scale, m_extraPublicBones);
	if (!(stateToUse->m_validStuff & ModelConditionInfo::BARRELS_VALID))
		return 0;
	return static_cast<Int>(stateToUse->m_weaponBarrelInfoVec[wslot].size());
}

Int W3DModelDraw::getBarrelCount(WeaponSlotType wslot) const
{
	return (m_curState && (m_curState->m_validStuff & ModelConditionInfo::BARRELS_VALID)) ?
		m_curState->m_weaponBarrelInfoVec[wslot].size() : 0;
}

//-------------------------------------------------------------------------------------------------
Bool W3DModelDraw::handleWeaponFireFX(WeaponSlotType wslot, Int specificBarrelToUse, const FXList* fxl, Real weaponSpeed, const Coord3D* victimPos, Real damageRadius, const Object* target)
{
	DEBUG_ASSERTCRASH(specificBarrelToUse >= 0, ("specificBarrelToUse should now always be explicit"));

	if (!m_curState || !(m_curState->m_validStuff & ModelConditionInfo::BARRELS_VALID))
		return false;

	const ModelConditionInfo::WeaponBarrelInfoVec& wbvec = m_curState->m_weaponBarrelInfoVec[wslot];
	if (wbvec.empty())
	{
		// don't do this... some other module of our drawable may have handled it.
		// just return false and let the caller sort it out.
		// FXList::doFXPos(fxl, getDrawable()->getPosition(), getDrawable()->getTransformMatrix(), weaponSpeed, victimPos);
		return false;
	}

	Bool handled = false;

	if (specificBarrelToUse < 0 || specificBarrelToUse > wbvec.size())
		specificBarrelToUse = 0;

	const ModelConditionInfo::WeaponBarrelInfo& info = wbvec[specificBarrelToUse];

	if (fxl)
	{
		if (info.m_fxBone && m_renderObject)
		{
			const Object *logicObject = getDrawable()->getObject();// This is slow, so store it
			const Object* source = RetailFileLayers::enabled() ? logicObject : nullptr;
			if( ! m_renderObject->Is_Hidden() || (logicObject == nullptr) )
			{
				Matrix3D mtx;
				if (m_renderObject->Is_In_Scene() && shouldDeferRenderMutation())
				{
					Matrix3D baseMtx = *getDrawable()->getTransformMatrix();
					adjustTransformMtx(baseMtx);
					Matrix3D::Multiply(baseMtx, info.m_fxOffsetMtx, &mtx);
				}
				else
				{
					mtx = m_renderObject->Get_Bone_Transform(info.m_fxBone);
				}
				Coord3D pos;
				pos.x = mtx.Get_X_Translation();
				pos.y = mtx.Get_Y_Translation();
				pos.z = mtx.Get_Z_Translation();
				FXList::doFXPos(fxl, &pos, &mtx, weaponSpeed, victimPos, damageRadius, source, target);
			}
			else
			{
				// Else, I should just use my logic position for the effect placement.
				// Things in transports regularly fire from inside (hidden), so this is not weird.
				const Matrix3D *mtx;
				Coord3D pos;
				mtx = logicObject->getTransformMatrix();
				pos = *(logicObject->getPosition());
				/** @todo Once Firepoint bones are actually implemented, this matrix will become correct.
				// Unless of course they decide to not have the tracers come out of the windows, but rather go towards the target.
				// In that case, tracers will have to be rewritten to be "point towards secondary" instead of
				// "point straight ahead" which assumes we are facing the target.
				*/
				FXList::doFXPos(fxl, &pos, mtx, weaponSpeed, victimPos, damageRadius, source, target);
			}

			handled = true;
		}
		else
		{
			DEBUG_LOG(("*** no FXBone found for a non-null FXL"));
		}
	}

	if (info.m_recoilBone || info.m_muzzleFlashBone)
	{
		//DEBUG_LOG(("START muzzleflash %08lx for Draw %08lx state %s at frame %d",info.m_muzzleFlashBone,this,m_curState->m_description.str(),TheGameLogic->getFrame()));
		WeaponRecoilInfo& recoil = m_weaponRecoilInfoVec[wslot][specificBarrelToUse];
		recoil.m_state = WeaponRecoilInfo::RECOIL_START;
		recoil.m_recoilRate = getW3DModelDrawModuleData()->m_initialRecoil;
		if (info.m_muzzleFlashBone != 0)
			info.setMuzzleFlashHidden(m_renderObject, false, this);
	}

	return handled;
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setAnimationLoopDuration(UnsignedInt numFrames)
{
// this is never defined -- srj
#ifdef NO_DURATIONS_ON_TRANSITIONS
	if (m_curState != nullptr && m_curState->m_transition != NO_TRANSITION &&
			m_nextState != nullptr && m_nextState->m_transition == NO_TRANSITION)
	{
		DEBUG_LOG(("deferring pending duration of %d frames",numFrames));
		m_nextStateAnimLoopDuration = numFrames;
		return;
	}

	m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
	DEBUG_ASSERTCRASH(m_curState != nullptr && m_curState->m_transition == NO_TRANSITION, ("Hmm, setAnimationLoopDuration on a transition state is probably not right... see srj"));
#else
	m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
#endif
	Real desiredDurationInMsec = ceilf(numFrames * MSEC_PER_LOGICFRAME_REAL);
	setCurAnimDurationInMsec(desiredDurationInMsec);
}

//-------------------------------------------------------------------------------------------------
/**
	similar to the above, but assumes that the current state is a "ONCE",
	and is smart about transition states... if there is a transition state
	"in between", it is included in the completion time.
*/
void W3DModelDraw::setAnimationCompletionTime(UnsignedInt numFrames)
{
	if (m_curState != nullptr && m_curState->m_transitionSig != NO_TRANSITION && m_curState->m_animations.size() > 0 &&
			m_nextState != nullptr && m_nextState->m_transitionSig == NO_TRANSITION && m_nextState->m_animations.size() > 0)
	{
		// we have a transition; split up the time suitably.
		// note that this is just a guess, and assumes that the states
		// have only one anim each (or, if multiple, that they are
		// all pretty close in natural duration)
		const Real t1 = m_curState->m_animations.front().getNaturalDurationInMsec();
		const Real t2 = m_nextState->m_animations.front().getNaturalDurationInMsec();
		UnsignedInt transTime = REAL_TO_INT_FLOOR((numFrames * t1) / (t1 + t2));
		setAnimationLoopDuration(transTime);
		m_nextStateAnimLoopDuration = numFrames - transTime;
	}
	else
	{
		setAnimationLoopDuration(numFrames);
	}
}

void W3DModelDraw::setWeaponTimingDuration(UnsignedInt numFrames)
{
	if (TheGameLogic == nullptr || numFrames == 0)
	{
		m_weaponTimingEnd = 0;
		return;
	}
	m_weaponTimingEnd = TheGameLogic->getFrame() + numFrames;
	if (m_curState != nullptr && m_whichAnimInCurState >= 0 && m_renderObject != nullptr &&
		m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD &&
		m_curState->m_animations[m_whichAnimInCurState].usesWeaponTiming())
	{
		Real frame = 0.0f;
		Int clipFrames = 0;
		Int mode = 0;
		Real multiplier = 1.0f;
		static_cast<HLodClass*>(m_renderObject)->Peek_Requested_Animation_And_Info(frame, clipFrames, mode, multiplier);
		const Bool backwards = mode == RenderObjClass::ANIM_MODE_ONCE_BACKWARDS;
		const Bool once = mode == RenderObjClass::ANIM_MODE_ONCE || backwards;
		const Real remainingFrames = backwards ? frame : static_cast<Real>(clipFrames - 1) - frame;
		if (once && remainingFrames < 1.0f)
		{
			reenterCurrentState();
			return;
		}
	}
	applyWeaponTiming();
}

void W3DModelDraw::applyWeaponTiming()
{
	if (m_weaponTimingEnd == 0 || TheGameLogic == nullptr || m_curState == nullptr || m_whichAnimInCurState < 0)
		return;
	if (!m_curState->m_animations[m_whichAnimInCurState].usesWeaponTiming())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_weaponTimingEnd <= now || m_renderObject == nullptr || m_renderObject->Class_ID() != RenderObjClass::CLASSID_HLOD)
		return;

	HLodClass* hlod = static_cast<HLodClass*>(m_renderObject);
	Real frame = 0.0f;
	Int numFrames = 0;
	Int mode = 0;
	Real multiplier = 1.0f;
	HAnimClass* anim = hlod->Peek_Requested_Animation_And_Info(frame, numFrames, mode, multiplier);
	if (anim == nullptr || numFrames <= 1 || anim->Get_Frame_Rate() <= 0.0f)
		return;

	const Bool backwards = mode == RenderObjClass::ANIM_MODE_ONCE_BACKWARDS || mode == RenderObjClass::ANIM_MODE_LOOP_BACKWARDS;
	const Bool loops = mode == RenderObjClass::ANIM_MODE_LOOP || mode == RenderObjClass::ANIM_MODE_LOOP_BACKWARDS;
	Real remainingFrames = backwards ? frame : static_cast<Real>(numFrames - 1) - frame;
	if (loops && remainingFrames < 1.0f)
		remainingFrames += static_cast<Real>(numFrames - 1);
	if (remainingFrames < 1.0f)
		return;
	const Real naturalMsec = remainingFrames * 1000.0f / anim->Get_Frame_Rate();
	const Real desiredMsec = static_cast<Real>(m_weaponTimingEnd - now) * MSEC_PER_LOGICFRAME_REAL;
	hlod->Set_Animation_Frame_Rate_Multiplier(naturalMsec / desiredMsec);
}

void W3DModelDraw::traceAnimationState(const Matrix3D& drawTransform) const
{
	static const std::vector<AsciiString> traced = []
	{
		std::vector<AsciiString> names;
		const char* list = std::getenv("GENERALSX_TEST_DRAWTRACE");
		if (list == nullptr)
			return names;
		std::string text(list);
		std::size_t start = 0;
		while (start <= text.size())
		{
			const std::size_t end = std::min(text.find(',', start), text.size());
			if (end > start)
				names.emplace_back(text.substr(start, end - start).c_str());
			start = end + 1;
		}
		return names;
	}();
	if (traced.empty() || TheGameLogic == nullptr)
		return;

	const Drawable* draw = getDrawable();
	const AsciiString& name = draw->getTemplate()->getName();
	if (std::none_of(traced.begin(), traced.end(), [&](const AsciiString& entry) { return entry.compareNoCase(name) == 0; }))
		return;

	if (const Object* object = draw->getObject(); object && m_renderObject)
	{
		const Vector3 drawn = drawTransform.Get_Translation();
		const Coord3D& logic = *object->getPosition();
		std::fprintf(stderr, "TEST draw-position frame=%u id=%u template=%s drawn=%.6f,%.6f,%.6f logic=%.6f,%.6f,%.6f\n",
			TheGameLogic->getFrame(), static_cast<unsigned>(draw->getID()), name.str(),
			drawn.X, drawn.Y, drawn.Z, logic.x, logic.y, logic.z);
	}

	const auto flagNames = [](const ModelConditionFlags& conditions)
	{
		std::string flags;
		for (Int i = 0; i < conditions.size(); ++i)
		{
			const char* bit = conditions.getBitNameIfSet(i);
			if (bit == nullptr)
				continue;
			if (!flags.empty())
				flags += ',';
			flags += bit;
		}
		return flags;
	};
	const std::string flags = flagNames(draw->getModelConditionFlags());
	const char* clip = "-";
	if (m_curState != nullptr && m_whichAnimInCurState >= 0)
		clip = m_curState->m_animations[m_whichAnimInCurState].getName().str();
	Real frame = 0.0f;
	Int numFrames = 0;
	Int mode = 0;
	Real multiplier = 1.0f;
	auto* hlod = m_renderObject && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD
		? static_cast<HLodClass*>(m_renderObject) : nullptr;
	HAnimClass* animation = hlod ? hlod->Peek_Animation_And_Info(frame, numFrames, mode, multiplier) : nullptr;
	static const Bool gaitTrace = std::getenv("GENERALSX_TEST_GAITTRACE") != nullptr;
	if (gaitTrace)
	{
		if (!animation)
			return;

		const ModelConditionInfo* state = m_curState ? m_curState->m_animationState : nullptr;
		const auto required = state && !state->m_conditionsYesVec.empty() ? flagNames(state->m_conditionsYesVec.front()) : "";
		const AsciiString stateName = state && state->m_transitionKey != NAMEKEY_INVALID
			? TheNameKeyGenerator->keyToName(state->m_transitionKey) : AsciiString();
		const Coord3D& position = *draw->getPosition();
		std::string logicFlags = flags;
#if !RTS_GENERALS
		if (const Object* object = draw->getObject())
			logicFlags = flagNames(object->getLogicModelConditions());
#endif
		float blendWeight;
		float blendDuration;
		const HAnimClass* blendSource = hlod->Peek_Animation_Blend_Source(blendWeight, blendDuration);
		const HAnimClass* queued = hlod->Peek_Queued_Animation();
		std::fprintf(stderr, "TEST gait frame=%u id=%u actor=%s module=%s state=%s requires=%s flags=%s clip=%s mode=%d pose=%.3f length=%d fps=%.3f rate=%.5f authored=%.5f distance=%.3f x=%.4f y=%.4f blend=%.4f blend_frames=%.3f blend_from=%s logic=%s model=%s playing=%s queued=%s\n",
			TheGameLogic->getFrame(), static_cast<unsigned>(draw->getID()), name.str(),
			TheNameKeyGenerator->keyToName(getModuleTagNameKey()).str(),
			stateName.isEmpty() ? "-" : stateName.str(), required.empty() ? "-" : required.c_str(),
			flags.empty() ? "-" : flags.c_str(), clip, mode, frame, numFrames, animation->Get_Frame_Rate(),
			multiplier, m_authoredAnimationSpeed, getCurAnimDistanceCovered(), position.x, position.y,
			blendWeight, blendDuration, blendSource ? blendSource->Get_Name() : "-", logicFlags.empty() ? "-" : logicFlags.c_str(),
			m_curState ? m_curState->m_modelName.str() : "-", animation->Get_Name(), queued ? queued->Get_Name() : "-");
		return;
	}
	std::string subObjects;
	if (m_renderObject)
	{
		for (Int i = 0; i < m_renderObject->Get_Num_Sub_Objects(); ++i)
		{
			RenderObjClass* subObj = m_renderObject->Get_Sub_Object(i);
			if (subObj == nullptr)
				continue;
			if (!subObjects.empty())
				subObjects += ',';
			subObjects += subObj->Get_Name();
			subObjects += subObj->Is_Hidden() ? ":hidden" : ":shown";
#if !RTS_GENERALS
			if (subObj->Class_ID() == RenderObjClass::CLASSID_MESH)
			{
				auto* mesh = static_cast<MeshClass*>(subObj);
				auto* model = mesh->Peek_Model();
				const auto* material = model->Peek_Single_Material();
				const ShaderClass shader = model->Get_Single_Shader();
				std::fprintf(stderr, "TEST draw-opacity frame %u id %u mesh %s effective %.6f ocl %.6f material %.6f animation %.6f sorted %d blend %d/%d\n",
					TheGameLogic->getFrame(), static_cast<unsigned>(draw->getID()), mesh->Get_Name(),
					draw->getEffectiveOpacity(), draw->getRetailOclFadeOpacity(), material ? material->Get_Opacity() : 1.0f,
					mesh->Get_Animation_Opacity(), model->Get_Flag(MeshGeometryClass::SORT),
					static_cast<int>(shader.Get_Src_Blend_Func()), static_cast<int>(shader.Get_Dst_Blend_Func()));
			}
#endif
			subObj->Release_Ref();
		}
	}
	const char* model = m_curState != nullptr && m_curState->m_modelName.isNotEmpty() ? m_curState->m_modelName.str() : "-";
	if (m_renderObject)
		std::fprintf(stderr, "TEST draw-visibility frame %u id %u %s module %s hidden %d\n",
			TheGameLogic->getFrame(), static_cast<unsigned>(draw->getID()), name.str(),
			TheNameKeyGenerator->keyToName(getModuleTagNameKey()).str(), m_renderObject->Is_Hidden());
	std::fprintf(stderr, "TEST draw frame %u id %u %s module %s model %s clip %s at %.1f/%d speed %.2f timing end %u flags %s subobjects %s\n",
		TheGameLogic->getFrame(), static_cast<unsigned>(draw->getID()), name.str(),
		TheNameKeyGenerator->keyToName(getModuleTagNameKey()).str(), model, clip, frame, numFrames, multiplier,
		m_weaponTimingEnd, flags.c_str(), subObjects.empty() ? "-" : subObjects.c_str());
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setAnimationFrame( int frame )
{
	if( m_renderObject && m_whichAnimInCurState >= 0 )
	{
		const W3DAnimationInfo& animInfo = m_curState->m_animations[ m_whichAnimInCurState ];
		HAnimClass* animHandle = animInfo.getAnimHandle();
		if (m_renderObject->Is_In_Scene() && shouldDeferRenderMutation())
			queuePendingRenderAnimation(animHandle, static_cast<Real>(frame), RenderObjClass::ANIM_MODE_MANUAL, FALSE, 0.0f, FALSE);
		else
			m_renderObject->Set_Animation( animHandle, frame );
		REF_PTR_RELEASE(animHandle);
	}
}

void W3DModelDraw::setPauseAnimation(Bool pauseAnim)
{
	if (m_pauseAnimation == pauseAnim)
	{
		return;
	}

	m_pauseAnimation = pauseAnim;

	if (m_renderObject && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		float framenum, dummy;
		int mode, numFrames;

		HLodClass* hlod = (HLodClass*)m_renderObject;
		HAnimClass* anim = hlod->Peek_Animation_And_Info(framenum, numFrames, mode, dummy);
		if (anim)
		{
			const Int targetMode = m_pauseAnimation ? RenderObjClass::ANIM_MODE_MANUAL : m_animationMode;
			if (m_pauseAnimation)
				m_animationMode = mode;
			if (m_renderObject->Is_In_Scene() && shouldDeferRenderMutation())
				queuePendingRenderAnimation(anim, framenum, targetMode, FALSE, 0.0f, FALSE);
			else
				hlod->Set_Animation(anim, framenum, targetMode);
		}
	}
}

//-------------------------------------------------------------------------------------------------
#ifdef ALLOW_ANIM_INQUIRIES
// srj sez: not sure if this is a good idea, for net sync reasons...
Real W3DModelDraw::getAnimationScrubScalar() const
{
	return getCurAnimDistanceCovered();
}
#endif

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::rebuildWeaponRecoilInfo(const ModelConditionInfo* state)
{
	Int wslot;

	if (state == nullptr)
	{
		for (wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
		{
			m_weaponRecoilInfoVec[wslot].clear();
		}
	}
	else
	{
		for (wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
		{
			Int ncount = state->m_weaponBarrelInfoVec[wslot].size();
			if (m_weaponRecoilInfoVec[wslot].size() != ncount)
			{
				WeaponRecoilInfo tmp;
				m_weaponRecoilInfoVec[wslot].resize(ncount, tmp);
			}

			for (WeaponRecoilInfoVec::iterator it = m_weaponRecoilInfoVec[wslot].begin(); it != m_weaponRecoilInfoVec[wslot].end(); ++it)
			{
				it->clear();
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Preload any assets for the time of day requested */
//-------------------------------------------------------------------------------------------------
void W3DModelDraw::preloadAssets( TimeOfDay timeOfDay )
{
	const W3DModelDrawModuleData *modData = getW3DModelDrawModuleData();

	if( modData )
		modData->preloadAssets( timeOfDay, getDrawable()->getScale() );
}

//-------------------------------------------------------------------------------------------------
Bool W3DModelDraw::isVisible() const
{
	return (m_renderObject && m_renderObject->Is_Really_Visible());
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::updateProjectileClipStatus( UnsignedInt shotsRemaining, UnsignedInt maxShots, WeaponSlotType slot )
{
	if ((getW3DModelDrawModuleData()->m_projectileBoneFeedbackEnabledSlots & (1 << slot)) == 0)
		return; // Only if specified.

	doHideShowProjectileObjects( shotsRemaining, maxShots, slot );// Means effectively, show m of n.
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::updateDrawModuleSupplyStatus( Int , Int currentSupply )
{
	// This level only cares if you have anything or not
	if( currentSupply > 0 )
	{
		getDrawable()->setModelConditionState( MODELCONDITION_CARRYING );
	}
	else
	{
		getDrawable()->clearModelConditionState( MODELCONDITION_CARRYING );
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::doHideShowProjectileObjects( UnsignedInt showCount, UnsignedInt maxCount, WeaponSlotType slot )
{
	// Loop through the projectile bones, and start hiding off the front.  That is, 8,9 means to hide the first only.
	if (maxCount < showCount)
	{
		DEBUG_CRASH(("Someone is trying to show more projectiles than they have.") );
		return;
	}
	Int hideCount = maxCount - showCount;

	std::vector<ModelConditionInfo::HideShowSubObjInfo> showHideVector;
	ModelConditionInfo::HideShowSubObjInfo oneEntry;
	if (m_curState->m_weaponProjectileHideShowName[slot].isEmpty())
	{
		for( UnsignedInt projectileIndex = 0; projectileIndex < maxCount; projectileIndex++ )
		{
			oneEntry.subObjName.format("%s%02d", m_curState->m_weaponProjectileLaunchBoneName[slot].str(), (projectileIndex + 1));
			oneEntry.hide = (projectileIndex < hideCount);
			showHideVector.push_back( oneEntry );
		}
	}
	else
	{
		oneEntry.subObjName = m_curState->m_weaponProjectileHideShowName[slot];
		oneEntry.hide = (0 < hideCount);
		showHideVector.push_back( oneEntry );
	}

	// Rather than duplicate recursive utility stuff, I will build a vector like those used by the main ShowHide setting
	doHideShowSubObjs(&showHideVector);
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::applyPendingSubObjectHides()
{
	if (m_pendingSubObjectHides.empty())
		return;
	std::vector<PendingSubObjectHide> pending;
	pending.swap(m_pendingSubObjectHides);
	if (!m_renderObject)
		return;
	for (const auto& entry : pending)
	{
		Int index;
		RenderObjClass* subObject = m_renderObject->Get_Sub_Object_By_Name(entry.name.str(), &index);
		if (!subObject)
			continue;
		subObject->Set_Hidden(entry.hidden);
		if (entry.opacity >= 0.0f)
			subObject->Set_Sub_Object_Opacity(entry.opacity);
		if (const HTreeClass* tree = m_renderObject->Get_HTree())
			doHideShowBoneSubObjs(entry.hidden, m_renderObject->Get_Num_Sub_Objects(),
				m_renderObject->Get_Sub_Object_Bone_Index(0, index), m_renderObject, tree, entry.opacity);
		subObject->Release_Ref();
	}
}

Bool W3DModelDraw::setSubObjectHidden(const AsciiString& name, Bool hidden, Real opacity)
{
	if (m_renderObject && m_renderObject->Is_In_Scene() && shouldDeferRenderMutation())
	{
		m_pendingSubObjectHides.push_back({name, hidden, opacity});
		registerPendingRenderFlush();
		return TRUE;
	}
	Int index;
	RenderObjClass* subObject = m_renderObject->Get_Sub_Object_By_Name(name.str(), &index);
	if (!subObject)
		return FALSE;
	subObject->Set_Hidden(hidden);
	if (opacity >= 0.0f)
		subObject->Set_Sub_Object_Opacity(opacity);
	if (const HTreeClass* tree = m_renderObject->Get_HTree())
		doHideShowBoneSubObjs(hidden, m_renderObject->Get_Num_Sub_Objects(),
			m_renderObject->Get_Sub_Object_Bone_Index(0, index), m_renderObject, tree, opacity);
	subObject->Release_Ref();
	return TRUE;
}

#if !RTS_GENERALS
void W3DModelDraw::applyRetailSubObjectFades()
{
	if (!m_renderObject || !TheGameLogic)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (const auto& fade : getDrawable()->getRetailSubObjectFades())
	{
		const Real progress = fade.progress(frame);
		const Bool complete = progress == 1.0f;
		const Bool hidden = fade.show ? progress == 0.0f : complete;
		const Real opacity = complete ? 1.0f : (fade.show ? progress : 1.0f - progress);
		setSubObjectHidden(fade.name, hidden, opacity);
	}
}
#endif

void W3DModelDraw::updateSubObjects()
{
	if (!m_renderObject)
		return;

	if (RetailFileLayers::enabled() && m_curState &&
		m_textureUpgrades != getSubObjectTextureUpgrades(*getDrawable()))
	{
		const ModelConditionInfo* state = m_curState;
		m_curState = nullptr;
		m_nextState = nullptr;
		m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
		setModelState(state);
		return;
	}

#if !RTS_GENERALS
	for (const auto& entry : m_temporarySubObjects)
		setSubObjectHidden(entry.subObjName, entry.hide);
#endif

	for (const auto& entry : m_subObjectVec)
	{
		if (!setSubObjectHidden(entry.subObjName, entry.hide))
			DEBUG_CRASH(("*** ASSET ERROR: SubObject %s not found (%s)!", entry.subObjName.str(), getDrawable()->getTemplate()->getName().str()));
	}

#if !RTS_GENERALS
	for (const auto& entry : m_clientLuaSubObjects)
		setSubObjectHidden(entry.subObjName, entry.hide);
	applyRetailSubObjectFades();
	const Object* object = getDrawable()->getObject();
	if (!RetailFileLayers::enabled() || !object || !object->getBodyModule())
		return;
	const BodyDamageType state = object->getBodyModule()->getDamageState();
	static const NameKeyType key = NAMEKEY("TransitionDamageFX");
	for (BehaviorModule** module = object->getBehaviorModules(); *module; ++module)
	{
		if ((*module)->getModuleNameKey() != key)
			continue;
		const auto& rules = static_cast<const TransitionDamageFX*>(*module)->getSubObjectRules();
		for (const auto& name : rules.m_hideSubObjects[state])
			setSubObjectHidden(name, TRUE);
		for (const auto& name : rules.m_showSubObjects[state])
			setSubObjectHidden(name, FALSE);
	}
#endif
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void W3DModelDraw::crc( Xfer *xfer )
{

	// extend base class
	DrawModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: Added animation frame (CBD)
	*/
// ------------------------------------------------------------------------------------------------
void W3DModelDraw::xfer( Xfer *xfer )
{

	// version
	const Bool extendedSlots = !m_weaponRecoilInfoVec[QUATERNARY_WEAPON].empty() ||
		!m_weaponRecoilInfoVec[QUINARY_WEAPON].empty();
	const Bool retail = RetailFileLayers::enabled();
	XferVersion version = retail ? 5 : (extendedSlots ? 3 : 2);
	xfer->xferVersion(&version, retail ? 5 : 3);

	// extend base class
	DrawModule::xfer( xfer );

	// weapon recoil info vectors
	UnsignedByte recoilInfoCount;
	WeaponRecoilInfo weaponRecoilInfo;
	const Int slotCount = version >= 3 ? WEAPONSLOT_COUNT : QUATERNARY_WEAPON;
	for( Int i = 0; i < slotCount; ++i )
	{

		// count of data here
		recoilInfoCount = m_weaponRecoilInfoVec[ i ].size();
		xfer->xferUnsignedByte( &recoilInfoCount );
		if( xfer->getXferMode() == XFER_SAVE )
		{

			WeaponRecoilInfoVec::const_iterator it;
			for( it = m_weaponRecoilInfoVec[ i ].begin(); it != m_weaponRecoilInfoVec[ i ].end(); ++it )
			{

				// state
				weaponRecoilInfo.m_state = (*it).m_state;
				xfer->xferUser( &weaponRecoilInfo.m_state, sizeof( WeaponRecoilInfo::RecoilState ) );

				// shift
				weaponRecoilInfo.m_shift = (*it).m_shift;
				xfer->xferReal( &weaponRecoilInfo.m_shift );

				// recoil rate
				weaponRecoilInfo.m_recoilRate = (*it).m_recoilRate;
				xfer->xferReal( &weaponRecoilInfo.m_recoilRate );

			}

		}
		else
		{

			// clear this list before loading
			m_weaponRecoilInfoVec[ i ].clear();

			// read each data item
			for( Int j = 0; j < recoilInfoCount; ++j )
			{

				// read state
				xfer->xferUser( &weaponRecoilInfo.m_state, sizeof( WeaponRecoilInfo::RecoilState ) );

				// read shift
				xfer->xferReal( &weaponRecoilInfo.m_shift );

				// read recoil rate
				xfer->xferReal( &weaponRecoilInfo.m_recoilRate );

				// stuff it in the vector
				m_weaponRecoilInfoVec[ i ].push_back( weaponRecoilInfo );

			}

		}

	}

	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	UnsignedByte subObjectCount = static_cast<UnsignedByte>(std::min<std::size_t>(m_subObjectVec.size(),
		std::numeric_limits<UnsignedByte>::max()));
	xfer->xferUnsignedByte(&subObjectCount);
	if (loading)
		m_subObjectVec.resize(subObjectCount);
	const auto xferSubObject = [](Xfer* x, ModelConditionInfo::HideShowSubObjInfo& entry)
	{
		x->xferAsciiString(&entry.subObjName);
		x->xferBool(&entry.hide);
	};
	for (std::size_t i = 0; i < subObjectCount; ++i)
		xferSubObject(xfer, m_subObjectVec[i]);

	// animation
	if( version >= 2 )
	{

		if( xfer->getXferMode() == XFER_SAVE )
		{
				// srj sez: don't save info for transition states, since we can't really
				// restore them effectively.
			if ( m_renderObject &&
					m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD &&
					m_curState &&
					m_curState->m_transitionSig == NO_TRANSITION )
			{

				// cast to HLod
				HLodClass *hlod = (HLodClass*)m_renderObject;

				// get animation info
				Int mode, numFrames;
				Real frame, dummy;
				HAnimClass *anim = hlod->Peek_Requested_Animation_And_Info( frame, numFrames, mode, dummy );

				// animation data is present
				Bool present = anim ? TRUE : FALSE;
				xfer->xferBool( &present );

				// if animation data is present
				if( anim )
				{

					// xfer mode
					xfer->xferInt( &mode );

					//
					// xfer frame as a fraction (this will allow the animations to change
					// in future patches but will still be mostly correct)
					//
					Real percent = frame / INT_TO_REAL( anim->Get_Num_Frames()-1 );
					xfer->xferReal( &percent );
					if (version >= 4)
						xfer->xferReal(&dummy);

				}

			}
			else
			{

				// animation data is *NOT* present
				Bool present = FALSE;
				xfer->xferBool( &present );

			}

		}
		else
		{

			// read animation present flag
			Bool present;
			xfer->xferBool( &present );

			if( present )
			{

				{
					// read mode
					Int mode;
					xfer->xferInt( &mode );		// note, this will be ignored
				}

				// read percent
				Real percent;
				xfer->xferReal( &percent );
				Real rate = 1.0f;
				if (version >= 4)
					xfer->xferReal(&rate);

				//
				// cast render object to HLod, if this is no longer possible we have read the
				// data already and can just ignore it
				//
				if( m_renderObject && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD )
				{
					HLodClass *hlod = (HLodClass *)m_renderObject;

					// get anim
					HAnimClass *anim = hlod->Peek_Animation();

					// set animation data
					if( anim )
					{

						// figure out frame number given percent written in file and total frames on anim
						Real frame = percent * INT_TO_REAL( anim->Get_Num_Frames()-1 );

						float dummy1, dummy2;
						int curMode, dummy3;
						hlod->Peek_Animation_And_Info(dummy1, dummy3, curMode, dummy2);

						// srj sez: do not change the animation mode. it's too risky, since if you change (say) a non-looping
						// to a looping, something might break since it could rely on that anim terminating.

						// set animation data
						hlod->Set_Animation( anim, frame, curMode );
						if (version >= 4)
							hlod->Set_Animation_Frame_Rate_Multiplier(rate);
						if (retail)
						{
							m_previousAnimationFXFrame = frame;
							m_animationFXFirstSample = FALSE;
						}

					}

				}

			}

		}

	}

	if (retail)
	{
		const auto transferSubObjects = [&](Xfer* x, std::vector<ModelConditionInfo::HideShowSubObjInfo>& entries, std::size_t start)
		{
			UnsignedInt count = loading ? 0 : static_cast<UnsignedInt>(entries.size() - start);
			x->xferUnsignedInt(&count);
			for (UnsignedInt i = 0; i < count; ++i)
			{
				if (loading)
				{
					ModelConditionInfo::HideShowSubObjInfo entry;
					xferSubObject(x, entry);
					entries.push_back(std::move(entry));
				}
				else
					xferSubObject(x, entries[start + i]);
			}
		};
		const RetailSaveBlocks::Block<Xfer> extended{"extended-subobjects", [&](Xfer* x) {
			transferSubObjects(x, m_subObjectVec, subObjectCount);
		}, {}};
#if !RTS_GENERALS
		if (loading || !m_temporarySubObjects.empty())
		{
			const RetailSaveBlocks::Block<Xfer> temporary{"temporary-subobjects", [&](Xfer* x) {
				if (loading)
					m_temporarySubObjects.clear();
				transferSubObjects(x, m_temporarySubObjects, 0);
			}, [&] { m_temporarySubObjects.clear(); }};
			RetailSaveBlocks::transferSection<Xfer>(xfer, loading, version >= 5, {extended, temporary});
		}
		else
#endif
		if (loading || m_subObjectVec.size() > subObjectCount)
			RetailSaveBlocks::transferSection<Xfer>(xfer, loading, version >= 5, {extended});
		else
			RetailSaveBlocks::transferSection<Xfer>(xfer, FALSE, version >= 5, {});
	}
	Bool hasSubObjects = !m_subObjectVec.empty();
#if !RTS_GENERALS
	hasSubObjects |= !m_temporarySubObjects.empty();
#endif
	if (loading && hasSubObjects)
		updateSubObjects();

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void W3DModelDraw::loadPostProcess()
{

	// extend base class
	DrawModule::loadPostProcess();

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::crc( Xfer *x )
{
	xfer(x);
}

// ------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::xfer( Xfer *x )
{

	// version
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	x->xferVersion( &version, currentVersion );

	for (ModelConditionVector::iterator it = m_conditionStates.begin(); it != m_conditionStates.end(); ++it)
	{
		ModelConditionInfo *info = &(*it);
		x->xferByte(&(info->m_validStuff));
#if defined(RTS_DEBUG)
		x->xferAsciiString(&(info->m_description));
#endif
		if (info->m_validStuff)
		{
			for (PristineBoneInfoMap::iterator bit = info->m_pristineBones.begin(); bit != info->m_pristineBones.end(); ++bit)
			{
				PristineBoneInfo *bone = &(bit->second);
				x->xferInt(&(bone->boneIndex));
				x->xferUser(&(bone->mtx), sizeof(Matrix3D));
			}
			Int i=0;
			for (; i<MAX_TURRETS; ++i)
			{
				x->xferInt(&(info->m_turrets[i].m_turretAngleBone));
				x->xferInt(&(info->m_turrets[i].m_turretPitchBone));
			}
			for (i=0; i<WEAPONSLOT_COUNT; ++i)
			{
				for (ModelConditionInfo::WeaponBarrelInfoVec::iterator wit = info->m_weaponBarrelInfoVec[i].begin(); wit != info->m_weaponBarrelInfoVec[i].end(); ++wit)
				{
					x->xferUser(&(wit->m_projectileOffsetMtx), sizeof(Matrix3D));
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::loadPostProcess()
{
}

void W3DModelDraw::hashClientState(ClientStateHash& hash) const
{
	hash.putString(ClientStateHash::Animation, m_curState ? m_curState->m_modelName.str() : "-");
	hash.put(ClientStateHash::Animation, m_whichAnimInCurState);
	hash.put(ClientStateHash::Animation, m_weaponTimingEnd);
	if (m_renderObject)
	{
		const Bool hidden = m_renderObject->Is_Hidden() ? TRUE : FALSE;
		hash.put(ClientStateHash::Visibility, hidden);
		if (m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
		{
			Real frame = 0.0f;
			Int numFrames = 0;
			Int mode = 0;
			Real multiplier = 1.0f;
			auto* hlod = static_cast<HLodClass*>(m_renderObject);
			const HAnimClass* animation = hlod->Peek_Animation_And_Info(frame, numFrames, mode, multiplier);
			hash.putString(ClientStateHash::Animation, animation ? animation->Get_Name() : "-");
			hash.put(ClientStateHash::Animation, frame);
			hash.put(ClientStateHash::Animation, mode);
			hash.put(ClientStateHash::Animation, multiplier);
		}
	}
	hash.put(ClientStateHash::Visibility, m_hexColor);
	hash.put(ClientStateHash::Visibility, m_fullyObscuredByShroud);
	const Bool shadow = m_shadow != nullptr;
	const Bool decal = m_terrainDecal != nullptr;
	hash.put(ClientStateHash::Shadow, shadow);
	hash.put(ClientStateHash::Shadow, decal);
	const UnsignedInt particles = static_cast<UnsignedInt>(m_particleSystemIDs.size());
	hash.put(ClientStateHash::Effects, particles);
	for (const ParticleSysTrackerType& tracker : m_particleSystemIDs)
	{
		hash.put(ClientStateHash::Effects, tracker.id);
		hash.put(ClientStateHash::Effects, tracker.boneIndex);
		hash.put(ClientStateHash::Effects, tracker.killed);
	}
	hash.put(ClientStateHash::Pending, m_pendingRenderTransform);
	hash.put(ClientStateHash::Pending, m_hasPendingHidden);
	hash.put(ClientStateHash::Pending, m_hasPendingHeadlightHide);
	hash.put(ClientStateHash::Pending, m_pendingRenderAnimation.active);
	const UnsignedInt hides = static_cast<UnsignedInt>(m_pendingSubObjectHides.size() + m_pendingBoneHides.size());
	hash.put(ClientStateHash::Pending, hides);
}
