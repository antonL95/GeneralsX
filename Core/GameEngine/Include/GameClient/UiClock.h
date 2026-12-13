#pragma once

#include <chrono>
#include <cstdint>

#include "Precompiled/BaseTypes.h"

class UiClock
{
public:
	enum class Mode { Real, Frozen, Step, LogicStep };

	static UiClock &instance();

	void setMode(Mode mode, UnsignedInt stepMs = 0, bool explicitMode = false);
	void setDefaultCaptureMode(Mode mode, UnsignedInt stepMs);
	Mode mode() const { return m_mode; }
	void tick();
	void tickLogic(UnsignedInt logicFrame);
	UnsignedInt elapsedSinceLastTick() const { return m_elapsed; }
	uint64_t tickCount() const { return m_tickCount; }
	static bool parseMode(const char *text, Mode &mode, UnsignedInt &stepMs);

private:
	Mode m_mode = Mode::Real;
	UnsignedInt m_stepMs = 0;
	UnsignedInt m_elapsed = 0;
	uint64_t m_tickCount = 0;
	bool m_explicitMode = false;
	bool m_started = false;
	bool m_hasLogicFrame = false;
	UnsignedInt m_lastLogicFrame = 0;
	std::chrono::steady_clock::time_point m_last;
};
