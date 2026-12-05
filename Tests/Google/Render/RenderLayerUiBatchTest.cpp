#include "LayerUiBatch.h"

#if __has_include("LayerCursorPass.h")
#include "LayerCursorPass.h"
#endif

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;
using namespace RetailFX;

constexpr std::uint32_t size = 8;
constexpr std::uint32_t left = 2;
constexpr std::uint32_t top = 3;
constexpr std::uint32_t extent = 2;
using Pixel = std::array<std::uint8_t, 4>;
using Overlay = std::array<Pixel, size * size>;
constexpr Pixel black{0, 0, 0, 255};
constexpr Pixel white{255, 255, 255, 255};
constexpr std::array<Pixel, 4> chart{{{21, 61, 181, 255}, {81, 151, 11, 255},
	{161, 41, 101, 255}, {231, 11, 71, 255}}};

constexpr std::uint32_t Pack(Pixel pixel)
{
	return std::uint32_t(pixel[3]) << 24 | std::uint32_t(pixel[2]) << 16 | std::uint32_t(pixel[1]) << 8 | pixel[0];
}

LayerUiBatch Quad(Pixel color, LayerUiShade shade, TextureId source = {}, SamplerId sampler = {})
{
	LayerUiBatch batch;
	batch.shade = shade;
	if (source)
		batch.resolvePreparedTexture = [source] { return source; };
	batch.sampler = sampler;
	for (std::uint32_t corner = 0; corner < 4; ++corner)
	{
		const float u = static_cast<float>(corner & 1);
		const float v = static_cast<float>(corner >> 1);
		const float x = left + u * extent - ViewportPixelCenterShift;
		const float y = top + v * extent - ViewportPixelCenterShift;
		batch.vertices.push_back({{2.0f * x / size - 1.0f, 1.0f - 2.0f * y / size, 0.0f}, {u, v}, Pack(color)});
	}
	batch.indices = {0, 1, 2, 1, 3, 2};
	return batch;
}

class RenderLayerUiBatch : public testing::Test
{
protected:
	void SetUp() override
	{
		device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
		ASSERT_TRUE(device) << error;
		draw = std::make_unique<LayerUiBatchPass>(*device, PixelFormat::BGRA8);
		TextureDesc desc;
		desc.width = desc.height = size;
		desc.format = PixelFormat::BGRA8;
		desc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
		target = device->Create_Texture(desc);
		ASSERT_TRUE(target);
		SamplerDesc samplerDesc;
		samplerDesc.addressU = samplerDesc.addressV = AddressMode::Clamp;
		samplerDesc.minFilter = samplerDesc.magFilter = Filter::Linear;
		samplerDesc.mipFilter = MipFilter::None;
		sampler = device->Create_Sampler(samplerDesc);
		ASSERT_TRUE(sampler);
	}

	TextureId Upload_Chart()
	{
		TextureDesc desc;
		desc.width = desc.height = extent;
		desc.format = PixelFormat::BGRA8;
		const TextureId source = device->Create_Texture(desc);
		EXPECT_TRUE(source);
		if (source)
			device->Upload_Texture(source, {.width = extent, .height = extent}, chart.data(), extent * sizeof(Pixel), 0);
		return source;
	}

	void Begin_Overlay()
	{
		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = target;
		pass.color[0].load = LoadAction::Clear;
		pass.color[0].clearColor[3] = 1.0f;
		device->Begin_Pass(pass);
	}

	void End_Overlay()
	{
		device->End_Pass();
		device->End_Frame();
	}

	void Read_Overlay(Overlay &result)
	{
		const auto read = device->Read_Texture(target, {.width = size, .height = size});
		ASSERT_TRUE(read);
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (!device->Readback_Ready(read))
		{
			ASSERT_LT(std::chrono::steady_clock::now(), deadline) << "UI batch readback timed out";
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		ASSERT_TRUE(device->Take_Readback(read, result.data(), size * sizeof(Pixel)));
	}

	std::unique_ptr<Device> device;
	std::unique_ptr<LayerUiBatchPass> draw;
	TextureId target;
	SamplerId sampler;
	std::string error;
};

TEST_F(RenderLayerUiBatch, SamplesLegacyBiasedTexturedQuadsExactly)
{
	const TextureId source = Upload_Chart();
	ASSERT_TRUE(source);
	const auto batch = Quad(white, LayerUiShade::Textured, source, sampler);
	Begin_Overlay();
	const bool success = draw->Draw(batch, size, size, error);
	End_Overlay();
	ASSERT_TRUE(success) << error;
	Overlay actual{};
	Read_Overlay(actual);
	for (std::uint32_t y = 0; y < size; ++y)
		for (std::uint32_t x = 0; x < size; ++x)
		{
			const bool inside = left <= x && x < left + extent && top <= y && y < top + extent;
			const auto &expected = inside ? chart[(y - top) * extent + (x - left)] : black;
			EXPECT_EQ(actual[y * size + x], expected) << x << "," << y;
		}
}

TEST_F(RenderLayerUiBatch, ModulatesTexturesWithStraightAlphaInSubmissionOrder)
{
	const TextureId source = Upload_Chart();
	ASSERT_TRUE(source);
	constexpr Pixel base{120, 25, 99, 255};
	constexpr Pixel tint{255, 0, 255, 128};
	const auto diffuse = Quad(base, LayerUiShade::Diffuse);
	const auto text = Quad(tint, LayerUiShade::Textured, source, sampler);
	Begin_Overlay();
	const bool first = draw->Draw(diffuse, size, size, error);
	const bool second = draw->Draw(text, size, size, error);
	End_Overlay();
	ASSERT_TRUE(first && second) << error;
	EXPECT_EQ(device->Last_Frame_Stats().draws, 2u);
	Overlay actual{};
	Read_Overlay(actual);
	const auto &pixel = actual[top * size + left];
	for (std::size_t channel = 0; channel < 3; ++channel)
	{
		const double sourceChannel = chart[0][channel] * tint[channel] / 255.0;
		const double expected = (sourceChannel * tint[3] + base[channel] * (255 - tint[3])) / 255.0;
		EXPECT_LE(std::abs(pixel[channel] - expected), 1.0) << channel;
	}
	const double expectedAlpha = (tint[3] * tint[3] + base[3] * (255 - tint[3])) / 255.0;
	EXPECT_LE(std::abs(pixel[3] - expectedAlpha), 1.0);
	EXPECT_EQ(actual[0], black);
}

TEST_F(RenderLayerUiBatch, PreparesBeforeThePassAndLoadsThePostColor)
{
	constexpr Pixel background{25, 50, 75, 255};
	auto solid = Quad({30, 60, 90, 255}, LayerUiShade::Diffuse);
	solid.blend = LayerUiBlend::Solid;
	auto additive = Quad({12, 24, 36, 255}, LayerUiShade::Diffuse);
	additive.blend = LayerUiBlend::Additive;

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[0] = background[2] / 255.0f;
	pass.color[0].clearColor[1] = background[1] / 255.0f;
	pass.color[0].clearColor[2] = background[0] / 255.0f;
	pass.color[0].clearColor[3] = 1;
	device->Begin_Pass(pass);
	device->End_Pass();

	LayerUiPreparedBatch first, second;
	ASSERT_TRUE(draw->Prepare(solid, first, error)) << error;
	ASSERT_TRUE(draw->Prepare(additive, second, error)) << error;
	solid.vertices.clear();
	additive.indices.clear();

	pass.color[0].load = LoadAction::Load;
	pass.color[0].clearColor[0] = pass.color[0].clearColor[1] = pass.color[0].clearColor[2] = 0;
	device->Begin_Pass(pass);
	draw->Draw_Prepared(first, size, size);
	draw->Draw_Prepared(second, size, size);
	End_Overlay();

	Overlay actual{};
	Read_Overlay(actual);
	EXPECT_EQ(actual[0], background);
	EXPECT_EQ(actual[top * size + left], (Pixel{42, 84, 126, 255}));
}

TEST_F(RenderLayerUiBatch, MatchesTheLegacyGrayscaleStages)
{
	const TextureId source = Upload_Chart();
	ASSERT_TRUE(source);
	const auto batch = Quad(white, LayerUiShade::Grayscale, source, sampler);
	Begin_Overlay();
	const bool success = draw->Draw(batch, size, size, error);
	End_Overlay();
	ASSERT_TRUE(success) << error;
	Overlay actual{};
	Read_Overlay(actual);
	constexpr std::array<double, 3> weight{142.0, 202.0, 165.0};
	for (std::uint32_t i = 0; i < chart.size(); ++i)
	{
		double luminance = 0;
		for (std::size_t channel = 0; channel < weight.size(); ++channel)
		{
			const double stage0 = std::clamp((1.0 + chart[i][channel] / 255.0) * (128.0 / 255.0), 0.0, 1.0);
			luminance += (2.0 * stage0 - 1.0) * (2.0 * weight[channel] / 255.0 - 1.0);
		}
		const double expected = std::clamp(luminance, 0.0, 1.0) * 255.0;
		const auto &pixel = actual[(top + i / extent) * size + left + i % extent];
		for (auto channel : pixel)
			EXPECT_LE(std::abs(channel - expected), 1.0) << i;
	}
}

#if __has_include("LayerCursorPass.h")
TEST_F(RenderLayerUiBatch, PlacesTheSameChartOnTheCursorPixelGrid)
{
	const TextureId source = Upload_Chart();
	ASSERT_TRUE(source);
	const auto batch = Quad(white, LayerUiShade::Textured, source, sampler);
	Begin_Overlay();
	const bool batchDrawn = draw->Draw(batch, size, size, error);
	End_Overlay();
	ASSERT_TRUE(batchDrawn) << error;
	Overlay batchPixels{};
	Read_Overlay(batchPixels);

	std::vector<std::uint8_t> bgra;
	for (const auto &pixel : chart)
		bgra.insert(bgra.end(), pixel.begin(), pixel.end());
	LayerCursorMailbox mailbox;
	constexpr std::int32_t hotspotX = 1;
	constexpr std::int32_t hotspotY = 2;
	mailbox.Publish({left + hotspotX, top + hotspotY, hotspotX, hotspotY, true,
		std::make_shared<const LayerCursorImage>(extent, extent, std::move(bgra))});
	LayerCursorPass cursor(*device, PixelFormat::BGRA8);
	ASSERT_TRUE(cursor.Prepare_Before_Overlay(mailbox, error)) << error;
	Begin_Overlay();
	const bool cursorDrawn = cursor.Draw_In_Overlay(size, size, error);
	End_Overlay();
	ASSERT_TRUE(cursorDrawn) << error;
	Overlay cursorPixels{};
	Read_Overlay(cursorPixels);
	EXPECT_EQ(cursorPixels, batchPixels);
}
#endif

TEST(RenderLayerUiBatchState, MultiplyBlendAndDepthCompareMatchLegacyIssuedState)
{
	if (Backend::RENDER_TEST_BACKEND != Backend::Vulkan)
		GTEST_SKIP() << "the issued state audit belongs to the Vulkan backend";
	const std::string path = ::testing::TempDir() + "layer-ui-batch-state.jsonl";
	std::remove(path.c_str());
	setenv("GENERALSX_LAYER_DRAW_STATE", path.c_str(), 1);
	setenv("GENERALSX_LAYER_DRAW_STATE_FRAME", "1", 1);
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	unsetenv("GENERALSX_LAYER_DRAW_STATE");
	unsetenv("GENERALSX_LAYER_DRAW_STATE_FRAME");
	ASSERT_TRUE(device) << error;

	TextureDesc targetDesc;
	targetDesc.width = targetDesc.height = size;
	targetDesc.format = PixelFormat::BGRA8;
	targetDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const TextureId target = device->Create_Texture(targetDesc);
	ASSERT_TRUE(target);

	TextureDesc texDesc;
	texDesc.width = texDesc.height = extent;
	texDesc.format = PixelFormat::BGRA8;
	const TextureId source = device->Create_Texture(texDesc);
	ASSERT_TRUE(source);
	device->Upload_Texture(source, {.width = extent, .height = extent}, chart.data(), extent * sizeof(Pixel), 0);

	SamplerDesc samplerDesc;
	samplerDesc.addressU = samplerDesc.addressV = AddressMode::Wrap;
	samplerDesc.minFilter = samplerDesc.magFilter = Filter::Linear;
	samplerDesc.mipFilter = MipFilter::None;
	const SamplerId sampler = device->Create_Sampler(samplerDesc);
	ASSERT_TRUE(sampler);

	{
		LayerUiBatch batch = Quad(white, LayerUiShade::Textured, source, sampler);
		batch.blend = LayerUiBlend::Multiply;
		batch.cull = CullMode::Front;
		LayerUiBatchPass renderer(*device, PixelFormat::BGRA8);
		device->Set_Draw_Audit_Frame(1);
		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = target;
		pass.color[0].load = LoadAction::Clear;
		device->Begin_Pass(pass);
		ASSERT_TRUE(renderer.Draw(batch, size, size, error)) << error;
		device->End_Pass();

		TextureDesc depthDesc;
		depthDesc.width = depthDesc.height = size;
		depthDesc.format = PixelFormat::Depth24Stencil8;
		depthDesc.usage = TextureUsage::DepthTarget;
		const TextureId depth = device->Create_Texture(depthDesc);
		ASSERT_TRUE(depth);
		LayerUiPassOptions overlayOptions;
		overlayOptions.targets.colorCount = 1;
		overlayOptions.targets.color[0] = PixelFormat::BGRA8;
		overlayOptions.targets.depth = PixelFormat::Depth24Stencil8;
		overlayOptions.depthTest = true;
		overlayOptions.writeMask = ColorWriteRed | ColorWriteGreen | ColorWriteBlue;
		overlayOptions.label = "overlay 2D batch";
		LayerUiBatchPass overlayRenderer(*device, overlayOptions);
		LayerUiBatch overlayBatch = Quad(white, LayerUiShade::Textured, source, sampler);
		overlayBatch.cull = CullMode::Front;
		PassDesc scenePass;
		scenePass.colorCount = 1;
		scenePass.color[0].texture = target;
		scenePass.color[0].load = LoadAction::Load;
		scenePass.depth.texture = depth;
		scenePass.depth.depthLoad = LoadAction::Clear;
		scenePass.depth.stencilLoad = LoadAction::Clear;
		device->Begin_Pass(scenePass);
		ASSERT_TRUE(overlayRenderer.Draw(overlayBatch, size, size, error)) << error;
		device->End_Pass();
		device->End_Frame();
	}
	device.reset();

	std::string interfaceRecord;
	std::string overlayRecord;
	if (FILE *file = std::fopen(path.c_str(), "r"))
	{
		char line[8192];
		while (std::fgets(line, sizeof(line), file))
		{
			if (std::strstr(line, "interface 2D batch"))
				interfaceRecord = line;
			if (std::strstr(line, "overlay 2D batch"))
				overlayRecord = line;
		}
		std::fclose(file);
	}
	ASSERT_FALSE(interfaceRecord.empty());
	EXPECT_NE(interfaceRecord.find("\"cull\":1,\"frontFace\":1"), std::string::npos) << interfaceRecord;
	EXPECT_NE(interfaceRecord.find("\"alphaDestination\":2"), std::string::npos) << interfaceRecord;
	EXPECT_NE(interfaceRecord.find("\"compare\":7"), std::string::npos) << interfaceRecord;
	EXPECT_NE(interfaceRecord.find("\"scissor\":[0,0,8,8]"), std::string::npos) << interfaceRecord;
	ASSERT_FALSE(overlayRecord.empty());
	EXPECT_NE(overlayRecord.find("\"cull\":1,\"frontFace\":1"), std::string::npos) << overlayRecord;
	EXPECT_NE(overlayRecord.find("\"writeMask\":7"), std::string::npos) << overlayRecord;
	EXPECT_NE(overlayRecord.find("\"depth\":{\"test\":1,\"write\":0,\"compare\":7"), std::string::npos) << overlayRecord;
	EXPECT_NE(overlayRecord.find("\"scissor\":[0,0,8,8]"), std::string::npos) << overlayRecord;
	std::remove(path.c_str());
}
}
