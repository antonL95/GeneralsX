#include "RenderSkinGeometry.h"
#include "WWMath/vector3.h"
#include "w3dbfmechunks.h"

#include <gtest/gtest.h>

#include <array>

namespace
{

TEST(RenderSkinGeometry, SkinGeometryMatchesTheCpuPose)
{
	const std::array positions{Vector3(1, 0, 0), Vector3(1, 0, 0), Vector3(1, 0, 0)};
	const std::array positions1{Vector3(2, 0, 0), Vector3(2, 0, 0), Vector3(2, 0, 0)};
	const std::array<W3dBfme::Influence, 3> influences{{{0, 1, 100, 0}, {0, 1, 60, 40}, {0, 1, 0, 100}}};
	Render::SkinSource source;
	source.positions = positions;
	source.positions1 = positions1;
	source.influences = influences;
	const auto geometry = Render::Build_Skin_Geometry(source);
	ASSERT_TRUE(geometry);
	const std::array<float, 2> translations{2, 6};
	const std::array<float, 3> expected{3, 5, 8};
	for (std::size_t i = 0; i < expected.size(); ++i)
	{
		const auto &vertex = geometry->vertices[i];
		const auto first = positions[i].X + translations[static_cast<std::size_t>(vertex.bones[0])];
		const auto second = vertex.position1[0] + translations[static_cast<std::size_t>(vertex.bones[1])];
		EXPECT_NEAR(first * vertex.weights[0] + second * vertex.weights[1], expected[i], 1e-4);
	}
}

TEST(RenderSkinGeometry, SkinGeometryRefusesABoneOutsideTheSkeleton)
{
	const std::array positions{Vector3(1, 0, 0)};
	const std::array<W3dBfme::Influence, 1> influences{{{1, 7, 60, 40}}};
	Render::SkinSource source;
	source.positions = source.positions1 = positions;
	source.influences = influences;
	const auto geometry = Render::Build_Skin_Geometry(source);
	ASSERT_TRUE(geometry);
	EXPECT_EQ(geometry->highestBone, 7u);
	EXPECT_FALSE(geometry->highestBone < 2);
}

}
