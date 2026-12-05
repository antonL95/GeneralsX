#include "LayerVideoFrame.h"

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

void ReadVideoPixels(Device &device, TextureId texture, const TextureRegion &region, std::span<Pixel> pixels)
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

TEST(RenderLayerVideo, ConvertsPitchedFramesAndUpdatesTheSameTexture)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerVideoFrame video(*device);
	constexpr std::array<std::uint8_t, 8> rgb{240, 32, 16, 0xee, 0xdd, 12, 72, 200};
	ASSERT_TRUE(video.Publish(VideoPixelFormat::Rgb24, 1, 2, 2, 2, 5, rgb));
	std::array<Pixel, 4> pixels{};
	EXPECT_FALSE(video.Texture());
	ASSERT_TRUE(video.Prepare_Before_Overlay(error)) << error;
	EXPECT_EQ(video.Visible_UV(), (std::array<float, 2>{0.5f, 1.0f}));
	const TextureId first = video.Texture();
	ASSERT_TRUE(first && video.Sampler());
	ReadVideoPixels(*device, first, {.width = 2, .height = 2}, pixels);
	EXPECT_EQ(pixels, (std::array<Pixel, 4>{{{16, 32, 240, 255}, {}, {200, 72, 12, 255}, {}}}));

	constexpr std::array<std::uint8_t, 6> rgb565{0x00, 0xf8, 0x1f, 0x00, 0xe0, 0x07};
	ASSERT_TRUE(video.Publish(VideoPixelFormat::R5G6B5, 1, 2, 2, 2, 4, rgb565));
	EXPECT_FALSE(video.Texture());
	EXPECT_FALSE(video.Publish(VideoPixelFormat::R5G6B5, 1, 2, 2, 2, 4, std::span(rgb565).first(5)));
	ASSERT_TRUE(video.Prepare_Before_Overlay(error)) << error;
	EXPECT_EQ(video.Texture().value, first.value);
	ReadVideoPixels(*device, video.Texture(), {.width = 2, .height = 2}, pixels);
	EXPECT_EQ(pixels, (std::array<Pixel, 4>{{{0, 0, 255, 255}, {}, {0, 255, 0, 255}, {}}}));

	constexpr std::array<std::uint8_t, 4> rgb555{0xe0, 0x03, 0x1f, 0x80};
	ASSERT_TRUE(video.Publish(VideoPixelFormat::X1R5G5B5, 2, 1, 2, 1, 4, rgb555));
	ASSERT_TRUE(video.Prepare_Before_Overlay(error)) << error;
	ReadVideoPixels(*device, video.Texture(), {.width = 2, .height = 1}, std::span(pixels).first(2));
	EXPECT_EQ(pixels[0], (Pixel{0, 255, 0, 255}));
	EXPECT_EQ(pixels[1], (Pixel{255, 0, 0, 255}));

	constexpr std::array<std::uint8_t, 4> bgrx{11, 22, 33, 0};
	ASSERT_TRUE(video.Publish(VideoPixelFormat::Bgrx, 1, 1, 2, 1, 4, bgrx));
	ASSERT_TRUE(video.Prepare_Before_Overlay(error)) << error;
	ReadVideoPixels(*device, video.Texture(), {.width = 2, .height = 1}, std::span(pixels).first(2));
	EXPECT_EQ(pixels[0], (Pixel{11, 22, 33, 255}));
	EXPECT_EQ(pixels[1], Pixel{});
}

#if __has_include("LayerUiBatch.h")
TEST(RenderLayerVideo, CompositesAlphaAndCropsAcrossFrameReplacement)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerVideoFrame video(*device);
	constexpr std::array<std::uint8_t, 16> bgra{0, 0, 240, 85, 200, 0, 0, 255, 0, 200, 0, 255, 0, 0, 0, 0};
	ASSERT_TRUE(video.Publish(VideoPixelFormat::Bgra, 2, 2, 4, 4, 8, bgra));
	constexpr std::uint32_t size = 4;
	TextureDesc desc;
	desc.width = desc.height = size;
	desc.format = PixelFormat::BGRA8;
	desc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const auto target = device->Create_Texture(desc);
	ASSERT_TRUE(target);
	const auto vertex = [](float x, float y, float u, float v) {
		return LayerUiVertex{{2 * (x - ViewportPixelCenterShift) / size - 1, 1 - 2 * (y - ViewportPixelCenterShift) / size, 0},
			{u, v}, 0xffffffffu};
	};
	LayerUiBatchPass renderer(*device, desc.format);
	using Overlay = std::array<Pixel, size * size>;
	const auto draw = [&](float right, Overlay &pixels) {
		ASSERT_TRUE(video.Prepare_Before_Overlay(error)) << error;
		const auto uv = video.Visible_UV();
		LayerUiBatch batch;
		batch.vertices = {vertex(1, 1, 0, 0), vertex(right, 1, uv[0], 0),
			vertex(1, 3, 0, uv[1]), vertex(right, 3, uv[0], uv[1])};
		batch.indices = {0, 1, 2, 1, 3, 2};
		batch.resolvePreparedTexture = [&video] { return video.Texture(); };
		batch.sampler = video.Sampler();
		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = target;
		pass.color[0].load = LoadAction::Clear;
		pass.color[0].clearColor[2] = 90.0f / 255.0f;
		pass.color[0].clearColor[3] = 1;
		device->Begin_Pass(pass);
		const bool drawn = renderer.Draw(batch, size, size, error);
		device->End_Pass();
		device->End_Frame();
		ASSERT_TRUE(drawn) << error;
		ASSERT_NO_FATAL_FAILURE(ReadVideoPixels(*device, target, {.width = size, .height = size}, pixels));
	};
	Overlay pixels{};
	ASSERT_NO_FATAL_FAILURE(draw(3, pixels));
	EXPECT_EQ(pixels[5][0], 60);
	EXPECT_EQ(pixels[5][2], 80);
	EXPECT_EQ(pixels[6][0], 200);
	EXPECT_EQ(pixels[9][1], 200);
	EXPECT_EQ(pixels[10][0], 90);
	EXPECT_EQ(pixels[0][0], 90);

	const auto allocated = video.Texture();
	ASSERT_TRUE(allocated);
	const auto background = pixels[0];
	constexpr std::array<std::uint8_t, 12> replacement{0, 0, 120, 85, 0xca, 0xfe, 0xba, 0xbe, 0, 180, 0, 255};
	ASSERT_TRUE(video.Publish(VideoPixelFormat::Bgra, 1, 2, 4, 4, 8, replacement));
	EXPECT_FALSE(video.Texture());
	ASSERT_NO_FATAL_FAILURE(draw(2, pixels));
	EXPECT_EQ(video.Texture().value, allocated.value);
	EXPECT_EQ(pixels[5][0], 60);
	EXPECT_EQ(pixels[5][1], 0);
	EXPECT_EQ(pixels[5][2], 40);
	EXPECT_EQ(pixels[9], (Pixel{0, 180, 0, 255}));
	for (std::size_t i = 0; i < pixels.size(); ++i)
	{
		if (i != 5 && i != 9)
			EXPECT_EQ(pixels[i], background) << i;
	}
	device->Release_Texture(target);
}
#endif

}
