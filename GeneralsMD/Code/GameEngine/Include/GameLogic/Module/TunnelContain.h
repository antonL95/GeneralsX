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

// FILE: TunnelContain.h ////////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, March 2002
// Desc:   A version of OpenContain that overrides where the passengers are stored: the Owning Player's
//					TunnelTracker.  All queries about capacity and contents are also redirected.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "Common/GameMemory.h"
class Team;

//-------------------------------------------------------------------------------------------------
class TunnelContainModuleData : public OpenContainModuleData
{
public:

	Real m_framesForFullHeal;			///< time (in frames) something becomes fully healed

	TunnelContainModuleData()
	{

		// by default, takes no time to heal ppl
		m_framesForFullHeal = 1.0f;

		m_objectStatusOfContained = MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_ENCLOSED);
	}

	static void buildFieldParse(MultiIniFieldParse& p)
	{
    OpenContainModuleData::buildFieldParse(p);

		static const FieldParse dataFieldParse[] =
		{
			{ "TimeForFullHeal", INI::parseDurationReal, nullptr, offsetof( TunnelContainModuleData, m_framesForFullHeal ) },
			{ "ExitDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(TunnelContainModuleData, m_exitDelay) },
			{ "EntryPosition", INI::parseCoord3D, nullptr, offsetof(TunnelContainModuleData, m_entryPosition) },
			{ "EntryOffset", INI::parseCoord3D, nullptr, offsetof(TunnelContainModuleData, m_entryOffset) },
			{ "ExitOffset", INI::parseCoord3D, nullptr, offsetof(TunnelContainModuleData, m_exitOffset) },
			{ nullptr, nullptr, nullptr, 0 }
		};
    p.add(dataFieldParse);
	}

	Coord3D m_entryPosition{0.0f, 0.0f, 0.0f};
	Coord3D m_entryOffset{0.0f, 0.0f, 0.0f};
	Coord3D m_exitOffset{0.0f, 0.0f, 0.0f};
	UnsignedInt m_exitDelay = 0;
};

class TunnelContain : public OpenContain, public CreateModuleInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( TunnelContain, "TunnelContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( TunnelContain, TunnelContainModuleData )

public:

	TunnelContain( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual CreateModuleInterface* getCreate() override { return this; }
	static Int getInterfaceMask() { return OpenContain::getInterfaceMask() | (MODULEINTERFACE_CREATE); }

	virtual OpenContain *asOpenContain() override { return this; }  ///< treat as open container
	virtual Bool isGarrisonable() const override { return false; }	///< can this unit be Garrisoned? (ick)
	virtual Bool isBustable() const override { return TRUE; }	///< can this container get busted by a bunkerbuster
	virtual Bool isTunnelContain() const override { return TRUE; }
	static const TunnelContain* find(const Object* object);
	Coord3D getEntryPosition() const;
	Coord3D getEntryOffset() const;
	Bool canReachEntrance(const Object* passenger) const;
	Bool getPassengerBonePosition(ObjectID passenger, Coord3D& position) const;
	virtual Bool isImmuneToClearBuildingAttacks() const override { return true; }
  virtual Bool isSpecialOverlordStyleContainer() const override {return FALSE;}

	virtual void onContaining( Object *obj, Bool wasSelected ) override;		///< object now contains 'obj'
	virtual void onRemoving( Object *obj ) override;			///< object no longer contains 'obj'
	virtual void onSelling() override;///< Container is being sold.  Tunnel responds by kicking people out if this is the last tunnel.
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override; // Need to change who we are registered with.

	virtual void orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly ) override; ///< All of the smarts of exiting are in the passenger's AIExit. removeAllFrommContain is a last ditch system call, this is the game Evacuate
	virtual void orderAllPassengersToIdle( CommandSourceType commandSource ) override; ///< Just like it sounds

	virtual Bool isValidContainerFor(const Object* obj, Bool checkCapacity) const override;
	virtual void addToContain(Object* obj) override;
	const Coord3D* getHordeEntryOffset() const override;
	void takeArrivingHorde(Object* horde) override;
	Bool isMemberWalkingIn(const Object* member) const override;
	void takeWalkingMember(Object* member) override;
	virtual Bool isEnclosingContainerFor(const Object* obj) const override;
	virtual Bool getContainerPipsToShow(Int& numTotal, Int& numFull) override;
	virtual Bool isExitBusy() const override;
	virtual void exitObjectViaDoor(Object* obj, ExitDoorType exitDoor) override;
	virtual void exitObjectInAHurry(Object* obj) override;
	virtual Bool getNaturalRallyPoint(Coord3D& position, Bool offset) const override;
	virtual void addToContainList( Object *obj ) override;		///< The part of AddToContain that inheritors can override (Can't do whole thing because of all the private stuff involved)
	virtual void removeFromContain( Object *obj, Bool exposeStealthUnits = FALSE ) override;	///< remove 'obj' from contain list
	virtual void removeAllContained( Bool exposeStealthUnits = FALSE ) override;				///< remove all objects on contain list
  virtual void harmAndForceExitAllContained( DamageInfo *info ) override;
  virtual void killAllContained() override;				///< kill all objects on contain list

	// contain list access
	virtual void iterateContained( ContainIterateFunc func, void *userData, Bool reverse ) override;
	virtual UnsignedInt getContainCount() const override;
	virtual UnsignedInt getHeroUnitsContained() const override;
	virtual Int getContainMax() const override;
	virtual const ContainedItemsList* getContainedItemsList() const override;
	virtual Bool isContained( const Object *obj ) const override;
	virtual UnsignedInt getFullTimeForHeal() const; ///< Returns the time in frames until a contained object becomes fully healed
	virtual Bool isDisplayedOnControlBar() const override { return TRUE; } ///< Does this container display its contents on the ControlBar?
	virtual Bool isKickOutOnCapture() override { return FALSE; }///< Caves and Tunnels don't kick out on capture.

	// override the onDie we inherit from OpenContain
	virtual void onDie( const DamageInfo *damageInfo ) override;  ///< the die callback

	virtual void onDelete() override;
	virtual void onCreate() override;
	virtual void onObjectCreated() override;
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return m_needToRunOnBuildComplete; }

	// so that the ppl within the tunnel network can get healed
	virtual UpdateSleepTime update() override;												///< called once per frame

protected:

	void scatterToNearbyPosition(Object* obj);
	Bool m_needToRunOnBuildComplete;
	Bool m_isCurrentlyRegistered; ///< Keeps track if this is registered with the player, so we don't double remove and mess up

private:
	friend class TunnelTracker;

	static constexpr Int MAX_BONES_PER_PREFIX = 40;

	struct PassengerBone
	{
		ObjectID passenger = INVALID_ID;
		AsciiString name;
	};

	Coord3D toWorld(const Coord3D& offset) const;
	static void rebindPassenger(Object* passenger, const Object* former, Object* replacement);
	void exitToOffset(Object* obj, Bool quick);
	void unregisterTunnel(Bool died);
	void updatePassengerBones();
	void positionPassengerAtBone(Object* passenger);
	void takeAllWalkingMembers();
	void releaseHordeMembers(Object* rider);
	void finishWalkIn();
	void xferRetailBlocks(Xfer* xfer, Bool present);

	UnsignedInt m_nextExitFrame = 0;
	std::vector<PassengerBone> m_passengerBones;
	std::vector<ObjectID> m_walkingMembers;
};
