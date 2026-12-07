#pragma once

#include "Common/RenderHandOverSlot.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <thread>

class W3DRenderThread
{
public:
	explicit W3DRenderThread(std::function<void()> drawFrame);
	~W3DRenderThread();

	W3DRenderThread(const W3DRenderThread&) = delete;
	W3DRenderThread& operator=(const W3DRenderThread&) = delete;

	void start();
	void submitFrame();
	void waitForDraw();
	void stop();
	bool isRunning() const { return m_running.load(std::memory_order_acquire); }

private:
	void run();

	std::function<void()> m_drawFrame;
	RenderHandOverSlot m_slot;
	std::thread m_thread;
	std::atomic<bool> m_running{false};
	std::atomic<unsigned> m_renderThreadId{0};
	std::thread::id m_mainThreadStdId;
	std::thread::id m_renderThreadStdId;
	uint64_t m_nextFrame = 1;
};
