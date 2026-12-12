#pragma once

#include <algorithm>

struct ReflectionArea
{
	float minX = 1.0f;
	float minY = 1.0f;
	float maxX = -1.0f;
	float maxY = -1.0f;
	bool any = false;

	void addFullScreen()
	{
		minX = minY = -1.0f;
		maxX = maxY = 1.0f;
		any = true;
	}

	bool addProjected(float lowX, float lowY, float highX, float highY, float margin)
	{
		const float clippedLowX = std::max(lowX - margin, -1.0f);
		const float clippedLowY = std::max(lowY - margin, -1.0f);
		const float clippedHighX = std::min(highX + margin, 1.0f);
		const float clippedHighY = std::min(highY + margin, 1.0f);
		if (clippedLowX >= clippedHighX || clippedLowY >= clippedHighY)
			return false;
		if (!any) {
			minX = clippedLowX;
			minY = clippedLowY;
			maxX = clippedHighX;
			maxY = clippedHighY;
			any = true;
		} else {
			minX = std::min(minX, clippedLowX);
			minY = std::min(minY, clippedLowY);
			maxX = std::max(maxX, clippedHighX);
			maxY = std::max(maxY, clippedHighY);
		}
		return true;
	}
};
