#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

template <typename T>
class DeferredListOps
{
public:
	enum class Kind : uint8_t
	{
		Add,
		AddFloor,
		Remove
	};

	bool hasPendingAdd(const T& item) const
	{
		for (size_t i = m_ops.size(); i > 0; --i)
		{
			const Entry& entry = m_ops[i - 1];
			if (entry.item == item)
				return entry.kind == Kind::Add || entry.kind == Kind::AddFloor;
		}
		return false;
	}

	void push(Kind kind, T item, bool forceToBack = false)
	{
		if (kind == Kind::Remove)
		{
			for (size_t i = m_ops.size(); i > 0; --i)
			{
				const Entry& entry = m_ops[i - 1];
				if (entry.item == item)
				{
					if (entry.kind == Kind::Add || entry.kind == Kind::AddFloor)
					{
						m_cancelled.push_back(entry.item);
						m_ops.erase(m_ops.begin() + static_cast<ptrdiff_t>(i - 1));
						return;
					}
					break;
				}
			}
		}
		m_ops.push_back(Entry{kind, item, forceToBack});
	}

	template <typename Apply, typename Cancel>
	void flush(Apply&& apply, Cancel&& cancel)
	{
		if (m_ops.empty() && m_cancelled.empty())
			return;
		std::vector<Entry> ops;
		std::vector<T> cancelled;
		ops.swap(m_ops);
		cancelled.swap(m_cancelled);
		for (const T& item : cancelled)
			cancel(item);
		for (const Entry& entry : ops)
			apply(entry.kind, entry.item, entry.forceToBack);
	}

	bool empty() const
	{
		return m_ops.empty() && m_cancelled.empty();
	}

	size_t size() const
	{
		return m_ops.size() + m_cancelled.size();
	}

private:
	struct Entry
	{
		Kind kind;
		T item;
		bool forceToBack;
	};

	std::vector<Entry> m_ops;
	std::vector<T> m_cancelled;
};
