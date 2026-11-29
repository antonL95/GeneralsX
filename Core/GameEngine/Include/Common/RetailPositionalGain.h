#pragma once

namespace RetailPositionalGain
{

struct Split
{
	float volume;
	float minGain;
};

inline float combined(float volume, float floor, float distance)
{
	const float scaled = volume * distance;
	return scaled > floor ? scaled : floor;
}

inline Split split(float volume, float floor)
{
	if (floor <= 0.0f)
		return { volume, 0.0f };
	if (floor >= volume)
		return { floor, 1.0f };
	return { volume, floor / volume };
}

inline float clampedSpatialGain(const Split& gain, float distance)
{
	const float clamped = distance < gain.minGain ? gain.minGain : (distance > 1.0f ? 1.0f : distance);
	return gain.volume * clamped;
}

}
