#include <gtest/gtest.h>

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
	order.begin(source, {0.0f, 0.0f}, CLICK, separate);
	walkTo(order, CLICK);
	return order;
}

float bearing(const RestOrder& order, RestOrder::Point end)
{
	return PathfindReachRules::marchBearing(order.marchTo(end), 1.2f);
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
	order.begin(LogicRate::RestSource::Player, {0.0f, 0.0f}, CLICK, true);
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

TEST(RestOrderTest, ARecordedPlayerHordeRestsOnTheTwelfthOfATurnTowardItsFirstGoal)
{
	struct Recording { RestOrder::Point start, first, request, rest; };
	const Recording recordings[] = {
		{{1727.0f, 1007.0f}, {2450.5f, 1200.5f}, {2450.5f, 1200.5f}, {2430.5f, 1200.5f}},
		{{1919.0f, 1062.0f}, {2400.5f, 1200.5f}, {2400.5f, 1200.5f}, {2380.5f, 1190.5f}},
		{{2067.0f, 3250.0f}, {2500.5f, 3000.5f}, {2500.5f, 3000.5f}, {2480.5f, 3000.5f}},
		{{1897.6586f, 3349.7571f}, {2500.5f, 3070.5f}, {2500.5f, 3070.5f}, {2480.5f, 3070.5f}},
		{{1997.6576f, 3549.7424f}, {2520.5f, 3200.5f}, {2500.5f, 3200.5f}, {2480.5f, 3210.5f}},
		{{1100.0f, 200.0f}, {1245.0f, 755.0f}, {1265.0f, 755.0f}, {1265.0f, 735.0f}},
		{{1100.0f, 200.0f}, {1285.0f, 705.0f}, {1315.0f, 705.0f}, {1305.0f, 685.0f}},
		{{200.0f, 1300.0f}, {745.0f, 1205.0f}, {745.0f, 1205.0f}, {725.0f, 1205.0f}},
	};
	for (const Recording& recording : recordings)
	{
		SCOPED_TRACE(testing::Message() << recording.start.x << "," << recording.start.y);
		RestOrder order;
		order.begin(LogicRate::RestSource::Player, recording.start, recording.first, true);
		expectPoint(walkTo(order, recording.request), recording.rest);
	}
}

TEST(RestOrderTest, SeatsTurnByTheFirstGoalAndNotByTheRequest)
{
	constexpr float QUARTER_TURN = 1.5707963f;
	RestOrder order;
	order.begin(LogicRate::RestSource::Player, {1100.0f, 200.0f}, {1245.0f, 755.0f}, true);
	EXPECT_NEAR(bearing(order, walkTo(order, {1265.0f, 755.0f})), QUARTER_TURN, NEAR_ZERO);
}

TEST(RestOrderTest, AScriptedHordeRestsWestInEveryDirection)
{
	RestOrder order;
	order.begin(LogicRate::RestSource::Script, {1919.0f, 1062.0f}, {2400.5f, 1200.5f}, false);
	expectPoint(walkTo(order, {2400.5f, 1200.5f}), {2380.5f, 1200.5f});
}

namespace
{
constexpr unsigned int ORDER_FRAME = 40;
constexpr RestOrder::Point OLD_END{10.0f, 90.0f};

RestOrder ordered()
{
	RestOrder order;
	order.begin(LogicRate::RestSource::Player, {0.0f, 0.0f}, CLICK, true, ORDER_FRAME);
	return order;
}
}

TEST(RestOrderTest, AHordeWhoseRouteIsPendingClaimsItsOrderedGoalInTheFrameOfTheOrder)
{
	RestOrder order = ordered();
	order.notePathRequest(true, ORDER_FRAME, CLICK);
	const auto end = order.claimedEnd(true, ORDER_FRAME, OLD_END);
	ASSERT_TRUE(end);
	expectPoint(*end, CLICK);
	EXPECT_FALSE(order.claimedEnd(true, ORDER_FRAME + 1, OLD_END));
}

TEST(RestOrderTest, ARouteThatIsReadyClaimsItsRestingPlace)
{
	RestOrder order = ordered();
	order.notePathRequest(true, ORDER_FRAME, CLICK);
	const auto end = order.claimedEnd(false, ORDER_FRAME, REST);
	ASSERT_TRUE(end);
	expectPoint(*end, REST);
}

TEST(RestOrderTest, ADelayedRequestClaimsNothingUntilItsRouteIsReady)
{
	RestOrder order = ordered();
	EXPECT_FALSE(order.claimedEnd(true, ORDER_FRAME, OLD_END));
	order.notePathRequest(true, ORDER_FRAME + 5, CLICK);
	EXPECT_FALSE(order.claimedEnd(true, ORDER_FRAME + 5, OLD_END));
	EXPECT_TRUE(order.claimedEnd(false, ORDER_FRAME + 6, REST));
}

TEST(RestOrderTest, AFullQueueClaimsNeitherTheGoalNorTheEndOfTheOldRoute)
{
	RestOrder order = ordered();
	order.notePathRequest(false, ORDER_FRAME, CLICK);
	EXPECT_FALSE(order.claimedEnd(false, ORDER_FRAME, OLD_END));
	order.notePathRequest(true, ORDER_FRAME + 2, CLICK);
	EXPECT_TRUE(order.claimedEnd(false, ORDER_FRAME + 3, REST));
}

TEST(RestOrderTest, AnAcceptedRequestWithoutARouteClaimsNothingAfterwards)
{
	RestOrder order = ordered();
	order.notePathRequest(true, ORDER_FRAME, CLICK);
	EXPECT_FALSE(order.claimedEnd(false, ORDER_FRAME, std::nullopt));
}

TEST(RestOrderTest, ALaterRefusalOfTheSameOrderKeepsTheRouteItAlreadyHas)
{
	RestOrder order = ordered();
	order.notePathRequest(true, ORDER_FRAME, CLICK);
	order.notePathRequest(false, ORDER_FRAME + 20, CLICK);
	EXPECT_TRUE(order.claimedEnd(false, ORDER_FRAME + 20, REST));
}

TEST(RestOrderTest, ANewOrderForgetsTheRequestOfTheOldOne)
{
	RestOrder order = ordered();
	order.notePathRequest(true, ORDER_FRAME, CLICK);
	order.begin(LogicRate::RestSource::Player, {0.0f, 0.0f}, REST, true, ORDER_FRAME);
	EXPECT_FALSE(order.claimedEnd(true, ORDER_FRAME, OLD_END));
}

TEST(RestOrderTest, ANewOrderClearsASeparateMove)
{
	RestOrder order = marching(LogicRate::RestSource::Player, true);
	order.receiveOrder(false);
	EXPECT_FALSE(order.separate);
	expectPoint(order.orderedFor(REST), REST);
	expectPoint(walkTo(order, CLICK), CLICK);
}
