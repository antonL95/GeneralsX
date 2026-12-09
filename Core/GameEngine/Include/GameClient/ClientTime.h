#pragma once

#include <algorithm>
#include <cmath>

namespace ClientTime
{
inline constexpr int FRAMES_PER_SECOND = 30;

inline int framesPerLogicFrame(int logicFramesPerSecond)
{
	return logicFramesPerSecond > 0 ? std::max(1, FRAMES_PER_SECOND / logicFramesPerSecond) : 1;
}

inline float timeScale(float logicTimeScaleOverFpsRatio, int logicFramesPerSecond)
{
	const int frames = framesPerLogicFrame(logicFramesPerSecond);
	return frames == 1 ? logicTimeScaleOverFpsRatio : logicTimeScaleOverFpsRatio * static_cast<float>(frames);
}

inline float perClientFrame(float perLogicStep, int clientFrames)
{
	return clientFrames > 1 ? perLogicStep / static_cast<float>(clientFrames) : perLogicStep;
}

inline float perClientFrameSquared(float perLogicStepSquared, int clientFrames)
{
	if (clientFrames <= 1)
		return perLogicStepSquared;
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
	void advance(float logicFramePhase, int clientFramesPerLogicFrame, Integrate&& integrate, Tick&& tick)
	{
		if (m_complete)
			return;
		const float frames = static_cast<float>(clientFramesPerLogicFrame);
		const float target = clientFramesPerLogicFrame == 1 ? logicFramePhase : logicFramePhase * frames;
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
