#include "PreRTS.h"

#include "GameLogic/Module/GeometryUpgrade.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/RouteMapView.h"

#include "Common/Player.h"
#include "Common/Xfer.h"
#include "Common/AttributeModifierRules.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/BuildingReachRules.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/HordeDecisions.h"
#include "GameLogic/HordeEntryRules.h"
#include "GameLogic/HordeMelee.h"
#include "Common/LogicRate.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RetailSiegeDocking.h"
#include "GameLogic/Module/RotwkParseOnlyModules.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PathfindReachRules.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "WWMath/wwmath.h"

#include "GameLogic/Module/RotwkModifierModules.h"
#include "GameLogic/QuarrelRules.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace
{
constexpr Real FORMATION_PATHFIND_DISTANCE = 120.0f;
constexpr Real FORMATION_REPATH_DISTANCE = 30.0f;
constexpr Real FORMATION_REFORM_ANGLE = PI / 6.0f;
constexpr Int MAX_ADVANCE_ATTEMPTS = 2;
constexpr Real BATTLE_MELEE_RANGE_FACTOR = 1.15f;
constexpr UnsignedInt CONTACT_CHASE_EXTEND_SECONDS = 4;
constexpr Real CHASE_SEARCH_RADIUS = 100000.0f;
constexpr Real CONTACT_RELAY_REACH = 100.0f;

constexpr Real RANGED_STAND_OFF_SLACK = 1.0f;
constexpr Real CHARGE_PASS = 2.0f * PATHFIND_CELL_SIZE_F;

Bool canTrample(const ContainedItemsList& members, const Object& horde, const Object* target)
{
	const HordeContain* foes = HordeContain::get(target);
	const Object* prey = foes ? foes->findNearestLivingMember(*horde.getPosition()) : nullptr;
	if (!prey)
		return FALSE;
	return std::any_of(members.begin(), members.end(), [prey](const Object* member) {
		return member->canCrushOrSquish(const_cast<Object*>(prey));
	});
}

Bool hasMeleeWeapon(const Object* horde)
{
	const Weapon* weapon = horde ? horde->getCurrentWeapon() : nullptr;
	const WeaponTemplate* weaponTemplate = weapon ? weapon->getTemplate() : nullptr;
	return weaponTemplate && weaponTemplate->isMeleeWeapon();
}

Bool hasPrimaryMeleeWeapon(const Object* horde)
{
	const Weapon* weapon = horde ? horde->getWeaponInWeaponSlot(PRIMARY_WEAPON) : nullptr;
	const WeaponTemplate* weaponTemplate = weapon ? weapon->getTemplate() : nullptr;
	return weaponTemplate && weaponTemplate->isMeleeWeapon();
}

HordeAttackRanks attackRanks(const HordeContain& contain)
{
	HordeAttackRanks ranks;
	for (const Object* member : *contain.getContainedItemsList())
	{
		if (const Weapon* weapon = member->getCurrentWeapon();
			weapon && !member->isEffectivelyDead() && contain.rankCanAttack(member))
			ranks.addWeapon(weapon->getTemplate()->isMeleeWeapon());
		if (ranks.melee && ranks.ranged)
			break;
	}
	return ranks;
}

IdleBowAction idleBowAction(const Object* anchor, const Object* target, bool idleScan, bool ordered)
{
	const HordeContain* contain = HordeContain::get(anchor);
	const Weapon* finder = anchor->getCurrentWeapon();
	if (!idleScan || !contain || !finder || !target || contain->isAodFormation() ||
		anchor->isKindOf(KINDOF_SIEGEENGINE) || anchor->isKindOf(KINDOF_COMBO_HORDE))
		return IdleBowAction::Normal;
	const auto* stances = StancesBehavior::findForUnit(anchor);
	const auto* owner = anchor->getControllingPlayer();
	Bool inRange = finder->isWithinAttackRange(anchor, target);
	const auto& shape = anchor->getGeometryInfo();
	if (inRange && shape.getGeomType() == GEOMETRY_BOX && !target->isStructure() &&
		!target->isKindOf(KINDOF_HORDE) && !target->isAirborneTarget())
	{
		const Real reach = HordeLayout::bowReach(finder->getBonusAttackRange(anchor), shape.getMajorRadius(),
			target->getGeometryInfo().getBoundingCircleRadius());
		const Coord3D& from = *anchor->getPosition();
		const Coord3D& to = *target->getPosition();
		inRange = HordeLayout::idleBowInRange(sqr(from.x - to.x) + sqr(from.y - to.y), reach, inRange);
	}
	return attackRanks(*contain).idleBowAction(idleScan, owner && owner->getPlayerType() == PLAYER_HUMAN,
		stances && stances->getStance() == AttributeModifierRules::STANCE_BATTLE,
		!finder->getTemplate()->isMeleeWeapon() && finder->getAttackRange(anchor) >
			std::max(8.0f, contain->getActiveFormation()->m_meleeAttackLeashDistance),
		inRange, ordered);
}

Real bowAttackMoveRadius(const Object* anchor)
{
	const Weapon* finder = anchor->getCurrentWeapon();
	if (!finder || finder->getTemplate()->isMeleeWeapon() || anchor->isKindOf(KINDOF_CAVALRY))
		return 0.0f;
	const HordeContain* contain = HordeContain::get(anchor);
	const auto* stances = StancesBehavior::findForUnit(anchor);
	if (!contain || contain->isAodFormation() || !stances ||
		(stances->getStance() != AttributeModifierRules::STANCE_BATTLE &&
		 stances->getStance() != AttributeModifierRules::STANCE_AGGRESSIVE))
		return 0.0f;
	return attackRanks(*contain).attackMoveRadius(finder->getTemplate()->getUnmodifiedAttackRange(),
		anchor->getGeometryInfo().getBoundingCircleRadius());
}

Bool isHumanOwned(const Object* object)
{
	const Player* owner = object->getControllingPlayer();
	return owner && owner->getPlayerType() == PLAYER_HUMAN;
}

Bool isSeenBy(const Object* horde, const Object* body)
{
	return !isHumanOwned(horde) ||
		body->getShroudedStatus(horde->getControllingPlayer()->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR;
}

Bool isBowBoxHorde(const Object* horde)
{
	const HordeContain* contain = HordeContain::get(horde);
	const Weapon* finder = horde->getCurrentWeapon();
	if (!contain || contain->isAodFormation() || !finder || finder->getTemplate()->isMeleeWeapon() ||
		horde->getGeometryInfo().getGeomType() != GEOMETRY_BOX ||
		!HordeAttackRanks::haltsAtBox(horde->isKindOf(KINDOF_CAVALRY), isHumanOwned(horde)) ||
		horde->isKindOf(KINDOF_SIEGEENGINE) || horde->isKindOf(KINDOF_COMBO_HORDE))
		return FALSE;
	const HordeAttackRanks ranks = attackRanks(*contain);
	return ranks.ranged && !ranks.melee;
}

Bool bowBoxReaches(const Object* horde, const Object* target)
{
	const auto& shape = horde->getGeometryInfo();
	const Real range = horde->getCurrentWeapon()->getBonusAttackRange(horde);
	const Coord3D& from = *horde->getPosition();
	const Coord3D& facing = *horde->getUnitDirectionVector2D();
	const HordeContain* contain = HordeContain::get(horde);
	const Bool sightBound = horde->isKindOf(KINDOF_CAVALRY);
	const Real vision = AI::getAdjustedVisionRangeForObject(horde, AI_VISIONFACTOR_MOOD);
	const auto reaches = [&](const Object* body) {
		const HordeBowBox box{shape.getMajorRadius(), shape.getMinorRadius(),
			range + body->getGeometryInfo().getBoundingCircleRadius()};
		const HordePoint delta{body->getPosition()->x - from.x, body->getPosition()->y - from.y};
		if (!sightBound)
			return box.contains(delta, {facing.x, facing.y});
		return box.reachesSeen(delta, {facing.x, facing.y},
			ThePartitionManager->getDistanceSquared(horde, body, FROM_BOUNDINGSPHERE_2D),
			isHumanOwned(horde) ? vision * contain->directionalVisionScale(body) : vision);
	};
	const HordeContain* group = HordeContain::get(target);
	if (!group)
		return isSeenBy(horde, target) && reaches(target);
	const auto seen = [horde](const Object* body) {
		return !body->isEffectivelyDead() && isSeenBy(horde, body);
	};
	return HordeAttackRanks::bodySupplies(*group->getContainedItemsList(), seen, reaches);
}

Real battleGuardRange(const Object* horde)
{
	Real range = TheAI && TheAI->getAiData() ? TheAI->getAiData()->m_maxRetaliateDistance : 0.0f;
	if (hasMeleeWeapon(horde))
		range *= BATTLE_MELEE_RANGE_FACTOR;
	return range;
}

UnsignedInt battleChaseFrames(const Object* horde)
{
	UnsignedInt chaseFrames = TheAI && TheAI->getAiData() ? TheAI->getAiData()->m_guardChaseUnitFrames : 0;
	if (hasMeleeWeapon(horde))
		chaseFrames += (chaseFrames >> 1);
	return chaseFrames;
}

Real distanceSquared(const Coord3D& a, const Coord3D& b)
{
	const Real x = a.x - b.x;
	const Real y = a.y - b.y;
	return x * x + y * y;
}

Object* liveTarget(ObjectID id)
{
	Object* target = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr;
	return target && !target->isEffectivelyDead() ? target : nullptr;
}

const Object* hordeOf(const Object* object)
{
	if (object->isKindOf(KINDOF_HORDE))
		return object;
	const Object* container = object->getContainedBy();
	return container && container->isKindOf(KINDOF_HORDE) ? container : nullptr;
}

Bool hasAttackStateMember(const HordeContain& contain)
{
	const auto& members = *contain.getContainedItemsList();
	return std::any_of(members.begin(), members.end(), [](const Object* member) {
		const AIUpdateInterface* ai = member->getAI();
		return ai && (ai->getCurrentStateID() == AI_ATTACK_OBJECT || ai->getCurrentStateID() == AI_FORCE_ATTACK_OBJECT);
	});
}

HordeMelee::HeldRank heldRank(const HordeContain& contain, const Object& member, const Object* target, Bool amoebaPause)
{
	const auto& payloads = contain.getActiveFormation()->m_layout.payloads();
	const Weapon* weapon = member.getCurrentWeapon();
	HordeMelee::HeldRank rank;
	rank.amoebaPause = amoebaPause;
	rank.oneMemberType = !payloads.empty() && std::all_of(payloads.begin(), payloads.end(),
		[&](const HordePayload& payload) { return payload.name == payloads.front().name; });
	rank.bannerCarrier = contain.isBannerCarrier(&member);
	rank.meleeWeapon = weapon && weapon->getTemplate()->isMeleeWeapon();
	rank.standingBuilding = target && target->isKindOf(KINDOF_STRUCTURE) && !target->isEffectivelyDead();
	return rank;
}

const HordeContainModuleData::MeleeBehavior& activeMelee(const Object* horde, const HordeContain& contain)
{
	const auto* formation = contain.getActiveFormation();
	if (const auto* stances = StancesBehavior::find(horde))
	{
		const Int stance = formation->m_isPorcupineFormation ? AttributeModifierRules::STANCE_PORCUPINE : stances->getStance();
		if (const auto* rule = stances->getMeleeBehavior(stance))
			return *rule;
	}
	return formation->m_meleeBehavior;
}

Bool touches(const Object* member, const Object* victim)
{
	const Weapon* weapon = member->getCurrentWeapon();
	return weapon && victim && weapon->isWithinAttackRange(member, victim, TRUE);
}

Object* enemyHordeOrUnit(Object* target)
{
	if (Object* anchor = HordeContain::getAnchor(target))
		return anchor;
	return target;
}

Bool isGroundUnit(const Object* target)
{
	return !target->isStructure() && !target->isAirborneTarget() && !target->getContainedBy();
}

class BowBoxReachFilter final : public PartitionFilter
{
public:
	explicit BowBoxReachFilter(const Object* horde) : m_horde(horde) {}
	Bool allow(Object* candidate) override
	{
		const Object* target = enemyHordeOrUnit(candidate);
		const Bool horde = HordeContain::get(target) != nullptr;
		if (horde)
			for (const auto& [seen, taken] : m_hordes)
				if (seen == target)
					return taken;
		const Bool groundUnit = isGroundUnit(target);
		const Bool taken = HordeLayout::attackMoveTakes(groundUnit, groundUnit && bowBoxReaches(m_horde, target));
		if (horde)
			m_hordes.emplace_back(target, taken);
		return taken;
	}
#if defined(RTS_DEBUG)
	const char* debugGetName() override { return "BowBoxReachFilter"; }
#endif
private:
	const Object* m_horde;
	std::vector<std::pair<const Object*, Bool>> m_hordes;
};

template<typename Predicate>
Bool anyLivingBody(const Object* target, Predicate predicate)
{
	const HordeContain* group = HordeContain::get(target);
	if (!group)
		return !target->isEffectivelyDead() && predicate(target);
	const auto& members = *group->getContainedItemsList();
	return std::any_of(members.begin(), members.end(), [&](const Object* member) {
		return !member->isEffectivelyDead() && predicate(member);
	});
}

Real visionNow(const Object* horde)
{
	return AI::getAdjustedVisionRangeForObject(horde, AI_VISIONFACTOR_MOOD);
}

Bool seesNow(const Object* horde, const Object* target)
{
	const Real vision = visionNow(horde);
	PartitionFilterStealthedAndUndetected uncovered(horde, FALSE);
	return anyLivingBody(target, [&](const Object* body) {
		return ThePartitionManager->getDistanceSquared(horde, body, FROM_BOUNDINGSPHERE_2D) <= sqr(vision) &&
			uncovered.allow(const_cast<Object*>(body));
	});
}

Bool anyMemberStrikes(const Object* horde, const Object* target)
{
	const HordeContain* contain = HordeContain::get(horde);
	if (!contain)
		return FALSE;
	const auto& members = *contain->getContainedItemsList();
	return std::any_of(members.begin(), members.end(), [&](const Object* member) {
		return HordeAttackRanks::memberCountsForStrike(member->isEffectivelyDead(), contain->rankCanAttack(member),
			member->isAbleToAttack()) && anyLivingBody(target, [&](const Object* body) {
			const CanAttackResult result = member->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, body, CMD_FROM_AI);
			return result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
		});
	});
}

Bool mayChase(const Object* horde, const Object* target)
{
	const AIUpdateInterface* ai = horde->getAI();
	if (!ai || target->getContainedBy())
		return FALSE;
	return seesNow(horde, target) && TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(),
		horde->getPosition(), target->getPosition(), horde);
}

Bool mayPursue(const Object* horde, const Object* target)
{
	const Bool ground = !target->isStructure() && !target->isAirborneTarget();
	const Bool seen = ground ? mayChase(horde, target) : seesNow(horde, target);
	return HordeAttackRanks::keepsChasing(horde->getRelationship(target) == ENEMIES, seen,
		ground || (seen && anyMemberStrikes(horde, target)));
}

Real bowBoxShortfall(const Object* horde, const Object* target)
{
	const auto& shape = horde->getGeometryInfo();
	const Real range = horde->getCurrentWeapon()->getBonusAttackRange(horde);
	const Coord3D& from = *horde->getPosition();
	const Coord3D& facing = *horde->getUnitDirectionVector2D();
	Real nearest = HUGE_DIST;
	PartitionFilterStealthedAndUndetected uncovered(horde, FALSE);
	anyLivingBody(target, [&](const Object* body) {
		if (!uncovered.allow(const_cast<Object*>(body)))
			return FALSE;
		const HordeBowBox box{shape.getMajorRadius(), shape.getMinorRadius(),
			range + body->getGeometryInfo().getBoundingCircleRadius()};
		nearest = std::min(nearest, box.shortfall({body->getPosition()->x - from.x, body->getPosition()->y - from.y},
			{facing.x, facing.y}));
		return FALSE;
	});
	return nearest;
}

class HordeChaseFilter final : public PartitionFilter
{
public:
	explicit HordeChaseFilter(const Object* horde) : m_horde(horde) {}
	Bool allow(Object* candidate) override
	{
		const Object* target = enemyHordeOrUnit(candidate);
		if (!target->isStructure() && !target->isAirborneTarget())
			return mayChase(m_horde, target);
		const HordeContain* contain = HordeContain::get(m_horde);
		const Real distanceSquared = ThePartitionManager->getDistanceSquared(m_horde, candidate, FROM_BOUNDINGSPHERE_2D);
		const Real bowRadius = bowAttackMoveRadius(m_horde);
		return mayPursue(m_horde, target) &&
			distanceSquared <= sqr(visionNow(m_horde) * contain->directionalVisionScale(candidate)) &&
			(bowRadius <= 0.0f || distanceSquared <= sqr(bowRadius));
	}
#if defined(RTS_DEBUG)
	const char* debugGetName() override { return "HordeChaseFilter"; }
#endif
private:
	const Object* m_horde;
};

Bool isAreaGuardOrder(AICommandType order)
{
	return order == AICMD_GUARD_AREA || order == AICMD_GUARD_AREA_FROM_POSITION;
}

Bool isGuardOrder(AICommandType order)
{
	return order == AICMD_GUARD_POSITION || order == AICMD_GUARD_OBJECT || isAreaGuardOrder(order);
}

class HordeGuardFilter final : public PartitionFilter
{
public:
	HordeGuardFilter(const Coord3D& center, Real range, const PolygonTrigger* area, GuardMode mode)
		: m_center(center), m_rangeSquared(range * range), m_area(area), m_mode(mode)
	{
	}

	Bool allow(Object* object) override
	{
		if (m_mode == GUARDMODE_GUARD_FLYING_UNITS_ONLY && !object->isAirborneTarget())
			return FALSE;
		if (m_area)
		{
			const Coord3D& pos = *object->getPosition();
			ICoord3D point{ (Int)pos.x, (Int)pos.y, (Int)pos.z };
			return m_area->pointInTrigger(point);
		}
		return distanceSquared(m_center, *object->getPosition()) <= m_rangeSquared;
	}

#if defined(RTS_DEBUG)
	const char* debugGetName() override { return "HordeGuardFilter"; }
#endif

private:
	Coord3D m_center;
	Real m_rangeSquared;
	const PolygonTrigger* m_area;
	GuardMode m_mode;
};
}

void HordeAIUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] =
	{
		{ "ComboLocomotorSet", INI::parseAsciiString, nullptr, offsetof(HordeAIUpdateModuleData, m_comboLocomotorSet) },
		{ "ComboLocoAttackDistance", INI::parseReal, nullptr, offsetof(HordeAIUpdateModuleData, m_comboLocoAttackDistance) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	AIUpdateModuleData::buildFieldParse(p);
	p.add(fields);
}

HordeAIUpdate::HordeAIUpdate(Thing* thing, const ModuleData* data) : AIUpdateInterface(thing, data)
{
}

HordeAIUpdate::~HordeAIUpdate() = default;

void HordeAIUpdate::crcReformState(Xfer* xfer)
{
	xfer->xferUnsignedInt(&m_reformUntil);
	if (m_cavalryWakeFrame)
		xfer->xferUnsignedInt(&m_cavalryWakeFrame);
	visitHordeDecisions(m_reformPlacesChanged, m_reformWalkers, m_marchStart.stepped, m_rest,
		[xfer](auto& value) { xfer->xferUser(&value, sizeof(value)); });
}

void HordeAIUpdate::orderMemberAttack(AIUpdateInterface* ai, Object* victim)
{
	if (m_forceAttack)
		ai->aiForceAttackObject(victim, m_maxShots, m_attackSource);
	else if (m_plannerOrder && m_order == AICMD_ATTACK_OBJECT)
		ai->issueRetailPlannerAttack(victim);
	else
		ai->aiAttackObject(victim, m_maxShots, m_attackSource);
}

void HordeAIUpdate::memberStepped(Object* member)
{
	Object* anchor = HordeContain::getAnchor(member);
	AIUpdateInterface* ai = anchor ? anchor->getAI() : nullptr;
	if (ai && ai->getModuleNameKey() == NAMEKEY("HordeAIUpdate"))
		static_cast<HordeAIUpdate*>(ai)->strikeOnArrival(member);
}

void HordeAIUpdate::memberTookOpeningStep(Object* member, const Coord3D& from, const Coord3D& place)
{
	Object* anchor = HordeContain::getAnchor(member);
	AIUpdateInterface* ai = anchor ? anchor->getAI() : nullptr;
	if (!ai || ai->getModuleNameKey() != NAMEKEY("HordeAIUpdate"))
		return;
	for (OpeningStrike& strike : static_cast<HordeAIUpdate*>(ai)->m_openingStrikes)
		if (strike.member == member->getID())
			strike.walk.takeStep({from.x, from.y}, {place.x, place.y}, member->getPhysics()->getIsStunned() != FALSE);
}

void HordeAIUpdate::strikeOnArrival(Object* member)
{
	const auto strike = std::find_if(m_openingStrikes.begin(), m_openingStrikes.end(),
		[&](const OpeningStrike& entry) { return entry.member == member->getID(); });
	if (strike == m_openingStrikes.end())
		return;
	const OpeningStrike opening = *strike;
	m_openingStrikes.erase(strike);
	auto* contain = const_cast<HordeContain*>(HordeContain::get(getObject()));
	AIUpdateInterface* ai = member->getAI();
	Object* victim = TheGameLogic->findObjectByID(opening.victim);
	const Weapon* weapon = member->getCurrentWeapon();
	if (!contain || !ai || !weapon || !isFollowingMeleeMembers())
		return;
	const Bool thrownNow = !member->getPhysics() || member->getPhysics()->getIsStunned();
	const Coord3D& position = *member->getPosition();
	HordeMelee::OpeningArrival arrival;
	arrival.steppedThisFrame = HordeMelee::arrivesByOpeningStep(opening.walk,
		m_openingStrikeFrame == TheGameLogic->getFrame(), thrownNow != FALSE, {position.x, position.y});
	arrival.idle = ai->isIdle();
	arrival.rankMayAttack = !member->isEffectivelyDead() && member->isAbleToAttack() &&
		(contain->rankCanAttack(member) || heldRank(*contain, *member, victim, TRUE).mayStrike());
	arrival.victimAlive = victim && !victim->isEffectivelyDead();
	arrival.inContactReach = arrival.victimAlive && weapon->isWithinAttackRange(member, victim, TRUE);
	const auto attackType = m_forceAttack ? ATTACK_NEW_TARGET_FORCED : ATTACK_NEW_TARGET;
	if (!HordeMelee::strikesOnArrival(arrival) ||
		member->getAbleToAttackSpecificObject(attackType, victim, m_attackSource) != ATTACKRESULT_POSSIBLE)
		return;
	contain->resetAmoebaPause(member, *opening.melee);
	orderMemberAttack(ai, victim);
}

void HordeAIUpdate::memberCollided(Object* member, Object* target)
{
	Object* anchor = HordeContain::getAnchor(member);
	if (!anchor || !target || target->isEffectivelyDead())
		return;
	auto* ai = anchor->getAI();
	if (!ai || ai->getModuleNameKey() != NAMEKEY("HordeAIUpdate"))
		return;
	auto* horde = static_cast<HordeAIUpdate*>(ai);
	if (horde->m_attackTarget == INVALID_ID)
		return;
	if (horde->m_attackTarget != target->getID())
	{
		if (horde->hasRecentContact())
			return;
		const Object* targetAnchor = HordeContain::getAnchor(target);
		if ((!targetAnchor || horde->m_attackTarget != targetAnchor->getID()) && !relaysContact(member, target, TheGameLogic->findObjectByID(horde->m_attackTarget)))
			return;
	}
	horde->m_contactTarget = horde->m_attackTarget;
	horde->m_contactUntil = TheGameLogic->getFrame() + 3 * LOGICFRAMES_PER_SECOND;
}

Bool HordeAIUpdate::relaysContact(const Object* member, Object* other, const Object* memberTarget)
{
	Object* otherHorde = HordeContain::getAnchor(other);
	if (!otherHorde)
		otherHorde = other;
	const HordeContain* otherContain = HordeContain::get(otherHorde);
	auto* otherAI = otherHorde->getAI();
	if (!otherContain || !otherAI || otherAI->getModuleNameKey() != NAMEKEY("HordeAIUpdate") ||
		member->getRelationship(otherHorde) != ENEMIES)
		return FALSE;
	return static_cast<const HordeAIUpdate*>(otherAI)->hasRecentContactWith(memberTarget) && hasAttackStateMember(*otherContain);
}

Real structureAwareTargetRadius(const Object& observer, const Object* target)
{
	if (!target)
		return 0.0f;
	BuildingReachRules::PartSpec parts[16];
	const UnsignedInt count = GeometryUpgrade::collectStructureReachParts(*target, parts, 16u);
	if (count == 0u)
		return target->getGeometryInfo().getBoundingCircleRadius();
	static constexpr BuildingReachRules::MathOps kReachMath{ &WWMath::SqrtfOrigin };
	const Coord3D& from = *observer.getPosition();
	const Coord3D& to = *target->getPosition();
	return BuildingReachRules::directionalTargetRadius2D(from.x, from.y, to.x, to.y, parts, count, kReachMath);
}

static Bool canCloseForAmoebaAttack(const Object& horde, const Object& member, const Object& victim, Real outer)
{
	if (outer > 0.0f && (distanceSquared(*horde.getPosition(), *member.getPosition()) > outer * outer ||
		distanceSquared(*horde.getPosition(), *victim.getPosition()) > outer * outer))
		return FALSE;
	const Weapon* weapon = member.getCurrentWeapon();
	return HordeLayout::withinAmoebaReach(distanceSquared(*member.getPosition(), *victim.getPosition()),
		weapon ? weapon->getAttackRange(&member) : 0.0f, member.getGeometryInfo().getBoundingCircleRadius(),
		structureAwareTargetRadius(member, &victim), PATHFIND_CELL_SIZE_F);
}

Bool HordeAIUpdate::hasRecentContactWith(const Object* other) const
{
	const Object* contact = other && hasRecentContact() ? TheGameLogic->findObjectByID(m_contactTarget) : nullptr;
	if (!contact)
		return FALSE;
	const Object* horde = getObject();
	const Real gap = WWMath::SqrtfOrigin(distanceSquared(*other->getPosition(), *horde->getPosition())) -
		structureAwareTargetRadius(*horde, other) - horde->getGeometryInfo().getBoundingCircleRadius();
	return std::max(gap, 0.0f) < CONTACT_RELAY_REACH || hordeOf(contact) == hordeOf(other);
}

Bool HordeAIUpdate::hasRecentContact() const
{
	return m_contactTarget != INVALID_ID && m_contactTarget == m_attackTarget &&
		m_contactUntil > TheGameLogic->getFrame();
}

Object* HordeAIUpdate::getAttackTarget() const
{
	return liveTarget(m_attackTarget);
}

std::optional<WeaponSlotType> HordeAIUpdate::rangedAttackSlot(const Object* victim, CommandSourceType source) const
{
	if (!isEngaging() || m_plannerOrder || source != m_attackSource || source == CMD_FROM_AI ||
		(m_order != AICMD_ATTACK_OBJECT && m_order != AICMD_FORCE_ATTACK_OBJECT) ||
		!victim || victim->getID() != m_attackTarget || victim->isKindOf(KINDOF_HORDE))
		return std::nullopt;
	const Object* horde = getObject();
	const Weapon* weapon = horde->getCurrentWeapon();
	if (!weapon || horde->isKindOf(KINDOF_CAVALRY) || weapon->getTemplate()->isMeleeWeapon())
		return std::nullopt;
	for (const WeaponNugget& nugget : weapon->getTemplate()->getNuggets())
	{
		if (nugget.m_type == WEAPON_NUGGET_HORDE_ATTACK && nugget.isEnabledFor(horde) && nugget.affects(horde, victim))
			return nugget.m_lockWeaponSlot;
	}
	return std::nullopt;
}

void HordeAIUpdate::retaliate(Object* victim, Object* attacker)
{
	Object* anchor = HordeContain::get(victim) ? victim : HordeContain::getAnchor(victim);
	if (!anchor || !attacker || attacker->getRelationship(anchor) != ENEMIES)
		return;
	AIUpdateInterface* ai = anchor->getAI();
	if (ai && ai->getModuleNameKey() == NAMEKEY("HordeAIUpdate"))
	{
		const AICommandParms parms(AICMD_ATTACK_OBJECT, CMD_FROM_AI);
		auto* hordeAI = static_cast<HordeAIUpdate*>(ai);
		if (hordeAI->isAllowedToRespondToAiCommands(&parms))
			hordeAI->respondToAttack(attacker, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}
}

void HordeAIUpdate::respondToAttack(Object* attacker, Int maxShots, CommandSourceType source)
{
	if (m_siegeDeployment.carrier != INVALID_ID || !attacker || attacker->isEffectivelyDead() || liveTarget(m_attackTarget) ||
		m_order == AICMD_ATTACK_POSITION || (m_order == NO_ORDER && !isIdle()))
		return;
	Object* target = enemyHordeOrUnit(attacker);
	if (target->isEffectivelyDead() || !getObject()->isAbleToAttack())
		return;

	m_attackTarget = target->getID();
	m_chase.take(target->getID(), TheGameLogic->getFrame(), target->getPosition()->x, target->getPosition()->y);
	m_freshOrderAdvance = FALSE;
	if (m_order == NO_ORDER)
	{
		m_orderPosition = *getObject()->getPosition();
		m_chaseGiveUpFrame = source == CMD_FROM_AI ? TheGameLogic->getFrame() + battleChaseFrames(getObject()) : 0;
		m_attackSource = source;
		m_maxShots = maxShots;
		m_forceAttack = FALSE;
	}
	m_attackState = AttackState::None;
	m_freshAttackOrder = FALSE;
	privateIdle(m_attackSource);
	if (RetailTestCommands::tracesCombat())
	{
		std::fprintf(stderr, "TEST horde retaliate %u %u %u\n", TheGameLogic->getFrame(),
			static_cast<unsigned>(getObject()->getID()), static_cast<unsigned>(target->getID()));
		std::fflush(stderr);
	}
}

Bool HordeAIUpdate::firesOwnRangedWeapon(const Object* horde)
{
	const Weapon* weapon = horde->getCurrentWeapon();
	if (!weapon || weapon->getTemplate()->isMeleeWeapon())
		return FALSE;
	Bool direct = FALSE;
	for (const WeaponNugget& nugget : weapon->getTemplate()->getNuggets())
	{
		if (nugget.m_type == WEAPON_NUGGET_HORDE_ATTACK)
			return FALSE;
		if (nugget.dealsDamage() || nugget.m_type == WEAPON_NUGGET_PROJECTILE)
			direct = TRUE;
	}
	return direct;
}

void HordeAIUpdate::aiDoCommand(const AICommandParms* parms)
{
	if (!isAllowedToRespondToAiCommands(parms))
		return;
	if (HordeContain* contain = const_cast<HordeContain*>(HordeContain::get(getObject())))
		contain->admitPendingMembers();
	const auto command = parms->m_cmd;
	if (m_siegeDeployment.carrier != INVALID_ID)
	{
		if (parms->m_cmdSource != CMD_FROM_AI && !m_updatingAnchor)
			m_siegeDeployment = {};
		else if (command == AICMD_ATTACK_OBJECT || command == AICMD_FORCE_ATTACK_OBJECT ||
			command == AICMD_ATTACKMOVE_TO_POSITION || command == AICMD_ATTACK_POSITION ||
			command == AICMD_HUNT || isGuardOrder(command))
			return;
	}
	if (m_updatingAnchor && m_order != NO_ORDER && command == AICMD_ATTACKMOVE_TO_POSITION)
		return;
	if (!m_updatingAnchor)
	{
		setWayCutShort(FALSE);
		m_reformUntil = 0;
		m_rest.receiveOrder(command == AICMD_MOVE_AWAY_FROM_UNIT);
		m_plainRiderMove = FALSE;
		m_startedRiders.clear();
		m_marchStart.begin();
	}
	if (!m_updatingAnchor)
		EmotionTrackerUpdate::interruptScriptedFear(getObject());
	if (command == AICMD_GUARD_RETALIATE)
	{
		respondToAttack(parms->m_obj, parms->m_intValue, parms->m_cmdSource);
		return;
	}

	const Bool external = !m_updatingAnchor &&
		(parms->m_cmdSource == CMD_FROM_PLAYER || parms->m_cmdSource == CMD_FROM_SCRIPT);
	if (external)
		EmotionTrackerUpdate::endQuarrel(getObject());
	const Bool objectAttack = command == AICMD_ATTACK_OBJECT || command == AICMD_FORCE_ATTACK_OBJECT;
	const Bool anchorAttack = objectAttack && firesOwnRangedWeapon(getObject());
	if (!objectAttack || anchorAttack)
		noteIdlePostCommand(*parms);
	if (objectAttack && m_updatingAnchor && m_order == AICMD_ATTACKMOVE_TO_POSITION && parms->m_obj &&
		enemyHordeOrUnit(parms->m_obj)->getID() != m_attackTarget)
	{
		const Object* victim = enemyHordeOrUnit(parms->m_obj);
		const Bool groundUnit = isGroundUnit(victim);
		const Bool chases = chasesOnAttackMove();
		if (chases && !groundUnit && !mayPursue(getObject(), victim))
			return;
		const Bool boundHorde = chases || isBowBoxHorde(getObject());
		if (!HordeLayout::acceptsInternalAttack(TRUE, boundHorde, groundUnit, boundHorde && groundUnit &&
			(chases ? mayChase(getObject(), victim) : bowBoxReaches(getObject(), victim))))
			return;
	}
	if (anchorAttack && m_updatingAnchor && m_order != NO_ORDER)
	{
		AIUpdateInterface::aiDoCommand(parms);
		return;
	}
	if (objectAttack && !anchorAttack)
	{
		if (!parms->m_obj || parms->m_obj->isEffectivelyDead() || parms->m_obj == getObject())
			return;
		if (m_updatingAnchor && (m_attackTarget != INVALID_ID ||
			(m_order != NO_ORDER && m_order != AICMD_ATTACKMOVE_TO_POSITION)))
			return;

		if (parms->m_cmdSource != CMD_FROM_AI)
			StancesBehavior::onExplicitOrder(getObject());
		Object* target = m_updatingAnchor ? enemyHordeOrUnit(parms->m_obj) : parms->m_obj;
		const auto bowAction = idleBowAction(getObject(), target, m_updatingAnchor && m_order == NO_ORDER &&
			command == AICMD_ATTACK_OBJECT && parms->m_cmdSource == CMD_FROM_AI && isIdle(), m_orderHistory.ordered);
		if (bowAction == IdleBowAction::Wait)
			return;
		traceOrder(*parms);
		noteIdlePostCommand(*parms);
		if (!m_updatingAnchor || m_order == NO_ORDER)
		{
			m_plannerOrder = FALSE;
			m_advanceAttempts = 0;
			m_order = m_updatingAnchor ? NO_ORDER : command;
			m_orderPosition = *getObject()->getPosition();
			m_chaseGiveUpFrame = (m_updatingAnchor && parms->m_cmdSource == CMD_FROM_AI)
				? TheGameLogic->getFrame() + battleChaseFrames(getObject()) : 0;
			m_attackSource = parms->m_cmdSource;
			m_maxShots = parms->m_intValue;
			m_forceAttack = command == AICMD_FORCE_ATTACK_OBJECT;
		}
		const Bool sameEnemy = m_attackTarget == target->getID();
		const Bool restartsClock = HordeMelee::orderRestartsClock(external, sameEnemy, isFollowingMeleeMembers());
		m_attackTarget = target->getID();
		m_chase.take(target->getID(), TheGameLogic->getFrame(), target->getPosition()->x, target->getPosition()->y);
		m_freshOrderAdvance = FALSE;
		m_orderHistory.accept(external, true);
		m_bowOrder = {};
		if (const auto* ai = target->getAI(); ai && (external || bowAction == IdleBowAction::Approach))
			m_bowOrder.accept(ai->isMoving(), ai->getMoveStartFrame(), TheGameLogic->getFrame(),
				target->getPosition()->x, target->getPosition()->y);
		m_attackState = bowAction == IdleBowAction::Fire ? AttackState::IdleBow :
			bowAction == IdleBowAction::Approach ? AttackState::BowApproach : AttackState::None;
		const HordeContain* contain = HordeContain::get(getObject());
		m_freshAttackOrder = !m_updatingAnchor && contain &&
			(!contain->isPayloadCreated() || contain->getPayloadFrame() == TheGameLogic->getFrame());
		m_rangedOrderFrame = BuildingReachRules::repeatedHandOverFrame(sameEnemy, m_rangedOrderFrame,
			BuildingReachRules::rangedHandOverFrame(external, m_freshAttackOrder,
				m_updatingAnchor && m_order == NO_ORDER, TheGameLogic->getFrame()));
		if (!contain || m_updatingAnchor || parms->m_cmdSource == CMD_FROM_AI)
		{
			privateIdle(m_attackSource);
			return;
		}
		idleSelf(m_attackSource);
		for (Object* member : *contain->getContainedItemsList())
		{
			AIUpdateInterface* ai = member->getAI();
			if (!ai)
				continue;
			Object* victim = ai->getGoalObject();
			const Weapon* weapon = member->getCurrentWeapon();
			if (!BuildingReachRules::keepsVictimOnOrder(ai->isAttacking(), victim == target,
				victim && !victim->isEffectivelyDead() && HordeContain::getAnchor(victim) == target,
				!weapon || weapon->getTemplate()->isMeleeWeapon()))
			{
				ai->aiIdle(m_attackSource);
				if (restartsClock && !member->isEffectivelyDead())
					const_cast<HordeContain*>(contain)->restartAmoebaClock(member, activeMelee(getObject(), *contain));
			}
		}
		if (!contain->isPayloadCreated() && hasPrimaryMeleeWeapon(getObject()))
		{
			const_cast<HordeContain*>(contain)->createDuePayload();
			setWakeFrame(getObject(), UPDATE_SLEEP(0));
		}
		return;
	}

	traceOrder(*parms);
	if (command == AICMD_MOVE_AWAY_FROM_UNIT && m_order != NO_ORDER)
	{
		m_advanceAttempts = 0;
		AIUpdateInterface::aiDoCommand(parms);
		return;
	}

	m_plannerOrder = FALSE;
	m_advanceAttempts = 0;
	m_order = NO_ORDER;
	m_attackTarget = INVALID_ID;
	m_chaseGiveUpFrame = 0;
	m_attackState = AttackState::None;
	m_freshAttackOrder = FALSE;
	m_rangedOrderFrame = 0;
	m_freshOrderAdvance = FALSE;
	if (isGuardOrder(command) || command == AICMD_ATTACKMOVE_TO_POSITION ||
		command == AICMD_ATTACK_POSITION || command == AICMD_HUNT)
	{
		if (parms->m_cmdSource != CMD_FROM_AI)
			StancesBehavior::onExplicitOrder(getObject());
		m_orderHistory.accept(external, command != AICMD_HUNT);
		m_order = command;
		m_freshOrderAdvance = command == AICMD_ATTACKMOVE_TO_POSITION;
		m_orderPosition = parms->m_pos;
		m_guardObject = command == AICMD_GUARD_OBJECT && parms->m_obj ? parms->m_obj->getID() : INVALID_ID;
		m_guardArea = isAreaGuardOrder(command) && parms->m_polygon ? parms->m_polygon->getID() : -1;
		m_guardMode = isGuardOrder(command) ? (GuardMode)parms->m_intValue : GUARDMODE_NORMAL;
		m_attackSource = parms->m_cmdSource;
		m_maxShots = isGuardOrder(command) || command == AICMD_HUNT ? NO_MAX_SHOTS_LIMIT : parms->m_intValue;
		m_forceAttack = FALSE;
		privateIdle(m_attackSource);
		return;
	}

	const Bool plainMove = command == AICMD_MOVE_TO_POSITION || command == AICMD_MOVE_TO_POSITION_EVEN_IF_SLEEPING ||
		command == AICMD_MOVE_TO_POSITION_AND_ORIENT;
	m_orderHistory.accept(external, plainMove || command == AICMD_MOVE_TO_OBJECT ||
		command == AICMD_FOLLOW_USER_PATH || command == AICMD_FOLLOW_WAYPOINT_PATH ||
		command == AICMD_FOLLOW_WAYPOINT_PATH_EXACT || command == AICMD_ATTACKMOVE_TO_POSITION_AND_ORIENT ||
		command == AICMD_ATTACK_TEAM || command == AICMD_ATTACK_AREA || command == AICMD_GUARD_TEAM);
	if (plainMove && !m_updatingAnchor)
	{
		m_plainRiderMove = getObject()->isKindOf(KINDOF_CAVALRY);
		const Coord3D& start = *getObject()->getPosition();
		m_rest.begin(parms->m_cmdSource == CMD_FROM_SCRIPT ? LogicRate::RestSource::Script
			: parms->m_cmdSource == CMD_FROM_PLAYER ? LogicRate::RestSource::Player : LogicRate::RestSource::None,
			{start.x, start.y}, {parms->m_pos.x, parms->m_pos.y}, m_nextMoveIsSeparate,
			TheGameLogic->getFrame());
	}

	AIUpdateInterface::aiDoCommand(parms);
}

HordeAIUpdate* HordeAIUpdate::getForSeparateMove(Object* object)
{
	if (!object || !HordeContain::get(object) || !object->isKindOf(KINDOF_LARGE_RECTANGLE_PATHFIND) ||
		object->isKindOf(KINDOF_AIRCRAFT) || object->getContainedBy() || object->isEffectivelyDead())
		return nullptr;
	auto* ai = dynamic_cast<HordeAIUpdate*>(object->getAI());
	return ai && ai->isDoingGroundMovement() ? ai : nullptr;
}

void HordeAIUpdate::moveSeparately(const Coord3D& destination)
{
	m_nextMoveIsSeparate = TRUE;
	aiMoveToPosition(&destination, CMD_FROM_PLAYER);
	m_nextMoveIsSeparate = FALSE;
}

Real HordeAIUpdate::getClaimBearing(RestOrder::Point pathEnd) const
{
	return PathfindReachRules::marchBearing(m_rest.marchTo(pathEnd), getObject()->getOrientation());
}

std::optional<RestOrder::Point> HordeAIUpdate::getSeparateMoveEnd()
{
	if (!isMovingSeparately() || isFollowingRetailGroupRoute())
		return std::nullopt;
	if (getTemporaryStateID() == AI_MOVE_OUT_OF_THE_WAY)
	{
		const Coord3D& requested = *friend_getRequestedDestination();
		return m_rest.endWhileSteppingAside({requested.x, requested.y});
	}
	std::optional<RestOrder::Point> pathEnd;
	if (const PathNode* last = !isWaitingForPath() && getPath() ? getPath()->getLastNode() : nullptr)
		pathEnd = RestOrder::Point{last->getPosition()->x, last->getPosition()->y};
	return m_rest.claimedEnd(isWaitingForPath(), TheGameLogic->getFrame(), pathEnd);
}

void HordeAIUpdate::onPathQueued(Bool accepted)
{
	if (!m_rest.separate || getTemporaryStateID() != INVALID_STATE_ID)
		return;
	const Coord3D& requested = *friend_getRequestedDestination();
	m_rest.notePathRequest(accepted != FALSE, TheGameLogic->getFrame(), {requested.x, requested.y});
}

LogicRate::RestOffset HordeAIUpdate::restOffsetFor(const Coord3D& pathEnd) const
{
	if (!getObject()->isKindOf(KINDOF_LARGE_RECTANGLE_PATHFIND) || !isMovingToPlainDestination())
		return {0.0f, 0.0f};
	return m_rest.offsetFor({pathEnd.x, pathEnd.y});
}

void HordeAIUpdate::adoptRestEnd(const Coord3D& ordered, const Coord3D& pathEnd)
{
	m_rest.adoptEnd({ordered.x, ordered.y}, {pathEnd.x, pathEnd.y});
}

Bool HordeAIUpdate::shiftRestEnd(Coord3D& pathEnd)
{
	const LogicRate::RestOffset rest = restOffsetFor(pathEnd);
	if (rest.x == 0.0f && rest.y == 0.0f)
		return FALSE;
	const Coord3D ordered = pathEnd;
	pathEnd.x += rest.x;
	pathEnd.y += rest.y;
	adoptRestEnd(ordered, pathEnd);
	return TRUE;
}

void HordeAIUpdate::claimCellOfRestEnd(Coord3D& goal) const
{
	const RestOrder::Point ordered = m_rest.orderedFor({goal.x, goal.y});
	goal.x = ordered.x;
	goal.y = ordered.y;
}

Bool HordeAIUpdate::hasStoppedAtPlainDestination()
{
	const Locomotor* locomotor = getCurLocomotor();
	const PhysicsBehavior* physics = getObject()->getPhysics();
	if (!isMoving() || !locomotor || !physics || !getPath())
		return FALSE;
	return LogicRate::hordeAnchorHasStoppedAtDestination(isMovingToPlainDestination(), getLocomotorDistanceToGoal(FALSE),
		locomotor->getCloseEnoughDist(), physics->getVelocityMagnitude());
}

Bool HordeAIUpdate::isEnteringAtPoint() const
{
	const Object* target = const_cast<HordeAIUpdate*>(this)->getEnterTarget();
	ContainModuleInterface* contain = target ? target->getContain() : nullptr;
	const OpenContain* open = contain ? contain->asOpenContain() : nullptr;
	return open && open->getHordeEntryOffset();
}

Bool HordeAIUpdate::hasGuardOrder() const
{
	return isGuardOrder(m_order);
}

Bool HordeAIUpdate::issuePlannerOrder(Object* target, const Coord3D& position)
{
	if (m_siegeDeployment.carrier != INVALID_ID)
		return FALSE;
	dropIdlePost();
	AICommandParms parms(target ? AICMD_ATTACK_OBJECT : AICMD_ATTACKMOVE_TO_POSITION, CMD_FROM_AI);
	parms.m_obj = target;
	parms.m_pos = position;
	parms.m_intValue = NO_MAX_SHOTS_LIMIT;
	if ((target && (target->isEffectivelyDead() || getObject()->getRelationship(target) != ENEMIES)) ||
		!isAllowedToRespondToAiCommands(&parms))
		return FALSE;
	aiDoCommand(&parms);
	m_plannerOrder = TRUE;
	m_plannerOrderFrame = TheGameLogic->getFrame();
	m_blockedPlannerRevision = 0;
	return TRUE;
}

Object* HordeAIUpdate::updateOrder(Object* anchor, Object* target, Bool refresh)
{
	if (m_order == NO_ORDER || m_order == AICMD_ATTACK_POSITION ||
		m_order == AICMD_ATTACK_OBJECT || m_order == AICMD_FORCE_ATTACK_OBJECT)
		return target;

	Coord3D position = m_orderPosition;
	const Bool guard = isGuardOrder(m_order);
	const PolygonTrigger* area = isAreaGuardOrder(m_order) && m_guardArea >= 0
		? PolygonTrigger::getPolygonTriggerByID(m_guardArea) : nullptr;
	const Object* guardObject = m_order == AICMD_GUARD_OBJECT ? liveTarget(m_guardObject) : nullptr;
	if ((m_order == AICMD_GUARD_OBJECT && !guardObject) || (isAreaGuardOrder(m_order) && (!area || area->isRetired())))
	{
		m_order = NO_ORDER;
		m_attackTarget = INVALID_ID;
		m_attackState = AttackState::None;
		privateIdle(m_attackSource);
		return nullptr;
	}
	if (area && m_order == AICMD_GUARD_AREA)
		area->getCenterPoint(&position);
	else if (guardObject)
		position = *guardObject->getPosition();

	const Real vision = guard ? AI::getAdjustedVisionRangeForObject(anchor, AI_VISIONFACTOR_OWNERTYPE | AI_VISIONFACTOR_MOOD) : 0.0f;
	HordeGuardFilter filter(position, vision, area, m_guardMode);
	if (target && guard && m_guardMode == GUARDMODE_GUARD_WITHOUT_PURSUIT && !filter.allow(target))
	{
		m_attackTarget = INVALID_ID;
		m_attackState = AttackState::None;
		privateIdle(m_attackSource);
		target = nullptr;
	}
	if (target || (!refresh && m_order != AICMD_ATTACKMOVE_TO_POSITION))
		return target;

	switch (m_order)
	{
		case AICMD_ATTACKMOVE_TO_POSITION:
		{
			BowBoxReachFilter boxReach(anchor);
			HordeChaseFilter chaseReach(anchor);
			const Bool chases = chasesOnAttackMove();
			PartitionFilter* reach = chases ? static_cast<PartitionFilter*>(&chaseReach) :
				isBowBoxHorde(anchor) ? &boxReach : nullptr;
			target = getNextMoodTarget(TRUE, FALSE, FALSE, chases ? CHASE_SEARCH_RADIUS : bowAttackMoveRadius(anchor),
				FALSE, reach);
			break;
		}
		case AICMD_HUNT:
			target = TheAI->findClosestEnemy(anchor, 9999.9f, AI::CAN_ATTACK, getAttackInfo());
			break;
		default:
		{
			Coord3D scanCenter = position;
			if (area)
				area->getCenterPoint(&scanCenter);
			const Real range = area ? area->getRadius() : vision;
			const Coord3D& origin = *anchor->getPosition();
			const Real rangeFromAnchor = range + std::abs(origin.x - scanCenter.x) + std::abs(origin.y - scanCenter.y);
			UnsignedInt qualifiers = AI::CAN_ATTACK | AI::ATTACK_BUILDINGS;
			if (!area && !guardObject && distanceSquared(origin, position) <= 16.0f)
				qualifiers |= AI::USE_HORDE_VISION;
			target = TheAI->findClosestEnemy(anchor, rangeFromAnchor, qualifiers, getAttackInfo(), &filter);
			break;
		}
	}
	if (target)
	{
		target = enemyHordeOrUnit(target);
		m_attackTarget = target->getID();
		m_chase.take(target->getID(), TheGameLogic->getFrame(), target->getPosition()->x, target->getPosition()->y);
		m_freshOrderAdvance = FALSE;
		return target;
	}
	if (!HordeLayout::shouldAdvanceHordeOrder(refresh, m_freshOrderAdvance))
		return nullptr;

	if (m_order != AICMD_HUNT)
	{
		if (distanceSquared(*anchor->getPosition(), position) > 16.0f)
		{
			if (isIdle() || distanceSquared(*getGoalPosition(), position) > 16.0f)
				advance(position);
		}
		else if (m_order == AICMD_ATTACKMOVE_TO_POSITION)
		{
			m_order = NO_ORDER;
			m_freshOrderAdvance = FALSE;
		}
	}
	return nullptr;
}

Bool HordeAIUpdate::asksAgainAfterShortWay() const
{
	const Player* player = getObject()->getControllingPlayer();
	return m_order == AICMD_ATTACKMOVE_TO_POSITION && RouteMapView::asksAgainAfterShortWay(m_wayCutShort != FALSE,
		player && player->getPlayerType() == PLAYER_COMPUTER, m_attackTarget != INVALID_ID);
}

void HordeAIUpdate::advance(const Coord3D& position)
{
	m_freshOrderAdvance = FALSE;
	if (isWaitingForPath())
		return;
	const Bool retry = asksAgainAfterShortWay();
	if (retry)
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (!m_askAgainFrame)
			m_askAgainFrame = frame + LOGICFRAMES_PER_SECOND;
		if (frame < m_askAgainFrame)
			return;
		m_askAgainFrame = 0;
	}
	if (m_attackTarget != INVALID_ID)
		m_advanceAttempts = 0;
	else if (m_order == AICMD_ATTACKMOVE_TO_POSITION || m_plannerOrder)
	{
		const Coord3D& origin = *getObject()->getPosition();
		const UnsignedInt revision = TheAI->pathfinder()->getRetailRouteRevision();
		const Bool cameNearer = m_advanceAttempts && distanceSquared(m_advanceOrigin, origin) > sqr(FORMATION_REPATH_DISTANCE) &&
			distanceSquared(origin, position) < distanceSquared(m_advanceOrigin, position);
		const auto step = RouteMapView::advanceStep(m_advanceAttempts, MAX_ADVANCE_ATTEMPTS,
			m_advanceRouteRevision != revision || cameNearer, m_plannerOrder != FALSE, retry != FALSE);
		if (step.givesUp)
		{
			if (step.blocksAdvance)
				m_blockedPlannerRevision = m_advanceRouteRevision;
			m_order = NO_ORDER;
			m_attackTarget = INVALID_ID;
			m_attackState = AttackState::None;
			m_plannerOrder = FALSE;
			privateIdle(m_attackSource);
			return;
		}
		m_advanceAttempts = step.attempts;
		if (step.attempts == 1)
			m_advanceOrigin = origin;
		m_advanceRouteRevision = revision;
	}
	privateMoveToPosition(&position, m_attackSource);
}

void HordeAIUpdate::approach(const Coord3D& position, Bool inRange, AttackState moving)
{
	m_attackState = inRange ? AttackState::Engaged : moving;
	if (!inRange)
		m_freshAttackOrder = FALSE;
	if (inRange && isMoving())
		privateIdle(m_attackSource);
	else if (!inRange && (isIdle() || distanceSquared(*getGoalPosition(), position) > 100.0f))
	{
		if (chasesOnAttackMove() && !m_chase.follows(TheGameLogic->getFrame()))
			return;
		advance(position);
	}
}

Bool HordeAIUpdate::chasesOnAttackMove() const
{
	const Object* horde = getObject();
	const HordeContain* contain = HordeContain::get(horde);
	return m_order == AICMD_ATTACKMOVE_TO_POSITION && contain && !horde->isKindOf(KINDOF_SIEGEENGINE) &&
		attackRanks(*contain).chasesOnAttackMove(isHumanOwned(horde), isBowBoxHorde(horde));
}

Bool HordeAIUpdate::scansAllRound() const
{
	return chasesOnAttackMove();
}

Bool HordeAIUpdate::isFootAttack() const
{
	const Object* horde = getObject();
	const HordeContain* contain = HordeContain::get(horde);
	if ((m_order != AICMD_ATTACK_OBJECT && m_order != AICMD_FORCE_ATTACK_OBJECT) || horde->isKindOf(KINDOF_CAVALRY) ||
		!contain || contain->isAodFormation() || !HordeContain::get(liveTarget(m_attackTarget)))
		return FALSE;
	const auto& members = *contain->getContainedItemsList();
	return std::any_of(members.begin(), members.end(), [contain](const Object* member) {
		const Weapon* weapon = member->getCurrentWeapon();
		return weapon && !member->isEffectivelyDead() && contain->rankCanAttack(member) &&
			weapon->getTemplate()->isMeleeWeapon();
	});
}

Bool HordeAIUpdate::allowsIdleScan() const
{
	const Bool attackMove = m_order == AICMD_ATTACKMOVE_TO_POSITION;
	return HordeLayout::idleScanRuns(attackMove, attackMove && isBowBoxHorde(getObject()));
}

Bool HordeAIUpdate::processCollision(PhysicsBehavior* physics, Object* other)
{
	if (m_attackState == AttackState::Charge || (m_attackState != AttackState::None && isFootAttack()))
		return FALSE;
	return AIUpdateInterface::processCollision(physics, other);
}

Bool HordeAIUpdate::canComputeQuickPath()
{
	if (m_attackState == AttackState::Charge || (m_attackState != AttackState::None && isFootAttack()))
	{
		const Object* horde = getObject();
		const Object* target = liveTarget(m_attackTarget);
		if (target && TheAI->pathfinder()->isGroundPathPassable(horde->getCrusherLevel() > 0, *horde->getPosition(),
			horde->getLayer(), *target->getPosition(), 1))
			return TRUE;
	}
	return AIUpdateInterface::canComputeQuickPath();
}

void HordeAIUpdate::startSiegeDeployment(ObjectID carrier, ObjectID wall)
{
	aiIdle(CMD_FROM_AI);
	m_siegeDeployment = {carrier, wall, TheGameLogic->getFrame() + 1, SiegeDeploymentPhase::Follow};
}

Bool HordeAIUpdate::advanceSiegeDeployment()
{
	if (m_siegeDeployment.carrier == INVALID_ID)
		return FALSE;

	Object* carrier = liveTarget(m_siegeDeployment.carrier);
	const auto* siege = SiegeAIUpdate::find(carrier);
	if (!siege || !siege->isUsingDock() || !liveTarget(m_siegeDeployment.wall) ||
		carrier->getControllingPlayer() != getObject()->getControllingPlayer())
	{
		m_siegeDeployment = {};
		privateIdle(CMD_FROM_AI);
		return FALSE;
	}
	if (m_siegeDeployment.phase == SiegeDeploymentPhase::Board)
	{
		if (getEnterTarget() == carrier || getObject()->getContainedBy() == carrier)
			return TRUE;
		m_siegeDeployment = {};
		return FALSE;
	}
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!siege->isDocked())
	{
		m_siegeDeployment.phase = SiegeDeploymentPhase::Follow;
		if (frame >= m_siegeDeployment.nextFrame && (isIdle() || getGoalObject() != carrier))
			privateMoveToObject(carrier, CMD_FROM_AI);
		return TRUE;
	}
	if (m_siegeDeployment.phase == SiegeDeploymentPhase::Follow)
	{
		m_siegeDeployment.phase = SiegeDeploymentPhase::Wait;
		m_siegeDeployment.nextFrame = frame + LOGICFRAMES_PER_SECOND;
		privateIdle(CMD_FROM_AI);
	}
	if (frame >= m_siegeDeployment.nextFrame)
	{
		Coord3D landing;
		if (!siege->getReleasePosition(landing))
		{
			m_siegeDeployment = {};
			return FALSE;
		}
		m_siegeDeployment.phase = SiegeDeploymentPhase::Board;
		aiEnter(carrier, CMD_FROM_AI);
	}
	return TRUE;
}

Bool HordeAIUpdate::riderStarted(ObjectID id) const
{
	return std::find(m_startedRiders.begin(), m_startedRiders.end(), id) != m_startedRiders.end();
}

void HordeAIUpdate::markRiderStarted(ObjectID id)
{
	if (!riderStarted(id))
		m_startedRiders.push_back(id);
}

void HordeAIUpdate::markWalkedToNewPlace(ObjectID id)
{
	if (std::find(m_reformWalkers.begin(), m_reformWalkers.end(), id) == m_reformWalkers.end())
		m_reformWalkers.push_back(id);
}

void HordeAIUpdate::markMarchingMembers(const HordeContain& horde)
{
	for (const Object* member : *horde.getContainedItemsList())
	{
		const PhysicsBehavior* physics = member->getPhysics();
		const Locomotor* walker = member->getAI() ? member->getAI()->getCurLocomotor() : nullptr;
		if (!physics || !walker)
			continue;
		const Coord3D& velocity = *physics->getVelocity();
		const Real step = WWMath::SqrtfOrigin(sqr(velocity.x) + sqr(velocity.y));
		if (HordeLayout::marchesIntoReform(step, walker->getMaxSpeedForCondition(member->getBodyModule()->getDamageState(), member)))
			markWalkedToNewPlace(member->getID());
	}
}

Bool HordeAIUpdate::haveAllWalkedToNewPlaces(const HordeContain& horde) const
{
	for (const Object* member : *horde.getContainedItemsList())
	{
		const AIUpdateInterface* ai = member->getAI();
		const Bool cannotWalk = member->isEffectivelyDead() || member->isDisabled() || !ai || !ai->isIdle() || ai->hasMemberRoute();
		if (!cannotWalk && std::find(m_reformWalkers.begin(), m_reformWalkers.end(), member->getID()) == m_reformWalkers.end())
			return FALSE;
	}
	return TRUE;
}

void HordeAIUpdate::endCavalryReform()
{
	m_cavalryReforming = FALSE;
	m_reformPlacesChanged = FALSE;
	m_reformWalkers.clear();
}

void HordeAIUpdate::delayCavalryRiders(Real turn, Bool heldHeading)
{
	if (m_attackTarget == INVALID_ID && !isCharging())
		m_cavalryWakeFrame = HordeLayout::cavalryRiderWakeFrame(TheGameLogic->getFrame(), turn, heldHeading);
}

void HordeAIUpdate::dropIdlePostTarget()
{
	getStateMachine()->markAttackExit(TheGameLogic->getFrame());
	m_attackTarget = INVALID_ID;
	m_chaseGiveUpFrame = 0;
	m_attackState = AttackState::None;
	m_freshAttackOrder = FALSE;
	if (const HordeContain* contain = HordeContain::get(getObject()))
		for (Object* member : *contain->getContainedItemsList())
			if (AIUpdateInterface* ai = member->getAI(); ai && ai->isAttacking())
				ai->aiIdle(CMD_FROM_AI);
}

Bool HordeAIUpdate::isFreeForIdlePost() const
{
	const Object* horde = getObject();
	const HordeContain* contain = HordeContain::get(horde);
	Bool humanBows = FALSE;
	if (contain && isHumanOwned(horde))
	{
		const HordeAttackRanks ranks = attackRanks(*contain);
		humanBows = ranks.ranged && !ranks.melee;
	}
	return IdlePost::isFree(hasOrderInForce(), liveTarget(m_attackTarget) != nullptr, humanBows);
}

Bool HordeAIUpdate::targetsIdleEnemy(Object* enemy)
{
	return m_attackTarget == enemyHordeOrUnit(enemy)->getID() || AIUpdateInterface::targetsIdleEnemy(enemy);
}

void HordeAIUpdate::takeFromIdlePost(Object* enemy)
{
	m_updatingAnchor = TRUE;
	AIUpdateInterface::takeFromIdlePost(enemy);
	m_updatingAnchor = FALSE;
}

UpdateSleepTime HordeAIUpdate::update()
{
	if (advanceSiegeDeployment())
	{
		m_updatingAnchor = TRUE;
		AIUpdateInterface::update();
		m_updatingAnchor = FALSE;
		return UPDATE_SLEEP_NONE;
	}
	Object* horde = getObject();
	Object* target = liveTarget(m_attackTarget);
	if (m_plannerOrder && target && horde->getRelationship(target) != ENEMIES)
	{
		if (m_order == AICMD_ATTACK_OBJECT)
		{
			m_order = NO_ORDER;
			m_plannerOrder = FALSE;
		}
		m_attackTarget = INVALID_ID;
		m_attackState = AttackState::None;
		privateIdle(m_attackSource);
		target = nullptr;
	}
	const HordeAIUpdateModuleData* moveData = getHordeAIUpdateModuleData();
	const Bool comboEnabled = moveData->m_comboLocomotorSet.compareNoCase("SET_COMBO") == 0;
	const Real comboAttackDistance = moveData->m_comboLocoAttackDistance;
	const auto useComboForTarget = [&](const Object* enemy) {
		return !enemy || horde->getRelationship(enemy) != ENEMIES ||
			distanceSquared(*horde->getPosition(), *enemy->getPosition()) > sqr(comboAttackDistance);
	};
	if (comboEnabled)
		setRetailComboLocomotor(useComboForTarget(target));
	const Real facingBefore = horde->getOrientation();
	const Coord3D posBefore = *horde->getPosition();
	const Bool facingOrder = getCurrentStateID() == AI_FACE_POSITION || getCurrentStateID() == AI_FACE_OBJECT;
	Path* path = getPath();
	const PathNode* end = path ? path->getLastNode() : nullptr;
	const Locomotor* locomotor = getCurLocomotor();
	const Bool reachingOrderEnd = m_order == AICMD_ATTACKMOVE_TO_POSITION && m_attackTarget == INVALID_ID &&
		end && locomotor && distanceSquared(*getGoalPosition(), m_orderPosition) <= 16.0f &&
		distanceSquared(*horde->getPosition(), *end->getPosition()) < sqr(locomotor->getCloseEnoughDist());
	if (const HordeContain* reformed = HordeContain::get(horde); reformed && m_cavalryReforming && isMoving() && reformed->usesCavalryStart())
	{
		if (HordeLayout::endsCavalryReform(reformed->isHeadingAligned(facingBefore) != FALSE, m_reformPlacesChanged != FALSE,
			haveAllWalkedToNewPlaces(*reformed) != FALSE))
			endCavalryReform();
	}
	using Release = HordeLayout::MeleeRelease;
	const auto checkRelease = [&](const Object* victim) {
		if (!victim || isEngaging() || !hasMeleeWeapon(horde) || horde->getContainedBy() || horde->isEffectivelyDead())
			return Release::Legacy;
		const HordeContain* group = HordeContain::get(horde);
		if (!group || group->isAodFormation())
			return Release::Legacy;
		const auto& members = *group->getContainedItemsList();
		const Bool enemyHorde = HordeContain::get(victim) != nullptr;
		if (enemyHorde && horde->isKindOf(KINDOF_CAVALRY) && canTrample(members, *horde, victim))
			return Release::Legacy;
		if (!attackRanks(*group).usesMeleeRelease(!group->getActiveFormation()->m_ranksThatStopAdvance.empty()))
			return Release::Legacy;
		const Bool crush = m_attackState == AttackState::None && !enemyHorde && !victim->isKindOf(KINDOF_STRUCTURE) &&
			group->riderRanks().usesCrushApproach(horde->getTemplate()->getRotWKObjectData().useCrushAttack,
				locomotor && locomotor->getAppearance() != LOCO_HORDE);
		return HordeLayout::meleeRelease(distanceSquared(*horde->getPosition(), *victim->getPosition()),
			horde->getGeometryInfo().getBoundingCircleRadius(), structureAwareTargetRadius(*horde, victim),
			horde->getCurrentWeapon()->getAttackRange(horde), PATHFIND_CELL_SIZE_F,
			m_attackState == AttackState::None,
			crush, horde->getCrusherLevel(), victim->getCrushableLevel(), horde->isKindOf(KINDOF_COMBO_HORDE));
	};
	const Bool repathBow = isWalkingToBowRange() && target && !isWaitingForPath() &&
		m_bowOrder.shouldRepath(TheGameLogic->getFrame(), posBefore.x, posBefore.y,
			target->getPosition()->x, target->getPosition()->y);
	const ObjectID checkedTarget = m_attackTarget;
	Release release = checkRelease(target);
	if (release == Release::Engage && isMoving())
		privateIdle(m_attackSource);
	m_updatingAnchor = TRUE;
	AIUpdateInterface::update();
	m_updatingAnchor = FALSE;
	locomotor = getCurLocomotor();
	if (reachingOrderEnd && isIdle() && m_attackTarget == INVALID_ID && !asksAgainAfterShortWay())
	{
		if (m_plannerOrder && distanceSquared(*horde->getPosition(), m_orderPosition) >
			sqr(std::max(FORMATION_REPATH_DISTANCE, horde->getGeometryInfo().getBoundingCircleRadius())))
			m_blockedPlannerRevision = m_advanceRouteRevision;
		m_order = NO_ORDER;
		m_freshOrderAdvance = FALSE;
	}

	const HordeContain* contain = HordeContain::get(horde);
	if (!contain || horde->isEffectivelyDead() || (horde->getContainedBy() != nullptr))
		return UPDATE_SLEEP_NONE;
	const Real turn = stdAngleDiff(horde->getOrientation(), facingBefore);
	const Bool faceReform = facingOrder && !contain->isAodFormation() && turn != 0.0f;
	const Bool cavalry = horde->isKindOf(KINDOF_CAVALRY);
	if (contain->usesCavalryStart())
	{
		m_cavalryTurn = turn;
		if (!isMoving() || target || faceReform || isCharging() || TheGameLogic->getFrame() > m_cavalryWakeFrame)
			m_cavalryWakeFrame = 0;
		if (faceReform || (locomotor && fabs(turn) > locomotor->getMaxTurnWithoutReform()))
		{
			const_cast<HordeContain*>(contain)->reassignSlotsByPosition(fabs(turn));
			m_plainRiderMove = FALSE;
			m_cavalryTurn = 0.0f;
			m_cavalryReforming = TRUE;
			m_reformPlacesChanged = horde->isKindOf(KINDOF_COMBO_HORDE);
			m_reformWalkers.clear();
			if (m_reformPlacesChanged)
				markMarchingMembers(*contain);
		}
		else if (isMoving() && locomotor &&
			locomotor->getRetailScalarSpeed() <= 0.25f * locomotor->getMaxSpeedForCondition(horde->getBodyModule()->getDamageState(), horde) &&
			!contain->isHeadingAligned(horde->getOrientation()))
		{
			m_cavalryReforming = TRUE;
		}
		if (!isMoving())
		{
			endCavalryReform();
			m_marchStart.begin();
		}
	}
	else if (HordeLayout::needsFootReform(faceReform, contain->isAodFormation(), fabs(turn),
		locomotor ? locomotor->getMaxTurnWithoutReform() : FORMATION_REFORM_ANGLE))
	{
		const_cast<HordeContain*>(contain)->reassignSlotsByPosition(fabs(turn), &posBefore);
	}

	target = liveTarget(m_attackTarget);
	if (target && m_order == AICMD_ATTACKMOVE_TO_POSITION && m_attackState == AttackState::Engaged &&
		isHumanOwned(horde) && isGroundUnit(target) && isBowBoxHorde(horde) &&
		HordeAttackRanks::targetGotAway(distanceSquared(*horde->getPosition(), *target->getPosition()),
			horde->getCurrentWeapon()->getBonusAttackRange(horde)) &&
		!bowBoxReaches(horde, target))
		target = nullptr;
	if (target && chasesOnAttackMove() && !mayPursue(horde, target))
		target = nullptr;
	if (m_attackState == AttackState::IdleBow)
	{
		const auto action = idleBowAction(horde, target, m_order == NO_ORDER, m_orderHistory.ordered);
		if (action == IdleBowAction::Wait)
			target = nullptr;
		else if (action == IdleBowAction::Normal)
			m_attackState = AttackState::None;
	}
	if (!target && m_attackTarget != INVALID_ID)
	{
		getStateMachine()->markAttackExit(TheGameLogic->getFrame());
		m_freshOrderAdvance = m_order == AICMD_ATTACKMOVE_TO_POSITION;
		m_attackTarget = INVALID_ID;
		if (m_order == AICMD_ATTACK_OBJECT || m_order == AICMD_FORCE_ATTACK_OBJECT)
			m_order = NO_ORDER;
		m_chaseGiveUpFrame = 0;
		m_attackState = AttackState::None;
		m_freshAttackOrder = FALSE;
		privateIdle(m_attackSource);
	}
	if (getIdlePost().phase != IdlePost::Phase::None)
	{
		followIdlePost(target);
		target = liveTarget(m_attackTarget);
	}
	if (isEngaging() && target && hasMeleeWeapon(horde))
		horde->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_MELEE_ATTACKING));
	else
		horde->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_MELEE_ATTACKING));

	const UnsignedInt refreshInterval = std::max(1u, LogicRate::HORDE_REFRESH_STEPS);
	const Bool refresh = (TheGameLogic->getFrame() + horde->getID()) % refreshInterval == 0;
	const Object* previousEngagement = isEngaging() && m_attackState != AttackState::MixedRanged ? target : nullptr;
	target = updateOrder(horde, target, refresh);
	if (m_order == NO_ORDER)
		m_plannerOrder = FALSE;
	if (!isAtRest())
		EmotionTrackerUpdate::endQuarrel(horde);
	else
		EmotionTrackerUpdate::validateQuarrel(horde);
	const auto* stances = StancesBehavior::find(horde);
	const Bool autonomous = stances && m_order == NO_ORDER && m_attackSource == CMD_FROM_AI;
	const auto* formation = contain->getActiveFormation();
	const auto* melee = &activeMelee(horde, *contain);
	const Bool hold = autonomous && (StancesBehavior::holdsGround(stances->getStance()) ||
		melee->name.compareNoCase("HoldGround") == 0);
	const Bool defend = autonomous && stances->getStance() == AttributeModifierRules::STANCE_BATTLE;
	if (target && defend && !getIdlePost().ownsLeash())
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (m_chaseGiveUpFrame == 0)
			m_chaseGiveUpFrame = frame + battleChaseFrames(horde);
		if (horde->testStatus(OBJECT_STATUS_IS_MELEE_ATTACKING) || hasRecentContact())
			m_chaseGiveUpFrame = std::max(m_chaseGiveUpFrame, frame + CONTACT_CHASE_EXTEND_SECONDS * LOGICFRAMES_PER_SECOND);
		const Real guardRange = battleGuardRange(horde);
		const Real targetLimit = guardRange + AI::getAdjustedVisionRangeForObject(horde, AI_VISIONFACTOR_MOOD);
		const Bool expired = m_chaseGiveUpFrame > 0 && frame >= m_chaseGiveUpFrame;
		const Bool targetOutside = targetLimit > 0.0f &&
			distanceSquared(m_orderPosition, *target->getPosition()) > sqr(targetLimit);
		const Bool selfOutside = guardRange > 0.0f &&
			distanceSquared(m_orderPosition, *horde->getPosition()) > sqr(guardRange);
		if (expired || targetOutside || selfOutside)
		{
			const Coord3D origin = m_orderPosition;
			m_attackTarget = INVALID_ID;
			m_chaseGiveUpFrame = 0;
			m_attackState = AttackState::None;
			if (distanceSquared(*horde->getPosition(), origin) > 16.0f)
				privateMoveToPosition(&origin, CMD_FROM_AI);
			else if (isMoving())
				privateIdle(CMD_FROM_AI);
			target = nullptr;
		}
	}
	if (target && checkedTarget != target->getID())
		release = checkRelease(target);
	const Bool attackGround = m_order == AICMD_ATTACK_POSITION;
	const auto& members = *contain->getContainedItemsList();
	const Weapon* hordeWeapon = horde->getCurrentWeapon();
	const Real contactDistance = std::max(8.0f, formation->m_meleeAttackLeashDistance);
	const Bool rangedFinder = target && hordeWeapon && !hordeWeapon->getTemplate()->isMeleeWeapon() &&
		hordeWeapon->getAttackRange(horde) > contactDistance;
	const Bool finderInRange = rangedFinder && hordeWeapon->isWithinAttackRange(horde, target);
	const HordeAttackRanks ranks = finderInRange ? attackRanks(*contain) : HordeAttackRanks{};
	const Bool mixedRanged = ranks.engageAtRange(rangedFinder, finderInRange);
	if (m_attackState == AttackState::MixedRanged && !mixedRanged)
		m_attackState = AttackState::None;
	const Bool idleBow = m_attackState == AttackState::IdleBow;
	const Bool wasEngaging = isEngaging() && (!idleBow || checkedTarget == m_attackTarget);
	const Bool wasOpening = isOpeningAmoebaAttack();
	const Bool autonomousMelee = autonomous && !hold && target && hasMeleeWeapon(horde);
	if (!autonomousMelee || !wasEngaging)
		m_engagement = {};
	const Bool keepEngaged = autonomousMelee && wasEngaging &&
		m_engagement.remainsStationary(target->getID(), target->getPosition()->x, target->getPosition()->y);
	Bool bowHalts = FALSE;
	if (m_order == AICMD_ATTACKMOVE_TO_POSITION && target && !wasEngaging && isBowBoxHorde(horde) &&
		isGroundUnit(target))
	{
		if (!chasesOnAttackMove())
			bowHalts = bowBoxReaches(horde, target);
		else if (locomotor)
			bowHalts = m_chase.halts(target->getID(), TheGameLogic->getFrame(), target->getPosition()->x,
				target->getPosition()->y, bowBoxShortfall(horde, target),
				locomotor->getMaxSpeedForCondition(horde->getBodyModule()->getDamageState(), horde));
	}
	if (idleBow)
	{
		if (isMoving())
			privateIdle(m_attackSource);
	}
	else if (mixedRanged || (target && hold))
	{
		m_attackState = mixedRanged ? AttackState::MixedRanged : AttackState::Engaged;
		if (isMoving())
			privateIdle(m_attackSource);
	}
	else if (bowHalts)
	{
		approach(*horde->getPosition(), TRUE, AttackState::Approach);
	}
	else if (target && release != Release::Legacy && !wasEngaging)
	{
		const Bool engage = release == Release::Engage;
		const Coord3D& destination = *target->getPosition();
		if (engage || refresh || isIdle())
			approach(destination, engage, AttackState::Approach);
		else
			m_attackState = AttackState::Approach;
		if (engage && autonomousMelee)
			m_engagement = {target->getID(), destination.x, destination.y};
		if (m_attackTarget == INVALID_ID)
			target = nullptr;
	}
	else if ((target || attackGround) && (!wasEngaging || (autonomous && !keepEngaged)) &&
		(refresh || isIdle() || repathBow))
	{
		Real approachRange = 0.0f;
		Bool meleeMembers = FALSE;
		Bool rankedAdvance = FALSE;
		Bool rankReached = FALSE;
		const Coord3D& destination = target ? *target->getPosition() : m_orderPosition;
		for (const Object* member : members)
		{
			if (const Weapon* weapon = member->getCurrentWeapon();
				weapon && !member->isEffectivelyDead() && contain->rankCanAttack(member))
			{
				approachRange = std::max(approachRange, weapon->getAttackRange(member));
				meleeMembers |= weapon->getTemplate()->isMeleeWeapon();
				if (contain->rankStopsAdvance(member))
				{
					rankedAdvance = TRUE;
					rankReached |= target ? weapon->isWithinAttackRange(member, target) :
						weapon->isWithinAttackRange(member, &destination);
				}
			}
		}

		const Real targetRadius = structureAwareTargetRadius(*horde, target);
		const Bool rangedHorde = hordeWeapon && !meleeMembers &&
			hordeWeapon->getAttackRange(horde) > contactDistance;
		const Real meleeRange = hordeWeapon && hordeWeapon->getTemplate()->isMeleeWeapon()
			? hordeWeapon->getBonusAttackRange(horde) : approachRange;
		const Bool useMeleeRelease = !rangedHorde && meleeMembers && target;
		const Real range = useMeleeRelease
			? horde->getGeometryInfo().getBoundingCircleRadius() + targetRadius + meleeRange + 0.5f * PATHFIND_CELL_SIZE_F
			: HordeLayout::approachRange(rangedHorde ? hordeWeapon->getAttackRange(horde) : 0.0f,
				rangedHorde, approachRange, contactDistance) + targetRadius;
		const Bool inRange = useMeleeRelease
			? distanceSquared(*horde->getPosition(), destination) < range * range
			: distanceSquared(*horde->getPosition(), destination) <= range * range;
		if (rangedHorde)
		{
			const auto& shape = horde->getGeometryInfo();
			const Bool walking = isWalkingToBowRange();
			const Bool reacquired = m_attackState == AttackState::BowApproach || m_attackState == AttackState::BowEngaged ||
				(walking && m_order == NO_ORDER);
			const Bool ordered = HordeLayout::useOrderedBowReach(
				reacquired || ((m_order == AICMD_ATTACK_OBJECT || m_order == AICMD_FORCE_ATTACK_OBJECT) && m_attackSource != CMD_FROM_AI),
				shape.getGeomType() == GEOMETRY_BOX && !hordeWeapon->getTemplate()->isMeleeWeapon() &&
					!horde->isKindOf(KINDOF_SIEGEENGINE) && !horde->isKindOf(KINDOF_COMBO_HORDE) &&
					!contain->isAodFormation() && approachRange > 0.0f,
				target && !target->isStructure() && !target->isKindOf(KINDOF_HORDE) && !target->getContainedBy() &&
					!target->isAirborneTarget() && target->getAI() && m_bowOrder.eligible);
			const HordePoint to{destination.x, destination.y};
			const HordePoint from{horde->getPosition()->x, horde->getPosition()->y};
			if (chasesOnAttackMove() && target && isGroundUnit(target))
				approach(destination, FALSE, AttackState::Approach);
			else if (!ordered)
			{
				const Real reach = range + PATHFIND_CELL_SIZE_F;
				const Real separation = WWMath::SqrtfOrigin(distanceSquared(*horde->getPosition(), destination));
				const HordePoint point = HordeLayout::standOffPoint(to, from, range - RANGED_STAND_OFF_SLACK, separation);
				approach({point.x, point.y, destination.z}, !isMoving() &&
					distanceSquared(*horde->getPosition(), destination) <= reach * reach,
					reacquired ? AttackState::BowApproach : AttackState::Approach);
			}
			else if (repathBow || !m_bowOrder.keepLeg(walking, isMoving() || isWaitingForPath()))
			{
				const HordeBowBox box{shape.getMajorRadius(), shape.getMinorRadius(),
					hordeWeapon->getBonusAttackRange(horde) + targetRadius};
				const HordePoint delta{to.x - from.x, to.y - from.y};
				const Coord3D& facing = *horde->getUnitDirectionVector2D();
				const Bool inside = box.contains(delta, delta) || (walking && box.contains(delta, {facing.x, facing.y}));
				if ((walking || m_attackState == AttackState::BowEngaged) && !inside)
					m_bowOrder.request(TheGameLogic->getFrame(), to.x, to.y);
				HordePoint point = inside ? from : box.destination({m_bowOrder.x, m_bowOrder.y}, from, PATHFIND_CELL_SIZE_F);
				if (!inside && point.x == from.x && point.y == from.y)
				{
					m_bowOrder.request(TheGameLogic->getFrame(), to.x, to.y);
					point = box.destination(to, from, PATHFIND_CELL_SIZE_F);
				}
				approach({point.x, point.y, destination.z}, inside, AttackState::BowWalk);
			}
			if (reacquired && m_attackState == AttackState::Engaged)
				m_attackState = AttackState::BowEngaged;
		}
		else if (target && meleeMembers && horde->isKindOf(KINDOF_CAVALRY) && !contain->isAodFormation() &&
			canTrample(members, *horde, target))
		{
			if (!isCharging())
				m_chargeOrigin = *horde->getPosition();
			const Real halted = targetRadius + contactDistance;
			const Bool close = distanceSquared(*horde->getPosition(), destination) <= halted * halted;
			const Real runUp = WWMath::SqrtfOrigin(distanceSquared(m_chargeOrigin, destination));
			const HordePoint goal{destination.x, destination.y};
			const HordePoint origin{m_chargeOrigin.x, m_chargeOrigin.y};
			const Bool passed = HordeLayout::distancePast({horde->getPosition()->x, horde->getPosition()->y},
				goal, origin, runUp) >= CHARGE_PASS;
			const HordePoint beyond = HordeLayout::pointBeyond(goal, origin, 2.0f * targetRadius, runUp);
			const Coord3D through{beyond.x, beyond.y, destination.z};
			approach(through, isCharging() ? passed || (!isMoving() && close) : close, AttackState::Charge);
		}
		else
		{
			Bool engage = rankedAdvance ? rankReached : inRange;
			approach(destination, engage, AttackState::Approach);
			if (engage && !wasEngaging && autonomousMelee && meleeMembers)
				m_engagement = {target->getID(), destination.x, destination.y};
		}
		if (target && m_attackTarget == INVALID_ID)
			target = nullptr;
	}

	const HordeContain* enemy = HordeContain::get(target);
	const auto attackType = m_forceAttack ? ATTACK_NEW_TARGET_FORCED : ATTACK_NEW_TARGET;
	Bool groundAttackInProgress = FALSE;
	Bool amoebaMelee = FALSE;
	m_openingStrikes.clear();
	m_openingStrikeFrame = TheGameLogic->getFrame();
	const auto chooseVictim = [&](Object* member, CanAttackResult& result) {
		if (enemy)
			return enemy->findAttackTarget(member, attackType, m_attackSource, (WeaponSlotType)-1, &result,
				KnockbackRules::TargetSearch::Order,
				contain->rankCanAttack(member) ? HordeTarget::Choice::Draw : HordeTarget::Choice::Nearest);
		if (HordeContain::skipsVictimInFlight(member, target, attackType))
		{
			result = ATTACKRESULT_NOT_POSSIBLE;
			return static_cast<Object*>(nullptr);
		}
		result = member->getAbleToAttackSpecificObject(attackType, target, m_attackSource);
		return target;
	};
	const auto attacksTarget = [&](const AIUpdateInterface* ai, const Object* current) {
		return ai->isAttacking() && current && !current->isEffectivelyDead() &&
			(enemy ? current->getContainedBy() == target : current == target);
	};
	const auto module = contain->getModuleNameKey();
	const Bool useMeleeSteps = HordeEntryRules::usesMeleeSteps(module == NAMEKEY("HordeContain"),
		module == NAMEKEY("HorseHordeContain"), horde->getLayer() == LAYER_GROUND, hasMeleeWeapon(horde));
	if (isEngaging() && !mixedRanged && target && !attackGround && !hold &&
		melee->name.compareNoCase("Amoeba") == 0)
	{
		for (const Object* member : members)
		{
			if (const Weapon* weapon = member->getCurrentWeapon();
				weapon && !member->isEffectivelyDead() && contain->rankCanAttack(member) &&
				(weapon->isContactWeapon() || (useMeleeSteps && weapon->getTemplate()->isMeleeWeapon())))
			{
				amoebaMelee = TRUE;
				break;
			}
		}
	}
	const Bool useAmoebaPause = amoebaMelee &&
		HordeMelee::usesPause(hasPrimaryMeleeWeapon(horde),
			formation->m_meleeBehavior.name.compareNoCase("Amoeba") == 0);
	if (amoebaMelee)
	{
		HordeContain* group = const_cast<HordeContain*>(contain);
		if (useMeleeSteps)
		{
			if (PhysicsBehavior* physics = horde->getPhysics())
				physics->scrubVelocity2D(0.0f);
			m_attackState = wasEngaging ? AttackState::FollowingMembers : AttackState::Opening;
		}
		group->updateAmoebaMelee(target, *melee, useAmoebaPause, m_freshAttackOrder);
		if (useMeleeSteps && !wasEngaging)
			group->followMemberAtCenter();
		m_freshAttackOrder = FALSE;
		using HordeMelee::OpeningAction;
		const auto opening = useMeleeSteps
			? HordeMelee::openingAction(wasEngaging, wasOpening, horde->isKindOf(KINDOF_COMBO_HORDE))
			: OpeningAction::Normal;
		if (opening != OpeningAction::Normal)
		{
			if (useAmoebaPause && opening != OpeningAction::Reserve)
				group->openAmoebaMelee();
			if (opening != OpeningAction::Step)
			{
				for (Object* member : members)
					if (!member->isEffectivelyDead())
					{
						TheAI->pathfinder()->updateGoal(member, member->getPosition(), member->getLayer());
						if (member->getAI() && member->getAI()->isIdle())
							member->clearModelConditionState(MODELCONDITION_MOVING);
					}
			}
			ContainedItemsList openingOrder = members;
			const auto separation = [target](const Object* member) {
				return distanceSquared(*member->getPosition(), *target->getPosition());
			};
			openingOrder.sort([&separation](const Object* left, const Object* right) {
				const Real a = separation(left);
				const Real b = separation(right);
				return a == b ? left->getID() < right->getID() : a < b;
			});
			std::vector<std::pair<Object*, Object*>> steppers;
			steppers.reserve(openingOrder.size());
			const auto mayStrikeNow = [&](const Object* member) {
				return contain->rankCanAttack(member) ||
					heldRank(*contain, *member, target, useAmoebaPause).strikes(touches(member, target));
			};
			for (Object* member : openingOrder)
			{
				AIUpdateInterface* ai = member->getAI();
				if (!ai || member->isEffectivelyDead() || contain->isPendingMember(member->getID()) ||
					!member->isAbleToAttack() || attacksTarget(ai, ai->getGoalObject()) ||
					group->updateBacking(member) == HordeContain::BackingPhase::Backing ||
					!HordeMelee::picksOpeningVictim(mayStrikeNow(member), opening))
					continue;
				CanAttackResult result;
				Object* victim = chooseVictim(member, result);
				const Weapon* weapon = member->getCurrentWeapon();
				if (mayStrikeNow(member) && victim && weapon && weapon->getTemplate()->isMeleeWeapon() &&
					weapon->isWithinAttackRange(member, victim, TRUE) &&
					(result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING))
				{
					if (useAmoebaPause)
						group->resetAmoebaPause(member, *melee);
					orderMemberAttack(ai, victim);
				}
				else if (opening != OpeningAction::Reserve && victim && weapon && HordeMelee::stepsBeforeAttack(
					weapon->isMemberMeleeCellApproach(member, victim), victim->isKindOf(KINDOF_STRUCTURE),
					canCloseForAmoebaAttack(*horde, *member, *victim,
						victim->isKindOf(KINDOF_STRUCTURE) ? melee->outerRangeBuildings : melee->outerRange)))
				{
					steppers.emplace_back(member, victim);
				}
			}
			for (const auto& [member, victim] : steppers)
			{
				Coord3D stepPos;
				if (!group->chooseAmoebaStep(member, target, *melee, stepPos))
					continue;
				if (const Locomotor* locomotor = member->getAI()->getCurLocomotor())
				{
					stepPos = HordeMelee::openingStep(*member->getPosition(), stepPos,
						locomotor->getMaxSpeedForCondition(member->getBodyModule()->getDamageState(), member),
						WWMath::SqrtfOrigin);
					stepPos.z = TheTerrainLogic->getLayerHeight(stepPos.x, stepPos.y, member->getLayer());
				}
				contain->takeMeleeStep(member, stepPos);
				group->forgetUnreachedAmoebaCell(member);
				const Weapon* weapon = member->getCurrentWeapon();
				if (!mayStrikeNow(member) || !HordeMelee::canAttackAfterOpeningStep(opening, !victim->isEffectivelyDead() && weapon &&
					weapon->isWithinAttackRange(member, victim, TRUE)))
					continue;
				const auto result = member->getAbleToAttackSpecificObject(attackType, victim, m_attackSource);
				if (result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING)
				{
					if (useAmoebaPause)
						group->resetAmoebaPause(member, *melee);
					orderMemberAttack(member->getAI(), victim);
				}
			}
			if (!steppers.empty())
				group->followMemberAtCenter();
			return UPDATE_SLEEP_NONE;
		}
	}
	else
	{
		if (isOpeningAmoebaAttack() || m_attackState == AttackState::FollowingMembers)
			m_attackState = AttackState::Engaged;
		const_cast<HordeContain*>(contain)->stopAmoebaMelee();
	}
	const Bool comboPursuit = comboEnabled && useComboForTarget(target);
	const Real anchorRadius = horde->getGeometryInfo().getBoundingCircleRadius();
	ContainedItemsList attackOrder;
	if (isFollowingMeleeMembers() && target)
	{
		attackOrder = members;
		const auto separation = [target](const Object* member) {
			return distanceSquared(*member->getPosition(), *target->getPosition());
		};
		attackOrder.sort([&separation](const Object* left, const Object* right) {
			const Real a = separation(left);
			const Real b = separation(right);
			return a == b ? left->getID() < right->getID() : a < b;
		});
	}
	for (Object* member : attackOrder.empty() ? members : attackOrder)
	{
		AIUpdateInterface* ai = member->getAI();
		if (!ai || member->isEffectivelyDead())
			continue;
		if (contain->isPendingMember(member->getID()))
		{
			if (!HordeEntryRules::shouldAdmitPendingMember(contain->hasReceivedOrder(),
				ai->getCurrentStateID() == AI_FOLLOW_EXITPRODUCTION_PATH))
				continue;
			const_cast<HordeContain*>(contain)->admitPendingMember(member->getID());
		}
		if (comboEnabled)
		{
			const Real memberLimit = 3.0f * anchorRadius + member->getGeometryInfo().getBoundingCircleRadius();
			const Bool following = distanceSquared(*horde->getPosition(), *member->getPosition()) < sqr(memberLimit);
			ai->setRetailComboLocomotor(target ? comboPursuit : following);
		}

		const auto backing = const_cast<HordeContain*>(contain)->updateBacking(member);
		if (backing == HordeContain::BackingPhase::Backing)
		{
			groundAttackInProgress |= contain->rankCanAttack(member);
			continue;
		}
		const Bool recovered = backing == HordeContain::BackingPhase::Recovered;
		Bool wasPausedBefore = TRUE;
		ObjectID pausedVictim = INVALID_ID;
		if (isFollowingMeleeMembers() && ai->isIdle())
			member->clearModelConditionState(MODELCONDITION_MOVING);
		const Bool rankMayAttack = contain->rankCanAttack(member);
		const HordeMelee::HeldRank held = rankMayAttack ? HordeMelee::HeldRank{} : heldRank(*contain, *member, target, useAmoebaPause);
		if (isEngaging() && HordeMelee::takesMeleeTurn(rankMayAttack || held.mayStrike(), useAmoebaPause,
			attacksTarget(ai, ai->getGoalObject())))
		{
			if (target)
			{
				const Weapon* memberWeapon = mixedRanged ? member->getCurrentWeapon() : nullptr;
				const Bool stationaryMelee = memberWeapon && memberWeapon->getTemplate()->isMeleeWeapon();
				const Object* current = ai->getGoalObject();
				if (!HordeAttackRanks::assignTarget(mixedRanged, stationaryMelee, target->isKindOf(KINDOF_STRUCTURE)))
				{
					if (previousEngagement == target && current == target && ai->isAttacking() &&
						ai->getLastCommandSource() == m_attackSource)
						ai->aiIdle(CMD_FROM_SCRIPT);
					continue;
				}
				if (idleBow && attacksTarget(ai, current))
				{
					const Weapon* bow = member->getCurrentWeapon();
					if (!bow || (!bow->hasCommittedAttack() && !bow->isWithinAttackRange(member, current)))
						ai->aiIdle(CMD_FROM_SCRIPT);
				}
				const Bool attackingLiveVictim = attacksTarget(ai, current);
				if (attackingLiveVictim && (!stationaryMelee || memberWeapon->isWithinStationaryMeleeRange(member, current)))
				{
					if (!amoebaMelee)
						continue;
					const Weapon* weapon = member->getCurrentWeapon();
					const Real outer = current->isKindOf(KINDOF_STRUCTURE) ? melee->outerRangeBuildings : melee->outerRange;
					if ((weapon && weapon->isWithinAttackRange(member, current)) ||
						outer <= 0.0f || distanceSquared(*horde->getPosition(), *member->getPosition()) <= outer * outer)
					{
						if (useAmoebaPause)
							const_cast<HordeContain*>(contain)->resetAmoebaPause(member, *melee);
						continue;
					}
					ai->aiIdle(CMD_FROM_SCRIPT);
				}
				const Bool needsRetarget = ai->isAttacking() && ((enemy && current == target) || stationaryMelee);
				if (needsRetarget)
					ai->aiIdle(CMD_FROM_SCRIPT);
				const Weapon* orderedWeapon = member->getCurrentWeapon();
				const Bool orderedMelee = !orderedWeapon || orderedWeapon->getTemplate()->isMeleeWeapon();
				const UnsignedInt frame = TheGameLogic->getFrame();
				if (BuildingReachRules::holdsRangedOrder(frame, m_rangedOrderFrame, orderedMelee))
					continue;
				Bool amoebaPaused = FALSE;
				if ((refresh || !wasEngaging || needsRetarget || recovered ||
					BuildingReachRules::handsOverRangedOrder(frame, m_rangedOrderFrame, orderedMelee) ||
					(amoebaMelee && (ai->isIdle() || (useAmoebaPause && contain->isAmoebaMemberIdle(member->getID()))))) &&
					member->isAbleToAttack())
				{
					CanAttackResult result;
					Object* victim = chooseVictim(member, result);
					Bool mayApproach = !hold && !idleBow;
					if (hold && !idleBow && !formation->m_isPorcupineFormation && victim)
						mayApproach = ai->isWithinHoldGroundCloseRange(victim);
					if (amoebaMelee && victim)
					{
						const Weapon* weapon = member->getCurrentWeapon();
						const Real outer = victim->isKindOf(KINDOF_STRUCTURE) ? melee->outerRangeBuildings : melee->outerRange;
						const Bool inContactReach = weapon && weapon->isWithinAttackRange(member, victim, TRUE);
						if (inContactReach)
						{
							if (useAmoebaPause)
								const_cast<HordeContain*>(contain)->resetAmoebaPause(member, *melee);
						}
						else if (useAmoebaPause)
						{
							const Bool wasPaused = contain->isAmoebaMemberIdle(member->getID());
							if (!const_cast<HordeContain*>(contain)->tickAmoebaPause(member, *melee))
							{
								amoebaPaused = TRUE;
								wasPausedBefore = wasPaused;
								if ((rankMayAttack || held.mayStrike()) && !stationaryMelee)
									pausedVictim = victim->getID();
							}
							else if (wasPaused && !ai->isIdle())
								ai->aiIdle(CMD_FROM_SCRIPT);
						}
						const Bool meleeCarrier = weapon && weapon->getTemplate()->isMeleeWeapon() && contain->isBannerCarrier(member);
						if (!amoebaPaused && !inContactReach && !meleeCarrier && HordeMelee::stepsBeforeAttack(
							weapon && weapon->isMemberMeleeCellApproach(member, victim), victim->isKindOf(KINDOF_STRUCTURE),
							canCloseForAmoebaAttack(*horde, *member, *victim, outer)))
						{
							Coord3D stepPos;
							if (!const_cast<HordeContain*>(contain)->chooseAmoebaStep(member, target, *melee, stepPos))
								continue;
							if (!isFollowingMeleeMembers())
							{
								ai->aiMoveToPositionEvenIfSleeping(&stepPos, CMD_FROM_SCRIPT);
								continue;
							}
							contain->takeMeleeStep(member, stepPos);
							if ((!rankMayAttack && !held.mayStrike()) || victim->isEffectivelyDead() || !weapon ||
								!weapon->isWithinAttackRange(member, victim, TRUE))
								continue;
							result = member->getAbleToAttackSpecificObject(attackType, victim, m_attackSource);
						}
					}
					if (!amoebaPaused && (rankMayAttack || held.strikes(touches(member, victim))))
					{
						const Bool canStrike = result == ATTACKRESULT_POSSIBLE &&
							(!stationaryMelee || (victim && memberWeapon->isWithinStationaryMeleeRange(member, victim)));
						if (canStrike || (!stationaryMelee && mayApproach && result == ATTACKRESULT_POSSIBLE_AFTER_MOVING))
						{
							if (useAmoebaPause)
								const_cast<HordeContain*>(contain)->resetAmoebaPause(member, *melee);
							orderMemberAttack(ai, victim);
							continue;
						}
					}
				}
				if (!stationaryMelee && !amoebaPaused)
				{
					if (useAmoebaPause)
						const_cast<HordeContain*>(contain)->leaveOutOfAmoebaPause(member);
					continue;
				}
			}
			if (attackGround)
			{
				if ((!wasEngaging || recovered) && member->isAbleToAttack())
				{
					const auto result = member->getAbleToUseWeaponAgainstTarget(ATTACK_NEW_TARGET_FORCED, nullptr,
						&m_orderPosition, m_attackSource);
					if (result == ATTACKRESULT_POSSIBLE || result == ATTACKRESULT_POSSIBLE_AFTER_MOVING)
						ai->aiAttackPosition(&m_orderPosition, m_maxShots, m_attackSource);
				}
				groundAttackInProgress |= ai->isAttacking();
				continue;
			}
		}

		if (contain->isAodFormation())
		{
			if (!ai->isIdle())
				ai->aiIdle(CMD_FROM_SCRIPT);
			continue;
		}
		if (const Object* faced = TheGameLogic->findObjectByID(EmotionTrackerUpdate::quarrelFacing(horde, member->getID())))
		{
			if (ai->isIdle() && std::abs(ThePartitionManager->getRelativeAngle2D(member, faced->getPosition())) >
				QuarrelRules::kFacingTolerance)
				ai->aiFacePosition(faced->getPosition(), CMD_FROM_SCRIPT);
			continue;
		}
		HordeContain::FormationGoal goal;
		if (!contain->getFormationGoal(member, goal))
			continue;
		if (goal.wakeOnly)
		{
			ai->wakeForFormation();
			continue;
		}
		const Bool farFromSlot = !cavalry && goal.error > FORMATION_PATHFIND_DISTANCE;
		if (farFromSlot)
			ai->dropMemberRoute();
		if (farFromSlot || (!HordeContain::canSteerToFormationGoal(member, goal) &&
			(HordeContain::isFormationLineOpen(member, goal.turnInPlace ? goal.slot : goal.position) || !ai->planMemberRoute(goal.slot))))
		{
			if (!ai->isAttacking() && HordeContain::isDetouringToSlot(member, goal.slot))
				continue;
			if (ai->isAttacking() || (refresh && (ai->isIdle() ||
				distanceSquared(*ai->getGoalPosition(), goal.slot) > FORMATION_REPATH_DISTANCE * FORMATION_REPATH_DISTANCE)))
				ai->aiMoveToPositionEvenIfSleeping(&goal.slot, CMD_FROM_SCRIPT);
		}
		else if (!ai->isIdle() || ai->isSteppingAsideForAlly())
			ai->aiIdle(CMD_FROM_SCRIPT);
		else if (goal.error > HordeLayout::slotWakeDistance(goal.directStep && !goal.directRider) || goal.hordeMoving)
		{
			if (goal.openingPause && pausedVictim != INVALID_ID)
			{
				OpeningStrike strike{member->getID(), pausedVictim, melee, {}};
				strike.walk.mixedRanks = horde->isKindOf(KINDOF_COMBO_HORDE) || contain->hasMixedRanks();
				m_openingStrikes.push_back(strike);
			}
			if (HordeMelee::hordeTakesOpeningPauseStep(HordeMelee::updatesBeforeHorde(member->getID(), horde->getID()),
				wasPausedBefore, goal.openingPause, ai->isUpdateDueThisFrame()))
				ai->takeFormationStep();
			ai->wakeForFormation();
		}
	}

	if (isFollowingMeleeMembers())
		const_cast<HordeContain*>(contain)->followMemberAtCenter();
	if (contain->isAodFormation())
		const_cast<HordeContain*>(contain)->updateAodFormation();

	if (attackGround && isEngaging() && !groundAttackInProgress)
	{
		m_order = NO_ORDER;
		m_attackState = AttackState::None;
	}
	return UPDATE_SLEEP_NONE;
}

void HordeAIUpdate::xferOrder(Xfer* xfer)
{
	m_orderHistory.xfer(xfer);
	m_bowOrder.xfer(xfer);
	m_chase.xfer(xfer);
	xfer->xferUnsignedInt(&m_rangedOrderFrame);
	xfer->xferUser(&m_order, sizeof(m_order));
	xfer->xferCoord3D(&m_orderPosition);
	xfer->xferObjectID(&m_guardObject);
	xfer->xferInt(&m_guardArea);
	xfer->xferUser(&m_guardMode, sizeof(m_guardMode));
	xfer->xferBool(&m_wayCutShort);
	xfer->xferUnsignedInt(&m_askAgainFrame);
}

void HordeAIUpdate::crc(Xfer* xfer)
{
	AIUpdateInterface::crc(xfer);
	xfer->xferObjectID(&m_attackTarget);
	xfer->xferUser(&m_attackSource, sizeof(m_attackSource));
	xfer->xferInt(&m_maxShots);
	xfer->xferBool(&m_forceAttack);
	xfer->xferUser(&m_attackState, sizeof(m_attackState));
	xfer->xferInt(&m_engagement.target);
	xfer->xferReal(&m_engagement.x);
	xfer->xferReal(&m_engagement.y);
	xferOrder(xfer);
	Real legacyRetaliationStartDistanceSquared = 0.0f;
	xfer->xferReal(&legacyRetaliationStartDistanceSquared);
	xfer->xferBool(&m_plannerOrder);
	xfer->xferInt(&m_advanceAttempts);
	xfer->xferCoord3D(&m_advanceOrigin);
	xfer->xferUnsignedInt(&m_advanceRouteRevision);
	xfer->xferUnsignedInt(&m_plannerOrderFrame);
	xfer->xferUnsignedInt(&m_blockedPlannerRevision);
	xfer->xferObjectID(&m_contactTarget);
	xfer->xferUnsignedInt(&m_contactUntil);
	if (getObject()->isKindOf(KINDOF_CAVALRY))
	{
		xfer->xferReal(&m_cavalryTurn);
		Real legacyAccumulatedTurn = 0.0f;
		xfer->xferReal(&legacyAccumulatedTurn);
	}
	crcReformState(xfer);
	xfer->xferCoord3D(&m_chargeOrigin);
	xferRetailBlocks(xfer, TRUE);
	xferRestOrder(xfer);
}

void HordeAIUpdate::xfer(Xfer* xfer)
{
	const XferVersion currentVersion = 11;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	AIUpdateInterface::xfer(xfer);
	xfer->xferObjectID(&m_attackTarget);
	xfer->xferUser(&m_attackSource, sizeof(m_attackSource));
	xfer->xferInt(&m_maxShots);
	xfer->xferBool(&m_forceAttack);
	xfer->xferUser(&m_attackState, sizeof(m_attackState));
	xfer->xferInt(&m_engagement.target);
	xfer->xferReal(&m_engagement.x);
	xfer->xferReal(&m_engagement.y);
	xfer->xferCoord3D(&m_chargeOrigin);
	if (version >= 2)
		xferOrder(xfer);
	if (version >= 3)
	{
		Real legacyRetaliationStartDistanceSquared = 0.0f;
		xfer->xferReal(&legacyRetaliationStartDistanceSquared);
	}
	if (version >= 4)
	{
		xfer->xferBool(&m_plannerOrder);
		xfer->xferInt(&m_advanceAttempts);
		xfer->xferCoord3D(&m_advanceOrigin);
	}
	if (version >= 5)
	{
		xfer->xferUnsignedInt(&m_advanceRouteRevision);
		xfer->xferUnsignedInt(&m_plannerOrderFrame);
		xfer->xferUnsignedInt(&m_blockedPlannerRevision);
	}
	if (version >= 6)
	{
		xfer->xferObjectID(&m_contactTarget);
		xfer->xferUnsignedInt(&m_contactUntil);
	}
	if (version >= 7 && getObject()->isKindOf(KINDOF_CAVALRY))
	{
		xfer->xferReal(&m_cavalryTurn);
		Real legacyAccumulatedTurn = 0.0f;
		xfer->xferReal(&legacyAccumulatedTurn);
	}
	if (version >= 8)
		xfer->xferUnsignedInt(&m_reformUntil);
	else if (xfer->getXferMode() == XFER_LOAD)
		m_reformUntil = 0;
	xferRetailBlocks(xfer, version >= 9);
	if (version >= 10)
		xferRestOrder(xfer);
	else if (xfer->getXferMode() == XFER_LOAD)
		m_rest = {};
}

void HordeAIUpdate::xferRestOrder(Xfer* xfer)
{
	xfer->xferUser(&m_rest.source, sizeof(m_rest.source));
	for (RestOrder::Point* point : {&m_rest.start, &m_rest.firstGoal, &m_rest.end, &m_rest.ordered, &m_rest.requested})
	{
		xfer->xferReal(&point->x);
		xfer->xferReal(&point->y);
	}
	xfer->xferUnsignedInt(&m_rest.orderFrame);
	xfer->xferUser(&m_rest.request, sizeof(m_rest.request));
	xfer->xferUnsignedInt(&m_rest.requestFrame);
	xfer->xferBool(&m_rest.endSet);
	xfer->xferBool(&m_rest.separate);
}

void HordeAIUpdate::xferRetailBlocks(Xfer* xfer, Bool present)
{
	RetailSaveBlocks::transferSection<Xfer>(xfer, xfer->getXferMode() == XFER_LOAD, present, {
		{"cavalry-reforming", [this](Xfer* block) { block->xferBool(&m_cavalryReforming); },
			[this] { m_cavalryReforming = FALSE; }},
		{"cavalry-reform-walk", [this](Xfer* block) {
			block->xferBool(&m_reformPlacesChanged);
			block->xferSTLObjectIDVector(&m_reformWalkers);
		}, [this] { m_reformPlacesChanged = FALSE; m_reformWalkers.clear(); }},
		{"rider-move", [this](Xfer* block) {
			block->xferBool(&m_plainRiderMove);
			block->xferSTLObjectIDVector(&m_startedRiders);
		}, [this] { m_plainRiderMove = FALSE; m_startedRiders.clear(); }},
		{"cavalry-wake", [this](Xfer* block) { block->xferUnsignedInt(&m_cavalryWakeFrame); },
			[this] { m_cavalryWakeFrame = 0; }},
		{"march-start", [this](Xfer* block) { block->xferBool(&m_marchStart.stepped); },
			[this] { m_marchStart.begin(); }},
		{ "siege-deployment", [this](Xfer* block) {
			block->xferObjectID(&m_siegeDeployment.carrier);
			block->xferObjectID(&m_siegeDeployment.wall);
			block->xferUnsignedInt(&m_siegeDeployment.nextFrame);
			block->xferUser(&m_siegeDeployment.phase, sizeof(m_siegeDeployment.phase));
		}, [this] { m_siegeDeployment = {}; } },
		{"battle-chase-give-up", [this](Xfer* block) { block->xferUnsignedInt(&m_chaseGiveUpFrame); },
			[this] { m_chaseGiveUpFrame = 0; }},
		{"fresh-attack-order", [this](Xfer* block) { block->xferBool(&m_freshAttackOrder); },
			[this] { m_freshAttackOrder = FALSE; }},
		{"fresh-order-advance", [this](Xfer* block) { block->xferBool(&m_freshOrderAdvance); },
			[this] { m_freshOrderAdvance = FALSE; }}
	});
}

void HordeAIUpdate::loadPostProcess()
{
	AIUpdateInterface::loadPostProcess();
}
