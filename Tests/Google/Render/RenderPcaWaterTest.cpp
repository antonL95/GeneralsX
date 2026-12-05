#include "RetailPcaWaterPass.h"
#include "RetailShader/Bytecode.h"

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

constexpr std::uint32_t Register_Type(std::uint32_t value)
{
	return 0x80000000u | ((value & 7u) << 28) | ((value & 0x18u) << 8);
}

constexpr std::uint32_t Destination(std::uint32_t type, std::uint32_t index)
{
	return Register_Type(type) | 0x000f0000u | index;
}

constexpr std::uint32_t Source(std::uint32_t type, std::uint32_t index)
{
	return Register_Type(type) | 0x00e40000u | index;
}

constexpr std::uint32_t Op(std::uint32_t operation, std::uint32_t operands)
{
	return operation | (operands << 24);
}

TEST(RenderPcaWater, RetainsSurfaceSourcesAndDrawsTheSm3Pass)
{
	using namespace Render;
	using namespace RetailShader;
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	constexpr unsigned samplerSlot = 5;
	constexpr unsigned constantRegister = 12;
	constexpr unsigned sampler2DDeclaration = 0x90000000u;
	RetailFX::Program vertex;
	vertex.tokens = {
		0xfffe0300,
		Op(OpDcl, 2), 0x80000000u | UsagePosition, Destination(RegInput, 0),
		Op(OpDcl, 2), 0x80000000u | UsageTexcoord, Destination(RegInput, 1),
		Op(OpDcl, 2), 0x80000000u | UsagePosition, Destination(RegOutput, 0),
		Op(OpDcl, 2), 0x80000000u | UsageTexcoord, Destination(RegOutput, 1),
		Op(OpMov, 2), Destination(RegOutput, 0), Source(RegInput, 0),
		Op(OpMov, 2), Destination(RegOutput, 1), Source(RegInput, 1),
		0x0000ffff,
	};
	RetailFX::Program pixel;
	pixel.tokens = {
		0xffff0300,
		Op(OpDcl, 2), 0x80000000u | UsageTexcoord, Destination(RegInput, 0),
		Op(OpDcl, 2), sampler2DDeclaration, Destination(RegSampler, samplerSlot),
		Op(OpTex, 3), Destination(RegTemp, 0), Source(RegInput, 0), Source(RegSampler, samplerSlot),
		Op(OpMul, 3), Destination(RegColorOut, 0), Source(RegTemp, 0), Source(RegConst, constantRegister),
		0x0000ffff,
	};
	pixel.bindings.push_back({"fixture scale", 2, constantRegister, 1, {}});

	TextureDesc sourceDesc;
	sourceDesc.format = PixelFormat::BGRA8;
	TextureId source = device->Create_Texture(sourceDesc);
	ASSERT_TRUE(source);
	const std::array<std::uint8_t, 4> texel{64, 128, 192, 255};
	device->Upload_Texture(source, {.width = 1, .height = 1}, texel.data(), texel.size(), 0);

	RetailFX::PcaWaterSurface surface;
	surface.vertices = {{-1, -1, 0.5f, {}}, {3, -1, 0.5f, {}}, {-1, 3, 0.5f, {}}};
	surface.indices = {0, 1, 2};
	unsigned binds = 0;
	surface.textures.push_back({samplerSlot, Render::TextureKind::Texture2D, [&] {
		++binds;
		return source;
	}});
	PassRecord state;
	state.state.depthTest = false;
	state.state.depthWrite = false;
	TargetFormats targets;
	targets.colorCount = 1;
	targets.color[0] = PixelFormat::BGRA8;

	RetailFX::RetailPcaWaterPass water(*device);
	ASSERT_TRUE(water.Setup(vertex, pixel, state, surface, targets, false, error)) << error;
	EXPECT_EQ(binds, 0u);

	TextureDesc output = sourceDesc;
	output.width = output.height = 4;
	output.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const TextureId target = device->Create_Texture(output);
	ASSERT_TRUE(target);
	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	device->Begin_Pass(pass);
	device->Set_Viewport({0.0f, 0.0f, 4.0f, 4.0f, 0.0f, 1.0f});
	const bool drawn = water.Draw(surface, [](const auto &binding, auto values, auto) {
		if (binding.name == "fixture scale" && !values.empty())
			values[0] = {0.5f, 0.5f, 0.5f, 1.0f};
	});
	device->End_Pass();
	device->End_Frame();
	ASSERT_TRUE(drawn);
	EXPECT_EQ(binds, 1u);
	EXPECT_EQ(device->Last_Frame_Stats().draws, 1u);

	const ReadbackId read = device->Read_Texture(target, {.x = 2, .y = 2, .width = 1, .height = 1});
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device->Readback_Ready(read))
	{
		ASSERT_LT(std::chrono::steady_clock::now(), deadline) << "PCA water readback timed out";
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	std::array<std::uint8_t, 4> actual{};
	ASSERT_TRUE(device->Take_Readback(read, actual.data(), actual.size()));
	EXPECT_EQ(actual, (std::array<std::uint8_t, 4>{32, 64, 96, 255}));
}

}
