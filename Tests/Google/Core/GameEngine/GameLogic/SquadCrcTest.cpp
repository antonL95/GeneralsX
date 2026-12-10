#include <gtest/gtest.h>

#include "Common/AsciiString.h"
#include "Common/XferCRC.h"
#include "GameLogic/Squad.h"

namespace
{
struct OpenSquad : Squad
{
	using Squad::xfer;
};
}

TEST(SquadCrcTest, ChecksummingTwiceLeavesTheSquadAndTheValueUnchanged)
{
	Squad *squad = newInstance(Squad);
	squad->addObjectID(static_cast<ObjectID>(3));
	squad->addObjectID(static_cast<ObjectID>(9));
	void (Squad::*transfer)(Xfer *) = &OpenSquad::xfer;

	XferCRC first;
	(squad->*transfer)(&first);
	XferCRC second;
	(squad->*transfer)(&second);

	EXPECT_EQ(squad->getObjectIDs().size(), 2u);
	EXPECT_EQ(first.getCRC(), second.getCRC());
	deleteInstance(squad);
}
