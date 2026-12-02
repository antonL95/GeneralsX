#pragma once

#include <stdint.h>

namespace FixedClock
{
#ifdef _WIN32
	inline bool isEnabled() { return false; }
	inline bool isRunning() { return false; }
	inline bool advance(uint32_t, uint32_t) { return false; }
	inline uint32_t milliseconds() { return 0; }
#else
	bool isEnabled();
	bool isRunning();
	bool advance(uint32_t logicFrame, uint32_t stepsPerSecond);
	uint32_t milliseconds();
#endif
}
