#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <mutex>
#include <vector>

struct RenderSummary
{
	unsigned int count = 0;
	double minMs = 0.0;
	double p50Ms = 0.0;
	double p99Ms = 0.0;
	double maxMs = 0.0;
};

class RenderSamples
{
public:
	static RenderSummary summarize(std::vector<double> values)
	{
		RenderSummary summary;
		if (values.empty())
			return summary;
		std::sort(values.begin(), values.end());
		summary.count = static_cast<unsigned int>(values.size());
		summary.minMs = values.front();
		summary.maxMs = values.back();
		summary.p50Ms = values[rank(values.size(), 0.50)];
		summary.p99Ms = values[rank(values.size(), 0.99)];
		return summary;
	}

	void setEnabled(bool enabled) { m_enabled.store(enabled, std::memory_order_release); }
	bool enabled() const { return m_enabled.load(std::memory_order_acquire); }

	void add(double ms)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_values.push_back(ms);
	}

	RenderSummary take()
	{
		std::vector<double> values;
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			values.swap(m_values);
		}
		return summarize(std::move(values));
	}

private:
	static size_t rank(size_t count, double fraction)
	{
		const size_t ordinal = static_cast<size_t>(std::ceil(fraction * static_cast<double>(count)));
		return ordinal == 0 ? 0 : ordinal - 1;
	}

	std::atomic<bool> m_enabled{false};
	std::mutex m_mutex;
	std::vector<double> m_values;
};

class PacingProbe
{
public:
	struct Iteration
	{
		unsigned int logicFrames;
		double totalMs;
		double logicMs;
		double drawMs;
		double updateTime;
		double phase;
	};

	struct Window
	{
		double wallSeconds;
		unsigned int logicFrames;
		unsigned int iterations;
		unsigned int maxLogicPerIteration;
		double updateTimeSum;
		double phaseMin;
		double phaseMax;
		unsigned int syncDelta;
		double slowestMs;
		double slowestLogicMs;
		double slowestDrawMs;
		double busyMs;
		RenderSummary render;
	};

	static RenderSamples &renderSamples()
	{
		static RenderSamples samples;
		return samples;
	}

	void begin(double nowSeconds, unsigned int syncTime)
	{
		m_windowStart = nowSeconds;
		m_syncStart = syncTime;
		m_current = Window();
		m_current.phaseMin = 2.0;
		m_current.phaseMax = -1.0;
	}

	bool record(const Iteration &iteration, double nowSeconds, unsigned int syncTime)
	{
		++m_current.iterations;
		m_current.logicFrames += iteration.logicFrames;
		if (iteration.logicFrames > m_current.maxLogicPerIteration)
			m_current.maxLogicPerIteration = iteration.logicFrames;
		m_current.updateTimeSum += iteration.updateTime;
		m_current.busyMs += iteration.totalMs;
		if (iteration.phase < m_current.phaseMin)
			m_current.phaseMin = iteration.phase;
		if (iteration.phase > m_current.phaseMax)
			m_current.phaseMax = iteration.phase;
		if (iteration.totalMs > m_current.slowestMs)
		{
			m_current.slowestMs = iteration.totalMs;
			m_current.slowestLogicMs = iteration.logicMs;
			m_current.slowestDrawMs = iteration.drawMs;
		}
		if (nowSeconds - m_windowStart < 1.0)
			return false;
		m_current.wallSeconds = nowSeconds - m_windowStart;
		m_current.syncDelta = syncTime - m_syncStart;
		m_last = m_current;
		begin(nowSeconds, syncTime);
		return true;
	}

	const Window &last() const { return m_last; }

	void setRender(const RenderSummary &render) { m_last.render = render; }

	int format(char *buffer, size_t size) const
	{
		return std::snprintf(buffer, size,
			"PACING wall=%.3f logic=%u iter=%u maxlogic=%u updatetime=%.4f phase=%.3f..%.3f sync=%u slowest=%.1fms logic=%.1fms draw=%.1fms render=%.1f/%.1f/%.1fms present=%u busy=%.0f%%",
			m_last.wallSeconds, m_last.logicFrames, m_last.iterations, m_last.maxLogicPerIteration, m_last.updateTimeSum,
			m_last.phaseMin, m_last.phaseMax, m_last.syncDelta, m_last.slowestMs, m_last.slowestLogicMs, m_last.slowestDrawMs,
				m_last.render.p50Ms, m_last.render.p99Ms, m_last.render.maxMs, m_last.render.count,
				m_last.wallSeconds > 0.0 ? 100.0 * m_last.busyMs / (m_last.wallSeconds * 1000.0) : 0.0);
	}

private:
	double m_windowStart = 0.0;
	unsigned int m_syncStart = 0;
	Window m_current = Window();
	Window m_last = Window();
};
