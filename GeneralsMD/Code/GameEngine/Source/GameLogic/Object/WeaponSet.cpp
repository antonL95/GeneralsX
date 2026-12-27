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

// FILE: WeaponSet.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, March 2002
// Desc:   Weapon descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////


// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_WEAPONSLOTTYPE_NAMES
#define DEFINE_COMMANDSOURCEMASK_NAMES

#include "GameLogic/WeaponSet.h"

#include "Common/INI.h"
#include "Common/INIAudit.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/BitFlagsIO.h"
#include "Common/RetailFileLayers.h"

#include "GameLogic/AI.h"
#include "GameLogic/KnockbackRules.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/SpawnBehavior.h"

#include "GameLogic/Weapon.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/WeaponCadenceRules.h"
#include "GameLogic/WeaponSlotSelectionRules.h"
#include "GameLogic/Module/HordeContain.h"
#include "WWMath/wwmath.h"



///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

template<>
const char* const WeaponSetFlags::s_bitNameList[] =
{
	"VETERAN",
	"ELITE",
	"HERO",
	"PLAYER_UPGRADE",
	"CRATEUPGRADE_ONE",
	"CRATEUPGRADE_TWO",
	"VEHICLE_HIJACK",
	"CARBOMB",
	"MINE_CLEARING_DETAIL",
	"WEAPON_RIDER1", //Kris: Added these for different combat-bike riders.
	"WEAPON_RIDER2",
	"WEAPON_RIDER3",
	"WEAPON_RIDER4",
	"WEAPON_RIDER5",
	"WEAPON_RIDER6",
	"WEAPON_RIDER7",
	"WEAPON_RIDER8",

	"PASSENGER_TYPE_ONE",
	"PASSENGER_TYPE_TWO",
	"GARRISONED",
	"CLOSE_RANGE",
	"RAMPAGE",
	"CONTESTING_BUILDING",
	"SPECIAL_ONE",
	"SPECIAL_TWO",
	"CONTAINED",
	"MOUNTED",
	"ENRAGED",
	"SPECIAL_UPGRADE",
	"WEAPONSET_TOGGLE_1",
	"WEAPONSET_TOGGLE_2",
	"WEAPONSET_TOGGLE_3",
	"WEAPONSET_HERO_MODE",
	"WEAPONSET_ONE_RING_MODE",
	"WEAPONSET_CREATE_A_HERO_WS_01",
	"WEAPONSET_CREATE_A_HERO_WS_02",
	"WEAPONSET_CREATE_A_HERO_WS_03",
	"WEAPONSET_CREATE_A_HERO_WS_04",
	"WEAPONSET_CREATE_A_HERO_WS_05",
	"WEAPONSET_CREATE_A_HERO_WS_06",
	"WEAPONSET_CREATE_A_HERO_WS_07",
	"WEAPONSET_CREATE_A_HERO_WS_08",
	"WEAPONSET_CREATE_A_HERO_WS_09",
	"WEAPONSET_CREATE_A_HERO_WS_10",
	"WEAPONSET_CREATE_A_HERO_WS_11",
	"WEAPONSET_CREATE_A_HERO_WS_12",
	"WEAPONSET_CREATE_A_HERO_WS_13",
	"WEAPONSET_CREATE_A_HERO_WS_14",
	"WEAPONSET_CREATE_A_HERO_WS_15",
	"WEAPONSET_CREATE_A_HERO_WS_16",
	"WEAPONSET_CREATE_A_HERO_WS_17",
	"WEAPONSET_CREATE_A_HERO_WS_18",
	"WEAPONSET_CREATE_A_HERO_WS_19",
	"WEAPONSET_CREATE_A_HERO_WS_20",
	"WEAPONSET_CREATE_A_HERO_WS_21",
	"WEAPONSET_CREATE_A_HERO_WS_22",
	"WEAPONSET_CREATE_A_HERO_WS_23",
	"WEAPONSET_CREATE_A_HERO_WS_24",
	"WEAPONSET_CREATE_A_HERO_WS_25",
	"WEAPONSET_CREATE_A_HERO_WS_26",
	"WEAPONSET_CREATE_A_HERO_WS_27",
	"WEAPONSET_CREATE_A_HERO_WS_28",
	"WEAPONSET_CREATE_A_HERO_WS_29",
	"WEAPONSET_CREATE_A_HERO_WS_30",
	"WEAPONSET_CREATE_A_HERO_WS_31",
	"WEAPONSET_CREATE_A_HERO_WS_32",
	"HIDDEN",
	"ARMORSET_CREATE_A_HERO_01",
	"ARMORSET_CREATE_A_HERO_02",
	"ARMORSET_CREATE_A_HERO_03",
	"ARMORSET_CREATE_A_HERO_04",
	"ARMORSET_CREATE_A_HERO_05",
	"ARMORSET_CREATE_A_HERO_06",
	"ARMORSET_CREATE_A_HERO_07",
	"ARMORSET_CREATE_A_HERO_08",
	"ARMORSET_CREATE_A_HERO_09",
	"ARMORSET_CREATE_A_HERO_10",
	"WEAPONSET_CREATE_A_HERO_WS_33",
	"WEAPONSET_CREATE_A_HERO_WS_34",
	"WEAPONSET_CREATE_A_HERO_WS_35",
	"WEAPONSET_CREATE_A_HERO_WS_36",
	"WEAPONSET_CREATE_A_HERO_WS_37",
	"WEAPONSET_CREATE_A_HERO_WS_38",
	"WEAPONSET_CREATE_A_HERO_WS_39",
	"WEAPONSET_CREATE_A_HERO_WS_40",
	"WEAPONSET_CREATE_A_HERO_WS_41",
	"WEAPONSET_CREATE_A_HERO_WS_42",
	"WEAPONSET_CREATE_A_HERO_WS_43",
	"WEAPONSET_CREATE_A_HERO_WS_44",
	"WEAPONSET_CREATE_A_HERO_WS_45",
	"WEAPONSET_CREATE_A_HERO_WS_46",
	"WEAPONSET_CREATE_A_HERO_WS_47",
	"WEAPONSET_CREATE_A_HERO_WS_48",
	"WEAPONSET_CREATE_A_HERO_WS_49",
	"WEAPONSET_CREATE_A_HERO_WS_50",
	"WEAPONSET_CREATE_A_HERO_WS_51",
	"WEAPONSET_CREATE_A_HERO_WS_52",
	"WEAPONSET_CREATE_A_HERO_WS_53",
	"WEAPONSET_CREATE_A_HERO_WS_54",
	"WEAPONSET_CREATE_A_HERO_WS_55",
	"WEAPONSET_CREATE_A_HERO_WS_56",
	"WEAPONSET_CREATE_A_HERO_WS_57",
	"WEAPONSET_CREATE_A_HERO_WS_58",
	"WEAPONSET_CREATE_A_HERO_WS_59",
	"WEAPONSET_CREATE_A_HERO_WS_60",
	"WEAPONSET_CREATE_A_HERO_WS_61",
	"WEAPONSET_CREATE_A_HERO_WS_62",
	"WEAPONSET_CREATE_A_HERO_WS_63",
	"WEAPONSET_CREATE_A_HERO_WS_64",
	nullptr
};
static_assert(ARRAY_SIZE(WeaponSetFlags::s_bitNameList) == WeaponSetFlags::NumBits + 1, "Incorrect array size");

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
static const char* const TheWeaponChoiceCriteriaNames[] =
{
	"PREFER_MOST_DAMAGE",
	"PREFER_LONGEST_RANGE",
	"PREFER_GRAB_OVER_DAMAGE",
	"PREFER_LEAST_MOVEMENT",
	"SELECT_AT_RANDOM",
	"USE_WEAPONSET_DEFAULT_CRITERIA",
	nullptr
};

void WeaponTemplateSet::clear()
{
	m_primarySourcesSpecified = false;
	m_secondarySelectionSpecified = false;
	m_isReloadTimeShared = false;
	m_isWeaponLockSharedAcrossSets = FALSE;
	m_readyStatusSharedWithinSet = FALSE;
	m_defaultWeaponChoiceCriteria = PREFER_MOST_DAMAGE;
	m_types.clear();
	for (int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		m_template[i] = nullptr;
		m_autoChooseMask[i] = 0xffffffff;
		CLEAR_KINDOFMASK(m_preferredAgainst[i]);
		CLEAR_KINDOFMASK(m_onlyAgainst[i]);
		m_onlyInCondition[i].clear();
	}
}

//-------------------------------------------------------------------------------------------------
Bool WeaponTemplateSet::hasAnyWeapons() const
{
	for (int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		if (m_template[i])
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::parseWeapon(INI* ini, void *instance, void * /*store*/, const void* userData)
{
	WeaponTemplateSet* self = (WeaponTemplateSet*)instance;
	WeaponSlotType wslot = (WeaponSlotType)INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames);
	INI::parseWeaponTemplate(ini, instance, &self->m_template[wslot], nullptr);
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::parseAutoChoose(INI* ini, void *instance, void * /*store*/, const void* userData)
{
	WeaponTemplateSet* self = (WeaponTemplateSet*)instance;
	WeaponSlotType wslot = (WeaponSlotType)INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames);
	INI::parseBitString32(ini, instance, &self->m_autoChooseMask[wslot], TheCommandSourceMaskNames);
	self->m_primarySourcesSpecified |= wslot == PRIMARY_WEAPON;
	self->m_secondarySelectionSpecified |= wslot == SECONDARY_WEAPON;
}

//-------------------------------------------------------------------------------------------------
void WeaponTemplateSet::parsePreferredAgainst(INI* ini, void *instance, void * /*store*/, const void* userData)
{
	WeaponTemplateSet* self = (WeaponTemplateSet*)instance;
	WeaponSlotType wslot = (WeaponSlotType)INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames);
	KindOfMaskType::parseFromINI(ini, instance, &self->m_preferredAgainst[wslot], nullptr);
	self->m_secondarySelectionSpecified |= wslot == SECONDARY_WEAPON;
}

void WeaponTemplateSet::parseOnlyAgainst(INI* ini, void* instance, void*, const void*)
{
	WeaponTemplateSet* self = static_cast<WeaponTemplateSet*>(instance);
	const WeaponSlotType slot = static_cast<WeaponSlotType>(INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames));
	KindOfMaskType::parseFromINI(ini, instance, &self->m_onlyAgainst[slot], nullptr);
	self->m_secondarySelectionSpecified |= slot == SECONDARY_WEAPON;
}

void WeaponTemplateSet::parseOnlyInCondition(INI* ini, void* instance, void*, const void*)
{
	WeaponTemplateSet* self = static_cast<WeaponTemplateSet*>(instance);
	const WeaponSlotType slot = static_cast<WeaponSlotType>(INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames));
	ModelConditionFlags::parseFromINI(ini, instance, &self->m_onlyInCondition[slot], nullptr);
	self->m_secondarySelectionSpecified |= slot == SECONDARY_WEAPON;
}

Bool WeaponTemplateSet::canTargetObject(WeaponSlotType slot, const Object* victim) const
{
	const KindOfMaskType& onlyAgainst = m_onlyAgainst[slot];
	return !KINDOFMASK_ANY_SET(onlyAgainst) || victim->isAnyKindOf(onlyAgainst);
}

void WeaponTemplateSet::parseWeaponTemplateSet( INI* ini, const ThingTemplate* tt )
{
	static const FieldParse myFieldParse[] =
	{
		{ "Conditions", WeaponSetFlags::parseFromINI, nullptr, offsetof( WeaponTemplateSet, m_types ) },
		{ "Weapon",	WeaponTemplateSet::parseWeapon,	nullptr, 0 },
		{ "AutoChooseSources",	WeaponTemplateSet::parseAutoChoose, nullptr, 0 },
		{ "PreferredAgainst", WeaponTemplateSet::parsePreferredAgainst, nullptr, 0 },
		{ "ShareWeaponReloadTime", INI::parseBool, nullptr, offsetof( WeaponTemplateSet, m_isReloadTimeShared ) },
		{ "WeaponLockSharedAcrossSets", INI::parseBool, nullptr, offsetof( WeaponTemplateSet, m_isWeaponLockSharedAcrossSets ) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	{
		static const FieldParse retailFields[] =
		{
			{ "OnlyAgainst", WeaponTemplateSet::parseOnlyAgainst, nullptr, 0 },
			{ "OnlyInCondition", WeaponTemplateSet::parseOnlyInCondition, nullptr, 0 },
			{ "DefaultWeaponChoiceCritera", INI::parseIndexList, TheWeaponChoiceCriteriaNames, offsetof(WeaponTemplateSet, m_defaultWeaponChoiceCriteria) },
			{ "ReadyStatusSharedWithinSet", INI::parseBool, nullptr, offsetof(WeaponTemplateSet, m_readyStatusSharedWithinSet) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		MultiIniFieldParse fieldParse;
		fieldParse.add(myFieldParse);
		fieldParse.add(retailFields);
		ini->initFromINIMulti(this, fieldParse);
	}
	const WeaponTemplate* primary = m_template[PRIMARY_WEAPON];
	const WeaponTemplate* secondary = m_template[SECONDARY_WEAPON];
	if (m_primarySourcesSpecified && !m_secondarySelectionSpecified && primary && secondary &&
		primary != secondary && primary->hasProjectileNuggets() && secondary->hasProjectileNuggets())
		m_autoChooseMask[SECONDARY_WEAPON] = 0;
	this->m_thingTemplate = tt;
}

//-------------------------------------------------------------------------------------------------
Bool WeaponTemplateSet::testWeaponSetFlag( WeaponSetType wst ) const
{
	return m_types.test( wst );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
WeaponSet::WeaponSet()
{
	m_curWeapon = PRIMARY_WEAPON;
	m_curWeaponLockedStatus = NOT_LOCKED;
	m_curWeaponTemplateSet = nullptr;
	m_filledWeaponSlotMask = 0;
	m_totalAntiMask = 0;
	m_totalDamageTypeMask.clear();
	m_hasPitchLimit = false;
	m_hasDamageWeapon = false;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		m_weapons[i] = nullptr;
}

//-------------------------------------------------------------------------------------------------
WeaponSet::~WeaponSet()
{
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		deleteInstance(m_weapons[i]);
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void WeaponSet::crc( Xfer *xfer )
{
	xfer->xferUnsignedInt(&m_generation);
}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: TheSuperHackers @tweak Upgrade damage type flags from integer to BitFlags for Generals.
	*    Zero Hour already had this at version 1.
	* 3: TheSuperHackers @bugfix bobtista 14/08/2026 Now serialize m_hasPitchLimit instead of m_hasDamageWeapon twice
	*/
// ------------------------------------------------------------------------------------------------
void WeaponSet::xfer( Xfer *xfer )
{
	// version
	const XferVersion legacyVersion = 1;
	const Bool extendedSlots = m_weapons[QUATERNARY_WEAPON] || m_weapons[QUINARY_WEAPON];
	XferVersion version = extendedSlots ? 4 : legacyVersion;
	xfer->xferVersion( &version, 4 );
	xfer->xferUnsignedInt(&m_generation);

	if (xfer->getXferMode() == XFER_LOAD)
	{
		AsciiString ttName;
		WeaponSetFlags wsFlags;

		xfer->xferAsciiString(&ttName);
		wsFlags.xfer( xfer );

		if (ttName.isEmpty())
		{
			m_curWeaponTemplateSet = nullptr;
		}
		else
		{
			const ThingTemplate* tt = TheThingFactory->findTemplate(ttName);
			if (tt == nullptr)
				throw INI_INVALID_DATA;

			// TheSuperHackers @fix bobtista 27/01/2026 Use the same final override as Object.
			tt = static_cast<const ThingTemplate*>(tt->getFinalOverride());

			m_curWeaponTemplateSet = tt->findWeaponTemplateSet(wsFlags);
			if (m_curWeaponTemplateSet == nullptr)
				throw INI_INVALID_DATA;
		}
	}
	else if (xfer->getXferMode() == XFER_SAVE)
	{
		AsciiString ttName;				// leave 'em empty in case we're null
		WeaponSetFlags wsFlags;
		if (m_curWeaponTemplateSet != nullptr)
		{
			const ThingTemplate* tt = m_curWeaponTemplateSet->friend_getThingTemplate();
			if (tt == nullptr)
				throw INI_INVALID_DATA;

			ttName = tt->getName();
			wsFlags = m_curWeaponTemplateSet->friend_getWeaponSetFlags();
		}
		xfer->xferAsciiString(&ttName);
		wsFlags.xfer( xfer );
	}

	const Int slotCount = version >= 4 ? WEAPONSLOT_COUNT : QUATERNARY_WEAPON;
	const Bool retailLoad = xfer->getXferMode() == XFER_LOAD;
	const Int slotsToVisit = retailLoad ? WEAPONSLOT_COUNT : slotCount;
	for (Int i = 0; i < slotsToVisit; ++i)
	{
		Bool hasWeaponInSlot = (m_weapons[i] != nullptr);
		if (i < slotCount)
			xfer->xferBool(&hasWeaponInSlot);
		else
			hasWeaponInSlot = FALSE;
		if (!hasWeaponInSlot && retailLoad)
		{
			deleteInstance(m_weapons[i]);
			m_weapons[i] = nullptr;
		}
		if (hasWeaponInSlot)
		{
			if (xfer->getXferMode() == XFER_LOAD && m_weapons[i] == nullptr)
			{
				const WeaponTemplate* wt = m_curWeaponTemplateSet->getNth((WeaponSlotType)i);
				if (wt==nullptr) {
					DEBUG_CRASH(("xfer backwards compatibility code - old save file??? jba."));
					wt = m_curWeaponTemplateSet->getNth((WeaponSlotType)0);
				}
				m_weapons[i] = TheWeaponStore->allocateNewWeapon(wt, (WeaponSlotType)i);
			}
			xfer->xferSnapshot(m_weapons[i]);
		}
	}
	xfer->xferUser(&m_curWeapon, sizeof(m_curWeapon));
	xfer->xferUser(&m_curWeaponLockedStatus, sizeof(m_curWeaponLockedStatus));
	xfer->xferUnsignedInt(&m_filledWeaponSlotMask);
	xfer->xferInt(&m_totalAntiMask);

	xfer->xferBool(version >= 3 ? &m_hasPitchLimit : &m_hasDamageWeapon);
	xfer->xferBool(&m_hasDamageWeapon);

	{
		m_totalDamageTypeMask.xfer(xfer);// BitSet has built in xfer
	}
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void WeaponSet::loadPostProcess()
{
	m_totalAntiMask = 0;
	for (const Weapon* weapon : m_weapons)
		if (weapon)
			m_totalAntiMask |= weapon->getAntiMask();
}

//-------------------------------------------------------------------------------------------------
void WeaponSet::updateWeaponSet(const Object* obj)
{
	const WeaponTemplateSet* set = obj->getTemplate()->findWeaponTemplateSet(obj->getWeaponSetFlags());
	DEBUG_ASSERTCRASH(set, ("findWeaponSet should never return null"));
	if (set && set != m_curWeaponTemplateSet)
	{
		if( ! set->isWeaponLockSharedAcrossSets() )
		{
			DEBUG_ASSERTLOG(!isCurWeaponLocked(), ("changing WeaponSet while Weapon is Locked... implicit unlock occurring!"));
			releaseWeaponLock(LOCKED_PERMANENTLY);	// release all locks. sorry!
			m_curWeapon = PRIMARY_WEAPON;
		}
		m_filledWeaponSlotMask = 0;
		m_totalAntiMask = 0;
		m_totalDamageTypeMask.clear();
		m_hasPitchLimit = false;
		m_hasDamageWeapon = false;
		for (Int i = WEAPONSLOT_COUNT - 1; i >= PRIMARY_WEAPON ; --i)
		{
			Weapon* replaced = m_weapons[i];
			m_weapons[i] = nullptr;

			if (set->getNth((WeaponSlotType)i))
			{
				m_weapons[i] = TheWeaponStore->allocateNewWeapon(set->getNth((WeaponSlotType)i), (WeaponSlotType)i);
				const Bool remembers = replaced && m_weapons[i]->remembersShotOf(*replaced, *obj, set->isSharedReloadTime());
				WeaponCadenceRules::loadAfterSetChange<Weapon>(*m_weapons[i], remembers ? replaced : nullptr,
					[obj](Weapon& weapon) { weapon.activate(obj); });
				m_filledWeaponSlotMask |= (1 << i);
				m_totalAntiMask |= m_weapons[i]->getAntiMask();
				m_totalDamageTypeMask.set(m_weapons[i]->getDamageType());
				if (m_weapons[i]->isPitchLimited())
					m_hasPitchLimit = true;
				if (m_weapons[i]->isDamageWeapon())
					m_hasDamageWeapon = true;

				// no, do NOT do this; always start with the cur weapon being primary, even if there is no primary
				// weapon. this is by design, to allow us to have units that have only "spell" weapons and no
				// "normal" weapons. (srj)
				// m_curWeapon = (WeaponSlotType)i;
			}
			if (replaced)
				replaced->retire();
		}
		++m_generation;
		m_curWeaponTemplateSet = set;
		//DEBUG_LOG(("WeaponSet::updateWeaponSet -- changed curweapon to %s",getCurWeapon()->getName().str()));
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ ModelConditionFlags WeaponSet::getModelConditionForWeaponSlot(WeaponSlotType wslot, WeaponSetConditionType a)
{
	static const ModelConditionFlagType Nothing[WEAPONSLOT_COUNT] = {
		MODELCONDITION_INVALID, MODELCONDITION_INVALID, MODELCONDITION_INVALID,
		MODELCONDITION_INVALID, MODELCONDITION_INVALID
	};
	static const ModelConditionFlagType Firing[WEAPONSLOT_COUNT] = {
		MODELCONDITION_FIRING_A,
		MODELCONDITION_FIRING_B,
		MODELCONDITION_FIRING_C,
		MODELCONDITION_FIRING_D,
		MODELCONDITION_FIRING_E
	};
	static const ModelConditionFlagType Betweening[WEAPONSLOT_COUNT] = {
		MODELCONDITION_BETWEEN_FIRING_SHOTS_A,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_C,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_D,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_E
	};
	static const ModelConditionFlagType Reloading[WEAPONSLOT_COUNT] = {
		MODELCONDITION_RELOADING_A,
		MODELCONDITION_RELOADING_B,
		MODELCONDITION_RELOADING_C,
		MODELCONDITION_RELOADING_D,
		MODELCONDITION_RELOADING_E
	};
	static const ModelConditionFlagType PreAttack[WEAPONSLOT_COUNT] = {
		MODELCONDITION_PREATTACK_A,
		MODELCONDITION_PREATTACK_B,
		MODELCONDITION_PREATTACK_C,
		MODELCONDITION_PREATTACK_D,
		MODELCONDITION_PREATTACK_E
	};
	static const ModelConditionFlagType* Lookup[WSF_COUNT] = {
		Nothing,
		Firing,
		Betweening,
		Reloading,
		PreAttack
	};

	ModelConditionFlags flags;	// defaults to all clear

	ModelConditionFlagType f = Lookup[a][wslot];
	if (f != MODELCONDITION_INVALID)
		flags.set(f);

	static const ModelConditionFlagType Using[WEAPONSLOT_COUNT] = {
		MODELCONDITION_USING_WEAPON_A,
		MODELCONDITION_USING_WEAPON_B,
		MODELCONDITION_USING_WEAPON_C,
		MODELCONDITION_USING_WEAPON_D,
		MODELCONDITION_USING_WEAPON_E
	};
	if (a != WSF_NONE)
		flags.set(Using[wslot]);

	{
		static const ModelConditionFlagType FiringOrPreAttack[WEAPONSLOT_COUNT] = {
			MODELCONDITION_FIRING_OR_PREATTACK_A,
			MODELCONDITION_FIRING_OR_PREATTACK_B,
			MODELCONDITION_FIRING_OR_PREATTACK_C,
			MODELCONDITION_FIRING_OR_PREATTACK_D,
			MODELCONDITION_FIRING_OR_PREATTACK_E
		};
		static const ModelConditionFlagType FiringOrReloading[WEAPONSLOT_COUNT] = {
			MODELCONDITION_FIRING_OR_RELOADING_A,
			MODELCONDITION_FIRING_OR_RELOADING_B,
			MODELCONDITION_FIRING_OR_RELOADING_C,
			MODELCONDITION_FIRING_OR_RELOADING_D,
			MODELCONDITION_FIRING_OR_RELOADING_E
		};
		if (a == WSF_FIRING || a == WSF_PREATTACK)
			flags.set(FiringOrPreAttack[wslot]);
		if (a == WSF_FIRING || a == WSF_RELOADING)
			flags.set(FiringOrReloading[wslot]);
	}

	return flags;
}

//-------------------------------------------------------------------------------------------------
static Int getVictimAntiMask(const Object* victim)
{
	if( victim->isKindOf( KINDOF_SMALL_MISSILE ) )
	{
		//All missiles are also projectiles!
		return WEAPON_ANTI_SMALL_MISSILE;
	}
	else if( victim->isKindOf( KINDOF_BALLISTIC_MISSILE ) )
	{
		return WEAPON_ANTI_BALLISTIC_MISSILE;
	}
	else if( victim->isKindOf( KINDOF_PROJECTILE ) )
	{
		return WEAPON_ANTI_PROJECTILE;
	}
	else if( victim->isKindOf( KINDOF_MINE ) || victim->isKindOf( KINDOF_DEMOTRAP ) )
	{
		return WEAPON_ANTI_MINE | WEAPON_ANTI_GROUND;
	}
	else if( victim->isAirborneTarget() )
	{
		if( victim->isKindOf( KINDOF_VEHICLE ) )
		{
			return WEAPON_ANTI_AIRBORNE_VEHICLE;
		}
		else if( victim->isKindOf( KINDOF_INFANTRY ) )
		{
			return WEAPON_ANTI_AIRBORNE_INFANTRY;
		}
		else if( victim->isKindOf( KINDOF_PARACHUTE ) )
		{
			return WEAPON_ANTI_PARACHUTE;
		}
		else if (victim->isKindOf(KINDOF_MONSTER))
		{
			return WEAPON_ANTI_AIRBORNE_MONSTER;
		}
		else if( !victim->isKindOf( KINDOF_UNATTACKABLE ) )
		{
			DEBUG_CRASH( ("Object %s is being targeted as airborne, but is not infantry, nor vehicle. Is this legit? -- tell Kris", victim->getTemplate()->getName().str() ) );
		}
		return 0;
	}
	else
	{
		return victim->isKindOf(KINDOF_STRUCTURE)
			? WEAPON_ANTI_STRUCTURE : WEAPON_ANTI_GROUND;
	}
}

//-------------------------------------------------------------------------------------------------
void WeaponSet::weaponSetOnWeaponBonusChange(const Object *source)
{
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		Weapon *weapon = m_weapons[ i ];
		if( weapon )
		{
			weapon->onWeaponBonusChange(source);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::isAnyWithinTargetPitch(const Object* obj, const Object* victim) const
{
	if (!m_hasPitchLimit)
		return true;

	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		const Weapon* weapon = m_weapons[ i ];
		if (weapon && weapon->isWithinTargetPitch(obj, victim))
		{
			return true;
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
CanAttackResult WeaponSet::getAbleToAttackSpecificObject( AbleToAttackType attackType, const Object* source, const Object* victim, CommandSourceType commandSource, WeaponSlotType specificSlot,
	KnockbackRules::TargetSearch search ) const
{

	// basic sanity checks.
	if (!source ||
			!victim ||
			source->isEffectivelyDead() ||
			victim->isEffectivelyDead() ||
			source->isDestroyed() ||
			victim->isDestroyed() ||
			victim == source)
		return ATTACKRESULT_NOT_POSSIBLE;

	Bool sameOwnerForceAttack = ((source->getControllingPlayer() == victim->getControllingPlayer()) && isForcedAttack(attackType));

// ----- examine VICTIM to determine legality of attack

	//
	// an "OBJECT_STATUS_MASKED" object is not really a valid target for attacking, this masked
	// status is an "override" that can be applied to objects that are otherwise totally
	// valid targets when we really really really don't want anything in the world
	// being able to attack stuff
	//
	if (victim->testStatus(OBJECT_STATUS_MASKED) || victim->testStatus(OBJECT_STATUS_UNATTACKABLE))
		return ATTACKRESULT_NOT_POSSIBLE;

	// And this is the KINDOF version, for things that aren't really game objects, but need to have "life"
	// so they can have lifetimeupdates and vision
	if (victim->isKindOf(KINDOF_UNATTACKABLE))
		return ATTACKRESULT_NOT_POSSIBLE;

	// this object is not currently auto-acquireable
	if (victim->testStatus(OBJECT_STATUS_NO_ATTACK_FROM_AI) && commandSource == CMD_FROM_AI)
		return ATTACKRESULT_NOT_POSSIBLE;

	if (const PhysicsBehavior* victimPhysics = victim->getPhysics();
		victimPhysics && KnockbackRules::skipsNewVictimInFlight(search, commandSource == CMD_FROM_AI,
			attackType == ATTACK_NEW_TARGET, victimPhysics->isInImpactFlight() != FALSE, false,
			search == KnockbackRules::TargetSearch::HordeFallback && HordeContain::isHordeMember(source)))
		return ATTACKRESULT_NOT_POSSIBLE;

  Bool allowStealthToPreventAttacks = TRUE;
	if (source->testStatus(OBJECT_STATUS_IGNORING_STEALTH) || sameOwnerForceAttack)
		allowStealthToPreventAttacks = FALSE;
  if( isForcedAttack( attackType ) && victim->isKindOf( KINDOF_DISGUISER ) )
  {
    // force-attack allows you to attack disguised things, which also happen to be stealthed.
    // since we normally disallow attacking stealthed things (even via force-fire), we check
    // for disguised and explicitly ignore stealth in that case
		if( victim->testStatus( OBJECT_STATUS_DISGUISED ) )
  	  allowStealthToPreventAttacks = FALSE;
  }

	// If an object is stealthed and hasn't been detected yet, then it is not a valid target to fire
	// on.
	if (allowStealthToPreventAttacks &&
				victim->testStatus(OBJECT_STATUS_STEALTHED) &&
				!victim->testStatus(OBJECT_STATUS_DETECTED))
	{
		if( !victim->isKindOf( KINDOF_DISGUISER ) )
		{
			return ATTACKRESULT_NOT_POSSIBLE;
		}
		else
		{
			//Exception case -- don't return false if we are a bomb truck disguised as an enemy vehicle.
			StealthUpdate *update = victim->getStealth();
			if( update && update->isDisguised() )
			{
				Player *ourPlayer = source->getControllingPlayer();
				Player *otherPlayer = ThePlayerList->getNthPlayer( update->getDisguisedPlayerIndex() );
				if( ourPlayer && otherPlayer )
				{
					if( ourPlayer->getRelationship( otherPlayer->getDefaultTeam() ) != ENEMIES )
					{
						//Our stealthed & undetected object is disguised as a unit not perceived to be our enemy.
						return ATTACKRESULT_NOT_POSSIBLE;
					}
				}
			}
		}
	}

	// If the victim is fully fogged or fully shrouded, then we cannot attack them
	// GS -- Shroud only applies in decision making to Player owned objects and when the source is not from script
	// SRJ -- ignore shroud checks if mode is CONTINUED and the target is immobile, since presumably
	// we know where it is (and it's not going anywhere); this prevents wonky behavior if you have planes attack
	// a deshrouded thing, which becomes reshrouded before they get there (basically the planes circle once in order
	// to deshroud it again, and get nailed by AA fire in the meantime)

	// GS -- Fog no longer prevents attacking at all.  it prevents targeting in findClosestEnemy.  Leaving this
	// here commented out to show that shroud should not be checked.
//  const Player* sourceController = source->getControllingPlayer();
//	if( sourceController
 //   && sourceController->getPlayerType() == PLAYER_HUMAN
//		&& commandSource != CMD_FROM_SCRIPT
//		&& !(isContinuedAttack(attackType) && victim->isKindOf(KINDOF_IMMOBILE))
//		&&  victim->getShroudedStatus(sourceController->getPlayerIndex()) >= OBJECTSHROUD_FOGGED
//		)
//	{
//		return ATTACKRESULT_NOT_POSSIBLE;
//	}

	//
	// At least one of the following must be true:
	//
	// -- victim is our enemy
	// -- victim is a Bridge Tower (they are always neutral)
	// -- victim is a non-allied Mine
	// -- attack mode is force attack
	//
	// if none of the above is true, we can't attack. sorry!
	//
	Relationship r = source->getRelationship(victim);
	if (victim->isKindOf(KINDOF_TREE) &&
		TheAI && TheAI->getAiData()->m_allowForestFires)
	{
		r = ENEMIES;
	}
	if (commandSource == CMD_FROM_AI && !isForcedAttack(attackType))
	{
		if (victim->isKindOf(KINDOF_INERT))
			return ATTACKRESULT_NOT_POSSIBLE;
		if (r == NEUTRAL && !victim->isKindOf(KINDOF_MINE) && !victim->testScriptStatusBit(OBJECT_STATUS_SCRIPT_TARGETABLE))
			return ATTACKRESULT_NOT_POSSIBLE;
	}
	if (r != ENEMIES &&
			!isForcedAttack(attackType) &&
// GS			!victim->isKindOf( KINDOF_BRIDGE_TOWER ) && // Repairing bridges cut 12/12/02, so attacking is too
			!(victim->isKindOf( KINDOF_MINE ) && r != ALLIES))
	{
		//Only reject this if the command is from a player. If scripts or AI order attacks, they don't
		//care about relationships (and fixes broken scripts).
		if( commandSource == CMD_FROM_PLAYER && (!victim->testScriptStatusBit( OBJECT_STATUS_SCRIPT_TARGETABLE ) || r == ALLIES) )
		{
			//Unless the object has a map property that sets it to be targetable (and not allied), then give up.
			return ATTACKRESULT_NOT_POSSIBLE;
		}
	}

	// if the victim is contained within an enclosing container, it cannot be attacked directly
	const Object* victimsContainer = victim->getContainedBy();
	if (victimsContainer != nullptr && victimsContainer->getContain()->isEnclosingContainerFor(victim) == TRUE)
	{
		return ATTACKRESULT_NOT_POSSIBLE;
	}

	// check if the container has an apparent controller, that controller must be an enemy
	// (unless this is a force-attack)
	if (!isForcedAttack(attackType))
	{
		const ContainModuleInterface* victimContain = victim->getContain();
		if (victimContain)
		{
			const Player* victimApparentController = victimContain->getApparentControllingPlayer(source->getControllingPlayer());
			if (victimApparentController && source->getTeam()->getRelationship(victimApparentController->getDefaultTeam()) != ENEMIES)
			{
				//Only reject this if the command is from a player. If scripts or AI order attacks, they don't
				//care about relationships (and fixes broken scripts).
				if( commandSource == CMD_FROM_PLAYER && (!victim->testScriptStatusBit( OBJECT_STATUS_SCRIPT_TARGETABLE ) || r == ALLIES) )
				{
					//Unless the object has a map property that sets it to be targetable (and not allied), then give up.
					return ATTACKRESULT_NOT_POSSIBLE;
				}
			}
		}
	}

	//Check if the shot itself is valid!
	return getAbleToUseWeaponAgainstTarget( attackType, source, victim, victim->getPosition(), commandSource, specificSlot );
}

static Bool canUsePositionWeapon(const Weapon* weapon)
{
	return weapon && weapon->getTemplate()->canFireWithoutVictim()
		&& (weapon->getStatus() != OUT_OF_AMMO || weapon->getAutoReloadsClip());
}

CanAttackResult WeaponSet::getAbleToUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *source, const Object *victim, const Coord3D *pos, CommandSourceType commandSource, WeaponSlotType specificSlot ) const
{

	//First determine if we are attacking an object or the ground and get the
	//appropriate weapon anti mask.
	WeaponAntiMaskType targetAntiMask;
	if( victim )
	{
		//Attacking a specific object -- get the victim's anti weapon mask!
		targetAntiMask = (WeaponAntiMaskType)getVictimAntiMask( victim );

		//Make sure that the pos matches the victim!
		pos = victim->getPosition();
	}
	else
	{
		//Attacking the ground so this is obvious.
		targetAntiMask = WEAPON_ANTI_GROUND;
	}

	const Bool retailPositionAttack = !victim;
	const WeaponSlotType lockedSlot = isCurWeaponLocked() ? m_curWeapon : specificSlot;
	const auto permitsWeapon = [&](WeaponSlotType slot, const Weapon* weapon)
	{
		if (retailPositionAttack)
			return lockedSlot == static_cast<WeaponSlotType>(-1) ? canUsePositionWeapon(weapon) : slot == lockedSlot;
		if (lockedSlot == static_cast<WeaponSlotType>(-1))
		{
			if (!(m_curWeaponTemplateSet->getNthCommandSourceMask(slot) & (1u << commandSource)))
				return false;
		}
		else if (slot != lockedSlot)
		{
			return false;
		}
		const ModelConditionFlags& onlyInCondition = m_curWeaponTemplateSet->getNthOnlyInCondition(slot);
		if (onlyInCondition.any() && !source->getLogicModelConditions().testForAll(onlyInCondition))
			return false;
		return (weapon->getAntiMask() & targetAntiMask) != 0
			&& !weapon->getTemplate()->isBombardType()
			&& m_curWeaponTemplateSet->canTargetObject(slot, victim)
			&& weapon->isWithinTargetPitch(source, victim);
	};

	// Special Case test for turreted weapons on buildings... since they cannot move, they must be within range of target
	//Kris: Actually -- let's just do this for all immobile objects. If we can give it orders to attack, then we must check
	// the range anyways. This will also fix stinger soldiers.
	//Kris: ***NOTE*** KINDOF_SPAWNS_ARE_THE_WEAPONS was added here because initially I tried to get this to work by
	//      making stinger soldiers immobile. However, doing so prevents them from attacking because they can't turn without
	//      a locomotor! In anycase, the stinger site when ordered to attack will pass the spawn member closest to the target
	//      to this function for evaluation in it's place. So to get that code into this area, giving it the kindof bit will
	//      accomplish that. This is fine because only these two units have this set. Should that change in the future, this
	//      will need re-evaluation (can be solved with a new kindof).
	//
	// srj sez: contained soldiers are a lot like turrets in this sense. they should only attempt to acquire targets
	// within range, even if their container is mobile. otherwise they end up resetting their mood-check
	// times in odd ways in some cases. hence the getContainedBy() check.
	//Kris: Dec 28 -- Now we're testing this for ALL objects, but we only abort if the object is immobile. We'll use the
	//		  information later to determine if the unit must move before firing (cursor reasons).
	Bool withinAttackRange = FALSE;
	const Object *containedBy = source->getContainedBy();
	Bool hasAWeaponInRange = FALSE;
	Bool hasAWeapon				 = FALSE;
	const Int rangeSlotCount = WEAPONSLOT_COUNT;
	for (Int slot = 0; slot < rangeSlotCount; ++slot)
	{
		const WeaponSlotType rangeSlot = static_cast<WeaponSlotType>(slot);
		Weapon *weaponToTestForRange = m_weapons[rangeSlot];
		if (weaponToTestForRange && permitsWeapon(rangeSlot, weaponToTestForRange))
		{
			hasAWeapon = TRUE;
			if (!retailPositionAttack && (m_totalAntiMask & targetAntiMask) == 0)
				continue;

			Bool handled = FALSE;
			ContainModuleInterface *contain = containedBy ? containedBy->getContain() : nullptr;
			if( contain && contain->isGarrisonable() && contain->isEnclosingContainerFor( source ))
			{
				// non enclosing garrison containers do not use firepoints. Lorenzen, 6/11/03
				//For contained things, we need to fake-move objects to the best garrison point in order
				//to get precise range checks.
				Coord3D targetPos = *pos;
				Coord3D goalPos;
				if( contain->calcBestGarrisonPosition( &goalPos, &targetPos) )
				{
					withinAttackRange = weaponToTestForRange->isSourceObjectWithGoalPositionWithinAttackRange( source, &goalPos, victim, &targetPos );
					handled = TRUE;
				}
			}
			else if( victim )
				withinAttackRange = weaponToTestForRange->isWithinAttackRange( source, victim );
			else
				withinAttackRange = weaponToTestForRange->isWithinAttackRange( source, pos );
			if( withinAttackRange )
			{
				hasAWeaponInRange = TRUE;
				break;
			}
			if (retailPositionAttack)
				break;
		}
	}

	if( source->isKindOf( KINDOF_IMMOBILE ) || source->isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ) || (containedBy && !containedBy->getContain()->isHordeContain()) )
	{
		if ( hasAWeapon && !hasAWeaponInRange && attackType != ATTACK_TUNNEL_NETWORK_GUARD )
			return ATTACKRESULT_INVALID_SHOT;

	}

	CanAttackResult okResult = withinAttackRange ? ATTACKRESULT_POSSIBLE : ATTACKRESULT_POSSIBLE_AFTER_MOVING;


// ----- things we examine about SOURCE to determine legality of attack

	if (retailPositionAttack && hasAWeapon)
		return okResult;

	if (!retailPositionAttack && hasAnyDamageWeapon())
	{
		if ((m_totalAntiMask & targetAntiMask) == 0)
			return ATTACKRESULT_INVALID_SHOT;

		//If we don't have a victim, we are force attacking a position. Because
		//of the weapon mask check preceding this, the attack is possible!
		if( !victim )
			return okResult;

		if (!isAnyWithinTargetPitch(source, victim))
			return ATTACKRESULT_INVALID_SHOT;

		Int first, last;
		if( isCurWeaponLocked() )
		{
			first = m_curWeapon;
			last = m_curWeapon;
		}
		else if( specificSlot != (WeaponSlotType)-1 )
		{
			first = specificSlot;
			last = specificSlot;
		}
		else
		{
			first = WEAPONSLOT_COUNT - 1;
			last = PRIMARY_WEAPON;
		}

		//Check each weapon, until we find one that can do damage (or fail)
		for( Int i = first; i >= last ; --i )
		{
			Weapon *weapon = m_weapons[ i ];
			if (weapon && permitsWeapon(static_cast<WeaponSlotType>(i), weapon) && weapon->estimateWeaponDamage(source, victim))
			{
				//Kris: Aug 22, 2003
				//Surgical fix so Jarmen Kell doesn't get a targeting cursor on enemy vehicles unless he is in snipe mode.
				if( weapon->getDamageType() == DAMAGE_KILLPILOT && source->isKindOf( KINDOF_HERO ) && m_curWeapon == PRIMARY_WEAPON && specificSlot == (WeaponSlotType)-1 )
				{
					continue;
				}

				return okResult;
			}
		}
	}

	// Do a check to see if we have an occupied container (garrisoned building, transport that allows passengers to fire).
	ContainModuleInterface *contain = source->getContain();
	if (contain && contain->isPassengerAllowedToFire())
	{
		// Loop through each member and if just one of them can attack the specific target, then
		// we are good to go!
		const ContainedItemsList* items = contain->getContainedItemsList();
		if (items)
		{
			for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
			{
				Object* garrisonedMember = *it;
				if( garrisonedMember->isAbleToAttack() )
				{
					CanAttackResult result = garrisonedMember->getAbleToUseWeaponAgainstTarget( attackType, victim, pos, commandSource );
					if( result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING )
					{
						return result;
					}
				}
			}
		}
	}


	// Do a check to see if we have a hive object that has slaved objects.
	SpawnBehaviorInterface* spawnInterface = source->getSpawnBehaviorInterface();
	if( spawnInterface &&
		spawnInterface->getCanAnySlavesUseWeaponAgainstTarget( attackType, victim, pos, commandSource ) == ATTACKRESULT_POSSIBLE )
	{

// srj sez: this bit is intended to fix the situation where you have a stinger site
// selected and get the "attack if I move" cursor against an enemy. since the stinger site can't
// move or fire, you shouldn't really EVER get this cursor for it. and since we just verified above
// that our slaves (the soldiers) can attack correctly, just nork it.
		if (source->isKindOf( KINDOF_IMMOBILE ) &&
				source->isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ) &&
				okResult == ATTACKRESULT_POSSIBLE_AFTER_MOVING)
			okResult = ATTACKRESULT_POSSIBLE;

		return okResult;
	}

	// Oh well... guess not!
	return ATTACKRESULT_INVALID_SHOT;
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::chooseBestWeaponForTarget(const Object* obj, const Object* victim, WeaponChoiceCriteria criteria, CommandSourceType cmdSource)
{
	/*
		1) The first criteria is weapon fitness.  If the object has two weapons that can fire concurrently,
			find the set of weapons that can hit the given target.  If two weapons can hit the given target,
		2) Figure potential damage. If both weapons have the same potential damage (should never happen) then,
		3) Pick one.

		Another consideration is reloading.  A weapon that is not ready to fire right this moment should
		never be returned if there is another weapon that could be fired.  Readiness trumps Criteria.

		Note that this will never result in being locked into a wrong choice (ie "If only I had waited one
		more frame, I would have gotten the better weapon") because the AI is recomputing this choice
		every frame.  Picture a tank with a slow reloading missile and a fast low damage gun.  This function
		will choose the missile, then choose the gun, then want to choose the missile until the gun reloads,
		then choose the gun and go back to wanting to choose the missile, etc
	*/

	if( isCurWeaponLocked() || WeaponCadenceRules::keepWeaponForReload(getCurWeapon(), TheGameLogic->getFrame()) )
		return TRUE;

	Bool sharedBusy = FALSE;
	if (criteria == USE_WEAPONSET_DEFAULT_CRITERIA)
	{
		criteria = m_curWeaponTemplateSet
			? m_curWeaponTemplateSet->getDefaultWeaponChoiceCriteria()
			: PREFER_MOST_DAMAGE;
	}
	if (m_curWeaponTemplateSet && m_curWeaponTemplateSet->isReadyStatusSharedWithinSet())
	{
		Bool anyNotReady = FALSE;
		for (Int i = PRIMARY_WEAPON; i < WEAPONSLOT_COUNT; ++i)
		{
			if (m_weapons[i] && m_weapons[i]->getStatus() != READY_TO_FIRE)
			{
				anyNotReady = TRUE;
				break;
			}
		}
		sharedBusy = WeaponSlotSelectionRules::shouldHoldWeaponSetForSharedReadyStatus(true, anyNotReady != FALSE);
	}
	if (victim == nullptr)
	{
		for (Int i = PRIMARY_WEAPON; i < WEAPONSLOT_COUNT; ++i)
		{
			if (canUsePositionWeapon(m_weapons[i]))
			{
				m_curWeapon = static_cast<WeaponSlotType>(i);
				return TRUE;
			}
		}
		return FALSE;
	}

	Bool found = FALSE;				// A Ready weapon has been found
	Bool foundBackup = FALSE;	// An unready, but valid weapon has been found

	Real longestRange = 0.0f;
	Real bestDamage = 0.0f;
	Real longestRangeBackup = 0.0f;
	Real bestDamageBackup = 0.0f;
	std::vector<WeaponSlotSelectionRules::SlotEvaluation> retailCandidates;
	retailCandidates.reserve(WEAPONSLOT_COUNT);

	WeaponSlotType currentDecision = PRIMARY_WEAPON;
	WeaponSlotType currentDecisionBackup = PRIMARY_WEAPON;

	const Bool useTargetReach = std::any_of(m_weapons, m_weapons + WEAPONSLOT_COUNT, [](const Weapon* weapon) {
		return weapon && weapon->getTemplate()->hasHeightRangeBonus();
	});
	const auto targetReach = useTargetReach ? WeaponTemplate::getTargetReach(obj, victim) : WeaponTemplate::TargetReach{};
	const auto selectionSource = WeaponSlotSelectionRules::automaticSelectionSource(
		HordeContain::isHordeMember(obj), cmdSource, CMD_FROM_AI);

	// go backwards, so that in the event of ties, the primary weapon is preferred
	for (Int i = WEAPONSLOT_COUNT - 1; i >= PRIMARY_WEAPON ; --i)
	{
		/*
			First: eliminate the weapons that cannot be used.
		*/

		// no weapon in this slot.
		if (!m_weapons[i])
			continue;

		// weapon not allowed to be specified via this command source.
		CommandSourceMask okSrcs = m_curWeaponTemplateSet->getNthCommandSourceMask((WeaponSlotType)i);
		if ((okSrcs & (1u << selectionSource)) == 0)
			continue;

		Weapon* weapon = m_weapons[i];
		if (weapon == nullptr)
			continue;
		if ((weapon->getTemplate()->isBombardType()
			|| !m_curWeaponTemplateSet->canTargetObject(static_cast<WeaponSlotType>(i), victim)))
			continue;

		// No bad wrong!  Being out of range does not mean this weapon can not affect the target!
		// weapon out of range.
//		if (!weapon->isWithinAttackRange(obj, victim))
//			continue;

		// weapon out of ammo.
		if (weapon->getStatus() == OUT_OF_AMMO && !weapon->getAutoReloadsClip())
			continue;

		// weapon not allowed to target this kind of thing.
		if (!(weapon->getAntiMask() & getVictimAntiMask(victim)))
			continue;

		if (!weapon->isWithinTargetPitch(obj, victim))
			continue;

		if (!weapon->getTemplate()->hasRequiredProjectile(obj))
			continue;

		Real damage = weapon->estimateWeaponDamage(obj, victim);
		Real attackRange = weapon->getAttackRange(obj, useTargetReach ? &targetReach.position : victim->getPosition());
		const WeaponStatus status = weapon->getStatus();
		Bool weaponIsReady = status == READY_TO_FIRE || (status == PRE_ATTACK);

		const AIUpdateInterface* ai = obj->getAI();
		if (ai && ai->isWeaponSlotOnTurretAndAimingAtTarget((WeaponSlotType)i, victim))
			weaponIsReady = false;

		if (damage <= 0.0f && weapon->getDamageType() != DAMAGE_UNRESISTABLE)
			continue;
		{
			const Real randomRoll = GameLogicRandomValueReal(0.0f, 1.0f);
			const Coord3D* objPos = obj->getPosition();
			const Coord3D* victimPos = victim->getPosition();
			const Real dx = objPos->x - victimPos->x;
			const Real dy = objPos->y - victimPos->y;
			const Real dz = objPos->z - victimPos->z;
			const Real distance = WWMath::SqrtfOrigin(useTargetReach ? targetReach.distanceSquared : dx * dx + dy * dy + dz * dz);

			const KindOfMaskType& preferredAgainst = m_curWeaponTemplateSet->getNthPreferredAgainstMask((WeaponSlotType)i);
			const Bool preferredMatch = KINDOFMASK_ANY_SET(preferredAgainst) &&
				victim->isAnyKindOf(preferredAgainst);

			const ModelConditionFlags& onlyInCondition = m_curWeaponTemplateSet->getNthOnlyInCondition((WeaponSlotType)i);
			const Bool hasOnlyInCondition = onlyInCondition.any();
			const Bool onlyInConditionMatched = hasOnlyInCondition &&
				obj->getLogicModelConditions().testForAll(onlyInCondition);

			WeaponSlotSelectionRules::SlotCandidateInput candidate;
			candidate.slot = i;
			candidate.damage = damage > 0.0f ? 1.0f : 0.0f;
			candidate.attackRange = attackRange;
			candidate.minRange = weapon->getTemplate()->getMinimumAttackRange();
			candidate.distance = distance;
			candidate.randomRoll = randomRoll;
			candidate.isMeleeOrContact = weapon->isContactWeapon();
			candidate.baseReady = weaponIsReady != FALSE;
			candidate.outOfAmmo = status == OUT_OF_AMMO;
			candidate.onlyAgainstMatch = KINDOFMASK_ANY_SET(m_curWeaponTemplateSet->getNthOnlyAgainstMask((WeaponSlotType)i)) != FALSE;
			candidate.preferredMatch = preferredMatch != FALSE;
			candidate.hasOnlyInCondition = hasOnlyInCondition != FALSE;
			candidate.onlyInConditionMatched = onlyInConditionMatched != FALSE;
			auto evaluated = WeaponSlotSelectionRules::evaluateSlotCandidate(candidate);
			WeaponSlotSelectionRules::applyMovement(evaluated, weaponIsReady != FALSE, weapon->canFireInCurrentMovement(obj));
			evaluated.canGrab = criteria == PREFER_GRAB_OVER_DAMAGE && !evaluated.disqualified &&
				weapon->getTemplate()->canGrabTarget(obj, victim);
			retailCandidates.push_back(evaluated);
			if (evaluated.canGrab && !sharedBusy)
				break;
			continue;
		}

		const KindOfMaskType& preferredAgainst = m_curWeaponTemplateSet->getNthPreferredAgainstMask((WeaponSlotType)i);
		if (KINDOFMASK_ANY_SET(preferredAgainst) &&
			victim->isKindOfMulti(preferredAgainst, KINDOFMASK_NONE))
		{
			damage = 1e10f;
			attackRange = 1e10f;
			weaponIsReady = (weapon->getStatus() != OUT_OF_AMMO);
		}

		switch (criteria)
		{
			case PREFER_MOST_DAMAGE:
			case PREFER_GRAB_OVER_DAMAGE:
				if( !weaponIsReady )
				{
					if (damage >= bestDamageBackup)
					{
						bestDamageBackup = damage;
						currentDecisionBackup = (WeaponSlotType)i;
						foundBackup = true;
					}
				}
				else
				{
					if (damage >= bestDamage)
					{
						bestDamage = damage;
						currentDecision = (WeaponSlotType)i;
						found = true;
					}
				}
				break;
			case PREFER_LONGEST_RANGE:
				{
					if( !weaponIsReady )
					{
						if (attackRange > longestRangeBackup)
						{
							longestRangeBackup = attackRange;
							currentDecisionBackup = (WeaponSlotType)i;
							foundBackup = true;
						}
					}
					else
					{
						if (attackRange > longestRange)
						{
							longestRange = attackRange;
							currentDecision = (WeaponSlotType)i;
							found = true;
						}
					}
				}
				break;
			default:
				break;
		}
	}

	{
		Int selected = WeaponSlotSelectionRules::selectBestSlotWithSharedReady(
			retailCandidates,
			static_cast<WeaponSlotSelectionRules::Criteria>(criteria),
			static_cast<int>(m_curWeapon),
			sharedBusy != FALSE);
		if (!sharedBusy && selected == QUINARY_WEAPON && retailCandidates.size() > 1 &&
			obj->isKindOf(KINDOF_ARCHER) && obj->getContainedBy() &&
			WeaponSlotSelectionRules::usesDefaultHordeBow(getNthCommandSourceMask(PRIMARY_WEAPON),
				getNthCommandSourceMask(QUINARY_WEAPON), (1u << CMD_FROM_PLAYER) | (1u << CMD_FROM_SCRIPT)))
		{
			const auto* horde = dynamic_cast<const HordeAIUpdate*>(obj->getContainedBy()->getAI());
			if (horde && horde->rangedAttackSlot(victim, cmdSource) == PRIMARY_WEAPON)
				selected = WeaponSlotSelectionRules::selectHordeAttackSlot(retailCandidates, PRIMARY_WEAPON, selected);
		}
		if (selected >= PRIMARY_WEAPON && selected < WEAPONSLOT_COUNT)
		{
			m_curWeapon = static_cast<WeaponSlotType>(selected);
			found = TRUE;
		}
		else
		{
			found = FALSE;
		}
	}

	//DEBUG_LOG(("WeaponSet::chooseBestWeaponForTarget -- changed curweapon to %s",getCurWeapon()->getName().str()));

	return found;
}

Bool WeaponSet::hasCurrentWeaponOnlyInCondition() const
{
	if (!m_curWeaponTemplateSet || m_curWeapon < PRIMARY_WEAPON || m_curWeapon >= WEAPONSLOT_COUNT)
		return FALSE;
	return m_curWeaponTemplateSet->getNthOnlyInCondition(m_curWeapon).any();
}


//-------------------------------------------------------------------------------------------------
void WeaponSet::reloadAllAmmo(const Object *obj, Bool now)
{
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		Weapon* weapon = m_weapons[i];
		if (weapon != nullptr)
		{
			if (now)
				weapon->loadAmmoNow(obj);
			else
				weapon->reloadAmmo(obj);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::isHoldingMovementForReload(UnsignedInt frame) const
{
	for (const Weapon* weapon : m_weapons)
		if (weapon && weapon->isHoldingMovementForReload(frame))
			return TRUE;
	return FALSE;
}

Bool WeaponSet::isHoldingForFirstReload(UnsignedInt frame) const
{
	for (const Weapon* weapon : m_weapons)
		if (weapon && weapon->isHoldingForFirstReload(frame))
			return TRUE;
	return FALSE;
}

Bool WeaponSet::isOutOfAmmo() const
{
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		const Weapon* weapon = m_weapons[i];
		if (weapon == nullptr)
			continue;
		if (weapon->getStatus() != OUT_OF_AMMO)
		{
			return false;
		}
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
const Weapon* WeaponSet::findAmmoPipShowingWeapon() const
{
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		const Weapon *weapon = m_weapons[ i ];
		if (weapon && weapon->isShowsAmmoPips())
		{
			return weapon;
		}
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Weapon* WeaponSet::findWaypointFollowingCapableWeapon()
{
	for( Int i = WEAPONSLOT_COUNT - 1; i >= PRIMARY_WEAPON; i-- )
	{
		if( m_weapons[i] && m_weapons[i]->isCapableOfFollowingWaypoint() )
		{
			return m_weapons[i];
		}
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt WeaponSet::getMostPercentReadyToFireAnyWeapon() const
{
	UnsignedInt mostReady = 0;
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		if( m_weapons[ i ] )
		{
			UnsignedInt percentage = (UnsignedInt)(m_weapons[ i ]->getPercentReadyToFire() * 100.0f);
			if( percentage > mostReady )
			{
				mostReady = percentage;
			}
			if( mostReady >= 100 )
			{
				return mostReady;
			}
		}
	}
	return mostReady;
}

//-------------------------------------------------------------------------------------------------
// A special type of command demands that you use this (normally unchooseable) weapon
// until told otherwise.
Bool WeaponSet::setWeaponLock( WeaponSlotType weaponSlot, WeaponLockType lockType )
{
	if (lockType == NOT_LOCKED)
	{
		DEBUG_CRASH(("calling setWeaponLock with NOT_LOCKED, so I am doing nothing... did you mean to use releaseWeaponLock()?"));
		return false;
	}

	// Verify the asked for weapon exists , choose it, and then lock it as chosen until unlocked
	// the old code was just plain wrong. (look at it in perforce and you'll see...)
	if (m_weapons[weaponSlot] != nullptr)
	{
		if( lockType == LOCKED_PERMANENTLY )
		{
			if (weaponSlot != m_curWeapon && getCurWeapon())
				m_weapons[weaponSlot]->inheritSharedTimer(*getCurWeapon());
			m_curWeapon = weaponSlot;
			m_curWeaponLockedStatus = lockType;
			//DEBUG_LOG(("WeaponSet::setWeaponLock permanently -- changed curweapon to %s",getCurWeapon()->getName().str()));
		}
		else if( lockType == LOCKED_TEMPORARILY && m_curWeaponLockedStatus != LOCKED_PERMANENTLY )
		{
			m_curWeapon = weaponSlot;
			m_curWeaponLockedStatus = lockType;
			//DEBUG_LOG(("WeaponSet::setWeaponLock temporarily -- changed curweapon to %s",getCurWeapon()->getName().str()));
		}

		return true;
	}

	DEBUG_CRASH(("setWeaponLock: weapon %d not found (missing an upgrade?)", (Int)weaponSlot));
	return false;
}

//-------------------------------------------------------------------------------------------------
// Either we have successfully fired a full clip of our special attack, or we have switched
// weaponsets entirely, or any Player issued command besides special attack has been given.
void WeaponSet::releaseWeaponLock(WeaponLockType lockType)
{
	if( m_curWeaponLockedStatus == NOT_LOCKED )
		return;// Nothing to do

	if (lockType == LOCKED_PERMANENTLY)
	{
		// all locks released.
		m_curWeaponLockedStatus = NOT_LOCKED;
	}
	else if (lockType == LOCKED_TEMPORARILY)
	{
		// only unlocked if the current lock is temporary.
		if (m_curWeaponLockedStatus == LOCKED_TEMPORARILY)
			m_curWeaponLockedStatus = NOT_LOCKED;
	}
	else
	{
		DEBUG_CRASH(("calling releaseWeaponLock with NOT_LOCKED makes no sense. why did you do this?"));
	}
}

//-------------------------------------------------------------------------------------------------
Weapon* WeaponSet::getWeaponInWeaponSlot(WeaponSlotType wslot) const
{
	return m_weapons[wslot];
}

//-------------------------------------------------------------------------------------------------
	//When an AIAttackState is over, it needs to clean up any weapons that might be in leech range mode
	//or else those weapons will have unlimited range!
void WeaponSet::clearLeechRangeModeForAllWeapons()
{
	for( Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
	{
		Weapon* weapon = m_weapons[ i ];
		if( weapon )
		{
			//Just clear the leech range active flag.
			weapon->setLeechRangeActive( FALSE );
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool WeaponSet::isSharedReloadTime() const
{
	if (m_curWeaponTemplateSet)
		return m_curWeaponTemplateSet->isSharedReloadTime();
	return false;
}

