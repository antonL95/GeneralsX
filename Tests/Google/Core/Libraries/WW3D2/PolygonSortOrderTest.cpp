#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "polygonsortorder.h"

namespace
{
struct Poly
{
	float z;
	float group;
	int id;
	bool mesh = false;
	unsigned idx = 0;
};
}

TEST(PolygonSortOrderTest, SortsByGroupThenDepth)
{
	std::vector<Poly> polys = {{3, 1, 0}, {1, 2, 1}, {2, 1, 2}, {0, 2, 3}};
	sortPolygonsBackToFront(polys.begin(), polys.end());
	ASSERT_EQ(polys.size(), 4u);
	EXPECT_EQ(polys[0].id, 2);
	EXPECT_EQ(polys[1].id, 0);
	EXPECT_EQ(polys[2].id, 3);
	EXPECT_EQ(polys[3].id, 1);
}

TEST(PolygonSortOrderTest, EqualKeysKeepInputOrder)
{
	std::vector<Poly> polys;
	for (int i = 0; i < 200; ++i)
		polys.push_back({static_cast<float>(i % 3), 0.0f, i});
	sortPolygonsBackToFront(polys.begin(), polys.end());
	for (size_t i = 1; i < polys.size(); ++i)
	{
		const Poly &a = polys[i - 1];
		const Poly &b = polys[i];
		EXPECT_FALSE(polygonSortsBefore(b, a));
		if (a.z == b.z)
		{
			EXPECT_LT(a.id, b.id);
		}
	}
}

TEST(PolygonSortOrderTest, NanDepthBecomesFinite)
{
	EXPECT_EQ(finitePolygonDepth(std::nanf("")), 0.0f);
	EXPECT_EQ(finitePolygonDepth(2.5f), 2.5f);
}

TEST(PolygonSortOrderTest, KeepsMeshPartsTogetherAtEqualSphereDepth)
{
	std::vector<Poly> polys{
		{-6, -8, 0, true, 0},
		{-10, -8, 1, true, 0},
		{-12, -8, 2, true, 1},
		{-8, -8, 3},
		{-9, -9, 4},
	};
	sortPolygonsBackToFront(polys.begin(), polys.end());
	std::vector<int> order;
	for (const auto &poly : polys)
		order.push_back(poly.id);
	EXPECT_EQ(order, (std::vector<int>{4, 1, 0, 2, 3}));
}
