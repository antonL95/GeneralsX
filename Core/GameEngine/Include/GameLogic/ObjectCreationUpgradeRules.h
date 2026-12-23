#pragma once

namespace ObjectCreationUpgradeRules
{
inline constexpr bool stopsProducer(bool effectivelyDead, bool inactiveBody, bool sold)
{
	return sold || (effectivelyDead && !inactiveBody);
}
}
