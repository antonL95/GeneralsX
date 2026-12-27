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

// AI.cpp
// The Artificial Intelligence system
// Author: Michael S. Booth, November 2000
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <limits>

#include "Common/CRCDebug.h"
#include "Common/GameState.h"
#include "Common/INI.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"

#include "GameLogic/AI.h"
#include "GameLogic/AISkirmishPlayer.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TargetScanPrefetch.h"
#include "GameLogic/Module/AIUpdate.h"
#include "Common/HordeEngagement.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/GeometryUpgrade.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/RetailLogicBenchmark.h"
#include "GameLogic/RetailSkirmishAttackRules.h"
#include "GameLogic/Weapon.h"
#include "Common/HordeFormation.h"

extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);


///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE CLASS ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
void TAiData::addSideInfo(AISideInfo *infoToAdd)
{
	infoToAdd->m_next = m_sideInfo;
	m_sideInfo = infoToAdd;
}

void TAiData::addFactionBuildList(AISideBuildList *buildList)
{

	AISideBuildList *info = m_sideBuildLists;
	while (info) {
		if (buildList->m_side == info->m_side) {
			deleteInstance(info->m_buildList);
			info->m_buildList = buildList->m_buildList;
			buildList->m_buildList = nullptr;
			buildList->m_next = nullptr;
			deleteInstance(buildList);
			return;
		}
		info = info->m_next;
	}
	buildList->m_next = m_sideBuildLists;
	m_sideBuildLists = buildList;
}

TAiData::~TAiData()
{
	AISideInfo *info = m_sideInfo;
	m_sideInfo = nullptr;
	while (info) {
		AISideInfo *cur = info;
		info = info->m_next;
		deleteInstance(cur);
	}

	AISideBuildList *build = m_sideBuildLists;
	m_sideBuildLists = nullptr;
	while (build) {
		AISideBuildList *cur = build;
		build = build->m_next;
		deleteInstance(cur);
	}

}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE CLASS ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
AISideBuildList::AISideBuildList( AsciiString side ) :
	m_side(side),
	m_buildList(nullptr),
	m_next(nullptr)
{
}

AISideBuildList::~AISideBuildList()
{
	deleteInstance(m_buildList); // note - deletes all in the list.
	m_buildList = nullptr;
}

void AISideBuildList::addInfo(BuildListInfo *info)
{
	// Add to the end of the list.
	if (m_buildList == nullptr) {
		m_buildList = info;
	} else {
		BuildListInfo *cur = m_buildList;
		while (cur && cur->getNext()) {
			cur = cur->getNext();
		}
		DEBUG_ASSERTCRASH(cur && cur->getNext()==nullptr, ("Logic error."));
		cur->setNextBuildList(info);
	}
	info->setNextBuildList(nullptr); // should be at the end of the list.
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
static void parseRetailAttackPriorityTarget(INI* ini, void*, void* store, const void*)
{
	const AsciiString target(ini->getNextToken());
	auto& targets = *static_cast<std::map<AsciiString, Int>*>(store);
	targets[target] = INI::scanInt(ini->getNextToken());
}

static void parseRetailAttackPriority(INI* ini, void* instance, void*, const void*)
{
	static const FieldParse fields[] = {
		{ "Default", INI::parseInt, nullptr, offsetof(TAiData::AttackPriorityDefinition, defaultPriority) },
		{ "Target", parseRetailAttackPriorityTarget, nullptr, offsetof(TAiData::AttackPriorityDefinition, targets) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	auto& data = *static_cast<TAiData*>(instance);
	auto& definition = data.m_attackPriorityDefinitions[AsciiString(ini->getNextToken())];
	definition.targets.clear();
	ini->initFromINI(&definition, fields);
}

static const FieldParse TheAIFieldParseTable[] =
{

	{ "StructureSeconds",				INI::parseReal,nullptr,		offsetof( TAiData, m_structureSeconds ) },
	{ "TeamSeconds",						INI::parseReal,nullptr,		offsetof( TAiData, m_teamSeconds ) },
	{ "Wealthy",								INI::parseInt,nullptr,			offsetof( TAiData, m_resourcesWealthy ) },
	{ "Poor",										INI::parseInt,nullptr,		  offsetof( TAiData, m_resourcesPoor ) },
	{ "ForceIdleMSEC",					INI::parseDurationUnsignedInt,nullptr,offsetof( TAiData, m_forceIdleFramesCount )	},
	{ "StructuresWealthyRate",	INI::parseReal,nullptr,		offsetof( TAiData, m_structuresWealthyMod ) },
	{ "TeamsWealthyRate",				INI::parseReal,nullptr,		offsetof( TAiData, m_teamWealthyMod ) },
	{ "StructuresPoorRate",			INI::parseReal,nullptr,		offsetof( TAiData, m_structuresPoorMod ) },
	{ "TeamsPoorRate",					INI::parseReal,nullptr,		offsetof( TAiData, m_teamPoorMod ) },
	{ "TeamResourcesToStart",		INI::parseReal,nullptr,		offsetof( TAiData, m_teamResourcesToBuild ) },
	{ "GuardInnerModifierAI",		INI::parseReal,nullptr,		offsetof( TAiData, m_guardInnerModifierAI ) },
	{ "GuardOuterModifierAI",		INI::parseReal,nullptr,		offsetof( TAiData, m_guardOuterModifierAI ) },
	{ "GuardInnerModifierHuman",INI::parseReal,nullptr,		offsetof( TAiData, m_guardInnerModifierHuman ) },
	{ "GuardOuterModifierHuman",INI::parseReal,nullptr,		offsetof( TAiData, m_guardOuterModifierHuman ) },
	{ "GuardChaseUnitsDuration",				INI::parseDurationUnsignedInt,nullptr,		offsetof( TAiData, m_guardChaseUnitFrames ) },
	{ "GuardEnemyScanRate",				INI::parseDurationUnsignedInt,nullptr,		offsetof( TAiData, m_guardEnemyScanRate ) },
	{ "GuardEnemyReturnScanRate",				INI::parseDurationUnsignedInt,nullptr,		offsetof( TAiData, m_guardEnemyReturnScanRate ) },
	{ "SkirmishGroupFudgeDistance",	INI::parseReal,nullptr,		offsetof( TAiData, m_skirmishGroupFudgeValue ) },

	{ "RepulsedDistance",				INI::parseReal,nullptr,		offsetof( TAiData, m_repulsedDistance ) },
	{ "EnableRepulsors",				INI::parseBool,nullptr,		offsetof( TAiData, m_enableRepulsors ) },

	{	"AlertRangeModifier",			INI::parseReal,nullptr,		offsetof( TAiData, m_alertRangeModifier)	},
	{	"AggressiveRangeModifier",INI::parseReal,nullptr,		offsetof( TAiData, m_aggressiveRangeModifier)	},

	{ "ForceSkirmishAI",				INI::parseBool,nullptr,		offsetof( TAiData, m_forceSkirmishAI ) },
	{ "RotateSkirmishBases",		INI::parseBool,nullptr,		offsetof( TAiData, m_rotateSkirmishBases ) },

	{ "AttackUsesLineOfSight",	INI::parseBool,nullptr,		offsetof( TAiData, m_attackUsesLineOfSight ) },
	{ "AttackIgnoreInsignificantBuildings",	INI::parseBool,nullptr,		offsetof( TAiData, m_attackIgnoreInsignificantBuildings ) },


	{ "AttackPriorityDistanceModifier", INI::parseReal,nullptr, offsetof( TAiData, m_attackPriorityDistanceModifier) },
	{ "AttackPriority", parseRetailAttackPriority, nullptr, 0 },
	{ "TameBeastTemplates", INI::parseAsciiStringVector, nullptr, offsetof( TAiData, m_tameBeastTemplates ) },
	{ "UseFormations", INI::parseBool, nullptr, offsetof(TAiData, m_useFormations) },
	{ "AttackMoveUsesFormations", INI::parseBool, nullptr, offsetof(TAiData, m_attackMoveUsesFormations) },
	{ "FormationEnemyDistance", INI::parseReal, nullptr, offsetof(TAiData, m_formationEnemyDistance) },
	{ "NarrowPassageScale", INI::parseReal, nullptr, offsetof(TAiData, m_narrowPassageScale) },
	{ "FormationColumns", INI::parseInt, nullptr, offsetof(TAiData, m_formationColumns) },
	{ "FormationColumnWidth", INI::parseReal, nullptr, offsetof(TAiData, m_formationColumnWidth) },
	{ "FormationRowDepth", INI::parseReal, nullptr, offsetof(TAiData, m_formationRowDepth) },
	{ "FormationSquadSpacing", INI::parseReal, nullptr, offsetof(TAiData, m_formationSquadSpacing) },
	{ "HordesWaitForHordes", INI::parseBool, nullptr, offsetof(TAiData, m_hordesWaitForHordes) },
	{ "AllowForestFires", INI::parseBool, nullptr, offsetof(TAiData, m_allowForestFires) },
	{ "UseLowLODTrees", INI::parseBool, nullptr, offsetof(TAiData, m_useLowLodTrees) },
	{ "LowLodTreeScale", INI::parseReal, nullptr, offsetof(TAiData, m_lowLodTreeScale) },
	{ "LowLodTreeName", INI::parseAsciiString, nullptr, offsetof(TAiData, m_lowLodTreeName) },
	{ "LowLodTreeNameNoGrab", INI::parseAsciiString, nullptr, offsetof(TAiData, m_lowLodTreeNameNoGrab) },
	{ "LowLodTreeNameNoHarvest", INI::parseAsciiString, nullptr, offsetof(TAiData, m_lowLodTreeNameNoHarvest) },
 	{ "MaxRecruitRadius",				INI::parseReal,nullptr,		offsetof( TAiData, m_maxRecruitDistance ) },
	{ "SkirmishBaseDefenseExtraDistance",	INI::parseReal,nullptr,	offsetof( TAiData, m_skirmishBaseDefenseExtraDistance ) },

 	{ "WallHeight",							INI::parseReal,nullptr,		offsetof( TAiData, m_wallHeight ) },

	{ "SideInfo",			AI::parseSideInfo,			nullptr, 0 },


	{ "SkirmishBuildList",			AI::parseSkirmishBuildList,			nullptr, 0 },


 	{ "MinInfantryForGroup",		INI::parseInt,nullptr,			offsetof( TAiData, m_minInfantryForGroup ) },
 	{ "MinVehiclesForGroup",		INI::parseInt,nullptr,			offsetof( TAiData, m_minVehiclesForGroup ) },

 	{ "MinDistanceForGroup",		INI::parseReal,nullptr,			offsetof( TAiData, m_minDistanceForGroup ) },
 	{ "DistanceRequiresGroup",	INI::parseReal,nullptr,			offsetof( TAiData, m_distanceRequiresGroup ) },
 	{ "MinClumpDensity",				INI::parseReal,nullptr,			offsetof( TAiData, m_minClumpDensity ) },

 	{ "InfantryPathfindDiameter",		INI::parseInt,nullptr,			offsetof( TAiData, m_infantryPathfindDiameter ) },
 	{ "VehiclePathfindDiameter",		INI::parseInt,nullptr,			offsetof( TAiData, m_vehiclePathfindDiameter ) },
	{ "WadeWaterDepth",					INI::parseReal,nullptr,			offsetof( TAiData, m_wadeWaterDepth ) },
	{ "DeepWaterDepth",					INI::parseReal,nullptr,			offsetof( TAiData, m_deepWaterDepth ) },
	{ "WaitForOthers",					INI::parseBool,nullptr,			offsetof( TAiData, m_waitForOthers ) },
 	{ "RebuildDelayTimeSeconds",		INI::parseInt,nullptr,			offsetof( TAiData, m_rebuildDelaySeconds ) },
 	{ "SupplyCenterSafeRadius",			INI::parseReal,nullptr,			offsetof( TAiData, m_supplyCenterSafeRadius ) },

 	{ "AIDozerBoredRadiusModifier",	INI::parseReal,nullptr,			offsetof( TAiData, m_aiDozerBoredRadiusModifier ) },
 	{ "AICrushesInfantry",	INI::parseBool,nullptr,			offsetof( TAiData, m_aiCrushesInfantry ) },

 	{ "MaxRetaliationDistance",	INI::parseReal,nullptr,			offsetof( TAiData, m_maxRetaliateDistance ) },
 	{ "MaxRetaliateDistance",	INI::parseReal,nullptr,			offsetof( TAiData, m_maxRetaliateDistance ) },
 	{ "RetaliateFriendsRadius",	INI::parseReal,nullptr,			offsetof( TAiData, m_retaliateFriendsRadius ) },
	{ "MaxRetaliateDistance", INI::parseReal, nullptr, offsetof(TAiData, m_maxRetaliateDistance) },
	{ "ChaseFromBehindLimit", INI::parseReal, nullptr, offsetof(TAiData, m_chaseFromBehindLimit) },
	{ "MeleeApproachDist", INI::parseReal, nullptr, offsetof(TAiData, m_meleeApproachDistance) },
	{ "MeleeApproachTolerance", INI::parseReal, nullptr, offsetof(TAiData, m_meleeApproachTolerance) },
	{ "CastleSiegeStandBackDistance", INI::parseReal, nullptr, offsetof(TAiData, m_castleSiegeStandBackDistance) },


	{ nullptr,					nullptr,						nullptr,						0 }

};

void AI::parseSideInfo(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
{
	const char* c = ini->getNextToken();
	AsciiString side(c);

	static const FieldParse myFieldParse[] =
		{
			{ "ResourceGatherersEasy",				INI::parseInt,						nullptr, offsetof( AISideInfo, m_easy ) },
			{ "ResourceGatherersNormal",			INI::parseInt,						nullptr, offsetof( AISideInfo, m_normal ) },
      { "ResourceGatherersHard",				INI::parseInt,						nullptr, offsetof( AISideInfo, m_hard ) },
      { "BaseDefenseStructure1",				INI::parseAsciiString,		nullptr, offsetof( AISideInfo, m_baseDefenseStructure1 ) },
			{ "SkillSet1",										AI::parseSkillSet,				nullptr, offsetof( AISideInfo, m_skillSet1 ) },
			{ "SkillSet2",										AI::parseSkillSet,				nullptr, offsetof( AISideInfo, m_skillSet2 ) },
			{ "SkillSet3",										AI::parseSkillSet,				nullptr, offsetof( AISideInfo, m_skillSet3 ) },
			{ "SkillSet4",										AI::parseSkillSet,				nullptr, offsetof( AISideInfo, m_skillSet4 ) },
			{ "SkillSet5",										AI::parseSkillSet,				nullptr, offsetof( AISideInfo, m_skillSet5 ) },
			{ nullptr,							nullptr,											nullptr, 0 }
		};

	AISideInfo *resourceInfo = ((TAiData*)instance)->m_sideInfo;
	while (resourceInfo) {
		if (side == resourceInfo->m_side) {
			break;
		}
		resourceInfo = resourceInfo->m_next;
	}
	if (resourceInfo==nullptr)
	{
		resourceInfo = newInstance(AISideInfo);
		((TAiData*)instance)->addSideInfo(resourceInfo);
	}
	resourceInfo->m_side = side;
	ini->initFromINI(resourceInfo, myFieldParse);

}

void AI::parseSkillSet(INI *ini, void *instance, void* store, const void* /*userData*/)
{
	static const FieldParse myFieldParse[] =
		{
			{ "Science",											AI::parseScience,					nullptr, 0 },
			{ nullptr,							nullptr,											nullptr, 0 }
		};

	TSkillSet *skillset = ((TSkillSet*)store);
	skillset->m_numSkills = 0;
	ini->initFromINI(store, myFieldParse);
}

void AI::parseScience(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
{
	TSkillSet *skillset = ((TSkillSet*)instance);
	if (skillset->m_numSkills>=MAX_AI_UPGRADES) {
#ifdef DEBUG_CRASHING
		const char* c = ini->getNextToken();
		DEBUG_CRASH(("Too many SCIENCE skills in skillset. Skill = %s, max is %d", c, MAX_AI_UPGRADES));
#endif
		return;
	}
	skillset->m_skills[skillset->m_numSkills] = SCIENCE_INVALID;
	INI::parseScience(ini, instance, skillset->m_skills+skillset->m_numSkills, nullptr);
	ScienceType science = skillset->m_skills[skillset->m_numSkills];
	if (science != SCIENCE_INVALID) {
		if (TheScienceStore->getSciencePurchaseCost(science)==0) {
			DEBUG_CRASH(("Science %s is not purchaseable, can't be bought.",
				TheScienceStore->getInternalNameForScience(science).str()));
			return;
		}
		skillset->m_numSkills++;
	}
}

void AI::parseSkirmishBuildList(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
{
	const char* c = ini->getNextToken();
	AsciiString faction(c);

	static const FieldParse myFieldParse[] =
		{
			{ "Structure",			BuildListInfo::parseStructure,			nullptr, 0 },
			{ nullptr,							nullptr,											nullptr, 0 }
		};

	AISideBuildList *build = newInstance(AISideBuildList)(faction);
	ini->initFromINI(build, myFieldParse);
	((TAiData*)instance)->addFactionBuildList(build);

}

//--------------------------------------------------------------------------------------------------------

/// The AI system singleton
AI *TheAI = nullptr;


/**
 * Constructor for the AI system
 */
AI::AI()
{
	m_aiData = NEW TAiData;
	m_pathfinder = NEW Pathfinder;
	m_nextFormationID = NO_FORMATION_ID;
}

/**
 * Initialize the AI system
 */
void AI::init()
{
	m_nextGroupID = 0;
	INI ini;
	ini.loadText("GeneralsX\\PortAIData.ini", PortAIDataIniText, INI_LOAD_OVERWRITE, nullptr, nullptr);
}

/**
 * Reset the AI system in preparation for a new map
 */
void AI::reset()
{
	m_pathfinder->reset();
	while (m_aiData && m_aiData->m_next) {
		TAiData *cur = m_aiData;
		m_aiData = m_aiData->m_next;
		delete cur;
	}

	DEBUG_ASSERTCRASH(m_groupList.empty(), ("AI::m_groupList is expected empty already"));

	m_groupList.clear(); // Clear just in case...

	m_nextGroupID = 0;
	m_nextFormationID = NO_FORMATION_ID;
	getNextFormationID(); // increment once past NO_FORMATION_ID.  jba.
}

/**
 * Update the AI system
 */
void AI::update()
{
	{
		RetailLogicBenchmark::Scope scope(RetailLogicBenchmark::Subsystem::Pathfinding);
		m_pathfinder->processPathfindQueue();
	}

	{
		RetailLogicBenchmark::Scope scope(RetailLogicBenchmark::Subsystem::AI);
		ThePlayerList->UPDATE();
	}

}

/**
 * Destroy the AI system
 */
AI::~AI()
{
	delete m_pathfinder;
	m_pathfinder = nullptr;

	while (m_aiData)
	{
		TAiData *cur = m_aiData;
		m_aiData = m_aiData->m_next;
		delete cur;
	}
}


void AI::newOverride()
{
	TAiData *cur = m_aiData;
	m_aiData = NEW TAiData;
	*m_aiData = *cur;
	m_aiData->m_sideInfo = nullptr;
	AISideInfo *info = cur->m_sideInfo;
	while (info) {
		AISideInfo *newInfo = newInstance(AISideInfo);
		*newInfo = *info;
		newInfo->m_next = nullptr;
		addSideInfo(newInfo);
		info = info->m_next;
	}
	m_aiData->m_sideBuildLists = nullptr;
	AISideBuildList *build = cur->m_sideBuildLists;
	while (build) {
		AISideBuildList *newbuild = newInstance(AISideBuildList)(build->m_side);
		newbuild->m_next = nullptr;
		newbuild->m_buildList = build->m_buildList->duplicate();
		m_aiData->addFactionBuildList(newbuild);
		build = build->m_next;
	}
	m_aiData->m_next = cur;
}

void AI::addSideInfo(AISideInfo *infoToAdd)
{
	m_aiData->addSideInfo(infoToAdd);

}

void AI::parseRetailDozerAssignment(INI* ini)
{
	ini->getNextToken();
	struct Assignment
	{
		AsciiString side;
		AsciiString unit;
	} assignment;
	static const FieldParse fields[] = {
		{ "Side", INI::parseAsciiString, nullptr, offsetof(Assignment, side) },
		{ "Unit", INI::parseAsciiString, nullptr, offsetof(Assignment, unit) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(&assignment, fields);
	if (!TheAI || assignment.side.isEmpty())
		return;
	if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES && !TheAI->m_aiData->m_next)
		TheAI->newOverride();
	assignment.side.toLower();
	TheAI->m_aiData->m_retailDozerAssignments.insert_or_assign(assignment.side, assignment.unit);
}

AsciiString TAiData::getRetailDozerAssignment(AsciiString side) const
{
	side.toLower();
	const auto found = m_retailDozerAssignments.find(side);
	return found != m_retailDozerAssignments.end() ? found->second : AsciiString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
/** Parse GameData entry */
//-------------------------------------------------------------------------------------------------
void AI::parseAiDataDefinition( INI* ini )
{
	if( TheAI )
	{

		//
		// if the type of loading we're doing creates override data, we need to
		// be loading into a new override item
		//
		if( ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES )
			TheAI->newOverride();

		// parse the ini weapon definition
		ini->initFromINI( TheAI->m_aiData, TheAIFieldParseTable );

	}
}




//--------------------------------------------------------------------------------------------------------
/**
 * Create a new AI Group
 */
AIGroupPtr AI::createGroup()
{
	// create a new instance
	AIGroupPtr group;
	group.Assign_No_Add_Ref(newInstance(AIGroup));

	// add it to the list
//	DEBUG_LOG(("***AIGROUP %x is being added to m_groupList.", group ));
	m_groupList.push_back( group.Peek() );

	return group;
}

/**
 * Destroy the given AI Group
 */
void AI::destroyGroup( AIGroup *group )
{
	std::list<AIGroup *>::iterator i = std::find( m_groupList.begin(), m_groupList.end(), group );

	// make sure group is actually in the list
	if (i == m_groupList.end())
		return;

	DEBUG_ASSERTCRASH(group != nullptr, ("A null group made its way into the AIGroup list.. jkmcd"));

	// remove it
//	DEBUG_LOG(("***AIGROUP %x is being removed from m_groupList.", group ));
	m_groupList.erase( i );

	// destroy group
	deleteInstance(group);
}

/**
 * Given an ID, return the associated AIGroup
 */
AIGroup *AI::findGroup( UnsignedInt id )
{
	/// @todo Optimize this (MSB)
	std::list<AIGroup *>::iterator i;
	for( i=m_groupList.begin(); i!=m_groupList.end(); ++i )
		if ((*i)->getID() == id)
			return (*i);

	return nullptr;
}

//--------------------------------------------------------------------------------------------------------
/**
 * Get the next formation id.
 */
FormationID AI::getNextFormationID()
{
	FormationID nextVal = m_nextFormationID;
	m_nextFormationID = (FormationID) (nextVal+1);
	return nextVal;
}

//-----------------------------------------------------------------------------
class PartitionFilterLiveMapEnemies : public PartitionFilter
{
private:
	const Object *m_obj;
public:
	PartitionFilterLiveMapEnemies(const Object *obj) : m_obj(obj) { }

	virtual Bool allow(Object *objOther) override
	{
		// this is way fast (bit test) so do it first.
		if (objOther->isEffectivelyDead() || HordeContain::get(objOther))
			return false;

		// this is also way fast (bit test) so do it next.
		if (objOther->isOffMap() != m_obj->isOffMap())
			return false;

		Relationship r = m_obj->getRelationship(objOther);
		if (r != ENEMIES)
			return false;

		return true;
	}

#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterLiveMapEnemies"; }
#endif
};

//-----------------------------------------------------------------------------
class PartitionFilterWithinAttackRange : public PartitionFilter
{
private:
	const Object* m_obj;
	const Bool m_allowHoldGroundApproach;
public:
	PartitionFilterWithinAttackRange(const Object* obj, Bool allowHoldGroundApproach) :
		m_obj(obj), m_allowHoldGroundApproach(allowHoldGroundApproach) {}

	virtual Bool allow(Object* objOther) override
	{
		if (m_allowHoldGroundApproach && m_obj->getAI() && m_obj->getAI()->isWithinHoldGroundCloseRange(objOther))
			return TRUE;
		if (HordeContain::get(m_obj))
			return m_obj->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, objOther, CMD_FROM_AI, (WeaponSlotType)-1,
				KnockbackRules::TargetSearch::Acquire) == ATTACKRESULT_POSSIBLE;
		for (Int i = 0; i < WEAPONSLOT_COUNT;	i++ )
		{
			// ignore empty slots.
			const Weapon* w = m_obj->getWeaponInWeaponSlot((WeaponSlotType)i);
			if (w == nullptr)
				continue;

			if (w->isWithinAttackRange(m_obj, objOther))
			{
				return true;
			}
		}
		return false;
	}

#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterWithinAttackRange"; }
#endif
};


typedef struct
{
	Int priority;
	const AttackPriorityInfo *info;
} TPriorityInfo;

static void priorityFunc(Object *obj, void *userData)
{
	TPriorityInfo *dp;
	dp = (TPriorityInfo*)userData;
	Int curPriority = dp->info->getPriority(obj->getTemplate());
	if (curPriority>dp->priority) {
		dp->priority = curPriority;
	}
}


//-----------------------------------------------------------------------------
static Real wholeBodyRadius(const Object& object)
{
	if (!object.isKindOf(KINDOF_STRUCTURE))
		return object.getGeometryInfo().getBoundingCircleRadius();
	std::vector<GeometryUpgrade::LocalShape> shapes;
	GeometryUpgrade::collectLocalShapes(object, shapes);
	Real radius = 0.0f;
	for (const auto& shape : shapes)
	{
		const Real offset = WWMath::SqrtOrigin(sqr(shape.offset.x) + sqr(shape.offset.y));
		radius = std::max(radius, offset + shape.shape->getBoundingCircleRadius());
	}
	return radius;
}

static RetailSkirmishAttackRules::TargetPlace circleOnMap(const Object& object, Real radius)
{
	Region3D map;
	TheTerrainLogic->getExtent(&map);
	const Coord3D& at = *object.getPosition();
	return RetailSkirmishAttackRules::targetPlace(at.x, at.y, radius, map.lo.x, map.lo.y, map.hi.x, map.hi.y);
}

static RetailSkirmishAttackRules::TargetPlace placeOnMap(const Object& object)
{
	return circleOnMap(object, wholeBodyRadius(object));
}

class OtherTargetFilter final : public PartitionFilter
{
public:
	explicit OtherTargetFilter(PartitionFilter& twins) : m_twins(twins) {}

	Bool allow(Object* candidate) override
	{
		return !m_twins.allow(candidate);
	}
#if defined(RTS_DEBUG)
	const char* debugGetName() override { return "OtherTargetFilter"; }
#endif

private:
	PartitionFilter& m_twins;
};

class TwinTargetFilter final : public PartitionFilter
{
public:
	TwinTargetFilter(const Object& attacker, const Object& target) : m_attacker(attacker), m_target(target),
		m_distanceSquared(centerDistanceSquared(target)) {}

	Bool allow(Object* candidate) override
	{
		const GeometryInfo& shape = candidate->getGeometryInfo();
		const GeometryInfo& targetShape = m_target.getGeometryInfo();
		return candidate->getTemplate() == m_target.getTemplate() && shape.getGeomType() == targetShape.getGeomType() &&
			shape.getMajorRadius() == targetShape.getMajorRadius() && shape.getMinorRadius() == targetShape.getMinorRadius() &&
			centerDistanceSquared(*candidate) == m_distanceSquared;
	}
#if defined(RTS_DEBUG)
	const char* debugGetName() override { return "TwinTargetFilter"; }
#endif

private:
	Real centerDistanceSquared(const Object& object) const
	{
		return ThePartitionManager->getDistanceSquared(&m_attacker, &object, FROM_CENTER_2D);
	}

	const Object& m_attacker;
	const Object& m_target;
	const Real m_distanceSquared;
};

static Real wallDistance(const Object& attacker, const Object& target)
{
	return WWMath::SqrtOrigin(ThePartitionManager->getDistanceSquared(&attacker, &target, FROM_BOUNDINGSPHERE_2D));
}

static Object* findNearestTarget(const Object* attacker, Real range, PartitionFilter** filters,
	const PartitionScanCandidates* prefetched, Real walkBeyond)
{
	Object* nearest = ThePartitionManager->getClosestObject(attacker, range, FROM_BOUNDINGSPHERE_2D, filters, nullptr, nullptr,
		prefetched, walkBeyond, NearestSearchReach::WholeRange);
	if (!nearest || !nearest->isKindOf(KINDOF_STRUCTURE))
		return nearest;
	TwinTargetFilter isTwin(*attacker, *nearest);
	std::vector<PartitionFilter*> twinFilters{&isTwin};
	for (PartitionFilter** filter = filters; *filter; ++filter)
		twinFilters.push_back(*filter);
	twinFilters.push_back(nullptr);
	ObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(attacker, range, FROM_BOUNDINGSPHERE_2D,
		twinFilters.data(), ITER_FASTEST, prefetched, walkBeyond);
	MemoryPoolObjectHolder holder(iter);
	RetailSkirmishAttackRules::TwinChoice choice;
	Object* selected = nearest;
	for (Object* twin = iter->first(); twin; twin = iter->next())
		choice.offer(selected, twin, placeOnMap);
	return RetailSkirmishAttackRules::settleTwin(nearest, selected, [&](const Object& twin)
	{
		OtherTargetFilter isOther(isTwin);
		twinFilters.front() = &isOther;
		const Object* other = ThePartitionManager->getClosestObject(attacker, range, FROM_BOUNDINGSPHERE_2D,
			twinFilters.data(), nullptr, nullptr, prefetched, walkBeyond, NearestSearchReach::WholeRange);
		return other && RetailSkirmishAttackRules::comesBeforeTwin(wallDistance(*attacker, *other),
			wallDistance(*attacker, twin), 0.0f, 0.0f);
	});
}

struct CombatValue
{
	Int priority = 0;
	Real modifier = 0.0f;
};

static CombatValue combatValueOf(Object& target, Real chainModifier, const AttackPriorityInfo* info, const Player* strategicEnemy)
{
	if (chainModifier == RetailSkirmishAttackRules::NEVER_CHOSEN)
		return {};
	TPriorityInfo priorityInfo;
	priorityInfo.priority = info->getPriority(target.getTemplate());
	priorityInfo.info = info;
	if (priorityInfo.priority == 0)
		return {};
	if (ContainModuleInterface* contain = target.getContain())
		contain->iterateContained(priorityFunc, &priorityInfo, false);
	return {priorityInfo.priority,
		chainModifier + AISkirmishPlayer::getRetailStrategicEnemyBias(strategicEnemy, target.getControllingPlayer())};
}

static Object* findIdleHeroTarget(const Object* hero, Real range, PartitionFilter** filters,
	const AttackPriorityInfo* info, Real distanceScale, const PartitionScanCandidates* prefetched, Real walkBeyond)
{
	if (!info)
		info = TheScriptEngine->getDefaultAttackInfo();
	ObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(hero, range, FROM_BOUNDINGSPHERE_2D,
		filters, ITER_SORTED_NEAR_TO_FAR, prefetched, walkBeyond);
	MemoryPoolObjectHolder holder(iter);
	const Player* const strategicEnemy = AISkirmishPlayer::retailTargetBiasEnemy(hero->getControllingPlayer());
	Object* selected = nullptr;
	RetailSkirmishAttackRules::HeroCandidate best;
	for (Object* target = iter->first(); target; target = iter->next())
	{
		const CombatValue value = combatValueOf(*target,
			AISkirmishPlayer::getRetailIdleHeroChainModifier(*hero->getTemplate(), *target->getTemplate()), info, strategicEnemy);
		if (value.priority == 0)
			continue;
		const Real center = WWMath::SqrtOrigin(ThePartitionManager->getDistanceSquared(hero, target, FROM_CENTER_2D));
		const Real radius = wholeBodyRadius(*target);
		const RetailSkirmishAttackRules::HeroCandidate offered{value.priority, value.modifier,
			center - radius, circleOnMap(*target, radius)};
		if (!RetailSkirmishAttackRules::heroPrefers(offered, selected ? &best : nullptr, distanceScale))
			continue;
		selected = target;
		best = offered;
	}
	return selected;
}

/**
 * Return the closest enemy, according to the qualifiers.
 */
static Object* findRetailCombatTarget(const Object* attacker, Real range, PartitionFilter** filters,
	const AttackPriorityInfo* info, Real distanceScale, const PartitionScanCandidates* prefetched, Real walkBeyond)
{
	if (!info)
		info = TheScriptEngine->getDefaultAttackInfo();
	ObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(attacker, range, FROM_BOUNDINGSPHERE_2D,
		filters, ITER_SORTED_NEAR_TO_FAR, prefetched, walkBeyond);
	MemoryPoolObjectHolder holder(iter);
	Object* selected = nullptr;
	Real bestScore = 0.0f;
	Real bestDistance = 0.0f;
	CombatValue bestValue;
	const Player* const strategicEnemy = AISkirmishPlayer::retailTargetBiasEnemy(attacker->getControllingPlayer());
	const auto valueOf = [&](Object& target)
	{
		return combatValueOf(target, AISkirmishPlayer::getRetailCombatChainModifier(*attacker->getTemplate(), *target.getTemplate()),
			info, strategicEnemy);
	};
	const auto scoreAt = [&](const CombatValue& value, Real distance)
	{
		return INT_TO_REAL(value.priority) + WWMath::Div_FixNaN(value.modifier - distance, distanceScale, 0.0f);
	};
	for (Object* target = iter->first(); target; target = iter->next())
	{
		const CombatValue value = valueOf(*target);
		if (value.priority == 0)
			continue;
		const Real distance = wallDistance(*attacker, *target);
		const Real score = scoreAt(value, distance);
		if (!selected || RetailSkirmishAttackRules::replacesCombatTarget(score, bestScore, distance, bestDistance))
		{
			selected = target;
			bestScore = score;
			bestDistance = distance;
			bestValue = value;
		}
	}
	if (!selected)
		return nullptr;
	TwinTargetFilter isTwin(*attacker, *selected);
	const auto isEqualTwin = [&](Object& target)
	{
		if (!isTwin.allow(&target))
			return false;
		const CombatValue value = valueOf(target);
		return value.priority == bestValue.priority && value.modifier == bestValue.modifier;
	};
	RetailSkirmishAttackRules::TwinChoice choice;
	Object* preferred = selected;
	for (Object* twin = iter->first(); twin; twin = iter->next())
	{
		if (isEqualTwin(*twin))
			choice.offer(preferred, twin, placeOnMap);
	}
	return RetailSkirmishAttackRules::settleTwin(selected, preferred, [&](const Object& twin)
	{
		const Real twinDistance = wallDistance(*attacker, twin);
		const Real twinScore = scoreAt(bestValue, twinDistance);
		for (Object* other = iter->first(); other; other = iter->next())
		{
			const CombatValue value = valueOf(*other);
			if (value.priority == 0 || isEqualTwin(*other))
				continue;
			const Real distance = wallDistance(*attacker, *other);
			if (RetailSkirmishAttackRules::comesBeforeTwin(distance, twinDistance, scoreAt(value, distance), twinScore))
				return true;
		}
		return false;
	});
}

static Real edgeDistanceToNearestBody(const Object* me, const Object* enemy)
{
	Real nearest = WWMath::SqrtOrigin(ThePartitionManager->getDistanceSquared(me, enemy, FROM_BOUNDINGSPHERE_2D));
	const HordeContain* contain = HordeContain::get(enemy);
	if (!contain)
		return nearest;
	Bool found = FALSE;
	for (const Object* body : *contain->getContainedItemsList())
	{
		if (body->isEffectivelyDead())
			continue;
		const Real distance = WWMath::SqrtOrigin(ThePartitionManager->getDistanceSquared(me, body, FROM_BOUNDINGSPHERE_2D));
		nearest = found ? std::min(nearest, distance) : distance;
		found = TRUE;
	}
	return nearest;
}

Object *AI::findClosestEnemy( const Object *me, Real range, UnsignedInt qualifiers,
	const AttackPriorityInfo *info, PartitionFilter *optionalFilter, Real attackMoveRadius,
	PartitionFilter *groundUnitReach)
{

	if ((qualifiers & CAN_ATTACK) && !me->isAbleToAttack())
	{
		/*
			PartitionFilterPossibleToAttack would filter out everything anyway,
			so just punt here.
		*/
		return nullptr;
	}

	// only consider live, on-map enemies.
	// since this gets called a ton, I made a special custom filter to
	// combine several canned ones, in the name of speed (srj)
	PartitionFilterLiveMapEnemies filterObvious(me);

	PartitionFilterWithinAttackRange filterWithinAttackRange(me, (qualifiers & HOLD_GROUND_CLOSE_RANGE) != 0);

	// never target buildings (unless they can attack)
	PartitionFilterRejectBuildings filterBldgs(me);

	// and only stuff that isn't stealthed (and not detected)
	// (note that stealthed allies aren't hidden from us, but we're only looking for enemies here)
	// *** This doesn't cut it anymore. Bombtrucks can be disguised as an enemy member meaning we
	//     still want to acquire it -- however this old filter fails because the unit is stealthed.
	//PartitionFilterRejectByObjectStatus filterStealth(OBJECT_STATUS_STEALTHED, OBJECT_STATUS_DETECTED);
	// *** Use this new filter
	PartitionFilterStealthedAndUndetected filterStealth( me, false );

	// (optional) only stuff we can see.
	PartitionFilterLineOfSight	filterLOS(me);

	// (optional) only stuff we can attack
	PartitionFilterPossibleToAttack filterAttack(ATTACK_NEW_TARGET, me, CMD_FROM_AI);

	// (optional) only stuff that is significant
	PartitionFilterInsignificantBuildings filterInsignificant(true, false);

	// (optional) only stuff clear of fog
	PartitionFilterFreeOfFog filterFogged(me->getControllingPlayer()->getPlayerIndex());

	class HordeVisionFilter final : public PartitionFilter
	{
	public:
		HordeVisionFilter(const Object* observer, const HordeContain* horde, Real radius, bool fullStructureVision, bool idleScan, bool ordered) :
			m_observer(observer), m_horde(horde), m_radius(radius), m_fullStructureVision(fullStructureVision),
			m_idleScan(idleScan), m_ordered(ordered), m_human(observer->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN) {}
		Bool allow(Object* candidate) override
		{
			const Bool building = candidate->isStructure();
			const Real radius = m_fullStructureVision && building ? m_radius : m_radius * HordeAttackRanks::idleScanVision(
				m_horde->directionalVisionScale(candidate), m_idleScan, building, m_human, m_horde->isBehind(candidate), m_ordered);
			return ThePartitionManager->getDistanceSquared(m_observer, candidate, FROM_BOUNDINGSPHERE_2D) <= radius * radius;
		}
#if defined(RTS_DEBUG)
		const char* debugGetName() override { return "HordeVisionFilter"; }
#endif
	private:
		const Object* m_observer;
		const HordeContain* m_horde;
		Real m_radius;
		bool m_fullStructureVision;
		bool m_idleScan;
		bool m_ordered;
		bool m_human;
	};
	const HordeContain* horde = (qualifiers & USE_HORDE_VISION) ? HordeContain::get(me) : nullptr;
	HordeVisionFilter hordeVision(me, horde, range, (qualifiers & FULL_STRUCTURE_VISION) != 0,
		(qualifiers & IDLE_SCAN) != 0, (qualifiers & ORDER_IN_FORCE) != 0);
	if (horde)
		range *= horde->maximumVisionScale();

	PartitionFilter *filters[16];
	Int numFilters = 0;

	// Important note: the filters are called in order, and once one rejects an object,
	// the remaining ones are not called, so you should endeavor to
	// arrange them such that the most-coarse (ie, the ones that will usually REJECT
	// the most objects) should come first.
	//
	// srj sez: I actually did profiling on USA04 (enabling FILTER_PROFILING in partition mgr)
	// to determine the order of these. some observations:
	//
	// -- filterTeam is BY FAR the best to put first (since most things near you tend to be nonenemies).
	// -- filterLOS tends to reject a very large number, but is computationally expensive
	// -- filterStealth is BY FAR the least common to be useful, so it goes last.
	// GS Fog check used to be inside can attack, so it feels right to be right after it

	filters[numFilters++] = &filterObvious;

	if( !(qualifiers & ATTACK_BUILDINGS) )
		filters[numFilters++] = &filterBldgs;

	if (qualifiers & WITHIN_ATTACK_RANGE)
		filters[numFilters++] = &filterWithinAttackRange;

	if (qualifiers & CAN_SEE)
		filters[numFilters++] = &filterLOS;

	if (qualifiers & CAN_ATTACK)
		filters[numFilters++] = &filterAttack;

	if (qualifiers & UNFOGGED)
		filters[numFilters++] = &filterFogged;

	if (qualifiers & IGNORE_INSIGNIFICANT_BUILDINGS)
		filters[numFilters++] = &filterInsignificant;

	filters[numFilters++] = &filterStealth;
	if (horde)
		filters[numFilters++] = &hordeVision;

	if (optionalFilter)
	{
		filters[numFilters++] = optionalFilter;
	}
	if (groundUnitReach)
		filters[numFilters++] = groundUnitReach;

	filters[numFilters] = nullptr;

	const Bool useCombatChain = (qualifiers & CAN_ATTACK) &&
		AISkirmishPlayer::hasRetailCombatChain(*me->getTemplate());
	const Real walkBeyond = me->getGeometryInfo().getBoundingCircleRadius();
	const PartitionScanCandidates *prefetched = TargetScanPrefetch::take(*me, range + walkBeyond);

	if (attackMoveRadius > 0.0f)
	{
		HordeAttackMoveSearch<Object> search(attackMoveRadius);
		ObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(me, range, FROM_BOUNDINGSPHERE_2D,
			filters, ITER_SORTED_NEAR_TO_FAR, prefetched, walkBeyond);
		MemoryPoolObjectHolder holder(iter);
		if (!info)
			info = TheScriptEngine->getDefaultAttackInfo();
		const Bool byValue = AISkirmishPlayer::hasRetailArcherChain(*me->getTemplate());
		for (Object* enemy = iter->first(); enemy; enemy = iter->next())
		{
			if (info->getPriority(enemy->getTemplate()) == 0)
				continue;
			const Object* anchor = HordeContain::getAnchor(enemy);
			const Object* whole = anchor ? anchor : enemy;
			if (useCombatChain && HordeAttackRanks::rejectsOffered(
				AISkirmishPlayer::getRetailCombatChainModifier(*me->getTemplate(), *enemy->getTemplate()),
				AISkirmishPlayer::getRetailCombatChainModifier(*me->getTemplate(), *whole->getTemplate())))
				continue;
			const Bool building = enemy->isKindOf(KINDOF_STRUCTURE);
			const auto distanceType = building ? FROM_BOUNDINGSPHERE_2D : FROM_CENTER_2D;
			Real extraReach = 0.0f;
			const Weapon* finder = me->getCurrentWeapon();
			if (groundUnitReach && finder && !building && !enemy->isAirborneTarget())
			{
				extraReach = HordeLayout::attackMoveExtraReach(finder->getBonusAttackRange(me),
					finder->getTemplate()->getUnmodifiedAttackRange(), enemy->getGeometryInfo().getBoundingCircleRadius());
			}
			const Real distanceSquared = ThePartitionManager->getDistanceSquared(me, enemy, distanceType);
			if (!byValue || building)
			{
				search.consider(enemy, distanceSquared, building, extraReach);
				continue;
			}
			search.considerByValue(enemy, distanceSquared,
				AISkirmishPlayer::getRetailArcherTargetValue(*me->getTemplate(), *whole->getTemplate()),
				edgeDistanceToNearestBody(me, enemy), extraReach);
		}
		return search.target;
	}

	if (qualifiers & IDLE_HERO)
		return findIdleHeroTarget(me, range, filters, info, getAiData()->m_attackPriorityDistanceModifier, prefetched, walkBeyond);

	if (useCombatChain)
		return findRetailCombatTarget(me, range, filters, info, getAiData()->m_attackPriorityDistanceModifier, prefetched,
			walkBeyond);

	if (info == nullptr || info == TheScriptEngine->getDefaultAttackInfo())
	{
		return findNearestTarget(me, range, filters, prefetched, walkBeyond);
	}

	Object *bestEnemy = nullptr;
	Int			effectivePriority=0;
	Int			actualPriority=0;
	Real		bestDistSqr=0.0f;
	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(me, range, FROM_BOUNDINGSPHERE_2D, filters,
		ITER_SORTED_NEAR_TO_FAR, prefetched, walkBeyond);
	MemoryPoolObjectHolder holder(iter);
	for (Object *theEnemy = iter->first(); theEnemy; theEnemy = iter->next())
	{
		Int curPriority = info->getPriority(theEnemy->getTemplate());
		if (curPriority == 0)
			continue; // don't attack 0 priority targets.

		/* check for garrisoned buildings/vehicles & see if a higher priority unit is inside. */
		ContainModuleInterface* contain = theEnemy->getContain();
		if (contain) {
			TPriorityInfo priorityInfo;
			priorityInfo.priority = curPriority;
			priorityInfo.info = info;
			contain->iterateContained( priorityFunc, &priorityInfo, false ) ;
			if (priorityInfo.priority > curPriority) {
				curPriority = priorityInfo.priority;
			}
		}

		Real distSqr = ThePartitionManager->getDistanceSquared(me, theEnemy, FROM_BOUNDINGSPHERE_2D);
		Real dist = WWMath::SqrtOrigin(distSqr);
		Int modifier = (Int)WWMath::Div_FixNaN(dist, getAiData()->m_attackPriorityDistanceModifier, 0.0f);
		Int modPriority = curPriority-modifier;
		if (modPriority < 1)
			modPriority = 1;
		if (modPriority > effectivePriority)
		{
			effectivePriority = modPriority;
			actualPriority = curPriority;
			bestEnemy = theEnemy;
			bestDistSqr = distSqr;
		}
		if (modPriority == effectivePriority &&
			(curPriority > actualPriority || (curPriority == actualPriority && distSqr == bestDistSqr)))
		{
			effectivePriority = modPriority;
			actualPriority = curPriority;
			bestEnemy = theEnemy;
			bestDistSqr = distSqr;
		}
	}
	if (bestEnemy) {
		//DEBUG_LOG(("Find closest found %s, hunter %s, info %s", bestEnemy->getTemplate()->getName().str(),
		//	me->getTemplate()->getName().str(), info->getName().str()));
	}
	return bestEnemy;
}




 /////////////////////////////
/**
 * Return the closest ally, according to the qualifiers.
 */
Object *AI::findClosestAlly( const Object *me, Real range, UnsignedInt qualifiers)
{
	// never target buildings (unless they can attack)
	PartitionFilterRejectBuildings		filterBldgs(me);

	// only consider allies.
	PartitionFilterRelationship	filterTeam(me, PartitionFilterRelationship::ALLOW_ALLIES);

	// and only stuff that is not dead
	PartitionFilterAlive filterAlive;

	// and on map (or not)
	PartitionFilterSameMapStatus filterMapStatus(me);

	// (optional) only stuff we can see.
	PartitionFilterLineOfSight	filterLOS(me);

	PartitionFilter *filters[16];
	Int numFilters = 0;

	filters[numFilters++] = &filterBldgs;
	filters[numFilters++] = &filterTeam;
	filters[numFilters++] = &filterAlive;
	filters[numFilters++] = &filterMapStatus;

	if (qualifiers & CAN_SEE)
		filters[numFilters++] = &filterLOS;

	filters[numFilters] = nullptr;

	return ThePartitionManager->getClosestObject( me, range, FROM_BOUNDINGSPHERE_2D, filters );
}
/////////////////////////////



 /////////////////////////////
/**
 * Return the closest repulsor.
 */
Object *AI::findClosestRepulsor( const Object *me, Real range)
{

	if (!getAiData()->m_enableRepulsors) {
		return nullptr;
	}

	// never target buildings (unless they can attack)
	PartitionFilterRepulsor		filter(me);

	// and only stuff that isn't stealthed (and not detected)
	// (note that stealthed allies aren't hidden from us, but that's ok. jba.)
	PartitionFilterRejectByObjectStatus filterStealth( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_STEALTHED ),
																										 MAKE_OBJECT_STATUS_MASK2( OBJECT_STATUS_DETECTED, OBJECT_STATUS_DISGUISED ) );

	PartitionFilter *filters[16];
	Int numFilters = 0;

	filters[numFilters++] = &filter;
	filters[numFilters++] = &filterStealth;
	filters[numFilters] = nullptr;

	return ThePartitionManager->getClosestObject( me, range, FROM_BOUNDINGSPHERE_2D, filters );
}
/////////////////////////////

Real AI::getAdjustedVisionRangeForObject(const Object *object, Int factorsToConsider)
{
	Real originalRange = object->getVisionRange();
	if (object->isKindOf(KINDOF_CREEP))
		return originalRange;
	const AIUpdateInterface *ai = object->getAI();
	const TAiData *aiData = TheAI->getAiData();

	if (!ai)
	{
		DEBUG_CRASH(("Unit without AI ('%s') calling AI::getAdjustedVisionRangeForObject. Notify jkmcd.", object->getTemplate()->getName().str()));
		return 0.0f;
	}

	UnsignedInt moodMatrixVal = ai->getMoodMatrixValue();

	if (factorsToConsider & AI_VISIONFACTOR_OWNERTYPE)
	{
		Bool playerIsHuman = (moodMatrixVal & MM_Controller_Player) != 0;

		if (playerIsHuman)
		{
			if (factorsToConsider & AI_VISIONFACTOR_GUARDINNER)
				originalRange *= aiData->m_guardInnerModifierHuman;
			else
				originalRange *= aiData->m_guardOuterModifierHuman;
		}
		else
		{
			if (factorsToConsider & AI_VISIONFACTOR_GUARDINNER)
				originalRange *= aiData->m_guardInnerModifierAI;
			else
				originalRange *= aiData->m_guardOuterModifierAI;
		}
	}

	if (object->getContainedBy() != nullptr && !(factorsToConsider & AI_VISIONFACTOR_OWNVISION))
	{
		originalRange = object->getLargestWeaponRange();
	}
	else
	{
		if ((factorsToConsider & AI_VISIONFACTOR_MOOD) && ((moodMatrixVal & MM_Controller_Player) == 0) )
		{
			switch(moodMatrixVal & MM_Mood_Bitmask)
			{
				case MM_Mood_Sleep:
					return 0.0f;

				case MM_Mood_Passive:
				case MM_Mood_Normal:
					break;

				case MM_Mood_Alert:
					originalRange *= TheAI->getAiData()->m_alertRangeModifier;
					break;

				case MM_Mood_Aggressive:
					originalRange *= TheAI->getAiData()->m_aggressiveRangeModifier;
					break;
			}
		}
	}

#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugVisibility)
	{
		// ICK. This really nasty statement is used so that we only initialize this color once.
		// It should be exactly double the intensity of its targettable brother.
		static RGBColor theAdjustedVisionColor = {
			(TheGlobalData->m_debugVisibilityTargettableColor.red * 2 <= 1.0f ?
				TheGlobalData->m_debugVisibilityTargettableColor.red * 2 :
				1.0f),
			(TheGlobalData->m_debugVisibilityTargettableColor.green * 2 <= 1.0f ?
				TheGlobalData->m_debugVisibilityTargettableColor.green * 2 :
				1.0f),
			(TheGlobalData->m_debugVisibilityTargettableColor.blue * 2 <= 1.0f ?
				TheGlobalData->m_debugVisibilityTargettableColor.blue * 2 :
				1.0f)
		};

		Vector3 pos(originalRange, 0, 0);
		for (int i = 0; i < TheGlobalData->m_debugVisibilityTileCount; ++i)
		{
			pos.Rotate_Z(1.0f * i / TheGlobalData->m_debugVisibilityTileCount * 2 * PI);
			Coord3D coord = { pos.X + object->getPosition()->x, pos.Y + object->getPosition()->y, pos.Z + object->getPosition()->z };

			addIcon(&coord, TheGlobalData->m_debugVisibilityTileWidth,
											TheGlobalData->m_debugVisibilityTileDuration,
											theAdjustedVisionColor);
		}
	}
#endif
	return originalRange;
}

//-------------------------------------------------------------------------------------------------
TAiData::TAiData() :
m_next(nullptr),
m_sideInfo(nullptr),
m_attackIgnoreInsignificantBuildings(false),
m_skirmishGroupFudgeValue(0.0f),
m_structureSeconds(0),
m_teamSeconds(0),
m_resourcesWealthy(0),
m_resourcesPoor(0),
m_forceIdleFramesCount(1),
m_structuresWealthyMod(0),
m_teamPoorMod(0),
m_teamResourcesToBuild(0),
m_guardInnerModifierAI(0),
m_guardOuterModifierAI(0),
m_guardInnerModifierHuman(0),
m_guardOuterModifierHuman(0),
m_guardChaseUnitFrames(0),
m_guardEnemyScanRate(LOGICFRAMES_PER_SECOND/2),
m_guardEnemyReturnScanRate(LOGICFRAMES_PER_SECOND),
m_wallHeight(0),
m_alertRangeModifier(0),
m_aggressiveRangeModifier(0),
m_attackPriorityDistanceModifier(0),
m_maxRecruitDistance(0),
m_skirmishBaseDefenseExtraDistance(0),
m_repulsedDistance(0),
m_enableRepulsors(false),
m_forceSkirmishAI(false),
m_rotateSkirmishBases(false),
m_attackUsesLineOfSight(true),
m_minInfantryForGroup(3),
m_minVehiclesForGroup(4),
m_minDistanceForGroup(100),
m_minClumpDensity(0.5f),
m_infantryPathfindDiameter(6),
m_vehiclePathfindDiameter(6),
m_supplyCenterSafeRadius(250),
m_rebuildDelaySeconds(10),
m_distanceRequiresGroup(0.0f),
m_sideBuildLists(nullptr),
m_structuresPoorMod(0.0f),
m_teamWealthyMod(0.0f),
m_aiDozerBoredRadiusModifier(2.0),
m_aiCrushesInfantry(true),
m_maxRetaliateDistance(200.0f),
m_retaliateFriendsRadius(120.0f)
{
}

//-------------------------------------------------------------------------------------------------
void TAiData::crc( Xfer *xfer )
{
	xfer->xferReal( &m_structureSeconds );
	xfer->xferReal( &m_teamSeconds );
	xfer->xferInt( &m_resourcesWealthy );
	xfer->xferInt( &m_resourcesPoor );
	xfer->xferUnsignedInt( &m_forceIdleFramesCount );
	xfer->xferReal( &m_structuresWealthyMod );
	xfer->xferReal( &m_teamWealthyMod );
	xfer->xferReal( &m_structuresPoorMod );
	xfer->xferReal( &m_teamPoorMod );
	xfer->xferReal( &m_teamResourcesToBuild );
	xfer->xferReal( &m_guardInnerModifierAI );
	xfer->xferReal( &m_guardOuterModifierAI );
	xfer->xferReal( &m_guardInnerModifierHuman );
	xfer->xferReal( &m_guardOuterModifierHuman );
	xfer->xferUnsignedInt( &m_guardChaseUnitFrames );
	xfer->xferUnsignedInt( &m_guardEnemyScanRate );
	xfer->xferUnsignedInt( &m_guardEnemyReturnScanRate );
	xfer->xferReal( &m_alertRangeModifier );
	xfer->xferReal( &m_aggressiveRangeModifier );
	xfer->xferReal( &m_attackPriorityDistanceModifier );
	xfer->xferReal( &m_maxRecruitDistance );
	xfer->xferReal( &m_skirmishBaseDefenseExtraDistance );
	xfer->xferReal( &m_repulsedDistance );
	xfer->xferBool( &m_enableRepulsors );
	{
		xfer->xferBool(&m_useFormations);
		xfer->xferReal(&m_formationEnemyDistance);
		xfer->xferReal(&m_narrowPassageScale);
		xfer->xferInt(&m_formationColumns);
		xfer->xferReal(&m_formationColumnWidth);
		xfer->xferReal(&m_formationRowDepth);
		xfer->xferReal(&m_formationSquadSpacing);
		xfer->xferBool(&m_hordesWaitForHordes);
		xfer->xferBool(&m_allowForestFires);
		UnsignedInt count = static_cast<UnsignedInt>(m_attackPriorityDefinitions.size());
		xfer->xferUnsignedInt(&count);
		for (const auto& [name, definition] : m_attackPriorityDefinitions)
		{
			AsciiString key = name;
			xfer->xferAsciiString(&key);
			Int priority = definition.defaultPriority;
			xfer->xferInt(&priority);
			count = static_cast<UnsignedInt>(definition.targets.size());
			xfer->xferUnsignedInt(&count);
			for (const auto& [target, value] : definition.targets)
			{
				AsciiString type = target;
				xfer->xferAsciiString(&type);
				priority = value;
				xfer->xferInt(&priority);
			}
		}
	}
	xfer->xferReal(&m_maxRetaliateDistance);
	xfer->xferReal(&m_chaseFromBehindLimit);
	xfer->xferReal(&m_meleeApproachDistance);
	xfer->xferReal(&m_meleeApproachTolerance);
	xfer->xferReal(&m_castleSiegeStandBackDistance);
	CRCGEN_LOG(("CRC after AI TAiData for frame %d is 0x%8.8X", TheGameLogic->getFrame(), ((XferCRC *)xfer)->getCRC()));

}

//-----------------------------------------------------------------------------
void TAiData::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

}

//-----------------------------------------------------------------------------
void TAiData::loadPostProcess()
{

}

//-----------------------------------------------------------------------------
void AI::crc( Xfer *xfer )
{

	xfer->xferSnapshot( m_pathfinder );
	CRCGEN_LOG(("CRC after AI pathfinder for frame %d is 0x%8.8X", TheGameLogic->getFrame(), ((XferCRC *)xfer)->getCRC()));

	AsciiString marker;
	TAiData *aiData = m_aiData;
	while (aiData)
	{
		marker = "MARKER:TAiData";
		xfer->xferAsciiString(&marker);
		xfer->xferSnapshot( aiData );
		aiData = aiData->m_next;
	}

	for (std::list<AIGroup *>::iterator groupIt = m_groupList.begin(); groupIt != m_groupList.end(); ++groupIt)
	{
		if (*groupIt)
		{
			marker = "MARKER:AIGroup";
			xfer->xferAsciiString(&marker);
			xfer->xferSnapshot( (*groupIt) );
		}
	}

}

//-----------------------------------------------------------------------------
void AI::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	UnsignedInt lastGroupID = m_nextGroupID;
	Int nextFormationID = m_nextFormationID;
	UnsignedInt groupCount = static_cast<UnsignedInt>(m_groupList.size());
	xfer->xferUnsignedInt(&lastGroupID);
	xfer->xferInt(&nextFormationID);
	xfer->xferUnsignedInt(&groupCount);

	if (!loading)
	{
		for (AIGroup* group : m_groupList)
		{
			xfer->xferUnsignedInt(&group->m_id);
			xfer->xferUnsignedInt(&group->m_memberListSize);
			for (const Object* member : group->m_memberList)
			{
				ObjectID id = member->getID();
				xfer->xferObjectID(&id);
			}
			xfer->xferReal(&group->m_speed);
			xfer->xferBool(&group->m_dirty);
		}
		return;
	}

	const UnsignedInt objectCount = TheGameLogic->getObjectCount();
	if (groupCount > objectCount || !m_groupList.empty() ||
		nextFormationID < NO_FORMATION_ID || nextFormationID == std::numeric_limits<Int>::max())
		throw SC_INVALID_DATA;

	UnsignedInt previousID = 0;
	for (UnsignedInt i = 0; i < groupCount; ++i)
	{
		UnsignedInt id = 0;
		UnsignedInt memberCount = 0;
		xfer->xferUnsignedInt(&id);
		xfer->xferUnsignedInt(&memberCount);
		if (id <= previousID || id > lastGroupID || memberCount == 0 || memberCount > objectCount)
			throw SC_INVALID_DATA;

		AIGroupPtr group = createGroup();
		group->m_id = id;
		for (UnsignedInt memberIndex = 0; memberIndex < memberCount; ++memberIndex)
		{
			ObjectID memberID = INVALID_ID;
			xfer->xferObjectID(&memberID);
			Object* member = TheGameLogic->findObjectByID(memberID);
			if (!member || member->getGroup())
				throw SC_INVALID_DATA;
			group->add(member);
		}
		if (group->m_memberListSize != memberCount)
			throw SC_INVALID_DATA;
		xfer->xferReal(&group->m_speed);
		xfer->xferBool(&group->m_dirty);
		previousID = id;
	}

	m_nextGroupID = lastGroupID;
	m_nextFormationID = static_cast<FormationID>(nextFormationID);
}

//-----------------------------------------------------------------------------
void AI::loadPostProcess()
{

}


