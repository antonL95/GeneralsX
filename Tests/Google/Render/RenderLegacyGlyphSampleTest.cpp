#if __has_include("LayerUiBatch.h")

#include "LayerGlyphPage.h"
#include "LayerUiBatch.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

namespace
{

constexpr std::uint32_t size = 4;
constexpr std::uint32_t tint = 0xff5a7896u;
constexpr std::array<std::uint8_t, 2> glyph{0xff, 0x7f};
constexpr std::array<std::uint8_t, 3> tintedBgr{70, 56, 42};
using Pixel = std::array<std::uint8_t, 4>;

void Sample_Layer(Pixel &pixel)
{
	using namespace Render;
	using namespace RetailFX;
	std::string error;
#ifdef __APPLE__
	auto device = Create_Offscreen_Device(Backend::Metal, &error);
#else
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
#endif
	ASSERT_TRUE(device) << error;
	LayerGlyphPage page(*device);
	ASSERT_TRUE(page.Resize(1, 1));
	ASSERT_TRUE(page.Write({.width = 1, .height = 1}, glyph, glyph.size()));
	ASSERT_TRUE(page.Prepare_Before_Overlay(error)) << error;
	TextureDesc desc;
	desc.width = desc.height = size;
	desc.format = PixelFormat::BGRA8;
	desc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const auto target = device->Create_Texture(desc);
	ASSERT_TRUE(target);
	LayerUiBatchPass renderer(*device, desc.format);
	LayerUiBatch batch;
	constexpr float bias = 2.0f * ViewportPixelCenterShift / size;
	batch.vertices = {{{-1 - bias, 1 + bias, 0}, {0, 0}, tint}, {{1 - bias, 1 + bias, 0}, {1, 0}, tint},
		{{-1 - bias, -1 + bias, 0}, {0, 1}, tint}, {{1 - bias, -1 + bias, 0}, {1, 1}, tint}};
	batch.indices = {0, 1, 2, 1, 3, 2};
	batch.resolvePreparedTexture = [&page] { return page.Texture(); };
	batch.sampler = page.Sampler();
	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[3] = 1;
	device->Begin_Pass(pass);
	const bool drawn = renderer.Draw(batch, size, size, error);
	device->End_Pass();
	device->End_Frame();
	ASSERT_TRUE(drawn) << error;
	const auto read = device->Read_Texture(target, {.x = 2, .y = 2, .width = 1, .height = 1});
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device->Readback_Ready(read))
	{
		ASSERT_LT(std::chrono::steady_clock::now(), deadline) << "Layer glyph readback timed out";
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	ASSERT_TRUE(device->Take_Readback(read, pixel.data(), pixel.size()));
}

TEST(RenderLegacyGlyphSample, MatchesTintedA4R4G4B4)
{
	Pixel layer{};
	ASSERT_NO_FATAL_FAILURE(Sample_Layer(layer));
	for (std::size_t channel = 0; channel < tintedBgr.size(); ++channel)
		EXPECT_EQ(layer[channel], tintedBgr[channel]) << channel;
}

}
#endif
