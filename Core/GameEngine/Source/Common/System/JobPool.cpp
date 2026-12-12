#include "Common/JobPool.h"

#include <algorithm>
#include <cstdlib>

namespace
{
thread_local bool t_insideJob = false;
thread_local unsigned t_slot = 0;

class InsideJob
{
public:
	InsideJob() : m_previous(t_insideJob) { t_insideJob = true; }
	~InsideJob() { t_insideJob = m_previous; }

private:
	bool m_previous;
};
}

JobPool::JobPool(unsigned workers)
{
	m_threads.reserve(workers);
	for (unsigned i = 0; i < workers; ++i)
		m_threads.emplace_back([this, i] { workerLoop(i + 1); });
}

JobPool::~JobPool()
{
	{
		std::lock_guard<std::mutex> guard(m_lock);
		m_stop = true;
	}
	m_wake.notify_all();
	for (std::thread &thread : m_threads)
		thread.join();
}

unsigned JobPool::workers() const
{
	return static_cast<unsigned>(m_threads.size());
}

std::size_t JobPool::runChunks()
{
	InsideJob inside;
	std::size_t finished = 0;
	for (;;)
	{
		const std::size_t chunk = m_next.fetch_add(1, std::memory_order_relaxed);
		if (chunk >= m_chunks)
			break;
		const std::size_t begin = chunk * m_grain;
		(*m_job)(begin, std::min(begin + m_grain, m_count));
		++finished;
	}
	return finished;
}

unsigned JobPool::clientWorkers(const char *value, unsigned hardware)
{
	if (value == nullptr || *value == '\0')
		return hardware > 2 ? std::min(hardware - 2, 4u) : 0u;
	const long parsed = std::strtol(value, nullptr, 10);
	return parsed > 0 ? static_cast<unsigned>(std::min(parsed, 64L)) : 0u;
}

unsigned JobPool::slot()
{
	return t_slot;
}

void JobPool::workerLoop(unsigned slot)
{
	t_slot = slot;
	unsigned long long seen = 0;
	for (;;)
	{
		{
			std::unique_lock<std::mutex> guard(m_lock);
			m_wake.wait(guard, [&] { return m_stop || m_generation != seen; });
			if (m_stop)
				return;
			seen = m_generation;
			++m_active;
		}
		const std::size_t finished = runChunks();
		{
			std::lock_guard<std::mutex> guard(m_lock);
			m_done += finished;
			--m_active;
		}
		m_finished.notify_all();
	}
}

void JobPool::parallelFor(std::size_t count, std::size_t grain, const Job &job)
{
	if (count == 0)
		return;
	grain = std::max<std::size_t>(grain, 1);
	const std::size_t chunks = (count + grain - 1) / grain;
	if (m_threads.empty() || t_insideJob || chunks == 1)
	{
		InsideJob inside;
		for (std::size_t begin = 0; begin < count; begin += grain)
			job(begin, std::min(begin + grain, count));
		return;
	}

	std::lock_guard<std::mutex> submit(m_submit);
	{
		std::unique_lock<std::mutex> guard(m_lock);
		m_finished.wait(guard, [&] { return m_active == 0; });
		m_job = &job;
		m_count = count;
		m_grain = grain;
		m_chunks = chunks;
		m_next.store(0, std::memory_order_relaxed);
		m_done = 0;
		++m_generation;
	}
	m_wake.notify_all();
	const std::size_t finished = runChunks();
	std::unique_lock<std::mutex> guard(m_lock);
	m_done += finished;
	m_finished.wait(guard, [&] { return m_done == m_chunks && m_active == 0; });
	m_job = nullptr;
}

JobPool &TheClientJobs()
{
	static JobPool jobs(JobPool::clientWorkers(std::getenv("GENERALSX_TEST_CLIENT_WORKERS"), std::thread::hardware_concurrency()));
	return jobs;
}
