#include "LayerGlyphPage.h"

#if __has_include("LayerUiBatch.h")
#include "LayerUiBatch.h"
#endif

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{

using namespace Render;
using namespace RetailFX;
using Pixel = std::array<std::uint8_t, 4>;

Pixel Expand_Argb4444(std::uint16_t texel)
{
	return {std::uint8_t((texel & 15u) * 17u), std::uint8_t(((texel >> 4) & 15u) * 17u),
		std::uint8_t(((texel >> 8) & 15u) * 17u), std::uint8_t(((texel >> 12) & 15u) * 17u)};
}

void Read_Pixels(Device &device, TextureId texture, const TextureRegion &region, std::span<Pixel> pixels)
{
	const ReadbackId read = device.Read_Texture(texture, region);
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(read))
	{
		ASSERT_LT(std::chrono::steady_clock::now(), deadline) << "Glyph page readback timed out";
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	ASSERT_TRUE(device.Take_Readback(read, pixels.data(), region.width * sizeof(Pixel)));
}

TEST(RenderLayerGlyphPage, ExpandsPitchedGlyphsAndUpdatesOnlyTheDirtyRegion)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerGlyphPage page(*device);
	ASSERT_TRUE(page.Resize(4, 3));
	constexpr std::array<std::uint8_t, 10> pitched{0xc4, 0x7f, 0x01, 0x20, 0xaa, 0xbb, 0x58, 0xaf, 0x24, 0x00};
	ASSERT_TRUE(page.Write({.x = 1, .y = 1, .width = 2, .height = 2}, pitched, 6));
	EXPECT_FALSE(page.Texture());
	ASSERT_TRUE(page.Prepare_Before_Overlay(error)) << error;
	const auto texture = page.Texture();
	ASSERT_TRUE(texture && page.Sampler());
	std::array<Pixel, 12> original{};
	Read_Pixels(*device, texture, {.width = 4, .height = 3}, original);
	std::array<Pixel, 12> expected{};
	expected[5] = Expand_Argb4444(0x7fc4);
	expected[6] = Expand_Argb4444(0x2001);
	expected[9] = Expand_Argb4444(0xaf58);
	expected[10] = Expand_Argb4444(0x0024);
	EXPECT_EQ(original, expected);

	constexpr std::array<std::uint8_t, 2> replacement{0x5d, 0xe7};
	EXPECT_FALSE(page.Write({.x = 3, .y = 2, .width = 2, .height = 1}, replacement, 2));
	ASSERT_TRUE(page.Write({.x = 2, .y = 1, .width = 1, .height = 1}, replacement, 2));
	EXPECT_FALSE(page.Texture());
	ASSERT_TRUE(page.Prepare_Before_Overlay(error)) << error;
	EXPECT_EQ(page.Texture().value, texture.value);
	Read_Pixels(*device, page.Texture(), {.width = 4, .height = 3}, original);
	expected[6] = Expand_Argb4444(0xe75d);
	EXPECT_EQ(original, expected);
}

#if __has_include("LayerUiBatch.h")
TEST(RenderLayerGlyphPage, DrawsAClippedNearestGlyphWithLegacyCoverage)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerGlyphPage page(*device);
	ASSERT_TRUE(page.Resize(4, 1));
	constexpr std::array<std::uint8_t, 8> glyph{0xff, 0x0f, 0xff, 0x7f, 0xff, 0xbf, 0xff, 0x0f};
	ASSERT_TRUE(page.Write({.width = 4, .height = 1}, glyph, 8));
	ASSERT_TRUE(page.Prepare_Before_Overlay(error)) << error;

	constexpr std::uint32_t size = 8;
	TextureDesc targetDesc;
	targetDesc.width = targetDesc.height = size;
	targetDesc.format = PixelFormat::BGRA8;
	targetDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const TextureId target = device->Create_Texture(targetDesc);
	ASSERT_TRUE(target);
	const auto vertex = [](float x, float y, float u, float v) {
		return LayerUiVertex{{2 * (x - ViewportPixelCenterShift) / size - 1, 1 - 2 * (y - ViewportPixelCenterShift) / size, 0},
			{u, v}, 0xff5a7896u};
	};
	LayerUiBatch batch;
	batch.vertices = {vertex(2, 3, 0.15625f, 0), vertex(6, 3, 0.65625f, 0),
		vertex(2, 5, 0.15625f, 1), vertex(6, 5, 0.65625f, 1)};
	batch.indices = {0, 1, 2, 1, 3, 2};
	batch.resolvePreparedTexture = [&page] { return page.Texture(); };
	batch.sampler = page.Sampler();
	LayerUiBatchPass renderer(*device, targetDesc.format);

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[3] = 1;
	device->Begin_Pass(pass);
	const bool drawn = renderer.Draw(batch, size, size, error);
	device->End_Pass();
	device->End_Frame();
	ASSERT_TRUE(drawn) << error;
	std::array<Pixel, size * size> pixels{};
	Read_Pixels(*device, target, {.width = size, .height = size}, pixels);
	for (std::uint32_t x = 0; x < size; ++x)
	{
		const unsigned coverage = x == 3 || x == 4 ? 7 : x == 5 ? 11 : 0;
		const Pixel &pixel = pixels[3 * size + x];
		EXPECT_EQ(pixel[0], 10u * coverage) << x;
		EXPECT_EQ(pixel[1], 8u * coverage) << x;
		EXPECT_EQ(pixel[2], 6u * coverage) << x;
	}
}
#endif

}
