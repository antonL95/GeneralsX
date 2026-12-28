#include "Common/HordeFormation.h"

#include <algorithm>

#include <cctype>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <tuple>
#include <utility>

namespace
{
bool equalsNoCase(const std::string& text, const char* expected)
{
	std::size_t index = 0;
	for (; index < text.size() && expected[index]; ++index)
	{
		if (std::tolower(static_cast<unsigned char>(text[index])) != std::tolower(static_cast<unsigned char>(expected[index])))
			return false;
	}
	return index == text.size() && !expected[index];
}

bool sameName(const std::string& left, const std::string& right)
{
	return left.size() == right.size() && equalsNoCase(left, right.c_str());
}

class Cursor
{
public:
	explicit Cursor(const std::vector<std::string>& tokens) : m_tokens(tokens) {}

	bool done() const { return m_next >= m_tokens.size(); }
	const std::string& peek() const { return m_tokens[m_next]; }

	bool take(std::string& value)
	{
		if (done())
			return false;
		value = m_tokens[m_next++];
		return true;
	}

	bool expect(const char* key)
	{
		if (done() || !equalsNoCase(m_tokens[m_next], key))
			return false;
		++m_next;
		return true;
	}

	bool takeInt(int& value)
	{
		std::string text;
		if (!take(text) || text.empty())
			return false;
		char* end = nullptr;
		errno = 0;
		const long parsed = std::strtol(text.c_str(), &end, 10);
		if (*end || errno == ERANGE || parsed < INT_MIN || parsed > INT_MAX)
			return false;
		value = static_cast<int>(parsed);
		return true;
	}

	bool takeFloat(float& value)
	{
		std::string text;
		if (!take(text) || text.empty())
			return false;
		char* end = nullptr;
		errno = 0;
		const float parsed = std::strtof(text.c_str(), &end);
		if (*end || errno == ERANGE)
			return false;
		value = parsed;
		return true;
	}

	bool takePoint(HordePoint& point)
	{
		return expect("X") && takeFloat(point.x) && expect("Y") && takeFloat(point.y);
	}

private:
	const std::vector<std::string>& m_tokens;
	std::size_t m_next = 0;
};

bool isRankKey(const std::string& token)
{
	static const char* const keys[] =
	{
		"RankNumber", "UnitType", "Position", "Leader", "RevokedWeaponCondition", "GrantedWeaponCondition"
	};
	for (const char* key : keys)
	{
		if (equalsNoCase(token, key))
			return true;
	}
	return false;
}
}

bool HordeAttributes::parseRankInfo(const std::vector<std::string>& tokens, HordeRankInfo& result)
{
	Cursor cursor(tokens);
	HordeRankInfo rank;
	bool hasNumber = false;
	bool hasType = false;
	std::string key;
	while (cursor.take(key))
	{
		if (equalsNoCase(key, "RankNumber"))
		{
			if (!cursor.takeInt(rank.rankNumber))
				return false;
			hasNumber = true;
		}
		else if (equalsNoCase(key, "UnitType"))
		{
			if (!cursor.take(rank.unitType))
				return false;
			hasType = true;
		}
		else if (equalsNoCase(key, "Position"))
		{
			HordeRankPosition position;
			if (!cursor.takePoint(position.point))
				return false;
			rank.positions.push_back(position);
		}
		else if (equalsNoCase(key, "Leader"))
		{
			if (rank.positions.empty())
				return false;
			HordeRankPosition& position = rank.positions.back();
			if (!cursor.takeInt(position.leaderRank) || !cursor.takeInt(position.leaderIndex))
				return false;
			position.hasLeader = true;
		}
		else if (equalsNoCase(key, "RevokedWeaponCondition") || equalsNoCase(key, "GrantedWeaponCondition"))
		{
			std::string& condition = equalsNoCase(key, "RevokedWeaponCondition") ? rank.revokedWeaponCondition : rank.grantedWeaponCondition;
			condition.clear();
			if (!cursor.done() && !isRankKey(cursor.peek()))
				cursor.take(condition);
		}
		else
		{
			return false;
		}
	}
	if (!hasNumber || !hasType)
		return false;
	result = std::move(rank);
	return true;
}

bool HordeAttributes::parseBannerCarrierPosition(const std::vector<std::string>& tokens, HordeBannerCarrierPosition& result)
{
	Cursor cursor(tokens);
	HordeBannerCarrierPosition banner;
	bool hasType = false;
	bool hasPosition = false;
	std::string key;
	while (cursor.take(key))
	{
		bool ok = false;
		if (equalsNoCase(key, "UnitType"))
			ok = hasType = cursor.take(banner.unitType);
		else if (equalsNoCase(key, "Pos"))
			ok = hasPosition = cursor.takePoint(banner.position);
		if (!ok)
			return false;
	}
	if (!hasType || !hasPosition)
		return false;
	result = std::move(banner);
	return true;
}

bool HordeAttributes::parseSplit(const std::vector<std::string>& tokens, HordeSplit& result)
{
	Cursor cursor(tokens);
	HordeSplit split;
	bool hasResult = false;
	bool hasType = false;
	std::string key;
	while (cursor.take(key))
	{
		bool ok = false;
		if (equalsNoCase(key, "SplitResult"))
			ok = hasResult = cursor.take(split.result);
		else if (equalsNoCase(key, "UnitType"))
			ok = hasType = cursor.take(split.unitType);
		else if (equalsNoCase(key, "RankNumber"))
			ok = cursor.takeInt(split.rankNumber);
		if (!ok)
			return false;
	}
	if (!hasResult || !hasType)
		return false;
	result = std::move(split);
	return true;
}

bool HordeAttributes::parseCombo(const std::vector<std::string>& tokens, HordeCombo& result)
{
	Cursor cursor(tokens);
	HordeCombo combo;
	bool hasTarget = false;
	bool hasResult = false;
	std::string key;
	while (cursor.take(key))
	{
		bool ok = false;
		if (equalsNoCase(key, "Target"))
			ok = hasTarget = cursor.take(combo.target);
		else if (equalsNoCase(key, "Result"))
			ok = hasResult = cursor.take(combo.result);
		else if (equalsNoCase(key, "InitiateVoice"))
			ok = cursor.take(combo.initiateVoice);
		if (!ok)
			return false;
	}
	if (!hasTarget || !hasResult)
		return false;
	result = std::move(combo);
	return true;
}

void HordeLayout::addRank(const HordeRankInfo& rank)
{
	auto insert = m_slots.begin();
	while (insert != m_slots.end() && insert->rank <= rank.rankNumber)
		++insert;
	std::vector<HordeSlot> added;
	added.reserve(rank.positions.size());
	for (std::size_t index = 0; index < rank.positions.size(); ++index)
	{
		const auto& position = rank.positions[index];
		added.push_back({ rank.rankNumber, static_cast<int>(index), rank.unitType, position.point,
			position.hasLeader, position.leaderRank, position.leaderIndex, m_rankInfoCount });
	}
	++m_rankInfoCount;
	m_slots.insert(insert, added.begin(), added.end());
}

std::size_t HordeLayout::centreIndex(const std::vector<HordePoint>& positions)
{
	HordePoint sum{};
	for (const HordePoint& position : positions)
	{
		sum.x += position.x;
		sum.y += position.y;
	}
	const float inverse = 1.0f / static_cast<float>(positions.size());
	const HordePoint mean{sum.x * inverse, sum.y * inverse};
	std::size_t centre = 0;
	float nearest = std::numeric_limits<float>::infinity();
	for (std::size_t index = 0; index < positions.size(); ++index)
	{
		const float x = mean.x - positions[index].x;
		const float y = mean.y - positions[index].y;
		const float distance = x * x + y * y;
		if (distance < nearest)
		{
			nearest = distance;
			centre = index;
		}
	}
	return centre;
}

void HordeLayout::addPayload(const std::string& name, int count)
{
	m_payloads.push_back({ name, count });
}

std::string HordeLayout::seatType(const std::string& born, const std::function<bool(const std::string&)>& listsBorn) const
{
	for (const HordeSlot& slot : m_slots)
	{
		if (sameName(slot.unitType, born))
			return born;
	}
	for (const HordePayload& payload : m_payloads)
	{
		if (listsBorn(payload.name))
			return payload.name;
	}
	return born;
}

int HordeLayout::findSlot(const std::string& unitType, const std::vector<bool>& occupied) const
{
	const auto isFree = [&occupied](std::size_t index)
	{
		return index >= occupied.size() || !occupied[index];
	};
	for (std::size_t index = 0; index < m_slots.size(); ++index)
	{
		if (isFree(index) && sameName(m_slots[index].unitType, unitType))
			return static_cast<int>(index);
	}
	for (std::size_t index = 0; index < m_slots.size(); ++index)
	{
		if (isFree(index))
			return static_cast<int>(index);
	}
	return -1;
}

std::vector<HordeMemberSlot> HordeLayout::initialMembers(int capacity) const
{
	std::vector<HordeMemberSlot> members;
	if (capacity <= 0)
		return members;

	std::vector<bool> occupied(m_slots.size(), false);
	for (std::size_t payload = 0; payload < m_payloads.size(); ++payload)
	{
		for (int count = 0; count < m_payloads[payload].count; ++count)
		{
			if (static_cast<int>(members.size()) >= capacity)
				return members;
			const int slot = findSlot(m_payloads[payload].name, occupied);
			if (slot >= 0)
				occupied[slot] = true;
			members.push_back({ payload, slot });
		}
	}
	return members;
}

HordeMemberSlot HordeLayout::nextReplacement(int capacity, const std::vector<bool>& occupied,
	const std::vector<std::string>& presentTypes, const std::function<bool(const std::string&)>& knownType) const
{
	if (!overfilled(capacity))
	{
		for (const HordeMemberSlot& entry : initialMembers(capacity))
		{
			if (entry.slot >= 0 && static_cast<std::size_t>(entry.slot) < occupied.size() && !occupied[entry.slot] &&
				knownType(m_payloads[entry.payload].name))
				return entry;
		}
		return { m_payloads.size(), -1 };
	}

	std::vector<int> needed(m_payloads.size(), 0);
	for (const HordeMemberSlot& entry : initialMembers(capacity))
		++needed[entry.payload];
	for (const std::string& type : presentTypes)
	{
		for (std::size_t payload = 0; payload < m_payloads.size(); ++payload)
		{
			if (needed[payload] > 0 && sameName(m_payloads[payload].name, type))
			{
				--needed[payload];
				break;
			}
		}
	}
	for (std::size_t payload = 0; payload < m_payloads.size(); ++payload)
	{
		if (needed[payload] > 0 && knownType(m_payloads[payload].name))
			return { payload, findSlot(m_payloads[payload].name, occupied) };
	}
	return { m_payloads.size(), -1 };
}

bool HordeLayout::overfilled(int capacity) const
{
	int payloadCount = 0;
	for (const HordePayload& payload : m_payloads)
		payloadCount += payload.count;
	return payloadCount > capacity;
}

std::vector<std::pair<int, int>> HordeLayout::overflowMoves(const std::vector<bool>& occupied, int capacity) const
{
	if (!overfilled(capacity))
		return {};
	std::vector<std::size_t> overflow;
	for (std::size_t slot = std::max(0, capacity); slot < m_slots.size() && slot < occupied.size(); ++slot)
	{
		if (occupied[slot])
			overflow.push_back(slot);
	}
	std::vector<std::pair<int, int>> moves;
	for (std::size_t free = 0; static_cast<int>(free) < capacity && free < m_slots.size() && !overflow.empty(); ++free)
	{
		if (free < occupied.size() && occupied[free])
			continue;
		const auto distanceSquared = [this, free](std::size_t slot)
		{
			const float x = m_slots[slot].position.x - m_slots[free].position.x;
			const float y = m_slots[slot].position.y - m_slots[free].position.y;
			return x * x + y * y;
		};
		const auto nearest = std::min_element(overflow.begin(), overflow.end(),
			[&distanceSquared](std::size_t a, std::size_t b) { return distanceSquared(a) < distanceSquared(b); });
		moves.push_back({ static_cast<int>(*nearest), static_cast<int>(free) });
		overflow.erase(nearest);
	}
	return moves;
}

HordePoint HordeLayout::rotate(HordePoint offset, float cosAngle, float sinAngle)
{
	const float forwardX = offset.x * cosAngle;
	const float sideX = offset.y * sinAngle;
	const float forwardY = offset.x * sinAngle;
	const float sideY = offset.y * cosAngle;
	return { forwardX - sideX, forwardY + sideY };
}

int HordeLayout::leaderSlot(int slot) const
{
	if (slot < 0 || static_cast<std::size_t>(slot) >= m_slots.size())
		return -1;
	const HordeSlot& follower = m_slots[slot];
	if (!follower.hasLeader || follower.leaderRank >= follower.rank)
		return -1;
	for (std::size_t index = 0; index < m_slots.size(); ++index)
	{
		const HordeSlot& leader = m_slots[index];
		if (leader.rank == follower.leaderRank && leader.index == follower.leaderIndex)
			return static_cast<int>(index);
	}
	return -1;
}

float HordeLayout::approachRange(float hordeRange, bool rangedHorde, float memberRange, float contactDistance)
{
	return rangedHorde ? hordeRange : std::max(memberRange, contactDistance);
}

float HordeLayout::scaledRange(float baseRange, float weaponBonus, float modifierMultiplier)
{
	return baseRange * weaponBonus * modifierMultiplier;
}

float HordeLayout::meleeReleaseRange(float hordeRadius, float targetRadius, float rangefinderRange, float cellSize)
{
	return hordeRadius + targetRadius + rangefinderRange + cellSize;
}

bool HordeLayout::withinMeleeReleaseRange(float separationSquared, float hordeRadius, float targetRadius,
	float rangefinderRange, float cellSize)
{
	const float reach = meleeReleaseRange(hordeRadius, targetRadius, rangefinderRange, cellSize);
	return separationSquared < reach * reach;
}

HordeLayout::MeleeRelease HordeLayout::meleeRelease(float separationSquared, float hordeRadius, float targetRadius,
	float rangefinderRange, float cellSize, bool first, bool crushAttack,
	int crusherLevel, int crushableLevel, bool combo)
{
	if (combo)
		return MeleeRelease::Legacy;
	if (!withinMeleeReleaseRange(separationSquared, hordeRadius, targetRadius, rangefinderRange, cellSize))
		return MeleeRelease::Approach;
	if (first && crushAttack && crusherLevel > 0 && crusherLevel > crushableLevel && separationSquared > hordeRadius * hordeRadius)
		return MeleeRelease::Approach;
	return MeleeRelease::Engage;
}

bool HordeLayout::withinAmoebaReach(float separationSquared, float weaponRange, float attackerRadius, float targetRadius, float cellSize)
{
	const float reach = weaponRange + attackerRadius + targetRadius + cellSize;
	return separationSquared <= reach * reach;
}

HordePoint HordeLayout::pointBeyond(HordePoint target, HordePoint from, float distance, float separation)
{
	if (separation <= 0.0f)
		return target;
	HordePoint point;
	point.x = target.x + (target.x - from.x) * (distance / separation);
	point.y = target.y + (target.y - from.y) * (distance / separation);
	return point;
}

float HordeLayout::distancePast(HordePoint position, HordePoint target, HordePoint from, float separation)
{
	if (separation <= 0.0f)
		return 0.0f;
	return ((position.x - target.x) * (target.x - from.x) + (position.y - target.y) * (target.y - from.y)) / separation;
}

bool HordeLayout::useOrderedBowReach(bool ordered, bool pureBowBox, bool eligibleGroundUnit)
{
	return ordered && pureBowBox && eligibleGroundUnit;
}

float HordeLayout::bowReach(float finder, float forwardRadius, float targetRadius)
{
	return finder + forwardRadius + targetRadius;
}

bool HordeLayout::idleBowInRange(float distanceSquared, float reach, bool finderInRange)
{
	return finderInRange && distanceSquared <= reach * reach;
}

float HordeBowBox::shortfall(HordePoint delta, HordePoint heading) const
{
	const float length = std::sqrt(heading.x * heading.x + heading.y * heading.y);
	if (length == 0)
		return delta.x == 0 && delta.y == 0 ? 0.f : std::numeric_limits<float>::max();
	const float u = std::max(0.f, std::abs(delta.x * heading.x + delta.y * heading.y) / length - forward);
	const float v = std::max(0.f, std::abs(delta.x * heading.y - delta.y * heading.x) / length - side);
	return u * u + v * v <= range * range ? 0.f : std::sqrt(u * u + v * v) - range;
}

bool HordeBowBox::contains(HordePoint delta, HordePoint heading) const
{
	return shortfall(delta, heading) == 0.f;
}

bool HordeBowBox::reachesSeen(HordePoint delta, HordePoint heading, float gapSquared, float vision) const
{
	return gapSquared <= vision * vision && contains(delta, heading);
}

HordePoint HordeBowBox::destination(HordePoint target, HordePoint from, float cellSize) const
{
	const HordePoint delta{target.x - from.x, target.y - from.y};
	if (contains(delta, delta))
		return from;
	const auto centre = [cellSize](float p) { return (std::floor(p / cellSize) + 0.5f) * cellSize; };
	const float stepX = std::copysign(cellSize, delta.x);
	const float stepY = std::copysign(cellSize, delta.y);
	HordePoint cell{delta.x == 0 ? from.x : centre(from.x), delta.y == 0 ? from.y : centre(from.y)};
	for (;;)
	{
		const HordePoint remaining{target.x - cell.x, target.y - cell.y};
		const HordePoint heading{cell.x - from.x, cell.y - from.y};
		if (heading.x * delta.x + heading.y * delta.y > 0 && contains(remaining, heading))
			return cell;
		const float x = std::abs(cell.x + stepX * 0.5f - from.x);
		const float y = std::abs(cell.y + stepY * 0.5f - from.y);
		const bool crossX = x * std::abs(delta.y) <= y * std::abs(delta.x);
		const bool crossY = y * std::abs(delta.x) <= x * std::abs(delta.y);
		if ((crossX && x > std::abs(delta.x)) || (crossY && y > std::abs(delta.y)))
			return target;
		if (crossX)
			cell.x += stepX;
		if (crossY)
			cell.y += stepY;
	}
}

bool HordeLayout::attackMoveTakes(bool groundUnit, bool boxReaches)
{
	return !groundUnit || boxReaches;
}

float HordeLayout::attackMoveExtraReach(float bonusRange, float baseRange, float targetRadius)
{
	return targetRadius + std::max(0.0f, bonusRange - baseRange);
}

bool HordeLayout::idleScanRuns(bool attackMove, bool bowBoxHorde)
{
	return !attackMove || !bowBoxHorde;
}

bool HordeLayout::acceptsInternalAttack(bool attackMove, bool bowBoxHorde, bool groundUnit, bool boxReaches)
{
	return !attackMove || !bowBoxHorde || attackMoveTakes(groundUnit, boxReaches);
}

HordePoint HordeLayout::standOffPoint(HordePoint target, HordePoint from, float distance, float separation)
{
	if (separation <= distance)
		return from;
	HordePoint point;
	point.x = target.x + (from.x - target.x) * (distance / separation);
	point.y = target.y + (from.y - target.y) * (distance / separation);
	return point;
}

bool HordeLayout::rankCanAttack(int rank, const std::vector<int>& released, const std::vector<int>& free)
{
	return (released.empty() && free.empty()) ||
		std::find(released.begin(), released.end(), rank) != released.end() ||
		std::find(free.begin(), free.end(), rank) != free.end();
}

std::vector<int> HordeLayout::nearestSlots(const std::vector<int>& currentSlots, const std::vector<HordePoint>& positions,
	float (*squareRoot)(float), float turnMagnitude, const std::vector<bool>& reserved) const
{
	std::vector<int> result(currentSlots.size(), -1);
	struct Group
	{
		std::vector<std::size_t> members;
		std::vector<int> slots;
	};
	const auto typeKey = [](std::string type) {
		for (char& letter : type)
		{
			if ('A' <= letter && letter <= 'Z')
				letter += 'a' - 'A';
		}
		return type;
	};
	std::map<std::string, Group> groups;
	for (std::size_t member = 0; member < currentSlots.size() && member < positions.size(); ++member)
	{
		const int slot = currentSlots[member];
		if (slot >= 0 && static_cast<std::size_t>(slot) < m_slots.size() &&
			std::isfinite(positions[member].x) && std::isfinite(positions[member].y))
			groups[typeKey(m_slots[slot].unitType)].members.push_back(member);
	}
	for (std::size_t slot = 0; slot < m_slots.size(); ++slot)
	{
		if (slot < reserved.size() && reserved[slot])
			continue;
		const HordeSlot& point = m_slots[slot];
		if (!std::isfinite(point.position.x) || !std::isfinite(point.position.y))
			continue;
		groups[typeKey(point.unitType)].slots.push_back(static_cast<int>(slot));
	}
	const auto assignRanks = [&](std::vector<std::size_t>& members, const std::vector<int>& available) {
		struct Rank
		{
			double x = 0.0;
			int number = 0;
			std::vector<std::size_t> slots;
		};
		std::map<int, Rank> byRank;
		for (int slot : available)
		{
			const HordeSlot& point = m_slots[slot];
			Rank& rank = byRank[point.rank];
			rank.number = point.rank;
			rank.x += point.position.x;
			rank.slots.push_back(slot);
		}
		std::sort(members.begin(), members.end(), [&](std::size_t a, std::size_t b) {
			return std::tie(positions[a].x, positions[a].y, currentSlots[a], a) <
				std::tie(positions[b].x, positions[b].y, currentSlots[b], b);
		});
		std::vector<Rank*> ranks;
		for (auto& item : byRank)
		{
			Rank& rank = item.second;
			rank.x /= rank.slots.size();
			ranks.push_back(&rank);
		}
		std::sort(ranks.begin(), ranks.end(), [](const Rank* a, const Rank* b) {
			return std::tie(a->x, a->number) < std::tie(b->x, b->number);
		});
		auto first = members.begin();
		std::size_t laterCapacity = available.size();
		for (std::size_t row = 0; row < ranks.size() && first != members.end(); ++row)
		{
			auto& slots = ranks[row]->slots;
			laterCapacity -= slots.size();
			const std::size_t left = members.end() - first;
			const std::size_t minimum = left > laterCapacity ? left - laterCapacity : 0;
			const std::size_t maximum = std::min(left, slots.size());
			auto last = first + maximum;
			if (row + 1 < ranks.size() && minimum < maximum)
			{
				const float boundary = static_cast<float>(0.5 * (ranks[row]->x + ranks[row + 1]->x));
				last = std::upper_bound(first + minimum, last, boundary, [&](float x, std::size_t member) {
					return x < positions[member].x;
				});
			}
			std::sort(first, last, [&](std::size_t a, std::size_t b) {
				return std::tie(positions[a].y, positions[a].x, currentSlots[a], a) <
					std::tie(positions[b].y, positions[b].x, currentSlots[b], b);
			});
			std::sort(slots.begin(), slots.end(), [&](std::size_t a, std::size_t b) {
				return std::tie(m_slots[a].position.y, m_slots[a].position.x, a) <
					std::tie(m_slots[b].position.y, m_slots[b].position.x, b);
			});
			auto slot = slots.begin();
			for (; first != last; ++first)
			{
				const auto latest = slots.end() - (last - first);
				const float y = positions[*first].y;
				auto closest = std::lower_bound(slot, latest, y, [&](std::size_t index, float value) {
					return m_slots[index].position.y < value;
				});
				if (closest != slot && y - m_slots[*(closest - 1)].position.y <= m_slots[*closest].position.y - y)
					--closest;
				result[*first] = static_cast<int>(*closest);
				slot = closest + 1;
			}
		}
	};
	const auto distance = [&](std::size_t member, int slot) {
		const float dx = positions[member].x - m_slots[slot].position.x;
		const float dy = positions[member].y - m_slots[slot].position.y;
		return squareRoot(dx * dx + dy * dy);
	};
	for (auto& entry : groups)
	{
		auto& members = entry.second.members;
		auto& slots = entry.second.slots;
		if (members.empty() || members.size() > slots.size())
			continue;
		constexpr float reversalThreshold = 3.14159265358979323846f * 0.75f;
		if (turnMagnitude <= reversalThreshold)
		{
			assignRanks(members, slots);
			continue;
		}
		std::sort(slots.begin(), slots.end(), [&](int a, int b) {
			const auto& left = m_slots[a].position;
			const auto& right = m_slots[b].position;
			return std::tie(left.y, left.x, a) < std::tie(right.y, right.x, b);
		});
		std::sort(members.begin(), members.end(), [&](std::size_t a, std::size_t b) {
			return std::tie(positions[a].y, positions[a].x, a) < std::tie(positions[b].y, positions[b].x, b);
		});
		std::size_t first = 0;
		while (first < members.size())
		{
			std::size_t last = first + 1;
			while (last < members.size() && m_slots[slots[last]].position.y == m_slots[slots[first]].position.y)
				++last;
			std::sort(members.begin() + first, members.begin() + last, [&](std::size_t a, std::size_t b) {
				return std::tie(positions[a].x, positions[a].y, a) < std::tie(positions[b].x, positions[b].y, b);
			});
			for (std::size_t i = first; i < last; ++i)
				result[members[i]] = slots[i];
			first = last;
		}
		std::sort(members.begin(), members.end());
		constexpr float margin = 0.001f;
		bool improved;
		do
		{
			improved = false;
			for (std::size_t i = 0; i < members.size(); ++i)
			{
				const auto a = members[i];
				for (std::size_t j = i + 1; j < slots.size(); ++j)
				{
					const bool occupied = j < members.size();
					const auto b = occupied ? members[j] : a;
					int& other = occupied ? result[b] : slots[j];
					const float before = distance(a, result[a]) + (occupied ? distance(b, other) : 0.0f);
					const float after = distance(a, other) + (occupied ? distance(b, result[a]) : 0.0f);
					if (after < before - margin)
					{
						std::swap(result[a], other);
						improved = true;
					}
				}
			}
		} while (improved);
	}
	return result;
}

std::vector<HordePoint> HordeLayout::placesAt(HordePoint anchor, HordePoint axes, HordePoint center,
	const std::vector<HordePoint>& slotOffsets) const
{
	std::vector<HordePoint> places;
	places.reserve(m_slots.size());
	for (std::size_t slot = 0; slot < m_slots.size(); ++slot)
	{
		const HordePoint random = slot < slotOffsets.size() ? slotOffsets[slot] : HordePoint{};
		HordePoint offset = m_slots[slot].position;
		offset.x += random.x - center.x;
		offset.y += random.y - center.y;
		const HordePoint turned = rotate(offset, axes.x, axes.y);
		places.push_back({anchor.x + turned.x, anchor.y + turned.y});
	}
	return places;
}

std::vector<int> HordeLayout::farthestFirstSlots(const std::vector<int>& currentSlots, const std::vector<HordePoint>& positions,
	const std::vector<bool>& reserved, const std::vector<HordePoint>& places,
	const std::vector<std::string>& memberTypes) const
{
	std::vector<int> result(currentSlots.size(), -1);
	const auto typeKey = [](std::string type) {
		for (char& letter : type)
		{
			if ('A' <= letter && letter <= 'Z')
				letter += 'a' - 'A';
		}
		return type;
	};
	std::vector<std::string> slotTypes;
	slotTypes.reserve(m_slots.size());
	for (const HordeSlot& slot : m_slots)
		slotTypes.push_back(typeKey(slot.unitType));
	std::vector<std::size_t> members;
	std::vector<std::string> types;
	std::vector<int> slots;
	std::vector<bool> slotAdded(m_slots.size(), false);
	for (std::size_t member = 0; member < currentSlots.size() && member < positions.size(); ++member)
	{
		const int slot = currentSlots[member];
		if (slot >= 0 && static_cast<std::size_t>(slot) < m_slots.size() &&
			std::isfinite(positions[member].x) && std::isfinite(positions[member].y))
		{
			members.push_back(member);
			types.push_back(member < memberTypes.size() ? typeKey(memberTypes[member]) : slotTypes[slot]);
			if (types.back() == slotTypes[slot] && !(static_cast<std::size_t>(slot) < reserved.size() && reserved[slot]) &&
				!slotAdded[slot] && std::isfinite(m_slots[slot].position.x) && std::isfinite(m_slots[slot].position.y))
			{
				slots.push_back(slot);
				slotAdded[slot] = true;
			}
		}
	}
	for (std::size_t slot = 0; slot < m_slots.size(); ++slot)
	{
		if (slotAdded[slot] || (slot < reserved.size() && reserved[slot]))
			continue;
		const HordeSlot& point = m_slots[slot];
		if (!std::isfinite(point.position.x) || !std::isfinite(point.position.y))
			continue;
		slots.push_back(static_cast<int>(slot));
	}
	while (!members.empty())
	{
		std::size_t worstMember = members.size();
		std::size_t worstSlot = slots.size();
		float worstDistSq = -1.0f;
		for (std::size_t mi = 0; mi < members.size(); ++mi)
		{
			const HordePoint& pos = positions[members[mi]];
			std::size_t bestSlot = slots.size();
			float bestDistSq = std::numeric_limits<float>::infinity();
			for (std::size_t si = 0; si < slots.size(); ++si)
			{
				const std::size_t slot = slots[si];
				if (slotTypes[slot] != types[mi])
					continue;
				const HordePoint& dst = slot < places.size() ? places[slot] : m_slots[slot].position;
				const float dx = pos.x - dst.x;
				const float dy = pos.y - dst.y;
				const float distSq = dx * dx + dy * dy;
				if (distSq < bestDistSq)
				{
					bestDistSq = distSq;
					bestSlot = si;
				}
			}
			if (bestSlot < slots.size() && bestDistSq > worstDistSq)
			{
				worstDistSq = bestDistSq;
				worstMember = mi;
				worstSlot = bestSlot;
			}
		}
		if (worstMember == members.size())
			break;
		result[members[worstMember]] = slots[worstSlot];
		members[worstMember] = members.back();
		members.pop_back();
		types[worstMember] = types.back();
		types.pop_back();
		slots.erase(slots.begin() + static_cast<std::ptrdiff_t>(worstSlot));
	}
	return result;
}

float HordeLayout::memberFollowSpeed(float hordeSpeed, float behind, float catchUpPerFrame)
{
	const float slotLag = std::max(0.0f, behind - hordeSpeed);
	return std::max(0.0f, hordeSpeed + slotLag * catchUpPerFrame);
}

HordeLayout::FootFormationStep HordeLayout::footFormationStep(bool hordeStopped, bool hasPreviousPose, bool previousAnchorMoving)
{
	if (hordeStopped || !hasPreviousPose)
		return FootFormationStep::CurrentSlot;
	return previousAnchorMoving ? FootFormationStep::PreviousSlot : FootFormationStep::HoldStart;
}

float HordeLayout::footDirectSlotStep(float distance, float maxSpeed)
{
	if (distance <= 0.0f || maxSpeed <= 0.0f)
		return 0.0f;
	return std::min(distance, maxSpeed);
}

bool HordeLayout::isRiderHeadingAligned(float angleDiffRadians)
{
	return std::fabs(angleDiffRadians) <= RIDER_HEADING_ALIGN_TOLERANCE;
}

bool HordeLayout::shouldHoldCavalryTurn(bool reforming, bool lowSpeed, bool ridersAligned)
{
	return reforming || (lowSpeed && !ridersAligned);
}
