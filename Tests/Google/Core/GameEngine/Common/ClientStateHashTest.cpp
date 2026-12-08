#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "GameClient/ClientStateHash.h"

namespace
{
TEST(ClientStateHashTest, EmptyFieldsAreTheOffset)
{
	ClientStateHash h;
	for (int f = 0; f < ClientStateHash::Count; ++f)
		EXPECT_EQ(h.value[f], 2166136261u);
}

TEST(ClientStateHashTest, FnvOfA)
{
	ClientStateHash h;
	h.feed(ClientStateHash::Ids, "a", 1);
	EXPECT_EQ(h.value[ClientStateHash::Ids], 0xE40C292Cu);
}

TEST(ClientStateHashTest, FieldsAreIndependent)
{
	ClientStateHash h;
	h.put(ClientStateHash::Conditions, 5);
	for (int f = 0; f < ClientStateHash::Count; ++f)
	{
		if (f == ClientStateHash::Conditions)
			EXPECT_NE(h.value[f], 2166136261u);
		else
			EXPECT_EQ(h.value[f], 2166136261u);
	}
}

TEST(ClientStateHashTest, HashesFloatBytesNotValues)
{
	ClientStateHash zero;
	ClientStateHash negativeZero;
	zero.put(ClientStateHash::Transform, 0.0f);
	negativeZero.put(ClientStateHash::Transform, -0.0f);
	EXPECT_NE(zero.value[ClientStateHash::Transform], negativeZero.value[ClientStateHash::Transform]);

	const float nan = std::numeric_limits<float>::quiet_NaN();
	ClientStateHash first;
	ClientStateHash second;
	first.put(ClientStateHash::Transform, nan);
	second.put(ClientStateHash::Transform, nan);
	EXPECT_EQ(first.value[ClientStateHash::Transform], second.value[ClientStateHash::Transform]);
}

TEST(ClientStateHashTest, StringBoundariesCount)
{
	ClientStateHash split1;
	split1.putString(ClientStateHash::Animation, "ab");
	split1.putString(ClientStateHash::Animation, "c");
	ClientStateHash split2;
	split2.putString(ClientStateHash::Animation, "a");
	split2.putString(ClientStateHash::Animation, "bc");
	EXPECT_NE(split1.value[ClientStateHash::Animation], split2.value[ClientStateHash::Animation]);

	ClientStateHash null;
	null.putString(ClientStateHash::Animation, nullptr);
	ClientStateHash empty;
	empty.putString(ClientStateHash::Animation, "");
	EXPECT_EQ(null.value[ClientStateHash::Animation], empty.value[ClientStateHash::Animation]);
	EXPECT_NE(null.value[ClientStateHash::Animation], 2166136261u);
}

TEST(ClientStateHashTest, MergeOrderMatters)
{
	ClientStateHash a;
	a.put(ClientStateHash::Ids, 1);
	ClientStateHash b;
	b.put(ClientStateHash::Ids, 2);

	ClientStateHash ab;
	ab.merge(a);
	ab.merge(b);
	ClientStateHash ba;
	ba.merge(b);
	ba.merge(a);
	EXPECT_NE(ab.value[ClientStateHash::Ids], ba.value[ClientStateHash::Ids]);
}

TEST(ClientStateHashTest, TotalCoversEveryField)
{
	const std::uint32_t base = ClientStateHash().total();
	for (int f = 0; f < ClientStateHash::Count; ++f)
	{
		ClientStateHash h;
		h.put(static_cast<ClientStateHash::Field>(f), 1);
		EXPECT_NE(h.total(), base) << f;
	}
}

TEST(ClientStateHashTest, FieldNames)
{
	EXPECT_STREQ(ClientStateHash::fieldName(ClientStateHash::Ids), "ids");
	EXPECT_STREQ(ClientStateHash::fieldName(ClientStateHash::Conditions), "cond");
	EXPECT_STREQ(ClientStateHash::fieldName(ClientStateHash::Animation), "anim");
	EXPECT_STREQ(ClientStateHash::fieldName(ClientStateHash::Transform), "xform");
	EXPECT_STREQ(ClientStateHash::fieldName(ClientStateHash::Visibility), "vis");
	EXPECT_STREQ(ClientStateHash::fieldName(ClientStateHash::Shadow), "shadow");
	EXPECT_STREQ(ClientStateHash::fieldName(ClientStateHash::Effects), "fx");
	EXPECT_STREQ(ClientStateHash::fieldName(ClientStateHash::Pending), "pending");
}
}
