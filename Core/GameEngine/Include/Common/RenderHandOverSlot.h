#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>

class RenderHandOverSlot
{
public:
	void submit(uint64_t frame)
	{
		std::unique_lock<std::mutex> lock(m_mutex);
		m_doneCv.wait(lock, [this] { return m_finishedFrame == m_submittedFrame || m_stopped; });
		if (m_stopped)
			return;
		m_submittedFrame = frame;
		m_workCv.notify_one();
	}

	bool waitForWork(uint64_t& frame)
	{
		std::unique_lock<std::mutex> lock(m_mutex);
		m_workCv.wait(lock, [this] { return m_submittedFrame != m_finishedFrame || m_stopped; });
		if (m_submittedFrame == m_finishedFrame)
			return false;
		frame = m_submittedFrame;
		return true;
	}

	void finish(uint64_t frame)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_finishedFrame = frame;
		m_doneCv.notify_all();
	}

	void waitIdle()
	{
		std::unique_lock<std::mutex> lock(m_mutex);
		m_doneCv.wait(lock, [this] { return m_finishedFrame == m_submittedFrame; });
	}

	void stop()
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_stopped = true;
		m_workCv.notify_all();
		m_doneCv.notify_all();
	}

	uint64_t submittedFrame() const
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		return m_submittedFrame;
	}

	uint64_t finishedFrame() const
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		return m_finishedFrame;
	}

private:
	mutable std::mutex m_mutex;
	std::condition_variable m_workCv;
	std::condition_variable m_doneCv;
	uint64_t m_submittedFrame = 0;
	uint64_t m_finishedFrame = 0;
	bool m_stopped = false;
};
