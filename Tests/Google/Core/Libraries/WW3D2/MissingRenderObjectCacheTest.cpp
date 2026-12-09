#include "WW3D2/MissingNameSet.h"

#include <gtest/gtest.h>

#include <set>
#include <string>

namespace
{
struct StubLoader
{
	std::set<std::string> available;
	MissingNameSet missing;
	int probes = 0;

	bool Create(const char *name)
	{
		if (missing.Contains(name))
			return false;
		++probes;
		if (available.count(name))
			return true;
		missing.Add(name);
		return false;
	}
};
}

TEST(MissingRenderObjectCacheTest, SecondLookupDoesNotProbe)
{
	StubLoader loader;
	EXPECT_FALSE(loader.Create("NOPE"));
	EXPECT_FALSE(loader.Create("NOPE"));
	EXPECT_EQ(loader.probes, 1);
}

TEST(MissingRenderObjectCacheTest, ClearedAtMapLoad)
{
	StubLoader loader;
	EXPECT_FALSE(loader.Create("LATE"));
	loader.available.insert("LATE");
	EXPECT_FALSE(loader.Create("LATE"));
	loader.missing.Clear();
	EXPECT_TRUE(loader.Create("LATE"));
	EXPECT_EQ(loader.probes, 2);
}
