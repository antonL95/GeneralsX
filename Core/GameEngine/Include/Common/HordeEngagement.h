#pragma once

struct HordeEngagement
{
	int target = -1;
	float x = 0.0f;
	float y = 0.0f;

	bool remainsStationary(int id, float currentX, float currentY)
	{
		if (target != id || x != currentX || y != currentY)
		{
			*this = {};
			return false;
		}
		return true;
	}
};

struct HordeAttackRanks
{
	bool melee = false;
	bool ranged = false;

	void addWeapon(bool isMelee)
	{
		melee |= isMelee;
		ranged |= !isMelee;
	}

	bool engageAtRange(bool rangedFinder, bool inRange) const
	{
		return melee && ranged && rangedFinder && inRange;
	}
};
