#include "W3DDevice/GameClient/W3DLayerTerrainDraw.h"

#include "RenderDevice.h"
#include "RenderTextureConvert.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;

std::uint16_t Pack_A1R5G5B5(std::uint8_t r8, std::uint8_t g8, std::uint8_t b8, bool opaque)
{
	const std::uint16_t a = opaque ? 0x8000u : 0x0000u;
	return static_cast<std::uint16_t>(a | ((r8 >> 3) << 10) | ((g8 >> 3) << 5) | (b8 >> 3));
}

std::vector<std::uint8_t> Read_Texture_Sync(Device &device, TextureId texture, std::uint32_t width,
	std::uint32_t height, std::uint32_t rowBytes, std::uint32_t level = 0)
{
	TextureRegion region;
	region.level = level;
	region.width = width;
	region.height = height;
	std::vector<std::uint8_t> pixels(static_cast<std::size_t>(rowBytes) * height);
	const ReadbackId readback = device.Read_Texture(texture, region);
	EXPECT_TRUE(readback);
	if (!readback)
		return {};
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(readback))
	{
		if (std::chrono::steady_clock::now() > end)
		{
			ADD_FAILURE() << "readback timed out";
			return {};
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	EXPECT_TRUE(device.Take_Readback(readback, pixels.data(), rowBytes));
	return pixels;
}

TextureId Make_Color_Target(Device &device, std::uint32_t width, std::uint32_t height, const char *label)
{
	TextureDesc desc;
	desc.format = PixelFormat::BGRA8;
	desc.width = width;
	desc.height = height;
	desc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource | TextureUsage::Sampled;
	desc.label = label;
	return device.Create_Texture(desc);
}

std::vector<std::uint16_t> Build_Bordered_Terrain_Atlas()
{
	constexpr std::uint32_t width = 32;
	constexpr std::uint32_t height = 32;
	std::vector<std::uint16_t> pixels(width * height, Pack_A1R5G5B5(0, 0, 0, true));

	for (std::uint32_t y = 4; y < 12; ++y)
		for (std::uint32_t x = 4; x < 12; ++x)
		{
			const std::uint8_t r = static_cast<std::uint8_t>(40 + (x - 4) * 28);
			const std::uint8_t g = static_cast<std::uint8_t>(200 - (y - 4) * 20);
			const std::uint8_t b = 48;
			pixels[y * width + x] = Pack_A1R5G5B5(r, g, b, true);
		}

	for (std::uint32_t y = 4; y < 12; ++y)
	{
		std::memcpy(&pixels[y * width + 0], &pixels[y * width + 8], 4 * sizeof(std::uint16_t));
		std::memcpy(&pixels[y * width + 12], &pixels[y * width + 4], 4 * sizeof(std::uint16_t));
	}
	for (std::uint32_t j = 0; j < 4; ++j)
	{
		std::memcpy(&pixels[j * width + 0], &pixels[(j + 8) * width + 0], 16 * sizeof(std::uint16_t));
		std::memcpy(&pixels[(12 + j) * width + 0], &pixels[(4 + j) * width + 0], 16 * sizeof(std::uint16_t));
	}

	for (std::uint32_t y = 0; y < 16; ++y)
		for (std::uint32_t x = 16; x < 32; ++x)
			pixels[y * width + x] = Pack_A1R5G5B5(48, 128, 224, true);

	for (std::uint32_t y = 16; y < 32; ++y)
		for (std::uint32_t x = 0; x < 16; ++x)
			pixels[y * width + x] = Pack_A1R5G5B5(240, 160, 80, false);

	for (std::uint32_t y = 16; y < 32; ++y)
		for (std::uint32_t x = 16; x < 32; ++x)
			pixels[y * width + x] = Pack_A1R5G5B5(216, 200, 144, true);

	return pixels;
}

std::vector<std::uint8_t> Render_Atlas_Region(Device &device, W3DLayerTerrainDraw &drawer, TextureId target,
	std::uint32_t targetSize, TextureId atlas, const SamplerDesc &sampler, float minU, float minV, float maxU, float maxV)
{
	TargetFormats formats;
	formats.color[0] = PixelFormat::BGRA8;
	formats.colorCount = 1;
	const Viewport viewport{0.0f, 0.0f, static_cast<float>(targetSize), static_cast<float>(targetSize), 0.0f, 1.0f};
	const ScissorRect scissor{0, 0, targetSize, targetSize};

	device.Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::Store;
	pass.color[0].clearColor[0] = 0.0f;
	pass.color[0].clearColor[1] = 0.0f;
	pass.color[0].clearColor[2] = 0.0f;
	pass.color[0].clearColor[3] = 0.0f;
	pass.label = "terrain atlas look check";
	device.Begin_Pass(pass);
	drawer.Begin(formats, viewport, scissor);
	std::string error;
	EXPECT_TRUE(drawer.Draw_Atlas_Sample(atlas, sampler, minU, minV, maxU, maxV, &error)) << error;
	drawer.End();
	device.End_Pass();
	device.End_Frame();
	return Read_Texture_Sync(device, target, targetSize, targetSize, targetSize * 4u);
}

TEST(RenderTerrain, AtlasPacked16MultiMipMatchesReference)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	ASSERT_TRUE(device->Caps().packed16);

	const std::vector<std::uint16_t> level0 = Build_Bordered_Terrain_Atlas();
	std::vector<std::uint16_t> expectedMip1(16 * 16);
	std::vector<std::uint16_t> expectedMip2(8 * 8);
	Box_Filter_A1R5G5B5_Mip(level0.data(), 32, 32, expectedMip1.data());
	Box_Filter_A1R5G5B5_Mip(expectedMip1.data(), 16, 16, expectedMip2.data());

	const W3DLayerTerrainAtlas packed = Create_Terrain_Atlas(*device, 32, 32, 3, level0.data(), true, &error);
	ASSERT_TRUE(packed.texture) << error;
	EXPECT_EQ(packed.format, PixelFormat::BGR5A1);
	EXPECT_EQ(packed.levels, 3u);
	EXPECT_EQ(packed.totalBytes, (32u * 32u + 16u * 16u + 8u * 8u) * 2u);

	const W3DLayerTerrainAtlas expanded = Create_Terrain_Atlas(*device, 32, 32, 3, level0.data(), false, &error);
	ASSERT_TRUE(expanded.texture) << error;
	EXPECT_EQ(expanded.format, PixelFormat::BGRA8);
	EXPECT_EQ(expanded.levels, 3u);
	EXPECT_EQ(expanded.totalBytes, (32u * 32u + 16u * 16u + 8u * 8u) * 4u);

	const auto readMip0 = Read_Texture_Sync(*device, packed.texture, 32, 32, 32 * 2, 0);
	const auto readMip1 = Read_Texture_Sync(*device, packed.texture, 16, 16, 16 * 2, 1);
	const auto readMip2 = Read_Texture_Sync(*device, packed.texture, 8, 8, 8 * 2, 2);
	ASSERT_EQ(readMip0.size(), level0.size() * 2);
	ASSERT_EQ(readMip1.size(), expectedMip1.size() * 2);
	ASSERT_EQ(readMip2.size(), expectedMip2.size() * 2);
	EXPECT_EQ(0, std::memcmp(readMip0.data(), level0.data(), readMip0.size()));
	EXPECT_EQ(0, std::memcmp(readMip1.data(), expectedMip1.data(), readMip1.size()));
	EXPECT_EQ(0, std::memcmp(readMip2.data(), expectedMip2.data(), readMip2.size()));

	const TextureId packedTarget = Make_Color_Target(*device, 16, 16, "packed atlas target");
	const TextureId expandedTarget = Make_Color_Target(*device, 16, 16, "expanded atlas target");
	ASSERT_TRUE(packedTarget);
	ASSERT_TRUE(expandedTarget);
	W3DLayerTerrainDraw drawer(*device);

	auto checkMip = [&](std::uint32_t mip, Filter filter, float minU, float minV, float maxU, float maxV) {
		SamplerDesc sampler;
		sampler.addressU = AddressMode::Clamp;
		sampler.addressV = AddressMode::Clamp;
		sampler.minFilter = filter;
		sampler.magFilter = filter;
		sampler.mipFilter = MipFilter::Nearest;
		sampler.minLod = static_cast<float>(mip);
		sampler.maxLod = static_cast<float>(mip);
		const auto actual = Render_Atlas_Region(*device, drawer, packedTarget, 16, packed.texture, sampler, minU, minV, maxU, maxV);
		const auto reference = Render_Atlas_Region(*device, drawer, expandedTarget, 16, expanded.texture, sampler, minU, minV, maxU, maxV);
		EXPECT_EQ(actual.size(), 16u * 16u * 4u);
		EXPECT_EQ(reference.size(), 16u * 16u * 4u);
		if (actual.size() != reference.size())
			return actual;
		for (std::size_t i = 0; i < actual.size(); ++i)
			EXPECT_NEAR(actual[i], reference[i], 2) << "mip=" << mip << " byte=" << i;
		return actual;
	};

	const auto mip0Tile0 = checkMip(0, Filter::Linear, 4.0f / 32.0f, 4.0f / 32.0f, 12.0f / 32.0f, 12.0f / 32.0f);
	EXPECT_GT(mip0Tile0[(0 * 16 + 14) * 4 + 2], mip0Tile0[(0 * 16 + 1) * 4 + 2] + 120);
	EXPECT_EQ(mip0Tile0[(8 * 16 + 8) * 4 + 3], 255u);

	const auto mip1Full = checkMip(1, Filter::Linear, 0.0f, 0.0f, 1.0f, 1.0f);
	EXPECT_GT(mip1Full[(2 * 16 + 12) * 4 + 0], 200u);
	EXPECT_EQ(mip1Full[(2 * 16 + 12) * 4 + 3], 255u);
	EXPECT_EQ(mip1Full[(12 * 16 + 4) * 4 + 3], 0u);
	EXPECT_GT(mip1Full[(12 * 16 + 4) * 4 + 2], 200u);

	const auto mip2Full = checkMip(2, Filter::Nearest, 0.0f, 0.0f, 1.0f, 1.0f);
	EXPECT_GT(mip2Full[(12 * 16 + 12) * 4 + 2], 180u);
	EXPECT_EQ(mip2Full[(12 * 16 + 12) * 4 + 3], 255u);
	EXPECT_EQ(mip2Full[(12 * 16 + 4) * 4 + 3], 0u);

	EXPECT_EQ(drawer.Counts().atlasSampleDraws, 6u);

	device->Release_Texture(packedTarget);
	device->Release_Texture(expandedTarget);
	device->Release_Texture(packed.texture);
	device->Release_Texture(expanded.texture);
}
}
