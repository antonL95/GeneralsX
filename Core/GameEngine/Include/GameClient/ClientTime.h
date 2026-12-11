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
