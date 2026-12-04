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

// FILE: OpenContain.cpp //////////////////////////////////////////////////////////////////////////
// Author: Colin Day, November 2001
// Desc:   The OpenContain ContainModule allows objects to be contained inside of other
//				 objects.  There is a set of functionality that will be common to
//				 all container modules that provides the actual containment
//				 implementations, those implementations are found here
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/BitFlagsIO.h"
#include "Common/GameAudio.h"
#include "Common/GameState.h"
#include "Common/INIException.h"
#include "Common/Module.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ControlBar.h"

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/OpenContain.h"
#include "Common/ModuleFactory.h"
#include "Common/RetailFileLayers.h"
#include "Common/RetailSaveBlocks.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/RetailHordeTransport.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/wwmath.h"


///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
OpenContainModuleData::OpenContainModuleData()
{

	m_containMax = CONTAIN_MAX_UNKNOWN;  // means we don't care, infinite, unassigned, whatever
	m_passengersAllowedToFire = FALSE;
	m_passengersInTurret = FALSE;
	m_numberOfExitPaths = 1;
	m_damagePercentageToUnits = 0;
	m_isBurnedDeathToUnits = TRUE;
	m_doorOpenTime = 1;
	m_allowInsideKindOf.clear(); m_allowInsideKindOf.flip();		// everything is allowed
	m_forbidInsideKindOf.clear();	// nothing is forbidden
	m_weaponBonusPassedToPassengers = FALSE;
 	m_allowAlliesInside = TRUE;
 	m_allowEnemiesInside = TRUE;
 	m_allowNeutralInside = TRUE;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void OpenContainModuleData::parsePassengerFilter(INI* ini, void* instance, void* store, const void* custom)
{
	auto* data = static_cast<OpenContainModuleData*>(instance);
	SpecialPowerObjectFilter::parse(ini, instance, store, custom);
	data->m_hasPassengerFilter = TRUE;
	data->m_allowInsideKindOf.clear();
	data->m_allowInsideKindOf.flip();
}

void OpenContainModuleData::parseManualPickUpFilter(INI* ini, void* instance, void* store, const void* custom)
{
	auto* data = static_cast<OpenContainModuleData*>(instance);
	SpecialPowerObjectFilter::parse(ini, instance, store, custom);
	data->m_hasManualPickUpFilter = TRUE;
}

void OpenContainModuleData::parseBoneSpecificConditionState(INI* ini, void* instance, void*, const void*)
{
	auto* data = static_cast<OpenContainModuleData*>(instance);
	const Int index = INI::scanInt(ini->getNextToken());
	ModelConditionFlags flags;
	ModelConditionFlags::parseFromINI(ini, nullptr, &flags, nullptr);
	data->m_boneSpecificConditionStates[index] = flags;
}

void OpenContainModuleData::parsePassengerBonePrefix(INI* ini, void* instance, void*, const void*)
{
	auto* data = static_cast<OpenContainModuleData*>(instance);
	PassengerBonePrefix entry;
	entry.bonePrefix.set(ini->getNextSubToken("PassengerBone"));
	if (stricmp(ini->getNextToken(INI::getSepsColon()), "KindOf") != 0)
		throw INIException("PassengerBonePrefix requires KindOf");
	KindOfMaskType::parseFromINI(ini, nullptr, &entry.kindOf, nullptr);
	data->m_passengerBonePrefixes.push_back(entry);
}

const AsciiString* OpenContain::getPassengerBone(ObjectID passenger) const
{
	for (const PassengerBone& attachment : m_passengerBones)
		if (attachment.passenger == passenger)
			return &attachment.bone;
	return nullptr;
}

void OpenContain::assignPassengerBone(const Object* passenger)
{
	if (m_restoringPassengerBones || getPassengerBone(passenger->getID()))
		return;
	const Object* carrier = getObject();
	const auto isInUse = [this](const AsciiString& name) {
		for (const PassengerBone& attachment : m_passengerBones)
			if (stricmp(attachment.bone.str(), name.str()) == 0)
				return TRUE;
		return FALSE;
	};
	for (const auto& entry : getOpenContainModuleData()->m_passengerBonePrefixes)
	{
		if (!passenger->isAnyKindOf(entry.kindOf))
			continue;
		const Int count = carrier->getMultiLogicalBonePosition(entry.bonePrefix.str(), MAX_FIRE_POINTS, nullptr, nullptr, FALSE);
		if (count == 0 && carrier->getSingleLogicalBonePosition(entry.bonePrefix.str(), nullptr, nullptr) &&
			!isInUse(entry.bonePrefix))
		{
			m_passengerBones.push_back({passenger->getID(), entry.bonePrefix});
			return;
		}
		for (Int slot = 1; slot <= count; ++slot)
		{
			AsciiString name;
			name.format("%s%02d", entry.bonePrefix.str(), slot);
			if (!isInUse(name))
			{
				m_passengerBones.push_back({passenger->getID(), name});
				return;
			}
		}
	}
}

/*static*/ void OpenContainModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  UpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "ContainMax",								INI::parseInt, nullptr, offsetof( OpenContainModuleData, m_containMax ) },
		{ "EnterSound",								INI::parseAudioEventRTS,		nullptr, offsetof( OpenContainModuleData, m_enterSound ) },
		{ "ExitSound",								INI::parseAudioEventRTS,		nullptr, offsetof( OpenContainModuleData, m_exitSound ) },
		{ "DamagePercentToUnits",			INI::parsePercentToReal,		nullptr, offsetof( OpenContainModuleData, m_damagePercentageToUnits ) },
		{ "BurnedDeathToUnits",				INI::parseBool,							nullptr, offsetof( OpenContainModuleData, m_isBurnedDeathToUnits ) },
		{ "AllowInsideKindOf",				KindOfMaskType::parseFromINI, nullptr, offsetof( OpenContainModuleData, m_allowInsideKindOf ) },
		{ "ForbidInsideKindOf",				KindOfMaskType::parseFromINI, nullptr, offsetof( OpenContainModuleData, m_forbidInsideKindOf ) },
		{ "PassengersAllowedToFire",	INI::parseBool, nullptr, offsetof( OpenContainModuleData, m_passengersAllowedToFire ) },
		{ "PassengersInTurret",				INI::parseBool, nullptr, offsetof( OpenContainModuleData, m_passengersInTurret ) },
		{ "NumberOfExitPaths",				INI::parseInt, nullptr, offsetof( OpenContainModuleData, m_numberOfExitPaths ) },
		{ "DoorOpenTime",							INI::parseDurationUnsignedInt, nullptr, offsetof( OpenContainModuleData, m_doorOpenTime ) },
 		{ "WeaponBonusPassedToPassengers", INI::parseBool,	nullptr, offsetof( OpenContainModuleData, m_weaponBonusPassedToPassengers ) },
 		{ "AllowAlliesInside",				INI::parseBool,	nullptr, offsetof( OpenContainModuleData, m_allowAlliesInside ) },
 		{ "AllowEnemiesInside",				INI::parseBool,	nullptr, offsetof( OpenContainModuleData, m_allowEnemiesInside ) },
 		{ "AllowNeutralInside",				INI::parseBool,	nullptr, offsetof( OpenContainModuleData, m_allowNeutralInside ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
	p.add(DieMuxData::getFieldParse(), offsetof( OpenContainModuleData, m_dieMuxData ));
	if (ModuleFactory::registersRotwkModules())
	{
		static const FieldParse retailFields[] =
		{
			{ "EjectPassengersOnDeath", INI::parseBool, nullptr, offsetof(OpenContainModuleData, m_ejectPassengersOnDeath) },
			{ "Enabled", INI::parseBool, nullptr, offsetof(OpenContainModuleData, m_enabled) },
			{ "KillPassengersOnDeath", INI::parseBool, nullptr, offsetof(OpenContainModuleData, m_killPassengersOnDeath) },
			{ "AllowOwnPlayerInsideOverride", INI::parseBool, nullptr, offsetof(OpenContainModuleData, m_allowOwnPlayerInsideOverride) },
			{ "ShowPips", INI::parseBool, nullptr, offsetof(OpenContainModuleData, m_showPips) },
			{ "PassengerFilter", parsePassengerFilter, nullptr, offsetof(OpenContainModuleData, m_passengerFilter) },
			{ "ManualPickUpFilter", parseManualPickUpFilter, nullptr, offsetof(OpenContainModuleData, m_manualPickUpFilter) },
			{ "ObjectStatusOfContained", ObjectStatusMaskType::parseFromINI, nullptr, offsetof(OpenContainModuleData, m_objectStatusOfContained) },
			{ "PassengerBonePrefix", parsePassengerBonePrefix, nullptr, 0 },
			{ "BoneSpecificConditionState", parseBoneSpecificConditionState, nullptr, 0 },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add(retailFields);
	}

}

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
OpenContain::OpenContain( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{

	// initialize our lists
	m_containList.clear();
	m_objectEnterExitInfo.clear();
	m_playerEnteredMask = 0;
	m_lastUnloadSoundFrame = 0;
	m_lastLoadSoundFrame = 0;
	m_containListSize = 0;
	m_stealthUnitsContained = 0;
	m_heroUnitsContained = 0;
	m_doorCloseCountdown = 0;

	m_rallyPoint.zero();
	m_rallyPointExists = FALSE;
	m_conditionState.clear();
	m_firePointStart = -1;
	m_firePointNext = 0;
	m_firePointSize = 0;
	m_noFirePointsInArt = false;
	m_whichExitPath = 1;
	m_loadSoundsEnabled = TRUE;

  m_passengerAllowedToFire = getOpenContainModuleData()->m_passengersAllowedToFire;
  // overridable by setPass...()  in the parent interface (for use by upgrade module)

	for( Int i = 0; i < MAX_FIRE_POINTS; i++ )
	{
		m_firePoints[ i ].Make_Identity();
	}

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Int OpenContain::getContainMax() const
{
	const OpenContainModuleData *modData = getOpenContainModuleData();

	return modData->m_containMax;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
OpenContain::~OpenContain()
{

	// sanity, the system should be cleaning these up itself if all is going well
	DEBUG_ASSERTCRASH( m_containList.empty(),
										 ("OpenContain %s: destroying a container that still has items in it!",
										  getObject()->getTemplate()->getName().str() ) );

	// sanity
	DEBUG_ASSERTCRASH( m_xferContainIDList.empty(),
										 ("OpenContain %s: m_xferContainIDList is not empty but should be",
											getObject()->getTemplate()->getName().str() ) );

#if RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @bugfix Caball009 18/08/2026 Due to a potential use-after-free bug that cannot be fixed
	// with retail compatibility, it's desirable to be able to check if the contain list is empty after its destruction.
	// Clear the list explicitly to reset the list size.
	m_containList.clear();
#endif
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
// our object changed position... react as appropriate.
void OpenContain::containReactToTransformChange()
{
	// Our transform changed, which means our bones moved, and we keep people positioned on bones.
	redeployOccupants();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UpdateSleepTime OpenContain::update()
{
	m_playerEnteredMask = 0;

	// we need to monitor changes in the art and position
	monitorConditionChanges();

	if( m_doorCloseCountdown )
	{
		/// @todo srj -- for now, OpenContain assumes at most one door
		--m_doorCloseCountdown;
		if( m_doorCloseCountdown == 0 )
			getObject()->clearAndSetModelConditionState( MODELCONDITION_DOOR_1_OPENING, MODELCONDITION_DOOR_1_CLOSING );
	}

	if (!m_objectEnterExitInfo.empty())
		pruneDeadWanters();

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void OpenContain::addOrRemoveObjFromWorld(Object* obj, Bool add)
{

	//
	// it's expensive to add and remove structures from the pathfinder, but we really shouldn't
	// be doing it anyway as it doesn't make much sense to contain a structure, but we'll
	// check for it here and print a warning
	//
	if( obj->isKindOf( KINDOF_STRUCTURE ) )
		DEBUG_LOG(( "WARNING: Containing/Removing structures like '%s' is potentially a very expensive and slow operation",
								obj->getTemplate()->getName().str() ));


	if (add)
	{
		ThePartitionManager->registerObject( obj );

		if( obj->getDrawable() )
		{
			obj->getDrawable()->setDrawableHidden( false );
		}

		// add object to pathfind map
		TheAI->pathfinder()->addObjectToPathfindMap( obj );

	}
	else
	{
		DEBUG_ASSERTCRASH(!getObject()->isEffectivelyDead() && !getObject()->isDestroyed(),
			("object shouldn't become an occupant of a dead or destroyed container object"));

		// remove object from its group (if any)
		obj->leaveGroup();

		// remove rider from partition manager
		ThePartitionManager->unRegisterObject( obj );

		// hide the drawable associated with rider
		if( obj->getDrawable() )
			obj->getDrawable()->setDrawableHidden( true );

		// remove object from pathfind map
		TheAI->pathfinder()->removeObjectFromPathfindMap( obj );

	}

	// if we're a non-enclosing container (eg, parachute), and we're inside an
	// enclosing container (eg, b52), we need to be able to show/hide the contained riders...
	if( obj->getContain() )
	{
		const ContainedItemsList* items = obj->getContain()->getContainedItemsList();
		if (items)
		{
			for(ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
			{
				if( !obj->getContain()->isEnclosingContainerFor(*it) )
					addOrRemoveObjFromWorld(*it, add);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Add 'rider' to the m_containList of objects in this module.
	* This will trigger an onContaining event for the object that this module
	* is a part of and an onContainedBy event for the object being contained */
//-------------------------------------------------------------------------------------------------
void OpenContain::addToContain( Object *rider )
{
	addToContain(rider, TRUE);
}

void OpenContain::addToContain(Object* rider, [[maybe_unused]] Bool validateAdmission)
{
	if( getObject()->checkAndDetonateBoobyTrap(rider) )
	{
		// Whoops, I was mined.  Cancel if I (or they) am now dead.
		if( getObject()->isEffectivelyDead() || rider->isEffectivelyDead() )
		{
			return;
		}
	}

	// sanity
	if( rider == nullptr )
		return;

#if !RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @bugfix Caball009 25/05/2026 Ensure the occupant is only added to a non-destroyed
	// container to avoid an invalid state and use-after-free bugs when accessing the contained by pointer.
	if (getObject()->isDestroyed())
	{
		DEBUG_CRASH(("'%s' is about to be added to '%s', which is destroyed",
			rider->getTemplate()->getName().str(), getObject()->getTemplate()->getName().str()));
		return;
	}
#endif

	// TheSuperHackers @bugfix Stubbjax 06/02/2026 Ensure the rider is not destroyed to prevent a
	// likely crash if it enters the container on the same frame. If this occurs with an unpatched
	// client present in a match, the game has a small chance to mismatch.
	if (rider->isDestroyed())
	{
		DEBUG_CRASH(("'%s', which is destroyed, is about to be added to '%s'",
			rider->getTemplate()->getName().str(), getObject()->getTemplate()->getName().str()));
		return;
	}

	Drawable *riderDraw = rider->getDrawable();
	Bool wasSelected = FALSE;
	if( riderDraw && riderDraw->isSelected() )
	{
		wasSelected = TRUE;
	}

	if (RetailFileLayers::enabled() && validateAdmission && !isHordeContain() &&
		getOpenContainModuleData()->m_hasPassengerFilter && !isValidContainerFor(rider, TRUE))
		return;

#if defined(RTS_DEBUG)
	if( validateAdmission && !isValidContainerFor( rider, false ) )
	{
		Object *reportObject = rider;
		if( rider->getContain() )
		{
			//Report the first thing inside it!
			const ContainedItemsList *items = rider->getContain()->getContainedItemsList();
			if( items )
			{
				reportObject = *items->begin();
			}
		}
		DEBUG_CRASH( ("OpenContain::addToContain() - Object %s not valid for container %s!", reportObject?reportObject->getTemplate()->getName().str():"null", getObject()->getTemplate()->getName().str() ) );
	}
#endif

	// this object cannot be contained by this module if it is already contained in something
	if( rider->getContainedBy() != nullptr )
	{

		DEBUG_LOG(( "'%s' is trying to contain '%s', but '%s' is already contained by '%s'",
								getObject()->getTemplate()->getName().str(),
								rider->getTemplate()->getName().str(),
								rider->getTemplate()->getName().str(),
								rider->getContainedBy()->getTemplate()->getName().str() ));
		return;

	}

	// Which list to physically add to needs to be overridable
	addToContainList(rider);

	m_playerEnteredMask = rider->getControllingPlayer()->getPlayerMask();

	onPassengerBoarding(rider);
	if (isEnclosingContainerFor( rider ))
	{
		addOrRemoveObjFromWorld(rider, false);
	}

#if RETAIL_COMPATIBLE_CRC
	// ensure our occupants are positioned correctly.
	// TheSuperHackers @info Moving this call elsewhere will cause retail mismatch.
	redeployOccupants();
#endif

	// trigger an onContaining event for the object that just "ate" something
	if( getObject()->getContain() )
	{
		getObject()->getContain()->onContaining( rider, wasSelected );
	}

	// ensure our occupants are positioned correctly.
	// TheSuperHackers @fix Skyaero 10/07/2025 Now (re)deploys the occupants after the garrison points
	// had a chance to initialize with prior call to onContaining(). No user facing bug was observed.
#if !RETAIL_COMPATIBLE_CRC
	redeployOccupants();
#endif

	// trigger an onContainedBy event for the object that just got "eaten" by us
	rider->onContainedBy( getObject() );

	doLoadSound();

}

//-------------------------------------------------------------------------------------------------
Bool OpenContain::isContained( const Object *obj ) const
{
	return obj->getContainedBy() == getObject();
}

//-------------------------------------------------------------------------------------------------
void OpenContain::addToContainList( Object *rider )
{
	m_containList.push_back(rider);
	m_containListSize++;
	if (RetailFileLayers::enabled() && !isHordeContain())
		assignPassengerBone(rider);
	if( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
	{
		m_stealthUnitsContained++;
	}
	if( rider->isKindOf( KINDOF_HERO ) )
	{
		m_heroUnitsContained++;
	}
}

//-------------------------------------------------------------------------------------------------
/** Remove 'rider' from the m_containList of objects in this module.
	* This will trigger an onRemoving event for the object that this module
	* is a part of and an onRemovedFrom event for the object being removed */
//-------------------------------------------------------------------------------------------------
void OpenContain::removeFromContain( Object *rider, Bool exposeStealthUnits )
{

	// sanity
	if( rider == nullptr )
		return;

	//
	// we can only remove this object from the contains list of this module if
	// it is actually contained by this module
	//
	Object *containedBy = rider->getContainedBy();
	if( containedBy != getObject() )
	{

		DEBUG_LOG(( "'%s' is trying to un-contain '%s', but '%s' is really contained by '%s'",
								getObject()->getTemplate()->getName().str(),
								rider->getTemplate()->getName().str(),
								rider->getTemplate()->getName().str(),
								containedBy ? containedBy->getTemplate()->getName().str() : "Nothing" ));
		return;

	}

#if RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @bugfix Caball009 18/08/2026 Due to a potential use-after-free bug that cannot be fixed
	// with retail compatibility, the 'contained by' pointer of this object may point to an already destroyed object.
	// Check the list size before executing the find operation below, otherwise the game crashes if the list
	// was already destructed.
	if (m_containList.empty())
		return;
#endif

	ContainedItemsList::iterator it = std::find(m_containList.begin(), m_containList.end(), rider);
	if (it != m_containList.end())
	{
		// note that this invalidates the iterator!
		removeFromContainViaIterator( it, exposeStealthUnits );
	}

}

//-------------------------------------------------------------------------------------------------
/** Remove all contained objects from the contained list */
//-------------------------------------------------------------------------------------------------
void OpenContain::removeAllContained( Bool exposeStealthUnits )
{
	ContainedItemsList::iterator it;

 	while ((it = m_containList.begin()) != m_containList.end())
	{

 		// note that this invalidates the iterator!
 		removeFromContainViaIterator( it, exposeStealthUnits );

	}

}

//-------------------------------------------------------------------------------------------------
/** Kill all contained objects in the contained list */
//-------------------------------------------------------------------------------------------------
void OpenContain::killAllContained()
{
	// TheSuperHackers @bugfix Caball009 11/03/2026 The contain list must be updated while iterating over it,
	// because e.g. garrisoned infantry relies on that behavior for the team ownership of civilian buildings.

	ContainedItemsList::iterator it = m_containList.begin();
	while ( it != m_containList.end() )
	{
		Object *rider = *it;

		DEBUG_ASSERTCRASH( rider, ("Contain list must not contain null element"));
		if ( rider )
		{
			m_containList.erase(it);
			--m_containListSize;

			onRemoving( rider );
			rider->onRemovedFrom( getObject() );
			rider->kill();

			// After kill, the iterator may or may not be invalidated and the list may or may not be empty.
			// Set the iterator to the beginning of the list.
			it = m_containList.begin();
		}
		else
		{
			++it;
		}
	}

	DEBUG_ASSERTCRASH(m_containList.empty(), ("killAllContained should have emptied the contain list"));

	m_containList.clear();
	m_containListSize = 0;
}

//--------------------------------------------------------------------------------------------------------
/** Force all contained objects in the contained list to exit, and kick them in the pants on the way out*/
//--------------------------------------------------------------------------------------------------------
void OpenContain::harmAndForceExitAllContained( DamageInfo *info )
{
	ContainedItemsList::iterator it = m_containList.begin();

 	while ( it != m_containList.end() )
	{
		Object *rider = *it;

		DEBUG_ASSERTCRASH( rider, ("Contain list must not contain null element"));
		if ( rider )
		{
		  removeFromContain( rider, true );
		  rider->attemptDamage( info );
		}

		//Kris: Patch 1.03 -- Crash fix when neutral bunker on Alpine Assault is occupied with 10 demo general
		//infantry units with the suicide upgrade and US stealth fighters with bunker busters kill the guys inside.
		//Causes recursive damage where a bunker buster destroys an infantry, the infantry explodes and blows up
		//another missile which kills everyone inside while the first missile is killing everyone. And the game blows up.
		//Fix is to reset the list.
		it = m_containList.begin();

	}


  DEBUG_ASSERTCRASH( m_containListSize == 0, ("harmAndForceExitAllContained just made a booboo, list size != zero.") );

}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void OpenContain::doLoadSound()
{
	//
	// play a sound for loading someone into a building
	//
	if( m_loadSoundsEnabled )
	{
		UnsignedInt now = TheGameLogic->getFrame();
		if( now != m_lastLoadSoundFrame )
		{
			if (getOpenContainModuleData())
			{
				AudioEventRTS enterSound(getOpenContainModuleData()->m_enterSound);
				enterSound.setObjectID(getObject()->getID());
				TheGameLogic->playSound(enterSound);
			}
			// save this frame as the last time we did this sound
			m_lastLoadSoundFrame = now;
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void OpenContain::doUnloadSound()
{
	//
	// play a sound for unloading someone from a building ... but don't play more
	// than one per frame (we can do meta unload all commands)
	//
	UnsignedInt now = TheGameLogic->getFrame();
	if( now != m_lastUnloadSoundFrame )
	{
		if (getOpenContainModuleData())
		{
			AudioEventRTS exitSound(getOpenContainModuleData()->m_exitSound);
			exitSound.setObjectID(getObject()->getID());

			TheGameLogic->playSound(exitSound);
		}
		// save this frame as the last time we did this sound
		m_lastUnloadSoundFrame = now;
	}
}

//-------------------------------------------------------------------------------------------------
/** Iterate the contained list and call the callback on each of the objects */
//-------------------------------------------------------------------------------------------------
void OpenContain::iterateContained( ContainIterateFunc func, void *userData, Bool reverse )
{
	if (reverse)
	{
		// note that this has to be smart enough to handle items in the list being deleted
		// via the callback function.
		for(ContainedItemsList::reverse_iterator it = m_containList.rbegin(); it != m_containList.rend(); )
		{
			// save the rider...
			Object* rider = *it;

			// incr the iterator BEFORE calling the func (if the func removes the rider,
			// the iterator becomes invalid)
			++it;

			// call it
			(*func)( rider, userData );
		}
	}
	else
	{
		// note that this has to be smart enough to handle items in the list being deleted
		// via the callback function.
		for(ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); )
		{
			// save the rider...
			Object* rider = *it;

			// incr the iterator BEFORE calling the func (if the func removes the rider,
			// the iterator becomes invalid)
			++it;

			// call it
			(*func)( rider, userData );
		}
  }
}

//-------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Object* OpenContain::getClosestRider( const Coord3D *pos )
{
	Object *closest = nullptr;
	Real closestDistance;

	for(ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it)
	{
    Object *rider = *it;

    if (rider)
    {
      Real distance = ThePartitionManager->getDistanceSquared( rider, pos, FROM_CENTER_2D );
	    if( !closest || closestDistance > distance )
	    {
		    closest = rider;
		    closestDistance = distance;
	    }
    }

  }

   return closest; //Could be null!
}





//-------------------------------------------------------------------------------------------------
struct DropData
{
	Real minRadius;
	Real maxRadius;
	Object *container;
};

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
/** Remove an object from the containment of this module given the item
	* to remove and trigger the proper callback events */
//-------------------------------------------------------------------------------------------------
void OpenContain::removeFromContainViaIterator( ContainedItemsList::iterator it, Bool exposeStealthUnits )
{

/*
	#ifdef RTS_DEBUG
		TheInGameUI->message( L"'%S(%d)' no longer contains '%S(%d)'",
													getObject()->getTemplate()->getName().str(),
													getObject()->getID(),
													itemToRemove->m_object->getTemplate()->getName().str(),
													itemToRemove->m_object->getID() );
	#endif
*/
	Object *rider = *it;

	// remove item from list
	m_containList.erase(it);
	m_containListSize--;
	if( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
	{
		DEBUG_ASSERTCRASH( m_stealthUnitsContained > 0, ("OpenContain::removeFromContainViaIterator - Removing stealth unit but stealth count is %d", m_stealthUnitsContained) );
		m_stealthUnitsContained--;
		if( exposeStealthUnits )
		{
			StealthUpdate* stealth = rider->getStealth();
			if( stealth )
			{
				stealth->markAsDetected();
			}
		}
	}
	if( rider->isKindOf( KINDOF_HERO ) )
	{
		DEBUG_ASSERTCRASH( m_heroUnitsContained > 0, ("OpenContain::removeFromContainViaIterator - Removing hero but hero count is %d", m_heroUnitsContained) );
		m_heroUnitsContained--;
	}


	if (isEnclosingContainerFor( rider ))
	{
		addOrRemoveObjFromWorld(rider, true);
  	rider->setPosition( getObject()->getPosition() );
        // if we are not enclosed, then just walk away from where we "are."

	}

	/// place the object in the world at position of the container m_object
	rider->setLayer( getObject()->getLayer() );

	doUnloadSound();

	// trigger an onRemoving event for 'm_object' no longer containing 'itemToRemove->m_object'
	DEBUG_ASSERTCRASH(getObject()->getContain() == this, ("hmm, wrong container"));
	if( getObject()->getContain() )
	{
		getObject()->getContain()->onRemoving( rider );
	}

	// trigger an onRemovedFrom event for 'remove'
	DEBUG_ASSERTCRASH(getObject()->getContain() == this, ("hmm, wrong container 2"));
	rider->onRemovedFrom( getObject() );

}

//-------------------------------------------------------------------------------------------------
void OpenContain::scatterToNearbyPosition(Object* rider)
{
	Object *theContainer = getObject();

	//
	// for now we will just set the position of the object that is being removed from us
	// at a random angle away from our center out some distance
	//

	//
	// pick an angle that is in the view of the current camera position so that
	// the thing will come out "toward" the player and they can see it
	// NOPE, can't do that ... all players screen angles will be different, unless
	// we maintain the angle of each players screen in the player structure or something
	//
	Real angle = GameLogicRandomValueReal( 0.0f, 2.0f * PI );
//	angle = TheTacticalView->getAngle();
//	angle -= GameLogicRandomValueReal( PI / 3.0f, 2.0f * (PI / 3.0F) );

	Real minRadius = theContainer->getGeometryInfo().getBoundingCircleRadius();
	Real maxRadius = minRadius + minRadius / 2.0f;
	const Coord3D *containerPos = theContainer->getPosition();
	Real dist = GameLogicRandomValueReal( minRadius, maxRadius );

	Coord3D pos;
	pos.x = dist * Cos( angle ) + containerPos->x;
	pos.y = dist * Sin( angle ) + containerPos->y;
	pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, theContainer->getLayer() );

	// set orientation
	rider->setOrientation( angle );

	AIUpdateInterface *ai = rider->getAI();
	if( ai )
	{
		// set position of the object at center of building and move them toward pos
		rider->setPosition( theContainer->getPosition() );
		ai->ignoreObstacle(theContainer);
#if !RETAIL_COMPATIBLE_CRC
		ai->friend_setGoalObject(nullptr);
#endif
		ai->aiMoveToPosition( &pos, CMD_FROM_AI );

	}
	else
	{

		// no ai, just set position at the target pos
		rider->setPosition( &pos );

	}
}

//-------------------------------------------------------------------------------------------------
static ModelConditionFlags passengerVariationMask()
{
	ModelConditionFlags mask;
	mask.set(MODELCONDITION_PASSENGER_VARIATION_1);
	mask.set(MODELCONDITION_PASSENGER_VARIATION_2);
	mask.set(MODELCONDITION_PASSENGER_VARIATION_3);
	mask.set(MODELCONDITION_PASSENGER_VARIATION_4);
	mask.set(MODELCONDITION_PASSENGER_VARIATION_5);
	return mask;
}

Bool OpenContain::allowsManualPickUp(const Object* obj) const
{
	if (!obj)
		return FALSE;
	const OpenContainModuleData* data = getOpenContainModuleData();
	if (!data->m_hasManualPickUpFilter)
		return TRUE;
	return data->m_manualPickUpFilter.matchesObject(getObject(), obj);
}

Bool OpenContain::getContainerPipsToShow(Int& numTotal, Int& numFull)
{
	if (!getOpenContainModuleData()->m_showPips)
	{
		numTotal = 0;
		numFull = 0;
		return FALSE;
	}
	return ContainModuleInterface::getContainerPipsToShow(numTotal, numFull);
}

Int OpenContain::getPassengerSeatNumber(const AsciiString& bone) const
{
	for (const auto& entry : getOpenContainModuleData()->m_passengerBonePrefixes)
	{
		if (stricmp(entry.bonePrefix.str(), bone.str()) == 0)
			return 1;
		if (strnicmp(entry.bonePrefix.str(), bone.str(), entry.bonePrefix.getLength()) == 0)
			return atoi(bone.str() + entry.bonePrefix.getLength());
	}
	return 1;
}

void OpenContain::applyBoneSpecificConditionState(Object* rider, Int slot) const
{
	if (isHordeContain())
		return;
	const auto& states = getOpenContainModuleData()->m_boneSpecificConditionStates;
	if (states.empty())
		return;
	const auto it = states.find(slot);
	rider->clearAndSetModelConditionFlags(passengerVariationMask(), it != states.end() ? it->second : ModelConditionFlags());
}

void OpenContain::onContaining( Object *rider, Bool wasSelected )
{
	if( m_loadSoundsEnabled )
	{
		AudioEventRTS enterSound = *getObject()->getTemplate()->getSoundEnter();
		enterSound.setObjectID(getObject()->getID());
		TheGameLogic->playSound(enterSound);
	}
	if (RetailFileLayers::enabled() && rider && !isHordeContain())
	{
		const ObjectStatusMaskType& status = getOpenContainModuleData()->m_objectStatusOfContained;
		if (status.any())
		{
			rider->setStatus(status);
			if (const HordeContain* horde = HordeContain::get(rider))
			{
				for (Object* member : *horde->getContainedItemsList())
					member->setStatus(status);
			}
		}
	}
}

void OpenContain::onRemoving( Object *rider)
{
	if (RetailFileLayers::enabled() && rider && !isHordeContain())
	{
		std::erase_if(m_passengerBones, [rider](const PassengerBone& attachment) {
			return attachment.passenger == rider->getID();
		});
		if (!getOpenContainModuleData()->m_boneSpecificConditionStates.empty())
			rider->clearModelConditionFlags(passengerVariationMask());
		const ObjectStatusMaskType& status = getOpenContainModuleData()->m_objectStatusOfContained;
		if (status.any())
		{
			rider->clearStatus(status);
			if (const HordeContain* horde = HordeContain::get(rider))
			{
				ObjectStatusMaskType memberClear = status;
				memberClear.clear(horde->getActiveFormation()->m_objectStatusOfContained);
				memberClear.set(OBJECT_STATUS_UNSELECTABLE, FALSE);
				if (memberClear.any())
				{
					for (Object* member : *horde->getContainedItemsList())
						member->clearStatus(memberClear);
				}
			}
		}
	}
	AudioEventRTS exitSound = *getObject()->getTemplate()->getSoundExit();
	exitSound.setObjectID(getObject()->getID());
	TheGameLogic->playSound(exitSound);

	if (rider) {
		AudioEventRTS fallingSound = *rider->getTemplate()->getSoundFalling();
		fallingSound.setObjectID(rider->getID());
		TheGameLogic->playSound(fallingSound);
	}
}

//-------------------------------------------------------------------------------------------------
Real OpenContain::getContainedItemsMass() const
{
	/// @todo srj -- may want to cache this information.
	Real mass = 0;
	for(ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it)
	{
		PhysicsBehavior* phys = (*it)->getPhysics();
		if (phys)
			mass += phys->getMass();
	}
	return mass;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void OpenContain::onCollide( Object *other, const Coord3D *loc, const Coord3D *normal )
{
	// colliding with nothing? we don't care.
	if( other == nullptr )
		return;

	// ok, step two: only contain stuff that wants us to contain it.
	// (it would suck to have accidental collisions contain things...)

	// must be an AI object....
	AIUpdateInterface *ai = other->getAI();
	if (ai == nullptr)
		return;

	// ...and must be trying to enter our object.
	// (huh huh, he said "enter")
	if (ai->getEnterTarget() != getObject())
		return;

	// last-minute change: don't allow units from multiple (different) players to occupy the same
	// unit. so eject everyone else if they aren't controlled by the same player. (srj)
	for( ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); )
	{
		// save the rider...
		Object* rider = *it;

		// incr the iterator BEFORE calling the func (if the func removes the rider,
		// the iterator becomes invalid)
		++it;

		// call it
		if( rider->getControllingPlayer() != other->getControllingPlayer() )
		{
			if( rider->getAI() )
			{
				if( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
				{
					// aiExit is needed to walk away from the building well, but it doesn't take the Unstealth flag
          StealthUpdate* stealth = rider->getStealth();
         	if( stealth )
					{
						stealth->markAsDetected();
					}
				}
				rider->getAI()->aiExit( getObject(), CMD_FROM_AI );
			}
			else
				removeFromContain( rider, TRUE );
		}
	}


	// finally, we must have space to contain it.
	if( !isValidContainerFor( other, TRUE ) )
		return;

	addToContain(other);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void OpenContain::onDelete()	///< Last possible moment cleanup
{
	// This uses my literal list, and not the gettor, because we don't want to get redirected some place fancy.
	for(ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); )
	{
		Object* rider = *it;
		++it;
		TheGameLogic->destroyObject( rider );
	}
}

//-------------------------------------------------------------------------------------------------
/** The die callback. */
//-------------------------------------------------------------------------------------------------
void OpenContain::onDie( const DamageInfo * damageInfo )
{
	const OpenContainModuleData* data = getOpenContainModuleData();
	if (!data->m_dieMuxData.isDieApplicable(getObject(), damageInfo))
		return;

	if (!data->m_ejectPassengersOnDeath)
	{
		const ContainedItemsList passengers = m_containList;
		for (Object* passenger : passengers)
			TheGameLogic->destroyObject(passenger);
		return;
	}

	if (RetailFileLayers::enabled() && data->m_killPassengersOnDeath && getDamagePercentageToUnits() > 0)
	{
		const ContainedItemsList passengers = m_containList;
		for (Object* passenger : passengers)
		{
			removeFromContain(passenger);
			if (PhysicsBehavior* physics = passenger->getPhysics())
			{
				const Coord3D& heading = *passenger->getUnitDirectionVector2D();
				const Real speed = static_cast<Real>(GameLogicRandomValue(2, 5));
				physics->launchFromContainment({heading.x * speed, heading.y * speed, speed});
			}
			if (const HordeContain* horde = HordeContain::get(passenger))
			{
				const ContainedItemsList members = *horde->getContainedItemsList();
				for (Object* member : members)
				{
					if (member && !member->isEffectivelyDead())
						member->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
				}
				if (!passenger->isEffectivelyDead())
					passenger->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
			}
			else if (!passenger->isEffectivelyDead())
			{
				passenger->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
			}
		}
		return;
	}

#if !RETAIL_COMPATIBLE_CRC
	killRidersWhoAreNotFreeToExit();
#endif

	if( getDamagePercentageToUnits() > 0 )
	{
		processDamageToContained(getDamagePercentageToUnits());
	}

#if RETAIL_COMPATIBLE_CRC
	killRidersWhoAreNotFreeToExit();
#endif

	removeAllContained();
}

Bool OpenContain::isValidContainerFor(const Object* obj, Bool checkCapacity) const
{
	if (!obj)
		return FALSE;
	if (!RetailFileLayers::enabled())
		return allowsPassenger(*obj->getTemplate(), obj->getRelationship(getObject()));

	const OpenContainModuleData* data = getOpenContainModuleData();
	if (!obj->isAnyKindOf(data->m_allowInsideKindOf) || obj->isAnyKindOf(data->m_forbidInsideKindOf))
		return FALSE;

	const Bool ownOverride = data->m_allowOwnPlayerInsideOverride &&
		obj->getControllingPlayer() == getObject()->getControllingPlayer();
	if (!ownOverride)
	{
		switch (obj->getRelationship(getObject()))
		{
			case ALLIES:
				if (!data->m_allowAlliesInside)
					return FALSE;
				break;
			case ENEMIES:
				if (!data->m_allowEnemiesInside)
					return FALSE;
				break;
			case NEUTRAL:
				if (!data->m_allowNeutralInside)
					return FALSE;
				break;
			default:
				return FALSE;
		}
	}

	if (data->m_hasPassengerFilter && !data->m_passengerFilter.matchesObject(getObject(), obj))
		return FALSE;

	return TRUE;
}

Bool OpenContain::allowsPassenger(const ThingTemplate& passenger, Relationship relationship, Bool ownPlayer) const
{
	const auto* data = getOpenContainModuleData();
	if (!passenger.isAnyKindOf(data->m_allowInsideKindOf) || passenger.isAnyKindOf(data->m_forbidInsideKindOf))
		return FALSE;

	switch (relationship)
	{
		case ALLIES: return data->m_allowAlliesInside || (ownPlayer && data->m_allowOwnPlayerInsideOverride);
		case ENEMIES: return data->m_allowEnemiesInside;
		case NEUTRAL: return data->m_allowNeutralInside;
		default:
			DEBUG_CRASH(("isValidContainerFor: Undefined relationship (%d) between '%s' and '%s'",
				(int)relationship, getObject()->getTemplate()->getName().str(), passenger.getName().str()));
			return FALSE;
	}
}

// ------------------------------------------------------------------------------------------------
/**
	This new call is going to replace all game callings of removeFromContain.
	Consider rFC a 'system' call, while this is a 'game' call.  rFC will pull
	from the contained list and just plop the guy in the world, this function
	will then override that location with cool game stuff.

	Exit and Evacuate can fail, removeAllContain and removeFromContain cannot.
*/
void OpenContain::exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor )
{
	DEBUG_ASSERTCRASH(exitDoor == DOOR_1, ("multiple exit doors not supported here"));

	removeFromContain( exitObj );

	Object *me = getObject();

	m_doorCloseCountdown = getOpenContainModuleData()->m_doorOpenTime;
	if (m_doorCloseCountdown)
	{
		// srj sez: only diddle the doors if this countdown is nonzero.
		// this allows us to prevent this module from messing with the doors
		// at all, which is required for DeliverPayloadAIUpdate.
		/// @todo srj -- for now, OpenContain assumes at most one door
		me->clearAndSetModelConditionState( MODELCONDITION_DOOR_1_CLOSING, MODELCONDITION_DOOR_1_OPENING );
	}

	Int numberExits = getOpenContainModuleData()->m_numberOfExitPaths;
	if( numberExits > 0 )
	{
		// We have ExitStart/End specified in art to use when we kick people out.  If >1, then
		// we have many and we need to decide which one to use.
		AsciiString startBone("ExitStart");
		AsciiString endBone("ExitEnd");
		Coord3D startPosition;
		Coord3D endPosition;
		if( numberExits > 1 )
		{
			char suffix[8];
			itoa(m_whichExitPath, suffix, 10);
			if( m_whichExitPath < 10 )
			{
				startBone.concat('0');
				endBone.concat('0');
			}

			m_whichExitPath = (m_whichExitPath % numberExits) + 1;// To cycle from 1 to n

			startBone.concat(suffix);
			endBone.concat(suffix);
		}
		me->getSingleLogicalBonePosition( startBone.str(), &startPosition, nullptr );
		me->getSingleLogicalBonePosition( endBone.str(), &endPosition, nullptr );

		//startPosition.x = startPosition.y = 0;
		Real exitAngle = me->getOrientation();
		PhysicsBehavior *physics = exitObj->getPhysics();
		// Can fall problem - When units exit from planes, they are airborne for a while as they drop.
		// Airborne units dont' do pathfinding, and this is fine.
		// However, amphibious transports unload 3 feet off the ground.  This is enough to trigger the
		// airborne flag, and they don't pathfind.  So they all unload at the same exact point, and life
		// is ugly.  So temporarily, we turn off the allowToFall flag, so they aren't considered airborne,
		// and their final destination (adjustToPossibleDestination) considers them as pathfinding, so they
		// don't stack up.  Then we turn the flag back, so if they are parachuting, they can fly down
		//  on their parachute.  jba.
		Bool canFall = false;
		if (physics)
		{
			canFall = physics->getAllowToFall();
		}
		exitObj->setPosition( &startPosition );
		exitObj->setOrientation( exitAngle );

		// Per JohnA: We need to set our layer to match our transports layer, or we'll try to pick a spot
		// on the ground.
		exitObj->setLayer( me->getLayer() );
		///< @todo This really should be automatically wrapped up in an activation sequence	for objects in general
		// tell the AI about it
		AIUpdateInterface *ai = exitObj->getAI();
		AIUpdateInterface *myAi = me->getAI();
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		if (ai)
		{
			if (myAi && myAi->isIdle() && me->isKindOf(KINDOF_VEHICLE)) {
				TheAI->pathfinder()->removeUnitFromPathfindMap(me);
				TheAI->pathfinder()->updatePos(me, me->getPosition());
				TheAI->pathfinder()->updateGoal(me, me->getPosition(), TheTerrainLogic->getLayerForDestination(me->getPosition()));
			}
			ai->ignoreObstacle(nullptr);
			// The units often come out at the same position, and need to ignore collisions briefly
			// as they move out.  jba.
			ai->setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND);
			TheAI->pathfinder()->adjustToPossibleDestination(exitObj, ai->getLocomotorSet(), &endPosition);
		}
		std::vector<Coord3D> exitPath;
		exitPath.push_back(endPosition);
		exitPath.push_back(endPosition); // Do it twice, in case units stack up due to brief flying.  jba.
		if (const Coord3D *rallyPoint = getRallyPoint()) {
			exitPath.push_back(*rallyPoint);
		}

		if( ai )
		{
			if (physics)
			{
				physics->setAllowToFall(false);
			}

			ai->aiFollowPath( &exitPath, me, CMD_FROM_AI );

			TheAI->pathfinder()->updateGoal(exitObj, &endPosition, TheTerrainLogic->getLayerForDestination(&endPosition));
		}
		if (physics)
		{
			physics->setAllowToFall(canFall);
		}
	}
	else if (!RetailFileLayers::enabled() || !exitShipPassengerToShore(exitObj, FALSE))
	{
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
	}
}

Bool OpenContain::exitShipPassengerToShore(Object* exitObj, Bool quickExit)
{
	Object* me = getObject();
	if (!RetailFileLayers::enabled() || !me || !exitObj || !me->isKindOf(KINDOF_SHIP) || !TheTerrainLogic ||
		!TheTerrainLogic->isUnderwater(me->getPosition()->x, me->getPosition()->y))
	{
		return FALSE;
	}

	Coord3D landPos;
	if (!findShipLandingPoint(exitObj, &landPos))
		return FALSE;

	const Coord3D shipPos = *me->getPosition();
	const Real dx = landPos.x - shipPos.x;
	const Real dy = landPos.y - shipPos.y;
	const Real angle = (dx != 0.0f || dy != 0.0f) ? WWMath::Atan2(dy, dx) : me->getOrientation();
	exitObj->setPosition(&landPos);
	exitObj->setOrientation(angle);
	exitObj->setLayer(LAYER_GROUND);

	AIUpdateInterface* ai = exitObj->getAI();
	const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
	Coord3D exitDest = landPos;
	const Real distSq = dx * dx + dy * dy;
	const Real dist = distSq > 0.0f ? WWMath::SqrtfOrigin(distSq) : 0.0f;
	if (dist > 0.001f)
	{
		const Real ux = dx / dist;
		const Real uy = dy / dist;
		const HordeContain* horde = HordeContain::get(exitObj);
		const Real extraInland = (horde ? 3.0f : 2.0f) * PATHFIND_CELL_SIZE_F;
		const Real shipClearance = 5.0f * PATHFIND_CELL_SIZE_F;
		const Real fromShipMin = dist < shipClearance ? (shipClearance - dist) : 0.0f;
		Real dryStopStep = fromShipMin > extraInland ? fromShipMin : extraInland;
		Bool reachedDry = !TheTerrainLogic->isUnderwater(landPos.x, landPos.y);
		const Real maxSearchStep = 8.0f * PATHFIND_CELL_SIZE_F;
		for (Real step = PATHFIND_CELL_SIZE_F; step <= maxSearchStep; step += PATHFIND_CELL_SIZE_F)
		{
			Coord3D inland;
			inland.x = landPos.x + ux * step;
			inland.y = landPos.y + uy * step;
			inland.z = TheTerrainLogic->getLayerHeight(inland.x, inland.y, LAYER_GROUND);
			const Bool valid = !loco || TheAI->pathfinder()->validMovementTerrain(LAYER_GROUND, loco, &inland);
			const Bool dry = valid && !TheTerrainLogic->isUnderwater(inland.x, inland.y);
			if (dry)
			{
				if (!reachedDry)
				{
					reachedDry = TRUE;
					const Real remain = fromShipMin > step ? (fromShipMin - step) : 0.0f;
					dryStopStep = step + (remain > extraInland ? remain : extraInland);
				}
				exitDest = inland;
				if (step >= dryStopStep)
					break;
			}
			else if (reachedDry)
			{
				break;
			}
			else if (valid && step <= dryStopStep)
			{
				exitDest = inland;
			}
		}

		if (horde)
		{
			Pathfinder* pathfinder = TheAI->pathfinder();
			const auto isDryClear = [pathfinder](const Coord3D& position)
			{
				const PathfindCell* cell = pathfinder->getCell(LAYER_GROUND, &position);
				return cell && cell->getType() == PathfindCell::CELL_CLEAR &&
					!TheTerrainLogic->isUnderwater(position.x, position.y);
			};
			std::vector<Coord2D> memberOffsets;
			for (const Object* member : *horde->getContainedItemsList())
			{
				if (member && !member->isEffectivelyDead())
				{
					const Coord3D slot = horde->getMemberPosition(member->getID(), FALSE);
					memberOffsets.push_back({slot.x - landPos.x, slot.y - landPos.y});
				}
			}
			const Real shiftStep = 2.0f * PATHFIND_CELL_SIZE_F;
			const Real innerRadius = 3.0f * PATHFIND_CELL_SIZE_F;
			const Real outerRadius = 5.0f * PATHFIND_CELL_SIZE_F;
			Coord3D bestCenter = exitDest;
			Int bestScore = -1;
			Real bestDistSq = 0.0f;
			Bool foundFormation = FALSE;
			for (Int sy = -2; sy <= 2; ++sy)
			{
				for (Int sx = -2; sx <= 2; ++sx)
				{
					Coord3D center;
					center.x = exitDest.x + static_cast<Real>(sx) * shiftStep;
					center.y = exitDest.y + static_cast<Real>(sy) * shiftStep;
					center.z = TheTerrainLogic->getLayerHeight(center.x, center.y, LAYER_GROUND);
					if (TheTerrainLogic->isUnderwater(center.x, center.y))
						continue;
					if (loco && !TheAI->pathfinder()->validMovementTerrain(LAYER_GROUND, loco, &center))
						continue;
					const Real shiftDistSq = static_cast<Real>(sx * sx + sy * sy);
					if ((!foundFormation || shiftDistSq < bestDistSq) && isDryClear(center) &&
						!memberOffsets.empty() &&
						std::all_of(memberOffsets.begin(), memberOffsets.end(), [&](const Coord2D& offset)
						{
							return isDryClear({center.x + offset.x, center.y + offset.y, center.z});
						}))
					{
						foundFormation = TRUE;
						bestDistSq = shiftDistSq;
						bestCenter = center;
					}
					if (foundFormation)
						continue;
					Int score = 0;
					for (Int ring = 0; ring < 2; ++ring)
					{
						const Real radius = ring == 0 ? innerRadius : outerRadius;
						for (Int py = -1; py <= 1; ++py)
						{
							for (Int px = -1; px <= 1; ++px)
							{
								if (px == 0 && py == 0)
									continue;
								Coord3D sample;
								sample.x = center.x + static_cast<Real>(px) * radius;
								sample.y = center.y + static_cast<Real>(py) * radius;
								sample.z = TheTerrainLogic->getLayerHeight(sample.x, sample.y, LAYER_GROUND);
								if (!TheTerrainLogic->isUnderwater(sample.x, sample.y) &&
									(!loco || TheAI->pathfinder()->validMovementTerrain(LAYER_GROUND, loco, &sample)))
								{
									++score;
								}
							}
						}
					}
					if (score > bestScore || (score == bestScore && shiftDistSq < bestDistSq))
					{
						bestScore = score;
						bestDistSq = shiftDistSq;
						bestCenter = center;
					}
				}
			}
			if (foundFormation)
			{
				exitObj->setPosition(&bestCenter);
				if (ai)
				{
					ai->aiIdle(CMD_FROM_AI);
					pathfinder->updateGoal(exitObj, &bestCenter, LAYER_GROUND);
				}
				pathfinder->addObjectToPathfindMap(exitObj);
				return TRUE;
			}
			exitDest = bestCenter;
		}
	}

	if (ai && !exitObj->testStatus(OBJECT_STATUS_HORDE_MEMBER))
	{
		std::vector<Coord3D> exitPath;
		exitPath.push_back(exitDest);
		if (quickExit)
			ai->doQuickExit(&exitPath);
		else
			ai->aiFollowPath(&exitPath, me, CMD_FROM_AI);
		TheAI->pathfinder()->updateGoal(exitObj, &exitDest, LAYER_GROUND);
	}
	TheAI->pathfinder()->addObjectToPathfindMap(exitObj);
	return TRUE;
}

Bool OpenContain::findShipLandingPoint(const Object* rider, Coord3D* landPos) const
{
	if (!RetailFileLayers::enabled() || !landPos)
		return FALSE;
	const Object* me = getObject();
	if (!me || !me->isKindOf(KINDOF_SHIP) || !TheTerrainLogic || !TheAI || !TheAI->pathfinder())
		return FALSE;

	const Coord3D pos = *me->getPosition();
	if (!TheTerrainLogic->isUnderwater(pos.x, pos.y))
	{
		*landPos = pos;
		return TRUE;
	}

	const GeometryInfo& geom = me->getGeometryInfo();
	const Bool isBox = geom.getGeomType() == GEOMETRY_BOX;
	const Real searchMargin = 2.0f * PATHFIND_CELL_SIZE_F;
	const Real halfX = (isBox ? geom.getMajorRadius() : geom.getBoundingCircleRadius()) + searchMargin;
	const Real halfY = (isBox ? geom.getMinorRadius() : geom.getBoundingCircleRadius()) + searchMargin;
	const Coord3D& dir = *me->getUnitDirectionVector2D();
	const Real absDirX = dir.x < 0.0f ? -dir.x : dir.x;
	const Real absDirY = dir.y < 0.0f ? -dir.y : dir.y;
	const Real boundX = absDirX * halfX + absDirY * halfY;
	const Real boundY = absDirY * halfX + absDirX * halfY;

	Pathfinder* pathfinder = TheAI->pathfinder();
	const ICoord2D* extent = pathfinder->getExtent();
	const Int maxExtentX = extent ? extent->x : 0;
	const Int maxExtentY = extent ? extent->y : 0;
	const Int minCellX = std::max<Int>(0, static_cast<Int>(REAL_TO_INT_FLOOR((pos.x - boundX) / PATHFIND_CELL_SIZE_F)));
	const Int maxCellX = std::min<Int>(maxExtentX, static_cast<Int>(REAL_TO_INT_FLOOR((pos.x + boundX) / PATHFIND_CELL_SIZE_F)));
	const Int minCellY = std::max<Int>(0, static_cast<Int>(REAL_TO_INT_FLOOR((pos.y - boundY) / PATHFIND_CELL_SIZE_F)));
	const Int maxCellY = std::min<Int>(maxExtentY, static_cast<Int>(REAL_TO_INT_FLOOR((pos.y + boundY) / PATHFIND_CELL_SIZE_F)));

	const AIUpdateInterface* riderAI = rider ? rider->getAI() : nullptr;
	const Locomotor* riderLoco = riderAI ? riderAI->getCurLocomotor() : nullptr;

	Bool foundDry = FALSE;
	Real bestDryDistSq = 0.0f;
	Coord3D bestDryPos;
	Bool foundClear = FALSE;
	Real bestClearZ = 0.0f;
	Real bestClearDistSq = 0.0f;
	Coord3D bestClearPos;

	for (Int cy = minCellY; cy <= maxCellY; ++cy)
	{
		for (Int cx = minCellX; cx <= maxCellX; ++cx)
		{
			const PathfindCell* cell = pathfinder->getCell(LAYER_GROUND, cx, cy);
			if (!cell || cell->getType() != PathfindCell::CELL_CLEAR)
				continue;

			Coord3D candidate;
			candidate.x = (static_cast<Real>(cx) + 0.5f) * PATHFIND_CELL_SIZE_F;
			candidate.y = (static_cast<Real>(cy) + 0.5f) * PATHFIND_CELL_SIZE_F;
			const Real dx = candidate.x - pos.x;
			const Real dy = candidate.y - pos.y;
			const Real localX = dx * dir.x + dy * dir.y;
			const Real localY = -dx * dir.y + dy * dir.x;
			if ((localX < 0.0f ? -localX : localX) > halfX || (localY < 0.0f ? -localY : localY) > halfY)
				continue;

			candidate.z = TheTerrainLogic->getLayerHeight(candidate.x, candidate.y, LAYER_GROUND);
			if (riderLoco && !pathfinder->validMovementTerrain(LAYER_GROUND, riderLoco, &candidate))
				continue;

			const Real distSq = dx * dx + dy * dy;
			if (!TheTerrainLogic->isUnderwater(candidate.x, candidate.y))
			{
				if (!foundDry || distSq < bestDryDistSq)
				{
					foundDry = TRUE;
					bestDryDistSq = distSq;
					bestDryPos = candidate;
				}
			}
			else if (!foundClear || candidate.z > bestClearZ ||
				(candidate.z == bestClearZ && distSq < bestClearDistSq))
			{
				foundClear = TRUE;
				bestClearZ = candidate.z;
				bestClearDistSq = distSq;
				bestClearPos = candidate;
			}
		}
	}

	if (foundDry)
	{
		*landPos = bestDryPos;
		return TRUE;
	}
	if (foundClear)
	{
		*landPos = bestClearPos;
		return TRUE;
	}
	return FALSE;
}
// ------------------------------------------------------------------------------------------------
/**
	This call is used to evacuate units from a tunnel network via a persistent state (guard tunnel networ).
	The main difference between this and exitObjectViaDoor is that this exit doesn't change the current
	ai state, so the guard state doesn't get blown away. jba.
*/
void OpenContain::exitObjectInAHurry( Object *exitObj )
{
	removeFromContain( exitObj );

	Object *me = getObject();

	m_doorCloseCountdown = getOpenContainModuleData()->m_doorOpenTime;
	if (m_doorCloseCountdown)
	{
		// srj sez: only diddle the doors if this countdown is nonzero.
		// this allows us to prevent this module from messing with the doors
		// at all, which is required for DeliverPayloadAIUpdate.
		/// @todo srj -- for now, OpenContain assumes at most one door
		me->clearAndSetModelConditionState( MODELCONDITION_DOOR_1_CLOSING, MODELCONDITION_DOOR_1_OPENING );
	}

	Int numberExits = getOpenContainModuleData()->m_numberOfExitPaths;
	if( numberExits > 0 )
	{
		// We have ExitStart/End specified in art to use when we kick people out.  If >1, then
		// we have many and we need to decide which one to use.
		AsciiString startBone("ExitStart");
		AsciiString endBone("ExitEnd");
		Coord3D startPosition;
		Coord3D endPosition;
		if( numberExits > 1 )
		{
			char suffix[8];
			itoa(m_whichExitPath, suffix, 10);
			if( m_whichExitPath < 10 )
			{
				startBone.concat('0');
				endBone.concat('0');
			}

			m_whichExitPath = (m_whichExitPath % numberExits) + 1;// To cycle from 1 to n

			startBone.concat(suffix);
			endBone.concat(suffix);
		}
		me->getSingleLogicalBonePosition( startBone.str(), &startPosition, nullptr );
		me->getSingleLogicalBonePosition( endBone.str(), &endPosition, nullptr );

		//startPosition.x = startPosition.y = 0;
		Real exitAngle = me->getOrientation();
		exitObj->setPosition( &startPosition );
		exitObj->setOrientation( exitAngle );

		// Per JohnA: We need to set our layer to match our transports layer, or we'll try to pick a spot
		// on the ground.
		exitObj->setLayer( me->getLayer() );
		std::vector<Coord3D> exitPath;
		exitPath.push_back(endPosition);
		AIUpdateInterface *ai = exitObj->getAI();
		AIUpdateInterface *myAi = me->getAI();
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		if (ai)
		{
			if (myAi && myAi->isIdle() && me->isKindOf(KINDOF_VEHICLE)) {
				TheAI->pathfinder()->removeUnitFromPathfindMap(me);
				TheAI->pathfinder()->updatePos(me, me->getPosition());
				TheAI->pathfinder()->updateGoal(me, me->getPosition(), TheTerrainLogic->getLayerForDestination(me->getPosition()));
			}
			ai->ignoreObstacle(nullptr);
			// The units often come out at the same position, and need to ignore collisions briefly
			// as they move out.  jba.
			ai->setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND);
			TheAI->pathfinder()->adjustToPossibleDestination(exitObj, ai->getLocomotorSet(), &endPosition);
		}
		exitPath.push_back(endPosition);
		if (m_rallyPointExists) {
			exitPath.push_back(m_rallyPoint);
		}

		if( ai )
		{
			ai->doQuickExit( &exitPath );

			TheAI->pathfinder()->updateGoal(exitObj, &endPosition, TheTerrainLogic->getLayerForDestination(&endPosition));
		}
	}
	else if (!RetailFileLayers::enabled() || !exitShipPassengerToShore(exitObj, TRUE))
	{
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
	}
}


//-------------------------------------------------------------------------------------------------
Bool OpenContain::isPassengerAllowedToFire( ObjectID id ) const
{
//	const OpenContainModuleData *modData = getOpenContainModuleData();
  //this flag is owned by opencontain, now, so that the upgrade can override the template data
  //M Lorenzen, 5/6/03
	if( ! m_passengerAllowedToFire )
		return FALSE;// Just no, no matter what.

	// If we are ourselves contained, our passengers need to check with them if they get past us
	if( getObject()->getContainedBy() != nullptr )
		return getObject()->getContainedBy()->getContain()->isPassengerAllowedToFire();

	return TRUE;// We say yes, and we are not inside something.
}

//-------------------------------------------------------------------------------------------------
/** Check to see if our internal knowledge of the artwork matches the current state of
	* the model being displayed.  When changes occur (from changing the time of day or going
	* to a new damage state, we will want to redeploy all our occupants to be at new fire
	* points that are reflected in the new artwork */
//-------------------------------------------------------------------------------------------------
void OpenContain::monitorConditionChanges()
{
	const ModelConditionFlags currCondition = getObject()->getVisualModelConditions();
	const Bool stateChanged = currCondition != m_conditionState;

	// on a state change we should redeploy our occupants
	if( stateChanged )
	{
		// just yank all objects from the fire points and redeploy
		redeployOccupants();
		// record this as our current and up to date state
		m_conditionState = currCondition;
	}

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void OpenContain::redeployOccupants()
{

	//
	// because the state has changed, we will must give the deploy logic the opportunity
	// to look for a new set of bones in the art ... so if we had them flagged as not
	// having any before (for optimization reasons) we want to check at least one more
	// time again
	//
	m_noFirePointsInArt = false;
	m_firePointStart = -1;
	m_firePointNext = 0;
	m_firePointSize = 0;				// 0 here will cause a re-lookup in the new art

	//
	// redeploy the occupants, note that we're starting at the last occupant and going
	// backwards to the start ... that reflects the order in which they actually went
	// into the building since all list building constructs at the head
	//
	for (ContainedItemsList::const_reverse_iterator it = getContainList().rbegin(); it != getContainList().rend(); ++it)
	{
		putObjAtNextFirePoint( *it );
	}

}

//-------------------------------------------------------------------------------------------------
/** Place the object at the 3D position of the next fire point to use */
//-------------------------------------------------------------------------------------------------
void OpenContain::putObjAtNextFirePoint( Object *obj )
{
	if (RetailFileLayers::enabled())
	{
		if (!getOpenContainModuleData()->m_passengerBonePrefixes.empty())
			assignPassengerBone(obj);
		if (const AsciiString* name = getPassengerBone(obj->getID()))
		{
			Coord3D position;
			Matrix3D bone;
			getObject()->getSingleLogicalBonePosition(name->str(), &position, &bone);
			applyBoneSpecificConditionState(obj, getPassengerSeatNumber(*name));
			if (forcePassengerOrientation() && !isEnclosingContainerFor(obj))
			{
				obj->setTransformMatrix(&bone);
				return;
			}
			Matrix3D transform = *obj->getTransformMatrix();
			transform.Set_Translation(Vector3(position.x, position.y, position.z));
			obj->setTransformMatrix(&transform);
			return;
		}
	}

	//
	// first, if we need to load the 3D point data from the art do so, if we've already
	// determined there is no firepoints in the current art we will avoid searching for
	// it all the time
	//
	if( m_firePointSize == 0 && m_noFirePointsInArt == false )
	{

		m_firePointSize = getObject()->getMultiLogicalBonePosition("FIREPOINT", MAX_FIRE_POINTS, nullptr, m_firePoints, TRUE );

		//
		// if there is still no firepoints in the art, we'll set a flag so that we don't
		// ever go through the art stuff again
		//
		if( m_firePointSize == 0 )
			m_noFirePointsInArt = TRUE;

	}

	//
	// if there are no fire points in the art we just put the object at the center
	// of the object
	//
	if( m_noFirePointsInArt == TRUE )
	{
		if (RetailFileLayers::enabled() && !isEnclosingContainerFor(obj) && forcePassengerOrientation())
		{
			obj->setTransformMatrix(getObject()->getTransformMatrix());
			return;
		}
		const auto& states = getOpenContainModuleData()->m_boneSpecificConditionStates;
		if (!states.empty())
		{
			const auto& passengers = getContainList();
			const auto seat = std::find(passengers.begin(), passengers.end(), obj);
			applyBoneSpecificConditionState(obj, static_cast<Int>(std::distance(passengers.begin(), seat)) + 1);
		}
		const Coord3D *pos = getObject()->getPosition();

		obj->setPosition( pos );
		return;

	}

	// get the position
	Matrix3D matrix;
	if( getOpenContainModuleData()->m_passengersInTurret )
	{
		// If our passengers are in our turret, we need to recompute the Matrix.
		AsciiString firepoint("FIREPOINT");
		char suffix[8];
		itoa( m_firePointNext + 1, suffix, 10 );//+1 from bone names starting at 1, not zero like my array
		if( m_firePointNext < 10 )
		{
			firepoint.concat('0');
		}
		firepoint.concat(suffix);

		getObject()->getSingleLogicalBonePositionOnTurret(TURRET_MAIN, firepoint.str(), nullptr, &matrix );
	}
	else
	{
		matrix = m_firePoints[ m_firePointNext ];
	}

	Vector3 vectorPos = matrix.Get_Translation();
	Coord3D pos;
	pos.set( vectorPos.X, vectorPos.Y, vectorPos.Z );

	// set the object position
	if (isEnclosingContainerFor(obj) || (RetailFileLayers::enabled() && !forcePassengerOrientation()))
		obj->setPosition( &pos );
	else
		obj->setTransformMatrix(&matrix);
	applyBoneSpecificConditionState(obj, m_firePointNext + 1);

	// increment the next firepoint to use ... make sure to wrap if we need to
	m_firePointNext++;
	if( m_firePointNext >= m_firePointSize )
		m_firePointNext = 0;

}

//-------------------------------------------------------------------------------------------------
/**
	this is used for containers that must do something to allow people to enter or exit...
	eg, land (for Chinook), open door (whatever)... it's called with wants=WANTS_TO_ENTER
	when something is in the enter state, and wants=WANTS_NOTHING when the unit has
	either entered, or given up...
*/
void OpenContain::onObjectWantsToEnterOrExit(Object* obj, ObjectEnterExitType wants)
{
	if (obj == nullptr)
		return;

	ObjectID id = obj->getID();
	if (wants == WANTS_NEITHER)
	{
		ObjectEnterExitMap::iterator it = m_objectEnterExitInfo.find(id);
		if (it != m_objectEnterExitInfo.end())
			m_objectEnterExitInfo.erase(it);
	}
	else
	{
		m_objectEnterExitInfo[id] = wants;
	}
}

//-------------------------------------------------------------------------------------------------
void OpenContain::pruneDeadWanters()
{
	for (ObjectEnterExitMap::iterator it = m_objectEnterExitInfo.begin(); it != m_objectEnterExitInfo.end(); /*++it*/)
	{
		ObjectID id = (*it).first;
		Object* obj = TheGameLogic->findObjectByID(id);
		if (obj == nullptr || obj->isEffectivelyDead())
		{
			ObjectEnterExitMap::iterator tmp = it;
			++it;
			m_objectEnterExitInfo.erase(tmp);
		}
		else
		{
			++it;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void OpenContain::markAllPassengersDetected()
{
	for( ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); )
	{
		// save the rider...
		Object* rider = *it;

		// incr the iterator BEFORE calling the func (if the func removes the rider,
		// the iterator becomes invalid)
		++it;

		// call it
		if( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
		{
			StealthUpdate* stealth = rider->getStealth();
			if( stealth )
			{
				stealth->markAsDetected();
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void OpenContain::onSelling()
{
	// An OpenContain tells everyone to leave.
	orderAllPassengersToExit( CMD_FROM_AI, FALSE );
}

//-------------------------------------------------------------------------------------------------
void OpenContain::orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly )
{
	for( ContainedItemsList::const_iterator it = getContainedItemsList()->begin(); it != getContainedItemsList()->end(); )
	{
		// save the rider...
		Object* rider = *it;

		// incr the iterator BEFORE calling the func (if the func removes the rider,
		// the iterator becomes invalid)
		++it;

		// call it
		if( rider->getAI() )
		{
			if( instantly )
			{
				rider->getAI()->aiExitInstantly( getObject(), commandSource );
			}
			else
			{
				rider->getAI()->aiExit( getObject(), commandSource );
			}
		}
	}
}


//-------------------------------------------------------------------------------------------------
void OpenContain::orderAllPassengersToIdle( CommandSourceType commandSource )
{
	for( ContainedItemsList::const_iterator it = getContainedItemsList()->begin(); it != getContainedItemsList()->end(); )
	{
		Object* rider = *it;
		++it;

		if( rider->getAI() )
		{
			rider->getAI()->aiIdle( commandSource );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void OpenContain::orderAllPassengersToHackInternet( CommandSourceType commandSource )
{
	for( ContainedItemsList::const_iterator it = getContainedItemsList()->begin(); it != getContainedItemsList()->end(); )
	{
		Object* rider = *it;
		++it;

		if( rider->isKindOf( KINDOF_MONEY_HACKER ) )
		{
			AIUpdateInterface *ai = rider->getAI();
			if( ai )
			{
				rider->getAI()->aiHackInternet( commandSource );
			}
		}
	}
}

#if RETAIL_COMPATIBLE_CRC

//-------------------------------------------------------------------------------------------------
void OpenContain::processDamageToContainedInternal(Object* const* objects, size_t size, Real percentDamage)
{
	const DeathType deathType = getOpenContainModuleData()->m_isBurnedDeathToUnits ? DEATH_BURNED : DEATH_NORMAL;
	const bool killContained = percentDamage == 1.0f;

	for (size_t i = 0; i < size; ++i)
	{
		Object* object = objects[i];

		if (damageRetailHordePassengers(object, getObject()->getID(), percentDamage, deathType))
			continue;

		Real damage = object->getBodyModule()->getMaxHealth() * percentDamage;

		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
		damageInfo.in.m_deathType = deathType;
		damageInfo.in.m_sourceID = getObject()->getID();
		damageInfo.in.m_amount = damage;
		object->attemptDamage( &damageInfo );

		if( !object->isEffectivelyDead() && killContained )
			object->kill(); // in case we are carrying flame proof troops we have been asked to kill

		// TheSuperHackers @info Calls to Object::attemptDamage and Object::kill may not remove
		// the occupant from the host container straight away. Instead it would be removed when the
		// Object deletion is finalized in a Game Logic update. This will lead to strange behavior
		// where the occupant will be removed after death with a delay. This behavior cannot be
		// changed without breaking retail compatibility.
	}
}

#endif // RETAIL_COMPATIBLE_CRC

//-------------------------------------------------------------------------------------------------
void OpenContain::processDamageToContained(Real percentDamage)
{
#if RETAIL_COMPATIBLE_CRC

	DEBUG_ASSERTCRASH(m_containListSize == m_containList.size(), ("contain list size doesn't match size of container"));

	// TheSuperHackers @bugfix Caball009 11/03/2026 Use a temporary copy of the contain list to iterate over,
	// because causing damage to the occupants may remove some or all elements from the list
	// while iterating over it, which may be unsafe.

	constexpr const UnsignedInt smallContainerSize = 16;
	const size_t containCount = m_containList.size();
	if (containCount < smallContainerSize)
	{
		// GeneralsX @bugfix Bender 01/04/2026 Use copied element count to avoid invalid reads in non-assert builds.
		Object* containCopy[smallContainerSize];
		std::copy(m_containList.begin(), m_containList.end(), containCopy);

		processDamageToContainedInternal(containCopy, containCount, percentDamage);
	}
	else
	{
		const std::vector<Object*> containCopy(m_containList.begin(), m_containList.end());

		processDamageToContainedInternal(&containCopy[0], containCopy.size(), percentDamage);
	}

#else

	// TheSuperHackers @bugfix xezon 05/06/2025 Temporarily empty the m_containList
	// because causing damage to the occupants may remove some or all elements from the list
	// while iterating over it, which may be unsafe.

	// Caveat: While the m_containList is empty, it will not be possible to apply damage
	// on death of a unit to another unit in the host container. If this functionality
	// is desired, then this implementation needs to be revisited.

	const DeathType deathType = getOpenContainModuleData()->m_isBurnedDeathToUnits ? DEATH_BURNED : DEATH_NORMAL;
	const bool killContained = percentDamage == 1.0f;

	ContainedItemsList list;
	m_containList.swap(list);
	m_containListSize = 0;

	ContainedItemsList::iterator it = list.begin();

	while ( it != list.end() )
	{
		Object *object = *it;

		DEBUG_ASSERTCRASH( object, ("Contain list must not contain null element") );

		if (!damageRetailHordePassengers(object, getObject()->getID(), percentDamage, deathType))
		{
			Real damage = object->getBodyModule()->getMaxHealth() * percentDamage;

			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
			damageInfo.in.m_deathType = deathType;
			damageInfo.in.m_sourceID = getObject()->getID();
			damageInfo.in.m_amount = damage;
			object->attemptDamage( &damageInfo );

			if( !object->isEffectivelyDead() && killContained )
				object->kill();
		}

		// GeneralsX @bugfix mreza0100 23/07/2026 A destroyed occupant cannot remove itself
		// while the contain list is temporarily detached. Do not restore a pending dangling pointer.
		if ( object->isEffectivelyDead() || object->isDestroyed() )
		{
			onRemoving( object );
			object->onRemovedFrom( getObject() );
			it = list.erase( it );
		}
		else
		{
			++it;
		}
	}

	// Swap the list back where it belongs.
	m_containList.swap(list);
	m_containListSize = (UnsignedInt)m_containList.size();

#endif // RETAIL_COMPATIBLE_CRC
}

//-------------------------------------------------------------------------------------------------
Bool OpenContain::isWeaponBonusPassedToPassengers() const
{
	return getOpenContainModuleData()->m_weaponBonusPassedToPassengers;
}

//-------------------------------------------------------------------------------------------------
WeaponBonusConditionFlags OpenContain::getWeaponBonusPassedToPassengers() const
{
	// Our entire weapon bonus flag set is passed on.  Maybe that could be limited in the future.
	return getObject()->getWeaponBonusCondition();
}

//-------------------------------------------------------------------------------------------------
Real OpenContain::getDamagePercentageToUnits()
{
	return getOpenContainModuleData()->m_damagePercentageToUnits;
}

//-------------------------------------------------------------------------------------------------
Bool OpenContain::isEnclosingContainerFor(const Object* passenger) const
{
	const auto* data = getOpenContainModuleData();
	if (!passenger || data->m_objectStatusOfContained.test(OBJECT_STATUS_ENCLOSED))
		return TRUE;
	for (const auto& entry : data->m_passengerBonePrefixes)
		if (passenger->isAnyKindOf(entry.kindOf))
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool OpenContain::hasObjectsWantingToEnterOrExit() const
{
	return !m_objectEnterExitInfo.empty();
}


//-------------------------------------------------------------------------------------------------
void OpenContain::setRallyPoint( const Coord3D *pos )
{
	m_rallyPoint = *pos;
	m_rallyPointExists = true;
}

//-------------------------------------------------------------------------------------------------
const Coord3D *OpenContain::getRallyPoint() const
{
	if (m_rallyPointExists)
		return &m_rallyPoint;

#if !RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @bugfix arcticdolphin 02/03/2026 Use primary exit interface rally point if available.
	if (getObject())
	{
		ExitInterface *primaryExit = getObject()->getObjectExitInterface();
		if (primaryExit && primaryExit != static_cast<const ExitInterface *>(this))
		{
			return primaryExit->getRallyPoint();
		}
	}
#endif

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool OpenContain::getNaturalRallyPoint( Coord3D& rallyPoint, Bool offset )  const
{
	Int numberExits = getOpenContainModuleData()->m_numberOfExitPaths;
	if( numberExits > 0 )
	{
		AsciiString endBone("ExitEnd");
		if( numberExits > 1 )
		{
				endBone.concat("01");
		}
		getObject()->getSingleLogicalBonePosition( endBone.str(), &rallyPoint, nullptr );
	}
	else
	{
		rallyPoint = *getObject()->getPosition();
	}
	return TRUE;
}







//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void testForAttackingProc( Object *obj, void *userData )
{
	Bool *info = (Bool*)userData;
  if ( *info == TRUE )
    return;

  *info = ( obj->testStatus( OBJECT_STATUS_IS_ATTACKING ) );

}

//-------------------------------------------------------------------------------------------------
Bool OpenContain::isAnyRiderAttacking() const
{
  Bool wellIsHe = FALSE;

	((ContainModuleInterface*)this)->iterateContained(testForAttackingProc, &wellIsHe, FALSE );

  return wellIsHe;
}











// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void OpenContain::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );
	if (RetailFileLayers::enabled() && !getOpenContainModuleData()->m_passengerBonePrefixes.empty())
		xferRetailBlocks(xfer, TRUE);

}

void OpenContain::xferRetailBlocks(Xfer* xfer, Bool present)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	RetailSaveBlocks::transferSection<Xfer>(xfer, loading, present, {
		{"passenger-bones", [this, loading](Xfer* block) {
			UnsignedInt count = static_cast<UnsignedInt>(m_passengerBones.size());
			block->xferUnsignedInt(&count);
			if (loading)
			{
				m_restoringPassengerBones = TRUE;
				if (count > m_containListSize)
					throw SC_INVALID_DATA;
				m_passengerBones.resize(count);
			}
			for (PassengerBone& attachment : m_passengerBones)
			{
				block->xferObjectID(&attachment.passenger);
				block->xferAsciiString(&attachment.bone);
			}
		}, [this] { m_passengerBones.clear(); m_restoringPassengerBones = FALSE; }}
	});
}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: Added m_passengerAllowedToFire
	*/
// ------------------------------------------------------------------------------------------------
void OpenContain::xfer( Xfer *xfer )
{

	// version
	const Bool retail = RetailFileLayers::enabled();
	XferVersion currentVersion = retail ? 3 : 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	// contain list data
	ObjectID objectID;
	if( xfer->getXferMode() == XFER_SAVE )
	{

		// contain list size
		xfer->xferUnsignedInt( &m_containListSize );

		for( ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it )
		{

			objectID = (*it)->getID();
			xfer->xferObjectID( &objectID );

		}

	}
	else
	{

		// the containment list should be empty at this time
		if( m_containList.empty() == FALSE )
		{
#if 1
			// srj sez: yeah, it SHOULD be, but a few rogue things come into existence (via their ctor) preloaded
			// with stuff (eg, "CabooseFullOfTerrorists"). so just nuke 'em here. sigh...
			m_containListSize = 0;
			for (ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); /*++it*/ )
			{
				// clear as go along, otherwise the obj will try to remove itself, munging things
				Object* tmp = *it;
				it = m_containList.erase(it);
				TheGameLogic->destroyObject(tmp);
			}
			m_containList.clear();
#else
			DEBUG_CRASH(( "OpenContain::xfer - Contain list should be empty before load but is not" ));
			throw SC_INVALID_DATA;
#endif

		}

		// contain list size
		xfer->xferUnsignedInt( &m_containListSize );

		// read all contained items
		for( UnsignedInt i = 0; i < m_containListSize; ++i )
		{

			// read id
			xfer->xferObjectID( &objectID );

			// put on list for later processing once objects are loaded
			m_xferContainIDList.push_back( objectID );

		}

	}

	// player entered mask
	xfer->xferUser( &m_playerEnteredMask, sizeof( PlayerMaskType ) );

	// last unload sound frame
	xfer->xferUnsignedInt( &m_lastUnloadSoundFrame );

	// last load sound frame
	xfer->xferUnsignedInt( &m_lastLoadSoundFrame );

	// stealth units contained
	xfer->xferUnsignedInt( &m_stealthUnitsContained ); // TheSuperHackers @todo This is redundant information in xfer. Remove it.

	// door close countdown
	xfer->xferUnsignedInt( &m_doorCloseCountdown );

	// condition state
	m_conditionState.xfer( xfer );

	// fire points
	xfer->xferUser( &m_firePoints, sizeof( Matrix3D ) * MAX_FIRE_POINTS );

	// fire point start
	xfer->xferInt( &m_firePointStart );

	// fire point next
	xfer->xferInt( &m_firePointNext );

	// fire point size
	xfer->xferInt( &m_firePointSize );

	// no fire points in art
	xfer->xferBool( &m_noFirePointsInArt );

	// rally point
	xfer->xferCoord3D( &m_rallyPoint );

	// rally point exists
	xfer->xferBool( &m_rallyPointExists );

	// enter exit map info
	UnsignedShort enterExitCount = m_objectEnterExitInfo.size();
	xfer->xferUnsignedShort( &enterExitCount );
	ObjectEnterExitType enterExitType;
	if( xfer->getXferMode() == XFER_SAVE )
	{

		ObjectEnterExitMap::const_iterator it;
		for( it = m_objectEnterExitInfo.begin(); it != m_objectEnterExitInfo.end(); ++it )
		{

			// object id
			objectID = (*it).first;
			xfer->xferObjectID( &objectID );

			// enter exit type
			enterExitType = (*it).second;
			xfer->xferUser( &enterExitType, sizeof( ObjectEnterExitType ) );

		}

	}
	else
	{

		// the map should be empty now
		if( m_objectEnterExitInfo.empty() == FALSE )
		{

			DEBUG_CRASH(( "OpenContain::xfer - m_objectEnterExitInfo should be empty, but is not" ));
			throw SC_INVALID_DATA;

		}

		// read all data items
		for( UnsignedShort i = 0; i < enterExitCount; ++i )
		{

			// object id
			xfer->xferObjectID( &objectID );

			// enter exit type
			xfer->xferUser( &enterExitType, sizeof( ObjectEnterExitType ) );

			// assign
			m_objectEnterExitInfo[ objectID ] = enterExitType;

		}

	}

	// which exit path
	xfer->xferInt( &m_whichExitPath );


  if ( version >= 2 )
  {
    xfer->xferBool( &m_passengerAllowedToFire );
  }

	if (retail)
		xferRetailBlocks(xfer, version >= 3);

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void OpenContain::loadPostProcess()
{
	Object *us = getObject();

	// extend base class
	UpdateModule::loadPostProcess();

	// the containment list should be empty at this time
	if( m_containList.empty() == FALSE )
	{

		DEBUG_CRASH(( "OpenContain::loadPostProcess - Contain list should be empty before load but is not" ));
		throw SC_INVALID_DATA;

	}

	// turn the contained id list into actual object pointers in the contain list
	m_containListSize = 0;
	m_stealthUnitsContained = 0;
	m_heroUnitsContained = 0;
	Object *obj;
	std::list<ObjectID>::const_iterator idIt;
	for( idIt = m_xferContainIDList.begin(); idIt != m_xferContainIDList.end(); ++idIt )
	{

		// find this object
		obj = TheGameLogic->findObjectByID( *idIt );

		// sanity
		if( obj == nullptr )
		{

			DEBUG_CRASH(( "OpenContain::loadPostProcess - Unable to find object to put on contain list" ));
			throw SC_INVALID_DATA;

		}

		// put object on list
		addToContainList( obj );

		// remove this object from the world if we need to
		const Bool enclosing = isEnclosingContainerFor(obj) ||
			(RetailFileLayers::enabled() && us->getEnclosingContainedBy());
		if (enclosing)
			addOrRemoveObjFromWorld( obj, FALSE );

		// record in the object who we are contained by
		obj->friend_setContainedBy( us );

		if (!enclosing && RetailFileLayers::enabled() &&
			!getOpenContainModuleData()->m_passengerBonePrefixes.empty() && obj->testStatus(OBJECT_STATUS_MASKED))
		{
			obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_MASKED));
			addOrRemoveObjFromWorld(obj, TRUE);
			putObjAtNextFirePoint(obj);
		}

	}

	// sanity
	DEBUG_ASSERTCRASH( m_containListSize == m_containList.size(),
										 ("OpenContain::loadPostProcess - contain list count mismatch") );

	// clear the list as we don't need it anymore
	m_xferContainIDList.clear();
	m_restoringPassengerBones = FALSE;

}
