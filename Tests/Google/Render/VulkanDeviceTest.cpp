#include "RenderDevice.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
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
}
