#include "PreRTS.h"
#include "Lib/Profile.h"

#include "GameLogic/Module/AISpecialPowerUpdate.h"

#include "Common/AbilityRules.h"
#include "Common/ActionManager.h"
#include "Common/AttributeModifierRules.h"
#include "Common/HelpSpellRules.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/RotwkDuration.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/AI.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RetailLogicBenchmark.h"
#include "GameLogic/RetailTestSwitches.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "Common/Team.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/AISkirmishPlayer.h"
#include "GameLogic/HeroRoster.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AutoPickUpUpdate.h"
#include "GameLogic/Module/OCLSpecialPower.h"
#include "GameLogic/Module/RotwkAbilityModules.h"
#include "GameLogic/Module/RotwkParseOnlyModules.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "WWMath/wwmath.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <vector>
#include "Common/RetailRegistryDump.h"

namespace
{
const char* const specialPowerAITypes[] =
{
	"AI_SPECIAL_POWER_BASIC_SELF_BUFF",
	"AI_SPECIAL_POWER_CAPTURE_BUILDING",
	"AI_SPECIAL_POWER_ELENDIL",
	"AI_SPECIAL_POWER_ENEMY_TYPE_KILLER",
	"AI_SPECIAL_POWER_ENEMY_TYPE_KILLER_RANGED",
	"AI_SPECIAL_POWER_ENEMY_TYPE_KILLER_STRUCTURES",
	"AI_SPECIAL_POWER_GANDALF_WIZARD_BLAST",
	"AI_SPECIAL_POWER_GIVEXP_AOE",
	"AI_SPECIAL_POWER_RANGED_AOE_ATTACK",
	"AI_SPECIAL_POWER_TOGGLE_MOUNTED",
	"AI_SPECIAL_POWER_SELFAOEHEALHEROS",
	"AI_SPECIAL_POWER_TARGETAOE_SUMMON",
	"AI_SPECIAL_POWER_LEGOLAS_ARROWWIND",
	"AI_SPECIAL_POWER_LEGOLAS_TRAINARCHERS",
	"AI_SPECIAL_POWER_GOBLINKING_BATTLEFRENZY",
	"AI_SPECIAL_POWER_GOBLINKING_CALLOFTHEDEEP",
	"AI_SPECIAL_POWER_GOBLINKING_MOUNTED",
	"AI_SPECIAL_POWER_HEAL_AOE",
	"AI_SPECIAL_POWER_TOGGLE_MELEE_AND_RANGE",
	"AI_SPECIAL_POWER_TOGGLE_SIEGE",
	"AI_SPECIAL_POWER_CHARGE",
	"AI_SPELLBOOK_ALWAYS_FIRE",
	"AI_SPELLBOOK_ASSIST_BATTLE_BUFF",
	"AI_SPELLBOOK_ASSIST_BATTLE_DEBUFF",
	"AI_SPELLBOOK_ARMY_BREAKER",
	"AI_SPELLBOOK_CAPTURE_CREEP",
	"AI_SPELLBOOK_HEAL",
	"AI_SPELLBOOK_STRUCTURE_BREAKER",
	"AI_SPELLBOOK_STRUCTURE_BREAKER_PREF_WALLS",
	"AI_SPELLBOOK_ENSHROUDINGMIST",
	"AI_SPELLBOOK_BUFFTERRAIN",
	"AI_SPELLBOOK_REBUILD",
	"AI_SPELLBOOK_BUFFECONOMYBUILDING",
	"AI_SPELLBOOK_CALLTHEHORDE",
	"AI_SPELLBOOK_SHROUD_REVEAL",
	"AI_SPELLBOOK_TREE_KILLER",
	"AI_SPELLBOOK_STRUCTURE_BASEKILL",
	"AI_SPELLBOOK_CITADEL",
	"AI_SPECIAL_POWER_STANCEBATTLE",
	"AI_SPECIAL_POWER_STANCEAGGRESSIVE",
	"AI_SPECIAL_POWER_STANCEHOLDGROUND",
	"AI_SPELLBOOK_DEBUFFECONOMYBUILDING",
	"AI_SPELLBOOK_DEBUFFPRODUCTIONBUILDING",
	"AI_SPECIAL_POWER_AOE_AND_BUFF",
	"AI_SPECIAL_POWER_SOUL_FREEZE",
	"AI_SPECIAL_POWER_DOMINATE_ENEMY",
	"AI_SPECIAL_POWER_DOMINATE_TROLL",
	"AI_SPECIAL_POWER_TAME_THE_BEAST",
	"AI_SPECIAL_POWER_BASIC_SELF_DEBUFF",
	"AI_SPECIAL_POWER_ATTACK_HEAL_AOE",
	"AI_SPECIAL_POWER_RANGED_AOE_ATTACK_UNITS",
	"AI_SPECIAL_POWER_MORGUL_BLADE",
	"AI_SPECIAL_POWER_GOBLIN_POISON",
	nullptr
};

void parseSpecialPowerAIType(INI* ini, void*, void* store, const void*)
{
	const char* token = ini->getNextToken();
	if (stricmp(token, "AI_SPECIAL_POWER_SELFAOE_HEALHEROS") == 0)
		token = "AI_SPECIAL_POWER_SELFAOEHEALHEROS";
	*static_cast<Int*>(store) = INI::scanIndexList(token, specialPowerAITypes);
}

#define retailPolicyCooldown UPDATE_SLEEP(LOGICFRAMES_PER_SECOND * 5)
#define retailPolicyPoll UPDATE_SLEEP(1)

enum class CombatPowerTargets
{
	None,
	Enemies,
	EnemyHeroes
};

CombatPowerTargets combatPowerTargets(std::string_view policy)
{
	if (policy == "AI_SPECIAL_POWER_CHARGE")
		return CombatPowerTargets::Enemies;
	if (policy == "AI_SPECIAL_POWER_MORGUL_BLADE")
		return CombatPowerTargets::EnemyHeroes;
	return CombatPowerTargets::None;
}

Int stancePolicy(std::string_view policy)
{
	using namespace AttributeModifierRules;
	if (policy == "AI_SPECIAL_POWER_STANCEBATTLE")
		return STANCE_BATTLE;
	if (policy == "AI_SPECIAL_POWER_STANCEAGGRESSIVE")
		return STANCE_AGGRESSIVE;
	if (policy == "AI_SPECIAL_POWER_STANCEHOLDGROUND")
		return STANCE_HOLD_GROUND;
	return STANCE_UNINITIALIZED;
}

Bool rollRetailPolicyActivation(const Player& player)
{
	return GameLogicRandomValueReal(0.0f, 1.0f) > 0.5f && AISkirmishPlayer::rollRetailSpecialPowerActivation(player);
}

Bool isActiveCommand(const Object& source, const CommandButton& button)
{
	const CommandSet* commands = TheRetailCommandCatalog->findCommandSet(source.getCommandSetString());
	for (Int slot = 0; commands && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
		if (commands->getCommandButton(slot) == &button)
			return TRUE;
	return FALSE;
}

const Object* combatVictim(const Object& source)
{
	const auto* horde = static_cast<const HordeAIUpdate*>(source.findUpdateModule(NAMEKEY("HordeAIUpdate")));
	const AIUpdateInterface* ai = source.getAI();
	const Object* victim = horde ? horde->getAttackTarget() : (ai ? ai->getCurrentVictim() : nullptr);
	return victim && !victim->isEffectivelyDead() && source.getRelationship(victim) == ENEMIES ? victim : nullptr;
}

Bool canPoisonVictim(const Object& source, const Object& victim)
{
	constexpr Real poisonDistanceSquared = 10000.0f;
	return !victim.isKindOf(KINDOF_STRUCTURE) && !victim.isKindOf(KINDOF_MACHINE) &&
		!victim.isKindOf(KINDOF_SHIP) &&
		ThePartitionManager->getDistanceSquared(&source, &victim, FROM_CENTER_2D) < poisonDistanceSquared;
}

void orderSummonTowardVictim(const Object& source, const SpecialPowerModuleInterface& module)
{
	const Object* victim = combatVictim(source);
	if (!victim)
		return;

	const ThingTemplate* spawnedType = nullptr;
	for (BehaviorModule** part = source.getBehaviorModules(); *part; ++part)
	{
		if ((*part)->getModuleNameKey() != NAMEKEY("OCLSpecialPower") || (*part)->getSpecialPower() != &module)
			continue;
		spawnedType = static_cast<const OCLSpecialPower*>(*part)->getFirstSpawnTemplate();
		break;
	}
	if (!spawnedType || spawnedType->isKindOf(KINDOF_CAN_ATTACK))
		return;

	Object* summon = nullptr;
	RetailLogicBenchmark::count(RetailLogicBenchmark::Counter::PowerScanWalks);
	for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		RetailLogicBenchmark::count(RetailLogicBenchmark::Counter::PowerScanObjects);
		if (object != &source && object->getTemplate() == spawnedType && object->getControllingPlayer() == source.getControllingPlayer() &&
			!object->isEffectivelyDead() && !object->getContainedBy() && (!summon || object->getID() < summon->getID()))
			summon = object;
	}
	AIUpdateInterface* ai = summon ? summon->getAI() : nullptr;
	if (!ai)
		return;

	const Locomotor* locomotor = ai->getCurLocomotor();
	if (!locomotor && !ai->isMoving())
		return;
	const Bool moving = !locomotor || locomotor->getRetailScalarSpeed() > 0.0f;
	const Coord3D* origin = moving ? ai->getGoalPosition() : summon->getPosition();
	if (!origin)
		return;
	constexpr Real stationaryTolerance = 5.0f;
	constexpr Real movingTolerance = 30.0f;
	const Real tolerance = moving ? movingTolerance : stationaryTolerance;
	const Coord3D& destination = *victim->getPosition();
	const Real dx = destination.x - origin->x;
	const Real dy = destination.y - origin->y;
	if (dx * dx + dy * dy > tolerance * tolerance)
		ai->aiMoveToPosition(&destination, CMD_FROM_AI);
}

Bool canToggleWeapon(const Object& source, const Object& victim, Bool siege)
{
	const Weapon* weapon = source.getCurrentWeapon();
	if (!weapon)
		return FALSE;

	constexpr Real meleeDistanceSquared = 50.0f * 50.0f;
	constexpr Real rangedDistanceSquared = 150.0f * 150.0f;
	const Bool melee = weapon->getTemplate()->isMeleeWeapon();
	const Bool structure = victim.isKindOf(KINDOF_STRUCTURE);
	const Real distance = ThePartitionManager->getDistanceSquared(&source, &victim, FROM_CENTER_3D);
	if (siege)
		return melee ? structure : !structure && distance <= rangedDistanceSquared;
	return melee ? distance >= rangedDistanceSquared : distance <= meleeDistanceSquared;
}

UpdateSleepTime toggleRetry(const Object& source, const Player& player, Bool siege)
{
	const Bool melee = siege && source.getCurrentWeapon()->getTemplate()->isMeleeWeapon();
	if (AbilityRules::toggleActivated(siege, melee, GameLogicRandomValueReal(0.0f, 1.0f),
		[&player] { return AISkirmishPlayer::rollRetailSpecialPowerActivation(player); }))
		return UPDATE_SLEEP(0);
	if (siege && !melee)
		return UPDATE_SLEEP(AbilityRules::siegeToggleRetryDelay(GameLogicRandomValue(0, AbilityRules::SIEGE_TOGGLE_RETRY_SPREAD)));
	return siege ? retailPolicyCooldown : retailPolicyPoll;
}

Bool shouldToggleMount(Object& source, const Player& player)
{
	Team* team = source.getTeam();
	if (!team || team == player.getDefaultTeam())
		return FALSE;

	Int cavalryBalance = 0;
	team->iterateObjects([](Object* member, void* state) {
		const Object* container = member->getContainedBy();
		if (container && container->isKindOf(KINDOF_HORDE))
			return;
		constexpr Int cavalryThreatKind = 3;
		const auto& threats = member->getTemplate()->getRotWKObjectData().threatBreakdowns;
		const Bool cavalry = !threats.empty() && threats.back().aiKindOf == cavalryThreatKind;
		*static_cast<Int*>(state) += cavalry ? 1 : -1;
	}, &cavalryBalance);

	return source.getLogicModelConditions().test(MODELCONDITION_MOUNTED) ? cavalryBalance < 0 : cavalryBalance > 0;
}

Real bodyHealthFraction(const Object& object)
{
	const auto* body = object.getBodyModule();
	const Real maximum = body->getMaxHealth();
	return maximum > 0.0f ? body->getHealth() / maximum : 1.0f;
}

Bool shouldHealHeroes(const Object& source, Real radius)
{
	const Real threshold = 0.5f + GameLogicRandomValueReal(-0.1f, 0.1f);
	if (bodyHealthFraction(source) < threshold)
		return TRUE;
	if (!(radius > 0.0f) || !std::isfinite(radius))
		return FALSE;

	SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(&source, radius, FROM_CENTER_2D,
		nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(nearby);
	for (const Object* hero = nearby->first(); hero; hero = nearby->next())
		if (hero != &source && !hero->isEffectivelyDead() && hero->isKindOf(KINDOF_HERO) &&
			source.getRelationship(hero) == ALLIES && bodyHealthFraction(*hero) < threshold)
			return TRUE;
	return FALSE;
}

Real combatHealthFraction(const Object& source)
{
	const auto* horde = HordeContain::get(&source);
	if (!horde)
		return bodyHealthFraction(source);

	const Int capacity = horde->getContainMax();
	if (capacity <= 0)
		return 1.0f;
	Real total = 0.0f;
	for (const Object* member : *horde->getContainedItemsList())
		if (member && !member->isEffectivelyDead())
			total += bodyHealthFraction(*member);
	return total / static_cast<Real>(capacity);
}

Bool canUseSelfBuff(const Object& source)
{
	constexpr Real selfBuffHealthLimit = 0.8f;
	return combatHealthFraction(source) < selfBuffHealthLimit;
}

Bool shouldCastCombatFear(const Object& source, Real radius)
{
	constexpr Real healthLimit = 0.7f;
	if (!combatVictim(source) || bodyHealthFraction(source) >= healthLimit || radius < 0.0f || !std::isfinite(radius))
		return FALSE;

	SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(source.getPosition(), radius, FROM_CENTER_2D,
		nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(nearby);
	Int enemyBalance = 0;
	for (const Object* object = nearby->first(); object; object = nearby->next())
	{
		if (object->isEffectivelyDead())
			continue;

		const Relationship relationship = source.getRelationship(object);
		if (relationship == ALLIES)
			--enemyBalance;
		else if (relationship == ENEMIES && !object->isKindOf(KINDOF_BANNER) && object->getExperienceTracker()->getRank() <= 1)
			++enemyBalance;
	}
	return enemyBalance > 0;
}

Bool canCallReinforcements(const Player& player)
{
	constexpr UnsignedInt minimumCash = 1000;
	if (player.getMoney()->countMoney() <= minimumCash)
		return FALSE;
	const Int capacity = player.getCommandPointsTotal();
	const Int used = player.getCommandPointsUsed();
	return capacity > 0 && static_cast<Int64>(used) * 4 < static_cast<Int64>(capacity) * 3;
}

UpdateSleepTime updateStancePolicy(Object& source, const Player& player, const CommandButton& button, Int policyStance)
{
	using namespace AttributeModifierRules;
	if (policyStance == STANCE_HOLD_GROUND)
		return UPDATE_SLEEP_FOREVER;

	const StancesBehavior* stances = StancesBehavior::find(&source);
	if (!stances || button.getCommandType() != GUI_COMMAND_SET_STANCE || button.getStances().empty() ||
		(button.getRequiredRank() > 0 && source.getExperienceTracker()->getRank() < button.getRequiredRank()) ||
		(BitIsSet(button.getOptions(), NEED_UPGRADE) && !HeroRoster::buttonUpgradesMet(&button, &player, &source)) ||
		(policyStance == STANCE_AGGRESSIVE && stances->getStance() == STANCE_AGGRESSIVE))
		return retailPolicyPoll;

	constexpr Real battleHealthLimit = 0.35f;
	const Bool battle = combatHealthFraction(source) <= battleHealthLimit;
	if ((policyStance == STANCE_BATTLE) != battle || !button.isModelConditionAllowed(&source) ||
		!button.isValidContainerForCommand(&source) || !rollRetailPolicyActivation(player))
		return retailPolicyPoll;

	source.doCommandButton(&button, CMD_FROM_AI);
	return retailPolicyCooldown;
}

Real specialPowerSearchRange(const Object& source, const SpecialPowerTemplate& power, Real authoredRange)
{
	if (authoredRange > 0.0f)
		return authoredRange;
	for (BehaviorModule** mod = source.getBehaviorModules(); *mod; ++mod)
	{
		const auto* update = (*mod)->getSpecialPowerUpdateInterface();
		if (!update || !update->isSpecialAbility())
			continue;
		const Real range = static_cast<const SpecialAbilityUpdate*>(update)->getStartAbilityRangeFor(&power);
		if (range > 0.0f)
			return range;
	}
	return 0.0f;
}

Bool holdsBackSlowThrow(Object& source, const SpecialPowerTemplate& power, CombatPowerTargets targets)
{
	AbilityRules::CombatThrow slowThrow;
	slowThrow.heroTargets = targets == CombatPowerTargets::EnemyHeroes;
	slowThrow.hero = source.isKindOf(KINDOF_HERO);
	slowThrow.aimsAtVisibleObject = power.getSpecialPowerType() == SPECIAL_AT_VISIBLE_OBJECT;
	for (BehaviorModule** mod = source.getBehaviorModules(); *mod; ++mod)
	{
		const auto* update = (*mod)->getSpecialPowerUpdateInterface();
		if (update && update->isSpecialAbility())
			slowThrow.unpackMilliseconds = std::max(slowThrow.unpackMilliseconds,
				static_cast<const SpecialAbilityUpdate*>(update)->getUnpackMillisecondsFor(&power));
	}
	const auto* autoAbility = AutoAbilityBehavior::find(&source, &power);
	slowThrow.startsActive = autoAbility && autoAbility->startsActive();
	return AbilityRules::holdsBackSlowThrow(slowThrow);
}

struct PowerScan
{
	Object& source;
	Player& player;
	const CommandButton& button;
	const SpecialPowerTemplate& power;
	const SpecialPowerModuleInterface& module;
	const AISpecialPowerUpdateModuleData& data;
	Bool book = FALSE;
	Bool heal = FALSE;
	Bool repair = FALSE;
	Bool allyBattle = FALSE;
	Bool allyEconomy = FALSE;
	Bool enemyStructure = FALSE;
	Bool enemyArmy = FALSE;
	Bool enemyTypeKiller = FALSE;
	Bool rangedKiller = FALSE;
	Bool reveal = FALSE;
	Bool captureCreep = FALSE;
	Bool objectTarget = FALSE;
	Bool positionTarget = FALSE;
	Real range = 0.0f;
	Object* best = nullptr;
	ObjectShroudStatus bestShroud = OBJECTSHROUD_INVALID;
	Real bestScore = 0.0f;
	std::vector<ObjectID>* validated = nullptr;

	Bool limitedByRange() const { return (!book || captureCreep) && range > 0.0f; }

	Bool isInRange(const Object& target) const
	{
		if (rangedKiller)
			return AbilityRules::inRangedKillerWindow(ThePartitionManager->getDistanceSquared(&source, &target, FROM_CENTER_2D), range);
		return !limitedByRange() || &target == &source ||
			!(ThePartitionManager->getDistanceSquared(&source, &target, FROM_CENTER_2D) > range * range);
	}

	AbilityRules::RangedKillerTarget rangedTarget(const Object& target) const
	{
		return {bodyHealthFraction(target), ThePartitionManager->getDistanceSquared(&source, &target, FROM_CENTER_2D),
			static_cast<unsigned int>(target.getID())};
	}

	Bool prefersBestOver(const Object& target, Real score) const
	{
		if (!best)
			return FALSE;
		if (rangedKiller)
			return !AbilityRules::preferredByRangedKiller(rangedTarget(target), rangedTarget(*best));
		return score < bestScore || (score == bestScore && target.getID() > best->getID());
	}
};

void scanTarget(PowerScan& scan, Object* target)
{
	if (!powerScanSees(*target, scan.heal))
		return;
	const Relationship relationship = scan.source.getRelationship(target);
	const auto shroud = target->getShroudedStatus(scan.player.getPlayerIndex());
	if (shroud != OBJECTSHROUD_CLEAR && shroud != OBJECTSHROUD_PARTIAL_CLEAR)
		return;
	if (relationship == ENEMIES && target->testStatus(OBJECT_STATUS_STEALTHED) && !target->testStatus(OBJECT_STATUS_DETECTED))
		return;
	const Bool building = target->isKindOf(KINDOF_STRUCTURE);
	AIUpdateInterface* ai = target->getAI();
	Real score = 0.0f;
	if (scan.enemyTypeKiller || scan.rangedKiller)
	{
		if (relationship == ENEMIES && (target->isKindOf(KINDOF_HERO) || target->isKindOf(KINDOF_MONSTER) ||
			target->isKindOf(KINDOF_BIG_MONSTER) || target->isKindOf(KINDOF_CREATE_A_HERO)) &&
			(!scan.rangedKiller || scan.module.isValidPowerTarget(target)))
			score = 2.0f - bodyHealthFraction(*target);
	}
	else if (scan.captureCreep)
	{
		if (building && relationship == ENEMIES && !target->getControllingPlayer()->isPlayableSide() &&
			scan.module.isValidPowerTarget(target))
			score = 1.0f;
	}
	else if (relationship == ALLIES)
	{
		if ((scan.heal && !building) || (scan.repair && building))
		{
			const auto* body = target->getBodyModule();
			if (body->getMaxHealth() > 0.0f)
				score = 1.0f - body->getHealth() / body->getMaxHealth() - 0.25f;
		}
		else if (scan.allyBattle && !building && ai)
		{
			const auto* horde = static_cast<const HordeAIUpdate*>(target->findUpdateModule(NAMEKEY("HordeAIUpdate")));
			if (ai->isAttacking() || (horde && horde->isEngaging()))
				score = 1.0f + target->getTemplate()->getThreatValue();
		}
		else if (scan.allyEconomy && target->isKindOf(KINDOF_ECONOMY_STRUCTURE))
			score = 1.0f;
	}
	else if (relationship == ENEMIES &&
		((building && (scan.enemyStructure || scan.reveal)) || (!building && scan.enemyArmy)))
	{
		score = 1.0f + target->getTemplate()->getThreatValue();
	}
	if (score <= 0.0f || !scan.isInRange(*target))
		return;
	if (scan.prefersBestOver(*target, score))
		return;
	if (scan.validated)
		scan.validated->push_back(target->getID());
	const Coord3D* location = scan.positionTarget ? target->getPosition() : nullptr;
	if (!scan.button.isValidToUseOn(&scan.source, scan.objectTarget ? target : nullptr, location, CMD_FROM_AI) ||
		!scan.power.isValidRetailTarget(&scan.source, scan.objectTarget ? target : nullptr, location, CMD_FROM_AI))
		return;
	if (scan.data.m_spellMakesAStructure && scan.positionTarget && target->isKindOf(KINDOF_IMMOBILE))
		return;
	scan.best = target;
	scan.bestShroud = shroud;
	scan.bestScore = score;
}

void walkPowerTargets(PowerScan& scan)
{
	for (Object* target = TheGameLogic->getFirstObject(); target; target = target->getNextObject())
		scanTarget(scan, target);
}

[[noreturn]] void stopPowerScanVerify(const char* kind, const Object& source, ObjectID target)
{
	std::fprintf(stderr, "POWER SCAN VERIFY MISMATCH %s frame=%u source=%u target=%u\n", kind,
		TheGameLogic->getFrame(), static_cast<unsigned>(source.getID()), static_cast<unsigned>(target));
	std::fflush(stderr);
	RELEASE_CRASH("POWER SCAN VERIFY MISMATCH");
	std::abort();
}

void verifyPowerScan(const PowerScan& scan, const std::vector<Object*>& candidates,
	const std::vector<ObjectID>& validated, PowerScan walk)
{
	const Int playerIndex = scan.player.getPlayerIndex();
	for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (!powerScanSees(*object, scan.heal))
			continue;
		if (scan.isInRange(*object) && std::find(candidates.begin(), candidates.end(), object) == candidates.end())
			stopPowerScanVerify("missing", scan.source, object->getID());
		PartitionData* partition = object->friend_getPartitionData();
		if (partition && !object->isKindOf(KINDOF_ALWAYS_VISIBLE) && partition->isShroudInvalid(playerIndex))
			stopPowerScanVerify("shroud", scan.source, object->getID());
	}

	std::vector<ObjectID> walkValidated;
	walk.validated = &walkValidated;
	walkPowerTargets(walk);
	const ObjectID chosen = scan.best ? scan.best->getID() : INVALID_ID;
	const ObjectID walked = walk.best ? walk.best->getID() : INVALID_ID;
	if (chosen != walked || scan.bestShroud != walk.bestShroud ||
		std::memcmp(&scan.bestScore, &walk.bestScore, sizeof(Real)) != 0 || validated != walkValidated)
		stopPowerScanVerify("choice", scan.source, walked);
}

void runPowerScan(PowerScan& scan)
{
	if (!scan.limitedByRange() || !std::isfinite(scan.range) ||
		!ThePartitionManager->isOnPartitionGrid(*scan.source.getPosition()))
	{
		RetailLogicBenchmark::count(RetailLogicBenchmark::Counter::PowerScanWalks);
		for (Object* target = TheGameLogic->getFirstObject(); target; target = target->getNextObject())
		{
			RetailLogicBenchmark::count(RetailLogicBenchmark::Counter::PowerScanObjects);
			scanTarget(scan, target);
		}
		return;
	}

	ThePartitionManager->flushShroud(scan.player.getPlayerIndex(), scan.heal);
	static std::vector<Object*> candidates;
	ThePartitionManager->gatherPowerScanCandidates(scan.source, scan.range, candidates);
	RetailLogicBenchmark::count(RetailLogicBenchmark::Counter::PowerScanQueries);
	RetailLogicBenchmark::count(RetailLogicBenchmark::Counter::PowerScanCandidates,
		static_cast<std::uint32_t>(candidates.size()));

	const Bool verify = RetailTestSwitches::verifyPowerScan();
	const PowerScan untouched = scan;
	std::vector<ObjectID> validated;
	if (verify)
		scan.validated = &validated;
	for (Object* target : candidates)
		scanTarget(scan, target);
	if (verify)
		verifyPowerScan(scan, candidates, validated, untouched);
}

UnsignedInt lastEnemyHitFrame(const Object& unit)
{
	const HordeContain* horde = HordeContain::get(&unit);
	return std::max(unit.getBodyModule()->getLastEnemyHitFrame(), horde ? horde->getLastEnemyHitFrame() : 0u);
}

Bool isFighting(const Object& unit)
{
	const AIUpdateInterface& ai = *unit.getAI();
	const auto* horde = dynamic_cast<const HordeAIUpdate*>(&ai);
	return ai.isAttacking() || (horde && (horde->isEngaging() || horde->getAttackTarget()));
}

Object* selectHelpSpellTarget(const Object& source, const Player& player, const CommandButton& button, const SpecialPowerTemplate& power)
{
	std::vector<Object*> objects;
	std::vector<HelpSpellRules::Unit> units;
	for (Object* unit = TheGameLogic->getFirstObject(); unit; unit = unit->getNextObject())
	{
		if (unit->getControllingPlayer() != &player || !powerScanSees(*unit, FALSE) || !unit->getAI() ||
			unit->isKindOf(KINDOF_STRUCTURE) || unit->isKindOf(KINDOF_DOZER))
			continue;
		const Coord3D& position = *unit->getPosition();
		objects.push_back(unit);
		units.push_back({static_cast<unsigned int>(unit->getID()), player.getPlayerIndex(), position.x, position.y, isFighting(*unit) != FALSE, lastEnemyHitFrame(*unit)});
	}
	const int chosen = HelpSpellRules::chooseTarget(units, player.getPlayerIndex(), TheGameLogic->getFrame());
	if (chosen < 0)
		return nullptr;
	const Coord3D* location = objects[chosen]->getPosition();
	return button.isValidToUseOn(&source, nullptr, location, CMD_FROM_AI) &&
		power.isValidRetailTarget(&source, nullptr, location, CMD_FROM_AI) ? objects[chosen] : nullptr;
}

Bool castsMeasuredHelpSpell(const Object& source, const AISpecialPowerUpdateModuleData& data)
{
	if (!source.isKindOf(KINDOF_SPELL_BOOK) || !TheRetailCommandCatalog || data.m_specialPowerAIType < 0 ||
		std::string_view(specialPowerAITypes[data.m_specialPowerAIType]) != "AI_SPELLBOOK_ASSIST_BATTLE_BUFF")
		return FALSE;
	const CommandButton* button = TheRetailCommandCatalog->findCommandButton(data.m_commandButtonName);
	const SpecialPowerTemplate* power = button ? button->getSpecialPowerTemplate() : nullptr;
	return power && power->getName() == HelpSpellRules::MEASURED_POWER;
}

void tracePowerTarget(const Object& source, const SpecialPowerTemplate& power, const Object& target, ObjectShroudStatus shroud)
{
	static const Bool trace = std::getenv("GENERALSX_SKIRMISH_AI_TRACE") != nullptr;
	if (trace)
	{
		std::fprintf(stderr, "AI_TARGET\t%u\t%d\t%s\t%d\t%d\t%d\n", TheGameLogic->getFrame(),
			source.getControllingPlayer()->getPlayerIndex(), power.getName().str(), source.getID(), target.getID(), shroud);
		std::fflush(stderr);
	}
}

Object* selectCombatPowerTarget(const Object& source, const Player& player, const CommandButton& button,
	const SpecialPowerTemplate& power, const SpecialPowerModuleInterface& module, CombatPowerTargets targets, Real range)
{
	if (!(range > 0.0f) || !std::isfinite(range))
		return nullptr;

	SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(&source, range, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(nearby);
	std::vector<Object*> candidates;
	for (Object* target = nearby->first(); target; target = nearby->next())
	{
		if (target->isEffectivelyDead() || target->getContainedBy() || target->isKindOf(KINDOF_INERT) ||
			source.getRelationship(target) != ENEMIES ||
			(targets == CombatPowerTargets::EnemyHeroes && !target->isKindOf(KINDOF_HERO) && !target->isKindOf(KINDOF_CREATE_A_HERO)))
			continue;
		candidates.push_back(target);
	}
	std::sort(candidates.begin(), candidates.end(), [](const Object* left, const Object* right) {
		return left->getID() < right->getID();
	});

	Object* best = nullptr;
	Real bestHealth = 0.0f;
	for (Object* target : candidates)
	{
		const auto shroud = target->getShroudedStatus(player.getPlayerIndex());
		if ((shroud != OBJECTSHROUD_CLEAR && shroud != OBJECTSHROUD_PARTIAL_CLEAR) ||
			(target->testStatus(OBJECT_STATUS_STEALTHED) && !target->testStatus(OBJECT_STATUS_DETECTED)))
			continue;
		const Real health = bodyHealthFraction(*target);
		if ((best && health >= bestHealth) || !module.isValidPowerTarget(target) ||
			!button.isValidToUseOn(&source, target, target->getPosition(), CMD_FROM_AI) ||
			!power.isValidRetailTarget(&source, target, nullptr, CMD_FROM_AI))
			continue;
		best = target;
		bestHealth = health;
	}
	return best;
}

Object* selectDominateTarget(const Object& source, const Player& player, Real range, Bool troll)
{
	if (!(range > 0.0f) || !std::isfinite(range))
		return nullptr;

	SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(&source, range, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(nearby);
	Int targetsInRange = 0;
	Int highestCost = 0;
	Real bestDistance = 0.0f;
	Object* best = nullptr;
	for (Object* candidate = nearby->first(); candidate; candidate = nearby->next())
	{
		if (candidate->isEffectivelyDead() || candidate->getContainedBy() || source.getRelationship(candidate) == ALLIES)
			continue;
		const auto shroud = candidate->getShroudedStatus(player.getPlayerIndex());
		if ((shroud != OBJECTSHROUD_CLEAR && shroud != OBJECTSHROUD_PARTIAL_CLEAR) ||
			(candidate->testStatus(OBJECT_STATUS_STEALTHED) && !candidate->testStatus(OBJECT_STATUS_DETECTED)))
			continue;
		++targetsInRange;

		const Bool suitableKind = troll ? candidate->isKindOf(KINDOF_TROLL)
			: !candidate->isKindOf(KINDOF_DOZER) && !candidate->isKindOf(KINDOF_HERO) &&
				!candidate->isKindOf(KINDOF_STRUCTURE) && !candidate->isKindOf(KINDOF_ARMY_OF_DEAD) &&
				!candidate->isKindOf(KINDOF_MOVE_ONLY);
		constexpr Real minimumHealth = 0.5f;
		const Int cost = candidate->getTemplate()->getRotWKObjectData().commandPoints;
		if (!suitableKind || bodyHealthFraction(*candidate) <= minimumHealth || cost <= 0)
			continue;
		const Real distance = ThePartitionManager->getDistanceSquared(&source, candidate, FROM_CENTER_2D);
		if (cost > highestCost || (cost == highestCost && best &&
			(distance < bestDistance || (distance == bestDistance && candidate->getID() < best->getID()))))
		{
			best = candidate;
			highestCost = cost;
			bestDistance = distance;
		}
	}
	constexpr Int minimumNearbyTargets = 2;
	return targetsInRange >= minimumNearbyTargets ? best : nullptr;
}

Bool isTameBeast(const Object& candidate)
{
	const std::vector<AsciiString>& names = TheAI->getAiData()->m_tameBeastTemplates;
	return std::find(names.begin(), names.end(), candidate.getTemplate()->getName()) != names.end();
}

Object* selectTameTarget(const Object& source, Real range)
{
	if (!(range > 0.0f) || !std::isfinite(range))
		return nullptr;

	SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(&source, range, FROM_CENTER_2D,
		nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(nearby);
	Int nearbyCount = 0;
	Int bestCost = 0;
	Real bestDistance = 0.0f;
	Object* best = nullptr;
	for (Object* candidate = nearby->first(); candidate; candidate = nearby->next())
	{
		if (candidate->isEffectivelyDead() || candidate->getContainedBy() || source.getRelationship(candidate) == ALLIES)
			continue;
		++nearbyCount;
		constexpr Real minimumHealth = 0.5f;
		const Int cost = candidate->getTemplate()->friend_getBuildCost();
		if (cost <= 0 || cost < bestCost || bodyHealthFraction(*candidate) <= minimumHealth ||
			!isTameBeast(*candidate))
			continue;
		const Real distance = ThePartitionManager->getDistanceSquared(&source, candidate, FROM_CENTER_2D);
		if (!best || cost > bestCost || distance < bestDistance ||
			(distance == bestDistance && candidate->getID() < best->getID()))
		{
			best = candidate;
			bestCost = cost;
			bestDistance = distance;
		}
	}
	constexpr Int minimumNearbyTargets = 2;
	return nearbyCount >= minimumNearbyTargets ? best : nullptr;
}

Bool canSummonAt(const Object& source, const CommandButton& button, const SpecialPowerTemplate& power,
	const AISpecialPowerUpdateModuleData& data, const Coord3D& location)
{
	if (!button.isValidToUseOn(&source, nullptr, &location, CMD_FROM_AI) ||
		!power.isValidRetailTarget(&source, nullptr, &location, CMD_FROM_AI))
		return FALSE;
	if (data.m_spellMakesAStructure)
	{
		constexpr Real structureClearance = 150.0f;
		SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(&location, structureClearance, FROM_CENTER_2D);
		MemoryPoolObjectHolder hold(nearby);
		for (const Object* object = nearby->first(); object; object = nearby->next())
			if (!object->isEffectivelyDead() && object->isKindOf(KINDOF_STRUCTURE))
				return FALSE;
	}
	return TRUE;
}

std::array<Coord3D, 4> diagonalPowerLocations(const Object& source, Real radius)
{
	const Real offset = radius / WWMath::Sqrt(2.0f);
	const Coord3D& center = *source.getPosition();
	return {{
		{center.x + offset, center.y + offset, center.z},
		{center.x - offset, center.y + offset, center.z},
		{center.x - offset, center.y - offset, center.z},
		{center.x + offset, center.y - offset, center.z}
	}};
}

struct PowerClusterFilter
{
	Relationship relationship;
	std::optional<KindOfType> requiredKind;
	Bool includeHordeMembers = FALSE;
};

Int countPowerTargets(const Object& source, const Player& player, const Coord3D& center, Real radius,
	const PowerClusterFilter& filter)
{
	SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(&center, radius, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(nearby);
	Int count = 0;
	for (const Object* object = nearby->first(); object; object = nearby->next())
	{
		const Object* container = object->getContainedBy();
		if (source.getRelationship(object) != filter.relationship || object->isEffectivelyDead() ||
			(container && (!filter.includeHordeMembers || !container->isKindOf(KINDOF_HORDE))) || object->isKindOf(KINDOF_INERT) ||
			(filter.requiredKind && !object->isKindOf(*filter.requiredKind)))
			continue;
		if (filter.relationship == ALLIES)
		{
			++count;
			continue;
		}
		if (object->testStatus(OBJECT_STATUS_STEALTHED) && !object->testStatus(OBJECT_STATUS_DETECTED))
			continue;
		const auto shroud = object->getShroudedStatus(player.getPlayerIndex());
		if (shroud == OBJECTSHROUD_CLEAR || shroud == OBJECTSHROUD_PARTIAL_CLEAR)
			++count;
	}
	return count;
}

Bool canCastPolicyAtPosition(const Object& source, const CommandButton& button, const SpecialPowerTemplate& power,
	const Coord3D& location)
{
	if (!button.isMountStateAllowed(&source) ||
		(button.getRequiredRank() > 0 && source.getExperienceTracker()->getRank() < button.getRequiredRank()))
		return FALSE;
	return power.isValidRetailTarget(&source, nullptr, &location, CMD_FROM_AI) &&
		(BitIsSet(button.getOptions(), COMMAND_OPTION_NEED_OBJECT_TARGET) ||
			button.isValidToUseOn(&source, nullptr, &location, CMD_FROM_AI));
}

std::optional<Coord3D> selectWizardBlastLocation(const Object& source, const Player& player, const CommandButton& button,
	const SpecialPowerTemplate& power, Real radius)
{
	if (!(radius >= 0.0f) || !std::isfinite(radius))
		return std::nullopt;
	constexpr Real emergencyHealth = 0.3f;
	constexpr Int minimumEnemies = 21;
	Int bestCount = bodyHealthFraction(source) < emergencyHealth ? 0 : minimumEnemies - 1;
	std::optional<Coord3D> best;
	for (const Coord3D& location : diagonalPowerLocations(source, radius))
	{
		const Int count = countPowerTargets(source, player, location, radius, {ENEMIES, std::nullopt, TRUE});
		if (count > bestCount)
		{
			bestCount = count;
			best = location;
		}
	}
	return best && canCastPolicyAtPosition(source, button, power, *best) ? best : std::nullopt;
}

std::optional<Coord3D> findSummonLocation(const Object& source, const CommandButton& button, const SpecialPowerTemplate& power,
	const AISpecialPowerUpdateModuleData& data, const Coord3D& location)
{
	if (canSummonAt(source, button, power, data, location))
		return location;
	if (!data.m_randomizeTargetLocation)
		return std::nullopt;

	const Real dx = GameLogicRandomValueReal(-1.0f, 1.0f);
	const Real dy = GameLogicRandomValueReal(-1.0f, 1.0f);
	const Real length = WWMath::Sqrt(dx * dx + dy * dy);
	if (length <= 0.0f)
		return std::nullopt;

	constexpr Real retryStep = 15.0f;
	constexpr Real retryDistance = 150.0f;
	for (Real distance = retryStep; distance <= retryDistance; distance += retryStep)
	{
		const Coord3D shifted{location.x + dx / length * distance, location.y + dy / length * distance, location.z};
		if (canSummonAt(source, button, power, data, shifted))
			return shifted;
	}
	return std::nullopt;
}

const Object* nearestPowerEnemy(const Object& source, Real range)
{
	if (!(range > 0.0f) || !std::isfinite(range))
		return nullptr;

	SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(&source, range, FROM_CENTER_2D,
		nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(nearby);
	const Object* closest = nullptr;
	Real bestDistance = range * range;
	for (const Object* object = nearby->first(); object; object = nearby->next())
	{
		if (object->isEffectivelyDead() || source.getRelationship(object) != ENEMIES)
			continue;
		const Real distance = ThePartitionManager->getDistanceSquared(&source, object, FROM_CENTER_2D);
		if (distance > bestDistance)
			break;
		if (!closest || distance < bestDistance || object->getID() < closest->getID())
		{
			closest = object;
			bestDistance = distance;
		}
	}
	return closest;
}

const Object* selectAttackHealTarget(const Object& source, const Team& team, Real radius, Real range, Int& request)
{
	if (!(radius > 0.0f) || !std::isfinite(radius))
		return nullptr;

	Coord3D wounded;
	request = team.findHealRequest(wounded);
	if (request < 0)
		return nullptr;

	constexpr Real attackRadiusFactor = 0.8f;
	constexpr Real minorAxisWeight = 0.25f;
	const Coord3D delta = wounded - *source.getPosition();
	const Real x = std::abs(delta.x);
	const Real y = std::abs(delta.y);
	const Real z = std::abs(delta.z);
	const Real horizontal = std::max(x, y) + std::min(x, y) * minorAxisWeight;
	const Real distance = std::max(horizontal, z) + std::min(horizontal, z) * minorAxisWeight;
	if (distance >= radius * attackRadiusFactor)
		return nullptr;
	return nearestPowerEnemy(source, range);
}

std::optional<Coord3D> selectBattleFreezeLocation(const Object& source, Real range)
{
	if (!(range > 0.0f) || !std::isfinite(range))
		return std::nullopt;

	constexpr Int sectorsPerAxis = 3;
	const Real sectorWidth = WWMath::Floor(range * (2.0f / sectorsPerAxis));
	if (sectorWidth < 1.0f)
		return std::nullopt;
	const Coord3D& center = *source.getPosition();
	const Coord3D origin{center.x - range, center.y - range, center.z};
	struct Sector
	{
		Int64 alliedCost = 0;
		Int64 enemyCost = 0;
	};
	std::array<Sector, sectorsPerAxis * sectorsPerAxis> sectors{};
	Int64 alliedCost = 0;
	Int64 enemyCost = 0;
	Real alliedHealth = 0.0f;

	SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(&center, range, FROM_CENTER_2D,
		nullptr, ITER_SORTED_BY_ID);
	MemoryPoolObjectHolder hold(nearby);
	for (const Object* object = nearby->first(); object; object = nearby->next())
	{
		if (object->isEffectivelyDead() || object->isKindOf(KINDOF_STRUCTURE) || object->isKindOf(KINDOF_IGNORES_SELECT_ALL) ||
			!(object->isKindOf(KINDOF_CAN_ATTACK) || object->isKindOf(KINDOF_HERO)))
			continue;

		const Relationship relationship = source.getRelationship(object);
		if (relationship == NEUTRAL)
			continue;

		const Coord3D delta = *object->getPosition() - origin;
		constexpr Real lastSector = static_cast<Real>(sectorsPerAxis - 1);
		const Int x = static_cast<Int>(std::clamp(delta.x / sectorWidth, 0.0f, lastSector));
		const Int y = static_cast<Int>(std::clamp(delta.y / sectorWidth, 0.0f, lastSector));
		Sector& sector = sectors[x * sectorsPerAxis + y];
		const Int cost = object->getTemplate()->friend_getBuildCost();
		const Int aggregateCost = object->isKindOf(KINDOF_SUPPORT) ? cost / 2 : cost;
		if (relationship == ALLIES)
		{
			sector.alliedCost += cost;
			alliedCost += aggregateCost;
			alliedHealth += bodyHealthFraction(*object);
		}
		else
		{
			sector.enemyCost += cost;
			enemyCost += aggregateCost;
		}
	}

	if (enemyCost <= 0 || (enemyCost <= alliedCost * 2 && !combatVictim(source)))
		return std::nullopt;

	Int bestSector = sectors.size() / 2;
	Int64 bestAdvantage = 0;
	for (Int i = 0; i < static_cast<Int>(sectors.size()); ++i)
	{
		const Int64 advantage = sectors[i].enemyCost - sectors[i].alliedCost;
		if (advantage > bestAdvantage)
		{
			bestSector = i;
			bestAdvantage = advantage;
		}
	}

	if (sectors[bestSector].enemyCost < sectors[bestSector].alliedCost * 2)
	{
		constexpr Real alliedHealthLimit = 0.65f;
		if (alliedHealth >= alliedHealthLimit)
			return std::nullopt;

		Int64 highestCost = 0;
		bestSector = sectors.size() / 2;
		for (Int i = 0; i < static_cast<Int>(sectors.size()); ++i)
		{
			const Int64 totalCost = sectors[i].enemyCost + sectors[i].alliedCost;
			if (totalCost > highestCost)
			{
				bestSector = i;
				highestCost = totalCost;
			}
		}
	}

	return Coord3D{origin.x + (bestSector / sectorsPerAxis) * range,
		origin.y + (bestSector % sectorsPerAxis) * range, origin.z};
}

std::optional<Coord3D> selectClusterLocation(const Object& source, const Player& player, const CommandButton& button,
	const SpecialPowerTemplate& power, const AISpecialPowerUpdateModuleData& data, Real range, Int minimumTargets,
	const PowerClusterFilter& filter)
{
	if (!(range >= 0.0f) || !std::isfinite(range))
		return std::nullopt;
	Int bestCount = minimumTargets - 1;
	std::optional<Coord3D> best;
	for (const Coord3D& location : diagonalPowerLocations(source, range))
	{
		const Int count = countPowerTargets(source, player, location, range, filter);
		if (count > bestCount)
		{
			if (const auto validLocation = findSummonLocation(source, button, power, data, location))
			{
				best = validLocation;
				bestCount = count;
			}
		}
	}
	return best;
}

std::optional<Coord3D> selectAreaBuffLocation(const Object& source, const Player& player, const CommandButton& button,
	const SpecialPowerTemplate& power, const AISpecialPowerUpdateModuleData& data)
{
	const Real range = specialPowerSearchRange(source, power, data.m_specialPowerRange);
	if (!(range > 0.0f) || !std::isfinite(range))
		return std::nullopt;

	SimpleObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(source.getPosition(), range, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(nearby);
	Int allies = 0;
	const Object* nearest = nullptr;
	Real nearestDistance = 0.0f;
	for (const Object* candidate = nearby->first(); candidate; candidate = nearby->next())
	{
		if (candidate->isEffectivelyDead() || candidate->isKindOf(KINDOF_STRUCTURE) ||
			candidate->isKindOf(KINDOF_IGNORES_SELECT_ALL) ||
			(!candidate->isKindOf(KINDOF_CAN_ATTACK) && !candidate->isKindOf(KINDOF_HERO)))
			continue;
		const auto relationship = source.getRelationship(candidate);
		if (relationship == ALLIES)
		{
			++allies;
			continue;
		}
		if (relationship != ENEMIES || (candidate->testStatus(OBJECT_STATUS_STEALTHED) &&
			!candidate->testStatus(OBJECT_STATUS_DETECTED)))
			continue;
		const auto shroud = candidate->getShroudedStatus(player.getPlayerIndex());
		if (shroud != OBJECTSHROUD_CLEAR && shroud != OBJECTSHROUD_PARTIAL_CLEAR)
			continue;
		const Real distance = ThePartitionManager->getDistanceSquared(&source, candidate, FROM_CENTER_2D);
		if (!nearest || distance < nearestDistance || (distance == nearestDistance && candidate->getID() < nearest->getID()))
		{
			nearest = candidate;
			nearestDistance = distance;
		}
	}

	constexpr Int minimumAllies = 2;
	constexpr Real minimumRangeFraction = 0.8f;
	const Real minimumRange = range * minimumRangeFraction;
	if (allies < minimumAllies || !nearest ||
		ThePartitionManager->getDistanceSquared(&source, nearest, FROM_CENTER_3D) < minimumRange * minimumRange)
		return std::nullopt;
	return findSummonLocation(source, button, power, data, *nearest->getPosition());
}

const Waypoint* playerStartWaypoint(Player& player)
{
	const Int index = player.getMpStartIndex();
	if (index < 0 || index >= MAX_PLAYER_COUNT)
		return nullptr;
	AsciiString name;
	name.format("Player_%d_Start", index + 1);
	return TheTerrainLogic->getWaypointByName(name);
}

std::optional<Coord3D> selectCitadelLocation(const Object& source, Player& player, const CommandButton& button,
	const SpecialPowerTemplate& power, const AISpecialPowerUpdateModuleData& data)
{
	const Player* enemy = player.getCurrentEnemy();
	if (!enemy || !enemy->isPlayerActive() || player.getRelationship(enemy->getDefaultTeam()) != ENEMIES)
		return std::nullopt;

	const Object* factory = nullptr;
	RetailLogicBenchmark::count(RetailLogicBenchmark::Counter::PowerScanWalks);
	for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		RetailLogicBenchmark::count(RetailLogicBenchmark::Counter::PowerScanObjects);
		if (object->getControllingPlayer() == enemy && object->isKindOf(KINDOF_DOZER_FACTORY) &&
			!object->isEffectivelyDead() && (!factory || object->getID() < factory->getID()))
			factory = object;
	}
	if (!factory)
		return std::nullopt;

	Coord3D base;
	if (!player.getAiBaseCenter(&base))
	{
		const auto* start = playerStartWaypoint(player);
		if (!start)
			return std::nullopt;
		base = *start->getLocation();
	}
	const Coord3D towardEnemy = *factory->getPosition() - base;
	const Real along = GameLogicRandomValueReal(0.0f, 1.0f);
	const Real across = GameLogicRandomValueReal(-1.0f, 1.0f);
	const Coord3D location{
		base.x + towardEnemy.x * along + towardEnemy.y * across,
		base.y + towardEnemy.y * along - towardEnemy.x * across,
		base.z + towardEnemy.z * along
	};
	return findSummonLocation(source, button, power, data, location);
}

void scoutWithPower(Object& source, const CommandButton& button, const SpecialPowerTemplate& power, Real range)
{
	constexpr Int samplesPerAxis = 16;
	Player* player = source.getControllingPlayer();
	const Coord3D& origin = *source.getPosition();
	const Real castRange = power.getMaxCastRange();
	if (power.hasRetailFlag(SpecialPowerTemplate::RETAIL_LIMIT_DISTANCE) && castRange > 0.0f)
		range = range > 0.0f ? std::min(range, castRange) : castRange;

	Region3D search;
	TheTerrainLogic->getExtent(&search);
	if (range > 0.0f)
	{
		search.lo.x = std::max(search.lo.x, origin.x - range);
		search.lo.y = std::max(search.lo.y, origin.y - range);
		search.hi.x = std::min(search.hi.x, origin.x + range);
		search.hi.y = std::min(search.hi.y, origin.y + range);
	}
	if (search.width() <= 0.0f || search.height() <= 0.0f)
		return;

	const Waypoint* ownStart = playerStartWaypoint(*player);
	const Coord3D& from = ownStart && range <= 0.0f ? *ownStart->getLocation() : origin;

	for (const auto desired : {CELLSHROUD_SHROUDED, CELLSHROUD_FOGGED})
	{
		const auto tryPosition = [&](Coord3D position) {
			if (!search.containsWithin(position.asCoord2D()) ||
				(range > 0.0f && ThePartitionManager->getDistanceSquared(&source, &position, FROM_CENTER_2D) > range * range) ||
				ThePartitionManager->getShroudStatusForPlayer(player->getPlayerIndex(), &position) != desired)
				return FALSE;
			position.z = TheTerrainLogic->getGroundHeight(position.x, position.y);
			if (!button.isValidToUseOn(&source, nullptr, &position, CMD_FROM_AI) ||
				!power.isValidRetailTarget(&source, nullptr, &position, CMD_FROM_AI))
				return FALSE;
			if (!AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
				return TRUE;

			static const Bool trace = std::getenv("GENERALSX_SKIRMISH_AI_TRACE") != nullptr;
			if (trace)
			{
				std::fprintf(stderr, "AI_SCOUT\t%u\t%d\t%s\t%a\t%a\t%d\n", TheGameLogic->getFrame(),
					player->getPlayerIndex(), power.getName().str(), position.x, position.y, desired);
				std::fflush(stderr);
			}
			source.doSpecialPowerAtLocation(&power, &position, INVALID_ANGLE, button.getOptions());
			return TRUE;
		};

		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player* opponent = ThePlayerList->getNthPlayer(i);
			if (!opponent || !opponent->isPlayableSide() || !opponent->isPlayerActive() ||
				player->getRelationship(opponent->getDefaultTeam()) != ENEMIES)
				continue;
			const Waypoint* start = playerStartWaypoint(*opponent);
			if (!start)
				continue;
			const Coord3D direction = *start->getLocation() - from;
			for (Int step = samplesPerAxis; step > 0; --step)
			{
				const Real fraction = INT_TO_REAL(step) / samplesPerAxis;
				if (tryPosition({from.x + direction.x * fraction, from.y + direction.y * fraction, 0.0f}))
					return;
			}
		}

		for (Int y = 0; y < samplesPerAxis; ++y)
			for (Int x = 0; x < samplesPerAxis; ++x)
				if (tryPosition({search.lo.x + search.width() * (INT_TO_REAL(x) + 0.5f) / samplesPerAxis,
					search.lo.y + search.height() * (INT_TO_REAL(y) + 0.5f) / samplesPerAxis, 0.0f}))
					return;
	}
}
}

void AISpecialPowerUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	UpdateModuleData::buildFieldParse(p);

	static const FieldParse fields[] =
	{
		{ "CommandButtonName", INI::parseAsciiString, nullptr, offsetof( AISpecialPowerUpdateModuleData, m_commandButtonName ) },
		{ "SpecialPowerAIType", parseSpecialPowerAIType, nullptr, offsetof( AISpecialPowerUpdateModuleData, m_specialPowerAIType ) },
		{ "SpecialPowerRadius", INI::parseReal, nullptr, offsetof( AISpecialPowerUpdateModuleData, m_specialPowerRadius ) },
		{ "SpecialPowerRange", INI::parseReal, nullptr, offsetof( AISpecialPowerUpdateModuleData, m_specialPowerRange ) },
		{ "RandomizeTargetLocation", INI::parseBool, nullptr, offsetof( AISpecialPowerUpdateModuleData, m_randomizeTargetLocation ) },
		{ "SpellMakesAStructure", INI::parseBool, nullptr, offsetof( AISpecialPowerUpdateModuleData, m_spellMakesAStructure ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

AISpecialPowerUpdate::AISpecialPowerUpdate(Thing* thing, const ModuleData* data)
	: UpdateModule(thing, data)
{
	const Int type = getAISpecialPowerUpdateModuleData()->m_specialPowerAIType;
	const std::string_view policy(type >= 0 ? specialPowerAITypes[type] : "");
	if (stancePolicy(policy) != AttributeModifierRules::STANCE_UNINITIALIZED ||
		combatPowerTargets(policy) != CombatPowerTargets::None || policy == "AI_SPECIAL_POWER_TARGETAOE_SUMMON" ||
		policy == "AI_SPECIAL_POWER_ELENDIL" || policy == "AI_SPECIAL_POWER_SOUL_FREEZE" ||
		policy == "AI_SPELLBOOK_CALLTHEHORDE" || policy == "AI_SPECIAL_POWER_ATTACK_HEAL_AOE" ||
		policy == "AI_SPELLBOOK_TREE_KILLER" || policy == "AI_SPECIAL_POWER_TAME_THE_BEAST" ||
		policy == "AI_SPECIAL_POWER_LEGOLAS_ARROWWIND")
		setWakeFrame(getObject(), retailPolicyCooldown);
	else if (policy == "AI_SPECIAL_POWER_TOGGLE_SIEGE")
		setWakeFrame(getObject(), UPDATE_SLEEP(AbilityRules::siegeToggleFirstCheckDelay(
			GameLogicRandomValue(0, AbilityRules::SIEGE_TOGGLE_FIRST_CHECK_SPREAD))));
}

AISpecialPowerUpdate::~AISpecialPowerUpdate() = default;

UpdateSleepTime AISpecialPowerUpdate::update()
{
	if (!castsMeasuredHelpSpell(*getObject(), *getAISpecialPowerUpdateModuleData()))
		return updatePolicy();
	const UnsignedInt frame = TheGameLogic->getFrame();
	const UpdateSleepTime nextLook = UPDATE_SLEEP(HelpSpellRules::framesToNextLook(frame));
	if (!HelpSpellRules::isLookFrame(frame))
		return nextLook;
	const UpdateSleepTime next = updatePolicy();
	return next == UPDATE_SLEEP(HelpSpellRules::RETRY_FRAMES) ? next : nextLook;
}

UpdateSleepTime AISpecialPowerUpdate::updatePolicy()
{
	PROFILER_SECTION_NAME("AISpecialPowerUpdate::update");
	Object* source = getObject();
	const UpdateSleepTime checkAgain = UPDATE_SLEEP(LOGICFRAMES_PER_SECOND * 2);
	Player* player = source->getControllingPlayer();
	if (!player || !player->isSkirmishAIPlayer() || !player->isPlayerActive() || !TheRetailCommandCatalog ||
		source->isDestroyed() || source->isDisabled() ||
		source->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || source->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
		return checkAgain;
	const Bool book = source->isKindOf(KINDOF_SPELL_BOOK) && source == player->getRetailSpellBook();
	if (source->isEffectivelyDead() && !book)
		return checkAgain;

	const auto* data = getAISpecialPowerUpdateModuleData();
	const CommandButton* button = TheRetailCommandCatalog->findCommandButton(data->m_commandButtonName);
	if (!button || data->m_specialPowerAIType < 0 || !isActiveCommand(*source, *button))
		return checkAgain;
	const std::string_view policy(specialPowerAITypes[data->m_specialPowerAIType]);
	const Int stance = stancePolicy(policy);
	if (stance != AttributeModifierRules::STANCE_UNINITIALIZED)
		return updateStancePolicy(*source, *player, *button, stance);

	const Bool siege = policy == "AI_SPECIAL_POWER_TOGGLE_SIEGE";
	const Bool weaponToggle = siege || policy == "AI_SPECIAL_POWER_TOGGLE_MELEE_AND_RANGE";
	const Bool formationButton = button->getCommandType() == GUI_COMMAND_HORDE_TOGGLE_FORMATION;
	if (weaponToggle && (formationButton || button->getCommandType() == GUI_COMMAND_TOGGLE_WEAPONSET))
	{
		const Object* victim = combatVictim(*source);
		if (!victim || !canToggleWeapon(*source, *victim, siege) || !button->canUseRetailToggle(source, -1))
			return retailPolicyPoll;
		if (const auto retry = toggleRetry(*source, *player, siege))
			return retry;
		if (formationButton)
		{
			auto* horde = const_cast<HordeContain*>(HordeContain::get(source));
			horde->setAlternateFormation(!horde->isAlternateFormation());
		}
		else
			source->doCommandButton(button, CMD_FROM_AI);
		return retailPolicyCooldown;
	}

	const Bool selfBuff = policy == "AI_SPECIAL_POWER_BASIC_SELF_BUFF";
	if (button->getCommandType() == GUI_COMMAND_WAKE_AUTO_PICKUP)
	{
		if (selfBuff && AutoPickUpUpdate::canScanFromButton(source, button))
			source->doCommandButton(button, CMD_FROM_AI);
		return checkAgain;
	}
	const SpecialPowerTemplate* power = button->getSpecialPowerTemplate();
	if (!power || RetailTestSwitches::disableAISpecialPowers() || TheRetailCommandCatalog->findPowerButton(source, power) != button)
		return checkAgain;
	const auto* module = source->getSpecialPowerModule(power);
	const UnsignedInt castOptions = button->isRetailPassive() ? button->getOptions() | COMMAND_OPTION_INTERNAL_AUTO : button->getOptions();
	const Bool targetAreaSummon = policy == "AI_SPECIAL_POWER_TARGETAOE_SUMMON";
	if (module && targetAreaSummon)
		orderSummonTowardVictim(*source, *module);
	if (!module || !AbilityRules::aiSpecialPowerReady(module->isReady(), module->isRetailCastAllowed(castOptions),
		TheSpecialPowerStore->canUseSpecialPower(source, power, castOptions),
		source->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY)))
		return checkAgain;

	if (weaponToggle || policy == "AI_SPECIAL_POWER_TOGGLE_MOUNTED")
	{
		if (weaponToggle)
		{
			const Object* victim = combatVictim(*source);
			if (!victim || !canToggleWeapon(*source, *victim, siege))
				return retailPolicyPoll;
		}
		else if (!shouldToggleMount(*source, *player))
			return retailPolicyPoll;

		const UnsignedInt options = button->getOptions();
		const Coord3D* location = BitIsSet(options, NEED_TARGET_POS) ? source->getPosition() : nullptr;
		if (!button->isValidToUseOn(source, nullptr, location, CMD_FROM_AI) ||
			!power->isValidRetailTarget(source, nullptr, location, CMD_FROM_AI))
			return retailPolicyPoll;
		if (const auto retry = toggleRetry(*source, *player, siege))
			return retry;
		if (location)
			source->doSpecialPowerAtLocation(power, location, INVALID_ANGLE, options);
		else
			source->doSpecialPower(power, options);
		return retailPolicyCooldown;
	}

	if (policy == "AI_SPECIAL_POWER_SELFAOEHEALHEROS")
	{
		const UnsignedInt options = button->getOptions();
		if (!button->isValidToUseOn(source, nullptr, nullptr, CMD_FROM_AI) ||
			!power->isValidRetailTarget(source, nullptr, nullptr, CMD_FROM_AI) ||
			GameLogicRandomValueReal(0.0f, 1.0f) <= 0.5f ||
			!shouldHealHeroes(*source, data->m_specialPowerRadius) || !AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
			return retailPolicyPoll;
		source->doSpecialPower(power, options);
		return retailPolicyCooldown;
	}

	const Bool combatFear = policy == "AI_SPECIAL_POWER_ELENDIL";
	const Bool reinforcements = policy == "AI_SPELLBOOK_CALLTHEHORDE";
	if (combatFear || reinforcements)
	{
		const UnsignedInt options = button->getOptions();
		const Bool eligible = combatFear ? shouldCastCombatFear(*source, data->m_specialPowerRadius) : canCallReinforcements(*player);
		if (!eligible ||
			!button->isValidToUseOn(source, nullptr, nullptr, CMD_FROM_AI) ||
			!power->isValidRetailTarget(source, nullptr, nullptr, CMD_FROM_AI) ||
			!rollRetailPolicyActivation(*player))
			return retailPolicyPoll;
		source->doSpecialPower(power, options);
		return retailPolicyCooldown;
	}

	if (policy == "AI_SPECIAL_POWER_SOUL_FREEZE")
	{
		Team* team = source->getTeam();
		if (GameLogicRandomValueReal(0.0f, 1.0f) <= 0.5f || !team)
			return retailPolicyPoll;
		const Object* reserved = team->findPowerReservation(power->getSpecialPowerType());
		if (reserved && reserved != source)
			return retailPolicyPoll;
		const Real range = specialPowerSearchRange(*source, *power, data->m_specialPowerRange);
		const auto target = selectBattleFreezeLocation(*source, range);
		if (!target)
			return retailPolicyPoll;
		const auto location = findSummonLocation(*source, *button, *power, *data, *target);
		if (!location)
			return retailPolicyPoll;
		team->reservePower(power->getSpecialPowerType(), source->getID());
		if (!AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
			return retailPolicyPoll;
		source->doSpecialPowerAtLocation(power, &*location, INVALID_ANGLE, button->getOptions());
		return retailPolicyCooldown;
	}

	if (policy == "AI_SPECIAL_POWER_ATTACK_HEAL_AOE")
	{
		if (GameLogicRandomValueReal(0.0f, 1.0f) <= 0.5f || !source->getTeam() ||
			source->getTeam()->findPowerReservation(power->getSpecialPowerType()))
			return retailPolicyPoll;
		const Real range = specialPowerSearchRange(*source, *power, data->m_specialPowerRange);
		Int request = -1;
		const Object* target = selectAttackHealTarget(*source, *source->getTeam(), data->m_specialPowerRadius, range, request);
		if (!target)
			return retailPolicyPoll;
		const auto location = findSummonLocation(*source, *button, *power, *data, *target->getPosition());
		if (!location)
			return retailPolicyPoll;
		source->getTeam()->removeHealRequest(request);
		if (!AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
			return retailPolicyPoll;
		source->doSpecialPowerAtLocation(power, &*location, INVALID_ANGLE, button->getOptions());
		return retailPolicyCooldown;
	}

	if (policy == "AI_SPELLBOOK_HEAL")
	{
		const auto* skirmish = dynamic_cast<const AISkirmishPlayer*>(player->getAIPlayer());
		const Team::HealRequest* held = skirmish ? skirmish->getRetailAreaHeal() : nullptr;
		if (!held)
			return checkAgain;
		const Object* wounded = held->object != INVALID_ID ? TheGameLogic->findObjectByID(held->object) : nullptr;
		if (held->object != INVALID_ID && !wounded)
			return checkAgain;
		const Coord3D location = wounded ? *wounded->getPosition() : held->position;
		if (!button->isValidToUseOn(source, nullptr, &location, CMD_FROM_AI) ||
			!power->isValidRetailTarget(source, nullptr, &location, CMD_FROM_AI) ||
			!AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
			return checkAgain;
		if (wounded)
			tracePowerTarget(*source, *power, *wounded, wounded->getShroudedStatus(player->getPlayerIndex()));
		source->doSpecialPowerAtLocation(power, &location, INVALID_ANGLE, button->getOptions());
		return checkAgain;
	}

	if (policy == "AI_SPELLBOOK_TREE_KILLER")
	{
		Coord3D target{};
		if (GameLogicRandomValueReal(0.0f, 1.0f) <= 0.5f ||
			!TheTerrainLogic->takeLargestExploredTreeGroup(player->getPlayerIndex(), target))
			return retailPolicyPoll;
		const auto location = findSummonLocation(*source, *button, *power, *data, target);
		if (!location || !AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
			return retailPolicyPoll;
		source->doSpecialPowerAtLocation(power, &*location, INVALID_ANGLE, button->getOptions());
		return retailPolicyCooldown;
	}

	if (policy == "AI_SPECIAL_POWER_TAME_THE_BEAST")
	{
		if (GameLogicRandomValueReal(0.0f, 1.0f) <= 0.5f)
			return retailPolicyPoll;
		const Real range = specialPowerSearchRange(*source, *power, data->m_specialPowerRange);
		Object* target = selectTameTarget(*source, range);
		if (!target)
			return retailPolicyPoll;
		const UnsignedInt options = button->getOptions();
		if (BitIsSet(options, COMMAND_OPTION_NEED_OBJECT_TARGET))
		{
			if (!module->isValidPowerTarget(target) ||
				!button->isValidToUseOn(source, target, target->getPosition(), CMD_FROM_AI) ||
				!power->isValidRetailTarget(source, target, nullptr, CMD_FROM_AI) ||
				!AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
				return retailPolicyPoll;
			source->doSpecialPowerAtObject(power, target, options);
		}
		else
		{
			const auto location = findSummonLocation(*source, *button, *power, *data, *target->getPosition());
			if (!location || !AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
				return retailPolicyPoll;
			source->doSpecialPowerAtLocation(power, &*location, INVALID_ANGLE, options);
		}
		return retailPolicyCooldown;
	}

	if (policy == "AI_SPECIAL_POWER_LEGOLAS_ARROWWIND")
	{
		if (GameLogicRandomValueReal(0.0f, 1.0f) <= 0.5f)
			return retailPolicyPoll;
		constexpr Real searchRangeFactor = 2.0f;
		constexpr Real minimumRangeFraction = 0.8f;
		const Real range = specialPowerSearchRange(*source, *power, data->m_specialPowerRange) * searchRangeFactor;
		const Object* target = nearestPowerEnemy(*source, range);
		const Real minimumDistance = range * minimumRangeFraction;
		if (!target || ThePartitionManager->getDistanceSquared(source, target, FROM_CENTER_3D) < minimumDistance * minimumDistance)
			return retailPolicyPoll;
		const auto location = findSummonLocation(*source, *button, *power, *data, *target->getPosition());
		if (!location || !AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
			return retailPolicyPoll;
		source->doSpecialPowerAtLocation(power, &*location, INVALID_ANGLE, button->getOptions());
		return retailPolicyCooldown;
	}

	const Bool wizardBlast = policy == "AI_SPECIAL_POWER_GANDALF_WIZARD_BLAST";
	const Bool callOfTheDeep = policy == "AI_SPECIAL_POWER_GOBLINKING_CALLOFTHEDEEP";
	const Bool trainArchers = policy == "AI_SPECIAL_POWER_LEGOLAS_TRAINARCHERS";
	const Bool battleFrenzy = policy == "AI_SPECIAL_POWER_GOBLINKING_BATTLEFRENZY";
	if (wizardBlast || callOfTheDeep || targetAreaSummon || trainArchers || battleFrenzy)
	{
		const Bool hasVictim = combatVictim(*source) != nullptr;
		if ((trainArchers ? hasVictim : !hasVictim) || GameLogicRandomValueReal(0.0f, 1.0f) <= 0.5f)
			return retailPolicyPoll;
		constexpr Real defaultSummonRange = 149.0f;
		constexpr Real defaultGroupRange = 200.0f;
		const Real defaultRange = targetAreaSummon ? defaultSummonRange : defaultGroupRange;
		const Real configuredRange = specialPowerSearchRange(*source, *power, data->m_specialPowerRange);
		const Real range = trainArchers ? data->m_specialPowerRadius
			: (configuredRange > 0.0f ? configuredRange : defaultRange);
		const PowerClusterFilter filter{
			trainArchers || battleFrenzy ? ALLIES : ENEMIES,
			trainArchers ? std::optional<KindOfType>(KINDOF_ARCHER) : std::nullopt,
			trainArchers
		};
		const auto location = wizardBlast
			? selectWizardBlastLocation(*source, *player, *button, *power, data->m_specialPowerRadius)
			: selectClusterLocation(*source, *player, *button, *power, *data, range, trainArchers ? 1 : 2, filter);
		if (!location || !AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
			return retailPolicyPoll;
		source->doSpecialPowerAtLocation(power, &*location, INVALID_ANGLE, button->getOptions());
		if (targetAreaSummon && !source->isDestroyed())
			orderSummonTowardVictim(*source, *module);
		return retailPolicyCooldown;
	}

	const Bool citadel = policy == "AI_SPELLBOOK_CITADEL";
	if (citadel || policy == "AI_SPECIAL_POWER_AOE_AND_BUFF")
	{
		if (GameLogicRandomValueReal(0.0f, 1.0f) <= 0.5f)
			return retailPolicyPoll;
		const auto location = citadel
			? selectCitadelLocation(*source, *player, *button, *power, *data)
			: selectAreaBuffLocation(*source, *player, *button, *power, *data);
		if (!location || !AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
			return retailPolicyPoll;
		source->doSpecialPowerAtLocation(power, &*location, INVALID_ANGLE, button->getOptions());
		return retailPolicyCooldown;
	}

	const Bool dominateTroll = policy == "AI_SPECIAL_POWER_DOMINATE_TROLL";
	if (dominateTroll || policy == "AI_SPECIAL_POWER_DOMINATE_ENEMY")
	{
		if (GameLogicRandomValueReal(0.0f, 1.0f) <= 0.5f)
			return retailPolicyPoll;
		const Real range = specialPowerSearchRange(*source, *power, data->m_specialPowerRange);
		Object* target = selectDominateTarget(*source, *player, range, dominateTroll);
		if (!target)
			return retailPolicyPoll;
		const UnsignedInt options = button->getOptions();
		if (dominateTroll)
		{
			if (!module->isValidPowerTarget(target) ||
				!button->isValidToUseOn(source, target, target->getPosition(), CMD_FROM_AI) ||
				!power->isValidRetailTarget(source, target, nullptr, CMD_FROM_AI) ||
				!AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
				return retailPolicyPoll;
			source->doSpecialPowerAtObject(power, target, options);
		}
		else
		{
			const auto location = findSummonLocation(*source, *button, *power, *data, *target->getPosition());
			if (!location || !AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
				return retailPolicyPoll;
			source->doSpecialPowerAtLocation(power, &*location, INVALID_ANGLE, options);
		}
		return retailPolicyCooldown;
	}

	const auto combatTargets = combatPowerTargets(policy);
	if (combatTargets != CombatPowerTargets::None)
	{
		if (!combatVictim(*source) || holdsBackSlowThrow(*source, *power, combatTargets))
			return retailPolicyPoll;
		const Real range = specialPowerSearchRange(*source, *power, data->m_specialPowerRange);
		Object* target = selectCombatPowerTarget(*source, *player, *button, *power, *module, combatTargets, range);
		if (!target || !rollRetailPolicyActivation(*player))
			return retailPolicyPoll;
		tracePowerTarget(*source, *power, *target, target->getShroudedStatus(player->getPlayerIndex()));
		source->doSpecialPowerAtObject(power, target, button->getOptions());
		return retailPolicyCooldown;
	}

	const Bool always = policy == "AI_SPELLBOOK_ALWAYS_FIRE";
	const Bool allyBattle = policy == "AI_SPELLBOOK_ASSIST_BATTLE_BUFF" ||
		policy == "AI_SPELLBOOK_BUFFTERRAIN" || policy == "AI_SPECIAL_POWER_GIVEXP_AOE";
	const Bool repair = policy == "AI_SPELLBOOK_REBUILD";
	const Bool heal = policy == "AI_SPECIAL_POWER_HEAL_AOE";
	const Bool allyEconomy = policy == "AI_SPELLBOOK_BUFFECONOMYBUILDING";
	const Bool enemyStructure = policy == "AI_SPELLBOOK_STRUCTURE_BREAKER" ||
		policy == "AI_SPELLBOOK_STRUCTURE_BREAKER_PREF_WALLS" || policy == "AI_SPELLBOOK_STRUCTURE_BASEKILL" ||
		policy == "AI_SPELLBOOK_DEBUFFECONOMYBUILDING" || policy == "AI_SPELLBOOK_DEBUFFPRODUCTIONBUILDING" ||
		policy == "AI_SPECIAL_POWER_ENEMY_TYPE_KILLER_STRUCTURES";
	const Bool enemyArmy = policy == "AI_SPELLBOOK_ASSIST_BATTLE_DEBUFF" || policy == "AI_SPELLBOOK_ARMY_BREAKER" ||
		policy == "AI_SPECIAL_POWER_RANGED_AOE_ATTACK" || policy == "AI_SPECIAL_POWER_RANGED_AOE_ATTACK_UNITS";
	const Bool enemyTypeKiller = policy == "AI_SPECIAL_POWER_ENEMY_TYPE_KILLER";
	const Bool rangedKiller = policy == "AI_SPECIAL_POWER_ENEMY_TYPE_KILLER_RANGED";
	const Bool goblinPoison = policy == "AI_SPECIAL_POWER_GOBLIN_POISON";
	const Bool reveal = policy == "AI_SPELLBOOK_SHROUD_REVEAL";
	const Bool captureCreep = policy == "AI_SPELLBOOK_CAPTURE_CREEP";
	const Bool selfDebuff = policy == "AI_SPECIAL_POWER_BASIC_SELF_DEBUFF";
	if (!(always || allyBattle || repair || heal || allyEconomy || enemyStructure || enemyArmy ||
		reveal || captureCreep || selfBuff || selfDebuff || goblinPoison || enemyTypeKiller || rangedKiller))
		return checkAgain;

	const UnsignedInt options = castOptions;
	const Bool objectTarget = (options & COMMAND_OPTION_NEED_OBJECT_TARGET) != 0;
	const Bool positionTarget = (options & NEED_TARGET_POS) != 0;
	const Object* victim = nullptr;
	if (selfBuff || goblinPoison || enemyTypeKiller)
	{
		victim = combatVictim(*source);
		if (!victim)
			return checkAgain;
	}
	if (selfBuff || goblinPoison)
	{
		if (!objectTarget && !positionTarget &&
			(goblinPoison ? canPoisonVictim(*source, *victim) : canUseSelfBuff(*source)) &&
			button->isValidToUseOn(source, nullptr, nullptr, CMD_FROM_AI) &&
			AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
		{
			tracePowerTarget(*source, *power, *victim, victim->getShroudedStatus(player->getPlayerIndex()));
			source->doSpecialPower(power, options);
		}
		return checkAgain;
	}
	if (!objectTarget && !positionTarget && (always ||
		(selfDebuff && source->getAI() && source->getAI()->isAttacking())))
	{
		const Bool usable = button->isRetailPassive()
			? TheActionManager->canDoSpecialPower(source, power, CMD_FROM_AI, options, FALSE)
			: button->isValidToUseOn(source, nullptr, nullptr, CMD_FROM_AI);
		if (usable &&
			AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
			source->doSpecialPower(power, options);
		return checkAgain;
	}

	if (book && policy == "AI_SPELLBOOK_ASSIST_BATTLE_BUFF" && positionTarget && !objectTarget &&
		power->getName() == HelpSpellRules::MEASURED_POWER)
	{
		Object* target = selectHelpSpellTarget(*source, *player, *button, *power);
		if (!target)
			return checkAgain;
		if (!AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
			return UPDATE_SLEEP(HelpSpellRules::RETRY_FRAMES);
		tracePowerTarget(*source, *power, *target, target->getShroudedStatus(player->getPlayerIndex()));
		source->doSpecialPowerAtLocation(power, target->getPosition(), INVALID_ANGLE, options);
		return checkAgain;
	}

	Real range = data->m_specialPowerRange > 0.0f || (book && captureCreep)
		? data->m_specialPowerRange : data->m_specialPowerRadius;
	if (enemyTypeKiller || rangedKiller)
	{
		range = specialPowerSearchRange(*source, *power, data->m_specialPowerRange);
		if (range <= 0.0f)
			range = power->getMaxCastRange();
		if (range <= 0.0f)
			return checkAgain;
	}
	if (reveal && positionTarget && !objectTarget)
	{
		scoutWithPower(*source, *button, *power, book ? 0.0f : range);
		return checkAgain;
	}

	PowerScan scan{*source, *player, *button, *power, *module, *data};
	scan.book = book;
	scan.heal = heal;
	scan.repair = repair;
	scan.allyBattle = allyBattle;
	scan.allyEconomy = allyEconomy;
	scan.enemyStructure = enemyStructure;
	scan.enemyArmy = enemyArmy;
	scan.enemyTypeKiller = enemyTypeKiller;
	scan.rangedKiller = rangedKiller;
	scan.reveal = reveal;
	scan.captureCreep = captureCreep;
	scan.objectTarget = objectTarget;
	scan.positionTarget = positionTarget;
	scan.range = range;
	runPowerScan(scan);
	Object* const best = scan.best;
	const ObjectShroudStatus bestShroud = scan.bestShroud;
	if (best && AISkirmishPlayer::rollRetailSpecialPowerActivation(*player))
	{
		if (objectTarget && policy == "AI_SPELLBOOK_ASSIST_BATTLE_BUFF" && !source->isKindOf(KINDOF_SPELL_BOOK))
			return checkAgain;
		if (objectTarget || positionTarget)
			tracePowerTarget(*source, *power, *best, bestShroud);
		if (objectTarget)
			source->doSpecialPowerAtObject(power, best, options);
		else if (positionTarget)
			source->doSpecialPowerAtLocation(power, best->getPosition(), INVALID_ANGLE, options);
		else
			source->doSpecialPower(power, options);
	}
	return checkAgain;
}

void AISpecialPowerUpdate::crc(Xfer* xfer)
{
	UpdateModule::crc(xfer);
}

void AISpecialPowerUpdate::xfer(Xfer* xfer)
{
	UpdateModule::xfer(xfer);
}

void AISpecialPowerUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

namespace
{
using RetailRegistryDump::DecodedField;
using RetailRegistryDump::parserAddress;
using RetailRegistryDump::stored;

const RetailRegistryDump::Registration kDumpAIType(parserAddress(parseSpecialPowerAIType), "int",
	[](const unsigned char* field, const void* userData, const unsigned char* object) { return RetailRegistryDump::decodeWith(parserAddress(INI::parseInt), field, userData, object); });
}
