#include "GameLogic/CellRoute.h"
#include "RouteFixtures.h"

#include <gtest/gtest.h>

using namespace RouteFixtures;

TEST(CellRoute, CostsEveryRecordedStepOfAWallLane)
{
	const Map map(stepLane);
	const CellRoute::Mover mover{stepLane.body, stepLane.horde};
	for (const Step& step : recordedSteps)
		EXPECT_EQ(CellRoute::stepCost(map, mover, step.turned ? &step.before : nullptr, step.from, step.to, stepLane.end,
					  step.onRoute),
			step.cost)
			<< step.from.x << ',' << step.from.y << " to " << step.to.x << ',' << step.to.y;
}
