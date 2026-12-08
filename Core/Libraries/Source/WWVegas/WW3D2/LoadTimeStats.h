#pragma once

#include <array>
#include <atomic>
#include <chrono>

enum class LoadTimeKind
{
	TextureDecode,
	Model,
	Animation,
	Count
};

struct LoadTimes
{
	double textureMs = 0.0;
	double modelMs = 0.0;
	double animationMs = 0.0;
	double total() const { return textureMs + modelMs + animationMs; }
};

class LoadTimeScope
{
public:
	explicit LoadTimeScope(LoadTimeKind kind) : Kind(kind), Parent(Current), Start(Clock::now())
	{
		if (Parent)
			Parent->Pause(Start);
		Current = this;
	}

	~LoadTimeScope()
	{
		const Clock::time_point now = Clock::now();
		Add(Kind, now - Start);
		Current = Parent;
		if (Parent)
			Parent->Start = now;
	}

	LoadTimeScope(const LoadTimeScope &) = delete;
	LoadTimeScope &operator=(const LoadTimeScope &) = delete;

	static bool Inside(LoadTimeKind kind)
	{
		for (const LoadTimeScope *scope = Current; scope; scope = scope->Parent)
			if (scope->Kind == kind)
				return true;
		return false;
	}

	static LoadTimes Take()
	{
		LoadTimes times;
		times.textureMs = Totals[0].exchange(0, std::memory_order_relaxed) / 1000.0;
		times.modelMs = Totals[1].exchange(0, std::memory_order_relaxed) / 1000.0;
		times.animationMs = Totals[2].exchange(0, std::memory_order_relaxed) / 1000.0;
		return times;
	}

private:
	using Clock = std::chrono::steady_clock;

	void Pause(Clock::time_point now) { Add(Kind, now - Start); }

	static void Add(LoadTimeKind kind, Clock::duration elapsed)
	{
		Totals[static_cast<int>(kind)].fetch_add(
			std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count(), std::memory_order_relaxed);
	}

	LoadTimeKind Kind;
	LoadTimeScope *Parent;
	Clock::time_point Start;
	static inline thread_local LoadTimeScope *Current = nullptr;
	static inline std::array<std::atomic<long long>, static_cast<int>(LoadTimeKind::Count)> Totals{};
};
