#include "RenderBonePalettes.h"

#include <gtest/gtest.h>

#include <array>

namespace
{

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

auto Make_Device()
{
	std::string error;
	return Render::Create_Offscreen_Device(Render::Backend::RENDER_TEST_BACKEND, &error);
}

TEST(RenderBonePalettes, SecondPartOfAPosedSkeletonReusesThePalette)
{
	const auto device = Make_Device();
	ASSERT_TRUE(device);
	Render::BonePalettes palettes(*device);
	palettes.Begin_Frame(1);
	const int tree = 0;
	const std::array<Render::BonePalettes::BoneRows, 2> rows{};
	EXPECT_FALSE(palettes.Find(&tree, 7));
	ASSERT_EQ(palettes.Add(&tree, 7, rows), 0u);
	EXPECT_EQ(palettes.Find(&tree, 7), 0u);
	palettes.Begin_Frame(2);
	EXPECT_FALSE(palettes.Find(&tree, 7));
}

TEST(RenderBonePalettes, ChangedPoseIsNotReused)
{
	const auto device = Make_Device();
	ASSERT_TRUE(device);
	Render::BonePalettes palettes(*device);
	palettes.Begin_Frame(1);
	const int tree = 0;
	std::array<Render::BonePalettes::BoneRows, 2> rows{};
	ASSERT_EQ(palettes.Add(&tree, 7, rows), 0u);
	EXPECT_FALSE(palettes.Find(&tree, 8));
	rows[1][3] = 2;
	ASSERT_EQ(palettes.Add(&tree, 8, rows), 2u);
	EXPECT_EQ(palettes.Find(&tree, 8), 2u);
	EXPECT_FALSE(palettes.Find(&tree, 7));
}

TEST(RenderBonePalettes, PaletteIsSharedByMeshesOfOneSkeleton)
{
	const auto device = Make_Device();
	ASSERT_TRUE(device);
	Render::BonePalettes palettes(*device);
	palettes.Begin_Frame(1);
	const int tree = 0;
	const std::array<Render::BonePalettes::BoneRows, 2> rows{};
	const auto first = palettes.Add(&tree, 1, rows);
	ASSERT_EQ(first, 0u);
	EXPECT_EQ(palettes.Add(&tree, 1, rows), first);
	EXPECT_EQ(palettes.Rows().size(), rows.size());
}

TEST(RenderBonePalettes, PaletteChangesWhenTheTreeMovesInTheFrame)
{
	const auto device = Make_Device();
	ASSERT_TRUE(device);
	Render::BonePalettes palettes(*device);
	device->Begin_Frame();
	palettes.Begin_Frame(1);
	const int tree = 0;
	std::array<Render::BonePalettes::BoneRows, 2> rows{};
	ASSERT_EQ(palettes.Add(&tree, 1, rows), 0u);
	const auto first = palettes.Binding();
	ASSERT_TRUE(first.buffer);
	rows[1][11] = 4;
	ASSERT_EQ(palettes.Add(&tree, 1, rows), 2u);
	palettes.Begin_Frame(1);
	ASSERT_EQ(palettes.Rows().size(), 4u);
	EXPECT_EQ(palettes.Rows()[1][11], 0);
	EXPECT_EQ(palettes.Rows()[3][11], 4);
	const auto updated = palettes.Binding();
	ASSERT_TRUE(updated.buffer);
	EXPECT_TRUE(first.buffer.value != updated.buffer.value || first.offset != updated.offset);
	EXPECT_EQ(first.bytes, sizeof(rows));
	EXPECT_EQ(updated.bytes, sizeof(rows) * 2);
	device->End_Frame();
	palettes.Begin_Frame(2);
	EXPECT_EQ(palettes.Add(&tree, 1, rows), 0u);
	EXPECT_EQ(palettes.Rows().size(), 2u);
}

}
