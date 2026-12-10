#include "GameLogic/LogicPhase.h"

#include "Common/JobPool.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

namespace
{
const char *s_requestedWorkers = nullptr;
std::string s_requestedValue;
LogicPhase::ChunkRunner s_chunkRunner = nullptr;

constexpr long kDefaultWorkers = 4;
constexpr long kReservedThreads = 2;

const char *environment(const char *name)
{
	const char *value = std::getenv(name);
	return value != nullptr && *value != '\0' ? value : nullptr;
}

constexpr std::size_t kMaxTemporaries = 1024;

constinit thread_local const void *t_temporaries[kMaxTemporaries] = {};
constinit thread_local std::size_t t_temporaryCount = 0;
bool s_checkTemporaries = false;

class InPhase
{
public:
	explicit InPhase(LogicPhase::Heap heap)
		: m_previous(LogicPhase::t_inPhase), m_previousHeap(LogicPhase::t_heapForbidden)
	{
		LogicPhase::t_inPhase = true;
		LogicPhase::t_heapForbidden = heap == LogicPhase::Heap::Forbidden;
		t_temporaryCount = 0;
		LogicPhase::t_trackingHeap = heap == LogicPhase::Heap::Temporaries && (s_checkTemporaries || LogicPhase::verify());
	}
	~InPhase()
	{
		if (LogicPhase::t_trackingHeap && t_temporaryCount != 0)
			LogicPhase::phaseViolation("heap block outlives the phase");
		LogicPhase::t_trackingHeap = false;
		LogicPhase::t_inPhase = m_previous;
		LogicPhase::t_heapForbidden = m_previousHeap;
	}

private:
	bool m_previous;
	bool m_previousHeap;
};
}

constinit thread_local bool LogicPhase::t_inPhase = false;
constinit thread_local bool LogicPhase::t_heapForbidden = false;
constinit thread_local bool LogicPhase::t_trackingHeap = false;

void LogicPhase::checkTemporaries(bool enabled)
{
	s_checkTemporaries = enabled;
}

void LogicPhase::trackAllocation(const void *block)
{
	if (t_temporaryCount == kMaxTemporaries)
		phaseViolation("too many heap temporaries");
	t_temporaries[t_temporaryCount++] = block;
}

void LogicPhase::trackRelease(const void *block)
{
	for (std::size_t i = t_temporaryCount; i-- > 0;)
		if (t_temporaries[i] == block)
		{
			t_temporaries[i] = t_temporaries[--t_temporaryCount];
			return;
		}
	phaseViolation("heap block from before the phase freed");
}

unsigned LogicPhase::resolveWorkers(const char *requested, unsigned hardwareThreads)
{
	const long fallback = std::min(kDefaultWorkers, static_cast<long>(hardwareThreads) - kReservedThreads);
	const long wanted = requested != nullptr && *requested != '\0' ? std::strtol(requested, nullptr, 10) : fallback;
	return static_cast<unsigned>(std::clamp(wanted, 0L, static_cast<long>(kMaxWorkers)));
}

std::uint32_t LogicPhase::serialMask(const char *list)
{
	if (list == nullptr)
		return 0;
	static constexpr const char *Names[] = {"prefetch", "gather", "narrow", "crc"};
	std::uint32_t mask = 0;
	for (unsigned phase = 0; phase < 4; ++phase)
		if (std::strstr(list, Names[phase]) != nullptr)
			mask |= 1u << phase;
	return mask;
}

void LogicPhase::requestWorkers(const char *value)
{
	s_requestedValue = value;
	s_requestedWorkers = s_requestedValue.c_str();
}

unsigned LogicPhase::workers()
{
	const char *override = environment("GENERALSX_TEST_LOGIC_WORKERS");
	return resolveWorkers(override != nullptr ? override : s_requestedWorkers, std::thread::hardware_concurrency());
}

bool LogicPhase::serial(Phase phase)
{
	static const std::uint32_t mask = serialMask(environment("GENERALSX_TEST_LOGIC_SERIAL"));
	return (mask & (1u << static_cast<unsigned>(phase))) != 0;
}

bool LogicPhase::verify()
{
	static const bool enabled = environment("GENERALSX_TEST_LOGIC_VERIFY") != nullptr;
	return enabled;
}

void LogicPhase::setChunkRunner(ChunkRunner runner)
{
	s_chunkRunner = runner;
}

void LogicPhase::parallelFor(std::size_t count, std::size_t grain, const Job &job, Heap heap)
{
	TheLogicJobs().parallelFor(count, grain, [&job, heap](std::size_t begin, std::size_t end)
	{
		InPhase inPhase(heap);
		if (s_chunkRunner != nullptr)
			s_chunkRunner(job, begin, end);
		else
			job(begin, end);
	});
}

void LogicPhase::phaseViolation(const char *name)
{
	t_inPhase = false;
	t_heapForbidden = false;
	t_trackingHeap = false;
	std::fprintf(stderr, "LOGIC PHASE VIOLATION %s\n", name);
	std::fflush(stderr);
	std::abort();
}

JobPool &TheLogicJobs()
{
	static JobPool jobs(LogicPhase::workers());
	return jobs;
}
