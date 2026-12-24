#pragma once

namespace HeldAttackRules
{
template<class Command>
constexpr bool ignoreReaction(bool held, Command cmd)
{
	return held && (cmd == Command::AICMD_GUARD_RETALIATE || cmd == Command::AICMD_MOVE_AWAY_FROM_UNIT);
}

constexpr bool mayRelease(bool holdsForReload, bool acceptsOrders)
{
	return !holdsForReload && acceptsOrders;
}

template<class Owner>
constexpr bool survivesOwnerChange(const Owner& before, const Owner& after)
{
	return before == after;
}

constexpr bool idleForOthers(bool idle, bool held)
{
	return idle && !held;
}

template<class Unit>
bool availableToPlanner(const Unit& unit, unsigned frame)
{
	return !unit.isHoldingForFirstReload(frame);
}

template<class Source, class Flag>
struct Context
{
	Source source{};
	Flag idleStructure{};

	template<class Order>
	void store(const Order& order)
	{
		source = order.m_cmdSource;
		idleStructure = order.m_idleStructureAttack;
	}

	template<class Order>
	void restore(Order& order) const
	{
		order.m_cmdSource = source;
		order.m_idleStructureAttack = idleStructure;
	}

	template<class Transfer>
	void xfer(Transfer& stream)
	{
		stream.xferUser(&source, sizeof(source));
		stream.xferBool(&idleStructure);
	}
};

constexpr bool applyIdleDeadline(bool holds, unsigned shot, unsigned idle, unsigned deadline)
{
	return !holds || (shot != 0 && shot + idle == deadline);
}
}
