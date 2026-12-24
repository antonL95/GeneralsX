#include <gtest/gtest.h>
#include "GameLogic/HordeTarget.h"

namespace
{
struct Position
{
	float x, y, z;
};

struct Candidate
{
	unsigned id;
	Position pos;
	bool alive = true;
	bool airborne = false;

	unsigned getID() const { return id; }
	const Position* getPosition() const { return &pos; }
};

bool eligible(const Candidate* c) { return c->alive && !c->airborne; }
bool attackable(const Candidate*) { return true; }
}

TEST(HordeTargetTest, QuestionThenChoiceDrawsOncePerEligibleMemberInListOrder)
{
	Candidate a{9, {3, 4, 0}}, b{7, {8, 0, 100}}, c{2, {12, 0, 0}};
	Candidate dead{4, {0, 1, 0}, false}, flying{5, {1, 0, 0}, true, true};
	Candidate* members[] = {&a, &dead, &b, &flying, &c};
	const Position origin{};
	const float rolls[] = {0.75f, 0.0f, 0.5f};
	unsigned count = 0;
	auto draw = [&]() { return ++count <= 3 ? rolls[count - 1] : 0.0f; };
	EXPECT_EQ(HordeTarget::select(members, origin, HordeTarget::Choice::Nearest, eligible, attackable, draw), &a);
	EXPECT_EQ(count, 0u);
	EXPECT_EQ(HordeTarget::select(members, origin, HordeTarget::Choice::Draw, eligible, attackable, draw), &b);
	EXPECT_EQ(count, 3u);
}

TEST(HordeTargetTest, EqualWeightedDistancesPreferLowerIdAmongAttackableCandidates)
{
	Candidate a{8, {4, 0, 0}}, b{3, {0, 6, 0}}, c{1, {1, 0, 0}};
	Candidate* members[] = {&a, &b, &c};
	unsigned count = 0;
	auto draw = [&]() { return count++ == 0 ? 0.5f : 0.0f; };
	auto canAttack = [&](Candidate* candidate) { return candidate != &c; };
	EXPECT_EQ(HordeTarget::select(members, Position{}, HordeTarget::Choice::Draw, eligible, canAttack, draw), &b);
	EXPECT_EQ(count, 3u);
}
