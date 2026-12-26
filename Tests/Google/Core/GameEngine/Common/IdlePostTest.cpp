#include <gtest/gtest.h>

#include "GameLogic/IdlePost.h"

namespace
{
IdlePost held()
{
	IdlePost post;
	post.hold(10.0f, 20.0f, 0.0f, 1.0f, 175.0f);
	return post;
}
}

TEST(IdlePostTest, TheLeashIsVisionPlusBothRadiiFromThePost)
{
	const IdlePost post = held();
	EXPECT_TRUE(post.beyondLeash(10.0f + 175.0f + 54.0f + 50.0f + 5.0f, 20.0f, 54.0f, 50.0f));
	EXPECT_FALSE(post.beyondLeash(10.0f + 175.0f + 54.0f + 50.0f - 5.0f, 20.0f, 54.0f, 50.0f));
}

TEST(IdlePostTest, ATargetBeyondTheLeashIsGivenUp)
{
	IdlePost post = held();
	EXPECT_EQ(post.step(100, true, false, true, true), IdlePost::Step::Stay);
	EXPECT_EQ(post.step(101, true, true, false, true), IdlePost::Step::GiveUp);
}

TEST(IdlePostTest, AUnitLeftWithoutATargetAsksForItsPostTwoFramesLater)
{
	IdlePost post = held();
	EXPECT_EQ(post.step(100, false, false, true, true), IdlePost::Step::Stay);
	EXPECT_EQ(post.step(101, false, false, true, true), IdlePost::Step::Stay);
	EXPECT_EQ(post.step(102, false, false, true, true), IdlePost::Step::WalkHome);
}

TEST(IdlePostTest, ANewTargetRestartsTheWait)
{
	IdlePost post = held();
	EXPECT_EQ(post.step(100, false, false, true, true), IdlePost::Step::Stay);
	EXPECT_EQ(post.step(101, true, false, true, true), IdlePost::Step::Stay);
	EXPECT_EQ(post.step(102, false, false, true, true), IdlePost::Step::Stay);
}

TEST(IdlePostTest, AUnitOnItsWayBackScansAndArrives)
{
	IdlePost post = held();
	post.startReturn();
	EXPECT_EQ(post.step(100, false, false, false, true), IdlePost::Step::Scan);
	EXPECT_EQ(post.step(101, false, false, true, true), IdlePost::Step::Arrive);
}

TEST(IdlePostTest, APlayerCommandDropsThePostButAnInternalAttackKeepsIt)
{
	IdlePost post = held();
	post.command(true, true);
	EXPECT_EQ(post.phase, IdlePost::Phase::Held);
	post.command(false, true);
	EXPECT_EQ(post.phase, IdlePost::Phase::None);
}

TEST(IdlePostTest, AUnitPulledOffItsWayBackKeepsNoPost)
{
	IdlePost post = held();
	post.startReturn();
	post.command(true, true);
	EXPECT_EQ(post.phase, IdlePost::Phase::PulledOff);
	post.hold(500.0f, 500.0f, 0.0f, 0.0f, 175.0f);
	EXPECT_EQ(post.phase, IdlePost::Phase::PulledOff);
	EXPECT_EQ(post.step(100, false, false, true, false), IdlePost::Step::Stay);
	EXPECT_EQ(post.phase, IdlePost::Phase::PulledOff);
	EXPECT_EQ(post.step(102, false, false, true, false), IdlePost::Step::Stay);
	EXPECT_EQ(post.phase, IdlePost::Phase::None);
}

TEST(IdlePostTest, AnyOtherInternalOrderDropsThePost)
{
	IdlePost post = held();
	post.command(true, false);
	EXPECT_EQ(post.phase, IdlePost::Phase::None);
}

TEST(IdlePostTest, ALaterTakeKeepsTheFirstPost)
{
	IdlePost post = held();
	post.hold(500.0f, 500.0f, 0.0f, 0.0f, 350.0f);
	EXPECT_FLOAT_EQ(post.x, 10.0f);
	EXPECT_FLOAT_EQ(post.y, 20.0f);
}

TEST(IdlePostTest, AUnitThatStopsShortOfItsPostAsksAgainThreeTimes)
{
	IdlePost post = held();
	for (int attempt = 0; attempt < 3; ++attempt)
	{
		post.startReturn();
		EXPECT_EQ(post.step(100, false, false, true, false), IdlePost::Step::WalkHome);
	}
	post.startReturn();
	EXPECT_EQ(post.step(101, false, false, true, false), IdlePost::Step::Arrive);
}

TEST(IdlePostTest, TheLeashKeepsTheVisionOfTheFirstTake)
{
	IdlePost post = held();
	post.hold(10.0f, 20.0f, 0.0f, 0.0f, 350.0f);
	EXPECT_TRUE(post.beyondLeash(10.0f + 300.0f, 20.0f, 54.0f, 50.0f));
}

TEST(IdlePostTest, OnlyAUnitWithoutAnOrderOrATargetOfItsOwnIsFree)
{
	EXPECT_TRUE(IdlePost::isFree(false, false, false));
	EXPECT_FALSE(IdlePost::isFree(true, false, false));
	EXPECT_FALSE(IdlePost::isFree(false, true, false));
}

TEST(IdlePostTest, AHumanBowHordeIsNotFree)
{
	EXPECT_FALSE(IdlePost::isFree(false, false, true));
}

TEST(IdlePostTest, APostIsHeldOnlyForAnAcceptedAttackOfAFreeUnit)
{
	IdlePost post;
	EXPECT_FALSE(post.acceptTake(false, true, false));
	EXPECT_FALSE(post.acceptTake(true, false, false));
	EXPECT_TRUE(post.acceptTake(true, true, false));
}

TEST(IdlePostTest, ARejectedAttackLeavesTheExistingPost)
{
	IdlePost post = held();
	post.startReturn();
	EXPECT_FALSE(post.acceptTake(true, false, true));
	EXPECT_EQ(post.phase, IdlePost::Phase::Returning);
	EXPECT_TRUE(post.acceptTake(true, true, true));
	EXPECT_EQ(post.phase, IdlePost::Phase::None);
}

TEST(IdlePostTest, ANewOwnerLosesThePost)
{
	IdlePost post = held();
	post.changeOwner(false);
	EXPECT_EQ(post.phase, IdlePost::Phase::Held);
	post.changeOwner(true);
	EXPECT_EQ(post.phase, IdlePost::Phase::None);
}

TEST(IdlePostTest, GivingUpEndsTheAttackAlsoWithinACellOfThePost)
{
	EXPECT_TRUE(IdlePost::homeward(true, false).endsAttack);
	EXPECT_FALSE(IdlePost::homeward(true, false).walks);
	EXPECT_FALSE(IdlePost::homeward(true, true).endsAttack);
	EXPECT_TRUE(IdlePost::homeward(false, false).endsAttack);
	EXPECT_TRUE(IdlePost::homeward(false, false).walks);
}
