#include "RenderDevice.h"
#include "RenderTextureConvert.h"
#include "RenderTextureDesc.h"

#include <gtest/gtest.h>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace
{
using namespace Render;

using Pixel = std::array<std::uint8_t, 4>;

constexpr Pixel Bgra(std::uint8_t b, std::uint8_t g, std::uint8_t r, std::uint8_t a)
{
	return {b, g, r, a};
}

void Put_U16(std::uint8_t *at, std::uint16_t value)
{
	at[0] = static_cast<std::uint8_t>(value & 0xFF);
	at[1] = static_cast<std::uint8_t>(value >> 8);
}

void Put_Colour_Block(std::uint8_t *at, std::uint16_t c0, std::uint16_t c1)
{
	Put_U16(at, c0);
	Put_U16(at + 2, c1);
	for (int i = 0; i < 4; ++i)
		at[4 + i] = 0xE4;
}

void Put_Alpha_Block(std::uint8_t *at, std::uint8_t a0, std::uint8_t a1)
{
	at[0] = a0;
	at[1] = a1;
	std::uint64_t bits = 0;
	for (int i = 0; i < 16; ++i)
		bits |= static_cast<std::uint64_t>(i % 8) << (3 * i);
	for (int i = 0; i < 6; ++i)
		at[2 + i] = static_cast<std::uint8_t>(bits >> (8 * i));
}

std::vector<Pixel> Decode(LegacyFormat format, const std::vector<std::uint8_t> &blocks, std::uint32_t width, std::uint32_t height,
	std::uint32_t sourceRowPitch)
{
	std::vector<std::uint8_t> bytes(std::size_t(width) * height * 4, 0xCD);
	ConvertSubresourceDesc desc;
	desc.sourceFormat = format;
	desc.width = width;
	desc.height = height;
	desc.source = blocks.data();
	desc.sourceRowPitch = sourceRowPitch;
	desc.destination = bytes.data();
	desc.destinationRowPitch = width * 4;
	desc.options.supportsBlockCompression = false;
	EXPECT_TRUE(Convert_Subresource(desc));
	std::vector<Pixel> pixels(std::size_t(width) * height);
	for (std::size_t i = 0; i < pixels.size(); ++i)
		pixels[i] = {bytes[i * 4], bytes[i * 4 + 1], bytes[i * 4 + 2], bytes[i * 4 + 3]};
	return pixels;
}

TEST(RenderBlockDecode, DecodesFourColourBc1)
{
	std::vector<std::uint8_t> block(8);
	Put_Colour_Block(block.data(), 0xF800, 0x001F);
	const auto pixels = Decode(LegacyFormat::DXT1, block, 4, 4, 8);
	const Pixel expected[4] = {Bgra(0, 0, 255, 255), Bgra(255, 0, 0, 255), Bgra(85, 0, 170, 255), Bgra(170, 0, 85, 255)};
	for (int i = 0; i < 16; ++i)
		EXPECT_EQ(pixels[i], expected[i % 4]) << "pixel " << i;
}

TEST(RenderBlockDecode, DecodesThreeColourBc1WithTransparentBlack)
{
	std::vector<std::uint8_t> block(8);
	Put_Colour_Block(block.data(), 0x001F, 0xF800);
	const auto pixels = Decode(LegacyFormat::DXT1, block, 4, 4, 8);
	const Pixel expected[4] = {Bgra(255, 0, 0, 255), Bgra(0, 0, 255, 255), Bgra(128, 0, 128, 255), Bgra(0, 0, 0, 0)};
	for (int i = 0; i < 16; ++i)
		EXPECT_EQ(pixels[i], expected[i % 4]) << "pixel " << i;
}

TEST(RenderBlockDecode, Bc2UsesExplicitAlphaAndAlwaysFourColours)
{
	for (const LegacyFormat format : {LegacyFormat::DXT2, LegacyFormat::DXT3})
	{
		std::vector<std::uint8_t> block(16);
		for (int i = 0; i < 8; ++i)
			block[i] = static_cast<std::uint8_t>((2 * i) | ((2 * i + 1) << 4));
		Put_Colour_Block(block.data() + 8, 0x001F, 0xF800);
		const auto pixels = Decode(format, block, 4, 4, 16);
		const Pixel colours[4] = {Bgra(255, 0, 0, 0), Bgra(0, 0, 255, 0), Bgra(170, 0, 85, 0), Bgra(85, 0, 170, 0)};
		for (int i = 0; i < 16; ++i)
		{
			Pixel expected = colours[i % 4];
			expected[3] = static_cast<std::uint8_t>(i * 17);
			EXPECT_EQ(pixels[i], expected) << "pixel " << i;
		}
	}
}

TEST(RenderBlockDecode, Bc3InterpolatesAlphaInBothModes)
{
	const std::uint8_t eightStep[8] = {255, 0, 219, 182, 146, 109, 73, 36};
	const std::uint8_t sixStep[8] = {0, 255, 51, 102, 153, 204, 0, 255};
	for (const LegacyFormat format : {LegacyFormat::DXT4, LegacyFormat::DXT5})
	{
		std::vector<std::uint8_t> blocks(32);
		Put_Alpha_Block(blocks.data(), 255, 0);
		Put_Colour_Block(blocks.data() + 8, 0xF800, 0x001F);
		Put_Alpha_Block(blocks.data() + 16, 0, 255);
		Put_Colour_Block(blocks.data() + 24, 0xF800, 0x001F);
		const auto pixels = Decode(format, blocks, 8, 4, 32);
		for (int y = 0; y < 4; ++y)
			for (int x = 0; x < 4; ++x)
			{
				const int i = y * 4 + x;
				EXPECT_EQ(pixels[y * 8 + x][3], eightStep[i % 8]) << "first block pixel " << i;
				EXPECT_EQ(pixels[y * 8 + 4 + x][3], sixStep[i % 8]) << "second block pixel " << i;
				EXPECT_EQ(pixels[y * 8 + x][2], i % 4 == 0 ? 255 : i % 4 == 1 ? 0 : i % 4 == 2 ? 170 : 85);
			}
	}
}

TEST(RenderBlockDecode, WritesOnlyThePixelsOfASmallLevel)
{
	std::vector<std::uint8_t> block(8);
	Put_Colour_Block(block.data(), 0xF800, 0x001F);
	const auto pixels = Decode(LegacyFormat::DXT1, block, 2, 2, 8);
	ASSERT_EQ(pixels.size(), 4u);
	EXPECT_EQ(pixels[0], Bgra(0, 0, 255, 255));
	EXPECT_EQ(pixels[1], Bgra(255, 0, 0, 255));
	EXPECT_EQ(pixels[2], Bgra(0, 0, 255, 255));
	EXPECT_EQ(pixels[3], Bgra(255, 0, 0, 255));
}

TEST(RenderBlockDecode, PlansBgra8WhenTheDeviceCannotSampleBlocks)
{
	Capabilities caps;
	caps.bcTextures = false;
	for (const LegacyFormat format :
		{LegacyFormat::DXT1, LegacyFormat::DXT2, LegacyFormat::DXT3, LegacyFormat::DXT4, LegacyFormat::DXT5})
	{
		TextureRequest request;
		request.width = 64;
		request.height = 32;
		request.requestedLevels = 0;
		request.legacyFormat = format;
		request.role = TextureRole::Sampled;
		TexturePlan plan;
		std::string error;
		ASSERT_TRUE(Build_Texture_Plan(request, caps, plan, &error)) << error;
		EXPECT_EQ(plan.desc.format, PixelFormat::BGRA8);
		EXPECT_TRUE(plan.requiresCpuConversion);
		EXPECT_FALSE(plan.levels[0].directCopy);
		EXPECT_EQ(plan.premultipliedAlpha, format == LegacyFormat::DXT2 || format == LegacyFormat::DXT4);
		EXPECT_EQ(plan.levels[0].destinationLayout.totalBytes, 64u * 32u * 4u);
		caps.bcTextures = true;
		ASSERT_TRUE(Build_Texture_Plan(request, caps, plan, &error)) << error;
		EXPECT_NE(plan.desc.format, PixelFormat::BGRA8);
		EXPECT_FALSE(plan.requiresCpuConversion);
		caps.bcTextures = false;
	}
}

bool Wait(Device &device, ReadbackId readback)
{
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(readback))
	{
		if (std::chrono::steady_clock::now() > end)
			return false;
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	return true;
}

TEST(RenderBlockDecode, UploadsDecodedBlocksOnADeviceForcedOffBlockFormats)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	Capabilities caps = device->Caps();
	caps.bcTextures = false;
	TextureRequest request;
	request.width = 8;
	request.height = 8;
	request.requestedLevels = 1;
	request.legacyFormat = LegacyFormat::DXT5;
	request.role = TextureRole::Sampled;
	request.copySource = true;
	TexturePlan plan;
	ASSERT_TRUE(Build_Texture_Plan(request, caps, plan, &error)) << error;
	ASSERT_EQ(plan.desc.format, PixelFormat::BGRA8);
	const TextureId texture = device->Create_Texture(plan.desc);
	ASSERT_TRUE(texture);

	std::vector<std::uint8_t> blocks(4 * 16);
	for (int b = 0; b < 4; ++b)
	{
		Put_Alpha_Block(blocks.data() + b * 16, static_cast<std::uint8_t>(255 - b * 40), static_cast<std::uint8_t>(b * 30));
		Put_Colour_Block(blocks.data() + b * 16 + 8, static_cast<std::uint16_t>(0xF800 >> b), static_cast<std::uint16_t>(0x07E0 + b));
	}
	const auto expected = Decode(LegacyFormat::DXT5, blocks, 8, 8, 32);
	std::vector<std::uint8_t> staging(plan.levels[0].destinationLayout.totalBytes);
	ConvertSubresourceDesc convert;
	convert.sourceFormat = LegacyFormat::DXT5;
	convert.width = 8;
	convert.height = 8;
	convert.source = blocks.data();
	convert.sourceRowPitch = 32;
	convert.destination = staging.data();
	convert.destinationRowPitch = plan.levels[0].destinationLayout.rowBytes;
	convert.options.supportsBlockCompression = caps.bcTextures;
	ASSERT_TRUE(Convert_Subresource(convert));
	TextureRegion region;
	region.width = 8;
	region.height = 8;
	device->Upload_Texture(texture, region, staging.data(), convert.destinationRowPitch, 0);

	const ReadbackId readback = device->Read_Texture(texture, region);
	ASSERT_TRUE(readback);
	ASSERT_TRUE(Wait(*device, readback));
	std::vector<std::uint8_t> bytes(8 * 8 * 4);
	ASSERT_TRUE(device->Take_Readback(readback, bytes.data(), 32));
	for (std::size_t i = 0; i < expected.size(); ++i)
		EXPECT_EQ((Pixel{bytes[i * 4], bytes[i * 4 + 1], bytes[i * 4 + 2], bytes[i * 4 + 3]}), expected[i]) << "pixel " << i;
	device->Release_Texture(texture);
}
}
