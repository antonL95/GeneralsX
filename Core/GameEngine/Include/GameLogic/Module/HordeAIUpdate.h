#pragma once

#include "Common/HordeEngagement.h"
#include "Common/LogicRate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/RestOrder.h"
#include "GameLogic/RotwkLocomotorRules.h"
#include <optional>

class HordeAIUpdateModuleData : public AIUpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse& p);

	AsciiString m_comboLocomotorSet;
	Real m_comboLocoAttackDistance = 0.0f;
};

class HordeAIUpdate : public AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(HordeAIUpdate, "HordeAIUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(HordeAIUpdate, HordeAIUpdateModuleData)

public:
	HordeAIUpdate(Thing* thing, const ModuleData* data);
	static Bool firesOwnRangedWeapon(const Object* horde);
	UpdateSleepTime update() override;
	void aiDoCommand(const AICommandParms* parms) override;
	Bool canComputeQuickPath() override;
	Bool processCollision(PhysicsBehavior* physics, Object* other) override;
	Bool allowsIdleScan() const override;
	Bool scansAllRound() const override;
	void startSiegeDeployment(ObjectID carrier, ObjectID wall);
	Bool hasOrderInForce() const override { return m_order != NO_ORDER; }
	Bool issuePlannerOrder(Object* target, const Coord3D& position);
	static void retaliate(Object* victim, Object* attacker);
	Bool hasAttackOrder() const { return m_attackTarget != INVALID_ID || m_order == AICMD_ATTACKMOVE_TO_POSITION; }
	Bool isMovingToPlainDestination() const { return m_order == NO_ORDER && m_attackTarget == INVALID_ID && getLastCommandSource() != CMD_FROM_AI && !isEnteringAtPoint(); }
	Bool isAtRest() const { return isIdle() && m_order == NO_ORDER && m_attackTarget == INVALID_ID; }
	Bool isRestingForClaim() const
	{
		return isIdle() && m_order == NO_ORDER && m_attackTarget == INVALID_ID && m_attackState == AttackState::None &&
			!isEnteringAtPoint() && !isFollowingRetailGroupRoute() && isDoingGroundMovement();
	}
	Bool isEnteringAtPoint() const;
	static HordeAIUpdate* getForSeparateMove(Object* object);
	void moveSeparately(const Coord3D& destination);
	Bool isMovingSeparately() const { return m_rest.separate && isPlainGroundMove(); }
	std::optional<RestOrder::Point> getSeparateMoveEnd();
	Real getClaimBearing(RestOrder::Point pathEnd) const;
	Bool hasStoppedAtPlainDestination();
	Bool shiftRestEnd(Coord3D& pathEnd);
	LogicRate::RestOffset restOffsetFor(const Coord3D& pathEnd) const;
	Bool searchesPastOrderedCell() const { return m_rest.source == LogicRate::RestSource::Script; }
	void adoptRestEnd(const Coord3D& ordered, const Coord3D& pathEnd);
	void claimCellOfRestEnd(Coord3D& goal) const;
	Bool isOnAttackMoveOrder() const { return m_order == AICMD_ATTACKMOVE_TO_POSITION; }
	Bool hasActiveAttack() const { return m_order == AICMD_ATTACK_POSITION || getAttackTarget() != nullptr; }
	Bool hasGuardOrder() const;
	Bool firesAtPlace() const { return m_order == AICMD_ATTACK_POSITION; }
	ObjectID getGuardObject() const override { return m_order == AICMD_GUARD_OBJECT ? m_guardObject : INVALID_ID; }
	Object* getAttackTarget() const;
	std::optional<WeaponSlotType> rangedAttackSlot(const Object* victim, CommandSourceType source) const;
	static void memberCollided(Object* member, Object* target);
	static void memberStepped(Object* member);
	static void memberTookOpeningStep(Object* member, const Coord3D& from, const Coord3D& place);
	Bool hasRecentContact() const;
	Bool isOnPlannerAdvance() const { return m_plannerOrder && m_order == AICMD_ATTACKMOVE_TO_POSITION; }
	Bool isOnPlannerAdvance(UnsignedInt frame) const { return isOnPlannerAdvance() && m_plannerOrderFrame == frame; }
	Bool isExecutingPlannerOrder(ObjectID target, UnsignedInt issuedFrame) const
	{
		return m_plannerOrder && m_plannerOrderFrame == issuedFrame && m_attackTarget == target && hasAttackOrder();
	}
	UnsignedInt blockedPlannerRevision(UnsignedInt issuedFrame) const
	{
		return issuedFrame == m_plannerOrderFrame ? m_blockedPlannerRevision : 0;
	}
	void setWayCutShort(Bool cutShort) { m_wayCutShort = cutShort; m_askAgainFrame = 0; }
	Bool isCharging() const { return m_attackState == AttackState::Charge; }
	Bool isWalkingToBowRange() const { return m_attackState == AttackState::BowWalk; }
	Bool isFollowingMeleeMembers() const { return m_attackState == AttackState::FollowingMembers; }
	Bool isOpeningAmoebaAttack() const { return m_attackState == AttackState::Opening; }
	Bool isEngaging() const
	{
		return m_attackState == AttackState::Engaged || m_attackState == AttackState::MixedRanged ||
			m_attackState == AttackState::IdleBow || m_attackState == AttackState::BowEngaged ||
			isOpeningAmoebaAttack() || m_attackState == AttackState::FollowingMembers;
	}
	Bool isApproachingAttackTarget() const { return m_attackTarget != INVALID_ID && !isEngaging() && isMoving(); }
	Real getCavalryTurn() const { return m_cavalryTurn; }
	Bool isCavalryReforming() const { return m_cavalryReforming; }
	Bool isWalkingToNewPlaces() const { return m_cavalryReforming && m_reformPlacesChanged; }
	void markWalkedToNewPlace(ObjectID id);
	Bool allowsDirectRiders() const
	{
		return m_plainRiderMove && m_attackState == AttackState::None && isMovingToPlainDestination();
	}
	Bool riderStarted(ObjectID id) const;
	void markRiderStarted(ObjectID id);
	void delayCavalryRiders(Real turn, Bool heldHeading);
	UnsignedInt getCavalryWakeFrame() const { return m_cavalryWakeFrame; }
	Bool takeMarchStep() { return m_marchStart.takeStep(); }
	void crcReformState(Xfer* xfer);
	void xferRetailBlocks(Xfer* xfer, Bool present);

protected:
	void updateIdlePost() override {}
	void dropIdlePostTarget() override;
	void takeFromIdlePost(Object* enemy) override;
	Bool isFreeForIdlePost() const override;
	Bool targetsIdleEnemy(Object* enemy) override;
	Bool isIssuingOwnCommand() const override { return m_updatingAnchor; }
	void onPathQueued(Bool accepted) override;

private:
	static Bool relaysContact(const Object* member, Object* other, const Object* memberTarget);
	Bool hasRecentContactWith(const Object* other) const;
	enum class SiegeDeploymentPhase { Follow, Wait, Board };
	struct SiegeDeployment
	{
		ObjectID carrier = INVALID_ID;
		ObjectID wall = INVALID_ID;
		UnsignedInt nextFrame = 0;
		SiegeDeploymentPhase phase = SiegeDeploymentPhase::Follow;
	};

	struct OpeningStrike
	{
		ObjectID member = INVALID_ID;
		ObjectID victim = INVALID_ID;
		const HordeContainModuleData::MeleeBehavior* melee = nullptr;
		HordeMelee::OpeningWalk walk;
	};

	static constexpr AICommandType NO_ORDER = (AICommandType)-1;
	Bool advanceSiegeDeployment();
	void respondToAttack(Object* attacker, Int maxShots, CommandSourceType source);
	Object* updateOrder(Object* anchor, Object* target, Bool refresh);
	void orderMemberAttack(AIUpdateInterface* ai, Object* victim);
	void strikeOnArrival(Object* member);
	enum class AttackState : UnsignedByte { None, Approach, Charge, Engaged, Opening, FollowingMembers, MixedRanged, IdleBow, BowApproach, BowEngaged, BowWalk };
	void approach(const Coord3D& position, Bool inRange, AttackState moving);
	void advance(const Coord3D& position);
	Bool chasesOnAttackMove() const;
	Bool isFootAttack() const;
	void xferOrder(Xfer* xfer);
	void xferRestOrder(Xfer* xfer);

	HordeOrderHistory m_orderHistory;
	HordeBowOrder m_bowOrder;
	HordeChase m_chase;
	ObjectID m_attackTarget = INVALID_ID;
	ObjectID m_contactTarget = INVALID_ID;
	UnsignedInt m_contactUntil = 0;
	Real m_cavalryTurn = 0.0f;
	Bool m_cavalryReforming = FALSE;
	Bool m_reformPlacesChanged = FALSE;
	std::vector<ObjectID> m_reformWalkers;
	void markMarchingMembers(const HordeContain& horde);
	Bool haveAllWalkedToNewPlaces(const HordeContain& horde) const;
	void endCavalryReform();
	Bool m_plainRiderMove = FALSE;
	std::vector<ObjectID> m_startedRiders;
	UnsignedInt m_cavalryWakeFrame = 0;
	RotwkLocomotorRules::MarchStart m_marchStart;
	UnsignedInt m_reformUntil = 0;
	CommandSourceType m_attackSource = CMD_FROM_AI;
	Int m_maxShots = 0;
	Bool m_forceAttack = FALSE;
	Bool m_freshAttackOrder = FALSE;
	UnsignedInt m_rangedOrderFrame = 0;
	Bool m_freshOrderAdvance = FALSE;
	AttackState m_attackState = AttackState::None;
	HordeEngagement m_engagement;
	Coord3D m_chargeOrigin = {0.0f, 0.0f, 0.0f};
	AICommandType m_order = NO_ORDER;
	Coord3D m_orderPosition{};
	UnsignedInt m_chaseGiveUpFrame = 0;
	ObjectID m_guardObject = INVALID_ID;
	Int m_guardArea = -1;
	GuardMode m_guardMode = GUARDMODE_NORMAL;
	Bool m_updatingAnchor = FALSE;
	Bool m_plannerOrder = FALSE;
	Int m_advanceAttempts = 0;
	Coord3D m_advanceOrigin{};
	UnsignedInt m_advanceRouteRevision = 0;
	UnsignedInt m_plannerOrderFrame = 0;
	UnsignedInt m_blockedPlannerRevision = 0;
	Bool m_wayCutShort = FALSE;
	UnsignedInt m_askAgainFrame = 0;
	Bool asksAgainAfterShortWay() const;
	SiegeDeployment m_siegeDeployment;
	RestOrder m_rest;
	std::vector<OpeningStrike> m_openingStrikes;
	UnsignedInt m_openingStrikeFrame = 0;
	Bool m_nextMoveIsSeparate = FALSE;
};
