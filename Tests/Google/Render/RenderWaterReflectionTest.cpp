#include "RetailWaterReflectionPass.h"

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

constexpr std::uint32_t size = 8;
constexpr std::uint32_t left = 1;
constexpr std::uint32_t right = 5;
constexpr std::uint32_t top = 3;
constexpr std::uint32_t bottom = 7;

using Pixel = std::array<std::uint8_t, 4>;
using Chart = std::array<Pixel, size * size>;

constexpr Pixel white{255, 255, 255, 255};

constexpr float Clip_Edge(std::uint32_t edge)
{
	return 2.0f * edge / size - 1.0f;
}

class RenderWaterReflection : public testing::Test
{
protected:
	void SetUp() override
	{
		std::string error;
		auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
		ASSERT_TRUE(device) << error;

		Chart sourcePixels{};
		for (std::uint32_t y = 0; y < size; ++y)
			for (std::uint32_t x = 0; x < size; ++x)
				sourcePixels[y * size + x] = {std::uint8_t(19 + 8 * x), std::uint8_t(7 + 16 * y),
					std::uint8_t(11 + 4 * x + 8 * y), 191};

		TextureDesc sourceDesc;
		sourceDesc.format = PixelFormat::BGRA8;
		sourceDesc.width = sourceDesc.height = size;
		const TextureId source = device->Create_Texture(sourceDesc);
		ASSERT_TRUE(source);
		const TextureRegion region{.width = size, .height = size};
		device->Upload_Texture(source, region, sourcePixels.data(), size * sizeof(Pixel), 0);

		RetailFX::RetailWaterReflectionPass reflection(*device);
		device->Begin_Frame();
		const TextureId reflected = reflection.Draw(source, size, size,
			{Clip_Edge(left), Clip_Edge(top), Clip_Edge(right), Clip_Edge(bottom)}, error);
		device->End_Frame();
		ASSERT_TRUE(reflected) << error;
		ASSERT_EQ(device->Last_Frame_Stats().draws, 1u);

		const ReadbackId read = device->Read_Texture(reflected, region);
		ASSERT_TRUE(read);
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (!device->Readback_Ready(read))
		{
			ASSERT_LT(std::chrono::steady_clock::now(), deadline) << "Reflection readback timed out";
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		ASSERT_TRUE(device->Take_Readback(read, m_pixels.data(), size * sizeof(Pixel)));
	}

	const Pixel &At(std::uint32_t x, std::uint32_t y) const { return m_pixels[y * size + x]; }

private:
	Chart m_pixels{};
};

TEST_F(RenderWaterReflection, FitsTheClipRectangleAndClearsOutsideWhite)
{
	for (std::uint32_t y = 0; y < size; ++y)
		for (std::uint32_t x = 0; x < size; ++x)
		{
			const bool inside = left <= x && x < right && top <= y && y < bottom;
			if (inside)
				EXPECT_EQ(At(x, y)[3], 191) << x << "," << y;
			else
				EXPECT_EQ(At(x, y), white) << x << "," << y;
		}
}

TEST_F(RenderWaterReflection, ReversesVOnce)
{
	EXPECT_EQ(At(left, top)[1], 111);
	EXPECT_EQ(At(left, bottom - 1)[1], 15);
}

TEST_F(RenderWaterReflection, LinearlyFiltersBetweenSourceTexels)
{
	EXPECT_EQ(At(left, top)[0], 23);
	EXPECT_EQ(At(left + 1, top)[0], 39);
	EXPECT_EQ(At(right - 1, top)[0], 71);
}
}
