#include "GameClient/UiClock.h"

#include <cstdlib>
#include <cstring>

UiClock &UiClock::instance()
{
	static UiClock clock;
	return clock;
}

void UiClock::setMode(Mode mode, UnsignedInt stepMs, bool explicitMode)
{
	m_mode = mode;
	m_stepMs = stepMs;
	m_elapsed = 0;
	m_started = false;
	m_hasLogicFrame = false;
	m_lastLogicFrame = 0;
	if (explicitMode)
		m_explicitMode = true;
}

void UiClock::setDefaultCaptureMode(Mode mode, UnsignedInt stepMs)
{
	if (m_explicitMode || (m_mode == mode && m_stepMs == stepMs))
		return;
	setMode(mode, stepMs, false);
}

void UiClock::tick()
{
	++m_tickCount;
	switch (m_mode)
	{
		case Mode::Frozen:
		case Mode::LogicStep:
			m_elapsed = 0;
			break;
		case Mode::Step:
			m_elapsed = m_stepMs;
			break;
		case Mode::Real:
		{
			const auto now = std::chrono::steady_clock::now();
			if (!m_started)
			{
				m_started = true;
				m_last = now;
				m_elapsed = 0;
				break;
			}
			const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_last);
			m_elapsed = static_cast<UnsignedInt>(elapsed.count() < 0 ? 0 : elapsed.count());
			m_last += std::chrono::milliseconds(m_elapsed);
			break;
		}
	}
}

void UiClock::tickLogic(UnsignedInt logicFrame)
{
	++m_tickCount;
	if (m_mode != Mode::LogicStep)
	{
		m_elapsed = 0;
		return;
	}
	if (!m_hasLogicFrame)
	{
		m_hasLogicFrame = true;
		m_lastLogicFrame = logicFrame;
		m_elapsed = 0;
		return;
	}
	if (logicFrame > m_lastLogicFrame)
	{
		m_elapsed = (logicFrame - m_lastLogicFrame) * m_stepMs;
		m_lastLogicFrame = logicFrame;
	}
	else if (logicFrame < m_lastLogicFrame)
	{
		m_lastLogicFrame = logicFrame;
		m_elapsed = 0;
	}
	else
	{
		m_elapsed = 0;
	}
}

bool UiClock::parseMode(const char *text, Mode &mode, UnsignedInt &stepMs)
{
	if (!text)
		return false;
	if (std::strcmp(text, "real") == 0)
	{
		mode = Mode::Real;
		stepMs = 0;
		return true;
	}
	if (std::strcmp(text, "frozen") == 0)
	{
		mode = Mode::Frozen;
		stepMs = 0;
		return true;
	}
	if (std::strncmp(text, "step:", 5) == 0)
	{
		char *end = nullptr;
		const unsigned long value = std::strtoul(text + 5, &end, 10);
		if (end == text + 5 || *end != '\0' || value == 0 || value > 60000)
			return false;
		mode = Mode::Step;
		stepMs = static_cast<UnsignedInt>(value);
		return true;
	}
	return false;
}
