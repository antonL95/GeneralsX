#include "RenderDevice.h"
#include "RenderTextureConvert.h"
#include "RenderTextureDesc.h"
#include "RenderTextureFormat.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstring>
#include <string>
#include <cstdint>
#include <thread>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;

std::vector<std::uint8_t> Read_Back(Device &device, TextureId texture, std::uint32_t width, std::uint32_t height,
	std::uint32_t rowBytes)
{
	TextureRegion region;
	region.width = width;
	region.height = height;
	std::vector<std::uint8_t> pixels(std::size_t(rowBytes) * height);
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

struct Packed16Case
{
	LegacyFormat source;
	PixelFormat layer;
	std::uint16_t texels[4];
	int bgr[4][3];
};

class Packed16 : public testing::TestWithParam<Packed16Case>
{
};

TEST_P(Packed16, UploadsSixteenBitTexelsAndSamplesThemAsTheOldPathDoes)
{
	const Packed16Case &param = GetParam();
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	ASSERT_TRUE(device->Caps().packed16);
	TextureRequest request;
	request.width = 8;
	request.height = 8;
	request.requestedLevels = 1;
	request.legacyFormat = param.source;
	request.role = TextureRole::Sampled;
	request.copyDestination = true;
	TexturePlan plan;
	ASSERT_TRUE(Build_Texture_Plan(request, device->Caps(), plan, &error)) << error;
	ASSERT_EQ(plan.desc.format, param.layer);
	ASSERT_EQ(plan.totalDestinationBytes, 8u * 8u * 2u);
	const TextureId texture = device->Create_Texture(plan.desc);
	ASSERT_TRUE(texture);
	std::vector<std::uint16_t> source(64);
	for (std::size_t i = 0; i < source.size(); ++i)
		source[i] = param.texels[(i % 8) / 2];
	std::vector<std::uint8_t> staging(128);
	ConvertSubresourceDesc convert;
	convert.sourceFormat = param.source;
	convert.width = 8;
	convert.height = 8;
	convert.depth = 1;
	convert.source = source.data();
	convert.sourceRowPitch = 16;
	convert.destination = staging.data();
	convert.destinationRowPitch = 16;
	convert.options.supportsPacked16 = true;
	ASSERT_TRUE(Convert_Subresource(convert));
	EXPECT_EQ(0, std::memcmp(staging.data(), source.data(), staging.size()));
	TextureRegion region;
	region.width = 8;
	region.height = 8;
	device->Upload_Texture(texture, region, staging.data(), 16, 0);
	EXPECT_EQ(Read_Back(*device, texture, 8, 8, 16), staging);
	device->Resize_Backbuffer(8, 8);
	device->Begin_Frame();
	PresentDesc present;
	present.source = texture;
	present.destination = {0, 0, 8, 8};
	device->Present_Texture(present);
	device->End_Frame();
	const auto pixels = Read_Back(*device, device->Backbuffer(), 8, 8, 32);
	ASSERT_EQ(pixels.size(), 256u);
	for (std::size_t y = 0; y < 8; ++y)
		for (std::size_t x = 0; x < 8; ++x)
		{
			const int *bgr = param.bgr[x / 2];
			const std::size_t at = (y * 8 + x) * 4;
			EXPECT_NEAR(pixels[at + 0], bgr[0], 1) << x << "," << y;
			EXPECT_NEAR(pixels[at + 1], bgr[1], 1) << x << "," << y;
			EXPECT_NEAR(pixels[at + 2], bgr[2], 1) << x << "," << y;
		}
}

INSTANTIATE_TEST_SUITE_P(RenderDevice, Packed16,
	testing::Values(
		Packed16Case{LegacyFormat::A1R5G5B5, PixelFormat::BGR5A1, {0xfc00, 0x83e0, 0x001f, 0xc210},
			{{0, 0, 255}, {0, 255, 0}, {255, 0, 0}, {132, 132, 132}}},
		Packed16Case{LegacyFormat::X1R5G5B5, PixelFormat::BGR5X1, {0x7c00, 0x03e0, 0x001f, 0x4210},
			{{0, 0, 255}, {0, 255, 0}, {255, 0, 0}, {132, 132, 132}}},
		Packed16Case{LegacyFormat::R5G6B5, PixelFormat::B5G6R5, {0xf800, 0x07e0, 0x001f, 0x8410},
			{{0, 0, 255}, {0, 255, 0}, {255, 0, 0}, {132, 130, 132}}}),
	[](const testing::TestParamInfo<Packed16Case> &info) { return std::string(Legacy_Format_Name(info.param.source)); });
}
