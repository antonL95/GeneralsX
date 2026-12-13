#include "GameClient/UiClock.h"

#include <cstdlib>
#include <cstring>

UiClock &UiClock::instance()
{
	static UiClock clock;
	return clock;
}

void UiClock::setMode(Mode mode, UnsignedInt stepMs)
{
	m_mode = mode;
	m_stepMs = stepMs;
	m_elapsed = 0;
	m_started = false;
}

void UiClock::tick()
{
	switch (m_mode)
	{
		case Mode::Frozen:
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
