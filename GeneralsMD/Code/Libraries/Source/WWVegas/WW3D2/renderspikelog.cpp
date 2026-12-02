#include "renderspikelog.h"

#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{
double readThresholdMs()
{
	const char* value = std::getenv("GENERALSX_SPIKE_LOG_MS");
	return value ? std::atof(value) : -1.0;
}

const double g_thresholdMs = readThresholdMs();
struct Event
{
	std::string text;
	std::chrono::steady_clock::time_point at;
};

std::vector<Event> g_events;
unsigned g_dropped = 0;
constexpr std::size_t kMaxEvents = 512;
}

namespace RenderSpikeLog
{
bool enabled()
{
	return g_thresholdMs >= 0.0;
}

void note(const char* kind, const char* name)
{
	if (!enabled())
		return;
	if (g_events.size() >= kMaxEvents)
	{
		++g_dropped;
		return;
	}
	std::string event(kind);
	event += ':';
	event += name ? name : "";
	g_events.push_back({event, std::chrono::steady_clock::now()});
}

void endFrame(unsigned logicFrame, double drawMs, double gapMs)
{
	if (!enabled())
		return;
	const bool spike = drawMs >= g_thresholdMs || (!g_events.empty() && gapMs >= g_thresholdMs);
	if (spike)
	{
		std::fprintf(stderr, "SPIKE frame=%u draw_ms=%.1f gap_ms=%.1f loads=%zu more=%u", logicFrame, drawMs, gapMs,
			g_events.size() + g_dropped, g_dropped);
		const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
		for (std::size_t i = 0; i < g_events.size(); ++i)
		{
			const std::chrono::steady_clock::time_point next = i + 1 < g_events.size() ? g_events[i + 1].at : end;
			const double ms = std::chrono::duration<double, std::milli>(next - g_events[i].at).count();
			std::fprintf(stderr, " %s|%.1f", g_events[i].text.c_str(), ms);
		}
		std::fprintf(stderr, "\n");
	}
	g_events.clear();
	g_dropped = 0;
}
}
