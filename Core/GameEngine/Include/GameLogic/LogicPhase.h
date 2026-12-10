#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

namespace LogicPhase
{
enum class Phase { Prefetch, Gather, Narrow, Crc };

enum class Heap { Forbidden, Temporaries };

inline constexpr unsigned kMaxWorkers = 8;
inline constexpr unsigned kMaxSlots = kMaxWorkers + 1;

using Job = std::function<void(std::size_t begin, std::size_t end)>;
using ChunkRunner = void (*)(const Job &job, std::size_t begin, std::size_t end);

unsigned resolveWorkers(const char *requested, unsigned hardwareThreads);
std::uint32_t serialMask(const char *list);

void requestWorkers(const char *value);
unsigned workers();
bool serial(Phase phase);
bool verify();

void setChunkRunner(ChunkRunner runner);
void parallelFor(std::size_t count, std::size_t grain, const Job &job, Heap heap = Heap::Forbidden);

extern constinit thread_local bool t_inPhase;
extern constinit thread_local bool t_heapForbidden;
extern constinit thread_local bool t_trackingHeap;

void checkTemporaries(bool enabled);
void trackAllocation(const void *block);
void trackRelease(const void *block);

[[noreturn]] void phaseViolation(const char *name);

inline bool inPhase()
{
	return t_inPhase;
}

inline void requireSerial(const char *name)
{
	if (t_inPhase)
		phaseViolation(name);
}

inline void requireHeap(const char *name)
{
	if (t_heapForbidden)
		phaseViolation(name);
}

inline void heapAllocated(const void *block)
{
	if (t_trackingHeap)
		trackAllocation(block);
}

inline void heapReleased(const void *block)
{
	if (t_trackingHeap)
		trackRelease(block);
}
}
