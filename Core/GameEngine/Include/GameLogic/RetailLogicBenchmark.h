#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "GameLogic/RetailLogicBenchmarkStats.h"
#include "Lib/BaseType.h"
#include "Lib/Profile.h"

namespace RetailLogicBenchmark
{
enum class Subsystem : std::uint8_t
{
	Pathfinding = 0,
	AI = 1,
	Partition = 2,
	Weapons = 3,
	Count = 4
};

extern bool g_enabled;
extern bool g_active;
extern CounterArray g_counts;

inline bool enabled()
{
	return g_enabled;
}

inline bool active()
{
	return g_active;
}

inline void count(Counter counter, std::uint32_t n = 1)
{
	if (g_active)
		g_counts[static_cast<std::size_t>(counter)] += n;
}

using ReportWriter = void (*)(std::FILE*);

void start(UnsignedInt frame);
void report(UnsignedInt frame, UnsignedInt finalCrc);
void setAssetReportWriter(ReportWriter writer);

void beginLogicFrame();
void endLogicFrame();
void recordCounts(UnsignedInt objectCount, UnsignedInt particleCount);

std::size_t pushScope(Subsystem subsystem, std::chrono::steady_clock::time_point start);
void popScope(std::size_t slot, std::chrono::steady_clock::time_point end);
void recordParticleNs(std::uint64_t ns);

void beginMainFrame();
void endMainFrame();
std::uint64_t threadCpuNs();
void recordClientCpuNs(std::uint64_t ns);
void recordGroupAudioCpuNs(std::uint64_t ns);
void recordMainWaitNs(std::uint64_t ns);

class MainFrameScope
{
public:
	MainFrameScope()
		: m_active(active())
	{
		if (m_active)
			beginMainFrame();
	}

	~MainFrameScope()
	{
		if (m_active)
			endMainFrame();
	}

private:
	bool m_active;
};

template <void (*Record)(std::uint64_t)>
class ThreadCpuScope
{
public:
	ThreadCpuScope()
		: m_active(active())
	{
		if (m_active)
			m_start = threadCpuNs();
	}

	~ThreadCpuScope()
	{
		if (m_active)
		{
			const std::uint64_t end = threadCpuNs();
			Record(end > m_start ? end - m_start : 0);
		}
	}

private:
	bool m_active;
	std::uint64_t m_start = 0;
};

using ClientCpuScope = ThreadCpuScope<recordClientCpuNs>;
using GroupAudioCpuScope = ThreadCpuScope<recordGroupAudioCpuNs>;

class FrameScope
{
public:
	FrameScope()
		: m_active(active())
	{
		if (m_active)
			beginLogicFrame();
	}

	~FrameScope()
	{
		if (m_active)
			endLogicFrame();
	}

private:
	bool m_active;
};

#if defined(RTS_PROFILE_TRACY)
inline const tracy::SourceLocationData* zoneLocation(Subsystem subsystem)
{
	static constexpr tracy::SourceLocationData locations[] = {
		{ "Pathfinding", "Pathfinding", __FILE__, __LINE__, 0xFF9800 },
		{ "AI", "AI", __FILE__, __LINE__, 0x2196F3 },
		{ "Partition", "Partition", __FILE__, __LINE__, 0x9C27B0 },
		{ "Weapons", "Weapons", __FILE__, __LINE__, 0xF44336 },
	};
	return &locations[static_cast<std::size_t>(subsystem)];
}
#endif

class Scope
{
public:
	explicit Scope(Subsystem subsystem)
		: m_slot(static_cast<std::size_t>(-1))
#if defined(RTS_PROFILE_TRACY)
		, m_zone(zoneLocation(subsystem))
#endif
	{
		if (active())
			m_slot = pushScope(subsystem, std::chrono::steady_clock::now());
	}

	~Scope()
	{
		if (m_slot != static_cast<std::size_t>(-1))
			popScope(m_slot, std::chrono::steady_clock::now());
	}

private:
	std::size_t m_slot;
#if defined(RTS_PROFILE_TRACY)
	tracy::ScopedZone m_zone;
#endif
};

class ParticleScope
{
public:
	ParticleScope()
		: m_active(active())
	{
		if (m_active)
			m_start = std::chrono::steady_clock::now();
	}

	~ParticleScope()
	{
		if (m_active)
		{
			const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
				std::chrono::steady_clock::now() - m_start).count();
			if (elapsed > 0)
				recordParticleNs(static_cast<std::uint64_t>(elapsed));
		}
	}

private:
	bool m_active;
	std::chrono::steady_clock::time_point m_start;
};
}
