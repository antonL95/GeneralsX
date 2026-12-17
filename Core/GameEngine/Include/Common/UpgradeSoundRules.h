#pragma once

namespace UpgradeSoundRules
{
struct Completion
{
	bool playResearchSound;
	bool queueFallbackEva;
};

inline constexpr Completion forCompletion(bool hasResearchSound, bool hasEvaEvent)
{
	return {hasResearchSound, !hasResearchSound && !hasEvaEvent};
}
}
