#include "renderspikelog.h"

#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace
{
double readThresholdMs()
{
	const char* value = std::getenv("GENERALSX_SPIKE_LOG_MS");
	return value ? std::atof(value) : -1.0;
}

double g_thresholdMs = readThresholdMs();
std::mutex g_lock;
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
	std::lock_guard<std::mutex> guard(g_lock);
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

std::string takeFrameLine(unsigned logicFrame, double drawMs, double gapMs)
{
	std::string line;
	if (!enabled())
		return line;
	std::lock_guard<std::mutex> guard(g_lock);
	const bool spike = drawMs >= g_thresholdMs || (!g_events.empty() && gapMs >= g_thresholdMs);
	if (spike)
	{
		char head[160];
		std::snprintf(head, sizeof(head), "SPIKE frame=%u draw_ms=%.1f gap_ms=%.1f loads=%zu more=%u", logicFrame, drawMs,
			gapMs, g_events.size() + g_dropped, g_dropped);
		line = head;
		const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
		for (std::size_t i = 0; i < g_events.size(); ++i)
		{
			const std::chrono::steady_clock::time_point next = i + 1 < g_events.size() ? g_events[i + 1].at : end;
			const double ms = std::chrono::duration<double, std::milli>(next - g_events[i].at).count();
			char tail[32];
			std::snprintf(tail, sizeof(tail), "|%.1f", ms);
			line += ' ';
			line += g_events[i].text;
			line += tail;
		}
		line += '\n';
	}
	g_events.clear();
	g_dropped = 0;
	return line;
}

void endFrame(unsigned logicFrame, double drawMs, double gapMs)
{
	const std::string line = takeFrameLine(logicFrame, drawMs, gapMs);
	if (!line.empty())
		std::fputs(line.c_str(), stderr);
}

void setThresholdMs(double thresholdMs)
{
	std::lock_guard<std::mutex> guard(g_lock);
	g_thresholdMs = thresholdMs;
	g_events.clear();
	g_dropped = 0;
}
}
