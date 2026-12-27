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

// AISkirmishPlayer.cpp
// Computerized opponent
// Author: Michael S. Booth, January 2002

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/ActionManager.h"
#include "Common/GameMemory.h"
#include "Common/GlobalData.h"
#include "Common/HordeEngagement.h"
#include "Common/INI.h"
#include "Common/MapObject.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/RetailAIKindOf.h"
#include "Common/RetailINIStartup.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/RotwkDuration.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingSort.h"
#include "Common/BuildAssistant.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicEvents.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Object.h"
#include "GameLogic/AISkirmishPlayer.h"
#include "GameLogic/CastleTemplateStore.h"
#include "GameLogic/RetailSkirmishSpending.h"
#include "GameLogic/RetailSkirmishAttackRules.h"
#include "GameLogic/RetailSkirmishBuildRules.h"
#include "GameLogic/RetailProximityCluster.h"
#include "GameLogic/HeroRoster.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/AI.h"
#include "GameLogic/HeldAttackRules.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/Module/DoCommandUpgrade.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/FoundationAIUpdate.h"
#include "GameLogic/Module/RetailGate.h"
#include "GameLogic/Module/GrantUpgradeCreate.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/RebuildHoleBehavior.h"
#include "GameLogic/Module/ReplaceSelfUpgrade.h"
#include "GameLogic/Module/SlaughterHordeContain.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/RetailStrategicChoice.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/ControlBar.h"

#include <array>
#include <cmath>
#include <limits>
#include <optional>

#include "Lib/Profile.h"

namespace
{
struct RetailArmyMember
{
	AsciiString type;
	Real share[3] = {};
};

constexpr Int RETAIL_ATTACK_WAVE_MIN_UNITS = 3;
constexpr size_t RETAIL_OPPORTUNITY_TEAM_CAP = 2;
constexpr Int RETAIL_STRUCTURE_TEAM_MINIMUM_LOW = 3;
constexpr Int RETAIL_STRUCTURE_TEAM_MINIMUM_HIGH = 5;
constexpr Real RETAIL_DEFENDED_TARGET_DISTANCE = 350.0f;
constexpr Real RETAIL_STRATEGIC_ENEMY_TARGET_BIAS = 100.0f;

enum RetailTacticalKind
{
	RETAIL_TARGET_ENEMY_STRUCTURE,
	RETAIL_TARGET_DEFENSIVE,
	RETAIL_TARGET_OPPORTUNITY,
	RETAIL_TARGET_EXPANSION,
	RETAIL_TARGET_TARGETLESS
};

const char* const retailTacticalKindNames[] = {
	"ENEMY_STRUCTURE", "DEFENSIVE", "OPPORTUNITY", "EXPANSION", "TARGETLESS", nullptr
};

enum class RetailAttackTactic
{
	SimpleAttack,
	FormationAttack,
	FlankAttack,
	PincerAttack,
	FeintAttack,
	BasePenetration,
	SimpleSiege,
	SiegeGates
};

struct RetailAttackTacticEntry
{
	RetailAttackTactic tactic;
	const char* name;
};

constexpr RetailAttackTacticEntry retailAttackTactics[] = {
	{RetailAttackTactic::SimpleAttack, "SimpleAttack"},
	{RetailAttackTactic::SimpleAttack, "SimpleAttack"},
	{RetailAttackTactic::FormationAttack, "FormationAttack"},
	{RetailAttackTactic::FormationAttack, "FormationAttack"},
	{RetailAttackTactic::FlankAttack, "FlankAttack"},
	{RetailAttackTactic::PincerAttack, "PincerAttack"},
	{RetailAttackTactic::FeintAttack, "FeintAttack"},
	{RetailAttackTactic::BasePenetration, "BasePenetration"},
	{RetailAttackTactic::SimpleSiege, "SimpleSiege"},
	{RetailAttackTactic::SiegeGates, "SiegeGates"},
};

Bool screensRetailOpportunity(const Object& object)
{
	if (!object.isKindOf(KINDOF_STRUCTURE) || !object.isKindOf(KINDOF_IMMOBILE) ||
		object.isEffectivelyDead() || object.getContainedBy() || object.isKindOf(KINDOF_INERT))
		return FALSE;
	if (object.isKindOf(KINDOF_DOZER_FACTORY))
		return TRUE;
	return !object.isKindOf(KINDOF_LINKED_TO_FLAG) && !object.isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) &&
		!object.isKindOf(KINDOF_DEFENSIVE_WALL) && !object.isKindOf(KINDOF_BASE_FOUNDATION) &&
		!object.isKindOf(KINDOF_IGNORE_FOR_VICTORY) && !object.isKindOf(KINDOF_WALL_UPGRADE) &&
		!object.isKindOf(KINDOF_WALL_HUB) && !object.isKindOf(KINDOF_WALL_SEGMENT) &&
		!object.isKindOf(KINDOF_WALL_GATE);
}

struct RetailPriorityRange
{
	Real low;
	Real high;
};

enum class RetailUpgradeScore
{
	Normal,
	Important,
	Force,
	Reject
};

constexpr Real RETAIL_HEURISTIC_UNIT_UPGRADE_PRIORITY = 9999.0f;
constexpr Real RETAIL_FORCED_RESEARCH_PRIORITY = -1.0f;
constexpr Int RETAIL_FORTRESS_PERIOD_BASE = 7;
constexpr Int RETAIL_FORTRESS_PERIOD_SECONDS = 5;
constexpr UnsignedInt RETAIL_FORTRESS_RICH_FUNDS = 2000;
constexpr Int RETAIL_FORTRESS_RICH_ODDS = 5;
constexpr Int RETAIL_FORTRESS_POOR_ODDS = 10;

Bool ownsRetailDozerFactory(const Player& player)
{
	for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
		if (object->getControllingPlayer() == &player && object->isKindOf(KINDOF_DOZER_FACTORY) &&
			!object->isEffectivelyDead())
			return TRUE;
	return FALSE;
}

Real rollRetailUpgradePriority(const RetailPriorityRange& range, Bool research)
{
	const auto [low, high] = std::minmax(range.low, range.high);
	if (!std::isfinite(low) || !std::isfinite(high))
		return 0.0f;
	if (research)
		return GameLogicRandomValueReal(low, high);
	const Int maxBound = std::numeric_limits<Int>::max() / 2;
	return GameLogicRandomValue(static_cast<Int>(std::clamp<double>(low, -maxBound, maxBound)),
		static_cast<Int>(std::clamp<double>(high, -maxBound, maxBound)));
}

struct RetailArmy
{
	AsciiString name;
	AsciiString side;
	AsciiString farm;
	AsciiString wallNode;
	std::vector<RetailArmyMember> members;
	std::vector<AsciiString> heroes;
	std::vector<AsciiString> scavengedBuildings;
	std::vector<AsciiString> offensiveBuildings;
	std::vector<Int> tacticalTargets;
	std::vector<Int> maxTeamsPerTarget;
	Real targetLifetimeSeconds = 90.0f;
	Real targetRetentionChance = 0.5f;
	Real defenseRecruitAllChance[3] = {0.0f, 0.0f, 0.5f};
	Int smallDefenseBuildings = 1;
	Int mediumDefenseBuildings = 4;
	Int maxRecruitsPerDefenseType = 0;
	Int maxOpportunityThreat = 0;
	Real rushSeconds = 120.0f;
	Real midgameSeconds = 420.0f;
	Int minimumFarms = 2;
	Int minimumFarmMoney = 300;
	Int perFarmValue = 70;
	Real farmPriorityPerSecond = 3.0f;
	Real rushFarmInterval = 20.0f;
	Real percentToSave[3] = {};
	Real fortressRebuildPriority = 1950.0f;
	Real structureRebuildModifier = 0.5f;
	Real defaultPriority = 100.0f;
	Real unitUpgradeChance = 0.3f;
	RetailPriorityRange unitUpgradePriority = {100.0f, 200.0f};
	RetailPriorityRange normalResearchPriority = {85.0f, 150.0f};
	RetailPriorityRange importantResearchPriority = {200.0f, 250.0f};
	Real lowUnitPriority[3] = {};
	Real mustUseCommandPoints[3] = {};
	Int attackRecruitDepth = 0;
	Int defenseRecruitDepth = 0;
	Int exploreRecruitDepth = 0;
};

struct RetailDifficulty
{
	AsciiString definition;
	AsciiString name;
	Int farmLimit = -1;
	Int farmChance[2] = {1, 1};
	Int offensiveTacticChance[2] = {1, 1};
	Int specialPowerChance[2] = {1, 1};
};

struct RetailBrutalCheats
{
	Real costReduction = 0.0f;
	Real timeReduction = 0.1f;
};

struct RetailCombatChain
{
	Int unit = -1;
	std::vector<Int> targets;
	std::vector<Real> modifiers;
};

struct RetailBaseLayout
{
	AsciiString side;
	AsciiString camp;
	AsciiString mapFilter;
	std::vector<Int> playerPositions;
	Bool rotate = TRUE;
};

struct RetailAITuning
{
	std::vector<RetailDifficulty> difficulties;
	std::vector<RetailBaseLayout> baseLayouts;
	std::array<RetailCombatChain, std::size(RetailAIKindOf::names) - 1> combatChains;
	RetailBrutalCheats brutal;
	std::vector<Int> disableAnyBasePositions;
	Bool disableBaseBuilding = FALSE;
	Bool disableEconomyBuilding = FALSE;
	Bool disableUnitBuilding = FALSE;
	Bool disableUnitUpgrading = FALSE;
	Bool disableScienceUpgrading = FALSE;
	Bool disableTacticalAI = FALSE;
	Bool disableTeamBuilding = FALSE;
	Bool disableWallBuilding = FALSE;
	Bool controlHumanSkirmishSides = FALSE;
	Real teamIdleCheckRadius = 50.0f;
	Real teamTimeUntilConsideredIdle = 3.0f;
	Real defenseTreeNodeRadius = 300.0f;
	Real defaultTargetThreatRadius = 0.0f;
	Int farmingThreshold = 0;
	Int armyQualityBias = 0;
	Int armyQuantityBias = 0;
	Int heroQualityBias = 0;
	Int mapControlBias = 0;
	Int baseStrengthBias = 0;
	Int ringOwnershipBias = 0;
	Int retreatChecksStartFrames = 0;
	Int retreatCheckIntervalFrames = 0;
	Int selfDestructFrames = 0;
};

std::vector<RetailArmy> retailArmies;
RetailAITuning retailTuning;
std::vector<RetailArmy> baseRetailArmies;
RetailAITuning baseRetailTuning;

struct RetailSkirmishPolicy
{
	const RetailArmy* army = nullptr;
	const RetailDifficulty* difficulty = nullptr;
};

RetailSkirmishPolicy retailPolicy(const Player& player)
{
	RetailSkirmishPolicy policy;
	for (const RetailArmy& army : retailArmies)
	{
		if (army.side.compareNoCase(player.getSide()) == 0)
		{
			policy.army = &army;
			break;
		}
	}
	const GameDifficulty level = player.getPlayerDifficulty();
	const char* const names[] = {"EASY", "NORMAL", "HARD", "BRUTAL"};
	if (level >= DIFFICULTY_EASY && level <= DIFFICULTY_BRUTAL)
	{
		for (const RetailDifficulty& difficulty : retailTuning.difficulties)
			if (difficulty.name.compareNoCase(names[level]) == 0)
				policy.difficulty = &difficulty;
	}
	return policy;
}

Int selectRetailBaseLayout(Player& player)
{
	const std::string_view path(TheGlobalData->m_mapName.str());
	const auto separator = path.find_last_of("/\\");
	const char* map = path.data() + (separator == std::string_view::npos ? 0 : separator + 1);
	const Int position = player.getMpStartIndex() + 1;
	const auto& disabled = retailTuning.disableAnyBasePositions;
	const Bool allowWildcard = std::find(disabled.begin(), disabled.end(), position) == disabled.end();
	std::vector<Int> choices;
	for (Int index = 0; index < static_cast<Int>(retailTuning.baseLayouts.size()); ++index)
	{
		const RetailBaseLayout& layout = retailTuning.baseLayouts[index];
		const Bool wildcard = layout.mapFilter.isEmpty() || layout.mapFilter.compareNoCase("<ANY>") == 0;
		if (layout.side.compareNoCase(player.getSide()) != 0 ||
			(wildcard ? !allowWildcard : layout.mapFilter.compareNoCase(map) != 0) ||
			(!layout.playerPositions.empty() &&
				std::find(layout.playerPositions.begin(), layout.playerPositions.end(), position) == layout.playerPositions.end()))
			continue;
		if (CastleTemplates::find(layout.camp, false))
			choices.push_back(index);
	}
	if (choices.empty())
		return -2;
	return choices.size() == 1 ? choices.front() : choices[GameLogicRandomValue(0, static_cast<Int>(choices.size()) - 1)];
}

void parseRetailBasePositions(INI* ini, void*, void* store, const void*)
{
	auto& positions = *static_cast<std::vector<Int>*>(store);
	for (const char* token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		positions.push_back(INI::scanInt(token));
}

void parseCombatChainTargets(INI* ini, void*, void* store, const void*)
{
	auto& targets = *static_cast<std::vector<Int>*>(store);
	for (const char* token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		targets.push_back(INI::scanIndexList(token, RetailAIKindOf::names));
}

void parseCombatChainModifiers(INI* ini, void*, void* store, const void*)
{
	auto& modifiers = *static_cast<std::vector<Real>*>(store);
	for (const char* token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		modifiers.push_back(INI::scanReal(token));
}

void parseCombatChain(INI* ini, void* instance, void*, const void*)
{
	ini->getNextToken();
	RetailCombatChain chain;
	static const FieldParse fields[] = {
		{ "Unit", INI::parseIndexList, RetailAIKindOf::names, offsetof(RetailCombatChain, unit) },
		{ "TargetTypes", parseCombatChainTargets, nullptr, offsetof(RetailCombatChain, targets) },
		{ "TargetPriorityModifiers", parseCombatChainModifiers, nullptr, offsetof(RetailCombatChain, modifiers) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(&chain, fields);
	auto& chains = static_cast<RetailAITuning*>(instance)->combatChains;
	if (chain.unit >= 0 && static_cast<size_t>(chain.unit) < chains.size())
		chains[chain.unit] = std::move(chain);
}

Int combatKind(const ThingTemplate& type)
{
	const auto& threats = type.getRotWKObjectData().threatBreakdowns;
	return threats.empty() ? -1 : threats.back().aiKindOf;
}

constexpr Int RETAIL_THREAT_CATEGORIES = 16;
constexpr Int RETAIL_CREEP_THREAT_KIND = 4;
constexpr Real RETAIL_BATTLE_SITE_RADIUS = 300.0f;
constexpr Real RETAIL_BATTLE_SITE_REACH = 300.0f;
constexpr Real RETAIL_BATTLE_SITE_MERGE = 600.0f;
constexpr size_t RETAIL_BATTLE_SITE_LIMIT = 20;
constexpr UnsignedInt RETAIL_BATTLE_SITE_RETENTION_SECONDS = 4;
constexpr Real RETAIL_ANTI_SITE_RANGE = 600.0f;
constexpr Real RETAIL_ANTI_SCAN_RANGE = 400.0f;
constexpr Real RETAIL_ANTI_RUSH_SHARE = 0.25f;
constexpr Real RETAIL_ANTI_FORCE_CHANCE = 0.0005f;

using RetailBattleSite = RetailBattleSiteRecord;
static_assert(std::tuple_size_v<decltype(RetailBattleSite::categories)> == RETAIL_THREAT_CATEGORIES);

struct RetailAntiStrategy
{
	KindOfType rushCounter;
	KindOfType target;
	KindOfType nearbyAlso;
	Int category;
};

const RetailAntiStrategy* retailAntiStrategy(SkirmishUpgradeHeuristic heuristic)
{
	static const RetailAntiStrategy cavalry{KINDOF_PIKE, KINDOF_CAVALRY, KINDOF_CAVALRY, 3};
	static const RetailAntiStrategy archer{KINDOF_CAVALRY, KINDOF_ARCHER, KINDOF_MONSTER, 1};
	static const RetailAntiStrategy special{KINDOF_INFANTRY, KINDOF_PIKE, KINDOF_PIKE, 2};
	static const RetailAntiStrategy infantry{KINDOF_ARCHER, KINDOF_INFANTRY, KINDOF_INFANTRY, 0};
	switch (heuristic)
	{
		case SkirmishUpgradeHeuristic::AntiCavalry:
			return &cavalry;
		case SkirmishUpgradeHeuristic::AntiArcher:
			return &archer;
		case SkirmishUpgradeHeuristic::AntiSpecial:
			return &special;
		case SkirmishUpgradeHeuristic::AntiInfantry:
			return &infantry;
		default:
			return nullptr;
	}
}

Bool isRetailThreatContributor(const Object& object)
{
	return object.isKindOf(KINDOF_CAN_ATTACK) || object.isKindOf(KINDOF_HERO) || object.isKindOf(KINDOF_SUPPORT);
}

Bool isRetailUnitRegistryKind(const Object& object)
{
	return !object.isKindOf(KINDOF_UNATTACKABLE) && !object.isKindOf(KINDOF_IMMOBILE) &&
		!object.isKindOf(KINDOF_STRUCTURE) && !object.isKindOf(KINDOF_SHIP) && isRetailThreatContributor(object);
}

const Object* retailTeamTarget(const Object& member)
{
	const Team* team = member.getTeam();
	const Object* target = team ? TheGameLogic->findObjectByID(team->getTeamTargetObjectID()) : nullptr;
	if (!target || target->isEffectivelyDead() || target->getContainedBy() ||
		(target->testStatus(OBJECT_STATUS_STEALTHED) && !target->testStatus(OBJECT_STATUS_DETECTED) &&
			!target->testStatus(OBJECT_STATUS_DISGUISED)))
		return nullptr;
	return target;
}

Real horizontalDistanceSquared(const Coord3D& a, const Coord3D& b)
{
	const Real dx = a.x - b.x;
	const Real dy = a.y - b.y;
	return dx * dx + dy * dy;
}

RetailBattleSite makeRetailBattleSite(const Player& player, const Coord3D& position)
{
	RetailBattleSite site;
	site.position = position;
	PartitionFilterPlayerAffiliation enemies(&player, ALLOW_ENEMIES, TRUE);
	PartitionFilterAlive alive;
	PartitionFilter* filters[] = { &enemies, &alive, nullptr };
	SimpleObjectIterator* objects = ThePartitionManager->iterateObjectsInRange(
		&position, RETAIL_BATTLE_SITE_RADIUS, FROM_CENTER_2D, filters, ITER_SORTED_BY_ID);
	MemoryPoolObjectHolder holder(objects);
	for (Object* object = objects->first(); object; object = objects->next())
	{
		if (!isRetailThreatContributor(*object) || player.getRelationship(object->getTeam()) != ENEMIES)
			continue;
		const Real threat = object->getRetailThreatValue();
		site.total += threat;
		const Int kind = combatKind(*object->getTemplate());
		if (kind >= 0 && kind < RETAIL_THREAT_CATEGORIES)
			site.categories[kind] += threat;
	}
	return site;
}

void addRetailBattleSite(const Player& player, std::vector<RetailBattleSite>& sites, const Coord3D& position,
	UnsignedInt frame)
{
	for (;;)
	{
		if (sites.size() >= RETAIL_BATTLE_SITE_LIMIT)
			sites.erase(sites.begin());
		auto nearest = sites.end();
		Real best = 0.0f;
		for (auto site = sites.begin(); site != sites.end(); ++site)
		{
			const Real distance = horizontalDistanceSquared(site->position, position);
			if (nearest == sites.end() || distance < best)
			{
				nearest = site;
				best = distance;
			}
		}
		if (nearest == sites.end() || best >= RETAIL_BATTLE_SITE_MERGE * RETAIL_BATTLE_SITE_MERGE)
			break;
		sites.erase(nearest);
	}
	sites.push_back(makeRetailBattleSite(player, position));
	sites.back().created = frame;
}

void registerRetailBattleSites(const Player& player, std::vector<RetailBattleSite>& sites, UnsignedInt frame)
{
	const Team* defaultTeam = player.getDefaultTeam();
	for (TeamPrototype* prototype : *player.getPlayerTeams())
	{
		for (DLINK_ITERATOR<Team> team = prototype->iterate_TeamInstanceList(); !team.done(); team.advance())
		{
			if (!team.cur() || team.cur() == defaultTeam)
				continue;
			for (DLINK_ITERATOR<Object> member = team.cur()->iterate_TeamMemberList(); !member.done(); member.advance())
			{
				const Object* unit = member.cur();
				if (!unit || !isRetailThreatContributor(*unit))
					continue;
				const AIUpdateInterface* ai = unit->getAI();
				const Object* victim = ai ? ai->getCurrentVictim() : nullptr;
				if (!victim || victim->isKindOf(KINDOF_STRUCTURE) ||
					combatKind(*victim->getTemplate()) == RETAIL_CREEP_THREAT_KIND ||
					horizontalDistanceSquared(*victim->getPosition(), *unit->getPosition()) >
						RETAIL_BATTLE_SITE_REACH * RETAIL_BATTLE_SITE_REACH)
					continue;
				addRetailBattleSite(player, sites, *victim->getPosition(), frame);
				break;
			}
		}
	}
}

Int classifyRetailBattleSite(const RetailBattleSite& site)
{
	if (site.total == 0.0f)
		return 0;
	Int best = 0;
	for (Int kind = 1; kind < RETAIL_THREAT_CATEGORIES; ++kind)
		if (site.categories[kind] > site.categories[best])
			best = kind;
	return best;
}

enum RetailThreatCategory : Int
{
	RETAIL_THREAT_INFANTRY = 0,
	RETAIL_THREAT_PIKEMAN = 2,
	RETAIL_THREAT_CAVALRY = 3,
	RETAIL_THREAT_STRUCTURE = 6,
	RETAIL_THREAT_SIEGE = 7,
	RETAIL_THREAT_WALL = 9,
	RETAIL_THREAT_BATTLE_TOWER = 11,
	RETAIL_THREAT_SPAM = 17,
};

constexpr Real RETAIL_THREAT_WEAK_MATCH = 0.25f;
constexpr Real RETAIL_THREAT_STRONG_MATCH = 1.5f;

RetailBattleSite scanRetailTargetThreat(const Player& player, const Coord3D& position, Real radius)
{
	RetailBattleSite record;
	record.position = position;
	if (radius <= 0.0f)
		return record;
	PartitionFilterPlayerAffiliation enemies(&player, ALLOW_ENEMIES, TRUE);
	PartitionFilterAlive alive;
	PartitionFilter* filters[] = { &enemies, &alive, nullptr };
	SimpleObjectIterator* objects = ThePartitionManager->iterateObjectsInRange(
		&position, radius, FROM_CENTER_2D, filters, ITER_SORTED_BY_ID);
	MemoryPoolObjectHolder holder(objects);
	for (Object* object = objects->first(); object; object = objects->next())
	{
		if (!isRetailThreatContributor(*object) || object->isKindOf(KINDOF_STRUCTURE) ||
			player.getRelationship(object->getTeam()) != ENEMIES)
			continue;
		const Real threat = object->getRetailThreatValue();
		if (threat <= 0.0f)
			continue;
		record.total += threat;
		const Int kind = combatKind(*object->getTemplate());
		if (kind < 0)
			record.total += threat;
		else if (kind < RETAIL_THREAT_CATEGORIES)
			record.categories[kind] += threat;
		else if (kind == RETAIL_THREAT_SPAM)
		{
			const Player* owner = object->getControllingPlayer();
			const Player* next = owner ? ThePlayerList->getNthPlayer(owner->getPlayerIndex() + 1) : nullptr;
			if (next && next->getDefaultTeam() && player.getRelationship(next->getDefaultTeam()) == ENEMIES)
				record.total += threat;
		}
	}
	return record;
}

Real weighRetailTeamMember(RetailBattleSite& record, Int kind, Real threat)
{
	auto& buckets = record.categories;
	Real* weak = nullptr;
	std::array<Real*, 3> strong{};
	switch (kind)
	{
		case RETAIL_THREAT_INFANTRY:
			weak = &buckets[RETAIL_THREAT_CAVALRY];
			strong = { &buckets[RETAIL_THREAT_PIKEMAN] };
			break;
		case RETAIL_THREAT_PIKEMAN:
			weak = &buckets[RETAIL_THREAT_INFANTRY];
			strong = { &buckets[RETAIL_THREAT_CAVALRY] };
			break;
		case RETAIL_THREAT_CAVALRY:
			weak = &buckets[RETAIL_THREAT_PIKEMAN];
			strong = { &buckets[RETAIL_THREAT_INFANTRY] };
			break;
		case RETAIL_THREAT_SIEGE:
			weak = &buckets[RETAIL_THREAT_CAVALRY];
			strong = { &buckets[RETAIL_THREAT_STRUCTURE], &buckets[RETAIL_THREAT_WALL], &buckets[RETAIL_THREAT_BATTLE_TOWER] };
			break;
		default:
			return threat;
	}
	if (*weak > 0.0f)
	{
		*weak -= threat * RETAIL_THREAT_WEAK_MATCH;
		return threat * RETAIL_THREAT_WEAK_MATCH;
	}
	for (Real* bucket : strong)
		if (bucket && *bucket > 0.0f)
		{
			*bucket -= threat;
			return threat * RETAIL_THREAT_STRONG_MATCH;
		}
	return threat;
}

AISkirmishPlayer::RetailThreatAdmission admitRetailTeamAgainstThreat(const std::vector<RetailBattleSite>& sites,
	RetailBattleSite record, Real selectedThreat, const std::vector<const Object*>& team)
{
	AISkirmishPlayer::RetailThreatAdmission result;
	const RetailBattleSite* largest = nullptr;
	for (const RetailBattleSite& site : sites)
		if (site.total > (largest ? largest->total : 0.0f))
			largest = &site;
	if (largest && largest->total > selectedThreat)
	{
		record = *largest;
		result.battleSite = TRUE;
	}
	result.required = record.total;
	for (auto member = team.rbegin(); member != team.rend(); ++member)
		if (*member && isRetailThreatContributor(**member))
			result.strength += weighRetailTeamMember(record, combatKind(*(*member)->getTemplate()), (*member)->getRetailThreatValue());
	result.admitted = result.required <= result.strength;
	return result;
}

void parseArmyMember(INI* ini, void* instance, void*, const void*)
{
	ini->getNextToken();
	auto& army = *static_cast<RetailArmy*>(instance);
	RetailArmyMember member;
	static const FieldParse fields[] = {
		{ "Unit", INI::parseAsciiString, nullptr, offsetof(RetailArmyMember, type) },
		{ "PercentageOfArmyPhase1", INI::parseReal, nullptr, offsetof(RetailArmyMember, share) },
		{ "PercentageOfArmyPhase2", INI::parseReal, nullptr, offsetof(RetailArmyMember, share) + sizeof(Real) },
		{ "PercentageOfArmyPhase3", INI::parseReal, nullptr, offsetof(RetailArmyMember, share) + 2 * sizeof(Real) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(&member, fields);
	if (member.type.isNotEmpty())
		army.members.push_back(member);
}

void parseTacticalTargetKinds(INI* ini, void*, void* store, const void*)
{
	std::vector<Int> targets;
	for (const char* token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		targets.push_back(INI::scanIndexList(token, retailTacticalKindNames));
	*static_cast<std::vector<Int>*>(store) = std::move(targets);
}

void parseTacticalTeamLimits(INI* ini, void*, void* store, const void*)
{
	std::vector<Int> limits;
	for (const char* token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		limits.push_back(INI::scanInt(token));
	*static_cast<std::vector<Int>*>(store) = std::move(limits);
}

void parseRetailTemplateAssignment(INI* ini, void*, void* store, const void*)
{
	ini->getNextToken();
	static const FieldParse fields[] = {
		{ "TemplateName", INI::parseAsciiString, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(store, fields);
}

void parseDifficultyProbability(INI* ini, void*, void* store, const void*)
{
	const Int numerator = INI::scanInt(ini->getNextToken(ini->getSepsColon()));
	const Int denominator = INI::scanInt(ini->getNextToken(ini->getSepsColon()));
	if (denominator < 1)
		throw INI_INVALID_DATA;
	auto* chance = static_cast<Int*>(store);
	chance[0] = numerator;
	chance[1] = denominator;
}

void parseDifficultyTuning(INI* ini, void* instance, void*, const void*)
{
	const AsciiString definition = ini->getNextToken();
	auto& difficulties = static_cast<RetailAITuning*>(instance)->difficulties;
	const auto existing = std::find_if(difficulties.begin(), difficulties.end(), [&](const RetailDifficulty& current) {
		return current.definition.compareNoCase(definition) == 0;
	});
	RetailDifficulty difficulty = existing == difficulties.end() ? RetailDifficulty{} : *existing;
	difficulty.definition = definition;
	static const FieldParse fields[] = {
		{ "Difficulty", INI::parseAsciiString, nullptr, offsetof(RetailDifficulty, name) },
		{ "EconomyMaxFarms", INI::parseInt, nullptr, offsetof(RetailDifficulty, farmLimit) },
		{ "EconomyUpgradeProbability", parseDifficultyProbability, nullptr, offsetof(RetailDifficulty, farmChance) },
		{ "OffensiveTacticActivationProbability", parseDifficultyProbability, nullptr, offsetof(RetailDifficulty, offensiveTacticChance) },
		{ "SpecialPowerActivationProbability", parseDifficultyProbability, nullptr, offsetof(RetailDifficulty, specialPowerChance) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(&difficulty, fields);
	if (existing != difficulties.end())
		*existing = std::move(difficulty);
	else if (difficulty.name.isNotEmpty())
		difficulties.push_back(std::move(difficulty));
}

void parseBrutalCheats(INI* ini, void*, void* store, const void*)
{
	ini->getNextToken();
	static const FieldParse fields[] = {
		{ "BuildCostReduction", INI::parsePercentToReal, nullptr, offsetof(RetailBrutalCheats, costReduction) },
		{ "BuildTimeReduction", INI::parsePercentToReal, nullptr, offsetof(RetailBrutalCheats, timeReduction) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(store, fields);
}

const CommandSet* retailCommands(const Object& object)
{
	return TheRetailCommandCatalog->findCommandSet(object.getCommandSetString());
}

Bool matchesArmyType(const ThingTemplate& button, const ThingTemplate& member)
{
	return &button == &member ||
		RetailSkirmishBuildRules::armyMemberMatches(button.getName().str(), member.getName().str(),
			member.getRotWKObjectData().equivalentTo);
}

Real tacticalDistanceSquared(const Coord3D& a, const Coord3D& b)
{
	const Coord3D delta = a - b;
	return sqr(delta.x) + sqr(delta.y) + sqr(delta.z);
}

const AttachUpdate* retailRingAttachment(const Object& object)
{
	return object.isKindOf(KINDOF_ONE_RING)
		? static_cast<const AttachUpdate*>(object.findUpdateModule(NAMEKEY("AttachUpdate"))) : nullptr;
}

Bool canCollectRetailRing(const Object& unit, const AttachUpdate& ring)
{
	if (ring.canAttachTo(unit))
		return TRUE;
	const auto* horde = HordeContain::get(&unit);
	return horde && std::any_of(horde->getContainedItemsList()->begin(), horde->getContainedItemsList()->end(),
		[&](const Object* member) { return ring.canAttachTo(*member); });
}

Object* findRetailRingCitadel(Object& courier, const std::vector<Object*>& owned)
{
	std::vector<Object*> destinations;
	for (Object* building : owned)
	{
		const auto* citadel = dynamic_cast<const CitadelSlaughterHordeContain*>(building->getContain());
		if (citadel && citadel->canAcceptRingCarrier(&courier) &&
			TheActionManager->canEnterObject(&courier, building, CMD_FROM_AI, CHECK_CAPACITY))
			destinations.push_back(building);
	}
	if (destinations.size() < 2)
		return destinations.empty() ? nullptr : destinations.front();

	const auto rank = [&](const Object* object) {
		return std::make_pair(tacticalDistanceSquared(*object->getPosition(), *courier.getPosition()), object->getID());
	};
	std::sort(destinations.begin(), destinations.end(), [&](const Object* a, const Object* b) { return rank(a) < rank(b); });
	const auto reachable = std::find_if(destinations.begin(), destinations.end(), [&](const Object* destination) {
		return TheAI->pathfinder()->slowDoesPathExist(&courier, courier.getPosition(), destination->getPosition(), destination->getID());
	});
	return reachable != destinations.end() ? *reachable : destinations.front();
}

Bool isRetailDefenseRecruit(const Object& object)
{
	return HeldAttackRules::availableToPlanner(object, TheGameLogic->getFrame()) &&
		!object.isKindOf(KINDOF_UNATTACKABLE) && !object.isKindOf(KINDOF_STRUCTURE) &&
		(object.isKindOf(KINDOF_SHIP) || (!object.isKindOf(KINDOF_IMMOBILE) &&
			(object.isKindOf(KINDOF_CAN_ATTACK) || object.isKindOf(KINDOF_HERO) || object.isKindOf(KINDOF_SUPPORT))));
}

Bool isRetailFarmRaider(const Object& object)
{
	return !object.isKindOf(KINDOF_ARCHER) && !object.isKindOf(KINDOF_HERO) &&
		!object.isKindOf(KINDOF_DOZER) && !object.isKindOf(KINDOF_MACHINE);
}

const Waypoint* retailPlayerStart(Player& player)
{
	const Int index = player.getMpStartIndex();
	if (index < 0 || index >= MAX_PLAYER_COUNT)
		return nullptr;
	AsciiString name;
	name.format("Player_%d_Start", index + 1);
	return TheTerrainLogic->getWaypointByName(name);
}

Bool retailStartAllowsFlanking(Player& player)
{
	const Waypoint* start = retailPlayerStart(player);
	if (!start)
		return TRUE;
	for (MapObject* entry = MapObject::getFirstMapObject(); entry; entry = entry->getNext())
		if (entry->isWaypoint() && entry->getWaypointID() == start->getID())
		{
			Bool hasType;
			constexpr Int excludedStartType = 5;
			return entry->getProperties()->getInt(NAMEKEY("waypointType"), &hasType) != excludedStartType;
		}
	return TRUE;
}

Bool isRetailTacticVisible(const Object& object, Int playerIndex)
{
	const ObjectShroudStatus shroud = object.getShroudedStatus(playerIndex);
	return (shroud == OBJECTSHROUD_CLEAR || shroud == OBJECTSHROUD_PARTIAL_CLEAR) &&
		(!object.testStatus(OBJECT_STATUS_STEALTHED) || object.testStatus(OBJECT_STATUS_DETECTED));
}

Bool canRetailTacticAttack(const Object& unit, const Object& target)
{
	if (!unit.getAI()->canAcceptRetailPlannerOrder(TRUE))
		return FALSE;
	const CanAttackResult result = unit.getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, &target, CMD_FROM_AI);
	return result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
}

Bool issueRetailTacticAttack(Object& unit, Object& target)
{
	if (auto* horde = static_cast<HordeAIUpdate*>(unit.findUpdateModule(NAMEKEY("HordeAIUpdate"))))
		return horde->issuePlannerOrder(&target, *target.getPosition());
	return unit.getAI()->issueRetailPlannerAttack(&target);
}

Bool isRetailRaidBuilding(const Object& building)
{
	if (!building.isKindOf(KINDOF_STRUCTURE) || building.isKindOf(KINDOF_LINKED_TO_FLAG) ||
		building.isKindOf(KINDOF_BASE_FOUNDATION) || building.isKindOf(KINDOF_INERT) ||
		building.isKindOf(KINDOF_UNATTACKABLE) || building.isEffectivelyDead())
		return FALSE;
	const auto* gate = GateOpenAndCloseBehavior::find(&building);
	return !gate || !gate->wantsOpen();
}

Real tacticalDistance(const Coord3D& a, const Coord3D& b)
{
	return WWMath::SqrtfOrigin(tacticalDistanceSquared(a, b) + sqr(a.z - b.z));
}

Int retailRaidWeight(const Object& building, const Coord3D& center, const Coord3D& enemyBase)
{
	const Coord3D point = *building.getPosition();
	constexpr Real clearance = 275.0f;
	const Real fromBase = tacticalDistance(point, enemyBase);
	if (fromBase <= clearance)
		return 0;
	const Coord3D route = enemyBase - center;
	const Coord3D offset = point - center;
	const Real routeLength = tacticalDistance(center, enemyBase);
	const Real projection = route.x * offset.x + route.y * offset.y + route.z * offset.z;
	const Real fromTeam = tacticalDistance(point, center);
	if (routeLength > 0.0f && projection >= sqr(routeLength) &&
		sqr(fromTeam) - sqr(projection / routeLength) < sqr(clearance))
		return 0;
	const Real production = AttributeModifiers::productionFactor(&building);
	const Real resourceWeight = production > 2.0f ? production * 0.5f : 1.0f;
	return std::max(5, static_cast<Int>((std::max(5000.0f, routeLength) + fromBase - fromTeam) * resourceWeight * 0.01f));
}

Object* chooseRetailRaidBuilding(std::vector<std::pair<Int, Object*>>& targets, Bool weighted)
{
	if (targets.empty())
		return nullptr;
	if (!weighted)
		return targets[GameLogicRandomValue(0, static_cast<Int>(targets.size()) - 1)].second;
	std::map<Int, Object*> byWeight;
	Int total = 0;
	for (const auto& [weight, building] : targets)
	{
		if (weight <= 0)
			continue;
		byWeight.emplace(weight, building);
		total += weight;
	}
	if (byWeight.empty())
		return nullptr;
	if (GameLogicRandomValue(0, 3) != 0)
		return std::prev(byWeight.end())->second;
	const Int roll = GameLogicRandomValue(0, total);
	Int accumulated = 0;
	for (const auto& [weight, building] : byWeight)
	{
		accumulated += weight;
		if (roll < accumulated)
			return building;
	}
	return std::prev(byWeight.end())->second;
}

using RetailDefenseCluster = RetailProximityCluster<Object*>;

std::vector<RetailDefenseCluster> makeDefenseClusters(std::vector<Object*> structures, Real nodeRadius)
{
	std::sort(structures.begin(), structures.end(), [](const Object* a, const Object* b) {
		return a->getID() < b->getID();
	});
	return buildRetailProximityClusters(structures, nodeRadius, [](const Object* building) -> const Coord3D&
	{
		return *building->getPosition();
	});
}

Bool isRetailFortressKeep(const ThingTemplate& type)
{
	return type.isKindOf(KINDOF_COMMANDCENTER) && type.isKindOf(KINDOF_CASTLE_KEEP);
}

Bool isRetailFortress(const ThingTemplate& type)
{
	if (isRetailFortressKeep(type))
		return TRUE;
	if (!type.isKindOf(KINDOF_BASE_SITE))
		return FALSE;
	const ModuleInfo& modules = type.getBehaviorModuleInfo();
	for (Int i = 0; i < modules.getCount(); ++i)
		if (modules.getNthName(i) == "CastleBehavior")
			return TRUE;
	return FALSE;
}

const ThingTemplate* automaticReplacement(const ThingTemplate& building)
{
	const auto triggerNames = [](const UpgradeModuleData& data) -> const std::vector<AsciiString>& {
		const auto& mux = data.m_upgradeMuxData;
		return mux.m_activationUpgradeNames.empty() ? mux.m_triggerUpgradeNames : mux.m_activationUpgradeNames;
	};
	const ModuleInfo& modules = building.getBehaviorModuleInfo();
	for (Int i = 0; i < modules.getCount(); ++i)
	{
		if (modules.getNthName(i) != "DoCommandUpgrade")
			continue;
		const auto* command = static_cast<const DoCommandUpgradeModuleData*>(modules.getNthData(i));
		const CommandButton* button = TheRetailCommandCatalog->findCommandButton(command->m_grantCommand);
		const UpgradeTemplate* upgrade = button ? button->getUpgradeTemplate() : nullptr;
		const auto& triggers = triggerNames(*command);
		if (!upgrade || button->getCommandType() != GUI_COMMAND_OBJECT_UPGRADE || triggers.size() != 1)
			continue;
		Bool automatic = FALSE;
		for (Int j = 0; j < modules.getCount(); ++j)
		{
			if (modules.getNthName(j) == "GrantUpgradeCreate" &&
				static_cast<const GrantUpgradeCreateModuleData*>(modules.getNthData(j))->m_upgradeName == triggers.front())
				automatic = TRUE;
		}
		if (!automatic)
			continue;
		for (Int j = 0; j < modules.getCount(); ++j)
		{
			if (modules.getNthName(j) != "ReplaceSelfUpgrade")
				continue;
			const auto* replacement = static_cast<const ReplaceSelfUpgradeModuleData*>(modules.getNthData(j));
			const auto& activators = triggerNames(*replacement);
			if (activators.size() == 1 && activators.front() == upgrade->getUpgradeName() && !replacement->m_replacements.empty())
				return TheThingFactory->findTemplate(replacement->m_replacements.front(), FALSE);
		}
	}
	return nullptr;
}

void chooseRetailDwarvenEra(Player& player, Object& keep)
{
	const UpgradeTemplate* lotr = TheUpgradeCenter->findUpgrade("Upgrade_LotRErebor");
	const UpgradeTemplate* hobbit = TheUpgradeCenter->findUpgrade("Upgrade_HobbitErebor");
	const UpgradeTemplate* lotrAI = TheUpgradeCenter->findUpgrade("Upgrade_LotREreborAI");
	const UpgradeTemplate* hobbitAI = TheUpgradeCenter->findUpgrade("Upgrade_HobbitEreborAI");
	if (!lotr || !hobbit || !lotrAI || !hobbitAI ||
		player.hasUpgradeComplete(lotrAI) || player.hasUpgradeComplete(hobbitAI))
		return;
	if (player.hasUpgradeComplete(lotr))
		player.addUpgrade(lotrAI, UPGRADE_STATUS_COMPLETE);
	else if (player.hasUpgradeComplete(hobbit))
		player.addUpgrade(hobbitAI, UPGRADE_STATUS_COMPLETE);
	else if (!player.hasUpgradeInProduction(lotr) && !player.hasUpgradeInProduction(hobbit))
	{
		const CommandSet* set = retailCommands(keep);
		ProductionUpdateInterface* production = keep.getProductionUpdateInterface();
		if (!set || !production || production->getProductionCount() != 0)
			return;
		for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
		{
			const CommandButton* button = set->getCommandButton(slot);
			const UpgradeTemplate* upgrade = button ? button->getUpgradeTemplate() : nullptr;
			if (upgrade && (upgrade == lotr || upgrade == hobbit) && button->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE &&
				HeroRoster::buttonUpgradesMet(button, &player, &keep) && production->queueUpgrade(upgrade))
				break;
		}
	}
}

Object* constructRetailBuildingAt(Object& builder, const ThingTemplate& type, Coord3D point, Real angle,
	UnsignedInt flags = BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP |
		BuildAssistant::CLEAR_PATH | BuildAssistant::USE_QUICK_PATHFIND | BuildAssistant::SUPPRESS_BUILD_BIBS)
{
	Player* player = builder.getControllingPlayer();
	if (TheBuildAssistant->isLocationLegalToBuild(&point, &type, angle, flags, &builder, player) != LBC_OK)
		return nullptr;
	point.z = TheTerrainLogic->getGroundHeight(point.x, point.y);
	return builder.getAI()->getDozerAIInterface()->construct(&type, &point, angle, player, FALSE);
}

Object* constructRetailBuildingAt(Object& builder, const ThingTemplate& type, Coord3D point)
{
	return constructRetailBuildingAt(builder, type, point, type.getPlacementViewAngle());
}

Coord3D retailLayoutSite(const CastleTemplates::Member& member, const Coord3D& origin, Real rotation)
{
	const Real cosine = WWMath::CosTrig(rotation);
	const Real sine = WWMath::SinTrig(rotation);
	return {origin.x + member.offsetX * cosine - member.offsetY * sine,
		origin.y + member.offsetX * sine + member.offsetY * cosine, origin.z};
}

struct RetailLumberGrove
{
	Coord3D anchor;
	Coord3D tree;
};

Bool isRetailExpansionMarker(const ThingTemplate& type)
{
	if (type.getEditorSorting() != ES_STRUCTURE)
		return FALSE;
	if (!type.isKindOf(KINDOF_TACTICAL_MARKER) || !type.isKindOf(KINDOF_INERT) ||
		!type.isKindOf(KINDOF_NO_COLLIDE) || !type.isKindOf(KINDOF_UNATTACKABLE) ||
		!type.isKindOf(KINDOF_IMMOBILE) || !type.isKindOf(KINDOF_IGNORED_IN_GUI))
		return FALSE;
	if (type.isKindOf(KINDOF_THREAT_FINDER) || type.isKindOf(KINDOF_ENVIRONMENT) || type.isKindOf(KINDOF_CAN_ATTACK))
		return FALSE;
	const ModuleInfo& modules = type.getBehaviorModuleInfo();
	for (Int index = 0; index < modules.getCount(); ++index)
	{
		const AsciiString name = modules.getNthName(index);
		if (name == "FireWeaponUpdate" || name == "AttributeModifierAuraUpdate" || name == "LifetimeUpdate")
			return FALSE;
	}
	return TRUE;
}

std::vector<const MapObject*> findRetailFarmSites(const Coord3D& home)
{
	std::vector<const MapObject*> sites;
	for (const MapObject* marker = MapObject::getFirstMapObject(); marker; marker = marker->getNext())
	{
		const ThingTemplate* type = marker->getThingTemplate();
		if (!type || !isRetailExpansionMarker(*type))
			continue;
		const Coord3D& position = *marker->getLocation();
		if (std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z) && std::isfinite(marker->getAngle()))
			sites.push_back(marker);
	}
	const auto distance = [&](const MapObject* marker) { return (*marker->getLocation() - home).lengthSqr(); };
	std::stable_sort(sites.begin(), sites.end(), [&](const MapObject* a, const MapObject* b) {
		return distance(a) < distance(b);
	});
	return sites;
}

Bool hasRetailExpansionMarkerNear(const Coord3D& center, Real radius)
{
	const Real limitSquared = radius * radius;
	for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (!isRetailExpansionMarker(*object->getTemplate()))
			continue;
		const Coord3D delta = *object->getPosition() - center;
		if (delta.x * delta.x + delta.y * delta.y + delta.z * delta.z < limitSquared)
			return TRUE;
	}
	return FALSE;
}

std::vector<RetailLumberGrove> findRetailLumberGroves(const Coord3D* home, const std::vector<Object*>& farms,
	const std::vector<Object*>& mills)
{
	std::vector<RetailLumberGrove> groves;
	const auto addGrove = [&](const Coord3D& anchor, size_t minimumTrees) {
		Coord3D tree{};
		if (!TheTerrainLogic->findNearestHarvestTree(anchor, 400.0f, {}, tree) ||
			std::any_of(mills.begin(), mills.end(), [&](const Object* mill) {
				return tacticalDistanceSquared(tree, *mill->getPosition()) < sqr(300.0f);
			}))
			return;
		std::vector<Coord3D> counted{tree};
		Coord3D otherTree{};
		while (counted.size() < minimumTrees && TheTerrainLogic->findNearestHarvestTree(tree, 300.0f, counted, otherTree))
			counted.push_back(otherTree);
		if (counted.size() == minimumTrees)
			groves.push_back({anchor, tree});
	};
	if (home && !hasRetailExpansionMarkerNear(*home, 900.0f))
	{
		const Coord3D offsets[] = {{500.0f, 0, 0}, {-500.0f, 0, 0}, {0, 500.0f, 0}, {0, -500.0f, 0}};
		for (const Coord3D& offset : offsets)
			addGrove(*home + offset, 3);
	}
	if (groves.empty())
		for (const Object* farm : farms)
		{
			const Coord3D& anchor = *farm->getPosition();
			if (std::none_of(mills.begin(), mills.end(), [&](const Object* mill) {
				return tacticalDistanceSquared(anchor, *mill->getPosition()) < sqr(300.0f);
			}))
				addGrove(anchor, 4);
		}
	return groves;
}

Object* placeRetailLumberMill(Object& builder, const ThingTemplate& mill, const RetailLumberGrove& grove, const Coord3D* home)
{
	Coord3D direction = grove.anchor - grove.tree;
	const Real length = WWMath::SqrtfOrigin(direction.lengthSqr());
	if (length > 0.0f)
		direction.scale(1.0f / length);
	Coord3D approach = direction;
	approach.scale(50.0f - std::min(length, 300.0f));
	Coord3D point = grove.anchor + approach;
	constexpr Real baseClearance = 500.0f;
	const auto clearsHome = [&](const Coord3D& candidate) {
		return !home || (candidate - *home).lengthSqr() >= sqr(baseClearance);
	};
	if (!clearsHome(point))
	{
		direction = point - *home;
		const Real distance = WWMath::SqrtfOrigin(direction.lengthSqr());
		if (distance > 0.0f)
		{
			direction.scale(1.0f / distance);
			Coord3D offset = direction;
			offset.scale(550.0f);
			point = *home + offset;
		}
	}
	const auto trySite = [&](const Coord3D& position) -> Object* {
		return constructRetailBuildingAt(builder, mill, position, mill.getPlacementViewAngle(),
			BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP |
			BuildAssistant::FAIL_STEALTHED_WITHOUT_FEEDBACK | BuildAssistant::SUPPRESS_BUILD_BIBS);
	};
	Coord3D step = direction;
	step.scale(45.0f);
	if (!step.is(0.0f))
	{
		Bool reversed = FALSE;
		for (Int attempt = 1; attempt <= 7; ++attempt)
		{
			Coord3D offset{step.x * attempt, step.y * attempt, step.z};
			if (!clearsHome(point + offset))
			{
				if (!clearsHome(point - offset))
					continue;
				offset = -offset;
				if (!reversed)
				{
					step = -step;
					reversed = TRUE;
					attempt = 0;
				}
			}
			const Coord3D candidate = point + offset;
			if (Object* site = trySite(candidate))
				return site;
		}
	}
	for (Int i = 0; i < 7; ++i)
	{
		const Real angle = GameLogicRandomValueReal(0.0f, 6.283185307f);
		const Real radius = GameLogicRandomValueReal(40.0f, 200.0f);
		Coord3D offset{WWMath::CosTrig(angle) * radius, WWMath::SinTrig(angle) * radius, 0.0f};
		if (!clearsHome(point + offset))
			offset = -offset;
		const Coord3D candidate = point + offset;
		if (!clearsHome(candidate))
			continue;
		if (Object* site = trySite(candidate))
			return site;
	}
	return nullptr;
}

const ThingTemplate* retailLumberMillOffer(Object& builder, const ThingTemplate& planned)
{
	const CommandSet* set = retailCommands(builder);
	if (!set)
		return nullptr;
	for (Int i = 0; i < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++i)
	{
		const CommandButton* button = set->getCommandButton(i);
		const ThingTemplate* type = button ? button->getThingTemplate() : nullptr;
		if (type && type->isEquivalentTo(&planned) && button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT &&
			button->getRequiredRank() <= builder.getExperienceTracker()->getRank() &&
			HeroRoster::buttonUpgradesMet(button, builder.getControllingPlayer(), &builder))
			return type;
	}
	return nullptr;
}

Bool isSpacedFromFarms(const Coord3D& point, const std::vector<Coord3D>& farms, Real minSpacing)
{
	for (const Coord3D& farm : farms)
	{
		if (!RetailSkirmishBuildRules::isFarmSiteSpaced(tacticalDistanceSquared(point, farm), minSpacing))
			return FALSE;
	}
	return TRUE;
}

Bool placeRetailBuilding(Object& builder, const ThingTemplate& type, const Coord3D& center,
	const std::vector<Coord3D>* existingFarms = nullptr)
{
	static const Coord2D directions[] = {
		{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}
	};
	const auto sweep = [&](Real maxDistance, Real minFarmSpacing) {
		for (Real distance = 100.0f; distance <= maxDistance; distance += 25.0f)
		{
			for (const Coord2D& direction : directions)
			{
				const Coord3D point = {center.x + direction.x * distance, center.y + direction.y * distance, 0.0f};
				if (existingFarms && !isSpacedFromFarms(point, *existingFarms, minFarmSpacing))
					continue;
				if (constructRetailBuildingAt(builder, type, point))
					return TRUE;
			}
		}
		return FALSE;
	};
	if (existingFarms)
	{
		if (sweep(1200.0f, RetailSkirmishBuildRules::FARM_MIN_SPACING))
			return TRUE;
		return sweep(1200.0f, RetailSkirmishBuildRules::FARM_FALLBACK_SPACING);
	}
	return sweep(700.0f, 0.0f);
}

Coord2D retailWallFacing(const Player& player, const Coord3D& center)
{
	const Object* nearest = nullptr;
	Real distance = 0.0f;
	for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		const Player* owner = object->getControllingPlayer();
		if (!owner || !owner->isPlayableSide() || !owner->isPlayerActive() || object->isEffectivelyDead() ||
			!isRetailFortressKeep(*object->getTemplate()) || player.getRelationship(object->getTeam()) != ENEMIES)
			continue;
		const Real candidate = tacticalDistanceSquared(*object->getPosition(), center);
		if (!nearest || std::make_pair(candidate, object->getID()) < std::make_pair(distance, nearest->getID()))
		{
			nearest = object;
			distance = candidate;
		}
	}
	if (!nearest)
		return {};
	const Coord3D delta = *nearest->getPosition() - center;
	const Real length = WWMath::SqrtfOrigin(sqr(delta.x) + sqr(delta.y));
	return length > 0.0f ? Coord2D{delta.x / length, delta.y / length} : Coord2D{};
}

Object* placeRetailWallNode(Object& builder, const ThingTemplate& type, const Coord3D& center, const Coord2D& forward, size_t node)
{
	static const Real diagonal = WWMath::SqrtfOrigin(0.5f);
	static const Coord2D angles[] = {
		{1, 0}, {diagonal, -diagonal}, {diagonal, diagonal}, {0, -1},
		{0, 1}, {-diagonal, -diagonal}, {-diagonal, diagonal}, {-1, 0}
	};
	const Coord2D direction{
		forward.x * angles[node].x - forward.y * angles[node].y,
		forward.x * angles[node].y + forward.y * angles[node].x
	};
	for (Real distance = 400.0f; distance <= 660.0f; distance += 20.0f)
	{
		const Coord3D point{center.x + direction.x * distance, center.y + direction.y * distance, 0.0f};
		if (Object* hub = constructRetailBuildingAt(builder, type, point))
			return hub;
	}
	return nullptr;
}
}

void AISkirmishPlayer::loadRetailData()
{
	retailArmies.clear();
	retailTuning = {};
	if (!RetailINIStartup::loadSubsystem("TheBaseTemplateLibrary"))
	{
		INI ini;
		ini.load("Data\\INI\\Default\\SkirmishAIData.ini", INI_LOAD_OVERWRITE, nullptr);
	}
	baseRetailArmies = retailArmies;
	baseRetailTuning = retailTuning;
}

void RetailSkirmishSpending::resetMapPolicies()
{
	retailArmies = baseRetailArmies;
	retailTuning = baseRetailTuning;
}

Bool AISkirmishPlayer::rollRetailSpecialPowerActivation(const Player& player)
{
	const RetailDifficulty* difficulty = retailPolicy(player).difficulty;
	if (!difficulty)
		return TRUE;
	const Int* chance = difficulty->specialPowerChance;
	return chance[0] >= chance[1] || GameLogicRandomValue(0, chance[1] - 1) < chance[0];
}

void AISkirmishPlayer::parseRetailBase(INI* ini)
{
	static const FieldParse fields[] = {
		{ "Side", INI::parseAsciiString, nullptr, offsetof(RetailBaseLayout, side) },
		{ "Map", INI::parseQuotedAsciiString, nullptr, offsetof(RetailBaseLayout, camp) },
		{ "GameMapToUseOn", INI::parseQuotedAsciiString, nullptr, offsetof(RetailBaseLayout, mapFilter) },
		{ "PlayerPositions", parseRetailBasePositions, nullptr, offsetof(RetailBaseLayout, playerPositions) },
		{ "AllowsArbirtaryRotation", INI::parseBool, nullptr, offsetof(RetailBaseLayout, rotate) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->getNextToken();
	RetailBaseLayout layout;
	ini->initFromINI(&layout, fields);
	if (layout.side.isNotEmpty() && layout.camp.isNotEmpty())
		retailTuning.baseLayouts.push_back(std::move(layout));
}

void AISkirmishPlayer::parseRetailArmy(INI* ini)
{
	const AsciiString name = ini->getNextToken();
	const auto existing = std::find_if(retailArmies.begin(), retailArmies.end(), [&](const RetailArmy& army) {
		return army.name.compareNoCase(name) == 0;
	});
	RetailArmy army = existing == retailArmies.end() ? RetailArmy{} : *existing;
	army.name = name;
	static const FieldParse fields[] = {
		{ "Side", INI::parseAsciiString, nullptr, offsetof(RetailArmy, side) },
		{ "AIEconomyAssigment", parseRetailTemplateAssignment, nullptr, offsetof(RetailArmy, farm) },
		{ "AIWallNodeAssignment", parseRetailTemplateAssignment, nullptr, offsetof(RetailArmy, wallNode) },
		{ "ArmyMemberDefinition", parseArmyMember, nullptr, 0 },
		{ "HeroBuildOrder", INI::parseAsciiStringVector, nullptr, offsetof(RetailArmy, heroes) },
		{ "PhaseDuration_Rush", INI::parseReal, nullptr, offsetof(RetailArmy, rushSeconds) },
		{ "PhaseDuration_MidGame", INI::parseReal, nullptr, offsetof(RetailArmy, midgameSeconds) },
		{ "EconomyBuilderMinFarmsOwned", INI::parseInt, nullptr, offsetof(RetailArmy, minimumFarms) },
		{ "EconomyBuilderMinMoney", INI::parseInt, nullptr, offsetof(RetailArmy, minimumFarmMoney) },
		{ "EconomyBuilderPerFarmValue", INI::parseInt, nullptr, offsetof(RetailArmy, perFarmValue) },
		{ "EconomyBuilderPerSecPriorityIncreaseBase", INI::parseReal, nullptr, offsetof(RetailArmy, farmPriorityPerSecond) },
		{ "EconomyBuilderMinTimeBetweenFarms_Rush", INI::parseReal, nullptr, offsetof(RetailArmy, rushFarmInterval) },
		{ "PercentToSave_Rush", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, percentToSave) },
		{ "PercentToSave_MidGame", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, percentToSave) + sizeof(Real) },
		{ "PercentToSave_EndGame", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, percentToSave) + 2 * sizeof(Real) },
		{ "FortressRebuildPriority", INI::parseReal, nullptr, offsetof(RetailArmy, fortressRebuildPriority) },
		{ "StructureRebuildPriorityModifier", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, structureRebuildModifier) },
		{ "DefaultUnitPriority", INI::parseReal, nullptr, offsetof(RetailArmy, defaultPriority) },
		{ "ChanceForUnitsToUpgrade", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, unitUpgradeChance) },
		{ "UnitUpgradePriorityLow", INI::parseReal, nullptr, offsetof(RetailArmy, unitUpgradePriority) + offsetof(RetailPriorityRange, low) },
		{ "UnitUpgradePriorityHigh", INI::parseReal, nullptr, offsetof(RetailArmy, unitUpgradePriority) + offsetof(RetailPriorityRange, high) },
		{ "UpgradeSciencePriorityNormalLow", INI::parseReal, nullptr, offsetof(RetailArmy, normalResearchPriority) + offsetof(RetailPriorityRange, low) },
		{ "UpgradeSciencePriorityNormalHigh", INI::parseReal, nullptr, offsetof(RetailArmy, normalResearchPriority) + offsetof(RetailPriorityRange, high) },
		{ "UpgradeSciencePriorityImportantLow", INI::parseReal, nullptr, offsetof(RetailArmy, importantResearchPriority) + offsetof(RetailPriorityRange, low) },
		{ "UpgradeSciencePriorityImportantHigh", INI::parseReal, nullptr, offsetof(RetailArmy, importantResearchPriority) + offsetof(RetailPriorityRange, high) },
		{ "LowUnitPriorityModifier_Rush", INI::parseReal, nullptr, offsetof(RetailArmy, lowUnitPriority) },
		{ "LowUnitPriorityModifier_MidGame", INI::parseReal, nullptr, offsetof(RetailArmy, lowUnitPriority) + sizeof(Real) },
		{ "LowUnitPriorityModifier_EndGame", INI::parseReal, nullptr, offsetof(RetailArmy, lowUnitPriority) + 2 * sizeof(Real) },
		{ "MustUseCommandPointPercentage_Phase1", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, mustUseCommandPoints) },
		{ "MustUseCommandPointPercentage_Phase2", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, mustUseCommandPoints) + sizeof(Real) },
		{ "MustUseCommandPointPercentage_Phase3", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, mustUseCommandPoints) + 2 * sizeof(Real) },
		{ "CombatChainSearchDepthForTeamRecruits_AttackTeams", INI::parseInt, nullptr, offsetof(RetailArmy, attackRecruitDepth) },
		{ "CombatChainSearchDepthForTeamRecruits_DefenseTeams", INI::parseInt, nullptr, offsetof(RetailArmy, defenseRecruitDepth) },
		{ "CombatChainSearchDepthForTeamRecruits_ExploreTeams", INI::parseInt, nullptr, offsetof(RetailArmy, exploreRecruitDepth) },
		{ "OffensiveBuildings", INI::parseAsciiStringVector, nullptr, offsetof(RetailArmy, offensiveBuildings) },
		{ "ScavangedResourceBuildings", INI::parseAsciiStringVector, nullptr, offsetof(RetailArmy, scavengedBuildings) },
		{ "TacticalAITargets", parseTacticalTargetKinds, nullptr, offsetof(RetailArmy, tacticalTargets) },
		{ "MaxTeamsPerTarget", parseTacticalTeamLimits, nullptr, offsetof(RetailArmy, maxTeamsPerTarget) },
		{ "SecondsTillTargetsCanExpire", INI::parseReal, nullptr, offsetof(RetailArmy, targetLifetimeSeconds) },
		{ "ChanceForTargetToExpire", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, targetRetentionChance) },
		{ "MaxBuildingsToBeDefensiveTarget_Small", INI::parseInt, nullptr, offsetof(RetailArmy, smallDefenseBuildings) },
		{ "MaxBuildingsToBeDefensiveTarget_Med", INI::parseInt, nullptr, offsetof(RetailArmy, mediumDefenseBuildings) },
		{ "ChanceToUseAllUnitsForDefenseTarget_Small", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, defenseRecruitAllChance) },
		{ "ChanceToUseAllUnitsForDefenseTarget_Med", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, defenseRecruitAllChance) + sizeof(Real) },
		{ "ChanceToUseAllUnitsForDefenseTarget_Large", INI::parsePercentToReal, nullptr, offsetof(RetailArmy, defenseRecruitAllChance) + 2 * sizeof(Real) },
		{ "ValueToSetForMaxOnDefenseTeam", INI::parseInt, nullptr, offsetof(RetailArmy, maxRecruitsPerDefenseType) },
		{ "MaxThreatForOpportunityTargets", INI::parseInt, nullptr, offsetof(RetailArmy, maxOpportunityThreat) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(&army, fields);
	if (existing != retailArmies.end())
		*existing = std::move(army);
	else if (army.side.isNotEmpty())
		retailArmies.push_back(std::move(army));
}

void AISkirmishPlayer::parseRetailTuning(INI* ini)
{
	ini->getNextToken();
	static const FieldParse fields[] = {
		{ "DifficultyTuning", parseDifficultyTuning, nullptr, 0 },
		{ "CombatChainDefinition", parseCombatChain, nullptr, 0 },
		{ "BrutalDifficultyCheats", parseBrutalCheats, nullptr, offsetof(RetailAITuning, brutal) },
		{ "DisableBaseBuilding", INI::parseBool, nullptr, offsetof(RetailAITuning, disableBaseBuilding) },
		{ "DisableEconomyBuilding", INI::parseBool, nullptr, offsetof(RetailAITuning, disableEconomyBuilding) },
		{ "DisableUnitBuilding", INI::parseBool, nullptr, offsetof(RetailAITuning, disableUnitBuilding) },
		{ "DisableUnitUpgrading", INI::parseBool, nullptr, offsetof(RetailAITuning, disableUnitUpgrading) },
		{ "DisableScienceUpgrading", INI::parseBool, nullptr, offsetof(RetailAITuning, disableScienceUpgrading) },
		{ "DisableTacticalAI", INI::parseBool, nullptr, offsetof(RetailAITuning, disableTacticalAI) },
		{ "DisableTeamBuilding", INI::parseBool, nullptr, offsetof(RetailAITuning, disableTeamBuilding) },
		{ "DisableWallBuilding", INI::parseBool, nullptr, offsetof(RetailAITuning, disableWallBuilding) },
		{ "MakeAllSkirmishSidesAIControlled", INI::parseBool, nullptr, offsetof(RetailAITuning, controlHumanSkirmishSides) },
		{ "AnyTypeTemplateDisabledSlots", parseRetailBasePositions, nullptr, offsetof(RetailAITuning, disableAnyBasePositions) },
		{ "TeamIdleCheckRadius", INI::parseReal, nullptr, offsetof(RetailAITuning, teamIdleCheckRadius) },
		{ "TeamTimeUntilConsideredIdle", INI::parseReal, nullptr, offsetof(RetailAITuning, teamTimeUntilConsideredIdle) },
		{ "DefenseTreeNodeRadius", INI::parseReal, nullptr, offsetof(RetailAITuning, defenseTreeNodeRadius) },
		{ "DefaultTargetThreatRadius", INI::parseReal, nullptr, offsetof(RetailAITuning, defaultTargetThreatRadius) },
		{ "FarmingThreshold", INI::parseInt, nullptr, offsetof(RetailAITuning, farmingThreshold) },
		{ "ArmyQualityBias", INI::parseInt, nullptr, offsetof(RetailAITuning, armyQualityBias) },
		{ "ArmyQuantityBias", INI::parseInt, nullptr, offsetof(RetailAITuning, armyQuantityBias) },
		{ "HeroQualityBias", INI::parseInt, nullptr, offsetof(RetailAITuning, heroQualityBias) },
		{ "MapControlBias", INI::parseInt, nullptr, offsetof(RetailAITuning, mapControlBias) },
		{ "BaseStrengthBias", INI::parseInt, nullptr, offsetof(RetailAITuning, baseStrengthBias) },
		{ "RingOwnershipBias", INI::parseInt, nullptr, offsetof(RetailAITuning, ringOwnershipBias) },
		{ "LogicFramesTillRetreatChecksStart", INI::parseInt, nullptr, offsetof(RetailAITuning, retreatChecksStartFrames) },
		{ "LogicFrameBetweenRetreatChecks", INI::parseInt, nullptr, offsetof(RetailAITuning, retreatCheckIntervalFrames) },
		{ "LogicFramesTillAISelfDestructs", INI::parseInt, nullptr, offsetof(RetailAITuning, selfDestructFrames) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(&retailTuning, fields);
}

Bool AISkirmishPlayer::controlsHumanSkirmishSides()
{
	return retailTuning.controlHumanSkirmishSides;
}

Bool AISkirmishPlayer::hasRetailCombatChain(const ThingTemplate& attacker)
{
	const Int kind = combatKind(attacker);
	return kind >= 0 && static_cast<size_t>(kind) < retailTuning.combatChains.size() &&
		retailTuning.combatChains[kind].unit >= 0;
}

static Real combatChainValue(const RetailCombatChain& chain, Int targetKind)
{
	const size_t count = std::min<size_t>(17, std::min(chain.targets.size(), chain.modifiers.size()));
	for (size_t slot = 0; slot < count; ++slot)
		if (chain.targets[slot] == targetKind)
			return chain.modifiers[slot];
	return 0.0f;
}

Real AISkirmishPlayer::getRetailCombatChainModifier(const ThingTemplate& attacker, const ThingTemplate& target)
{
	if (!hasRetailCombatChain(attacker))
		return 0.0f;
	const Int kind = combatKind(target);
	if (kind < 0)
		return 0.0f;
	return combatChainValue(retailTuning.combatChains[combatKind(attacker)], kind);
}

Real AISkirmishPlayer::getRetailIdleHeroChainModifier(const ThingTemplate& hero, const ThingTemplate& target)
{
	const size_t kind = RetailSkirmishAttackRules::idleHeroKind(combatKind(hero));
	if (kind >= retailTuning.combatChains.size())
		return 0.0f;
	return combatChainValue(retailTuning.combatChains[kind],
		RetailSkirmishAttackRules::idleHeroTargetKind(combatKind(target), target.isKindOf(KINDOF_STRUCTURE) != FALSE));
}

Bool AISkirmishPlayer::hasRetailArcherChain(const ThingTemplate& attacker)
{
	return hasRetailCombatChain(attacker) && combatKind(attacker) == RetailAIKindOf::ARCHER;
}

Real AISkirmishPlayer::getRetailArcherTargetValue(const ThingTemplate& attacker, const ThingTemplate& target)
{
	const RetailCombatChain& chain = retailTuning.combatChains[combatKind(attacker)];
	const Int kind = combatKind(target);
	return HordeAttackRanks::archerTargetValue(kind == RetailAIKindOf::ARCHER, kind < 0,
		target.isKindOf(KINDOF_HERO) != FALSE, getRetailCombatChainModifier(attacker, target),
		combatChainValue(chain, RetailAIKindOf::HERO));
}

Real RetailSkirmishSpending::brutalFactor(const Player& player, Bool time)
{
	if (player.getPlayerType() != PLAYER_COMPUTER ||
		!player.isPlayableSide() || player.getPlayerDifficulty() != DIFFICULTY_BRUTAL)
		return 1.0f;
	const Real reduction = time ? retailTuning.brutal.timeReduction : retailTuning.brutal.costReduction;
	return 1.0f - std::min(reduction, 1.0f);
}

#define USE_DOZER 1



///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

AISkirmishPlayer::AISkirmishPlayer( Player *p ) :	AIPlayer(p),
m_curFlankBaseDefense(0),
m_curFrontBaseDefense(0),
m_curFrontLeftDefenseAngle(0),
m_curFrontRightDefenseAngle(0),
m_curLeftFlankLeftDefenseAngle(0),
m_curLeftFlankRightDefenseAngle(0),
m_curRightFlankLeftDefenseAngle(0),
m_curRightFlankRightDefenseAngle(0),
m_frameToCheckEnemy(0),
m_currentEnemy(nullptr)

{
	m_frameLastBuildingBuilt = TheGameLogic->getFrame();
	p->setCanBuildUnits(true); // turn on ai production by default.
}

AISkirmishPlayer::~AISkirmishPlayer()
{
	clearTeamsInQueue();
}


/**
 * Build our base.
 */
void AISkirmishPlayer::processBaseBuilding()
{
	//
	// Refresh base buildings. Scan through list, if a building is missing,
	// rebuild it, unless it's rebuild count is zero.
	//
	if (m_readyToBuildStructure)
	{
		const ThingTemplate *bldgPlan=nullptr;
		BuildListInfo	*bldgInfo = nullptr;
		Bool isPriority = false;
		Object *bldg = nullptr;
		const ThingTemplate *powerPlan=nullptr;
		BuildListInfo	*powerInfo = nullptr;
		Bool powerUnderConstruction = false;
		for( BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext() )
		{
			AsciiString name = info->getTemplateName();
			if (name.isEmpty()) continue;
			const ThingTemplate *curPlan = TheThingFactory->findTemplate( name );
			if (!curPlan) {
				DEBUG_LOG(("*** ERROR - Build list building '%s' doesn't exist.", name.str()));
				continue;
			}
			bldg = TheGameLogic->findObjectByID( info->getObjectID() );
			// check for hole.
			if (info->getObjectID() != INVALID_ID) {
				// used to have a building.
				Object *bldg = TheGameLogic->findObjectByID( info->getObjectID() );
				if (bldg==nullptr) {
					// got destroyed.
					ObjectID priorID;
					priorID = info->getObjectID();
					info->setObjectID(INVALID_ID);
					info->setObjectTimestamp(TheGameLogic->getFrame()+1);
					// Scan for a GLA hole.	KINDOF_REBUILD_HOLE
					Object *obj;
					for( obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() ) {
						if (!obj->isKindOf(KINDOF_REBUILD_HOLE)) continue;
						RebuildHoleBehaviorInterface *rhbi = RebuildHoleBehavior::getRebuildHoleBehaviorInterfaceFromObject( obj );
						if( rhbi ) {
							ObjectID spawnerID = rhbi->getSpawnerID();
							if (priorID == spawnerID) {
								DEBUG_LOG(("AI Found hole to rebuild %s", curPlan->getName().str()));
								info->setObjectID(obj->getID());
							}
						}
 					}
				}	else {
					if (bldg->getControllingPlayer() == m_player) {
						// Check for built or dozer missing.
						if( bldg->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
						{
							if (bldg->isKindOf(KINDOF_FS_POWER) && !bldg->isKindOf(KINDOF_CASH_GENERATOR))
							{
								powerUnderConstruction = true;
							}
							// make sure dozer is working on him.
							ObjectID builder = bldg->getBuilderID();
							Object* myDozer = TheGameLogic->findObjectByID(builder);

              if (myDozer && ( myDozer->getControllingPlayer() != m_player || myDozer->isDisabledByType( DISABLED_UNMANNED ) ) )
              {
                //I don't expect this dozer to work well with me.
                myDozer = nullptr;
                bldg->setBuilder( nullptr );
              }

							if (myDozer==nullptr) {
								DEBUG_LOG(("AI's Dozer got killed (or captured).  Find another dozer."));
								queueDozer();
 								myDozer = findDozer(bldg->getPosition());
								if (myDozer==nullptr || myDozer->getAI()==nullptr) {
									continue;
								}
								myDozer->getAI()->aiResumeConstruction(bldg, CMD_FROM_AI);
							}	else {
								// make sure he is building.
								myDozer->getAI()->aiResumeConstruction(bldg, CMD_FROM_AI);
							}
						}
					} else {
						// oops, got captured.
						info->setObjectID(INVALID_ID);
						info->setObjectTimestamp(TheGameLogic->getFrame()+1);
					}
				}
			}
			if (info->getObjectID()==INVALID_ID && info->getObjectTimestamp()>0) {
				// this object was built at some time, and got destroyed at or near objectTimestamp.
				// Wait a few seconds before initiating a rebuild.
				if (info->getObjectTimestamp()+TheAI->getAiData()->m_rebuildDelaySeconds*LOGICFRAMES_PER_SECOND > TheGameLogic->getFrame()) {
					continue;
				}	else {
					DEBUG_LOG(("Enabling rebuild for %s", info->getTemplateName().str()));
					info->setObjectTimestamp(0); // ready to build.
				}
			}
			if (bldg) {
				continue; // already built.
			}
			// Make sure it is safe to build here.
			if (!isLocationSafe(info->getLocation(), curPlan)) {
				continue;
			}
			if (info->isPriorityBuild()) {
				// Always take priority build, unless we already have priority build.
				if (!isPriority) {
					bldgPlan = curPlan;
					bldgInfo = info;
					isPriority = true;
				}
			}
			if (curPlan->isKindOf(KINDOF_FS_POWER)) {
				if (powerPlan==nullptr && !curPlan->isKindOf(KINDOF_CASH_GENERATOR)) {
					if (info->isAutomaticBuild()) {
						powerPlan = curPlan;
						powerInfo = info;
					}
				}
			}
			if (!info->isAutomaticBuild()) {
				continue; // marked to not build automatically.
			}
			Object *dozer = findDozer(info->getLocation());
			if (dozer==nullptr) {
				continue;
			}
			if (TheBuildAssistant->canMakeUnit(dozer, bldgPlan)!=CANMAKE_OK) {
				if (info->isBuildable()) {
					AsciiString bldgName = info->getTemplateName();
					bldgName.concat(" - Dozer unable to build - money or technology missing.");
					TheScriptEngine->AppendDebugMessage(bldgName, false);
				}
				continue;
			}
			// check if this building has any "rebuilds" left
			if (info->isBuildable())
			{
				if (bldgPlan == nullptr) {
					bldgPlan = curPlan;
					bldgInfo = info;
				}
			}
		}
		if (powerInfo && powerPlan && !powerPlan->isEquivalentTo(bldgPlan)) {
			if (!powerUnderConstruction) {
				bldgPlan = powerPlan;
				bldgInfo = powerInfo;
				DEBUG_LOG(("Forcing build of power plant."));
			}
		}
		if (bldgPlan && bldgInfo) {
#ifdef USE_DOZER
			// dozer-construct the building
			bldg = buildStructureWithDozer(bldgPlan, bldgInfo);
			// store the object with the build order
			if (bldg)
			{
				bldgInfo->setObjectID( bldg->getID() );
				bldgInfo->decrementNumRebuilds();

				m_readyToBuildStructure = false;
				m_structureTimer = TheAI->getAiData()->m_structureSeconds*static_cast<float>(LOGICFRAMES_PER_SECOND);
				if (m_player->getMoney()->countMoney() < TheAI->getAiData()->m_resourcesPoor) {
					m_structureTimer = m_structureTimer/TheAI->getAiData()->m_structuresPoorMod;
				}	else if (m_player->getMoney()->countMoney() > TheAI->getAiData()->m_resourcesWealthy) {
					m_structureTimer = m_structureTimer/TheAI->getAiData()->m_structuresWealthyMod;
				}
				m_frameLastBuildingBuilt = TheGameLogic->getFrame();
				// only build one building per delay loop
			}

#else
			// force delay between rebuilds
			Int framesToBuild = bldgPlan->calcTimeToBuild(m_player);
			if (TheGameLogic->getFrame() - m_frameLastBuildingBuilt < framesToBuild)
			{
				m_buildDelay = framesToBuild - (TheGameLogic->getFrame() - m_frameLastBuildingBuilt);
				return;
			}	else {
				// building is missing, (re)build it
				// deduct money to build, if we have it
				Int cost = bldgPlan->calcCostToBuild( m_player );
				if (m_player->getMoney()->countMoney() >= cost)
				{
					// we have the money, deduct it
					m_player->getMoney()->withdraw( cost );

					// inst-construct the building
					bldg = buildStructureNow(bldgPlan, bldgInfo);
					// store the object with the build order
					if (bldg)
					{
						bldgInfo->setObjectID( bldg->getID() );
						bldgInfo->decrementNumRebuilds();

						m_readyToBuildStructure = false;
						m_structureTimer = TheAI->getAiData()->m_structureSeconds*LOGICFRAMES_PER_SECOND;
						if (m_player->getMoney()->countMoney() < TheAI->getAiData()->m_resourcesPoor) {
							m_structureTimer = m_structureTimer/TheAI->getAiData()->m_structuresPoorMod;
						}	else if (m_player->getMoney()->countMoney() > TheAI->getAiData()->m_resourcesWealthy) {
							m_structureTimer = m_structureTimer/TheAI->getAiData()->m_structuresWealthyMod;
						}
						m_frameLastBuildingBuilt = TheGameLogic->getFrame();
					}
				}
			}
#endif
		}
	}
}

/**
 * Invoked when a unit I am training comes into existence
 */
void AISkirmishPlayer::onUnitProduced( Object *factory, Object *unit )
{
	AIPlayer::onUnitProduced(factory, unit);
}

/**
 * Search the computer player's buildings for one that can build the given request
 * and start training the unit.
 * If busyOK is true, it will queue a unit even if one is building.  This lets
 * script invoked teams "push" to the front of the queue.
 */
Bool AISkirmishPlayer::startTraining( WorkOrder *order, Bool busyOK, AsciiString teamName)
{
	Object *factory = findFactory(order->m_thing, busyOK);
	if( factory )
	{
		ProductionUpdateInterface *pu = factory->getProductionUpdateInterface();
		if (pu && pu->queueCreateUnit( order->m_thing, pu->requestUniqueUnitID() )) {
			order->m_factoryID = factory->getID();
			if (TheGlobalData->m_debugAI) {
				AsciiString teamStr = "Queuing ";
				teamStr.concat(order->m_thing->getName());
				teamStr.concat(" for ");
				teamStr.concat(teamName);
				TheScriptEngine->AppendDebugMessage(teamStr, false);
			}
			return true;
		}
	}

	return FALSE;

}


/**
 * Check if this team is buildable, doesn't exceed maximum limits, meets conditions, and isn't under construction.
 */
Bool AISkirmishPlayer::isAGoodIdeaToBuildTeam( TeamPrototype *proto )
{
	// Check condition.
	if (!proto->evaluateProductionCondition()) {
		return false;
	}
	// check build limit
	if (proto->countTeamInstances() >= proto->getTemplateInfo()->m_maxInstances){
		if (TheGlobalData->m_debugAI) {
			AsciiString str;
			str.format("Team %s not chosen - %d already exist.", proto->getName().str(), proto->countTeamInstances());
			TheScriptEngine->AppendDebugMessage(str, false);
		}
		return false;	// Max already built.
	}

	for ( DLINK_ITERATOR<TeamInQueue> iter = iterate_TeamBuildQueue(); !iter.done(); iter.advance())
	{
		TeamInQueue *team = iter.cur();
		if (team->m_team->getPrototype() == proto) {
			return false; // currently building one of these.
		}
	}
	Bool needMoney;
	if (!isPossibleToBuildTeam( proto, true, needMoney)) {
		if (TheGlobalData->m_debugAI) {
			AsciiString str;
			if (needMoney) {
				str.format("Team %s not chosen - Not enough money.", proto->getName().str());
			} else {
				str.format("Team %s not chosen - Factory/tech missing or busy.", proto->getName().str());
			}
			TheScriptEngine->AppendDebugMessage(str, false);
		}
		return false;
	}
	return true;
}

/**
 * See if any existing teams need reinforcements, and have higher priority.
 */
Bool AISkirmishPlayer::selectTeamToReinforce( Int minPriority )
{
	return AIPlayer::selectTeamToReinforce(minPriority);
}

/**
 * Determine the next team to build.  Return true if one was selected.
 */
Bool AISkirmishPlayer::selectTeamToBuild()
{
	return AIPlayer::selectTeamToBuild();
}

/**
	Build a specific building.
	*/
void AISkirmishPlayer::buildSpecificAIBuilding(const AsciiString &thingName)
{
	//
	Bool found = false;
	Bool foundUnbuilt = false;
	for( BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext() )
	{
		if (info->getTemplateName()==thingName)
		{
			AsciiString name = info->getTemplateName();
			if (name.isEmpty()) continue;
			const ThingTemplate *bldgPlan = TheThingFactory->findTemplate( name );
			if (!bldgPlan) {
				DEBUG_LOG(("*** ERROR - Build list building '%s' doesn't exist.", name.str()));
				continue;
			}
			Object *bldg = TheGameLogic->findObjectByID( info->getObjectID() );
			found = true;
			if (bldg) {
				continue; // already built.
			}
			if (info->isPriorityBuild()) {
				continue; // already marked for priority build.
			}
			foundUnbuilt = true;
			info->markPriorityBuild();
			break;
		}
	}
	if (foundUnbuilt) {
		m_buildDelay = 0;
		AsciiString buildingStr = "Queueing building '";
		buildingStr.concat(thingName);
		buildingStr.concat("' for construction.");
		TheScriptEngine->AppendDebugMessage(buildingStr, false);
	}	else if (found) {
		AsciiString buildingStr = "Warning - all instances of building '";
		buildingStr.concat(thingName);
		buildingStr.concat("' are already built or queued for build, not queueing.");
		TheScriptEngine->AppendDebugMessage(buildingStr, false);
	}	else {
		AsciiString buildingStr = "Error - could not find building '";
		buildingStr.concat(thingName);
		buildingStr.concat("' in the building template list.");
		TheScriptEngine->AppendDebugMessage(buildingStr, false);
	}
}



/**
	Gets the player index of my enemy.
	*/
Int AISkirmishPlayer::getMyEnemyPlayerIndex() {
	Int playerNdx;
	if (m_currentEnemy) {
		return m_currentEnemy->getPlayerIndex();
	}
	// For now, return first human player, as there should only be one. jba
	for (playerNdx=0; playerNdx<ThePlayerList->getPlayerCount(); playerNdx++) {
		if (ThePlayerList->getNthPlayer(playerNdx)->getPlayerType() == PLAYER_HUMAN) {
			break;
		}
	}
	return playerNdx;
}

/**
	Get the AI's enemy.  Recalc if it has been a while (5 seconds.)
*/
void AISkirmishPlayer::acquireEnemy()
{
	Player *bestEnemy = nullptr;
	Real bestDistanceSqr = HUGE_DIST*HUGE_DIST;

	if (m_currentEnemy) {
		Bool inBadShape = !m_currentEnemy->hasAnyUnits() || !m_currentEnemy->hasAnyBuildFacility();
		if (!inBadShape) return;
	}

	// look for the closest enemy.
	Int i;
	for (i=0; i<ThePlayerList->getPlayerCount(); i++) {
		Player *curPlayer = ThePlayerList->getNthPlayer(i);
		if (m_player->getRelationship(curPlayer->getDefaultTeam()) == ENEMIES) {
			if (curPlayer->hasAnyObjects()==false) continue; // not much of an enemy.
			// ok, we got an enemy;
			// If a player is out of units, or out of build facilities, we can lower his priority.
			Bool inBadShape = !curPlayer->hasAnyUnits() || !curPlayer->hasAnyBuildFacility();

			Coord3D enemyPos = m_baseCenter;
			Region2D bounds;
			getPlayerStructureBounds(&bounds, i);
			enemyPos.x = bounds.lo.x + bounds.width()/2;
			enemyPos.y = bounds.lo.y + bounds.height()/2;
			Real curDistSqr = sqr(enemyPos.x-m_baseCenter.x) + sqr(enemyPos.y-m_baseCenter.y);

			//Fudge for in bad shape.	 If an enemy is crippled, concentrate on the other ones.
			if (inBadShape) {
				curDistSqr = HUGE_DIST*HUGE_DIST*0.5f;
			}
			// See if other ai's are attacking this target.
			// We don't want the ai's to gang up on one enemy.
			Int k;
			for (k=0; k<ThePlayerList->getPlayerCount(); k++) {
				if (k==i) continue;  // don't count self.
				Player *somePlayer = ThePlayerList->getNthPlayer(k);
				if (somePlayer->isSkirmishAIPlayer() && (somePlayer->getCurrentEnemy()==curPlayer)) {
					// Some ai is already targeting this guy.  Add a distance penalty.
					curDistSqr += (500*500);
				}
				if (somePlayer->isSkirmishAIPlayer() && (somePlayer->getCurrentEnemy()==m_player)) {
					// he is attacking me.  So I will (gently) prefer to attack him.
					curDistSqr -= (25*25);
					if (curDistSqr<0) curDistSqr = 0;
				}
			}

			// Ai enemy - will take if we don't get a better offer.
			if (curDistSqr<bestDistanceSqr) {
				bestEnemy = curPlayer;
				bestDistanceSqr = curDistSqr;
			}
		}
	}
	if (bestEnemy!=nullptr && (bestEnemy!=m_currentEnemy)) {
		m_currentEnemy = bestEnemy;
		AsciiString msg = TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey());
		msg.concat(" acquiring target enemy player: ");
		msg.concat(TheNameKeyGenerator->keyToName(m_currentEnemy->getPlayerNameKey()));
		TheScriptEngine->AppendDebugMessage( msg, false);
	}
}



/**
	Get the AI's enemy.  Recalc if it has been a while (20 seconds.)
*/
Player *AISkirmishPlayer::getAiEnemy()
{
	if (TheGameLogic->getFrame()>=m_frameToCheckEnemy) {
		m_frameToCheckEnemy = TheGameLogic->getFrame() + 5*LOGICFRAMES_PER_SECOND;
		acquireEnemy();
	}
	return m_currentEnemy;
}




/**
	Checks bridges along a waypoint path.  If any are destroyed, sends a dozer to fix, and returns true.
	If there is no bridge problem, returns false.
	*/
Bool AISkirmishPlayer::checkBridges(Object *unit, Waypoint *way)
{
	Coord3D unitPos = *unit->getPosition();
	AIUpdateInterface *ai = unit->getAI();
	if (!ai) return false; // no ai
	const LocomotorSet& locoSet = ai->getLocomotorSet();
	Waypoint *curWay;
	for (curWay = way; curWay; curWay = curWay->getNext()) {
		if (TheAI->pathfinder()->clientSafeQuickDoesPathExist(locoSet, &unitPos, curWay->getLocation())) {
			continue;
		}
		ObjectID brokenBridge = INVALID_ID;
		if (TheAI->pathfinder()->findBrokenBridge(locoSet, &unitPos, curWay->getLocation(), &brokenBridge)) {
			repairStructure(brokenBridge);
			return true;
		}
	}
	return false;

}


/**
	Build a specific team.  If priorityBuild, put at front of queue with priority set.
	*/
void AISkirmishPlayer::buildSpecificAITeam( TeamPrototype *teamProto, Bool priorityBuild)
{
	if (retailTuning.disableTeamBuilding)
		return;
	AIPlayer::buildSpecificAITeam(teamProto, priorityBuild);
}


/**
	Recruit a specific team, within the specific radius of the home position.
	*/
void AISkirmishPlayer::recruitSpecificAITeam(TeamPrototype *teamProto, Real recruitRadius)
{
	if (retailTuning.disableTeamBuilding)
		return;
	if (recruitRadius < 1) recruitRadius = 99999.0f;
	//
	// Create "Team in queue" based on team population
	//
	if (teamProto)
	{
		if (teamProto->getIsSingleton()) {
			Team *singletonTeam = TheTeamFactory->findTeam( teamProto->getName() );
			if (singletonTeam && singletonTeam->hasAnyObjects()) {
				AsciiString teamStr = "Unable to recruit singleton team '";
				teamStr.concat("' because team already exists.");
				TheScriptEngine->AppendDebugMessage(teamStr, false);
				return;
			}
		}
		if (!teamProto->getTemplateInfo()->m_hasHomeLocation)
		{
			AsciiString teamStr = "Error : team '";
			teamStr.concat(teamProto->getName());
			teamStr.concat("' has no Home Position (or Origin).");
			TheScriptEngine->AppendDebugMessage(teamStr, false);
		}
		// create inactive team to place members into as they are built
		// when team is complete, the team is activated
		Team *theTeam = TheTeamFactory->createInactiveTeam( teamProto->getName() );
		AsciiString teamName = teamProto->getName();
		teamName.concat(" - Recruiting.");
		TheScriptEngine->AppendDebugMessage(teamName, false);
		const TCreateUnitsInfo *unitInfo = &teamProto->getTemplateInfo()->m_unitsInfo[0];
//		WorkOrder *orders = nullptr;
		Int i;
		Int unitsRecruited = 0;
		// Recruit.
		for( i=0; i<teamProto->getTemplateInfo()->m_numUnitsInfo; i++ )
		{
			const ThingTemplate *thing = TheThingFactory->findTemplate( unitInfo[i].unitThingName );
			if (thing)
			{
				int count = unitInfo[i].maxUnits;
				while (count>0) {
					Object *unit = theTeam->tryToRecruit(thing, &teamProto->getTemplateInfo()->m_homeLocation, recruitRadius, FALSE);
					if (unit)
					{
						unitsRecruited++;

						AsciiString teamStr = "Team '";
						teamStr.concat(theTeam->getPrototype()->getName());
						teamStr.concat("' recruits ");
						teamStr.concat(thing->getName());
						teamStr.concat(" from team '");
						teamStr.concat(unit->getTeam()->getPrototype()->getName());
						teamStr.concat("'");
						TheScriptEngine->AppendDebugMessage(teamStr, false);

						unit->setTeam(theTeam);

						AIUpdateInterface *ai = unit->getAIUpdateInterface();
						if (ai)
						{
#ifdef DEBUG_LOGGING
							Coord3D pos = *unit->getPosition();
							Coord3D to = teamProto->getTemplateInfo()->m_homeLocation;
							DEBUG_LOG(("Moving unit from %f,%f to %f,%f", pos.x, pos.y , to.x, to.y ));
#endif
							ai->aiMoveToPosition( &teamProto->getTemplateInfo()->m_homeLocation, CMD_FROM_AI);
						}
					} else {
						break;
					}
					count--;
				}
			}
		}
		if (unitsRecruited>0)
		{
			/* We have something to build. */
			TeamInQueue *team = newInstance(TeamInQueue);
			// Put in front of queue.
			prependTo_TeamReadyQueue(team);
			team->m_priorityBuild = false;
			team->m_workOrders = nullptr;
			team->m_frameStarted = TheGameLogic->getFrame();
			team->m_team = theTeam;
			AsciiString teamName = teamProto->getName();
			teamName.concat(" - Finished recruiting.");
			TheScriptEngine->AppendDebugMessage(teamName, false);
		}	else {
			//disband.
			if (!theTeam->getPrototype()->getIsSingleton()) {
				deleteInstance(theTeam);
				theTeam = nullptr;
			}
			AsciiString teamName = teamProto->getName();
			teamName.concat(" - Recruited 0 units, disbanding.");
			TheScriptEngine->AppendDebugMessage(teamName, false);
		}
	}
}




/**
 * Train our teams.
 */
void AISkirmishPlayer::processTeamBuilding()
{
	// select a new team
	if (selectTeamToBuild()) {
		queueUnits();
	}
}

//----------------------------------------------------------------------------------------------------------
/**
 * See if it's time to build another base building.
 */
void AISkirmishPlayer::doBaseBuilding()
{
	if (m_player->getCanBuildBase()) {
		// See if we are ready to start trying a structure.
		if (!m_readyToBuildStructure) {
			m_structureTimer--;
			if (m_structureTimer<=0) {
				m_readyToBuildStructure = true;
				m_buildDelay = 0;
			}
			if (m_structureTimer > 3*LOGICFRAMES_PER_SECOND) {
				m_structureTimer = 3*LOGICFRAMES_PER_SECOND;
			}
		}
		// This timer is to keep from banging on the logic each frame.  If something interesting
		// happens, like a building is added or a unit finished, the timers are shortcut.
		m_buildDelay--;
		if (m_buildDelay<1) {
			if (m_readyToBuildStructure) {
				processBaseBuilding();
			}
			if (m_buildDelay<1) {
				// processBaseBuilding may reset m_buildDelay.
				m_buildDelay = 2*LOGICFRAMES_PER_SECOND; // check again in 2 seconds.
			}
			// Note that this timer gets shortcut when a building is completed.
		}
	}
}

//----------------------------------------------------------------------------------------------------------
/**
 * See if any ready teams have finished moving to the rally point.
 */
void AISkirmishPlayer::checkReadyTeams()
{
	AIPlayer::checkReadyTeams();
}

//----------------------------------------------------------------------------------------------------------
/**
 * See if any queued teams have finished building, or have run out of time.
 */
void AISkirmishPlayer::checkQueuedTeams()
{
	AIPlayer::checkQueuedTeams();
}

//----------------------------------------------------------------------------------------------------------
/**
 * See if it is time to start another ai team building.
 */
void AISkirmishPlayer::doTeamBuilding()
{
	// See if any teams are expired.
	if (m_player->getCanBuildUnits()) {
		// See if we are ready to start trying a team.
		if (!m_readyToBuildTeam) {
			m_teamTimer--;
			if (m_teamTimer<=0) {
				m_readyToBuildTeam = true;
				m_teamDelay = 0;
			}
			if (m_teamTimer > 3*LOGICFRAMES_PER_SECOND) {
				m_teamTimer = 3*LOGICFRAMES_PER_SECOND;
			}
		}

		// This timer is to keep from banging on the logic each frame.  If something interesting
		// happens, like a building is added or a unit finished, the timers are shortcut.
		m_teamDelay--;
		if (m_teamDelay<1) {
			queueUnits(); // update the queues.
			if (m_readyToBuildTeam) {
				processTeamBuilding();
			}
			m_teamDelay = 2*LOGICFRAMES_PER_SECOND; // check again in 5 seconds.
			// Note that this timer gets shortcut when a unit or building is completed.
		}
	}
}

//----------------------------------------------------------------------------------------------------------
/**
 * Perform computer-controlled player AI
 */
void AISkirmishPlayer::update()
{
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		{
			PROFILER_SECTION_NAME("SkirmishAI::syncRegistry");
			syncRetailUnitRegistry();
		}
		updateRetailBattleSites(frame);
		collectRetailAreaHeal();
		updateRetail();
		updateRetailRoamingDefense(frame);
		return;
	}
	AIPlayer::update();
}

void AISkirmishPlayer::noteRetailUnitOwnershipChange(const Object& object, Player* previousOwner, Player* newOwner)
{
	if (previousOwner == newOwner || !isRetailUnitRegistryKind(object))
		return;

	const ObjectID id = object.getID();
	if (auto* previous = dynamic_cast<AISkirmishPlayer*>(previousOwner ? previousOwner->getAIPlayer() : nullptr))
	{
		auto& registry = previous->m_retailUnitRegistry;
		registry.erase(std::remove(registry.begin(), registry.end(), id), registry.end());
		previous->m_retailUnitJoinedFrame.erase(id);
	}

	if (auto* next = dynamic_cast<AISkirmishPlayer*>(newOwner ? newOwner->getAIPlayer() : nullptr))
	{
		auto& registry = next->m_retailUnitRegistry;
		if (std::find(registry.begin(), registry.end(), id) == registry.end())
		{
			registry.push_back(id);
			next->m_retailUnitJoinedFrame.emplace(id, TheGameLogic ? TheGameLogic->getFrame() : 0);
		}
	}
}

void AISkirmishPlayer::syncRetailUnitRegistry()
{
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	std::set<ObjectID> registered;
	std::vector<ObjectID> kept;
	for (ObjectID id : m_retailUnitRegistry)
		if (const Object* object = TheGameLogic->findObjectByID(id); object && object->getControllingPlayer() == m_player)
		{
			kept.push_back(id);
			registered.insert(id);
		}
	m_retailUnitRegistry = std::move(kept);
	for (auto it = m_retailUnitJoinedFrame.begin(); it != m_retailUnitJoinedFrame.end(); )
	{
		if (!registered.count(it->first))
			it = m_retailUnitJoinedFrame.erase(it);
		else
			++it;
	}
	std::vector<ObjectID> joined;
	for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
		if (object->getControllingPlayer() == m_player && !registered.count(object->getID()) &&
			isRetailUnitRegistryKind(*object))
			joined.push_back(object->getID());
	std::sort(joined.begin(), joined.end());
	for (ObjectID id : joined)
		m_retailUnitJoinedFrame.emplace(id, frame);
	m_retailUnitRegistry.insert(m_retailUnitRegistry.end(), joined.begin(), joined.end());
}

Bool AISkirmishPlayer::isRetailRecruitReserved(ObjectID unit, ObjectID allowedTarget) const
{
	return std::any_of(m_retailTargets.begin(), m_retailTargets.end(), [&](const RetailTacticalTarget& target) {
		return target.object != allowedTarget && std::any_of(target.requests.begin(), target.requests.end(),
			[unit](const RetailTeamRequest& request) {
				return std::find(request.members.begin(), request.members.end(), unit) != request.members.end();
			});
	});
}

Bool AISkirmishPlayer::isRetailTacticRecruit(const Object& object) const
{
	const AIUpdateInterface* ai = object.getAI();
	if (object.getTeam() != m_player->getDefaultTeam() || !object.isMobile() || !ai ||
		!HeldAttackRules::idleForOthers(ai->isIdle(), ai->hasHeldAttack()) || ai->isScriptIdled() || object.isDisabled() || object.getContainedBy() || !isRetailDefenseRecruit(object) ||
		object.testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY) ||
		isRetailRecruitReserved(object.getID()))
		return FALSE;
	const auto* horde = static_cast<const HordeAIUpdate*>(object.findUpdateModule(NAMEKEY("HordeAIUpdate")));
	return !horde || (!horde->hasAttackOrder() && !horde->hasGuardOrder());
}

void AISkirmishPlayer::collectRetailAreaHeal()
{
	for (TeamPrototype* prototype : *m_player->getPlayerTeams())
		for (DLINK_ITERATOR<Team> team = prototype->iterate_TeamInstanceList(); !team.done(); team.advance())
			if (team.cur())
				team.cur()->transferPlayerHealRequests(m_retailAreaHeal, m_retailAreaHealHeld);
}

void AISkirmishPlayer::updateRetailBattleSites(UnsignedInt frame)
{
	const UnsignedInt retention = RETAIL_BATTLE_SITE_RETENTION_SECONDS * LOGICFRAMES_PER_SECOND;
	m_retailBattleSites.erase(std::remove_if(m_retailBattleSites.begin(), m_retailBattleSites.end(),
		[&](const RetailBattleSite& site) { return frame - site.created >= retention; }), m_retailBattleSites.end());
	registerRetailBattleSites(*m_player, m_retailBattleSites, frame);
}

Bool AISkirmishPlayer::updateRetailFlagCapture(const std::vector<Object*>& owned, UnsignedInt frame, Bool canStart, Bool trace)
{
	const auto canCapture = [this](const Object* member) {
		return member && !member->isEffectivelyDead() && member->getControllingPlayer() == m_player &&
			member->findSpecialAbilityUpdate(SPECIAL_INFANTRY_CAPTURE_BUILDING);
	};
	const auto findCaptureButton = [](Object& unit, Object& target) -> const CommandButton* {
		const auto* ability = unit.findSpecialAbilityUpdate(SPECIAL_INFANTRY_CAPTURE_BUILDING);
		if (!ability || ability->isActive())
			return nullptr;
		const CommandSet* commands = retailCommands(unit);
		if (!commands)
			return nullptr;
		for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
		{
			const CommandButton* button = commands->getCommandButton(slot);
			const SpecialPowerTemplate* power = button ? button->getSpecialPowerTemplate() : nullptr;
			if (!power || button->getCommandType() != GUI_COMMAND_SPECIAL_POWER ||
				power->getSpecialPowerType() != SPECIAL_INFANTRY_CAPTURE_BUILDING ||
				button->getRequiredRank() > unit.getExperienceTracker()->getRank() ||
				!HeroRoster::buttonUpgradesMet(button, unit.getControllingPlayer(), &unit))
				continue;
			if (TheActionManager->canDoSpecialPowerAtObject(&unit, &target, CMD_FROM_AI, power, button->getOptions()))
				return button;
		}
		return nullptr;
	};

	const auto squadCenterOf = [](const std::vector<Object*>& squad) {
		Coord3D center{};
		for (const Object* member : squad)
			center = center + *member->getPosition();
		center.scale(1.0f / static_cast<Real>(squad.size()));
		return center;
	};
	const auto hasActiveCapture = [](const std::vector<Object*>& squad) {
		return std::any_of(squad.begin(), squad.end(), [](const Object* member) {
			const auto* ability = member ? member->findSpecialAbilityUpdate(SPECIAL_INFANTRY_CAPTURE_BUILDING) : nullptr;
			return ability && ability->isActive();
		});
	};
	const auto closestFlagTo = [this, &canCapture](const Coord3D& center, const std::vector<Object*>& squad) {
		const Object* mover = nullptr;
		for (const Object* member : squad)
		{
			if (canCapture(member))
			{
				mover = member;
				break;
			}
		}
		if (!mover && !squad.empty())
			mover = squad.front();
		Object* flag = nullptr;
		Real closest = 0.0f;
		for (Object* target = TheGameLogic->getFirstObject(); target; target = target->getNextObject())
		{
			const Bool isFlag = target->isKindOf(KINDOF_CAPTUREFLAG);
			const Bool alive = !target->isDestroyed() && !target->isEffectivelyDead();
			const Bool allied = m_player->getRelationship(target->getTeam()) == ALLIES;
			const Bool reachable = isFlag && alive && !allied && mover &&
				TheAI->pathfinder()->quickDoesPathExistToObject(mover, mover->getPosition(), target);
			if (!RetailSkirmishBuildRules::isCaptureFlagCandidate(isFlag != FALSE, alive != FALSE, allied != FALSE, reachable != FALSE))
				continue;
			const Real distance = (*target->getPosition() - center).asCoord2D().lengthSqr();
			if (!flag || std::make_pair(distance, target->getID()) < std::make_pair(closest, flag->getID()))
			{
				flag = target;
				closest = distance;
			}
		}
		return flag;
	};
	const auto ready = [&canCapture](const std::vector<Object*>& squad) {
		return std::any_of(squad.begin(), squad.end(), canCapture) &&
			std::any_of(squad.begin(), squad.end(), [](const Object* member) { return member->isKindOf(KINDOF_CAN_ATTACK); }) &&
			std::none_of(squad.begin(), squad.end(), [](const Object* member) {
				return member->testStatus(OBJECT_STATUS_SUMMONING_REPLACEMENT);
			});
	};
	const auto orderCapture = [&findCaptureButton](const std::vector<Object*>& squad, Object& flag) {
		size_t count = 0;
		for (Object* member : squad)
			if (const CommandButton* order = findCaptureButton(*member, flag))
			{
				member->doCommandButtonAtObject(order, &flag, CMD_FROM_AI);
				++count;
			}
		return count;
	};
	if (m_retailFlagSquad.capturer != INVALID_ID)
	{
		std::vector<Object*> squad;
		const auto join = [this, &squad](ObjectID id) {
			Object* member = TheGameLogic->findObjectByID(id);
			if (member && !member->isEffectivelyDead() && member->getControllingPlayer() == m_player)
				squad.push_back(member);
		};
		join(m_retailFlagSquad.capturer);
		for (ObjectID id : m_retailFlagSquad.escorts)
			join(id);
		const Object* flag = TheGameLogic->findObjectByID(m_retailFlagTarget);
		if (flag && !flag->isEffectivelyDead() && m_player->getRelationship(flag->getTeam()) != ALLIES &&
			std::any_of(squad.begin(), squad.end(), canCapture))
		{
			const Coord3D center = squadCenterOf(squad);
			const Bool engaged = std::any_of(squad.begin(), squad.end(), [](Object* member) {
				if (member->isKindOf(KINDOF_NO_FREEWILL_ENTER))
					return true;
				const auto* horde = static_cast<const HordeAIUpdate*>(member->findUpdateModule(NAMEKEY("HordeAIUpdate")));
				if (horde)
					return horde->isEngaging() != FALSE;
				const AIUpdateInterface* ai = member->getAI();
				return ai && ai->getCurrentVictim();
			});
			const Bool moved = m_retailFlagIdleSince == 0 ||
				tacticalDistanceSquared(center, m_retailFlagIdlePosition) > sqr(retailTuning.teamIdleCheckRadius);
			if (moved)
				m_retailFlagIdlePosition = center;
			if (moved || engaged)
				m_retailFlagIdleSince = frame;
			if (static_cast<Real>(frame - m_retailFlagIdleSince) <
					retailTuning.teamTimeUntilConsideredIdle * static_cast<Real>(LOGICFRAMES_PER_SECOND))
				return TRUE;
			Object* next = ready(squad) ? closestFlagTo(center, squad) : nullptr;
			const Bool capturing = hasActiveCapture(squad);
			if (next)
			{
				const size_t count = orderCapture(squad, *next);
				if (trace)
					std::fprintf(stderr, "AI_FLAG_REORDER\t%u\t%d\t%u\t%zu\t%zu\n", frame, m_player->getPlayerIndex(),
						static_cast<unsigned>(next->getID()), count, squad.size());
				if (RetailSkirmishBuildRules::shouldKeepFlagSquad(count, capturing != FALSE))
				{
					if (count > 0)
						m_retailFlagTarget = next->getID();
					m_retailFlagIdleSince = frame;
					return TRUE;
				}
			}
			else if (RetailSkirmishBuildRules::shouldKeepFlagSquad(0, capturing != FALSE))
			{
				m_retailFlagIdleSince = frame;
				return TRUE;
			}
		}
		m_retailFlagSquad = {};
		m_retailFlagTarget = INVALID_ID;
		m_retailFlagRetryFrame = frame + GameLogicRandomValue(20 * LOGICFRAMES_PER_SECOND, 90 * LOGICFRAMES_PER_SECOND);
	}
	if (!canStart || frame < m_retailFlagRetryFrame)
		return FALSE;
	for (Object* unit : owned)
		if (const auto* ability = unit->findSpecialAbilityUpdate(SPECIAL_INFANTRY_CAPTURE_BUILDING);
			ability && ability->isActive())
			return TRUE;
	const UnsignedInt minRecruitAge = RetailSkirmishBuildRules::FLAG_RECRUIT_MIN_AGE_SECONDS * LOGICFRAMES_PER_SECOND;
	std::vector<Object*> recruits;
	for (ObjectID id : m_retailUnitRegistry)
	{
		const auto joined = m_retailUnitJoinedFrame.find(id);
		const UnsignedInt joinedFrame = joined != m_retailUnitJoinedFrame.end() ? joined->second : frame;
		if (!RetailSkirmishBuildRules::isRecruitOldEnough(frame, joinedFrame, minRecruitAge))
			continue;
		if (Object* unit = TheGameLogic->findObjectByID(id); unit && !unit->isEffectivelyDead() &&
			(unit->isKindOf(KINDOF_CAN_ATTACK) || unit->isKindOf(KINDOF_SUPPORT)) && isRetailTacticRecruit(*unit))
			recruits.push_back(unit);
	}
	if (recruits.empty() || !closestFlagTo(*recruits.front()->getPosition(), recruits))
		return FALSE;

	const size_t squadLimit = std::min(recruits.size(), static_cast<size_t>(GameLogicRandomValue(1, 3)));
	std::vector<Object*> squad(recruits.begin(), recruits.begin() + static_cast<std::ptrdiff_t>(squadLimit));
	Object* flag = closestFlagTo(squadCenterOf(squad), squad);
	if (!flag)
		return FALSE;

	if (!ready(squad))
	{
		m_retailFlagRetryFrame = frame + GameLogicRandomValue(20 * LOGICFRAMES_PER_SECOND, 90 * LOGICFRAMES_PER_SECOND);
		return FALSE;
	}
	const size_t count = orderCapture(squad, *flag);
	if (!RetailSkirmishBuildRules::shouldKeepFlagSquad(count, false))
	{
		if (trace)
			std::fprintf(stderr, "AI_FLAG_REFUSED\t%u\t%d\t%d\t%zu\n", frame, m_player->getPlayerIndex(), flag->getID(), squad.size());
		m_retailFlagRetryFrame = frame + GameLogicRandomValue(20 * LOGICFRAMES_PER_SECOND, 90 * LOGICFRAMES_PER_SECOND);
		return FALSE;
	}
	m_retailFlagSquad.capturer = squad.front()->getID();
	for (size_t i = 1; i < squad.size(); ++i)
		m_retailFlagSquad.escorts[i - 1] = squad[i]->getID();
	m_retailFlagTarget = flag->getID();
	m_retailFlagIdleSince = 0;
	if (trace)
	{
		std::fprintf(stderr, "AI_FLAG_CAPTURE\t%u\t%d\t%d\t%d\t%zu\t%zu\t%zu\t",
			frame, m_player->getPlayerIndex(), squad.front()->getID(), flag->getID(), count, squad.size(), recruits.size());
		for (const Object* member : squad)
			std::fprintf(stderr, "%s%u", member == squad.front() ? "" : ",", static_cast<unsigned>(member->getID()));
		std::fprintf(stderr, "\n");
	}
	return TRUE;
}

AISkirmishPlayer* AISkirmishPlayer::retailAllianceLeader(const Player& player)
{
	std::vector<Player*> founders;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player* member = ThePlayerList->getNthPlayer(i);
		if (!member || !member->isPlayableSide() ||
			(member->getPlayerType() != PLAYER_COMPUTER && !retailTuning.controlHumanSkirmishSides))
			continue;
		Player* founder = member;
		for (Player* existing : founders)
		{
			if (member->getRelationship(existing->getDefaultTeam()) == ALLIES)
			{
				founder = existing;
				break;
			}
		}
		if (founder == member)
			founders.push_back(member);
		if (member == &player)
		{
			AIPlayer* ai = founder->getAIPlayer();
			return ai && ai->isSkirmishAI() ? static_cast<AISkirmishPlayer*>(ai) : nullptr;
		}
	}
	return nullptr;
}

Player* AISkirmishPlayer::retailStrategicEnemy(const Player& player)
{
	const AISkirmishPlayer* leader = retailAllianceLeader(player);
	return leader && leader->m_retailStrategicTarget >= 0 ?
		ThePlayerList->getNthPlayer(leader->m_retailStrategicTarget) : nullptr;
}

void AISkirmishPlayer::updateRetailStrategicEnemy(Bool trace)
{
	if (!m_retailStrategicListed)
	{
		m_retailStrategicListed = TRUE;
		m_retailStrategicCandidates.clear();
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player* candidate = ThePlayerList->getNthPlayer(i);
			if (candidate && candidate != m_player && candidate->isPlayableSide() &&
				m_player->getRelationship(candidate->getDefaultTeam()) == ENEMIES)
				m_retailStrategicCandidates.push_back(i);
		}
	}
	Bool choose = m_retailStrategicTarget < 0;
	std::erase_if(m_retailStrategicCandidates, [&](Int index) {
		const Player* candidate = ThePlayerList->getNthPlayer(index);
		if (candidate && !candidate->isPlayerDead())
			return false;
		choose = choose || index == m_retailStrategicTarget;
		return true;
	});
	if (m_retailStrategicCandidates.empty())
	{
		m_retailStrategicTarget = -1;
		return;
	}
	if (!choose)
		return;
	const auto baseOf = [](Player& player) {
		Coord3D center;
		center.zero();
		if (const Waypoint* start = retailPlayerStart(player))
		{
			center = *start->getLocation();
			center.z = TheTerrainLogic->getGroundHeight(center.x, center.y);
		}
		return center;
	};
	const Coord3D home = baseOf(*m_player);
	std::vector<RetailStrategicChoice::Candidate> scored;
	for (Int index : m_retailStrategicCandidates)
	{
		const Coord3D base = baseOf(*ThePlayerList->getNthPlayer(index));
		const Bool known = base.x != 0.0f || base.y != 0.0f || base.z != 0.0f;
		scored.emplace_back(index, known ? tacticalDistance(home, base) : 0.0f);
	}
	const Int roll = RetailStrategicChoice::needsRoll(scored) ? GameLogicRandomValue(1, 100) : 0;
	const Int chosen = RetailStrategicChoice::choose(scored, roll);
	m_retailStrategicTarget = chosen;
	if (trace)
		std::fprintf(stderr, "AI_STRATEGIC_ENEMY\t%u\t%d\t%d\t%zu\thome=%.1f,%.1f,%.1f\tfirst=%.1f\n", TheGameLogic->getFrame(),
			m_player->getPlayerIndex(), chosen, scored.size(), home.x, home.y, home.z, scored.front().second);
}

const Player* AISkirmishPlayer::retailTargetBiasEnemy(Player* attackerOwner)
{
	return attackerOwner && attackerOwner->isSkirmishAIPlayer() ? retailStrategicEnemy(*attackerOwner) : nullptr;
}

void AISkirmishPlayer::pointRetailThreatScan(const Coord3D& point, UnsignedInt frame)
{
	m_retailThreatScan.point = point;
	m_retailThreatScan.radius = retailTuning.defaultTargetThreatRadius;
	refreshRetailThreatScan(frame);
}

void AISkirmishPlayer::refreshRetailThreatScan(UnsignedInt frame)
{
	if (m_retailThreatScan.scanned &&
		frame == m_retailThreatScan.frame)
		return;
	const RetailBattleSite record = scanRetailTargetThreat(*m_player, m_retailThreatScan.point, m_retailThreatScan.radius);
	m_retailThreatScan.scanned = TRUE;
	m_retailThreatScan.frame = frame;
	m_retailThreatScan.total = record.total;
	m_retailThreatScan.categories.assign(record.categories.begin(), record.categories.end());
}

Real AISkirmishPlayer::getRetailStrategicEnemyBias(const Player* strategicEnemy, const Player* targetOwner)
{
	return strategicEnemy && targetOwner == strategicEnemy ? RETAIL_STRATEGIC_ENEMY_TARGET_BIAS : 0.0f;
}

Bool AISkirmishPlayer::updateRetailFarmRaid(const std::vector<Object*>& soldiers, const Object* keep, Int phase,
	UnsignedInt frame, Bool canStart, Bool trace)
{
	auto& raid = m_retailFarmRaid;
	const auto endRaid = [&] {
		if (raid.issuedFrame != 0)
		{
			raid.target = INVALID_ID;
			raid.members.fill(INVALID_ID);
			raid.issuedFrame = 0;
			raid.lastIdlePosition = {};
			raid.idleSince = 0;
			raid.nextFrame = frame + GameLogicRandomValue(10 * LOGICFRAMES_PER_SECOND, 60 * LOGICFRAMES_PER_SECOND);
		}
		return FALSE;
	};
	const Object* previousTarget = TheGameLogic->findObjectByID(raid.target);
	const Bool targetHeld = previousTarget && isRetailRaidBuilding(*previousTarget) &&
		m_player->getRelationship(previousTarget->getTeam()) == ENEMIES;
	if (raid.issuedFrame != 0)
	{
		std::array<Object*, 3> executingMembers{};
		size_t executingCount = 0;
		size_t liveCount = 0;
		Coord3D center{};
		Bool engaged = FALSE;
		for (ObjectID id : raid.members)
		{
			Object* unit = TheGameLogic->findObjectByID(id);
			if (!unit || unit->isEffectivelyDead() || unit->getControllingPlayer() != m_player)
				continue;
			const auto* horde = static_cast<const HordeAIUpdate*>(unit->findUpdateModule(NAMEKEY("HordeAIUpdate")));
			AIUpdateInterface* ai = unit->getAI();
			center = center + *unit->getPosition();
			++liveCount;
			engaged = engaged || unit->isKindOf(KINDOF_NO_FREEWILL_ENTER) ||
				(horde ? horde->isEngaging() : ai && ai->getCurrentVictim());
			const Bool executing = horde ? horde->isExecutingPlannerOrder(raid.target, raid.issuedFrame)
				: ai && ai->isExecutingRetailPlannerOrder(raid.target, raid.issuedFrame);
			if (executing && ai)
				executingMembers[executingCount++] = unit;
		}
		if (targetHeld && executingCount > 0)
		{
			center.scale(1.0f / static_cast<Real>(liveCount));
			const Bool moved = raid.idleSince == 0 ||
				tacticalDistanceSquared(center, raid.lastIdlePosition) > sqr(retailTuning.teamIdleCheckRadius);
			if (moved)
				raid.lastIdlePosition = center;
			if (moved || engaged)
				raid.idleSince = frame;
			if (static_cast<Real>(frame - raid.idleSince) <
					retailTuning.teamTimeUntilConsideredIdle * static_cast<Real>(LOGICFRAMES_PER_SECOND))
				return TRUE;
		}
		for (size_t i = 0; i < executingCount; ++i)
		{
			Object* unit = executingMembers[i];
			unit->getAI()->aiIdle(CMD_FROM_AI);
			if (previousTarget && !targetHeld)
				m_retailObjectives.erase({unit->getID(), raid.target, previousTarget->getTeam()->getID()});
		}
	}
	if ((!canStart && !raid.issuedFrame) || frame < raid.nextFrame)
		return FALSE;

	std::vector<Object*> roster;
	for (Object* unit : soldiers)
		if (unit->isAbleToAttack() && isRetailTacticRecruit(*unit) && isRetailFarmRaider(*unit) &&
			(!raid.issuedFrame || std::find(raid.members.begin(), raid.members.end(), unit->getID()) != raid.members.end()))
			roster.push_back(unit);
	const size_t minimum = raid.issuedFrame || phase == 0 ? 1 : 2;
	if (roster.size() < minimum)
		return endRaid();
	const Coord3D home = keep ? *keep->getPosition() : *roster.front()->getPosition();
	std::sort(roster.begin(), roster.end(), [&](const Object* a, const Object* b) {
		const auto rank = [&](const Object* unit) {
			return std::make_pair(tacticalDistanceSquared(*unit->getPosition(), home), unit->getID());
		};
		return rank(a) < rank(b);
	});
	if (roster.size() > raid.members.size())
		roster.resize(raid.members.size());
	Coord3D center{};
	for (const Object* unit : roster)
		center = center + *unit->getPosition();
	center.scale(1.0f / static_cast<Real>(roster.size()));

	Player* enemy = retailStrategicEnemy(*m_player);
	if (!enemy)
		return endRaid();
	if (phase == 0 && raid.rushPolicy == 0)
		raid.rushPolicy = GameLogicRandomValue(1, 100) < 95 ? 1 : -1;
	if (phase == 0 && raid.rushPolicy < 0)
		return FALSE;

	const Object* enemyBase = nullptr;
	std::vector<Object*> candidates;
	for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (object->getControllingPlayer() != enemy || !isRetailRaidBuilding(*object))
			continue;
		if (object->isKindOf(KINDOF_DOZER_FACTORY) && (!enemyBase || object->getID() < enemyBase->getID()))
			enemyBase = object;
		if (object != previousTarget && isRetailTacticVisible(*object, m_player->getPlayerIndex()))
			candidates.push_back(object);
	}
	std::sort(candidates.begin(), candidates.end(), [](const Object* a, const Object* b) {
		return a->getID() < b->getID();
	});
	const Waypoint* start = retailPlayerStart(*enemy);
	const Coord3D* enemyPosition = nullptr;
	if (enemyBase)
		enemyPosition = isRetailTacticVisible(*enemyBase, m_player->getPlayerIndex()) ? enemyBase->getPosition()
			: start ? start->getLocation() : nullptr;
	const RetailArmy* enemyRules = retailPolicy(*enemy).army;
	const ThingTemplate* farm = enemyRules ? TheThingFactory->findTemplate(enemyRules->farm, FALSE) : nullptr;
	std::vector<std::pair<Int, Object*>> farms;
	std::vector<std::pair<Int, Object*>> otherBuildings;
	for (Object* building : candidates)
	{
		const Bool economy = building->isKindOf(KINDOF_ECONOMY_STRUCTURE) || building->isKindOf(KINDOF_SUPPLY_GATHERING_CENTER) ||
			(farm && building->getTemplate()->isEquivalentTo(farm));
		if (!economy && building->isKindOf(KINDOF_WALL_SEGMENT) && !building->isKindOf(KINDOF_CAN_ATTACK))
			continue;
		const Int weight = enemyPosition ? retailRaidWeight(*building, center, *enemyPosition) : 5;
		if (weight == 0)
			continue;
		const auto eligible = [&](const Object* unit) {
			return !m_retailObjectives.contains({unit->getID(), building->getID(), building->getTeam()->getID()}) &&
				canRetailTacticAttack(*unit, *building);
		};
		if (static_cast<size_t>(std::count_if(roster.begin(), roster.end(), eligible)) < minimum)
			continue;
		Object* lead = *std::find_if(roster.begin(), roster.end(), eligible);
		if (!enemyPosition || TheAI->pathfinder()->quickDoesPathExistToObject(lead, lead->getPosition(), building))
			(economy ? farms : otherBuildings).emplace_back(weight, building);
	}
	if (farms.empty() && otherBuildings.empty())
		return endRaid();
	const Bool preferFarm = !farms.empty() && (otherBuildings.empty() || GameLogicRandomValue(0, 4) != 0);
	Object* target = chooseRetailRaidBuilding(preferFarm ? farms : otherBuildings, enemyPosition != nullptr);
	const size_t limit = raid.issuedFrame ? roster.size()
		: GameLogicRandomValue(static_cast<Int>(minimum), static_cast<Int>(raid.members.size()));
	const UnsignedInt owner = target->getTeam()->getID();
	size_t recruited = 0;
	raid.members.fill(INVALID_ID);
	for (Object* unit : roster)
	{
		const auto key = std::make_tuple(unit->getID(), target->getID(), owner);
		if (!m_retailObjectives.contains(key) && canRetailTacticAttack(*unit, *target) && issueRetailTacticAttack(*unit, *target))
		{
			m_retailObjectives.emplace(key, RetailObjective{frame, 0});
			raid.members[recruited++] = unit->getID();
			if (recruited == limit)
				break;
		}
	}
	if (recruited == 0)
		return endRaid();
	raid.target = target->getID();
	raid.issuedFrame = frame;
	raid.lastIdlePosition = {};
	raid.idleSince = 0;
	if (trace)
		std::fprintf(stderr, "AI_FARM_RAID\t%u\t%d\t%d\t%zu\n", frame, m_player->getPlayerIndex(), raid.target, recruited);
	return TRUE;
}

void AISkirmishPlayer::openRetailRoamingDefense(const Object& keep, const std::vector<Object*>& resourceBuildings)
{
	m_retailRoaming.keep = keep.getID();
	for (const Object* building : resourceBuildings)
		m_retailRoaming.resourceBuildings.push_back(building->getID());
}

void AISkirmishPlayer::updateRetailRoamingDefense(UnsignedInt frame)
{
	if (!RetailSkirmishBuildRules::isRoamDispatchFrame(frame))
		return;
	if (RetailSkirmishBuildRules::startsRoamCycle(frame))
		m_retailRoamingSent.clear();
	const Object* keep = TheGameLogic->findObjectByID(m_retailRoaming.keep);
	if (!keep || keep->isEffectivelyDead() || keep->getControllingPlayer() != m_player)
		return;
	Object* recruit = nullptr;
	for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (object->getControllingPlayer() != m_player || object->isEffectivelyDead() ||
			(recruit && recruit->getID() < object->getID()) ||
			object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || object->isKindOf(KINDOF_INERT) ||
			object->isKindOf(KINDOF_AIRCRAFT) || object->isKindOf(KINDOF_GIANT_BIRD))
			continue;
		const AIUpdateInterface* ai = object->getAI();
		const auto* horde = static_cast<const HordeAIUpdate*>(object->findUpdateModule(NAMEKEY("HordeAIUpdate")));
		const Bool sent = std::find(m_retailRoamingSent.begin(), m_retailRoamingSent.end(), object->getID()) != m_retailRoamingSent.end();
		if (ai && !ai->getDozerAIInterface() && object->isAbleToAttack() && isRetailTacticRecruit(*object) &&
			ai->canAcceptRetailPlannerOrder(FALSE) &&
			RetailSkirmishBuildRules::mayRoam(horde && horde->firesAtPlace(), sent))
			recruit = object;
	}
	if (!recruit)
		return;
	const Coord3D home = *keep->getPosition();
	Coord3D point = home;
	ObjectID destination = INVALID_ID;
	if (m_retailRoaming.resourceBuildings.empty())
	{
		const Real angle = INT_TO_REAL(GameLogicRandomValue(0, 6));
		point.x += 400.0f * WWMath::CosTrig(angle);
		point.y += 400.0f * WWMath::SinTrig(angle);
		point.z = TheTerrainLogic->getGroundHeight(point.x, point.y);
	}
	else
	{
		std::vector<const Object*> nearby;
		for (ObjectID id : m_retailRoaming.resourceBuildings)
			if (const Object* building = TheGameLogic->findObjectByID(id);
				building && RetailSkirmishBuildRules::isRoamDestination(!building->isEffectivelyDead(), building->getControllingPlayer() == m_player) &&
				(*building->getPosition() - home).lengthSqr() < sqr(900.0f))
				nearby.push_back(building);
		if (nearby.empty())
			return;
		const Object* building = nearby[GameLogicRandomValue(0, static_cast<Int>(nearby.size()) - 1)];
		point = *building->getPosition();
		destination = building->getID();
	}
	m_retailRoamingSent.push_back(recruit->getID());
	recruit->getAI()->aiAttackMoveToPosition(&point, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	static const Bool trace = std::getenv("GENERALSX_SKIRMISH_AI_TRACE") != nullptr;
	if (trace)
		std::fprintf(stderr, "AI_ROAMING_DEFENSE\t%u\t%d\t%d\t%d\t%a\t%a\n",
			frame, m_player->getPlayerIndex(), recruit->getID(), destination, point.x, point.y);
}

void AISkirmishPlayer::updateRetail()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!TheRetailCommandCatalog || !m_player->isPlayableSide() || !m_player->isPlayerActive() || frame == 0 ||
		frame % (2 * LOGICFRAMES_PER_SECOND) != static_cast<UnsignedInt>(m_player->getPlayerIndex()))
		return;
	PROFILER_SECTION_NAME("AISkirmishPlayer::updateRetail");
	m_retailRoaming = {};
	const RetailSkirmishPolicy policy = retailPolicy(*m_player);
	const RetailArmy* rules = policy.army;
	if (!rules)
		return;

	const Real elapsed = INT_TO_REAL(frame) / static_cast<Real>(LOGICFRAMES_PER_SECOND);
	const auto phaseAt = [rules](Real seconds) {
		return seconds < rules->rushSeconds ? 0 : seconds < rules->rushSeconds + rules->midgameSeconds ? 1 : 2;
	};
	const Int phase = phaseAt(elapsed);
	const ThingTemplate* farm = TheThingFactory->findTemplate(rules->farm, FALSE);
	const auto isScavengedBuilding = [&](const ThingTemplate& type) {
		return std::any_of(rules->scavengedBuildings.begin(), rules->scavengedBuildings.end(), [&](const AsciiString& building) {
			const ThingTemplate* scavenged = TheThingFactory->findTemplate(building, FALSE);
			return scavenged && type.isEquivalentTo(scavenged);
		});
	};
	std::vector<const ThingTemplate*> offensiveBuildings;
	for (const AsciiString& name : rules->offensiveBuildings)
		if (const ThingTemplate* type = TheThingFactory->findTemplate(name, FALSE); type && type->isKindOf(KINDOF_STRUCTURE))
			offensiveBuildings.push_back(type);
	const auto isOffensiveBuilding = [&](const ThingTemplate& type) {
		return std::any_of(offensiveBuildings.begin(), offensiveBuildings.end(), [&](const ThingTemplate* offensive) {
			return type.isEquivalentTo(offensive);
		});
	};
	const auto isFarm = [&](const ThingTemplate& type) -> Bool {
		if (isScavengedBuilding(type))
			return FALSE;
		return type.isKindOf(KINDOF_ECONOMY_STRUCTURE) || (farm && type.isEquivalentTo(farm));
	};
	static const Bool trace = std::getenv("GENERALSX_SKIRMISH_AI_TRACE") != nullptr;
	{
		PROFILER_SECTION_NAME("SkirmishAI::strategicEnemy");
		updateRetailStrategicEnemy(trace);
	}
	const Int playerIndex = m_player->getPlayerIndex();
	Int farms = 0;
	const GameDifficulty difficulty = m_player->getPlayerDifficulty();
	const Int farmLimit = policy.difficulty && policy.difficulty->farmLimit >= 0
		? policy.difficulty->farmLimit : std::numeric_limits<Int>::max();

	Object* keep = nullptr;
	Bool fortressPresent = FALSE;
	Int dozerCount = 0;
	const AsciiString dozerAssignment = TheAI->getAiData()->getRetailDozerAssignment(m_player->getSide());
	const ThingTemplate* assignedDozer = dozerAssignment.isNotEmpty()
		? TheThingFactory->findTemplate(dozerAssignment, FALSE) : nullptr;
	std::vector<Object*> builders;
	std::vector<Object*> plots;
	std::vector<Object*> producers;
	std::vector<Object*> soldiers;
	std::vector<Object*> owned;
	std::vector<Object*> farmBuildings;
	std::vector<Coord3D> ownedFarmPositions;
	std::vector<Object*> roamBuildings;
	{
		PROFILER_SECTION_NAME("SkirmishAI::scanObjects");
	for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (object->getControllingPlayer() != m_player || object->isEffectivelyDead())
			continue;
		owned.push_back(object);
		AIUpdateInterface* ai = object->getAI();
		DozerAIInterface* dozer = ai ? ai->getDozerAIInterface() : nullptr;
		if (RetailSkirmishBuildRules::isCountedDozer(dozer != nullptr, assignedDozer != nullptr,
			assignedDozer && object->getTemplate()->isEquivalentTo(assignedDozer),
			!object->isKindOf(KINDOF_SELECTABLE)))
			++dozerCount;
		const Bool ordinaryFarm = isFarm(*object->getTemplate());
		const Bool finished = !object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
		if (difficulty == DIFFICULTY_EASY && finished &&
			(ordinaryFarm || object->isKindOf(KINDOF_SUPPLY_GATHERING_CENTER)) && !object->isKindOf(KINDOF_LINKED_TO_FLAG))
			roamBuildings.push_back(object);
		if (ordinaryFarm)
		{
			++farms;
			ownedFarmPositions.push_back(*object->getPosition());
			if (finished)
				farmBuildings.push_back(object);
		}
		else
		{
			fortressPresent = fortressPresent || isRetailFortressKeep(*object->getTemplate()) ||
				(object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && isRetailFortress(*object->getTemplate()));
			if (object->isKindOf(KINDOF_STRUCTURE) && !isScavengedBuilding(*object->getTemplate()))
				m_retailBuiltStructures.insert(object->getTemplate()->getName());
		}
		if (object->isDisabled() || object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || object->getContainedBy())
			continue;
		if (!keep && object->isKindOf(KINDOF_COMMANDCENTER))
			keep = object;
		if (auto* foundation = FoundationAIUpdate::find(*object); foundation && foundation->canBuildOn(m_player))
			plots.push_back(object);
		if (object->getProductionUpdateInterface())
			producers.push_back(object);
		if (ai)
		{
			if (dozer)
			{
				if (!dozer->isAnyTaskPending() && ai->isIdle())
					builders.push_back(object);
			}
			else if (!object->isKindOf(KINDOF_IMMOBILE) && !object->isKindOf(KINDOF_INERT) &&
				(object->isKindOf(KINDOF_HORDE) || object->isKindOf(KINDOF_CAN_ATTACK)))
				soldiers.push_back(object);
		}
	}
	}

	if (keep && m_player->getSide() == "Dwarves" && !retailTuning.disableUnitUpgrading)
		chooseRetailDwarvenEra(*m_player, *keep);

	const auto countType = [&](const ThingTemplate* type) {
		return static_cast<Int>(std::count_if(owned.begin(), owned.end(), [type](const Object* object) {
			return object->getTemplate()->isEquivalentTo(type) || object->getHeroIdentityTemplate()->isEquivalentTo(type);
		}));
	};
	const auto countQueued = [&](const ThingTemplate* type) {
		Int queued = 0;
		for (Object* object : owned)
		{
			if (const ProductionUpdateInterface* production = object->getProductionUpdateInterface())
				queued += static_cast<Int>(production->countUnitTypeInQueue(type));
		}
		return queued;
	};
	Money* money = m_player->getMoney();
	const Int savingsDifficulty = std::clamp<Int>(difficulty, DIFFICULTY_EASY, DIFFICULTY_HARD);
	UnsignedInt savingsLimit = 5000 * savingsDifficulty;
	for (const AsciiString& name : rules->heroes)
	{
		const ThingTemplate* hero = TheThingFactory->findTemplate(name, FALSE);
		if (hero && !HeroRoster::isAlive(m_player, hero) && !HeroRoster::isQueued(m_player, hero))
			savingsLimit = std::max(savingsLimit, static_cast<UnsignedInt>(std::max(0, HeroRoster::price(m_player, hero).cost)));
	}
	if (farms > 2 && m_retailSavings < savingsLimit)
	{
		const Real saving = money->countMoney() * rules->percentToSave[phase] / (3 - savingsDifficulty);
		if (saving > 1.0f)
			m_retailSavings += money->withdraw(static_cast<UnsignedInt>(std::min<Real>(saving, money->countMoney())), FALSE);
	}
	if (trace && (frame < 2 * LOGICFRAMES_PER_SECOND || phase != phaseAt(elapsed - 2.0f)))
	{
		std::fprintf(stderr, "AI_PHASE\t%u\t%d\t%d\t%u\t%u\t%d\n",
			frame, playerIndex, phase, money->countMoney(), m_retailSavings, farms);
	}
	const auto spendWithSavings = [&](Int cost, auto purchase) {
		const UnsignedInt cash = money->countMoney();
		const UnsignedInt price = static_cast<UnsignedInt>(std::max(0, cost));
		const UnsignedInt needed = price > cash ? price - cash : 0;
		if (needed > m_retailSavings)
			return FALSE;
		money->deposit(needed, FALSE, FALSE);
		if (purchase())
		{
			m_retailSavings -= needed;
			return TRUE;
		}
		money->withdraw(needed, FALSE);
		return FALSE;
	};
	std::vector<std::pair<const ThingTemplate*, const RetailArmyMember*>> army;
	for (const RetailArmyMember& member : rules->members)
		if (const ThingTemplate* unit = TheThingFactory->findTemplate(member.type, FALSE))
			army.emplace_back(unit, &member);
	const auto resolveArmyTemplate = [&](const ThingTemplate* type) -> const ThingTemplate* {
		if (!type)
			return nullptr;
		const ThingTemplate* resolved = nullptr;
		Real resolvedShare = -1.0f;
		for (const auto& [planned, member] : army)
		{
			if (matchesArmyType(*type, *planned) && member->share[phase] > resolvedShare)
			{
				resolved = planned;
				resolvedShare = member->share[phase];
			}
		}
		return resolved ? resolved : type;
	};
	const auto armyWeight = [&](const ThingTemplate& unit, Bool anyPhase) {
		Real weight = 0.0f;
		for (const auto& [planned, member] : army)
		{
			if (matchesArmyType(unit, *planned))
				weight = std::max(weight, anyPhase ? std::max({member->share[0], member->share[1], member->share[2]}) : member->share[phase]);
		}
		return weight;
	};
	const auto producesArmy = [&](const ThingTemplate& building) {
		const CommandSet* set = TheRetailCommandCatalog->findCommandSet(building.friend_getCommandSetString());
		if (!set)
			return FALSE;
		for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
		{
			const CommandButton* button = set->getCommandButton(slot);
			const ThingTemplate* unit = button ? static_cast<const ThingTemplate*>(button->getThingTemplate()) : nullptr;
			if (unit && button->getCommandType() == GUI_COMMAND_UNIT_BUILD && armyWeight(*unit, FALSE) > 0.0f)
				return TRUE;
		}
		return FALSE;
	};

	const Int armySize = std::count_if(soldiers.begin(), soldiers.end(), [&](const Object* unit) {
		return armyWeight(*unit->getTemplate(), TRUE) > 0.0f ||
			armyWeight(*unit->getHeroIdentityTemplate(), TRUE) > 0.0f;
	});
	const Bool needsArmy = armySize < RETAIL_ATTACK_WAVE_MIN_UNITS;
	const Int commandPointTotal = m_player->getCommandPointsTotal();
	const Real commandPointUsage = commandPointTotal > 0
		? INT_TO_REAL(m_player->getCommandPointsUsed()) / INT_TO_REAL(commandPointTotal) : 0.0f;
	const Real baseUnitPriority = phase == 0 ? 500.0f : rules->defaultPriority;
	const Real priorityGrowth = (rules->mustUseCommandPoints[phase] - commandPointUsage) * rules->lowUnitPriority[phase];
	const Real unitPriorityCap = 1800.0f + (1.0f - commandPointUsage) * 300.0f;
	const auto adjustUnitPriority = [&](Real current) {
		return std::min(std::max(rules->defaultPriority, current + priorityGrowth), unitPriorityCap);
	};
	const auto isOrdinaryArmyUnit = [](const ThingTemplate& type) {
		return !type.isKindOf(KINDOF_HERO) && !type.isKindOf(KINDOF_SHIP);
	};
	const auto unitPriority = [&](const ThingTemplate& unit) {
		const auto pending = m_retailUnitPriorities.find(unit.getName());
		return pending == m_retailUnitPriorities.end() ? baseUnitPriority : std::max(baseUnitPriority, pending->second);
	};
	const auto armyRecipe = [&](Object& producer, const CommandButton* button) -> const ThingTemplate* {
		if (!button || button->getCommandType() != GUI_COMMAND_UNIT_BUILD ||
			button->getRequiredRank() > producer.getExperienceTracker()->getRank() ||
			!HeroRoster::buttonUpgradesMet(button, m_player, &producer))
			return nullptr;
		return resolveArmyTemplate(button->getThingTemplate());
	};
	const auto chooseArmyUnit = [&](Object& producer, const CommandSet& set, Bool request) -> const CommandButton* {
		const CommandButton* selected = nullptr;
		Bool selectedAffordable = FALSE;
		Real bestPriority = baseUnitPriority;
		Real bestWeight = 0.0f;
		const Bool allowUnaffordableWinner = !request &&
			!RetailSkirmishBuildRules::shouldFallBackToCheaperUnit(needsArmy != FALSE);
		for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
		{
			const CommandButton* button = set.getCommandButton(slot);
			const ThingTemplate* unit = armyRecipe(producer, button);
			if (!unit)
				continue;
			const Real weight = armyWeight(*unit, FALSE);
			if (weight <= 0.0f)
				continue;
			if (RetailSkirmishBuildRules::shouldEnforceUnitShareLimit(
					unit->isKindOf(KINDOF_SHIP) != FALSE,
					producer.isKindOf(KINDOF_LINKED_TO_FLAG) != FALSE) &&
				!RetailSkirmishBuildRules::withinArmyShareLimit(
					RetailSkirmishBuildRules::totalOwnedAndQueued(countType(unit), countQueued(unit)),
					armySize, weight))
				continue;
			const Real score = weight / INT_TO_REAL(1 + countType(unit));
			const Real priority = request ? baseUnitPriority : unitPriority(*unit);
			if (priority < bestPriority || (priority == bestPriority && score <= bestWeight))
				continue;
			const CanMakeType status = TheBuildAssistant->canMakeUnit(&producer, unit);
			const Bool allowed = status == CANMAKE_OK ||
				(request && (status == CANMAKE_NO_MONEY || status == CANMAKE_NO_COMMAND_POINTS)) ||
				(allowUnaffordableWinner && status == CANMAKE_NO_MONEY);
			if (!allowed)
				continue;
			bestPriority = priority;
			bestWeight = score;
			selected = button;
			selectedAffordable = request || status == CANMAKE_OK;
		}
		return selectedAffordable ? selected : nullptr;
	};
	const Bool canBuildArmy = !retailTuning.disableUnitBuilding && m_player->getCanBuildUnits();
	const ThingTemplate* replacementDozer = nullptr;
	if (dozerCount < RetailSkirmishBuildRules::desiredDozerCount(phase) && canBuildArmy &&
		!retailTuning.disableBaseBuilding && m_player->getCanBuildBase())
		replacementDozer = assignedDozer;
	Int queuedDozers = 0;
	if (replacementDozer)
	{
		for (Object* object : owned)
		{
			if (const ProductionUpdateInterface* production = object->getProductionUpdateInterface())
				queuedDozers += static_cast<Int>(production->countUnitTypeInQueue(replacementDozer));
		}
	}
	Bool needsDozer = replacementDozer &&
		RetailSkirmishBuildRules::shouldTrainDozer(phase, dozerCount, queuedDozers);
	std::set<AsciiString> supportedUnitRequests;
	if (canBuildArmy)
	{
		for (Object* producer : producers)
		{
			const CommandSet* set = retailCommands(*producer);
			if (!set)
				continue;
			for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
			{
				const ThingTemplate* unit = armyRecipe(*producer, set->getCommandButton(slot));
				if (unit && isOrdinaryArmyUnit(*unit) && armyWeight(*unit, TRUE) > 0.0f)
					supportedUnitRequests.insert(unit->getName());
			}
			if (producer->getProductionUpdateInterface()->getProductionCount() != 0)
				continue;
			for (Bool request : {TRUE, FALSE})
			{
				const CommandButton* button = chooseArmyUnit(*producer, *set, request);
				const ThingTemplate* unit = button ? resolveArmyTemplate(button->getThingTemplate()) : nullptr;
				if (unit && isOrdinaryArmyUnit(*unit))
					m_retailUnitPriorities.try_emplace(unit->getName(), 0.0f);
			}
		}
	}
	std::erase_if(m_retailUnitPriorities, [&](const auto& pending) {
		return !supportedUnitRequests.contains(pending.first);
	});
	for (auto& [name, adjustment] : m_retailUnitPriorities)
	{
		const Real previous = std::max(baseUnitPriority, adjustment);
		if (owned.size() > 1)
			adjustment = adjustUnitPriority(previous);
		if (trace)
			std::fprintf(stderr, "AI_UNIT_REQUEST\t%u\t%d\t%s\t%.9g\t%.9g\t%.9g\n",
				frame, playerIndex, name.str(), baseUnitPriority, previous, std::max(baseUnitPriority, adjustment));
	}
	struct ArmyOrder
	{
		Object* producer = nullptr;
		const CommandButton* button = nullptr;
		Real priority = -std::numeric_limits<Real>::infinity();
	};
	const auto prioritizedArmyOrder = [&] {
		ArmyOrder order;
		if (!canBuildArmy)
			return order;
		for (Object* producer : producers)
		{
			const CommandSet* set = retailCommands(*producer);
			if (!set || producer->getProductionUpdateInterface()->getProductionCount() != 0)
				continue;
			const CommandButton* button = chooseArmyUnit(*producer, *set, FALSE);
			const ThingTemplate* unit = button ? resolveArmyTemplate(button->getThingTemplate()) : nullptr;
			if (unit)
			{
				const Real priority = unitPriority(*unit);
				if (priority > order.priority)
					order = {producer, button, priority};
			}
		}
		return order;
	};

	struct UpgradeOrder
	{
		Object* producer = nullptr;
		const UpgradeTemplate* upgrade = nullptr;
		Real priority = 0.0f;
		UnsignedInt cost = 0;
	};
	std::vector<UpgradeOrder> upgrades;
	Int researchSlots = 0;
	{
		const auto upgradeComplete = [&](const Object& producer, const UpgradeTemplate& upgrade) {
			return upgrade.getUpgradeType() == UPGRADE_TYPE_PLAYER ? m_player->hasUpgradeComplete(&upgrade) :
				producer.hasUpgrade(&upgrade);
		};
		const auto staleRequest = [&](const auto& entry) {
			const Object* producer = TheGameLogic->findObjectByID(entry.first.first);
			const UpgradeTemplate* upgrade = TheUpgradeCenter->findUpgrade(entry.first.second);
			return !producer || producer->isEffectivelyDead() || producer->getControllingPlayer() != m_player ||
				!upgrade || upgradeComplete(*producer, *upgrade);
		};
		std::erase_if(m_retailUpgradePlans, staleRequest);
		std::erase_if(m_retailFortressStrategies, staleRequest);
		const auto unlocksWantedUnit = [&](const Object& producer, const UpgradeTemplate& upgrade) {
			const CommandSet* set = retailCommands(producer);
			for (Int slot = 0; set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
			{
				const CommandButton* button = set->getCommandButton(slot);
				const ThingTemplate* unit = button ? button->getThingTemplate() : nullptr;
				if (!unit || (button->getCommandType() != GUI_COMMAND_UNIT_BUILD &&
					button->getCommandType() != GUI_COMMAND_SECONDARY_UNIT_BUILD))
					continue;
				const auto& needed = button->getNeededUpgrades();
				if (std::find(needed.begin(), needed.end(), &upgrade) != needed.end() && armyWeight(*unit, FALSE) > 0.0f)
					return TRUE;
			}
			return FALSE;
		};
		const auto fortressScore = [&](const Object& producer, const UpgradeTemplate& upgrade) {
			auto& state = m_retailFortressStrategies[std::make_pair(producer.getID(), upgrade.getUpgradeName())];
			if (state.nextFrame == 0 || state.nextFrame <= frame)
			{
				Int seconds = (RETAIL_FORTRESS_PERIOD_BASE - phase) * RETAIL_FORTRESS_PERIOD_SECONDS;
				if (m_player->getPlayerDifficulty() > DIFFICULTY_NORMAL)
					seconds -= RETAIL_FORTRESS_PERIOD_SECONDS;
				state.nextFrame = frame + static_cast<UnsignedInt>(seconds) * LOGICFRAMES_PER_SECOND;
				if (!state.open && ownsRetailDozerFactory(*m_player))
				{
					const Int odds = money->countMoney() + m_retailSavings > RETAIL_FORTRESS_RICH_FUNDS
						? RETAIL_FORTRESS_RICH_ODDS : RETAIL_FORTRESS_POOR_ODDS;
					state.open = GameLogicRandomValue(1, odds) == 1;
					if (trace)
						std::fprintf(stderr, "AI_FORTRESS_DRAW\t%u\t%d\t%s\t%s\t%d\n", frame, playerIndex,
							producer.getTemplate()->getName().str(), upgrade.getUpgradeName().str(), odds);
				}
			}
			return state.open ? RetailUpgradeScore::Normal : RetailUpgradeScore::Reject;
		};
		const auto antiScore = [&](const Object& producer, const RetailAntiStrategy& rule) {
			if (producer.testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY) ||
				producer.testStatus(OBJECT_STATUS_SUMMONING_REPLACEMENT))
				return RetailUpgradeScore::Reject;
			if (phase == 0)
			{
				const Int owned = static_cast<Int>(m_retailUnitRegistry.size());
				Int counters = 0;
				for (ObjectID id : m_retailUnitRegistry)
					if (const Object* object = TheGameLogic->findObjectByID(id); object && object->isKindOf(rule.rushCounter))
						++counters;
				return owned > 0 && INT_TO_REAL(counters) / INT_TO_REAL(owned) >= RETAIL_ANTI_RUSH_SHARE ?
					RetailUpgradeScore::Reject : RetailUpgradeScore::Force;
			}
			const AIUpdateInterface* ai = producer.getAI();
			const Object* victim = ai ? ai->getCurrentVictim() : nullptr;
			if (victim && !victim->isKindOf(KINDOF_STRUCTURE) && victim->isKindOf(rule.target))
				return RetailUpgradeScore::Force;
			const RetailBattleSite* site = nullptr;
			Real best = RETAIL_ANTI_SITE_RANGE * RETAIL_ANTI_SITE_RANGE;
			Real referenceX = producer.getPosition()->x;
			Real referenceY = producer.getPosition()->y;
			for (const RetailBattleSite& candidate : m_retailBattleSites)
			{
				if (victim)
				{
					const Coord3D& aim = *victim->getPosition();
					if (candidate.position.z * aim.z + candidate.position.y * aim.y + aim.x * candidate.position.x < 0.0f)
						continue;
				}
				referenceX -= candidate.position.x;
				referenceY -= candidate.position.y;
				const Real distance = referenceY * referenceY + referenceX * referenceX;
				if (distance < best)
				{
					best = distance;
					site = &candidate;
				}
			}
			if (site)
				return classifyRetailBattleSite(*site) == rule.category ? RetailUpgradeScore::Force : RetailUpgradeScore::Reject;
			PartitionFilterPlayerAffiliation hostile(m_player, ALLOW_ENEMIES | ALLOW_NEUTRAL, TRUE);
			PartitionFilterAlive alive;
			PartitionFilter* filters[] = { &hostile, &alive, nullptr };
			SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(
				producer.getPosition(), RETAIL_ANTI_SCAN_RANGE, FROM_CENTER_2D, filters, ITER_SORTED_NEAR_TO_FAR);
			MemoryPoolObjectHolder holder(nearby);
			const Object* closest = nearby->first();
			while (closest && closest->getControllingPlayer() == m_player)
				closest = nearby->next();
			if (closest &&(closest->isKindOf(rule.target) || closest->isKindOf(rule.nearbyAlso)))
				return RetailUpgradeScore::Force;
			if (&rule == retailAntiStrategy(SkirmishUpgradeHeuristic::AntiCavalry) && victim)
				if (const Object* teamTarget = retailTeamTarget(producer); teamTarget && teamTarget->isKindOf(KINDOF_STRUCTURE) &&
					horizontalDistanceSquared(*producer.getPosition(), *victim->getPosition()) <
						RETAIL_ANTI_SITE_RANGE * RETAIL_ANTI_SITE_RANGE)
					return RetailUpgradeScore::Force;
			return GameLogicRandomValueReal(0.0f, 1.0f) < RETAIL_ANTI_FORCE_CHANCE ?
				RetailUpgradeScore::Force : RetailUpgradeScore::Reject;
		};
		const auto upgradeScore = [&](const Object& producer, const UpgradeTemplate& upgrade) {
			switch (upgrade.getSkirmishAIHeuristic())
			{
				case SkirmishUpgradeHeuristic::Important:
					return RetailUpgradeScore::Important;
				case SkirmishUpgradeHeuristic::FactoryUnitUnlock:
					return unlocksWantedUnit(producer, upgrade) ? RetailUpgradeScore::Important : RetailUpgradeScore::Normal;
				case SkirmishUpgradeHeuristic::Fortress:
					return fortressScore(producer, upgrade);
				case SkirmishUpgradeHeuristic::AntiCavalry:
				case SkirmishUpgradeHeuristic::AntiArcher:
				case SkirmishUpgradeHeuristic::AntiSpecial:
				case SkirmishUpgradeHeuristic::AntiInfantry:
				{
					const RetailUpgradeScore score = antiScore(producer, *retailAntiStrategy(upgrade.getSkirmishAIHeuristic()));
					if (trace)
						std::fprintf(stderr, "AI_ANTI_SCORE\t%u\t%d\t%s\t%s\t%d\n", frame, playerIndex,
							producer.getTemplate()->getName().str(), upgrade.getUpgradeName().str(), static_cast<Int>(score));
					return score;
				}
				default:
					return RetailUpgradeScore::Normal;
			}
		};
		auto orderedProducers = producers;
		std::sort(orderedProducers.begin(), orderedProducers.end(), [](const Object* a, const Object* b) {
			return a->getID() < b->getID();
		});
		Int activeResearch = 0;
		for (Object* producer : orderedProducers)
		{
			if (!producer->isKindOf(KINDOF_STRUCTURE))
				continue;
			const ProductionUpdateInterface* production = producer->getProductionUpdateInterface();
			for (const ProductionEntry* entry = production->firstProduction(); entry; entry = production->nextProduction(entry))
				if (entry->getProductionType() == PRODUCTION_UPGRADE)
					++activeResearch;
		}
		researchSlots = RetailSkirmishBuildRules::availableResearchSlots(phase, activeResearch);
		UpgradeOrder forcedRequest;
		UpgradeOrder importantRequest;
		UpgradeOrder researchRequest;
		Int pendingResearch = 0;
		for (Object* producer : orderedProducers)
		{
			const Bool research = producer->isKindOf(KINDOF_STRUCTURE);
			if (research ? (retailTuning.disableScienceUpgrading || researchSlots <= 0) :
				retailTuning.disableUnitUpgrading)
				continue;
			const CommandSet* set = retailCommands(*producer);
			if (!set || producer->getProductionUpdateInterface()->getProductionCount() != 0)
				continue;
			for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
			{
				const CommandButton* button = set->getCommandButton(slot);
				const UpgradeTemplate* upgrade = button ? button->getUpgradeTemplate() : nullptr;
				if (!upgrade ||
					(button->getCommandType() != GUI_COMMAND_OBJECT_UPGRADE &&
						(!research || button->getCommandType() != GUI_COMMAND_PLAYER_UPGRADE)) ||
					button->getRequiredRank() > producer->getExperienceTracker()->getRank() ||
					!HeroRoster::buttonUpgradesMet(button, m_player, producer) || upgradeComplete(*producer, *upgrade))
					continue;
				if (upgrade->getUpgradeType() == UPGRADE_TYPE_OBJECT && !producer->affectedByUpgrade(upgrade))
					continue;
				if (upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER && m_player->hasUpgradeInProduction(upgrade))
					continue;
				const auto cost = static_cast<UnsignedInt>(std::max(0, upgrade->calcCostToBuild(m_player)));
				const auto key = std::make_pair(producer->getID(), upgrade->getUpgradeName());
				if (research)
				{
					if (const auto plan = m_retailUpgradePlans.find(key); plan != m_retailUpgradePlans.end())
					{
						++pendingResearch;
						upgrades.push_back({producer, upgrade, plan->second.priority, cost});
						continue;
					}
					const RetailUpgradeScore score = upgradeScore(*producer, *upgrade);
					if (score == RetailUpgradeScore::Force && !forcedRequest.producer)
						forcedRequest = {producer, upgrade, RETAIL_FORCED_RESEARCH_PRIORITY, cost};
					else if (score == RetailUpgradeScore::Important && !importantRequest.producer)
						importantRequest = {producer, upgrade, 0.0f, cost};
					else if (score == RetailUpgradeScore::Normal && cost <= money->countMoney() / (activeResearch + 1) &&
						(!researchRequest.producer || cost < researchRequest.cost))
						researchRequest = {producer, upgrade, 0.0f, cost};
				}
				else
				{
					auto [plan, inserted] = m_retailUpgradePlans.try_emplace(key);
					if (inserted)
					{
						const Bool heuristic = upgrade->getSkirmishAIHeuristic() != SkirmishUpgradeHeuristic::Normal;
						if (phase == 0 && (!heuristic || upgradeScore(*producer, *upgrade) != RetailUpgradeScore::Force))
						{
							m_retailUpgradePlans.erase(plan);
							continue;
						}
						plan->second.priority = rollRetailUpgradePriority(rules->unitUpgradePriority, FALSE);
						const RetailUpgradeScore score = phase == 0 ? RetailUpgradeScore::Force :
							heuristic ? upgradeScore(*producer, *upgrade) : RetailUpgradeScore::Normal;
						if (score == RetailUpgradeScore::Reject)
						{
							m_retailUpgradePlans.erase(plan);
							continue;
						}
						if (heuristic)
							plan->second.priority = RETAIL_HEURISTIC_UNIT_UPGRADE_PRIORITY;
						if (score == RetailUpgradeScore::Force)
							plan->second.admitted = TRUE;
						else
						{
							const Real roll = GameLogicRandomValueReal(0.0f, 1.0f);
							plan->second.admitted = rules->unitUpgradeChance > 0.0f && roll <= rules->unitUpgradeChance;
						}
					}
					if (plan->second.admitted)
						upgrades.push_back({producer, upgrade, plan->second.priority, cost});
				}
			}
		}
		const RetailPriorityRange* researchRange = &rules->normalResearchPriority;
		if (forcedRequest.producer)
		{
			researchRequest = forcedRequest;
			researchRange = nullptr;
		}
		else if (importantRequest.producer)
		{
			researchRequest = importantRequest;
			researchRange = &rules->importantResearchPriority;
		}
		if (researchRequest.producer && pendingResearch < researchSlots)
		{
			const auto* upgrade = researchRequest.upgrade;
			if (researchRange)
				researchRequest.priority = rollRetailUpgradePriority(*researchRange, TRUE);
			if (trace)
				std::fprintf(stderr, "AI_UPGRADE_ADMIT\t%u\t%d\t%s\t%s\t%d\t%g\n", frame, playerIndex,
					researchRequest.producer->getTemplate()->getName().str(), upgrade->getUpgradeName().str(),
					static_cast<Int>(upgrade->getSkirmishAIHeuristic()), researchRequest.priority);
			m_retailUpgradePlans.emplace(std::make_pair(researchRequest.producer->getID(), upgrade->getUpgradeName()),
				RetailUpgradePlan{researchRequest.priority, TRUE});
			upgrades.push_back(researchRequest);
		}
		std::stable_sort(upgrades.begin(), upgrades.end(), [](const UpgradeOrder& a, const UpgradeOrder& b) {
			return a.priority > b.priority;
		});
	}
	const auto buyUpgradesAbove = [&](Real priority) {
		for (const UpgradeOrder& order : upgrades)
		{
			if (order.priority <= priority)
				break;
			const Bool research = order.producer->isKindOf(KINDOF_STRUCTURE);
			auto* production = order.producer->getProductionUpdateInterface();
			if ((research && researchSlots <= 0) || production->getProductionCount() != 0 || money->countMoney() < order.cost ||
				!production->queueUpgrade(order.upgrade))
				continue;
			if (research)
				--researchSlots;
			if (trace)
				std::fprintf(stderr, "AI_UPGRADE\t%u\t%d\t%s\t%s\t%s\t%g\n", frame, playerIndex,
					research ? "research" : "unit", order.producer->getTemplate()->getName().str(),
					order.upgrade->getUpgradeName().str(), order.priority);
		}
	};
	if (trace && !producers.empty())
		std::fprintf(stderr, "AI_UNIT_PRIORITY\t%u\t%d\t%d\t%g\t%g\t%g\t%g\t%g\n", frame, playerIndex, phase,
			commandPointUsage, rules->mustUseCommandPoints[phase], rules->lowUnitPriority[phase], rules->defaultPriority,
			owned.size() > 1 ? std::max(baseUnitPriority, adjustUnitPriority(baseUnitPriority)) : baseUnitPriority);
	Bool deferBuildingForUnit = FALSE;
	UnsignedInt spendingReserve = 0;
	UnsignedInt openingUnitReserve = 0;
	if (needsArmy && farms >= 2 && farmLimit > farms &&
		!retailTuning.disableUnitBuilding && m_player->getCanBuildUnits())
	{
		for (Object* producer : producers)
		{
			const CommandSet* set = retailCommands(*producer);
			const auto* production = producer->getProductionUpdateInterface();
			if (!set || production->getProductionCount() != 0)
				continue;
			for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
			{
				const CommandButton* button = set->getCommandButton(slot);
				const ThingTemplate* unit = button ? button->getThingTemplate() : nullptr;
				if (!unit || button->getCommandType() != GUI_COMMAND_UNIT_BUILD || armyWeight(*unit, FALSE) <= 0.0f ||
					button->getRequiredRank() > producer->getExperienceTracker()->getRank() ||
					!HeroRoster::buttonUpgradesMet(button, m_player, producer) || !m_player->hasEnoughCommandPoints(unit))
					continue;
				const CanMakeType result = TheBuildAssistant->canMakeUnit(producer, unit);
				HeroRules::Price price;
				const Int cost = production->getUnitPriceOverride(unit, price) ? price.cost : unit->calcCostToBuild(m_player);
				if (cost > 0 && (result == CANMAKE_OK || result == CANMAKE_NO_MONEY) &&
					(openingUnitReserve == 0 || static_cast<UnsignedInt>(cost) < openingUnitReserve))
					openingUnitReserve = static_cast<UnsignedInt>(cost);
			}
		}
	}

	{
		PROFILER_SECTION_NAME("SkirmishAI::baseBuilding");
	if (!retailTuning.disableBaseBuilding && m_player->getCanBuildBase())
	{
		const Bool replaceFortress = !fortressPresent && std::any_of(m_retailBuiltStructures.begin(),
			m_retailBuiltStructures.end(), [](const AsciiString& name) {
				const ThingTemplate* type = TheThingFactory->findTemplate(name, FALSE);
				return type && isRetailFortressKeep(*type);
			});
		Int maximumCommandPoints = 0;
		const Int commandPoints = m_player->getCommandPointsTotal(&maximumCommandPoints);
		const Real sinceFarm = INT_TO_REAL(frame - m_retailLastFarmFrame) / static_cast<Real>(LOGICFRAMES_PER_SECOND);
		const Bool belowFarmFloor = farms < rules->minimumFarms;
		const Bool farmDue = RetailSkirmishBuildRules::isFarmDue(phase, farms, rules->minimumFarms,
			RetailSkirmishBuildRules::farmPhaseCap(phase, rules->minimumFarms, farmLimit), sinceFarm);
		const Bool seekFarm = !retailTuning.disableEconomyBuilding && farmDue &&
			farms < farmLimit && commandPoints < maximumCommandPoints;
		const RetailDifficulty defaultDifficulty;
		const Int* farmChance = policy.difficulty ? policy.difficulty->farmChance : defaultDifficulty.farmChance;
		const Bool planFarm = seekFarm && (farmChance[0] >= farmChance[1] ||
			(farmChance[0] > 0 && GameLogicRandomValue(0, farmChance[1] - 1) < farmChance[0]));
		const Real initialFarmPriority = belowFarmFloor ? 2000.0f : 100.0f;
		if (!seekFarm)
			m_retailFarmPriority = 0.0f;
		else if (planFarm && m_retailFarmPriority == 0.0f)
			m_retailFarmPriority = initialFarmPriority;
		if (seekFarm && m_retailFarmPriority > 0.0f && phase > 0)
		{
			const Real rate = rules->farmPriorityPerSecond / std::max(1, farms);
			const Real usage = static_cast<Real>(m_player->getCommandPointsUsed()) / std::max(1, commandPoints);
			m_retailFarmPriority = std::min(2000.0f, m_retailFarmPriority + 2.0f * rate * (1.0f + 10.0f * usage));
		}
		const ThingTemplate* scavenged = nullptr;
		Int scavengedIndex = -1;
		const Int scavengedCount = static_cast<Int>(rules->scavengedBuildings.size());
		if (!retailTuning.disableEconomyBuilding && scavengedCount > 0 &&
			money->countMoney() + m_retailSavings > 599 && !builders.empty())
		{
			if (m_retailScavengedBuilding < 0 || m_retailScavengedBuilding >= scavengedCount)
				m_retailScavengedBuilding = scavengedCount == 1 ? 0 : GameLogicRandomValue(0, scavengedCount - 1);
			for (Int step = 0; step < scavengedCount; ++step)
			{
				const Int index = (m_retailScavengedBuilding + step) % scavengedCount;
				const ThingTemplate* option = TheThingFactory->findTemplate(rules->scavengedBuildings[index], FALSE);
				if (option && !option->isKindOf(KINDOF_SUPPLY_GATHERING_CENTER))
				{
					scavenged = option;
					scavengedIndex = index;
					break;
				}
			}
		}
		struct BuildOffer
		{
			Object* builder;
			FoundationAIUpdate* plot;
			const CommandButton* button;
			Bool usesSavings;
		};
		struct BuildRequest
		{
			const ThingTemplate* type;
			Real priority;
			const CastleTemplates::Member* layout;
			std::vector<BuildOffer> offers;
		};
		std::vector<BuildRequest> requests;
		const Waypoint* start = retailPlayerStart(*m_player);
		const CastleTemplates::Camp* base = nullptr;
		Coord3D baseOrigin{};
		Real baseRotation = 0.0f;
		if (keep || start)
		{
			if (m_retailBaseLayout == -1)
				m_retailBaseLayout = selectRetailBaseLayout(*m_player);
			if (m_retailBaseLayout >= 0 && static_cast<size_t>(m_retailBaseLayout) < retailTuning.baseLayouts.size())
			{
				const RetailBaseLayout& layout = retailTuning.baseLayouts[m_retailBaseLayout];
				base = CastleTemplates::find(layout.camp, false);
				baseOrigin = start ? *start->getLocation() : *keep->getPosition();
				if (base && layout.rotate)
				{
					Region3D extent;
					TheTerrainLogic->getExtent(&extent);
					const Real x = (extent.lo.x + extent.hi.x) * 0.5f - baseOrigin.x;
					const Real y = (extent.lo.y + extent.hi.y) * 0.5f - baseOrigin.y;
					if (x != 0.0f || y != 0.0f)
						baseRotation = normalizeAngle(WWMath::Atan2Origin(y, x) - PI * 0.5f);
				}
			}
		}
		const Bool useOpeningPriorities = base && keep && phase == 0;
		const auto collectOffers = [&](Object& builder, FoundationAIUpdate* plot) {
			const CommandSet* set = retailCommands(builder);
			if (!set)
				return;
			for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
			{
				const CommandButton* button = set->getCommandButton(slot);
				if (!button || button->getCommandType() != (plot ? GUI_COMMAND_FOUNDATION_CONSTRUCT : GUI_COMMAND_DOZER_CONSTRUCT))
					continue;
				const ThingTemplate* type = button->getThingTemplate();
				if (!type || button->getRequiredRank() > builder.getExperienceTracker()->getRank() ||
					!HeroRoster::buttonUpgradesMet(button, m_player, &builder))
					continue;
				const Bool economy = isFarm(*type);
				Bool usesSavings = FALSE;
				Real score = 0.0f;
				const CastleTemplates::Member* layout = nullptr;
				if (economy)
				{
					const auto cost = static_cast<UnsignedInt>(std::max(0, type->calcCostToBuild(m_player)));
					const UnsignedInt cash = money->countMoney();
					if (seekFarm && (belowFarmFloor || (cash >= cost && cash - cost >= openingUnitReserve)))
						score = m_retailFarmPriority;
				}
				else
				{
					const ThingTemplate* replacement = automaticReplacement(*type);
					const Int existing = RetailSkirmishBuildRules::effectiveStructureCount(
						countType(type), replacement ? countType(replacement) : 0);
					if (existing == 0 && replaceFortress && isRetailFortress(*type))
					{
						usesSavings = TRUE;
						score = rules->fortressRebuildPriority;
					}
					else if (existing == 0 && scavenged && type->isEquivalentTo(scavenged))
					{
						usesSavings = TRUE;
						score = rules->defaultPriority;
					}
					else
					{
						Int openingCount = 0;
						Int totalLayoutCount = 0;
						if (base)
						{
							std::vector<decltype(layout)> openingMembers;
							std::vector<int> openingPriorities;
							for (const auto& member : base->members)
							{
								const Bool matchesTemplate = member.templateName == type->getName().str() ||
									(replacement && member.templateName == replacement->getName().str());
								if (!matchesTemplate)
									continue;
								++totalLayoutCount;
								if (useOpeningPriorities && member.phase == 1)
								{
									++openingCount;
									openingMembers.push_back(&member);
									openingPriorities.push_back(member.priority);
								}
							}
							const Int chosenIndex = RetailSkirmishBuildRules::selectOpeningLayoutIndex(
								openingPriorities.data(), static_cast<int>(openingPriorities.size()), existing);
							if (chosenIndex >= 0)
								layout = openingMembers[static_cast<size_t>(chosenIndex)];
						}
						const Bool armyProducer = producesArmy(*type) ||
							(replacement && producesArmy(*replacement));
						const Int targetCount = RetailSkirmishBuildRules::desiredStructureCount(
							phase, useOpeningPriorities != FALSE, openingCount, totalLayoutCount, armyProducer != FALSE);
						if (existing < targetCount)
						{
							score = layout ? static_cast<Real>(layout->priority)
								: RetailSkirmishBuildRules::buildingPriority(phase, existing, TRUE, needsArmy != FALSE, rules->defaultPriority);
						}
						else if (existing == 0 && plot &&
							RetailSkirmishBuildRules::shouldBuildFortressExpansion(phase, farms, static_cast<Int>(soldiers.size())) &&
							type->isKindOf(KINDOF_FS_BASE_DEFENSE))
						{
							score = RetailSkirmishBuildRules::buildingPriority(phase, existing, TRUE, needsArmy != FALSE, rules->defaultPriority);
						}
						if (score > 0.0f && existing == 0 && m_retailBuiltStructures.contains(type->getName()))
						{
							score *= rules->structureRebuildModifier;
							usesSavings = TRUE;
						}
					}
				}
				if (!(score > 0.0f))
					continue;
				const auto cost = static_cast<UnsignedInt>(std::max(0, type->calcCostToBuild(m_player)));
				const auto cash = money->countMoney();
				if (cost > cash && (!usesSavings || cost - cash > m_retailSavings))
				{
					if (score >= RetailSkirmishBuildRules::MIDGAME_BUILDING_PRIORITY && !needsArmy)
					{
						const Bool canBuildIfFunded = plot ? m_player->canBuild(type)
							: TheBuildAssistant->canMakeUnit(&builder, type) == CANMAKE_NO_MONEY;
						if (canBuildIfFunded)
							spendingReserve = RetailSkirmishBuildRules::combineSpendingReserve(spendingReserve, cost);
					}
					continue;
				}
				if (plot)
				{
					if (!m_player->canBuild(type))
						continue;
				}
				else
				{
					const CanMakeType canMake = TheBuildAssistant->canMakeUnit(&builder, type);
					if (canMake != CANMAKE_OK && !(usesSavings && canMake == CANMAKE_NO_MONEY))
						continue;
				}
				const BuildOffer offer{&builder, plot, button, usesSavings};
				const auto request = std::find_if(requests.begin(), requests.end(), [&](const BuildRequest& candidate) {
					return candidate.type == type && candidate.priority == score;
				});
				if (request == requests.end())
					requests.push_back({type, score, layout, {offer}});
				else
					request->offers.push_back(offer);
			}
		};
		for (Object* plot : plots)
			collectOffers(*plot, FoundationAIUpdate::find(*plot));
		for (Object* builder : builders)
			if (!builder->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY))
				collectOffers(*builder, nullptr);
		std::stable_sort(requests.begin(), requests.end(), [](const BuildRequest& a, const BuildRequest& b) {
			if (a.priority != b.priority)
				return a.priority > b.priority;
			return a.layout && !b.layout;
		});
		const auto farmSites = keep && seekFarm
			? findRetailFarmSites(*keep->getPosition()) : std::vector<const MapObject*>{};
		std::set<ObjectID> usedBuilders;
		const Int availableBuilders = static_cast<Int>(plots.size() + builders.size());
		RetailSkirmishBuildRules::dispatchTickBuilds(
			requests,
			availableBuilders,
			[&](BuildRequest& request) -> Int {
				if (!upgrades.empty())
					buyUpgradesAbove(std::max(prioritizedArmyOrder().priority, request.priority));
				if (prioritizedArmyOrder().priority > request.priority)
				{
					deferBuildingForUnit = TRUE;
					return -1;
				}
				const ThingTemplate* type = request.type;
				const Bool buildingFarm = isFarm(*type);
				if (buildingFarm && m_retailFarmPriority == 0.0f)
					return 0;
				const Bool useFarmSites = !farmSites.empty() && buildingFarm;
				Coord3D position = keep ? *keep->getPosition() : Coord3D{};
				if (useFarmSites)
				{
					for (const MapObject* site : farmSites)
					{
						if (isSpacedFromFarms(*site->getLocation(), ownedFarmPositions, RetailSkirmishBuildRules::FARM_MIN_SPACING))
						{
							position = *site->getLocation();
							break;
						}
					}
				}
				if (request.layout)
					position = retailLayoutSite(*request.layout, baseOrigin, baseRotation);
				if (keep)
				{
					const auto preference = [&](const BuildOffer& offer) {
						return std::make_tuple(!offer.plot, tacticalDistanceSquared(*offer.builder->getPosition(), position), offer.builder->getID());
					};
					std::stable_sort(request.offers.begin(), request.offers.end(), [&](const BuildOffer& a, const BuildOffer& b) {
						return preference(a) < preference(b);
					});
				}
				return 1;
			},
			[](BuildRequest& request) -> std::vector<BuildOffer>& {
				return request.offers;
			},
			[&](BuildRequest& request, const BuildOffer& offer) -> Bool {
				if (usedBuilders.contains(offer.builder->getID()))
					return FALSE;
				const ThingTemplate* type = request.type;
				const Bool buildingFarm = isFarm(*type);
				const auto cost = static_cast<UnsignedInt>(std::max(0, type->calcCostToBuild(m_player)));
				const UnsignedInt cash = money->countMoney();
				if (!RetailSkirmishBuildRules::canAffordBuildOffer(cash, m_retailSavings, cost, offer.usesSavings != FALSE))
				{
					if (request.priority >= RetailSkirmishBuildRules::MIDGAME_BUILDING_PRIORITY && !needsArmy)
					{
						const Bool canBuildIfFunded = offer.plot ? m_player->canBuild(type)
							: TheBuildAssistant->canMakeUnit(offer.builder, type) == CANMAKE_NO_MONEY;
						if (canBuildIfFunded)
							spendingReserve = RetailSkirmishBuildRules::combineSpendingReserve(spendingReserve, cost);
					}
					return FALSE;
				}
				if (buildingFarm && !belowFarmFloor && (cash < cost || cash - cost < openingUnitReserve))
					return FALSE;
				const Bool useFarmSites = !farmSites.empty() && buildingFarm;
				const auto construct = [&]() {
					if (offer.plot)
						return offer.plot->construct(type, m_player) != nullptr;
					const auto constructAtSite = [&](const CastleTemplates::Member& site) {
						const Coord3D sitePos = retailLayoutSite(site, baseOrigin, baseRotation);
						if (buildingFarm && !isSpacedFromFarms(sitePos, ownedFarmPositions, RetailSkirmishBuildRules::FARM_MIN_SPACING))
							return false;
						return constructRetailBuildingAt(*offer.builder, *type, sitePos,
							normalizeAngle(site.angle + baseRotation)) != nullptr;
					};
					if (request.layout && constructAtSite(*request.layout))
						return true;
					if (useFarmSites)
						for (const MapObject* site : farmSites)
							if (isSpacedFromFarms(*site->getLocation(), ownedFarmPositions, RetailSkirmishBuildRules::FARM_MIN_SPACING) &&
								constructRetailBuildingAt(*offer.builder, *type, *site->getLocation(), site->getAngle()))
								return true;
					if (base)
					{
						for (const auto& site : base->members)
						{
							if (&site == request.layout || site.templateName.empty() || site.templateName.size() >= AsciiString::MAX_LEN)
								continue;
							const ThingTemplate* authored = TheThingFactory->findTemplate(site.templateName.c_str(), FALSE);
							if (authored && type->isEquivalentTo(authored) && constructAtSite(site))
								return true;
						}
					}
					return placeRetailBuilding(*offer.builder, *type, keep ? *keep->getPosition() : *offer.builder->getPosition(),
						buildingFarm ? &ownedFarmPositions : nullptr) != FALSE;
				};
				const Bool constructed = offer.usesSavings ? spendWithSavings(type->calcCostToBuild(m_player), construct) : construct();
				if (!constructed)
					return FALSE;
				usedBuilders.insert(offer.builder->getID());
				if (buildingFarm)
				{
					++farms;
					m_retailLastFarmFrame = frame;
					m_retailFarmPriority = 0.0f;
				}
				else if (scavenged && type->isEquivalentTo(scavenged))
					m_retailScavengedBuilding = (scavengedIndex + 1) % scavengedCount;
				else
					m_retailBuiltStructures.insert(type->getName());
				if (trace)
				{
					std::fprintf(stderr, "AI_BUILD\t%u\t%d\t%s\t%s\t%d\t%d\t%d\n", frame, playerIndex,
						offer.button->getName().str(), type->getName().str(),
						HeroRoster::buttonUpgradesMet(offer.button, m_player, offer.builder), farms, farmLimit);
					std::fflush(stderr);
				}
				return TRUE;
			});
	}
	}

	if (!upgrades.empty())
		buyUpgradesAbove(prioritizedArmyOrder().priority);
	ArmyOrder deferredArmy = deferBuildingForUnit ? prioritizedArmyOrder() : ArmyOrder{};
	std::optional<std::vector<std::pair<const ThingTemplate*, HeroRules::Price>>> absentHeroes;
	const auto heroesNotAlive = [&]() -> const std::vector<std::pair<const ThingTemplate*, HeroRules::Price>>& {
		if (!absentHeroes)
		{
			absentHeroes.emplace();
			for (const AsciiString& name : rules->heroes)
			{
				const ThingTemplate* hero = TheThingFactory->findTemplate(name, FALSE);
				if (hero && !HeroRoster::isAlive(m_player, hero))
					absentHeroes->emplace_back(hero, HeroRoster::price(m_player, hero));
			}
		}
		return *absentHeroes;
	};
	if (!retailTuning.disableBaseBuilding && !retailTuning.disableEconomyBuilding && m_player->getCanBuildBase() &&
		!builders.empty() && money->countMoney() + m_retailSavings <= 599)
	{
		std::vector<Object*> mills;
		for (Object* object : owned)
			if (object->isKindOf(KINDOF_SUPPLY_GATHERING_CENTER) && !object->isKindOf(KINDOF_LINKED_TO_FLAG))
				mills.push_back(object);
		if (RetailSkirmishBuildRules::shouldReserveForLumberMill(needsArmy != FALSE, !rules->scavengedBuildings.empty(),
				static_cast<Int>(mills.size()), static_cast<Int>(farmBuildings.size())))
		{
			const Waypoint* start = retailPlayerStart(*m_player);
			if (const Coord3D* lumberHome = keep ? keep->getPosition() : (start ? start->getLocation() : nullptr))
			{
				if (!findRetailLumberGroves(lumberHome, farmBuildings, mills).empty())
					spendingReserve = RetailSkirmishBuildRules::combineSpendingReserve(
						spendingReserve, RetailSkirmishBuildRules::LUMBER_MILL_RESERVE);
			}
		}
	}
	{
		PROFILER_SECTION_NAME("SkirmishAI::producers");
	if (needsDozer)
	{
		for (Object* producer : producers)
		{
			ProductionUpdateInterface* production = producer->getProductionUpdateInterface();
			const CommandSet* set = retailCommands(*producer);
			if (!set || production->getProductionCount() != 0)
				continue;
			for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
			{
				const CommandButton* button = set->getCommandButton(slot);
				if (replacementDozer->isEquivalentTo(armyRecipe(*producer, button)) &&
					TheBuildAssistant->canMakeUnit(producer, replacementDozer) == CANMAKE_OK &&
					production->queueCreateUnit(replacementDozer, production->requestUniqueUnitID()))
				{
					m_retailUnitPriorities.erase(replacementDozer->getName());
					needsDozer = FALSE;
					break;
				}
			}
			if (!needsDozer)
				break;
		}
		if (needsDozer)
		{
			spendingReserve = RetailSkirmishBuildRules::combineSpendingReserve(spendingReserve,
				RetailSkirmishBuildRules::porterReserveCost(TRUE, replacementDozer->calcCostToBuild(m_player)));
		}
	}
	for (Object* producer : producers)
	{
		ProductionUpdateInterface* production = producer->getProductionUpdateInterface();
		const CommandSet* set = retailCommands(*producer);
		if (!set || production->getProductionCount() != 0)
			continue;
		const auto train = [&](const ThingTemplate* unit, const CommandButton* button) {
			if (!unit || TheBuildAssistant->canMakeUnit(producer, unit) != CANMAKE_OK ||
				!production->queueCreateUnit(unit, production->requestUniqueUnitID()))
				return FALSE;
			m_retailUnitPriorities.erase(unit->getName());
			if (trace)
			{
				std::fprintf(stderr, "AI_TRAIN\t%u\t%d\t%s\t%s\t%d\n", frame, playerIndex,
					button ? button->getName().str() : "hero-roster", unit->getName().str(),
					button ? HeroRoster::buttonUpgradesMet(button, m_player, producer) : TRUE);
				std::fflush(stderr);
			}
			return TRUE;
		};
		if (needsDozer)
		{
			for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
			{
				const CommandButton* button = set->getCommandButton(slot);
				if (replacementDozer->isEquivalentTo(armyRecipe(*producer, button)) && train(replacementDozer, button))
				{
					needsDozer = FALSE;
					break;
				}
			}
			if (production->getProductionCount() != 0)
				continue;
		}
		if (deferredArmy.producer)
		{
			if (deferredArmy.producer == producer)
			{
				train(resolveArmyTemplate(deferredArmy.button->getThingTemplate()), deferredArmy.button);
				deferredArmy = {};
			}
			continue;
		}
		if (retailTuning.disableUnitBuilding || !m_player->getCanBuildUnits() || production->getProductionCount() != 0)
			continue;
		if (RetailSkirmishBuildRules::shouldRecruitHero(phase, needsArmy != FALSE))
		{
			PROFILER_SECTION_NAME("SkirmishAI::producerHeroes");
			for (const auto& [hero, rosterPrice] : heroesNotAlive())
			{
				HeroRules::Price price;
				if (!production->getUnitPriceOverride(hero, price, &rosterPrice))
					price = rosterPrice;
				const UnsignedInt heroCost = static_cast<UnsignedInt>(std::max(0, price.cost));
				if (!RetailSkirmishBuildRules::canSpendAfterReserve(money->countMoney() + m_retailSavings, heroCost, spendingReserve, FALSE))
					continue;
				if (spendWithSavings(price.cost, [&] { return train(hero, nullptr); }))
					break;
			}
		}
		if (production->getProductionCount() != 0)
			continue;
		PROFILER_SECTION_NAME("SkirmishAI::producerChooseUnit");
		if (const CommandButton* selected = chooseArmyUnit(*producer, *set, FALSE))
		{
			const ThingTemplate* unit = resolveArmyTemplate(selected->getThingTemplate());
			const UnsignedInt unitCost = static_cast<UnsignedInt>(std::max(0, unit->calcCostToBuild(m_player)));
			if (RetailSkirmishBuildRules::canSpendAfterReserve(money->countMoney(), unitCost, spendingReserve, needsArmy != FALSE))
				train(unit, selected);
		}
	}
	}

	{
		PROFILER_SECTION_NAME("SkirmishAI::buyUpgrades");
		buyUpgradesAbove(-std::numeric_limits<Real>::infinity());
	}
	if (retailTuning.disableTacticalAI)
		return;
	{
		PROFILER_SECTION_NAME("SkirmishAI::walls");
	if (keep && !retailTuning.disableWallBuilding && phase == 2 && m_player->getCanBuildBase() &&
		rules->wallNode.isNotEmpty() && money->countMoney() + m_retailSavings >= 2500)
	{
		const ThingTemplate* type = TheThingFactory->findTemplate(rules->wallNode, FALSE);
		const auto builder = std::find_if(builders.begin(), builders.end(), [](Object* object) {
			return !object->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY) &&
				object->getAI()->isIdle() && !object->getAI()->getDozerAIInterface()->isAnyTaskPending();
		});
		if (type && type->isKindOf(KINDOF_WALL_HUB) && builder != builders.end())
		{
			auto& plan = m_retailWallPlan;
			const auto stillOwned = [&](ObjectID id) {
				const Object* object = TheGameLogic->findObjectByID(id);
				return object && !object->isEffectivelyDead() && object->getControllingPlayer() == m_player;
			};
			if (plan.defendedStructure != INVALID_ID && !stillOwned(plan.defendedStructure))
				plan = {};
			const Bool newPlan = plan.defendedStructure == INVALID_ID;
			const Coord3D center = newPlan ? *keep->getPosition() : plan.center;
			const Coord2D forward = newPlan ? retailWallFacing(*m_player, center) : plan.forward;
			ObjectID defended = plan.defendedStructure;
			if (newPlan)
			{
				const auto target = std::find_if(m_retailTargets.begin(), m_retailTargets.end(), [&](const auto& target) {
					return !target.retiring && stillOwned(target.defendedStructure);
				});
				defended = target == m_retailTargets.end() ? keep->getID() : target->defendedStructure;
			}
			Bool attempted = FALSE;
			Object* hub = nullptr;
			for (size_t i = 0; i < plan.nodes.size(); ++i)
			{
				if (stillOwned(plan.nodes[i]))
					continue;
				attempted = TRUE;
				if ((forward.x != 0.0f || forward.y != 0.0f) &&
					spendWithSavings(type->calcCostToBuild(m_player), [&] {
						hub = placeRetailWallNode(**builder, *type, center, forward, i);
						return hub != nullptr;
					}))
				{
					plan.defendedStructure = defended;
					plan.center = center;
					plan.forward = forward;
					plan.nodes[i] = hub->getID();
					break;
				}
			}
			if (trace && attempted)
				std::fprintf(stderr, "AI_WALL_NODE\t%u\t%d\t%d\t%d\t%s\n", frame, playerIndex,
					defended, hub ? hub->getID() : INVALID_ID, hub ? "assigned" : "unavailable");
		}
	}
	}
	const UnsignedInt routeRevision = TheAI->pathfinder()->getRetailRouteRevision();
	const auto liveObjective = [&](const Object* target, UnsignedInt owner) {
		if (!target || target->isEffectivelyDead() || target->isDestroyed() || target->getTeam()->getID() != owner)
			return false;
		if (const AttachUpdate* pickup = retailRingAttachment(*target))
			return pickup->getParentID() == INVALID_ID;
		return m_player->getRelationship(target->getTeam()) == ENEMIES;
	};
	using ObjectiveKey = std::pair<ObjectID, UnsignedInt>;
	std::map<ObjectiveKey, std::set<UnsignedInt>> activeTeams;
	std::set<ObjectID> collectingRing;
	for (auto it = m_retailObjectives.begin(); it != m_retailObjectives.end();)
	{
		const auto [unitID, targetID, owner] = it->first;
		const Object* unit = TheGameLogic->findObjectByID(unitID);
		const Object* target = TheGameLogic->findObjectByID(targetID);
		if (!unit || unit->isEffectivelyDead() || unit->getControllingPlayer() != m_player ||
			(targetID != INVALID_ID && !liveObjective(target, owner)))
		{
			it = m_retailObjectives.erase(it);
			continue;
		}
		auto& order = it->second;
		const auto* horde = static_cast<const HordeAIUpdate*>(unit->findUpdateModule(NAMEKEY("HordeAIUpdate")));
		const AIUpdateInterface* ai = unit->getAI();
		const Bool ring = target && retailRingAttachment(*target);
		const Bool active = horde ? (ring ? horde->isOnPlannerAdvance(order.issuedFrame)
			: horde->isExecutingPlannerOrder(targetID, order.issuedFrame))
			: ai && ai->isExecutingRetailPlannerOrder(ring ? INVALID_ID : targetID, order.issuedFrame);
		if (order.issuedFrame && !order.blockedRevision)
		{
			if (horde)
				order.blockedRevision = horde->blockedPlannerRevision(order.issuedFrame);
			else if (ai)
				order.blockedRevision = ai->blockedRetailPlannerRevision(order.issuedFrame);
		}
		if (order.blockedRevision ? order.blockedRevision != routeRevision : ring && !active)
			it = m_retailObjectives.erase(it);
		else
		{
			if (active)
			{
				activeTeams[{targetID, owner}].insert(order.tacticFrame ? order.tacticFrame : order.issuedFrame);
				if (ring)
					collectingRing.insert(unitID);
			}
			++it;
		}
	}
	const auto teamCount = [&](const RetailTacticalTarget& target) {
		const auto teams = activeTeams.find({target.object, target.owner});
		return teams == activeTeams.end() ? 0 : static_cast<Int>(teams->second.size());
	};
	m_retailTargets.resize(rules->tacticalTargets.size());
	{
		PROFILER_SECTION_NAME("SkirmishAI::targets");
	for (size_t i = 0; i < m_retailTargets.size(); ++i)
	{
		auto& target = m_retailTargets[i];
		if (target.selectedFrame == 0)
			continue;
		const Object* object = TheGameLogic->findObjectByID(target.object);
		const Object* defended = TheGameLogic->findObjectByID(target.defendedStructure);
		const Bool lostStructure = target.defendedStructure != INVALID_ID &&
			(!defended || defended->isEffectivelyDead() || defended->getControllingPlayer() != m_player);
		const Player* scoutOpponent = target.object == INVALID_ID && target.owner < static_cast<UnsignedInt>(ThePlayerList->getPlayerCount())
			? ThePlayerList->getNthPlayer(target.owner) : nullptr;
		const Bool lostOpponent = target.object == INVALID_ID && (!scoutOpponent || !scoutOpponent->isPlayerActive() ||
			m_player->getRelationship(scoutOpponent->getDefaultTeam()) != ENEMIES);
		Bool opponentHasVisibleStructure = FALSE;
		if (target.object == INVALID_ID && !lostOpponent)
		{
			for (const Object* candidateObj = TheGameLogic->getFirstObject(); candidateObj; candidateObj = candidateObj->getNextObject())
			{
				if (candidateObj->getControllingPlayer() == scoutOpponent && candidateObj->isKindOf(KINDOF_STRUCTURE) &&
					candidateObj->isKindOf(KINDOF_IMMOBILE) && !candidateObj->isEffectivelyDead() &&
					!candidateObj->isKindOf(KINDOF_INERT) && !candidateObj->isKindOf(KINDOF_UNATTACKABLE) &&
					!candidateObj->isKindOf(KINDOF_BASE_FOUNDATION) && isRetailTacticVisible(*candidateObj, playerIndex))
				{
					opponentHasVisibleStructure = TRUE;
					break;
				}
			}
		}
		const Bool dropStartTarget = RetailSkirmishAttackRules::shouldDropEnemyStartTarget(
			target.object == INVALID_ID,
			lostOpponent != FALSE,
			teamCount(target) == 0,
			opponentHasVisibleStructure != FALSE);
		const Bool missing = lostStructure || dropStartTarget || (target.object != INVALID_ID && !liveObjective(object, target.owner));
		Bool expired = FALSE;
		if (!missing &&
			INT_TO_REAL(frame - target.selectedFrame) >= rules->targetLifetimeSeconds * static_cast<Real>(LOGICFRAMES_PER_SECOND))
		{
			if (GameLogicRandomValueReal(0.0f, 1.0f) < rules->targetRetentionChance)
				target.selectedFrame = frame;
			else
			{
				expired = TRUE;
				if (trace)
					std::fprintf(stderr, "AI_TARGET_EXPIRE\t%u\t%d\t%zu\t%d\n", frame, playerIndex, i, target.object);
			}
		}
		if (RetailSkirmishAttackRules::shouldClearTargetSlot(missing != FALSE, expired != FALSE))
			target = {};
		else
		{
			for (auto& request : target.requests)
			{
				if (target.retiring)
					request = {};
				else
					std::erase_if(request.members, [this](ObjectID id) {
						const Object* unit = TheGameLogic->findObjectByID(id);
						return !unit || unit->isEffectivelyDead() || unit->getTeam() != m_player->getDefaultTeam();
					});
			}
			if (trace && rules->tacticalTargets[i] == RETAIL_TARGET_OPPORTUNITY && teamCount(target) > 0)
				std::fprintf(stderr, "AI_OPPORTUNITY_HELD\t%u\t%d\t%d\t%d\n", frame, playerIndex, target.object, teamCount(target));
		}
	}
	}
	const auto slotLimit = [&](size_t i) {
		return i < rules->maxTeamsPerTarget.size() ? rules->maxTeamsPerTarget[i] : 1;
	};
	const auto hasKind = [&](RetailTacticalKind kind) {
		return std::find(rules->tacticalTargets.begin(), rules->tacticalTargets.end(), kind) != rules->tacticalTargets.end();
	};
	Object* ringOpportunity = nullptr;
	const AttachUpdate* ringPickup = nullptr;
	const Bool hasOpportunity = hasKind(RETAIL_TARGET_OPPORTUNITY);
	const auto targetless = std::find(rules->tacticalTargets.begin(), rules->tacticalTargets.end(), RETAIL_TARGET_TARGETLESS);
	const Int targetlessLimit = targetless != rules->tacticalTargets.end()
		? slotLimit(targetless - rules->tacticalTargets.begin()) : 0;
	const Bool canRunTargetless = targetlessLimit > 0;
	const Bool canSeekRing = phase == 2 && hasOpportunity &&
		std::none_of(owned.begin(), owned.end(), [&](const Object* object) {
			const auto* citadel = dynamic_cast<const CitadelSlaughterHordeContain*>(object->getContain());
			return citadel && citadel->hasPlayerRingUpgrade(*m_player);
		});
	{
		PROFILER_SECTION_NAME("SkirmishAI::ringSeek");
	if (canSeekRing || canRunTargetless)
	{
		for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
		{
			if (object->isEffectivelyDead() || object->isDestroyed())
				continue;
			const AttachUpdate* pickup = retailRingAttachment(*object);
			Object* carrier = pickup ? TheGameLogic->findObjectByID(pickup->getParentID()) : nullptr;
			if (carrier && carrier->getControllingPlayer() == m_player)
			{
				if (!canRunTargetless)
					continue;
				Object* courier = HordeContain::getAnchor(carrier);
				if (!courier)
					courier = carrier;
				if (AIUpdateInterface* ai = courier->getAI(); ai && ai->getEnterTarget() == nullptr &&
					HeldAttackRules::availableToPlanner(*courier, frame))
				{
					if (Object* citadel = findRetailRingCitadel(*courier, owned))
					{
						if (ai->issueRetailRingReturn(citadel) && trace)
							std::fprintf(stderr, "AI_RING_RETURN\t%u\t%d\t%d\t%d\n", frame, playerIndex, courier->getID(), citadel->getID());
					}
				}
				continue;
			}
			if (canSeekRing && !ringOpportunity && (pickup || object->isKindOf(KINDOF_NEUTRALGOLLUM)))
			{
				ringOpportunity = carrier ? carrier : object;
				if (Object* horde = HordeContain::getAnchor(carrier))
					ringOpportunity = horde;
				ringPickup = carrier ? nullptr : pickup;
			}
		}
	}
	}
	const auto buildForward = [&] {
		if (!keep || offensiveBuildings.empty() || builders.empty() || retailTuning.disableBaseBuilding ||
			!m_player->getCanBuildBase() || money->countMoney() + m_retailSavings < 1000)
			return;
		const auto defense = std::find_if(m_retailTargets.begin(), m_retailTargets.end(), [&](const auto& target) {
			return target.defendedStructure != INVALID_ID && teamCount(target) > 0;
		});
		if (defense == m_retailTargets.end())
			return;
		const Object* threat = TheGameLogic->findObjectByID(defense->object);
		if (!threat)
			return;
		const Coord3D center = *threat->getPosition();
		const Coord3D home = *keep->getPosition();
		const Coord3D towardHome = home - center;
		const Real distance = sqr(towardHome.x) + sqr(towardHome.y) + sqr(towardHome.z);
		if (distance > sqr(1500.0f))
			return;
		Int nearby = 0;
		for (const Object* object : owned)
		{
			if (!isOffensiveBuilding(*object->getTemplate()))
				continue;
			if (object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				return;
			if (tacticalDistanceSquared(*object->getPosition(), center) <= sqr(600.0f) && ++nearby >= 2)
				return;
		}
		const Real scale = distance > 0.0f ? 200.0f / WWMath::SqrtfOrigin(distance) : 0.0f;
		const Coord3D position{center.x + towardHome.x * scale, center.y + towardHome.y * scale, 0.0f};
		for (const ThingTemplate* type : offensiveBuildings)
		{
			Object* selected = nullptr;
			for (Object* builder : builders)
			{
				if (builder->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY) ||
					!builder->getAI()->isIdle() || builder->getAI()->getDozerAIInterface()->isAnyTaskPending())
					continue;
				const CommandSet* set = retailCommands(*builder);
				if (!set)
					continue;
				const auto rank = [&](const Object& object) {
					return std::make_pair(tacticalDistanceSquared(*object.getPosition(), center), object.getID());
				};
				if (selected && rank(*selected) <= rank(*builder))
					continue;
				for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
				{
					const CommandButton* button = set->getCommandButton(slot);
					if (button && button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT && button->getThingTemplate() == type &&
						button->getRequiredRank() <= builder->getExperienceTracker()->getRank() &&
						HeroRoster::buttonUpgradesMet(button, m_player, builder))
					{
						selected = builder;
						break;
					}
				}
			}
			if (!selected || GameLogicRandomValueReal(0.0f, 1.0f) >= 0.75f)
				continue;
			const CanMakeType canMake = TheBuildAssistant->canMakeUnit(selected, type);
			if ((canMake == CANMAKE_OK || canMake == CANMAKE_NO_MONEY) &&
				spendWithSavings(type->calcCostToBuild(m_player), [&] {
					return constructRetailBuildingAt(*selected, *type, position) != nullptr;
				}) && trace)
				std::fprintf(stderr, "AI_FORWARD_BUILD\t%u\t%d\t%s\t%d\t%d\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\n",
					frame, playerIndex, type->getName().str(), defense->defendedStructure, selected->getID(),
					home.x, home.y, home.z, center.x, center.y, center.z, position.x, position.y);
			return;
		}
	};
	const auto updateLumberMill = [&](Bool canStart) -> Bool {
		auto& plan = m_retailLumberMill;
		const Coord3D* home = keep ? keep->getPosition() : nullptr;
		const auto recallBuilder = [&](Object* builder) {
			if (!builder || builder->isEffectivelyDead() || builder->getControllingPlayer() != m_player || !builder->getAI())
				return;
			if (home)
			{
				const Coord3D origin = *builder->getPosition();
				const Real distance = tacticalDistance(origin, *home);
				if (distance > 0.0f)
				{
					Coord3D step = *home - origin;
					step.scale(std::min(500.0f, distance) / distance);
					const Coord3D destination = origin + step;
					builder->getAI()->aiMoveToPosition(&destination, CMD_FROM_AI);
					return;
				}
			}
			builder->getAI()->aiIdle(CMD_FROM_AI);
		};
		if (plan.site != INVALID_ID)
		{
			Object* builder = TheGameLogic->findObjectByID(plan.builder);
			const Object* site = TheGameLogic->findObjectByID(plan.site);
			DozerAIInterface* dozer = builder && !builder->isEffectivelyDead() && builder->getControllingPlayer() == m_player &&
				builder->getAI() ? builder->getAI()->getDozerAIInterface() : nullptr;
			if (site && !site->isEffectivelyDead() && site->getControllingPlayer() == m_player)
			{
				const Bool timedOut = plan.timeoutFrame != 0 && frame > plan.timeoutFrame && site->getConstructionPercent() <= 0.0f;
				if (!timedOut && site->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && dozer &&
					dozer->getTaskTarget(DOZER_TASK_BUILD) == plan.site)
					return TRUE;
				if (timedOut && dozer)
					dozer->cancelTask(DOZER_TASK_BUILD, FALSE);
				if (timedOut || (!site->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && dozer && !dozer->isAnyTaskPending()))
					recallBuilder(builder);
			}
			plan = {};
			plan.nextFrame = frame + 5 * LOGICFRAMES_PER_SECOND;
		}
		const size_t count = rules->scavengedBuildings.size();
		if (!canStart || frame < plan.nextFrame || count == 0 || builders.empty() ||
			retailTuning.disableBaseBuilding || retailTuning.disableEconomyBuilding || !m_player->getCanBuildBase() ||
			money->countMoney() + m_retailSavings <= 599)
			return FALSE;
		plan.nextFrame = frame + 2 * LOGICFRAMES_PER_SECOND;
		std::vector<Object*> mills;
		for (Object* object : owned)
			if (object->isKindOf(KINDOF_SUPPLY_GATHERING_CENTER) && !object->isKindOf(KINDOF_LINKED_TO_FLAG))
				mills.push_back(object);
		if (mills.size() > 4 || farmBuildings.size() <= mills.size() + 1)
			return FALSE;
		const auto groves = findRetailLumberGroves(home, farmBuildings, mills);
		if (groves.empty())
			return FALSE;
		if (m_retailScavengedBuilding < 0 || static_cast<size_t>(m_retailScavengedBuilding) >= count)
			m_retailScavengedBuilding = GameLogicRandomValue(0, static_cast<Int>(count) - 1);
		for (size_t i = 0; i < count; ++i)
		{
			const Int index = (m_retailScavengedBuilding + i) % count;
			const ThingTemplate* planned = TheThingFactory->findTemplate(rules->scavengedBuildings[index], FALSE);
			if (!planned || !planned->isKindOf(KINDOF_SUPPLY_GATHERING_CENTER))
				continue;
			for (const auto& grove : groves)
			{
				Object* porter = nullptr;
				const ThingTemplate* mill = nullptr;
				const auto rank = [&](const Object* builder) {
					return std::make_pair(tacticalDistanceSquared(*builder->getPosition(), grove.tree), builder->getID());
				};
				for (Object* builder : builders)
				{
					if (builder->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY) ||
						builder->getTeam() != m_player->getDefaultTeam() || !builder->getAI()->isIdle() ||
						builder->getAI()->getDozerAIInterface()->isAnyTaskPending() || (porter && rank(builder) >= rank(porter)))
						continue;
					const ThingTemplate* offer = retailLumberMillOffer(*builder, *planned);
					if (!offer)
						continue;
					const CanMakeType canMake = TheBuildAssistant->canMakeUnit(builder, offer);
					if (canMake == CANMAKE_OK || canMake == CANMAKE_NO_MONEY)
					{
						porter = builder;
						mill = offer;
					}
				}
				Object* site = nullptr;
				if (porter && spendWithSavings(mill->calcCostToBuild(m_player), [&] {
					site = placeRetailLumberMill(*porter, *mill, grove, home);
					return site != nullptr;
				}))
				{
					plan.builder = porter->getID();
					plan.site = site->getID();
					plan.timeoutFrame = frame + 30 * LOGICFRAMES_PER_SECOND;
					m_retailScavengedBuilding = (index + 1) % count;
					if (trace)
						std::fprintf(stderr, "AI_LUMBER_MILL\t%u\t%d\t%d\t%d\t%a\t%a\n",
							frame, playerIndex, plan.builder, plan.site, site->getPosition()->x, site->getPosition()->y);
					return TRUE;
				}
			}
		}
		return FALSE;
	};
	if (canRunTargetless)
	{
		Bool millActive = updateLumberMill(FALSE);
		const Bool raidActive = updateRetailFarmRaid(soldiers, keep, phase, frame, FALSE, trace);
		const Bool flagActive = updateRetailFlagCapture(owned, frame, targetlessLimit > static_cast<Int>(raidActive) + static_cast<Int>(millActive), trace);
		if (!raidActive && !millActive)
			buildForward();
		if (!millActive && targetlessLimit > static_cast<Int>(flagActive) + static_cast<Int>(raidActive))
			millActive = updateLumberMill(TRUE);
		const Int held = static_cast<Int>(raidActive) + static_cast<Int>(flagActive) + static_cast<Int>(millActive);
		if (held < targetlessLimit)
		{
			const Bool startedRaid = !raidActive && updateRetailFarmRaid(soldiers, keep, phase, frame, TRUE, trace);
			if (!startedRaid && difficulty == DIFFICULTY_EASY && keep)
				openRetailRoamingDefense(*keep, roamBuildings);
		}
	}
	{
		PROFILER_SECTION_NAME("SkirmishAI::expansion");
	if (hasKind(RETAIL_TARGET_EXPANSION) && !retailTuning.disableBaseBuilding && m_player->getCanBuildBase())
	{
		auto& expansion = m_retailExpansion;
		if (expansion.state > 0)
		{
			Object* site = TheGameLogic->findObjectByID(expansion.site);
			Object* builder = TheGameLogic->findObjectByID(expansion.builder);
			DozerAIInterface* dozer = builder && !builder->isEffectivelyDead() && builder->getControllingPlayer() == m_player &&
				builder->getAI() ? builder->getAI()->getDozerAIInterface() : nullptr;
			if (!site || site->isEffectivelyDead() || site->getControllingPlayer() != m_player)
				expansion = {};
			else if (!site->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				expansion = {};
			else if (!dozer || dozer->getTaskTarget(DOZER_TASK_BUILD) != expansion.site)
				expansion = {};
			else if (expansion.state == 1)
			{
				for (Object* unit : soldiers)
				{
					if (!unit->isAbleToAttack() || !isRetailTacticRecruit(*unit))
						continue;
					if (auto* horde = static_cast<HordeAIUpdate*>(unit->findUpdateModule(NAMEKEY("HordeAIUpdate"))))
						horde->issuePlannerOrder(nullptr, expansion.point);
					else
						unit->getAI()->issueRetailPlannerAdvance(expansion.point);
				}
				expansion.state = 2;
			}
		}
		else if (keep && phase > 0 && money->countMoney() >= 3000 && !builders.empty() &&
			GameLogicRandomValueReal(0.0f, 1.0f) <= 0.5f)
		{
			const Coord3D home = *keep->getPosition();
			const Int selfStart = m_player->getMpStartIndex();
			Bool found = FALSE;
			Real bestDistance = 0.0f;
			Coord3D bestPoint{};
			for (Int i = 0; i < 20; ++i)
			{
				if (i == selfStart)
					continue;
				AsciiString name;
				name.format("Player_%d_Start", i + 1);
				const Waypoint* start = TheTerrainLogic->getWaypointByName(name);
				if (!start)
					break;
				const Coord3D location = *start->getLocation();
				const Real distance = tacticalDistanceSquared(location, home);
				if (found && distance >= bestDistance)
					continue;
				Bool occupied = FALSE;
				for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
				{
					if (object->isEffectivelyDead() || object->isKindOf(KINDOF_INERT) || object->isKindOf(KINDOF_SHRUBBERY))
						continue;
					const Real radius = object->getGeometryInfo().getBoundingCircleRadius();
					if (tacticalDistanceSquared(*object->getPosition(), location) > sqr(radius))
						continue;
					const Relationship relation = m_player->getRelationship(object->getTeam());
					if (relation == ALLIES || !object->isKindOf(KINDOF_ECONOMY_STRUCTURE))
					{
						occupied = TRUE;
						break;
					}
				}
				if (!occupied)
				{
					found = TRUE;
					bestDistance = distance;
					bestPoint = location;
				}
			}
			if (found)
			{
				Object* porter = nullptr;
				const ThingTemplate* fortress = nullptr;
				const auto rank = [&](const Object* builder) {
					return std::make_pair(tacticalDistanceSquared(*builder->getPosition(), bestPoint), builder->getID());
				};
				for (Object* builder : builders)
				{
					if (builder->getTeam() != m_player->getDefaultTeam() || !builder->getAI()->isIdle() ||
						builder->getAI()->getDozerAIInterface()->isAnyTaskPending() || (porter && rank(builder) >= rank(porter)))
						continue;
					const CommandSet* set = retailCommands(*builder);
					if (!set)
						continue;
					for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
					{
						const CommandButton* button = set->getCommandButton(slot);
						const ThingTemplate* type = button ? button->getThingTemplate() : nullptr;
						if (!type || button->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT || !isRetailFortress(*type) ||
							button->getRequiredRank() > builder->getExperienceTracker()->getRank() ||
							!HeroRoster::buttonUpgradesMet(button, m_player, builder))
							continue;
						const CanMakeType canMake = TheBuildAssistant->canMakeUnit(builder, type);
						if (canMake == CANMAKE_OK || canMake == CANMAKE_NO_MONEY)
						{
							porter = builder;
							fortress = type;
							break;
						}
					}
				}
				Object* site = nullptr;
				if (porter && fortress && spendWithSavings(fortress->calcCostToBuild(m_player), [&] {
					site = constructRetailBuildingAt(*porter, *fortress, bestPoint);
					return site != nullptr;
				}))
				{
					expansion.builder = porter->getID();
					expansion.site = site->getID();
					expansion.point = *site->getPosition();
					expansion.state = 1;
					if (trace)
						std::fprintf(stderr, "AI_EXPANSION\t%u\t%d\t%d\t%d\t%a\t%a\n",
							frame, playerIndex, expansion.builder, expansion.site, expansion.point.x, expansion.point.y);
				}
			}
		}
	}
	}
	std::vector<std::pair<Object*, Bool>> wave;
	std::vector<Object*> idleShips;
	{
		PROFILER_SECTION_NAME("SkirmishAI::soldiers");
	for (Object* unit : soldiers)
	{
		if (unit->getTeam() != m_player->getDefaultTeam() || !unit->isMobile() || !unit->isAbleToAttack() ||
			collectingRing.contains(unit->getID()) || !HeldAttackRules::availableToPlanner(*unit, frame))
			continue;
		const AIUpdateInterface* ai = unit->getAI();
		const auto* horde = static_cast<const HordeAIUpdate*>(unit->findUpdateModule(NAMEKEY("HordeAIUpdate")));
		const Bool ready = ai->isIdle() && (!horde || (!horde->hasAttackOrder() && !horde->hasGuardOrder()));
		if (!RetailSkirmishAttackRules::isLandAttackWaveUnit(unit->isKindOf(KINDOF_SHIP) != FALSE))
		{
			if (ready && !unit->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY) && ai->canAcceptRetailPlannerOrder(FALSE))
				idleShips.push_back(unit);
			continue;
		}
		Bool scouting = horde && horde->isOnPlannerAdvance() && !horde->isEngaging();
		if (!horde && ai->getCurrentStateID() == AI_ATTACK_MOVE_TO && ai->getLastCommandSource() == CMD_FROM_AI)
		{
			const auto former = m_retailObjectives.lower_bound({unit->getID(), INVALID_ID, 0});
			scouting = former != m_retailObjectives.end() && std::get<0>(former->first) == unit->getID() &&
				std::get<1>(former->first) == INVALID_ID;
		}
		if (ready || scouting || isRetailRecruitReserved(unit->getID()))
			wave.emplace_back(unit, ready);
	}
	}
	if (!idleShips.empty() && hasKind(RETAIL_TARGET_ENEMY_STRUCTURE))
	{
		const auto visibleNavalEnemy = [&](const Object& object) {
			const Player* owner = object.getControllingPlayer();
			if (!owner || !owner->isPlayableSide() || !owner->isPlayerActive() || object.isEffectivelyDead() ||
				object.isKindOf(KINDOF_INERT) || object.isKindOf(KINDOF_UNATTACKABLE) ||
				object.isKindOf(KINDOF_BASE_FOUNDATION) || m_player->getRelationship(object.getTeam()) != ENEMIES)
				return false;
			return (object.isKindOf(KINDOF_SHIP) || (object.isKindOf(KINDOF_STRUCTURE) && object.isKindOf(KINDOF_IMMOBILE))) &&
				isRetailTacticVisible(object, playerIndex);
		};
		std::vector<Object*> navalTargets;
		for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
			if (visibleNavalEnemy(*object))
				navalTargets.push_back(object);
		Player* strategic = retailStrategicEnemy(*m_player);
		const Waypoint* strategicStart = (strategic && strategic->isPlayerActive() &&
			m_player->getRelationship(strategic->getDefaultTeam()) == ENEMIES)
			? retailPlayerStart(*strategic) : nullptr;
		const UnsignedInt rushDurationFrames = rules->rushSeconds > 0.0f
			? static_cast<UnsignedInt>(rules->rushSeconds * static_cast<Real>(LOGICFRAMES_PER_SECOND))
			: 0u;
		const Bool canAdvanceStart = strategicStart != nullptr &&
			frame >= RetailSkirmishAttackRules::enemyStartMinFrame(rushDurationFrames);
		for (Object* ship : idleShips)
		{
			Object* bestTarget = nullptr;
			Real bestDistSq = 0.0f;
			for (Object* candidate : navalTargets)
			{
				const UnsignedInt owner = candidate->getTeam()->getID();
				if (m_retailObjectives.contains({ship->getID(), candidate->getID(), owner}) ||
					!canRetailTacticAttack(*ship, *candidate))
					continue;
				const Real distSq = tacticalDistanceSquared(*ship->getPosition(), *candidate->getPosition());
				if (!bestTarget || std::make_pair(distSq, candidate->getID()) < std::make_pair(bestDistSq, bestTarget->getID()))
				{
					bestTarget = candidate;
					bestDistSq = distSq;
				}
			}
			if (bestTarget && issueRetailTacticAttack(*ship, *bestTarget))
			{
				m_retailObjectives.emplace(
					std::make_tuple(ship->getID(), bestTarget->getID(), bestTarget->getTeam()->getID()),
					RetailObjective{frame, 0, 0});
			}
			else if (canAdvanceStart)
			{
				const UnsignedInt owner = static_cast<UnsignedInt>(strategic->getPlayerIndex());
				const Coord3D& point = *strategicStart->getLocation();
				const Coord3D delta = point - *ship->getPosition();
				if (!m_retailObjectives.contains({ship->getID(), INVALID_ID, owner}) &&
					delta.x * delta.x + delta.y * delta.y > sqr(ship->getGeometryInfo().getBoundingCircleRadius()) &&
					ship->getAI()->issueRetailPlannerAdvance(point))
				{
					m_retailObjectives.emplace(std::make_tuple(ship->getID(), INVALID_ID, owner),
						RetailObjective{frame, 0, 0});
				}
			}
		}
	}
	if (wave.empty() && !ringPickup)
		return;
	const auto eligible = [&](const Object& unit, const Object* objective, UnsignedInt owner, const Coord3D& point) -> Bool {
		const ObjectID objectiveID = objective ? objective->getID() : INVALID_ID;
		if (unit.testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY) || isRetailRecruitReserved(unit.getID(), objectiveID) ||
			m_retailObjectives.contains({unit.getID(), objectiveID, owner}))
			return FALSE;
		if (objective)
			return canRetailTacticAttack(unit, *objective);
		if (!unit.getAI()->canAcceptRetailPlannerOrder(FALSE))
			return FALSE;
		const Coord3D delta = point - *unit.getPosition();
		return delta.x * delta.x + delta.y * delta.y > sqr(unit.getGeometryInfo().getBoundingCircleRadius());
	};
	const auto objectiveDistance = [&](const Object* objective, UnsignedInt owner, const Coord3D& point, Int minimum, Real& result) {
		Int count = 0;
		Real total = 0.0f;
		for (const auto& [unit, ready] : wave)
		{
			if ((!ready && !objective) || !eligible(*unit, objective, owner, point))
				continue;
			const Coord3D delta = point - *unit->getPosition();
			total += delta.x * delta.x + delta.y * delta.y;
			++count;
		}
		if (count < minimum)
			return FALSE;
		result = total / INT_TO_REAL(count);
		return TRUE;
	};
	struct TacticalCandidate
	{
		Object* object = nullptr;
		const Coord3D* position = nullptr;
		UnsignedInt owner = 0;
		ObjectShroudStatus shroud = OBJECTSHROUD_INVALID;
		Real distance = 0.0f;
		const RetailDefenseCluster* defense = nullptr;
		Object* collector = nullptr;
		Bool ring = FALSE;
		ObjectID id() const { return object ? object->getID() : INVALID_ID; }
		ObjectID defendedID() const { return defense ? defense->members.front()->getID() : INVALID_ID; }
	};
	const auto visibleToPlayer = [&](const Object& object) {
		return isRetailTacticVisible(object, playerIndex);
	};
	const auto visibleEnemy = [&](const Object& object) {
		const Player* owner = object.getControllingPlayer();
		if (!owner || !owner->isPlayableSide() || !owner->isPlayerActive() || object.isEffectivelyDead() ||
			object.isKindOf(KINDOF_INERT) || object.isKindOf(KINDOF_UNATTACKABLE) ||
			object.isKindOf(KINDOF_BASE_FOUNDATION) || m_player->getRelationship(object.getTeam()) != ENEMIES)
			return false;
		return visibleToPlayer(object);
	};
	std::vector<TacticalCandidate> structures;
	std::vector<TacticalCandidate> defenses;
	std::vector<TacticalCandidate> opportunities;
	std::vector<RetailDefenseCluster> defenseClusters;
	{
		PROFILER_SECTION_NAME("SkirmishAI::defenseCandidates");
	if (hasKind(RETAIL_TARGET_DEFENSIVE) && retailTuning.defenseTreeNodeRadius > 0.0f)
	{
		std::vector<Object*> defensesToRegister;
		for (Object* object : owned)
		{
			if (!object->isKindOf(KINDOF_STRUCTURE) || object->isKindOf(KINDOF_INERT) ||
				object->isKindOf(KINDOF_BASE_FOUNDATION) || object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			if (!isOffensiveBuilding(*object->getTemplate()))
				defensesToRegister.push_back(object);
		}
		defenseClusters = makeDefenseClusters(std::move(defensesToRegister), retailTuning.defenseTreeNodeRadius);
		for (const RetailDefenseCluster& cluster : defenseClusters)
		{
			TacticalCandidate nearest;
			Real nearestDistance = 0.0f;
			for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
			{
				if (object->getContainedBy() || !object->isMobile() || !object->isAbleToAttack() || !visibleEnemy(*object))
					continue;
				const Real distance = tacticalDistanceSquared(*object->getPosition(), cluster.center);
				if (distance > sqr(cluster.radius) ||
					(nearest.object && std::make_pair(distance, object->getID()) >= std::make_pair(nearestDistance, nearest.id())))
					continue;
				TacticalCandidate candidate{object, object->getPosition(), object->getTeam()->getID(),
					object->getShroudedStatus(playerIndex), 0.0f, &cluster};
				if (objectiveDistance(object, candidate.owner, *candidate.position, 1, candidate.distance))
				{
					nearest = candidate;
					nearestDistance = distance;
				}
			}
			if (nearest.object)
				defenses.push_back(nearest);
		}
	}
	}
	const auto playerHasStructure = [&](const Player* player) -> Bool {
		if (!player)
			return FALSE;
		for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() == player && obj->isKindOf(KINDOF_STRUCTURE) &&
				obj->isKindOf(KINDOF_IMMOBILE) && !obj->isEffectivelyDead() &&
				!obj->isKindOf(KINDOF_INERT) && !obj->isKindOf(KINDOF_UNATTACKABLE) &&
				!obj->isKindOf(KINDOF_BASE_FOUNDATION))
				return TRUE;
		}
		return FALSE;
	};
	Bool strategicHasStructure = FALSE;
	if (hasKind(RETAIL_TARGET_ENEMY_STRUCTURE))
	{
		for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
		{
			if (!object->isKindOf(KINDOF_STRUCTURE) || !object->isKindOf(KINDOF_IMMOBILE) || !visibleEnemy(*object))
				continue;
			TacticalCandidate candidate{object, object->getPosition(), object->getTeam()->getID(), object->getShroudedStatus(playerIndex)};
			if (!objectiveDistance(object, candidate.owner, *candidate.position, 1, candidate.distance))
				continue;
			if (object->isKindOf(KINDOF_COMMANDCENTER) || object->isKindOf(KINDOF_FS_BASE_DEFENSE))
				candidate.distance += sqr(RETAIL_DEFENDED_TARGET_DISTANCE);
			structures.push_back(candidate);
		}
		const Bool hasOwnedStructure = std::any_of(owned.begin(), owned.end(), [](const Object* obj) {
			return obj && obj->isKindOf(KINDOF_STRUCTURE) && !obj->isEffectivelyDead();
		});
		Player* strategic = retailStrategicEnemy(*m_player);
		strategicHasStructure = playerHasStructure(strategic);
		const UnsignedInt rushDurationFrames = rules->rushSeconds > 0.0f
			? static_cast<UnsignedInt>(rules->rushSeconds * static_cast<Real>(LOGICFRAMES_PER_SECOND))
			: 0u;
		if (RetailSkirmishAttackRules::shouldAddEnemyStartCandidate(
			!structures.empty(), hasOwnedStructure != FALSE, frame, rushDurationFrames, strategicHasStructure != FALSE))
		{
			const Waypoint* start = (strategic && strategic->isPlayerActive() &&
				m_player->getRelationship(strategic->getDefaultTeam()) == ENEMIES)
				? retailPlayerStart(*strategic) : nullptr;
			if (start)
			{
				TacticalCandidate candidate{nullptr, start->getLocation(),
					static_cast<UnsignedInt>(strategic->getPlayerIndex()), OBJECTSHROUD_SHROUDED};
				const Int enemyStartMinUnits = RetailSkirmishAttackRules::rushAttackMinReadyUnits(
					phase, RETAIL_ATTACK_WAVE_MIN_UNITS, strategicHasStructure != FALSE);
				if (objectiveDistance(nullptr, candidate.owner, *candidate.position,
					enemyStartMinUnits, candidate.distance))
					structures.push_back(candidate);
			}
		}
	}
	{
		PROFILER_SECTION_NAME("SkirmishAI::opportunity");
	if (hasOpportunity)
	{
		if (ringOpportunity && visibleToPlayer(*ringOpportunity) &&
			(ringPickup || m_player->getRelationship(ringOpportunity->getTeam()) == ENEMIES))
		{
			TacticalCandidate candidate{ringOpportunity, ringOpportunity->getPosition(), ringOpportunity->getTeam()->getID(),
				ringOpportunity->getShroudedStatus(playerIndex), 0.0f, nullptr, nullptr, TRUE};
			if (ringPickup)
			{
				for (Object* unit : owned)
				{
					const AIUpdateInterface* ai = unit->getAI();
					const auto* horde = static_cast<const HordeAIUpdate*>(unit->findUpdateModule(NAMEKEY("HordeAIUpdate")));
					if (!ai || !ai->isIdle() || !ai->canAcceptRetailPlannerOrder(FALSE) || !unit->isMobile() ||
						unit->isDisabled() || unit->getContainedBy() || unit->getTeam() != m_player->getDefaultTeam() ||
						isRetailRecruitReserved(unit->getID()) ||
						(horde && horde->hasGuardOrder()) ||
						m_retailObjectives.contains({unit->getID(), candidate.id(), candidate.owner}) ||
						collectingRing.contains(unit->getID()) || !canCollectRetailRing(*unit, *ringPickup))
						continue;
					const Real distance = tacticalDistanceSquared(*unit->getPosition(), *candidate.position);
					if (!candidate.collector || std::make_pair(distance, unit->getID()) <
						std::make_pair(candidate.distance, candidate.collector->getID()))
					{
						candidate.collector = unit;
						candidate.distance = distance;
					}
				}
			}
			if (candidate.collector || (!ringPickup && objectiveDistance(candidate.object, candidate.owner, *candidate.position,
				RETAIL_ATTACK_WAVE_MIN_UNITS, candidate.distance)))
				opportunities.push_back(candidate);
		}
		std::set<Int> screenedOpponents;
		std::vector<Object*> enemyBuilders;
		for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
		{
			const Player* owner = object->getControllingPlayer();
			if (!owner || !owner->isPlayableSide() || !owner->isPlayerActive() ||
				m_player->getRelationship(object->getTeam()) != ENEMIES)
				continue;
			if (screensRetailOpportunity(*object))
				screenedOpponents.insert(owner->getPlayerIndex());
			else if (object->isKindOf(KINDOF_DOZER) && !object->getContainedBy() && visibleEnemy(*object))
				enemyBuilders.push_back(object);
		}
		std::map<Int, TacticalCandidate> available;
		for (Object* object : enemyBuilders)
		{
			TacticalCandidate candidate{object, object->getPosition(), object->getTeam()->getID(), object->getShroudedStatus(playerIndex)};
			const Bool held = std::any_of(m_retailTargets.begin(), m_retailTargets.end(), [&](const auto& target) {
				return target.selectedFrame != 0 && target.object == candidate.id() && target.owner == candidate.owner;
			});
			const Int opponent = object->getControllingPlayer()->getPlayerIndex();
			if ((!held && screenedOpponents.contains(opponent)) ||
				!objectiveDistance(object, candidate.owner, *candidate.position, RETAIL_ATTACK_WAVE_MIN_UNITS, candidate.distance))
				continue;
			if (held)
				opportunities.push_back(candidate);
			else
			{
				auto& newest = available[opponent];
				if (!newest.object || candidate.id() > newest.id())
					newest = candidate;
			}
		}
		for (const auto& [opponent, candidate] : available)
			opportunities.push_back(candidate);
	}
	}
	const TacticalCandidate* chosen = nullptr;
	size_t chosenSlot = 0;
	{
		PROFILER_SECTION_NAME("SkirmishAI::chooseTarget");
	for (Bool requireEmpty : {TRUE, FALSE})
	{
		for (size_t i = 0; i < m_retailTargets.size(); ++i)
		{
			const Int kind = rules->tacticalTargets[i];
			const auto* candidates = kind == RETAIL_TARGET_ENEMY_STRUCTURE ? &structures
				: kind == RETAIL_TARGET_DEFENSIVE ? &defenses
				: kind == RETAIL_TARGET_OPPORTUNITY ? &opportunities : nullptr;
			auto& target = m_retailTargets[i];
			const Int limit = slotLimit(i);
			const Int teams = teamCount(target);
			const Bool enemyStructureTargetHasStructure = kind == RETAIL_TARGET_ENEMY_STRUCTURE &&
				(strategicHasStructure || std::any_of(structures.begin(), structures.end(), [](const TacticalCandidate& candidate) {
					return candidate.object != nullptr;
				}));
			if (!candidates || target.retiring || (!target.hasPendingRequest() && teams >= limit) ||
				(kind == RETAIL_TARGET_ENEMY_STRUCTURE && !target.hasPendingRequest() &&
					!RetailSkirmishAttackRules::canLaunchAttackWave(frame, m_retailLastAttackWaveFrame, phase, enemyStructureTargetHasStructure != FALSE)) ||
				(teams == 0) != requireEmpty)
				continue;
			std::vector<const TacticalCandidate*> defenseChoices;
			for (const auto& candidate : *candidates)
			{
				if (target.selectedFrame != 0)
				{
					if (target.object != candidate.id() || target.owner != candidate.owner ||
						target.defendedStructure != candidate.defendedID())
						continue;
				}
				else
				{
					if (std::any_of(m_retailTargets.begin(), m_retailTargets.end(), [&](const RetailTacticalTarget& other) {
						return other.selectedFrame != 0 && other.object == candidate.id() && other.owner == candidate.owner;
					}))
						continue;
					const auto active = activeTeams.find({candidate.id(), candidate.owner});
					const Int candidateTeams = active == activeTeams.end() ? 0 : static_cast<Int>(active->second.size());
					if (!RetailSkirmishAttackRules::canAcceptCandidateTeams(candidateTeams, limit))
						continue;
				}
				if (candidate.defense && target.selectedFrame == 0)
				{
					defenseChoices.push_back(&candidate);
					continue;
				}
				if (!chosen || std::make_tuple(!candidate.ring, candidate.distance, candidate.id(), candidate.owner) <
					std::make_tuple(!chosen->ring, chosen->distance, chosen->id(), chosen->owner))
					chosen = &candidate;
			}
			if (!defenseChoices.empty())
			{
				chosen = defenseChoices[GameLogicRandomValue(0, static_cast<Int>(defenseChoices.size()) - 1)];
				if (chosen->defense->members.size() == 1)
				{
					const Int roll = GameLogicRandomValue(0, 100);
					if (trace)
						std::fprintf(stderr, "AI_DEFENSE_ROLL\t%u\t%d\t%d\t%d\n", frame, playerIndex, chosen->defendedID(), roll);
					if (roll >= 30)
						chosen = nullptr;
				}
			}
			if (chosen)
			{
				chosenSlot = i;
				break;
			}
		}
		if (chosen)
			break;
	}
	}
	if (!chosen)
		return;
	const Int chosenKind = rules->tacticalTargets[chosenSlot];
	if (chosenKind == RETAIL_TARGET_ENEMY_STRUCTURE || chosenKind == RETAIL_TARGET_OPPORTUNITY)
	{
		const Int* chance = policy.difficulty ? policy.difficulty->offensiveTacticChance : nullptr;
		if ((difficulty == DIFFICULTY_EASY && phase == 0) ||
			(chance && chance[0] < chance[1] && GameLogicRandomValue(0, chance[1] - 1) >= chance[0]))
			return;
	}
	Object* target = chosen->object;
	const Coord3D* destination = chosen->position;
	const UnsignedInt objectiveOwner = chosen->owner;
	size_t defenseSize = 0;
	size_t recruitLimit = wave.size();
	Bool recruitAll = FALSE;
	if (chosen->defense)
	{
		defenseSize = chosen->defense->members.size();
		const size_t category = std::min<size_t>(defenseSize, 3) - 1;
		recruitAll = GameLogicRandomValueReal(0.0f, 1.0f) < rules->defenseRecruitAllChance[category];
		if (recruitAll)
			recruitLimit = 4;
		else if (category < 2)
			recruitLimit = category == 0 ? 1 : 3;
		else
		{
			const size_t roster = std::count_if(owned.begin(), owned.end(),
				[](const Object* object) { return isRetailDefenseRecruit(*object); });
			if (roster > 1)
				recruitLimit = roster / 2;
		}
		std::sort(wave.begin(), wave.end(), [&](const auto& a, const auto& b) {
			const auto rank = [&](const Object* unit) {
				return std::make_pair(tacticalDistanceSquared(*unit->getPosition(), *destination), unit->getID());
			};
			return rank(a.first) < rank(b.first);
		});
	}
	if (chosenKind == RETAIL_TARGET_OPPORTUNITY)
		recruitLimit = std::min(recruitLimit, RETAIL_OPPORTUNITY_TEAM_CAP);
	auto& assigned = m_retailTargets[chosenSlot];
	const Bool structureRequest = target && chosenKind == RETAIL_TARGET_ENEMY_STRUCTURE;
	const Bool attackRequest = target && !chosen->collector &&
		(chosenKind == RETAIL_TARGET_ENEMY_STRUCTURE || chosenKind == RETAIL_TARGET_OPPORTUNITY);
	if (attackRequest && !assigned.hasPendingRequest())
	{
		const Bool factory = target->isKindOf(KINDOF_DOZER_FACTORY) &&
			!target->testStatus(OBJECT_STATUS_DESTROYED) && !target->isEffectivelyDead();

		Bool hasRouteUnit = FALSE;
		Bool reachable = FALSE;
		Bool siegeUnit = FALSE;
		for (ObjectID id : m_retailUnitRegistry)
		{
			const Object* unit = TheGameLogic->findObjectByID(id);
			if (!unit)
				continue;
			hasRouteUnit = TRUE;
			if (!reachable && (unit->isKindOf(KINDOF_CAN_ATTACK) || unit->isKindOf(KINDOF_SUPPORT)) &&
				!unit->isKindOf(KINDOF_IMMOBILE) && !unit->isKindOf(KINDOF_UNATTACKABLE))
				reachable = TheAI->pathfinder()->quickDoesPathExistToObject(unit, unit->getPosition(), target);
			siegeUnit |= unit->getTeam() == m_player->getDefaultTeam() && unit->isKindOf(KINDOF_SIEGEENGINE) &&
				!unit->isEffectivelyDead() && !unit->isKindOf(KINDOF_UNATTACKABLE);
		}

		const Waypoint* start = retailPlayerStart(*m_player);
		const Coord3D base = start ? *start->getLocation() : Coord3D{};
		const Coord3D delta = *destination - base;
		constexpr Real minFlankDistanceSquared = 2000000.0f;
		const Bool distant = sqr(delta.x) + sqr(delta.y) + sqr(delta.z) >= minFlankDistanceSquared;
		Player* owner = target->getControllingPlayer();
		const Bool flankableStart = distant && owner && retailStartAllowsFlanking(*owner);

		Bool siegeTarget = FALSE;
		if (chosenKind == RETAIL_TARGET_ENEMY_STRUCTURE && (!hasRouteUnit || !reachable))
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				const Player* opponent = ThePlayerList->getNthPlayer(i);
				if (opponent && opponent->getPlayerType() == PLAYER_COMPUTER &&
					m_player->getRelationship(opponent->getDefaultTeam()) == ENEMIES)
				{
					siegeTarget = retailStrategicEnemy(*opponent) != nullptr;
					break;
				}
			}

		const auto acceptsTactic = [&](RetailAttackTactic tactic) -> Bool {
			const Bool siege = tactic == RetailAttackTactic::SimpleSiege || tactic == RetailAttackTactic::SiegeGates;
			if (hasRouteUnit && reachable == siege)
				return FALSE;
			switch (tactic)
			{
			case RetailAttackTactic::SimpleAttack:
			case RetailAttackTactic::FormationAttack:
				return TRUE;
			case RetailAttackTactic::FlankAttack:
				return flankableStart && owner->getPlayerType() == PLAYER_HUMAN;
			case RetailAttackTactic::PincerAttack:
				return flankableStart && !target->isKindOf(KINDOF_LINKED_TO_FLAG);
			case RetailAttackTactic::FeintAttack:
				return chosenKind != RETAIL_TARGET_OPPORTUNITY;
			case RetailAttackTactic::BasePenetration:
				return phase >= 1 && factory && siegeUnit;
			case RetailAttackTactic::SimpleSiege:
			case RetailAttackTactic::SiegeGates:
				return siegeTarget && siegeUnit == (tactic == RetailAttackTactic::SimpleSiege);
			}
			return FALSE;
		};
		std::array<const RetailAttackTacticEntry*, std::size(retailAttackTactics)> eligibleTactics{};
		Int count = 0;
		for (const auto& entry : retailAttackTactics)
			if (acceptsTactic(entry.tactic))
				eligibleTactics[count++] = &entry;
		if (count == 0)
		{
			if (trace)
				std::fprintf(stderr, "AI_TACTIC_INELIGIBLE\t%u\t%d\t%d\t%d\t%d\n",
					frame, playerIndex, target->getID(), hasRouteUnit, reachable);
			return;
		}
		const Int draw = GameLogicRandomValue(0, count - 1);
		const auto& selected = *eligibleTactics[draw];
		if (trace)
		{
			std::fprintf(stderr, "AI_TACTIC_SELECT\t%u\t%d\t%d\t", frame, playerIndex, target->getID());
			for (Int i = 0; i < count; ++i)
				std::fprintf(stderr, "%s%s", i == 0 ? "" : ",", eligibleTactics[i]->name);
			std::fprintf(stderr, "\t%d\t%s\n", draw, selected.name);
		}

		auto& first = assigned.requests[0];
		auto& second = assigned.requests[1];
		const auto setSize = [](RetailTeamRequest& request, Int minimum, Int maximum = 0) {
			request.minimum = minimum;
			request.maximum = maximum;
		};
		switch (selected.tactic)
		{
		case RetailAttackTactic::SimpleAttack:
		case RetailAttackTactic::FlankAttack:
			setSize(first, structureRequest
				? GameLogicRandomValue(RETAIL_STRUCTURE_TEAM_MINIMUM_LOW, RETAIL_STRUCTURE_TEAM_MINIMUM_HIGH) : 1,
				(structureRequest && phase == 0) ? RetailSkirmishAttackRules::RUSH_ATTACK_WAVE_CAP : 0);
			break;
		case RetailAttackTactic::FormationAttack:
			setSize(first, 2, 6);
			break;
		case RetailAttackTactic::PincerAttack:
			setSize(first, 2, 4);
			setSize(second, 2, 4);
			break;
		case RetailAttackTactic::FeintAttack:
			setSize(first, 3, 6);
			setSize(second, 1, 2);
			first.filter = RetailTeamRecruitFilter::CavalryOrDozer;
			second.filter = RetailTeamRecruitFilter::MachineDozerOrHero;
			break;
		case RetailAttackTactic::BasePenetration:
			setSize(first, 6, 10);
			break;
		case RetailAttackTactic::SimpleSiege:
			setSize(first, 1, 2);
			setSize(second, 3, 6);
			break;
		case RetailAttackTactic::SiegeGates:
			setSize(first, 5, 8);
			first.filter = RetailTeamRecruitFilter::ArcherOrDozer;
			break;
		}
		assigned.tacticFrame = second.minimum > 0 ? frame : 0;
		for (Int i = 0; i < static_cast<Int>(assigned.requests.size()); ++i)
		{
			auto& request = assigned.requests[i];
			if (request.minimum == 0)
				continue;
			if (chosenKind == RETAIL_TARGET_OPPORTUNITY)
				request.maximum = request.maximum > 0
					? std::min(request.maximum, static_cast<Int>(RETAIL_OPPORTUNITY_TEAM_CAP)) : RETAIL_OPPORTUNITY_TEAM_CAP;
			if (trace)
				std::fprintf(stderr, "AI_TACTIC_REQUEST\t%u\t%d\t%d\t%s\t%d\t%d\t%d\n", frame, playerIndex,
					target->getID(), selected.name, i, request.minimum, request.maximum);
		}
	}
	Int committed = 0;
	const auto issueOrder =[&](Object* unit, Bool collect) {
		AIUpdateInterface* ai = unit->getAI();
		Bool accepted;
		if (target && !collect)
			accepted = issueRetailTacticAttack(*unit, *target);
		else if (auto* horde = static_cast<HordeAIUpdate*>(unit->findUpdateModule(NAMEKEY("HordeAIUpdate"))))
			accepted = horde->issuePlannerOrder(nullptr, *destination);
		else
			accepted = ai->issueRetailPlannerAdvance(*destination);
		if (!accepted)
			return;
		m_retailObjectives.emplace(std::make_tuple(unit->getID(), target ? target->getID() : INVALID_ID, objectiveOwner),
			RetailObjective{frame, 0, attackRequest ? assigned.tacticFrame : 0});
		++committed;
		if (trace)
			std::fprintf(stderr, "AI_TARGET\t%u\t%d\t%s\t%d\t%d\t%d\n", frame, playerIndex,
				chosen->defense ? "defend" : collect ? "collect" : target ? "attack" : "scout",
				unit->getID(), target ? target->getID() : 0, chosen->shroud);
	};
	const auto matchesRequest = [](const Object& unit, RetailTeamRecruitFilter filter) -> Bool {
		switch (filter)
		{
		case RetailTeamRecruitFilter::Any:
			return TRUE;
		case RetailTeamRecruitFilter::CavalryOrDozer:
			return unit.isKindOf(KINDOF_CAVALRY) || unit.isKindOf(KINDOF_DOZER);
		case RetailTeamRecruitFilter::MachineDozerOrHero:
			return unit.isKindOf(KINDOF_MACHINE) || unit.isKindOf(KINDOF_DOZER) || unit.isKindOf(KINDOF_HERO);
		case RetailTeamRecruitFilter::ArcherOrDozer:
			return unit.isKindOf(KINDOF_ARCHER) || unit.isKindOf(KINDOF_DOZER);
		}
		return FALSE;
	};
	const auto recruitHeroes = [&](RetailTeamRecruitFilter filter, const auto& recruit) {
		if (!RetailSkirmishAttackRules::shouldRecruitHeroesForTarget(
				chosenKind == RETAIL_TARGET_ENEMY_STRUCTURE,
				chosen->defense != nullptr))
			return;
		for (ObjectID id : m_retailUnitRegistry)
			if (Object* unit = TheGameLogic->findObjectByID(id);
				unit && unit->isKindOf(KINDOF_HERO) && matchesRequest(*unit, filter) &&
				isRetailTacticRecruit(*unit) && eligible(*unit, target, objectiveOwner, *destination))
				recruit(unit);
	};
	if (chosen->collector)
		issueOrder(chosen->collector, TRUE);
	else if (attackRequest)
	{
		if (assigned.selectedFrame == 0)
		{
			pointRetailThreatScan(*target->getPosition(), frame);
			assigned.object = target->getID();
			assigned.owner = objectiveOwner;
			assigned.selectedFrame = frame;
			assigned.selectedThreat = m_retailThreatScan.total;
		}
		refreshRetailThreatScan(frame);
		RetailBattleSite record;
		record.position = m_retailThreatScan.point;
		record.total = m_retailThreatScan.total;
		std::copy_n(m_retailThreatScan.categories.begin(), std::min(m_retailThreatScan.categories.size(), record.categories.size()),
			record.categories.begin());
		std::set<ObjectID> reserved;
		for (const auto& request : assigned.requests)
			reserved.insert(request.members.begin(), request.members.end());
		for (auto& request : assigned.requests)
		{
			if (request.minimum == 0)
				continue;
			const size_t maximum = request.maximum > 0 ? static_cast<size_t>(request.maximum) : wave.size() + reserved.size();
			size_t recruitBudget = maximum > request.members.size() ? maximum - request.members.size() : 0;
			if (structureRequest && phase == 0 && recruitBudget > 0)
			{
				Int readyAvailable = 0;
				for (const auto& [unit, ready] : wave)
					if (ready && !reserved.contains(unit->getID()) &&
						matchesRequest(*unit, request.filter) && eligible(*unit, target, objectiveOwner, *destination))
						++readyAvailable;
				const size_t rushCap = static_cast<size_t>(
					RetailSkirmishAttackRules::rushAttackRecruitCap(
						readyAvailable, phase, static_cast<Int>(request.maximum), true, RETAIL_ATTACK_WAVE_MIN_UNITS));
				recruitBudget = std::min(recruitBudget, rushCap);
			}
			size_t recruitedNow = 0;
			for (const auto& [unit, ready] : wave)
			{
				if (request.members.size() >= maximum || recruitedNow >= recruitBudget)
					break;
				if (matchesRequest(*unit, request.filter) && eligible(*unit, target, objectiveOwner, *destination) &&
					reserved.insert(unit->getID()).second)
				{
					request.members.push_back(unit->getID());
					++recruitedNow;
				}
			}
			recruitHeroes(request.filter, [&](Object* hero) {
				if (reserved.insert(hero->getID()).second)
					request.members.push_back(hero->getID());
			});
			std::vector<const Object*> members;
			for (ObjectID id : request.members)
				if (const Object* unit = TheGameLogic->findObjectByID(id);
					unit && !unit->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY) && HeldAttackRules::availableToPlanner(*unit, frame))
					members.push_back(unit);
			if (members.size() < static_cast<size_t>(request.minimum))
			{
				if (trace)
					std::fprintf(stderr, "AI_TEAM_HOLD\t%u\t%d\t%d\t%zu\t%d\n", frame, playerIndex, target->getID(),
						members.size(), request.minimum);
				continue;
			}
			const Bool full = request.maximum > 0 && members.size() >= maximum;
			const RetailThreatAdmission admission = admitRetailTeamAgainstThreat(m_retailBattleSites, record, assigned.selectedThreat, members);
			if (trace)
				std::fprintf(stderr, "AI_THREAT_ADMIT\t%u\t%d\t%d\t%d\t%d\t%zu\t%a\t%a\t%d\n",
					frame, playerIndex, target->getID(), admission.admitted, admission.battleSite, members.size(),
					admission.required, admission.strength, full);
			if (!admission.admitted && !full)
				continue;
			for (ObjectID id : request.members)
				if (Object* unit = TheGameLogic->findObjectByID(id); unit && eligible(*unit, target, objectiveOwner, *destination))
					issueOrder(unit, FALSE);
			request = {};
		}
		if (!assigned.hasPendingRequest())
			assigned.tacticFrame = 0;
	}
	else
	{
		if (!chosen->defense && chosenKind == RETAIL_TARGET_ENEMY_STRUCTURE && !target)
		{
			Int readyCount = 0;
			for (const auto& [unit, ready] : wave)
				if (ready && eligible(*unit, target, objectiveOwner, *destination))
					++readyCount;
			recruitLimit = static_cast<size_t>(
				RetailSkirmishAttackRules::rushAttackRecruitCap(
					readyCount, phase, 0, strategicHasStructure != FALSE, RETAIL_ATTACK_WAVE_MIN_UNITS));
		}
		for (const auto& [unit, ready] : wave)
		{
			if (static_cast<size_t>(committed) >= recruitLimit)
				break;
			if ((!ready && !target) || !eligible(*unit, target, objectiveOwner, *destination))
				continue;
			issueOrder(unit, FALSE);
		}
		if (recruitLimit > 0)
			recruitHeroes(RetailTeamRecruitFilter::Any, [&](Object* hero) { issueOrder(hero, FALSE); });
	}
	if (committed > 0 && assigned.selectedFrame == 0)
		assigned = {chosen->id(), chosen->defendedID(), objectiveOwner, frame, FALSE};
	if (committed > 0 && chosenKind == RETAIL_TARGET_ENEMY_STRUCTURE && !chosen->defense)
		m_retailLastAttackWaveFrame = frame;
	if (trace && committed > 0 && chosen->defense)
		std::fprintf(stderr, "AI_DEFENSE\t%u\t%d\t%d\t%d\t%zu\t%d\t%d\n", frame, playerIndex,
			chosen->defendedID(), target->getID(), defenseSize, recruitAll, committed);
	if (trace && !chosen->defense && (committed >= RETAIL_ATTACK_WAVE_MIN_UNITS ||
		(chosenKind == RETAIL_TARGET_OPPORTUNITY && static_cast<size_t>(committed) >= RETAIL_OPPORTUNITY_TEAM_CAP)))
	{
		const char* tactic = chosenKind == RETAIL_TARGET_OPPORTUNITY ? "opportunity" : target ? "structure" : "enemy-start";
		std::fprintf(stderr, "AI_WAVE\t%u\t%d\t%s\t%d\t%d\t%a\t%a\n", frame, playerIndex,
			tactic, committed, target ? target->getID() : 0, destination->x, destination->y);
		std::fflush(stderr);
	}
}

//----------------------------------------------------------------------------------------------------------
/**
 * Adjusts the build list to match the starting position.
 */
void AISkirmishPlayer::adjustBuildList(BuildListInfo *list)
{
	Bool foundStart = false;
	Coord3D startPos;

	// Find our command center location.
	Object *obj;
	for( obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{

		Player *owner = obj->getControllingPlayer();
		if (owner==m_player) {
			// See if it's a command center.
			if (obj->isKindOf(KINDOF_COMMANDCENTER)) {
				foundStart = true;
				startPos = *obj->getPosition();
				m_player->onStructureUndone(obj);
				TheAI->pathfinder()->removeObjectFromPathfindMap(obj);
				TheGameLogic->destroyObject(obj);
				break;
			}
		}
	}
	if (!foundStart) {
		DEBUG_LOG(("Couldn't find starting command center for ai player."));
		return;
	}
	// Find the location of the command center in the build list.
	Bool foundInBuildList = false;
	Coord3D buildPos;
	BuildListInfo *cur = list;
	while (cur) {
		const ThingTemplate *tTemplate = TheThingFactory->findTemplate(cur->getTemplateName());
		if (tTemplate && tTemplate->isKindOf(KINDOF_COMMANDCENTER)) {
			foundInBuildList = true;
			buildPos = *cur->getLocation();
			cur->setInitiallyBuilt(true);
		}
		cur = cur->getNext();
	}
	Region3D bounds;
	TheTerrainLogic->getMaximumPathfindExtent(&bounds);
	/* calculate section of 3x3 grid:
		6 7 8
		3 4 5
		0 1 2 */

	Int gridIndex = 0;
	if (startPos.x > bounds.lo.x + bounds.width()/3) {
		gridIndex++;
	}
	if (startPos.x > bounds.lo.x + 2*bounds.width()/3) {
		gridIndex++;
	}

	if (startPos.y > bounds.lo.y + bounds.height()/3) {
		gridIndex+=3;
	}
	if (startPos.y > bounds.lo.y + 2*bounds.height()/3) {
		gridIndex+=3;
	}

	Real angle = 0;
	if (TheAI->getAiData()->m_rotateSkirmishBases) {
		switch (gridIndex) {
			case 0 : angle = 0; break;
			case 1 : angle = PI/4; break;// 45 degrees.
			case 2 : angle = PI/2; break; // 90 degrees;
			case 3 : angle = -PI/4; break; // -45 degrees.
			case 4 : angle = 0; break;
			case 5 : angle = 3*PI/4; break; // 135 degrees.
			case 6 : angle = -PI/2; break; // -90 degrees;
			case 7 : angle = -3*PI/4; break; // -135 degrees.
			case 8 : angle = PI; break; // 180 degrees.
		}
	}

	angle += 3*PI/4;

	Real s = WWMath::SinTrig(angle);
	Real c = WWMath::CosTrig(angle);

	cur = list;
	while (cur) {
		const ThingTemplate *tTemplate = TheThingFactory->findTemplate(list->getTemplateName());
		if (tTemplate && tTemplate->isKindOf(KINDOF_COMMANDCENTER)) {
			foundInBuildList = true;
			Coord3D curPos = *cur->getLocation();
			// Transform to new coords.
			curPos.x -= buildPos.x;
			curPos.y -= buildPos.y;
			Real newX = curPos.x*c - curPos.y*s;
			Real newY = curPos.y*c + curPos.x*s;
			curPos.x = newX + startPos.x;
			curPos.y = newY + startPos.y;
			cur->setLocation(curPos);
			cur->setAngle(cur->getAngle());
		}
		cur = cur->getNext();
	}

}



//----------------------------------------------------------------------------------------------------------
/**
 * Find any things that build stuff & add them to the build list.  Then build any initially built
 * buildings.
 */
void AISkirmishPlayer::newMap()
{
	m_retailObjectives.clear();
	m_retailTargets.clear();
	m_retailThreatScan = {};
	m_retailWallPlan = {};
	m_retailFlagSquad = {};
	m_retailFlagTarget = INVALID_ID;
	m_retailFlagIdlePosition = {};
	m_retailFlagIdleSince = 0;
	m_retailFlagRetryFrame = 0;
	m_retailFarmRaid = {};
	m_retailRoaming = {};
	m_retailRoamingSent.clear();
	m_retailLastAttackWaveFrame = 0;
	m_retailLumberMill = {};
	m_retailLastFarmFrame = 0;
	m_retailSavings = 0;
	m_retailScavengedBuilding = -1;
	m_retailBaseLayout = -1;
	m_retailFarmPriority = 0.0f;
	m_retailBuiltStructures.clear();
	m_retailUnitPriorities.clear();
	m_retailUpgradePlans.clear();
	m_retailFortressStrategies.clear();
	m_retailStrategicCandidates.clear();
	m_retailStrategicTarget = -1;
	m_retailStrategicListed = FALSE;
	m_retailUnitRegistry.clear();
	m_retailUnitJoinedFrame.clear();
	m_retailBattleSites.clear();
	m_retailAreaHeal = {};
	m_retailAreaHealHeld = FALSE;

	/* Get our proper build list. */
	AsciiString mySide = m_player->getSide();
	DEBUG_LOG(("AI Player side is %s", mySide.str()));
	const AISideBuildList *build = TheAI->getAiData()->m_sideBuildLists;
	while (build) {
		if (build->m_side == mySide) {
			BuildListInfo *buildList = build->m_buildList->duplicate();
			adjustBuildList(buildList); // adjust to  our start position.
			m_player->setBuildList(buildList);
			computeCenterAndRadiusOfBase(&m_baseCenter, &m_baseRadius);
			break;
		}
		build = build->m_next;
	}
	DEBUG_ASSERTLOG(build!=nullptr, ("Couldn't find build list for skirmish player."));

	// Build any with the initially built flag.
	for( BuildListInfo *info = m_player->getBuildList(); info; info = info->getNext() )
	{
		AsciiString name = info->getTemplateName();
		if (name.isEmpty()) continue;
		const ThingTemplate *bldgPlan = TheThingFactory->findTemplate( name );
		if (!bldgPlan) {
			DEBUG_LOG(("*** ERROR - Build list building '%s' doesn't exist.", name.str()));
			continue;
		}
		if (info->isInitiallyBuilt()) {
			buildStructureNow(bldgPlan, info);
		} else {
			info->incrementNumRebuilds(); // the initial build in the normal build list consumes a rebuild, so add one.
		}
	}
}

//----------------------------------------------------------------------------------------------------------
/**
 * Queues up a dozer.
 */
void AISkirmishPlayer::queueDozer()
{
	AIPlayer::queueDozer();
}

//----------------------------------------------------------------------------------------------------------
/**
 * Finds a dozer that isn't building or collecting resources.
 */
Object * AISkirmishPlayer::findDozer( const Coord3D *pos )
{
	return AIPlayer::findDozer(pos);
}


//----------------------------------------------------------------------------------------------------------
/**
 * Find a good spot to fire a superweapon.
 */
Bool AISkirmishPlayer::computeSuperweaponTarget(const SpecialPowerTemplate *power, Coord3D *retPos, Int playerNdx, Real weaponRadius)
{

	Region2D bounds;
	getPlayerStructureBounds(&bounds, playerNdx);

	if( power->getSpecialPowerType() == SPECIAL_CLUSTER_MINES || power->getSpecialPowerType() == NUKE_SPECIAL_CLUSTER_MINES )
	{
		// hackus brutus - mine the entrances to our base.
		AsciiString pathLabel;
		Int mode = GameLogicRandomValue(0, 2);
		if (mode==1) {
				pathLabel.format("%s%d", SKIRMISH_FLANK, m_player->getMpStartIndex()+1);
		}	else if (mode==2) {
				pathLabel.format("%s%d", SKIRMISH_BACKDOOR, m_player->getMpStartIndex()+1);
		}	else {
			pathLabel.format("%s%d", SKIRMISH_CENTER, m_player->getMpStartIndex()+1);
		}

		Coord3D goalPos = m_baseCenter;
		Waypoint *way = TheTerrainLogic->getClosestWaypointOnPath( &goalPos, pathLabel );
		if (way) {
			goalPos = *way->getLocation();
		} else {
			Region2D bounds;
			getPlayerStructureBounds(&bounds, getMyEnemyPlayerIndex());
			goalPos.x = bounds.lo.x + bounds.width()/2;
			goalPos.y = bounds.lo.y + bounds.height()/2;
		}
		Coord2D offset;
		offset.x = goalPos.x-m_baseCenter.x;
		offset.y = goalPos.y-m_baseCenter.y;
		offset.normalize();
		offset.x *= m_baseRadius;
		offset.y *= m_baseRadius;
		*retPos = m_baseCenter;
		retPos->x += offset.x;
		retPos->y += offset.y;
		retPos->z = TheTerrainLogic->getGroundHeight(retPos->x, retPos->y);
		return TRUE;
	}

	return AIPlayer::computeSuperweaponTarget(power, retPos, playerNdx, weaponRadius);

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void AISkirmishPlayer::crc( Xfer *xfer )
{
	xferRetailObjectives(xfer, TRUE);
	xferRetailBlocks(xfer, TRUE);
}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info;
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void AISkirmishPlayer::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// xfer base class info
	AIPlayer::xfer( xfer );

	// front base defense
	xfer->xferInt( &m_curFrontBaseDefense );

	// flank base defense
	xfer->xferInt( &m_curFlankBaseDefense );

	// front left defense angle
	xfer->xferReal( &m_curFrontLeftDefenseAngle );

	// front right defense angle
	xfer->xferReal( &m_curFrontRightDefenseAngle );

	// left flank left defense angle
	xfer->xferReal( &m_curLeftFlankLeftDefenseAngle );

	// left flank right defense angle
	xfer->xferReal( &m_curLeftFlankRightDefenseAngle );

	// right flank left defense angle
	xfer->xferReal( &m_curRightFlankLeftDefenseAngle );

	// right flank right defense angle
	xfer->xferReal( &m_curRightFlankRightDefenseAngle );

	if (version >= 2)
		xferRetailObjectives(xfer, version >= 3);
	xferRetailBlocks(xfer, version >= 4);
}

void AISkirmishPlayer::xferRetailBlocks(Xfer* xfer, Bool present)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	const Bool crcPass = xfer->getXferMode() == XFER_CRC;
	std::function<void(Xfer*)> tacticRequests;
	if (loading || std::any_of(m_retailTargets.begin(), m_retailTargets.end(), [](const RetailTacticalTarget& target) {
			return target.requests[0].maximum > 0 || target.requests[1].minimum > 0;
		}) || std::any_of(m_retailObjectives.begin(), m_retailObjectives.end(), [](const auto& entry) {
			return entry.second.tacticFrame != 0;
		}))
	{
		tacticRequests = [this, loading](Xfer* x) {
			const auto transferFilter = [x, loading](RetailTeamRequest& request) {
				Int filter = static_cast<Int>(request.filter);
				x->xferInt(&filter);
				if (loading)
					request.filter = static_cast<RetailTeamRecruitFilter>(filter);
			};
			UnsignedInt slots = static_cast<UnsignedInt>(m_retailTargets.size());
			x->xferUnsignedInt(&slots);
			for (UnsignedInt i = 0; i < slots; ++i)
			{
				RetailTacticalTarget ignored;
				auto& target = i < m_retailTargets.size() ? m_retailTargets[i] : ignored;
				x->xferUnsignedInt(&target.tacticFrame);
				x->xferInt(&target.requests[0].maximum);
				transferFilter(target.requests[0]);
				auto& second = target.requests[1];
				x->xferInt(&second.minimum);
				x->xferInt(&second.maximum);
				transferFilter(second);
				UnsignedInt members = static_cast<UnsignedInt>(second.members.size());
				x->xferUnsignedInt(&members);
				if (loading)
					second.members.resize(members);
				for (ObjectID& id : second.members)
					x->xferObjectID(&id);
			}
			UnsignedInt count = static_cast<UnsignedInt>(std::count_if(m_retailObjectives.begin(), m_retailObjectives.end(),
				[](const auto& entry) { return entry.second.tacticFrame != 0; }));
			x->xferUnsignedInt(&count);
			const auto transfer = [x](ObjectID& unit, ObjectID& target, UnsignedInt& owner, UnsignedInt& frame) {
				x->xferObjectID(&unit);
				x->xferObjectID(&target);
				x->xferUnsignedInt(&owner);
				x->xferUnsignedInt(&frame);
			};
			if (loading)
			{
				for (UnsignedInt i = 0; i < count; ++i)
				{
					ObjectID unit = INVALID_ID;
					ObjectID target = INVALID_ID;
					UnsignedInt owner = 0;
					UnsignedInt frame = 0;
					transfer(unit, target, owner, frame);
					if (auto order = m_retailObjectives.find({unit, target, owner}); order != m_retailObjectives.end())
						order->second.tacticFrame = frame;
				}
			}
			else
			{
				for (const auto& [key, order] : m_retailObjectives)
					if (order.tacticFrame)
					{
						auto [unit, target, owner] = key;
						UnsignedInt frame = order.tacticFrame;
						transfer(unit, target, owner, frame);
					}
			}
		};
	}
	std::function<void(Xfer*)> reservedMembers;
	if (loading || std::any_of(m_retailTargets.begin(), m_retailTargets.end(), [](const RetailTacticalTarget& request) {
			return !request.requests[0].members.empty();
		}))
	{
		reservedMembers = [this, loading](Xfer* x) {
			UnsignedInt slots = static_cast<UnsignedInt>(m_retailTargets.size());
			x->xferUnsignedInt(&slots);
			for (UnsignedInt i = 0; i < slots; ++i)
			{
				std::vector<ObjectID> members;
				if (!loading)
					members = m_retailTargets[i].requests[0].members;
				UnsignedInt count = static_cast<UnsignedInt>(members.size());
				x->xferUnsignedInt(&count);
				if (loading)
					members.resize(count);
				for (ObjectID& id : members)
					x->xferObjectID(&id);
				if (loading && i < m_retailTargets.size())
					m_retailTargets[i].requests[0].members = std::move(members);
			}
		};
	}
	RetailSaveBlocks::transferSection(xfer, loading, present, {
		{"skirmish-spending", [this, loading](Xfer* x) {
			x->xferUnsignedInt(&m_retailLastFarmFrame);
			x->xferUnsignedInt(&m_retailSavings);
			x->xferInt(&m_retailScavengedBuilding);
			x->xferReal(&m_retailFarmPriority);
			UnsignedInt count = static_cast<UnsignedInt>(m_retailBuiltStructures.size());
			x->xferUnsignedInt(&count);
			if (loading)
			{
				m_retailBuiltStructures.clear();
				for (UnsignedInt i = 0; i < count; ++i)
				{
					AsciiString name;
					x->xferAsciiString(&name);
					m_retailBuiltStructures.insert(name);
				}
			}
			else
			{
				for (AsciiString name : m_retailBuiltStructures)
					x->xferAsciiString(&name);
			}
		}, [this] {
			m_retailLastFarmFrame = 0;
			m_retailSavings = 0;
			m_retailScavengedBuilding = -1;
			m_retailFarmPriority = 0.0f;
			m_retailBuiltStructures.clear();
		}},
		{"skirmish-targets", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_retailTargets.size());
			x->xferUnsignedInt(&count);
			if (loading)
				m_retailTargets.clear();
			for (UnsignedInt i = 0; i < count; ++i)
			{
				auto& target = loading ? m_retailTargets.emplace_back() : m_retailTargets[i];
				x->xferObjectID(&target.object);
				x->xferObjectID(&target.defendedStructure);
				x->xferUnsignedInt(&target.owner);
				x->xferUnsignedInt(&target.selectedFrame);
				x->xferBool(&target.retiring);
			}
		}, [this] {
			m_retailTargets.clear();
		}},
		{"skirmish-target-threat", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_retailTargets.size());
			x->xferUnsignedInt(&count);
			for (UnsignedInt i = 0; i < count; ++i)
			{
				Real threat = i < m_retailTargets.size() ? m_retailTargets[i].selectedThreat : 0.0f;
				x->xferReal(&threat);
				if (loading && i < m_retailTargets.size())
					m_retailTargets[i].selectedThreat = threat;
			}
		}, [this] {
			for (auto& target : m_retailTargets)
				target.selectedThreat = 0.0f;
		}},
		{"skirmish-target-minimum", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_retailTargets.size());
			x->xferUnsignedInt(&count);
			for (UnsignedInt i = 0; i < count; ++i)
			{
				Int minimum = i < m_retailTargets.size() ? m_retailTargets[i].requests[0].minimum : 0;
				x->xferInt(&minimum);
				if (loading && i < m_retailTargets.size())
					m_retailTargets[i].requests[0].minimum = minimum;
			}
		}, [this] {
			for (auto& target : m_retailTargets)
				target.requests[0].minimum = 0;
		}},
		{"skirmish-target-reservations", reservedMembers, [this] {
			for (auto& target : m_retailTargets)
				target.requests[0].members.clear();
		}},
		{"skirmish-tactic-requests", tacticRequests, [this] {
			for (auto& target : m_retailTargets)
			{
				target.tacticFrame = 0;
				target.requests[0].maximum = 0;
				target.requests[0].filter = RetailTeamRecruitFilter::Any;
				target.requests[1] = {};
			}
			for (auto& entry : m_retailObjectives)
				entry.second.tacticFrame = 0;
		}},
		{"skirmish-threat-scan", [this, loading](Xfer* x) {
			x->xferCoord3D(&m_retailThreatScan.point);
			x->xferReal(&m_retailThreatScan.radius);
			x->xferBool(&m_retailThreatScan.scanned);
			x->xferUnsignedInt(&m_retailThreatScan.frame);
			x->xferReal(&m_retailThreatScan.total);
			UnsignedInt count = static_cast<UnsignedInt>(m_retailThreatScan.categories.size());
			x->xferUnsignedInt(&count);
			if (loading)
				m_retailThreatScan.categories.assign(count, 0.0f);
			for (Real& bucket : m_retailThreatScan.categories)
				x->xferReal(&bucket);
		}, [this] {
			m_retailThreatScan = RetailThreatScan{};
		}},
		{"skirmish-unit-requests", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_retailUnitPriorities.size());
			x->xferUnsignedInt(&count);
			if (loading)
			{
				m_retailUnitPriorities.clear();
				for (UnsignedInt i = 0; i < count; ++i)
				{
					AsciiString name;
					Real priority = 0.0f;
					x->xferAsciiString(&name);
					x->xferReal(&priority);
					m_retailUnitPriorities.emplace(name, priority);
				}
			}
			else
			{
				for (const auto& [name, adjustment] : m_retailUnitPriorities)
				{
					AsciiString type = name;
					Real priority = adjustment;
					x->xferAsciiString(&type);
					x->xferReal(&priority);
				}
			}
		}, [this] {
			m_retailUnitPriorities.clear();
		}},
		{"skirmish-wall-nodes", [this](Xfer* x) {
			x->xferObjectID(&m_retailWallPlan.defendedStructure);
			x->xferCoord3D(&m_retailWallPlan.center);
			x->xferCoord2D(&m_retailWallPlan.forward);
			for (ObjectID& node : m_retailWallPlan.nodes)
				x->xferObjectID(&node);
		}, [this] {
			m_retailWallPlan = {};
		}},
		{"skirmish-flag-squad", [this](Xfer* x) {
			x->xferObjectID(&m_retailFlagSquad.capturer);
			for (ObjectID& id : m_retailFlagSquad.escorts)
				x->xferObjectID(&id);
		}, [this] {
			m_retailFlagSquad = {};
		}},
		{"skirmish-flag-target", [this](Xfer* x) {
			x->xferObjectID(&m_retailFlagTarget);
		}, [this] {
			m_retailFlagTarget = INVALID_ID;
		}},
		{"current-enemy", crcPass ? std::function<void(Xfer*)>() : std::function<void(Xfer*)>([this](Xfer* x) {
			Int index = m_currentEnemy ? m_currentEnemy->getPlayerIndex() : -1;
			x->xferInt(&index);
			m_currentEnemy = index >= 0 ? ThePlayerList->getNthPlayer(index) : nullptr;
		}), [this] {
			m_currentEnemy = nullptr;
		}},
		{"skirmish-flag-idle", [this](Xfer* x) {
			x->xferCoord3D(&m_retailFlagIdlePosition);
			x->xferUnsignedInt(&m_retailFlagIdleSince);
		}, [this] {
			m_retailFlagIdlePosition = {};
			m_retailFlagIdleSince = 0;
		}},
		{"skirmish-flag-retry", [this](Xfer* x) {
			x->xferUnsignedInt(&m_retailFlagRetryFrame);
		}, [this] {
			m_retailFlagRetryFrame = 0;
		}},
		{"skirmish-farm-raid", [this](Xfer* x) {
			x->xferObjectID(&m_retailFarmRaid.target);
			for (ObjectID& id : m_retailFarmRaid.members)
				x->xferObjectID(&id);
			x->xferUnsignedInt(&m_retailFarmRaid.issuedFrame);
			x->xferUnsignedInt(&m_retailFarmRaid.nextFrame);
			x->xferInt(&m_retailFarmRaid.rushPolicy);
		}, [this] {
			m_retailFarmRaid = {};
		}},
		{"skirmish-farm-raid-idle", [this](Xfer* x) {
			x->xferCoord3D(&m_retailFarmRaid.lastIdlePosition);
			x->xferUnsignedInt(&m_retailFarmRaid.idleSince);
		}, [this] {
			m_retailFarmRaid.lastIdlePosition = {};
			m_retailFarmRaid.idleSince = 0;
		}},
		{"skirmish-roaming-defense", [this](Xfer* x) {
			x->xferObjectID(&m_retailRoaming.keep);
			x->xferSTLObjectIDVector(&m_retailRoaming.resourceBuildings);
			x->xferSTLObjectIDVector(&m_retailRoamingSent);
		}, [this] {
			m_retailRoaming = {};
			m_retailRoamingSent.clear();
		}},
		{"skirmish-lumber-mill", [this](Xfer* x) {
			x->xferObjectID(&m_retailLumberMill.builder);
			x->xferObjectID(&m_retailLumberMill.site);
			x->xferUnsignedInt(&m_retailLumberMill.nextFrame);
		}, [this] {
			m_retailLumberMill = {};
		}},
		{"skirmish-lumber-mill-timeout", [this](Xfer* x) {
			x->xferUnsignedInt(&m_retailLumberMill.timeoutFrame);
		}, [this] {
			m_retailLumberMill.timeoutFrame = 0;
		}},
		{"skirmish-expansion", [this](Xfer* x) {
			x->xferObjectID(&m_retailExpansion.builder);
			x->xferObjectID(&m_retailExpansion.site);
			x->xferCoord3D(&m_retailExpansion.point);
			x->xferInt(&m_retailExpansion.state);
		}, [this] {
			m_retailExpansion = {};
		}},
		{"skirmish-upgrade-requests", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_retailUpgradePlans.size());
			x->xferUnsignedInt(&count);
			const auto transfer = [x](ObjectID& object, AsciiString& name, RetailUpgradePlan& plan) {
				x->xferObjectID(&object);
				x->xferAsciiString(&name);
				x->xferReal(&plan.priority);
				x->xferBool(&plan.admitted);
			};
			if (loading)
			{
				m_retailUpgradePlans.clear();
				for (UnsignedInt i = 0; i < count; ++i)
				{
					std::pair<ObjectID, AsciiString> key;
					RetailUpgradePlan plan;
					transfer(key.first, key.second, plan);
					m_retailUpgradePlans.emplace(std::move(key), plan);
				}
			}
			else
			{
				for (auto [key, plan] : m_retailUpgradePlans)
				{
					ObjectID object = key.first;
					AsciiString name = key.second;
					transfer(object, name, plan);
				}
			}
		}, [this] {
			m_retailUpgradePlans.clear();
		}},
		{"skirmish-opening-base", [this](Xfer* x) {
			x->xferInt(&m_retailBaseLayout);
		}, [this] { m_retailBaseLayout = -1; }},
		{"skirmish-fortress-strategies", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_retailFortressStrategies.size());
			x->xferUnsignedInt(&count);
			const auto transfer = [x](ObjectID& object, AsciiString& name, RetailFortressStrategy& state) {
				x->xferObjectID(&object);
				x->xferAsciiString(&name);
				x->xferUnsignedInt(&state.nextFrame);
				x->xferBool(&state.open);
			};
			if (loading)
			{
				m_retailFortressStrategies.clear();
				for (UnsignedInt i = 0; i < count; ++i)
				{
					std::pair<ObjectID, AsciiString> key;
					RetailFortressStrategy state;
					transfer(key.first, key.second, state);
					m_retailFortressStrategies.emplace(std::move(key), state);
				}
			}
			else
			{
				for (auto [key, state] : m_retailFortressStrategies)
				{
					ObjectID object = key.first;
					AsciiString name = key.second;
					transfer(object, name, state);
				}
			}
		}, [this] {
			m_retailFortressStrategies.clear();
		}},
		{"skirmish-strategic-enemy", [this, loading](Xfer* x) {
			x->xferBool(&m_retailStrategicListed);
			x->xferInt(&m_retailStrategicTarget);
			UnsignedInt count = static_cast<UnsignedInt>(m_retailStrategicCandidates.size());
			x->xferUnsignedInt(&count);
			if (loading)
				m_retailStrategicCandidates.assign(count, -1);
			for (Int& index : m_retailStrategicCandidates)
				x->xferInt(&index);
		}, [this] {
			m_retailStrategicCandidates.clear();
			m_retailStrategicTarget = -1;
			m_retailStrategicListed = FALSE;
		}},
		{"skirmish-unit-registry", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_retailUnitRegistry.size());
			x->xferUnsignedInt(&count);
			if (loading)
				m_retailUnitRegistry.assign(count, INVALID_ID);
			for (ObjectID& id : m_retailUnitRegistry)
				x->xferObjectID(&id);
		}, [this] {
			m_retailUnitRegistry.clear();
		}},
		{"skirmish-unit-joined-frame", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_retailUnitJoinedFrame.size());
			x->xferUnsignedInt(&count);
			if (loading)
			{
				m_retailUnitJoinedFrame.clear();
				for (UnsignedInt i = 0; i < count; ++i)
				{
					ObjectID id = INVALID_ID;
					UnsignedInt joined = 0;
					x->xferObjectID(&id);
					x->xferUnsignedInt(&joined);
					if (id != INVALID_ID)
						m_retailUnitJoinedFrame[id] = joined;
				}
			}
			else
			{
				for (auto& [id, joined] : m_retailUnitJoinedFrame)
				{
					ObjectID key = id;
					x->xferObjectID(&key);
					x->xferUnsignedInt(&joined);
				}
			}
		}, [this] {
			m_retailUnitJoinedFrame.clear();
		}},
		{"skirmish-area-heal", [this](Xfer* x) {
			x->xferBool(&m_retailAreaHealHeld);
			x->xferUnsignedInt(&m_retailAreaHeal.frame);
			x->xferObjectID(&m_retailAreaHeal.object);
			x->xferInt(&m_retailAreaHeal.type);
			x->xferInt(&m_retailAreaHeal.priority);
			x->xferCoord3D(&m_retailAreaHeal.position);
		}, [this] {
			m_retailAreaHeal = {};
			m_retailAreaHealHeld = FALSE;
		}},
		{"skirmish-battle-sites", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_retailBattleSites.size());
			x->xferUnsignedInt(&count);
			if (loading)
				m_retailBattleSites.assign(count, {});
			for (RetailBattleSite& site : m_retailBattleSites)
			{
				x->xferCoord3D(&site.position);
				x->xferUnsignedInt(&site.created);
				x->xferReal(&site.total);
				for (Real& category : site.categories)
					x->xferReal(&category);
			}
		}, [this] {
			m_retailBattleSites.clear();
		}}
	});
}

void AISkirmishPlayer::xferRetailObjectives(Xfer* xfer, Bool hasRouteHistory)
{
	UnsignedInt count = static_cast<UnsignedInt>(m_retailObjectives.size());
	xfer->xferUnsignedInt(&count);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_retailObjectives.clear();
		for (UnsignedInt i = 0; i < count; ++i)
		{
			ObjectID unit = INVALID_ID;
			ObjectID target = INVALID_ID;
			UnsignedInt owner = 0;
			xfer->xferObjectID(&unit);
			xfer->xferObjectID(&target);
			xfer->xferUnsignedInt(&owner);
			if (!hasRouteHistory)
				continue;
			RetailObjective order;
			xfer->xferUnsignedInt(&order.issuedFrame);
			xfer->xferUnsignedInt(&order.blockedRevision);
			m_retailObjectives.emplace(std::make_tuple(unit, target, owner), order);
		}
	}
	else
		for (const auto& [key, history] : m_retailObjectives)
		{
			auto [unit, target, owner] = key;
			auto order = history;
			xfer->xferObjectID(&unit);
			xfer->xferObjectID(&target);
			xfer->xferUnsignedInt(&owner);
			xfer->xferUnsignedInt(&order.issuedFrame);
			xfer->xferUnsignedInt(&order.blockedRevision);
		}
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void AISkirmishPlayer::loadPostProcess()
{

}

