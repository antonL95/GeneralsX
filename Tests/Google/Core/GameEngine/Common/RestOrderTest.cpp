#include <gtest/gtest.h>

#include <cmath>

#include "GameLogic/RestOrder.h"

namespace
{
constexpr RestOrder::Point CLICK{120.0f, 30.0f};
constexpr RestOrder::Point REST{100.0f, 30.0f};
constexpr float NEAR_ZERO = 1e-5f;

RestOrder::Point walkTo(RestOrder& order, RestOrder::Point goal)
{
	const LogicRate::RestOffset rest = order.offsetFor(goal);
	const RestOrder::Point end{goal.x + rest.x, goal.y + rest.y};
	if (rest.x != 0.0f || rest.y != 0.0f)
		order.adoptEnd(goal, end);
	return end;
}

RestOrder marching(LogicRate::RestSource source, bool separate)
{
	RestOrder order;
	order.begin(source, {0.0f, 0.0f}, separate);
	walkTo(order, CLICK);
	return order;
}

float bearing(const RestOrder& order, RestOrder::Point end)
{
	const RestOrder::Point march = order.marchTo(end);
	return PathfindReachRules::marchBearing(march, std::atan2(march.y, march.x), 1.2f);
}

void expectPoint(RestOrder::Point actual, RestOrder::Point expected)
{
	EXPECT_FLOAT_EQ(actual.x, expected.x);
	EXPECT_FLOAT_EQ(actual.y, expected.y);
}
}

TEST(RestOrderTest, AFailedYieldKeepsTheBearingOfTheSeatsOfASeparateMove)
{
	RestOrder order = marching(LogicRate::RestSource::Player, true);
	EXPECT_NEAR(bearing(order, REST), 0.0f, NEAR_ZERO);
	order.receiveOrder(true);
	EXPECT_TRUE(order.separate);
	EXPECT_NEAR(bearing(order, REST), 0.0f, NEAR_ZERO);
	expectPoint(order.orderedFor(REST), CLICK);
}

TEST(RestOrderTest, SeatsStayInPlaceDuringAndAfterASuccessfulYield)
{
	RestOrder order = marching(LogicRate::RestSource::Player, true);
	order.receiveOrder(true);
	expectPoint(order.endWhileSteppingAside(CLICK), REST);
	EXPECT_NEAR(bearing(order, order.endWhileSteppingAside(CLICK)), 0.0f, NEAR_ZERO);
	expectPoint(walkTo(order, CLICK), REST);
	EXPECT_NEAR(bearing(order, REST), 0.0f, NEAR_ZERO);
	order.receiveOrder(true);
	expectPoint(walkTo(order, CLICK), REST);
}

TEST(RestOrderTest, AYieldBeforeTheFirstPathStillUsesTheRequest)
{
	RestOrder order;
	order.begin(LogicRate::RestSource::Player, {0.0f, 0.0f}, true);
	order.receiveOrder(true);
	expectPoint(order.endWhileSteppingAside(CLICK), CLICK);
	expectPoint(walkTo(order, CLICK), REST);
}

TEST(RestOrderTest, AYieldStillClearsTheRestOfAnOrderThatIsNotSeparate)
{
	for (const auto source : {LogicRate::RestSource::Player, LogicRate::RestSource::Script})
	{
		RestOrder order = marching(source, false);
		order.receiveOrder(true);
		EXPECT_FALSE(order.separate);
		expectPoint(walkTo(order, CLICK), CLICK);
	}
}

TEST(RestOrderTest, ANewOrderClearsASeparateMove)
{
	RestOrder order = marching(LogicRate::RestSource::Player, true);
	order.receiveOrder(false);
	EXPECT_FALSE(order.separate);
	expectPoint(order.orderedFor(REST), REST);
	expectPoint(walkTo(order, CLICK), CLICK);
}
