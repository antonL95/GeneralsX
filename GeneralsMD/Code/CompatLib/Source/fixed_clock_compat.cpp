#include "fixed_clock_compat.h"

#include <atomic>
#include <chrono>
#include <stdlib.h>

namespace
{
	const uint32_t RunningBaseMs = 10000000;

	const char* startSetting()
	{
		static const char* const setting = getenv("GENERALSX_TEST_FIXED_CLOCK");
		return setting;
	}

	std::atomic<bool> s_running(false);
	std::atomic<uint32_t> s_milliseconds(RunningBaseMs);
	uint64_t s_steps = 0;
}

bool FixedClock::isEnabled()
{
	return startSetting() != nullptr;
}

bool FixedClock::isRunning()
{
	return s_running.load(std::memory_order_relaxed);
}

bool FixedClock::advance(uint32_t logicFrame, uint32_t stepsPerSecond)
{
	if (!isEnabled())
		return false;
	if (!isRunning())
	{
		static const uint32_t startFrame = strtoul(startSetting(), nullptr, 10);
		if (logicFrame < startFrame)
			return false;
		s_running.store(true, std::memory_order_relaxed);
		return true;
	}
	++s_steps;
	s_milliseconds.store(RunningBaseMs + static_cast<uint32_t>(s_steps * 1000 / stepsPerSecond), std::memory_order_relaxed);
	return true;
}

uint32_t FixedClock::milliseconds()
{
	if (isRunning())
		return s_milliseconds.load(std::memory_order_relaxed);
	static const std::chrono::steady_clock::time_point processStart = std::chrono::steady_clock::now();
	return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now() - processStart).count());
}
