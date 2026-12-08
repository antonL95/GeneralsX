#pragma once

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <source_location>
#include <thread>

namespace SortingBufferStats
{
	struct Frame
	{
		unsigned indexPeak = 0;
		unsigned vertexPeak = 0;
		unsigned foreignThread = 0;
	};

	inline std::atomic<unsigned> IndexPeak{0};
	inline std::atomic<unsigned> VertexPeak{0};
	inline std::atomic<unsigned> ForeignThread{0};
	inline std::atomic<std::thread::id> ResetThread{};

	inline void noteReset()
	{
		ResetThread.store(std::this_thread::get_id(), std::memory_order_relaxed);
	}

	inline void noteRequest(std::atomic<unsigned> &peak, unsigned end)
	{
		unsigned current = peak.load(std::memory_order_relaxed);
		while (end > current && !peak.compare_exchange_weak(current, end, std::memory_order_relaxed))
		{
		}
		const std::thread::id reset = ResetThread.load(std::memory_order_relaxed);
		if (reset != std::thread::id() && reset != std::this_thread::get_id())
			ForeignThread.fetch_add(1, std::memory_order_relaxed);
	}

	inline Frame take()
	{
		Frame frame;
		frame.indexPeak = IndexPeak.exchange(0, std::memory_order_relaxed);
		frame.vertexPeak = VertexPeak.exchange(0, std::memory_order_relaxed);
		frame.foreignThread = ForeignThread.exchange(0, std::memory_order_relaxed);
		return frame;
	}

	[[noreturn]] inline void abortOverflow(unsigned offset, unsigned count, std::source_location where)
	{
		std::fprintf(stderr, "BUFFER_COUNT_OVERFLOW offset=%u count=%u at %s:%u\n",
			offset, count, where.file_name(), static_cast<unsigned>(where.line()));
		std::fflush(stderr);
		std::abort();
	}
}
