#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

class ShroudQueue
{
public:
	enum class State : std::uint8_t { None, Queued, ParkedHorde, Parked };

	void track() { m_tracked = true; }
	void reset();
	bool tracked() const { return m_tracked; }
	std::size_t size() const { return m_queued.size() + m_parkedHorde.size(); }
	bool needsCompaction() const { return size() > m_compactionLimit; }

	void invalidated(std::uint32_t id, State &state);
	void recomputed(State &state);
	void park(std::uint32_t id, State &state, bool horde);
	void unpark(std::uint32_t id, State &state);

	template <typename Resolve>
	void take(bool hordeToo, Resolve &&resolve, std::vector<std::uint32_t> &out)
	{
		takeFrom(m_queued, State::Queued, resolve, out);
		if (hordeToo)
			takeFrom(m_parkedHorde, State::ParkedHorde, resolve, out);
	}

	template <typename Resolve>
	void compact(Resolve &&resolve)
	{
		keepLive(m_queued, State::Queued, resolve);
		keepLive(m_parkedHorde, State::ParkedHorde, resolve);
		m_compactionLimit = 2 * size() + SPARE;
	}

private:
	static constexpr std::size_t SPARE = 64;

	template <typename Resolve>
	static void takeFrom(std::vector<std::uint32_t> &list, State wanted, Resolve &resolve, std::vector<std::uint32_t> &out)
	{
		for (const std::uint32_t id : list)
		{
			State *state = resolve(id);
			if (state && *state == wanted)
			{
				*state = State::None;
				out.push_back(id);
			}
		}
		list.clear();
	}

	template <typename Resolve>
	static void keepLive(std::vector<std::uint32_t> &list, State wanted, Resolve &resolve)
	{
		sortUnique(list);
		std::size_t kept = 0;
		for (const std::uint32_t id : list)
		{
			const State *state = resolve(id);
			if (state && *state == wanted)
				list[kept++] = id;
		}
		list.resize(kept);
	}

	static void sortUnique(std::vector<std::uint32_t> &list);

	std::vector<std::uint32_t> m_queued;
	std::vector<std::uint32_t> m_parkedHorde;
	std::size_t m_compactionLimit = SPARE;
	bool m_tracked = false;
};
