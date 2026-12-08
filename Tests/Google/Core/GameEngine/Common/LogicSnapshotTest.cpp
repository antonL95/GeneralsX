#include <gtest/gtest.h>

#include <cstring>

#include "GameLogic/LogicSnapshot.h"

namespace
{
TEST(LogicSnapshotTest, CurrentShiftsIntoPrevious)
{
	LogicSnapshot s;
	LogicSnapshotEntry e;
	e.transform[3] = 1.0f;
	s.beginCapture(1);
	s.record(5, e);
	s.endCapture();

	e.transform[3] = 2.0f;
	s.beginCapture(2);
	s.record(5, e);
	s.endCapture();

	auto p = s.find(5);
	ASSERT_TRUE(p.has_value());
	EXPECT_EQ(p->previous->transform[3], 1.0f);
	EXPECT_EQ(p->current->transform[3], 2.0f);
	EXPECT_EQ(p->previous->frame, 1u);
	EXPECT_EQ(p->current->frame, 2u);
	EXPECT_FALSE(p->current->noPrevious);
	EXPECT_EQ(s.capturedFrame(), 2u);
}

TEST(LogicSnapshotTest, NewIdHasPreviousEqualToCurrent)
{
	LogicSnapshot s;
	LogicSnapshotEntry e1;
	e1.transform[3] = 1.0f;
	s.beginCapture(1);
	s.record(5, e1);
	s.endCapture();

	LogicSnapshotEntry e2;
	e2.transform[3] = 4.0f;
	s.beginCapture(2);
	s.record(5, e1);
	s.record(9, e2);
	s.endCapture();

	auto p = s.find(9);
	ASSERT_TRUE(p.has_value());
	EXPECT_EQ(p->previous->transform[3], 4.0f);
	EXPECT_EQ(p->current->transform[3], 4.0f);
	EXPECT_EQ(p->previous->frame, 2u);
	EXPECT_EQ(p->current->frame, 2u);
	EXPECT_TRUE(p->current->noPrevious);
}

TEST(LogicSnapshotTest, RemovedIdDisappears)
{
	LogicSnapshot s;
	LogicSnapshotEntry e;
	e.transform[3] = 1.0f;
	s.beginCapture(1);
	s.record(5, e);
	s.endCapture();
	EXPECT_EQ(s.size(), 1u);

	s.beginCapture(2);
	s.endCapture();
	EXPECT_FALSE(s.find(5).has_value());
	EXPECT_EQ(s.size(), 0u);
}

TEST(LogicSnapshotTest, JumpBitSnaps)
{
	LogicSnapshot s;
	LogicSnapshotEntry e;
	e.transform[3] = 1.0f;
	s.beginCapture(1);
	s.record(5, e);
	s.endCapture();

	e.transform[3] = 100.0f;
	e.noPrevious = true;
	s.beginCapture(2);
	s.record(5, e);
	s.endCapture();

	auto p = s.find(5);
	ASSERT_TRUE(p.has_value());
	EXPECT_EQ(p->previous->transform[3], 100.0f);
	EXPECT_EQ(p->current->transform[3], 100.0f);
	EXPECT_EQ(p->previous->frame, 2u);
	EXPECT_EQ(p->current->frame, 2u);
	EXPECT_TRUE(p->current->noPrevious);
}

TEST(LogicSnapshotTest, ResetFromCurrentAfterLoad)
{
	LogicSnapshot s;
	LogicSnapshotEntry e;
	e.transform[3] = 1.0f;
	s.beginCapture(1);
	s.record(5, e);
	s.endCapture();

	e.transform[3] = 2.0f;
	s.beginCapture(2);
	s.record(5, e);
	s.endCapture();

	s.resetFromCurrent();

	auto p = s.find(5);
	ASSERT_TRUE(p.has_value());
	EXPECT_EQ(p->previous->transform[3], 2.0f);
	EXPECT_EQ(p->current->transform[3], 2.0f);
	EXPECT_EQ(p->previous->frame, 2u);
	EXPECT_EQ(p->current->frame, 2u);
	EXPECT_TRUE(p->current->noPrevious);
}

TEST(LogicSnapshotTest, NoCaptureLeavesBothCopies)
{
	LogicSnapshot s;
	LogicSnapshotEntry e;
	e.transform[3] = 1.0f;
	s.beginCapture(1);
	s.record(5, e);
	s.endCapture();

	e.transform[3] = 2.0f;
	s.beginCapture(2);
	s.record(5, e);
	s.endCapture();

	auto before = s.find(5);
	ASSERT_TRUE(before.has_value());
	const LogicSnapshotEntry prevCopy = *before->previous;
	const LogicSnapshotEntry curCopy = *before->current;

	e.transform[3] = 99.0f;
	s.record(5, e);
	s.endCapture();

	auto after = s.find(5);
	ASSERT_TRUE(after.has_value());
	EXPECT_EQ(std::memcmp(after->previous, &prevCopy, sizeof(LogicSnapshotEntry)), 0);
	EXPECT_EQ(std::memcmp(after->current, &curCopy, sizeof(LogicSnapshotEntry)), 0);
	EXPECT_EQ(s.capturedFrame(), 2u);
}

TEST(LogicSnapshotTest, RecordOrderDoesNotMatter)
{
	LogicSnapshotEntry a;
	a.transform[3] = 10.0f;
	a.modelScale = 1.25f;
	a.containerId = 1u;
	LogicSnapshotEntry b;
	b.transform[3] = 20.0f;
	b.turretCount = 1;
	b.turretAngle[0] = 0.5f;
	LogicSnapshotEntry c;
	c.transform[3] = 30.0f;

	LogicSnapshot s1;
	s1.beginCapture(1);
	s1.record(9, a);
	s1.record(2, b);
	s1.record(5, c);
	s1.endCapture();

	LogicSnapshot s2;
	s2.beginCapture(1);
	s2.record(5, c);
	s2.record(9, a);
	s2.record(2, b);
	s2.endCapture();

	for (uint32_t id : {2u, 5u, 9u})
	{
		auto p1 = s1.find(id);
		auto p2 = s2.find(id);
		ASSERT_TRUE(p1.has_value());
		ASSERT_TRUE(p2.has_value());
		EXPECT_EQ(std::memcmp(p1->previous, p2->previous, sizeof(LogicSnapshotEntry)), 0);
		EXPECT_EQ(std::memcmp(p1->current, p2->current, sizeof(LogicSnapshotEntry)), 0);
	}
}

TEST(LogicSnapshotTest, EarlierTransformKeepsThreePoints)
{
	LogicSnapshot s;
	LogicSnapshotEntry e;

	e.transform[3] = 1.0f;
	s.beginCapture(1);
	s.record(5, e);
	s.endCapture();

	e.transform[3] = 2.0f;
	s.beginCapture(2);
	s.record(5, e);
	s.endCapture();

	e.transform[3] = 3.0f;
	s.beginCapture(3);
	s.record(5, e);
	s.endCapture();

	auto p = s.find(5);
	ASSERT_TRUE(p.has_value());
	EXPECT_EQ(p->current->earlierTransform[3], 1.0f);
	EXPECT_EQ(p->previous->transform[3], 2.0f);
	EXPECT_EQ(p->current->transform[3], 3.0f);
}

TEST(LogicSnapshotTest, TurretCountIsCapped)
{
	LogicSnapshot s;
	LogicSnapshotEntry e;
	e.turretCount = 3;
	s.beginCapture(1);
	s.record(5, e);
	s.endCapture();

	auto p = s.find(5);
	ASSERT_TRUE(p.has_value());
	EXPECT_EQ(p->current->turretCount, 2u);
	EXPECT_EQ(p->previous->turretCount, 2u);
}
}
