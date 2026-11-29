#pragma once

struct RetailSuppressionCache
{
	float x = 0.0f;
	float y = 0.0f;
	float multiplier = 1.0f;
	unsigned int revision = 0;
	bool valid = false;

	bool stale(float soundX, float soundY, float recheckDelta, unsigned int listRevision) const
	{
		return !valid || revision != listRevision ||
			soundX - x > recheckDelta || x - soundX > recheckDelta ||
			soundY - y > recheckDelta || y - soundY > recheckDelta;
	}

	void store(float soundX, float soundY, float suppression, unsigned int listRevision)
	{
		x = soundX;
		y = soundY;
		multiplier = suppression;
		revision = listRevision;
		valid = true;
	}
};
