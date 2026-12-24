#pragma once

namespace HeldAttackRules
{
template<class Command>
constexpr bool ignoreReaction(bool held, Command cmd)
{
	return held && (cmd == Command::AICMD_GUARD_RETALIATE || cmd == Command::AICMD_MOVE_AWAY_FROM_UNIT);
}

constexpr bool accepted(bool matchesTarget, bool held, bool attackingTarget)
{
	return matchesTarget && (held || attackingTarget);
}

template<class Source, class Flag>
struct Context
{
	Source source{};
	Flag planner{};
	Flag idleStructure{};

	template<class Order>
	void store(const Order& order)
	{
		source = order.m_cmdSource;
		planner = order.m_retailPlannerOrder;
		idleStructure = order.m_idleStructureAttack;
	}

	template<class Order>
	void restore(Order& order) const
	{
		order.m_cmdSource = source;
		order.m_retailPlannerOrder = planner;
		order.m_idleStructureAttack = idleStructure;
	}

	template<class Transfer>
	void xfer(Transfer& stream)
	{
		stream.xferUser(&source, sizeof(source));
		stream.xferBool(&planner);
		stream.xferBool(&idleStructure);
	}
};

constexpr bool applyIdleDeadline(bool holds, unsigned shot, unsigned idle, unsigned deadline)
{
	return !holds || (shot != 0 && shot + idle == deadline);
}
}
