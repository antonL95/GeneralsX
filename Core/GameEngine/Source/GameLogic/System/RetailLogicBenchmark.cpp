#include "PreRTS.h"
#include "GameLogic/RetailLogicBenchmark.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

#include <cstring>
#include <ctime>

#ifndef _WIN32
#include <sys/resource.h>
#endif

#if defined(__APPLE__)
#include <mach/mach.h>
#endif

#include "Common/GameMemory.h"

namespace RetailLogicBenchmark
{
namespace
{
struct FrameSample
{
	std::uint64_t totalNs = 0;
	std::array<std::uint64_t, static_cast<std::size_t>(Subsystem::Count)> subsystemNs = {};
	std::uint64_t particlesNs = 0;
	UnsignedInt frame = 0;
	std::uint64_t rssKb = 0;
	std::uint64_t cpuNs = 0;
	CounterArray counts = {};
};

struct MainFrameSample
{
	std::uint64_t cpuNs = 0;
	std::uint64_t clientCpuNs = 0;
	std::uint64_t groupAudioCpuNs = 0;
	std::uint64_t waitNs = 0;
	std::uint64_t logicCpuNs = 0;
	std::size_t logicStepsBefore = 0;
	std::size_t logicSteps = 0;
};

struct ScopeEntry
{
	Subsystem subsystem = Subsystem::Pathfinding;
	std::chrono::steady_clock::time_point start;
	std::uint64_t childNs = 0;
};

constexpr std::size_t kMaxScopeDepth = 16;

struct State
{
	bool inFrame = false;
	std::chrono::steady_clock::time_point runStart;
	std::chrono::steady_clock::time_point frameStart;
	std::uint64_t frameCpuStartNs = 0;
	double cpuStartMs = 0.0;
	bool inMainFrame = false;
	std::uint64_t mainCpuStartNs = 0;
	MainFrameSample currentMain;
	std::vector<MainFrameSample> mainSamples;
	FrameSample current;
	std::uint64_t pendingParticlesNs = 0;
	std::array<ScopeEntry, kMaxScopeDepth> stack = {};
	std::size_t stackDepth = 0;
	std::vector<FrameSample> samples;
	UnsignedInt peakObjects = 0;
	UnsignedInt peakParticles = 0;
	UnsignedInt startFrame = 0;
	std::uint64_t startRssKb = 0;
	ReportWriter assetWriter = nullptr;
};

State& state()
{
	static State instance;
	return instance;
}

double processCpuMs()
{
#ifndef _WIN32
	struct rusage usage = {};
	if (getrusage(RUSAGE_SELF, &usage) == 0)
	{
		const double userMs = static_cast<double>(usage.ru_utime.tv_sec) * 1000.0 +
			static_cast<double>(usage.ru_utime.tv_usec) / 1000.0;
		const double sysMs = static_cast<double>(usage.ru_stime.tv_sec) * 1000.0 +
			static_cast<double>(usage.ru_stime.tv_usec) / 1000.0;
		return userMs + sysMs;
	}
#endif
	return 0.0;
}

struct MemorySample
{
	std::uint64_t rssKb = 0;
	std::uint64_t peakKb = 0;
};

MemorySample readMemory()
{
	MemorySample sample;
#if defined(__linux__)
	std::FILE* fp = std::fopen("/proc/self/status", "r");
	if (fp == nullptr)
		return sample;
	char line[256];
	while (std::fgets(line, sizeof(line), fp) != nullptr)
	{
		unsigned long long value = 0;
		if (std::strncmp(line, "VmRSS:", 6) == 0 && std::sscanf(line + 6, "%llu", &value) == 1)
			sample.rssKb = value;
		else if (std::strncmp(line, "VmHWM:", 6) == 0 && std::sscanf(line + 6, "%llu", &value) == 1)
			sample.peakKb = value;
	}
	std::fclose(fp);
#elif defined(__APPLE__)
	task_vm_info_data_t info = {};
	mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
	if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS)
	{
		sample.rssKb = info.phys_footprint / 1024;
		sample.peakKb = info.ledger_phys_footprint_peak / 1024;
	}
#endif
	return sample;
}

bool readEnvFlag()
{
	const char* value = std::getenv("GENERALSX_LOGIC_BENCHMARK");
	return value != nullptr && value[0] != '\0' && value[0] != '0';
}
}

bool g_enabled = readEnvFlag();
bool g_active = false;
CounterArray g_counts = {};

std::uint64_t threadCpuNs()
{
#ifndef _WIN32
	struct timespec ts = {};
	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0)
		return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ull + static_cast<std::uint64_t>(ts.tv_nsec);
#endif
	return 0;
}

void start(UnsignedInt frame)
{
	if (!g_enabled)
		return;
	State& s = state();
	s.inFrame = false;
	s.stackDepth = 0;
	s.pendingParticlesNs = 0;
	s.current = FrameSample{};
	s.samples.clear();
	s.samples.reserve(4096);
	s.inMainFrame = false;
	s.currentMain = MainFrameSample{};
	s.mainSamples.clear();
	s.mainSamples.reserve(8192);
	g_counts.fill(0);
	s.peakObjects = 0;
	s.peakParticles = 0;
	s.startFrame = frame;
	s.startRssKb = readMemory().rssKb;
	s.runStart = std::chrono::steady_clock::now();
	s.cpuStartMs = processCpuMs();
	g_active = true;
	std::fprintf(stderr, "BENCH_START frame=%u\n", frame);
	std::fprintf(stderr, "MEMPOOL_PHASE start\n");
	if (TheMemoryPoolFactory != nullptr)
		TheMemoryPoolFactory->writePoolStats(stderr);
	std::fflush(stderr);
}

void beginLogicFrame()
{
	State& s = state();
	s.inFrame = true;
	s.stackDepth = 0;
	s.current = FrameSample{};
	s.current.particlesNs = s.pendingParticlesNs;
	s.pendingParticlesNs = 0;
	g_counts.fill(0);
	s.frameStart = std::chrono::steady_clock::now();
	s.frameCpuStartNs = threadCpuNs();
}

void endLogicFrame()
{
	State& s = state();
	if (!s.inFrame)
		return;
	const std::uint64_t cpuEnd = threadCpuNs();
	s.current.cpuNs = cpuEnd > s.frameCpuStartNs ? cpuEnd - s.frameCpuStartNs : 0;
	s.current.counts = g_counts;
	const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
		std::chrono::steady_clock::now() - s.frameStart).count();
	s.current.totalNs = elapsed > 0 ? static_cast<std::uint64_t>(elapsed) : 0;
	s.current.frame = s.startFrame + static_cast<UnsignedInt>(s.samples.size());
	s.current.rssKb = readMemory().rssKb;
	s.samples.push_back(s.current);
	s.inFrame = false;
	s.stackDepth = 0;
}

void recordCounts(UnsignedInt objectCount, UnsignedInt particleCount)
{
	State& s = state();
	if (objectCount > s.peakObjects)
		s.peakObjects = objectCount;
	if (particleCount > s.peakParticles)
		s.peakParticles = particleCount;
}

std::size_t pushScope(Subsystem subsystem, std::chrono::steady_clock::time_point start)
{
	State& s = state();
	if (!s.inFrame || s.stackDepth >= kMaxScopeDepth)
		return static_cast<std::size_t>(-1);
	const std::size_t slot = s.stackDepth++;
	s.stack[slot].subsystem = subsystem;
	s.stack[slot].start = start;
	s.stack[slot].childNs = 0;
	return slot;
}

void popScope(std::size_t slot, std::chrono::steady_clock::time_point end)
{
	State& s = state();
	if (!s.inFrame || slot >= s.stackDepth)
		return;
	const ScopeEntry& entry = s.stack[slot];
	const auto raw = std::chrono::duration_cast<std::chrono::nanoseconds>(end - entry.start).count();
	const std::uint64_t elapsed = raw > 0 ? static_cast<std::uint64_t>(raw) : 0;
	const std::uint64_t exclusive = elapsed > entry.childNs ? elapsed - entry.childNs : 0;
	s.current.subsystemNs[static_cast<std::size_t>(entry.subsystem)] += exclusive;
	s.stackDepth = slot;
	if (slot > 0)
		s.stack[slot - 1].childNs += elapsed;
}

void recordParticleNs(std::uint64_t ns)
{
	State& s = state();
	if (s.inFrame)
		s.current.particlesNs += ns;
	else
		s.pendingParticlesNs += ns;
}

void beginMainFrame()
{
	State& s = state();
	s.inMainFrame = true;
	s.currentMain = MainFrameSample{};
	s.currentMain.logicStepsBefore = s.samples.size();
	s.mainCpuStartNs = threadCpuNs();
}

void endMainFrame()
{
	State& s = state();
	if (!s.inMainFrame)
		return;
	s.inMainFrame = false;
	if (!g_active)
		return;
	const std::uint64_t cpuEnd = threadCpuNs();
	s.currentMain.cpuNs = cpuEnd > s.mainCpuStartNs ? cpuEnd - s.mainCpuStartNs : 0;
	for (std::size_t i = s.currentMain.logicStepsBefore; i < s.samples.size(); ++i)
	{
		s.currentMain.logicCpuNs += s.samples[i].cpuNs;
		++s.currentMain.logicSteps;
	}
	s.mainSamples.push_back(s.currentMain);
}

void recordClientCpuNs(std::uint64_t ns)
{
	State& s = state();
	if (s.inMainFrame)
		s.currentMain.clientCpuNs += ns;
}

void recordGroupAudioCpuNs(std::uint64_t ns)
{
	State& s = state();
	if (s.inMainFrame)
		s.currentMain.groupAudioCpuNs += ns;
}

void recordMainWaitNs(std::uint64_t ns)
{
	State& s = state();
	if (s.inMainFrame)
		s.currentMain.waitNs += ns;
}

void setAssetReportWriter(ReportWriter writer)
{
	state().assetWriter = writer;
}

void report(UnsignedInt frame, UnsignedInt finalCrc)
{
	if (!g_enabled)
		return;
	State& s = state();
	g_active = false;
	const double wallMs = std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - s.runStart).count();
	const double cpuMs = processCpuMs() - s.cpuStartMs;
	const std::size_t count = s.samples.size();
	double logicMeanUs = 0.0;
	double logicP99Us = 0.0;
	double logicMaxUs = 0.0;
	double pathMeanUs = 0.0;
	double aiMeanUs = 0.0;
	double partMeanUs = 0.0;
	double weapMeanUs = 0.0;
	double particleMeanUs = 0.0;
	double otherMeanUs = 0.0;

	if (count > 0)
	{
		std::vector<std::uint64_t> totals;
		totals.reserve(count);
		double sumTotal = 0.0;
		double sumPath = 0.0;
		double sumAi = 0.0;
		double sumPart = 0.0;
		double sumWeap = 0.0;
		double sumParticles = 0.0;
		double sumOther = 0.0;
		for (const FrameSample& sample : s.samples)
		{
			totals.push_back(sample.totalNs);
			const std::uint64_t p = sample.subsystemNs[static_cast<std::size_t>(Subsystem::Pathfinding)];
			const std::uint64_t a = sample.subsystemNs[static_cast<std::size_t>(Subsystem::AI)];
			const std::uint64_t c = sample.subsystemNs[static_cast<std::size_t>(Subsystem::Partition)];
			const std::uint64_t w = sample.subsystemNs[static_cast<std::size_t>(Subsystem::Weapons)];
			const std::uint64_t accounted = p + a + c + w;
			const std::uint64_t other = sample.totalNs > accounted ? sample.totalNs - accounted : 0;
			sumTotal += static_cast<double>(sample.totalNs);
			sumPath += static_cast<double>(p);
			sumAi += static_cast<double>(a);
			sumPart += static_cast<double>(c);
			sumWeap += static_cast<double>(w);
			sumParticles += static_cast<double>(sample.particlesNs);
			sumOther += static_cast<double>(other);
		}
		std::sort(totals.begin(), totals.end());
		const std::size_t p99Index = std::min(count - 1, (count * 99) / 100);
		const double denom = static_cast<double>(count) * 1000.0;
		logicMeanUs = sumTotal / denom;
		logicP99Us = static_cast<double>(totals[p99Index]) / 1000.0;
		logicMaxUs = static_cast<double>(totals.back()) / 1000.0;
		pathMeanUs = sumPath / denom;
		aiMeanUs = sumAi / denom;
		partMeanUs = sumPart / denom;
		weapMeanUs = sumWeap / denom;
		particleMeanUs = sumParticles / denom;
		otherMeanUs = sumOther / denom;
	}

	std::vector<std::uint64_t> logicCpu;
	logicCpu.reserve(count);
	for (const FrameSample& sample : s.samples)
		logicCpu.push_back(sample.cpuNs);
	const StatsSummary logicCpuStats = summarize(std::move(logicCpu));
	std::vector<std::uint64_t> mainCpu;
	std::vector<std::uint64_t> clientCpu;
	std::vector<std::uint64_t> groupAudioCpu;
	std::vector<std::uint64_t> mainWait;
	mainCpu.reserve(s.mainSamples.size());
	clientCpu.reserve(s.mainSamples.size());
	groupAudioCpu.reserve(s.mainSamples.size());
	mainWait.reserve(s.mainSamples.size());
	for (const MainFrameSample& sample : s.mainSamples)
	{
		mainCpu.push_back(sample.cpuNs);
		clientCpu.push_back(sample.clientCpuNs);
		groupAudioCpu.push_back(sample.groupAudioCpuNs);
		mainWait.push_back(sample.waitNs);
	}
	const StatsSummary mainCpuStats = summarize(std::move(mainCpu));
	const StatsSummary clientCpuStats = summarize(std::move(clientCpu));
	const StatsSummary groupAudioCpuStats = summarize(std::move(groupAudioCpu));
	const StatsSummary mainWaitStats = summarize(std::move(mainWait));

	std::fprintf(
		stderr,
		"BENCH_RESULT frame=%u frames=%zu logic_mean_us=%.1f logic_p99_us=%.1f logic_max_us=%.1f "
		"pathfinding_mean_us=%.1f ai_mean_us=%.1f partition_mean_us=%.1f weapons_mean_us=%.1f "
		"particles_mean_us=%.1f other_mean_us=%.1f peak_objects=%u peak_particles=%u "
		"cpu_ms=%.1f wall_ms=%.1f logic_cpu_median_us=%.1f logic_cpu_p99_us=%.1f logic_cpu_mean_us=%.1f "
		"client_cpu_median_us=%.1f main_frame_cpu_median_us=%.1f main_wait_median_ms=%.3f main_frames=%zu "
		"client_cpu_mean_us=%.1f group_audio_cpu_median_us=%.1f group_audio_cpu_mean_us=%.1f group_audio_cpu_max_us=%.1f "
		"final_crc=%08X\n",
		frame,
		count,
		logicMeanUs,
		logicP99Us,
		logicMaxUs,
		pathMeanUs,
		aiMeanUs,
		partMeanUs,
		weapMeanUs,
		particleMeanUs,
		otherMeanUs,
		s.peakObjects,
		s.peakParticles,
		cpuMs,
		wallMs,
		logicCpuStats.median / 1000.0,
		logicCpuStats.p99 / 1000.0,
		logicCpuStats.mean / 1000.0,
		clientCpuStats.median / 1000.0,
		mainCpuStats.median / 1000.0,
		mainWaitStats.median / 1000000.0,
		s.mainSamples.size(),
		clientCpuStats.mean / 1000.0,
		groupAudioCpuStats.median / 1000.0,
		groupAudioCpuStats.mean / 1000.0,
		groupAudioCpuStats.max / 1000.0,
		finalCrc);

	std::fprintf(stderr, "BENCH_COUNTS frame=%u", frame);
	for (std::size_t c = 0; c < kCounterCount; ++c)
	{
		std::uint64_t sum = 0;
		std::uint64_t peak = 0;
		for (const FrameSample& sample : s.samples)
		{
			sum += sample.counts[c];
			peak = std::max(peak, sample.counts[c]);
		}
		const char* name = counterName(static_cast<Counter>(c));
		std::fprintf(stderr, " %s_mean=%.1f %s_max=%llu", name,
			count > 0 ? static_cast<double>(sum) / static_cast<double>(count) : 0.0,
			name, static_cast<unsigned long long>(peak));
	}
	std::fprintf(stderr, "\n");

	std::uint64_t rssMaxKb = 0;
	std::uint64_t steadySum = 0;
	std::size_t steadyCount = 0;
	const std::size_t steadyFrom = count > 100 ? count - 100 : 0;
	for (std::size_t i = 0; i < count; ++i)
	{
		const FrameSample& sample = s.samples[i];
		rssMaxKb = std::max(rssMaxKb, sample.rssKb);
		if (i >= steadyFrom)
		{
			steadySum += sample.rssKb;
			++steadyCount;
		}
	}
	const MemorySample endMemory = readMemory();
	std::fprintf(
		stderr,
		"BENCH_MEMORY start_rss_kb=%llu steady_rss_kb=%llu max_step_rss_kb=%llu end_rss_kb=%llu peak_rss_kb=%llu\n",
		static_cast<unsigned long long>(s.startRssKb),
		static_cast<unsigned long long>(steadyCount > 0 ? steadySum / steadyCount : 0),
		static_cast<unsigned long long>(rssMaxKb),
		static_cast<unsigned long long>(endMemory.rssKb),
		static_cast<unsigned long long>(endMemory.peakKb));

	for (const FrameSample& sample : s.samples)
	{
		std::fprintf(
			stderr,
			"BENCH_STEP frame=%u logic_us=%.1f pathfinding_us=%.1f ai_us=%.1f partition_us=%.1f weapons_us=%.1f rss_kb=%llu cpu_us=%.1f",
			sample.frame,
			static_cast<double>(sample.totalNs) / 1000.0,
			static_cast<double>(sample.subsystemNs[static_cast<std::size_t>(Subsystem::Pathfinding)]) / 1000.0,
			static_cast<double>(sample.subsystemNs[static_cast<std::size_t>(Subsystem::AI)]) / 1000.0,
			static_cast<double>(sample.subsystemNs[static_cast<std::size_t>(Subsystem::Partition)]) / 1000.0,
			static_cast<double>(sample.subsystemNs[static_cast<std::size_t>(Subsystem::Weapons)]) / 1000.0,
			static_cast<unsigned long long>(sample.rssKb),
			static_cast<double>(sample.cpuNs) / 1000.0);
		for (std::size_t c = 0; c < kCounterCount; ++c)
			std::fprintf(stderr, " %s=%llu", counterName(static_cast<Counter>(c)),
				static_cast<unsigned long long>(sample.counts[c]));
		std::fprintf(stderr, "\n");
	}

	for (const MainFrameSample& sample : s.mainSamples)
	{
		std::fprintf(
			stderr,
			"BENCH_MAIN step=%zu cpu_us=%.1f logic_cpu_us=%.1f client_cpu_us=%.1f wait_us=%.1f logic_steps=%zu group_audio_cpu_us=%.1f\n",
			sample.logicStepsBefore,
			static_cast<double>(sample.cpuNs) / 1000.0,
			static_cast<double>(sample.logicCpuNs) / 1000.0,
			static_cast<double>(sample.clientCpuNs) / 1000.0,
			static_cast<double>(sample.waitNs) / 1000.0,
			sample.logicSteps,
			static_cast<double>(sample.groupAudioCpuNs) / 1000.0);
	}

	std::fprintf(stderr, "MEMPOOL_PHASE end\n");
	if (TheMemoryPoolFactory != nullptr)
		TheMemoryPoolFactory->writePoolStats(stderr);
	if (s.assetWriter != nullptr)
		s.assetWriter(stderr);
	std::fflush(stderr);
}
}
