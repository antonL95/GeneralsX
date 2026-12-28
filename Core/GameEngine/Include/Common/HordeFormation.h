#pragma once

#include <cmath>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

struct HordePoint
{
	float x = 0.0f;
	float y = 0.0f;
};

struct HordeBowBox
{
	float forward;
	float side;
	float range;

	bool contains(HordePoint delta, HordePoint heading) const;
	float shortfall(HordePoint delta, HordePoint heading) const;
	bool reachesSeen(HordePoint delta, HordePoint heading, float gapSquared, float vision) const;
	HordePoint destination(HordePoint target, HordePoint from, float cellSize) const;
};

struct HordeRankPosition
{
	HordePoint point;
	bool hasLeader = false;
	int leaderRank = 0;
	int leaderIndex = 0;
};

struct HordeRankInfo
{
	int rankNumber = 0;
	std::string unitType;
	std::vector<HordeRankPosition> positions;
	std::string revokedWeaponCondition;
	std::string grantedWeaponCondition;
};

struct HordeBannerCarrierPosition
{
	std::string unitType;
	HordePoint position;
};

struct HordeSplit
{
	std::string result;
	std::string unitType;
	int rankNumber = 0;
};

struct HordeCombo
{
	std::string target;
	std::string result;
	std::string initiateVoice;
};

namespace HordeAttributes
{
bool parseRankInfo(const std::vector<std::string>& tokens, HordeRankInfo& result);
bool parseBannerCarrierPosition(const std::vector<std::string>& tokens, HordeBannerCarrierPosition& result);
bool parseSplit(const std::vector<std::string>& tokens, HordeSplit& result);
bool parseCombo(const std::vector<std::string>& tokens, HordeCombo& result);
}

struct HordeSlot
{
	int rank = 0;
	int index = 0;
	std::string unitType;
	HordePoint position;
	bool hasLeader = false;
	int leaderRank = 0;
	int leaderIndex = 0;
	std::size_t rankInfoIndex = 0;
};

struct HordePayload
{
	std::string name;
	int count = 1;
};

struct HordeMemberSlot
{
	std::size_t payload = 0;
	int slot = -1;
};

class HordeLayout
{
public:
	void addRank(const HordeRankInfo& rank);
	void addPayload(const std::string& name, int count);
	void setCapacity(int capacity) { m_capacity = capacity; }
	int capacity() const { return m_capacity; }

	const std::vector<HordeSlot>& slots() const { return m_slots; }
	const std::vector<HordePayload>& payloads() const { return m_payloads; }

	int leaderSlot(int slot) const;
	static bool bannerCarrierCanAttack(bool rangedRangefinder) { return !rangedRangefinder; }
	static bool rankCanAttack(int rank, const std::vector<int>& released, const std::vector<int>& free);
	static float approachRange(float hordeRange, bool rangedHorde, float memberRange, float contactDistance);
	static float scaledRange(float baseRange, float weaponBonus, float modifierMultiplier);
	enum class MeleeRelease { Legacy, Approach, Engage };
	static MeleeRelease meleeRelease(float separationSquared, float hordeRadius, float targetRadius,
		float rangefinderRange, float cellSize, bool first, bool crushAttack,
		int crusherLevel, int crushableLevel, bool combo);
	static float meleeReleaseRange(float hordeRadius, float targetRadius, float rangefinderRange, float cellSize);
	static bool withinMeleeReleaseRange(float separationSquared, float hordeRadius, float targetRadius,
		float rangefinderRange, float cellSize);
	static bool withinAmoebaReach(float separationSquared, float weaponRange, float attackerRadius, float targetRadius, float cellSize);
	static HordePoint pointBeyond(HordePoint target, HordePoint from, float distance, float separation);
	static float distancePast(HordePoint position, HordePoint target, HordePoint from, float separation);
	static HordePoint standOffPoint(HordePoint target, HordePoint from, float distance, float separation);
	static bool useOrderedBowReach(bool ordered, bool pureBowBox, bool eligibleGroundUnit);
	static bool attackMoveTakes(bool groundUnit, bool boxReaches);
	static float attackMoveExtraReach(float bonusRange, float baseRange, float targetRadius);
	static bool idleScanRuns(bool attackMove, bool bowBoxHorde);
	static bool acceptsInternalAttack(bool attackMove, bool bowBoxHorde, bool groundUnit, bool boxReaches);
	static float bowReach(float finder, float forwardRadius, float targetRadius);
	static bool idleBowInRange(float distanceSquared, float reach, bool finderInRange);

	std::string seatType(const std::string& born, const std::function<bool(const std::string&)>& listsBorn) const;
	int findSlot(const std::string& unitType, const std::vector<bool>& occupied) const;
	std::vector<HordeMemberSlot> initialMembers(int capacity) const;
	HordeMemberSlot nextReplacement(int capacity, const std::vector<bool>& occupied,
		const std::vector<std::string>& presentTypes, const std::function<bool(const std::string&)>& knownType) const;
	bool overfilled(int capacity) const;
	std::vector<std::pair<int, int>> overflowMoves(const std::vector<bool>& occupied, int capacity) const;
	std::vector<int> nearestSlots(const std::vector<int>& currentSlots, const std::vector<HordePoint>& positions,
		float (*squareRoot)(float), float turnMagnitude, const std::vector<bool>& reserved = {}) const;
	std::vector<HordePoint> placesAt(HordePoint anchor, HordePoint axes, HordePoint center,
		const std::vector<HordePoint>& slotOffsets) const;
	std::vector<int> farthestFirstSlots(const std::vector<int>& currentSlots, const std::vector<HordePoint>& positions,
		const std::vector<bool>& reserved = {}, const std::vector<HordePoint>& places = {},
		const std::vector<std::string>& memberTypes = {}) const;

	enum class FootFormationStep
	{
		CurrentSlot,
		HoldStart,
		PreviousSlot
	};

	static constexpr float RIDER_HEADING_ALIGN_TOLERANCE = 3.14159265358979323846f / 4.0f;
	static HordePoint rotate(HordePoint offset, float cosAngle, float sinAngle);
	static std::size_t centreIndex(const std::vector<HordePoint>& positions);
	template<class Point, class Draw>
	static void resetFootOffsets(std::vector<Point>& offsets, const Point& extent, Draw draw)
	{
		for (auto& offset : offsets)
		{
			offset.x = extent.x > 0.0f ? draw(extent.x) : 0.0f;
			offset.y = extent.y > 0.0f ? draw(extent.y) : 0.0f;
		}
	}
	static HordePoint formationAxes(float angle, float cosAngle, float sinAngle, bool cavalry)
	{
		constexpr float QUARTER_TURN = 1.57079632679489661923f;
		constexpr float ROUNDING_DRIFT = 2e-6f;
		const float side = angle > 0.0f ? 1.0f : -1.0f;
		const float turn = angle * side;
		if (cavalry)
			return {cosAngle, sinAngle};
		if (turn <= ROUNDING_DRIFT)
			return {1.0f, 0.0f};
		if (std::fabs(turn - QUARTER_TURN) <= ROUNDING_DRIFT)
			return {0.0f, side};
		if (std::fabs(turn - 2.0f * QUARTER_TURN) <= ROUNDING_DRIFT)
			return {-1.0f, 0.0f};
		return {cosAngle, sinAngle};
	}
	static bool needsFootReform(bool facingOrder, bool armyOfTheDead, float turnMagnitude, float maxTurnWithoutReform)
	{
		return !armyOfTheDead && (facingOrder || turnMagnitude > maxTurnWithoutReform);
	}
	template<class Point>
	static HordePoint reformOffset(const Point& member, const Point& current, const Point* before)
	{
		const Point& anchor = before ? *before : current;
		return {member.x - anchor.x, member.y - anchor.y};
	}
	static float memberFollowSpeed(float hordeSpeed, float behind, float catchUpPerFrame);
	static FootFormationStep footFormationStep(bool hordeStopped, bool hasPreviousPose, bool previousAnchorMoving);
	static float footDirectSlotStep(float distance, float maxSpeed);
	static bool directFootArrival(bool cavalry, bool banner, bool plainDestination, bool inCombat, bool routed)
	{
		return !cavalry && !banner && plainDestination && !inCombat && !routed;
	}
	static bool countsInMelee(bool dead, bool pending, bool seated) { return !dead && !pending && seated; }
	static bool openingPauseArrival(bool openingPause, bool routed) { return openingPause && !routed; }
	static bool waitsForFacing(bool settling, bool headingAligned, bool openingPauseStep)
	{
		return settling && !headingAligned && !openingPauseStep;
	}
	struct OpeningStep
	{
		bool openingPause = false;
		bool stopped = false;
		bool backing = false;
		bool rider = false;
		bool mixedRanks = false;
		bool walksOnTwoLegs = false;
	};
	static bool facesOpeningStep(const OpeningStep& member, float step)
	{
		constexpr float LONGEST_STEP_THAT_KEEPS_THE_HEADING = 2.0f;
		return member.openingPause && member.stopped && !member.backing && !member.rider && !member.mixedRanks &&
			member.walksOnTwoLegs && step > LONGEST_STEP_THAT_KEEPS_THE_HEADING;
	}
	static bool placeFootOnSlot(bool exactArrival, float distance, float step)
	{
		return exactArrival && step > 0.0f && step == distance;
	}
	static bool quietFootCorrection(bool exactArrival, float distance)
	{
		return exactArrival && distance < 0.1f;
	}
	static float slotArrivalDistance(bool directFoot)
	{
		return directFoot ? 0.0f : 2.0f;
	}
	static float slotWakeDistance(bool directFoot)
	{
		return directFoot ? 0.0f : 1.0f;
	}
	static bool isRiderHeadingAligned(float angleDiffRadians);
	struct RiderRanks
	{
		bool wheeled = false;
		bool other = false;

		void include(bool rankMember, bool wheels)
		{
			wheeled |= rankMember && wheels;
			other |= rankMember && !wheels;
		}

		bool onlyRiders() const { return wheeled && !other; }
		bool usesCavalryStart(bool cavalry) const { return cavalry && wheeled; }
		bool marchesOnFoot(bool cavalry, bool hordeAnchor) const { return !cavalry || (!wheeled && hordeAnchor); }
		bool usesCrushApproach(bool enabled, bool unitAnchor) const { return enabled && (wheeled || unitAnchor); }

		bool directTravel(bool plainMove, bool combo, bool banner, bool routed) const
		{
			return wheeled && !other && plainMove && !combo && !banner && !routed;
		}
	};
	static float riderStep(float distance, float forward, float angle, bool started, bool stopped, float speed)
	{
		constexpr float startTolerance = RIDER_HEADING_ALIGN_TOLERANCE / 3.0f;
		if (!stopped && (distance <= 3.0f || forward <= 0.0f ||
			(!started && (angle > startTolerance || angle < -startTolerance))))
			return 0.0f;
		return footDirectSlotStep(distance, speed);
	}
	enum class RiderWake { Sleep, Wake, Steer };
	static unsigned int cavalryRiderWakeFrame(unsigned int frame, float angle, bool heldHeading)
	{
		return isRiderHeadingAligned(angle) ? 0u : frame + (heldHeading ? 5u : 0u);
	}
	static RiderWake riderWake(unsigned int frame, unsigned int wake)
	{
		if (!wake || frame > wake)
			return RiderWake::Steer;
		return frame == wake ? RiderWake::Wake : RiderWake::Sleep;
	}
	static constexpr bool shouldAdvanceHordeOrder(bool refresh, bool freshOrderAdvance)
	{
		return refresh || freshOrderAdvance;
	}

	static bool shouldHoldCavalryTurn(bool reforming, bool lowSpeed, bool ridersAligned);
	static float shortestReformStep(float topStep)
	{
		constexpr float SHARE_OF_TOP_STEP = 0.2f;
		constexpr float ROUNDING = 0.002f;
		return SHARE_OF_TOP_STEP * topStep - ROUNDING;
	}
	static bool walksToNewPlace(float headingOff, float turnRate, float distance, float topStep)
	{
		return distance >= shortestReformStep(topStep) && std::fabs(headingOff) <= 0.5f * turnRate;
	}
	static bool marchesIntoReform(float step, float topStep)
	{
		return step >= shortestReformStep(topStep);
	}
	static float headingShareOfReformStep(bool rider, float distance)
	{
		constexpr float FULL_TURN_DISTANCE = 20.0f;
		return rider && distance < FULL_TURN_DISTANCE ? distance / FULL_TURN_DISTANCE : 1.0f;
	}
	static bool endsCavalryReform(bool aligned, bool placesChanged, bool allWalked)
	{
		return aligned && (!placesChanged || allWalked);
	}

private:
	std::vector<HordeSlot> m_slots;
	std::vector<HordePayload> m_payloads;
	int m_capacity = 0;
	std::size_t m_rankInfoCount = 0;
};
