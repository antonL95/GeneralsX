#pragma once

#include <cctype>
#include <cstddef>
#include <string_view>

namespace RetailSkirmishBuildRules
{
inline constexpr float MIDGAME_BUILDING_PRIORITY = 2000.0f;

inline constexpr bool isRoamDispatchFrame(unsigned int frame)
{
	return frame >= 38 && frame % 30 >= 8 && frame % 30 <= 10;
}

inline constexpr bool startsRoamCycle(unsigned int frame)
{
	return isRoamDispatchFrame(frame) && frame % 30 == 8;
}

inline constexpr bool mayRoam(bool firingAtPlace, bool takenThisCycle)
{
	return !firingAtPlace && !takenThisCycle;
}

inline constexpr bool isRoamDestination(bool alive, bool ours)
{
	return alive && ours;
}

inline constexpr bool shouldRecruitHero(int phase, bool needsArmy)
{
	return phase > 0 && !needsArmy;
}

inline constexpr int availableResearchSlots(int phase, int activeResearch)
{
	if (phase <= 0)
		return 0;
	return (phase == 1 ? 1 : 3) - activeResearch;
}

inline constexpr bool shouldBuildFortressExpansion(int phase, int farms, int soldierCount)
{
	return phase > 0 && farms >= 2 && soldierCount >= 2;
}

inline constexpr float buildingPriority(int phase, int existingCount, bool isMidgamePriorityBuilding,
	bool needsArmy, float defaultPriority)
{
	if (phase > 0 && existingCount == 0 && isMidgamePriorityBuilding && !needsArmy)
		return MIDGAME_BUILDING_PRIORITY;
	return existingCount > 0 ? defaultPriority * 0.5f : defaultPriority;
}

inline constexpr bool canSpendAfterReserve(unsigned int cash, unsigned int cost, unsigned int reserve, bool needsArmy)
{
	return needsArmy || (cash >= cost && cash - cost >= reserve);
}

inline constexpr bool canAffordBuildOffer(unsigned int cash, unsigned int savings, unsigned int cost, bool usesSavings)
{
	return cost <= cash || (usesSavings && cost - cash <= savings);
}

template <typename Requests, typename BeforeRequestFn, typename OffersOfFn, typename TryOfferFn>
inline int dispatchTickBuilds(Requests& requests, int availableBuilders,
	BeforeRequestFn&& beforeRequest, OffersOfFn&& offersOf, TryOfferFn&& tryOffer)
{
	int started = 0;
	for (auto& request : requests)
	{
		if (started >= availableBuilders)
			break;
		const int gate = beforeRequest(request);
		if (gate < 0)
			break;
		if (gate == 0)
			continue;
		for (auto& offer : offersOf(request))
		{
			if (tryOffer(request, offer))
			{
				++started;
				break;
			}
		}
	}
	return started;
}

inline constexpr unsigned int combineSpendingReserve(unsigned int existingReserve, unsigned int neededCost)
{
	if (neededCost == 0)
		return existingReserve;
	if (existingReserve == 0 || neededCost < existingReserve)
		return neededCost;
	return existingReserve;
}

inline int selectOpeningLayoutIndex(const int* priorities, int count, int existing)
{
	if (!priorities || existing < 0 || existing >= count)
		return -1;
	int selected = -1;
	for (int rank = 0; rank <= existing; ++rank)
	{
		int best = -1;
		for (int i = 0; i < count; ++i)
		{
			if (selected >= 0)
			{
				const bool alreadyPicked = priorities[i] > priorities[selected] ||
					(priorities[i] == priorities[selected] && i <= selected);
				if (alreadyPicked)
					continue;
			}
			if (best < 0 || priorities[i] > priorities[best])
				best = i;
		}
		if (best < 0)
			return -1;
		selected = best;
	}
	return selected;
}

inline constexpr int RUSH_PRODUCER_CAP = 2;

inline constexpr int effectiveStructureCount(int directCount, int replacementCount)
{
	return directCount + replacementCount;
}

inline constexpr int desiredStructureCount(int phase, bool hasOpeningLayout, int openingLayoutCount,
	int totalLayoutCount, bool producesArmy)
{
	if (phase == 0 && hasOpeningLayout)
	{
		if (producesArmy && openingLayoutCount > RUSH_PRODUCER_CAP)
			return RUSH_PRODUCER_CAP;
		return openingLayoutCount;
	}
	if (!producesArmy)
		return 0;
	if (phase == 0)
		return 1;
	if (totalLayoutCount > 1)
		return totalLayoutCount < 3 ? totalLayoutCount : 3;
	return 2;
}

inline constexpr bool shouldFallBackToCheaperUnit(bool needsArmy)
{
	return needsArmy;
}

inline constexpr bool withinArmyShareLimit(int ownedOfType, int totalArmyUnits, float sharePercent)
{
	if (sharePercent <= 0.0f)
		return false;
	const int denominator = totalArmyUnits > 0 ? totalArmyUnits : 1;
	return static_cast<float>(ownedOfType) * 100.0f < static_cast<float>(denominator) * sharePercent;
}

inline bool equalNamesNoCase(std::string_view a, std::string_view b)
{
	if (a.size() != b.size())
		return false;
	for (std::size_t i = 0; i < a.size(); ++i)
	{
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
			return false;
	}
	return true;
}

template <typename Names>
bool armyMemberMatches(std::string_view button, std::string_view member, const Names& memberEquivalents)
{
	if (equalNamesNoCase(button, member))
		return true;
	for (const auto& name : memberEquivalents)
	{
		std::string_view view;
		if constexpr (requires { name.str(); })
			view = name.str();
		else
			view = name;
		if (equalNamesNoCase(button, view))
			return true;
	}
	return false;
}

inline constexpr bool aiSpecialPowerNeedsVisibleTarget(bool capturesFlag)
{
	return !capturesFlag;
}

inline constexpr bool shouldKeepFlagSquad(std::size_t orderedCount, bool hasActiveCapture)
{
	return orderedCount > 0 || hasActiveCapture;
}

inline constexpr bool isCaptureFlagCandidate(bool isCaptureFlag, bool alive, bool allied, bool reachableByLand)
{
	return isCaptureFlag && alive && !allied && reachableByLand;
}

inline constexpr bool shouldEnforceUnitShareLimit(bool isShip, bool producerLinkedToFlag)
{
	return isShip || producerLinkedToFlag;
}

inline constexpr unsigned int FLAG_RECRUIT_MIN_AGE_SECONDS = 10u;

inline constexpr bool isRecruitOldEnough(unsigned int frame, unsigned int joinedFrame, unsigned int minAgeFrames)
{
	return frame >= joinedFrame && (frame - joinedFrame) >= minAgeFrames;
}

inline constexpr int totalOwnedAndQueued(int ownedCount, int queuedCount)
{
	return ownedCount + queuedCount;
}

inline constexpr int farmPhaseCap(int phase, int minimumFarms, int farmLimit)
{
	const int baseCap = phase > 0 ? phase * 3 + 4 : minimumFarms;
	const int scaledCap = phase > 0 ? minimumFarms + phase * 2 : minimumFarms;
	const int uncapped = scaledCap > baseCap ? scaledCap : baseCap;
	return uncapped < farmLimit ? uncapped : farmLimit;
}

inline constexpr bool isFarmDue(int phase, int farms, int minimumFarms, int phaseCap, float secondsSinceFarm)
{
	const bool belowFarmFloor = farms < minimumFarms;
	if (phase == 0)
		return belowFarmFloor;
	return belowFarmFloor || (farms < phaseCap && secondsSinceFarm > 30.0f);
}

inline constexpr int desiredDozerCount(int phase)
{
	return phase > 0 ? 4 : 1;
}

inline constexpr bool shouldTrainDozer(int phase, int ownedDozers, int queuedDozers)
{
	return queuedDozers == 0 && ownedDozers < desiredDozerCount(phase);
}

inline constexpr bool isCountedDozer(bool hasDozerAI, bool hasAssignedTemplate, bool matchesAssignedTemplate,
	bool unselectable)
{
	if (!hasDozerAI || unselectable)
		return false;
	return hasAssignedTemplate ? matchesAssignedTemplate : true;
}

inline constexpr unsigned int porterReserveCost(bool needsDozer, int porterCost)
{
	return needsDozer && porterCost > 0 ? static_cast<unsigned int>(porterCost) : 0u;
}

inline constexpr unsigned int LUMBER_MILL_RESERVE = 600u;

inline constexpr bool shouldReserveForLumberMill(bool needsArmy, bool hasScavengedBuildings,
	int ownedMills, int finishedFarms)
{
	return !needsArmy && hasScavengedBuildings && ownedMills < 5 && finishedFarms > ownedMills + 1;
}

inline constexpr float FARM_MIN_SPACING = 300.0f;
inline constexpr float FARM_FALLBACK_SPACING = 120.0f;

inline constexpr bool isFarmSiteSpaced(float distSq, float minSpacing)
{
	return distSq >= minSpacing * minSpacing;
}
}
