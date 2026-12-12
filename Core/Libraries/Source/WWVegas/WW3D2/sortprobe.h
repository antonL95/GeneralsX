#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

class SortProbe
{
public:
	static bool enabled()
	{
		static const bool value = std::getenv("GENERALSX_SORT_PROBE") != nullptr;
		return value;
	}

	static void record(const std::string &key, std::uint64_t polygons)
	{
		Entry &entry = totals()[key];
		entry.polygons += polygons;
		entry.nodes++;
	}

	static void report(double seconds)
	{
		std::vector<std::pair<std::string, Entry>> rows(totals().begin(), totals().end());
		std::sort(rows.begin(), rows.end(), [](const auto &l, const auto &r) { return l.second.polygons > r.second.polygons; });
		std::uint64_t all = 0;
		for (const auto &row : rows)
			all += row.second.polygons;
		std::fprintf(stderr, "SORTPROBE window=%.1fs polygons=%llu\n", seconds, static_cast<unsigned long long>(all));
		for (size_t i = 0; i < rows.size() && i < 20; ++i)
			std::fprintf(stderr, "SORTPROBE %llu polygons %llu nodes %s\n",
				static_cast<unsigned long long>(rows[i].second.polygons),
				static_cast<unsigned long long>(rows[i].second.nodes), rows[i].first.c_str());
		std::fflush(stderr);
		totals().clear();
	}

	static void flush()
	{
		using Clock = std::chrono::steady_clock;
		static Clock::time_point last = Clock::now();
		const Clock::time_point now = Clock::now();
		const double seconds = std::chrono::duration<double>(now - last).count();
		if (seconds >= 10.0) {
			report(seconds);
			last = now;
		}
	}

private:
	struct Entry
	{
		std::uint64_t polygons = 0;
		std::uint64_t nodes = 0;
	};

	static std::unordered_map<std::string, Entry> &totals()
	{
		static std::unordered_map<std::string, Entry> map;
		return map;
	}
};
