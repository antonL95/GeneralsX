#pragma once

#include <vector>

namespace HelpSpellRules
{
inline constexpr const char* MEASURED_POWER = "SpellBookRallyingCallGondor";
inline constexpr unsigned FIRST_LOOK_FRAME = 26;
inline constexpr unsigned LOOK_FRAMES = 5;
inline constexpr unsigned RETRY_FRAMES = 50;
inline constexpr unsigned RECENT_HIT_FRAMES = 10;
inline constexpr float NEIGHBOUR_REACH = 400.0f;

struct Unit
{
	unsigned id = 0;
	int owner = -1;
	float x = 0.0f;
	float y = 0.0f;
	bool fighting = false;
	unsigned lastEnemyHitFrame = 0;
};

inline unsigned framesToNextLook(unsigned frame)
{
	if (frame < FIRST_LOOK_FRAME)
		return FIRST_LOOK_FRAME - frame;
	return LOOK_FRAMES - (frame - FIRST_LOOK_FRAME) % LOOK_FRAMES;
}

inline bool isLookFrame(unsigned frame)
{
	return frame >= FIRST_LOOK_FRAME && (frame - FIRST_LOOK_FRAME) % LOOK_FRAMES == 0;
}

inline bool isEnemyHit(bool attackerExists, bool attackerIsEnemy, bool savedPlayerIsEnemy)
{
	return attackerExists ? attackerIsEnemy : savedPlayerIsEnemy;
}

inline bool recentlyHit(const Unit& unit, unsigned frame)
{
	return unit.lastEnemyHitFrame != 0 && frame - unit.lastEnemyHitFrame <= RECENT_HIT_FRAMES;
}

inline int chooseTarget(const std::vector<Unit>& units, int caster, unsigned frame)
{
	int chosen = -1;
	for (int index = 0; index < static_cast<int>(units.size()); ++index)
	{
		const Unit& unit = units[index];
		if (unit.owner == caster && (unit.fighting || recentlyHit(unit, frame)) &&
			(chosen < 0 || unit.id < units[chosen].id))
			chosen = index;
	}
	if (chosen < 0)
		return -1;
	for (const Unit& unit : units)
	{
		const float dx = unit.x - units[chosen].x;
		const float dy = unit.y - units[chosen].y;
		if (unit.owner == caster && recentlyHit(unit, frame) && dx * dx + dy * dy <= NEIGHBOUR_REACH * NEIGHBOUR_REACH)
			return chosen;
	}
	return -1;
}
}
