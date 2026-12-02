#include "renderspikelog.h"

#include <cstdio>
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
std::vector<std::string> g_events;
unsigned g_dropped = 0;
constexpr std::size_t kMaxEvents = 48;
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
	g_events.push_back(event);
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
		for (const std::string& event : g_events)
			std::fprintf(stderr, " %s", event.c_str());
		std::fprintf(stderr, "\n");
	}
	g_events.clear();
	g_dropped = 0;
}
}
