#include "W3DDevice/GameClient/W3DRenderThread.h"

#include "WW3D2/dx8wrapper.h"
#include "Common/PacingProbe.h"
#include "Common/ThreadAllocationCount.h"
#include "WW3D2/renderstats.h"
#include "WWLib/refcount.h"
#include "WWLib/rtaccessrecorder.h"
#include "WWLib/thread.h"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>

W3DRenderThread::W3DRenderThread(std::function<void()> drawFrame)
	: m_drawFrame(std::move(drawFrame))
{
}

W3DRenderThread::~W3DRenderThread()
{
	stop();
}

void W3DRenderThread::start()
{
	if (m_running.load(std::memory_order_acquire))
		return;
	m_mainThreadStdId = std::this_thread::get_id();
	std::mutex startMutex;
	std::condition_variable startCv;
	bool started = false;
	m_thread = std::thread([this, &startMutex, &startCv, &started]
	{
		const unsigned tid = ThreadClass::_Get_Current_Thread_ID();
		m_renderThreadId.store(tid, std::memory_order_release);
		m_renderThreadStdId = std::this_thread::get_id();
		DX8Wrapper::Set_Separate_Render_Thread(true);
		std::fprintf(stderr, "RENDER_THREAD separate_guard=%d\n", DX8Wrapper::Is_Separate_Render_Thread() ? 1 : 0);
		RefCountClass::Set_Deferred_Delete_Thread(m_renderThreadStdId);
		{
			std::lock_guard<std::mutex> lock(startMutex);
			started = true;
			startCv.notify_one();
		}
		run();
		RefCountClass::Clear_Deferred_Delete_Thread();
		DX8Wrapper::Set_Separate_Render_Thread(false);
	});
	{
		std::unique_lock<std::mutex> lock(startMutex);
		startCv.wait(lock, [&started] { return started; });
	}
	m_running.store(true, std::memory_order_release);
}

void W3DRenderThread::submitFrame()
{
	if (!m_running.load(std::memory_order_acquire))
		return;
	m_slot.waitIdle();
	DX8Wrapper::Set_Render_Thread_ID(m_renderThreadId.load(std::memory_order_acquire));
	DX8Wrapper::Set_Observer_Thread(m_renderThreadStdId);
	m_slot.submit(m_nextFrame++);
}

void W3DRenderThread::waitForDraw()
{
	if (!m_running.load(std::memory_order_acquire))
		return;
	m_slot.waitIdle();
	DX8Wrapper::Set_Render_Thread_ID(DX8Wrapper::_Get_Main_Thread_ID());
	DX8Wrapper::Set_Observer_Thread(m_mainThreadStdId);
}

void W3DRenderThread::stop()
{
	if (!m_running.exchange(false, std::memory_order_acq_rel))
		return;
	m_slot.waitIdle();
	m_slot.stop();
	if (m_thread.joinable())
		m_thread.join();
	DX8Wrapper::Set_Render_Thread_ID(DX8Wrapper::_Get_Main_Thread_ID());
	DX8Wrapper::Set_Observer_Thread(m_mainThreadStdId);
}

void W3DRenderThread::run()
{
	const unsigned tid = m_renderThreadId.load(std::memory_order_acquire);
	uint64_t frame = 0;
	while (m_slot.waitForWork(frame))
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::Draw);
		DX8Wrapper::Set_Render_Thread_ID(tid);
		DX8Wrapper::Set_Observer_Thread_Current();
		if (m_drawFrame)
		{
			RenderSamples &samples = PacingProbe::renderSamples();
			if (samples.enabled())
			{
				const unsigned long long allocationsBefore = ThreadAllocationCount::value();
				const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
				m_drawFrame();
				samples.add(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
				RenderStats::instance().endFrame(ThreadAllocationCount::value() - allocationsBefore);
			}
			else
				m_drawFrame();
		}
		m_slot.finish(frame);
	}
}
