#pragma once

#include <chrono>
#include <cstdint>

#include "Precompiled/BaseTypes.h"

class UiClock
{
public:
	enum class Mode { Real, Frozen, Step };

	static UiClock &instance();

	void setMode(Mode mode, UnsignedInt stepMs = 0);
	Mode mode() const { return m_mode; }
	void tick();
	UnsignedInt elapsedSinceLastTick() const { return m_elapsed; }
	static bool parseMode(const char *text, Mode &mode, UnsignedInt &stepMs);

private:
	Mode m_mode = Mode::Real;
	UnsignedInt m_stepMs = 0;
	UnsignedInt m_elapsed = 0;
	bool m_started = false;
	std::chrono::steady_clock::time_point m_last;
};
