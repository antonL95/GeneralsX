#include "LayerRadarTextures.h"

#if __has_include("LayerUiBatch.h")
#include "LayerUiBatch.h"
#endif

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <thread>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{

using namespace Render;
using namespace RetailFX;
using Pixel = std::array<std::uint8_t, 4>;

void ReadRadarPixels(Device &device, TextureId texture, const TextureRegion &region, std::span<Pixel> pixels)
{
	const auto read = device.Read_Texture(texture, region);
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(read))
	{
		ASSERT_LT(std::chrono::steady_clock::now(), deadline);
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	ASSERT_TRUE(device.Take_Readback(read, pixels.data(), region.width * sizeof(Pixel)));
}

TEST(RenderLayerRadar, UpdatesShroudWithoutTouchingItsNeighbors)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerRadarTextures radar(*device);
	ASSERT_TRUE(radar.Configure(RadarLayer::Objects, 3, 2, LegacyFormat::A8R8G8B8));
	ASSERT_TRUE(radar.Configure(RadarLayer::Shroud, 3, 2, LegacyFormat::A4R4G4B4));
	constexpr std::array<std::uint8_t, 14> shroud{0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xad, 0xbe,
		0xff, 0xff, 0x00, 0xf0, 0xff, 0xff};
	ASSERT_TRUE(radar.Write(RadarLayer::Shroud, {.width = 3, .height = 2}, 8, shroud));
	ASSERT_TRUE(radar.Prepare_Before_Overlay(false, RadarShroud::Multiply, error)) << error;
	const auto original = radar.Texture(RadarLayer::Shroud);
	ASSERT_TRUE(original);
	std::array<Pixel, 6> pixels{};
	constexpr Pixel clear{255, 255, 255, 255};
	constexpr Pixel dark{0, 0, 0, 255};
	ReadRadarPixels(*device, original, {.width = 3, .height = 2}, pixels);
	EXPECT_EQ(pixels, (std::array<Pixel, 6>{clear, clear, clear, clear, dark, clear}));

	constexpr std::array<std::uint8_t, 2> newValue{0x53, 0xf7};
	ASSERT_TRUE(radar.Write(RadarLayer::Shroud, {.x = 2, .y = 1, .width = 1, .height = 1}, 2, newValue));
	EXPECT_FALSE(radar.Texture(RadarLayer::Shroud));
	ASSERT_TRUE(radar.Prepare_Before_Overlay(false, RadarShroud::Multiply, error)) << error;
	EXPECT_EQ(radar.Texture(RadarLayer::Shroud).value, original.value);
	ReadRadarPixels(*device, original, {.width = 3, .height = 2}, pixels);
	EXPECT_EQ(pixels, (std::array<Pixel, 6>{clear, clear, clear, clear, dark, Pixel{51, 85, 119, 255}}));
}

#if __has_include("LayerUiBatch.h")
TEST(RenderLayerRadar, CompositesGeneratedAndAuthoredTerrain)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerRadarTextures radar(*device);
	ASSERT_TRUE(radar.Configure(RadarLayer::Objects, 2, 2, LegacyFormat::A8R8G8B8));
	ASSERT_TRUE(radar.Configure(RadarLayer::Shroud, 2, 2, LegacyFormat::A4R4G4B4));
	constexpr std::array<std::uint8_t, 16> objects{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 85, 0, 0, 0, 0};
	constexpr std::array<std::uint8_t, 8> shroud{0xff, 0xff, 0xff, 0xff, 0x33, 0xf3, 0xff, 0xff};
	ASSERT_TRUE(radar.Write(RadarLayer::Objects, {.width = 2, .height = 2}, 8, objects));
	ASSERT_TRUE(radar.Write(RadarLayer::Shroud, {.width = 2, .height = 2}, 4, shroud));

	TextureDesc artDesc;
	artDesc.width = artDesc.height = 2;
	artDesc.format = PixelFormat::BGRA8;
	const auto art = device->Create_Texture(artDesc);
	ASSERT_TRUE(art);
	SamplerDesc artSampling;
	artSampling.addressU = artSampling.addressV = AddressMode::Clamp;
	artSampling.minFilter = artSampling.magFilter = Filter::Linear;
	const auto artSampler = device->Create_Sampler(artSampling);
	ASSERT_TRUE(artSampler);
	constexpr std::array<Pixel, 4> artPixels{{{255, 0, 0, 255}, {0, 0, 255, 255}, {0, 255, 0, 255}, {255, 255, 0, 255}}};
	device->Upload_Texture(art, {.width = 2, .height = 2}, artPixels.data(), 8, 0);

	constexpr std::uint32_t size = 4;
	TextureDesc desc;
	desc.width = desc.height = size;
	desc.format = PixelFormat::BGRA8;
	desc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const auto target = device->Create_Texture(desc);
	ASSERT_TRUE(target);
	LayerUiBatchPass renderer(*device, desc.format);
	const auto render = [&](TextureId mapArt) {
		ASSERT_TRUE(radar.Prepare_Before_Overlay(!mapArt, RadarShroud::Multiply, error)) << error;
		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = target;
		pass.color[0].load = LoadAction::Clear;
		pass.color[0].clearColor[2] = 1;
		pass.color[0].clearColor[3] = 1;
		device->Begin_Pass(pass);
		std::size_t draws = 0;
		const bool drawn = radar.Draw_Images(mapArt, artSampler, RadarShroud::Multiply, [&](const RadarImage &image) {
			++draws;
			const auto vertex = [&](float x, float y, float u, float v) {
				return LayerUiVertex{{2 * (x - ViewportPixelCenterShift) / size - 1, 1 - 2 * (y - ViewportPixelCenterShift) / size, 0},
					{u, image.flipV ? 1 - v : v}, 0xffffffffu};
			};
			LayerUiBatch batch;
			batch.vertices = {vertex(1, 1, 0, 0), vertex(3, 1, 1, 0),
				vertex(1, 3, 0, 1), vertex(2.2f, 3, 0.6f, 1)};
			batch.indices = {0, 1, 2, 1, 3, 2};
			batch.resolvePreparedTexture = [&image] { return image.texture; };
			batch.sampler = image.sampler;
			batch.blend = image.multiply ? LayerUiBlend::Multiply : LayerUiBlend::Alpha;
			return renderer.Draw(batch, size, size, error);
		});
		device->End_Pass();
		device->End_Frame();
		ASSERT_TRUE(drawn) << error;
		EXPECT_EQ(draws, 3u);
		std::array<Pixel, 16> pixels{};
		ReadRadarPixels(*device, target, {.width = size, .height = size}, pixels);
		EXPECT_EQ(pixels[5][0], 34);
		EXPECT_EQ(pixels[5][1], 0);
		EXPECT_EQ(pixels[5][2], 17);
		EXPECT_EQ(pixels[6][2], 255);
		EXPECT_EQ(pixels[9][1], 255);
		EXPECT_EQ(pixels[10], (Pixel{255, 0, 0, 255}));
		EXPECT_EQ(pixels[0], (Pixel{255, 0, 0, 255}));
	};
	for (const auto format : {LegacyFormat::R5G6B5, LegacyFormat::X1R5G5B5})
	{
		const auto green = std::uint8_t(format == LegacyFormat::R5G6B5 ? 7 : 3);
		const auto red = std::uint8_t(format == LegacyFormat::R5G6B5 ? 0xf8 : 0x7c);
		const std::array<std::uint8_t, 8> terrain{0xe0, green, 0xff, green, 0x1f, 0, 0, red};
		ASSERT_TRUE(radar.Configure(RadarLayer::Terrain, 2, 2, format));
		ASSERT_TRUE(radar.Write(RadarLayer::Terrain, {.width = 2, .height = 2}, 4, terrain));
		render({});
	}
	render(art);
	device->Release_Texture(art);
	device->Release_Texture(target);
}
#endif

}
