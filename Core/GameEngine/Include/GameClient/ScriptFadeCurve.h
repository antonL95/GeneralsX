#pragma once

namespace ScriptFadeCurve
{
struct Spec
{
	int increase;
	int hold;
	int decrease;
	float minFade;
	float maxFade;
};

inline float valueAt(const Spec& spec, double fadeFrame)
{
	if (fadeFrame <= static_cast<double>(spec.increase))
	{
		if (spec.increase <= 0)
			return spec.maxFade;
		const float factor = static_cast<float>(fadeFrame / static_cast<double>(spec.increase));
		return spec.minFade + factor * (spec.maxFade - spec.minFade);
	}
	fadeFrame -= static_cast<double>(spec.increase);
	if (fadeFrame <= static_cast<double>(spec.hold))
		return spec.maxFade;
	fadeFrame -= static_cast<double>(spec.hold);
	if (fadeFrame <= static_cast<double>(spec.decrease))
	{
		const int divisor = spec.decrease + 1;
		const float factor = static_cast<float>(fadeFrame / static_cast<double>(divisor));
		return spec.maxFade + factor * (spec.minFade - spec.maxFade);
	}
	return spec.minFade;
}
}
