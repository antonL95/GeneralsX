#include <gtest/gtest.h>

#include "GameLogic/RotwkGroupFormationLayout.h"

namespace
{
using RotwkGroupFormationLayout::Member;
using RotwkGroupFormationLayout::Params;

constexpr Params AOTR_PARAMS = {2, 60.0f, 55.0f, 30.0f};

Member member(int priority, int width, int depth, float x, float y)
{
	Member result;
	result.priority = priority;
	result.width = width;
	result.depth = depth;
	result.x = x;
	result.y = y;
	return result;
}
}

TEST(RotwkGroupFormationLayoutTest, MeleeLeadsRangedAndSwapsTowardCurrentSides)
{
	std::vector<Member> members = {
		member(4, 2, 1, 0.0f, 60.0f),
		member(4, 2, 1, 0.0f, -60.0f),
		member(7, 2, 2, -100.0f, 0.0f),
	};
	ASSERT_TRUE(RotwkGroupFormationLayout::layout(members, AOTR_PARAMS, 0.0f, 0.0f, 1000.0f, 0.0f, 1000.0f));
	EXPECT_FLOAT_EQ(members[0].offsetX, -13.75f);
	EXPECT_FLOAT_EQ(members[0].offsetY, 15.0f);
	EXPECT_FLOAT_EQ(members[1].offsetX, -13.75f);
	EXPECT_FLOAT_EQ(members[1].offsetY, -105.0f);
	EXPECT_FLOAT_EQ(members[2].offsetX, -96.25f);
	EXPECT_FLOAT_EQ(members[2].offsetY, -45.0f);
	EXPECT_TRUE(members[0].placed && members[1].placed && members[2].placed);
}

TEST(RotwkGroupFormationLayoutTest, LargeGroupsSplitIntoAlternatingSquads)
{
	std::vector<Member> members;
	for (int index = 0; index < 13; ++index)
		members.push_back(member(4, 2, 1, -10.0f * index, 0.0f));
	ASSERT_TRUE(RotwkGroupFormationLayout::layout(members, AOTR_PARAMS, 0.0f, 0.0f, 10.0f, 0.0f, 10.0f));
	int left = 0;
	int right = 0;
	for (const Member& unit : members)
	{
		EXPECT_TRUE(unit.placed);
		(unit.offsetY < 0.0f ? right : left) += 1;
	}
	EXPECT_EQ(left, 6);
	EXPECT_EQ(right, 7);
}

TEST(RotwkGroupFormationLayoutTest, NoFormationMembersTakeHalfTheirSlot)
{
	std::vector<Member> members = {
		member(4, 2, 1, 0.0f, 0.0f),
		member(0, 2, 1, -50.0f, 0.0f),
	};
	ASSERT_TRUE(RotwkGroupFormationLayout::layout(members, AOTR_PARAMS, 0.0f, 0.0f, 10.0f, 0.0f, 10.0f));
	EXPECT_FLOAT_EQ(members[1].offsetX, -13.75f);
	EXPECT_FLOAT_EQ(members[1].offsetY, 0.0f);
	EXPECT_FLOAT_EQ(members[0].offsetX, -68.75f);
	EXPECT_FLOAT_EQ(members[0].offsetY, 0.0f);
	EXPECT_FALSE(RotwkGroupFormationLayout::layout(members, Params{0, 60.0f, 55.0f, 30.0f}, 0.0f, 0.0f, 10.0f, 0.0f, 10.0f));
}
