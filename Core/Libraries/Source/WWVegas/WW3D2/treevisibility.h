#pragma once

#include <cmath>

struct TreeCullView
{
	float matrix[12];
	float horizontalFov;
	float verticalFov;
	float depth;
};

inline bool treeCullViewCovers(const TreeCullView &reference, const TreeCullView &current, float pad)
{
	if (reference.horizontalFov != current.horizontalFov || reference.verticalFov != current.verticalFov || reference.depth != current.depth)
		return false;
	float rotation = 0.0f;
	for (int row = 0; row < 3; row++) {
		for (int column = 0; column < 3; column++) {
			rotation = std::fmax(rotation, std::fabs(reference.matrix[row * 4 + column] - current.matrix[row * 4 + column]));
		}
	}
	float distanceSquared = 0.0f;
	for (int row = 0; row < 3; row++) {
		const float delta = current.matrix[row * 4 + 3] - reference.matrix[row * 4 + 3];
		distanceSquared += delta * delta;
	}
	return std::sqrt(distanceSquared) + rotation * current.depth <= pad;
}
