#include "RenderDevice.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace Render
{
std::uint64_t Vulkan_Validation_Error_Count();
void Reset_Vulkan_Validation_Error_Count();
}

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

TEST(VulkanDevice, ResizeBackbufferRecreatesAndPresentsAtNewSize)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
	ASSERT_TRUE(device) << error;

	TextureDesc srcDesc;
	srcDesc.format = PixelFormat::BGRA8;
	srcDesc.width = 8;
	srcDesc.height = 8;
	srcDesc.usage = TextureUsage::Sampled;
	const TextureId src = device->Create_Texture(srcDesc);
	ASSERT_TRUE(src);
	std::vector<std::uint8_t> srcPixels(8 * 8 * 4);
	for (std::size_t i = 0; i < 8 * 8; ++i)
	{
		srcPixels[i * 4 + 0] = 200;
		srcPixels[i * 4 + 1] = 120;
		srcPixels[i * 4 + 2] = 40;
		srcPixels[i * 4 + 3] = 255;
	}
	device->Upload_Texture(src, {.width = 8, .height = 8}, srcPixels.data(), 8 * 4, 0);

	device->Resize_Backbuffer(32, 24);
	device->Begin_Frame();
	PresentDesc present;
	present.source = src;
	present.destination = {0, 0, 32, 24};
	device->Present_Texture(present);
	device->End_Frame();

	const ReadbackId read = device->Read_Texture(device->Backbuffer(), {.width = 32, .height = 24});
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device->Readback_Ready(read) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	std::vector<std::uint8_t> out(32 * 24 * 4, 0);
	ASSERT_TRUE(device->Take_Readback(read, out.data(), 32 * 4));
	const std::size_t mid = (12 * 32 + 16) * 4;
	EXPECT_EQ(out[mid + 0], 200);
	EXPECT_EQ(out[mid + 1], 120);
	EXPECT_EQ(out[mid + 2], 40);
	device->Release_Texture(src);
}

TEST(VulkanDevice, PresentAppliesGammaRampLut)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
	ASSERT_TRUE(device) << error;

	TextureDesc srcDesc;
	srcDesc.format = PixelFormat::BGRA8;
	srcDesc.width = 4;
	srcDesc.height = 4;
	srcDesc.usage = TextureUsage::Sampled;
	const TextureId src = device->Create_Texture(srcDesc);
	ASSERT_TRUE(src);
	std::vector<std::uint8_t> srcPixels(4 * 4 * 4, 128);
	for (std::size_t i = 0; i < 16; ++i)
		srcPixels[i * 4 + 3] = 255;
	device->Upload_Texture(src, {.width = 4, .height = 4}, srcPixels.data(), 4 * 4, 0);

	std::vector<std::uint16_t> ramp(256 * 3, 0);
	for (std::uint32_t i = 0; i < 256; ++i)
	{
		const auto v = static_cast<std::uint16_t>((i / 2) << 8);
		ramp[i] = v;
		ramp[256 + i] = v;
		ramp[512 + i] = v;
	}

	device->Resize_Backbuffer(4, 4);
	device->Begin_Frame();
	PresentDesc present;
	present.source = src;
	present.destination = {0, 0, 4, 4};
	present.gammaRamp = ramp.data();
	device->Present_Texture(present);
	device->End_Frame();

	const ReadbackId read = device->Read_Texture(device->Backbuffer(), {.width = 4, .height = 4});
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device->Readback_Ready(read) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	std::vector<std::uint8_t> out(4 * 4 * 4, 0);
	ASSERT_TRUE(device->Take_Readback(read, out.data(), 4 * 4));
	EXPECT_NEAR(out[0], 64, 2);
	EXPECT_NEAR(out[1], 64, 2);
	EXPECT_NEAR(out[2], 64, 2);
	device->Release_Texture(src);
}

TEST(VulkanDevice, ResolvesFourSampleMsaaColorTarget)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
	ASSERT_TRUE(device) << error;
	if ((device->Caps().sampleCountMask & 4u) == 0u)
		GTEST_SKIP() << "4x MSAA not supported on this Vulkan device";

	TextureDesc msaaDesc;
	msaaDesc.format = PixelFormat::BGRA8;
	msaaDesc.width = 4;
	msaaDesc.height = 4;
	msaaDesc.samples = 4;
	msaaDesc.usage = TextureUsage::ColorTarget;
	const TextureId msaa = device->Create_Texture(msaaDesc);
	ASSERT_TRUE(msaa);

	TextureDesc resolveDesc;
	resolveDesc.format = PixelFormat::BGRA8;
	resolveDesc.width = 4;
	resolveDesc.height = 4;
	resolveDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const TextureId resolved = device->Create_Texture(resolveDesc);
	ASSERT_TRUE(resolved);

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = msaa;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::DontCare;
	pass.color[0].resolveTarget = resolved;
	pass.color[0].clearColor[0] = 0.25f;
	pass.color[0].clearColor[1] = 0.50f;
	pass.color[0].clearColor[2] = 0.75f;
	pass.color[0].clearColor[3] = 1.0f;
	device->Begin_Pass(pass);
	device->End_Pass();
	device->End_Frame();

	const ReadbackId read = device->Read_Texture(resolved, {.width = 4, .height = 4});
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device->Readback_Ready(read) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	std::vector<std::uint8_t> out(4 * 4 * 4, 0);
	ASSERT_TRUE(device->Take_Readback(read, out.data(), 4 * 4));
	EXPECT_NEAR(out[0], 191, 2);
	EXPECT_NEAR(out[1], 128, 2);
	EXPECT_NEAR(out[2], 64, 2);
	device->Release_Texture(resolved);
	device->Release_Texture(msaa);
}

TEST(VulkanDevice, TransientBufferReadbackPassesValidation)
{
	struct EnvGuard
	{
		std::string prior;
		bool hadPrior = false;

		EnvGuard()
		{
			if (const char *current = std::getenv("VK_INSTANCE_LAYERS"))
			{
				hadPrior = true;
				prior = current;
			}
			setenv("VK_INSTANCE_LAYERS", "VK_LAYER_KHRONOS_validation", 1);
		}

		~EnvGuard()
		{
			if (hadPrior)
				setenv("VK_INSTANCE_LAYERS", prior.c_str(), 1);
			else
				unsetenv("VK_INSTANCE_LAYERS");
		}
	};

	const EnvGuard guard;
	Reset_Vulkan_Validation_Error_Count();
	std::string error;
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
	ASSERT_TRUE(device) << error;

	device->Begin_Frame();
	const TransientAllocation alloc = device->Allocate_Transient(BufferUsage::Vertex, 64);
	ASSERT_TRUE(alloc.buffer);
	ASSERT_NE(alloc.cpu, nullptr);
	std::vector<std::uint8_t> expected(64);
	for (std::uint32_t i = 0; i < 64; ++i)
		expected[i] = static_cast<std::uint8_t>(i * 3u + 7u);
	std::memcpy(alloc.cpu, expected.data(), expected.size());
	const ReadbackId read = device->Read_Buffer(alloc.buffer, alloc.offset, 64);
	ASSERT_TRUE(read);
	device->End_Frame();

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device->Readback_Ready(read) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	std::vector<std::uint8_t> actual(64, 0);
	ASSERT_TRUE(device->Take_Readback(read, actual.data(), 64));
	EXPECT_EQ(actual, expected);
	EXPECT_EQ(Vulkan_Validation_Error_Count(), 0u);
}

TEST(VulkanDevice, InstanceBlockRangeCapped)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
	ASSERT_TRUE(device) << error;
	EXPECT_GE(device->Caps().maxInstanceUniformBytes, 16384u);
	EXPECT_LE(device->Caps().maxInstanceUniformBytes, 65536u);
}
}
