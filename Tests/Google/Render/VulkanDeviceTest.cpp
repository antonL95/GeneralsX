#include "RenderDevice.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace
{
using namespace Render;

TEST(VulkanDevice, AFrameFullOfUploadsGivesItsStagingBack)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
	ASSERT_TRUE(device) << error;
	constexpr std::uint32_t Piece = 1u << 20;
	constexpr std::uint32_t Pieces = 48;
	BufferDesc desc;
	desc.usage = BufferUsage::Vertex;
	desc.bytes = Piece;
	const BufferId buffer = device->Create_Buffer(desc);
	ASSERT_TRUE(buffer);
	const std::vector<std::uint8_t> bytes(Piece, 0x5a);
	for (std::uint32_t frame = 0; frame < FramesInFlight * 2; ++frame)
	{
		device->Begin_Frame();
		device->Update_Buffer(buffer, 0, bytes.data(), 256);
		device->End_Frame();
	}
	const std::uint64_t settled = device->Last_Frame_Stats().ownedBytes;

	device->Begin_Frame();
	for (std::uint32_t piece = 0; piece < Pieces; ++piece)
		device->Update_Buffer(buffer, 0, bytes.data(), Piece);
	device->End_Frame();
	EXPECT_GE(device->Last_Frame_Stats().ownedBytes, settled + std::uint64_t(Pieces) * Piece / 2);

	for (std::uint32_t frame = 0; frame < FramesInFlight * 2 + 1; ++frame)
	{
		device->Begin_Frame();
		device->Update_Buffer(buffer, 0, bytes.data(), 256);
		device->End_Frame();
	}
	EXPECT_LE(device->Last_Frame_Stats().ownedBytes, settled + std::uint64_t(FramesInFlight) * 2 * (8u << 20));
	device->Release_Buffer(buffer);
}

TEST(VulkanDevice, TimesTheFrameSpanAndThePassesApart)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
	ASSERT_TRUE(device) << error;
	TextureDesc targetDesc;
	targetDesc.format = PixelFormat::BGRA8;
	targetDesc.width = 4;
	targetDesc.height = 4;
	targetDesc.usage = TextureUsage::ColorTarget;
	const TextureId target = device->Create_Texture(targetDesc);
	ASSERT_TRUE(target);

	device->Begin_Frame();
	std::this_thread::sleep_for(std::chrono::milliseconds(20));
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	device->Begin_Pass(pass);
	device->End_Pass();
	device->End_Frame();
	const FrameStats worked = device->Last_Frame_Stats();
	EXPECT_GT(worked.cpuMilliseconds, 0.0);
	EXPECT_GE(worked.frameSpanMilliseconds, worked.cpuMilliseconds);
	EXPECT_GE(worked.frameSpanMilliseconds, 20.0);
	EXPECT_LT(worked.cpuMilliseconds, worked.frameSpanMilliseconds);

	device->Begin_Frame();
	std::this_thread::sleep_for(std::chrono::milliseconds(2));
	device->End_Frame();
	const FrameStats idle = device->Last_Frame_Stats();
	EXPECT_EQ(idle.cpuMilliseconds, 0.0);
	EXPECT_GT(idle.frameSpanMilliseconds, 0.0);
	device->Release_Texture(target);
}

TEST(VulkanDevice, CreatesBothFloat32FormatsAndPrintsTheirCaps)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
	ASSERT_TRUE(device) << error;
	const Capabilities &caps = device->Caps();
	for (const PixelFormat format : {PixelFormat::R32Float, PixelFormat::RGBA32Float})
	{
		TextureDesc desc;
		desc.format = format;
		desc.width = 4;
		desc.height = 4;
		desc.usage = TextureUsage::Sampled | TextureUsage::ColorTarget;
		const TextureId texture = device->Create_Texture(desc);
		EXPECT_TRUE(texture) << static_cast<int>(format);
		device->Release_Texture(texture);
	}
	std::printf("float32Filterable=%d float32Blendable=%d\n", caps.float32Filterable, caps.float32Blendable);
}
}
