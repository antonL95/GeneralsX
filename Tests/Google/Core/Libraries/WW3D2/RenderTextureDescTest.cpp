#include <gtest/gtest.h>

#include "RenderTextureDesc.h"

#include <string>
#include <vector>

namespace
{
using namespace Render;

Capabilities Make_Metal_Caps()
{
	Capabilities caps;
	caps.backendName = "Metal";
	caps.depth24Stencil8 = false;
	caps.depth32FloatStencil8 = true;
	caps.bcTextures = true;
	caps.maxTextureSize = 16384;
	caps.maxAnisotropy = 16;
	return caps;
}

Capabilities Make_Vulkan_Caps()
{
	Capabilities caps;
	caps.backendName = "Vulkan";
	caps.depth24Stencil8 = true;
	caps.depth32FloatStencil8 = true;
	caps.bcTextures = true;
	caps.maxTextureSize = 8192;
	caps.maxAnisotropy = 16;
	return caps;
}

TEST(RenderTextureDescTest, Plans2DSampledCubeAndVolumeMipChains)
{
	const Capabilities caps = Make_Metal_Caps();
	TexturePlan plan;
	std::string error;

	TextureRequest dxtReq;
	dxtReq.kind = TextureKind::Texture2D;
	dxtReq.width = 16;
	dxtReq.height = 8;
	dxtReq.requestedLevels = 0;
	dxtReq.legacyFormat = LegacyFormat::DXT2;
	dxtReq.role = TextureRole::Sampled;
	dxtReq.label = "test_dxt2";

	ASSERT_TRUE(Build_Texture_Plan(dxtReq, caps, plan, &error)) << error;
	EXPECT_EQ(plan.desc.kind, TextureKind::Texture2D);
	EXPECT_EQ(plan.desc.format, PixelFormat::BC2);
	EXPECT_EQ(plan.desc.levels, 5u);
	EXPECT_TRUE(Has_Usage(plan.desc.usage, TextureUsage::Sampled));
	EXPECT_TRUE(Has_Usage(plan.desc.usage, TextureUsage::CopyDestination));
	EXPECT_FALSE(Has_Usage(plan.desc.usage, TextureUsage::ColorTarget));
	EXPECT_TRUE(plan.premultipliedAlpha);
	EXPECT_TRUE(plan.blockCompressed);
	EXPECT_TRUE(plan.requiresUpload);
	EXPECT_FALSE(plan.cpuWrittenEveryFrame);
	EXPECT_FALSE(plan.requiresCpuConversion);
	ASSERT_EQ(plan.levels.size(), 5u);
	EXPECT_EQ(plan.levels[0].width, 16u);
	EXPECT_EQ(plan.levels[0].height, 8u);
	EXPECT_EQ(plan.levels[0].destinationLayout.totalBytes, 128u);
	EXPECT_EQ(plan.levels[4].width, 1u);
	EXPECT_EQ(plan.levels[4].height, 1u);
	EXPECT_EQ(plan.levels[4].destinationLayout.totalBytes, 16u);
	EXPECT_EQ(plan.totalSourceBytes, plan.totalDestinationBytes);

	TextureRequest cubeReq;
	cubeReq.kind = TextureKind::Cube;
	cubeReq.width = 8;
	cubeReq.height = 8;
	cubeReq.requestedLevels = Resolve_Mip_Levels(TextureKind::Cube, 8, 8, 1, MIP_LEVELS_3);
	cubeReq.legacyFormat = LegacyFormat::R5G6B5;
	cubeReq.role = TextureRole::Sampled;
	cubeReq.stagingAlignment = 1;

	ASSERT_TRUE(Build_Texture_Plan(cubeReq, caps, plan, &error)) << error;
	EXPECT_EQ(plan.desc.kind, TextureKind::Cube);
	EXPECT_EQ(plan.desc.format, PixelFormat::BGRX8);
	EXPECT_EQ(plan.desc.depth, 1u);
	EXPECT_EQ(plan.desc.levels, 3u);
	EXPECT_TRUE(plan.requiresCpuConversion);
	ASSERT_EQ(plan.levels.size(), 3u);
	EXPECT_EQ(plan.levels[0].slices, 6u);
	EXPECT_EQ(plan.levels[0].sourceLayout.totalBytes, 8u * 8u * 2u * 6u);
	EXPECT_EQ(plan.levels[0].destinationLayout.totalBytes, 8u * 8u * 4u * 6u);
	EXPECT_EQ(plan.levels[1].stagingOffset, 8u * 8u * 4u * 6u);
	const TextureRegion face3 = Make_Level_Upload_Region(plan.levels[1], 3);
	EXPECT_EQ(face3.level, 1u);
	EXPECT_EQ(face3.slice, 3u);
	EXPECT_EQ(face3.width, 4u);
	EXPECT_EQ(face3.height, 4u);
	EXPECT_EQ(face3.depth, 1u);

	TextureRequest volReq;
	volReq.kind = TextureKind::Volume;
	volReq.width = 32;
	volReq.height = 32;
	volReq.depth = 32;
	volReq.requestedLevels = 1;
	volReq.legacyFormat = LegacyFormat::X8R8G8B8;
	volReq.role = TextureRole::Sampled;

	ASSERT_TRUE(Build_Texture_Plan(volReq, caps, plan, &error)) << error;
	EXPECT_EQ(plan.desc.kind, TextureKind::Volume);
	EXPECT_EQ(plan.desc.format, PixelFormat::BGRX8);
	EXPECT_EQ(plan.desc.depth, 32u);
	EXPECT_EQ(plan.desc.levels, 1u);
	EXPECT_TRUE(plan.requiresCpuConversion);
	EXPECT_EQ(plan.levels[0].depth, 32u);
	EXPECT_EQ(plan.levels[0].slices, 1u);
	EXPECT_EQ(plan.levels[0].destinationLayout.totalBytes, 32u * 32u * 32u * 4u);
}

TEST(RenderTextureDescTest, PlansCpuDynamicRenderTargetAndDepthTargets)
{
	const Capabilities metalCaps = Make_Metal_Caps();
	const Capabilities vulkanCaps = Make_Vulkan_Caps();
	TexturePlan plan;
	std::string error;

	TextureRequest dynamicReq;
	dynamicReq.kind = TextureKind::Texture2D;
	dynamicReq.width = 128;
	dynamicReq.height = 128;
	dynamicReq.requestedLevels = 1;
	dynamicReq.legacyFormat = LegacyFormat::R5G6B5;
	dynamicReq.role = TextureRole::CpuDynamic;
	dynamicReq.hasColorKey = true;

	ASSERT_TRUE(Build_Texture_Plan(dynamicReq, metalCaps, plan, &error)) << error;
	EXPECT_EQ(plan.desc.format, PixelFormat::BGRA8);
	EXPECT_TRUE(plan.requiresUpload);
	EXPECT_TRUE(plan.cpuWrittenEveryFrame);
	EXPECT_TRUE(plan.requiresCpuConversion);
	EXPECT_TRUE(Has_Usage(plan.desc.usage, TextureUsage::Sampled));
	EXPECT_TRUE(Has_Usage(plan.desc.usage, TextureUsage::CopyDestination));

	TextureRequest rtReq;
	rtReq.kind = TextureKind::Texture2D;
	rtReq.width = 640;
	rtReq.height = 480;
	rtReq.requestedLevels = 1;
	rtReq.legacyFormat = LegacyFormat::R32Float;
	rtReq.role = TextureRole::RenderTarget;
	rtReq.sampled = true;
	rtReq.copySource = true;

	ASSERT_TRUE(Build_Texture_Plan(rtReq, metalCaps, plan, &error)) << error;
	EXPECT_EQ(plan.desc.format, PixelFormat::R32Float);
	EXPECT_TRUE(Has_Usage(plan.desc.usage, TextureUsage::ColorTarget));
	EXPECT_TRUE(Has_Usage(plan.desc.usage, TextureUsage::Sampled));
	EXPECT_TRUE(Has_Usage(plan.desc.usage, TextureUsage::CopySource));
	EXPECT_FALSE(Has_Usage(plan.desc.usage, TextureUsage::CopyDestination));
	EXPECT_FALSE(plan.requiresUpload);
	EXPECT_FALSE(plan.cpuWrittenEveryFrame);
	EXPECT_EQ(plan.totalStagingBytes, 0u);
	EXPECT_EQ(plan.levels[0].destinationLayout.totalBytes, 640u * 480u * 4u);

	TextureRequest depthReq;
	depthReq.kind = TextureKind::Texture2D;
	depthReq.width = 1024;
	depthReq.height = 768;
	depthReq.requestedLevels = 1;
	depthReq.legacyFormat = LegacyFormat::D24S8;
	depthReq.role = TextureRole::DepthTarget;
	depthReq.sampled = false;

	ASSERT_TRUE(Build_Texture_Plan(depthReq, metalCaps, plan, &error)) << error;
	EXPECT_EQ(plan.desc.format, PixelFormat::Depth32FloatStencil8);
	EXPECT_TRUE(plan.depthFormat);
	EXPECT_TRUE(Has_Usage(plan.desc.usage, TextureUsage::DepthTarget));
	EXPECT_FALSE(Has_Usage(plan.desc.usage, TextureUsage::Sampled));
	EXPECT_FALSE(plan.requiresUpload);

	ASSERT_TRUE(Build_Texture_Plan(depthReq, vulkanCaps, plan, &error)) << error;
	EXPECT_EQ(plan.desc.format, PixelFormat::Depth24Stencil8);
}

TEST(RenderTextureDescTest, IntegratesWithConvertMipChainUsingStagingOffsets)
{
	const Capabilities caps = Make_Metal_Caps();
	TextureRequest req;
	req.kind = TextureKind::Texture2D;
	req.width = 5;
	req.height = 3;
	req.requestedLevels = 0;
	req.legacyFormat = LegacyFormat::L8;
	req.role = TextureRole::Sampled;
	req.stagingAlignment = 16;

	TexturePlan plan;
	ASSERT_TRUE(Build_Texture_Plan(req, caps, plan));
	ASSERT_EQ(plan.levels.size(), 3u);
	EXPECT_EQ(plan.levels[0].stagingOffset % 16u, 0u);
	EXPECT_EQ(plan.levels[1].stagingOffset % 16u, 0u);
	EXPECT_EQ(plan.levels[2].stagingOffset % 16u, 0u);

	std::vector<std::vector<std::uint8_t>> srcBuffers(plan.levels.size());
	std::vector<std::uint8_t> staging(static_cast<std::size_t>(plan.totalStagingBytes), 0x00);
	std::vector<MipLevelData> mipData(plan.levels.size());

	for (std::size_t i = 0; i < plan.levels.size(); ++i)
	{
		srcBuffers[i].assign(static_cast<std::size_t>(plan.levels[i].sourceLayout.totalBytes),
			static_cast<std::uint8_t>(0x20 + i * 0x10));
		mipData[i].source = srcBuffers[i].data();
		mipData[i].destination = staging.data() + plan.levels[i].stagingOffset;
	}

	const ConvertMipChainDesc chain = Make_Mip_Chain_Desc(plan, mipData.data(), ConvertOptions{});
	ASSERT_TRUE(Convert_Mip_Chain(chain));
	EXPECT_EQ(staging[plan.levels[0].stagingOffset + 0], 0x20);
	EXPECT_EQ(staging[plan.levels[0].stagingOffset + 3], 0xFF);
	EXPECT_EQ(staging[plan.levels[1].stagingOffset + 0], 0x30);
	EXPECT_EQ(staging[plan.levels[2].stagingOffset + 0], 0x40);
}

TEST(RenderTextureDescTest, RejectsInvalidCombinationsAndMissingCapabilities)
{
	const Capabilities caps = Make_Metal_Caps();
	TexturePlan plan;
	std::string error;

	TextureRequest req;
	req.width = 4;
	req.height = 4;
	req.legacyFormat = LegacyFormat::Unknown;
	EXPECT_FALSE(Build_Texture_Plan(req, caps, plan, &error));
	EXPECT_FALSE(error.empty());

	req.legacyFormat = LegacyFormat::DXT1;
	Capabilities noBcCaps = caps;
	noBcCaps.bcTextures = false;
	EXPECT_FALSE(Build_Texture_Plan(req, noBcCaps, plan, &error));

	req.role = TextureRole::RenderTarget;
	EXPECT_FALSE(Build_Texture_Plan(req, caps, plan, &error));

	req.legacyFormat = LegacyFormat::D16;
	req.role = TextureRole::Sampled;
	EXPECT_FALSE(Build_Texture_Plan(req, caps, plan, &error));

	req.legacyFormat = LegacyFormat::A8R8G8B8;
	req.role = TextureRole::DepthTarget;
	EXPECT_FALSE(Build_Texture_Plan(req, caps, plan, &error));

	req.legacyFormat = LegacyFormat::A8R8G8B8;
	req.role = TextureRole::Sampled;
	req.kind = TextureKind::Cube;
	req.width = 8;
	req.height = 4;
	EXPECT_FALSE(Build_Texture_Plan(req, caps, plan, &error));

	req.kind = TextureKind::Texture2D;
	req.width = 32768;
	req.height = 4;
	EXPECT_FALSE(Build_Texture_Plan(req, caps, plan, &error));

	req.width = 64;
	req.height = 64;
	req.role = TextureRole::RenderTarget;
	req.samples = 4;
	req.requestedLevels = 2;
	EXPECT_FALSE(Build_Texture_Plan(req, caps, plan, &error));

	req.requestedLevels = 0;
	ASSERT_TRUE(Build_Texture_Plan(req, caps, plan, &error));
	EXPECT_EQ(plan.desc.levels, 1u);
	EXPECT_EQ(plan.desc.samples, 4u);
}

TEST(RenderTextureDesc, Packed16KeepsSixteenBitTexelsWhenTheDeviceCan)
{
	for (const LegacyFormat format : {LegacyFormat::A1R5G5B5, LegacyFormat::X1R5G5B5, LegacyFormat::R5G6B5})
	{
		TextureRequest req;
		req.width = 256;
		req.height = 128;
		req.requestedLevels = 3;
		req.legacyFormat = format;
		req.role = TextureRole::Sampled;
		Capabilities caps = Make_Metal_Caps();
		TexturePlan expanded;
		std::string error;
		ASSERT_TRUE(Build_Texture_Plan(req, caps, expanded, &error)) << error;
		EXPECT_EQ(expanded.totalDestinationBytes, expanded.totalSourceBytes * 2);
		caps.packed16 = true;
		TexturePlan packed;
		ASSERT_TRUE(Build_Texture_Plan(req, caps, packed, &error)) << error;
		EXPECT_EQ(packed.totalDestinationBytes, packed.totalSourceBytes);
		EXPECT_FALSE(packed.requiresCpuConversion);
		const PixelFormat expected = format == LegacyFormat::A1R5G5B5 ? PixelFormat::BGR5A1
			: format == LegacyFormat::X1R5G5B5                         ? PixelFormat::BGR5X1
																		: PixelFormat::B5G6R5;
		EXPECT_EQ(packed.desc.format, expected);
		req.hasColorKey = true;
		TexturePlan keyed;
		ASSERT_TRUE(Build_Texture_Plan(req, caps, keyed, &error)) << error;
		EXPECT_EQ(keyed.desc.format, PixelFormat::BGRA8);
	}
}
}
