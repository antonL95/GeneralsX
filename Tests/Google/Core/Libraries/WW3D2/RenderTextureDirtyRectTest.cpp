#include <gtest/gtest.h>

#include "RenderTextureDirtyRect.h"

#include <cstdint>
#include <string>
#include <vector>

namespace
{
using namespace Render;

bool Boxes_Overlap(const TextureRegion &a, const TextureRegion &b)
{
	if (a.level != b.level || a.slice != b.slice)
		return false;
	return a.x < (b.x + b.width) && b.x < (a.x + a.width) && a.y < (b.y + b.height) && b.y < (a.y + a.height) &&
		a.z < (b.z + b.depth) && b.z < (a.z + a.depth);
}

TEST(RenderTextureDirtyRectTest, MergesOverlappingAdjacentAndContainedRectangles)
{
	DirtyRectConfig cfg;
	cfg.kind = TextureKind::Texture2D;
	cfg.width = 64;
	cfg.height = 64;
	cfg.levels = 1;
	cfg.blockCompressed = false;
	cfg.maxRectsPerSubresource = 8;

	DirtyRectAccumulator acc(cfg);
	EXPECT_TRUE(acc.Is_Valid());
	EXPECT_TRUE(acc.Empty());

	ASSERT_TRUE(acc.Mark_Rect(0, 4, 8, 4, 4));
	ASSERT_TRUE(acc.Mark_Rect(0, 8, 8, 4, 4));
	ASSERT_TRUE(acc.Mark_Rect(0, 6, 9, 2, 2));
	ASSERT_TRUE(acc.Mark_Rect(0, 40, 40, 3, 3));

	const std::vector<TextureRegion> regions = acc.Regions();
	ASSERT_EQ(regions.size(), 2u);
	EXPECT_EQ(regions[0].x, 4u);
	EXPECT_EQ(regions[0].y, 8u);
	EXPECT_EQ(regions[0].width, 8u);
	EXPECT_EQ(regions[0].height, 4u);
	EXPECT_EQ(regions[1].x, 40u);
	EXPECT_EQ(regions[1].y, 40u);
	EXPECT_EQ(regions[1].width, 3u);
	EXPECT_EQ(regions[1].height, 3u);

	ASSERT_TRUE(acc.Mark_Rect(0, 10, 10, 32, 32));
	const std::vector<TextureRegion> bridged = acc.Regions();
	ASSERT_EQ(bridged.size(), 1u);
	EXPECT_EQ(bridged[0].x, 4u);
	EXPECT_EQ(bridged[0].y, 8u);
	EXPECT_EQ(bridged[0].width, 39u);
	EXPECT_EQ(bridged[0].height, 35u);

	const std::vector<TextureRegion> drained = acc.Drain_Regions();
	EXPECT_EQ(drained.size(), 1u);
	EXPECT_TRUE(acc.Empty());
}

TEST(RenderTextureDirtyRectTest, EnforcesPerSubresourceCapWithoutOverlap)
{
	DirtyRectConfig cfg;
	cfg.width = 128;
	cfg.height = 128;
	cfg.levels = 1;
	cfg.maxRectsPerSubresource = 2;

	DirtyRectAccumulator acc(cfg);
	ASSERT_TRUE(acc.Mark_Rect(0, 2, 2, 2, 2));
	ASSERT_TRUE(acc.Mark_Rect(0, 6, 2, 2, 2));
	ASSERT_TRUE(acc.Mark_Rect(0, 100, 100, 4, 4));

	const std::vector<TextureRegion> regions = acc.Regions();
	ASSERT_EQ(regions.size(), 2u);
	EXPECT_FALSE(Boxes_Overlap(regions[0], regions[1]));
	EXPECT_EQ(regions[0].x, 2u);
	EXPECT_EQ(regions[0].y, 2u);
	EXPECT_EQ(regions[0].width, 6u);
	EXPECT_EQ(regions[0].height, 2u);
	EXPECT_EQ(regions[1].x, 100u);
	EXPECT_EQ(regions[1].y, 100u);
	EXPECT_EQ(regions[1].width, 4u);
	EXPECT_EQ(regions[1].height, 4u);

	cfg.maxRectsPerSubresource = 1;
	acc.Reset(cfg);
	ASSERT_TRUE(acc.Mark_Rect(0, 1, 2, 3, 4));
	ASSERT_TRUE(acc.Mark_Rect(0, 20, 30, 5, 6));
	const std::vector<TextureRegion> single = acc.Regions();
	ASSERT_EQ(single.size(), 1u);
	EXPECT_EQ(single[0].x, 1u);
	EXPECT_EQ(single[0].y, 2u);
	EXPECT_EQ(single[0].width, 24u);
	EXPECT_EQ(single[0].height, 34u);
}

TEST(RenderTextureDirtyRectTest, AlignsBlockCompressedRectanglesAndHandlesOddMipEdges)
{
	TextureDesc bcDesc;
	bcDesc.kind = TextureKind::Texture2D;
	bcDesc.format = PixelFormat::BC3;
	bcDesc.width = 15;
	bcDesc.height = 13;
	bcDesc.levels = 4;

	DirtyRectAccumulator acc = DirtyRectAccumulator::From_Texture_Desc(bcDesc, 4);
	ASSERT_TRUE(acc.Is_Valid());

	ASSERT_TRUE(acc.Mark_Rect(0, 1, 2, 2, 2));
	ASSERT_TRUE(acc.Mark_Rect(0, 13, 11, 2, 2));
	ASSERT_TRUE(acc.Mark_Rect(1, 5, 4, 2, 2));
	ASSERT_TRUE(acc.Mark_Rect(3, 0, 0, 1, 1));

	const std::vector<TextureRegion> regions = acc.Regions();
	ASSERT_EQ(regions.size(), 4u);

	for (const TextureRegion &r : regions)
	{
		const std::uint32_t lw = Mip_Extent(bcDesc.width, r.level);
		const std::uint32_t lh = Mip_Extent(bcDesc.height, r.level);
		EXPECT_TRUE(Is_Valid_Block_Region(r, lw, lh));
	}

	EXPECT_EQ(regions[0].level, 0u);
	EXPECT_EQ(regions[0].x, 0u);
	EXPECT_EQ(regions[0].y, 0u);
	EXPECT_EQ(regions[0].width, 4u);
	EXPECT_EQ(regions[0].height, 4u);

	EXPECT_EQ(regions[1].level, 0u);
	EXPECT_EQ(regions[1].x, 12u);
	EXPECT_EQ(regions[1].y, 8u);
	EXPECT_EQ(regions[1].width, 3u);
	EXPECT_EQ(regions[1].height, 5u);

	EXPECT_EQ(regions[2].level, 1u);
	EXPECT_EQ(regions[2].x, 4u);
	EXPECT_EQ(regions[2].y, 4u);
	EXPECT_EQ(regions[2].width, 3u);
	EXPECT_EQ(regions[2].height, 2u);

	EXPECT_EQ(regions[3].level, 3u);
	EXPECT_EQ(regions[3].x, 0u);
	EXPECT_EQ(regions[3].y, 0u);
	EXPECT_EQ(regions[3].width, 1u);
	EXPECT_EQ(regions[3].height, 1u);

	const SourceSubresourcePitch bcPitches[4] = {{80, 0}, {32, 0}, {16, 0}, {16, 0}};
	std::vector<DirtyUploadRegion> bcUploads;
	ASSERT_TRUE(acc.Build_Upload_Regions(LegacyFormat::DXT5, bcUploads, bcPitches, 4));
	ASSERT_EQ(bcUploads.size(), 4u);
	EXPECT_EQ(bcUploads[0].sourceByteOffset, 0u);
	EXPECT_EQ(bcUploads[0].destinationLayout.totalBytes, 16u);
	EXPECT_EQ(bcUploads[1].sourceByteOffset, 2u * 80u + 3u * 16u);
	EXPECT_EQ(bcUploads[1].destinationLayout.totalBytes, 32u);
	EXPECT_EQ(bcUploads[2].sourceByteOffset, 1u * 32u + 1u * 16u);
	EXPECT_EQ(bcUploads[2].destinationLayout.totalBytes, 16u);
	EXPECT_EQ(bcUploads[3].sourceByteOffset, 0u);
	EXPECT_EQ(bcUploads[3].destinationLayout.totalBytes, 16u);
}

TEST(RenderTextureDirtyRectTest, BuildsUploadRegionsAndConvertsPaddedR5G6B5SubRect)
{
	constexpr std::uint32_t texW = 10;
	constexpr std::uint32_t texH = 8;
	constexpr std::uint32_t srcPitch = texW * 2 + 4;
	std::vector<std::uint8_t> src(srcPitch * texH, 0x00);

	for (std::uint32_t y = 2; y < 5; ++y)
	{
		for (std::uint32_t x = 3; x < 7; ++x)
		{
			const std::size_t off = y * srcPitch + x * 2;
			src[off + 0] = 0x1F;
			src[off + 1] = 0xF8;
		}
	}

	DirtyRectConfig cfg;
	cfg.width = texW;
	cfg.height = texH;
	cfg.levels = 1;
	DirtyRectAccumulator acc(cfg);
	ASSERT_TRUE(acc.Mark_Rect(0, 3, 2, 2, 3));
	ASSERT_TRUE(acc.Mark_Rect(0, 5, 2, 2, 3));

	const SourceSubresourcePitch pitch{srcPitch, 0};
	std::vector<DirtyUploadRegion> uploads;
	std::string error;
	ASSERT_TRUE(acc.Build_Upload_Regions(LegacyFormat::R5G6B5, uploads, &pitch, 1, false, &error)) << error;
	ASSERT_EQ(uploads.size(), 1u);

	const DirtyUploadRegion &u = uploads[0];
	EXPECT_EQ(u.region.x, 3u);
	EXPECT_EQ(u.region.y, 2u);
	EXPECT_EQ(u.region.width, 4u);
	EXPECT_EQ(u.region.height, 3u);
	EXPECT_EQ(u.sourceByteOffset, 2u * srcPitch + 3u * 2u);
	EXPECT_EQ(u.destinationLayout.rowBytes, 16u);
	EXPECT_EQ(u.destinationLayout.totalBytes, 48u);

	std::vector<std::uint8_t> staging(static_cast<std::size_t>(u.destinationLayout.totalBytes), 0x00);
	ConvertSubresourceDesc conv;
	conv.sourceFormat = LegacyFormat::R5G6B5;
	conv.width = u.region.width;
	conv.height = u.region.height;
	conv.source = src.data() + u.sourceByteOffset;
	conv.sourceRowPitch = srcPitch;
	conv.destination = staging.data();
	ASSERT_TRUE(Convert_Subresource(conv));

	for (std::uint32_t p = 0; p < u.region.width * u.region.height; ++p)
	{
		EXPECT_EQ(staging[p * 4 + 0], 0xFF);
		EXPECT_EQ(staging[p * 4 + 1], 0x00);
		EXPECT_EQ(staging[p * 4 + 2], 0xFF);
		EXPECT_EQ(staging[p * 4 + 3], 0xFF);
	}
}

TEST(RenderTextureDirtyRectTest, ClampsBoundsHandlesCubeVolumeAndRejectsBadInputs)
{
	DirtyRectConfig cubeCfg;
	cubeCfg.kind = TextureKind::Cube;
	cubeCfg.width = 8;
	cubeCfg.height = 8;
	cubeCfg.levels = 2;
	DirtyRectAccumulator cubeAcc(cubeCfg);
	ASSERT_TRUE(cubeAcc.Is_Valid());
	ASSERT_TRUE(cubeAcc.Mark_Rect(0, 6, 6, 10, 10, 4));
	EXPECT_FALSE(cubeAcc.Mark_Rect(0, 0, 0, 2, 2, 6));
	EXPECT_FALSE(cubeAcc.Mark_Rect(2, 0, 0, 1, 1, 0));
	EXPECT_FALSE(cubeAcc.Mark_Rect(0, 8, 0, 1, 1, 0));
	EXPECT_FALSE(cubeAcc.Mark_Rect(0, 0, 0, 0, 4, 0));

	const std::vector<TextureRegion> cubeRegions = cubeAcc.Regions();
	ASSERT_EQ(cubeRegions.size(), 1u);
	EXPECT_EQ(cubeRegions[0].slice, 4u);
	EXPECT_EQ(cubeRegions[0].x, 6u);
	EXPECT_EQ(cubeRegions[0].y, 6u);
	EXPECT_EQ(cubeRegions[0].width, 2u);
	EXPECT_EQ(cubeRegions[0].height, 2u);

	cubeAcc.Mark_All();
	EXPECT_EQ(cubeAcc.Region_Count(), 12u);

	DirtyRectConfig volCfg;
	volCfg.kind = TextureKind::Volume;
	volCfg.width = 8;
	volCfg.height = 8;
	volCfg.depth = 4;
	volCfg.levels = 2;
	DirtyRectAccumulator volAcc(volCfg);
	ASSERT_TRUE(volAcc.Mark_Rect(0, 2, 3, 2, 2, 0, 1, 2));
	std::vector<DirtyUploadRegion> volUploads;
	ASSERT_TRUE(volAcc.Build_Upload_Regions(LegacyFormat::A8, volUploads));
	ASSERT_EQ(volUploads.size(), 1u);
	EXPECT_EQ(volUploads[0].sourceByteOffset, 1u * 64u + 3u * 8u + 2u);
	EXPECT_EQ(volUploads[0].region.depth, 2u);

	std::string err;
	EXPECT_FALSE(volAcc.Build_Upload_Regions(LegacyFormat::DXT1, volUploads, nullptr, 0, false, &err));
	EXPECT_FALSE(err.empty());
	EXPECT_FALSE(volAcc.Build_Upload_Regions(LegacyFormat::D24S8, volUploads, nullptr, 0, false, &err));

	const SourceSubresourcePitch tooSmall{4, 0};
	EXPECT_FALSE(volAcc.Build_Upload_Regions(LegacyFormat::A8, volUploads, &tooSmall, 1, false, &err));
}

TEST(RenderTextureDirtyRect, AlignsToBlocksWhenACompressedSourceIsStoredExpanded)
{
	TextureDesc desc;
	desc.format = PixelFormat::BGRA8;
	desc.width = 16;
	desc.height = 16;
	DirtyRectAccumulator plain = DirtyRectAccumulator::From_Texture_Source(desc, LegacyFormat::A8R8G8B8);
	EXPECT_FALSE(plain.Config().blockCompressed);
	DirtyRectAccumulator dirty = DirtyRectAccumulator::From_Texture_Source(desc, LegacyFormat::DXT1);
	ASSERT_TRUE(dirty.Config().blockCompressed);
	ASSERT_TRUE(dirty.Mark_Rect(0, 5, 6, 2, 3));
	const std::vector<TextureRegion> regions = dirty.Drain_Regions();
	ASSERT_EQ(regions.size(), 1u);
	EXPECT_EQ(regions[0].x, 4u);
	EXPECT_EQ(regions[0].y, 4u);
	EXPECT_EQ(regions[0].width, 4u);
	EXPECT_EQ(regions[0].height, 8u);
}
}
