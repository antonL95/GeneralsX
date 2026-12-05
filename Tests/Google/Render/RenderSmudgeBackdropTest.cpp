#include "SmudgeBackdropPass.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;
using namespace RetailFX;

constexpr std::uint32_t width = 16;
constexpr std::uint32_t height = 8;
constexpr std::uint32_t firstCenter = 3;
constexpr std::uint32_t secondCenter = 11;
constexpr std::uint32_t centerRow = 3;

using Pixel = std::array<std::uint8_t, 4>;
using Chart = std::array<Pixel, width * height>;

SmudgeLayerVertex Vertex(float x, float y, float z, float sampleX, float sampleY, float alpha)
{
	return {{2.0f * (x - 0.5f) / width - 1.0f, 1.0f - 2.0f * (y - 0.5f) / height, z, 1.0f},
		{sampleX / width, sampleY / height}, alpha};
}

SmudgeLayerFan Fan(std::uint32_t x, std::uint32_t y, float depth, std::uint32_t sampleX)
{
	const float centerX = x + 0.5f;
	const float centerY = y + 0.5f;
	const float left = centerX - 2.0f;
	const float right = centerX + 2.0f;
	const float top = centerY - 2.0f;
	const float bottom = centerY + 2.0f;
	return {Vertex(left, top, depth, left, top, 0), Vertex(left, bottom, depth, left, bottom, 0),
		Vertex(right, bottom, depth, right, bottom, 0), Vertex(right, top, depth, right, top, 0),
		Vertex(centerX, centerY, depth, sampleX + 0.5f, centerY, 1)};
}

void Read_Chart(Device &device, TextureId texture, Chart &pixels)
{
	const auto read = device.Read_Texture(texture, {.width = width, .height = height});
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(read))
	{
		ASSERT_LT(std::chrono::steady_clock::now(), deadline) << "Smudge readback timed out";
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	ASSERT_TRUE(device.Take_Readback(read, pixels.data(), width * sizeof(Pixel)));
}

Pixel Opaque(Pixel pixel)
{
	pixel[3] = 255;
	return pixel;
}

class RenderSmudgeBackdrop : public testing::Test
{
protected:
	void SetUp() override
	{
		std::string error;
		auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
		ASSERT_TRUE(device) << error;
		TextureDesc colorDesc;
		colorDesc.width = width;
		colorDesc.height = height;
		colorDesc.format = PixelFormat::BGRA8;
		colorDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource | TextureUsage::CopyDestination;
		const TextureId color = device->Create_Texture(colorDesc);
		TextureDesc depthDesc = colorDesc;
		depthDesc.format = PixelFormat::Depth32Float;
		depthDesc.usage = TextureUsage::DepthTarget;
		const TextureId depth = device->Create_Texture(depthDesc);
		ASSERT_TRUE(color && depth);

		SmudgeBackdropPass smudge(*device);
		const std::array fans{Fan(firstCenter, centerRow, 0.25f, 8), Fan(secondCenter, centerRow, 0.25f, firstCenter),
			Fan(7, 6, 0.75f, secondCenter)};
		for (unsigned frame = 0; frame < 2; ++frame)
		{
			for (std::uint32_t y = 0; y < height; ++y)
				for (std::uint32_t x = 0; x < width; ++x)
					scene[y * width + x] = {std::uint8_t(7 + 11 * x + 17 * frame), std::uint8_t(9 + 17 * y),
						std::uint8_t(x * 3 + y * 5), 77};
			device->Upload_Texture(color, {.width = width, .height = height}, scene.data(), width * sizeof(Pixel), 0);

			device->Begin_Frame();
			PassDesc initial;
			initial.colorCount = 1;
			initial.color[0].texture = color;
			initial.color[0].load = LoadAction::Load;
			initial.depth.texture = depth;
			initial.depth.depthLoad = LoadAction::Clear;
			initial.depth.clearDepth = 0.5f;
			initial.depth.stencilLoad = LoadAction::DontCare;
			device->Begin_Pass(initial);
			device->End_Pass();
			const bool drawn = smudge.Draw_After_Scene(color, colorDesc, depth, depthDesc.format, fans, error);
			device->End_Frame();
			ASSERT_TRUE(drawn) << error;
			ASSERT_EQ(device->Last_Frame_Stats().passes, 2u);
			ASSERT_EQ(device->Last_Frame_Stats().draws, 1u);
		}
		ASSERT_TRUE(smudge.Backdrop());
		ASSERT_NE(smudge.Backdrop().value, color.value);
		Read_Chart(*device, smudge.Backdrop(), backdrop);
		Read_Chart(*device, color, result);
		device->Begin_Frame();
		acceptedAliasedTarget = smudge.Draw_After_Scene(smudge.Backdrop(), colorDesc, depth, depthDesc.format, fans, aliasError);
		device->End_Frame();
		aliasDraws = device->Last_Frame_Stats().draws;
	}

	Chart scene{};
	Chart backdrop{};
	Chart result{};
	bool acceptedAliasedTarget = false;
	unsigned aliasDraws = 0;
	std::string aliasError;
};

TEST_F(RenderSmudgeBackdrop, CapturesTheLatestSceneColor)
{
	EXPECT_EQ(backdrop, scene);
}

TEST_F(RenderSmudgeBackdrop, PreservesColorAndDepthWhenResuming)
{
	EXPECT_EQ(result[0], scene[0]);
	EXPECT_EQ(result[6 * width + 7], scene[6 * width + 7]);
}

TEST_F(RenderSmudgeBackdrop, DisplacesTheCenterAndIgnoresBackdropAlpha)
{
	EXPECT_EQ(result[centerRow * width + firstCenter], Opaque(scene[centerRow * width + 8]));
}

TEST_F(RenderSmudgeBackdrop, LaterFanSamplesTheSnapshotInsteadOfTheSceneTarget)
{
	const auto first = centerRow * width + firstCenter;
	const auto second = centerRow * width + secondCenter;
	ASSERT_NE(result[first], Opaque(scene[first]));
	EXPECT_EQ(result[second], Opaque(scene[first]));
	EXPECT_NE(result[second], result[first]);
}

TEST_F(RenderSmudgeBackdrop, RejectsBindingBackdropAsTheSceneTarget)
{
	EXPECT_FALSE(acceptedAliasedTarget);
	EXPECT_EQ(aliasDraws, 0u);
	EXPECT_EQ(aliasError, "Smudge backdrop must be distinct from scene color");
}
}
