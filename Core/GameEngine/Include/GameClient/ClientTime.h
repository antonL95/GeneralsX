#pragma once

#include <algorithm>
#include <cmath>

#include "Common/LogicRate.h"

namespace ClientTime
{
inline constexpr int FRAMES_PER_SECOND = 30;

inline constexpr int FRAMES_PER_LOGIC_STEP = FRAMES_PER_SECOND / LogicRate::FRAMES_PER_SECOND;

inline float timeScale(float logicTimeScaleOverFpsRatio)
{
	return logicTimeScaleOverFpsRatio * static_cast<float>(FRAMES_PER_LOGIC_STEP);
}

inline float logicTimeScale(float logicTimeScaleOverFpsRatio)
{
	return logicTimeScaleOverFpsRatio;
}

inline float logicFramesFromClientScale(float clientTimeScale)
{
	return clientTimeScale / static_cast<float>(FRAMES_PER_LOGIC_STEP);
}

inline float perSecondStep(float perSecond, float clientTimeScale)
{
	return perSecond * clientTimeScale / static_cast<float>(FRAMES_PER_SECOND);
}

inline float countdown(float remainingLogicFrames, float logicTimeScale)
{
	return std::max(0.0f, remainingLogicFrames - logicTimeScale);
}

inline double clientFrames(double renderFrameValue)
{
	return renderFrameValue * static_cast<double>(FRAMES_PER_LOGIC_STEP);
}

inline double clientFramesSince(double renderFrameValue, unsigned int startLogicFrame)
{
	return clientFrames(renderFrameValue - static_cast<double>(startLogicFrame));
}

inline int logicFramesFromClientFrames(int clientFrameCount)
{
	return std::max(1, (clientFrameCount + FRAMES_PER_LOGIC_STEP - 1) / FRAMES_PER_LOGIC_STEP);
}

inline bool refreshDue(unsigned int logicFrame, unsigned int lastRefreshFrame, int intervalClientFrames)
{
	return logicFrame < lastRefreshFrame ||
		logicFrame - lastRefreshFrame >= static_cast<unsigned int>(logicFramesFromClientFrames(intervalClientFrames));
}

inline int periodsCrossed(double clientFrame, long long& lastPeriod, int periodClientFrames)
{
	const long long period = static_cast<long long>(std::floor(clientFrame / static_cast<double>(std::max(1, periodClientFrames))));
	if (lastPeriod < 0 || period < lastPeriod)
	{
		lastPeriod = period;
		return 0;
	}
	const int crossed = static_cast<int>(period - lastPeriod);
	lastPeriod = period;
	return crossed;
}

struct TimedFlash
{
	struct Result
	{
		int toggles;
		bool finished;
	};

	double start = 0.0;
	long long period = -1;

	void begin(double clientFrame)
	{
		start = clientFrame;
		period = -1;
	}

	Result update(double clientFrame, int durationClientFrames, int periodClientFrames)
	{
		if (clientFrame - start >= static_cast<double>(durationClientFrames))
			return {0, true};
		return {periodsCrossed(clientFrame - start, period, periodClientFrames), false};
	}
};

inline int flashCountForSeconds(int seconds, int clientFramesPerFlash)
{
	return seconds * FRAMES_PER_SECOND / std::max(1, clientFramesPerFlash);
}

inline double renderFrame(unsigned int logicFrame, float logicFramePhase)
{
	return static_cast<double>(logicFrame) + static_cast<double>(logicFramePhase);
}

inline float renderSeconds(double renderFrameValue)
{
	return static_cast<float>(renderFrameValue / static_cast<double>(LogicRate::FRAMES_PER_SECOND));
}

inline float cyclePhase(double frame, float periodFrames)
{
	if (periodFrames <= 0.0f)
		return 0.0f;
	const double cycles = frame / static_cast<double>(periodFrames);
	return static_cast<float>(cycles - std::floor(cycles));
}

inline unsigned int clientFramesFromMs(unsigned int milliseconds)
{
	return (milliseconds * static_cast<unsigned int>(FRAMES_PER_SECOND) + 500u) / 1000u;
}

inline float logicFramesFromMs(float milliseconds)
{
	return milliseconds * 0.001f * static_cast<float>(LogicRate::FRAMES_PER_SECOND);
}

inline float dampingOverFrames(float perFrame, float frames)
{
	return 1.0f - std::pow(1.0f - perFrame, frames);
}

inline int stepsDue(double now, double& last, float delayFrames)
{
	if (delayFrames <= 0.0f)
	{
		last = now;
		return 1;
	}
	const double elapsed = now - last;
	if (elapsed < static_cast<double>(delayFrames))
		return 0;
	const int steps = static_cast<int>(elapsed / static_cast<double>(delayFrames));
	last += static_cast<double>(steps) * static_cast<double>(delayFrames);
	return steps;
}

inline float perClientFrame(float perLogicStep, int clientFrames)
{
	return perLogicStep / static_cast<float>(clientFrames);
}

inline float perClientFrameSquared(float perLogicStepSquared, int clientFrames)
{
	const float frames = static_cast<float>(clientFrames);
	return perLogicStepSquared * (1.0f / (frames * frames));
}

class FrameSplitter
{
public:
	struct State
	{
		float drawn;
		int ticked;
		bool complete;
	};

	State state() const { return {m_drawn, m_ticked, m_complete}; }
	void restore(State state)
	{
		m_drawn = state.drawn;
		m_ticked = state.ticked;
		m_complete = state.complete;
	}

	void startLogicFrame()
	{
		m_drawn = 0.0f;
		m_ticked = 0;
		m_complete = false;
	}

	void reset()
	{
		m_drawn = 1.0f;
		m_ticked = 0;
		m_complete = true;
	}

	template <class Integrate, class Tick>
	void advance(float logicFramePhase, Integrate&& integrate, Tick&& tick)
	{
		if (m_complete)
			return;
		const float frames = static_cast<float>(FRAMES_PER_LOGIC_STEP);
		const float target = logicFramePhase * frames;
		while (m_drawn < target)
		{
			const int frame = static_cast<int>(std::floor(m_drawn));
			if (frame > m_ticked)
			{
				tick(frame);
				m_ticked = frame;
			}
			const float next = std::min(target, static_cast<float>(frame + 1));
			integrate(next - m_drawn);
			m_drawn = next;
		}
		if (m_drawn >= frames)
			m_complete = true;
	}

private:
	float m_drawn = 1.0f;
	int m_ticked = 0;
	bool m_complete = true;
};
}
