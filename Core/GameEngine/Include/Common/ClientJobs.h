#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

class ClientJobs
{
public:
	using Job = std::function<void(std::size_t begin, std::size_t end)>;

	explicit ClientJobs(unsigned workers);
	~ClientJobs();
	ClientJobs(const ClientJobs &) = delete;
	ClientJobs &operator=(const ClientJobs &) = delete;

	unsigned workers() const;
	void parallelFor(std::size_t count, std::size_t grain, const Job &job);

private:
	void workerLoop();
	std::size_t runChunks();

	std::vector<std::thread> m_threads;
	std::mutex m_submit;
	std::mutex m_lock;
	std::condition_variable m_wake;
	std::condition_variable m_finished;
	const Job *m_job = nullptr;
	std::size_t m_count = 0;
	std::size_t m_grain = 1;
	std::size_t m_chunks = 0;
	std::atomic<std::size_t> m_next{0};
	std::size_t m_done = 0;
	unsigned m_active = 0;
	unsigned long long m_generation = 0;
	bool m_stop = false;
};

ClientJobs &TheClientJobs();
